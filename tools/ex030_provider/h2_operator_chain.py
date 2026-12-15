"""H2 操作者外层：移交给专用等待者；等待者保留外层原 Popen。资格与正式命令固定分离。"""
import _winapi as win
import os
from pathlib import Path
import re
import subprocess as sp
import time

from h2_candidate import read, require, sha
from h2_dual import HZ
from h2_entry_check import API, PYTHON, compact
from h2_late_build import save
from h2_live_gate import locations, pins
from h2_ownership import (claim, create, load, parent_identity, positive, receive_parent, remaining, same,
                          verify_wait)
from h2_runtime import BASE
from p2_continuation import regular
from read_route import tick

BASE_DIR=BASE/'transition/h2-operator'


def folder(name):
    if not re.fullmatch('check-[a-f0-9]{32}',name):
        locations(name)
    path=BASE_DIR/name
    require(path.resolve()==path and not path.is_symlink() and not path.is_junction(),'外层记录目录重定向')
    return path


def command(name,role):
    folder(name)
    require(role in ('watch','outer'),'非原等待者或外层')
    script='h2_operator_probe.py' if name.startswith('check-') else 'h2_operator.py'
    return [str(PYTHON),'-X','utf8','-I','-S','-B',str(Path(__file__).resolve().with_name(script)),
            role,'--project-pve','--run',name]


def limits(request):
    name=request['name']
    folder(name)
    start=request['start']
    require(positive(start),'缺少父级 QPC 起点')
    if name.startswith('check-'):
        require(request['scope']=='operator-no-window' and request['dispatch_allowed'] is False,
                '非无窗等待测试')
        return start+10*HZ,start+20*HZ
    require(pins()==(request['plan'],request['grant']),'不是已核准的原件')
    return start+300*HZ,start+1500*HZ


def receipt(request,created):
    return dict(request=sha(compact(request)),created=sha(compact(created)),role=created['role'])


def read_start(request,role):
    name=request['name']
    work=folder(name)
    info=load(work/(role+'-created.json'))
    child,owner=info['child'],info['owner']
    prepare,_=limits(request)
    require(info['role']==role and info['slot']==name and info['argv']==command(name,role) and
            info['request']==sha(compact(request)) and request['start']<=info['start']<=info['created']<prepare and
            child['original_handle'] is owner['original_handle'] is True and Path(child['image'])==PYTHON and
            all(positive(v) for v in (child['pid'],child['handle'],owner['pid'],child['birth'],owner['birth'],
                info['inherited'],info['object'])) and child['birth']>=owner['birth'] and owner['pid']!=child['pid'] and
            same(load(work/(role+'.once')),receipt(request,info)),'外层移交原件或独占记录变化')
    return info


def ancestry(request):
    watcher=read_start(request,'watch')
    outer=read_start(request,'outer')
    require(watcher['created']<=outer['start'] and all(same(watcher['child'][k],v) for k,v in outer['owner'].items())
            and len({watcher['owner']['pid'],outer['owner']['pid'],outer['child']['pid']})==3,'等待者与原外层断链')
    return outer


def begin(request):
    """只在首次调用创建等待者。命令在移交后返回，不声称取得等待者自身的退出码。"""
    name=request['name']
    work=folder(name)
    prepare,_=limits(request)
    start=tick()
    remaining(request['start'],prepare)
    work.mkdir(mode=0o700,parents=True,exist_ok=False)
    claim(work/'request.json',request)
    argv=command(name,'watch')
    info=sp.STARTUPINFO()
    current=win.GetCurrentProcess()
    with (work/'watch.log').open('xb') as log:
        handle=win.DuplicateHandle(current,current,current,0x101000,True,0)
        try:
            info.lpAttributeList={'handle_list':[handle]}
            proc=sp.Popen(argv,stdin=sp.PIPE,stdout=log,stderr=sp.STDOUT,cwd=work,startupinfo=info,
                          close_fds=True,creationflags=sp.CREATE_NO_WINDOW)
        finally:
            win.CloseHandle(handle)
    with proc.stdin as stream:
        created=dict(owner=API.current_identity(),child=API.inspect(proc),role='watch',slot=name,argv=argv,
                     start=start,created=tick(),inherited=handle,object=id(proc),request=sha(compact(request)))
        raw=compact(created)
        save(work/'watch-created.json',raw)
        remaining(request['start'],prepare)
        require(API.inspect(proc)==created['child'] and len(raw)<=8192 and stream.write(raw)==len(raw),'专用等待者移交失败')
    while not (work/'watch.ready').exists():
        require(proc.poll() is None and tick()<prepare,'原等待者未接收或准备期已过，禁止重启')
        time.sleep(.01)
    require(same(read_start(request,'watch'),created) and load(work/'watch.ready')==receipt(request,created),
            '专用等待者接收记录不符')
    return proc.pid


def enter(request,role):
    prepare,_=limits(request)
    work=folder(request['name'])
    require(same(load(work/'request.json'),request),'原操作者请求被替换')
    link=receive_parent(work,role,command(work.name,role),request)
    remaining(request['start'],prepare)
    claim(work/(role+'.once'),receipt(request,link))
    require(same(read_start(request,role),link),'交接期间原件被修改')
    return link


def watch(request):
    work=folder(request['name'])
    prepare,end=limits(request)
    link=enter(request,'watch')
    # 原启动命令只活到此处；后续等待者本人必须持续持有外层进程。
    tmp=work/'watch-pending'
    save(tmp,receipt(request,link))
    parent_identity(link['inherited'],link['owner'])
    tmp.rename(work/'watch.ready')
    win.CloseHandle(link['inherited'])
    def send(proc,outer):
        remaining(request['start'],prepare)
        return compact(outer)
    try:
        code=create(work,'outer',command(work.name,'outer'),request,None,end,send)
    finally:
        # 完整退出记录写完后再发布。没有等待结果时也只保留失败，不创建成功判据。
        exit_file=work/'outer-exit.json'
        evidence=dict(request=sha(compact(request)),exit=sha(read(regular(exit_file))) if exit_file.exists() else None,
                      qpc=tick())
        save(work/'end-pending',evidence)
        (work/'end-pending').rename(work/'end.json')
    return code


def verify_outer(request,expected=0):
    work=folder(request['name'])
    _,end=limits(request)
    link=ancestry(request)
    first,last=verify_wait(work,'outer',command(work.name,'outer'),request,end,expected)
    done=load(work/'end.json')
    require(same(first,link) and same(load(work/'request.json'),request) and
            same(load(work/'watch.ready'),receipt(request,read_start(request,'watch'))) and
            done['exit']==sha(read(regular(work/'outer-exit.json'))) and done['request']==link['request'] and
            positive(done['qpc']) and last['end']<=done['qpc']<end,'外层等待结果非本次或晚于总截止')
    return first,last


def check_holder(request,holder):
    outer=ancestry(request)
    require(all(same(outer['child'][k],v) for k,v in holder['owner'].items()) and
            outer['created']<=holder['start'] and holder['role']=='holder' and holder['slot']==request['name'] and
            holder['request']==outer['request'],'直接持有者不属于本次外层')


def wait_end(request):
    work=folder(request['name'])
    _,end=limits(request)
    while not (work/'end.json').exists():
        remaining(request['start'],end)
        time.sleep(.05)
    code=load(work/'outer-exit.json')['original_wait']
    require(type(code) is int and code==0,'原外层未成功，保留原槽，不再启动')
    return verify_outer(request)

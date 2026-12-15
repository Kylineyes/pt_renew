"""H2 同批公共入口的独立持有者验证。只允许无窗链接端及查询前退出的读取器。"""
import _winapi as win
import argparse
import json
import os
from pathlib import Path
import re
import subprocess as sp
import sys
from uuid import uuid4

SELF = Path(__file__).resolve()
sys.path.insert(0,str(SELF.parent))
from h2_entry_build import CHECK, ROUTE, holder_image, locations, verify
from h2_candidate import identity, parse, pinned, read, require, sha
from h2_late_build import save
from h2_late_offline import API, environment
from read_route import tick
from read_main import preload
from discard_sample import reader_args

VERSION = 'v1'
PIN = '552879f0f06b4b5ec71e97681bb7d1e70b2886d73e985812bf7ff42b5142e1c2'
OUT, BASE = locations(VERSION)
PYTHON = holder_image()
MODE = '--check-h2-entry'
CASES = {'positive':0,'wrong-owner':5,'image':7,'birth':8,'duplicate':8,'expired':9,'preset':10,'replay':11}


def compact(obj):
    return json.dumps(obj,sort_keys=True,separators=(',',':'),ensure_ascii=False).encode()


def path_for(name):
    require(re.fullmatch('check-[0-9a-f]{32}',name),'非无窗验证槽')
    path = BASE/name
    require(path.resolve()==path,'无窗槽重定向')
    return path


def holder_args(name):
    return [str(PYTHON),'-X','utf8','-I','-S','-B',str(SELF),'--holder',name]


def checker_args():
    return [str(OUT/CHECK),MODE]


def ticket(slot, case, holder, start, image):
    return dict(mode=MODE,nonce=slot.name[6:],slot=slot.as_posix(),start=str(start-(3_000_000_000 if case=='expired' else 0)),
                image='0'*64 if case=='image' else image,holder=str(holder['pid']),holder_birth=str(holder['birth']))


def message(plan, case, child, handle):
    raw=compact(dict(plan,pid=str(child['pid']),birth=str(child['birth']+int(case=='birth')),
                     handle='0' if case=='wrong-owner' else str(handle)))
    return raw[:-1]+b',"pid":"0"}' if case=='duplicate' else raw


def owned(slot,role,request):
    # 两层各自保存创建时的 Popen 及 wait。核验端仅继承只读查询/同步句柄，不按 PID 重开。
    holder = role=='holder'
    require(holder or role=='target','未知进程角色')
    argv = holder_args(slot.name) if holder else checker_args()
    me = API.current_identity()
    info = sp.STARTUPINFO()
    handle = None
    case=request['case']
    if not holder:
        plan=ticket(slot,case,me,request['start'],request['image'])
        save(slot/'entry.json',compact(plan))
        if case=='preset':
            save(slot/'continue.json',b'{}')
        if case=='replay':
            save(slot/'entry-consumed.json',b'{}')
    with (slot/(role+'.log')).open('xb') as log:
        try:
            if not holder:
                current=win.GetCurrentProcess()
                handle=win.DuplicateHandle(current,current,current,0x101000,True,0)
                info.lpAttributeList={'handle_list':[handle]}
            start=tick()
            require(0<=start-request['start']<300_000_000,'核验准备超过 30 秒')
            proc=sp.Popen(argv,stdin=sp.PIPE,stdout=log,stderr=sp.STDOUT,cwd=slot,startupinfo=info,
                          close_fds=True,env=None if holder else environment(slot),creationflags=sp.CREATE_NO_WINDOW)
        finally:
            if handle:
                win.CloseHandle(handle)
        launch=None
        try:
            child=API.inspect(proc)
            require(Path(child['image']).resolve()==Path(argv[0]),'非预期映像')
            launch=dict(owner=me,child=child,role=role,slot=slot.name,argv=argv,start=start,object=id(proc),
                        handle=handle,request=sha(compact(request)))
            save(slot/(role+'-created.json'),launch)
            packet=compact(launch) if holder else message(plan,case,child,handle)
            require(API.inspect(proc)==child and proc.stdin.write(packet)==len(packet),'原进程或握手传输异常')
        finally:
            try:
                proc.stdin.close()
            finally:
                try:
                    code=proc.wait(timeout=40 if holder else 10)
                except sp.TimeoutExpired:
                    save(slot/(role+'-timeout.json'),dict(wait=None))
                    raise
                save(slot/(role+'-exit.json'),dict(launch=launch,
                     object=id(proc),handle=int(proc._handle),original_wait=code,end=tick()))
    return code


def holder(name):
    slot=path_for(name)
    incoming=sys.stdin.buffer.read(8193)
    launch=parse(read(slot/'holder-created.json'))
    me=API.current_identity()
    request=parse(read(slot/'request.json'))
    require(slot==Path.cwd() and incoming==compact(launch) and launch['owner']['pid']==os.getppid()
            and launch['argv']==holder_args(name) and launch['slot']==name and launch['role']=='holder'
            and all(launch['child'][k]==v for k,v in me.items()) and launch['request']==sha(compact(request))
            and request['case'] in CASES and request['pin']==PIN and request['dispatch_allowed'] is False
            and request['name']==name and request['script']==sha(read(SELF)),'原创建者、参数或无窗请求变化')
    data=verify(VERSION,PIN)
    require(data['artifacts'][CHECK]==identity(read(OUT/CHECK)) and request['image']==data['artifacts'][CHECK][1],
            '无窗端映像变化')
    save(slot/'holder-self.json',dict(actual=me,ppid=os.getppid()))
    # 负例也不折算为成功退出；外围核验者判断是否符合预期。
    return owned(slot,'target',request)


def review(name,data):
    slot=path_for(name)
    def get(key):
        return parse(read(slot/(key+'.json')))
    req=get('request')
    case=req['case']
    require(case in CASES and req['name']==name and req['image']==data['artifacts'][CHECK][1]
            and req['pin']==PIN and req['dispatch_allowed'] is False and req['script']==sha(read(SELF)),'无窗记录不符')
    files={'entry.json','request.json','holder-self.json'}
    if case in ('positive','replay'):
        files.add('entry-consumed.json')
    if case=='preset':
        files.add('continue.json')
        require(read(slot/'continue.json')==b'{}','预置反例变化')
    codes=[]
    for role,args in [('target',checker_args()),('holder',holder_args(name))]:
        files.update([role+'.log',role+'-created.json',role+'-exit.json'])
        start,end=get(role+'-created'),get(role+'-exit')
        child=start['child']
        code=end['original_wait']
        require(start['request']==sha(compact(req)) and start['role']==role and start['argv']==args and
                start['slot']==name and child['original_handle'] is start['owner']['original_handle'] is True and
                end['launch']==start and child['handle']==end['handle']>0 and end['object']==start['object']>0 and
                Path(child['image']).resolve()==Path(args[0]) and type(code) is int and code==CASES[case]
                and read(slot/(role+'.log'))==b'', '原进程创建、退出或日志不符')
        codes.append(code)
    h,t=get('holder-created'),get('target-created')
    require(get('holder-self')==dict(actual=t['owner'],ppid=h['owner']['pid']) and
            all(h['child'][k]==v for k,v in t['owner'].items()) and 0<h['owner']['birth']<=t['owner']['birth']<=t['child']['birth']
            and len({h['owner']['pid'],t['owner']['pid'],t['child']['pid']})==3 and h['handle'] is None and t['handle']>0
            and 0<req['start']<=h['start']<t['start']<get('target-exit')['end']<get('holder-exit')['end']<req['start']+400_000_000,
            '两级等待、句柄或时间顺序不符')
    plan=ticket(slot,case,t['owner'],req['start'],req['image'])
    require(read(slot/'entry.json')==compact(plan) and {f.name for f in slot.iterdir()}==files,'请求或证据文件集合异常')
    if case in ('positive','replay'):
        expected=message(plan,case,t['child'],t['handle']) if case=='positive' else b'{}'
        require(read(slot/'entry-consumed.json')==expected,'入口消费与原句柄不符或覆盖了旧记录')
    return dict(name=name,case=case,waits=codes,dispatch_allowed=False)


def run(case,data):
    slot=path_for('check-'+uuid4().hex)
    slot.mkdir()
    print('无窗入口：',slot.name,case,flush=True)
    request=dict(case=case,name=slot.name,start=tick(),pin=PIN,image=data['artifacts'][CHECK][1],
                 script=sha(read(SELF)),dispatch_allowed=False)
    save(slot/'request.json',request)
    require(owned(slot,'holder',request)==CASES[case],'独立持有者原等待不符')
    return review(slot.name,data)


def reader_cmd(phase):
    if phase in [p for _,p,_ in ROUTE]:
        return [OUT/'move/keys-read.exe',phase,'batch']
    return reader_args(OUT/'modal/keys-read.exe',phase,transition=True)


def warm_readers():
    # 只接收 query=false，直接关闭标准输入，绝不传 PID、窗口或查询。
    records=[]
    for phase in [p for _,p,_ in ROUTE]+['business','control','exit']:
        args=reader_cmd(phase)
        with sp.Popen(args,cwd=BASE,stdin=sp.PIPE,stdout=sp.PIPE,stderr=sp.PIPE,bufsize=0,
                      env=environment(BASE),creationflags=sp.CREATE_NO_WINDOW) as proc:
            try:
                child=API.inspect(proc)
                ready=preload(proc,phase)
            finally:
                proc.stdin.close()
            code=proc.wait(timeout=8)
            require(code==24 and not proc.stdout.read() and not proc.stderr.read() and Path(child['image'])==args[0],
                    '无查询读取器未按预期结束')
            records.append(dict(phase=phase,child=child,argv=list(map(str,args)),ready=ready.decode(),original_wait=code))
    return records


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    group=parser.add_mutually_exclusive_group(required=True)
    group.add_argument('--holder')
    group.add_argument('--review')
    group.add_argument('--case',choices=[*CASES,'all'])
    group.add_argument('--readers',action='store_true')
    a=parser.parse_args()
    if a.holder:
        sys.exit(holder(a.holder))
    data=verify(VERSION,PIN)
    if a.review:
        print(review(a.review,data))
    elif a.readers:
        result=warm_readers()
        save(BASE/'readers.json',result)
        print('无查询：',len(result))
    else:
        for case in CASES if a.case=='all' else [a.case]:
            print(run(case,data))

"""在同一合成 A 重读首框只读对照不同初始化的批量树，等待探针自行取消；没有提供方、动作或续行。"""
import argparse
from contextlib import ExitStack
import os
from pathlib import Path
import subprocess as sp
import sys
import time

from build import ROOT,replace_once
from guest_probe import bind_job,count_processes
from guest_runtime import digest,need,simple_env
from p2_plan import BASE,HERE,check_machine,idle,input_stamp,load_checks,save
from p2_reader import compile_reader,reader_source
from pve_probe import lock_file
from pve_witness import JobEvents,event_counts
from read_main import preload,rows

EXE = ROOT/'build/ex030-p2-discard/discard.exe'
SHA = 'dbea237c847e5f5c57c19c210057e50f3109511f9d3eac5774d92f1404f879a9'
FOLDER = BASE/'discard-probe'
SLOT = FOLDER/'sample-host'
PLAN = FOLDER/'sample-host-plan.json'
BIN = FOLDER/'host'
CASES = ('reader','root','shape','shell','shell-root','shell-shape')


def discard_reader():
    return replace_once(reader_source(EXE,SHA,keys=True).decode(),'{"main","menu","x"}',
                        '{"business","exit"}').encode()


def host_source(dest):
    return replace_once((HERE/'discard-reader.ps1').read_text('utf-8'),'@READER_SHA@',
                        digest(dest/'keys-read.exe')).encode('ascii')


def reader_args(reader,phase,*,transition=False):
    from pve_witness import SHELL
    need(phase in ('business','exit') or (transition and phase=='control'),'非放弃框或连续收尾阶段')
    # SystemRoot 常为全大写，启动前解析到磁盘实际大小写，仍逐字核对原句柄映像。
    shell = SHELL.resolve(strict=True)
    need(shell==SHELL and not SHELL.is_symlink(),'系统宿主路径改变')
    return [shell,'-NoLogo','-NoProfile','-NonInteractive','-File',reader.with_name('discard-reader.ps1'),phase]


def holder_image():
    # Scoop 的 current 是目录联接，创建命令、原句柄与清单都使用同一实际文件。
    image = Path(sys.executable).resolve(strict=True)
    need(digest(image)=='095bd96a1ed7aa196be8dfd6cee4d72b947e833c3688ae48a263dafd95aac88b',
         '持有者 Python 非本批校验映像')
    return image


def targets(dest):
    host = dest/'discard-reader.ps1'
    need(digest(EXE)==SHA and (dest/'KeyReader.cs').read_bytes()==context_source('shell') and
         host.read_bytes()==host_source(dest),'放弃框探针、读取器或宿主改变')
    return dict(probe=SHA,reader=digest(dest/'keys-read.exe'),reader_source=digest(dest/'KeyReader.cs'),
                reader_host=digest(host),holder=str(holder_image()),holder_sha=digest(holder_image()))


def context_source(key):
    text = discard_reader().decode()
    if key.startswith('shell'):
        text = replace_once(text,'class Reader {','public class Reader {')
        text = replace_once(text,'static int Main','public static int Main')
    if key.endswith(('root','shape')):
        text = replace_once(text,'var start=Focus();','var start="diagnostic";')
        text = replace_once(text,'Identity();var root=E.FromHandle(hwnd);',
            'Identity();var root=E.FromHandle(hwnd);Check(root.Current.AutomationId=="QApplication.discardChangesDialog" && root.Current.ClassName=="QMessageBox");')
    if key.endswith('shape'):
        # 仅对照属性选择，不能作为动作证据。先查原根再采集，结束仍核同一焦点。
        fields = (HERE/'Node.cs').read_text('utf8').split('Fields = {',1)[1].split('};',1)[0]
        fields = fields.replace('E.IsPasswordProperty,','E.IsPasswordProperty,E.IsTextPatternAvailableProperty,')
        text = text[:text.index('fields=new[]')]+'fields=new[]{'+fields+'};\n    '+text[text.index('static List<'):]
    return text.encode()


def sample_artifacts():
    for k in CASES:
        need((BIN/k/'KeyReader.cs').read_bytes()==context_source(k),'对照源码变化')
    return dict(probe=digest(EXE),shell_script=digest(HERE/'discard-host.ps1'),readers={k:digest(BIN/k/'keys-read.exe') for k in CASES})


def plan(owner,issued):
    need(FOLDER.resolve()==FOLDER and FOLDER.is_dir() and not SLOT.exists(),'采样路径异常或已消费')
    return dict(owner=owner,issued=issued,argv=[str(EXE),'--sample-discard'],slot=str(SLOT),
                artifacts=sample_artifacts(),sources={p.name:digest(p) for p in HERE.glob('*.py')})


def execute(sha):
    audit,prepare,active,native,api = load_checks()
    path = PLAN
    need(digest(path)==sha,'采样计划改变')
    permit = audit.read(path)
    need(os.environ['PI_MODEL']=='gpt-6.2-sol' and os.environ['PI_REASONING_LEVEL']=='high' and
         os.environ['PI_SESSION_ID']!=permit['owner'] and audit.eq(plan(permit['owner'],permit['issued']),permit)
         and 0<time.perf_counter_ns()-permit['issued']<300_000_000_000,'非核准采样者或已超时')
    stamp = idle(active)
    job = bind_job()
    record = dict(session=os.environ['PI_SESSION_ID'],input_stamp=stamp,plan=sha,passed=False)
    with ExitStack() as stack:
        # 准备夹具会启动 Git 子进程，先挂作业端口才能与累计数对账。
        events = JobEvents(stack,job)
        qt = prepare(SLOT,'windows')
        events.drain()
        env = simple_env(SLOT)
        env.update(QT_QPA_PLATFORM='windows',QT_PLUGIN_PATH=qt['QT_PLUGIN_PATH'],
                   PATH=qt['PATH'].split(os.pathsep)[0]+os.pathsep+env['PATH'])
        for k in CASES:
            lock_file(stack,BIN/k/'keys-read.exe',permit['artifacts']['readers'][k])
        for file,h in [(EXE,SHA),(SLOT/'A.PCB',audit.BOARD_SHA)]:
            lock_file(stack,file,h)
        log = stack.enter_context((SLOT/'target.log').open('xb'))
        try:
            need(idle(active)==stamp,'输入变化')
            with sp.Popen(permit['argv'],env=env,cwd=SLOT,stdin=sp.DEVNULL,stdout=log,stderr=log,
                          creationflags=sp.CREATE_NO_WINDOW) as target:
                try:
                    ident = record['target'] = api.inspect(target)
                    need(ident['image']==str(EXE),'采样目标映像改变')
                    end = time.monotonic()+7
                    while True:
                        need(time.monotonic()<end and target.poll() is None,'未见首框就绪')
                        lines = rows(SLOT)
                        if lines and lines[-1]['ready']:
                            break
                        time.sleep(.025)
                    qt = lines[-1]
                    h = int(qt['other'])
                    need(qt['mode']=='sample-discard' and qt['phase']=='business' and qt['valid'] and
                         qt['focus']=='cancel' and qt['pid']==target.pid and h>0,'不是专用只读首框')
                    for key in CASES:
                        reader = BIN/key/'keys-read.exe'
                        argv = [reader,'business','batch']
                        if key.startswith('shell'):
                            from pve_witness import SHELL
                            argv = [SHELL,'-NoLogo','-NoProfile','-NonInteractive','-File',HERE/'discard-host.ps1',key]
                        with sp.Popen(argv,env=simple_env(SLOT),cwd=SLOT,stdin=sp.PIPE,
                                      stdout=sp.PIPE,stderr=sp.PIPE,bufsize=0,creationflags=sp.CREATE_NO_WINDOW) as helper:
                            try:
                                record[key] = api.inspect(helper)
                                preload(helper,'business')
                                active(2)
                                win = record['window'] = native.window(h)
                                need(input_stamp()==stamp and native.foreground()==native.focus(h)==h and
                                     win['owner']==int(qt['main']) and win['pid']==target.pid and win['enabled'] and
                                     win['visible'] and win['title']=='放弃工作副本更改？','采样前守卫变化')
                                raw,err = helper.communicate(f"business:{target.pid}:{ident['birth']}:{h}\n".encode(),timeout=4)
                                save(SLOT/(key+'.raw'),raw)
                                save(SLOT/(key+'.stderr'),err)
                                record[key+'_wait'] = helper.returncode
                                need(not err and not helper.returncode and native.foreground()==native.focus(h)==h and
                                     native.window(h)==win and api.inspect(target)==ident and input_stamp()==stamp,'采样失败')
                            finally:
                                if helper.poll() is None:
                                    helper.stdin.close()
                                    helper.wait(5)
                finally:
                    record['target_wait'] = target.wait(52)
            events.collect(record)
            counts = event_counts(events.events,record['job_children'],record['job_owner'])
            need(not record['job_terminated'] and record['job_active']==1 and
                 counts.get(target.pid)==1 and all(counts.get(record[k]['pid'])==1 for k in CASES),'采样作业事件不完整')
            need(not record['target_wait'] and digest(SLOT/'A.PCB')==audit.BOARD_SHA and input_stamp()==stamp and
                 count_processes(job)==1,'采样收尾异常')
            record['passed'] = True
        finally:
            record['remaining'] = count_processes(job)-1
            save(SLOT/'audit.json',record)
            print(record['session'],record['passed'],record['remaining'])


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--project-pve',action='store_true')
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument('--reserve',action='store_true')
    group.add_argument('--plan-hash')
    args = parser.parse_args()
    check_machine(args.project_pve)
    if args.reserve:
        for k in CASES:
            if not (BIN/k/'keys-read.exe').exists():
                (BIN/k).mkdir(parents=True,exist_ok=True)
                compile_reader(BIN/k,os.environ,keys_source=context_source(k))
        idle(load_checks()[2])
        file = PLAN
        save(file,plan(os.environ['PI_SESSION_ID'],time.perf_counter_ns()))
        print(digest(file))
    else:
        execute(args.plan_hash)

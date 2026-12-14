"""只取一次合成 A 重读首框的独立批量树，等待探针自行取消；没有提供方、动作或续行。"""
import argparse
from contextlib import ExitStack
import os
import subprocess as sp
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
SLOT = FOLDER/'sample-compat'
PLAN = FOLDER/'sample-compat-plan.json'
MANIFEST = HERE/'discard-reader.manifest'
BIN = FOLDER/'compat'
READER = BIN/'keys-read.exe'


def discard_reader():
    return replace_once(reader_source(EXE,SHA,keys=True).decode(),'{"main","menu","x"}',
                        '{"business","exit"}').encode()


def targets(dest):
    need(digest(EXE)==SHA and (dest/'KeyReader.cs').read_bytes()==discard_reader(),'放弃框探针或读取器改变')
    return dict(probe=SHA,reader=digest(dest/'keys-read.exe'),reader_source=digest(dest/'KeyReader.cs'),
                reader_manifest=digest(MANIFEST))


def plan(owner,issued):
    need(FOLDER.resolve()==FOLDER and FOLDER.is_dir() and not SLOT.exists(),'采样路径异常或已消费')
    return dict(owner=owner,issued=issued,argv=[str(EXE),'--sample-discard'],slot=str(SLOT),
                artifacts=targets(BIN),sources={p.name:digest(p) for p in HERE.glob('*.py')})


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
        for file,h in [(EXE,SHA),(READER,permit['artifacts']['reader']),(SLOT/'A.PCB',audit.BOARD_SHA)]:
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
                    with sp.Popen([READER,'business','batch'],env=simple_env(SLOT),cwd=SLOT,stdin=sp.PIPE,
                                  stdout=sp.PIPE,stderr=sp.PIPE,bufsize=0,creationflags=sp.CREATE_NO_WINDOW) as helper:
                        try:
                            record['reader'] = api.inspect(helper)
                            preload(helper,'business')
                            active(2)
                            win = record['window'] = native.window(h)
                            need(input_stamp()==stamp and native.foreground()==native.focus(h)==h and
                                 win['owner']==int(qt['main']) and win['pid']==target.pid and win['enabled'] and
                                 win['visible'] and win['title']=='放弃工作副本更改？','采样前守卫变化')
                            raw,err = helper.communicate(f"business:{target.pid}:{ident['birth']}:{h}\n".encode(),timeout=4)
                            save(SLOT/'reader.raw',raw)
                            save(SLOT/'reader.stderr',err)
                            record['reader_wait'] = helper.returncode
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
                 counts.get(target.pid)==counts.get(helper.pid)==1,'采样作业事件不完整')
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
        if not READER.exists():
            BIN.mkdir()
            compile_reader(BIN,os.environ,keys_source=discard_reader(),manifest=MANIFEST)
        idle(load_checks()[2])
        file = PLAN
        save(file,plan(os.environ['PI_SESSION_ID'],time.perf_counter_ns()))
        print(digest(file))
    else:
        execute(args.plan_hash)

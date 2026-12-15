"""外层移交的实际无窗联测。只允许固定核验端；不能打开业务窗口或请求读图。"""
import argparse
import ctypes as ct
from ctypes import wintypes as w
from pathlib import Path
import sys
import time
from uuid import uuid4

SELF=Path(__file__).resolve()
sys.path.insert(0,str(SELF.parent))
from h2_operator_chain import begin, check_holder, enter, folder, limits, verify_outer, watch
from h2_owner import Holder, hold_console
from h2_ownership import create, load, receive_parent, remaining, same, settlement, validate_clock
from h2_entry_check import (API, BASE, CHECK, MODE, OUT, PIN, PYTHON, VERSION, checker_args, compact, environment,
                            message, ticket, verify)
from h2_candidate import parse, pinned, read, require, sha
from h2_late_build import save
from p1_port import witness_member
from pve_build import check_machine
from pve_probe import lock_file
from read_route import tick

CASES={'normal':0,'birth':8}


def request(name,case,start):
    require(name.startswith('check-') and case in CASES,'非外层核验请求')
    manifest=parse(pinned(BASE/'manifest.json',PIN))
    scripts={p.name:sha(read(p).replace(b'\r\n',b'\n')) for p in
             (SELF,SELF.with_name('h2_operator_chain.py'),SELF.with_name('h2_ownership.py'))}
    return dict(scope='operator-no-window',name=name,case=case,start=start,dispatch_allowed=False,
                image=manifest['artifacts'][CHECK][1],pin=PIN,scripts=scripts)


def holder_args(name):
    return [str(PYTHON),'-X','utf8','-I','-S','-B',str(SELF),'holder','--project-pve','--run',name]


class Probe(Holder):
    def run(self,stack):
        r=self.request
        lock_file(stack,OUT/CHECK,r['image'])
        plan=ticket(self.slot,'positive',API.current_identity(),r['start'],r['image'])
        save(self.slot/'entry.json',compact(plan))
        console=None
        def send(proc,link):
            nonlocal console
            self.check_owner()
            require(ct.windll.kernel32.WaitForSingleObject(w.HANDLE(int(proc._handle)),100)==258,'核验端提前退出')
            console=hold_console(stack,self.observer.job,proc.pid,self.record)
            witness_member(self.record,self.observer.job,'target',link['child'])
            return message(plan,r['case'],link['child'],link['inherited'])
        code=create(self.slot,'target',checker_args(),r,environment(self.slot),self.deadline,send)
        if console:
            status=w.DWORD()
            require(ct.windll.kernel32.WaitForSingleObject(console,1000)==0 and
                    ct.windll.kernel32.GetExitCodeProcess(console,ct.byref(status)) and status.value==0,'控制台未正常退出')
            self.record['console']['wait']=status.value
        return code


def review(r):
    slot=folder(r['name'])
    expected=CASES[r['case']]
    outer,end=verify_outer(r,expected)
    h=load(slot/'holder-created.json')
    check_holder(r,h)
    record,summary=settlement(slot,r,'holder',holder_args(slot.name),checker_args(),limits(r)[1],expected,MODE)
    require(load(slot/'holder-exit.json')['end']<=end['end'] and record['job_children']==1+int('console' in record)
            and (slot/'entry-consumed.json').exists()==(expected==0) and not (slot/'pulse.jsonl').exists() and
            not (slot/'events.jsonl').exists() and not read(slot/'watch.log'),'无窗证据集合或等待顺序异常')
    return dict(summary,case=r['case'],watcher=outer['owner']['pid'],outer_wait=end['original_wait'],
                outer_ms=(end['end']-r['start'])/10000)


def run(action,name):
    validate_clock()
    if action in CASES:
        verify(VERSION,PIN)
        r=request('check-'+uuid4().hex,action,tick())
        print('外层无窗核验：',r['name'],action,flush=True)
        begin(r)
        while not (folder(r['name'])/'end.json').exists():
            remaining(r['start'],limits(r)[1])
            time.sleep(.03)
        print(review(r))
        return 0
    require(name and name.startswith('check-'),'仅接收原无窗核验槽')
    slot=folder(name)
    r=load(slot/'request.json')
    require(same(r,request(name,r['case'],r['start'])),'无窗来源变化')
    if action=='review':
        print(review(r))
        return 0
    if action=='watch':
        return watch(r)
    if action=='outer':
        enter(r,'outer')
        return create(slot,'holder',holder_args(name),r,None,limits(r)[1],lambda proc,h:compact(h))
    parent=receive_parent(slot,'holder',holder_args(name),r)
    check_holder(r,parent)
    return Probe(slot,r,parent,limits(r)[1]).execute()


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action',choices=(*CASES,'review','watch','outer','holder'))
    parser.add_argument('--project-pve',required=True,action='store_true')
    parser.add_argument('--run')
    a=parser.parse_args()
    require((a.action in CASES)==(a.run is None),'新旧核验槽混用')
    if a.action in CASES or a.action=='review':
        check_machine(a.project_pve)
    sys.exit(run(a.action,a.run))

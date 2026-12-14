"""仅测试原流、槽外计划、合成四阶段与拒绝条件，不调用现场。"""
from copy import deepcopy
import ctypes as ct
from ctypes import wintypes as w
import json
import os
from pathlib import Path
import subprocess as sp
import sys
import tempfile
import time
import unittest
from unittest.mock import Mock,patch
from uuid import uuid4

import p1_plan as plans
from p1_live import Owner,bind_policy,check_witness,idle_stamp,run
from p1_port import Port,correlation,drain,pending,witness_member
from read_main import finish_observation,load_checks


class Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.audit = load_checks()[0]

    def test_build(self):
        self.assertEqual(len(plans.preflight()['slot']),301)
        with patch.dict(os.environ,PI_MODEL='not-approved'),self.assertRaises(ValueError):
            run('bad','bad')

    def test_plan(self):
        with tempfile.TemporaryDirectory(dir=plans.BASE) as tmp,patch.object(plans,'BASE',Path(tmp)):
            name = 'ex030-'+uuid4().hex
            permit = plans.plan(name,'offline',time.perf_counter_ns())
            file = Path(tmp)/(name+'.plan.json')
            plans.save(file,permit)
            sha = plans.digest(file)
            with patch.dict(os.environ,PI_SESSION_ID='worker'):
                self.assertEqual(plans.load_plan(name,sha),permit)
                with self.assertRaises(ValueError):
                    plans.load_plan(name,'0'*64)
                with patch.object(time,'perf_counter_ns',return_value=permit['issued']+300_000_000_000):
                    with self.assertRaises(ValueError):
                        plans.load_plan(name,sha)
            with patch.dict(os.environ,PI_SESSION_ID='offline'),self.assertRaises(ValueError):
                plans.load_plan(name,sha)
            plans.save(Path(tmp)/(name+'.refused.json'),{'consumed':False})
            with self.assertRaisesRegex(ValueError,'本计划已拒绝'):
                plans.load_plan(name,sha)
            with self.assertRaises(FileExistsError):
                plans.save(file,permit)
            with self.assertRaises(ValueError):
                plans.plan('../escape','offline',1)
            ready = dict(pid=99,runtimeId='abcd123',endpoint=r'\\.\pipe\orca-99-abcd')
            policy = bind_policy(permit,sha,ready,'1'*64,permit['artifacts'])
            self.audit.validate_policy(policy)
            for changed,files in [(dict(ready,pid=98),permit['artifacts']),(ready,{})]:
                with self.assertRaises(ValueError):
                    bind_policy(permit,sha,changed,'1'*64,files)

    def test_raw(self):
        import replay
        policy,head,qt,cases,end = replay.valid_case()
        session = self.audit.Run(policy,head,qt,allow_synthetic=True)
        for n,(record,blobs) in enumerate(cases):
            original = json.loads(blobs['runtime.raw'])
            ready = dict(pid=head['runtime']['pid'],runtimeId=head['runtime_id'],endpoint=head['endpoint'])
            ids = dict(providerPid=head['provider']['pid'],cliPid=record['cli']['pid'],readerPid=record['reader']['pid'])
            joined = correlation(head['run'],ready,ids,json.loads(blobs['cli.raw']),blobs['provider-request.raw'],
                                 blobs['provider.raw'],original['qpc'],self.audit.digest)
            self.assertEqual(joined,original)
            replay.execute(session,n,(record,blobs))
        self.assertFalse(session.close(end)['dispatch_allowed'])

    def test_failed_stage(self):
        import review_p1
        with tempfile.TemporaryDirectory(dir=plans.BASE) as tmp,patch.object(review_p1,'BASE',Path(tmp)):
            name = 'ex030-'+uuid4().hex
            path = Path(tmp)/(name+'.plan.json')
            plans.save(path,{'run':name})
            with self.assertRaisesRegex(ValueError,'非原计划'):
                review_p1.review(name,'0'*64)

    def test_notification_cycles(self):
        from pve_witness import check_events,event_counts
        events = [(6,99,1),(6,2,2),(6,3,3),(7,2,4),(6,2,5),(7,3,6),(7,2,7)]
        self.assertEqual(event_counts(events,3,99),{2:2,3:1})
        with self.assertRaisesRegex(ValueError,'进程号复用'):
            check_events(events,3,{2,3},99)
        for bad in [events[:-1],events+[(7,2,8)],events+[(6,99,8)],events[:3]+events[4:],
                    events[:-1]+[(8,2,7)],events[:-1]+[(7,2,1)],events[:-1]+[(7,True,7)]]:
            with self.subTest(bad=bad),self.assertRaises(ValueError):
                event_counts(bad,3,99)
        with self.assertRaises(ValueError):
            event_counts(events,2,99)
        for total,owner in [(3.0,99),(3,True),(True,99)]:
            with self.assertRaises(ValueError):
                event_counts(events,total,owner)

    def witness(self):
        import replay
        policy,head,qt,cases,end = replay.valid_case()
        session = self.audit.Run(policy,head,qt,allow_synthetic=True)
        roles = {'target':head['target']}
        stages = []
        for n,(item,blobs) in enumerate(cases):
            replay.execute(session,n,(item,blobs))
            stages.append(item)
            for k in ('cli','reader'):
                roles[plans.STAGES[n]+'.'+k] = item[k]
        members = {k:[item[f] for f in ('pid','birth','handle')] for k,item in roles.items()}
        ids = {k:dict(pid=head[k]['pid'],birth=head[k]['birth'],image=head[k]['sha256']) for k in ('provider','runtime')}
        ids['sidecar'] = dict(pid=77,birth=777)
        # 第一段辅助进程已退出，下一段同号属于主窗 CLI。
        launcher = dict(pid=roles['main.cli']['pid'],birth=555)
        pids = [launcher['pid'],*(v['pid'] for v in ids.values()),*(v[0] for v in members.values())]
        events = [(6,99,0)]+[(code,pid,i) for i,pid in enumerate(pids,1) for code in (6,7)]
        stamp = end['provider']['at']
        end['provider'].update(witness_wait=0,witness_at=stamp)
        closed = dict(code=0,exited=stamp//100-1,closed=stamp//100)
        proof = dict(owner=99,identities=deepcopy(ids),cli=launcher,origin=replay.stamp(replay.BASE))
        target = dict(head['target'])
        del target['sha256']
        record = dict(job_events=events,job_owner=99,job_children=len(pids),job_active=1,job_terminated=0,
                      identities=ids,launcher=launcher,members=members,input_stamp=head['input_stamp'],end_input=head['input_stamp'],
                      target=target,
                      cli_wait=0,server_exit=0,target_wait=0,runtime_wait=0,sidecar_wait=0,provider_wait=0,
                      children_wait_ns=stamp,target_wait_ns=stamp,runtime_wait_ns=stamp)
        return session,(record,head,proof,end,closed,stages)

    def test_original_job_member(self):
        api = ct.WinDLL('kernel32',use_last_error=True)
        api.CreateJobObjectW.restype = w.HANDLE
        job = api.CreateJobObjectW(None,None)
        self.assertTrue(job)
        self.addCleanup(api.CloseHandle,w.HANDLE(job))
        record = {}
        with sp.Popen([sys.executable,'-B','-c','input()'],stdin=sp.PIPE,creationflags=sp.CREATE_NO_WINDOW) as child:
            ident = load_checks()[-1].inspect(child)
            with self.assertRaises(ValueError):
                witness_member(record,job,'reader',ident)
            self.assertTrue(api.AssignProcessToJobObject(w.HANDLE(job),w.HANDLE(ident['handle'])))
            witness_member(record,job,'reader',ident)
            with self.assertRaises(ValueError):
                witness_member(record,job,'reader',ident)
            child.communicate(b'1\n',timeout=5)
            self.assertEqual(child.returncode,0)
        self.assertEqual(record['members']['reader'],[child.pid,ident['birth'],ident['handle']])

    def test_witness(self):
        session,args = self.witness()
        check_witness(*args)
        self.assertFalse(session.close(args[3])['dispatch_allowed'])
        for change in ('少一段','重用身份','原句柄','路由出生时间','结束输入','等待','原创建者','时序','活动','强退'):
            record,head,proof,end,closed,stages = case = deepcopy(args)
            if change=='少一段':
                del record['job_events'][1:3]
                record['job_children'] -= 1
            elif change=='重用身份':
                record['launcher']['birth'] = stages[0]['cli']['birth']
            elif change=='原句柄':
                record['members']['menu.reader'][2] += 1
            elif change=='路由出生时间':
                head['runtime']['birth'] += 1
            elif change=='结束输入':
                end['input_stamp'] += 1
            elif change=='等待':
                record['runtime_wait_ns'] += 1
            elif change=='原创建者':
                closed['closed'] -= 1
            elif change=='时序':
                closed['exited'] = stages[-1]['t']['simulated'][2]
            elif change=='活动':
                record['job_active'] += 1
            else:
                record['job_terminated'] += 1
            with self.subTest(change=change),self.assertRaises(ValueError):
                check_witness(*case)

    def test_retained_before_refusal(self):
        import capture
        session,(record,head,proof,end,closed,stages) = self.witness()
        with tempfile.TemporaryDirectory(dir=plans.BASE) as tmp:
            owner = object.__new__(Owner)
            owner.session,owner.audit = session,self.audit
            owner.root = owner.slot = Path(tmp)
            owner.clock,owner.origin = capture.Clock(),proof['origin']
            owner.clock.hz = head['qpc_hz']
            folder = owner.root/'trace'
            folder.mkdir()
            born = dict(started=1,created=2,providerPid=head['provider']['pid'],sidecarPid=77)
            plans.save(folder/'provider-start.json',born)
            plans.save(folder/'provider.stderr',b'')
            plans.save(folder/'provider-exit.json',dict(born,code=0,signal=None,closed=closed['closed'],frames=5))
            plans.save(owner.slot/'routing.raw',proof)
            for name,item in zip(plans.STAGES,stages):
                plans.save(owner.slot/(name+'.json'),item)
            with patch('p1_live.input_stamp',return_value=head['input_stamp']):
                missing = dict(record)
                del missing['runtime_wait_ns']
                owner.retain_exit(missing)
                self.assertFalse((owner.slot/'exit.json').exists())
                observer = Mock()
                observer.worker.is_alive.return_value = False
                observer.finish.side_effect = ValueError('作业观察失败')
                owner.complete = True
                with self.assertRaisesRegex(ValueError,'作业观察失败'):
                    finish_observation(observer,record,owner)
                observer.events.collect.assert_called_once_with(record)
                with self.assertRaises(FileExistsError):
                    owner.retain_exit(record)
            with self.assertRaises(FileNotFoundError):
                owner.finish(record)
            plans.save(folder/'provider-terminated.json',dict(born,code=0,signal=None,exited=closed['exited']))
            record['job_children'] -= 1
            with self.assertRaisesRegex(ValueError,'累计数'):
                owner.finish(record)
            self.assertEqual(self.audit.read(owner.slot/'exit.json'),end)
            self.assertFalse((owner.slot/'audit.json').exists())

    def test_idle(self):
        for now,last in [(10,11),(100,100),(15999,1000),(0x80000000,0)]:
            with self.assertRaises(ValueError):
                idle_stamp(now,last)
        self.assertEqual(idle_stamp(16000,1000),1000)
        self.assertEqual(idle_stamp(5000,0xffffffff-10000),0xffffffff-10000)

    def test_no_repeat(self):
        port = object.__new__(Port)
        port.sent = True
        with self.assertRaises(ValueError):
            port.pair(None,None,None)

    def test_drain(self):
        for late in (False,True):
            info,blobs,marks = {},{},[]
            def remaining():
                if late:
                    raise ValueError('超时')
                return 2_000_000_000
            with sp.Popen([sys.executable,'-B','-c','import sys;print(123);print(456,file=sys.stderr)'],
                          stdout=sp.PIPE,stderr=sp.PIPE,bufsize=0,creationflags=sp.CREATE_NO_WINDOW) as proc:
                if late:
                    with self.assertRaises(ValueError):
                        drain(proc,'cli',marks.append,remaining,blobs,info)
                else:
                    drain(proc,'cli',marks.append,remaining,blobs,info)
            self.assertEqual((info['timeout'],info['wait']),(late,0))
            self.assertEqual(blobs['cli.raw'].strip(),b'123')
            self.assertEqual(blobs['cli.stderr'].strip(),b'456')
            self.assertEqual('cli_complete' in marks,not late)
            self.assertLess(marks.index('cli_first'),marks.index('cli_stdout_eof'))

    def test_stderr(self):
        read,write = os.pipe()
        with os.fdopen(read,'rb') as stream,os.fdopen(write,'wb',buffering=0) as out:
            self.assertEqual(pending(stream),b'')
            out.write(b'evidence')
            self.assertEqual(pending(stream),b'evidence')
            self.assertEqual(pending(stream),b'')


if __name__=='__main__':
    unittest.main()

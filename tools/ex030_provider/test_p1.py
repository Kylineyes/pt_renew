"""仅测试原流、槽外计划、合成四阶段与拒绝条件，不调用现场。"""
import json
import os
from pathlib import Path
import subprocess as sp
import sys
import tempfile
import time
import unittest
from unittest.mock import patch
from uuid import uuid4

import p1_plan as plans
from p1_live import bind_policy,idle_stamp,run
from p1_port import Port,correlation,drain,pending
from read_main import load_checks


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
        from review_p1 import event_cycles
        from pve_witness import check_events
        events = [(6,99,1),(6,2,2),(6,3,3),(7,2,4),(6,2,5),(7,3,6),(7,2,7)]
        self.assertEqual(event_cycles(events,3,99),{2:2})
        with self.assertRaisesRegex(ValueError,'进程号复用'):
            check_events(events,3,{2,3},99)
        for bad in [events[:-1],events+[(7,2,8)],events+[(6,99,8)],events[:3]+events[4:],
                    events[:-1]+[(8,2,7)],events[:-1]+[(7,2,1)],events[:-1]+[(7,True,7)]]:
            with self.subTest(bad=bad),self.assertRaises(ValueError):
                event_cycles(bad,3,99)
        with self.assertRaises(ValueError):
            event_cycles(events,2,99)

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

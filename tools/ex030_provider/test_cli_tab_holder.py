"""复核显示前中止原件；可见分支只用模拟时钟和虚拟端口，不查询桌面。"""
from contextlib import ExitStack
from copy import deepcopy
import os
import subprocess
from pathlib import Path
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import cli_tab_holder as holder
import test_cli_tab_entry as entry
from guest_runtime import inventory
from h2_candidate import parse, read, sha
from h2_entry_check import compact

SLOT = holder.location('probe-2')
PIN = 'a7dea86bab6179a59941f2ff43ca82a348fa8a7b2619fa4c410a7ba39c2669fa'
BUNDLE = '0cc1130f35caa663f3fb053fcf671efb69bb5d0aa4dd472275288507f5745405'
OP = '00000000-0000-0000-0000-000000000001'
COORD = '00000000-0000-0000-0000-000000000002'
NAME = 'run-'+'0'*32


def original(case):
    req = parse(read(SLOT/(case+'-request.json')))
    parent = parse(read(SLOT/(case+'-created.json')))['child']
    folder = SLOT/('desktop-'+req['nonce'])
    return folder,req,parent,parse(read(folder/'joint.json'))


def model_permit(mode, bundle):
    # 非现场目录、虚拟身份和模拟时钟 1～100 纳秒，不可用于现场。
    return dict(task='EX-030-cli-tab',run=NAME,mode=mode,materials=sha(compact(bundle)),operator=OP,
                coordinator=COORD,issued_ns=1,until_ns=100,idle_confirmed=True)


class Stop(unittest.TestCase):
    def test_original_waits(self):
        self.assertEqual(sha(compact(inventory(SLOT))),PIN)
        self.assertEqual(sha(compact(holder.materials())),BUNDLE)
        for case,code in holder.DRILLS.items():
            self.assertEqual(holder.review(SLOT,case),dict(case=case,wait=code,query=False))
            folder,req,_,record = original(case)
            self.assertEqual(record['job_children'],10)
            self.assertEqual(record['children']['target']['wait'],code)
            self.assertEqual(parse(read(folder/'entry-consumed.json'))['purpose'],'desktop')
            self.assertEqual([record['children'][s]['wait'] for s in holder.STAGES],[24]*9)
            self.assertIsNone(req['permit'])

    def test_first_probe(self):
        first = holder.location('probe-1')
        self.assertEqual(sha(compact(inventory(first))),
                         '2ad96b510c903eafd20e90367cc88dbef85c90169f48bdf3e14dbb7bed290173')
        prior = subprocess.check_output(['git','show','57433fa:tools/cli_tab_holder.py'],cwd=holder.ROOT)
        bundle = holder.materials()
        bundle['scripts']['cli_tab_holder.py'] = sha(prior)
        self.assertEqual(sha(compact(bundle)),'831b0fb53d126b9858c66305f22e8fc407d27b61951d2e7e1d327bd01baa2f0e')
        with patch.object(holder,'materials',return_value=bundle):
            for case,code in holder.DRILLS.items():
                self.assertEqual(holder.review(first,case),dict(case=case,wait=code,query=False))

    def test_no_substitution(self):
        folder,req,parent,record = original('wrong-use')
        for name,key,value in [('tab','request','1'),('tab','wait',0),('settled','image','0'*64),
                               ('target','confirmation','show:'+record['children']['target']['packet']),
                               ('target','forced',True),('target','wait_object',0),('target','wait_handle',0)]:
            changed = deepcopy(record)
            changed['children'][name][key] = value
            with self.subTest(key=key),self.assertRaises(ValueError):
                holder.stopped(folder,req,parent,changed)
        with self.assertRaises(ValueError):
            holder.stopped(original('timeout')[0],req,parent,record)

    def test_mixed_purpose(self):
        _,req,_,_ = original('disconnect')
        for fields in [dict(permit='0'*64),dict(input=1),dict(operator=OP),dict(nonce=''),dict(slot=NAME)]:
            with self.subTest(fields=fields),self.assertRaises(ValueError):
                holder.validate_request({**req,**fields},SLOT,'disconnect',req['materials'])
        with patch.object(holder,'active',side_effect=AssertionError),patch.object(holder.owner,'create',side_effect=AssertionError):
            for args in [['probe',NAME],['--project-pve-live','probe-1','menu','0'*64],['holder',NAME,'other'],
                         ['--project-pve-live',NAME,'menu'],['audit','../probe-1']]:
                with self.subTest(args=args),self.assertRaises(ValueError):
                    holder.main(args)

    def test_external_binding(self):
        bundle = dict(model=True)
        data = model_permit('net',bundle)
        def check(value, now=50, pin=None):
            raw = compact(value)
            return holder.validate_permit(raw,pin or sha(raw),NAME,'net',bundle,now,OP)
        self.assertEqual(check(data),data)
        for change in [dict(coordinator=OP),dict(operator=COORD),dict(run=NAME+'1'),dict(mode='menu'),
                       dict(materials='0'*64),dict(idle_confirmed=1),dict(idle_confirmed=False),dict(extra=True),
                       dict(task='H2'),dict(issued_ns=True),dict(until_ns=120_000_000_002)]:
            with self.subTest(change=change),self.assertRaises(ValueError):
                check({**data,**change})
        for now in (0,100,101):
            with self.assertRaises(ValueError):
                check(data,now)
        with self.assertRaises(ValueError):
            check(data,pin='0'*64)


class EntryOrder(unittest.TestCase):
    def test_owner_before_collection(self):
        # 从持有者的空记录开始；只模拟原管道，在采样入口执行真实回执校验。无 Win32 / UIA 调用。
        with tempfile.TemporaryDirectory(dir=holder.BASE) as tmp,ExitStack() as stack:
            folder = Path(tmp)/entry.MODEL
            folder.mkdir()
            record = dict(children={},owner_birth=12,query=False)
            launch = dict(child=dict(pid=os.getpid(),birth=12),owner={},inherited=8)
            req = dict(nonce='0'*32,case='menu',start=1,input=7,permit='model',
                       materials=dict(cohort=dict(target='qt',reader='read')))
            writes = []
            def prepare(group,job,folder,env,image,logs):
                readers = {}
                for pid,name in enumerate(holder.STAGES,1):
                    logs[name] = dict(pid=pid,session=2,image='read')
                    readers[name] = SimpleNamespace(log=logs[name],proc=SimpleNamespace(poll=lambda:None))
                return readers
            def child(group,job,folder,tag,image,args,env,logs):
                logs[tag] = dict(args=args,pid=10,birth=23,image='qt',session=2)
                def receive(deadline):
                    raw = writes[0].removesuffix(b'\n')
                    (folder/'entry-consumed.json').write_bytes(raw)
                    return b'consumed:'+sha(raw).encode()
                return SimpleNamespace(log=logs[tag],send=writes.append,receive=receive,proc=SimpleNamespace(_handle=1))
            def collect(target,readers,folder,record,cohort):
                self.assertEqual(record['job_owner'],os.getpid())
                self.assertNotIn('job_events',record)
                self.assertEqual(writes[1],b'show:'+holder.audit.check_ticket(folder,record).encode()+b'\n')
                record['query'] = True
            for obj,key,fn in [(holder,'prepare',prepare),(holder,'Child',child),
                               (holder,'GuardedTarget',lambda child,*args:child),(holder,'job_pids',lambda _:set(range(1,11))),
                               (holder.win,'GetCurrentProcess',lambda:1),(holder.win,'DuplicateHandle',lambda *_:55),
                               (holder.owner,'parent_identity',lambda *_:None),(holder,'active',lambda _:None),
                               (holder,'authorize',lambda *_:dict(issued_ns=1,until_ns=100)),(holder,'time_ns',lambda:10),
                               (holder,'input_stamp',lambda:7),(holder,'tick',iter(range(50,60)).__next__),
                               (holder.audit,'collect_samples',collect)]:
                stack.enter_context(patch.object(obj,key,side_effect=fn))
            holder.operate(None,None,folder,{},req,launch,record)
            self.assertTrue(record['query'])
            self.assertEqual(len(writes),2)


class Guards(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        entry.SamplingModel.setUpClass()
        cls.model = entry.SamplingModel()

    def simulate(self,folder,mode,fault=None):
        original_collect = holder.audit.collect_samples
        bundle = dict(model=True,cohort=holder.entry.cohort('v1'))
        permit = compact(model_permit(mode,bundle))
        req = dict(case=mode,operator=OP,slot=NAME,permit=sha(permit),materials=bundle,start=1,input=123)
        (folder.parent/'permit.json').write_bytes(permit)
        (folder.parent/'consumed.json').write_bytes(compact(req))
        def collect(target,readers,root,record,cohort):
            if record['query']:
                # 复用原模型的重复调用反例：直接交给被测端拒绝，不再提取已耗尽的模拟行。
                return original_collect(target,readers,root,record,cohort)
            self.target,self.readers = target,readers
            record.update(show_ns=10,stable=1100)
            for item in record['children'].values():
                item['session'] = 2
            lines = list(target.lines)
            data = parse(lines[0])
            target.lines = iter(lines)
            hwnd,thread = int(data['main']),data['thread']
            identity = dict(image=str(holder.TARGET),**{k:target.log[k] for k in ('pid','birth','handle')})
            def thread_id(window,pid):
                pid._obj.value = identity['pid']
                return thread
            # 首次读取的守卫通过，第二个守卫故障，确认不应送达目标。
            foreground = iter([hwnd,hwnd+1] if fault=='focus' else [hwnd]*18)
            stamps = iter([123,124] if fault=='input' else [123]*18)
            native = SimpleNamespace(load=lambda:SimpleNamespace(GetWindowThreadProcessId=thread_id),
                                     foreground=lambda:next(foreground),focus=lambda window:hwnd)
            wrapper = holder.GuardedTarget.__new__(holder.GuardedTarget)
            wrapper.child,wrapper.req,wrapper.native = target,req,native
            wrapper.launch = dict(inherited=77,owner={})
            wrapper.log,wrapper.finish,wrapper.current = target.log,target.finish,None
            wrapper.log['guards'] = []
            target.proc = object()
            times = [v for n in range(100,1000,100) for v in (n,n+7)]
            if fault=='late':
                times[1] = 100+holder.LIMIT
            with (patch.object(holder,'tick',side_effect=times),patch.object(holder,'active'),
                  patch.object(holder,'input_stamp',side_effect=stamps),patch.object(holder.owner,'parent_identity'),
                  patch.object(holder.owner.API,'inspect',return_value=identity)):
                original_collect(wrapper,readers,root,record,cohort)
        with patch.object(holder.audit,'collect_samples',side_effect=collect):
            record,_ = self.model.simulate(folder,mode)
        return req,record

    def test_interrupt_before_ack(self):
        for fault in ('input','focus','late'):
            with self.subTest(fault=fault),tempfile.TemporaryDirectory(dir=holder.BASE) as tmp:
                folder = Path(tmp)/entry.MODEL
                folder.mkdir()
                with self.assertRaisesRegex(ValueError,'焦点|过期'):
                    self.simulate(folder,'menu',fault)
                self.assertEqual(self.target.sent,[])
                self.assertEqual([len(child.sent) for child in self.readers.values()],[1]+[0]*8)

    def test_full_review(self):
        for mode in holder.MODES:
            with self.subTest(mode=mode),tempfile.TemporaryDirectory(dir=holder.BASE) as tmp:
                folder = Path(tmp)/entry.MODEL
                folder.mkdir()
                req,record = self.simulate(folder,mode)
                self.assertEqual(holder.visible(folder,req,record),[0.001]*9)
                for key,value in [('at',1),('stamp',456),('hwnd',0),('seq',2)]:
                    changed = deepcopy(record)
                    changed['children']['target']['guards'][-1][key] = value
                    with self.assertRaises(ValueError):
                        holder.visible(folder,req,changed)

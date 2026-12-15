"""仅原槽只读复核、隔离文件和内存模型。不启动窗口、目标或运行时。"""
from contextlib import ExitStack
from copy import deepcopy
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import h2_live_gate as gate
import h2_live_owner as live
import h2_ownership as chain
from h2_candidate import parse, read, sha
from h2_channel import FRAMES
from h2_dual import ACTIONS, HZ, READS
from h2_entry_check import PIN, compact
from h2_owner import EVIDENCE, args, check_path, review
from p2_continuation import regular
from read_main import load_checks

RACE='check-f8673a4cc19649fa92f64f0a7772faed'
BIRTH='check-010aa6c4b6444da89b8f47ce8ddd8e6d'
SLOTS={RACE:'a10bac376ec2440dee17c0c75024119fc1965a08d8a0578a59f23bf5c9bcf229',
       BIRTH:'be47aefb46e73301b1a71936fe67127859591303d350fe05460aa9f055af41c5'}
NAME='ex030-'+'0'*32
SESSION='00000000-0000-0000-0000-000000000001'
ISSUER='00000000-0000-0000-0000-000000000002'


class OwnerTest(unittest.TestCase):
    def test_no_window_replay(self):
        for name,pin in SLOTS.items():
            slot=check_path(name)
            self.assertEqual(sha(compact({f.name:sha(read(regular(f))) for f in slot.iterdir()})),pin)
            result=review(name)
            self.assertEqual(result['waits'],[0,0] if name==RACE else [8,8])
            self.assertEqual(result['children'],2)
            self.assertEqual(result['remaining'],0)
            self.assertFalse(result['dispatch_allowed'])
            self.assertEqual(result.get('other_wait'),17 if name==RACE else None)
            self.assertEqual((slot/'entry-consumed.json').exists(),name==RACE)
            self.assertEqual(len(set(result['pids'])),3)

    def test_original_wait_rejected(self):
        slot=check_path(RACE)
        request=chain.load(slot/'request.json')
        role=chain.load(slot/'holder.once')['role']
        original=chain.load(slot/(role+'-exit.json'))
        end=request['start']+40*HZ
        params=slot,role,args(RACE,role),request,end,0
        a,b=chain.verify_wait(*params)
        self.assertEqual(b,original)
        get=chain.load
        for k,v in [('pid',0),('original_wait',False),('original_wait',1),('handle',0),('object',a['object']+1),
                    ('late',True),('end',end),('end',a['created']),('created','0'*64)]:
            def altered(path):
                return dict(original,**{k:v}) if path.name.endswith('-exit.json') else get(path)
            with self.subTest(key=k),patch.object(chain,'load',altered),self.assertRaises(ValueError):
                chain.verify_wait(*params)

    def test_immutable_claim(self):
        with TemporaryDirectory(dir=EVIDENCE) as tmp:
            p=Path(tmp)/'model.once'
            chain.claim(p,dict(id='a'))
            with self.assertRaises(FileExistsError):
                chain.claim(p,dict(id='b'))
            self.assertEqual(chain.load(p),dict(id='a'))
            # 即使首次写入期间失败也不能回收同名机会。
            failed=p.with_name('failed.once')
            with patch.object(chain.os,'fsync',side_effect=OSError),self.assertRaises(OSError):
                chain.claim(failed,dict(id='a'))
            with self.assertRaises(FileExistsError):
                chain.claim(failed,dict(id='a'))

    def test_budget(self):
        chain.validate_clock()
        for seconds in (300,1080,1500):
            start=200*HZ
            end=start+seconds*HZ
            with patch.object(chain,'tick',side_effect=[start-1,start,end-1,end,end+1]):
                with self.assertRaises(ValueError):
                    chain.remaining(start,end)
                self.assertEqual(chain.remaining(start,end),seconds)
                self.assertEqual(chain.remaining(start,end),1/HZ)
                for _ in range(2):
                    with self.assertRaises(ValueError):
                        chain.remaining(start,end)

    def test_disabled(self):
        with patch.object(chain.sp,'Popen',side_effect=AssertionError),patch.object(live,'claim',side_effect=AssertionError):
            for f in (live.launch,live.child,gate.read_authority):
                with self.assertRaisesRegex(ValueError,'未分别核准'):
                    f(NAME)
        for name in (RACE,'../'+NAME,NAME+'0','ex030-'+'A'*32):
            with self.assertRaises(ValueError):
                gate.locations(name)
        with self.assertRaises(ValueError):
            check_path(NAME)
        for a,b in [(None,'a'*64),('a'*64,None),('b'*64,'b'*64),('bad','c'*64)]:
            with patch.multiple(gate,APPROVED_PLAN_SHA=a,APPROVED_GRANT_SHA=b),self.assertRaises(ValueError):
                gate.pins()

    def test_authority_in_memory(self):
        # 仅向纯校验函数注入虚构数据，禁止写入或调用持有者。
        start=400*HZ
        source='a'*64
        plan=dict(name=NAME,scope='h2-external-once',scenario='H2',start=str(start),target=gate.IMAGE,
                  candidate=PIN,runtime=gate.RUNTIME_PIN,operator=SESSION,journal='model',inputs=gate.INPUT_PIN,
                  sources=source,dispatch_allowed=True)
        grant=dict(run=NAME,operator=SESSION,journal='model',model='cyxbmw/gpt-6.2-sol',thinking='high',windows_session=2,
                   idle_confirmed=True,issuer=ISSUER,confirmed=start-1,start=start,stamp=123,prepare_until=start+300*HZ,
                   confirmation=dict(journal='issuer-model'),readiness=dict(scope='model'))
        def check(p,g,at=start):
            raw=compact(p)
            doc=compact(dict(g,plan=sha(raw)))
            with patch.object(gate,'pins',return_value=(sha(raw),sha(doc))),patch('h2_readiness.check_readiness'):
                return gate.validate_documents(NAME,raw,doc,SESSION,'model',source,at)
        request,_=check(plan,grant,start+300*HZ-1)
        self.assertEqual(request['start'],start)
        for t in (start-1,start+300*HZ):
            with self.assertRaises(ValueError):
                check(plan,grant,t)
        for key,value in [('scenario','H1'),('inputs','old'),('sources','other'),('runtime','old'),('candidate','old'),
                          ('target','other'),('operator',ISSUER),('scope','probe'),('dispatch_allowed',1),('old',True)]:
            with self.subTest(key=key),self.assertRaises(ValueError):
                check(dict(plan,**{key:value}),grant)
        for key,value in [('operator',ISSUER),('issuer',SESSION),('confirmed',start+1),('confirmed',start-300*HZ),
                          ('idle_confirmed',1),('windows_session',1),('model','old'),('thinking','low'),('stamp',False),
                          ('prepare_until',start+301*HZ),('journal','other')]:
            with self.subTest(key=key),self.assertRaises(ValueError):
                check(plan,dict(grant,**{key:value}))

    def test_operator(self):
        rows=[dict(type='session',id=SESSION),dict(type='model_change',provider='cyxbmw',modelId='gpt-6.2-sol'),
              dict(type='thinking_level_change',thinkingLevel='high'),
              dict(type='message',message=dict(role='assistant',provider='cyxbmw',model='gpt-6.2-sol',thinkingLevel='high'))]
        raw=b''.join(compact(dict(row,id=row.get('id',str(i))))+b'\n' for i,row in enumerate(rows))
        gate.operator(raw,SESSION)
        for bad in (raw[:-1],raw+raw,raw+compact(dict(rows[1],provider='other'))+b'\n',
                    raw+compact(dict(rows[2],thinkingLevel='low'))+b'\n'):
            with self.assertRaises(ValueError):
                gate.operator(bad,SESSION)

    def test_inputs_and_locks(self):
        entry=parse(read(live.ENTRY/'manifest.json'))
        with TemporaryDirectory(dir=EVIDENCE) as tmp,ExitStack() as stack:
            slot=Path(tmp)
            manifest=live.prepare_inputs(stack,slot,entry)
            self.assertEqual({p.name for p in slot.iterdir()},set(live.NAMES))
            self.assertEqual(len({p.stat().st_ino for p in slot.iterdir()}),4)
            for name in live.NAMES:
                with self.assertRaises(PermissionError):
                    with (slot/name).open('ab'):
                        self.fail('只读占用未生效')
            live.check_inputs(slot,manifest)

    def test_runtime_env(self):
        child=dict(pid=23,image=str(live.EXE),original_handle=True,birth=123456789012345678)
        request=dict(name=NAME,plan='1'*64,image=live.IMAGE,start=10*HZ,binding=gate.binding())
        env=live.runtime_env({},request,child,b'model')
        self.assertEqual(env['EX030_H2_START'],str(request['start']))
        self.assertEqual(env['EX030_H2_ENTRY'],sha(b'model'))
        self.assertEqual(len(env),8)
        for bad in ('EX030_PROBE_ONLY','ex030_chain','EX030_READ'):
            with self.assertRaises(ValueError):
                live.runtime_env({bad:'1'},request,child,b'model')
        with self.assertRaises(ValueError):
            live.runtime_env({},request,dict(child,image='entry-check.exe'),b'model')

    def test_callback(self):
        # 只给回调内存进程替身和临时日志，协调器不进入 begin，不能向系统发送查询。
        with TemporaryDirectory(dir=EVIDENCE) as tmp,ExitStack() as stack:
            slot=Path(tmp)
            trace=slot/'trace'
            trace.mkdir()
            (trace/'provider.stderr').write_bytes(b'')
            (slot/'events.jsonl').write_bytes(b'{"event":"start","thread":33,"qpc":"1"}\n')
            o=object.__new__(live.LiveHolder)
            o.slot=o.root=slot
            o.begin=1
            o.audit=load_checks()[0]
            o.entry={}
            o.stamp=123
            o.api=SimpleNamespace(inspect=lambda p:dict(pid=23,birth=321))
            o.request=dict(start=1,plan='a'*64)
            o.grant=dict(operator=SESSION,journal='model')
            o.prepare_guard=lambda:None
            o.record=dict(caps=True,private_acl=True,command_chain=True,target=dict(pid=77,birth=123456789012345678),
                          identities=dict(runtime=dict(pid=23,birth=321),provider=dict(pid=24),sidecar=dict(pid=25)))
            handles={k:SimpleNamespace(value=v) for k,v in [('provider',24),('sidecar',25)]}
            for name,value in [('pending',b'profile'),('fresh_profile',True),('handshake',None)]:
                stack.enter_context(patch.object(live,name,return_value=value))
            stack.enter_context(patch.object(live.ct.windll.kernel32,'GetProcessId',side_effect=lambda h:h.value))
            stack.enter_context(patch.object(chain.sp,'Popen',side_effect=AssertionError))
            run=stack.enter_context(patch.object(live,'cycle',return_value=dict(waits_pending=True)))
            o.observe(SimpleNamespace(stderr=None),handles,dict(pid=23,runtimeId='test'),{},b'')
            flow=run.call_args.args[0]
            self.assertEqual(flow.ctx.thread,33)
            self.assertEqual(flow.ctx.runtime,'test')
            self.assertFalse(flow.admitted)
            self.assertTrue(o.record['cycle']['waits_pending'])
            self.assertNotIn('cycle',chain.load(slot/'routing.json'))

    def test_exit_clock(self):
        start=HZ
        request=dict(start=start)
        provider=dict(started=start+3,created=start+4,exited=start+46*HZ,closed=start+47*HZ)
        def hello(at):
            return dict(runtime_received=start+3,provider_sent=start+4,provider_received=at)
        times={str(n):start+n*HZ for n in ACTIONS}
        record=dict(handshake_qpc=hello(start+5),cycle=dict(issued=times),collected=start+51*HZ,
                    runtime_start_ns=(start+2)*100,runtime_wait_ns=(start+48*HZ)*100,children_wait_ns=(start+49*HZ)*100)
        def verify(data,life=provider):
            live.verify_clock(data,request,start+1,start+50*HZ,life)
        verify(record)
        for key,value in [('collected',start+1500*HZ),('runtime_start_ns',(start+3)*100+1),
                          ('children_wait_ns',(start+50*HZ)*100+1),('handshake_qpc',hello(start+300*HZ)),
                          ('cycle',dict(issued=dict(times,**{'5':times['3']})))]:
            with self.subTest(key=key),self.assertRaises(ValueError):
                verify(dict(record,**{key:value}))
        verify(record,dict(provider,exited=times['26']+41_000_000))
        with self.assertRaises(ValueError):
            verify(record,dict(provider,exited=times['26']+41_000_000-1))

    def test_members(self):
        fixed=dict(session=2,medium=True,same_user=True,birth=1)
        r=dict(job_owner=1,job_events=[],target=dict(pid=2,birth=1,handle=20),members=dict(target=[2,1,20]),
               launcher=dict(fixed,pid=3),identities={k:dict(fixed,pid=i) for i,k in enumerate(('provider','sidecar','runtime'),4)})
        processes={}
        pid=6
        for n in READS:
            label=FRAMES[n-1].label
            processes[label]={}
            for k in (['cli','reader','action'] if n+1 in ACTIONS else ['cli','reader']):
                pid+=1
                processes[label][k]=dict(pid=pid,birth=2,handle=100+pid,original_handle=True,wait=0,timeout=False)
                r['members'][label+'.'+k]=[pid,2,100+pid]
        r.update(job_children=pid-1,job_events=[[status,i,i] for i in range(2,pid+1) for status in (6,7)])
        live.verify_members(r,processes)
        self.assertEqual(len(r['members']),41)
        for key,value in [('timeout',True),('forced',True),('wait',1),('original_handle',False),('handle',0)]:
            bad=deepcopy(processes)
            bad['exit']['action'][key]=value
            with self.subTest(key=key),self.assertRaises(ValueError):
                live.verify_members(r,bad)
        for bad in [dict(r,job_events=r['job_events'][:-1]),dict(r,job_children=pid),dict(r,identities={}),
                    dict(r,launcher=dict(fixed,pid=4)),dict(r,launcher=dict(fixed,pid=3,session=3))]:
            with self.assertRaises(ValueError):
                live.verify_members(bad,processes)

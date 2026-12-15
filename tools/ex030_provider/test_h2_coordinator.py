"""H2 协调策略和拒绝测试。没有目标进程、实读会话、现场计划或桌面投递。"""
from copy import deepcopy
from dataclasses import replace
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
from unittest.mock import patch

from h2_candidate import parse, read, sha
from h2_channel import FRAMES, IMAGES
from h2_coordinator import (APPROVED_PLAN_SHA, BASE, ROOT, Context, Coordinator, IMAGE, LIVE, OUT, PIN,
                            RUNTIME_PIN, check_binding, compact, cycle, stable)
from h2_dual import HZ, READS
from h2_observe import LAST, NAMES, Stream, check_prefix_input, number, prefix
from h2_receipt import Ledger
from h2_reviews import Reviews, declaration, distinct, judgment_for, request_for, submit_opinion
from h2_late_offline import EXPECTED, CONSUMED, PERMIT
from h2_entry_check import BASE as EVIDENCE
from read_main import load_checks
from test_h2_channel import samples
import test_h2_entry


class Model:
    """无 IO 的端口替身，使用虚构的时钟、调用编号和窗口；不生成可用的动作许可。"""
    def __init__(self,audit,fail=None):
        self.state='new'
        self.log=[]
        self.fail=fail
        self.frames=list(samples())
        self.reviews=self
        self.pending=None
        self.ledger=Ledger(audit,dict(pid=12,birth=123456789012345678),'model',97,99,98)

    def point(self,kind,n):
        self.log.append((kind,n))
        if self.fail==(kind,n):
            raise ValueError('模拟拒绝')

    def wire(self,n):
        self.point('wire',n)
        s=self.frames[n-1]
        call='model-'+str(n)
        snapshot=None if n==1 else 'snap-'+str(n)
        extra={k:s['op'][k] for k in ('x','y','key','element','value') if k in s['op']}
        self.ledger.accept(n,s['op'],s['guard'],
            dict(runtime_received=n*10,runtimePid=97,cliId=call,method=FRAMES[n-1].method),
            dict(provider_sent=n*10+1,providerPid=99,sidecarPid=98),
            dict(provider_received=n*10+2,providerPid=99,sidecarPid=98),
            dict(id=call,ok=True,_meta=dict(runtimeId='model'),result=dict(snapshot=dict(id=snapshot))),
            snapshot=snapshot,extra=extra or None)

    def begin(self):
        self.wire(1)

    def now(self):
        return len(self.log)

    def wait_ready(self,n):
        self.point('wait',n)

    def verify(self,n,now):
        self.point('verify',n)
        if n>=16 and n not in IMAGES:
            if self.pending!=n:
                raise ValueError('缺上一步原图')
            self.pending=None

    def prepare(self,n):
        self.n=n
        return self

    def __enter__(self):
        self.point('prepare',self.n)
        return self

    def __exit__(self,*args):
        pass

    def sample(self):
        self.wire(self.n)
        if self.n in IMAGES:
            return {'png':b'model'}
        if self.n==17:
            return {'declaration_required':True}
        return dict(xy=None,extra={})

    def recheck(self):
        self.point('recheck',self.n)

    def image(self,data):
        self.point('image',self.n)
        self.pending=self.n+1

    def authorize(self):
        self.point('authorize',self.n)

    def dispatch(self,result):
        self.wire(self.n+1)

    def finish(self):
        self.point('finish',26)
        self.ledger.finish(dict(main='22',move='33',business='44',panel='55',exit='66'))
        return '仅模型'


class CoordinatorTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.audit=load_checks()[0]
        cls.data=test_h2_entry.Entry().timeline_model()

    def test_cycle(self):
        model=Model(self.audit)
        self.assertEqual(cycle(model),'仅模型')
        for kind,values in [('wire',range(1,27)),('recheck',READS),('image',IMAGES),('authorize',[17])]:
            self.assertEqual([n for k,n in model.log if k==kind],list(values))
        self.assertEqual(model.state,'closed')
        with self.assertRaises(ValueError):
            cycle(model)
        # 每个可中断点各拒绝一次，验证原序列的严格前缀，不能退回上一帧或补投。
        for i,at in enumerate(model.log):
            with self.subTest(at=at):
                bad=Model(self.audit,at)
                with self.assertRaisesRegex(ValueError,'模拟拒绝'):
                    cycle(bad)
                self.assertEqual(bad.state,'rejected')
                self.assertIsNone(bad.ledger.next)
                with self.assertRaises(ValueError):
                    cycle(bad)
                self.assertEqual(bad.log,model.log[:i+1])

    def test_ledger_failure(self):
        for n in range(2,27):
            m=Model(self.audit)
            m.frames[n-1]['guard']['birth']='0'
            with self.subTest(frame=n),self.assertRaises(ValueError):
                cycle(m)
            self.assertEqual(m.log[-1],('wire',n))
            self.assertEqual(m.state,'rejected')
        m=Model(self.audit)
        m.recheck=lambda: cycle(m)
        with self.assertRaisesRegex(ValueError,'已开始'):
            cycle(m)
        self.assertIsNone(m.ledger.next)

    def binding(self):
        # 数据形状测试，不落盘，不使用实际审批或操作会话。
        start=12*HZ
        name='ex030-'+'0'*32
        target=dict(pid=8,birth=123456789012345678,image=str(OUT/LIVE),sha256=IMAGE,handle=34,original_handle=True)
        journal=BASE/'model-only'
        slot=BASE/name
        plan=compact(dict(name=name,scope='h2-external-once',scenario='H2',start=str(start),target=IMAGE,
                          candidate=PIN,runtime=RUNTIME_PIN,dispatch_allowed=True,operator='model',journal=str(journal)))
        entry=compact(dict(mode='--external-h2',slot=slot.as_posix(),nonce=name[6:],image=IMAGE,holder='7',
                           holder_birth='123456789012345677',handle='88',pid='8',birth=str(target['birth']),start=str(start)))
        ctx=Context(self.audit,slot,ROOT/name,sha(plan),'model',journal,start,target,2,'model-runtime',
                    dict(artifacts={LIVE:[781312,IMAGE]}))
        app=dict(plan=sha(plan),entry=sha(entry),run=name,operator='model',journal=str(journal),idle_confirmed=True,
                 windows_session=2,model='cyxbmw/gpt-6.2-sol',thinking='high',confirmed=start-1,prepare_until=start+300*HZ,
                 holder=dict(pid=7,birth=123456789012345677,inherited=88))
        return ctx,plan,entry,app

    def test_closed_by_default(self):
        ctx,plan,entry,app=self.binding()
        self.assertIsNone(APPROVED_PLAN_SHA)
        with self.assertRaisesRegex(ValueError,'没有对应现场批准'):
            submit_opinion(ctx,16,judgment_for(IMAGES[16]))
        owner=SimpleNamespace(runtime=dict(pid=55),children_pid={'provider':56,'sidecar':57}.__getitem__)
        driver=Coordinator(ctx,owner)
        with self.assertRaisesRegex(ValueError,'没有独立核准'):
            cycle(driver)
        self.assertFalse(driver.admitted)
        with self.assertRaises(ValueError):
            driver.prepare(2)
        end=ctx.start+300*HZ
        check_binding(ctx,plan,entry,app,end-1)
        for now in (ctx.start-1,end):
            with self.assertRaises(ValueError):
                check_binding(ctx,plan,entry,app,now)
        for bad in [None,dict(app,thinking='low'),dict(app,idle_confirmed=False),dict(app,operator='other'),
                    dict(app,confirmed=ctx.start+1),dict(app,windows_session=1),dict(app,entry='0'*64)]:
            with self.assertRaises(ValueError):
                check_binding(ctx,plan,entry,bad,end-1)
        from h2_runtime import RUNTIME_PIN as old
        for key,value in [('scope','P2'),('scenario','H1'),('target','old'),('runtime',old),('start',ctx.start),
                          ('dispatch_allowed',1)]:
            raw=compact(dict(parse(plan),**{key:value}))
            with self.subTest(key=key),self.assertRaises(ValueError):
                check_binding(replace(ctx,plan_hash=sha(raw)),raw,entry,dict(app,plan=sha(raw)),ctx.start)

    def test_prefix(self):
        d=self.data
        for n in READS:
            end=NAMES.index(LAST[n])+1
            rows=d['events'][:end]
            args=n,d['slot'],d['target'],d['thread'],d['start'],number(rows[-1]['qpc'])+1,d['issued'],\
                 d['declaration'] if n>=16 else None,d['publication'] if n>=18 else None
            handles,times=prefix(rows,*args)
            self.assertEqual(times[LAST[n]],number(rows[-1]['qpc']))
            self.assertIn(FRAMES[n-1].role,handles)
            for variant in (rows[:-1],d['events'][:end+1],rows[:-1]+[dict(rows[-1],thread=12)]):
                with self.subTest(n=n),self.assertRaises(ValueError):
                    prefix(variant,*args)
        for n,event,key,value in [(8,'move-command','command','move.other'),(14,'move-x','value','19'),
                                  (16,'request','with_net',True),(18,'nested-inspect-return','same_modal',False),
                                  (21,'watcher-destroyed','watcher','0'),(24,'exit-active','hwnd','3')]:
            rows=deepcopy(d['events'][:NAMES.index(LAST[n])+1])
            rows[NAMES.index(event)][key]=value
            with self.subTest(event=event),self.assertRaises(ValueError):
                prefix(rows,n,d['slot'],d['target'],d['thread'],d['start'],number(rows[-1]['qpc'])+1,
                       d['issued'],d['declaration'],d['publication'] if n>=18 else None)

    def test_stream(self):
        with TemporaryDirectory(dir=BASE) as tmp:
            p=Path(tmp)/'pulse.jsonl'
            p.write_bytes(b'{"qpc":"1"}\n{"qpc":"')
            s=Stream(p,100)
            self.assertEqual(s.update(),[{'qpc':'1'}])
            with p.open('ab') as f:
                f.write(b'2"}\n')
            self.assertEqual(len(s.update(final=True)),2)
            with self.assertRaises(ValueError):
                s.update()
            for raw in [b'{"qpc":"1"}',b'{"qpc":"1","qpc":"2"}\n',b'{"qpc":"3"}\n{"qpc":"1"}\n']:
                p.write_bytes(raw)
                with self.assertRaises(ValueError):
                    Stream(p,100).update(final=True)
            p.write_bytes(b'{"qpc":"3"}\n')
            s=Stream(p,100)
            s.update()
            p.write_bytes(b'{"qpc":"4"}\n')
            with self.assertRaisesRegex(ValueError,'改写'):
                s.update()
            s=Stream(p,100)
            s.update()
            p.write_bytes(b'')
            with self.assertRaises(ValueError):
                s.update()

    def test_pulse_prefix(self):
        rows=list(map(parse,read(EVIDENCE/'pulse1/pulse.jsonl').splitlines()))
        keys=[r for r in rows if r['kind']=='key']
        # 仅在内存验证 Windows 键码谓词；离屏原值为零，不视为真实按键。
        for r,key in zip(keys,(77,77,84,84,9,9),strict=True):
            r['vk']=key
        mouse=next(r for r in rows if r['kind']=='mouse')
        issued={3:number(mouse['qpc']),5:number(keys[0]['qpc']),7:number(keys[2]['qpc']),
                9:number(keys[3]['qpc'])+1,11:number(keys[4]['qpc']),13:number(keys[5]['qpc'])+1,
                15:number([r for r in rows if r['kind']=='selection'][-1]['qpc'])}
        for n,counts in [(2,(0,1)),(4,(0,2)),(6,(2,2)),(8,(4,2)),(14,(6,2)),(16,(6,3))]:
            q=next(r for r in rows if r['kind']=='sample' and (r['keys'],r['changes'])==counts)
            args=dict(target=q,thread=q['thread'],handles=dict(main=q['main']),issued={k:v for k,v in issued.items() if k<n},
                      xy=(mouse['px'],mouse['py']),latest=q,now=number(q['qpc']))
            check_prefix_input(rows[:q['seq']],n,**args)
            with self.assertRaises(ValueError):
                check_prefix_input(rows[:q['seq']-1],n,**args)

    def test_reviews(self):
        ctx,*_=self.binding()
        history=[]
        for i,(n,h) in enumerate(zip(IMAGES,[3,3,4,5],strict=True)):
            now=ctx.start+i*HZ
            cli=dict(id='rpc'+str(n),result=dict(snapshot=dict(id='snapshot'+str(n))))
            req=request_for(ctx,n,h,cli,b'model',b'same',now,1,ctx.deadline(n))
            self.assertEqual(req['deadline']-now,(60 if i==0 else 35)*HZ)
            ack=dict(request=req,judgment=judgment_for(req['phase']),length=i+1,qpc=now+1,
                     evidence=dict(call_id='call'+str(i),result_id='id'+str(i)))
            distinct(history,ack)
            if history:
                for key in ('rpc','path','snapshot','plan','session','hwnd'):
                    value=history[-1]['request'][key] if key not in ('plan','session') else 'other'
                    if key=='hwnd' and i==1:
                        value=6
                    with self.subTest(key=key),self.assertRaises(ValueError):
                        distinct(history,dict(ack,request=dict(req,**{key:value})))
                with self.assertRaises(ValueError):
                    distinct(history,dict(ack,evidence=history[-1]['evidence']))
            history.append(ack)
        with self.assertRaises(ValueError):
            distinct(history,ack)

    def test_token_once(self):
        # 仅隔离临时目录内验证原样改名；不创建审核意见或实际授权。
        d=self.data
        with TemporaryDirectory(dir=BASE) as tmp:
            slot=Path(tmp)
            ctx=SimpleNamespace(slot=slot,target=d['target'],start=HZ)
            q=Reviews(ctx)
            token=d['declaration']
            (slot/EXPECTED).write_bytes(token)
            q.verify(16,HZ+1)
            with self.assertRaises(ValueError):
                q.verify(17,HZ+2)
            q.pending=(17,HZ+1000,{})
            with self.assertRaises(ValueError):
                q.verify(17,HZ+2)
            q.pending=None
            marks=dict(start=HZ+10,guard=HZ+11,joined=HZ+20,checked=HZ+21)
            for key in ('cli','reader'):
                for name,offset in [('ready',2),('publish',12),('first',13),('stdout_eof',14),('stderr_eof',14),
                                    ('waited',15),('complete',16)]:
                    marks[key+'_'+name]=HZ+offset
            # 只隔离测试文件改名；并未模拟已取得实际审核意见。
            with patch.object(q,'take',return_value=HZ+1000),patch('h2_reviews.tick',side_effect=[HZ+22,HZ+23,HZ+24]):
                q.publish(marks,HZ,lambda:None)
            self.assertEqual(read(slot/PERMIT),token)
            with self.assertRaises(ValueError):
                q.publish(marks,HZ,lambda:None)
            with self.assertRaises(ValueError):
                q.verify(18,HZ+25)
            (slot/PERMIT).rename(slot/CONSUMED)
            q.verify(18,HZ+26)
            (slot/CONSUMED).write_bytes(b'{}')
            with self.assertRaises(ValueError):
                declaration(slot,d['target'],token,consumed=True)

    def test_stable(self):
        a=dict(hwnd=2,windows=[],stamp=5,observed=3,qt=dict(seq=1,qpc='2',begin='1',focus='canvas'))
        b=dict(a,observed=5,qt=dict(a['qt'],seq=2,qpc='4',begin='3'))
        stable(self.audit,a,b)
        for patch_ in (dict(stamp=6),dict(observed=1),dict(qt=dict(b['qt'],focus='other'))):
            with self.assertRaises(ValueError):
                stable(self.audit,a,dict(b,**patch_))

"""H2 外层与实读接口。仅回放真实无窗记录、检查内存协议及隔离拒绝，不产生现场批准。"""
from dataclasses import replace
from pathlib import Path
import subprocess as sp
from tempfile import TemporaryDirectory
from unittest.mock import patch
import unittest

import h2_live_gate as gate
import h2_operator as op
import h2_operator_chain as links
import h2_operator_probe as probe
import review_h2 as parent
from h2_candidate import parse, read, sha
from h2_channel import IMAGES
from h2_dual import HZ
from h2_entry_check import compact
from h2_late_build import save
from h2_ownership import load
from h2_reviews import EXPECTED, CONSUMED
from test_h2_replay_model import Fixture
from test_h2_channel import BASE, LATE
from test_h2_owner import NAME, SESSION, ISSUER

NORMAL='check-4f5ef09d23ee4582bd2a6972c3803445'
BIRTH='check-745abfb19c854979a99f382da454c988'
PINS={NORMAL:'f863d78690951d9d74a5b5d504b69806afa6faa32081f183fe3172f0cd5ec27d',
      BIRTH:'4b8a0b604dd27f04323e69efabd76a5ef6d24395616baff53fe9e9ad96e88a9a'}


class Operator(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.m=Fixture()

    def test_frozen_chain(self):
        for name,pin in PINS.items():
            work=links.folder(name)
            self.assertEqual(sha(compact({p.name:sha(read(p)) for p in work.iterdir()})),pin)
            request=load(work/'request.json')
            self.assertEqual(request,probe.request(name,request['case'],request['start']))
            result=probe.review(request)
            self.assertEqual(result['waits']+[result['outer_wait']],[0]*3 if name==NORMAL else [8]*3)
            self.assertEqual(len(set(result['pids']+[result['watcher']])),4)
            self.assertEqual(result['remaining'],0)
            self.assertFalse(result['dispatch_allowed'])
            if name==NORMAL:
                self.assertEqual(links.wait_end(request)[1]['original_wait'],0)
            else:
                with self.assertRaisesRegex(ValueError,'原外层未成功'):
                    links.wait_end(request)

    def test_failure_audit_keeps_three_codes(self):
        # 用真实无窗失败槽检查失败分支。只替换正式批准的入口，原创建与等待文件保持只读。
        work=links.folder(BIRTH)
        request=load(work/'request.json')
        virtual=work/'no-plan'
        issuer=work/'no-grant'
        def blob(path):
            if path==virtual:
                return b'model'
            if path==issuer:
                return compact(dict(operator='model',journal='model'))
            return read(path)
        with patch.object(parent,'pins'),patch.object(parent,'locations',return_value=(work,work,virtual,issuer)), \
             patch.object(parent,'sources'),patch.object(parent,'confirmation'),patch.object(parent,'blob',side_effect=blob), \
             patch.object(parent,'validate',return_value=(request,{})),patch.object(parent,'ONCE',work/'no-once'):
            result=parent.failed_review(BIRTH)
        self.assertFalse(result['passed'] or result['dispatch_allowed'] or result['retry_allowed'])
        self.assertEqual([result['waits'][role]['code'] for role in ('target','holder')]+[result['outer']['code']],[8,8,8])
        self.assertEqual(result['remaining_reported'],0)

    def test_original_parent_only(self):
        work=links.folder(NORMAL)
        request=load(work/'request.json')
        holder=load(work/'holder-created.json')
        links.check_holder(request,holder)
        with self.assertRaises(ValueError):
            links.check_holder(request,dict(holder,owner=dict(holder['owner'],pid=2)))
        with TemporaryDirectory(dir=links.BASE_DIR) as tmp,patch.object(sp,'Popen',side_effect=AssertionError), \
             patch.object(links,'folder',return_value=Path(tmp)):
            with self.assertRaisesRegex(ValueError,'原父级预算'):
                links.begin(request)
            with self.assertRaises(FileExistsError):
                links.begin(dict(request,start=links.tick()))
        for file,key,value in [('watch.once','created','old'),('outer.once','request','old'),
                               ('outer-created.json','object',0),('end.json','exit','old'),
                               ('end.json','qpc',request['start']+20*HZ)]:
            def changed(p):
                data=load(p)
                return dict(data,**{key:value}) if p.name==file else data
            with self.subTest(file=file),patch.object(links,'load',side_effect=changed),self.assertRaises(ValueError):
                links.verify_outer(request)

    def test_no_live_authority(self):
        self.assertIsNone(gate.APPROVED_PLAN_SHA)
        self.assertIsNone(gate.APPROVED_GRANT_SHA)
        with patch.object(sp,'Popen',side_effect=AssertionError),patch.object(op,'claim',side_effect=AssertionError):
            for action in ('start','wait','ack','end','outer','watch'):
                with self.subTest(action=action),self.assertRaisesRegex(ValueError,'未分别核准'):
                    op.run(action,NAME)
            with self.assertRaisesRegex(ValueError,'未分别核准'):
                parent.failed_review(NAME)
            with self.assertRaises(ValueError):
                links.limits(dict(name=NAME,start=1,plan='x',grant='y'))
        self.assertNotIn('probe',links.command(NAME,'outer')[6])
        self.assertIn('probe',links.command(NORMAL,'outer')[6])

    def test_source(self):
        # 只用临时的最小结构夹具；不读写任何真实 Pi 会话，不生成计划或独立批准文件。
        start=500*HZ
        wall=1_700_000_000_000_000_000
        with TemporaryDirectory(dir=links.BASE_DIR) as tmp,patch.object(gate,'JOURNALS',Path(tmp)):
            p=Path(tmp)/(ISSUER+'.jsonl')
            header=compact(dict(type='session',id=ISSUER))+b'\n'
            m=dict(type='message',id='model',timestamp='2023-11-14T22:13:20Z',
                   message=dict(role='user',timestamp=wall//1_000_000,content=[dict(type='text',text='确认桌面空闲')]))
            def fixture(row,tail=b''):
                line=compact(row)+b'\n'
                p.write_bytes(header+line+tail)
                ref=dict(id='model',length=len(line),sha256=sha(line),offset=len(header),journal=str(p),start_wall_ns=wall+10**9)
                return dict(journal='operator',issuer=ISSUER,start=start,confirmed=start-HZ,prepare_until=start+300*HZ,confirmation=ref)
            with patch.object(gate,'tick',return_value=start+HZ),patch.object(gate.time,'time_ns',return_value=wall+2*10**9):
                good=fixture(m)
                gate.confirmation(good,preparing=True)
                for field,value in [('id','other'),('offset',len(header)+1),('sha256','0'*64),('start_wall_ns',wall+300*10**9)]:
                    with self.subTest(field=field),self.assertRaises(ValueError):
                        gate.confirmation(dict(good,confirmation=dict(good['confirmation'],**{field:value})),preparing=True)
                for message in (dict(m['message'],role='assistant'),dict(m['message'],content=[dict(type='text',text='继续')]),
                                dict(m['message'],timestamp=1)):
                    with self.assertRaises(ValueError):
                        gate.confirmation(fixture(dict(m,message=message)),preparing=True)
                later=fixture(m,compact(dict(m,id='later'))+b'\n')
                with self.assertRaisesRegex(ValueError,'新用户指令'):
                    gate.confirmation(later,preparing=True)
                gate.confirmation(later,preparing=False)
            with patch.object(gate,'tick',return_value=start+300*HZ),self.assertRaisesRegex(ValueError,'准备期'):
                gate.confirmation(fixture(m),preparing=True)

    def test_resume_is_not_admission(self):
        work=links.folder(NORMAL)
        request=load(work/'request.json')
        original=links.read_start(request,'watch')
        with patch.object(op,'pins'),patch.object(op,'operator_session',return_value=(SESSION,Path('model'))), \
             patch.object(op,'folder',return_value=work),patch.object(op,'locations',return_value=(None,None,None,None)), \
             patch.object(op,'regular'),patch.object(op,'read'),patch.object(op,'sources'),patch.object(op,'confirmation'), \
             patch.object(op,'validate',return_value=(request,{})) as validate,patch.object(op,'begin',side_effect=AssertionError):
            self.assertEqual(op.resume(NORMAL)[0],request)
            self.assertEqual(validate.call_args.args[-1],original['start'])
            with patch.object(op,'load',return_value=dict(request,name=BIRTH)),self.assertRaises(ValueError):
                op.resume(NORMAL)

    def prepare(self,base):
        m=self.m
        work,slot,root=base/'operator',base/NAME,base/'runtime'
        for path in (work,slot,root/'trace'):
            path.mkdir(parents=True)
        ctx=replace(m.ctx,slot=slot,root=root)
        save(slot/EXPECTED,m.token)
        return work,ctx

    def image(self,c,n):
        m=self.m
        label=IMAGES[n]
        item=parse(m.data[m.slot/(label+'.request.json')])
        item.update(path=(c.slot/(label+'.png')).as_posix(),run=c.slot.name)
        for key in ('png','request.ready'):
            save(c.slot/(label+'.'+key),m.data[m.slot/(label+'.'+key)])
        save(c.slot/(label+'.request.json'),item)
        for key in (f'rpc-{n}.json',f'response-{n}.raw',label+'.sent'):
            save(c.root/'trace'/key,m.data[m.trace/key])
        if n==16:
            save(c.slot/'events.jsonl',compact(next(e for e in m.events if e['event']=='await-continuation'))+b'\n')
        if n==18:
            save(c.slot/CONSUMED,m.token)
        with (c.slot/'prompts.log').open('a',encoding='utf-8') as f:
            f.write('请直接 read 原图并据实判断： '+item['path']+'\n')
        return item

    def test_four_offers(self):
        with TemporaryDirectory(dir=links.BASE_DIR) as tmp:
            work,c=self.prepare(Path(tmp))
            request=dict(start=c.start,name=c.slot.name)
            with patch.object(op,'folder',return_value=work),patch.object(op,'live_context',return_value=c), \
                 patch.object(op,'locations',return_value=(c.slot,c.root,None,None)),patch.object(op,'tick') as clock, \
                 patch.object(op,'remaining',return_value=1),patch.object(op,'submit_opinion',return_value='仅模型') as opinion:
                for n,label in IMAGES.items():
                    item=self.image(c,n)
                    clock.return_value=item['qpc']+200
                    with self.assertRaises(ValueError):
                        op.answer(request,{},n,'占位')
                    result=op.wait_image(request,dict(prepare_until=c.start+300*HZ),n)
                    self.assertEqual(result['read_original'],item['path'])
                    with self.assertRaises(ValueError):
                        op.wait_image(request,{},n)
                    self.assertEqual(op.answer(request,{},n,'占位'),'仅模型')
                    self.assertEqual(opinion.call_args.kwargs['expected'],item)
                    with self.assertRaises(ValueError):
                        op.answer(request,{},n,'占位')
                    save(c.slot/(label+'.ack.json'),b'model')
                self.assertEqual(opinion.call_count,4)

    def test_refusal_terminal(self):
        with TemporaryDirectory(dir=links.BASE_DIR) as tmp:
            work,c=self.prepare(Path(tmp))
            item=self.image(c,16)
            request=dict(start=c.start,name=c.slot.name)
            with patch.object(op,'folder',return_value=work),patch.object(op,'live_context',return_value=c), \
                 patch.object(op,'locations',return_value=(c.slot,c.root,None,None)),patch.object(op,'tick',return_value=item['qpc']+200), \
                 patch.object(op,'remaining',return_value=1):
                op.wait_image(request,dict(prepare_until=c.start+300*HZ),16)
                with self.assertRaisesRegex(ValueError,'没有对应现场批准'):
                    op.answer(request,{},16,'占位')
                with self.assertRaisesRegex(ValueError,'已停止'):
                    op.answer(request,{},16,'占位')
                self.assertEqual(load(work/'declined.json')['frame'],16)
                self.assertFalse((c.slot/'before-image.ack.json').exists())

    def test_delivery_window(self):
        # 旧四图仅按原请求，以虚构的交接区间测试时钟边界，不把意见重绑到 H2。
        slot=BASE/LATE.parent.name
        for label in IMAGES.values():
            item=load(slot/(label+'.request.json'))
            ack=load(slot/(label+'.ack.json'))
            e=ack['evidence']
            with self.subTest(label=label),TemporaryDirectory(dir=links.BASE_DIR) as tmp:
                work=Path(tmp)
                offered=op.offer_for(item,item['qpc']+HZ,item['wall']+10**9)
                attempt=op.offer_for(item,ack['qpc']-HZ,ack['wall']-10**9)
                save(work/(label+'.offered'),offered)
                save(work/(label+'.attempt'),attempt)
                self.assertEqual(op.check_delivery(work,item,ack),offered['qpc'])
                for bad in (dict(e,start_wall_ns=item['wall']),dict(e,end_wall_ns=ack['wall'])):
                    with self.assertRaisesRegex(ValueError,'实际读图'):
                        op.check_delivery(work,item,dict(ack,evidence=bad))
                with self.assertRaisesRegex(ValueError,'交接身份'):
                    op.check_delivery(work,dict(item,session='other'),ack)

    def test_wait_without_routing_expires(self):
        with TemporaryDirectory(dir=links.BASE_DIR) as tmp:
            work,c=self.prepare(Path(tmp))
            with patch.object(op,'folder',return_value=work),patch.object(op,'locations',return_value=(c.slot,c.root,None,None)), \
                 patch('h2_ownership.tick',return_value=c.start+300*HZ),patch.object(op.time,'sleep',side_effect=AssertionError):
                with self.assertRaisesRegex(ValueError,'原父级预算'):
                    op.wait_image(dict(name=NAME,start=c.start),dict(prepare_until=c.start+300*HZ),16)
            self.assertFalse(list(work.iterdir()))

    def test_wrong_image_or_deadline(self):
        with TemporaryDirectory(dir=links.BASE_DIR) as tmp:
            work,c=self.prepare(Path(tmp))
            item=self.image(c,16)
            with patch.object(op,'tick',return_value=item['deadline']),self.assertRaises(ValueError):
                op.image(c,16)
            with patch.object(op,'tick',return_value=item['qpc']+200):
                path=c.slot/'before-image.png'
                path.write_bytes(read(path)+b'x')
                with self.assertRaises(ValueError):
                    op.image(c,16)
            save(work/'end.json',{})
            with self.assertRaises(ValueError):
                op.open_frame(c.slot,work,16)

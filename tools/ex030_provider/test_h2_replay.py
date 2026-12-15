"""H2 父级审核反例。虚构同槽模型没有操作者原日志，必须与真实原件审核隔离。"""
from copy import deepcopy
from dataclasses import replace
from io import BytesIO
from types import SimpleNamespace
import subprocess as sp
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch
import unittest

from continuation_review import check_ack
from h2_candidate import parse
from h2_channel import IMAGES
import h2_ownership as chain
from h2_reviews import Reviews, EXPECTED
from h2_dual import HZ, READS
from h2_entry_check import compact
from h2_late_build import save
from h2_owner import check_path
from h2_replay import Replay, obj
import review_h2 as parent
from review_h2 import expected_files, failure, file_set, review
from test_h2_channel import LATE, BASE
from test_h2_owner import BIRTH
from test_h2_replay_model import Fixture, at


class Audit(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.m=Fixture()

    def evaluate(self,*,data=None,record=None,events=None,pulses=None,opinions=True):
        m=self.m
        # 原 PNG 仍由 original_png 从历史只读路径核对；所有角色和时钟映射仅存在于内存。
        def take(p):
            if p not in (data or m.data):
                raise FileNotFoundError(p.name)
            return (data or m.data)[p]
        def opinion(audit,item,ack,journal,now):
            self.assertEqual(journal,Path('no-journal'))
            if ack['request']!=item or not item['qpc']<ack['qpc']<=now<item['deadline']:
                raise ValueError('模型意见不属于本次限时请求')
        run=Replay(m.ctx,record or m.record,events or m.events,pulses or m.pulses,m.token)
        with patch('h2_replay.blob',side_effect=take),patch('subprocess.Popen',side_effect=AssertionError):
            if not opinions:
                return run.run()
            with patch('h2_replay.check_ack',side_effect=opinion) as called:
                result=run.run()
            self.assertEqual([a.args[1]['frame'] for a in called.call_args_list],list(IMAGES))
            return result

    def altered(self,path,update):
        values=self.m.data.copy()
        old=parse(values[path])
        update(old)
        values[path]=compact(old)
        return values

    def test_model(self):
        result=self.evaluate()
        self.assertEqual([result[k] for k in ('nodes','actions','events','frames')],[461,10,44,26])
        self.assertEqual(list(result['elapsed_ms']),list(READS))
        self.assertFalse(result['dispatch_allowed'])
        self.assertNotIn('passed',result)
        # 没有原会话，不能用模型意见通过实际实读审核。
        with self.assertRaises(FileNotFoundError):
            self.evaluate(opinions=False)

    def test_closed(self):
        with patch('subprocess.Popen',side_effect=AssertionError),self.assertRaisesRegex(ValueError,'未分别核准'):
            review('ex030-'+'0'*32)

    def test_original_opinions(self):
        # 只按原 P2 请求验证四张历史 PNG 和当时的 Pi 日志，不改变帧号或绑定 H2。
        slot=BASE/LATE.parent.name
        for label in IMAGES.values():
            req=obj(slot/(label+'.request.json'))
            ack=obj(slot/(label+'.ack.json'))
            received=obj(slot/(label+'.json'))['marks']['received']
            args=self.m.ctx.audit,req,ack,Path(req['journal'])
            check_ack(*args,received)
            with self.assertRaises(ValueError):
                check_ack(*args,req['deadline'])

    def test_runtime_layout(self):
        # 只核旧 P2 运行时的路径规则。清理掉的两项用原构建只读来源，不改原槽，不是 H2 资格。
        from p2_plan import LATE as source
        root=LATE.parent
        data=obj(source/'manifest.json')
        record=obj(BASE/root.name/'route.json')
        digest,inventory=parent.digest,parent.inventory
        def pin(path):
            return digest(parent.DEST/parent.NODE_REL if path==root/parent.NODE_REL else path)
        def files(path):
            return inventory(source/'orcad' if path==root/'orcad' else path)
        with patch.object(parent,'digest',side_effect=pin),patch.object(parent,'inventory',side_effect=files):
            self.assertEqual(parent.runtime_layout(root,data,record),record['ready']['runtimeId'])
            with self.assertRaises(ValueError):
                parent.runtime_layout(root,dict(data,script='0'*64),record)
            record['identities']['provider']['image']='0'*64
            with self.assertRaises(ValueError):
                parent.runtime_layout(root,data,record)

    def test_expected_set(self):
        slot,used,trace=expected_files()
        self.assertEqual(list(map(len,(slot,used,trace))),[214,10,256])
        m=self.m
        for folder,expected,other in [(m.slot,slot,22),(m.root,used,0),(m.trace,trace,7)]:
            subset={p.name for p in m.data if p.parent==folder}
            self.assertTrue(subset<=expected)
            self.assertEqual(len(expected-subset),other)
        with TemporaryDirectory(dir=BASE/'transition/h2-replay') as tmp:
            folder=Path(tmp)
            save(folder/'select.used',b'model')
            file_set(folder,{'select.used'})
            save(folder/'select.once',b'model')
            with self.assertRaises(ValueError):
                file_set(folder,{'select.used'})

    def test_missing_response(self):
        for n in range(1,27):
            data=self.m.data.copy()
            del data[self.m.trace/f'response-{n}.raw']
            with self.subTest(frame=n),self.assertRaisesRegex(FileNotFoundError,f'response-{n}.raw'):
                self.evaluate(data=data)

    def test_sidecar_and_reader(self):
        m=self.m
        for folder,name,change in [
            (m.trace,'catalog-1-worktrees.json',lambda d:d.update(empty=False)),
            (m.trace,'catalog-24-folderWorkspaces.json',lambda d:d.update(received=1)),
            (m.trace,'rpc-5.json',lambda d:d.update(runtimePid=0)),
            (m.trace,'sent-8.json',lambda d:d.update(providerPid=0)),
            (m.trace,'received-19.json',lambda d:d.update(sidecarPid=0)),
            (m.trace,'x.guard',lambda d:d.update(hwnd=1)),
            (m.trace,'control.sent',lambda d:d.update(control=0)),
            (m.trace,'request-3.raw',lambda d:d.update(x=d['x']+1)),
            (m.trace,'request-9.raw',lambda d:d.update(value='0')),
            (m.trace,'request-20.raw',lambda d:d['element'].update(index=1)),
            (m.trace,'response-23.raw',lambda d:d['action'].update(delivery='background')),
            (m.slot,'main.reader.raw',lambda d:d['rows'].pop()),
            (m.slot,'x.json',lambda d:d['processes']['reader'].update(wait=1)),
            (m.slot,'business.json',lambda d:d['processes']['action'].update(forced=True)),
            (m.slot,'menu.json',lambda d:d['preflight']['qt'].update(seq=1)),
            (m.slot,'exit.json',lambda d:d['final'].update(focus=0)),
            (m.slot,'authorize.json',lambda d:d['final'].update(stamp=42)),
        ]:
            with self.subTest(file=name),self.assertRaises(ValueError):
                self.evaluate(data=self.altered(folder/name,change))

    def test_clock_and_permit(self):
        m=self.m
        for name,change in [
            ('initial',lambda d:d['marks'].update(cli_stdout_eof=at(2)-1)),
            ('filled',lambda d:d['marks'].update(action_waited=at(11)+3000)),
            ('y',lambda d:d['marks'].update(reader_stderr_eof=at(12)+1600)),
            ('values',lambda d:d.update(issued=d['issued']-1)),
            ('authorize',lambda d:d['marks'].update(published=d['marks']['start']+HZ//2)),
            ('business',lambda d:d['transfer'].update(end=at(20)+15_000_000)),
            ('control',lambda d:d['marks'].update(armed=at(22))),
            ('exit',lambda d:d['marks'].update(action_publish=at(26)+200)),
        ]:
            with self.subTest(stage=name),self.assertRaises(ValueError):
                self.evaluate(data=self.altered(m.slot/(name+'.json'),change))
        for path in [m.trace/'commit.observe',m.trace/'finish.qpc',m.trace/'first-read.qpc',m.root/'discard-original.used',
                     m.slot/'initial.action.args',m.slot/'business.action.stderr']:
            data=m.data.copy()
            data[path]+=b'0'
            with self.subTest(file=path.name),self.assertRaises(ValueError):
                self.evaluate(data=data)
        data=self.altered(m.trace/'discard-exit-pair.json',lambda d:d.update(before='wrong'))
        with self.assertRaisesRegex(ValueError,'独立点击回执'):
            self.evaluate(data=data)

    def test_pair_observed_before_release(self):
        for name,when in [('move-released',at(15)+300),('finish-pressed',at(23)+301),
                          ('outer-choice-observed',at(20)+300),('exit-choice',at(26)+300)]:
            events=deepcopy(self.m.events)
            next(e for e in events if e['event']==name)['qpc']=str(when)
            with self.subTest(event=name),self.assertRaisesRegex(ValueError,'原窗树|倒序'):
                self.evaluate(events=events)

    def test_ready_crosses_boundary(self):
        m=self.m
        with TemporaryDirectory(dir=BASE/'transition/h2-replay') as tmp:
            slot=Path(tmp)
            ctx=replace(m.ctx,slot=slot)
            save(slot/EXPECTED,m.token)
            opinions=Reviews(ctx)
            opinions.token=m.token
            marks=parse(m.data[m.slot/'before-image.json'])['marks']
            end=marks['start']+HZ//2
            cli=parse(m.data[m.slot/'before-image.cli.raw'])
            with patch('h2_reviews.tick',side_effect=[end-2,end-1,end]),self.assertRaisesRegex(ValueError,'标记写完'):
                opinions.ask(16,marks,1,cli,b'model',ctx.deadline(16),at(15),self.fail)
            self.assertIsNone(opinions.pending)
            self.assertFalse((slot/'before-image.ack.json').exists())

    def test_image_binding(self):
        m=self.m
        for n,label in IMAGES.items():
            data=m.data.copy()
            data[m.slot/(label+'.png')]+=b'!'
            with self.subTest(frame=n),self.assertRaisesRegex(ValueError,'原图'):
                self.evaluate(data=data)
            changed=self.altered(m.slot/(label+'.request.json'),lambda d:d.update(snapshot='other'))
            with self.assertRaisesRegex(ValueError,'原图'):
                self.evaluate(data=changed)
            changed=self.altered(m.slot/(label+'.json'),lambda d:d['marks'].update(image_ready=d['marks']['start']+HZ//2))
            with self.assertRaises(ValueError):
                self.evaluate(data=changed)
        for change in [lambda d:d.update(judgment='other'),lambda d:d.update(qpc=at(18)+1565),
                       lambda d:d['evidence'].update(result_id='model-result16')]:
            with self.assertRaises(ValueError):
                self.evaluate(data=self.altered(m.slot/'after-image.ack.json',change))

    def test_events_and_summary(self):
        m=self.m
        for label,k,value in [('nested-inspect-return','same_modal',False),('watcher-destroyed','watcher','0'),
                              ('exit-active','hwnd',m.handles['business']),('final','code',1)]:
            events=deepcopy(m.events)
            next(x for x in events if x['event']==label)[k]=value
            with self.subTest(event=label),self.assertRaises(ValueError):
                self.evaluate(events=events)
        pulses=deepcopy(m.pulses)
        next(r for r in pulses if r['kind']=='key')['vk']=0
        with self.assertRaises(ValueError):
            self.evaluate(pulses=pulses)
        record=deepcopy(m.record)
        record['cycle']['issued']['26']+=1
        with self.assertRaisesRegex(ValueError,'原始复算'):
            self.evaluate(record=record)

    def test_wait_timeout_and_late_zero(self):
        # 调用真实的等待/落盘路径，进程由替身提供；不执行任何目标。
        for late in (False,True):
            with self.subTest(late=late),TemporaryDirectory(dir=BASE/'transition/h2-replay') as tmp:
                slot=Path(tmp)
                request=dict(name=slot.name,start=HZ)
                end=HZ*1501
                calls=[]
                def wait(timeout):
                    calls.append(timeout)
                    if late:
                        return 0
                    raise sp.TimeoutExpired('model',timeout)
                proc=SimpleNamespace(pid=2,_handle=123,stdin=BytesIO(),wait=wait)
                child=dict(pid=2,birth=3,handle=123,image='model',original_handle=True)
                with patch.object(chain.API,'current_identity',return_value=dict(pid=1,birth=2,original_handle=True)), \
                     patch.object(chain.API,'inspect',return_value=child),patch.object(chain,'token_identity',return_value=None), \
                     patch.object(chain.sp,'Popen',return_value=proc), \
                     patch.object(chain,'tick',side_effect=[HZ,HZ,HZ+1,HZ+2,end-1,end]):
                    with self.assertRaises(ValueError if late else sp.TimeoutExpired):
                        chain.create(slot,'target',['model'],request,{},end,lambda *_:b'model')
                self.assertEqual(calls,[1/HZ])
                report=failure(slot,slot,request)
                self.assertEqual(report['waits']['target'],dict(late=True,code=0 if late else None))
                self.assertFalse(report['passed'] or report['retry_allowed'])
                with self.assertRaises(ValueError):
                    chain.verify_wait(slot,'target',['model'],request,end,0)

    def test_failure_unknown_not_success(self):
        # 无窗错误出生时间案例只用于复核目标的非零原等待，不虚构正式持有者回执。
        slot=check_path(BIRTH)
        request=obj(slot/'request.json')
        result=failure(slot,slot,request)
        self.assertEqual(result['waits']['target']['code'],8)
        self.assertIsNone(result['waits']['holder'])
        self.assertFalse(result['passed'] or result['dispatch_allowed'] or result['retry_allowed'])
        with TemporaryDirectory(dir=BASE/'transition/h2-replay') as tmp:
            path=Path(tmp)
            record=failure(path,path,request)
            self.assertIsNone(record['remaining_reported'])
            self.assertIsNone(record['waits']['target'])
            save(path/'settled.json',{})
            with self.assertRaisesRegex(ValueError,'已结算'):
                failure(path,path,request)

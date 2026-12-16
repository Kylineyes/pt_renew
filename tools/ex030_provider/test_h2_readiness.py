"""离线同批资格：真实 Pi 色图只读复核；签发和批准仅内存模型，不调用现场入口。"""
from contextlib import ExitStack
from copy import deepcopy
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from continuation_review import proof
import h2_live_gate as gate
import h2_readiness as ready
from h2_candidate import parse, read, sha
from h2_dual import HZ
from h2_entry_check import compact
from h2_ownership import claim
from test_h2_owner import ISSUER, NAME, SESSION

PALETTE_SESSION='01a279db-6836-774f-8daa-890500ca5365'
PALETTE_PREFIX='9462dee0cd1705aeb3e62c9e4d0eef017592e083bcb0518ae5000532c8c0144f'
PALETTE_SHA='5ea3d6046633548bf9b164db431b175199460b2f12c598fe610547ad5042967d'
FROZEN='d6d6066d05d63d74b1596abfa4f72b3cdac10cb13a55c9e1b5e03c700eeb8667'


def lines(*records):
    return b''.join(compact(row)+b'\n' for row in records)


class Readiness(unittest.TestCase):
    def test_original_read(self):
        journal,=gate.JOURNALS.glob('*/'+'*_'+PALETTE_SESSION+'.jsonl')
        prefix=ready.journal_prefix(PALETTE_SESSION,journal,29379)
        self.assertEqual(prefix['sha256'],PALETTE_PREFIX)
        with journal.open('rb') as f:
            raw=f.read(prefix['length'])
        item=parse(read(ready.BASE/'palette.json'))
        self.assertEqual(item,dict(path=(ready.BASE/'palette.png').as_posix(),sha256=PALETTE_SHA,
                                   wall=1797340737548009300,scope='palette-only',dispatch_allowed=False))
        result=proof(dict(item,session=PALETTE_SESSION),journal,raw)
        self.assertEqual(result['result_id'],'c17479dc')
        self.assertEqual(result['journal_sha256'],PALETTE_PREFIX)
        self.assertEqual(result['image_sha256'],PALETTE_SHA)

    def test_real_qualification_receipt(self):
        journal,=gate.JOURNALS.glob('*/'+'*_'+PALETTE_SESSION+'.jsonl')
        with journal.open('rb') as stream:
            raw=stream.read(40917)
        self.assertEqual(sha(raw),'e1877b0a6bc930adc8baad9fbc0bbdd25a1d4a7a04b0a9424e26fb4145935e5c')
        gate.operator(raw,PALETTE_SESSION)
        row=parse(raw.splitlines()[-2])
        self.assertEqual(row['id'],'2c18e0c0')
        report=parse(row['message']['content'][0]['text'])
        prefix=ready.journal_prefix(PALETTE_SESSION,journal,38648)
        self.assertEqual(report['readiness']['prefix'],prefix)
        pin='b063877db3b42ce46cc5508ac6c5038a182e0c83ba9444669a78397047020bd7'
        self.assertEqual(report['readiness']['cohort'],pin)
        self.assertEqual(sha(read(ready.location(pin))),pin)
        # 借用原工具结果时间测试闭边界。没有真实现场起点或用户确认。
        end=1797341208511000000
        ready.qualification_receipt(dict(report,confirmation=dict(start_wall_ns=end)))
        with self.assertRaises(ValueError):
            ready.qualification_receipt(dict(report,confirmation=dict(start_wall_ns=end-1)))

    def test_historical_inventory(self):
        # 即使后续源码改变，旧清单也仅作历史材料；不为测试回退当前现场来源。
        raw=read(ready.location(FROZEN))
        data=parse(raw)
        self.assertEqual(sha(raw),FROZEN)
        self.assertEqual(len(data['files']),124)
        self.assertEqual(data['sources'],sha(compact(data['files'])))
        self.assertFalse(data['dispatch_allowed'])
        self.assertNotIn(str(gate.HERE/'h2_authority.py'),data['files'])
        self.assertIn(str(gate.WAVE/'ex030-cache/fixture.py'),data['files'])
        self.assertIn(str(gate.WAVE/'ex030-external/baseline.py'),data['files'])

    def test_no_authority(self):
        with patch.object(ready,'materials',side_effect=AssertionError),patch.object(ready,'claim',side_effect=AssertionError):
            with self.assertRaisesRegex(ValueError,'未分别核准'):
                ready.inspect(NAME)
        for pin in (FROZEN.upper(),None,'../'+FROZEN,FROZEN[:-1]):
            with self.assertRaises(ValueError):
                ready.location(pin)


class Model(unittest.TestCase):
    operator_module='h2_operator'
    chain_module='h2_operator_chain'

    def setUp(self):
        stack=ExitStack()
        self.addCleanup(stack.close)
        tmp=Path(stack.enter_context(TemporaryDirectory(dir=ready.BASE)))
        stack.enter_context(patch.object(ready,'BASE',tmp))
        stack.enter_context(patch.object(gate,'JOURNALS',tmp))
        self.script=tmp/'source.txt'
        self.script.write_bytes(b'line\r\n')
        stack.enter_context(patch.object(gate,'source_map',side_effect=lambda:{str(self.script):sha(read(self.script))}))
        self.data=ready.cohort(gate.source_map())
        self.pin=sha(compact(self.data))
        self.manifest=ready.location(self.pin)
        claim(self.manifest,self.data)
        self.operator=tmp/('model_'+SESSION+'.jsonl')
        self.issuer=tmp/('model_'+ISSUER+'.jsonl')
        self.model=dict(type='model_change',id='m',provider='cyxbmw',modelId='gpt-6.2-sol')
        self.level=dict(type='thinking_level_change',id='t',thinkingLevel='high')
        self.response=dict(type='message',id='r',message=dict(role='assistant',provider='cyxbmw',
                           model='gpt-6.2-sol',thinkingLevel='high'))
        action=dict(type='toolCall',name='bash',id='check',arguments=dict(command=ready.COMMAND+'qualify'))
        self.response.update(timestamp='2023-11-14T22:13:10Z')
        self.response['message']['content']=[action]
        self.prefix=lines(dict(type='session',id=SESSION),self.model,self.level,self.response)
        self.operator.write_bytes(self.prefix)
        self.ref=dict(cohort=self.pin,prefix=ready.journal_prefix(SESSION,self.operator))
        self.qualification=dict(scope='h2-operator-only',operator=SESSION,journal=str(self.operator),
                                readiness=self.ref,dispatch_allowed=False)
        self.receipt=dict(type='message',id='q',parentId='r',timestamp='2023-11-14T22:13:14Z',message=dict(
            role='toolResult',toolCallId='check',toolName='bash',isError=False,
            content=[dict(type='text',text=compact(self.qualification).decode())]))
        self.operator.write_bytes(self.prefix+lines(self.receipt))
        # 以下两份数据只留在内存；会话结构仅位于自动回收的项目临时目录。
        start=500*HZ
        self.plan=compact(dict(name=NAME,scope='h2-external-once',scenario='H2',start=str(start),target=gate.IMAGE,
                               candidate=gate.PIN,runtime=gate.RUNTIME_PIN,operator=SESSION,journal=str(self.operator),
                               inputs=gate.INPUT_PIN,sources=self.data['sources'],dispatch_allowed=True))
        header=lines(dict(type='session',id=ISSUER))
        user=lines(dict(type='message',id='u',timestamp='2023-11-14T22:13:20Z',message=dict(role='user',
                        timestamp=1700000000000,content=[dict(type='text',text='确认桌面空闲')])))
        self.initial=header+user
        confirm=dict(journal=str(self.issuer),id='u',offset=len(header),length=len(user),sha256=sha(user),
                     start_wall_ns=1700000001000000000)
        self.g=dict(plan=sha(self.plan),run=NAME,operator=SESSION,journal=str(self.operator),model='cyxbmw/gpt-6.2-sol',
                    thinking='high',windows_session=2,idle_confirmed=True,issuer=ISSUER,confirmed=start-HZ,start=start,
                    stamp=123,prepare_until=start+300*HZ,confirmation=confirm,readiness=self.ref)
        self.request=dict(name=NAME,start=start,plan=sha(self.plan),grant=sha(compact(self.g)),image=gate.IMAGE,binding=gate.binding())
        cmd=ready.COMMAND+'inspect --run '+NAME
        tool=dict(type='toolCall',name='bash',id='invocation',arguments=dict(command=cmd))
        self.call=dict(type='message',id='a',timestamp='2023-11-14T22:13:22Z',message=dict(role='assistant',content=[tool]))
        self.report=ready.report(self.request,self.g,start+2*HZ)
        self.result=dict(type='message',id='b',parentId='a',timestamp='2023-11-14T22:13:24Z',message=dict(role='toolResult',
                         toolCallId='invocation',toolName='bash',isError=False,content=[dict(type='text',text=compact(self.report).decode())]))
        self.issuer.write_bytes(self.initial+lines(self.call,self.result))
        self.now=start+4*HZ

    def validate(self):
        with patch.object(gate,'pins',return_value=(self.request['plan'],self.request['grant'])):
            return gate.validate(NAME,self.plan,compact(self.g),SESSION,self.operator,gate.sources(),self.now)

    def test_integrated(self):
        self.assertEqual(self.validate(),(self.request,self.g))
        gate.confirmation(self.g,preparing=False)
        with patch.object(gate,'tick',return_value=self.now),patch.object(gate.time,'time_ns',return_value=1700000005000000000):
            gate.confirmation(self.g,preparing=True)
        self.issuer.write_bytes(self.initial)
        with self.assertRaisesRegex(ValueError,'唯一的独立核对'):
            self.validate()

    def test_cross_batch(self):
        from h2_runtime import RUNTIME_PIN as old
        # 就算内存中计划、批准均按旧包重新计算摘要，仍应在资格检查之前拒绝。
        raw=compact(dict(parse(self.plan),runtime=old))
        doc=compact(dict(self.g,plan=sha(raw)))
        with patch.object(gate,'pins',return_value=(sha(raw),sha(doc))), \
             patch.object(ready,'check_readiness',side_effect=AssertionError),self.assertRaisesRegex(ValueError,'本次 H2'):
            gate.validate_documents(NAME,raw,doc,SESSION,self.operator,gate.sources(),self.now)
        # 就算原日志资格工具行与旧批一致，来源和当前清单不能认可旧材料。
        ref=dict(self.ref,cohort=FROZEN)
        receipt=deepcopy(self.receipt)
        receipt['message']['content'][0]['text']=compact(dict(self.qualification,readiness=ref)).decode()
        self.operator.write_bytes(self.prefix+lines(receipt))
        other=dict(self.g,readiness=ref)
        ready.qualification_receipt(other)
        with patch.object(ready,'location',return_value=self.manifest),self.assertRaisesRegex(ValueError,'冻结原件'):
            ready.check_readiness(other,gate.sources())

    def test_content_locks(self):
        with ExitStack() as stack:
            ready.check_readiness(self.g,gate.sources(),stack=stack)
            for p in (self.script,self.manifest):
                with self.assertRaises(PermissionError),p.open('ab'):
                    pass
            with self.operator.open('ab') as f:
                f.write(lines(dict(self.response,id='other')))
            self.validate()
        self.script.write_bytes(b'line\n')
        with self.assertRaises(ValueError):
            ready.check_readiness(self.g,gate.sources())

    def test_freeze_never_repairs(self):
        fixture=dict(self.data,qualification=dict(binding=gate.binding(),dispatch_allowed=False))
        with patch(self.operator_module+'.preflight',return_value=fixture),patch.object(ready,'claim',side_effect=AssertionError):
            self.assertEqual(ready.materials(freeze=True)['cohort'],self.pin)
            self.manifest.write_bytes(b'incomplete')
            with self.assertRaisesRegex(ValueError,'冻结原件'):
                ready.materials(freeze=True)
            self.assertEqual(read(self.manifest),b'incomplete')

    def test_source_change_during_locks(self):
        with patch.object(gate,'sources',return_value='0'*64),ExitStack() as stack,self.assertRaisesRegex(ValueError,'占用途中'):
            ready.check_cohort(self.pin,self.data['sources'],stack=stack)

    def test_prefix(self):
        ref=self.ref
        for bad in (None,{},dict(ref,other=True),dict(ref,prefix=dict(ref['prefix'],length=True)),
                    dict(ref,prefix=dict(ref['prefix'],length=len(self.prefix)+1)),
                    dict(ref,prefix=dict(ref['prefix'],sha256='a'*64))):
            with self.subTest(bad=bad),self.assertRaises(ValueError):
                ready.check_readiness(dict(self.g,readiness=bad),gate.sources())
        self.operator.write_bytes(self.prefix.replace(b'"r"',b'"s"'))
        with self.assertRaisesRegex(ValueError,'原日志前缀'):
            self.validate()

    def test_switch_and_restore(self):
        for change,original in [(dict(self.model,modelId='other'),self.model),(dict(self.level,thinkingLevel='low'),self.level),
                                (dict(self.response,message=dict(self.response['message'],model='other')),self.response)]:
            with self.assertRaises(ValueError):
                gate.operator(self.prefix+lines(dict(change,id='x'),dict(original,id='y')),SESSION)
        with self.assertRaises(ValueError):
            gate.operator(self.prefix+lines(self.response),SESSION)

    def test_qualification_must_complete(self):
        self.operator.write_bytes(self.prefix)
        with self.assertRaisesRegex(ValueError,'缺完整回执'):
            self.validate()
        wrong=deepcopy(self.receipt)
        wrong['message']['content'][0]['text']=compact(dict(self.qualification,operator=ISSUER)).decode()
        for row in (wrong,dict(self.receipt,parentId='other'),dict(self.receipt,timestamp='2023-11-14T22:13:30Z'),
                    dict(self.receipt,message=dict(self.receipt['message'],isError=True))):
            self.operator.write_bytes(self.prefix+lines(row))
            with self.assertRaises(ValueError):
                self.validate()

    def test_inspect_requires_original_issuer(self):
        # 仅在模拟路径上提供内存字节，绝不创建正式计划、批准或消费文件。
        base=self.operator.parent
        plan,approval=base/'unused-plan',base/'unused-approval'
        def model_read(path):
            return {plan:self.plan,approval:compact(self.g)}[path] if path in (plan,approval) else read(path)
        with patch.object(gate,'pins',return_value=(self.request['plan'],self.request['grant'])), \
             patch.object(gate,'locations',return_value=(base/'unused-slot',base/'unused-root',plan,approval)), \
             patch(self.chain_module+'.folder',return_value=base/'unused-work'),patch.object(ready,'tick',return_value=self.now), \
             patch.object(ready,'materials',return_value=self.data),patch.object(ready,'regular',side_effect=lambda p:p), \
             patch.object(ready,'read',side_effect=model_read),patch.object(ready,'hold_sources') as hold, \
             patch.object(gate,'journal_path',return_value=self.issuer),patch.dict(ready.os.environ,PI_SESSION_ID=SESSION):
            with self.assertRaisesRegex(ValueError,'原独立签发会话'):
                ready.inspect(NAME)
            hold.assert_not_called()
            with patch.dict(ready.os.environ,PI_SESSION_ID=ISSUER):
                result=ready.inspect(NAME)
                self.assertEqual(result,dict(self.report,checked=self.now))
                hold.assert_called_once()
        self.assertFalse(plan.exists() or approval.exists())

    def prepare_model(self,after):
        # 仅在临时夹具中测等待者的核验顺序。计划和批准没有磁盘文件，整包占用单独实测。
        base=self.operator.parent
        plan,grant=base/'unused-plan',base/'unused-grant'
        docs={plan:self.plan,grant:compact(self.g)}
        regular,lock=ready.regular,ready.lock_file
        def model_lock(stack,path,pin):
            if path in docs:
                self.assertEqual(sha(docs[path]),pin)
            else:
                lock(stack,path,pin)
        def occupy(stack):
            # 到这里必须仍占用模型来源和冻结清单；操作对象仅为临时文件。
            for p in (self.script,self.manifest):
                with self.assertRaises(PermissionError),p.open('ab'):
                    pass
            return after()
        with ExitStack() as stack,patch.object(gate,'pins',return_value=(self.request['plan'],self.request['grant'])), \
             patch.object(gate,'locations',return_value=(None,None,plan,grant)), \
             patch.object(ready,'read',side_effect=lambda p:docs[p] if p in docs else read(p)), \
             patch.object(ready,'regular',side_effect=lambda p:p if p in docs else regular(p)), \
             patch.object(ready,'lock_file',side_effect=model_lock),patch.object(ready,'hold_package',side_effect=occupy), \
             patch.object(gate,'tick',side_effect=lambda:self.now), \
             patch.object(gate.time,'time_ns',side_effect=lambda:self.g['confirmation']['start_wall_ns']+
                          (self.now-self.request['start'])*100),patch.object(ready,'claim',side_effect=AssertionError):
            ready.hold_sources(stack,self.request,self.g)
        self.assertFalse(plan.exists() or grant.exists())

    def test_expiry_during_occupation(self):
        self.validate()
        end=self.g['prepare_until']
        def finish(at):
            self.now=at
            return dict(binding=gate.binding())
        self.prepare_model(lambda:finish(end-1))
        self.now=self.request['start']+4*HZ
        with self.assertRaisesRegex(ValueError,'准备期已过'):
            self.prepare_model(lambda:finish(end))

    def test_new_input_during_occupation(self):
        self.validate()
        def change():
            with self.issuer.open('ab') as stream:
                stream.write(lines(dict(type='message',id='next',message=dict(role='user'))))
            return dict(binding=gate.binding())
        with self.assertRaisesRegex(ValueError,'新用户指令'):
            self.prepare_model(change)

    def test_crossed_occupation(self):
        self.validate()
        with self.assertRaisesRegex(ValueError,'跨批'):
            self.prepare_model(lambda:dict(binding=dict(gate.binding(),hello='previous')))
        self.request['binding']=None
        with self.assertRaisesRegex(ValueError,'跨批'):
            self.prepare_model(lambda:self.fail('不应占用整包'))

    def test_unique_inspection(self):
        wrong=deepcopy(self.call)
        wrong['message']['content'][0]['arguments']['command']+=' --other'
        for rows in ((wrong,self.result),(self.call,), (self.result,self.call),(self.call,self.result,self.result),
                     (self.call,self.call,self.result),(self.call,dict(self.result,parentId='other')),
                     (self.call,dict(self.result,message=dict(self.result['message'],isError=True)))):
            self.issuer.write_bytes(self.initial+lines(*rows))
            with self.assertRaises(ValueError):
                self.validate()

    def test_inspection_identity_and_time(self):
        for key,value in [('cohort','other'),('issuer',SESSION),('operator',ISSUER),('run','old'),('checked',self.now+1),
                          ('checked',True),('plan','old'),('grant','old'),('dispatch_allowed',True)]:
            row=deepcopy(self.result)
            row['message']['content'][0]['text']=compact(dict(self.report,**{key:value})).decode()
            self.issuer.write_bytes(self.initial+lines(self.call,row))
            with self.subTest(key=key),self.assertRaises(ValueError):
                self.validate()
        row=dict(self.result,timestamp='2023-11-14T22:13:50Z')
        self.issuer.write_bytes(self.initial+lines(self.call,row))
        with self.assertRaisesRegex(ValueError,'墙钟'):
            self.validate()

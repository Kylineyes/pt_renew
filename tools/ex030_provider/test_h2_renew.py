"""修复版 H2：只读已有材料；授权、时间、回执失配测试仅用模型。"""
from contextlib import ExitStack
from copy import deepcopy
import importlib
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

import h2_renew_chain as chain
import h2_renew as batch
import h2_live_gate as old
import test_h2_readiness as original
import test_h2_entry as frames
from h2_candidate import parse, read, sha
from h2_ownership import compact

AVAILABLE=chain.DEST.is_dir()
if AVAILABLE:
    chain.checked_paths()
    with patch.object(sys,'dont_write_bytecode',True),patch.object(sys,'path',[str(chain.DEST),*sys.path]):
        modules={k:importlib.import_module('r1_'+k) for k in chain.MODULES}
    gate=modules['h2_live_gate']
    ready=modules['h2_readiness']


@unittest.skipUnless(AVAILABLE,'仅在保留派生链的本机回放')
class RenewModel(original.Model):
    operator_module='r1_h2_operator'
    chain_module='r1_h2_operator_chain'

    def setUp(self):
        # 复用旧版全部拒绝模型；切换仅限本测试模块，模拟材料不占正式证据槽。
        stack=ExitStack()
        self.addCleanup(stack.close)
        stack.enter_context(patch.multiple(original,gate=gate,ready=ready))
        stack.enter_context(patch.object(ready,'BASE',batch.EV.parent))
        super().setUp()

    def test_old_summary(self):
        for key in ('candidate','target','runtime','inputs'):
            value=dict(candidate=old.PIN,target=old.IMAGE,runtime=old.RUNTIME_PIN,inputs=old.INPUT_PIN)[key]
            plan=compact(dict(parse(self.plan),**{key:value}))
            grant=compact(dict(self.g,plan=sha(plan)))
            with self.subTest(key=key),patch.object(gate,'pins',return_value=(sha(plan),sha(grant))), \
                 patch.object(ready,'check_readiness',side_effect=AssertionError),self.assertRaisesRegex(ValueError,'本次 H2'):
                gate.validate(original.NAME,plan,grant,original.SESSION,self.operator,gate.sources(),self.now)

    def test_old_command(self):
        from h2_readiness import COMMAND
        call=deepcopy(self.call)
        call['message']['content'][0]['arguments']['command']=COMMAND+'inspect --run '+original.NAME
        self.issuer.write_bytes(self.initial+original.lines(call,self.result))
        with self.assertRaisesRegex(ValueError,'唯一的独立核对'):
            self.validate()


@unittest.skipUnless(AVAILABLE,'仅在保留派生链的本机回放')
class FrameModel(unittest.TestCase):
    # 复用逐帧内存模型，仍保留旧样本各自异源的 PID、时间和路径，不构造现场成功记录。
    model=frames.Entry.model
    test_dual=frames.Entry.test_dual
    test_actions=frames.Entry.test_actions
    test_pair=frames.Entry.test_pair
    test_mismatch=frames.Entry.test_mismatch
    test_budgets=frames.Entry.test_budgets
    test_qt=frames.Entry.test_qt

    @classmethod
    def setUpClass(cls):
        from h2_candidate import pinned
        cls.build=parse(pinned(batch.EV/'manifest.json',batch.PIN))
        cls.audit=frames.load_checks()[0]
        dual=modules['h2_dual']
        samples=modules['h2_sample']
        cls.enterClassContext(patch.multiple(frames,OUT=batch.OUT,reader_cmd=batch.reader_cmd,phase=dual.phase,
            budget=dual.budget,compare=dual.compare,check_pulse=dual.check_pulse,check_windows=samples.check_windows,
            pair=samples.pair))

    def test_old_host(self):
        _,data=self.model(2)
        for change in (dict(image=str(batch.old.EXE)),dict(sha256=batch.old.IMAGE)):
            with self.assertRaises(ValueError):
                frames.compare(**dict(data,target=dict(data['target'],**change)))


@unittest.skipUnless(AVAILABLE,'仅在保留派生链的本机回放')
class Material(unittest.TestCase):
    def test_roles(self):
        self.assertEqual(gate.ONCE,old.ONCE)
        self.assertEqual(gate.locations(original.NAME),old.locations(original.NAME))
        self.assertEqual(ready.COMMAND,'python -X utf8 -I -S -B build/priority-one/h2-renew1/r1_h2_readiness.py --project-pve ')
        for name,module in modules.items():
            self.assertEqual(Path(module.__file__),chain.DEST/('r1_'+name+'.py'))
        holder=modules['h2_live_owner']
        operator=modules['h2_operator']
        audit=modules['review_h2']
        self.assertEqual(holder.TARGET,[str(batch.EXE),'--external-h2'])
        self.assertEqual(holder.INPUT,batch.OUT/'inputs')
        self.assertIs(audit.check_binding,modules['h2_coordinator'].check_binding)
        self.assertIs(audit.settle,holder.settle)
        self.assertIs(audit.audit_operator,operator.audit_operator)
        self.assertIs(modules['h2_replay'].confirm_caps,batch.confirm_caps)
        for role in ('watch','outer'):
            command=modules['h2_operator_chain'].command(original.NAME,role)
            self.assertEqual(Path(command[6]),Path(operator.__file__))
        self.assertEqual(Path(holder.command(original.NAME)[6]),Path(holder.__file__))
        for module in (holder,operator,audit):
            self.assertEqual(module.ENTRY,batch.EV)
            self.assertEqual(module.PIN,batch.PIN)
            self.assertEqual(module.RUNTIME_PIN,batch.RUNTIME_PIN)

    def test_reader_and_package(self):
        dual=modules['h2_dual']
        self.assertEqual(dual.OUT,batch.OUT)
        self.assertEqual((len(dual.READS),len(dual.ACTIONS)),(15,10))
        for n in dual.READS:
            phase=dual.phase(n)
            cmd=modules['h2_port'].reader_cmd(phase)
            self.assertEqual(cmd,modules['h2_sample'].reader_cmd(phase))
            if n<16:
                self.assertEqual(cmd,[batch.OUT/'move/keys-read.exe',phase,'batch'])
            else:
                self.assertEqual(cmd[-2:],[batch.OUT/'modal/discard-reader.ps1',phase])
        with self.assertRaises(ValueError):
            batch.check_binding(old.binding())
        with self.assertRaises(ValueError):
            batch.check_package(parse(read(batch.warm.DEST/'manifest.json')))
        with self.assertRaises(ValueError):
            batch.qualification(parse(read(batch.warm.DEST/'manifest.json')))

    def test_sources(self):
        files=gate.source_map()
        self.assertTrue(all(files[str(p)]==sha(read(p)) for p in chain.checked_paths()))
        self.assertIn(str(chain.HERE/'h2-rebuild-cli.cjs'),files)
        self.assertNotIn(str(chain.HERE/'h2_renew_authority.py'),files)
        with patch.object(chain,'TEMPLATES','0'*64),self.assertRaisesRegex(ValueError,'原验证链'):
            gate.sources()
        with patch.object(batch,'INPUT_PIN',old.INPUT_PIN),self.assertRaises(ValueError):
            batch.inputs()

    def test_hold(self):
        held=[]
        lock=batch.lock_file
        def collect(stack,path,digest):
            lock(stack,path,digest)
            held.append(path)
        with ExitStack() as stack,patch.object(batch,'lock_file',side_effect=collect):
            result=batch.hold_package(stack)
            self.assertEqual(result['binding'],batch.binding())
            self.assertIs(result['dispatch_allowed'],False)
            self.assertEqual(len(held),len(set(held)))
            self.assertTrue({batch.EXE,batch.OUT/'move/keys-read.exe',batch.OUT/'modal/keys-read.exe',
                             batch.EV/'manifest.json',batch.DEST/'orcad/out/cli/index.js',
                             *(batch.INPUT/n for n in batch.NAMES)}<=set(held))

    def test_real_operator_receipt(self):
        import test_h2_renew_prepare as probe
        report,end=probe.origin(ready)
        self.assertEqual(report['readiness']['prefix']['length'],4131259)
        self.assertEqual(report['readiness']['prefix']['sha256'],
                         'aa1c82568d6fd03dd9a548b829d382b23e77e1d9a06323d0b06ec745c7f4ca6e')
        ready.check_readiness(dict(report,confirmation=dict(start_wall_ns=end)),probe.SOURCE)
        with self.assertRaisesRegex(ValueError,'晚于原起点'):
            ready.qualification_receipt(dict(report,confirmation=dict(start_wall_ns=end-1)))
        with self.assertRaisesRegex(ValueError,'批次变化'):
            ready.check_cohort(probe.COHORT,'0'*64)

    def test_parent_wait(self):
        import test_h2_renew_prepare as probe
        with patch.object(probe,'create',side_effect=AssertionError),patch.object(probe,'claim',side_effect=AssertionError):
            result=probe.review(ready)
            self.assertEqual(result['evidence'],'d4e965f855d1b69b86c65c3e8631665732bc0b48d4c8fbf93428c83433d4ac96')
            self.assertIs(result['dispatch_allowed'],False)
            self.assertEqual(result['original_wait'],0)
            self.assertTrue(0<result['held_ms']<result['wait_ms']<30000)
        original_load=probe.load
        def changed(path):
            data=original_load(path)
            if path.name=='observed.json':
                data['dispatch_allowed']=True
            return data
        with patch.object(probe,'load',side_effect=changed),self.assertRaisesRegex(ValueError,'交接凭据'):
            probe.review(ready)

    def test_no_approval(self):
        self.assertIsNone(gate.APPROVED_PLAN_SHA)
        self.assertIsNone(gate.APPROVED_GRANT_SHA)
        with patch.object(ready,'materials',side_effect=AssertionError),self.assertRaisesRegex(ValueError,'未分别核准'):
            ready.inspect(original.NAME)

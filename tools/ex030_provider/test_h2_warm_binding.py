"""H2 预热包的离线跨端核验。不创建现场槽、签发文件或启动目标。"""
from contextlib import ExitStack
from pathlib import Path
import unittest
from unittest.mock import patch

import h2_coordinator as coordinator
import h2_live_gate as gate
import h2_live_owner as live
import h2_operator as operator
import h2_readiness as ready
import h2_replay as replay
import h2_runtime as old
import h2_warm as warm
import review_h2 as parent
import test_h2_runtime as cli
from h2_candidate import parse, pinned, read, sha
from h2_entry_check import compact
from test_h2_owner import NAME

PREVIOUS='b063877db3b42ce46cc5508ac6c5038a182e0c83ba9444669a78397047020bd7'


class Binding(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.current=parse(pinned(warm.DEST/'manifest.json',warm.RUNTIME_PIN))
        cls.previous=parse(pinned(old.DEST/'manifest.json',old.RUNTIME_PIN))
        cls.request=dict(name=NAME,binding=warm.binding())

    def test_same_consumers(self):
        for module in (gate,coordinator,live,operator,parent):
            self.assertEqual(module.RUNTIME_PIN,warm.RUNTIME_PIN)
        for module in (coordinator,live,replay):
            self.assertIs(module.confirm_caps,warm.confirm_caps)
        self.assertEqual(parent.HELLO,warm.HELLO)
        self.assertIs(parent.verify,live.verify)
        self.assertIs(operator.review,warm.review)
        self.assertNotEqual(old.RUNTIME_PIN,warm.RUNTIME_PIN)
        self.assertEqual(self.current['prior'],old.RUNTIME_PIN)
        self.assertEqual(self.current['script'],warm.SCRIPT)
        self.assertFalse(self.current['dispatch_allowed'])
        for k in ('target','entry','table','readers','node','clock'):
            self.assertEqual(self.current[k],self.previous[k])

    def test_preflight_cannot_mix_bindings(self):
        data=ready.cohort(gate.source_map())
        self.assertEqual(data['binding'],warm.binding())
        with patch.object(ready,'claim',side_effect=AssertionError):
            for change in (dict(runtime=old.RUNTIME_PIN),dict(binding=dict(warm.binding(),hello=old.HELLO))):
                ret=dict(data,qualification=dict(binding=warm.binding(),dispatch_allowed=False),**change)
                with patch.object(operator,'preflight',return_value=ret),self.assertRaisesRegex(ValueError,'预检与冻结'):
                    ready.materials(freeze=True)

    def test_summary_without_origin(self):
        # 旧包的统计也恰为 301、17、0，不能用相同数量猜测是已核新包。
        with patch.object(operator,'review',return_value=old.review()),self.assertRaisesRegex(ValueError,'跨批'):
            operator.preflight()

    def test_previous_read_only(self):
        data=parse(pinned(ready.location(PREVIOUS),PREVIOUS))
        self.assertEqual(data['runtime'],old.RUNTIME_PIN)
        self.assertEqual(data['sources'],sha(compact(data['files'])))
        self.assertEqual(len(data['files']),124)
        for source in (data['sources'],gate.sources()):
            with self.assertRaisesRegex(ValueError,'批次变化'):
                ready.check_cohort(PREVIOUS,source)
        files=gate.source_map()
        self.assertIn(str(gate.HERE/'h2_warm.py'),files)
        self.assertIn(str(gate.HERE/warm.TEMPLATE),files)
        self.assertFalse(any(Path(p).name.startswith('test_') for p in files))

    def test_same_response_is_not_qualification(self):
        def response(name):
            return read(old.ROOT/name/'trace/response-1.raw')
        self.assertEqual(response(old.HELLO),response(warm.HELLO))
        with patch.object(warm,'HELLO',old.HELLO),self.assertRaisesRegex(ValueError,'摘要不符'):
            warm.qualification(self.current)
        with patch.object(warm,'inventory',return_value=old.inventory(old.ROOT/old.HELLO/'trace')), \
             self.assertRaisesRegex(ValueError,'握手帧集合'):
            warm.qualification(self.current)

    def test_crossed_records_before_stage_and_review(self):
        b=warm.binding()
        wrong=dict(runtime=old.RUNTIME_PIN,script=self.previous['script'],hello=old.HELLO,
                   record=sha(read(old.ROOT/old.HELLO/'read.json')),
                   trace=sha(compact(old.inventory(old.ROOT/old.HELLO/'trace'))))
        with patch.object(live,'stage',side_effect=AssertionError),patch.object(parent,'runtime_layout',side_effect=AssertionError):
            for x in (None,{},wrong,dict(b,extra=True),*(dict(b,**{k:v}) for k,v in wrong.items())):
                with self.subTest(fields=x),self.assertRaisesRegex(ValueError,'跨批'):
                    live.stage_runtime(None,dict(binding=x),self.current,None)
                with self.assertRaisesRegex(ValueError,'跨批'):
                    parent.runtime(None,self.current,dict(binding=x))

    def test_mixed_artifacts_before_stage_and_review(self):
        mixed=[self.previous,dict(self.current,script=self.previous['script']),dict(self.current,dispatch_allowed=True)]
        for k in ('orcad.js','.version','computer-sidecar.js','orcad-server.js'):
            mixed.append(dict(self.current,slot=dict(self.current['slot'],**{k:self.previous['slot'][k]})))
        with patch.object(live,'stage',side_effect=AssertionError),patch.object(parent,'runtime_layout',side_effect=AssertionError):
            for data in mixed:
                with self.assertRaisesRegex(ValueError,'预热包'):
                    live.stage_runtime(None,self.request,data,None)
                with self.assertRaisesRegex(ValueError,'预热包'):
                    parent.runtime(None,data,self.request)

    def test_original_isolated_copy(self):
        # 只复算原临时副本清单，不新建第二份整包，也不把内存身份当作进程证据。
        path=warm.EVIDENCE.parent/'h2-warm-binding/model-copy.json'
        record=parse(pinned(path,'31acbe5eab689f7f8ec6244e4e8a3de99cc81e70bcf443a00532633ef2e2c36d'))
        root=Path(record['root'])
        data=self.current
        self.assertFalse(root.exists() or record['dispatch_allowed'])
        self.assertEqual(record['scope'],'isolated-copy-and-model-only')
        self.assertEqual(record['runtime'],warm.RUNTIME_PIN)
        self.assertEqual(record['removed'],174072063)
        self.assertTrue(root.parent==old.ROOT and root.name.startswith('model-h2-'))
        cohort=parse(pinned(ready.location(record['cohort']),record['cohort']))
        self.assertEqual(cohort['binding'],warm.binding())
        config=f"node={root/parent.NODE_REL}\ncli={root/'orcad/out/cli/index.js'}\nuser-data={root/'profile'}\n".encode()
        files={'orcad/'+key:value for key,value in data['slot'].items()}
        files.update({parent.NODE_REL.as_posix():data['node'],'bin/runtime.ps1':warm.SCRIPT,
                      'bin/read-clock.node':data['clock'],'bin/orca.exe':data['slot']['bin/orca.exe'],
                      'bin/orca-launcher.cfg':sha(config)})
        self.assertEqual(files,record['files'])

    def test_qualification_held_without_launch(self):
        with ExitStack() as stack,patch.object(warm,'lock_file',wraps=warm.lock_file) as locked:
            self.assertEqual(warm.hold_package(stack),dict(files=301,children=17,remaining=0,
                             dispatch_allowed=False,binding=warm.binding()))
            actual={call.args[1]:call.args[2] for call in locked.call_args_list}
            self.assertEqual(len(actual),322)
            self.assertEqual(actual[warm.DEST/'runtime.ps1'],warm.SCRIPT)
            self.assertEqual(actual[old.ROOT/warm.HELLO/'read.json'],warm.RECORD)
            for name,pin in self.current['slot'].items():
                self.assertEqual(actual[warm.DEST/'orcad'/name],pin)

    def test_warm_cli_rejects_all_invalid_frames(self):
        cli.Runtime().check_cli(warm.DEST)

    def test_no_admission(self):
        self.assertFalse(gate.ONCE.exists())
        with patch('subprocess.Popen',side_effect=AssertionError),patch.object(live,'claim',side_effect=AssertionError):
            for f in (gate.read_authority,ready.inspect,live.launch,live.child,parent.review):
                with self.assertRaisesRegex(ValueError,'未分别核准'):
                    f(NAME)
            for action in ('start','watch','outer','wait','ack','end'):
                with self.assertRaisesRegex(ValueError,'未分别核准'):
                    operator.run(action,NAME)
        self.assertFalse(gate.ONCE.exists())

"""新库与无窗握手原件回放，不运行任何目标或读端。"""
from pathlib import Path
import runpy
import unittest
from h2_rebuild_check import VERSION,PIN,verify,locations,source
from h2_candidate import read,sha,identity,parse,Reject,pinned,require
from h2_ownership import compact

OUT,EV = locations(VERSION)


@unittest.skipUnless(EV.is_dir(),'仅在保留原件的本机回放')
class Rebuild(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.manifest=parse(pinned(EV/'manifest.json',PIN))
        code=pinned(EV/'checker.py','24b7aa00efcf2b7a63a61371be8ca146f5b3c6ec2734a036fadade00a939fdad')
        require(code==source(),'派生核验器偏离模板')
        cls.check=runpy.run_path(str(EV/'checker.py'))

    def test_materials(self):
        verify(VERSION,PIN)
        files={p.relative_to(EV).as_posix():identity(read(p)) for p in EV.rglob('*') if p.is_file()}
        self.assertEqual(len(files),95)
        self.assertEqual(sha(compact(files)),'e3e56dc094ff1d6eed72c892d64255bf4f661fbc6e30c023333f6c03a322bdc0')
        self.assertIs(self.manifest['dispatch_allowed'],False)
        with self.assertRaises(Reject):
            verify(VERSION,'0'*64)
        with self.assertRaises(Reject):
            locations('v1')

    def test_original_waits(self):
        cases=self.check['CASES']
        results=[self.check['review'](p.name,self.manifest) for p in EV.glob('check-*')]
        self.assertEqual(len(results),len(cases))
        self.assertEqual({r['case']:r['waits'] for r in results},{k:[v,v] for k,v in cases.items()})
        self.assertFalse(any(r['dispatch_allowed'] for r in results))

    def test_runtime_only(self):
        import h2_rebuild_runtime as runtime
        with self.assertRaises(Reject):
            runtime.verify(runtime.warm.RUNTIME_PIN)
        with self.assertRaises(Reject):
            runtime.rebind('重复重复','重复','替换')
        status=runtime.review()
        self.assertEqual((status['files'],status['children'],status['remaining']),(301,17,0))
        self.assertIs(status['dispatch_allowed'],False)
        self.assertEqual(status['binding']['runtime'],runtime.RUNTIME_PIN)
        self.assertNotEqual(status['binding']['hello'],runtime.warm.HELLO)

    def test_preload_only(self):
        self.assertIn('读取器预热超时',read(EV/'readers.log').decode('utf8'))
        phases=[p for _,p,_ in self.check['ROUTE']]+['business','control','exit']
        for phase in phases:
            row=parse(read(EV/'no-query-v2'/(phase+'.json')))
            args=list(map(str,self.check['reader_cmd'](phase)))
            self.assertEqual(row['args'],args)
            self.assertEqual(Path(row['child']['image']),Path(args[0]))
            self.assertEqual(row['ready'],f"{phase}-batch:{row['child']['pid']}:query=false\r\n")
            self.assertTrue(row['start']<=row['created']<row['tick']<row['end'])
            self.assertLess(row['tick']-row['created'],4_000_000_000)
            self.assertEqual((row['wait'],row['stdout'],row['stderr']),(24,'',''))
            self.assertFalse({'failure','forced'} & row.keys())

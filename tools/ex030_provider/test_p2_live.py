"""无窗验证 P2 计划、空参 CLI、单次消费、时钟与失败留证。不生成现场许可。"""
from pathlib import Path
import shutil
import subprocess as sp
import tempfile
import time
import unittest
from unittest.mock import patch
from uuid import uuid4

from guest_probe import configure
from guest_runtime import digest,simple_env
import p2_plan as plans
from p2_port import Step,arguments,budget,grant,stable
from read_build import NODE_REL
from review_p2 import timing


class TestLive(unittest.TestCase):
    def test_plan(self):
        with tempfile.TemporaryDirectory(dir=plans.BASE) as tmp,patch.object(plans,'BASE',Path(tmp)):
            for mode in plans.BUILDS:
                plans.qualify(mode)
                name = 'ex030-'+uuid4().hex
                permit = plans.plan(mode,name,'offline',time.perf_counter_ns())
                plans.fresh(permit)
                path = Path(tmp)/(name+'.plan.json')
                plans.save(path,permit)
                self.assertEqual(plans.load(mode,name,digest(path)),permit)
                with self.assertRaises(ValueError):
                    plans.load(mode,name,'0'*64)
                plans.save(Path(tmp)/(permit['build']+'.once'),{})
                with self.assertRaises(ValueError):
                    plans.fresh(permit)
                with self.assertRaises(FileExistsError):
                    plans.save(path,permit)

    def test_empty_cli(self):
        for mode,(source,_,_) in plans.BUILDS.items():
            with tempfile.TemporaryDirectory(dir=plans.BASE) as tmp:
                root = Path(tmp)
                env = dict(simple_env(root),EX030_ROOT=tmp,EX030_READ='1')
                if mode in ('continuation','finish','transition'):
                    env['EX030_DISCARD'] = mode
                launcher = root/'bin/orca.exe'
                launcher.parent.mkdir()
                shutil.copyfile(source/'orcad/bin/orca.exe',launcher)
                configure(root,source/NODE_REL,source/'orcad/out/cli/index.js')
                result = sp.run([launcher,'--p2-once'],env=env,cwd=root,input=b'[]',capture_output=True,
                                timeout=8,creationflags=sp.CREATE_NO_WINDOW)
                self.assertEqual((result.returncode,result.stdout),(1,b'p2-ready:no-query\n'))
                self.assertIn('目标参数不符'.encode(),result.stderr)

    def test_single_use(self):
        owner = unittest.mock.Mock()
        with tempfile.TemporaryDirectory(dir=plans.BASE) as tmp:
            owner.root = owner.slot = Path(tmp)
            step = Step(owner,'select','initial',2)
            with patch.object(step,'once',side_effect=ValueError('未知')) as execute:
                with self.assertRaisesRegex(ValueError,'未知'):
                    step.run()
                with self.assertRaisesRegex(ValueError,'已消费'):
                    step.run()
                execute.assert_called_once()
                self.assertTrue((owner.slot/'initial.json').exists())

    def test_time(self):
        self.assertGreater(budget(10,509,1000),0)
        for now in (9,510,511):
            with self.assertRaises(ValueError):
                budget(10,now,1000)
        m = dict(start=10,guard=11,joined=25,checked=30,armed=35,post=600)
        for label,p in [('cli',12),('reader',13),('action',500)]:
            for key,stamp in [('launch',1),('ready',4),('publish',p),('first',p+4),('stdout_eof',p+5),
                              ('stderr_eof',p+6),('waited',p+7),('complete',p+8)]:
                m[label+'_'+key] = stamp
        self.assertEqual(timing(m,1000,502)['issue_ms'],492)
        for bad in [dict(checked=501),dict(cli_first=11),dict(action_publish=503),dict(reader_waited=32)]:
            with self.assertRaises(ValueError):
                timing(m|bad,1000,502)

    def test_args(self):
        with self.assertRaises(ValueError):
            arguments('enter',2,3)
        data = grant('select','test',dict(pid=11,birth=123),12,(13,14),15,16,17)
        self.assertEqual(data,b'select-ft-once:test:11:123:12:13:14:15:16:17')
        audit = plans.load_checks()[0]
        state = dict(qt=dict(ms=1),stamp=20)
        stable(audit,state,dict(state,qt=dict(ms=2)))
        for bad in [dict(stamp=21),dict(qt=dict(ms=0)),dict(qt=dict(ms=2,focus='other'))]:
            with self.assertRaises(ValueError):
                stable(audit,state,state|bad)


if __name__=='__main__':
    unittest.main()

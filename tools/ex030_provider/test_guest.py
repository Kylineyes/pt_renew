"""独立构建包的离线回归；不执行上游构建，不启动任何 Orca 实例。"""
import json
import os
from pathlib import Path
import subprocess as sp
from tempfile import TemporaryDirectory
import unittest

from guest_probe import accept_ready, confirm_caps, configure
from guest_runtime import checkout, digest, install_tools, require_guest, verify_inputs
from pack_runtime import KIT, PAYLOAD, portable
from verify_pipe import verify


class GuestTest(unittest.TestCase):
    def test_ready(self):
        info = dict(pid=25, runtimeId='aa88-19', source='local-id', endpoint=r'\\.\pipe\orca-25-aa88')
        self.assertEqual(accept_ready(json.dumps(info),25),info)
        for patch in [dict(pid=26), dict(runtimeId='other'), dict(source=''), dict(endpoint='localhost:6768'),
                      dict(endpoint=info['endpoint']+'-old'), dict(extra=True),dict(pid=True)]:
            with self.subTest(patch=patch), self.assertRaises(ValueError):
                accept_ready(json.dumps(info|patch),25)

    def test_caps(self):
        actions = dict.fromkeys(('click','hotkey','typeText','pressKey','setValue'),False)
        result = dict(platform='win32',provider='orca-computer-use-windows',
                      supports=dict(observation=dict(screenshot=False),windows=dict(targetById=True),actions=actions))
        answer = dict(ok=True,_meta=dict(runtimeId='first'),result=result)
        confirm_caps(json.dumps(answer),'first')
        for patch in [dict(ok=1),dict(ok=False),dict(error='拒绝'),dict(_meta=dict(runtimeId='second')),
                      dict(result=result|dict(platform='linux'))]:
            with self.assertRaises(ValueError):
                confirm_caps(json.dumps(answer|patch),'first')
        for key in actions:
            actions[key] = True
            with self.assertRaises(ValueError):
                confirm_caps(json.dumps(answer),'first')
            actions[key] = False

    def test_cfg(self):
        with TemporaryDirectory(dir=KIT) as tmp:
            root = Path(tmp)
            (root/'bin').mkdir()
            configure(root,root/'node.exe',root/'index.js')
            lines = (root/'bin/orca-launcher.cfg').read_text('utf-8').splitlines()
            self.assertEqual(lines,['node='+str(root/'node.exe'),
                                    'cli='+str(root/'index.js'),'user-data='+str(root/'profile')])
            with self.assertRaises(FileExistsError):
                configure(root,root/'node.exe',root/'index.js')

    def test_no_host(self):
        expected = digest(PAYLOAD/'manifest.json')
        origin = verify_inputs(PAYLOAD,expected)
        with self.assertRaisesRegex(ValueError,'来源系统'):
            require_guest(origin,True)
        with self.assertRaisesRegex(ValueError,'确认'):
            require_guest(origin,False)
        with self.assertRaisesRegex(ValueError,'清单'):
            verify_inputs(PAYLOAD,'0'*64)
        for name in ('guest_runtime.py','guest_probe.py'):
            self.assertEqual((PAYLOAD/name).read_text('utf-8'),Path(__file__).with_name(name).read_text('utf-8'))

    def test_component(self):
        with TemporaryDirectory(dir=KIT) as tmp:
            verify(portable_tools=install_tools(PAYLOAD,Path(tmp)))

    def test_source(self):
        # 只检出和校验 Git，不安装依赖或执行仓库脚本。
        with TemporaryDirectory(dir=KIT) as tmp:
            env = dict(os.environ,GIT_CONFIG_NOSYSTEM='1',GIT_CONFIG_GLOBAL='NUL',GIT_TERMINAL_PROMPT='0')
            repo = checkout(PAYLOAD,Path(tmp),env)
            def git(*args):
                return sp.check_output(['git',*args],cwd=repo,env=env).decode().splitlines()
            self.assertEqual(len(git('ls-files')),37356)
            expected = portable()
            keys = {k for k in expected if k.startswith('src/')}
            self.assertEqual({line[3:] for line in git('status','--porcelain')},keys)
            for key in keys:
                self.assertEqual((repo/key).read_bytes(),expected[key])
            self.assertEqual(digest(repo/'pnpm-lock.yaml'),
                             'a2213dc92d6dfc09fd524b18daf2a77b8a80c9aa81d370dbe869ea4add8bf7e3')


if __name__=='__main__':
    unittest.main()

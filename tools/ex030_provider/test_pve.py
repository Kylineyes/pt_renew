"""PVE 构建及资格查询的非现场回归；不启动候选，不创建监听。"""
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import pve_build as build
import pve_probe as probe


class PveTests(unittest.TestCase):
    def test_scope(self):
        with self.assertRaisesRegex(ValueError,'用户确认'):
            build.check_machine(False)
        with patch.object(build,'fingerprint',return_value='other'):
            with self.assertRaisesRegex(ValueError,'不是已确认'):
                build.check_machine(True)

    def test_overlay(self):
        build.check_machine(True)
        repo = build.ROOT/'src'
        env = build.environment(build.ROOT)
        self.assertFalse({'ORCA_USER_DATA','ORCA_USER_DATA_PATH','NODE_OPTIONS','ELECTRON_RUN_AS_NODE'} & env.keys())
        build.check_source(repo,env)
        files = build.overlay_files(repo,env)
        self.assertEqual(len(files),13)
        self.assertIn(b'ex030:stop-provider',files[build.SIDECAR])
        self.assertIn(b'enableWebSocket:false',files['src/main/orcad/host-runtime/pipe-entry.ts'])
        files[build.SIDECAR] += b'\n'
        with patch.object(build,'overlay_files',return_value=files):
            with self.assertRaisesRegex(ValueError,'覆盖内容不符'):
                build.check_source(repo,env)

    def test_env(self):
        with tempfile.TemporaryDirectory(dir=build.ROOT) as tmp:
            root = Path(tmp)
            env = dict(build.simple_env(root),EX030_PROBE_ONLY='1')
            probe.verify_stage(env,root)
            for key in ('NODE_OPTIONS','EX030_TARGET_PID','ORCA_USER_DATA','HOME','EX030_PROBE_ONLY'):
                with self.subTest(key=key), self.assertRaises(ValueError):
                    probe.verify_stage(env|{key:str(root.parent)},root)

    def test_profile(self):
        line = (b'2026-12-14T04:20:00.001Z [orcad-telemetry] {"event":"profile_state_authority_selected",'
                b'"backend":"sqlite","classification":"neither","authority_mode":"sqlite-established",'
                b'"runtime":"orcad","migrated":false}\n')
        self.assertTrue(probe.fresh_profile(line))
        for bad in [b'',line+line,line.rstrip(),line+b'error',line.replace(b'false',b'true'),
                    line.replace(b'neither',b'both'),line.replace(b'sqlite-established',b'other')]:
            self.assertFalse(probe.fresh_profile(bad))

    def test_no_grant(self):
        with patch.object(probe,'bind_job',side_effect=AssertionError('不应启动')):
            with self.assertRaisesRegex(ValueError,'无本批'):
                probe.probe('0'*64)

    def test_ports(self):
        class Tables:
            def collect(self,buf,size,sort,af,kind,reserved):
                table = buf._obj
                width = {(2,3):6,(23,3):14,(2,1):3,(23,1):7}[af,kind]
                table[0] = 1
                table[width] = af*10+kind
                return 0
            GetExtendedUdpTable = GetExtendedTcpTable = collect
        with patch.object(probe.ct.windll,'iphlpapi',Tables()):
            probe.check_ports({111})
            for pid in (23,233,21,231):
                with self.assertRaisesRegex(ValueError,'监听'):
                    probe.check_ports({pid})


if __name__=='__main__':
    unittest.main()

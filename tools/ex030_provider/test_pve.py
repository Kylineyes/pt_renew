"""PVE 构建及资格查询的非现场回归；不启动候选，不创建监听。"""
import json
from pathlib import Path
import subprocess as sp
import tempfile
import unittest
from unittest.mock import patch

import pve_build as build
import pve_preflight as preflight
import pve_probe as probe
from pve_witness import check_events, verify_chain


class PveTests(unittest.TestCase):
    def test_preflight_scope(self):
        with (patch.object(preflight,'check_machine') as machine,
              patch.object(preflight,'check_read_inputs',return_value={}) as inputs,
              patch.object(preflight,'check_policy',return_value={}) as policy,
              patch.object(preflight,'trace_access',return_value=5) as trace,
              patch('builtins.print') as output):
            self.assertEqual(preflight.main(['--project-pve']),0)
            machine.assert_called_once_with(True)
            trace.assert_not_called()
            report = json.loads(output.call_args.args[0])
            self.assertEqual(report['scope'],'inputs-only')
            self.assertFalse(report['p1_allowed'] or report['dispatch_allowed'] or report['network_events'])
            for status in (5,0):
                trace.return_value = status
                self.assertEqual(preflight.main(['--project-pve','--trace-access']),2 if status else 0)
                report = json.loads(output.call_args.args[0])
                self.assertEqual(report['scope'],'trace-access-only')
                self.assertFalse(report['p1_allowed'] or report['network_events'])
            inputs.assert_called_once()
            policy.assert_called_once()

    def test_input_drift(self):
        with patch.object(preflight,'READ_INPUTS',{build.ROOT/'bin/node.exe':'0'*64}):
            with self.assertRaisesRegex(ValueError,'只读输入已变化'):
                preflight.check_read_inputs()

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
        summary = probe.diagnostic_summary(line+b'[computer-use] ignored-detail')
        self.assertEqual([item['profile'] for item in summary],[True,False])
        self.assertEqual(summary[0]['event'],'profile_state_authority_selected')
        self.assertEqual(summary[1]['source'],'computer-use')
        self.assertNotIn('ignored-detail',str(summary))
        for bad in [b'',line+line,line.rstrip(),line+b'error',line.replace(b'false',b'true'),
                    line.replace(b'neither',b'both'),line.replace(b'sqlite-established',b'other')]:
            self.assertFalse(probe.fresh_profile(bad))

    def test_cohort_warning(self):
        warning = (b"2026-12-14T04:20:00.001Z [telemetry-cohort] classifier returned undefined "
                   b"{ reason: 'store not initialized' }\n")
        self.assertFalse(probe.fresh_profile(warning))
        row, = probe.diagnostic_summary(warning)
        self.assertEqual(row['source'],'telemetry-cohort')
        self.assertEqual(row['bytes'],110)
        self.assertEqual(row['digest'],'30b0e3ec2261757b96803b9f4eb5c03c0c52f0ed3fe46450caa3cdb2f2b01fcb')

    def test_no_grant(self):
        with patch.object(probe,'bind_job',side_effect=AssertionError('不应启动')):
            with self.assertRaisesRegex(ValueError,'无本批'):
                probe.probe('0'*64)

    def test_events(self):
        events = [(6,1,0), (6,2,1), (6,3,2), (6,4,3), (7,4,4), (7,3,5), (7,2,6), (7,1,7)]
        def verify(items,number=4,ids=frozenset((1,2,3,4))):
            check_events(items,number,ids,10)
        verify([(6,10,0),*events])
        verify(events)
        for invalid in [events[1:],events[:-1],events+[(7,4,8)],events+[(6,1,9)],
                        events[:-1]+[(8,1,9)],events[:-1]+[(7,1,1)],events[:-1]+[(7,0,9)]]:
            with self.assertRaises(ValueError):
                verify(invalid)
        with self.assertRaises(ValueError):
            verify(events,5)
        with self.assertRaises(ValueError):
            verify(events,ids={1,2,3,55})

    def test_actual_command(self):
        node = Path('C:/test dir/node.exe')
        ps = Path('C:/system/powershell.exe')
        expected = {'runtime':[node,'server.js'], 'sidecar':[node,'sidecar.js'],
                    'provider':[ps,'-File','C:/test dir/runtime.ps1','-Serve']}
        rows = [dict(pid=i,parent=i-1,birth=i*100,command=sp.list2cmdline(argv))
                for i,argv in enumerate(expected.values(),2)]
        identities = {key:dict(pid=i,birth=i*100+9) for i,key in enumerate(expected,2)}
        verify_chain(rows,expected,identities,1)
        for bad in [dict(pid=5),dict(parent=2),dict(birth=399),dict(command=''),
                    dict(command=rows[2]['command']+' -Extra'),
                    dict(command=rows[2]['command'].replace('runtime.ps1','other.ps1')),
                    dict(command=rows[2]['command'].replace('-Serve',''))]:
            with self.assertRaises(ValueError):
                verify_chain(rows[:2]+[rows[2]|bad],expected,identities,1)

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

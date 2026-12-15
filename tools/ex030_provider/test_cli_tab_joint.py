"""独立读取器联合联测的原件回放；不启动目标或查询桌面。"""
from copy import deepcopy
from pathlib import Path
import subprocess
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import cli_tab_joint as joint
from guest_runtime import inventory
from h2_candidate import ROOT, parse, pinned, read, sha
from h2_entry_check import compact
from test_cli_accessible import B_HASH, menu, no_net


PINS = [
    ('590e295', '4fbc102dcefdde0ed6f1b0fc0bdbdac32342263727b86747716861caf1fddad6'),
    ('394772f', 'cdd6f6f778b40f3421be3c502646d6b5361d64acdb438428f194c98a20c2894d'),
    ('b541116', 'd3f25e53589aaeded3714bd9404dc2f4459eabf001c8de716e8dae99a64406ce'),
    (None, 'c2ea2256ddfabe08847f17b8b606767e5d94b8f668a55d6bbb4f75bcc4858537'),
]
SLOT = joint.BASE/'v4'


class Joint(unittest.TestCase):
    def test_originals(self):
        for i, (commit, pin) in enumerate(PINS, 1):
            slot = joint.BASE/f'v{i}'
            dest = joint.BUILD/slot.name
            self.assertEqual(sha(compact(inventory(slot))), pin)
            build = parse(read(slot/'build.json'))
            self.assertIs(build['query'], False)
            pinned(dest/'keys-read.exe', build['reader'])
            code = pinned(dest/'KeyReader.cs', build['source'])
            if commit:
                original = subprocess.check_output(['git', 'show', commit+':tools/cli_tab_joint.py'], cwd=ROOT)
                self.assertEqual(sha(original), build['script'])
            else:
                pinned(joint.SELF, build['script'])
                self.assertEqual(code, joint.reader_code())
                for api in (b'GetUpdatedCache', b'FocusedElement', b'GetForegroundWindow', b'FromHandle'):
                    self.assertNotIn(api, code)

    def test_rejected_batches(self):
        original = joint.BASE/'v1/letter-b'
        record = parse(read(original/'joint.json'))
        self.assertEqual(record['job_children'], 20)
        self.assertTrue(all(c['wait'] == 0 for c in record['children'].values()))
        with self.assertRaisesRegex(ValueError, '作业事件'):
            joint.review(original, 'letter-b', record)
        failed = joint.BASE/'v3'
        self.assertEqual(parse(read(failed/'letter-b-exit.json'))['original_wait'], 1)
        self.assertEqual(list(parse(read(failed/'letter-b/joint.json'))['children']), ['loading'])
        self.assertIn(b'NameError', read(failed/'letter-b.log'))

    def test_all_exit_chains(self):
        for case in joint.CASES:
            with self.subTest(case=case):
                record = joint.verify_outer('v4', case)
                expected = 20 if case in joint.FAULTS else 0
                self.assertEqual(record['job_children'], 10)
                self.assertEqual(record['children']['target']['wait'], expected)
                self.assertEqual(parse(read(SLOT/(case+'-exit.json')))['original_wait'], expected)
                self.assertEqual(record['job_active'], 1)
                self.assertEqual(record['job_terminated'], 0)

    def test_business_states(self):
        for case in joint.MODES:
            rows = [parse(line) for line in read(SLOT/case/'target.out').splitlines()[::2]]
            self.assertEqual([r['phase'] for r in rows], list(joint.STAGES))
            self.assertEqual([r['revision'] for r in rows], [1]+[2]*6+[3]*2)
            self.assertEqual([r['commands'] for r in rows], [0]+[1]*8)
            self.assertEqual(rows[6]['focus'], 'boardCanvas' if case == 'letter-b' else 'QMenuBar')
            before, after = rows[4]['tree']['fields'], rows[7]['tree']['fields']
            self.assertEqual(menu(before), (True, False, False))
            self.assertEqual(no_net(before), case != 'net')
            self.assertEqual(menu(after), (True, True, True))
            self.assertIn(B_HASH, after['fileInfoText']['text'])
            self.assertTrue(no_net(after))

    def test_stopped_at_pre_b(self):
        for case in joint.FAULTS:
            record = joint.verify_outer('v4', case)
            children = record['children']
            self.assertEqual(children['pre-b']['wait'], 24 if case == 'withhold' else 31)
            self.assertEqual(len(children['target']['sent']), 4)
            for stage in joint.STAGES[5:]:
                self.assertNotIn('delivered', children[stage])
                self.assertEqual(children[stage]['wait'], 24)
            changed = deepcopy(record)
            changed['children']['post-b']['delivered'] = 1
            with self.assertRaises(ValueError):
                joint.review(SLOT/case, case, changed)

    def test_each_wait_bound_to_original(self):
        original = parse(read(SLOT/'menu/joint.json'))
        for stage in original['children']:
            for key, value in [('wait_handle', 0), ('wait_object', 0), ('wait', None), ('forced', True),
                               ('eof', False), ('image', '0'*64)]:
                changed = deepcopy(original)
                changed['children'][stage][key] = value
                with self.subTest(stage=stage, key=key), self.assertRaises(ValueError):
                    joint.review(SLOT/'menu', 'menu', changed)

    def test_late_or_mixed(self):
        original = parse(read(SLOT/'menu/joint.json'))
        for stage in joint.STAGES:
            changed = deepcopy(original)
            item = changed['children'][stage]
            item['verified'] = item['begin']+500_000_000
            with self.assertRaisesRegex(ValueError, '计时'):
                joint.review(SLOT/'menu', 'menu', changed)
        for slot, case in [(SLOT, 'net'), (joint.BASE/'v2', 'menu')]:
            with self.assertRaises(ValueError):
                joint.review(SLOT/'menu', 'menu', parse(read(slot/case/'joint.json')))
        changed = deepcopy(original)
        changed['job_events'].pop()
        with self.assertRaises(ValueError):
            joint.review(SLOT/'menu', 'menu', changed)

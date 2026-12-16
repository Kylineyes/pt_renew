"""独立在线只读绑定的时限与否决测试，不创建任何窗口。"""
from copy import deepcopy
import unittest
from unittest.mock import patch

from test_cli_priority_windows import BASE, events, phases
from test_cli_cold_uia import common
import priority_windows as host
from priority_binding import MAX_AGE, audit_binding, classify, evidence, publish
from priority_uia import audit_reader, audit_interruption
from h2_ownership import same, verify_wait


CASES = ['uia-bound', 'uia-cycle', 'uia-stale', 'uia-abort']
OPERATOR = '01a27f77-3e27-7769-ba11-f682fadacb9b'
COORDINATOR = '01a27f62-464d-7769-ba11-f67f73627e75'
FAILED = 'v28/windows-binding'


class BindingLimits(unittest.TestCase):
    def setUp(self):
        self.data = dict(pid=21, thread=22, finished=120, deadline=50000000)
        self.qt = dict(dialog=dict(buttons=[]), ready=dict(front='23', main='24'),
                       refresh=dict(pid=21, front='23', main='24', thread=22, generation=0,
                                    revision=3, tick=125, buttons=[]))
        self.samples = [dict(generation=0, sample=0, front='23', pid=21, thread=22, buttons=[], tick=100)]

    def test_age_is_not_reset_by_last_refresh(self):
        with patch('priority_binding.witness_conflicts', return_value={'冲突'}):
            for delta, expected in ((-1, '仅只读关联'), (0, '样本过期'), (1, '样本过期')):
                at = 100 + MAX_AGE + delta
                self.qt['refresh']['tick'] = at - 1
                self.assertEqual(classify(self.data, self.qt, self.samples, at), (expected, ['冲突']))
            self.qt['refresh']['generation'] = 2
            self.assertEqual(classify(self.data, self.qt, self.samples, at)[0], '焦点代次变化')
            for invalid in (self.data['deadline'], 120, True):
                with self.assertRaises(ValueError):
                    classify(self.data, self.qt, self.samples, invalid)

    def test_foreign_window_or_stale_generation(self):
        for change in (dict(main='25'), dict(front='24'), dict(pid=1), dict(thread=23), dict(revision=4),
                       dict(buttons=[{}]), dict(generation=False), dict(generation=-1)):
            broken = deepcopy(self.qt)
            broken['refresh'].update(change)
            with self.subTest(change=change), self.assertRaises(ValueError):
                classify(self.data, broken, self.samples, 150)
        self.samples[0]['generation'] = 1
        with self.assertRaises(ValueError):
            classify(self.data, self.qt, self.samples, 150)

    def test_partial_is_not_a_result(self):
        with self.assertRaises(ValueError):
            classify(self.data, self.qt, self.samples, 150, interrupted=True)

    def test_publish_signals_only_after_close(self):
        from unittest.mock import MagicMock
        slot, data, marker = MagicMock(), MagicMock(), MagicMock()
        slot.__truediv__.side_effect = {'refresh': data, 'refresh.done': marker}.__getitem__
        handle = data.open.return_value
        handle.__enter__.return_value.write.return_value = 3
        marker.touch.side_effect = lambda **kw: self.assertTrue(handle.__exit__.called)
        publish(slot, 'refresh', b'abc')
        marker.touch.assert_called_once_with(exist_ok=False)
        marker.touch.reset_mock()
        handle.__enter__.return_value.write.return_value = 2
        with self.assertRaises(ValueError):
            publish(slot, 'refresh', b'abc')
        marker.touch.assert_not_called()


@unittest.skipUnless((BASE/FAILED).is_dir(), '本机保留的失败批次')
class FirstBinding(unittest.TestCase):
    def test_refresh_open_failed_not_stale_success(self):
        exe = common(self, 'v28', FAILED, CASES, '53d77d2d451f7f59d07539479e732c3c1eec19ae6a920a195af56a32f0853be5',
                     '53841a03b50410f2943cd0ab143b84e05bb85e80f67c7e2daf2805c33dc5f99b',
                     operator=OPERATOR, coordinator=COORDINATOR)
        base = BASE/FAILED
        for mode, result in zip(CASES[:2], ['仅只读关联', '焦点代次变化']):
            slot = base/mode
            req = host.load(slot/'request.json')
            host.audit(slot, mode, exe, req['materials'], True)
            record = host.load(slot/'binding.json')
            self.assertEqual(record['result'], result)
            self.assertTrue(same(record, evidence(slot, exe, req, record['at'], host.read(slot/'settle'))))
        slot = base/'uia-stale'
        req = host.load(slot/'request.json')
        audit_reader(slot, exe, req)
        args = [str(exe), slot.name, req['nonce'], str(host.input_file('A.PCB'))]
        verify_wait(slot, 'target', args, req, req['start']+12*host.HZ, 9)
        rows = events(slot)
        failures = [row['条件'] for row in rows if '失败行' in row]
        self.assertEqual(failures[0], 'file.open(QIODevice::ReadOnly)')
        self.assertEqual([row['超时'] for row in rows if '超时' in row], ['discardChangesDialog'])
        self.assertIs(rows[-1]['closed'], False)
        self.assertEqual(list(phases(slot)), ['dialog', 'ready'])
        self.assertEqual(len(host.read(slot/'refresh')), 64)
        for name in ('refreshed', 'binding.json', 'settle', 'preserved.png'):
            self.assertFalse((slot/name).exists())
        self.assertFalse((base/'uia-abort').exists())


FOLDER = 'v29/windows-closed'
MATERIALS = '995c6a9922c55d51d78daa87c7514baed095838b33161489b86b21e3992d168b'


@unittest.skipUnless((BASE/FOLDER).is_dir(), '仅在保留 Windows 原件时回放')
class BoundWindow(unittest.TestCase):
    def setUp(self):
        self.exe = common(self, 'v29', FOLDER, CASES, MATERIALS,
                          '898ba46e466563f699ba1b783148abed07ae3b770d9b4a40288c40995ecb1221',
                          operator=OPERATOR, coordinator=COORDINATOR)

    def test_real_outcomes_and_original_waits(self):
        previous = 0
        challenges = set()
        for mode, expected in zip(CASES, ('仅只读关联', '焦点代次变化', '样本过期', '读端中断')):
            with self.subTest(mode=mode):
                slot = BASE/FOLDER/mode
                req = host.load(slot/'request.json')
                self.assertGreater(req['start'], previous)
                self.assertEqual(req['stamp'], host.load(slot.parent/'consumed.json')['stamp'])
                names = ['dialog', 'ready'] + (['away'] if mode == 'uia-cycle' else [])
                self.assertEqual(host.audit(slot, mode, self.exe, MATERIALS, True),
                                 names + ['refresh', 'settled', 'preserved'])
                self.assertEqual(audit_binding(slot, self.exe, req), expected)
                record = host.load(slot/'binding.json')
                self.assertIs(record['dispatch'], False)
                self.assertEqual(record['generation'], 2 if mode == 'uia-cycle' else 0)
                self.assertEqual(record['at'] - record['start'] >= MAX_AGE, mode == 'uia-stale')
                self.assertEqual(record['conflicts'], [] if mode == 'uia-abort' else
                                 ['主窗启用状态冲突', '未证实唯一默认取消'])
                keys = [r['key'] for r in events(slot) if 'key' in r]
                self.assertEqual(keys, [0x01000007] + ([0x01000001]*2 if mode == 'uia-cycle' else []) + [90])
                previous = host.load(slot/'target-exit.json')['end']
                challenges.add(record['challenge'][32:])
        self.assertEqual(len(challenges), 4)

    def test_reject_modified_challenge_and_replayed_observation(self):
        slot = BASE/FOLDER/'uia-bound'
        request = host.load(slot/'request.json')
        record = host.load(slot/'binding.json')
        with self.assertRaises(ValueError):
            evidence(slot, self.exe, request, record['at'], b'0'*64)
        for field, value in (('dispatch', True), ('result', '样本过期'), ('reader', 1), ('at', record['start'])):
            def changed(path):
                result = host.load(path)
                return dict(result, **{field: value}) if path.name == 'binding.json' else result
            with self.subTest(field=field), patch('priority_binding.load', side_effect=changed), self.assertRaises(ValueError):
                audit_binding(slot, self.exe, request)

    def test_focus_round_trip_is_not_a_new_sample(self):
        slot = BASE/FOLDER/'uia-cycle'
        qt = phases(slot)
        self.assertEqual(qt['away']['generation'], 1)
        self.assertEqual(qt['refresh']['generation'], 2)
        self.assertEqual(qt['dialog']['buttons'], qt['refresh']['buttons'])
        for phase, expected in (('dialog', '取消'), ('away', '放弃更改'), ('refresh', '取消')):
            self.assertEqual([b['name'] for b in qt[phase]['buttons'] if b['effective']], [expected])
        self.assertLess(host.load(slot/'observer-exit.json')['end'], qt['away']['tick'])
        self.assertLess(qt['away']['tick'], qt['refresh']['tick'])

    def test_interrupted_reader_fails_normal_audit(self):
        slot = BASE/FOLDER/'uia-abort'
        req = host.load(slot/'request.json')
        with self.assertRaises(ValueError):
            audit_reader(slot, self.exe, req)
        data = audit_interruption(slot, self.exe, req)
        self.assertEqual(len(data['rounds']), 1)
        self.assertNotIn('same', data)
        self.assertIs(data['restored'], True)
        self.assertIs(data['uninitialized'], True)
        self.assertEqual(host.load(slot/'observer-exit.json')['original_wait'], 6)

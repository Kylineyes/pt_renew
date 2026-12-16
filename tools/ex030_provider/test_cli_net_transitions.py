"""原生 NET 文件框往返与单轮中断：合成反例及本机原件回放，不操作桌面。"""
from copy import deepcopy
import unittest
from unittest.mock import patch

from test_cli_priority_windows import BASE, events, phases
from test_cli_cold_uia import common
import priority_windows as host
from priority_binding import audit_binding, net_transitions
from priority_uia import audit_interruption, audit_reader
from priority_uia_fields import field_conflicts


class Transitions(unittest.TestCase):
    def setUp(self):
        self.path = 'isolated/A.NET'
        state = dict(edit=17, thread=33, focus=17, cancelId=21, value='')
        self.began = dict(watchStarted=True, edit=17, generation=0, tick=1)
        self.middle = dict(intermediate=dict(state, focus=21), generation=1, tick=5)
        self.changes = [dict(edit=17, thread=33, tick=4, kind='focus-out', value=21),
                        dict(edit=17, thread=33, tick=6, kind='focus-in', value=21)]
        self.qt = dict(initial=dict(tick=2, state=state),
                       refresh=dict(tick=7, state=deepcopy(state), changes=self.changes))

    def classify(self):
        return net_transitions([self.began, self.middle], self.qt, 3, self.path)

    def test_identical_endpoints_are_insufficient(self):
        self.assertEqual(self.classify(), (2, '文件名焦点往返'))
        self.changes.clear()
        with self.assertRaises(ValueError):
            self.classify()
        self.assertEqual(net_transitions([self.began], self.qt, 3, self.path), (0, None))
        with self.assertRaises(ValueError):
            net_transitions([self.began, dict(watchClosed=True)], self.qt, 3, self.path)

    def test_must_bind_both_focus_notifications(self):
        for change in (dict(kind='focus-out'), dict(value=17), dict(edit=21), dict(thread=77),
                       dict(tick=5), dict(tick=7), dict(tick=True)):
            original = self.changes[1]
            self.changes[1] = dict(original, **change)
            with self.subTest(change=change), self.assertRaises(ValueError):
                self.classify()
            self.changes[1] = original
        self.began['generation'] = False
        with self.assertRaises(ValueError):
            self.classify()

    def test_path_round_trip_requires_matching_middle(self):
        self.changes[0].update(kind='value', value=self.path)
        self.changes[1].update(kind='value', value='')
        with self.assertRaises(ValueError):
            self.classify()
        self.middle['intermediate'].update(value=self.path, focus=17)
        self.assertEqual(self.classify(), (2, '文件名路径往返'))
        for value in ('', 'another/A.NET', self.path + '\n'):
            self.changes[0]['value'] = value
            with self.subTest(value=value), self.assertRaises(ValueError):
                self.classify()

    def test_single_or_extra_event_cannot_close_a_cycle(self):
        self.changes.append(self.changes[-1])
        with self.assertRaises(ValueError):
            self.classify()
        del self.changes[1:]
        with self.assertRaises(ValueError):
            self.classify()


FOLDER = 'v31/windows-netwatch'
MATERIALS = '9aab6afb8fe63c99b15a0cf14a2e6596e97b951a4734f0e6ac48dd461a6e9d69'
CASES = ['native-net-watch', 'native-net-refocus', 'native-net-revert', 'native-net-abort']


@unittest.skipUnless((BASE/FOLDER).is_dir(), '仅在保留 Windows 原件时回放')
class NativeReplay(unittest.TestCase):
    def setUp(self):
        self.exe = common(self, 'v31', FOLDER, CASES, MATERIALS,
                          '0fb1f50d1a6ef9523eebfae9733075611a5255d09114488887419fb48597564b',
                          operator='01a27f77-3e27-7769-ba11-f682fadacb9b',
                          coordinator='01a27f62-464d-7769-ba11-f67f73627e75')

    def test_original_waits_and_refusals(self):
        previous = 0
        challenges = set()
        results = ('仅只读关联', '文件名焦点往返', '文件名路径往返', '读端中断')
        for mode, result in zip(CASES, results):
            with self.subTest(mode=mode):
                slot = BASE/FOLDER/mode
                req = host.load(slot/'request.json')
                self.assertGreater(req['start'], previous)
                record = self.verify_case(FOLDER, self.exe, mode, MATERIALS, result)
                self.assertLess(record['at'] - record['start'], host.HZ//2)
                challenges.add(record['challenge'][32:])
                previous = host.load(slot/'target-exit.json')['end']
                self.assertLess(previous, req['start'] + 9*host.HZ)
        self.assertEqual(len(challenges), 4)

    def test_changed_or_missing_close_evidence(self):
        slot = BASE/FOLDER/'native-net-refocus'
        req = host.load(slot/'request.json')
        for change in (dict(watchClosed=False), dict(changes=[]), dict(tick=1)):
            rows = events(slot)
            close, = [r for r in rows if 'watchClosed' in r]
            close.update(change)

            def altered(path):
                if path == slot/'events.jsonl':
                    return b'\n'.join(host.compact(r) for r in rows)
                return host.read(path)

            with self.subTest(change=change), patch('priority_binding.read', side_effect=altered):
                with self.assertRaisesRegex(ValueError, '取消前监听'):
                    audit_binding(slot, self.exe, req)

    def verify_case(self, folder, exe, mode, materials, result):
        slot = BASE/folder/mode
        req = host.load(slot/'request.json')
        self.assertEqual(req['stamp'], host.load(slot.parent/'consumed.json')['stamp'])
        self.assertEqual(host.audit(slot, mode, exe, materials, True),
                         ['before-file', 'initial', 'ready', 'refresh', 'settled', 'cancelled'])
        self.assertEqual(audit_binding(slot, exe, req), result)
        record = host.load(slot/'binding.json')
        self.assertIs(record['dispatch'], False)
        qt = phases(slot)
        initial = qt['initial']['state']
        self.assertEqual(initial['focus'], initial['edit'])
        self.assertEqual(initial['value'], '')
        self.assertEqual(qt['refresh']['state'], initial)
        self.assertEqual(qt['settled']['state'], initial)
        self.assertIs(qt['settled']['accept'], False)
        self.assertEqual(qt['cancelled']['loaded'], 0)
        self.assertEqual(qt['cancelled']['file'], qt['before-file']['file'])
        self.assertIn('当前图元：5；走线：3', qt['cancelled']['file'])
        self.assertEqual(host.digest(slot/'A.NET'), host.PINS['A.NET'])
        self.assertEqual(record['generation'], len(qt['refresh']['changes']))
        self.assertEqual(record['generation'], 2 if mode in ('native-net-refocus', 'native-net-revert') else 0)
        if mode == 'native-net-abort':
            data = audit_interruption(slot, exe, req)
            self.assertEqual(host.load(slot/'observer-exit.json')['original_wait'], 6)
            with self.assertRaises(ValueError):
                audit_reader(slot, exe, req)
            with self.assertRaisesRegex(ValueError, '双轮'):
                field_conflicts('native-uia-net', data, qt['ready'])
            self.assertEqual(len(data['rounds']), 1)
            self.assertNotIn('same', data)
        else:
            data = audit_reader(slot, exe, req)
            self.assertEqual(set(record['conflicts']), {'主窗启用状态冲突', '窗口根可见性未知', '文件名(N):可见性未知'})
        self.assertIs(data['restored'], True)
        self.assertIs(data['uninitialized'], True)
        return record

"""原生 NET 选择器在线刷新：只回放已有证据，不产生输入。"""
from copy import deepcopy
import unittest
from unittest.mock import patch

from test_cli_priority_windows import BASE, events, phases
from test_cli_cold_uia import common
import priority_windows as host
from priority_binding import MAX_AGE, audit_binding, net_snapshot
from priority_uia import audit_reader


class ShellLimits(unittest.TestCase):
    def setUp(self):
        self.path = 'isolated/A.NET'
        self.start = 200
        nodes = [dict(id=k, hwnd=v) for k, v in ((None, 12), ('1148', 13), ('1', 14), ('2', 15))]
        steps = [dict(hwnd=h, begin=t, cached=t+1, walked=t+2)
                 for t, h in zip((100, self.start, 300, 400), (11, 12, 11, 12))]
        self.data = dict(started=90, finished=410, deadline=10*MAX_AGE, thread=16, timings=steps,
                         native=dict(windows=[dict(hwnd=11), dict(hwnd=12, rect=[1, 1, 45, 45])],
                                     visibility=dict(rect=[2, 2, 30, 20])),
                         rounds=[dict(windows=[{}, dict(nodes=nodes)])])
        state = dict(main='11', front='12', thread=16, edit=13, open=14, cancelId=15, focus=13, value='',
                     rect=[2, 2, 30, 20], window=[1, 1, 45, 45], revision=2)
        self.qt = dict(initial=dict(tick=70, state=state), ready=dict(tick=80, main='11', front='12'),
                       refresh=dict(tick=420, state=deepcopy(state)))
        # 只隔离时间和刷新逻辑。实机原件另走完整的 UIA 双轮与 Win32 对照。
        mock = patch('priority_binding.witness_conflicts', return_value={'可见性未知'})
        mock.start()
        self.addCleanup(mock.stop)

    def test_refresh_is_not_a_new_age_origin(self):
        for delta, result in ((-1, '仅只读关联'), (0, '样本过期'), (1, '样本过期')):
            at = self.start + MAX_AGE + delta
            self.qt['refresh']['tick'] = at - 1
            self.assertEqual(net_snapshot(self.data, self.qt, at, self.path), (self.start, result, ['可见性未知']))

    def test_focus_and_path_are_independent_rejections(self):
        for change, reason in ((dict(focus=15), '文件名焦点变化'), (dict(value=self.path), '文件名路径变化')):
            qt = deepcopy(self.qt)
            qt['refresh']['state'].update(change)
            self.assertEqual(net_snapshot(self.data, qt, 430, self.path)[1], reason)

    def test_wrong_control_or_unrelated_path(self):
        for change in (dict(edit=14), dict(open=15), dict(cancelId=14), dict(focus=14), dict(focus=True),
                       dict(front='13'), dict(main='12'), dict(thread=17), dict(revision=3), dict(value=None),
                       dict(value='A.NET'), dict(value=self.path + '\n'), dict(rect=[2, 2, 31, 20])):
            qt = deepcopy(self.qt)
            qt['refresh']['state'].update(change)
            with self.subTest(change=change), self.assertRaises(ValueError):
                net_snapshot(self.data, qt, 430, self.path)

    def test_missing_or_reordered_projection(self):
        for change in (dict(hwnd=11), dict(begin=300), dict(walked=195), dict(cached=False)):
            data = deepcopy(self.data)
            data['timings'][1].update(change)
            with self.subTest(change=change), self.assertRaises(ValueError):
                net_snapshot(data, self.qt, 430, self.path)
        for at in (self.data['deadline'], 420, False):
            with self.assertRaises(ValueError):
                net_snapshot(self.data, self.qt, at, self.path)


FOLDER = 'v30/windows-netrefresh'
MATERIALS = '668dda6378843ef8e68a2f9d262466db422d1bdedf3f383297f5458e7fcdad23'
CASES = ['native-net-bound', 'native-net-focus', 'native-net-path', 'native-net-stale']


@unittest.skipUnless((BASE/FOLDER).is_dir(), '仅在有本机原件时核对原生窗口')
class NetReplay(unittest.TestCase):
    def setUp(self):
        self.exe = common(self, 'v30', FOLDER, CASES, MATERIALS,
                          'b5f8800f019637a9f39e3861d918c998cf2bd69b2d362a26ba620610c0dcf04d',
                          operator='01a27f77-3e27-7769-ba11-f682fadacb9b',
                          coordinator='01a27f62-464d-7769-ba11-f67f73627e75')

    def test_bound_focus_path_and_stale(self):
        previous = 0
        challenges = set()
        for mode, result in zip(CASES, ('仅只读关联', '文件名焦点变化', '文件名路径变化', '样本过期')):
            with self.subTest(mode=mode):
                slot = BASE/FOLDER/mode
                req = host.load(slot/'request.json')
                self.assertGreater(req['start'], previous)
                record = self.verify_cancellation(FOLDER, self.exe, mode, MATERIALS, result)
                self.assertEqual(record['at'] - record['start'] >= MAX_AGE, mode == 'native-net-stale')
                previous = host.load(slot/'target-exit.json')['end']
                self.assertLess(previous, req['start'] + 9*host.HZ)
                challenges.add(record['challenge'][32:])
        self.assertEqual(len(challenges), 4)

    def test_cancel_cannot_be_replaced_by_accept_or_changed_path(self):
        slot = BASE/FOLDER/'native-net-path'
        req = host.load(slot/'request.json')
        source = events(slot)
        for change in ('accept', 'value', 'loaded'):
            rows = deepcopy(source)
            by_phase = {r['phase']: r for r in rows if 'phase' in r}
            if change == 'accept':
                by_phase['settled']['accept'] = True
            elif change == 'value':
                by_phase['settled']['state']['value'] = ''
            else:
                by_phase['cancelled']['loaded'] = 1

            def modified(path):
                if path.name == 'events.jsonl':
                    return b'\n'.join(host.compact(r) for r in rows)
                return host.read(path)

            with self.subTest(change=change), patch('priority_binding.read', side_effect=modified), self.assertRaises(ValueError):
                audit_binding(slot, self.exe, req)

    def verify_cancellation(self, folder, exe, mode, materials, result):
        slot = BASE/folder/mode
        req = host.load(slot/'request.json')
        self.assertEqual(req['stamp'], host.load(slot.parent/'consumed.json')['stamp'])
        self.assertEqual(host.audit(slot, mode, exe, materials, True),
                         ['before-file', 'initial', 'ready', 'refresh', 'settled', 'cancelled'])
        data = audit_reader(slot, exe, req)
        qt = phases(slot)
        self.assertEqual(audit_binding(slot, exe, req), result)
        record = host.load(slot/'binding.json')
        self.assertIs(record['dispatch'], False)
        self.assertIsNone(record['generation'])
        self.assertEqual(record['start'], data['timings'][1]['begin'])
        self.assertEqual(set(record['conflicts']), {'主窗启用状态冲突', '窗口根可见性未知', '文件名(N):可见性未知'})
        self.assertLess(host.load(slot/'observer-exit.json')['end'], qt['refresh']['tick'])
        self.assertLess(record['at'], qt['settled']['tick'])
        self.assertIs(qt['settled']['accept'], False)
        self.assertEqual(qt['cancelled']['loaded'], 0)
        self.assertEqual(qt['cancelled']['file'], qt['before-file']['file'])
        self.assertIn('当前图元：5；走线：3', qt['cancelled']['file'])
        self.assertEqual(host.digest(slot/'A.NET'), host.PINS['A.NET'])
        initial = qt['initial']['state']
        expected = dict(initial)
        if mode == 'native-net-path':
            expected['value'] = str(slot/'A.NET')
        if mode == 'native-net-focus':
            expected['focus'] = initial['cancelId']
        self.assertEqual(qt['refresh']['state'], expected)
        self.assertEqual(qt['settled']['state'], expected)
        return record

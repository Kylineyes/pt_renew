"""原生文件框自主取消负对照：故障不能靠目标退出或迟到回收改判成功。"""
from copy import deepcopy
import subprocess
import unittest
from unittest.mock import Mock, patch

from test_cli_priority_windows import BASE, phases
from test_cli_cold_uia import common
import priority_windows as host
from priority_binding import audit_binding
from priority_net_failure import audit_failure, check_timeout, reap
from priority_uia import audit_reader


class TimeoutEvidence(unittest.TestCase):
    def setUp(self):
        self.identity = dict(pid=11, handle=22, object=33)
        self.launch = dict(child=dict(pid=11, handle=22), object=33)
        self.receipt = dict(self.identity, late=True, end=100, original_wait=None, created='创建摘要')
        self.cleanup = dict(self.identity, forced=False, end=108, code=8, original='原等待摘要')

    def verify(self, receipt, cleanup):
        check_timeout(self.launch, receipt, cleanup, 100, '创建摘要', '原等待摘要')

    def test_late_cleanup_cannot_replace_original_wait(self):
        self.verify(self.receipt, self.cleanup)
        for change in (dict(end=99), dict(late=False), dict(original_wait=0), dict(original_wait=8),
                       dict(handle=23), dict(created='其他摘要'), dict(pid=True)):
            with self.subTest(change=change), self.assertRaises(ValueError):
                self.verify(dict(self.receipt, **change), self.cleanup)

    def test_wrong_reap_or_forced_exit_is_not_normal_cleanup(self):
        for change in (dict(end=100), dict(end=101+host.HZ), dict(forced=True), dict(code=0),
                       dict(original='其他摘要'), dict(object=32), dict(pid=12), dict(handle=1)):
            with self.subTest(change=change), self.assertRaises(ValueError):
                self.verify(self.receipt, dict(self.cleanup, **change))

    def test_never_reap_by_pid(self):
        proc = Mock(pid=11, _handle=22)
        with self.assertRaises(ValueError):
            reap(BASE, proc, self.launch, 100)
        proc.wait.assert_not_called()
        proc.terminate.assert_not_called()

    def test_original_object_is_reaped_without_promoting_it(self):
        proc = Mock(pid=11, _handle=22)
        self.launch['object'] = id(proc)
        proc.wait.return_value = 8
        with patch('priority_net_failure.claim') as claim, patch('priority_net_failure.read', return_value=b'original'), \
                patch('priority_net_failure.tick', side_effect=[100, 108]):
            reap(BASE, proc, self.launch, 100)
        proc.wait.assert_called_once_with(timeout=1)
        proc.terminate.assert_not_called()
        claim.assert_called_once_with(BASE/'reap.json', dict(pid=11, handle=22, object=id(proc), forced=False,
                                                           code=8, end=108, original=host.sha(b'original')))

    def test_forced_cleanup_preserves_failure(self):
        proc = Mock(pid=11, _handle=22)
        self.launch['object'] = id(proc)
        proc.wait.side_effect = [subprocess.TimeoutExpired('observe', 1), 1]
        with patch('priority_net_failure.claim') as claim, patch('priority_net_failure.read', return_value=b'original'), \
                patch('priority_net_failure.tick', return_value=100), self.assertRaises(ValueError):
            reap(BASE, proc, self.launch, 100)
        proc.terminate.assert_called_once_with()
        self.assertEqual(proc.wait.call_count, 2)
        self.assertIs(claim.call_args.args[1]['forced'], True)
        self.assertEqual(claim.call_args.args[0], BASE/'reap.json')


FOLDER = 'v32/windows-netloss'
MATERIALS = '9bc31341d21d38aead9b717a72bf19f43f1ca4d2d70a818d7ba9817f5dd0d432'
CASES = ['native-net-watch', 'native-loss-empty', 'native-loss-error', 'native-loss-settle', 'native-loss-timeout']


@unittest.skipUnless((BASE/FOLDER).is_dir(), '本机原生网表框负对照原件')
class NetFailures(unittest.TestCase):
    def setUp(self):
        self.exe = common(self, 'v32', FOLDER, CASES, MATERIALS,
                          '6a7fd6ec89e4f2fd47de94956d0a62bd89150f01b183e42f94922f65e47f5fb0',
                          operator='01a27f77-3e27-7769-ba11-f682fadacb9b',
                          coordinator='01a27f62-464d-7769-ba11-f67f73627e75')

    def test_original_waits_and_autonomous_cancel(self):
        previous = 0
        for mode, code in zip(CASES, (0, 0, 7, 0, None)):
            with self.subTest(mode=mode):
                slot = BASE/FOLDER/mode
                self.assertGreater(host.load(slot/'request.json')['start'], previous)
                previous = self.verify_case(FOLDER, mode, self.exe, MATERIALS)
                receipt = host.load(slot/'observer-exit.json')
                self.assertEqual(receipt['original_wait'], code)
                self.assertIs(receipt['late'], code is None)
                if code is None:
                    cleanup = host.load(slot/'reap.json')
                    self.assertIs(cleanup['forced'], False)
                    self.assertEqual(cleanup['code'], 8)
                    self.assertLess(phases(slot)['cancelled']['tick'], receipt['end'])
                    self.assertLess(receipt['end'], cleanup['end'])

    def verify_case(self, folder, mode, exe, materials):
        slot = BASE/folder/mode
        req = host.load(slot/'request.json')
        self.assertEqual(req['stamp'], host.load(slot.parent/'consumed.json')['stamp'])
        host.audit(slot, mode, exe, materials, True)
        qt = phases(slot)
        self.assertEqual(qt['cancelled']['file'], qt['before-file']['file'])
        self.assertEqual(qt['cancelled']['revision'], 2)
        self.assertEqual(qt['cancelled']['loaded'], 0)
        self.assertIn('当前图元：5；走线：3', qt['cancelled']['file'])
        self.assertEqual(host.digest(slot/'A.NET'), host.PINS['A.NET'])
        if mode == 'native-net-watch':
            self.assertEqual(audit_binding(slot, exe, req), '仅只读关联')
            self.assertNotIn('autocancel', qt)
            self.assertFalse((slot/'failure.json').exists())
        else:
            reason = audit_failure(slot, exe, req)
            failure = host.load(slot/'failure.json')
            self.assertEqual(reason, failure['reason'])
            self.assertIs(failure['dispatch'], False)
            self.assertNotIn('settled', qt)
            self.assertFalse((slot/'settle.done').exists())
            self.assertFalse((slot/'binding.json').exists())
            if mode == 'native-loss-settle':
                audit_reader(slot, exe, req)
                self.assertEqual(qt['autocancel']['missing'], 'settle')
            else:
                with self.assertRaises((ValueError, FileNotFoundError)):
                    audit_reader(slot, exe, req)
                self.assertEqual(qt['autocancel']['missing'], 'refresh')
            self.assertLess(qt['cancelled']['tick'] - qt['autocancel']['begin'], 5*host.HZ)
        return host.load(slot/'target-exit.json')['end']

    def test_wrong_or_changed_window_must_not_count_as_autocancel(self):
        slot = BASE/FOLDER/'native-loss-empty'
        req = host.load(slot/'request.json')
        rows = [host.parse(line) for line in host.read(slot/'events.jsonl').splitlines()]
        for problem in ('改写为接受', '误判缺失阶段', '取消过早', '焦点移走', '解除监听失败', '出现加载信号'):
            copy = deepcopy(rows)
            by_phase = {r['phase']: r for r in copy if 'phase' in r}
            cancel = by_phase['autocancel']
            if problem == '改写为接受':
                cancel['accept'] = True
            elif problem == '误判缺失阶段':
                cancel['missing'] = 'settle'
            elif problem == '取消过早':
                cancel['begin'] = cancel['tick'] - 35*host.HZ//10 + 1
            elif problem == '焦点移走':
                cancel['state']['focus'] = cancel['state']['cancelId']
            elif problem == '解除监听失败':
                closed, = [r for r in copy if 'watchClosed' in r]
                closed['watchClosed'] = False
            else:
                by_phase['cancelled']['loaded'] = 1

            def changed(path):
                if path == slot/'events.jsonl':
                    return b'\n'.join(host.compact(row) for row in copy)
                return host.read(path)

            with self.subTest(problem=problem), patch('priority_net_failure.read', side_effect=changed):
                with self.assertRaises(ValueError):
                    audit_failure(slot, self.exe, req)

    def test_settle_loss_cannot_be_promoted(self):
        slot = BASE/FOLDER/'native-loss-settle'
        req = host.load(slot/'request.json')
        for change in (dict(dispatch=True), dict(refresh=None), dict(original='其他摘要'), dict(at=1)):
            def altered(path):
                record = host.load(path)
                return dict(record, **change) if path.name == 'failure.json' else record

            with self.subTest(change=change), patch('priority_net_failure.load', side_effect=altered):
                with self.assertRaises(ValueError):
                    audit_failure(slot, self.exe, req)

"""原生 NET 选入：独立重放各阶段，不启动程序，不从窗口消失推断加载。"""
from copy import deepcopy
import unittest

from test_cli_priority_windows import BASE, ROOT, digest, events
from test_cli_library_dialog import inventory
import priority_windows as host
from priority_net_selection import audit_selection


class SelectionChecks(unittest.TestCase):
    def setUp(self):
        self.slot = BASE/'合成'/'native-select-replace'
        def net(letter):
            name = letter+'.NET'
            path = (self.slot/name).as_posix()
            pin = host.SELECTION_PINS[name]
            return dict(path=path, hash=pin, status='外部 NET：'+path,
                        details='网络：SOURCE_'+letter+'\n来源摘要：'+pin)
        a, b = net('A'), net('B')
        frame = dict(elapsed=10, hwnd='22', board=(self.slot/'ONE.PCB').as_posix(),
                     boardHash=host.SELECTION_PINS['ONE.PCB'], revision=2, tracks=1, dirty=False,
                     undo=False, redo=False, boards=0, pads=[0,1], resolved=2)
        self.rows = [
            dict(frame, **a, phase='before-file', tick=1, commands=0, loaded=0, open=True, watchers=0, query='SOURCE_A'),
            dict(phase='empty', owner=22, edit=33, open=44, dialog=55, value='', begin=2, tick=3),
            dict(phase='entered', edit=33, open=44, dialog=55, path=b['path'], hash=b['hash'], tick=4),
            dict(phase='selected', path=b['path'], tick=5, revision=2),
            dict(frame, **dict(a, status='正在后台读取网表'), phase='pending', tick=6, commands=1, loaded=0,
                 open=False, watchers=1, query='SOURCE_A'),
            dict(phase='result', success=True, path=b['path'], tick=7, revision=2),
            dict(frame, **b, phase='settled', tick=8, commands=1, loaded=1, open=True, watchers=0, query='')]
        self.verify(self.rows)

    def verify(self, rows):
        audit_selection(rows, self.slot, self.slot.name, host.SELECTION_PINS)

    def reject(self, *changes):
        for index, values in changes:
            with self.subTest(index=index, values=values), self.assertRaises(ValueError):
                rows = deepcopy(self.rows)
                rows[index].update(values)
                self.verify(rows)

    def test_selection_is_confined_to_its_own_build(self):
        self.assertEqual(set(host.TARGETS).intersection(host.WORKER_CASES+host.UIA_CASES+host.OFFLINE), set())
        self.assertEqual([k for k in host.VISIBLE if k in host.TARGETS], list(host.TARGETS))
        self.assertEqual(host.SELECTION_PINS['INVALID.NET'],
                         '32ad9c7469ead3b46d9c61d63d792201a7813eae7a0b4990500ef785d60c19c5')
        with self.assertRaises(ValueError):
            audit_selection(self.rows, self.slot, 'native-select-invalid', host.SELECTION_PINS)

    def test_selection_and_result_must_each_occur_once(self):
        for i in (3, 5):
            for copies in (0, 2):
                with self.subTest(i=i, copies=copies), self.assertRaises(ValueError):
                    self.verify(self.rows[:i]+self.rows[i:i+1]*copies+self.rows[i+1:])

    def test_typed_path_is_not_selected_or_loaded_path(self):
        self.reject((1, dict(value='A.NET')), (2, dict(edit=44)), (2, dict(hash='错')),
                    (2, dict(tick=2+host.HZ//2)), (3, dict(path='B.NET')),
                    (5, dict(path=self.rows[0]['path'])), (5, dict(success=1)), (6, dict(hash=self.rows[0]['hash'])))

    def test_board_mapping_and_pending_state_are_bound(self):
        self.reject((0, dict(dirty=0)), (4, dict(open=True)), (4, dict(watchers=0)),
                    (4, dict(loaded=1)), (4, dict(details='')), (6, dict(boardHash='错板')),
                    (6, dict(revision=3)), (6, dict(pads=[1,0])), (6, dict(resolved=True)),
                    (6, dict(hwnd='33')), (6, dict(details=self.rows[0]['details'])))


FOLDER = 'v33/windows-selection'
MATERIALS = 'b6acfc1478ab1175afbdc06690ff78839627cc00fffb77da1777f3b7612ab166'
INVENTORY = '9039d0edf31c3725ad89d55632c621d602b44f73e38fd324488e2e2035bb2140'


@unittest.skipUnless((BASE/FOLDER).is_dir(), '本机原生网表选入原件')
class WindowsSelection(unittest.TestCase):
    def test_original_inputs_signals_and_waits(self):
        base = BASE/FOLDER
        self.assertEqual(inventory(FOLDER), INVENTORY)
        permit = host.load(base/'permit.json')
        used = host.load(base/'consumed.json')
        self.assertEqual(used['pin'], digest(base/'permit.json'))
        self.assertEqual((permit['task'], permit['batch']), ('priority-one', base.name))
        self.assertEqual(permit['coordinator'], '01a27fdb-1dec-7149-bbf1-81f84de56119')
        self.assertEqual(permit['operator'], '01a27fdf-2945-7149-bbf1-81fa0c05c7d9')
        self.assertEqual(permit['materials'], MATERIALS)
        self.assertEqual(permit['cases'], list(host.TARGETS))
        self.assertTrue(permit['issued'] <= used['at'] < permit['until'] <= permit['issued']+120_000_000_000)
        exe = ROOT/'build/priority-one'/base.parent.name/'priority.exe'
        self.assertEqual(digest(exe), (base.parent/'image.txt').read_text().strip().lower())
        refused = host.load(base.parent/'priority-refused.json')
        self.assertEqual((refused['image'], refused['code']), (digest(exe), 5))
        for mode in permit['cases']:
            with self.subTest(mode=mode):
                slot = base/mode
                self.assertEqual(host.load(slot/'request.json')['stamp'], used['stamp'])
                host.audit(slot, mode, exe, MATERIALS, True)

    def test_invalid_candidate_must_leave_filter_and_mapping_intact(self):
        mode = 'native-select-invalid'
        rows = events(FOLDER+'/'+mode)
        for stage, changes in [('result', dict(success=True)), ('settled', dict(query='')),
                               ('settled', dict(status='已保留')), ('settled', dict(pads=[]))]:
            copy = deepcopy(rows)
            next(r for r in copy if r.get('phase') == stage).update(changes)
            with self.subTest(stage=stage, changes=changes), self.assertRaises(ValueError):
                audit_selection(copy, BASE/FOLDER/mode, mode, host.SELECTION_PINS)

    def test_switch_must_not_publish_the_old_result(self):
        mode = 'native-select-switch'
        rows = events(FOLDER+'/'+mode)
        for changes in [dict(boardHash=host.SELECTION_PINS['ONE.PCB']), dict(loaded=1),
                        dict(path='B.NET'), dict(watchers=1), dict(details='来自旧板')]:
            copy = deepcopy(rows)
            next(r for r in copy if r.get('phase') == 'settled').update(changes)
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                audit_selection(copy, BASE/FOLDER/mode, mode, host.SELECTION_PINS)

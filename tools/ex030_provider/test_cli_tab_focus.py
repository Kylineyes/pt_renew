"""只读回放顶层窗口路由；离屏矩形相交只表示遮挡风险，不证明实际像素可见。"""
from copy import deepcopy
import unittest

from guest_runtime import inventory
from h2_candidate import parse, read, require, sha
from h2_entry_check import compact
from test_cli_accessible import B_HASH, LOADING, empty_board, menu, no_net
from test_cli_close_order import BASE, check_files


BATCHES = {
    'v1': ('711c525', 'e656d3dee779e0286963bd687b2bfffbb044a976ce5077d762e709064a79e7ba'),
    'v2': ('69f506b', 'a07c56c4243e21d766148b220e209d40e5e79951c221e586b7f8654ee00e954e'),
    'v3': ('b181b6d', '36ffed1f994d121cca6228ed401c0e3d940ba7ef70f8fff7c5b3ceaff354eccd'),
}
TAB = '网表与引脚映射（只读）'
NET = ('netlistOpen', 'netlistClear', 'netlistSource', 'netlistStatus')


def evidence(version):
    folder = BASE.parent / 'cli-tab-focus' / version
    archived, pin = BATCHES[version]
    require(sha(compact(inventory(folder))) == pin, '焦点批次变化')
    check_files(folder, archived)
    cases = {}
    for path in folder.glob('*.exit'):
        case = path.stem
        require(int(read(path)) == (2 if case == 'windows' else 0), '原等待不符')
        lines = read(path.with_suffix('.jsonl')).splitlines()
        if case == 'windows':
            require(not lines and not read(path.with_suffix('.stderr')), '非法入口未在初始化前拒绝')
            continue
        cases[case] = [parse(line) for line in lines]
    return cases


def bounds(box):
    # Qt 记录全局 x/y/宽/高，非 Windows UIA 的左右边界格式。
    require(len(box) == 4 and all(type(n) is int for n in box) and min(box[2:]) > 0, '矩形无效')
    x, y, w, h = box
    return x, y, x+w, y+h


def overlap(box, other):
    x, y, r, b = bounds(box)
    left, top, right, bottom = bounds(other)
    return max(0, min(r, right)-max(x, left)) * max(0, min(b, bottom)-max(y, top))


def covered(row):
    fields = row['tree']['fields']
    require(row['current'] == TAB and row['selected'] == [TAB], '未唯一选中网表')
    require(row['popup'] is ('popupRect' in row), '弹窗与矩形不一致')
    result = {}
    for key in NET:
        box = fields[key]['rect']
        require(fields[key]['visible'] is True and all(overlap(box, outer) == box[2]*box[3]
                for outer in (row['dock'], fields['mainWindow']['rect'])), '网表项不在原停靠区或主窗内')
        if row['popup']:
            area = overlap(row['popupRect'], box)
            if area:
                result[key] = area
    return result


class TabFocus(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cases = evidence('v3')

    def test_batches(self):
        for v, cases in [('v1', evidence('v1')), ('v2', evidence('v2')), ('v3', self.cases)]:
            self.assertEqual(len(cases), {'v1': 4, 'v2': 5, 'v3': 6}[v])
            for case, rows in cases.items():
                with self.subTest(version=v, case=case):
                    self.assertEqual([r['seq'] for r in rows], list(range(1, len(rows)+1)))
                    self.assertEqual(len({(r['tree']['root'], r['tree']['pid']) for r in rows}), 1)
                    self.assertTrue(all(r['mode'] == case and r['selected'] == [r['current']] for r in rows))
                    self.assertEqual([r['commands'] for r in rows], [0]+[1]*(len(rows)-1))
                    self.assertEqual([r['receiver'] for r in rows[:3]], ['boardCanvas', 'menu.F', 'QMainWindowTabBar'])
                    self.assertEqual(rows[0]['tree']['fields']['status']['name'], LOADING)
                    self.assertEqual(menu(rows[0]['tree']['fields']), (False, False, True))
                    self.assertTrue(empty_board(rows[1]['tree']['fields']))
                    self.assertEqual((rows[2]['current'], rows[2]['focus']), (TAB, 'boardCanvas'))

    def test_letter_and_search(self):
        for case, focus, text, shows in [('letter', 'boardCanvas', '', 2), ('search', 'netlistSearch', 'f', 1)]:
            rows = self.cases[case]
            before, key, after = rows[-3:]
            self.assertEqual([before['focus'], key['receiver'], after['focus']], [focus]*3)
            self.assertEqual((key['phase'], key['popup'], after['popup']), ('letter', case == 'letter', False))
            self.assertEqual((after['query'], after['shows']), (text, shows))
            self.assertEqual(after['receiver'], 'menu.F' if case == 'letter' else '')

    def test_dismissal_focus(self):
        for case in ('menu', 'net', 'escape', 'letter-b'):
            rows = self.cases[case]
            phases = ['loading', 'empty', 'tab', 'tab-settled', 'pre-b', 'dismissed', 'dismissed-settled']
            if case == 'escape':
                phases.append('bar-escape')
            self.assertEqual([r['phase'] for r in rows], phases + ['post-b', 'settled'])
            self.assertEqual(rows[3]['focus'], 'boardCanvas')
            self.assertEqual(rows[5]['receiver'], 'menu.F')
            focus = 'boardCanvas' if case == 'letter-b' else 'QMenuBar'
            self.assertEqual([r['focus'] for r in rows[5:7]], [focus, focus])
            self.assertFalse(rows[6]['popup'])
            if case == 'escape':
                self.assertEqual((rows[7]['receiver'], rows[7]['focus']), ('QMenuBar', 'boardCanvas'))
            for r in (rows[4], rows[-2]):
                self.assertTrue(r['popup'])
                self.assertEqual(r['receiver'], focus)
            self.assertEqual(rows[-1]['shows'], 3)

    def test_same_successor_different_net(self):
        for case in ('menu', 'net', 'escape', 'letter-b'):
            rows = self.cases[case]
            pre, post = [r['tree']['fields'] for r in (rows[4], rows[-2])]
            self.assertTrue(empty_board(pre))
            self.assertEqual(menu(pre), (True, False, False))
            self.assertEqual(no_net(pre), case != 'net')
            if case == 'net':
                self.assertIn('/A.NET\n', pre['netlistStatus']['name'])
            self.assertTrue(no_net(post))
            self.assertEqual(menu(post), (True, True, True))
            text = post['fileInfoText']['text']
            self.assertIn('\n工作修订：3\n当前图元：2；走线：2\n', text)
            self.assertIn('/B.PCB\n格式：PCB FILE 4\n原输入大小：62 字节\n原输入 SHA-256：\n'+B_HASH+'\n', text)
            self.assertEqual((rows[-1]['boards'], rows[-1]['nets']), (1, int(case == 'net')))

    def test_overlap_while_expanded(self):
        for case in ('menu', 'net', 'escape', 'letter-b'):
            rows = self.cases[case]
            self.assertEqual(covered(rows[4]), {'netlistClear': 1220, 'netlistSource': 1342})
            self.assertEqual(covered(rows[6]), {})
            self.assertIn('netlistSource', covered(rows[-2]))
            self.assertEqual(covered(rows[-1]), {})
        self.assertEqual(overlap([0, 0, 10, 10], [10, 0, 5, 5]), 0)

    def test_reject_bad_selection_and_geometry(self):
        for key, value in [('selected', []), ('selected', [TAB, TAB]), ('popup', False),
                           ('popupRect', [1, 1, 0, 3]), ('dock', [10, 10, 1, 1])]:
            changed = deepcopy(self.cases['menu'][4])
            changed[key] = value
            with self.subTest(key=key), self.assertRaises(ValueError):
                covered(changed)

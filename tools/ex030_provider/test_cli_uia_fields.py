"""回放 Windows 校准原件；所有变异只在内存中进行，不能当作新现场。"""
from copy import deepcopy
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from audit_cli_uia_fields import FILE, NET, ROOT, TAB, fields, samples


def find(frame, path):
    return next(r for r in frame['rows'] if r['30011'] == ROOT + path)


def select_net(frame):
    for row in frame['rows']:
        if row['30003'] == 50019 and row['30005'] in ('图层显隐', TAB):
            row['30079'] = row['30005'] == TAB


def move_dock(frame, dx=720, dy=1000):
    # 平移到主窗内，只模拟判据，不代表真实 Qt 布局。
    for row in frame['rows']:
        if row['30011'].startswith(ROOT + '.netlistDock') and row['30001']:
            x, y, r, b = row['30001']
            row['30001'] = [x + dx, y + dy, r + dx, b + dy]


class UiaFields(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.frames = {args[0]['stage']: args for args in samples()}

    def test_originals(self):
        results = [fields(*args) for args in self.frames.values()]
        self.assertEqual([r['rows'] for r in results], [101, 107, 112, 108, 113])
        self.assertEqual([r['revision'] for r in results], [None, None, 2, 2, 2])
        self.assertEqual([r['file_actions'] for r in results],
                         [None, [False, False, True], [True, True, True], None, None])
        self.assertEqual([r['focus_flags'] for r in results], [4, 4, 5, 5, 5])
        for r in results:
            self.assertFalse(r['tab_selected'] or r['net_in_window'] or r['net_page_candidate'])

    def test_both_selection_and_geometry_required(self):
        for selected in (False, True):
            for moved in (False, True):
                frame, guard, board = deepcopy(self.frames['loaded'])
                if selected:
                    select_net(frame)
                if moved:
                    move_dock(frame)
                result = fields(frame, guard, board)
                self.assertEqual(result['net_in_window'], 4 if moved else 0)
                self.assertEqual(result['net_page_candidate'], moved and selected)

    def test_menu_overlap(self):
        frame, guard, board = deepcopy(self.frames['expanded'])
        select_net(frame)
        move_dock(frame, dx=875, dy=900)
        result = fields(frame, guard, board)
        self.assertTrue(result['tab_selected'])
        self.assertEqual(result['net_in_window'], 4)
        self.assertGreater(result['net_menu_overlap'], 0)
        self.assertFalse(result['net_page_candidate'])
        # 移动菜单也是独立弹窗，不能因为文件菜单折叠就忽略它。
        frame, guard, board = deepcopy(self.frames['menu'])
        popup = next(r for r in frame['rows'] if r['30003'] == 50009)
        popup['30020'] += 1
        with self.assertRaisesRegex(ValueError, '弹窗与窗口清单'):
            fields(frame, guard, board)

    def test_partial_geometry(self):
        for suffix in ('netlistSource', 'netlistStatus', 'netlistOpen', 'netlistClear'):
            frame, guard, board = deepcopy(self.frames['expanded'])
            select_net(frame)
            move_dock(frame)
            row = find(frame, NET + suffix)
            row['30001'][0] = frame['rows'][0]['30001'][0] - 1
            self.assertFalse(fields(frame, guard, board)['net_page_candidate'])
            row['30001'][2] = row['30001'][0]
            with self.assertRaisesRegex(ValueError, '矩形'):
                fields(frame, guard, board)

    def test_tab_selection_must_be_typed_and_exclusive(self):
        for invalid in (None, 0, 1, True):
            frame, guard, board = deepcopy(self.frames['expanded'])
            tab = next(r for r in frame['rows'] if r['30003'] == 50019 and r['30005'] == TAB)
            tab['30079'] = invalid
            with self.assertRaisesRegex(ValueError, '页签选择'):
                fields(frame, guard, board)

    def test_mixed_or_ambiguous_nodes(self):
        mutations = [(NET + 'netlistStatus', 'depth', 2), (NET + 'netlistSource', '30045', '外部 NET'),
                     (NET + 'netlistClear', '30010', 0), (NET + 'netlistOpen', '30022', None),
                     (FILE, '30020', 788010), (FILE + '.file.open', '30002', 1),
                     (FILE + '.file.save_as', '30011', ROOT + FILE + '.file.save'),
                     (FILE + '.file.close', '30011', ROOT + FILE + '.file.open'),
                     ('.boardCanvas', '30008', False), ('.QStatusBar', '30005', '')]
        for path, key, value in mutations:
            frame, guard, board = deepcopy(self.frames['expanded'])
            find(frame, path)[key] = value
            with self.subTest(path=path, key=key), self.assertRaises(ValueError):
                fields(frame, guard, board)

    def test_revision_only_from_value(self):
        frame, guard, board = deepcopy(self.frames['loaded'])
        info = find(frame, '.fileInfoDock.QWidget.fileInfoText')
        original = info['30045']
        for value in (None, original.replace('工作修订：2', '工作修订：3'), original + '\n工作修订：2',
                      original.replace(board[1], '0' * 64), original.replace('/A.PCB', '/B.PCB')):
            info['30045'] = value
            with self.assertRaises(ValueError):
                fields(frame, guard, board)

    def test_wrong_stage_or_changed_focus(self):
        frame, guard, board = deepcopy(self.frames['loaded'])
        with self.assertRaisesRegex(ValueError, '原主窗'):
            fields(frame, self.frames['expanded'][1], board)
        guard['after']['native'] += 1
        with self.assertRaisesRegex(ValueError, '前后守卫'):
            fields(frame, guard, board)

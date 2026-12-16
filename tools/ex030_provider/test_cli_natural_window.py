"""只读复核 EX-030 离屏自然加载、分隔条几何与输入；不启动程序。"""
import hashlib
import json
from pathlib import Path
import statistics
import unittest

ROOT = Path(__file__).resolve().parents[2]
SLOT = ROOT / '.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/cli-natural-window/v2'
IMAGE = ROOT / 'build/ex030-cli-natural-window/v2/natural.exe'
PIN = '8331ef9287b23b15cfb12b25d8af3526e8b3e40a77e3d422b070029ac858c539'
CASES = ['geometry', 'small'] + [f'padded{i}' for i in range(1, 6)]


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def load(name):
    return json.loads((SLOT / name).read_bytes())


def box(rect):
    x, y, width, height = rect
    if not all(type(i) is int for i in rect) or min(width, height) <= 0:
        raise ValueError('无效的控件矩形')
    return x, y, x + width, y + height


def inside(inner, outer):
    a, b, c, d = box(inner)
    x, y, r, s = box(outer)
    return x <= a < c <= r and y <= b < d <= s


@unittest.skipUnless(SLOT.exists(), '本地原件未随仓库分发')
class NaturalWindow(unittest.TestCase):
    def test_files_and_original_exit(self):
        manifest = {p.name: digest(p) for p in SLOT.iterdir()}
        self.assertEqual(hashlib.sha256(json.dumps(manifest, sort_keys=True).encode()).hexdigest(), PIN)
        self.assertEqual(len(manifest), 22)
        inputs = load('files.json')
        self.assertEqual(len(inputs), 12)
        for source in inputs:
            self.assertEqual(digest(Path(source['Path'])), source['Hash'].lower())
        image = digest(IMAGE).upper()
        for case in CASES:
            record, data = load(case + '.json'), load(case + '.out')
            self.assertEqual(record, dict(image=image, wait=0, pid=data['pid'], mode=case.rstrip('12345')))
            self.assertEqual(data['mode'], record['mode'])
            self.assertIs(data['closed'], True)
            self.assertIs(data['drained'], True)
            self.assertEqual(data['commands'], 0)

    def test_busy_ends_before_board_signal(self):
        files = {Path(f['Path']).name: f['Hash'].lower() for f in load('files.json')}
        windows, after = [], []
        for case in CASES[1:]:
            data = load(case + '.out')
            self.assertEqual(data['hash'], files['B.PCB' if case == 'small' else 'A.PCB'])
            self.assertEqual(data['netHash'], files['A.NET'])
            self.assertEqual(data['resolved'], 2)
            self.assertIs(data['ready'], True)
            self.assertIs(data['nextFocusedBusy'], True)
            t = data['ns']
            stamps = [t[k] for k in 'shown start busy returned painted next unlock board net'.split()]
            self.assertTrue(all(type(x) is int and 0 < x < y for x, y in zip(stamps, stamps[1:])))
            if case != 'small':
                windows.append(t['unlock'] - t['busy'])
                after.append(t['board'] - t['unlock'])
        # 本批原始时间戳的统计值，不是对未来运行的时间承诺。
        self.assertEqual(sorted(windows), [499688300, 500611200, 510367600, 512980600, 515711600])
        self.assertEqual(statistics.median(after), 494395100)

    def test_default_drag_and_loaded(self):
        data = load('geometry.out')
        self.assertEqual(data['drag'], [386, 410, 236, 410])
        for stage in ('default', 'dragged', 'loaded'):
            row = data[stage]
            fields = row['tree']['fields']
            self.assertEqual(len(fields), 10)
            self.assertTrue(all(field['visible'] for field in fields.values()))
            self.assertTrue(inside(row['tab'], row['tabs']) and row['tabHit'])
            self.assertEqual(row['menu'], data['default']['menu'])
            self.assertTrue(inside(row['dock'], fields['mainWindow']['rect']))
            self.assertTrue(fields['file.open']['enabled'])
            for name in ('file.close', 'file.save_as'):
                self.assertIs(fields[name]['enabled'], stage == 'loaded')
            self.assertEqual(fields['netlistSource']['value'], '尚无网络来源')
            self.assertFalse(fields['netlistClear']['enabled'])
            self.assertTrue(fields['netlistOpen']['enabled'])
            self.assertTrue(fields['netlistStatus']['name'].startswith('尚无网表。'))
            x, y, r, s = box(row['menu'])
            covered = {}
            for key in ('netlistOpen', 'netlistClear', 'netlistSource', 'netlistStatus'):
                rect = fields[key]['rect']
                self.assertTrue(inside(rect, row['dock']))
                a, b, c, d = box(rect)
                if stage != 'default':
                    self.assertGreaterEqual(x - c, 89)
                area = max(0, min(r, c) - max(a, x)) * max(0, min(s, d) - max(b, y))
                if area:
                    covered[key] = area
            self.assertEqual(covered, {'netlistClear': 1220, 'netlistSource': 1342} if stage == 'default' else {})
        self.assertEqual(data['dragged']['tab'][2], 90)
        info = data['loaded']['tree']['fields']['fileInfoText']['text']
        self.assertIn('工作修订：2\n当前图元：5；走线：3', info)
        self.assertIn(load('small.out')['hash'], info)

"""只读回放画布说明与摘要；不调用系统剪贴板或桌面。"""
from copy import deepcopy
import unittest

from test_cli_priority_windows import BASE, ROOT, digest, events
from test_cli_library_dialog import inventory
from test_cli_net_selection import replay
import priority_windows as host


class NoticeChecks(unittest.TestCase):
    def sample(self, live):
        def frame(name, library, hit):
            return dict(phase=name, track=hit, revision=2, hash=host.PINS['OWN.LIB' if library else 'B.PCB'],
                        hwnd='2' if library else '1', window=[700,680] if library else [1100,760],
                        area=[310,100,360,400] if library else [390,30,402 if live else 424,700],
                        point=[500,300], ink=[302,32], single=440,
                        notice='LIB 只读预览 · 1 个图元\n未放置到板图，不支持编辑或保存' if library else
                               '当前工作副本 · 5 个图元 · 可另存为新 PCB\n轮廓近似，不可用于生产输出')
        def field(name, file):
            pin = host.PINS[file]
            return dict(field=name, hash=pin, copied='' if live else pin, visible=65, height=120, scroll=2, bottom=7)
        rows = [frame('board', False, False), field('fileInfoText', 'B.PCB'), field('netlistDetails', 'A.NET'),
                frame('board-digests', False, False), frame('board-hit', False, True), frame('library', True, False),
                frame('library-hit', True, True), field('libraryDetails', 'OWN.LIB'),
                frame('library-digest', True, True), frame('returned', False, True)]
        if not live:
            for i in (7,2,1):
                rows.insert(i,dict(focus=rows[i]['field'],key=67,modifiers=0x04000000,active=True,popup=False))
        host.audit_notice(rows, 'notice-narrow', live)
        return rows

    def test_reject_missing_boundary_drift_or_bad_selection(self):
        rows = self.sample(True)
        for i, changes in [(0,dict(area=[390,30,424,700])), (1,dict(visible=64)), (2,dict(hash=host.PINS['B.PCB'])),
                           (3,dict(point=[490,300])), (4,dict(track=False)), (5,dict(notice='LIB 只读预览')),
                           (6,dict(track=1)), (7,dict(scroll=8)), (8,dict(ink=[400,32])), (9,dict(revision=3))]:
            copy = deepcopy(rows)
            copy[i].update(changes)
            with self.subTest(i=i, changes=changes), self.assertRaises(ValueError):
                host.audit_notice(copy, 'notice-narrow', True)

    def test_copy_is_offscreen_only_and_must_match(self):
        for live in (True, False):
            rows = self.sample(live)
            for i,row in enumerate(rows):
                if 'field' in row:
                    changed = dict(row, copied=row['hash'] if live else row['hash'][:-1])
                    with self.subTest(live=live, i=i), self.assertRaises(ValueError):
                        host.audit_notice(rows[:i]+[changed]+rows[i+1:], 'notice-narrow', live)
            extra = dict(focus='libraryDetails',key=67,modifiers=0x04000000,active=True,popup=False)
            with self.assertRaises(ValueError):
                host.audit_notice(rows+[extra], 'notice-narrow', live)


OFFLINE = 'v35/offline-width'
MATERIALS = '06dbfb0664323a6ff5b2a8ad0373e94714ff93b0bef20d6754b145cbdcb74af6'


@unittest.skipUnless((BASE/OFFLINE).is_dir(), '本机画布离屏原件')
class NoticeOffline(unittest.TestCase):
    def test_first_rejection_preserved(self):
        folder = 'v35/offline-text'
        self.assertEqual(inventory(folder), 'f69cab048c4499059831bc339a2b6fb1dcbd375a2cde280dc2cc9e9219e0dbbb')
        path = folder+'/notice-narrow'
        self.assertEqual(host.load(BASE/path/'target-exit.json')['original_wait'], 0)
        self.assertEqual(host.load(BASE/path/'request.json')['materials'], '3d8b595fdde3264ab0622a595d16854d34702d6b1ed9e71cb2bff420c980b26b')
        shot = next(r for r in events(path) if r.get('phase')=='board')
        self.assertEqual(shot['area'][2],424)
        self.assertIn('提示越界或窗口宽度不符',(BASE/'v35/offline-text.log').read_text(encoding='utf8'))

    def test_offscreen_selection_and_copy(self):
        self.assertEqual(inventory(OFFLINE), 'e1edfb314c5c419cc50cb7a1c1df21e8413cbdbe2dbd2fabb553c3b27f34caf0')
        exe = ROOT/'build/priority-one/v35/priority.exe'
        self.assertEqual(digest(exe), (BASE/'v35/image.txt').read_text().strip().lower())
        for mode in host.NOTICES:
            host.audit(BASE/OFFLINE/mode, mode, exe, MATERIALS, False)


WINDOWS = 'v35/windows-notice'


@unittest.skipUnless((BASE/WINDOWS).is_dir(), '本机画布窗口原件')
class NoticeWindows(unittest.TestCase):
    def test_windows_projections_and_digests(self):
        replay(self, WINDOWS, '97a685f984f84eb42f7d0b99bc5ba8762d990848ddbbdf98824a21b5115f253f', MATERIALS, host.NOTICES)
        for mode in host.NOTICES:
            rows = events(WINDOWS+'/'+mode)
            fields = [r for r in rows if 'field' in r]
            self.assertEqual(len(fields), 3)
            if mode == 'notice-narrow':
                self.assertTrue(all(r['scroll']>0 for r in fields))
            for row in rows:
                if 'notice' in row:
                    self.assertEqual(row['notice'].count('\n'), int(mode=='notice-narrow'))
                    self.assertLessEqual(row['ink'][1]+6,50)

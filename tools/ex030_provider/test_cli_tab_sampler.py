"""原始管道交接与无窗握手回放；Windows 焦点联测仅用内存模型。"""
from copy import deepcopy
from pathlib import Path
import subprocess
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from audit_cli_tab_sampler import match_focus, offline
from audit_cli_uia_fields import samples
from cli_tab_sampler import BASE, MODES, STAGES, derive
from guest_runtime import inventory
from h2_candidate import ROOT, parse, read, pinned, sha
from h2_entry_check import compact
from test_cli_accessible import no_net

PINS = [
    ('8bd3051', '733373101e305c1cd61d29ea05d00b54b19e48a1029e98fc935acf28dc8cd4b4'),
    ('6c6bbc7', 'c2181c543660f6bb2fe8fb5f2eff28f5907f4cf35b887ea7d39d03040881b3b5'),
    ('cdc4ede', 'c3705bd37f8af2c84dc72d57772f6acab3716583b00eb4dfe8320009b72aefca'),
    ('5d04489', '94ac54a56c6261a48036d1bf4555295b18790be37565091a59381d57b931d239'),
]


def capture(case, version=4):
    prefix = BASE / f'v{version}' / case
    return parse(read(prefix.with_suffix('.json'))), read(prefix.with_suffix('.out')).splitlines()


class Sampler(unittest.TestCase):
    def test_original_files(self):
        for n, (commit, pin) in enumerate(PINS, 1):
            slot = BASE / f'v{n}'
            self.assertEqual(sha(compact(inventory(slot))), pin)
            for item in parse(read(slot / 'files.json')):
                path, expected = Path(item['Path']), item['Hash'].lower()
                if commit and path.is_relative_to(ROOT / 'tools'):
                    data = subprocess.check_output(['git', 'show', commit+':'+path.relative_to(ROOT).as_posix()], cwd=ROOT)
                    self.assertEqual(sha(data), expected)
                else:
                    pinned(path, expected)
            dest = ROOT / 'build/ex030-cli-tab-sampler' / slot.name
            reader = parse(read(slot / 'reader.json'))
            self.assertIs(reader['query'], False)
            pinned(dest / 'keys-read.exe', reader['image'])
            self.assertEqual(pinned(dest / 'KeyReader.cs', reader['source']),
                             derive(dest / 'sampler.exe', reader['target']))

    def test_readers_never_queried(self):
        for stage in STAGES:
            log, lines = capture('reader-'+stage)
            self.assertEqual(log['args'], [stage, 'batch'])
            self.assertEqual(lines, [f"{stage}-batch:{log['pid']}:query=false".encode()])
            self.assertEqual(log['wait'], 24)
            self.assertFalse(log['forced'])
            self.assertTrue(log['eof'])
        for name, code in [('reader-current', 2), ('reader-wrong', 31), ('visible-argument', 2)]:
            log, lines = capture(name)
            self.assertEqual(log['wait'], code)
            self.assertFalse(log['forced'])
            self.assertEqual(len(lines), int(code == 31))

    def test_paired_stages(self):
        for mode in MODES:
            rows = offline(*capture(mode))
            self.assertEqual([r['commands'] for r in rows], [0]+[1]*8)
            self.assertEqual([r['revision'] for r in rows], [1]+[2]*6+[3]*2)
            self.assertEqual(rows[6]['focus'], 'boardCanvas' if mode == 'letter-b' else 'QMenuBar')
            self.assertEqual(no_net(rows[4]['tree']['fields']), mode != 'net')
            self.assertTrue(no_net(rows[7]['tree']['fields']))
            self.assertEqual(rows[-1]['boards'], 1)
            self.assertEqual(rows[-1]['nets'], int(mode == 'net'))

    def test_layout_failures(self):
        for v, phase, code in [(1, 'pre-b', 20), (2, 'pre-b', 20), (3, 'post-b', 21)]:
            log, lines = capture('net', v)
            self.assertEqual(log['wait'], code)
            self.assertFalse(log['forced'])
            self.assertEqual(parse(lines[-1 if v == 1 else -2])['phase'], phase)
            if v != 1:
                before, rejected = map(parse, lines[-2:])
                self.assertEqual(rejected['rejected'], phase)
                self.assertNotIn('ack', rejected)
                widths = [tree['fields']['netlistSource']['rect'][2] for tree in (before['tree'], rejected['after'])]
                self.assertEqual(widths, [366, 770] if v == 2 else [770, 366])

    def test_pipe_faults(self):
        for fault in ('eof', 'wrong', 'duplicate', 'timeout'):
            log, lines = capture(fault)
            self.assertEqual(log['wait'], 10)
            self.assertFalse(log['forced'])
            self.assertEqual(len(lines), 1)
            self.assertEqual(parse(lines[0])['phase'], 'loading')
            if fault == 'timeout':
                self.assertGreaterEqual(log['elapsed_ms'], 1500)

    def test_ack_mismatch(self):
        log, lines = capture('menu')
        for i in range(9):
            broken = deepcopy(log)
            broken['sent'][i] = log['sent'][(i+1) % 9]
            with self.assertRaises(ValueError):
                offline(broken, lines)
            with self.assertRaises(ValueError):
                offline(log, lines[:2*i+1]+lines[2*i+2:])
        with self.assertRaises(ValueError):
            offline(dict(log, wait=None), lines)

    def test_three_way_model(self):
        # 旧校准器原始 UIA 树仅作结构夹具，补入的头部不是实际采样记录。
        source, guard, _ = next(args for args in samples() if args[0]['stage'] == 'expanded')
        qt = dict(guard['before']['qt'], phase='loading', seq=1, popup=True, focus='boardCanvas',
                  tree={'pid': source['pid']}, birth=str(source['birth']))
        frame = dict(source, stage='loading', thread=qt['thread'], nativeStart=source['hwnd'], nativeEnd=source['hwnd'])
        match_focus(qt, frame)
        for key in ('nativeStart', 'nativeEnd', 'pid', 'thread', 'birth', 'hwnd'):
            with self.assertRaises(ValueError):
                match_focus(qt, dict(frame, **{key: frame[key]+1}))
        for change in [dict(platform='offscreen'), dict(focus='QMenuBar'), dict(focus='netlistSearch'),
                       dict(other=qt['main']), dict(popup=False), dict(seq=3)]:
            with self.assertRaises(ValueError):
                match_focus(dict(qt, **change), frame)
        with self.assertRaises(ValueError):
            match_focus(qt, dict(frame, end='unknown'))

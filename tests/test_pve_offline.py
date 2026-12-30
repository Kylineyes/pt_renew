"""用合成历史清单验证离线还原。无需 PVE、Node、网络或桌面。"""
import hashlib
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import pve_offline as offline
import pve_cli_check as cli
import pve_source_check as source_check
import pve_recovery as recovery


def sha(data):
    return hashlib.sha256(data).hexdigest()


class OfflineTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.source = self.root / 'source'
        self.archive = self.root / 'trial.zip'
        self.names = ('read-store', 'live-chain')
        pins, paths = {}, {}
        shared = b'common'
        data = dict(slot={f'data/{i}': sha(shared) for i in range(301)}, node=sha(b'node'),
                    inputs=sha(b'inputs'), script=sha(b'script'), clock=sha(b'clock'))
        payloads = {sha(body): body for body in [shared, b'node', b'inputs', b'script', b'clock']}
        for index, name in enumerate(self.names):
            folder = self.source / name
            raw = json.dumps(dict(data, version=index)).encode()
            pins[name] = sha(raw)
            payloads[sha(raw)] = raw
            rows = offline.layout(name, raw)
            paths[name] = sorted(k for k in rows if not index or not k.startswith(('orcad/', 'runtimes/')))
            for key in paths[name]:
                p = folder / key
                p.parent.mkdir(parents=True, exist_ok=True)
                p.write_bytes(payloads[rows[key]])
        pin = sha(json.dumps([pins, paths], sort_keys=True).encode('ascii'))
        config = patch.multiple(offline, BATCHES=self.names, PIN=pin)
        config.start()
        self.addCleanup(config.stop)

    def test_readback_without_source(self):
        rows, observed, objects = offline.scan(self.source)
        self.assertEqual(len(objects), 7)
        self.assertEqual(len(observed['live-chain']), 4)
        offline.pack(self.archive, rows, observed, objects)
        with self.assertRaises(FileExistsError):
            offline.pack(self.archive, rows, observed, objects)
        self.source.rename(self.root / 'detached')
        with zipfile.ZipFile(self.archive) as z:
            self.assertEqual(len(z.namelist()), 8)
            restored, original = offline.verify(z)
            self.assertEqual((restored, original), (rows, observed))
            dest = self.root / 'view'
            offline.restore(z, restored['live-chain'], dest)
            self.assertEqual((dest / 'orcad/data/0').read_bytes(), b'common')
            self.assertFalse((dest / 'orcad/data/0').samefile(dest / 'orcad/data/1'))
            with self.assertRaises(FileExistsError):
                offline.restore(z, restored['live-chain'], dest)
            subset = {n: restored['live-chain'][n] for n in original['live-chain']}
            offline.restore(z, subset, self.root / 'original')
            self.assertFalse((self.root / 'original/orcad').exists())

    def test_failed_restore_does_not_leave_partial_output(self):
        offline.pack(self.archive, *offline.scan(self.source))
        dest = self.root / 'view'
        before = set(self.root.iterdir())
        with zipfile.ZipFile(self.archive) as z:
            rows, _ = offline.verify(z)
            with patch.object(shutil, 'copyfileobj', side_effect=[None, OSError('写入中断')]):
                with self.assertRaisesRegex(OSError, '写入中断'):
                    offline.restore(z, rows['read-store'], dest)
            self.assertEqual(set(self.root.iterdir()), before)
            with patch.object(offline, 'digest', return_value='0' * 64), self.assertRaises(ValueError):
                offline.restore(z, rows['read-store'], dest)
            self.assertEqual(set(self.root.iterdir()), before)

    def test_reject_changed_bytes_even_when_another_copy_matches(self):
        (self.source / 'read-store/orcad/data/1').write_bytes(b'broken')
        with self.assertRaisesRegex(ValueError, '原文件不符'):
            offline.scan(self.source)

    def test_reject_rewritten_manifest_or_different_layout(self):
        manifest = self.source / 'live-chain/manifest.json'
        original = manifest.read_bytes()
        manifest.write_bytes(original + b' ')
        with self.assertRaisesRegex(ValueError, '固定批次'):
            offline.scan(self.source)
        manifest.write_bytes(original)
        (self.source / 'live-chain/unexpected').write_bytes(b'x')
        with self.assertRaisesRegex(ValueError, '固定批次'):
            offline.scan(self.source)

    def test_reject_links_and_parent_traversal(self):
        folder = self.source / 'read-store'
        os.link(folder / 'inputs.json', self.root / 'alias')
        with self.assertRaisesRegex(ValueError, '硬链接'):
            offline.scan(self.source)
        raw = json.loads((folder / 'manifest.json').read_bytes())
        for key in ('../file', '/elsewhere', 'C:/test', 'a\\b', 'DATA/1'):
            with self.subTest(key=key), self.assertRaises(ValueError):
                files = raw['slot'].copy()
                files[key] = files.pop('data/0')
                offline.layout('read-store', json.dumps(dict(raw, slot=files)).encode())

    def test_reject_archive_changes(self):
        offline.pack(self.archive, *offline.scan(self.source))
        with zipfile.ZipFile(self.archive) as z:
            valid = {n: z.read(n) for n in z.namelist()}
        for key, value in (('index.json', b'{}'), (sha(b'node'), b'bad'),
                           (sha(b'common'), None), ('unexpected', b'')):
            changed = valid.copy()
            if value is None:
                del changed[key]
            else:
                changed[key] = value
            with self.subTest(key=key):
                corrupt = self.root / 'broken.zip'
                with zipfile.ZipFile(corrupt, 'w') as z:
                    for name, data in changed.items():
                        z.writestr(name, data)
                with zipfile.ZipFile(corrupt) as z, self.assertRaises(ValueError):
                    offline.verify(z)

    def test_space_guard_before_creation(self):
        plan = offline.scan(self.source)
        with patch.object(shutil, 'disk_usage') as usage:
            usage.return_value.free = 2**31
            with self.assertRaisesRegex(ValueError, '空间不足'):
                offline.pack(self.archive, *plan)
        self.assertFalse(self.archive.exists())

    def test_archive_rejects_drift_between_scan_and_pack(self):
        rows, observed, objects = offline.scan(self.source)
        objects[sha(b'node')].write_bytes(b'changed')
        before = set(self.root.iterdir())
        with self.assertRaisesRegex(ValueError, '内容摘要不符'):
            offline.pack(self.archive, rows, observed, objects)
        self.assertEqual(set(self.root.iterdir()), before)

    def test_retired_files_require_same_path_and_reference(self):
        offline.pack(self.archive, *offline.scan(self.source))
        with zipfile.ZipFile(self.archive) as z:
            rows, observed = offline.verify(z)
            # 部分保留的批次即使含相同内容也不参与轮换。
            reference = rows['read-store'].copy()
            rows['baseline'] = reference
            observed['baseline'] = sorted(reference)
            for key in reference:
                path = self.source / 'baseline' / key
                path.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(self.source / 'read-store' / key, path)
            common = {'read-store/' + k: [z.getinfo(h).file_size, h] for k, h in reference.items()
                      if k.startswith(('orcad/', 'runtimes/'))}
            with patch.multiple(recovery, REFERENCE='baseline', COMMON_PIN=recovery.identity(common)):
                self.assertEqual(recovery.duplicates(z, rows, observed), common)
                reference['orcad/data/2'] = sha(b'node')
                with self.assertRaisesRegex(ValueError, '集合不符'):
                    recovery.duplicates(z, rows, observed)
                reference['orcad/data/2'] = sha(b'common')
            missing = 'read-store/orcad/data/2'
            (self.source / missing).unlink()
            self.assertEqual(recovery.state(self.source, rows, observed, common), {missing})
            (self.source / 'baseline/orcad/data/2').unlink()
            with self.assertRaisesRegex(ValueError, '原位保留'):
                recovery.state(self.source, rows, observed, common)

    def test_refill_only_missing_and_repeat(self):
        stage = self.root / 'stage'
        stage.mkdir()
        files = {'sub/a': [1, sha(b'a')], 'sub/b': [1, sha(b'b')]}
        (stage / 'sub').mkdir()
        for n in files:
            (stage / n).write_bytes(n[-1].encode())
        (self.source / 'sub').mkdir()
        b = self.source / 'sub/b'
        b.write_bytes(b'x')
        with self.assertRaisesRegex(ValueError, '拒绝替换'):
            recovery.refill(self.source, stage, files)
        self.assertFalse((self.source / 'sub/a').exists())
        self.assertEqual(b.read_bytes(), b'x')
        b.write_bytes(b'b')
        before = b.stat()
        self.assertEqual(recovery.refill(self.source, stage, files), 1)
        self.assertEqual(b.stat().st_ino, before.st_ino)
        self.assertEqual(b.stat().st_mtime_ns, before.st_mtime_ns)
        self.assertEqual(recovery.missing_files(self.source, files), [])
        (stage / 'sub/a').write_bytes(b'a')
        self.assertEqual(recovery.refill(self.source, stage, files), 0)

    def test_refill_rejects_escape_and_alias(self):
        for name in ('../other', 'A:/file', '/abc', 'x/./y', 'a\\b', 'a:b'):
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, '非法相对路径'):
                recovery.missing_files(self.source, {name: [1, sha(b'x')]})
        os.link(self.source / 'read-store/inputs.json', self.source / 'alias')
        with self.assertRaisesRegex(ValueError, '硬链接'):
            recovery.missing_files(self.source, {'alias': [6, sha(b'inputs')]})

    def test_cli_pack_detached_from_source(self):
        data = {'read-store/inputs.json': ('sample.txt', sha(b'inputs'))}
        with patch.object(cli, 'INPUTS', data):
            cli.prepare(self.source, self.archive)
            with self.assertRaises(FileExistsError):
                cli.prepare(self.source, self.archive)
            self.source.rename(self.root / 'detached')
            self.assertEqual(cli.verified_parts(self.archive), {'sample.txt': b'inputs'})

    def test_overlay_identity_includes_names_and_bytes(self):
        data = {'x.ts': b'a', 'y.ts': b'b'}
        pin = sha(json.dumps({k: sha(v) for k, v in data.items()}, sort_keys=True).encode('ascii'))
        with patch.object(source_check, 'OVERLAY', pin):
            self.assertEqual(source_check.verify_overlay(dict(reversed(data.items()))), pin)
            for changed in ({'x.ts': b'a'}, dict(data, other=b''), {'x.ts': b'b', 'y.ts': b'a'}):
                with self.assertRaisesRegex(ValueError, '覆盖项'):
                    source_check.verify_overlay(changed)

    def test_cli_check_rejects_unpinned_code_before_node(self):
        with zipfile.ZipFile(self.archive, 'x') as z:
            for name, _ in cli.INPUTS.values():
                z.writestr(name, b'not a verified module')
        with patch.object(cli.subprocess, 'run') as run, self.assertRaisesRegex(ValueError, '摘要不符'):
            cli.compare(self.archive)
        run.assert_not_called()


if __name__ == '__main__':
    unittest.main()

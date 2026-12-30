"""依赖清单与补回契约，只使用新建合成文件。"""
from contextlib import ExitStack
import hashlib
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import pve_modules as modules


def sha(data):
    return hashlib.sha256(data).hexdigest()


class ModuleTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        self.source = self.root / 'input'
        self.source.mkdir()
        self.staged = self.root / 'staged'
        self.zip = self.root / 'kit.zip'

    def test_pin_covers_contents_empty_dirs_and_links(self):
        data = [{'a': [1, sha(b'a')]}, ['empty'], {'link': '.pnpm/x'}]
        with patch.object(modules, 'PIN', sha(modules.encode(data))):
            self.assertEqual(modules.checked(modules.encode(data)), data)
            for item in ({'a': [1, sha(b'b')]}, [], {'link': '.pnpm/y'}):
                changed = data.copy()
                changed[1 if isinstance(item, list) else 2 if 'link' in item else 0] = item
                with self.assertRaisesRegex(ValueError, '清单不符'):
                    modules.checked(modules.encode(changed))

    def test_closure_keeps_transitive_cycle_and_external_entry(self):
        groups = ('a', 'b', 'c', 'extra', 'unused')
        folders = ['.pnpm'] + ['.pnpm/' + x for x in groups]
        files = {'.pnpm/' + x + '/file': [1, sha(b'x')] for x in groups}
        links = {'top': '.pnpm/a', 'tool': '.pnpm/unused', '.pnpm/a/b': '../b',
                 '.pnpm/b/c': '../c', '.pnpm/c/a': '../a', '.pnpm/unused/b': '../b'}
        with patch.multiple(modules, ENTRIES={'top'}, WORKSPACE={'extra'}):
            small = modules.slim([files, folders, links])
        self.assertEqual(set(small[0]), set(files) - {'.pnpm/unused/file'})
        self.assertEqual(set(small[2]), set(links) - {'.pnpm/unused/b', 'tool'})
        self.assertEqual(set(modules.delta([files, folders, links], small)), {'tool', '.pnpm/unused'})

    def test_link_must_target_known_directory(self):
        for bad in ('/absolute', 'C:/x', '../outside', '.pnpm/x/missing', '.pnpm/sub/../../../a'):
            with self.subTest(target=bad), self.assertRaises(ValueError):
                modules.target('link', bad, {'.pnpm/x'})
        self.assertIsNone(modules.target('@orca/process-host', '../../src/packages/process-host', set()))

    def test_external_hardlink_is_not_disposable(self):
        file = self.source / 'a'
        file.write_bytes(b'a')
        os.link(file, self.source / 'b')
        self.assertEqual(len(modules.inventory(self.source)[0]), 2)
        os.link(file, self.root / 'outside')
        with self.assertRaisesRegex(ValueError, '目录外硬链接'):
            modules.inventory(self.source)

    def test_validate_pack_before_materializing(self):
        data = b'candidate'
        h = sha(data)
        index = [{'f': [len(data), h]}, [], {}]
        for value in (data, b'altered!!', b'tiny'):
            with zipfile.ZipFile(self.zip, 'w') as z:
                z.writestr('index.json', modules.encode(index))
                z.writestr(h, value)
            with ExitStack() as stack, patch.object(modules, 'PIN', sha(modules.encode(index))), \
                    patch.object(modules, 'sources', return_value=({}, {}, {h: 'f'})):
                if value == data:
                    self.assertEqual(modules.verify_kit(stack, self.zip)[0], index)
                else:
                    with self.assertRaises(ValueError):
                        modules.verify_kit(stack, self.zip)

    def test_recover_partial_tree_without_overwriting(self):
        (self.source / 'kept').write_bytes(b'a')
        files = {'kept': [1, sha(b'a')], 'dir/new': [1, sha(b'b')], 'second': [1, sha(b'b')]}
        full = [files, ['dir', 'empty'], {}]
        with zipfile.ZipFile(self.zip, 'x') as z:
            z.writestr('value', b'b')
        with zipfile.ZipFile(self.zip) as z, patch.object(modules, 'MODULES', self.source):
            modules.materialize(self.staged, full, {sha(b'a'): 'kept'}, {sha(b'b'): (z, 'value')})
        (self.source / 'second').write_bytes(b'x')
        with self.assertRaisesRegex(ValueError, '拒绝替换'):
            modules.refill(self.source, self.staged, full)
        self.assertFalse((self.source / 'dir').exists())
        (self.source / 'second').write_bytes(b'b')
        before = (self.source / 'second').stat().st_ino
        self.assertEqual(modules.refill(self.source, self.staged, full), 2)
        self.assertEqual((self.source / 'second').stat().st_ino, before)
        self.assertFalse((self.source / 'second').samefile(self.source / 'dir/new'))
        self.assertEqual(modules.inventory(self.source), full)

    def test_changed_link_or_extra_path_rejected(self):
        full = [{}, ['dir'], {'link': 'dir'}]
        for bad in ([{}, [], {'link': 'other'}], [{}, ['extra'], {}], [{'dir': [0, sha(b'')]}, [], {}]):
            with self.assertRaisesRegex(ValueError, '拒绝替换'):
                modules.delta(full, bad)


if __name__ == '__main__':
    unittest.main()

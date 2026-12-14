"""合成候选、映像及启动器反例；不运行宿主，不访问桌面和网络。"""

import copy
import json
import struct
import unittest
from pathlib import Path
from unittest.mock import patch

from tools.ex030_provider import h2_candidate as candidate


def encode(value):
    return json.dumps(value, ensure_ascii=False, indent=2).encode('utf8')


def example_pe():
    data = bytearray(512)
    data[:2] = b'MZ'
    struct.pack_into('<I', data, 60, 64)
    data[64:68] = b'PE\0\0'
    struct.pack_into('<HHIIIHH', data, 68, 0x8664, 1, 0, 0, 0, 240, 2)
    struct.pack_into('<H', data, 88, 0x20b)
    struct.pack_into('<H', data, 156, 3)
    return bytes(data)


class CandidateTests(unittest.TestCase):
    def setUp(self):
        self.output = Path('C:/build/new')
        self.args = dict(cl='C:/msvc/cl.exe', argv=['frozen/host.cpp', 'same-batch/pt_ui.lib',
                         'same-batch/pt_geometry.lib', 'same-batch/pt_core.lib'], cwd='C:/build/old',
                         msvc='14.44.35207', sdk='10.0.26100.0\\', cp=[65001, 65001])
        self.headers = [f'C:/sdk/include/{i}.h' for i in range(101)]
        self.before = {'compiler': self.args, 'include_paths': sorted(str(Path(p)) for p in self.headers),
                       'histories': {'old-a': {'host': ['', 1, 'a' * 64]}, 'old-b': {'host': ['', 1, 'b' * 64]}},
                       'authorized_to_launch': False, 'checkout': {'head': candidate.CUTOFF,
                       'reference': candidate.CUTOFF, 'files': {'src/a.h': [12, 'c' * 64]}}}
        self.image = example_pe()
        self.obj = b'\x64\x86' + 30 * b'\0'
        self.before_data = encode(self.before)
        self.log = self.example_log()
        self.output_data = candidate.inspect_build(self.before, self.log, self.image, self.obj, self.output)
        self.manifest = {'schema': 'ex030-h2-transition-v1', 'before_sha256': candidate.sha(self.before_data),
                         'output': self.output_data}

    def example_log(self, **changes):
        args = {**self.args, 'cwd': self.output.as_posix(), **changes}
        incs = [f'注意: 包含文件:  {p}' for p in self.headers]
        return encode(args) + ('\n' + '\n'.join(incs) + '\n控制台恢复：936 936\n').encode('utf8')

    def verify(self, **overrides):
        manifest = encode(self.manifest)
        kwargs = dict(before_data=self.before_data, manifest_data=manifest, trusted_sha=candidate.sha(manifest),
                      current=self.before, log=self.log, image=self.image, obj=self.obj, output=self.output)
        return candidate.verify_candidate(**(kwargs | overrides))

    def test_matching_bytes_do_not_grant_launch_authority(self):
        self.assertEqual(self.verify(), self.output_data)
        self.assertIs(self.verify()['authorized_to_launch'], False)

    def test_new_manifest_requires_independent_digest_and_exact_before(self):
        with self.assertRaisesRegex(candidate.Reject, '外部信任'):
            self.verify(trusted_sha='0' * 64)
        with self.assertRaisesRegex(candidate.Reject, '构建前快照'):
            self.verify(before_data=self.before_data + b' ')
        with self.assertRaisesRegex(candidate.Reject, 'JSON 重复键'):
            bad = encode(self.manifest)[:-1] + b', "schema": "ex030-h2-transition-v1"}'
            self.verify(manifest_data=bad, trusted_sha=candidate.sha(bad))

    def test_build_head_is_fixed_even_when_reviewing_a_later_commit(self):
        live = copy.deepcopy(self.before)
        live['checkout']['head'] = 'f' * 40
        self.assertEqual(self.verify(current=live), self.output_data)
        self.before_data = encode(live)
        self.manifest['before_sha256'] = candidate.sha(self.before_data)
        with self.assertRaisesRegex(candidate.Reject, '指定基线'):
            self.verify(current=live)

    def test_drift_in_source_tests_or_other_snapshot_inputs(self):
        for key in ('src/a.h', 'CMakeLists.txt', 'tests/test_x.py'):
            with self.subTest(key=key), self.assertRaisesRegex(candidate.Reject, '保护输入变化'):
                altered = copy.deepcopy(self.before)
                altered['checkout']['files'][key] = [1, '5' * 64]
                self.verify(current=altered)

    def test_same_library_name_from_another_batch_is_rejected(self):
        argv = list(self.args['argv'])
        argv[1] = 'another-batch/pt_ui.lib'
        with self.assertRaisesRegex(candidate.Reject, '编译命令或头文件'):
            self.verify(log=self.example_log(argv=argv))

    def test_head_output_or_locale_changes_are_rejected(self):
        changes = [(self.log.replace(b'/100.h', b'/zzz.h'), '编译命令或头文件'),
                   (self.example_log(cwd='C:/build/old'), '编译命令或头文件'),
                   (self.example_log(cp=[65001, 936]), '双 UTF-8'),
                   (self.log[:-24], '控制台恢复')]
        for log, reason in changes:
            with self.subTest(reason=reason), self.assertRaisesRegex(candidate.Reject, reason):
                self.verify(log=log)

    def test_old_exe_cannot_be_relabelled(self):
        changed = copy.deepcopy(self.before)
        changed['histories']['old-a']['host'][2] = candidate.sha(self.image)
        with self.assertRaisesRegex(candidate.Reject, '复用了旧映像'):
            candidate.inspect_build(changed, self.log, self.image, self.obj, self.output)

    def test_changed_exe_or_obj_cannot_be_substituted(self):
        for key, contents in [('image', self.image + b'X'), ('obj', self.obj + b'Y')]:
            with self.subTest(key=key), self.assertRaisesRegex(candidate.Reject, '输出摘要'):
                self.verify(**{key: contents})

    def test_non_pe_wrong_arch_or_gui_is_rejected(self):
        wrong_arch = bytearray(self.image)
        struct.pack_into('<H', wrong_arch, 68, 0x14c)
        graphical = bytearray(self.image)
        struct.pack_into('<H', graphical, 156, 2)
        for value in (b'MZ', bytes(wrong_arch), bytes(graphical), self.image[:170]):
            with self.subTest(value=value[:10]), self.assertRaises(candidate.Reject):
                candidate.pe64(value)

    def test_static_launcher_review_never_executes_launcher(self):
        with patch('subprocess.Popen', side_effect=AssertionError('禁止启动')):
            result = candidate.constants(b'import subprocess\nsubprocess.Popen(["never"] )\nSHA="old"\n'
                                         b'APPROVED_DISPATCH=None\n', {'SHA', 'APPROVED_DISPATCH'})
        self.assertEqual(result, {'SHA': 'old', 'APPROVED_DISPATCH': None})
        with self.assertRaisesRegex(candidate.Reject, '常量重复'):
            candidate.constants(b'SHA="old"\nSHA="new"\n', {'SHA'})


if __name__ == '__main__':
    unittest.main()

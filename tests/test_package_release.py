"""合成部署包只验证成品读回与拒绝条件，不模拟 Windows 加载器。"""
import hashlib
import importlib.util
import io
import json
from pathlib import Path
import struct
import tempfile
import unittest
from unittest.mock import patch
import zipfile


spec = importlib.util.spec_from_file_location('package_release', Path(__file__).resolve().parents[1] / 'scripts/package-release.py')
release = importlib.util.module_from_spec(spec)
spec.loader.exec_module(release)


def image(machine=0x8664, magic=0x20b, dll=True):
    data = bytearray(64 + 24 + 240)
    struct.pack_into('<2s58xI', data, 0, b'MZ', 64)
    struct.pack_into('<4sHH12xHHH', data, 64, b'PE\0\0', machine, 1, 240, 0x2002 if dll else 2, magic)
    return bytes(data)


def fake_imports(path):
    dependencies = {
        'pt-renew.exe': ['qt6widgets.dll', 'msvcp140.dll'],
        'qt6widgets.dll': ['qt6gui.dll'],
        'qt6gui.dll': ['qt6core.dll'],
        'qsvg.dll': ['qt6svg.dll'],
        'qschannelbackend.dll': ['qt6network.dll'],
    }
    return '14.44.35230.0', dependencies.get(path.name.lower(), ['kernel32.dll']), []


class PackageTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.stage = self.root / 'package'
        self.archive = self.root / 'package.zip'
        self.exe = image(dll=False)
        self.digest = hashlib.sha256(self.exe).hexdigest()
        info = dict(build_commit='b' * 40, build_tree='c' * 40, version='0.14.0-alpha', architecture='windows-x64',
                    qt_version=release.QT_VERSION, executable_sha256=self.digest, track_creation=True,
                    track_creation_scope='simple-pcb-file-4-only', track_editing_scope='simple-ft-12mil-top-bottom-v1',
                    readonly=False, editing=True, saving=True,
                    track_width_editing=False, network_routing=False, clean_windows_verified=False,
                    overwrite_saving=False, original_autotrax_roundtrip_verified=False)
        receipt_keys = ('build_commit', 'build_tree', 'version', 'architecture', 'qt_version', 'executable_sha256',
                        'track_creation', 'track_creation_scope', 'track_editing_scope')
        receipt = json.dumps(dict({key: info[key] for key in receipt_keys}, configuration='Release',
                                  qt_core_sha256=hashlib.sha256(image()).hexdigest())).encode()
        info['build_receipt_sha256'] = hashlib.sha256(receipt).hexdigest()
        self.files = {
            'pt-renew.exe': self.exe, 'Qt6Core.dll': image(), 'Qt6Gui.dll': image(), 'Qt6Widgets.dll': image(),
            'platforms/qwindows.dll': image(), 'vc_redist.x64.exe': image(0x14c, 0x10b, False),
            'qt.conf': b'[Paths]\r\nPrefix=.\r\nPlugins=.\r\n', 'licenses/含 空格.txt': b'license',
            'README.md': '# PT Renew v0.14.0-alpha：合成发行指南\n'.encode('utf-8'),
            'release-info.json': json.dumps(info).encode(), release.RECEIPT: receipt,
        }

    def build(self, scanner=fake_imports):
        for name, data in self.files.items():
            path = self.stage / name
            path.parent.mkdir(exist_ok=True, parents=True)
            path.write_bytes(data)
        with patch.object(release, 'read_imports', side_effect=scanner):
            return release.write_verified_zip(self.stage, self.archive, self.digest)

    def test_reads_complete_zip_and_manifest_without_requiring_x64_installer_stub(self):
        self.assertEqual(self.build(), len(self.files) + 2)
        with zipfile.ZipFile(self.archive) as archive:
            raw = archive.read('package/' + release.IMPORTS)
            report = json.loads(raw)
            self.assertEqual(report['external'], {'windows': ['kernel32.dll'], 'vc_runtime': ['msvcp140.dll']})
            self.assertEqual(set(report['images']), {'pt-renew.exe', 'Qt6Core.dll', 'Qt6Gui.dll', 'Qt6Widgets.dll',
                                                      'platforms/qwindows.dll'})
            manifest = archive.read('package/FILES.sha256').decode().splitlines()
            members = {**self.files, release.IMPORTS: raw}
            self.assertCountEqual(manifest, [f'{hashlib.sha256(data).hexdigest()}  {name}'
                                             for name, data in members.items()])

    def test_rejects_wrong_copy_even_if_metadata_matches_staged_exe(self):
        self.files['pt-renew.exe'] += b'other'
        other = hashlib.sha256(self.files['pt-renew.exe']).hexdigest()
        self.files['release-info.json'] = json.dumps({'executable_sha256': other}).encode()
        with self.assertRaisesRegex(ValueError, '输入构建摘要'):
            self.build()

    def test_rejects_incorrect_metadata(self):
        self.files['release-info.json'] = b'{}'
        with self.assertRaisesRegex(ValueError, '元数据'):
            self.build()

    def test_missing_zipped_receipt_is_rejected(self):
        del self.files[release.RECEIPT]
        with self.assertRaisesRegex(ValueError, 'release-build.json'):
            self.build()

    def test_rejects_missing_or_wrong_packaged_readme(self):
        cases = (None, '', '# PT Renew v0.13.0-alpha：旧版指南\n', '# PT Renew v0.14.0-dev：开发指南\n',
                 '# PT Renew v0.14.0-alpha：指南\n<!-- 发行包说明结束 -->\n验收记录',
                 '# PT Renew v0.14.0-alpha: 半角冒号\n', '\n# PT Renew v0.14.0-alpha：标题不在首行\n')
        for index, guide in enumerate(cases):
            with self.subTest(guide=guide):
                self.stage = self.root / f'package-{index}'
                self.archive = self.stage.with_suffix('.zip')
                if guide is None:
                    del self.files['README.md']
                else:
                    self.files['README.md'] = guide.encode('utf-8')
                with self.assertRaisesRegex(ValueError, r'README\.md'):
                    self.build()
                self.assertFalse(self.archive.exists())

    def test_matching_manifest_does_not_hide_wrong_build_commit(self):
        info = json.loads(self.files['release-info.json'])
        info['build_commit'] = 'a' * 40
        self.files['release-info.json'] = json.dumps(info).encode()
        with self.assertRaisesRegex(ValueError, '构建回执'):
            self.build()

    def test_rejects_misplaced_windows_plugin(self):
        self.files['qwindows.dll'] = self.files.pop('platforms/qwindows.dll')
        with self.assertRaisesRegex(ValueError, 'platforms/qwindows.dll'):
            self.build()

    def test_rejects_empty_runtime_installer(self):
        self.files['vc_redist.x64.exe'] = b''
        with self.assertRaisesRegex(ValueError, 'vc_redist'):
            self.build()

    def test_rejects_wrong_or_truncated_images(self):
        for data in (b'', b'X' + image()[1:], image()[:70], image()[:-1], image(0xaa64), image(0x14c),
                     image(magic=0x10b), image(dll=False), image().replace(b'PE', b'XX')):
            with self.subTest(header=data[60:90]), self.assertRaises(ValueError):
                release.check_x64_image(io.BytesIO(data), len(data), 'test.dll')

    def test_svg_plugin_requires_svg_library(self):
        self.files['imageformats/QSVG.DLL'] = image()
        with self.assertRaisesRegex(ValueError, 'qt6svg.dll'):
            self.build()

    def test_tls_plugin_requires_network_library(self):
        self.files['tls/qschannelbackend.dll'] = image()
        with self.assertRaisesRegex(ValueError, 'qt6network.dll'):
            self.build()

    def test_dumpbin_separates_delay_imports_and_normalizes_case(self):
        text = ('Microsoft (R) COFF/PE Dumper Version 14.44.35230.0\r\nDump of file C:/测试/test.dll\r\n'
                '  Image has the following dependencies:\r\n    Qt6Gui.DLL\r\n    KERNEL32.dll\r\n'
                '  Image has the following delay load dependencies:\r\n    Qt6Svg.dll\r\n  Summary\r\n')
        self.assertEqual(release.parse_dependents(text),
                         ('14.44.35230.0', ['kernel32.dll', 'qt6gui.dll'], ['qt6svg.dll']))
        for invalid in ('', text.split('Summary')[0], text.replace('Qt6Svg.dll', ''),
                        text.replace('KERNEL32.dll', 'unknown output'), text.replace('Qt6Gui.DLL', 'sub/Qt6Gui.dll')):
            with self.subTest(invalid=invalid), self.assertRaises(ValueError):
                release.parse_dependents(invalid)

    def test_new_plugin_and_transitive_dependency_are_checked(self):
        self.files['styles/test.dll'] = image()
        self.files['QT6NEW.DLL'] = image()
        self.files['sub/Qt6Missing.dll'] = image()

        def scan(path):
            version, direct, delayed = fake_imports(path)
            if path.name == 'test.dll':
                direct.append('qt6new.dll')
            if path.name == 'QT6NEW.DLL':
                delayed.append('qt6missing.dll')
            return version, direct, delayed

        with self.assertRaisesRegex(ValueError, 'QT6NEW.DLL.*qt6missing.dll'):
            self.build(scan)
        self.assertFalse(self.archive.exists())

    def test_unclassified_external_library_stops_packaging(self):
        with self.assertRaisesRegex(ValueError, 'thirdparty.dll'):
            self.build(lambda path: ('14.44', ['thirdparty.dll'], []))
        self.assertFalse(self.archive.exists())

    def test_scanner_failure_does_not_create_archive(self):
        with self.assertRaises(OSError):
            self.build(OSError('工具不可用'))
        self.assertFalse(self.archive.exists())

    def test_replacing_image_during_scan_is_rejected(self):
        def scan(path):
            path.write_bytes(b'changed')
            return fake_imports(path)

        with self.assertRaisesRegex(ValueError, '扫描期间部署映像'):
            self.build(scan)

    def test_zip_readback_rejects_missing_image_in_report(self):
        scan = release.import_report

        def incomplete(stage, files):
            report = scan(stage, files)
            del report['images']['platforms/qwindows.dll']
            return report

        with patch.object(release, 'import_report', side_effect=incomplete), self.assertRaisesRegex(ValueError, '映像集合'):
            self.build()
        self.assertFalse(self.archive.exists())
        self.assertTrue(self.archive.with_suffix('.zip.unverified').exists())

    def test_checks_optional_dll_inside_zip(self):
        self.files['styles/optional.DLL'] = image(0xaa64)
        with self.assertRaisesRegex(ValueError, 'optional.DLL'):
            self.build()

    def test_rejects_archive_drift_from_staged_hashes(self):
        self.build()
        expected = {name: hashlib.sha256(data).hexdigest() for name, data in self.files.items()}
        expected[release.IMPORTS] = release.sha256(self.stage / release.IMPORTS)
        expected['FILES.sha256'] = release.sha256(self.stage / 'FILES.sha256')
        for name in [release.IMPORTS, 'FILES.sha256', 'licenses/含 空格.txt', 'pt-renew.exe']:
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, '成员摘要'):
                release.verify_zip(self.archive, self.stage.name, {**expected, name: '0' * 64})
        with self.assertRaisesRegex(ValueError, '大小写'):
            release.verify_zip(self.archive, self.stage.name, {**expected, 'qt6core.dll': '0' * 64})
        with zipfile.ZipFile(self.archive, 'a') as archive, self.assertWarns(UserWarning):
            archive.writestr('package/pt-renew.exe', self.exe)
        with self.assertRaisesRegex(ValueError, '重复'):
            release.verify_zip(self.archive, self.stage.name, expected)

    def candidate(self):
        build = self.root / 'build'
        header = build / 'generated/application/Version.h'
        header.parent.mkdir(parents=True)
        header.write_text('#define PT_RENEW_TRACK_CREATION 1\n'
                          'inline constexpr char ApplicationVersion[] = "0.14.0-alpha";\n', encoding='utf-8')
        (build / 'pt-renew.exe').write_bytes(self.exe)
        (self.root / 'bin').mkdir()
        (self.root / 'bin/Qt6Core.dll').write_bytes(self.files['Qt6Core.dll'])
        (build / 'generated/release-config.txt').write_text(
            'version=0.14.0-alpha\nconfiguration=Release\ntrack_creation=ON\n'
            'track_editing_scope=simple-ft-12mil-top-bottom-v1\n'
            f'qt_version={release.QT_VERSION}\nqt_dir={self.root / "lib/cmake/Qt6"}\n'
            'compiler=MSVC\ncompiler_version=19.44.35230.0\n'
            'toolset=14.44.35207\nwindows_sdk=10.0.26100.0\\\n', encoding='utf-8')
        with patch.object(release, 'git', return_value='c' * 40):
            facts = release.build_facts(build, self.root.resolve(), 'b' * 40)
        receipt = build / release.RECEIPT
        receipt.write_text(json.dumps(facts), encoding='utf-8')
        return build, release.sha256(receipt)

    def mock_package(self, deploy):
        build, digest = self.candidate()
        # 只使用合成发行材料，不依赖正式说明或示例是否已入树。
        repo = self.root / 'repo'
        (repo / 'docs/releases').mkdir(parents=True)
        (repo / 'docs/releases/v0.14.0-alpha.md').write_text(
            '# PT Renew v0.14.0-alpha：合成发行说明\n\n<!-- 发行包说明结束 -->\n', encoding='utf-8')
        (repo / 'LICENSE').write_text('合成许可', encoding='utf-8')
        (repo / 'examples').mkdir()
        (repo / 'examples/preview.pcb').write_bytes(b'PCB FILE 4\r\nENDPCB\r\n')
        with patch.object(release, 'ROOT', repo), patch.object(release, 'QT_SOURCE_HASHES', {}), \
                patch.object(release.subprocess, 'run', side_effect=deploy), \
                patch.object(release, 'read_imports', side_effect=fake_imports), \
                patch.object(release, 'clean_head', return_value='a' * 40), patch.object(release, 'git', return_value='c' * 40):
            return release.package(build, self.root / 'out', self.root, self.root, 'b' * 40, digest)

    def test_candidate_mismatch_stops_before_deployment(self):
        build, digest = self.candidate()
        receipt = build / release.RECEIPT
        output = self.root / 'out'
        with patch.object(release, 'QT_SOURCE_HASHES', {}), patch.object(release, 'clean_head', return_value='a' * 40), \
                patch.object(release, 'git', return_value='c' * 40), patch.object(release.subprocess, 'run') as deploy:
            def rejected(commit='b' * 40, expected=digest):
                with self.assertRaises((ValueError, FileNotFoundError)):
                    release.package(build, output, self.root, self.root, commit, expected)
                deploy.assert_not_called()
                self.assertFalse(output.exists())

            rejected(commit='a' * 40)
            rejected(expected='0' * 64)
            exe = build / 'pt-renew.exe'
            exe.write_bytes(self.exe[:-1] + b'X')
            rejected()
            exe.write_bytes(self.exe)
            qt_core = self.root / 'bin/Qt6Core.dll'
            qt_core.write_bytes(b'other')
            rejected()
            qt_core.write_bytes(self.files['Qt6Core.dll'])
            data = json.loads(receipt.read_bytes())
            for field, value in [('configuration', 'Debug'), ('architecture', 'windows-arm64'), ('build_tree', 'a' * 40),
                                 ('qt_version', '6.11.0'), ('target', 'pt-writing-tests'), ('executable_bytes', 1),
                                 ('version', '0.13.0-alpha'), ('version', '0.14.0-dev'),
                                 ('track_creation', False), ('track_creation', 1),
                                 ('track_creation_scope', 'all-boards'), ('track_creation_scope', None),
                                 ('track_editing_scope', 'simple-pcb-file-4-only'), ('track_editing_scope', None)]:
                with self.subTest(field=field, value=value):
                    modified = {**data, field: value}
                    if value is None:
                        del modified[field]
                    receipt.write_text(json.dumps(modified), encoding='utf-8')
                    rejected(expected=release.sha256(receipt))
            receipt.unlink()
            rejected()

    def test_zip_rejects_wrong_release_claims_even_with_consistent_hashes(self):
        base_info = json.loads(self.files['release-info.json'])
        base_receipt = json.loads(self.files[release.RECEIPT])
        cases = [
            ('回执', 'track_creation', False), ('元数据', 'track_creation', 1),
            ('回执', 'track_creation_scope', 'all-boards'), ('元数据', 'track_creation_scope', None),
            ('回执', 'track_editing_scope', None), ('元数据', 'track_editing_scope', None),
            ('回执', 'track_editing_scope', 'simple-pcb-file-4-only'),
            ('元数据', 'track_editing_scope', 'simple-pcb-file-4-only'),
            ('两者', 'track_editing_scope', 'simple-pcb-file-4-only'),
            ('两者', 'track_creation_scope', 'simple-ft-12mil-top-bottom-v1'),
            ('两者', 'version', '0.13.0-alpha'), ('两者', 'version', '0.14.0-dev'), ('回执', 'configuration', 'Debug'),
            ('元数据', 'readonly', True), ('元数据', 'editing', 1), ('元数据', 'saving', False),
            ('元数据', 'overwrite_saving', True), ('元数据', 'clean_windows_verified', True),
            ('元数据', 'original_autotrax_roundtrip_verified', True),
            *(('元数据', field, value) for field in ('track_width_editing', 'network_routing')
              for value in (True, 0, None)),
        ]
        for index, (target, field, value) in enumerate(cases):
            with self.subTest(target=target, field=field, value=value):
                self.stage = self.root / f'package-{index}'
                self.archive = self.stage.with_suffix('.zip')
                info, receipt = base_info.copy(), base_receipt.copy()
                for label, data in [('元数据', info), ('回执', receipt)]:
                    if target in (label, '两者'):
                        if value is None:
                            del data[field]
                        else:
                            data[field] = value
                raw = json.dumps(receipt).encode()
                info['build_receipt_sha256'] = hashlib.sha256(raw).hexdigest()
                self.files[release.RECEIPT] = raw
                self.files['release-info.json'] = json.dumps(info).encode()
                with self.assertRaisesRegex(ValueError, '元数据'):
                    self.build()
                self.assertFalse(self.archive.exists())

    def test_rejects_wrong_release_configuration_or_header(self):
        build, _ = self.candidate()
        scope = 'track_editing_scope=simple-ft-12mil-top-bottom-v1'
        cases = [
            ('release-config.txt', 'track_creation=ON', 'track_creation=OFF', '受限新增走线'),
            ('release-config.txt', 'track_creation=ON', '', '受限新增走线'),
            ('release-config.txt', 'track_creation=ON', 'track_creation=OFF\ntrack_creation=ON', '重复键'),
            ('release-config.txt', '0.14.0-alpha', '0.13.0-alpha', '构建版本'),
            ('release-config.txt', '0.14.0-alpha', '0.14.0-dev', '构建版本'),
            ('release-config.txt', scope, '', 'track_editing_scope'),
            ('release-config.txt', scope, 'track_editing_scope=simple-pcb-file-4-only', 'track_editing_scope'),
            ('application/Version.h', 'TRACK_CREATION 1', 'TRACK_CREATION 0', '受限新增走线'),
            ('application/Version.h', '#define PT_RENEW_TRACK_CREATION 1', '// 未生成宏', '受限新增走线'),
            ('application/Version.h', 'TRACK_CREATION 1', 'TRACK_CREATION 1\n#define PT_RENEW_TRACK_CREATION 0',
             '受限新增走线'),
            ('application/Version.h', '0.14.0-alpha', '0.13.0-alpha', '构建版本头'),
            ('application/Version.h', '0.14.0-alpha', '0.14.0-dev', '构建版本头'),
        ]
        for name, field, changed, error in cases:
            path = build / 'generated' / name
            original = path.read_text(encoding='utf-8')
            # 删除整行，避免把空行误当作无效配置键。
            old = field if changed else field + '\n'
            path.write_text(original.replace(old, changed), encoding='utf-8')
            with self.subTest(name=name, changed=changed), patch.object(release, 'git', return_value='c' * 40), \
                    self.assertRaisesRegex(ValueError, error):
                release.build_facts(build, self.root.resolve(), 'b' * 40)
            path.write_text(original, encoding='utf-8')

    def test_failed_or_reused_build_never_issues_receipt(self):
        build = self.root / 'new'
        with patch.object(release, 'clean_head', return_value='b' * 40), \
                patch.object(release.subprocess, 'run', side_effect=[None, RuntimeError('构建失败')]) as run:
            with self.assertRaisesRegex(RuntimeError, '构建失败'):
                release.build_release(build, self.root)
            with self.assertRaises(FileExistsError):
                release.build_release(build, self.root)
            self.assertEqual(run.call_count, 2)
            self.assertFalse((build / release.RECEIPT).exists())

    def test_dirty_tree_cannot_issue_receipt(self):
        with patch.object(release, 'git', return_value=' M src/main.cpp'), self.assertRaisesRegex(ValueError, '干净'):
            release.build_release(self.root / 'new', self.root)
        self.assertFalse((self.root / 'new').exists())

    def test_success_receipt_matches_finished_archive(self):
        def deploy(command, **kwargs):
            stage = Path(command[-1]).parent
            for name, data in self.files.items():
                if name.endswith('.dll') or name == 'vc_redist.x64.exe':
                    path = stage / name
                    path.parent.mkdir(parents=True, exist_ok=True)
                    path.write_bytes(data)

        result = self.mock_package(deploy)
        output = self.root / 'out'
        self.assertEqual(json.loads((output / 'package-result.json').read_bytes()), result)
        self.assertEqual(result['zip_sha256'], release.sha256(result['zip']))
        self.assertEqual(result['executable_sha256'], self.digest)
        self.assertEqual(result['packaging_commit'], 'a' * 40)
        self.assertEqual(result['build_commit'], 'b' * 40)
        self.assertEqual(result['build_tree'], 'c' * 40)
        with zipfile.ZipFile(result['zip']) as archive:
            self.assertEqual(result['package_files'], len(archive.infolist()))
            prefix = Path(result['package']).name + '/'
            self.assertEqual(prefix, 'pt-renew-v0.14.0-alpha-windows-x64/')
            first_line = archive.read(prefix + 'README.md').decode('utf-8').partition('\n')[0]
            self.assertTrue(first_line.startswith('# PT Renew v0.14.0-alpha：'), first_line)
            receipt = archive.read(prefix + release.RECEIPT)
            self.assertEqual(hashlib.sha256(receipt).hexdigest(), result['build_receipt_sha256'])
            facts = json.loads(receipt)
            self.assertEqual(facts['executable_sha256'], self.digest)
            self.assertEqual(facts['configuration'], 'Release')
            info = json.loads(archive.read(prefix + 'release-info.json'))
            for data in (facts, info, result):
                self.assertEqual(data['version'], '0.14.0-alpha')
                self.assertIs(data['track_creation'], True)
                self.assertEqual(data['track_creation_scope'], 'simple-pcb-file-4-only')
                self.assertEqual(data['track_editing_scope'], 'simple-ft-12mil-top-bottom-v1')
            for key in ('track_width_editing', 'network_routing'):
                self.assertNotIn(key, facts)
                self.assertIs(info[key], False)
                self.assertIs(result[key], False)
            for key in ('overwrite_saving', 'original_autotrax_roundtrip_verified', 'clean_windows_verified'):
                self.assertIs(info[key], False)

    def test_failed_deployment_does_not_emit_success_receipts(self):
        with self.assertRaisesRegex(ValueError, 'qt6widgets.dll'):
            self.mock_package(None)
        output = self.root / 'out'
        self.assertFalse(list(output.glob('*.zip')))
        self.assertFalse(list(output.glob('*.zip.unverified')))
        self.assertFalse((output / 'SHA256SUMS.txt').exists())
        self.assertFalse((output / 'package-result.json').exists())


if __name__ == '__main__':
    unittest.main()

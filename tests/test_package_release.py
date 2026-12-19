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


class PackageTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.stage = self.root / 'package'
        self.archive = self.root / 'package.zip'
        self.exe = image(dll=False)
        self.digest = hashlib.sha256(self.exe).hexdigest()
        info = dict(build_commit='b' * 40, build_tree='c' * 40, version=release.VERSION, architecture='windows-x64',
                    qt_version=release.QT_VERSION, executable_sha256=self.digest)
        receipt = json.dumps(dict(info, qt_core_sha256=hashlib.sha256(image()).hexdigest())).encode()
        info['build_receipt_sha256'] = hashlib.sha256(receipt).hexdigest()
        self.files = {
            'pt-renew.exe': self.exe, 'Qt6Core.dll': image(), 'Qt6Gui.dll': image(), 'Qt6Widgets.dll': image(),
            'platforms/qwindows.dll': image(), 'vc_redist.x64.exe': image(0x14c, 0x10b, False),
            'qt.conf': b'[Paths]\r\nPrefix=.\r\nPlugins=.\r\n', 'licenses/含 空格.txt': b'license',
            'release-info.json': json.dumps(info).encode(), release.RECEIPT: receipt,
        }

    def build(self):
        for name, data in self.files.items():
            path = self.stage / name
            path.parent.mkdir(exist_ok=True, parents=True)
            path.write_bytes(data)
        return release.write_verified_zip(self.stage, self.archive, self.digest)

    def test_reads_complete_zip_and_manifest_without_requiring_x64_installer_stub(self):
        self.assertEqual(self.build(), len(self.files) + 1)
        with zipfile.ZipFile(self.archive) as archive:
            manifest = archive.read('package/FILES.sha256').decode().splitlines()
            self.assertCountEqual(manifest, [f'{hashlib.sha256(data).hexdigest()}  {name}'
                                             for name, data in self.files.items()])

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
        with self.assertRaisesRegex(ValueError, 'Qt6Svg.dll'):
            self.build()

    def test_tls_plugin_requires_network_library(self):
        self.files['tls/qschannelbackend.dll'] = image()
        with self.assertRaisesRegex(ValueError, 'Qt6Network.dll'):
            self.build()

    def test_checks_optional_dll_inside_zip(self):
        self.files['styles/optional.DLL'] = image(0xaa64)
        with self.assertRaisesRegex(ValueError, 'optional.DLL'):
            self.build()

    def test_rejects_archive_drift_from_staged_hashes(self):
        self.build()
        expected = {name: hashlib.sha256(data).hexdigest() for name, data in self.files.items()}
        expected['FILES.sha256'] = release.sha256(self.stage / 'FILES.sha256')
        for name in ['FILES.sha256', 'licenses/含 空格.txt', 'pt-renew.exe']:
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
        header.write_text(f'inline constexpr char ApplicationVersion[] = "{release.VERSION}";', encoding='utf-8')
        (build / 'pt-renew.exe').write_bytes(self.exe)
        (self.root / 'bin').mkdir()
        (self.root / 'bin/Qt6Core.dll').write_bytes(self.files['Qt6Core.dll'])
        (build / 'generated/release-config.txt').write_text(
            f'version={release.VERSION}\nconfiguration=Release\nqt_version={release.QT_VERSION}\n'
            f'qt_dir={self.root / "lib/cmake/Qt6"}\ncompiler=MSVC\ncompiler_version=19.44.35230.0\n'
            'toolset=14.44.35207\nwindows_sdk=10.0.26100.0\\\n', encoding='utf-8')
        with patch.object(release, 'git', return_value='c' * 40):
            facts = release.build_facts(build, self.root.resolve(), 'b' * 40)
        receipt = build / release.RECEIPT
        receipt.write_text(json.dumps(facts), encoding='utf-8')
        return build, release.sha256(receipt)

    def mock_package(self, deploy):
        build, digest = self.candidate()
        with patch.object(release, 'QT_SOURCE_HASHES', {}), patch.object(release.subprocess, 'run', side_effect=deploy), \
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
                                 ('qt_version', '6.11.0'), ('target', 'pt-writing-tests'), ('executable_bytes', 1)]:
                with self.subTest(field=field):
                    receipt.write_text(json.dumps({**data, field: value}), encoding='utf-8')
                    rejected(expected=release.sha256(receipt))
            receipt.unlink()
            rejected()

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
            receipt = archive.read(Path(result['package']).name + '/' + release.RECEIPT)
            self.assertEqual(hashlib.sha256(receipt).hexdigest(), result['build_receipt_sha256'])
            self.assertEqual(json.loads(receipt)['executable_sha256'], self.digest)

    def test_failed_deployment_does_not_emit_success_receipts(self):
        with self.assertRaisesRegex(ValueError, '缺少必要文件'):
            self.mock_package(None)
        output = self.root / 'out'
        self.assertFalse(list(output.glob('*.zip')))
        self.assertEqual(len(list(output.glob('*.zip.unverified'))), 1)
        self.assertFalse((output / 'SHA256SUMS.txt').exists())
        self.assertFalse((output / 'package-result.json').exists())


if __name__ == '__main__':
    unittest.main()

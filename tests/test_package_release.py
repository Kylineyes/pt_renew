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
        self.files = {
            'pt-renew.exe': self.exe, 'Qt6Core.dll': image(), 'Qt6Gui.dll': image(), 'Qt6Widgets.dll': image(),
            'platforms/qwindows.dll': image(), 'vc_redist.x64.exe': image(0x14c, 0x10b, False),
            'qt.conf': b'[Paths]\r\nPrefix=.\r\nPlugins=.\r\n', 'licenses/含 空格.txt': b'license',
            'release-info.json': json.dumps({'executable_sha256': self.digest}).encode(),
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

    def mock_package(self, deploy):
        build = self.root / 'build'
        header = build / 'generated/application/Version.h'
        header.parent.mkdir(parents=True)
        header.write_text(f'"{release.VERSION}"', encoding='utf-8')
        (build / 'pt-renew.exe').write_bytes(self.exe)
        with patch.object(release, 'QT_SOURCE_HASHES', {}), patch.object(release.subprocess, 'run', side_effect=deploy), \
                patch.object(release.subprocess, 'check_output', return_value='a' * 40):
            return release.package(build, self.root / 'out', self.root, self.root)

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
        self.assertIsNone(result['build_commit'])
        with zipfile.ZipFile(result['zip']) as archive:
            self.assertEqual(result['package_files'], len(archive.infolist()))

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

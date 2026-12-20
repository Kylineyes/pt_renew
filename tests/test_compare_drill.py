import hashlib
import json
import os
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
import unittest


SCRIPT = Path(__file__).resolve().parents[1] / 'tools' / 'compare_drill.py'
summary = runpy.run_path(str(SCRIPT))['drill_summary']
INCH = (b'M48\nINCH\nT01C0.012\nT02C0.030\n%\nG90\nG05\nT02\nX1.100Y0.100\nX0.100Y0.600\n'
        b'T01\nX0.100Y0.100\nX-0.001Y0.000\nX0.100Y0.100\nM30\n')
METRIC = (b'M48\nMETRIC\nT99C0.3048\nT08C0.762\n%\nG90\nG05\nT99\nX2.54Y2.54\nX-0.0254Y-0.0\n'
          b'X2.54Y2.54\nT08\nX2.54Y15.24\nX27.94Y2.54\nM30').replace(b'\n', b'\r\n')
PCB = (b'PCB FILE 4\nFV\n100 100 24 12\nFP\n1100 100 60 60 1 30 1 13\n1\nFV\n-1 0 24 12\n'
       b'COMP\nU1\nDIP\nV\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2\nCP\n100 600 60 60 1 30 1 13\n2\n'
       b'CV\n100 100 24 12\nENDCOMP\nFP\n10 20 40 40 1 0 1 6\n3\nENDPCB\n')
EXPECTED = hashlib.sha256(b'-1 0 12\n100 100 12\n100 100 12\n100 600 30\n1100 100 30\n').hexdigest()


class DrillFormatTests(unittest.TestCase):
    def test_signed_numeric_order_and_repeats(self):
        for data in (METRIC, INCH):
            result = summary(data)
            self.assertEqual((result['hits'], result['distinctCenters']), (5, 4))
            self.assertEqual(result['xyDrillMilSha256'], EXPECTED)
            self.assertEqual(result['sha256'], hashlib.sha256(data).hexdigest())

    def reject(self, old, *replacements):
        self.assertIn(old, INCH)
        for new in replacements:
            with self.subTest(new=new), self.assertRaises(ValueError):
                summary(INCH.replace(old, new, 1))

    def test_requires_explicit_units(self):
        self.reject(b'INCH\n', b'', b'INCH,LZ\n', b'INCH\nMETRIC\n', b'inch\n')

    def test_requires_absolute_drill_mode(self):
        self.reject(b'G90\nG05\n', b'', b'G91\nG05\n', b'G90\n', b'G90\nG01\n')

    def test_requires_full_coordinates(self):
        self.reject(b'X1.100Y0.100', b'X1100Y0.100', b'X1.100', b'X.1Y.2', b'X0.1Y0.1G85X0.2Y0.3', b'R2X0.1Y0.1')

    def test_does_not_round(self):
        self.reject(b'X1.100', b'X1.100000001', b'X-0.0001', b'X1000.001')
        with self.assertRaises(ValueError):
            summary(METRIC.replace(b'0.3048', b'0.30479999'))

    def test_tool_definitions(self):
        self.reject(b'T02C0.030', b'T01C0.030', b'T00C0.030', b'T02C0.000', b'T02C30', b'T02C0.030F1')
        self.reject(b'G05\nT02\n', b'G05\n', b'G05\nT03\n')

    def test_end_is_required_and_final(self):
        self.reject(b'M30\n', b'', b'M30\nM30\n', b'M30\r', b'M30\n\x1a', b'M30\n\n')
        with self.assertRaises(ValueError):
            summary(INCH.split(b'G05')[0] + b'G05\nM30\n')

    def test_record_limit(self):
        header = INCH.split(b'X1.100')[0]
        with self.assertRaises(ValueError):
            summary(header + b'X1.0Y2.0\n' * 200001 + b'M30\n')


@unittest.skipUnless(os.getenv('PT_PCB_CHECK_EXECUTABLE'), '需指定构建后的 pt-pcb-check')
class DrillComparisonTests(unittest.TestCase):
    def check(self, data, code, pcb=PCB):
        with tempfile.TemporaryDirectory() as folder:
            board = Path(folder) / '板图%1.pcb'
            drill = Path(folder) / '钻孔 样例.drl'
            board.write_bytes(pcb)
            drill.write_bytes(data)
            result = subprocess.run([sys.executable, '-I', '-B', SCRIPT, '--checker',
                                     os.environ['PT_PCB_CHECK_EXECUTABLE'], board, drill],
                                    capture_output=True, timeout=10)
            self.assertEqual(result.returncode, code, result.stdout + result.stderr)
            self.assertEqual(board.read_bytes(), pcb)
            self.assertEqual(drill.read_bytes(), data)
            report = json.loads(result.stdout)
            self.assertIs(report['manufacturingVerified'], False)
            if code == 1:
                self.assertEqual(set(report), {'error', 'manufacturingVerified'})
            else:
                self.assertIs(report['sameHoleMultiset'], code == 0)
                self.assertEqual(report['boardSha256'], hashlib.sha256(pcb).hexdigest())
                self.assertEqual(report['holeSummary']['xyDrillMilSha256'], EXPECTED)

    def test_inch_and_metric(self):
        self.check(INCH, 0)
        self.check(METRIC, 0)

    def test_axis_swap(self):
        self.check(INCH.replace(b'X1.100Y0.100', b'X0.100Y1.100'), 2)

    def test_diameter_change(self):
        self.check(INCH.replace(b'C0.030', b'C0.035'), 2)

    def test_deduplication(self):
        self.check(INCH.replace(b'X0.100Y0.100\n', b'', 1), 2)

    def test_bad_board(self):
        self.check(INCH, 1, PCB[:-7])

    def test_bad_drill(self):
        self.check(INCH + b'X1.000Y1.000\n', 1)

"""固定 H2 合成板的几何反例。测试不访问桌面或历史现场材料。"""
from copy import deepcopy
import json
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from audit_h2_geometry import audit_geometry, unique_object


def fixture():
    source = [[100, 100, 400, 500, 10, 1, None, -1], [600, 100, 900, 100, 12, 6, 42, -1],
              [0, 0, 100, 0, 10, 1, None, 0]]
    initial = dict(path='A.PCB', source_sha='92f1a18c0a7cd84b847431be564a9229b685cee9a626acb2e86c3d3ff10490dd',
                   original='a', document='b', revision='2', tracks=3,
                   dirty=False, undo=False, redo=False, saved_summary=False)
    edited = dict(initial, document='c', revision='3', dirty=True, undo=True)
    result = [dict(event='start', scenario='H2'),
              dict(event='before-move', state=initial, geometry=dict(canvas_matches=True,
                   source=deepcopy(source), working=deepcopy(source))),
              dict(event='dirty-from-move', **edited)]
    for key in ('after-move', 'request', 'discard-active', 'nested-inspect-start', 'nested-geometry',
                'nested-inspect-return', 'outer-choice-observed', 'post-drain', 'business-result',
                'stop', 'pre-close', 'final-geometry', 'final'):
        row = dict(event=key, state=edited.copy())
        if key in ('after-move', 'nested-geometry', 'final-geometry'):
            row.update(canvas_matches=True, source=deepcopy(source), working=deepcopy(source))
            row['working'][1][:4] = [620, 115, 920, 115]
        result.append(row)
    return result


class H2GeometryTests(unittest.TestCase):
    def test_complete_and_live_prefixes(self):
        events = fixture()
        events.insert(1, dict(event='qt-module'))
        audit_geometry(events)
        for n in range(1, len(events)):
            with self.subTest(n=n):
                audit_geometry(events[:n], complete=False)
                with self.assertRaises(ValueError):
                    audit_geometry(events[:n])

    def test_missing_reordered_or_repeated(self):
        rows = fixture()
        for i in range(len(rows)):
            for replacement in ([], [rows[i], rows[i]]):
                with self.subTest(i=i), self.assertRaises(ValueError):
                    audit_geometry(rows[:i] + replacement + rows[i + 1:])
        rows[-1], rows[-2] = rows[-2], rows[-1]
        with self.assertRaises(ValueError):
            audit_geometry(rows)

    def test_wrong_geometry_or_type(self):
        for event in ('after-move', 'nested-geometry', 'final-geometry'):
            for table, track, field, bad in [('source', 1, 0, 620), ('working', 0, 0, 120),
                                              ('working', 2, 7, False), ('working', 1, 0, 620.0),
                                              ('working', 1, 1, 100), ('working', 1, 6, None)]:
                rows = fixture()
                row = next(item for item in rows if item['event'] == event)
                row[table][track][field] = bad
                with self.subTest(event=event, change=(table, track, field)), self.assertRaises(ValueError):
                    audit_geometry(rows)

    def test_prepublication_mismatch(self):
        rows = fixture()[:6]
        rows[3]['canvas_matches'] = False
        with self.assertRaises(ValueError):
            audit_geometry(rows, complete=False)

    def test_history_and_document_change(self):
        for key, value in [('revision', '4'), ('document', 'd'), ('path', 'B.PCB'), ('source_sha', 'e' * 64),
                           ('dirty', 1), ('saved_summary', True), ('undo', False), ('redo', True)]:
            rows = fixture()
            rows[-1]['state'][key] = value
            with self.subTest(key=key), self.assertRaises(ValueError):
                audit_geometry(rows)

    def test_wrong_initial_board(self):
        for key, value in [('path', 'B.PCB'), ('source_sha', '0' * 64), ('tracks', 2)]:
            rows = fixture()
            for row in rows:
                if 'state' in row:
                    row['state'][key] = value
            rows[2][key] = value
            with self.subTest(key=key), self.assertRaises(ValueError):
                audit_geometry(rows)

    def test_duplicate_json_key(self):
        with self.assertRaises(ValueError):
            json.loads('{"event":"final","event":"start"}', object_pairs_hook=unique_object)


if __name__ == '__main__':
    unittest.main()

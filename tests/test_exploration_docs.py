"""探索文档检查器的证据边界、分层索引与按需查询回归。"""
import importlib.util
import io
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location('check_exploration_docs', ROOT / 'tools/check_exploration_docs.py')
CHECK = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(CHECK)


class EvidenceLinkTests(unittest.TestCase):
    def test_local_evidence_is_not_portable_document(self):
        for target in ('../.local-analysis/missing.json', '../../other-tree/.local-analysis/a.md#旧锚点',
                       '../%2Elocal-analysis/missing.png', r'..\.local-analysis\missing.json'):
            with self.subTest(target=target):
                self.assertIsNone(CHECK.resolve(ROOT / 'docs/example.md', target))

    def test_external_and_absolute_links_remain_excluded(self):
        for target in ('https://example.invalid/a.md', 'C:/missing/evidence.json', '/missing/evidence.json'):
            with self.subTest(target=target):
                self.assertIsNone(CHECK.resolve(ROOT / 'docs/example.md', target))

    def test_repository_file_and_anchor_are_still_checked(self):
        source = ROOT / 'docs/example.md'
        self.assertEqual(CHECK.resolve(source, 'missing.md#段落'), (ROOT / 'docs/missing.md', '段落'))
        self.assertEqual(CHECK.resolve(source, '../src/missing.h'), (ROOT / 'src/missing.h', ''))
        self.assertEqual(CHECK.resolve(source, '#当前'), (source, '当前'))

    def test_similar_name_does_not_hide_document_links(self):
        source = ROOT / 'docs/example.md'
        self.assertIsNotNone(CHECK.resolve(source, '.local-analysis-not-evidence/missing.md'))
        self.assertIsNotNone(CHECK.resolve(source, 'local-analysis/missing.md'))


class CatalogTests(unittest.TestCase):
    def test_index_uses_real_paths_titles_and_counts(self):
        reports = {Path('releases/v1.md'): '# 发布范围',
                   Path('reference/board/z.md'): '# 结构\n## 非标题',
                   Path('reference/board/a.md'): '# 字段'}
        text = CHECK.render_index(reports)
        self.assertEqual(text, CHECK.render_index(dict(reversed(list(reports.items())))))
        self.assertIn('共 **3 篇**', text)
        self.assertIn('](#reference-board) | 2 |', text)
        self.assertIn('](#releases) | 1 |', text)
        self.assertLess(text.index('- [字段]'), text.index('- [结构]'))
        for path in reports:
            self.assertEqual(text.count(f']({path.as_posix()})'), 1)

    def test_unknown_folder_or_no_title_is_not_silently_skipped(self):
        for name, body in [('other/note.md', '# 标题'), ('note.md', '# 标题'),
                           ('reference/board/note.md', '## 二级标题')]:
            with self.subTest(name=name), self.assertRaises(ValueError):
                CHECK.render_index({Path(name): body})

    def test_report_name_is_url_encoded(self):
        path = Path('research/legacy/位置 #1(样例).md')
        index = CHECK.render_index({path: '# 位置'})
        target = CHECK.LINK.findall(index.splitlines()[-1])[0]
        self.assertEqual(CHECK.resolve(CHECK.INDEX, target), (CHECK.DOCS / path, ''))

    def test_single_item_excludes_neighbors_and_templates(self):
        body = ('### EX-002 条目甲\n- 已知：甲\n\n<a id="ex-003"></a>\n\n'
                '### EX-003 条目乙\n- 已知：乙\n## 模板\n~~~markdown\n### EX-002 示例\n~~~')
        self.assertEqual(CHECK.item_text(body, 'EX-002'), '### EX-002 条目甲\n- 已知：甲')
        self.assertEqual(CHECK.item_text(body, 'EX-003'), '### EX-003 条目乙\n- 已知：乙')
        with self.assertRaises(ValueError):
            CHECK.item_text(body, 'EX-004')
        with self.assertRaises(ValueError):
            CHECK.item_text(body + '\n### EX-003 重复', 'EX-003')


class IndexUpdateTests(unittest.TestCase):
    """只在独占临时目录测试更新，不触碰工作树中的真实索引。"""
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root = Path(tmp.name).resolve()
        self.docs = root / 'docs'
        self.index = self.docs / 'reference-index.md'
        self.docs.mkdir()
        policy = root / 'src/application/TrackCreationPolicy.h'
        policy.parent.mkdir(parents=True)
        policy.write_text('constexpr int widthMil = 12;', encoding='utf-8')
        for name in ['README.md', 'exploration-backlog.md', 'exploration-workflow.md']:
            (self.docs / name).write_text('# 入口', encoding='utf-8')
        (root / 'PROGRESS.md').write_text('# 概览', encoding='utf-8')
        (root / 'HANDOFF.md').write_text('<a id="evidence"></a>', encoding='utf-8')
        (self.docs / 'usage.md').write_text('宽度固定 12 mil', encoding='utf-8')
        self.index.write_text('手工统计已过时', encoding='utf-8')
        patcher = patch.multiple(CHECK, ROOT=root, DOCS=self.docs, INDEX=self.index,
                                 BACKLOG=self.docs / 'exploration-backlog.md')
        patcher.start()
        self.addCleanup(patcher.stop)
        self.addCleanup(CHECK.ERRORS.clear)

    def run_check(self, *args):
        names = [str(p.relative_to(CHECK.ROOT)) for p in CHECK.ROOT.rglob('*.md')]
        with patch.object(CHECK.subprocess, 'check_output', return_value='\0'.join(names)), \
                patch.object(sys, 'argv', ['check_exploration_docs.py', *args]), \
                redirect_stdout(io.StringIO()):
            return CHECK.main()

    def test_default_read_only_and_explicit_rebuild(self):
        before = self.index.read_bytes()
        self.assertEqual(self.run_check(), 1)
        self.assertEqual(self.index.read_bytes(), before)
        self.assertEqual(self.run_check('--write-index'), 0)
        self.assertEqual(self.run_check(), 0)
        generated = self.index.read_bytes()
        self.assertEqual(self.run_check('--write-index'), 0)
        self.assertEqual(self.index.read_bytes(), generated)
        self.index.write_text(self.index.read_text(encoding='utf-8').replace('**0 篇**', '**3 篇**'), encoding='utf-8')
        self.assertEqual(self.run_check(), 1)

    def test_bad_links_and_wrong_width_block_overwrite(self):
        before = self.index.read_bytes()
        for guide in ['宽度固定 15 mil', '宽度固定 12 mil [错误](gone.md)']:
            (self.docs / 'usage.md').write_text(guide, encoding='utf-8')
            self.assertEqual(self.run_check('--write-index'), 1)
            self.assertEqual(self.index.read_bytes(), before)

    def test_oversized_status_is_rejected_without_losing_the_item(self):
        backlog = self.docs / 'exploration-backlog.md'
        text = ('| [EX-002](#ex-002) | 问题 | 验证 |\n\n<a id="ex-002"></a>\n\n'
                '### EX-002 问题\n- 状态：受阻；负责人：甲；分支：docs/abc；会话／证据：说明\n'
                '- 类型：验证。依赖：无。\n- 原文细节：[范围](usage.md#details)\n'
                '- 已知：部分。\n- 要回答：剩余问题。\n- 完成条件：实测。')
        (self.docs / 'usage.md').write_text(
            '<a id="details"></a>\n宽度固定 12 mil [待办](exploration-backlog.md#ex-002)', encoding='utf-8')
        backlog.write_text(text, encoding='utf-8')
        self.assertEqual(self.run_check('--write-index'), 0)
        backlog.write_text(text.replace('说明', '长' * 301), encoding='utf-8')
        self.assertEqual(self.run_check(), 1)
        self.assertIn('状态过长', CHECK.ERRORS[0])
        self.assertIn('长' * 301, backlog.read_text(encoding='utf-8'))

    def test_history_requires_scope_but_not_current_width(self):
        history = self.docs / 'history/editing/old.md'
        history.parent.mkdir(parents=True)
        history.write_text('# 历史记录\n宽度固定 8 mil', encoding='utf-8')
        self.assertEqual(self.run_check('--write-index'), 1)
        history.write_text('# 早期候选\n> 历史记录，仅适用于当时的版本、输入和授权。\n宽度固定 8 mil', encoding='utf-8')
        self.assertEqual(self.run_check('--write-index'), 0)
        self.assertIn('](#history-editing) | 1 |', self.index.read_text(encoding='utf-8'))


if __name__ == '__main__':
    unittest.main()

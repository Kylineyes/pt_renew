"""核验待办与 Markdown 链接。默认只读，可显式更新资料索引。"""
from __future__ import annotations

import argparse
import json
import re
import subprocess
import unicodedata
from collections import Counter
from pathlib import Path
from urllib.parse import quote, unquote

ROOT = Path(__file__).resolve().parents[1]
DOCS = ROOT / 'docs'
INDEX = DOCS / 'reference-index.md'
GUIDES = {'README.md', 'usage.md', 'reference-index.md',
          'exploration-backlog.md', 'exploration-workflow.md'}
# 一个目录对应一个主分组。标题取报告首行，数量从实际条目计算。
GROUPS = {
    '.': '开发环境',
    'reference/board': '板图、封装库与分析',
    'reference/editing': '编辑与写出约束',
    'research/config': '配置与启动研究',
    'research/legacy': '原软件语义研究',
    'verification/product': '产品验收',
    'verification/legacy': '原软件与兼容验收',
    'verification/async': '异步验证方法',
    'verification/control': '桌面观测与控制工具',
    'releases': '版本与发布',
    'history/editing': '历史：编辑与集成',
    'history/legacy': '历史：原软件现场',
    'history/async': '历史：异步实验',
    'history/control': '历史：桌面控制',
}
BACKLOG = DOCS / 'exploration-backlog.md'
LINK = re.compile(r'\]\((<[^>]+>|[^)\n]+)\)')
EXPLICIT = re.compile(r'<a\s+id="([^"]+)"\s*></a>')
ITEM = re.compile(r'^### (EX-\d{3,}) (.+)$', re.MULTILINE)
ERRORS: list[str] = []


def outside_code(text: str) -> str:
    """保留位置与换行，排除围栏内的模板和命令示例。"""
    fence = None
    result = []
    for line in text.splitlines(keepends=True):
        marker = re.match(r'^\s*(`{3,}|~{3,})', line)
        hidden = fence is not None or marker is not None
        if marker:
            token = marker.group(1)
            if fence is None:
                fence = token
            elif token[0] == fence[0] and len(token) >= len(fence):
                fence = None
        result.append(re.sub(r'[^\r\n]', ' ', line) if hidden else line)
    return ''.join(result)


def anchors(text: str, path: Path) -> set[str]:
    explicit = EXPLICIT.findall(text)
    for name, count in Counter(explicit).items():
        if count > 1:
            ERRORS.append(f'{path.relative_to(ROOT)}：显式锚点重复 {name}')
    result = set(explicit)
    counts: Counter[str] = Counter()
    for heading in re.findall(r'^#{1,6}\s+(.+?)\s*#*$', text, re.MULTILINE):
        heading = re.sub(r'!?\[([^\]]+)\]\([^)]+\)', r'\1', heading)
        heading = re.sub(r'<[^>]+>', '', heading).replace('`', '')
        heading = heading.lower().strip()
        # GitHub 标题锚点删除标点，保留汉字、字母、数字、空白、短横线和下划线。
        slug = ''.join(c for c in heading if c in '-_' or c.isspace()
                       or unicodedata.category(c)[0] in 'LNM')
        slug = slug.replace(' ', '-')
        number = counts[slug]
        counts[slug] += 1
        result.add(f'{slug}-{number}' if number else slug)
    return result


def resolve(source: Path, target: str):
    target = target.strip().strip('<>')
    if not target or re.match(r'^(?:[A-Za-z][\w+.-]*:|/)', target):
        # 本机绝对证据路径与外部网址不属于可移植文档链接核验。
        return None
    filename, _, fragment = target.partition('#')
    # 忽略证据不随 clone 或新工作树分发，不能把本机缺失当仓库断链。
    if '.local-analysis' in Path(unquote(filename).replace('\\', '/')).parts:
        return None
    return ((source.parent / unquote(filename)).resolve() if filename else source,
            unquote(fragment))


def fail(condition: bool, message: str):
    if not condition:
        ERRORS.append(message)


def render_index(reports: dict[Path, str]) -> str:
    """按 docs 相对路径生成索引；只接受已定义的资料分组。"""
    groups = {name: [] for name in GROUPS}
    for path, text in sorted(reports.items(), key=lambda pair: pair[0].as_posix()):
        folder = path.parent.as_posix()
        if folder not in groups or (folder == '.' and path.name != 'qt-development.md'):
            raise ValueError(f'{path}：请按用途归入现有资料目录，或在 GROUPS 登记新分组')
        title = text.partition('\n')[0].strip()
        if not title.startswith('# ') or not title[2:].strip():
            raise ValueError(f'{path}：索引需要首行一级标题')
        title = title[2:].strip().replace('[', r'\[').replace(']', r'\]')
        groups[folder].append(f'- [{title}]({quote(path.as_posix())})')

    lines = [
        '# 完整资料索引', '',
        '<!-- 由 python tools/check_exploration_docs.py --write-index 生成，不手改。 -->', '',
        '[文档导航](README.md) · [当前能力](../PROGRESS.md) · [探索待办](exploration-backlog.md) · [维护规则](exploration-workflow.md)', '',
        f'共 **{len(reports)} 篇**。不计导航、操作指南、主题页、待办和维护规则。按目录归组，组内按路径排序。', '',
        '历史计划、失败和验收只适用于当时的目标与条件，不是当前授权。'
        '本机证据不随仓库分发，入口见[交接](../HANDOFF.md#evidence)。', '',
        '| 分组 | 篇数 |', '| --- | ---: |',
    ]
    sections = []
    for folder, entries in groups.items():
        if not entries:
            continue
        anchor = 'environment' if folder == '.' else folder.replace('/', '-')
        label = GROUPS[folder]
        lines.append(f'| [{label}](#{anchor}) | {len(entries)} |')
        sections.extend(['', f'<a id="{anchor}"></a>', '', f'## {label}', '', *entries])
    return '\n'.join(lines + sections) + '\n'


def item_text(text: str, item_id: str) -> str:
    """只输出指定待办，不带相邻事项、模板或整份索引。"""
    visible = outside_code(text)
    matches = [h for h in ITEM.finditer(visible) if h[1] == item_id]
    if len(matches) != 1:
        raise ValueError(f'{item_id} 不存在或编号重复')
    start = matches[0].start()
    end = re.search(r'^(?:<a id="ex-\d+"|## |### EX-)', visible[matches[0].end():], re.MULTILINE)
    stop = matches[0].end() + end.start() if end else len(text)
    return text[start:stop].strip()


def check_guide_contracts(texts: dict[Path, str]) -> None:
    """只检查能从仓库核对的几项约束，不用关键词推断验收成功。"""
    for path, text in texts.items():
        if path.is_relative_to(DOCS / 'history'):
            fail('> 历史记录，仅适用于当时的版本、输入和授权。' in text[:300],
                 f'{path.relative_to(ROOT)}：缺历史范围提示')
    # 只核对 dev 指南的固定线宽；版本记录和显式研究接口有不同参数。
    policy = (ROOT / 'src/application/TrackCreationPolicy.h').read_text(encoding='utf-8')
    width = re.search(r'constexpr\s+int\s+widthMil\s*=\s*(\d+)\s*;', policy)
    guide = texts.get(DOCS / 'usage.md', '')
    documented = re.findall(r'宽度固定\s*(\d+)\s*mil', guide)
    fail(width is not None and documented == [width[1]],
         'docs/usage.md：请核对新增线宽与 TrackCreationPolicy::widthMil')


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    actions = parser.add_mutually_exclusive_group()
    actions.add_argument('--write-index', action='store_true', help='校验通过后更新完整资料索引')
    actions.add_argument('--item', metavar='EX-030', help='只读显示一项待办及其原文链接，不执行全仓校验')
    args = parser.parse_args()
    if args.item is not None:
        try:
            print(item_text(BACKLOG.read_text(encoding='utf-8-sig'), args.item.upper()))
        except ValueError as exc:
            parser.error(str(exc))
        return 0

    ERRORS.clear()
    listed = subprocess.check_output(['git', 'ls-files', '-z', '--cached', '--others',
                                      '--exclude-standard', '--', '*.md'],
                                     cwd=ROOT, encoding='utf-8').split('\0')
    paths = sorted({ROOT / name for name in listed if name and (ROOT / name).is_file()})
    raw = {p: p.read_text(encoding='utf-8-sig') for p in paths}
    reports = {p.relative_to(DOCS): body for p, body in raw.items()
               if p.is_relative_to(DOCS) and not p.is_relative_to(DOCS / 'topics')
               and p.relative_to(DOCS).as_posix() not in GUIDES}
    try:
        expected = render_index(reports)
    except ValueError as exc:
        parser.error(str(exc))
    # 逐字比对总数、分组、顺序、标题和路径，不把手填统计当真实结果。
    changed = raw.get(INDEX) != expected
    if args.write_index:
        if INDEX.is_symlink() or INDEX.resolve() != INDEX:
            parser.error('索引或父目录是链接，不写入')
        raw[INDEX] = expected
    else:
        fail(not changed, '完整资料索引过期，请运行 python tools/check_exploration_docs.py --write-index')
    texts = {p: outside_code(body) for p, body in raw.items()}
    check_guide_contracts(texts)
    targets = {p: anchors(text, p) for p, text in texts.items()}
    links_checked = 0
    for path, text in texts.items():
        for match in LINK.finditer(text):
            target = match.group(1)
            resolved = resolve(path, target)
            if resolved is None:
                continue
            dest, fragment = resolved
            links_checked += 1
            exists = dest in texts or dest.exists()
            fail(exists, f'{path.relative_to(ROOT)}：文件链接不存在 {target}')
            if exists and fragment and dest.suffix.lower() == '.md':
                if dest not in targets:
                    targets[dest] = anchors(outside_code(dest.read_text(encoding='utf-8-sig')), dest)
                fail(fragment in targets[dest],
                     f'{path.relative_to(ROOT)}：章节锚点不存在 {target}')

    text = texts.get(BACKLOG, '')
    fail(BACKLOG in texts, '缺少工程逻辑探索待办')
    headings = list(ITEM.finditer(text))
    ids = [m.group(1) for m in headings]
    fail(len(ids) == len(set(ids)), '待办编号重复')
    bodies = {}
    for index, heading in enumerate(headings):
        end = headings[index + 1].start() if index + 1 < len(headings) else len(text)
        bodies[heading.group(1)] = text[heading.end():end]
    dependencies = {}
    source_details = 0
    for item_id, body in bodies.items():
        anchor = item_id.lower()
        fail(f'<a id="{anchor}"></a>' in text, f'{item_id} 缺固定事项锚点')
        # 末项正文也可能包含后续通用小节；必填字段只核验本项开头。
        body = re.split(r'^## ', body, maxsplit=1, flags=re.MULTILINE)[0]
        for field in ('状态', '类型', '原文细节', '已知', '要回答', '完成条件'):
            fail(len(re.findall(rf'^- {field}：', body, re.MULTILINE)) == 1,
                 f'{item_id} 的 {field} 字段缺失或重复')
        state = re.search(r'^- 状态：(.*)$', body, re.MULTILINE)
        if state:
            fail(len(state.group(1)) <= 300, f'{item_id} 状态过长，请把过程记录移入专题或证据目录')
            fail(state.group(1).split('；')[0] in ('待领取', '研究中', '受阻'),
                 f'{item_id} 状态非法，完成事项应删除')
            for field in ('负责人', '分支', '会话／证据'):
                fail(field + '：' in state.group(1), f'{item_id} 缺领取字段 {field}')
            if state.group(1).startswith(('研究中', '受阻')):
                fail('负责人：无' not in state.group(1) and '分支：无' not in state.group(1),
                     f'{item_id} 已领取但没有负责人或分支')
        dep_line = re.search(r'^- 类型：(.*)$', body, re.MULTILINE)
        deps = re.findall(r'\]\(#(ex-\d+)\)', dep_line.group(1)) if dep_line else []
        dependencies[item_id] = [dep.upper() for dep in deps]
        for dep in dependencies[item_id]:
            fail(dep in bodies and dep != item_id, f'{item_id} 依赖无效 {dep}')
        source_line = re.search(r'^- 原文细节：(.*)$', body, re.MULTILINE)
        sources = LINK.findall(source_line.group(1)) if source_line else []
        fail(bool(sources), f'{item_id} 没有原文细节链接')
        for target in sources:
            resolved = resolve(BACKLOG, target)
            if resolved is None:
                ERRORS.append(f'{item_id} 原文细节须使用仓库相对链接 {target}')
                continue
            dest, fragment = resolved
            fail(bool(fragment) and dest != BACKLOG, f'{item_id} 原文未指向具体段落 {target}')
            if dest not in texts or not fragment:
                ERRORS.append(f'{item_id} 原文不属于仓库 Markdown {target}')
                continue
            source_details += 1
            source_text = texts[dest]
            match = re.search(r'<a\s+id="' + re.escape(fragment) + r'"\s*></a>', source_text)
            if not match:
                # 后续允许沿用原报告标题锚点；回链仍须在该标题段落附近。
                for heading in re.finditer(r'^#{1,6}\s+.+$', source_text, re.MULTILINE):
                    if fragment in anchors(heading.group(), dest):
                        match = heading
                        break
            fail(match is not None, f'{item_id} 找不到原文锚点 {target}')
            if match:
                start = source_text.rfind('\n', 0, match.start()) + 1
                nearby = '\n'.join(source_text[start:].splitlines()[:7])
                back = [resolve(dest, link) for link in LINK.findall(nearby)]
                fail((BACKLOG, anchor) in back, f'{item_id} 原文锚点附近缺回链 {target}')
        index_rows = re.findall(rf'^\| \[{item_id}\]\(#{anchor}\) \|', text, re.MULTILINE)
        fail(len(index_rows) == 1, f'{item_id} 领取索引行缺失或重复')

    indexed_ids = re.findall(r'^\| \[(EX-\d+)\]\(#ex-\d+\) \|', text, re.MULTILINE)
    fail(set(indexed_ids) == set(ids), '领取索引存在已删除或遗漏事项')
    visiting, visited = set(), set()

    def visit(item_id):
        if item_id in visiting:
            ERRORS.append(f'事项依赖成环：{item_id}')
            return
        if item_id in visited:
            return
        visiting.add(item_id)
        for dep in dependencies.get(item_id, []):
            visit(dep)
        visiting.remove(item_id)
        visited.add(item_id)

    for item_id in ids:
        visit(item_id)
    if args.write_index and changed and not ERRORS:
        INDEX.write_text(expected, encoding='utf-8')
    print(json.dumps({'markdown_files_checked': len(texts), 'local_links_checked': links_checked,
                      'open_items': len(ids), 'source_details_checked': source_details,
                      'indexed_reports_checked': len(reports), 'errors': ERRORS}, ensure_ascii=False, indent=2))
    return 1 if ERRORS else 0


if __name__ == '__main__':
    raise SystemExit(main())

"""离线核对 H2 校准用 Orca 整窗树的行覆盖，不查询窗口，也不授予操作权限。"""
from __future__ import annotations

import re


def check_tree_coverage(snapshot: dict) -> int:
    """只接受本机已核验的整窗文本格式。另须从请求侧排除筛选、限量及子树查询。

    >>> header = 'App=loop (pid 7)\\nWindow: "A", App: loop.\\n\\n'
    >>> tree = dict(app={'name': 'loop', 'pid': 7}, window={'title': 'A'},
    ...             elementCount=2, disabledElementIndexes=[1],
    ...             truncation={'truncated': False, 'maxDepthReached': False},
    ...             treeText=header + '0 窗口 A\\n\\t1 按钮 (disabled) 移动')
    >>> check_tree_coverage(tree)
    2
    >>> check_tree_coverage(dict(tree, treeText=header + 'Showing the first 1 of 2 elements.\\n0 窗口 A'))
    Traceback (most recent call last):
    ...
    ValueError: 节点行号、缩进或格式不符：0
    >>> check_tree_coverage(dict(tree, treeText=header + '0 窗口 A'))
    Traceback (most recent call last):
    ...
    ValueError: 返回行数与节点总数不符
    >>> check_tree_coverage(dict(tree, treeText=tree['treeText'].replace('1 按钮', '0 按钮')))
    Traceback (most recent call last):
    ...
    ValueError: 节点行号、缩进或格式不符：1
    >>> check_tree_coverage(dict(tree, truncation={'truncated': False, 'maxDepthReached': True}))
    Traceback (most recent call last):
    ...
    ValueError: 树截断、达到深度上限或缺少标志
    >>> check_tree_coverage(dict(tree, disabledElementIndexes=[]))
    Traceback (most recent call last):
    ...
    ValueError: 禁用索引与文本不一致
    """
    if not isinstance(snapshot, dict):
        raise ValueError('缺少窗口快照')
    truncation = snapshot.get('truncation')
    if (not isinstance(truncation, dict) or truncation.get('truncated') is not False
            or truncation.get('maxDepthReached') is not False):
        raise ValueError('树截断、达到深度上限或缺少标志')
    count, text = snapshot.get('elementCount'), snapshot.get('treeText')
    if type(count) is not int or count < 1 or not isinstance(text, str):
        raise ValueError('节点总数或树文本无效')
    app, window = snapshot.get('app'), snapshot.get('window')
    if not isinstance(app, dict) or not isinstance(window, dict):
        raise ValueError('缺少应用或窗口信息')
    name, pid, title = app.get('name'), app.get('pid'), window.get('title')
    if not isinstance(name, str) or not name or type(pid) is not int or pid <= 0 or not isinstance(title, str):
        raise ValueError('应用名、进程号或标题无效')
    lines = text.splitlines()
    if lines[:3] != [f'App={name} (pid {pid})', f'Window: "{title}", App: {name}.', '']:
        raise ValueError('树标题与快照不一致')
    rows = lines[3:]
    if len(rows) != count:
        raise ValueError('返回行数与节点总数不符')

    # --query 和 --max-elements 仍可能报告原总数及 truncated=false。
    disabled = []
    depth = 0
    for index, row in enumerate(rows):
        match = re.fullmatch(r'(\t*)([0-9]+) (\S+)(?: (.*))?', row)
        if (not match or match[2] != str(index) or len(match[1]) > depth + 1
                or (index == 0) != (len(match[1]) == 0)):
            raise ValueError(f'节点行号、缩进或格式不符：{index}')
        depth = len(match[1])
        if (match[4] or '').split(' ', 1)[0] == '(disabled)':
            disabled.append(index)
    indexes = snapshot.get('disabledElementIndexes')
    if not isinstance(indexes, list) or any(type(i) is not int for i in indexes) or indexes != disabled:
        raise ValueError('禁用索引与文本不一致')
    return count

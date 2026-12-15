"""页签采样协议的只读校验。离屏原件与 Windows 三方焦点模型分开，不产生新动作。"""
from audit_cli_uia_fields import ROOT, nodes
from audit_h2_batch import typed
from cli_tab_sampler import MODES, STAGES
from ex030_provider.h2_candidate import parse, require, sha


def offline(log, lines):
    require(type(log['wait']) is int and log['wait'] == 0 and log['forced'] is False and log['eof'] is True
            and log['extra'] == 0 and len(log['sent']) == len(STAGES) and len(lines) == 2 * len(STAGES),
            '等待、EOF 或帧数不符')
    require(len(log['args']) == 1 and log['args'][0] in MODES, '未知离屏模式')
    original = None
    result = []
    for i, phase in enumerate(STAGES):
        raw = lines[2*i]
        row, end = parse(raw), parse(lines[2*i+1])
        digest = sha(raw)
        require(row['phase'] == phase and row['mode'] == log['args'][0] and row['platform'] == 'offscreen'
                and row['birth'] == str(log['birth']) and row['tree']['pid'] == log['pid'], '样本身份或阶段不符')
        key = (row['thread'], row['main'], row['tree']['root'])
        require(all(int(v) > 0 for v in key) and original in (None, key), '主窗或线程改变')
        original = key
        require(type(row['seq']) is type(end['seq']) is int and row['seq'] == end['seq'] == i+1
                and end['ack'] == digest and log['sent'][i] == f'offline:{i+1}:{digest}\n', '确认未绑定原始样本')
        require(type(end['ms']) is int and 0 <= end['ms'] < 1500 and row['focus'] == end['focus']
                and typed(row['tree']) == typed(end['after']), '样本变化或交接超时')
        require(row['popup'] is (phase in ('loading', 'pre-b', 'post-b'))
                and (int(row['other']) > 0 if row['popup'] else row['other'] == '0')
                and row['other'] != row['main'], '弹窗身份不符')
        result.append(row)
    return result


def match_focus(qt, uia):
    """仅匹配当前阶段的身份和焦点，窗口几何、业务状态、现场资格仍须分别核验。"""
    require(qt['platform'] == 'windows' and qt['phase'] in STAGES and qt['phase'] == uia['stage']
            and uia['mode'] == 'batch' and qt['seq'] == STAGES.index(qt['phase'])+1, '非同阶段 Windows 样本')
    require(all(type(uia[k]) is int and uia[k] > 0 for k in ('thread', 'pid', 'birth', 'hwnd', 'nativeStart', 'nativeEnd'))
            and qt['thread'] == uia['thread'] and qt['tree']['pid'] == uia['pid'] and qt['birth'] == str(uia['birth'])
            and qt['main'] == str(uia['hwnd']) and uia['hwnd'] == uia['nativeStart'] == uia['nativeEnd'],
            '进程、线程或原生焦点不一致')
    tree = nodes(uia)
    require(tree and tree[0][0]['30020'] == uia['hwnd'] and tree[0][0]['30011'] == ROOT
            and tree[0][0]['30003'] == 50032, '不是原主窗')
    popups = [r['30020'] for r, _ in tree if r['30003'] == 50009]
    require(qt['popup'] is (qt['phase'] in ('loading', 'pre-b', 'post-b'))
            and (len(popups) == 1 and type(popups[0]) is int and popups[0] > 0 and popups[0] != uia['hwnd']
                 and qt['other'] == str(popups[0]) if qt['popup'] else not popups and qt['other'] == '0'),
            '主窗弹窗不符')
    roles = {'boardCanvas': 50026, 'QMenuBar': 50010}
    focus = qt['focus']
    matches = [r for r, parent in tree if parent is tree[0][0] and r['30011'] == ROOT + '.' + focus]
    require(focus in roles and len(matches) == 1 and matches[0]['30003'] == roles[focus]
            and matches[0]['30010'] is True and matches[0]['30022'] is False and matches[0]['30008'] is True
            and matches[0]['30000'] == uia['start'] == uia['end'], 'Qt 与 UIA 实际焦点不同或未知')

"""仅在 Windows 上离线核对已生成候选。没有目标绑定、真实窗口查询或动作入口。"""
import json
import os
from pathlib import Path
import subprocess
import tempfile

from build import BASE, HERE, checked, generate, sha256


SAMPLES = BASE.parent / 'ex030-cache'
MANIFEST = 'e62fcfea6bd4665f99205cbf66be69f04472d18cb07a335e6052a6b78a7ce79d'
PHASES = ('folded', 'expanded', 'loaded', 'main', 'menu', 'x', 'values')
TYPES = {
    50000: 'Button', 50003: 'ComboBox', 50004: 'Edit', 50007: 'ListItem', 50008: 'List',
    50009: 'Menu', 50010: 'MenuBar', 50011: 'MenuItem', 50014: 'ScrollBar', 50017: 'StatusBar',
    50018: 'Tab', 50019: 'TabItem', 50020: 'Text', 50025: 'Custom', 50026: 'Group', 50027: 'Thumb',
    50029: 'DataItem', 50032: 'Window', 50033: 'Pane', 50034: 'Header', 50036: 'Table', 50037: 'TitleBar',
}


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def load_samples():
    manifest = json.loads(checked(SAMPLES / 'manifest.json', MANIFEST))
    samples = {}
    for name in [*(f'{p}-batch' for p in PHASES), 'expanded-tree', 'main-tree']:
        path = Path('probe') / (name + '.raw')
        size, digest = manifest[str(path)]
        data = checked(SAMPLES / path, digest)
        require(len(data) == size, '样本大小不符')
        samples[name] = json.loads(data)
    return samples


def run(directory, script, *args, data=b''):
    env = dict(os.environ, TEMP=str(directory), TMP=str(directory))
    for key in ('EX030_TARGET_PID', 'EX030_TARGET_BIRTH'):
        env.pop(key, None)
    shell = Path(os.environ['SystemRoot']) / 'System32/WindowsPowerShell/v1.0/powershell.exe'
    p = subprocess.run([shell, '-NoLogo', '-NoProfile', '-NonInteractive', '-File', script, *args],
                       cwd=directory, env=env, input=data, capture_output=True, timeout=25,
                       creationflags=subprocess.CREATE_NO_WINDOW)
    require(p.returncode == 0 and not p.stderr, f'退出 {p.returncode}：{p.stderr.decode(errors="replace")}')
    messages = [json.loads(line) for line in p.stdout.splitlines()]
    require(messages and messages[0] == {'ready': True}, '缺少原始就绪消息')
    return messages[1:]


def check_protocol(directory, candidate):
    # 即使给出格式正确的读请求，缺少外部身份绑定也必须在查找进程之前拒绝。
    base = dict(tool='get_app_state', noScreenshot=True, app='pid:1', windowId=1)
    changes = ({}, {'root': 0}, {'windowIndex': 0}, {'restoreWindow': True}, {'noScreenshot': False},
               {'app': 'batch'}, {'windowId': True}, {'windowId': 0}, {'query': '移动'})
    requests = [dict(tool='handshake', requestId=1)] + [
        dict(base, **change, requestId=i) for i, change in enumerate(changes, 2)]
    payload = b''.join(json.dumps(r).encode() + b'\n' for r in requests)
    results = run(directory, candidate, '-Serve', data=payload)
    require(len(results) == len(requests), '请求与回执行数不符')
    caps = results[0]['capabilities']['supports']
    require(results[0]['ok'] is True and not any(caps['actions'].values())
            and not caps['observation']['screenshot'], '只读握手错误')
    for req, reply in zip(requests, results):
        require(reply['requestId'] == req['requestId'], '请求编号改变')
    require(results[1].get('error') == '缺少本次原创建者绑定', '身份守卫未拒绝')
    require(all(r['ok'] is False and r['error'] and 'snapshot' not in r for r in results[1:]), '错误返回快照')
    print(f'握手与退出正常；{len(changes)} 个无绑定或越界请求均拒绝')


def check_tree(message, phase, samples):
    tree = message['tree']
    rows = samples[phase + '-batch']['rows']
    require(message['phase'] == phase and len(tree['elements']) == len(tree['lines']) == len(rows), '阶段或行数错误')
    require(tree['truncation'] == dict(truncated=False, maxDepthReached=False, maxNodes=1200, maxDepth=64),
            '裁剪标志不符')
    x = y = 0
    if phase + '-tree' in samples:
        snap = samples[phase + '-tree']['result']['snapshot']
        require(tree['lines'] == snap['treeText'].splitlines()[3:], '与独立 Orca 文本不一致')
        x, y = snap['window']['x'], snap['window']['y']
    for i, (r, element, line) in enumerate(zip(rows, tree['elements'], tree['lines'])):
        require(line.startswith('\t' * r['depth'] + str(i) + ' '), '行层次或位置不符')
        rect = r['30001']
        frame = None if rect is None else dict(x=rect[0]-x, y=rect[1]-y,
                                               width=rect[2]-rect[0], height=rect[3]-rect[1])
        fields = dict(index=i, runtimeId=list(map(int, r['30000'].split(':'))),
                      automationId=r['30011'] or '', name=r['30005'] or '', className=r['30012'] or '',
                      controlType='ControlType.' + TYPES[r['30003']], localizedControlType=r['30004'],
                      nativeWindowHandle=r['30020'] or 0, frame=frame, value=r['30045'] or '',
                      isSelected=r['30079'] is True, isDisabled=not r['30010'])
        require(all(element[k] == v and type(element[k]) is type(v) for k, v in fields.items()),
                f'{phase} 第 {i} 个节点字段不符')
        actions = [name for key, name in [('30031', 'Invoke'), ('30043', 'SetValue'), ('30034', 'Scroll'),
                                          ('30036', 'Select'), ('30041', 'Toggle'), ('30035', 'ScrollToVisible')]
                   if r[key] is True]
        if r['30070'] is not None:
            actions.append(('Expand', 'Collapse')[r['30070']])
        require(sorted(element['actions']) == sorted(actions), f'{phase} 第 {i} 个模式集合不符')
    print(f'{phase}：{len(rows)} 个内存节点核对通过')


def main():
    candidate = BASE / 'provider/runtime.ps1'
    digest = sha256(generate()).hexdigest()
    checked(candidate, digest)
    samples = load_samples()
    with tempfile.TemporaryDirectory(dir=candidate.parent) as tmp:
        directory = Path(tmp)
        check_protocol(directory, candidate)
        # Windows PowerShell 5.1 对无 BOM 脚本使用系统代码页。
        script = directory / 'replay.ps1'
        script.write_bytes((HERE / 'replay.ps1').read_text(encoding='utf-8').encode('utf-8-sig'))
        records = run(directory, script)
        require(len(records) == len(PHASES), '回放不完整')
        for phase, record in zip(PHASES, records):
            check_tree(record, phase, samples)
    checked(candidate, digest)
    print('仅离线回放通过；未查询窗口，未验证实时缓存或端到端时限。')


if __name__ == '__main__':
    main()

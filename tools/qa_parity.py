"""只读核对早期双配置与 GUI 回执，不运行旧脚本、产品或代理。"""
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from history_audit import LOCAL, fingerprint, sha
from pve_offline import check_root, plain, require, walk
from qa_evidence import MODEL, returns

BASE = LOCAL / 'priority-one/parity'
INDEX = 'add1918d1f0898b44045bc833073d8e7f6e5a35bd583bae04074ce072392b3a4'
SESSIONS = {
    'gui': ('01a2b236-0019-7358-936b-ea4f3dfb1ffe', 'b05921a1bf9b6c464071f16463f112a107db2a10214ef660bf82a12310e1e62e'),
    'model': ('01a2b235-ffde-775f-a324-3a1f250646af', 'faeb80dc60f86fc8dd4fe6a48d148a9f280da0ededf74aeaed575b6cdd6da8c0'),
}


def catalog(base):
    check_root(base)
    files, slots, attempts = {}, set(), set()
    for path in base.iterdir():
        if match := re.fullmatch(r'(\d+[a-z]+)-cleanup\.json', path.name):
            slots.add(match[1])
            files[path.name] = sha(path)
        elif match := re.fullmatch(r'(\d+[a-z]+)-(?:model|gui)', path.name):
            attempts.add(match[1])
            for item in walk(path):
                files[item.relative_to(base).as_posix()] = sha(item)
    require(fingerprint(files) == INDEX, '历史结算、失败记录或输出集合变化')
    return slots, attempts - slots, files


def ctest(raw):
    rows = re.findall(rb'(?m)^\s*(\d+)/(\d+) Test\s+#(\d+): (\S+)\s+\.+\s+Passed\b', raw)
    require(re.findall(rb'(?m)^100% tests passed out of (\d+)\r?$', raw) == [b'30']
            and [int(r[0]) for r in rows] == list(range(1, 31)) and all(r[1] == b'30' for r in rows)
            and {int(r[2]) for r in rows} == set(range(1, 31)), '双配置 CTest 明细缺失或重复')
    names = {r[3] for r in rows}
    require(len(names) == 30 and b'pt-studio-workflow-tests' in names, '测试名称集合异常')
    return names


def gui(folder, files):
    row = json.loads((folder / 'receipt.json').read_bytes())
    require(row['code'] == 0 and row['before'] == row['after']
            and set(row['after']) == {'pt-renew.exe', 'rcverify.dll'}, 'GUI 回执失败或映像发生变化')
    outputs = row['outputs']
    require({'events.txt', 'project.pcb', 'stderr.txt'} <= outputs.keys(), '缺少关键输出')
    shots = {}
    for name, value in outputs.items():
        require(name not in ('', '.', '..') and not set('/\\:') & set(name)
                and files.get(folder.name + '/' + name) == value, f'输出不属于当前批次：{name}')
        if name.endswith('.png'):
            shots[folder / name] = value
    events = (folder / 'events.txt').read_bytes().splitlines()
    require(len(shots) >= 2 and events and events[-1] == b'PASS'
            and re.fullmatch(rb'0\.\d+\.\d+-alpha', events[0]), 'GUI 事件不完整')
    return shots, len(outputs)


def check_window(base, slot, role, audit, messages, shots):
    tools = [m['toolName'] for m in messages if m['role'] == 'toolResult']
    require(tools == audit['tools'] and tools.count('bash') == 1 and set(tools) <= {'read', 'bash'},
            '原始工具与回执不一致')
    cmd = f'python -I -B "{base.as_posix()}/gate.py" run {slot} {role}'
    returns(messages, {cmd: [f'OK {slot} {role}']}, shots)
    require(any('验收通过' in part['text'] for part in messages[-1]['content'] if part['type'] == 'text'),
            '缺少原验收结论')
    return len(tools)


def session(base, role, windows):
    identity, pin = SESSIONS[role]
    folder = base / role
    check_root(folder)
    path, = folder.glob('*.jsonl')
    require(sha(path) == pin, '会话原始字节不符')
    # first 和 last 是含压缩事件的原始行索引，窗口左闭右开。逐窗读取，不常驻整份图像载荷。
    offset = failures = tools = 0
    models, levels = set(), set()
    with path.open('rb') as stream:
        def read():
            nonlocal offset, failures
            line = stream.readline()
            if not line:
                return None
            row = json.loads(line)
            if offset == 0:
                require(row['type'] == 'session' and row['id'] == identity, '会话编号不符')
            offset += 1
            if row['type'] == 'thinking_level_change':
                levels.add(row['thinkingLevel'])
            elif row['type'] == 'model_change':
                models.add((row['provider'], row['modelId']))
            msg = row.get('message', {})
            if msg.get('role') == 'assistant':
                models.add((msg['provider'], msg['model']))
            failures += int(bool(msg.get('isError') or msg.get('stopReason') == 'error'))
            return row

        for slot, audit, shots in sorted(windows, key=lambda item: item[1]['first']):
            start, end = audit['first'], audit['last']
            require(audit['session'] == identity and offset <= start < end, '会话不匹配或验收窗口重叠')
            messages = []
            while offset < end:
                row = read()
                require(row is not None, '验收窗口被截断')
                if offset > start and row['type'] == 'message':
                    messages.append(row['message'])
            tools += check_window(base, slot, role, audit, messages, shots)
        while read() is not None:
            pass
    require(models == {MODEL} and levels == {'high'}, '原始验收模型或推理强度不符')
    print(role, '结算窗口', len(windows), '工具配对', tools, '全会话历史错误记录', failures)


def audit():
    slots, other, files = catalog(BASE)
    windows = {key: [] for key in SESSIONS}
    images = outputs = 0
    for slot in slots:
        folder = BASE / (slot + '-model')
        require(ctest((folder / 'release.txt').read_bytes()) == ctest((folder / 'parity-alpha.txt').read_bytes()),
                f'双配置测试名称不同：{slot}')
        shots, count = gui(BASE / (slot + '-gui'), files)
        images += len(shots)
        outputs += count
        for role in windows:
            record = json.loads((BASE / f'{slot}-{role}/audit.json').read_bytes())
            windows[role].append((slot, record, shots if role == 'gui' else {}))
    for role, items in windows.items():
        session(BASE, role, items)
    unresolved = Counter()
    for slot in other:
        name = slot + '-gui/receipt.json'
        unresolved[json.loads((BASE / name).read_bytes())['code'] if name in files else '无回执'] += 1
    print('历史结算', len(slots), '批，双配置 CTest 日志', len(slots) * 2, 'GUI 输出', outputs,
          '原图字节匹配', images, '索引文件', len(files))
    print('未按原结算标志计入', len(other), '批，GUI 退出码', dict(unresolved), '不重判、不重跑')


if __name__ == '__main__':
    audit()

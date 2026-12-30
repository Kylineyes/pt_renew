"""只读复核双场景验收的历史基线、Pi 实跑返回和截图载荷；不重新运行程序。"""
import base64
import hashlib
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import qa_gui as gui
from pve_offline import ROOT, check_root, plain, require

SESSION = '01a2c53e-be33-7218-90c9-9998df8f8e78'
MODEL = ('cyxbmw', 'gpt-6.2-sol')
RECEIPT = '70550aaea55576adab74d85968bb32b279ebe1b1b8eddfef22b2f31e1e9bca36'
HISTORY = {
    'move': ('silk164/gui-b', '262093bd7e1c25c6ea5b7decf1c50c65d051d7b12b9e9514ff8a84e897aea46b'),
    'keys': ('silk165/gui-a', '25c056485bad9d7d794c6485a2e363312480954a0028dbabc41a3afbd6faaa6d'),
}


def session_rows():
    folder = ROOT / '.local-analysis/pve-migration/pi'
    check_root(folder)
    path, = folder.glob(f'*_{SESSION}.jsonl')
    plain(path)
    # 同一 Pi 会话还会继续写入，只固定本次结论结束前的原始字节。
    with path.open('rb') as stream:
        raw = stream.read(4091971)
    require(hashlib.sha256(raw).hexdigest() == '374abbfa09bd253bc14ba620c5431bd6b76cb3436b78e2c2c3f9c8a446d4af66',
            '验收会话前缀与原始记录不符')
    rows = list(map(json.loads, raw.splitlines()))
    require(rows[0]['id'] == SESSION and Path(rows[0]['cwd']) == ROOT, '会话或执行目录不符')
    require({(r['provider'], r['modelId']) for r in rows if r['type'] == 'model_change'} == {MODEL}
            and {r['thinkingLevel'] for r in rows if r['type'] == 'thinking_level_change'} == {'high'},
            '实际模型或推理强度不符')
    start, = [i for i, row in enumerate(rows) if row.get('id') == '7b47206d']
    require(rows[-1]['id'] == '4daacace', '末条验收消息不符')
    return [r['message'] for r in rows[start:] if r['type'] == 'message']


def returns(messages, commands, shots):
    require(messages[0]['role'] == 'user' and messages[-1]['role'] == 'assistant'
            and messages[-1]['stopReason'] == 'stop', '验收窗口不完整')
    pending, seen, images = {}, set(), {}
    completed = []
    for msg in messages[1:]:
        if msg['role'] == 'assistant':
            require((msg['provider'], msg['model']) == MODEL, '验收窗口内模型变化')
            for part in msg['content']:
                if part['type'] == 'toolCall':
                    require(part['id'] not in seen, '工具调用编号重复')
                    seen.add(part['id'])
                    pending[part['id']] = part
            continue
        require(msg['role'] == 'toolResult' and not msg['isError'], '存在未预期的消息或失败返回')
        call = pending.pop(msg['toolCallId'], None)
        require(call and msg['toolName'] == call['name'], '工具调用和返回未配对')
        args = call['arguments']
        if call['name'] == 'bash':
            command = args['command']
            if command in commands:
                text = ''.join(p['text'] for p in msg['content'] if p['type'] == 'text')
                require(all(token in text for token in commands[command]), '正式命令未返回预期结果')
                completed.append(command)
        elif call['name'] == 'read':
            for part in msg['content']:
                if part['type'] != 'image':
                    continue
                path = ROOT / args['path']
                require(path in shots and part['mimeType'] == 'image/png', '不是本批次截图')
                data = base64.b64decode(part['data'], validate=True)
                require(hashlib.sha256(data).hexdigest() == shots[path], f'读取的截图与回执不符：{path.name}')
                images[path] = shots[path]
    require(not pending and completed == list(commands), '命令缺失、重复、顺序错误或缺少返回')
    require(images == shots, '未实际读取全部截图')


def audit():
    gui.audit('a', RECEIPT)
    root = gui.batch('a')
    data = json.loads((root / 'receipt.json').read_bytes())
    shots = {}
    for scene, (prior, pin) in HISTORY.items():
        old = ROOT / '.local-analysis' / prior
        require(gui.sha(old / 'receipt.json') == pin, '历史回执发生变化')
        baseline = json.loads((old / 'receipt.json').read_bytes())['outputs']
        for name, value in data['outputs'][scene].items():
            if name.endswith('.png'):
                shots[root / scene / name] = value
            elif name.endswith('.pcb'):
                require(value == baseline[name] == gui.sha(old / name), f'历史板图不符：{scene}/{name}')
    commands = {
        'TEMP="$PWD/.local-analysis/storage" TMP="$PWD/.local-analysis/storage" '
        'python -X utf8 -I -B -m unittest discover -s tests -p "test_qa_gui.py" -v': ['Ran 6 tests', 'OK'],
        'python -X utf8 -I -B tools/qa_gui.py run a --driver ' + data['before']['driver']:
            [RECEIPT, 'move 截图 13 板图 7 检查通过', 'keys 截图 14 板图 7 检查通过'],
        'python -X utf8 -I -B tools/qa_gui.py audit a --receipt ' + RECEIPT: ['合成板及截图摘要一致： a'],
    }
    returns(session_rows(), commands, shots)
    print('两版 14 个历史板图一致，指定模型 high 三条正式命令及实际截图载荷通过：', len(shots))


if __name__ == '__main__':
    audit()

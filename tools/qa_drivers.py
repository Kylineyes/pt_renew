"""按生成规则复核本机旧驱动共享关系，对照指定的 Qt 回归批次，不执行旧脚本。"""
from collections import defaultdict
import json
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build_archive import SLOTS
from history_audit import LOCAL, ROOT, fingerprint, sha
from pve_offline import check_root, require

DRIVERS = 'e7f58b8794c9c98df43fdd20e33310b9c63cc8d00b02b5d9186ff892bed55c62'
RECEIPTS = '6505a53faab125ea9339e2f6ce5fe4df988169e212fcdfe3817091d565268060'
REFERENCE = '5ae378930f3c94df309a8b0694ee0439cfb498180b08200bcafb65abbe351b2d'
NATIVE = {
    'router154/gui-a': ('protectedLoopThroughConfirmation', ('input.pcb', 'project.pcb', 'test.net')),
    'repeat155/gui-c': ('repeatMixedArtworkFromMenu', ('input.pcb', 'project.pcb')),
    'repeat156/gui-a': ('repeatLandSequence', ('project.pcb',)),
    'jump159/gui-a': ('jumpStringMenuAndExactKey', ('strings.pcb',)),
    'jump160/gui-b': ('jumpPinMenuAndExactKey', ('pads.pcb',)),
    'jump161/gui-a': ('jumpNetworkSourceRoundTrip', ('targets.pcb', 'targets.net')),
    'track162/gui-b': ('currentTrackAcrossBoards', ('placed.pcb',)),
    'track163/gui-a': ('restoreDeletedTracksInBatches', ('tracks.pcb',)),
}
REPLAY = {'silk164/gui-b': 'move', 'silk165/gui-a': 'keys'}


def driver(rule):
    # Ninja 目标自身也可包含 driver.cpp.obj 和上游目录，只有冒号后的编译输入是来源。
    names = re.findall(r'(?m)^build [^\n]*?/driver\.cpp\.obj: CXX_COMPILER\S+ [^\n]*?'
                       r'/\.local-analysis/([a-z]+\d+)/driver\.cpp ', rule.replace('\\', '/'))
    require(len(names) == 1, '未找到唯一的旧驱动编译输入')
    return names[0]


def dependencies():
    paths = [LOCAL / 'router145/corrected/review.inc', LOCAL / 'priority-one/parity/driver/oldboard.inc',
             LOCAL / 'priority-one/rc12/driver/keys.json']
    rules = {}
    for slot in (*SLOTS, 'router150', 'silk165'):
        folder = LOCAL / slot
        check_root(folder)
        paths.extend(p for p in folder.iterdir() if p.name == 'CMakeLists.txt' or p.suffix in ('.cpp', '.inc', '.h'))
        rules[slot] = ROOT / 'build' / slot / 'driver/build.ninja'
    paths.extend(rules.values())
    files = {p.relative_to(ROOT).as_posix(): sha(p) for p in paths}
    require(fingerprint(files) == DRIVERS, '历史构建规则、旧驱动或共用片段变化')
    users = defaultdict(list)
    for slot, rule in rules.items():
        source = driver(rule.read_text(encoding='utf8'))
        require(f'.local-analysis/{source}/driver.cpp' in files, '旧驱动缺少源文件')
        users[source].append(slot)
    return users


def native(source, log, method, digests, tags):
    body = re.search(r'(?ms)^    void ' + re.escape(method) + r'\(\) \{(.*?)^    \}', source)
    require(body and 'boardDigest' in body[1] and all(f'"{v}"' in body[1] for v in digests),
            f'原生测试未关联指定基线：{method}')
    for tag in tags:
        suffix = f'::{method}({tag})'.encode()
        require(sum(line.startswith(b'PASS   : ') and line.endswith(suffix) for line in log.splitlines()) == 1,
                f'指定回归行未唯一通过：{method}({tag})')


def compare():
    base = LOCAL / 'qa-local/reentry1'
    path = base / 'receipt.json'
    require(sha(path) == REFERENCE, '独立回归回执身份不符')
    reference = json.loads(path.read_bytes())
    require(reference['passed'] is True and reference['slot'] == base.name, '独立批次不符')
    entries = {key: LOCAL / key / 'receipt.json' for key in (*NATIVE, *REPLAY)}
    require(fingerprint({k: sha(p) for k, p in entries.items()}) == RECEIPTS, '旧场景回执变化')
    for key, path in entries.items():
        row = json.loads(path.read_bytes())
        require(row['code'] == 0 and row['before'] == row['after'], f'旧场景未成功：{key}')
        if key in REPLAY:
            scene = REPLAY[key]
            files = {n: v for n, v in row['outputs'].items() if n.endswith('.pcb') and n != 'input.pcb'}
            replay = {k.split('/')[1]: v for k, v in reference['outputs'].items()
                      if k.startswith(scene + '/') and k.endswith('.pcb')}
            require(replay == files and len(files) == 7, f'回放板图范围不同：{key}')
            for name, value in files.items():
                require(sha(path.parent / name) == value == sha(base / scene / name), f'回放板图不同：{name}')
        else:
            method, names = NATIVE[key]
            suite, code, tags = (('netlist', 'NetlistTests', ('cancel', 'layer', 'apply')) if key == 'router154/gui-a'
                                 else ('shell', 'ShellTests', ('',)))
            source = f'tests/{code}.cpp'
            log = f'{suite}-test-results.txt'
            require(sha(ROOT / source) == reference['sources'][source] and sha(base / log) == reference['outputs'][log],
                    f'请使用本批次对应的测试源码和原始日志：{suite}')
            values = {name: sha(path.parent / name) for name in names}
            require(all(row['outputs'][name] == value for name, value in values.items()), f'样板字节不同：{key}')
            native((ROOT / source).read_text(encoding='utf8'), (base / log).read_bytes(), method, values.values(), tags)


if __name__ == '__main__':
    graph = dependencies()
    compare()
    for owner, users in sorted(graph.items()):
        print(owner + '/driver.cpp：', '、'.join(sorted(users)))
    print('历史配置', sum(map(len, graph.values())), '共用驱动', len(graph), '原生基线场景', len(NATIVE),
          '程序回放', len(REPLAY), '未列入本次对应核验的不判为可移除')

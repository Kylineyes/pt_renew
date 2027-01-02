"""独立构建 Qt 离屏驱动，运行固定候选，或只读复查一批合成板证据。"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from history_audit import fingerprint, sha
from pve_offline import ROOT, check_root, plain, publish, require, walk

SOURCE = ROOT / 'tests/gui_harness'
BUILD = ROOT / 'build/qa-harness'
EVIDENCE = ROOT / '.local-analysis/qa-harness'
QT = Path.home() / 'scoop/apps/qt6-msvc/current'
ALPHA = ROOT / 'build/silk165/alpha'
APP = ALPHA / 'pt-renew.exe'
CHECKER = ALPHA / 'pt-pcb-check.exe'
PINS = {
    APP.name: 'd8e9c68ad784310b9f4d2ed1cf8c84750d2f78cf7258ed66479ec38c180c5e19',
    CHECKER.name: 'ad3e71389c8f13564f1d848bef02721d18cffcaf1dd1192b47b1ab1dac504374',
}
SHOTS = {
    'move': 'input selected menu no-change cancel text text-result arc-selected arc-menu arc result undo reopened'.split(),
    'keys': 'input keys cancel blank invalid body height focus radius width before-place place result reopened'.split(),
}


def boards(scenario, version='0.165.0-alpha'):
    head = (b'PCB FILE 4\nFT\r\n+0000 0 2000 0 8 11\r\nFT\n2000 0 2000 1400 8 11\n'
            b'FT\n2000 1400 0 1400 8 11\nFT\n0 1400 0 0 8 11\nFT\r\n100 100 1000 100 012 1 0\r\n'
            b'FS\n80 1100 60 0 6 7\nENDPCB\n')
    tail = b'ENDPCB\r\n\x1a'
    if scenario == 'move':
        extra = b'FS\n+01400  550 080 17 6 8\r\nFA\nFA\r\n500  +0800 090 9 08 7\n'
        source = head + extra + tail
        text = source.replace(b'+01400  550', b'+01400  350')
        both = text.replace(b'500  +0800', b'850  +0800')
        return dict(silk=source, cancel=source, text=text, both=both, undo=text, original=source, project=both)
    require(scenario == 'keys', '未知的合成板场景')
    source = head + b'FA\n500  +0800 090 9 08 7\n' + tail
    text = source.replace(b'60 0 6 7\nENDPCB', b'80 0 6 7\nA: B')
    arc = text.replace(b'090 9 08', b'120 9 12')
    placed = arc.removesuffix(tail) + b'FS\r\n1300 500 100 0 6 7\r\na+ <F1>|:\r\n' + tail
    data = dict(silk=source, cancel=source, text=text, edited=arc, placed=placed, undo=arc, project=placed)
    number = tuple(map(int, version.partition('-')[0].split('.')))
    if number >= (0, 169, 0):
        data['geometry'] = (placed.removesuffix(tail) + b'FF\r\n700 950 825 990 7\r\n'
                            b'FA\r\n1200 950 70 9 12 8\r\n' + tail)
    if number >= (0, 170, 0):
        data['pointer'] = (data['geometry'].removesuffix(tail) + b'FP\r\n800 600 96 80 1 30 0 13\r\nP\r\n'
                           b'FV\r\n1300 800 60 50\r\n' + tail)
    if number >= (0, 171, 0):
        prefix = (data['pointer'].removesuffix(tail) + b'FA\r\n450 400 70 9 12 8\r\n'
                  b'FF\r\n900 400 1020 440 7\r\n')
        data['silk-pointer-undo'] = prefix + tail
        data['silk-pointer'] = prefix + b'FS\r\n1500 800 64 19 6 8\r\na+ <F1>|:\r\n' + tail
    if number >= (0, 172, 0):
        data['moved-fill'] = data['silk-pointer'].replace(b'900 400 1020 440', b'950 425 1070 465')
        data['moved-line'] = data['moved-fill'].replace(b'100 100 1000 100 012', b'500 100 1400 100 012')
    if number >= (0, 173, 0):
        updated = data['moved-line'].replace(b'950 425 1070 465', b'975 425 1095 465')
        data['restored'] = updated.removesuffix(tail) + b'FV\r\n1650 300 60 20\r\n' + tail
        deleted = data['restored'].replace(b'FP\r\n800 600 96 80 1 30 0 13\r\nP\r\n', b'')
        deleted = deleted.replace(b'FA\r\n450 400 70 9 12 8\r\n', b'')
        data['restore-cancel'] = data['restore-undo'] = deleted.replace(b'FT\r\n500 100 1400 100 012 1 0\r\n', b'')
    if number >= (0, 174, 0):
        data['block-undo'] = data['restored']
        data['block-moved'] = (head.split(b'FT\r\n100 100')[0] + b'FT\r\n500 150 1400 150 012 1 0\r\n'
                               b'FS\n80 1150 80 0 6 7\nA: B\nFA\n500  850 120 9 12 7\n'
                               b'FS\r\n1300 550 100 0 6 7\r\na+ <F1>|:\r\nFF\r\n700 1000 825 1040 7\r\n'
                               b'FA\r\n1200 1000 70 9 12 8\r\nFP\r\n800 650 96 80 1 30 0 13\r\nP\r\n'
                               b'FV\r\n1300 850 60 50\r\nFA\r\n450 450 70 9 12 8\r\nFF\r\n975 475 1095 515 7\r\n'
                               b'FS\r\n1500 850 64 19 6 8\r\na+ <F1>|:\r\nFV\r\n1650 350 60 20\r\n' + tail)
    if number >= (0, 175, 0):
        copied = (data['block-moved'].removesuffix(tail) + b'FP\r\n575 650 96 80 1 30 0 13\r\nP\r\nFF\r\n750 475 870 515 7\r\n'
                  b'FP\r\n350 650 96 80 1 30 0 13\r\nP\r\nFF\r\n525 475 645 515 7\r\n')
        data['copy-array'] = copied + tail
        data['copy-repeat'] = copied + b'FP\r\n125 650 96 80 1 30 0 13\r\nP\r\nFF\r\n300 475 420 515 7\r\n' + tail
    if number >= (0, 180, 0):
        pair = (b'PCB FILE 4\r\nFT\n0 0 2000 0 8 11\nFT\n2000 0 2000 1400 8 11\n'
                b'FT\n2000 1400 0 1400 8 11\nFT\n0 1400 0 0 8 11\n')
        for i in range(5):
            x, y = (300+i*600, 500) if i < 3 else (900+(i-3)*600, 1000)
            p = f'{x} {y}'.encode('ascii')
            pair += (b'COMP\nU'+str(i+1).encode('ascii')+b'\nPAIR\nX\n'+p+b' 10 0 1 7\n'+p+b' 10 0 1 7\n'
                     +p+b' 2 2 2\nCP\n'+p+b' 100 100 2 0 0 1\n1\nENDCOMP\n')
        committed = pair + (b'FT\r\n300 500 300 250 12 1\r\nFT\r\n300 250 900 250 12 1\r\n'
                            b'FT\r\n900 250 900 500 12 1\r\n') + tail
        data.update({'manual-cancel': pair+tail, 'manual-undo': pair+tail,
                     'manual-committed': committed, 'manual-redo': committed, 'manual-reopened': committed})
        first = pair + b'FT\r\n300 500 900 500 12 1\r\n' + tail
        both = first.removesuffix(tail) + b'FT\r\n900 1000 1500 1000 12 1\r\n' + tail
        data.update({'sequence-two': both, 'sequence-undo-one': first, 'sequence-undo-all': pair+tail,
                     'sequence-redo-one': first, 'sequence-redo-two': both, 'sequence-reopened': both})
    if number >= (0, 181, 0):
        original = pair + b'FT\n300 500 600 500 12 1\n' + tail
        first = original.removesuffix(tail) + b'FT\r\n600 500 900 500 12 1\r\n' + tail
        both = first.removesuffix(tail) + b'FT\r\n900 1000 1500 1000 12 1\r\n' + tail
        reverse = original.removesuffix(tail) + (b'FT\r\n900 500 900 250 12 1\r\nFT\r\n900 250 600 250 12 1\r\n'
                                                 b'FT\r\n600 250 600 500 12 1\r\n') + tail
        data.update({'continue-reject': original, 'continue-cancel': original, 'continue-two': both,
                     'continue-undo-one': first, 'continue-undo-all': original, 'continue-redo-one': first,
                     'continue-redo-two': both, 'continue-reopened': both, 'continue-reverse-turn': reverse})
    return data


def prepare(folder, reserve):
    check_root(folder.parent)
    require(shutil.disk_usage(folder.parent).free > 2**31 + reserve, '保留 2 GiB 后空间不足')
    folder.mkdir(exist_ok=True)
    check_root(folder)


def driver_sources():
    files = [SOURCE / name for name in ('Driver.cpp', 'keys.json', 'CMakeLists.txt')]
    files.append(SOURCE.parent / 'FileDialogTestEnvironment.h')
    return {p.relative_to(ROOT).as_posix(): sha(p) for p in files}


def driver_id(folder, sources):
    check_root(folder)
    require({p.relative_to(folder).as_posix() for p in walk(folder)} == {'generic/ptqa.dll', 'build.json'},
            '驱动目录不完整或有额外文件')
    dll = sha(folder / 'generic/ptqa.dll')
    require(json.loads((folder / 'build.json').read_bytes()) == {'sources': sources, 'dll': dll},
            '构建回执与驱动或源码不符')
    return dll


def write(path, body):
    with path.open('xb') as stream:
        stream.write(body)


def record(path, data):
    write(path, json.dumps(data, indent=2, ensure_ascii=False, sort_keys=True).encode('utf8'))
    return sha(path)


def build():
    prepare(BUILD, 512 * 1024**2)
    sources = driver_sources()
    dest = BUILD / fingerprint(sources)
    if not os.path.lexists(dest):
        require(Path(os.environ.get('QTDIR', '')).resolve() == QT.resolve() and shutil.which('cl'),
                '请用 Enter-QtEnv.ps1 启用项目的 Qt 和 MSVC 环境')
        with tempfile.TemporaryDirectory(dir=BUILD) as temp:
            scratch = Path(temp)
            env = dict(os.environ, TEMP=temp, TMP=temp)
            for args in (['cmake', '-S', SOURCE, '-B', scratch, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release',
                          f'-DCMAKE_PREFIX_PATH={QT}'], ['cmake', '--build', scratch, '--target', 'ptqa']):
                subprocess.run(args, cwd=ROOT, env=env, timeout=180, check=True)
            staged = scratch / 'ready'
            (staged / 'generic').mkdir(parents=True)
            dll = scratch / 'generic/ptqa.dll'
            value = sha(dll)
            publish(dll, staged / 'generic/ptqa.dll')
            record(staged / 'build.json', {'sources': sources, 'dll': value})
            require(driver_sources() == sources and driver_id(staged, sources) == value, '构建期间输入变化')
            publish(staged, dest)
    print('驱动目录', dest.relative_to(ROOT), 'SHA-256', driver_id(dest, sources))


def batch(slot):
    require(re.fullmatch('[a-z][a-z0-9-]{0,30}', slot) and slot not in ('con', 'prn', 'aux', 'nul')
            and not re.fullmatch('(?:lpt|com)[0-9]', slot), '非法验收批次名')
    return EVIDENCE / slot


def identity(driver, *, historical=False):
    sources = driver_sources()
    script = sha(Path(__file__).absolute())
    if historical:
        # 仅旧回执 a：这三个 LF 文件随版本支持而改变。读 qa-harness-v1 的原始字节，
        # 不运行历史脚本；未改的头文件和元数据仍须原位相符。
        def original(name):
            blob = subprocess.check_output(['git', '--no-lazy-fetch', 'cat-file', 'blob',
                                            'a808844d6463a7acafad63195ac57ea230b8ce31:' + name], cwd=ROOT)
            return hashlib.sha256(blob).hexdigest()
        for name in ('tests/gui_harness/Driver.cpp', 'tests/gui_harness/CMakeLists.txt'):
            sources[name] = original(name)
        script = original('tools/qa_gui.py')
    folder = BUILD / fingerprint(sources)
    require(driver_id(folder, sources) == driver, '不是指定的验收驱动')
    files = {p.name: sha(p) for p in (APP, CHECKER)}
    require(files == PINS, '不是已验收的 0.165 Alpha 候选和检查器')
    return dict(files, driver=driver, sources=sources, script=script)


def environment(out, scenario):
    env = {k: os.environ[k] for k in ('SystemRoot', 'WINDIR', 'SystemDrive', 'COMSPEC') if k in os.environ}
    env.update(PATH=os.pathsep.join(map(str, [QT / 'bin', Path(env['SystemRoot']) / 'System32'])),
               TEMP=str(out), TMP=str(out), QT_QPA_PLATFORM='offscreen', QT_FORCE_STDERR_LOGGING='1',
               QT_PLUGIN_PATH=str(BUILD / fingerprint(driver_sources())), PT_QA_ROOT=out.as_posix(),
               PT_QA_SCENARIO=scenario)
    return env


def inspect(out, scenario, *, version='0.165.0-alpha'):
    check_root(out)
    expected = boards(scenario, version)
    names = {'events.txt', 'stdout.txt', 'stderr.txt'} | {name + '.pcb' for name in expected}
    names.update(name + '.png' for name in SHOTS[scenario])
    require({p.name for p in out.iterdir()} == names, f'{scenario} 输出集合不符')
    files = {name: sha(out / name) for name in sorted(names)}
    for name, data in expected.items():
        require((out / (name + '.pcb')).read_bytes() == data, f'{scenario}/{name} 板图字节不符')
    events = (out / 'events.txt').read_text(encoding='utf8').splitlines()
    steps = [version, scenario, *SHOTS[scenario]]
    if scenario == 'keys':
        number = tuple(map(int, version.partition('-')[0].split('.')))
        if number >= (0, 167, 0):
            steps.append('width-key:45->48->12')
        if number >= (0, 168, 0):
            steps.append('current-land:95->96x80,60/51->60/50')
        if number >= (0, 169, 0):
            steps.append('silk-place:125x40,70/12/9,defaults=16/64')
        if number >= (0, 170, 0):
            steps.append('land-pointer:800,600+1300,800')
        if number >= (0, 171, 0):
            steps.append('silk-pointer:reject,450,400+900,400+1500,800/19')
        if number >= (0, 172, 0):
            steps.append('pointer-move:reject,fill=950,425+line=500,100,undo,redo,reopen')
        if number >= (0, 173, 0):
            steps.append('mixed-restore:cancel,UE2->3,undo,redo,reopen')
        if number >= (0, 174, 0):
            steps.append('mixed-block:12,reject,dy=50,undo,redo,reopen')
        if number >= (0, 175, 0):
            steps.append('mixed-copy:pad+fill,reject,2x-225,repeat1,undo,redo,reopen')
        if number >= (0, 176, 0):
            steps.append('net-identify:canvas-key,no-source,seven-field-unknown,clear,readonly')
        if number >= (0, 178, 0):
            steps.append('route-preview:space,axis+45,grid,target,zero-write,reverse-reject,back,exact-complete')
        if number >= (0, 179, 0):
            steps.append('route-rules:12mil,full-segment,legal,third-group-reject,back-corrected,readonly')
        if number >= (0, 177, 0):
            steps.append('pad-pair:menu,key,follow,same-net-targets,reject-other,readonly,escape,focus,bytes')
        if number >= (0, 180, 0):
            steps.append('manual-route:default-cancel,menu-confirm,12mil,atomic,undo,redo,save,reopen,NET-reload,remaining-2-to-1,bytes')
            steps.append('manual-sequence:Enter,NQ,no-reopen-between,A+B,undo2,redo2,save,reopen,NET-reload,bytes')
        if number >= (0, 181, 0):
            steps.append('track-continue:unique-end,pad-reverse,NW,12mil,same-layer,joint-only,reject-middle+back,default-cancel,back,snap,history2,undo2,redo2,reopen,NET-reload,bytes')
    require(events == [*steps, 'PASS'], '版本、事件或截图顺序不符')
    for name in SHOTS[scenario]:
        with (out / (name + '.png')).open('rb') as image:
            require(image.read(8) == b'\x89PNG\r\n\x1a\n', f'截图格式不符：{name}')
    return files


def exercise(out, scenario):
    out.mkdir()
    check_root(out)
    write(out / 'silk.pcb', boards(scenario)['silk'])
    env = environment(out, scenario)
    try:
        result = subprocess.run([APP, '-plugin', 'ptqa'], cwd=out, env=env, capture_output=True, timeout=60)
    except subprocess.TimeoutExpired as exc:
        write(out / 'stdout.txt', exc.stdout or b'')
        write(out / 'stderr.txt', exc.stderr or b'')
        raise
    write(out / 'stdout.txt', result.stdout)
    write(out / 'stderr.txt', result.stderr)
    require(result.returncode == 0, f'离屏程序退出 {result.returncode}：{out}')
    files = inspect(out, scenario)
    for name in boards(scenario):
        path = out / (name + '.pcb')
        data = json.loads(subprocess.run([CHECKER, path], cwd=out, env=env, capture_output=True,
                                         timeout=20, check=True).stdout)
        require(data['succeeded'] and data['sha256'] == files[path.name]
                and data['originalSoftwareCompatibilityVerified'] is False, f'板图检查器结果不符：{name}')
    require(inspect(out, scenario) == files, '重读期间输出变化')
    print(scenario, '截图', len(SHOTS[scenario]), '板图', len(boards(scenario)), '检查通过')
    return files


def run(slot, driver):
    root = batch(slot)
    before = identity(driver)
    prepare(EVIDENCE, 128 * 1024**2)
    root.mkdir()
    check_root(root)
    receipt = dict(slot=slot, before=before, outputs={}, passed=False)
    try:
        for scenario in SHOTS:
            receipt['outputs'][scenario] = exercise(root / scenario, scenario)
        receipt['after'] = identity(driver)
        require(before == receipt['after'], '运行期间身份变化')
        receipt['passed'] = True
    except Exception as error:
        receipt['error'] = str(error)
        raise
    finally:
        print('回执 SHA-256', record(root / 'receipt.json', receipt))


def audit(slot, expected):
    root = batch(slot)
    check_root(root)
    require({p.name for p in root.iterdir()} == set(SHOTS) | {'receipt.json'}, '场景集合不符')
    path = root / 'receipt.json'
    require(plain(path) < 1024**2 and sha(path) == expected, '回执与外部摘要不符')
    receipt = json.loads(path.read_bytes())
    historical = slot == 'a' and expected == '70550aaea55576adab74d85968bb32b279ebe1b1b8eddfef22b2f31e1e9bca36'
    require(receipt['slot'] == slot and receipt['passed'] is True and receipt['before'] == receipt['after']
            and receipt['before'] == identity(receipt['before']['driver'], historical=historical), '回执未通过或输入身份变化')
    require({scene: inspect(root / scene, scene) for scene in SHOTS} == receipt['outputs'], '输出摘要变化')
    print('回执、候选、驱动、合成板及截图摘要一致：', slot)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='action', required=True)
    commands.add_parser('build')
    for name, option in [('run', 'driver'), ('audit', 'receipt')]:
        command = commands.add_parser(name)
        command.add_argument('slot', help='独立批次名')
        command.add_argument('--' + option, required=True, help='指定 SHA-256')
    args = parser.parse_args()
    if args.action == 'build':
        build()
    elif args.action == 'run':
        run(args.slot, args.driver)
    else:
        audit(args.slot, args.receipt)


if __name__ == '__main__':
    main()

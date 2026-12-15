"""Windows 页签校准候选：仅构建、握手和无窗拒绝检查。无启动可见窗口的命令。"""
import json
import os
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from cli_tab_sampler import STAGES, MODES, compile_reader, derive, preload, run
from build import replace_once
from h2_candidate import ROOT, WAVE, parse, pinned, read, require, sha

BASE = WAVE/'ex030-orca/pve/p2/transition/cli-tab-visible'
BUILD = ROOT/'build/ex030-cli-tab-visible'


def source(image, digest):
    # 只接受本阶段、当前 Qt 原行摘要及 PID/出生/主窗/线程。禁止离屏格式或逐项读取。
    code = derive(image, digest).decode('utf-8')
    code = replace_once(code, 'parts.Length==5 && parts[0]==args[0]',
                        'parts.Length==6 && parts[0]==args[0] && parts[5].Length==64 && '
                        'parts[5].All(c=>"0123456789abcdef".Contains(c))')
    code = replace_once(code, 'thread=uint.Parse(parts[4]);Identity();', '''thread=uint.Parse(parts[4]);
        Check(thread>0 && pid.ToString()==parts[1] && birth.ToString()==parts[2] &&
              hwnd.ToInt64().ToString()==parts[3] && thread.ToString()==parts[4]);
        Identity();''')
    code = replace_once(code, 'var start=Focus();', 'long begin=Stopwatch.GetTimestamp();var start=Focus();')
    code = replace_once(code, 'thread,nativeStart,nativeEnd,start,end,built,walked,labels,rows',
                        'reader=Process.GetCurrentProcess().Id,qt=parts[5],query=true,begin,finish=Stopwatch.GetTimestamp(),'
                        'thread,nativeStart,nativeEnd,start,end,built,walked,labels,rows')
    return code.encode('utf-8')


def materials(version):
    require(re.fullmatch(r'v[1-9][0-9]{0,3}', version), '仅接受候选批号')
    dest, slot = BUILD/version, BASE/version
    require(dest.resolve(strict=True)==dest and slot.resolve(strict=True)==slot, '目录重定向')
    image = dest/'tab-windows.exe'
    entries = parse(read(slot/'files.json'))
    expected = {ROOT/'tools/ex030_provider'/name for name in (
        'CliTabFocusTest.cpp','CliProbeCommon.h','CliTabClosed.cpp','CliTabSampler.h','test-cli-close-order.ps1')}
    expected.update(ROOT/'tools'/name for name in (
        'cli_tab_visible.py','cli_tab_sampler.py','cli_tab_joint.py','audit_cli_tab_sampler.py','audit_cli_uia_fields.py'))
    expected.update(ROOT/'build/ex030-target'/name for name in ('pt_ui.lib','pt_geometry.lib','pt_core.lib'))
    expected.update((image, ROOT/'tests/FileDialogTestEnvironment.h'))
    files = {Path(row['Path']):row['Hash'].lower() for row in entries}
    require(len(entries)==len(files) and files.keys()==expected, '可见候选来源集合不符')
    for path,digest in files.items():
        pinned(path,digest)
    return slot, image, files[image]


def verify(version):
    slot,image,digest = materials(version)
    reader = image.parent/'keys-read.exe'
    code = source(image,digest)
    require(read(image.parent/'KeyReader.cs')==code, '读端非本批派生')
    manifest = dict(target=digest,reader=sha(read(reader)),source=sha(code),files=sha(read(slot/'files.json')),
                    stages=list(STAGES),dispatch_allowed=False,desktop_queried=False)
    require(manifest==parse(read(slot/'candidate.json')), '候选身份不符')
    return manifest


def qualify(version):
    slot,image,digest = materials(version)
    require(os.environ.get('QT_QPA_PLATFORM')=='offscreen' and not (slot/'candidate.json').exists(), '必须是无窗新槽')
    code = source(image,digest)
    compile_reader(image.parent,os.environ.copy(),keys_source=code)
    reader = image.parent/'keys-read.exe'
    pin = sha(read(reader))
    for stage in STAGES:
        run(slot,reader,[stage,'batch'],'reader-'+stage,24,preload(stage))
    for tag,packet in [('offline',b'offline:1:0000\n'),('short',b'loading:1:1:1:1\n'),
                       ('wrong-stage',b'empty:1:1:1:1:'+b'0'*64+b'\n')]:
        def reject(proc,receive,result):
            require(receive()==f'loading-batch:{proc.pid}:query=false'.encode(), '缺原就绪行')
            proc.stdin.write(packet)
            proc.stdin.flush()
        run(slot,reader,['loading','batch'],tag,31,reject)
    run(slot,reader,['loading','current'],'current',2,lambda *_: None)
    # 资格入口没有调用主体的分支。环境变量也不能选择另一条链接路径。
    for platform in ('offscreen','windows'):
        os.environ['QT_QPA_PLATFORM'] = platform
        try:
            for mode in MODES:
                run(slot,image,[mode],platform+'-'+mode,33,lambda *_: None)
            run(slot,image,['--start'],platform+'-invalid',2,lambda *_: None)
        finally:
            os.environ['QT_QPA_PLATFORM'] = 'offscreen'
    pinned(reader,pin)
    with (slot/'candidate.json').open('x') as out:
        json.dump(dict(target=digest,reader=pin,source=sha(code),files=sha(read(slot/'files.json')),
                       stages=list(STAGES),dispatch_allowed=False,desktop_queried=False),out,indent=2)
    print(verify(version))


if __name__=='__main__':
    require(len(sys.argv)==2, '只允许资格构建')
    qualify(sys.argv[1])

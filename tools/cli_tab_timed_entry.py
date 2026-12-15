"""独立重绑计时版候选。原关闭入口、现场失败批及其持有者均不改写。"""
import os
from pathlib import Path
import re
import sys

SELF = Path(__file__).resolve()
sys.path.insert(0,str(SELF.parent))
import cli_tab_timing as timing
from build import replace_once
from cli_tab_joint import dump
from guest_runtime import digest, inventory
from h2_candidate import ROOT, parse, pinned, read, require, sha
from h2_ownership import compact, same

BASE = timing.BASE.with_name('cli-tab-timed-entry')
BUILD = timing.BUILD.with_name('ex030-cli-tab-timed-entry')
PRIOR, TIMED = timing.paths('v1')
SOURCE_PIN = '170e161c8516b6c2f819852b51315ca831a6e87b56ce4ad3f7c402374ffb9342'
HOLDER_PIN = '58a63fa55f7bfa85414424dfa5cd16beb4f83ae3200d12efe3c5aa376bff924a'
HOLDER = SELF.with_name('cli_tab_holder.py')
AUDITOR = SELF.with_name('audit_cli_tab_timed.py')


def paths(version):
    require(re.fullmatch('v[1-9][0-9]{0,3}',version),'非法受控批号')
    slot,dest = BASE/version,BUILD/version
    require(slot.resolve(strict=True)==slot and dest.resolve(strict=True)==dest,'受控目录变化')
    return slot,dest


def preflight():
    pinned(PRIOR/'files.json',SOURCE_PIN)
    timing.manifest(PRIOR,TIMED)
    pinned(HOLDER,HOLDER_PIN)


def holder_source(version,build_pin):
    # 仅从上一批的固定源码派生。入口、审核及现场许可均隔离，不向旧模块注入全局配置。
    code = pinned(HOLDER,HOLDER_PIN).decode()
    for old,new in [
        ('sys.path.insert(0,str(SELF.parent))',
         'sys.path.insert(0,str(SELF.parents[3]/"tools"))\nimport cli_tab_timed_entry as binding'),
        ('import audit_cli_tab_run as audit','import audit_cli_tab_timed as audit'),
        ("BASE = entry.BASE.with_name('cli-tab-holder')\nDEST = entry.BUILD/'v1'",
         f"VERSION = '{version}'\nBASE,DEST = binding.paths(VERSION)"),
        ("BUILD = 'd1aab2e255501b9cff00c5c1b8d31b76d1f6ce84932abd572b269a2edda87cc6'",f"BUILD = '{build_pin}'"),
        ('return [SELF, entry.SELF, Path(audit.__file__),',
         'return [SELF, binding.SELF, entry.SELF, Path(audit.__file__), Path(audit.common.__file__),'),
        ("    pinned(entry.BASE/'v1/build.json',BUILD)\n    cohort = entry.cohort('v1')",
         '    cohort = binding.verify(VERSION,BUILD,SELF)'),
        ("{'tab-windows.exe','keys-read.exe','KeyReader.cs'}", "{'tab-windows.exe','keys-read.exe','KeyReader.cs','holder.py'}"),
        ("task='EX-030-cli-tab'", "task='EX-030-cli-tab-timed'"),
        ("require(os.environ.get('PI_MODEL')==", "require(os.environ.get('PI_PROVIDER')=='cyxbmw' and os.environ.get('PI_MODEL')=="),
        ("'wrong-use':13, 'timeout':9", "'wrong-use':13, 'bad-confirm':13, 'timeout':9"),
        ("        if case=='wrong-use':\n            ack = entry.confirmation(case,raw)",
         "        if case in ('wrong-use','bad-confirm'):\n            ack = binding.rejected_confirmation(case,raw)"),
        ("    if case=='wrong-use':\n        require(target['confirmation']==entry.confirmation(case,raw).decode()",
         "    if case in ('wrong-use','bad-confirm'):\n        require(target['confirmation']==binding.rejected_confirmation(case,raw).decode()"),
        ('query=True,ms=visible(folder,req,record)','query=True,timing=visible(folder,req,record)')]:
        code = replace_once(code,old,new)
    return code.encode()


def rejected_confirmation(case,raw):
    require(case in ('wrong-use','bad-confirm'),'未知中止场景')
    if case=='wrong-use':
        return b'verify:'+sha(raw).encode()
    # 只改首个十六进制位，保证与当前有效摘要不同。演练不向目标发送有效显示帧。
    original = sha(raw)
    changed = ('0' if original[0]!='0' else '1')+original[1:]
    return b'show:'+changed.encode()


def cohort(version,create=False):
    slot,dest = paths(version)
    preflight()
    image = dest/'tab-windows.exe'
    expected = {SELF,HOLDER,AUDITOR,timing.SELF,SELF.with_name('build-cli-tab-timed-entry.ps1'),
                ROOT/'tests/FileDialogTestEnvironment.h',TIMED/'TimedFocus.cpp',TIMED/'TimedSampler.h',image,
                *(timing.PROVIDER/p for p in ('CliTabTimed.h','CliTabEntry.cpp','CliProbeCommon.h')),
                *(ROOT/'build/ex030-target'/p for p in ('pt_ui.lib','pt_core.lib','pt_geometry.lib'))}
    raw = read(slot/'files.json')
    rows = parse(raw)
    files = {Path(row['Path']):row['Hash'].lower() for row in rows}
    require(len(files)==len(rows) and files.keys()==expected,'受控编译来源不符')
    for path,pin in files.items():
        require(digest(path)==pin,'受控编译输入变化：'+path.name)
    source = timing.reader_source(image,files[image])
    if create:
        timing.compile_reader(dest,dict(os.environ,TEMP=str(dest),TMP=str(dest)),keys_source=source)
    require(read(dest/'KeyReader.cs')==source,'非本批派生读端')
    dependencies = ('cli_tab_joint.py','cli_tab_entry.py','cli_tab_preload.py','cli_tab_sampler.py','cli_tab_visible.py',
                    'audit_cli_tab_run.py','audit_cli_tab_visible.py','audit_cli_tab_sampler.py','audit_cli_uia_fields.py')
    return dict(target=files[image],reader=digest(dest/'keys-read.exe'),source=sha(source),files=sha(raw),
                dependencies={name:digest(SELF.with_name(name)) for name in dependencies},dispatch_allowed=False)


def verify(version,build_pin,script):
    slot,dest = paths(version)
    manifest = parse(pinned(slot/'build.json',build_pin))
    require(script==dest/'holder.py' and read(script)==holder_source(version,build_pin),'非本批持有者')
    require(same(manifest,cohort(version)),'目标、读端或审核依赖变化')
    return manifest


def main(action,version):
    slot,dest = paths(version)
    if action=='preflight':
        preflight()
        return
    require(action in ('bind','verify'),'只支持受控构建与只读核验')
    script = dest/'holder.py'
    if action=='bind':
        require(os.environ.get('QT_QPA_PLATFORM')=='offscreen' and set(inventory(slot))=={'files.json'},'仅限无窗新批')
        dump(slot/'build.json',cohort(version,True))
        with script.open('xb') as stream:
            stream.write(holder_source(version,digest(slot/'build.json')))
    manifest = verify(version,digest(slot/'build.json'),script)
    print('目标',manifest['target'],'读端',manifest['reader'],'持有者',digest(script))


if __name__=='__main__':
    require(len(sys.argv)==3,'需要操作和批号')
    main(*sys.argv[1:])

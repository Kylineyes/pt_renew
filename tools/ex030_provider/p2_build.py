"""独立 P2 构建：空参预热不查询，保留原 CLI main、传输、权限与全链路时钟。"""
import argparse
import json
import shutil

from build import replace_once
from guest_runtime import digest,inventory,need
from p2_check import preflight
from pve_build import ROOT,check_machine,check_source,environment
from read_build import HERE,REPO,P2,NODE_REL,bundle,inputs,provider_bytes,target_hashes
from read_route import handshake_only

SELECT = ROOT/'live-select-initial'
KEYS = ROOT/'live-keys-modal'
VALUES = ROOT/'live-values'
COMMIT = ROOT/'live-commit-pair'
CHAIN = ROOT/'live-chain'
DISCARD = ROOT/'live-discard-wait'
CONTINUATION = ROOT/'live-continuation'
FINISH = ROOT/'live-finish'
COLD_TRANSITION = ROOT/'live-transition'  # 首批已消费，仅供失败回放。
WARM_TRANSITION = ROOT/'live-transition-warm'
TRANSITION = ROOT/'live-transition-read'
LATE = ROOT/'live-transition-late'
MODES = {'discard':DISCARD,'chain':CHAIN,'select':SELECT,'keys':KEYS,'values':VALUES,'commit':COMMIT,
         'continuation':CONTINUATION,'finish':FINISH,'transition':TRANSITION,'late':LATE}


def cli():
    path = 'src/cli/index.ts'
    text = (REPO/path).read_text('utf-8')
    text = replace_once(text,'if (require.main === module) {\n  void main(process.argv.slice(2),',
                        (HERE/'p2-cli.ts').read_text('utf-8')+'''
if (require.main === module) {
  void p2Arguments().then(args => main(args,''')
    return path,replace_once(text,'  }).finally(closeAdmittedEnvironmentStore)',
                             '  })).finally(closeAdmittedEnvironmentStore)')


def selection_script():
    return selection_checks(provider_bytes(P2).decode('utf-8-sig'))


def selection_checks(source):
    anchor = '            [OrcaDesktopWin32]::mouse_event($down, 0, 0, 0, [UIntPtr]::Zero)'
    source = replace_once(source,anchor,'''            $script:issued = [Diagnostics.Stopwatch]::GetTimestamp()
            if (![Ex030Foreground]::Fresh($start,$script:issued)) { throw '按下前已过期' }
'''+anchor)
    source = replace_once(source,"    Assert-SelectedTrack $s $after",'''    Assert-SelectedTrack $s $after
    [IO.File]::WriteAllText([IO.Path]::Combine($dir,'trace','select.qpc'),$script:issued.ToString())''')
    source = replace_once(source,'    $point = Assert-SelectionRequest $op $s', '''    if ($s.elements.Count -ne 106 -or @($s.elements | Where-Object {
        $_.automationId -like 'QApplication.mainWindow.selectionDock.selectionText.qt_scrollarea_vcontainer*'
    }).Count -ne 0) { throw '未选中属性面板结构不符' }
    $point = Assert-SelectionRequest $op $s''')
    return source.encode('utf-8-sig')


def content(dest,clock):
    key,src = cli()
    if dest==DISCARD:
        from discard_build import discard_content
        script,changes,src = discard_content(clock,src)
    elif dest==CONTINUATION:
        from continuation_build import continuation_content
        script,changes,src = continuation_content(clock,src)
    elif dest==FINISH:
        from finish_build import finish_content
        script,changes,src = finish_content(clock,src)
    elif dest in (LATE,TRANSITION,WARM_TRANSITION,COLD_TRANSITION):
        from transition_build import transition_content
        script,changes,src = transition_content(clock,src,warm=dest!=COLD_TRANSITION,
                                                managed=dest in (TRANSITION,LATE),late=dest==LATE)
    elif dest==CHAIN:
        from chain_build import chain_content
        script,changes,src = chain_content(clock,src)
    elif dest==COMMIT:
        from commit_build import commit_content
        script,changes,src = commit_content(clock,src)
    elif dest in (KEYS,VALUES):
        from p2_keys import key_content
        script,changes = key_content(clock,values=dest==VALUES)
    else:
        need(dest==SELECT,'未核定的 P2 构建')
        script = selection_script()
        from hashlib import sha256
        changes = inputs(clock,sha256(script).hexdigest(),p1=True,selection=True)
    if dest==VALUES:
        from p2_values import value_cli
        src = value_cli(src)
    changes[key] = src
    return script,changes


def targets(dest):
    if dest==DISCARD:
        from discard_sample import targets as discard_targets
        return discard_targets(dest)
    if dest==CONTINUATION:
        from continuation_build import continuation_targets
        return continuation_targets(dest)
    if dest==FINISH:
        from finish_build import finish_targets
        return finish_targets(dest)
    if dest in (LATE,TRANSITION,WARM_TRANSITION,COLD_TRANSITION):
        from transition_build import transition_targets
        return transition_targets(dest,late=dest==LATE)
    if dest==CHAIN:
        from chain_build import chain_targets
        return chain_targets(dest)
    if dest==COMMIT:
        from commit_build import commit_targets
        return commit_targets(dest)
    if dest==VALUES:
        from p2_values import value_targets
        return value_targets(dest)
    if dest==KEYS:
        from p2_keys import key_targets
        return key_targets(dest)
    return target_hashes(P2)


def build(dest):
    base = preflight()
    env = environment(ROOT)
    check_source(REPO,env)
    need(dest in MODES.values() and dest.resolve()==dest,'非独立 P2 目录')
    if dest==CONTINUATION:
        from continuation_build import continuation_reader
        reader = continuation_reader()
    elif dest==FINISH:
        from finish_build import finish_reader
        reader = finish_reader()
    elif dest in (TRANSITION,LATE):
        from transition_build import transition_reader
        reader = transition_reader(late=dest==LATE)
    script,changes = content(dest,base['clock'])
    dest.mkdir()
    if dest in (DISCARD,CONTINUATION,FINISH,TRANSITION,LATE):
        from discard_sample import context_source,host_source
        if dest in (TRANSITION,LATE):
            from transition_build import transition_host_source as host_source
        from p2_reader import compile_reader
        compile_reader(dest,env,keys_source=context_source('shell') if dest==DISCARD else reader)
        (dest/'discard-reader.ps1').write_bytes(host_source(dest))
    if dest==CHAIN:
        from chain_build import chain_reader
        from p2_reader import compile_reader
        compile_reader(dest,env,keys_source=chain_reader())
    if dest==KEYS:
        from p2_keys import compile_keys_reader
        compile_keys_reader(dest,env)
    if dest==COMMIT:
        from commit_build import commit_reader
        from p2_reader import compile_reader
        compile_reader(dest,env,keys_source=commit_reader())
    if dest==VALUES:
        from p2_values import value_reader
        from p2_reader import compile_reader
        compile_reader(dest,env,keys_source=value_reader())
    clock = dest/'read-clock.node'
    shutil.copyfile(P2/clock.name,clock)
    need(digest(clock)==base['clock'],'时钟漂移')
    file = dest/'runtime.ps1'
    file.write_bytes(script)
    bundle(dest,env,clock,file,changes,targets(dest))


def verify(dest,approved):
    base = preflight()
    need((dest in MODES.values() or dest in (COLD_TRANSITION,WARM_TRANSITION)) and digest(dest/'manifest.json')==approved,
         '非核定的 P2 清单')
    data = json.loads((dest/'manifest.json').read_bytes())
    for key,path in [('node',NODE_REL),('clock','read-clock.node'),('inputs','inputs.json'),('script','runtime.ps1')]:
        need(digest(dest/path)==data[key],'制品变化：'+key)
    script,edits = content(dest,base['clock'])
    need((dest/'runtime.ps1').read_bytes()==script and json.loads((dest/'inputs.json').read_bytes())==edits
         and all(data[k]==base[k] for k in ('clock','node')) and targets(dest).items()<=data.items()
         and data['slot']==inventory(dest/'orcad') and data['slot'].keys()==base['slot'].keys()
         and data['slot']['bin/orca.exe']==base['slot']['bin/orca.exe'],'P2 与打包来源不符')
    return data


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--project-pve',action='store_true')
    parser.add_argument('--mode',choices=MODES,required=True)
    parser.add_argument('--hello',help='只核指定清单的无窗握手')
    args = parser.parse_args()
    check_machine(args.project_pve)
    dest = MODES[args.mode]
    if args.hello:
        handshake_only(args.hello,dest,verify(dest,args.hello))
    else:
        build(dest)

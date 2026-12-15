"""独立 H2 首图预热候选。只支持构建、原件复核和一次无目标握手，不签发、不替换现场包。"""
import argparse
from hashlib import sha256
from pathlib import Path
import shutil
import sys

SELF=Path(__file__).resolve()
sys.path.insert(0,str(SELF.parent))
import h2_runtime as bound
from build import replace_once
from guest_runtime import inventory
from h2_candidate import parse, pinned, read, require, sha
from h2_channel import section, source
from h2_entry_check import compact
from h2_ownership import claim, same
from p1_plan import lifecycle
from p2_check import HELLO_SHA
from p2_continuation import regular
from pve_build import check_machine
from pve_witness import check_events
from read_route import handshake_only

DEST=bound.ROOT/'h2-warm'
EVIDENCE=bound.BASE/'transition/h2-warm'
TEMPLATE='test-h2-warm.ps1'
ANCHOR='function Assert-FinishSnap('
START='Initialize-TransitionCode\n    Invoke-OrcaServeLoop'
FILTER='        $cancel = @($s.elements | Where-Object'
SELECT='        $e = $cancel[0]'
CALL='''        $pair = Select-H2DiscardPair $s $contract
        $e = $pair.cancel'''
BUNDLES={'computer-sidecar.js','orcad-server.js'}


def render(old):
    text=old.decode('utf-8-sig')
    predicate=section(text,FILTER,SELECT)
    require(predicate.count('Where-Object')==2 and len(predicate.splitlines())==6,'原筛选锚点变化')
    helpers=replace_once(source(TEMPLATE),'@FILTER@',predicate)
    # 原始谓词、唯一性及运行标识比较不动。Invoke 后焦点变化仍核本帧的放弃按钮。
    text=replace_once(text,predicate+SELECT,CALL)
    text=replace_once(text,'        $e = $drop[0]\n        $priorFocus = $issuedButton',
                      '        $e = $pair.drop\n        $priorFocus = $issuedButton')
    text=replace_once(text,ANCHOR,helpers+'\n'+ANCHOR)
    text=replace_once(text,START,'Initialize-TransitionCode\n    Initialize-H2ImageMemory\n    Invoke-OrcaServeLoop')
    return text.encode('utf-8-sig')


def materials():
    require(DEST.resolve()==DEST and EVIDENCE.resolve()==EVIDENCE,'独立候选目录重定向')
    base=bound.verify(bound.RUNTIME_PIN)
    old=pinned(regular(bound.DEST/'runtime.ps1'),base['script'])
    script=render(old)
    src=parse(pinned(regular(bound.DEST/'inputs.json'),base['inputs']))
    key,=[name for name in src if name.endswith('/pipe-policy.ts')]
    src[key]=replace_once(src[key],base['script'],sha(script))
    meta={k:base[k] for k in ('entry','target','table','readers')}
    meta.update(scope='h2-warm-candidate',dispatch_allowed=False,prior=bound.RUNTIME_PIN,
                template=sha(source(TEMPLATE).encode()))
    return base,script,src,meta


def build():
    base,script,src,meta=materials()
    require(not DEST.exists(),'已有同名候选，禁止覆盖')
    prior=bound.prior
    env=prior.environment(bound.ROOT)
    prior.check_source(prior.REPO,env)
    DEST.mkdir()
    clock=DEST/'read-clock.node'
    shutil.copyfile(bound.DEST/clock.name,clock)
    require(sha(read(clock))==base['clock'],'计时器漂移')
    runtime=DEST/'runtime.ps1'
    with runtime.open('xb') as f:
        require(f.write(script)==len(script),'候选脚本写入不全')
    prior.bundle(DEST,env,clock,runtime,src,meta)
    return verify(sha(read(DEST/'manifest.json')))


def version(root,files):
    # 由原打包器 orcadArtifactFilenames(win32-x64, 移动资源) 后接 agent-browser 的固定顺序。
    names=parse(pinned(regular(EVIDENCE/'order.json'),'b031254012781a2c678765128e0fdf00a36ed243016961aa76ca78d9ff9b6c9b'))
    skipped={'.version','codex-history-disk-usage-worker-entry.js','codex-rollout-history-references-worker-entry.js'}
    require(len(names)==len(set(names))==298 and set(names)==set(files)-skipped,'版本输入集合变化')
    h=sha256()
    for key in names:
        h.update(pinned(regular(root/key),files[key]))
    require(read(regular(root/'.version'))==('0.1.0+'+h.hexdigest()[:12]).encode(),'内容版本号不符')


def verify(pin):
    base,script,src,meta=materials()
    data=parse(pinned(regular(DEST/'manifest.json'),pin))
    expected=dict(meta,script=sha(script),node=base['node'],clock=base['clock'],inputs=data['inputs'],slot=data['slot'])
    require(same(data,expected) and same(parse(pinned(regular(DEST/'inputs.json'),data['inputs'])),src) and
            read(regular(DEST/'runtime.ps1'))==script and data['slot']==inventory(DEST/'orcad') and
            data['slot'].keys()==base['slot'].keys(),'预热候选、来源或清单发生变化')
    for key,path in [('node',bound.prior.NODE_REL),('clock','read-clock.node')]:
        pinned(regular(DEST/path),base[key])
    changed={k for k,v in data['slot'].items() if v!=base['slot'][k]}
    require(changed==BUNDLES|{'.version','orcad.js'},'非预期的运行时差异：'+str(changed))
    for key in changed-{'.version'}:
        original=read(regular(bound.DEST/'orcad'/key))
        def embedded(manifest):
            return (manifest['slot']['orcad-server.js'] if key=='orcad.js' else manifest['script']).encode()
        require(original.count(embedded(base))==1 and original.replace(embedded(base),embedded(data))==
                read(regular(DEST/'orcad'/key)),'打包产物不只变更依赖摘要：'+key)
    for root,manifest in ((bound.DEST,base),(DEST,data)):
        version(root/'orcad',manifest['slot'])
    return data


PIN='35d196ecdaa146458764bf78a459ae58274f7293674e5062d18ad5e914a70531'
HELLO='ex030-1bf23118a47e48318c3563c1d178a562'
RECORD='d3e43f88db2a3e862a98d18ac665d6146d253f74289a0fae6465daa2a0907a45'
TRACE='d964a70d5429822491b0911eb1026aee36f80a6b48dde466e8171f9da2d983bb'


def review():
    require(PIN and HELLO and RECORD and TRACE,'尚无本批冻结握手')
    data=verify(PIN)
    root=bound.ROOT/HELLO
    trace=root/'trace'
    record=parse(pinned(regular(root/'read.json'),RECORD))
    files=inventory(trace)
    require(sha(compact(files))==TRACE and files.keys()==inventory(bound.ROOT/bound.HELLO/'trace').keys() and
            same(parse(read(regular(EVIDENCE/'probe.once'))),dict(build=PIN,dispatch_allowed=False)),
            '握手帧集合或独占记录改变')
    pinned(regular(trace/'response-1.raw'),HELLO_SHA)
    require(same(parse(read(regular(trace/'request-1.raw'))),dict(requestId=1,tool='handshake')) and
            record['scope']=='read-build-handshake-only' and record['build']==PIN and record['passed'] is True and
            record['dispatch_allowed'] is record['p1_allowed'] is False and record['launcher']['medium'] is True and
            record['job_active']==1 and all(record[k] is True for k in ('caps','fresh_profile','pipe_owner','command_chain','private_acl'))
            and all(same(record[k],0) for k in ('cli_wait','runtime_wait','provider_wait','sidecar_wait','server_exit',
                                               'cli_stderr_bytes','job_terminated','remaining')),'资格握手或原等待异常')
    for path,pin in [('runtime.ps1',data['script']),('read-clock.node',data['clock']),('orca.exe',data['slot']['bin/orca.exe'])]:
        pinned(regular(root/'bin'/path),pin)
    ids=record['identities']
    rpc,sent,received=[parse(read(regular(trace/(k+'-1.json')))) for k in ('rpc','sent','received')]
    stamps=dict(runtime_received=rpc['runtime_received'],provider_sent=sent['provider_sent'],
                provider_received=received['provider_received'])
    require(rpc['runtimePid']==ids['runtime']['pid'] and rpc['method']=='computer.capabilities' and
            all(sent[k+'Pid']==received[k+'Pid']==ids[k]['pid'] for k in ('provider','sidecar')) and
            same(stamps,record['handshake_qpc']) and list(stamps.values())==sorted(stamps.values()),
            '原握手进程或时钟变化')
    check_events(record['job_events'],record['job_children'],{record['launcher']['pid'],*(i['pid'] for i in ids.values())},
                 record['job_owner'])
    lifecycle(root,ids,1)
    return dict(files=len(data['slot']),children=record['job_children'],remaining=0,dispatch_allowed=False)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__,allow_abbrev=False)
    parser.add_argument('--project-pve',required=True,action='store_true')
    parser.add_argument('action',choices=('build','verify','hello','review'))
    args=parser.parse_args()
    check_machine(True)
    if args.action=='review':
        print(review())
    elif args.action=='build':
        print('独立候选脚本：',build()['script'])
    else:
        require(PIN,'未冻结独立候选')
        data=verify(PIN)
        if args.action=='hello':
            require(HELLO is None,'已完成本批无目标握手')
            claim(EVIDENCE/'probe.once',dict(build=PIN,dispatch_allowed=False))
            handshake_only(PIN,DEST,data)
        else:
            print('仅核对预热候选：',len(data['slot']),data['script'])

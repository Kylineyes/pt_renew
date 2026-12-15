"""候选绑定的 H2 Orca 包。可构建、复算或运行无目标握手，不提供现场计划签发和执行入口。"""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import shutil
import sys

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
import h2_channel_build as prior
from h2_entry_check import OUT, PIN, VERSION
from h2_entry_build import LIVE, verify as verify_entry
from h2_channel import section, source
from p2_plan import BASE, ROOT
from build import replace_once
from guest_runtime import digest, inventory, need
from read_route import handshake_only
from pve_build import check_machine

DEST=ROOT/'h2-bound'
EXE=OUT/LIVE
IMAGE='8f45bf43a1eae7896b25779da585b461b603ba901abd6e5234c02ccf90f079b1'


def render(name):
    text=source(name)
    for key,value in dict(ROOT=str(ROOT),BASE=str(BASE),IMAGE=IMAGE,PIN=PIN).items():
        if name.endswith('.ts') and key in ('ROOT','BASE'):
            value=json.dumps(value)
        text=replace_once(text,'@'+key+'@',value)
    return text


def transport(clock):
    old,src=prior.transport(clock)
    script=old.decode('utf-8-sig')
    def change(old,new):
        nonlocal script
        script=replace_once(script,old,new)
    change('<H2未绑定>',str(EXE))
    change('0'*64,IMAGE)
    change('public static class Ex030Foreground {',source('H2Budget.cs')+'\npublic static class Ex030Foreground {')
    change('return start>0 && now>=start && now-start < System.Diagnostics.Stopwatch.Frequency/2;',
           'return H2Budget.Issue(start,now,false);')
    # 保留原层的最终按下／调用时刻，业务放弃仍在第 18 分钟以前。
    predicate='return start>0 && now>=start && now-start<System.Diagnostics.Stopwatch.Frequency/2 ? now : 0;'
    need(script.count(predicate)==2 and script.index(predicate)<script.index('public static class Ex030KeyGuard {'),
         '移动或放弃的最后发出点已变')
    script=script.replace(predicate,'return H2Budget.Issue(start,now,false) ? now : 0;',1)
    change(predicate,'return H2Budget.Issue(start,now,stage>0) ? now : 0;')
    change('    $caps.supports.actions.click = $script:transitionLive', '''    $caps.supports.actions.click = $script:transitionLive
    $caps.supports.actions.pressKey = $script:transitionLive
    $caps.supports.actions.setValue = $script:transitionLive''')
    change('    $step = $script:h2Steps[$n-1]', '''    if ($script:h2Dispatch -and ![H2Budget]::Frame($n,[Diagnostics.Stopwatch]::GetTimestamp())) {
        throw 'H2 帧已越过对应阶段期限'
    }
    $step = $script:h2Steps[$n-1]''')
    change('function Invoke-OrcaServeLoop {',render('h2-runtime.ps1')+'\nfunction Invoke-OrcaServeLoop {\n    Initialize-H2Binding')
    binary=script.encode('utf-8-sig')
    key,=[k for k in src if k.endswith('/pipe-policy.ts')]
    policy=replace_once(src[key],sha256(old).hexdigest(),sha256(binary).hexdigest())
    block=section(policy,'  // 无目标资格预检',"  return join(root, 'profile')")
    policy=replace_once(policy,block,'  h2RuntimePolicy(root,process.env,h2ReadBound)\n')
    src[key]=policy+'\n'+render('h2-runtime.ts')
    return binary,src


def cohort():
    need(DEST.resolve()==DEST and EXE.resolve(strict=True)==EXE,'运行时或候选目录重定向')
    base=prior.verify(prior.CHECK_PIN)
    entry=verify_entry(VERSION,PIN)
    files=entry['artifacts']
    need(files[LIVE][1]==digest(EXE)==IMAGE,'正式候选与指定入口批不符')
    metadata=dict(scope='h2-bound-runtime',dispatch_allowed=False,entry=PIN,target=IMAGE,
                  table=base['table'],prior=prior.CHECK_PIN,readers={k:v for k,v in files.items() if '/' in k})
    return base,metadata


def build():
    base,meta=cohort()
    need(not DEST.exists(),'已有同名构建')
    env=prior.environment(ROOT)
    prior.check_source(prior.REPO,env)
    script,src=transport(base['clock'])
    DEST.mkdir()
    clock=DEST/'read-clock.node'
    shutil.copyfile(prior.DEST/clock.name,clock)
    need(digest(clock)==base['clock'],'原生计时器变化')
    runtime=DEST/'runtime.ps1'
    runtime.write_bytes(script)
    prior.bundle(DEST,env,clock,runtime,src,meta)
    verify(digest(DEST/'manifest.json'))


def verify(pin):
    base,meta=cohort()
    manifest=DEST/'manifest.json'
    need(digest(manifest)==pin,'绑定包清单漂移')
    data=json.loads(manifest.read_bytes())
    for key,path in [('script','runtime.ps1'),('inputs','inputs.json'),('node',prior.NODE_REL),('clock','read-clock.node')]:
        need((DEST/path).resolve(strict=True)==DEST/path and digest(DEST/path)==data[key],'运行时制品变化：'+key)
    script,src=transport(base['clock'])
    need(data['dispatch_allowed'] is False and all(data[k]==v for k,v in meta.items()) and
         (DEST/'runtime.ps1').read_bytes()==script and json.loads((DEST/'inputs.json').read_bytes())==src and
         data['slot']==inventory(DEST/'orcad') and data['slot'].keys()==base['slot'].keys() and
         data['node']==base['node'] and data['clock']==base['clock'] and
         data['slot']['bin/orca.exe']==base['slot']['bin/orca.exe'],'同批输入、运行时或制品集合改变')
    return data


RUNTIME_PIN='ae05140651e1199cff4bc4861c90f7987b7bdc9053abfd18cf0a42f0083b508c'
HELLO='ex030-1387cb82ecea41a998d95c21454fed81'


def confirm_caps(audit,cli,native,runtime_id):
    """实际启动时只能比无目标握手多三种操作与原图；没有还原、前置、索引回落能力。"""
    from p2_continuation import regular
    check_capabilities(audit,cli,native,runtime_id,regular(ROOT/HELLO/'trace/response-1.raw'))


def check_capabilities(audit,cli,native,runtime_id,path):
    from p2_check import HELLO_SHA
    from h2_candidate import parse, pinned
    expected=parse(pinned(path,HELLO_SHA))
    supports=expected['capabilities']['supports']
    supports['actions'].update(click=True,pressKey=True,setValue=True)
    supports['observation']['screenshot']=True
    need(audit.eq(native,expected),'H2 提供方能力变化')
    # 上游侧车在能力中标注 treeDiff；本通道仍要求所有请求返回整树。
    supports['observation']['treeDiff']=True
    need(audit.text(runtime_id) and cli['ok'] is True and cli.get('error') is None and
         cli['_meta']['runtimeId']==runtime_id and audit.eq(cli['result'],expected['capabilities']),
         'H2 能力回执或运行时不符')


def review():
    from p1_plan import lifecycle
    from p2_check import HELLO_SHA
    from pve_witness import check_events
    from h2_candidate import parse, pinned, read
    data=verify(RUNTIME_PIN)
    root=ROOT/HELLO
    trace=root/'trace'
    need(root.resolve(strict=True)==root and trace.resolve(strict=True)==trace,'原资格槽路径变化')
    record=parse(pinned(root/'read.json','38c6d2f6c4fde010e8617c44402cb1d1b5c8fb22b95f618c4aebf8dcb53dd41a'))
    inventory={p.name:sha256(read(p)).hexdigest() for p in trace.iterdir()}
    need(sha256(json.dumps(inventory,sort_keys=True).encode()).hexdigest()==
         '72a707f20f4b0ac1bef38f960081e010b3ac1670c9f3d39e8f4097d9690ad132' and
         inventory['response-1.raw']==HELLO_SHA and parse(read(trace/'request-1.raw'))==dict(tool='handshake',requestId=1)
         and all(digest(root/'bin'/k)==data[v] for k,v in [('runtime.ps1','script'),('read-clock.node','clock')])
         and digest(root/'bin/orca.exe')==data['slot']['bin/orca.exe'],'原始握手、计时、退出或制品变化')
    need(record['scope']=='read-build-handshake-only' and record['build']==RUNTIME_PIN and record['passed'] is True
         and record['dispatch_allowed'] is False and record['launcher']['medium'] is True and record['job_active']==1
         and all(record[k] is True for k in ('caps','fresh_profile','pipe_owner','command_chain','private_acl'))
         and all(record[k]==0 for k in ('cli_wait','runtime_wait','provider_wait','sidecar_wait','server_exit',
                                        'cli_stderr_bytes','job_terminated','remaining')),'无窗环境、原等待或残留不符')
    ids=record['identities']
    check_events(record['job_events'],record['job_children'],
                 {record['launcher']['pid'],*(i['pid'] for i in ids.values())},record['job_owner'])
    lifecycle(root,ids,1)
    return dict(files=len(data['slot']),children=record['job_children'],remaining=0,dispatch_allowed=False)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--project-pve',required=True,action='store_true')
    action=parser.add_mutually_exclusive_group(required=True)
    action.add_argument('--build',action='store_true')
    action.add_argument('--verify')
    action.add_argument('--hello')
    action.add_argument('--review',action='store_true')
    args=parser.parse_args()
    check_machine(args.project_pve)
    if args.build:
        build()
    elif args.review:
        print(review())
    elif args.verify:
        print('仅复核同批制品：',len(verify(args.verify)['slot']))
    else:
        handshake_only(args.hello,DEST,verify(args.hello))

"""重建版 H2 的预热包，只有构建、复算和原无目标握手复核。"""
from pathlib import Path
import sys
import subprocess as sp

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
from h2_candidate import parse, pinned, read, require, sha
from h2_rebuild_check import VERSION, PIN, locations
from h2_rebuild import inventory as entry_inventory
from h2_late_build import save
from h2_entry_build import LIVE
from h2_ownership import compact, same
from guest_runtime import inventory
import h2_runtime as old
import h2_warm as warm

prior=old.prior
OUT,EV=locations(VERSION)
DEST=old.ROOT/'h2-warm-renew1'
IMAGE='745be622417aafd3011f9386dd12a6e4efaf588cc1c951333342c1a43cbbff29'


def rebind(text,before,after,count=1):
    require(text.count(before)==count and after not in text,'替换来源或次数异常')
    return text.replace(before,after)


def materials():
    require(DEST.resolve()==DEST,'候选位置重定向')
    entry=parse(pinned(EV/'manifest.json',PIN))
    require(same(entry_inventory(OUT,EV),entry),'入口制品或来源已变化')
    pinned(OUT/LIVE,IMAGE)
    base=prior.verify(prior.CHECK_PIN)
    # 从原通道模板按既有预热算法派生，仅替换命中的入口路径、入口清单和目标摘要。
    bound,src=old.transport(base['clock'])
    template=warm.render(bound)
    require(sha(template)==warm.SCRIPT,'原预热算法偏移')
    script=rebind(template,str(old.EXE).encode(),str(OUT/LIVE).encode())
    script=rebind(script,old.IMAGE.encode(),IMAGE.encode(),2)
    script=rebind(script,old.PIN.encode(),PIN.encode())
    key,=[k for k in src if k.endswith('/pipe-policy.ts')]
    policy=rebind(src[key],old.PIN,PIN)
    policy=rebind(policy,old.IMAGE,IMAGE)
    src[key]=rebind(policy,sha(bound),sha(script))
    meta=dict(scope='h2-rebuild-warm-v1',dispatch_allowed=False,entry=PIN,target=IMAGE,table=base['table'],
              prior=prior.CHECK_PIN,readers={k:v for k,v in entry['artifacts'].items() if k.startswith(('move/','modal/'))})
    return base,script,src,meta


RUNTIME_PIN='abca098a13b2e723c3ce01c308cdee985e8936810a1535ea5c15aee93ec93ded'
CLI='out/cli/index.js'


def check_cli(data,baseline):
    # 打包器压缩时数字 4、6 对调。先钉住两个完整文件，再逐处比较声明与引用。
    script=HERE/'h2-rebuild-cli.cjs'
    pinned(script,'ab676e2caeb8c822a29af35ddd015176263f302deb7df61562f9402225c1c93e')
    modules=prior.REPO/'node_modules'
    pinned(modules/'acorn/dist/acorn.js','2261c5f0e4abe860e889dfc67081683a4ba4d27deb7f4cbc8ad06a1b7fdd510c')
    pinned(modules/'eslint-scope/dist/eslint-scope.cjs','615c9351593f8d8d3a2700fad7c288b0e0d48188fe4ef70e98707887ac9b302b')
    left,right=warm.DEST/'orcad'/CLI,DEST/'orcad'/CLI
    pinned(left,baseline['slot'][CLI]);pinned(right,data['slot'][CLI])
    node=DEST/prior.NODE_REL
    result=sp.run([node,script,left,right],env=prior.environment(old.ROOT),cwd=HERE,stdin=sp.DEVNULL,
                  capture_output=True,timeout=30,check=True)
    require(result.stdout.strip()==b'1299/464' and not result.stderr,'CLI 绑定检查未通过')


def verify(pin):
    require(pin==RUNTIME_PIN,'非新包预审摘要')
    base,script,src,meta=materials()
    data=parse(pinned(DEST/'manifest.json',pin))
    require(data==dict(meta,clock=base['clock'],node=base['node'],script=sha(script),inputs=data['inputs'],slot=data['slot'])
            and data['dispatch_allowed'] is False,'绑定或授权改变')
    require(pinned(DEST/'runtime.ps1',data['script'])==script and parse(pinned(DEST/'inputs.json',data['inputs']))==src,
            '脚本与原生成输入不符')
    pinned(DEST/prior.NODE_REL,data['node']); pinned(DEST/'read-clock.node',data['clock'])
    require(inventory(DEST/'orcad')==data['slot'],'包内制品变化')
    baseline=parse(pinned(warm.DEST/'manifest.json',warm.RUNTIME_PIN))
    require(data['slot'].keys()==baseline['slot'].keys(),'文件集变化')
    changed={k for k,v in baseline['slot'].items() if data['slot'][k]!=v}
    require(changed==warm.BUNDLES|{'.version','orcad.js',CLI},'超出预期的包差异：'+str(changed))
    check_cli(data,baseline)
    for key in changed-{'.version',CLI}:
        raw=pinned(warm.DEST/'orcad'/key,baseline['slot'][key])
        if key=='orcad.js':
            raw=rebind(raw,baseline['slot']['orcad-server.js'].encode(),data['slot']['orcad-server.js'].encode())
        else:
            if key=='orcad-server.js':
                raw=rebind(raw,old.IMAGE.encode(),IMAGE.encode())
                raw=rebind(raw,old.PIN.encode(),PIN.encode())
            raw=rebind(raw,warm.SCRIPT.encode(),data['script'].encode())
        require(read(DEST/'orcad'/key)==raw,'只允许更新预期摘要：'+key)
    warm.version(DEST/'orcad',data['slot'])
    return data


def build():
    base,script,src,meta=materials()
    env=prior.environment(old.ROOT)
    prior.check_source(prior.REPO,env)
    DEST.mkdir()
    clock=DEST/'read-clock.node'
    save(clock,pinned(prior.DEST/clock.name,base['clock']))
    runtime=DEST/'runtime.ps1'
    save(runtime,script)
    prior.bundle(DEST,env,clock,runtime,src,meta)
    return verify(sha(read(DEST/'manifest.json')))


HELLO='ex030-58c5c24ca95043c2a2fb24c9e6f23008'
RECORD='87dd8dc101c9ce9738b7235a9bee25462747f190bb84cc9cf163db1dbef16b3d'
TRACE='b7a0f5ece25fc82d5d3e7764c0fcec7346d6b31608b8b6022ac2c9f152c4e56a'
PROBE='80a8f4ac1fed1a93640ffa07d510eeb2b08f98e0dde8f5b38be6674c6de0c1ac'


def review():
    # 只核本批已消费的一帧，不提供重复握手、签发或接管现场的入口。
    return qualification(verify(RUNTIME_PIN))


def qualification(data):
    require(same(data,parse(pinned(DEST/'manifest.json',RUNTIME_PIN))),'握手不属于该候选')
    root=old.ROOT/HELLO
    trace=root/'trace'
    require(root.resolve()==root and trace.resolve()==trace,'握手目录重定向')
    record=parse(pinned(root/'read.json',RECORD))
    files=inventory(trace)
    require(sha(compact(files))==TRACE and len(files)==10 and
            same(parse(pinned(EV.parent/'runtime-probe.once',PROBE)),dict(build=RUNTIME_PIN,dispatch_allowed=False)),
            '握手、原退出或消费记录变化')
    pinned(trace/'response-1.raw',warm.HELLO_SHA)
    require(same(parse(read(trace/'request-1.raw')),dict(tool='handshake',requestId=1)) and
            record['build']==RUNTIME_PIN and record['scope']=='read-build-handshake-only' and record['passed'] is True
            and record['dispatch_allowed'] is record['p1_allowed'] is False and record['launcher']['medium'] is True
            and record['job_active']==1 and all(record[k] is True for k in ('caps','fresh_profile','pipe_owner','command_chain','private_acl'))
            and all(same(record[k],0) for k in ('cli_wait','runtime_wait','provider_wait','sidecar_wait','server_exit',
                    'cli_stderr_bytes','job_terminated','remaining')), '非单次正常资格握手')
    for path,pin in [('runtime.ps1',data['script']),('read-clock.node',data['clock']),('orca.exe',data['slot']['bin/orca.exe'])]:
        pinned(root/'bin'/path,pin)
    ids=record['identities']
    rpc,sent,received=[parse(read(trace/(k+'-1.json'))) for k in ('rpc','sent','received')]
    stamps=dict(runtime_received=rpc['runtime_received'],provider_sent=sent['provider_sent'],provider_received=received['provider_received'])
    require(rpc['runtimePid']==ids['runtime']['pid'] and rpc['method']=='computer.capabilities' and
            all(sent[k+'Pid']==received[k+'Pid']==ids[k]['pid'] for k in ('provider','sidecar')) and
            same(stamps,record['handshake_qpc']) and list(stamps.values())==sorted(stamps.values()),'进程或时序异常')
    warm.check_events(record['job_events'],record['job_children'],
                      {record['launcher']['pid'],*(i['pid'] for i in ids.values())},record['job_owner'])
    warm.lifecycle(root,ids,1)
    return dict(binding=dict(runtime=RUNTIME_PIN,script=data['script'],hello=HELLO,record=RECORD,trace=TRACE),
                children=record['job_children'],files=len(data['slot']),remaining=0,dispatch_allowed=False)


if __name__=='__main__':
    prior.check_machine(True)
    if sys.argv[1:]==['build']:
        data=build()
    elif len(sys.argv)==3 and sys.argv[1]=='verify':
        data=verify(sys.argv[2])
    elif sys.argv[1:]==['review']:
        print(review())
        sys.exit(0)
    else:
        raise SystemExit('仅支持独立构建、核对和原始握手复核')
    print(len(data['slot']),data['script'],data['dispatch_allowed'])

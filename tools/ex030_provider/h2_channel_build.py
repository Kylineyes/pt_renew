"""构建 H2 统一协议的无窗资格包。无目标进程、无动作入口、无现场签发。"""
import argparse
from hashlib import sha256
import json
import shutil

from build import replace_once
from guest_runtime import digest, inventory, need
from h2_channel import CHAIN, LATE, TABLE, content, provider, section, typescript
from p2_build import P2, ROOT, NODE_REL, REPO, preflight, check_source, environment, bundle
from pve_build import check_machine
from read_route import handshake_only

DEST = ROOT/'h2-channel-check'


def transport(clock):
    move, _ = content(CHAIN,clock)
    old, sources = content(LATE,clock)
    # 不借用任一试验 EXE 身份；没有经核准的同批可见目标时禁止解析进程。
    script = provider(move.decode('utf-8-sig'),old.decode('utf-8-sig'),'<H2未绑定>','0'*64)
    def path(suffix):
        key, = [k for k in sources if k.endswith('/'+suffix+'.ts')]
        return key
    policy = path('pipe-policy')
    text = replace_once(sources[policy],sha256(old).hexdigest(),sha256(script).hexdigest())
    start = "  if (process.env.EX030_READ !== '1'"
    end = '\n}\n\nexport function fixedProvider'
    sources[policy] = replace_once(text,section(text,start,end),'''  if (process.env.EX030_PROBE_ONLY !== '1' || process.env.EX030_READ !== '1' ||
      Object.keys(process.env).some(k => k.startsWith('EX030_') && !['EX030_ROOT','EX030_READ','EX030_PROBE_ONLY'].includes(k))) {
    throw new Error('H2 资格包仅允许无目标握手')
  }
  return join(root, 'profile')''')
    cli = 'src/cli/index.ts'
    text = sources[cli]
    # 复用一次性 CLI 的预热：只加载，不建连接。进程参数与工作目录在读 stdin 前检查。
    text = replace_once(text,"process.env.EX030_DISCARD !== 'transition' || process.env.EX030_CHAIN || process.env.EX030_KEYS ||",
                        '!h2Mode() || !/^(?:[2-9]|1[0-9]|2[0-6])$/.test(process.env.EX030_H2_FRAME ?? \'\') ||')
    text = replace_once(text,section(text,'  const rest = JSON.stringify(argv.slice(8))','\n}\n\nif (require.main'),
                        "  if (!h2Args(argv,Number(process.env.EX030_H2_FRAME))) throw new Error('H2 命令不属于本帧')\n  return argv")
    sources[cli] = replace_once(text,'async function p2Arguments()',typescript('cli')+'\nasync function p2Arguments()')
    rpc = path('runtime-rpc-request-admission')
    text = sources[rpc]
    need(text.rstrip().endswith('}'),'非预期 RPC 尾部')
    text = replace_once(text,section(text,'function transitionRpc(', '\n}')+'\n}',typescript('rpc'))
    text = replace_once(text,'"computer.click"].includes(request.method)',
                        '"computer.click", "computer.pressKey", "computer.setValue"].includes(request.method)')
    prior = section(text,'      if (!transitionRpc(', '        return this.buildError(')
    text = replace_once(text,prior,'''      if (!h2Rpc(request.method,request.params,++readCalls)) {
        readCalls = h2Frames.length+1
''')
    sources[rpc] = replace_once(text,'转场桥请求参数错误、乱序或重复','H2 请求参数错误、乱序或重复')
    channel = path('desktop-script-serve-channel')
    text = sources[channel]
    text = replace_once(text,section(text,'const transitionPhases =','\n}')+'\n}',typescript('frame'))
    prior = section(text,'    if (++readFrames > 12)', '    const sent = readTick()')
    sources[channel] = replace_once(text,prior,'''    const n = ++readFrames
    readFrames = -1
    if (n < 1 || n > h2Frames.length) throw new Error('H2 帧已封闭')
    const operation = JSON.parse(payload)
    const phase = h2Frames[n-1].label
    const guard = n === 1 ? {} : JSON.parse(readBytes(readJoin(process.cwd(),'trace',phase+'.guard'),'utf8'))
    if (n > 1 && (guard.provider !== this.child.pid || guard.sidecar !== process.pid)) throw new Error('H2 提供方或侧车改变')
    if (!h2Frame(operation,guard,n)) throw new Error('H2 非本帧原窗口请求')
    if (n > 1) readSave(phase+'.sent',JSON.stringify(guard))
    if (readFrames !== -1) throw new Error('H2 发送重入')
    readFrames = n
''')
    return script,sources


def build():
    base = preflight()
    env = environment(ROOT)
    check_source(REPO,env)
    need(not DEST.exists() and DEST.resolve()==DEST,'构建目录已占用或重定向')
    script,changes = transport(base['clock'])
    DEST.mkdir()
    clock = DEST/'read-clock.node'
    shutil.copyfile(P2/clock.name,clock)
    need(digest(clock)==base['clock'],'计时组件变化')
    runtime = DEST/'runtime.ps1'
    runtime.write_bytes(script)
    bundle(DEST,env,clock,runtime,changes,metadata())


def metadata():
    return dict(scope='h2-channel-handshake-only',dispatch_allowed=False,target=None,
                table=sha256(TABLE.encode()).hexdigest())


def verify(pin):
    base = preflight()
    need(DEST.resolve(strict=True)==DEST and digest(DEST/'manifest.json')==pin,'非核定的 H2 通道包')
    data = json.loads((DEST/'manifest.json').read_bytes())
    for key,file in [('node',NODE_REL),('clock','read-clock.node'),('inputs','inputs.json'),('script','runtime.ps1')]:
        need(digest(DEST/file)==data[key],'制品变化：'+key)
    script,sources = transport(base['clock'])
    need(metadata().items()<=data.items() and data['dispatch_allowed'] is False and
         (DEST/'runtime.ps1').read_bytes()==script and json.loads((DEST/'inputs.json').read_bytes())==sources and
         data['clock']==base['clock'] and data['node']==base['node'] and data['slot']==inventory(DEST/'orcad') and
         data['slot'].keys()==base['slot'].keys() and data['slot']['bin/orca.exe']==base['slot']['bin/orca.exe'],
         '统一通道输入、输出或范围改变')
    return data


CHECK_PIN = '295f6164f883087e48812798a84a4b24f2138ed81d35dc7bb866c48c22e09ed2'
HELLO = 'ex030-0345288080374b289ae8b2908bf6fb60'


def review_hello():
    from p1_plan import lifecycle
    from p2_check import HELLO_SHA
    from pve_witness import check_events
    data = verify(CHECK_PIN)
    root = ROOT/HELLO
    trace = root/'trace'
    need(root.resolve(strict=True)==root and digest(root/'read.json')==
         '52abad053867783eb4a1492772f14b4d5219dfd78fcad6d9f5b55dfb28942cb4','无窗资格证据改变')
    result = json.loads((root/'read.json').read_bytes())
    need(result['scope']=='read-build-handshake-only' and result['passed'] is True and result['build']==CHECK_PIN
         and result['dispatch_allowed'] is False and result['job_active']==1 and result['launcher']['medium'] is True
         and all(result[k] is True for k in ('caps','fresh_profile','command_chain','pipe_owner','private_acl'))
         and all(result[k]==0 for k in ('cli_wait','runtime_wait','sidecar_wait','provider_wait','server_exit',
                                        'remaining','job_terminated')),'非单次合格无窗运行')
    need({p.name for p in trace.glob('*.raw')}=={'provider-ready.raw','request-1.raw','response-1.raw'} and
         json.loads((trace/'request-1.raw').read_bytes())==dict(tool='handshake',requestId=1) and
         digest(trace/'response-1.raw')==HELLO_SHA and digest(root/'bin/runtime.ps1')==data['script'] and
         digest(root/'bin/read-clock.node')==data['clock'],'资格槽混入其他帧或不同脚本')
    ids = result['identities']
    check_events(result['job_events'],result['job_children'],
                 {result['launcher']['pid'],*(v['pid'] for v in ids.values())},result['job_owner'])
    lifecycle(root,ids,1)
    return dict(files=len(data['slot']),children=result['job_children'],remaining=0,dispatch_allowed=False)


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--project-pve',action='store_true',required=True)
    action = parser.add_mutually_exclusive_group(required=True)
    action.add_argument('--build',action='store_true')
    action.add_argument('--verify')
    action.add_argument('--hello')
    action.add_argument('--review',action='store_true')
    args = parser.parse_args()
    check_machine(args.project_pve)
    if args.build:
        build()
    elif args.review:
        print(review_hello())
    elif args.verify:
        print('仅核对制品，未启动：',len(verify(args.verify)['slot']))
    else:
        handshake_only(args.hello,DEST,verify(args.hello))

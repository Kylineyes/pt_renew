"""用已核源码和上游打包器另建只读或专用选线候选。不覆盖资格制品，不启动可见窗口。"""
import argparse
import ctypes as ct
import json
from pathlib import Path
import shutil
import subprocess as sp

from build import replace_once
from guest_runtime import COMMIT, TOOLS, digest, inventory, need
from pve_build import ROOT, PROJECT, check_machine, check_source, environment
from pve_preflight import check_read_inputs
from pve_probe import PROVIDER, CRITICAL

HERE = Path(__file__).resolve().parent
REPO = ROOT/'src'
BATCH = PROJECT/'build/ex030-cache/batch.exe'
READ = ROOT/'read-store'
NODE_REL = Path('runtimes')/('node-'+TOOLS['node'][3])/'node.exe'


GUARD = ROOT/'read-p1-guard'
P1 = ROOT/'read-p1-witness'
P2 = ROOT/'select-p2'


def inputs(clock_hash,script_hash,*,p1=False,legacy=False,selection=False):
    """每处锚点必须唯一；只更改本次打包的内存输入。"""
    need(not selection or (p1 and not legacy),'选线必须使用完整见证')
    changes = {}
    def patch(name,before,after):
        key = 'src/main/'+name+'.ts'
        source = changes.get(key) or (REPO/key).read_text('utf-8')
        need(source.count(before)==1, '只读改动锚点漂移：'+name)
        changes[key] = source.replace(before,after)

    # 只传入本槽的原始 Store；不要引入桌面版其余启动流程，也不屏蔽任何诊断。
    store = '  const { store } = await createOrcadProfileStateStartup(profile)'
    patch('orcad/host-runtime/pipe-entry',store,store+'''
  const { initCohortClassifier } = await import('../../telemetry/cohort-classifier')
  initCohortClassifier(store)''')
    policy = 'orcad/host-runtime/pipe-policy'
    patch(policy,digest(PROVIDER),script_hash)
    patch(policy,"  if (process.env.EX030_PROBE_ONLY === '1') {", """  if (process.env.EX030_SELECT || process.env.EX030_READ !== '1') throw new Error('不是只读槽')
  if (process.env.EX030_PROBE_ONLY === '1') {""")
    if selection:
        patch(policy,"process.env.EX030_SELECT || process.env.EX030_READ !== '1'",
              "process.env.EX030_READ !== '1' || (process.env.EX030_PROBE_ONLY !== '1' && process.env.EX030_SELECT !== 'select-ft-once')")
    side = 'computer/sidecar-transport/sidecar-client'
    desk = 'computer/desktop-script/runtime-host/desktop-script-'
    # 资格与真实只读均使用相同的显式收尾；RPC 和提供方的资格模式禁读判断不动。
    for key in ('computer/computer-sidecar',desk+'serve-channel',side):
        patch(key,"process.env.EX030_PROBE_ONLY === '1'","process.env.EX030_READ === '1'")
    patch(side,"(process.env.EX030_PROBE_ONLY !== '1' || receipt === 'provider-closed\\n')",
          "receipt === 'provider-closed\\n'")
    rpc = 'runtime/rpc/server/runtime-rpc-request-admission'
    stamp = (HERE/'read-clock.ts').read_text('utf-8').replace('@@CLOCK@@',clock_hash)
    patch(rpc,'    const parsed = this.parseAndAuth(rawMessage)',
          '    const received = readTick()\n    const parsed = this.parseAndAuth(rawMessage)')
    # 上游 CLI 本地目标解析先并发查本槽目录。仅转交两个精确形状的请求，不伪造空结果。
    patch(rpc,'    if (!["status.get", "computer.capabilities", "computer.getAppState"].includes(request.method)) {',
          """    const catalogKey = request.method === 'worktree.list' ? 'worktrees' :
      request.method === 'folderWorkspace.list' ? 'folderWorkspaces' : undefined
    if (catalogKey) {
      const shape = JSON.stringify(request.params ?? {})
      if (callerScope.kind !== 'owner' || !process.env.EX030_TARGET_PID ||
          shape !== (catalogKey === 'worktrees' ? '{"limit":10000}' : '{}')) {
        return this.buildError(request.id, 'bad_request', '不接受其它目录查询')
      }
    } else if (!["status.get", "computer.capabilities", "computer.getAppState"].includes(request.method)) {""")
    patch(rpc,'      return await this.dispatcher.dispatch(request, {','      const reply = await this.dispatcher.dispatch(request, {')
    patch(rpc,'    } finally {\n      this.releaseLongPoll(longPoll)',"""      if (catalogKey) {
        const result = reply.ok ? reply.result as Record<string, unknown> : undefined
        const rows = result?.[catalogKey]
        if (!Array.isArray(rows) || rows.length !== 0) {
          return this.buildError(request.id, 'bad_request', '本槽目录非空或不可核验')
        }
        readSave(`catalog-${readCalls}-${catalogKey}.json`, JSON.stringify({method:request.method,
          runtimePid:process.pid,received,empty:true}))
      }
      return reply
    } finally {
      this.releaseLongPoll(longPoll)""")
    marker = '    // Only long polls consume admission slots;'
    patch(rpc,marker,"""    if (request.method === 'computer.getAppState' || request.method === 'computer.capabilities') {
      if (callerScope.kind !== 'owner') return this.buildError(request.id, 'bad_request', '非本机所有者')
      if (++readCalls > 5) throw new Error('只读次数越界')
      readSave(`rpc-${readCalls}.json`, JSON.stringify({runtime_received: received,
        runtimePid: process.pid, cliId: request.id, method: request.method}))
    }
"""+marker)
    if selection:
        patch(rpc,'"computer.getAppState"].includes(request.method)',
              '"computer.getAppState", "computer.click"].includes(request.method)')
        patch(rpc,"if (request.method === 'computer.getAppState' || request.method === 'computer.capabilities') {",
              "if (request.method.startsWith('computer.')) {")
        patch(rpc,"if (++readCalls > 5) throw new Error('只读次数越界')", """if (request.method !== ['computer.capabilities','computer.getAppState','computer.click'][readCalls++] ||
          (readCalls > 1 && process.env.EX030_SELECT !== 'select-ft-once')) {
        readCalls = 4
        return this.buildError(request.id, 'bad_request', '首次选线请求乱序或重复')
      }""")
    changes['src/main/'+rpc+'.ts'] = stamp+'\nlet readCalls = 0\n'+changes['src/main/'+rpc+'.ts']
    channel = desk+'serve-channel'
    patch(channel,'    this.child.stdin.write(payload, (error) => {',"""    if (++readFrames > 5) throw new Error('提供方次数越界')
    const sent = readTick()
    this.child.stdin.write(payload, (error) => {""")
    patch(channel,'  }\n\n  stop(): void {',"""    readSave(`request-${readFrames}.raw`,payload)
    readSave(`sent-${readFrames}.json`,JSON.stringify({provider_sent:sent,providerPid:this.child.pid,sidecarPid:process.pid}))
  }

  stop(): void {""")
    patch(channel,'        this.handlers.onLine(line)',"""        const received = readTick()
        const frame = line + (end === newline ? '\\n' : '\\r\\n')
        if (!readReady) {
          readSave('provider-ready.raw',frame)
          readReady = true
        } else {
          readSave(`response-${readFrames}.raw`,frame)
          readSave(`received-${readFrames}.json`,JSON.stringify({provider_received:received,
            providerPid:this.child.pid,sidecarPid:process.pid}))
        }
        this.handlers.onLine(line)""")
    if p1:
        # 在提供方写入之前核对本次守卫绑定的阶段、窗口和目标，独占登记，绝不重发。
        patch(channel,'    const sent = readTick()', '''    const operation = JSON.parse(payload)
    if (operation.requestId !== readFrames) throw new Error('请求代次错误')
    if (readFrames === 1) {
      if (operation.tool !== 'handshake') throw new Error('首帧非握手')
    } else {
      const phase = ['main','menu','x','values'][readFrames-2]
      const guard = JSON.parse(readBytes(readJoin(process.cwd(),'trace',phase+'.guard'),'utf8'))
      if (guard.phase !== phase || guard.frame !== readFrames || guard.provider !== this.child.pid ||
          guard.sidecar !== process.pid || guard.target !== process.env.EX030_TARGET_PID ||
          operation.app !== 'pid:'+guard.target || operation.tool !== 'get_app_state' ||
          operation.windowId !== guard.hwnd || operation.noScreenshot !== true || operation.restoreWindow !== false ||
          operation.root != null || operation.windowIndex != null) throw new Error('未绑定本阶段只读请求')
      readSave(phase+'.sent', JSON.stringify(guard))
    }
    const sent = readTick()''')
        # 保留原 ChildProcess 的创建和 close 时刻，复制真正的 stderr，直至两管道关闭。
        patch(channel,'  return new DesktopScriptServeChannel(spawn(spec), handlers)', '''  const started = readTick()
  const child = spawn(spec)
  const born = {providerPid:child.pid,sidecarPid:process.pid,started,created:readTick()}
  readSave('provider-start.json',JSON.stringify(born))
  readSave('provider.stderr','')
  child.stderr.on('data', (chunk: Buffer | string) => {
    saveBytes(readJoin(process.cwd(),'trace','provider.stderr'),chunk,{flag:'a'})
  })
  child.once('close',(code,signal) => {
    readSave('provider-exit.json',JSON.stringify({...born,code,signal,closed:readTick(),frames:readFrames}))
  })
  return new DesktopScriptServeChannel(child, handlers)''')
        if not legacy:
            # 原创建者分别见证进程退出和流关闭；后者不能代替前者。
            close = "  child.once('close',(code,signal) => {"
            patch(channel,close,"""  child.once('exit',(code,signal) => {
    readSave('provider-terminated.json',JSON.stringify({...born,code,signal,exited:readTick()}))
  })
"""+close)
    if selection:
        patch(channel,"if (++readFrames > 5)","if (++readFrames > 3)")
        patch(channel,"const phase = ['main','menu','x','values'][readFrames-2]",
              "const phase = ['initial','select'][readFrames-2]")
        patch(channel,"operation.tool !== 'get_app_state'", "!selectionFrame(operation,guard,readFrames)")
        changes['src/main/'+channel+'.ts'] += (HERE/'selection-frame.ts').read_text('utf-8')
    changes['src/main/'+channel+'.ts'] = stamp+'\nlet readFrames = 0, readReady = false\n'+changes['src/main/'+channel+'.ts']
    return changes


def make_clock(dest,env):
    sdk = ROOT/'gyp/24.22.3'
    lib = sdk/'x64/node.lib'
    need(digest(lib)==digest(ROOT/'cache/node-v24.22.3-win-x64-node.lib'),'Node 导入库变化')
    clock = dest/'read-clock.node'
    compiler = shutil.which('cl.exe',path=env['PATH'])
    need(compiler,'缺少编译器')
    sp.run([compiler,'/nologo','/utf-8','/O2','/MT','/LD','/I',sdk/'include/node',HERE/'ReadClock.cpp',
            lib,'/link','/OUT:'+str(clock)],cwd=dest,env=env,check=True,timeout=60)
    def counter():
        v = ct.c_int64()
        need(ct.windll.kernel32.QueryPerformanceCounter(ct.byref(v)),'QPC 不可用')
        return v.value
    start = counter()
    raw = sp.check_output([ROOT/'bin/node.exe','-e',"console.log(require('./read-clock.node')())"],
                          env=env,cwd=dest,timeout=10)
    need(start<=int(raw)<=counter(),'Node 时钟与 Windows QPC 不同源')
    return clock


def read_script():
    # 原版、已验资格版及其离线回放均不变；本候选使用限定标题栏检查及中文夹具投影。
    source = PROVIDER.read_text('utf-8-sig')
    source = replace_once(source,"[IO.Path]::Combine($PSScriptRoot,'target','batch.exe')",
                          "'"+str(BATCH).replace("'","''")+"'")
    original = (HERE/'Node.cs').read_text('utf-8')
    node = replace_once(original, 'public sealed class Ex030Node', 'public sealed partial class Ex030Node')
    node = replace_once(node,'E.IsPasswordProperty, E.IsInvokePatternAvailableProperty',
                        'E.IsPasswordProperty, E.IsTextPatternAvailableProperty, E.IsInvokePatternAvailableProperty')
    node = replace_once(node,'public bool IsEnabled, IsPassword;', 'public bool IsEnabled; public bool? IsPassword;')
    node = replace_once(node,'IsPassword = Required<bool>(data, E.IsPasswordProperty)', 'IsPassword = ReadPassword(data)')
    source = replace_once(source,'    $value = Get-OrcaValueText $Element',
                          '    $value = if ($null -eq $Element.IsPassword) { "" } else { Get-OrcaValueText $Element }')
    visit = 'return Visit(root.GetUpdatedCache(request), pid, 0, maxDepth, maxNodes, new HashSet<string>());'
    node = replace_once(node,visit,'return request;')
    node = replace_once(node,'        var request = new CacheRequest', '''        var request = NewRequest();
        '''+visit+'''
    }
    public static CacheRequest NewRequest() {
        var request = new CacheRequest''')
    node += '\n'+(HERE/'ReadCache.cs').read_text('utf-8')
    node += '\n'+(HERE/'ReadProjection.cs').read_text('utf-8')
    source = replace_once(source,'    $tree = Render-OrcaTree $node $frame $false',
                          '    $tree = $node.Render($frame.x, $frame.y)')
    # 仅编译和序列化一个内存节点，不查目标、不取焦点、不预读树。
    startup = '    Invoke-OrcaServeLoop\n'
    source = replace_once(source,startup,'''    $null = [Ex030Node]::NewRequest()
    $sample = [Ex030Node]::FromFields(@{
        30000=[int[]]@(1,2); 30002=1; 30003=[Windows.Automation.ControlType]::Window;
        30004='窗口'; 30010=$true; 30019=$false
    },1)
    $null = ConvertTo-Json $sample.Render(0,0) -Depth 100 -Compress
    $sample = $null
'''+startup)
    return replace_once(source,original,node).encode('utf-8-sig')


def provider_bytes(dest):
    if dest==P2:
        from selection import variant
        return variant(read_script(),projected=True)
    return read_script()


def target_hashes(dest):
    if dest==P2:
        from selection import PROBE,PROBE_SHA
        need(digest(PROBE)==PROBE_SHA,'首次选线探针变化')
        from p2_reader import reader_source
        need((dest/'SelectionReader.cs').read_bytes()==reader_source(),'选线读取器源码漂移')
        return dict(probe=PROBE_SHA,reader=digest(dest/'select-read.exe'),reader_source=digest(dest/'SelectionReader.cs'))
    return dict(batch=digest(BATCH))


def build(dest):
    check_read_inputs()
    env = environment(ROOT)
    check_source(REPO,env)
    need(dest.resolve()==dest and dest.parent==ROOT,'拒绝重定向或其它构建目录')
    need(dest in (READ,P1,P2),'非预定构建根')
    dest.mkdir(mode=0o700)
    if dest==P2:
        from p2_reader import compile_reader
        compile_reader(dest,env)
    if dest in (P1,P2):
        clock = dest/'read-clock.node'
        shutil.copyfile(READ/clock.name,clock)
    else:
        clock = make_clock(dest,env)
    script = dest/'runtime.ps1'
    script.write_bytes(provider_bytes(dest))
    changes = inputs(digest(clock),digest(script),p1=dest in (P1,P2),selection=dest==P2)
    bundle(dest,env,clock,script,changes,target_hashes(dest))


def bundle(dest,env,clock,script,changes,targets):
    files = dest/'inputs.json'
    files.write_text(json.dumps(changes,sort_keys=True),encoding='utf-8')
    node = dest/NODE_REL
    node.parent.mkdir(parents=True)
    shutil.copyfile(ROOT/'bin/node.exe',node)
    need(digest(node)==TOOLS['node'][3],'Node 版本有变')
    slot = dest/'orcad'
    env.update(ORCAD_BUILD_TARGET='win32-x64',ORCAD_OUT_DIR=str(slot),ORCAD_NODE_RUNTIME_PATH=str(node),
               ORCAD_PREBUILDS_DIR=str(REPO/'out/orcad-prebuilds'))
    sp.run([node,'--disable-warning=MODULE_TYPELESS_PACKAGE_JSON',HERE/'read-bundle.mjs',files],
           cwd=REPO,env=env,stdin=sp.DEVNULL,check=True,timeout=300)
    data = inventory(slot)
    need(set(CRITICAL)<=data.keys() and json.loads((slot/'out/package.json').read_bytes())['commit']==COMMIT,
         '只读构建不完整')
    check_read_inputs()
    check_source(REPO,env)
    manifest = dest/'manifest.json'
    with manifest.open('x',encoding='utf-8') as f:
        json.dump(dict(slot=data,node=digest(node),clock=digest(clock),script=digest(script),inputs=digest(files),
                       **targets),f,sort_keys=True,indent=2)
    print('校准构建清单：',digest(manifest))


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--project-pve',action='store_true')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--p2',action='store_true',help='构建独立首次选线候选，不签发许可')
    mode.add_argument('--p1',action='store_true',help='保持提供方不变，增加原错误流和创建者见证')
    args = parser.parse_args()
    check_machine(args.project_pve)
    build(P2 if args.p2 else P1 if args.p1 else READ)

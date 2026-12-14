// 仅测传输和提供方组件。没有 RPC 转发器，不接受 CLI、目标或任何输入操作。
import assert from 'node:assert/strict'
import { randomUUID } from 'node:crypto'
import { spawn } from 'node:child_process'
import { existsSync, readFileSync, renameSync, writeFileSync, unlinkSync } from 'node:fs'
import { registerHooks } from 'node:module'
import { join } from 'node:path'
import { pathToFileURL, fileURLToPath } from 'node:url'
import { once } from 'node:events'


const root = process.cwd()
const src = join(root,'src')
assert.equal(process.env.EX030_ROOT,root)
assert.match(root,/\\pipe-selection\\test-[^\\]+\\ex030-[0-9a-f]{32}$/)
assert(!process.env.EX030_TARGET_PID && !process.env.EX030_TARGET_BIRTH && !process.env.EX030_SELECT)
// 只在组件测试中为未安装的进程宿主提供强制失败的缺省值；使用原宿主的显式注入点。
const unavailable = 'data:text/javascript,' + encodeURIComponent(`
  function fail(){ throw Error('组件试验没有默认进程启动器') }
  export { fail as windowsPowerShellPath, fail as spawnProcess }`)
registerHooks({
  resolve(id, ctx, next) {
    if (id === '@orca/process-host' || id === '@orca/process-host/windows-system-binary') {
      return { shortCircuit:true,url:unavailable }
    }
    if (id.startsWith('.') && ctx.parentURL?.endsWith('.ts')) {
      return {shortCircuit:true,url:new URL(id+'.ts',ctx.parentURL).href}
    }
    return next(id,ctx)
  },
  load(url,ctx,next) {
    if (url.endsWith('.ts')) {
      const ts = readFileSync(fileURLToPath(url),'utf8')
      return {shortCircuit:true,format:'module',source:ts}
    }
    return next(url,ctx)
  }
})
const load = path => import(pathToFileURL(join(src,path+'.ts')).href)
const policy = await load('main/orcad/host-runtime/pipe-policy')
const { UnixSocketTransport } = await load('main/runtime/rpc/transports/unix-socket-transport')
const { DesktopScriptRuntimeHost } = await load('main/computer/desktop-script/runtime-host/desktop-script-runtime-host')
const { resolveDesktopScriptProviderPath } = await load('main/computer/desktop-script/desktop-script-provider-paths')
const probeOnly = process.env.EX030_PROBE_ONLY === '1'
if (probeOnly) {
  assert.equal(policy.requireEnvironment(),join(root,'profile'))
  process.env.EX030_SELECT = 'select-ft-once'
  assert.throws(()=>policy.requireEnvironment())
  delete process.env.EX030_SELECT
  delete process.env.EX030_PROBE_ONLY
}
assert.throws(()=>policy.requireEnvironment()) // 未传任何目标身份
// 仅检查临时目录布局，不把合成绑定交给宿主或提供方。
process.env.EX030_TARGET_PID = '1'
process.env.EX030_TARGET_BIRTH = '123456789012345678'
assert.equal(policy.requireEnvironment(),join(root,'profile'))
for (const key of ['ORCA_ENVIRONMENT','ORCA_RUNTIME_SOURCE_ID','ORCA_TERMINAL_HANDLE','PSExecutionPolicyPreference']) {
  process.env[key] = 'test'
  assert.throws(()=>policy.requireEnvironment())
  delete process.env[key]
}
delete process.env.EX030_TARGET_PID
delete process.env.EX030_TARGET_BIRTH
if (probeOnly) process.env.EX030_PROBE_ONLY = '1'
assert.throws(()=>resolveDesktopScriptProviderPath('linux'))
const script = resolveDesktopScriptProviderPath()
assert.equal(script,join(root,'bin','runtime.ps1'))
assert.throws(()=>policy.serveArgs(script+'.old'))
const expected = ['-NoLogo','-NoProfile','-NonInteractive','-File',script,'-Serve']
assert.deepEqual(policy.serveArgs(script),expected)
// 一次随机命名管道只回显固定挑战，不发送任何运行时元数据或桌面请求。
const tag = randomUUID()
const endpoint = `\\\\.\\pipe\\orca-${process.pid}-${tag.slice(0,4)}`
policy.checkPipe(endpoint,process.pid,tag)
for (const bad of [endpoint+'x','127.0.0.1','0','',endpoint.replace('orca','other')]) {
  assert.throws(()=>policy.checkPipe(bad,process.pid,tag))
}
const transport = new UnixSocketTransport({endpoint,kind:'named-pipe'})
const done = new Promise(resolve=>transport.onMessage((msg,reply)=>{
  if (msg === tag) {reply('仅传输校准');resolve()}
}))
await transport.start()
try {
  console.log(JSON.stringify({pid:process.pid,endpoint,tag}))
  const timeout = setTimeout(()=>{throw Error('未收到创建者校准帧')},4000)
  await done
  await once(process.stdin,'data')
  process.stdin.pause()
  clearTimeout(timeout)
} finally { await transport.stop() }
assert(!existsSync(endpoint))
const program = join(process.env.SystemRoot,'System32','WindowsPowerShell','v1.0','powershell.exe')
let launches = 0, exit, stderr = ''
const host = new DesktopScriptRuntimeHost(script,{
  powerShellPath:()=>program,
  spawn(spec){
    assert.equal(spec.program,program)
    assert.deepEqual(spec.args,expected)
    assert.equal(++launches,1)
    const child = spawn(spec.program,spec.args,{windowsHide:true,stdio:'pipe',env:spec.env})
    exit = once(child,'close')
    child.stderr.on('data',b=>stderr+=b)
    return child
  },requestTimeoutMs:7000
})
try {
  const caps = await host.request({tool:'handshake'})
  assert.equal(caps.ok,true)
  assert.equal(caps.capabilities.supports.actions.click,false)
  const forbidden = await host.request({tool:'get_app_state',app:'pid:1',windowId:1,noScreenshot:true})
  assert.equal(forbidden.ok,false)
  assert.match(forbidden.error,probeOnly ? /资格预检只允许握手/ : /缺少本次原创建者绑定/)
} finally {host.dispose()}
assert.deepEqual(await exit,[0,null])
assert.equal(stderr,'')
// 在本次即弃组件目录测试脚本缺失或损坏；不能使用安装目录作为回落。
renameSync(script,script+'.test')
assert.throws(()=>resolveDesktopScriptProviderPath())
writeFileSync(script,'校验反例',{flag:'wx'})
assert.throws(()=>resolveDesktopScriptProviderPath())
unlinkSync(script)
renameSync(script+'.test',script)
let denied = 0
const broken = new DesktopScriptRuntimeHost(script,{
  powerShellPath:()=>program,
  spawn(){denied++;throw Error('模拟拒绝启动')}
})
await assert.rejects(broken.request({tool:'handshake'}))
await assert.rejects(broken.request({tool:'handshake'}))
assert.equal(denied,1)
broken.dispose()
console.log(JSON.stringify({launches,denied,providerExit:0,mode:'components-only'}))

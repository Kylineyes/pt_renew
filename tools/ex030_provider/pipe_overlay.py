"""为 Orca v1.4.284 源码构建生成独立覆盖层；从不写上游、现用安装或开发配置。"""
from hashlib import sha1, sha256
import json
from pathlib import Path

from build import BASE, HERE, checked, generate, replace_once

WORK = BASE / 'pipe-selection'
SOURCE = BASE / 'isolation'
LOCK = 'b30ea08bdfc88970217a23b6e990e3c105c5512a88d1d3bb1d10d1c418f907bb'
COMMIT = 'd02f63665294434d86853308bdff93e484b43ca2'
ENTRY = 'main/orcad/host-runtime/'
SERVER = 'main/runtime/rpc/server/'
DESK = 'main/computer/desktop-script/'
HOST = DESK + 'runtime-host/'
POLICY = ENTRY + 'pipe-policy.ts'


def source(name):
    manifest = json.loads(checked(SOURCE/'source-lock.json', LOCK))
    if manifest['commit'] != COMMIT:
        raise ValueError('上游版本错误')
    item = manifest['sources']['src/'+name]
    data = checked(SOURCE/'source/src'/name, item['sha256'])
    blob = sha1(b'blob %d\0' % len(data) + data).hexdigest()
    if blob != item['officialGitBlob']:
        raise ValueError('上游条目不符：'+name)
    return data.decode('utf-8')


def splice(s, first, last, replacement):
    if s.count(first) != 1 or s.count(last) != 1 or s.index(first) >= s.index(last):
        raise ValueError('来源边界不唯一：'+first)
    return s[:s.index(first)] + replacement + s[s.index(last):]


def runtime_host():
    s = source(HOST+'desktop-script-runtime-host.ts')
    s = replace_once(s, "import { isReplayableTool } from '../actions/desktop-script-action'",
                     "import { serveArgs } from '../../../orcad/host-runtime/pipe-policy'")
    s = splice(s, 'import {\n  MAX_START_ATTEMPTS', 'const REQUEST_TIMEOUT_MS',
               "import { RuntimeClientError } from '../../runtime-client-error'\n\n")
    s = splice(s, '  private childAnswered', '  private disposed', '  private started = false\n')
    s = splice(s, '  private readonly availability:', '  private readonly queue:', '')
    s = splice(s, '    this.availability = new', '  request(request:', '  }\n\n')
    s = replace_once(s, '    this.availability.clearCooldown()\n', '')
    s = splice(s, '  cooldownMs?: number', '}\n\ntype PendingRequest', '')
    s = replace_once(s, '/** Signals that this operation may fall back to the one-shot bridge. */',
                     '// 终态错误，不允许回退单次请求。')
    s = splice(s, '    const cooldown =', '  private sendOnce(', '''    try {
      return await this.sendOnce(request)
    } catch (error) {
      this.dispose()
      throw error
    }
  }

''')
    s = replace_once(s, '      this.availability.recordFailure()\n', '')
    s = replace_once(s, '    this.childAnswered = false', '''    if (this.started) throw new Error('禁止重建提供方')
    this.started = true''')
    s = splice(s, '        args: windowsPowerShellRuntimeArgs(', '        env: process.env',
               '        args: serveArgs(this.scriptPath),\n')
    s = splice(s, '  /** Replay mutations', '  private deliver(', '')
    s = splice(s, '      // Ignore console noise', '    const pending = this.pending\n    if (!pending', '''      this.abortChannel(new Error('提供方响应不是 JSON'))
      return
    }
    if (!parsed || typeof parsed !== 'object' || Array.isArray(parsed)) {
      this.abortChannel(new Error('提供方帧无效'))
      return
    }
    if (!this.childReady) {
      if (parsed.ready !== true || Object.keys(parsed).length !== 1) {
        this.abortChannel(new Error('缺少就绪帧'))
        return
      }
      this.childReady = true
      return
    }
    if ('ready' in parsed || typeof parsed.ok !== 'boolean') {
      this.abortChannel(new Error('提供方重复就绪或缺少结果'))
      return
    }
''')
    s = replace_once(s, '    this.childAnswered = true\n', '')
    s = splice(s, '    const started = this.childReady', '  private stopChannel()', '''    this.channel = null
    this.disposed = true
    this.rejectPending(this.unavailableError(detail))
  }

  private abortChannel(error: Error): void {
    this.disposed = true
    this.stopChannel()
    this.rejectPending(error)
  }

''')
    return replace_once(s, "import { reportComputerDiagnostic } from '../../sidecar-transport/computer-sidecar-diagnostics'\n", '')


def overlay(selection=False):
    script = generate()
    if selection:
        from selection import variant
        script = variant(script)
    digest = sha256(script).hexdigest()
    files = {POLICY: replace_once((HERE/'pipe-policy.ts').read_text('utf-8'), '@@PROVIDER@@', digest),
             ENTRY+'pipe-entry.ts': (HERE/'pipe-entry.ts').read_text('utf-8'),
             HOST+'desktop-script-runtime-host.ts': runtime_host()}
    # 保留官方构建的加载检查与运行时版本检查；不允许原命令行进入普通 serve。
    name = 'main/orcad/main.ts'
    main = checked(WORK/name, '7224fdc5eeec970e8e08a8abaa092ed578f1b47532db9da5888eab2855d01520').decode()
    if sha1(b'blob %d\0' % len(main.encode())+main.encode()).hexdigest() != 'e3966b9d11bd35156a8bb73c4ae98bfeb0d23b18':
        raise ValueError('orcad 入口与官方树不符')
    files[name] = main[:main.index("import { main }")] + '''import { assertOrcadServerRuntime } from './runtime-launch/orcad-bundled-runtime'
import { reserveServeStdoutForReadiness } from '../server/serve-stdout-boundary'
import { installFatalSignalListenerGuard } from '../crash-reporting/fatal-signal-listener-guard'
installFatalSignalListenerGuard()
if (process.argv.length === 3 && process.argv[2] === '--orcad-smoke-load-check') {
  void Promise.all([import('../backend/core-runtime-activation'),import('./host-runtime/pipe-entry')])
    .then(() => process.exit(0), () => process.exit(1))
} else {
  assertOrcadServerRuntime()
  reserveServeStdoutForReadiness()
  void import('./host-runtime/pipe-entry').then(m => m.runCalibration()).catch(() => {
    console.error('隔离运行时未正常完成')
    process.stdin.pause()
    process.exitCode = 1
  })
}
'''
    name = SERVER+'runtime-rpc-lifecycle.ts'
    files[name] = replace_once(source(name), '    await socketTransport.start()', '''    if (this.enableWebSocket || this.platform !== 'win32' || transportMeta.kind !== 'named-pipe') {
      throw new Error('此构建只允许本地 Windows 命名管道')
    }
    checkPipe(transportMeta.endpoint, process.pid, this.runtime.getRuntimeId())
    this.hostDescriptor = await loadHostDescriptor(this.userDataPath)
    if (!this.hostDescriptor) throw new Error('缺少独立主机来源')
    publishHostDescriptor(this.runtime.getRuntimeId(), this.hostDescriptor)
    await socketTransport.start()''')
    files[name] = "import { checkPipe } from '../../../orcad/host-runtime/pipe-policy'\n" + files[name]
    name = SERVER+'runtime-rpc-request-admission.ts'
    methods = ['status.get','computer.capabilities','computer.getAppState']
    if selection:
        methods.append('computer.click')
    anchor = '    const { request, callerScope } = parsed'
    files[name] = replace_once(source(name), anchor, anchor + f'''
    if (!{json.dumps(methods)}.includes(request.method)) {{
      return this.buildError(request.id, 'bad_request', '专用校准实例不处理该请求')
    }}''')
    name = DESK+'desktop-script-provider-paths.ts'
    s = replace_once(source(name), "import { existsSync } from 'node:fs'\nimport { join, resolve } from 'node:path'",
                     "import { fixedProvider } from '../../orcad/host-runtime/pipe-policy'")
    files[name] = s[:s.index('  const override =')] + '''  if (platform !== 'windows') throw new Error('平台不符')
  return fixedProvider()
}
'''
    name = DESK+'desktop-script-provider-client.ts'
    s = splice(source(name), 'import { mkdtemp,', 'import type {\n  ComputerActionResult,', '')
    s = replace_once(s, 'import { execBridge, mapBridgeError }', 'import { mapBridgeError }')
    s = replace_once(s, '  DesktopScriptRuntimeHost,\n  isRuntimeHostUnavailable', '  DesktopScriptRuntimeHost')
    files[name] = splice(s, '    const host = this.runtimeHost', '  private async readCapabilities(', '''    if (!this.runtimeHost) throw new Error('不允许单次桥')
    return checkedBridgeResponse(await this.runtimeHost.request(request), '')
  }

''')
    name = HOST+'desktop-script-serve-channel.ts'
    s = replace_once(source(name), '    this.child.kill()', '''    // 由 stdin EOF 结束 -Serve；原持有者仍须核对独立等待和硬上限。
    const timer = setTimeout(() => { process.exitCode = 1; this.child.kill() }, 3000)
    this.child.once('close', (code, signal) => {
      clearTimeout(timer)
      if (code !== 0 || signal || this.stderrTail) process.exitCode = 1
    })''')
    files[name] = replace_once(s, '      this.stderrTail = `', '      process.exitCode = 1\n      this.stderrTail = `')
    name = 'main/computer/sidecar-transport/sidecar-client.ts'
    s = replace_once(source(name), '    const child = fork(this.entryPath, [], {', '''    if (calibrationStarted) throw new Error('不重建侧车')
    calibrationStarted = true
    const child = fork(this.entryPath, [], {''')
    s = replace_once(s, '  shutdown(): void {', '''  async drain(): Promise<void> {
    const child = this.child
    if (!child && !calibrationStarted) return
    if (!child?.connected || this.pending.size) throw new Error('侧车断开或仍有在途请求')
    await new Promise<void>((resolve, reject) => {
      const timer = setTimeout(() => reject(new Error('侧车退出超时')), 5000)
      child.once('close', (code, signal) => {
        clearTimeout(timer)
        if (code === 0 && !signal) resolve()
        else reject(new Error('侧车退出异常'))
      })
      child.disconnect()
    })
  }

  shutdown(): void {''')
    files[name] = s + '''
let calibrationStarted = false
export async function drainCalibrationSidecar(): Promise<void> {
  await sidecar?.drain()
}
'''
    name = 'cli/runtime/profile/metadata.ts'
    anchor = '  const metadataPath = getRuntimeMetadataPath(userDataPath)'
    s = source(name)
    if s.count(anchor) != 2:
        raise ValueError('CLI 来源入口数改变')
    files[name] = s.replace(anchor, '''  if (!userDataPath || userDataPath !== process.env.ORCA_RUNTIME_SOURCE_PROFILE_PATH ||
      userDataPath !== process.env.ORCA_USER_DATA_PATH || !process.env.EX030_ROOT ||
      userDataPath !== join(process.env.EX030_ROOT,'profile')) throw new Error('拒绝发现其它实例')
''' + anchor)
    name = 'cli/runtime/connection/local-runtime-send.ts'
    s = splice(source(name), '  const retryDuringRestart =', '  const restartingOr =',
               '  const retryDuringRestart = async (_error: unknown) => false\n')
    anchor = '      metadata = readMetadata(request.userDataPath)'
    files[name] = "import { checkPipe } from '../../../main/orcad/host-runtime/pipe-policy'\n" + replace_once(s, anchor, anchor + '''
      if (request.userDataPath !== process.env.ORCA_RUNTIME_SOURCE_PROFILE_PATH ||
          !process.env.ORCA_RUNTIME_SOURCE_ID || metadata.runtimeId !== process.env.ORCA_RUNTIME_SOURCE_INCARNATION ||
          String(metadata.pid) !== process.env.EX030_RUNTIME_PID || metadata.transports.length !== 1 ||
          metadata.transports[0].kind !== 'named-pipe' || metadata.transports[0].endpoint !== process.env.EX030_PIPE) {
        throw new Error('运行时路径、来源或代次改变')
      }
      checkPipe(metadata.transports[0].endpoint,metadata.pid,metadata.runtimeId)''')
    return {'src/'+k: v.encode('utf-8') for k,v in files.items()} | {'bin/runtime.ps1':script}


def emit(selection=False):
    root = WORK/('select' if selection else 'read')
    files = overlay(selection)
    if root.resolve() != root:
        raise ValueError('输出路径有重定向')
    manifest = {name:sha256(data).hexdigest() for name,data in files.items()}
    files['manifest.json'] = json.dumps(manifest, indent=2, sort_keys=True).encode()
    for name,data in files.items():
        path = root/name
        if path.resolve() != path:
            raise ValueError('输出路径有重定向')
        if path.exists():
            checked(path, sha256(data).hexdigest())
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            with path.open('xb') as out:
                out.write(data)
    print(root.name, '源码覆盖层，不是完整构建：',sha256(files['manifest.json']).hexdigest())


if __name__ == '__main__':
    emit()

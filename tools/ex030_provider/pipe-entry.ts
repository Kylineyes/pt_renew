// 专用 orcad 源码入口；只在另行核准的可丢弃 Windows 环境构建并使用。
// 不进入普通 serve 的网络、浏览器、终端、更新、自动化和应用发现流程。
import { readdirSync } from 'node:fs'
import { checkPipe, fixedProvider, requireEnvironment, requiredRoot } from './pipe-policy'

export async function runCalibration(): Promise<void> {
  const profile = requireEnvironment()
  if (process.argv.length !== 2 || process.stdin.isTTY || process.cwd() !== requiredRoot() ||
      readdirSync(profile).length !== 0) throw new Error('只允许全新独占槽、受控标准输入')
  fixedProvider()
  // 仅原创建者持有 stdin；退出请求在初始化期间也不能丢失。
  const stop = new Promise<boolean>(resolve => {
    process.stdin.once('data', data => resolve(data.toString() === 'stop\n'))
    process.stdin.once('end', () => resolve(false))
    process.stdin.once('error', () => resolve(false))
  })
  const host = await import('../host-runtime/orcad-host-adapters')
  host.installOrcadHostAdapters()
  if (process.env.ORCA_APP_VERSION !== '1.4.284') throw new Error('来源构建版本不符')
  process.env.ORCA_VERSION = process.env.ORCA_APP_VERSION
  const { acquireOrcadInstanceLock } = await import('../instance-lock/orcad-instance-lock')
  const { acquireProfileStateRuntimeAdmission } = await import('../../persistence/profile-state/access/profile-state-access')
  const lock = acquireOrcadInstanceLock(profile, {onExclusivityLost: () => process.exit(2)})
  const admission = acquireProfileStateRuntimeAdmission(profile)
  const { createOrcadProfileStateStartup } = await import('../profile-state/orcad-profile-state-startup')
  // 此入口同时初始化官方团队权限，不以空实现替代。
  const { store } = await createOrcadProfileStateStartup(profile)
  const { initStatsPath, StatsCollector } = await import('../../stats/collector')
  initStatsPath(profile)
  const stats = new StatsCollector()
  const { OrcaRuntimeService } = await import('../../runtime/orca-runtime')
  const { OrcaRuntimeRpcServer } = await import('../../runtime/rpc/server/runtime-rpc')
  const { readRuntimeMetadata } = await import('../../runtime/rpc/server/runtime-metadata')
  const { drainCalibrationSidecar } = await import('../../computer/sidecar-transport/sidecar-client')
  const runtime = new OrcaRuntimeService(store, stats, {getDesktopWindowStatus: () => 'blocked'})
  const { publishHeadlessRuntimeGraph } = await import('../../runtime/session-graph/headless-runtime-graph')
  publishHeadlessRuntimeGraph(runtime)
  // 使用原生产方法表。限制放在官方认证成功后、派发前，不启用测试方法注入。
  const rpc = new OrcaRuntimeRpcServer({runtime, userDataPath: profile, enableWebSocket:false})
  await rpc.start()
  try {
    const meta = readRuntimeMetadata(profile)
    if (!meta || meta.pid !== process.pid || runtime.getRuntimeId() !== meta.runtimeId ||
        meta.transports.length !== 1 || meta.transports[0].kind !== 'named-pipe') {
      throw new Error('运行时元数据或传输不符')
    }
    const endpoint = meta.transports[0].endpoint
    checkPipe(endpoint, process.pid, meta.runtimeId)
    const { getPublishedHostDescriptor } = await import('../../runtime/hosts/platform-probe/host-descriptor')
    const source = getPublishedHostDescriptor(meta.runtimeId)?.installationId
    if (!source) throw new Error('缺少本槽来源标识')
    process.stdout.write(JSON.stringify({pid:process.pid,runtimeId:meta.runtimeId,source,endpoint})+'\n')
    if (!await stop) throw new Error('创建者提前断开')
  } finally {
    process.stdin.pause()
    rpc.fenceForIdleStop()
    if (rpc.readClientActivity().requestsInFlight !== 0) throw new Error('仍有在途请求')
    await rpc.stop()
    await drainCalibrationSidecar()
    runtime.stopLegacyWorkerTerminalRecovery()
    await runtime.closeNotificationDismissals()
    await stats.flushAsync()
    await store.flushFinalOrThrowAsync()
    await store.freezeWritesAsync()
    host.runOrcadQuitHandlers()
    admission.release()
    lock.release()
  }
}

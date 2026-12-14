// 在隔离的 Node 进程中测试真实源码的权限判定，不连接 RPC、不加载用户资料、不调用读窗或输入方法。
import assert from 'node:assert/strict'
import { COMPUTER_METHODS } from './src/main/runtime/rpc/methods/computer/computer'
import { denyRpcMethodForCaller } from './src/main/runtime/rpc/callers/rpc-caller-scope'
import { initializeActiveTeamProfile } from './src/main/orca-profiles/cloud-auth/active-team-capabilities'
import { assertTeamAllowsComputerUse } from './src/main/computer/computer-team-policy'
import { callComputerSidecarCapabilities } from './src/main/computer/sidecar-transport/sidecar-client'

async function check() {
  const paired = { kind: 'runtime-paired', grants: [] }
  const allowed = { kind: 'runtime-paired', grants: ['desktop-control'] }
  const methods = new Map(COMPUTER_METHODS.map(m => [m.name, m.permission]))
  assert.equal(methods.size, COMPUTER_METHODS.length)
  assert.equal(methods.get('computer.capabilities'), 'workspace')
  assert.equal(denyRpcMethodForCaller(paired, 'computer.capabilities', methods.get('computer.capabilities')), null)
  for (const name of ['computer.getAppState', 'computer.click']) {
    const permission = methods.get(name)
    assert.equal(permission, 'desktop-control')
    assert.match(denyRpcMethodForCaller(paired, name, permission), /desktop-control/)
    assert.equal(denyRpcMethodForCaller(allowed, name, permission), null)
  }
  // 只在本测试进程内发布合成的禁止状态，不持久化、不使用账号或连接云端。
  const apply = initializeActiveTeamProfile('fixture', {id: 'local', cloud: {userId: 'fixture'}})
  apply({ identity: {userId: 'fixture'}, capabilities: {
    flags: {team_settings: true, 'desktop.computerUse': false}, teamPolicy: {orgIds: ['fixture']}
  }})
  const refusal = {code: 'computer_use_disabled'}
  assert.throws(assertTeamAllowsComputerUse, refusal)
  await assert.rejects(callComputerSidecarCapabilities(), refusal)
  console.log(JSON.stringify({scope: 'source-only', pairedDenied: 2, teamDenied: 2, input: false}))
}

check().catch(() => { console.error('上游权限断言失败'); process.exitCode = 1 })

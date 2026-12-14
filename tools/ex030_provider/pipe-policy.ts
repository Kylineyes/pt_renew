// 只用于另行构建的 Windows 本地专用 orcad；不从默认配置或环境变量发现其它提供方。
import { createHash } from 'node:crypto'
import { lstatSync, readFileSync, realpathSync } from 'node:fs'
import { isAbsolute, join, resolve } from 'node:path'

export function requiredRoot(): string {
  const root = process.env.EX030_ROOT
  if (process.platform !== 'win32' || !root || !isAbsolute(root) || resolve(root) !== root ||
      !/^[A-Z]:\\.+\\ex030-[0-9a-f]{32}$/.test(root) || realpathSync.native(root) !== root) {
    throw new Error('缺少独立本机校准根')
  }
  return root
}

export function requireEnvironment(): string {
  const root = requiredRoot()
  const paths: Record<string,string> = {
    HOME:'home', USERPROFILE:'home', APPDATA:'roaming', LOCALAPPDATA:'local',
    TEMP:'tmp', TMP:'tmp', XDG_CONFIG_HOME:'config', XDG_DATA_HOME:'data', XDG_CACHE_HOME:'cache',
    ORCA_USER_DATA:'profile', ORCA_USER_DATA_PATH:'profile'
  }
  for (const [key, relative] of Object.entries(paths)) {
    const path = join(root,relative)
    if (process.env[key] !== path || realpathSync.native(path) !== path || !lstatSync(path).isDirectory()) {
      throw new Error(`目录未隔离：${key}`)
    }
  }
  for (const name of Object.keys(process.env)) {
    if (/^(ORCA_|NODE_|ELECTRON_|PSExecutionPolicyPreference|PSModulePath)/i.test(name) &&
        !['ORCA_USER_DATA','ORCA_USER_DATA_PATH'].includes(name.toUpperCase())) {
      throw new Error(`不接受继承变量：${name}`)
    }
  }
  if (!/^[1-9]\d{0,8}$/.test(process.env.EX030_TARGET_PID ?? '') ||
      !/^[1-9]\d{15,18}$/.test(process.env.EX030_TARGET_BIRTH ?? '')) throw new Error('缺少校准目标')
  return join(root, 'profile')
}

export function fixedProvider(): string {
  const path = join(requiredRoot(),'bin','runtime.ps1')
  const info = lstatSync(path)
  if (!info.isFile() || info.nlink !== 1 || realpathSync.native(path) !== path ||
      createHash('sha256').update(readFileSync(path)).digest('hex') !== '@@PROVIDER@@') {
    throw new Error('校准脚本身份不符')
  }
  return path
}

export function serveArgs(path: string): string[] {
  if (path !== fixedProvider()) throw new Error('拒绝其它脚本路径')
  return ['-NoLogo','-NoProfile','-NonInteractive','-File',path,'-Serve']
}

export function checkPipe(endpoint: string, pid: number, runtimeId: string): void {
  const suffix = runtimeId.replace(/[^a-zA-Z0-9_-]/g,'').slice(0,4)
  if (!Number.isSafeInteger(pid) || pid <= 0 || suffix.length !== 4 ||
      endpoint !== `\\\\.\\pipe\\orca-${pid}-${suffix}`) throw new Error('不是本轮唯一命名管道')
}

// 管道参数是 JSON 线上形态；CLI 未指定 --no-screenshot 时不传该字段。
function transitionRpc(method: string, value: unknown, n: number): boolean {
  const expected = ['computer.capabilities','computer.getAppState','computer.getAppState',
    'computer.getAppState','computer.getAppState','computer.click','computer.getAppState',
    'computer.getAppState','computer.click','computer.getAppState','computer.getAppState','computer.click'][n-1]
  if (!expected || method !== expected) return false
  if (n === 1 && value === undefined) return true
  if (!value || typeof value !== 'object' || Array.isArray(value)) return false
  const p = value as Record<string, unknown>, keys = Object.keys(p)
  if (n === 1) return keys.length === 0
  if (p.app !== 'pid:'+process.env.EX030_TARGET_PID ||
      typeof p.windowId !== 'number' || !Number.isSafeInteger(p.windowId) || p.windowId <= 0) return false
  const image = n === 2 || n === 4 || n === 7 || n === 10
  if (image) return keys.length === 2 && keys.every(k => ['app','windowId'].includes(k))
  if (p.noScreenshot !== true) return false
  if (method === 'computer.getAppState') {
    return keys.length === 3 && keys.every(k => ['app','windowId','noScreenshot'].includes(k))
  }
  return keys.length === 6 && keys.every(k => ['app','windowId','noScreenshot','elementIndex','mouseButton','clickCount'].includes(k)) &&
    typeof p.elementIndex === 'number' && Number.isSafeInteger(p.elementIndex) && p.elementIndex > 0 &&
    p.mouseButton === 'left' && p.clickCount === 1
}

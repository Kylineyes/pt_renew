// 同一 H2 运行时的线上参数。线上字段是 JSON 序列化后的形态；禁止坐标和索引混发。
function h2Rpc(method: string, value: unknown, n: number): boolean {
  const step = h2Frames[n-1]
  if (!step || step.method !== method || !Number.isInteger(n)) return false
  if (n === 1 && value === undefined) return true
  if (!value || typeof value !== 'object' || Array.isArray(value)) return false
  const p = value as Record<string, unknown>
  if (n === 1) return Object.keys(p).length === 0
  if (!h2Mode() || p.app !== 'pid:'+process.env.EX030_TARGET_PID || !h2Integer(p.windowId)) return false
  const keys = ['app','windowId']
  const exact = (...extra: string[]) => Object.keys(p).length === keys.length + extra.length &&
    Object.keys(p).every(k => keys.includes(k) || extra.includes(k))
  if (step.image) return exact()
  if (p.noScreenshot !== true) return false
  keys.push('noScreenshot')
  if (method === 'computer.getAppState') return exact()
  if (method === 'computer.pressKey') return exact('key') && p.key === step.argument
  if (method === 'computer.setValue') return exact('elementIndex','value') && h2Integer(p.elementIndex) && p.value === step.argument
  if (method !== 'computer.click' || p.clickCount !== 1 || p.mouseButton !== 'left') return false
  keys.push('clickCount','mouseButton')
  return n === 3 ? exact('x','y') && h2Integer(p.x) && h2Integer(p.y) : exact('elementIndex') && h2Integer(p.elementIndex)
}

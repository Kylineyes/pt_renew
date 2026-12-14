
// 键盘探针独占：只核同一读数的对应键。不得使用旧索引、修饰或激活窗口。
function keyFrame(op: Record<string, unknown>, guard: Record<string, unknown>, n: number): boolean {
  if (process.env.EX030_KEYS !== 'm-t-tab' || process.env.EX030_PROBE_ONLY ||
      !Number.isSafeInteger(op.windowId) || Number(op.windowId) <= 0 || op.requestId !== n ||
      op.app !== 'pid:'+guard.target || op.windowId !== guard.hwnd || op.noScreenshot !== true ||
      op.restoreWindow !== false) return false
  const fields = ['requestId','tool','app','windowId','noScreenshot','restoreWindow']
  if (n === 2 || n === 4 || n === 6) {
    return op.tool === 'get_app_state' && Object.keys(op).every(k => fields.includes(k))
  }
  const key = n === 3 ? 'm' : n === 5 ? 't' : n === 7 ? 'tab' : null
  fields.push('key','windowBounds')
  return key !== null && op.tool === 'press_key' && op.key === key && guard.key === key &&
         op.windowBounds === null && Object.keys(op).every(k => fields.includes(k))
}

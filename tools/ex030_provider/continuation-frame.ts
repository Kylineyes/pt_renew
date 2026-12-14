// 侧车写入常驻 PowerShell 前，从本槽按帧绑定守卫。它不是点击许可。
const continuationPhases = ['before-image','authorize','after-image','business','discard-original','exit-image','exit','discard-exit']
let continuationBusiness = 0, continuationExit = 0

function continuationFrame(op: Record<string, unknown>, guard: Record<string, unknown>, n: number): boolean {
  const phase = continuationPhases[n-2]
  if (process.env.EX030_PROBE_ONLY || process.env.EX030_DISCARD !== 'continuation' ||
      process.env.EX030_CHAIN || process.env.EX030_KEYS || process.env.EX030_SELECT || process.env.EX030_COMMIT ||
      !phase || guard.phase !== phase || op.requestId !== n || op.app !== 'pid:'+guard.target ||
      typeof op.windowId !== 'number' || !Number.isSafeInteger(op.windowId) || op.windowId <= 0 ||
      op.windowId !== guard.hwnd || op.restoreWindow !== false) return false
  const hwnd = op.windowId
  if (n === 7 ? hwnd === continuationBusiness : n !== 2 && hwnd !== (n < 7 ? continuationBusiness : continuationExit)) return false

  const keys = ['requestId','tool','app','windowId','noScreenshot','restoreWindow']
  const image = n === 2 || n === 4 || n === 7
  if (op.noScreenshot !== !image) return false
  if (n !== 6 && n !== 9) {
    if (op.tool !== 'get_app_state' || Object.keys(op).some(k => !keys.includes(k))) return false
    if (n === 2) continuationBusiness = hwnd
    if (n === 7) continuationExit = hwnd
    return true
  }
  const e = op.element as Record<string, unknown>
  keys.push('element','mouse_button','click_count','windowBounds')
  return op.tool === 'click' && op.windowBounds === null && op.mouse_button === 'left' && op.click_count === 1 &&
    !!e && e.name === '放弃更改' && e.automationId === 'QApplication.discardChangesDialog.qt_msgbox_buttonbox.QPushButton' &&
    e.className === 'QPushButton' && e.isDisabled === false && Number.isSafeInteger(e.index) && Number(e.index) > 0 &&
    Array.isArray(e.actions) && e.actions.includes('Invoke') && JSON.stringify(e) === JSON.stringify(guard.element) &&
    Object.keys(op).every(k => keys.includes(k))
}

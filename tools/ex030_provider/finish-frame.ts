// 只给本轮专用提供方写入七帧；截图代次不能用作点击授权。
const finishPhases = ['control-image','business','finish','exit-image','exit','discard-exit']
let finishControl = 0, finishMain = 0, finishExit = 0

function finishFrame(op: Record<string, unknown>, guard: Record<string, unknown>, n: number): boolean {
  const phase = finishPhases[n-2]
  if (process.env.EX030_PROBE_ONLY || process.env.EX030_DISCARD !== 'finish' ||
      process.env.EX030_CHAIN || process.env.EX030_KEYS || process.env.EX030_SELECT || process.env.EX030_COMMIT ||
      !phase || guard.phase !== phase || op.requestId !== n || op.app !== 'pid:'+guard.target ||
      typeof op.windowId !== 'number' || !Number.isSafeInteger(op.windowId) || op.windowId <= 0 ||
      typeof guard.main !== 'number' || !Number.isSafeInteger(guard.main) || guard.main <= 0 ||
      op.windowId !== guard.hwnd || op.windowId === guard.main || op.restoreWindow !== false) return false
  const hwnd = op.windowId
  if (n !== 2 && (guard.main !== finishMain ||
      (n === 5 ? hwnd === finishControl : hwnd !== (n < 5 ? finishControl : finishExit)))) return false

  const keys = ['requestId','tool','app','windowId','noScreenshot','restoreWindow']
  if (op.noScreenshot !== (n !== 2 && n !== 5)) return false
  if (n !== 4 && n !== 7) {
    if (op.tool !== 'get_app_state' || Object.keys(op).some(k => !keys.includes(k))) return false
    if (n === 2) { finishControl = hwnd; finishMain = guard.main }
    if (n === 5) finishExit = hwnd
    return true
  }
  const e = op.element as Record<string, unknown>
  keys.push('element','mouse_button','click_count','windowBounds')
  const name = n === 4 ? '正常收尾' : '放弃更改'
  const path = n === 4 ? 'QApplication.finishControl.QPushButton' :
    'QApplication.discardChangesDialog.qt_msgbox_buttonbox.QPushButton'
  return op.tool === 'click' && op.windowBounds === null && op.mouse_button === 'left' && op.click_count === 1 &&
    !!e && e.name === name && e.automationId === path && e.className === 'QPushButton' && e.isDisabled === false &&
    Number.isSafeInteger(e.index) && Number(e.index) > 0 && Array.isArray(e.actions) && e.actions.includes('Invoke') &&
    JSON.stringify(e) === JSON.stringify(guard.element) && Object.keys(op).every(k => keys.includes(k))
}

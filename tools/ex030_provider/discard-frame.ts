
// 两个放弃框同名。帧号、阶段、原框与完整当代按钮必须一起匹配。
function discardFrame(op: Record<string, unknown>, guard: Record<string, unknown>, n: number): boolean {
  const keys = ['requestId','tool','app','windowId','noScreenshot','restoreWindow']
  if (process.env.EX030_PROBE_ONLY || process.env.EX030_DISCARD !== 'two-dialogs' ||
      process.env.EX030_CHAIN || process.env.EX030_KEYS || process.env.EX030_SELECT || process.env.EX030_COMMIT ||
      !Number.isSafeInteger(op.windowId) || Number(op.windowId) <= 0 || op.windowId !== guard.hwnd ||
      op.requestId !== n || op.app !== 'pid:'+guard.target || op.noScreenshot !== true || op.restoreWindow !== false ||
      n < 2 || n > 5 || guard.phase !== ['business','discard-original','exit','discard-exit'][n-2]) return false
  if (n === 2 || n === 4) return op.tool === 'get_app_state' && Object.keys(op).every(k => keys.includes(k))
  const e = op.element as Record<string, unknown>
  keys.push('element','mouse_button','click_count','windowBounds')
  return op.tool === 'click' && op.windowBounds === null && op.mouse_button === 'left' && op.click_count === 1 &&
    !!e && e.name === '放弃更改' && e.automationId === 'QApplication.discardChangesDialog.qt_msgbox_buttonbox.QPushButton' &&
    e.className === 'QPushButton' && e.isDisabled === false && Number.isSafeInteger(e.index) && Number(e.index) > 0 &&
    Array.isArray(e.actions) && e.actions.includes('Invoke') && JSON.stringify(e) === JSON.stringify(guard.element) &&
    Object.keys(op).every(k => keys.includes(k))
}


// 仅接受本批原框的整树、随后唯一的“移动”语义点击；不允许坐标和修改键。
function commitFrame(op: Record<string, unknown>, guard: Record<string, unknown>, n: number): boolean {
  const keys = ['requestId','tool','app','windowId','noScreenshot','restoreWindow']
  if (process.env.EX030_PROBE_ONLY || process.env.EX030_COMMIT !== 'move-once' ||
      process.env.EX030_KEYS || process.env.EX030_SELECT || !Number.isSafeInteger(op.windowId) ||
      Number(op.windowId) <= 0 || op.windowId !== guard.hwnd || op.requestId !== n ||
      op.app !== 'pid:'+guard.target || op.noScreenshot !== true || op.restoreWindow !== false) return false
  if (n === 2 && guard.phase === 'values' && op.tool === 'get_app_state') {
    return Object.keys(op).every(k => keys.includes(k))
  }
  const e = op.element as Record<string, unknown>
  keys.push('element','mouse_button','click_count','windowBounds')
  return n === 3 && guard.phase === 'commit' && op.tool === 'click' && op.windowBounds === null &&
    op.mouse_button === 'left' && op.click_count === 1 && !!e && e.name === '移动' &&
    e.automationId === 'QApplication.moveTrackDialog.QDialogButtonBox.QPushButton' &&
    e.className === 'QPushButton' && e.isDisabled === false && Number.isSafeInteger(e.index) &&
    Number(e.index) > 0 && Array.isArray(e.actions) && e.actions.includes('Invoke') &&
    JSON.stringify(e) === JSON.stringify(guard.element) && Object.keys(op).every(k => keys.includes(k))
}

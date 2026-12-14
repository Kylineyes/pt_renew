
// 只接受指定探针的一次初始整窗和一次精确左击。窗口、进程和代次另由常驻通道核对。
function selectionFrame(op: Record<string, unknown>, guard: Record<string, unknown>, frame: number): boolean {
  const keys = ['requestId','tool','app','windowId','noScreenshot','restoreWindow']
  if (process.env.EX030_PROBE_ONLY || process.env.EX030_SELECT !== 'select-ft-once' ||
      !Number.isSafeInteger(op.windowId) || Number(op.windowId) <= 0 || op.requestId !== frame ||
      op.app !== 'pid:'+guard.target || op.windowId !== guard.hwnd ||
      op.noScreenshot !== true || op.restoreWindow !== false) return false
  if (frame === 2 && op.tool === 'get_app_state' && guard.phase === 'initial') {
    return Object.keys(op).every(k => keys.includes(k))
  }
  if (frame !== 3 || op.tool !== 'click' || guard.phase !== 'select') return false
  keys.push('x','y','mouse_button','click_count','windowBounds')
  return Object.keys(op).every(k => keys.includes(k)) && op.mouse_button === 'left' && op.click_count === 1 &&
    op.windowBounds === null && Number.isSafeInteger(op.x) && Number.isSafeInteger(op.y) &&
    Number(op.x) > 0 && Number(op.y) > 0 && op.x === guard.x && op.y === guard.y
}

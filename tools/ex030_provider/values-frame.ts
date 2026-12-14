
// 数值专用：偶数帧独立读窗；写值只接受本次读数中逐项核对过的完整元素。
function keyFrame(op: Record<string, unknown>, guard: Record<string, unknown>, n: number): boolean {
  if (process.env.EX030_KEYS !== 'values' || process.env.EX030_PROBE_ONLY || process.env.EX030_SELECT ||
      !Number.isSafeInteger(op.windowId) || Number(op.windowId) <= 0 || op.requestId !== n ||
      op.app !== 'pid:'+guard.target || op.windowId !== guard.hwnd || op.noScreenshot !== true ||
      op.restoreWindow !== false) return false
  const fields = ['requestId','tool','app','windowId','noScreenshot','restoreWindow']
  if ([2,4,6,8,10].includes(n)) {
    return op.tool === 'get_app_state' && Object.keys(op).every(k => fields.includes(k))
  }
  if (op.windowBounds !== null) return false
  fields.push('windowBounds')
  if (n === 7 || n === 11) {
    const value = n === 7 ? '20' : '15'
    const element = op.element as Record<string, unknown>
    fields.push('element','value')
    return op.tool === 'set_value' && op.value === value && guard.value === value && !!element &&
           element.automationId === 'QApplication.moveTrackDialog.moveDelta'+(n === 7 ? 'X' : 'Y') &&
           element.className === 'QLineEdit' && element.value === '0' && element.isDisabled === false &&
           Number.isSafeInteger(element.index) && Number(element.index) > 0 &&
           JSON.stringify(element) === JSON.stringify(guard.element) && Object.keys(op).every(k => fields.includes(k))
  }
  const key = n === 3 ? 'm' : n === 5 ? 't' : n === 9 ? 'tab' : null
  fields.push('key')
  return key !== null && op.tool === 'press_key' && op.key === key && guard.key === key &&
         Object.keys(op).every(k => fields.includes(k))
}

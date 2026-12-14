
// 侧车只允许本代七次整窗查询和对应的单次动作。没有混用单项模式的入口。
function chainFrame(op: Record<string, unknown>, guard: Record<string, unknown>, n: number): boolean {
  if (process.env.EX030_CHAIN !== 'move-seven' || process.env.EX030_PROBE_ONLY || process.env.EX030_SELECT ||
      process.env.EX030_KEYS || process.env.EX030_COMMIT || !Number.isSafeInteger(op.windowId) ||
      Number(op.windowId) <= 0 || op.windowId !== guard.hwnd || op.requestId !== n || n < 2 || n > 15 ||
      op.app !== 'pid:'+guard.target || op.noScreenshot !== true || op.restoreWindow !== false) return false
  const base = ['requestId','tool','app','windowId','noScreenshot','restoreWindow']
  const exact = (...extra: string[]) => Object.keys(op).sort().join() === [...base,...extra].sort().join()
  if (n % 2 === 0) return op.tool === 'get_app_state' && exact()
  if (op.windowBounds !== null) return false
  base.push('windowBounds')
  const key = n === 5 ? 'm' : n === 7 ? 't' : n === 11 ? 'tab' : null
  if (key) return exact('key') && op.tool === 'press_key' && op.key === key && guard.key === key
  const click = op.tool === 'click' && op.mouse_button === 'left' && op.click_count === 1
  if (n === 3) return click && exact('mouse_button','click_count','x','y') && op.x === guard.x && op.y === guard.y &&
    [op.x,op.y].every(v => Number.isSafeInteger(v) && Number(v) > 0)
  const e = op.element as Record<string, unknown>
  if (!e || !Number.isSafeInteger(e.index) || Number(e.index) <= 0 || e.isDisabled !== false ||
      JSON.stringify(e) !== JSON.stringify(guard.element)) return false
  if (n === 15) return click && exact('mouse_button','click_count','element') && e.name === '移动' &&
    e.automationId === 'QApplication.moveTrackDialog.QDialogButtonBox.QPushButton' &&
    e.className === 'QPushButton' && Array.isArray(e.actions) && e.actions.includes('Invoke')
  const value = n === 9 ? '20' : '15'
  return (n === 9 || n === 13) && exact('element','value') && op.tool === 'set_value' &&
    op.value === value && guard.value === value && e.value === '0' && e.className === 'QLineEdit' &&
    e.automationId === 'QApplication.moveTrackDialog.moveDelta'+(n === 9 ? 'X' : 'Y')
}

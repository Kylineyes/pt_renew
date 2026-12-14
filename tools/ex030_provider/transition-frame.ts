// 同通道十二帧；四张原图和授权整树都不能代替点击前整树。
const transitionPhases = ['before-image','authorize','after-image','business','discard-original',
  'control-image','control','finish','exit-image','exit','discard-exit']
let transitionMain = 0, transitionControl = 0, transitionFirst = 0, transitionExit = 0

function transitionFrame(op: Record<string, unknown>, guard: Record<string, unknown>, n: number): boolean {
  const phase = transitionPhases[n-2]
  if (process.env.EX030_PROBE_ONLY || process.env.EX030_DISCARD !== 'transition' ||
      process.env.EX030_CHAIN || process.env.EX030_KEYS || process.env.EX030_SELECT || process.env.EX030_COMMIT ||
      !phase || guard.phase !== phase || guard.frame !== n || op.requestId !== n ||
      typeof guard.target !== 'string' || !/^[1-9][0-9]{0,8}$/.test(guard.target) ||
      guard.target !== process.env.EX030_TARGET_PID || op.app !== 'pid:'+guard.target ||
      typeof guard.provider !== 'number' || !Number.isSafeInteger(guard.provider) || guard.provider <= 0 ||
      typeof guard.sidecar !== 'number' || !Number.isSafeInteger(guard.sidecar) || guard.sidecar <= 0 ||
      typeof op.windowId !== 'number' || !Number.isSafeInteger(op.windowId) || op.windowId <= 0 ||
      typeof guard.main !== 'number' || !Number.isSafeInteger(guard.main) || guard.main <= 0 ||
      typeof guard.control !== 'number' || !Number.isSafeInteger(guard.control) || guard.control <= 0 ||
      op.windowId !== guard.hwnd || guard.main === guard.control || op.windowId === guard.main ||
      op.restoreWindow !== false) return false
  const hwnd = op.windowId
  if (n !== 2 && (guard.main !== transitionMain || guard.control !== transitionControl)) return false
  if (n < 7 ? hwnd === guard.control || (n !== 2 && hwnd !== transitionFirst) :
      n < 10 ? hwnd !== transitionControl :
      hwnd === transitionFirst || hwnd === transitionControl || (n !== 10 && hwnd !== transitionExit)) return false

  const keys = ['requestId','tool','app','windowId','noScreenshot','restoreWindow']
  const guardKeys = ['phase','frame','target','hwnd','main','control','provider','sidecar']
  const click = n === 6 || n === 9 || n === 12, image = n === 2 || n === 4 || n === 7 || n === 10
  if (click) guardKeys.push('element')
  if (op.noScreenshot !== !image || Object.keys(guard).length !== guardKeys.length ||
      !Object.keys(guard).every(k => guardKeys.includes(k))) return false
  if (!click) {
    if (op.tool !== 'get_app_state' || Object.keys(op).length !== keys.length ||
        !Object.keys(op).every(k => keys.includes(k))) return false
    if (n === 2) { transitionFirst = hwnd; transitionMain = guard.main; transitionControl = guard.control }
    if (n === 10) transitionExit = hwnd
    return true
  }
  const e = op.element as Record<string, unknown>
  keys.push('element','mouse_button','click_count','windowBounds')
  const name = n === 9 ? '正常收尾' : '放弃更改'
  const path = n === 9 ? 'QApplication.finishControl.QPushButton' :
    'QApplication.discardChangesDialog.qt_msgbox_buttonbox.QPushButton'
  return op.tool === 'click' && op.windowBounds === null && op.mouse_button === 'left' && op.click_count === 1 &&
    !!e && e.name === name && e.automationId === path && e.className === 'QPushButton' && e.isDisabled === false &&
    Number.isSafeInteger(e.index) && Number(e.index) > 0 && Array.isArray(e.actions) && e.actions.includes('Invoke') &&
    Array.isArray(e.runtimeId) && e.runtimeId.length > 0 && e.runtimeId.every(Number.isInteger) &&
    JSON.stringify(e) === JSON.stringify(guard.element) && Object.keys(op).length === keys.length &&
    Object.keys(op).every(k => keys.includes(k))
}

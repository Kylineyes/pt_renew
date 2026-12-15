// 不对来自原进程的帧号做平移。帧的窗口归属、取图意图和动作种类只来自同一张表。
function h2Sequence() {
  const windows = new Map<string, number>()
  let next = 1, provider = 0, sidecar = 0, target = '', birth = ''
  return (op: Record<string, unknown>, guard: Record<string, unknown>, n: number) => {
    const expected = next
    if (expected < 1) { next = -2; return false }
    next = -1 // 任一拒绝、抛错或重入都使本序列不可再次使用。
    const step = h2Frames[n-1]
    if (!step || expected !== n || op.requestId !== n) return false
    if (n === 1) {
      if (op.tool !== 'handshake' || Object.keys(op).length !== 2 || Object.keys(guard).length !== 0 || next !== -1) return false
      next = 2
      return true
    }
    if (!h2Mode() || !h2Integer(guard.provider) || !h2Integer(guard.sidecar) ||
        guard.target !== process.env.EX030_TARGET_PID || guard.birth !== process.env.EX030_TARGET_BIRTH ||
        op.app !== 'pid:'+guard.target || guard.frame !== n || guard.phase !== step.label ||
        !h2Integer(op.windowId) || op.windowId !== guard.hwnd || op.restoreWindow !== false ||
        op.noScreenshot !== !step.image || op.tool !== step.tool) return false
    if (n === 2) {
      provider = guard.provider; sidecar = guard.sidecar; target = String(guard.target); birth = String(guard.birth)
    }
    if (guard.provider !== provider || guard.sidecar !== sidecar || guard.target !== target || guard.birth !== birth) return false
    const hwnd = op.windowId
    if (!windows.has(step.role)) {
      if ([...windows.values()].includes(hwnd)) return false
      windows.set(step.role,hwnd)
    }
    if (windows.get(step.role) !== hwnd || guard.main !== windows.get('main') ||
        guard.control !== (windows.get('panel') ?? 0)) return false
    const opKeys = ['tool','requestId','windowId','app','noScreenshot','restoreWindow']
    const guardKeys = ['target','birth','provider','sidecar','phase','frame','main','control','hwnd']
    if (step.tool !== 'get_app_state') {
      opKeys.push('windowBounds')
      if (op.windowBounds !== null) return false
      if (step.tool === 'press_key') {
        opKeys.push('key'); guardKeys.push('key')
        if (op.key !== step.argument || op.key !== guard.key) return false
      } else {
        if (step.tool === 'click') {
          opKeys.push('mouse_button','click_count')
          if (op.mouse_button !== 'left' || op.click_count !== 1) return false
        }
        if (n === 3) {
          opKeys.push('x','y'); guardKeys.push('x','y')
          if (!h2Integer(op.x) || !h2Integer(op.y) || op.x !== guard.x || op.y !== guard.y) return false
        } else {
          opKeys.push('element'); guardKeys.push('element')
          const e = op.element as Record<string, unknown>
          if (!e || JSON.stringify(e) !== JSON.stringify(guard.element) || !h2Integer(e.index) ||
              !Array.isArray(e.runtimeId) || !e.runtimeId.length || !e.runtimeId.every(Number.isInteger) ||
              e.automationId !== step.path || e.isDisabled !== false) return false
          if (step.tool === 'set_value') {
            opKeys.push('value'); guardKeys.push('value')
            if (op.value !== step.argument || op.value !== guard.value || e.value !== '0' || e.className !== 'QLineEdit' ||
                !Array.isArray(e.actions) || !e.actions.includes('SetValue')) return false
          } else if (e.name !== step.argument || e.className !== 'QPushButton' ||
                     !Array.isArray(e.actions) || !e.actions.includes('Invoke')) return false
        }
      }
    }
    const exact = (obj: Record<string, unknown>, keys: string[]) =>
      Object.keys(obj).length === keys.length && Object.keys(obj).every(k => keys.includes(k))
    if (!exact(op,opKeys) || !exact(guard,guardKeys) || next !== -1) return false
    next = n+1
    return true
  }
}
const h2Frame = h2Sequence()

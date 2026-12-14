"""单独生成只针对本批探针的首选候选。绝不发布选线许可或启动桌面校准。"""
from build import HERE, ROOT, TARGET, TARGET_SHA, checked, replace_once

PROBE = ROOT/'build/ex030-selection/probe.exe'
PROBE_SHA = '5285f30623e94bb18f7301b1f98baa1234cf21c7a7879c7e07901fd56a343721'


def variant(script,*,projected=False):
    checked(PROBE,PROBE_SHA)
    s = script.decode('utf-8-sig').replace('\r\n','\n')
    s = replace_once(s, str(TARGET).replace("'", "''"), str(PROBE).replace("'", "''"))
    s = replace_once(s, TARGET_SHA, PROBE_SHA)
    anchor = 'public sealed class Ex030Node {'
    if projected:
        anchor = 'public sealed partial class Ex030Node {\n    // 仅声明上游'
    s = replace_once(s, anchor, (HERE/'Foreground.cs').read_text('utf-8')+'\n'+anchor)
    anchor = 'function Invoke-OrcaOperation($Operation) {'
    s = replace_once(s, anchor, (HERE/'selection.ps1').read_text('utf-8')+'\n'+anchor+'''
    if ($Operation.tool -ceq 'click') { return Invoke-Selection $Operation }
    $script:lastRead = $null''')
    s = replace_once(s, '    $caps.supports.windows.list = $false', '''    $caps.supports.actions.click = ($env:EX030_SELECT -ceq 'select-ft-once')
    $caps.supports.windows.list = $false''')
    expr = 'New-OrcaSnapshot $Operation.app $screenshotRequest $Operation.windowId $Operation.windowIndex ([bool]$Operation.restoreWindow) $Operation.root'
    s = replace_once(s, '        return [pscustomobject]@{ ok = $true; snapshot = '+expr+' }',
                     '        $script:readStart = [Diagnostics.Stopwatch]::GetTimestamp()\n'
                     '        $script:lastRead = '+expr+'\n        return [pscustomobject]@{ ok = $true; snapshot = $script:lastRead }')
    s = guard_mouse(s)
    # 此构建没有单次文件请求通道；原通用点击的拒绝逻辑未变。
    anchor = 'if ($Serve) {\n    '+('$null = [Ex030Node]::NewRequest()' if projected else 'Invoke-OrcaServeLoop')
    s = replace_once(s, anchor, "if (!$Serve) { throw '只允许常驻桥' }\n"+anchor)
    if projected:
        # 无窗资格版绝不接受读窗或点击，即使有人误设了选线变量。
        s = replace_once(s,"    if ($Operation.tool -ceq 'click')", '''    if ($env:EX030_PROBE_ONLY -and $Operation.tool -cne 'handshake') { throw '仅允许握手' }
    if ($Operation.tool -ceq 'click')''')
        s = replace_once(s,"($env:EX030_SELECT -ceq 'select-ft-once')",
                         "(!$env:EX030_PROBE_ONLY -and $env:EX030_SELECT -ceq 'select-ft-once')")
        s = replace_once(s,'    $script:selectionUsed = $true', '''    $script:selectionUsed = $true
    if ($op.requestId -ne 3) { throw '非第三帧选线' }''')
    return s.encode('utf-8-sig')


def guard_mouse(s):
    # 仍然由原提供方发送。光标定位失败或在点击前任何条件变化均不得按下。
    s = replace_once(s, '[void][OrcaDesktopWin32]::SetCursorPos($ScreenX, $ScreenY)',
                     "if (![OrcaDesktopWin32]::SetCursorPos($ScreenX, $ScreenY)) { throw '无法定位选线点' }")
    anchor = '            [OrcaDesktopWin32]::mouse_event($down, 0, 0, 0, [UIntPtr]::Zero)'
    s = replace_once(s, anchor, '''            if (![Ex030Foreground]::Check($h,$target.Id,$thread,$ScreenX,$ScreenY,$start,$tick,$true)) {
                throw '移动指针后不再满足选线条件'
            }
'''+anchor)
    return s


if __name__ == '__main__':
    from pipe_overlay import emit
    emit(True)

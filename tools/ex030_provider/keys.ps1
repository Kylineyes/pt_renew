# 每个按键只接受上一次完整只读回执。拒绝后不再受理后续键。
$script:keyStep = 0
$script:lastRead = $null
$script:mainHandle = [IntPtr]::Zero

function Assert-KeyRequest($op,$s) {
    $i = $script:keyStep
    $script:keyStep = -1
    if ($i -lt 0 -or $i -ge 3 -or !$s -or $env:EX030_PROBE_ONLY -or $env:EX030_KEYS -cne 'm-t-tab' -or
        $op.tool -cne 'press_key' -or $op.key -cne @('m','t','tab')[$i] -or $op.key -isnot [string] -or
        $op.requestId -ne 3+2*$i -or $op.app -cne ('pid:'+$s.app.pid) -or
        $op.app -cne ('pid:'+$env:EX030_TARGET_PID) -or $op.windowId -ne $s.windowId -or
        $op.noScreenshot -isnot [bool] -or !$op.noScreenshot -or $op.restoreWindow -isnot [bool] -or
        $op.restoreWindow -or $null -ne $op.windowBounds -or $s.truncation.truncated -ne $false) { throw '按键阶段或快照变化' }
    foreach ($name in @('requestId','windowId')) {
        if (($op.$name -isnot [int] -and $op.$name -isnot [long]) -or $op.$name -le 0) { throw '按键标识非法' }
    }
    foreach ($p in $op.PSObject.Properties) {
        if ($p.Name -cnotin @('tool','key','requestId','app','windowId','noScreenshot','restoreWindow','windowBounds')) {
            throw '拒绝额外参数'
        }
    }
    $i
}

function Invoke-CalibrationKey($op) {
    $s = $script:lastRead
    $script:lastRead = $null
    $i = Assert-KeyRequest $op $s
    $target = Get-CalibrationProcess $op.app
    Assert-OrcaInputAllowed $target
    $h = Resolve-OrcaTargetWindow $target $op.windowId $null
    Assert-OrcaKeyboardFocus $h $op $null $target
    $key = $op.key
    $dir = [IO.Path]::GetDirectoryName($PSScriptRoot)
    if ($dir -cne $env:EX030_ROOT) { throw '目录变化' }
    $used = [IO.Path]::Combine($dir,$key+'-key.used')
    [IO.File]::Move([IO.Path]::Combine($dir,$key+'-key.once'),$used)
    $line = [IO.File]::ReadAllText($used)
    $prefix = "${key}:$($s.snapshotId):$($target.Id):$($env:EX030_TARGET_BIRTH):$($op.windowId):"
    if (!$line.StartsWith($prefix,[StringComparison]::Ordinal) -or
        $line.Substring($prefix.Length) -cnotmatch '^([1-9][0-9]{0,9}):([1-9][0-9]{0,17}):([0-9]{1,10})\z') { throw '许可与快照不符' }
    $thread = [uint32]$Matches[1]; $start = [long]$Matches[2]; $tick = [uint32]$Matches[3]
    if ($start -gt $script:readStart) { throw '不允许重置起点' }
    if ($i -eq 0) { $script:mainHandle = $h }
    $popup = [IntPtr]::Zero
    $focusId = 'QApplication.mainWindow.boardCanvas'
    if ($i -eq 1) {
        $path = 'QApplication.mainWindow.QMenuBar.QAction.menu.M'
        $pop = @($s.elements | Where-Object { $_.automationId -ceq $path })
        $item = @($s.elements | Where-Object { $_.automationId -ceq ($path+'.move.track') })
        if ($pop.Count -ne 1 -or $item.Count -ne 1 -or $item[0].isDisabled -or !$item[0].frame) { throw '非活动移动菜单' }
        $popup = [IntPtr][long]$pop[0].nativeWindowHandle
    } elseif ($i -eq 2) { $focusId = 'QApplication.moveTrackDialog.moveDeltaX' }
    $focus = [Windows.Automation.AutomationElement]::FocusedElement
    $old = @($s.elements | Where-Object { $_.automationId -ceq $focusId })
    if ($old.Count -ne 1 -or $focus.Current.ProcessId -ne $target.Id -or !$focus.Current.IsEnabled -or
        $focus.Current.AutomationId -cne $focusId -or !(Test-OrcaSameRuntimeId $focus.GetRuntimeId() $old[0].runtimeId)) {
        throw '按键前 UIA 焦点变化'
    }
    Send-OrcaKey $h $key
    [IO.File]::WriteAllText([IO.Path]::Combine($dir,'trace',$key+'-key.qpc'),$script:issued.ToString())
    $script:afterT = $key -ceq 't'
    if ($script:afterT) {
        # 只等 T 触发的嵌套模态循环把前景交给本进程；不激活，不重发，也不改原请求时钟。
        $until = $script:issued + [Diagnostics.Stopwatch]::Frequency
        while ([OrcaDesktopWin32]::GetForegroundWindow() -eq $h -and [Diagnostics.Stopwatch]::GetTimestamp() -lt $until) {
            Start-Sleep -Milliseconds 5
        }
        $null = [Ex030KeyGuard]::OwnedDialog($h,$target.Id)
    }
    try { $after = New-OrcaSnapshot $op.app $null $op.windowId $null }
    finally { $script:afterT = $false }
    if ($after.windowId -ne $s.windowId -or $after.app.pid -ne $target.Id -or !$after.snapshotId -or
        $after.snapshotId -eq $s.snapshotId -or $after.truncation.truncated) { throw '没有原窗新回执' }
    $script:keyStep = $i+1
    [pscustomobject]@{ok=$true; snapshot=$after; action=[pscustomobject]@{
        path='synthetic'; actionName='pressKey'; fallbackReason=$null; delivery='foreground'
        verification=[pscustomobject]@{state='unverified';reason='synthetic_input'}
    }}
}

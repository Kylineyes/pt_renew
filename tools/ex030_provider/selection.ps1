# 独立构建的唯一选线动作，普通坐标点击仍不可用。许可只能由另行核准的持有者发布。
$script:selectionUsed = $false
$script:lastRead = $null

function Get-SelectionPoint($snapshot) {
    $root = 'QApplication.mainWindow'
    $canvas = @($snapshot.elements | Where-Object { $_.automationId -ceq "$root.boardCanvas" })
    $panel = @($snapshot.elements | Where-Object { $_.automationId -ceq "$root.selectionDock.selectionText" })
    if ($snapshot.coordinateSpace -cne 'window' -or $snapshot.truncation.truncated -ne $false -or
        $canvas.Count -ne 1 -or $canvas[0].isDisabled -ne $false -or $panel.Count -ne 1 -or
        $panel[0].value -cnotmatch '^尚未选择图元。\r?\n' -or $snapshot.windowTitle -cne 'A.PCB · 工作副本 · 可另存为 · PT Renew') {
        throw '初始画布、选择状态或窗口不符'
    }
    $rect = $canvas[0].frame
    $bounds = $snapshot.windowBounds
    foreach ($v in @($rect.x,$rect.y,$rect.width,$rect.height,$bounds.x,$bounds.y,$bounds.width,$bounds.height)) {
        if ($null -eq $v -or $v -ne [int]$v) { throw '矩形不是物理整数坐标' }
    }
    if ($rect.x -lt 0 -or $rect.y -lt 0 -or $rect.width -lt 360 -or $rect.height -lt 280 -or
        $rect.x+$rect.width -gt $bounds.width -or $rect.y+$rect.height -gt $bounds.height) { throw '画布越界' }
    $scale = [Math]::Min(($rect.width-80)/911.0,($rect.height-100)/535.0)
    # 先取画布局部整点再加偏移，避免半整数舍入规则因窗口位移而改变。
    [pscustomobject]@{
        x = $rect.x + [Math]::Round([Math]::Floor(($rect.width-1)/2)+299.5*$scale)
        y = $rect.y + [Math]::Round([Math]::Floor(($rect.height-1)/2)+162.5*$scale)
        canvas = $canvas[0]
    }
}

function Assert-SelectionRequest($op,$snapshot) {
    if ($script:selectionUsed) { throw '选线已消费' }
    $script:selectionUsed = $true
    if ($env:EX030_SELECT -cne 'select-ft-once' -or $null -eq $snapshot -or $op.tool -cne 'click' -or
        $op.app -isnot [string] -or $op.app -cne ('pid:'+$env:EX030_TARGET_PID) -or $op.app -cne ('pid:'+$snapshot.app.pid) -or
        $op.windowId -ne $snapshot.windowId -or $op.windowId -le 0 -or
        $op.restoreWindow -isnot [bool] -or $op.restoreWindow -or $op.noScreenshot -isnot [bool] -or !$op.noScreenshot -or
        $null -ne $op.windowBounds -or $null -ne $op.element -or $null -ne $op.fromElement -or $null -ne $op.toElement -or
        ($null -ne $op.mouse_button -and $op.mouse_button -cne 'left') -or $op.click_count -ne 1) { throw '拒绝非专用选线动作' }
    foreach ($field in @('requestId','windowId','x','y','click_count')) {
        if ($op.$field -isnot [int] -and $op.$field -isnot [long]) { throw '动作需要整数' }
    }
    foreach ($p in $op.PSObject.Properties) {
        if ($p.Name -cnotin @('requestId','tool','app','windowId','restoreWindow','noScreenshot','x','y','click_count',
            'mouse_button','element','fromElement','toElement','windowBounds')) { throw '选线不接受额外参数' }
    }
    $point = Get-SelectionPoint $snapshot
    if ($op.x -ne $point.x -or $op.y -ne $point.y) { throw '非唯一命中点' }
    $point
}

function Assert-SelectedTrack($s,$after) {
    if (!$after.snapshotId -or $after.windowId -ne $s.windowId -or $after.app.pid -ne $s.app.pid -or
        $after.windowTitle -cne $s.windowTitle -or $after.truncation.truncated -ne $false -or
        $after.snapshotId -eq $s.snapshotId) { throw '无同窗新回执' }
    $panel = @($after.elements | Where-Object { $_.automationId -ceq 'QApplication.mainWindow.selectionDock.selectionText' })
    if ($panel.Count -ne 1) { throw '属性面板不唯一' }
    # 固定 A 上第二条 FT 的完整只读文本，来源为独立批量树 main-batch.raw。
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        $hash = [BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($panel[0].value))).Replace('-', '')
    } finally { $sha.Dispose() }
    if ($hash -ine '49b7574f3e73d8916850308688f21fa535a88339da705af134e163d7dbb8622e') { throw '非目标自由走线' }
}

function Read-SelectionGrant($line,$prefix,[long]$readStart) {
    if (!$line.StartsWith($prefix,[StringComparison]::Ordinal) -or
        $line.Substring($prefix.Length) -cnotmatch '^([1-9][0-9]{0,9}):([1-9][0-9]{0,17}):([0-9]{1,10})\z') { throw '许可未绑定本次快照' }
    $thread = [uint32]$Matches[1]; $start = [long]$Matches[2]; $tick = [uint32]$Matches[3]
    if ($start -gt $readStart -or ![Ex030Foreground]::Fresh($start,[Diagnostics.Stopwatch]::GetTimestamp())) {
        throw '许可过期或重置了取样起点'
    }
    [pscustomobject]@{thread=$thread;start=$start;tick=$tick}
}

function Invoke-Selection($op) {
    $s = $script:lastRead
    $script:lastRead = $null
    $point = Assert-SelectionRequest $op $s
    $h = [IntPtr][long]$op.windowId
    $target = Get-CalibrationProcess $op.app
    Assert-OrcaInputAllowed $target
    if ($target.MainWindowHandle -ne $h -or (Resolve-OrcaTargetWindow $target $op.windowId $null) -ne $h) { throw '主窗变化' }
    # 原持有者在两个完整读数和业务核对后，按同一首次守卫的 QPC 起点独占发布。
    $dir = [IO.Path]::GetDirectoryName($PSScriptRoot)
    if ($dir -cne $env:EX030_ROOT) { throw '非本轮根目录' }
    $grant = [IO.Path]::Combine($dir,'select.once')
    $used = [IO.Path]::Combine($dir,'select.used')
    [IO.File]::Move($grant,$used)
    $line = [IO.File]::ReadAllText($used)
    $prefix = "select-ft-once:$($s.snapshotId):$($target.Id):$($env:EX030_TARGET_BIRTH):$($op.windowId):$($op.x):$($op.y):"
    $proof = Read-SelectionGrant $line $prefix $script:readStart
    $thread = $proof.thread; $start = $proof.start; $tick = $proof.tick
    if ([OrcaDesktopWin32]::GetForegroundWindow() -ne $h) { throw '已不在前景' }
    $root = Get-OrcaRootElement $target $h
    $frame = Get-OrcaWindowFrame $h $root
    $focus = [Windows.Automation.AutomationElement]::FocusedElement
    $r = $focus.Current.BoundingRectangle
    $old = $point.canvas.frame
    if ($root.Current.AutomationId -cne 'QApplication.mainWindow' -or $focus.Current.ProcessId -ne $target.Id -or
        $focus.Current.AutomationId -cne $point.canvas.automationId -or !$focus.Current.IsEnabled -or
        !(Test-OrcaSameRuntimeId $focus.GetRuntimeId() $point.canvas.runtimeId) -or
        $frame.x -ne $s.windowBounds.x -or $frame.y -ne $s.windowBounds.y -or
        $frame.width -ne $s.windowBounds.width -or $frame.height -ne $s.windowBounds.height -or
        $r.X -ne ($frame.x+$old.x) -or $r.Y -ne ($frame.y+$old.y) -or
        $r.Width -ne $old.width -or $r.Height -ne $old.height) { throw '焦点或布局改变' }
    $screen = Get-OrcaPointerPoint $null $null $op.x $op.y 'x' 'y' $frame
    $cursor = Get-OrcaCursorPosition
    if (!$cursor -or ![Ex030Foreground]::Check($h,$target.Id,$thread,$screen.x,$screen.y,$start,$tick,$false)) {
        throw '前景、遮挡、输入或截止检查失败'
    }
    try {
        Send-OrcaMouseClick $screen.x $screen.y 'left' 1 ''
    } finally {
        $now = Get-OrcaCursorPosition
        if ($now -and $now.X -eq $screen.x -and $now.Y -eq $screen.y -and [OrcaDesktopWin32]::GetForegroundWindow() -eq $h) {
            Restore-OrcaCursorPosition $cursor
        }
    }
    $after = New-OrcaSnapshot $op.app $null $op.windowId $null
    Assert-SelectedTrack $s $after
    [pscustomobject]@{ok=$true; snapshot=$after; action=[pscustomobject]@{
        path='synthetic'; actionName=$null; fallbackReason='actionUnsupported'; delivery='foreground'
    }}
}

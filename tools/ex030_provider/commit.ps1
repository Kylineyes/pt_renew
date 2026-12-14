# 专用提交桥。取走前一代读数后只调用一次 Invoke，不使用上游的主窗回落或鼠标替代。
$script:commitStep = 0
$script:lastMove = $null

function Assert-CommitRequest($op,$s) {
    $step = $script:commitStep
    $script:commitStep = -1
    if ($step -ne 1 -or !$s -or $env:EX030_PROBE_ONLY -or $env:EX030_COMMIT -cne 'move-once' -or
        $env:EX030_KEYS -or $env:EX030_SELECT -or $op.tool -cne 'click' -or $op.requestId -ne 3 -or
        $op.app -cne ('pid:'+$s.app.pid) -or $op.app -cne ('pid:'+$env:EX030_TARGET_PID) -or
        $op.windowId -ne $s.windowId -or $op.noScreenshot -isnot [bool] -or !$op.noScreenshot -or
        $op.restoreWindow -isnot [bool] -or $op.restoreWindow -or $null -ne $op.windowBounds -or
        $op.mouse_button -cne 'left' -or $op.click_count -ne 1 -or $s.truncation.truncated -ne $false -or
        $s.elements.Count -ne 13 -or $s.windowTitle -cne '移动所选自由走线') { throw '移动请求不符' }
    $names = @($op.PSObject.Properties.Name | Sort-Object) -join ','
    if ($names -cne 'app,click_count,element,mouse_button,noScreenshot,requestId,restoreWindow,tool,windowBounds,windowId') {
        throw '点击参数变化'
    }
    foreach ($n in @('windowId','requestId','click_count')) {
        if (($op.$n -isnot [long] -and $op.$n -isnot [int]) -or $op.$n -le 0) { throw '点击标识变化' }
    }
    $path = 'QApplication.moveTrackDialog.QDialogButtonBox.QPushButton'
    $buttons = @($s.elements | Where-Object { $_.automationId -ceq $path })
    $move = @($buttons | Where-Object { $_.name -ceq '移动' })
    $cancel = @($buttons | Where-Object { $_.name -ceq '取消' })
    if ($buttons.Count -ne 2 -or $move.Count -ne 1 -or $cancel.Count -ne 1 -or
        $move[0].isDisabled -ne $false -or $move[0].className -cne 'QPushButton' -or
        'Invoke' -cnotin $move[0].actions -or !$move[0].runtimeId -or
        (ConvertTo-Json -InputObject $op.element -Depth 10 -Compress) -cne
        (ConvertTo-Json -InputObject $move[0] -Depth 10 -Compress)) { throw '不是当前唯一的移动按钮' }
}

function Invoke-Commit($op) {
    $s = $script:lastMove
    $script:lastMove = $null
    Assert-CommitRequest $op $s
    $target = Get-CalibrationProcess $op.app
    Assert-OrcaInputAllowed $target
    $h = Resolve-OrcaTargetWindow $target $op.windowId $null
    Assert-OrcaKeyboardFocus $h $op $null $target
    $dir = [IO.Path]::GetDirectoryName($PSScriptRoot)
    if ($dir -cne $env:EX030_ROOT) { throw '目录变化' }
    $used = [IO.Path]::Combine($dir,'commit.used')
    [IO.File]::Move([IO.Path]::Combine($dir,'commit.once'),$used)
    $line = [IO.File]::ReadAllText($used)
    $prefix = "commit:$($s.snapshotId):$($target.Id):$($env:EX030_TARGET_BIRTH):$($op.windowId):$($op.element.index):"
    if (!$line.StartsWith($prefix,[StringComparison]::Ordinal) -or
        $line.Substring($prefix.Length) -cnotmatch '^([1-9][0-9]{0,9}):([1-9][0-9]{0,9}):([1-9][0-9]{0,17}):([0-9]{1,10})\z') {
        throw '提交许可不符'
    }
    $main = [IntPtr][long]$Matches[1]; $thread = [uint32]$Matches[2]; $start = [long]$Matches[3]; $tick = [uint32]$Matches[4]
    if ($start -gt $script:readStart -or [Ex030KeyGuard]::OwnedDialog($main,$target.Id) -ne $h.ToInt32()) {
        throw '不能重置起点或替换窗口'
    }
    $root = Get-OrcaRootElement $target $h
    $button = Find-OrcaElement $root $op.element
    if (!$button -or $button.Current.ProcessId -ne $target.Id -or !$button.Current.IsEnabled -or
        $button.Current.IsOffscreen -or $button.Current.Name -cne '移动' -or $button.Current.ClassName -cne 'QPushButton' -or
        $button.Current.AutomationId -cne $op.element.automationId -or $button.Current.IsPassword) { throw '原移动按钮失效' }
    $pattern = $button.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern)
    foreach ($axis in 'X','Y') {
        $path = 'QApplication.moveTrackDialog.moveDelta'+$axis
        $old = @($s.elements | Where-Object { $_.automationId -ceq $path })
        if ($old.Count -ne 1) { throw '位移字段不唯一' }
        $field = Find-OrcaElement $root $old[0]
        $value = if ($axis -ceq 'X') { '20' } else { '15' }
        if (!$field -or $field.Current.ProcessId -ne $target.Id -or $field.Current.AutomationId -cne $path -or
            $field.Current.IsPassword -or !$field.Current.IsEnabled -or $field.Current.ClassName -cne 'QLineEdit' -or
            $old[0].value -cne $value -or $field.GetCurrentPattern([Windows.Automation.ValuePattern]::Pattern).Current.Value -cne $value) {
            throw '提交前字段改变'
        }
    }
    $focus = [Windows.Automation.AutomationElement]::FocusedElement
    if ($focus.Current.ProcessId -ne $target.Id -or $focus.Current.AutomationId -cne 'QApplication.moveTrackDialog.moveDeltaY' -or
        !(Test-OrcaSameRuntimeId $focus.GetRuntimeId() $field.GetRuntimeId())) { throw '提交前焦点变化' }
    $issued = [Ex030KeyGuard]::Before('commit',$h,$main,[IntPtr]::Zero,$target.Id,$thread,$start,$tick)
    if ($issued -le 0) { throw '提交前目标、焦点、输入或时限不符' }
    try {
        $pattern.Invoke()
        $returned = [Diagnostics.Stopwatch]::GetTimestamp()
        $after = New-OrcaSnapshot $op.app $null $op.windowId $null
        $observed = [Diagnostics.Stopwatch]::GetTimestamp()
        if ($after.windowId -ne $s.windowId -or $after.app.pid -ne $target.Id -or !$after.snapshotId -or
            $after.snapshotId -eq $s.snapshotId -or $after.truncation.truncated -or $after.elements.Count -ne 13 -or
            [Ex030KeyGuard]::OwnedDialog($main,$target.Id) -ne $h.ToInt32()) { throw '没有原框新回执' }
    } finally {
        [IO.File]::WriteAllText([IO.Path]::Combine($dir,'trace','commit.qpc'),$issued.ToString())
        [IO.File]::WriteAllText([IO.Path]::Combine($dir,'trace','commit.observe'),"$returned,$observed")
    }
    # 另记实际取得的原框代次对；CLI 端的默认 verification 不等于已核业务。
    $pair = [pscustomobject]@{pid=$target.Id; window=$op.windowId; before=$s.snapshotId; after=$after.snapshotId;
        index=$op.element.index; request=$op.requestId; issued=$issued; returned=$returned; observed=$observed}
    $pairFile = [IO.File]::Open([IO.Path]::Combine($dir,'trace','commit-pair.json'),[IO.FileMode]::CreateNew)
    try {
        $bytes = [Text.Encoding]::UTF8.GetBytes((ConvertTo-Json -InputObject $pair -Compress))
        $pairFile.Write($bytes,0,$bytes.Length)
    } finally { $pairFile.Dispose() }
    [pscustomobject]@{ok=$true; snapshot=$after; action=[pscustomobject]@{
        path='accessibility'; actionName='primaryAction'; fallbackReason=$null; delivery='foreground'
    }}
}

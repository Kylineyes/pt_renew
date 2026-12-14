# 本次操作只有一个入口，严格锁住原业务框及不同的退场框。任意异常均不再推进。
$script:discardFrame = 1
$script:firstWindow = 0
$script:firstMain = [IntPtr]::Zero
$script:lastRead = $null

function Invoke-OrcaOperation($Operation) {
    $n = $script:discardFrame
    $script:discardFrame = -1
    if ($n -lt 1 -or $n -gt 5 -or $Operation.requestId -ne $n) { throw '放弃请求帧号不符' }
    if ($n -eq 1) {
        if ($Operation.tool -cne 'handshake') { throw '缺握手' }
        $reply = Invoke-DiscardRead $Operation
    } else {
        if ($env:EX030_PROBE_ONLY -or $env:EX030_DISCARD -cne 'two-dialogs' -or $env:EX030_KEYS -or
            $env:EX030_COMMIT -or $env:EX030_SELECT -or $env:EX030_CHAIN) { throw '非独立双放弃槽' }
        if ($n -in @(2,4)) {
            if ($Operation.tool -cne 'get_app_state') { throw '缺当前整树' }
            if ($n -eq 2) { $script:firstWindow = $Operation.windowId }
            elseif ($Operation.windowId -eq $script:firstWindow) { throw '退场框复用首框句柄' }
            $script:readStart = [Diagnostics.Stopwatch]::GetTimestamp()
            $reply = Invoke-DiscardRead $Operation
            $script:lastRead = $reply.snapshot
        } else {
            $s = $script:lastRead
            $script:lastRead = $null
            $reply = Invoke-DiscardOnce $Operation $s $n
        }
        if ($reply.snapshot.windowId -ne $Operation.windowId -or !$reply.snapshot.snapshotId) { throw '缺原框回执' }
    }
    if (!$reply.ok -or $script:discardFrame -ne -1) { throw '放弃步骤失败或重入' }
    $script:discardFrame = $n+1
    $reply
}

function Assert-DiscardRequest($op,$s,$n) {
    if ($n -notin @(3,5) -or !$s -or $op.requestId -ne $n -or $op.tool -cne 'click' -or
        $op.app -cne ('pid:'+$s.app.pid) -or $op.app -cne ('pid:'+$env:EX030_TARGET_PID) -or
        $op.windowId -ne $s.windowId -or $op.noScreenshot -isnot [bool] -or !$op.noScreenshot -or
        $op.restoreWindow -isnot [bool] -or $op.restoreWindow -or $null -ne $op.windowBounds -or
        $op.mouse_button -cne 'left' -or $op.click_count -ne 1 -or $s.truncation.truncated -ne $false -or
        $s.truncation.maxDepthReached -ne $false -or $s.windowTitle -cne '放弃工作副本更改？') { throw '放弃请求不符' }
    if ((@($op.PSObject.Properties.Name | Sort-Object) -join ',') -cne
        'app,click_count,element,mouse_button,noScreenshot,requestId,restoreWindow,tool,windowBounds,windowId') { throw '额外点击参数' }
    foreach ($k in @('windowId','requestId','click_count')) {
        if (($op.$k -isnot [long] -and $op.$k -isnot [int]) -or $op.$k -le 0) { throw '点击标识变化' }
    }
    $buttons = @($s.elements | Where-Object { $_.automationId -ceq 'QApplication.discardChangesDialog.qt_msgbox_buttonbox.QPushButton' })
    $drop = @($buttons | Where-Object { $_.name -ceq '放弃更改' })
    $cancel = @($buttons | Where-Object { $_.name -ceq '取消' })
    if ($buttons.Count -ne 2 -or $drop.Count -ne 1 -or $cancel.Count -ne 1 -or
        $drop[0].isDisabled -ne $false -or $cancel[0].isDisabled -ne $false -or !$cancel[0].runtimeId -or
        $drop[0].className -cne 'QPushButton' -or 'Invoke' -cnotin $drop[0].actions -or !$drop[0].runtimeId -or
        (ConvertTo-Json -InputObject $op.element -Depth 10 -Compress) -cne
        (ConvertTo-Json -InputObject $drop[0] -Depth 10 -Compress)) { throw '非本代唯一放弃按钮' }
    $cancel[0]
}

function Invoke-DiscardOnce($op,$s,$n) {
    $cancel = Assert-DiscardRequest $op $s $n
    $key = if ($n -eq 3) { 'discard-original' } else { 'discard-exit' }
    $target = Get-CalibrationProcess $op.app
    Assert-OrcaInputAllowed $target
    $h = Resolve-OrcaTargetWindow $target $op.windowId $null
    Assert-OrcaKeyboardFocus $h $op $null $target
    $dir = [IO.Path]::GetDirectoryName($PSScriptRoot)
    if ($dir -cne $env:EX030_ROOT) { throw '目录变化' }
    $used = [IO.Path]::Combine($dir,$key+'.used')
    [IO.File]::Move([IO.Path]::Combine($dir,$key+'.once'),$used)
    $line = [IO.File]::ReadAllText($used)
    $prefix = "${key}:$($s.snapshotId):$($target.Id):$($env:EX030_TARGET_BIRTH):$($op.windowId):$($op.element.index):"
    if (!$line.StartsWith($prefix,[StringComparison]::Ordinal) -or
        $line.Substring($prefix.Length) -cnotmatch '^([1-9][0-9]{0,9}):([1-9][0-9]{0,9}):([1-9][0-9]{0,17}):([0-9]{1,10})\z') {
        throw '放弃许可不符'
    }
    $main = [IntPtr][long]$Matches[1]; $thread = [uint32]$Matches[2]; $start = [long]$Matches[3]; $tick = [uint32]$Matches[4]
    if ($n -eq 3) { $script:firstMain = $main }
    if ($main -ne $script:firstMain -or $start -gt $script:readStart -or
        [Ex030KeyGuard]::OwnedDialog($main,$target.Id) -ne $h.ToInt32()) { throw '不是同一主窗或起点改变' }
    $root = Get-OrcaRootElement $target $h
    $button = Find-OrcaElement $root $op.element
    if (!$button -or $button.Current.ProcessId -ne $target.Id -or !$button.Current.IsEnabled -or
        $button.Current.IsOffscreen -or $button.Current.Name -cne '放弃更改' -or $button.Current.ClassName -cne 'QPushButton' -or
        $button.Current.AutomationId -cne $op.element.automationId -or $button.Current.IsPassword -or
        !(Test-OrcaSameRuntimeId $button.GetRuntimeId() $op.element.runtimeId)) { throw '本代按钮失效' }
    $pattern = $button.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern)
    $focus = [Windows.Automation.AutomationElement]::FocusedElement
    if ($focus.Current.ProcessId -ne $target.Id -or $focus.Current.Name -cne '取消' -or !$focus.Current.IsEnabled -or
        !(Test-OrcaSameRuntimeId $focus.GetRuntimeId() $cancel.runtimeId)) { throw '默认取消焦点变化' }
    $issued = [Ex030KeyGuard]::Before($key,$h,$main,[IntPtr]::Zero,$target.Id,$thread,$start,$tick)
    if ($issued -le 0) { throw '放弃前目标、焦点、输入或期限变化' }
    try {
        $pattern.Invoke()
        $returned = [Diagnostics.Stopwatch]::GetTimestamp()
        $after = New-OrcaSnapshot $op.app $null $op.windowId $null
        $observed = [Diagnostics.Stopwatch]::GetTimestamp()
        if ($after.windowId -ne $s.windowId -or $after.app.pid -ne $target.Id -or !$after.snapshotId -or
            $after.snapshotId -eq $s.snapshotId -or $after.truncation.truncated -or
            [Ex030KeyGuard]::OwnedDialog($main,$target.Id) -ne $h.ToInt32()) { throw '缺原放弃框新树' }
    } finally {
        [IO.File]::WriteAllText([IO.Path]::Combine($dir,'trace',$key+'.qpc'),$issued.ToString())
        [IO.File]::WriteAllText([IO.Path]::Combine($dir,'trace',$key+'.observe'),"$returned,$observed")
    }
    $pair = [pscustomobject]@{pid=$target.Id; window=$op.windowId; before=$s.snapshotId; after=$after.snapshotId;
        index=$op.element.index; request=$op.requestId; issued=$issued; returned=$returned; observed=$observed}
    $file = [IO.File]::Open([IO.Path]::Combine($dir,'trace',$key+'-pair.json'),[IO.FileMode]::CreateNew)
    try {
        $bytes = [Text.Encoding]::UTF8.GetBytes((ConvertTo-Json -InputObject $pair -Compress))
        $file.Write($bytes,0,$bytes.Length)
    } finally { $file.Dispose() }
    [pscustomobject]@{ok=$true; snapshot=$after; action=[pscustomobject]@{
        path='accessibility'; actionName='primaryAction'; fallbackReason=$null; delivery='foreground'
    }}
}

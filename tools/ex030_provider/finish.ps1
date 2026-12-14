# 两个独立原图，两个无图业务树，两次原根点击；异常后不再推进。
$script:discardFrame = 1
$script:finishPhases = @('control-image','business','finish','exit-image','exit','discard-exit')
$script:finishStage = $null
$script:finishMain = [IntPtr]::Zero
$script:finishControl = 0
$script:finishExit = 0
$script:lastRead = $null

function Read-FinishGuard($op,$n) {
    $dir = [IO.Path]::GetDirectoryName($PSScriptRoot)
    if ($dir -cne $env:EX030_ROOT) { throw '收尾槽目录改变' }
    $phase = $script:finishPhases[$n-2]
    # 侧车在写管道前用独占文件登记已经验证的原守卫。
    $g = ConvertFrom-Json -InputObject ([IO.File]::ReadAllText([IO.Path]::Combine($dir,'trace',$phase+'.sent')))
    if ($g -isnot [pscustomobject] -or $g.phase -cne $phase -or $g.frame -ne $n -or $g.provider -ne $PID -or
        $g.target -isnot [string] -or $g.target -cne $env:EX030_TARGET_PID -or $op.app -cne ('pid:'+$g.target) -or
        ($g.hwnd -isnot [int] -and $g.hwnd -isnot [long]) -or $g.hwnd -le 0 -or $g.hwnd -ne $op.windowId -or
        ($g.main -isnot [int] -and $g.main -isnot [long]) -or
        $g.main -le 0 -or $g.main -eq $g.hwnd) { throw '收尾窗守卫与请求不符' }
    [IntPtr][long]$g.main
}

function Get-FinishWindowContract {
    if ($script:finishStage -ceq 'business') {
        return @{root='QApplication.finishControl'; class='QWidget'; title='诊断宿主，非发行EXE';
            button='QApplication.finishControl.QPushButton'; focus='正常收尾'}
    }
    if ($script:finishStage -ceq 'exit') {
        return @{root='QApplication.discardChangesDialog'; class='QMessageBox'; title='放弃工作副本更改？';
            button='QApplication.discardChangesDialog.qt_msgbox_buttonbox.QPushButton'; focus='取消'}
    }
    throw '缺独立收尾阶段'
}

function Get-FinishThread($target,[IntPtr]$h) {
    $thread = [Ex030KeyGuard]::FinishThread($h,$script:finishMain,$target.Id,($script:finishStage -ceq 'business'))
    if (!$thread) { throw '主窗、归属、自然前景或线程焦点改变' }
    $thread
}

function Get-FinishUiaFocus { [Windows.Automation.AutomationElement]::FocusedElement }

function Get-FinishFocus($target,$contract,[bool]$allowDrop=$false) {
    $e = Get-FinishUiaFocus
    if (!$e -or $e.Current.ProcessId -ne $target.Id -or
        ($e.Current.Name -cne $contract.focus -and !($allowDrop -and $e.Current.Name -ceq '放弃更改')) -or
        $e.Current.AutomationId -cne $contract.button -or $e.Current.ClassName -cne 'QPushButton' -or
        !$e.Current.IsEnabled -or $e.Current.IsOffscreen -or !$e.Current.HasKeyboardFocus -or $e.Current.IsPassword) {
        throw '自然焦点不是本阶段预定按钮'
    }
    $e
}

function Assert-FinishControl($s) {
    $labels = @($s.elements | Where-Object { $_.className -ceq 'QLabel' })
    $buttons = @($s.elements | Where-Object { $_.className -ceq 'QPushButton' })
    if ($labels.Count -ne 2 -or $labels[0].name -cne '诊断宿主，非发行EXE' -or
        $labels[1].name -cne "场景：P2 / 阶段：verified`nA.PCB 已修改，可撤销" -or
        $labels[0].automationId -cne 'QApplication.finishControl.QLabel' -or
        $labels[1].automationId -cne $labels[0].automationId -or
        $buttons.Count -ne 2 -or $buttons[0].name -cne '同步探测 B' -or $buttons[1].name -cne '正常收尾' -or
        $buttons[0].isDisabled -ne $true -or $buttons[1].isDisabled -ne $false -or
        $buttons[1].automationId -cne 'QApplication.finishControl.QPushButton' -or
        $buttons[0].automationId -cne $buttons[1].automationId -or
        'Invoke' -cnotin $buttons[1].actions -or !$buttons[1].runtimeId) { throw '收尾控制窗结构或状态未核定' }
    $buttons[1]
}

function Assert-FinishSnap($s,$target,[IntPtr]$h,[bool]$image,$priorFocus=$null,$issuedButton=$null) {
    $contract = Get-FinishWindowContract
    if (!$s.snapshotId -or $s.app.pid -ne $target.Id -or $s.windowId -ne $h.ToInt64() -or
        $s.windowTitle -cne $contract.title -or $s.truncation.truncated -ne $false -or
        $s.truncation.maxDepthReached -ne $false -or !$s.elements -or $s.elements[0].index -ne 0 -or
        $s.elements[0].automationId -cne $contract.root -or $s.elements[0].className -cne $contract.class -or
        $s.elements[0].nativeWindowHandle -ne $h.ToInt64() -or $s.elements[0].isDisabled -ne $false) {
        throw '不是本阶段原根完整回执'
    }
    if ($script:finishStage -ceq 'business') { $e = Assert-FinishControl $s }
    else {
        $cancel = @($s.elements | Where-Object { $_.className -ceq 'QPushButton' -and $_.name -ceq '取消' -and
            $_.automationId -ceq $contract.button -and $_.isDisabled -eq $false -and $_.runtimeId })
        if ($cancel.Count -ne 1) { throw '原退场框缺唯一取消按钮' }
        $e = $cancel[0]
    }
    # Qt 退场按钮 Invoke 后可先转焦；只允许上一代已核的放弃或取消，且须仍在本代回执树中。
    $allowDrop = $script:finishStage -ceq 'exit' -and $null -ne $priorFocus -and $null -ne $issuedButton
    $focus = Get-FinishFocus $target $contract $allowDrop
    if ($allowDrop -and $focus.Current.Name -ceq '放弃更改') {
        $drop = @($s.elements | Where-Object { $_.className -ceq 'QPushButton' -and $_.name -ceq '放弃更改' -and
            $_.automationId -ceq $contract.button -and $_.isDisabled -eq $false -and $_.runtimeId })
        if ($drop.Count -ne 1) { throw '退场回执缺本代放弃按钮' }
        $e = $drop[0]
        $priorFocus = $issuedButton
    }
    if (!(Test-OrcaSameRuntimeId $focus.GetRuntimeId() $e.runtimeId) -or
        ($null -ne $priorFocus -and !(Test-OrcaSameRuntimeId $e.runtimeId $priorFocus.runtimeId))) {
        throw '焦点不在本代原根或按钮运行标识改变'
    }
    $null = Get-FinishThread $target $h
    Assert-CalibrationProcess $target
    if ($image) {
        if (!$s.screenshotBase64 -or $s.screenshotFormat -cne 'png' -or
            $s.screenshotScale -ne 1 -or $null -ne $s.screenshotError -or
            $s.screenshotWidth -ne $s.windowBounds.width -or $s.screenshotHeight -ne $s.windowBounds.height) {
            throw '缺完整未缩放原图'
        }
    } elseif ($null -ne $s.screenshotBase64) { throw '无图帧返回了图片' }
}

function Invoke-OrcaOperation($Operation) {
    $n = $script:discardFrame
    $script:discardFrame = -1
    if ($n -lt 1 -or $n -gt 7 -or $Operation -isnot [pscustomobject] -or
        ($Operation.requestId -isnot [int] -and $Operation.requestId -isnot [long]) -or
        $Operation.requestId -ne $n) { throw '收尾桥请求帧号不符' }
    if ($n -eq 1) {
        if ($Operation.tool -cne 'handshake' -or
            (@($Operation.PSObject.Properties.Name | Sort-Object) -join ',') -cne 'requestId,tool') { throw '缺精确握手' }
        $reply = [pscustomobject]@{ok=$true; capabilities=Get-CalibrationHandshake}
    } else {
        if (!$script:finishLive) { throw '非独立收尾槽' }
        $click = $n -in @(4,7)
        $image = $n -in @(2,5)
        if (!$click) { Assert-CalibrationRequest $Operation $image }
        if ($n -in @(3,6)) { $script:readStart = [Diagnostics.Stopwatch]::GetTimestamp() }
        $main = Read-FinishGuard $Operation $n
        $h = $Operation.windowId
        if ($n -eq 2) { $script:finishMain = $main; $script:finishControl = $h }
        elseif ($main -ne $script:finishMain) { throw '原产品主窗改变' }
        if ($n -eq 5) { $script:finishExit = $h }
        if ($n -ge 5 -and $script:finishExit -eq $script:finishControl) { throw '退场框复用控制窗句柄' }
        $script:finishStage = if ($n -lt 5) { 'business' } else { 'exit' }
        $expected = if ($n -lt 5) { $script:finishControl } else { $script:finishExit }
        if ($h -ne $expected -or [IntPtr][long]$h -eq $main) { throw '本阶段原窗改变' }
        if ($click) {
            $s = $script:lastRead
            $script:lastRead = $null
            $reply = Invoke-DiscardOnce $Operation $s $n
        } else {
            $target = Get-CalibrationProcess $Operation.app
            $handle = Resolve-OrcaTargetWindow $target $h $null
            $null = Get-FinishThread $target $handle
            $null = Get-FinishFocus $target (Get-FinishWindowContract)
            $request = if ($image) { Get-OrcaScreenshotRequest $Operation } else { $null }
            $snapshot = New-OrcaSnapshot $Operation.app $request $h $null
            Assert-FinishSnap $snapshot $target $handle $image
            if ($n -in @(3,6)) { $script:lastRead = $snapshot }
            $reply = [pscustomobject]@{ok=$true; snapshot=$snapshot}
        }
        if ($reply.snapshot.windowId -ne $h -or !$reply.snapshot.snapshotId) { throw '缺原窗回执' }
    }
    if (!$reply.ok -or $script:discardFrame -ne -1) { throw '收尾桥步骤失败或重入' }
    $script:discardFrame = $n+1
    $reply
}

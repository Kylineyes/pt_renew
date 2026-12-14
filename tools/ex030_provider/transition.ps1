# 四张原图、四次无图整树和三次原窗点击；任何异常均停止，不补发。
$script:discardFrame = 1
$script:transitionPhases = @('before-image','authorize','after-image','business','discard-original',
    'control-image','control','finish','exit-image','exit','discard-exit')
$script:transitionStage = $null
$script:transitionMain = [IntPtr]::Zero
$script:transitionControl = [IntPtr]::Zero
$script:transitionFirst = [IntPtr]::Zero
$script:transitionExit = [IntPtr]::Zero
$script:transitionThread = 0
$script:transitionSidecar = 0
$script:transitionSnapshots = @{}
$script:transitionRoots = @{}
$script:lastRead = $null

function Read-TransitionGuard($op,$n,[bool]$click) {
    $dir = [IO.Path]::GetDirectoryName($PSScriptRoot)
    if ($dir -cne $env:EX030_ROOT) { throw '转场槽目录改变' }
    $phase = $script:transitionPhases[$n-2]
    # 侧车在写管道前用独占文件登记已经核定的原守卫。
    $g = ConvertFrom-Json -InputObject ([IO.File]::ReadAllText([IO.Path]::Combine($dir,'trace',$phase+'.sent')))
    $keys = if ($click) { 'control,element,frame,hwnd,main,phase,provider,sidecar,target' }
            else { 'control,frame,hwnd,main,phase,provider,sidecar,target' }
    if ($g -isnot [pscustomobject] -or (@($g.PSObject.Properties.Name | Sort-Object) -join ',') -cne $keys -or
        $g.phase -cne $phase -or $g.frame -ne $n -or $g.provider -ne $PID -or
        $g.target -isnot [string] -or $g.target -cnotmatch '^[1-9][0-9]{0,8}\z' -or
        $g.target -cne $env:EX030_TARGET_PID -or $op.app -cne ('pid:'+$g.target)) { throw '转场窗守卫与请求不符' }
    foreach ($k in @('frame','provider','sidecar','hwnd','main','control')) {
        if (($g.$k -isnot [int] -and $g.$k -isnot [long]) -or $g.$k -le 0) { throw '守卫标识类型不符' }
    }
    if ($g.hwnd -ne $op.windowId -or $g.main -eq $g.hwnd -or $g.main -eq $g.control) { throw '窗守卫句柄不符' }
    if ($click -and (ConvertTo-Json -InputObject $g.element -Depth 10 -Compress) -cne
        (ConvertTo-Json -InputObject $op.element -Depth 10 -Compress)) { throw '侧车守卫与点击元素不符' }
    $g
}

function Get-FinishWindowContract {
    if ($script:transitionStage -ceq 'control') {
        return @{root='QApplication.finishControl'; class='QWidget'; title='诊断宿主，非发行EXE';
            button='QApplication.finishControl.QPushButton'; focus='正常收尾'}
    }
    if ($script:transitionStage -cin @('business','exit')) {
        return @{root='QApplication.discardChangesDialog'; class='QMessageBox'; title='放弃工作副本更改？';
            button='QApplication.discardChangesDialog.qt_msgbox_buttonbox.QPushButton'; focus='取消'}
    }
    throw '缺独立转场阶段'
}

function Get-FinishThread($target,[IntPtr]$h) {
    $stage = switch -CaseSensitive ($script:transitionStage) {
        'business' { 0 }
        'control' { 1 }
        'exit' { 2 }
        default { throw '缺自然转场阶段' }
    }
    $thread = [Ex030KeyGuard]::TransitionThread($h,$script:transitionMain,$script:transitionControl,
        $script:transitionFirst,$target.Id,$stage)
    if (!$thread -or ($script:transitionThread -and $thread -ne $script:transitionThread)) {
        throw '首框生命周期、主控窗、自然前景或原线程改变'
    }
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

# @CONTROL_CONTRACT@

function Assert-FinishSnap($s,$target,[IntPtr]$h,[bool]$image,$priorFocus=$null,$issuedButton=$null) {
    $contract = Get-FinishWindowContract
    if (!$s.snapshotId -or $s.app.pid -ne $target.Id -or $s.windowId -ne $h.ToInt64() -or
        $s.windowTitle -cne $contract.title -or $s.truncation.truncated -ne $false -or
        $s.truncation.maxDepthReached -ne $false -or !$s.elements -or $s.elements[0].index -ne 0 -or
        $s.elements[0].automationId -cne $contract.root -or $s.elements[0].className -cne $contract.class -or
        $s.elements[0].name -cne $contract.title -or !$s.elements[0].runtimeId -or
        $s.elements[0].nativeWindowHandle -ne $h.ToInt64() -or $s.elements[0].isDisabled -ne $false) {
        throw '不是本阶段原根完整回执'
    }
    $rootId = $s.elements[0].runtimeId
    if ($script:transitionRoots.ContainsKey($script:transitionStage)) {
        if (!(Test-OrcaSameRuntimeId $rootId $script:transitionRoots[$script:transitionStage])) { throw '原根运行标识改变' }
    } else { $script:transitionRoots[$script:transitionStage] = $rootId }
    if ($script:transitionStage -ceq 'control') { $e = Assert-FinishControl $s }
    else {
        $cancel = @($s.elements | Where-Object { $_.className -ceq 'QPushButton' -and $_.name -ceq '取消' -and
            $_.automationId -ceq $contract.button -and $_.isDisabled -eq $false -and $_.runtimeId })
        $drop = @($s.elements | Where-Object { $_.className -ceq 'QPushButton' -and $_.name -ceq '放弃更改' -and
            $_.automationId -ceq $contract.button -and $_.isDisabled -eq $false -and $_.runtimeId -and 'Invoke' -cin $_.actions })
        if ($cancel.Count -ne 1 -or $drop.Count -ne 1 -or
            (Test-OrcaSameRuntimeId $cancel[0].runtimeId $drop[0].runtimeId)) { throw '原放弃框缺唯一确认按钮' }
        $e = $cancel[0]
    }
    # Qt 放弃按钮 Invoke 后可先转焦；只允许上一代已核的放弃或取消，且须仍在本代回执树中。
    $allowDrop = $script:transitionStage -cin @('business','exit') -and $null -ne $priorFocus -and $null -ne $issuedButton
    $focus = Get-FinishFocus $target $contract $allowDrop
    if ($allowDrop -and $focus.Current.Name -ceq '放弃更改') {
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
    } elseif ($null -ne $s.screenshotBase64 -or $null -ne $s.screenshotFormat -or $null -ne $s.screenshotWidth -or
        $null -ne $s.screenshotHeight -or $null -ne $s.screenshotScale -or $null -ne $s.screenshotError) {
        throw '无图帧返回了图像字段'
    }
}

function Invoke-OrcaOperation($Operation) {
    $n = $script:discardFrame
    $script:discardFrame = -1
    if ($n -lt 1 -or $n -gt 12 -or $Operation -isnot [pscustomobject] -or
        ($Operation.requestId -isnot [int] -and $Operation.requestId -isnot [long]) -or
        $Operation.requestId -ne $n) { throw '转场桥请求帧号不符' }
    if ($n -eq 1) {
        if ($Operation.tool -cne 'handshake' -or
            (@($Operation.PSObject.Properties.Name | Sort-Object) -join ',') -cne 'requestId,tool') { throw '缺精确握手' }
        $reply = [pscustomobject]@{ok=$true; capabilities=Get-CalibrationHandshake}
    } else {
        if (!$script:transitionLive) { throw '非独立转场槽' }
        $click = $n -in @(6,9,12)
        $image = $n -in @(2,4,7,10)
        $arm = $n -in @(5,8,11)
        if ($arm) { $script:readStart = [Diagnostics.Stopwatch]::GetTimestamp() }
        if (!$click) { Assert-CalibrationRequest $Operation $image }
        $g = Read-TransitionGuard $Operation $n $click
        $main = [IntPtr][long]$g.main
        $control = [IntPtr][long]$g.control
        $h = [IntPtr][long]$g.hwnd
        if ($n -eq 2) {
            $script:transitionMain = $main
            $script:transitionControl = $control
            $script:transitionFirst = $h
            $script:transitionSidecar = $g.sidecar
        } elseif ($main -ne $script:transitionMain -or $control -ne $script:transitionControl -or
            $script:transitionSidecar -ne $g.sidecar) { throw '主控窗或侧车改变' }
        if ($n -eq 10) { $script:transitionExit = $h }
        $script:transitionStage = if ($n -lt 7) { 'business' } elseif ($n -lt 10) { 'control' } else { 'exit' }
        $expected = if ($n -lt 7) { $script:transitionFirst } elseif ($n -lt 10) { $control } else { $script:transitionExit }
        if ($h -ne $expected -or $h -eq $main -or ($n -lt 7 -and $h -eq $control) -or
            ($n -ge 10 -and ($h -eq $control -or $h -eq $script:transitionFirst))) { throw '本阶段原窗改变' }
        if ($click) {
            $s = $script:lastRead
            $script:lastRead = $null
            $reply = Invoke-DiscardOnce $Operation $s $n
        } else {
            $target = Get-CalibrationProcess $Operation.app
            $handle = Resolve-OrcaTargetWindow $target $h.ToInt64() $null
            $thread = Get-FinishThread $target $handle
            if ($n -eq 2) { $script:transitionThread = $thread }
            $null = Get-FinishFocus $target (Get-FinishWindowContract)
            $request = if ($image) { Get-OrcaScreenshotRequest $Operation } else { $null }
            $snapshot = New-OrcaSnapshot $Operation.app $request $h.ToInt64() $null
            Assert-FinishSnap $snapshot $target $handle $image
            if ($arm) { $script:lastRead = $snapshot }
            $reply = [pscustomobject]@{ok=$true; snapshot=$snapshot}
        }
        $id = $reply.snapshot.snapshotId
        if ($reply.snapshot.windowId -ne $h.ToInt64() -or $id -isnot [string] -or !$id -or
            $script:transitionSnapshots.ContainsKey($id)) { throw '缺本代唯一原窗回执' }
        $script:transitionSnapshots[$id] = $true
    }
    if (!$reply.ok -or $script:discardFrame -ne -1) { throw '转场桥步骤失败或重入' }
    $script:discardFrame = $n+1
    $reply
}

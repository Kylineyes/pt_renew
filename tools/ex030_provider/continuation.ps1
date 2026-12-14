# 不执行续行；只把原图、授权读数、点击前整树各放在不可重发的独立代次。
$script:discardFrame = 1
$script:firstWindow = 0
$script:exitWindow = 0
$script:continuationMain = [IntPtr]::Zero
$script:firstMain = [IntPtr]::Zero
$script:lastRead = $null

function Invoke-OrcaOperation($Operation) {
    $n = $script:discardFrame
    $script:discardFrame = -1
    if ($n -lt 1 -or $n -gt 9 -or $Operation -isnot [pscustomobject] -or
        ($Operation.requestId -isnot [int] -and $Operation.requestId -isnot [long]) -or
        $Operation.requestId -ne $n) { throw '续行桥请求帧号不符' }
    if ($n -eq 1) {
        if ($Operation.tool -cne 'handshake' -or
            (@($Operation.PSObject.Properties.Name | Sort-Object) -join ',') -cne 'requestId,tool') { throw '缺精确握手' }
        $reply = [pscustomobject]@{ok=$true; capabilities=Get-CalibrationHandshake}
    } else {
        if (!$script:continuationLive) { throw '非独立续行槽' }
        if ($n -eq 6 -or $n -eq 9) {
            $s = $script:lastRead
            $script:lastRead = $null
            $reply = Invoke-DiscardOnce $Operation $s $n
        } else {
            $image = $n -in @(2,4,7)
            Assert-CalibrationRequest $Operation $image
            if ($n -eq 2) { $script:firstWindow = $Operation.windowId }
            elseif ($n -eq 7) {
                if ($Operation.windowId -eq $script:firstWindow) { throw '退场框复用首框句柄' }
                $script:exitWindow = $Operation.windowId
            } elseif (($n -lt 7 -and $Operation.windowId -ne $script:firstWindow) -or
                      ($n -gt 7 -and $Operation.windowId -ne $script:exitWindow)) { throw '同框句柄改变' }
            if ($n -in @(5,8)) { $script:readStart = [Diagnostics.Stopwatch]::GetTimestamp() }
            $target = Get-CalibrationProcess $Operation.app
            $h = Resolve-OrcaTargetWindow $target $Operation.windowId $null
            $main = Get-ContinuationWindow $target $h
            if ($n -eq 2) { $script:continuationMain = $main }
            if ($main -ne $script:continuationMain) { throw '原主窗改变' }
            $request = if ($image) { Get-OrcaScreenshotRequest $Operation } else { $null }
            $snapshot = New-OrcaSnapshot $Operation.app $request $Operation.windowId $null
            if ((Get-ContinuationWindow $target $h) -ne $main -or $snapshot.app.pid -ne $target.Id -or
                $snapshot.windowTitle -cne '放弃工作副本更改？' -or $snapshot.truncation.truncated -ne $false -or
                $snapshot.truncation.maxDepthReached -ne $false) { throw '原放弃框或焦点改变' }
            if ($image) {
                Assert-CalibrationProcess $target
                if (!$snapshot.screenshotBase64 -or $snapshot.screenshotFormat -cne 'png' -or
                    $snapshot.screenshotScale -ne 1 -or $null -ne $snapshot.screenshotError -or
                    $snapshot.screenshotWidth -ne $snapshot.windowBounds.width -or
                    $snapshot.screenshotHeight -ne $snapshot.windowBounds.height) { throw '缺完整未缩放原图' }
            } elseif ($null -ne $snapshot.screenshotBase64) { throw '无图帧返回了图片' }
            if ($n -in @(5,8)) { $script:lastRead = $snapshot }
            $reply = [pscustomobject]@{ok=$true; snapshot=$snapshot}
        }
        if ($reply.snapshot.windowId -ne $Operation.windowId -or !$reply.snapshot.snapshotId) { throw '缺原框回执' }
    }
    if (!$reply.ok -or $script:discardFrame -ne -1) { throw '续行桥步骤失败或重入' }
    $script:discardFrame = $n+1
    $reply
}

function Get-ContinuationWindow($target,[IntPtr]$h) {
    $main = [Ex030KeyGuard]::ContinuationOwner($h,$target.Id)
    $focus = [Windows.Automation.AutomationElement]::FocusedElement
    if ($focus.Current.ProcessId -ne $target.Id -or $focus.Current.Name -cne '取消' -or
        $focus.Current.AutomationId -cne 'QApplication.discardChangesDialog.qt_msgbox_buttonbox.QPushButton' -or
        $focus.Current.ClassName -cne 'QPushButton' -or !$focus.Current.IsEnabled -or $focus.Current.IsOffscreen) {
        throw '自然焦点不是原放弃框取消按钮'
    }
    $main
}

function Get-ContinuationRect([IntPtr]$h) {
    $rect = New-Object OrcaDesktopWin32+RECT
    if (![OrcaDesktopWin32]::GetWindowRect($h,[ref]$rect) -or $rect.Right -le $rect.Left -or $rect.Bottom -le $rect.Top) {
        throw '不能取得原窗完整像素矩形'
    }
    New-OrcaFrame $rect.Left $rect.Top ($rect.Right-$rect.Left) ($rect.Bottom-$rect.Top)
}

function Encode-ContinuationPng($bitmap,$frame) {
    if ($null -eq $bitmap -or $bitmap.Width -ne $frame.width -or $bitmap.Height -ne $frame.height) {
        throw '原窗渲染为空、超时或尺寸改变'
    }
    $bytes = ConvertTo-OrcaImageBytes $bitmap 'png'
    if (!$bytes.Length -or $bytes.Length -gt $MaxScreenshotPngBytes) { throw '原尺寸 PNG 超过提供方上限' }
    New-OrcaScreenshotPayload $bytes 'png' $bitmap.Width $bitmap.Height 1
}

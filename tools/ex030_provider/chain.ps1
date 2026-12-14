# 原请求号贯穿整条链。只有本帧完整成功才推进；错误、重入、超序都永久封闭本槽。
$script:nextFrame = 1
$script:chainMain = 0
$script:chainDialog = 0
function Invoke-OrcaOperation($Operation) {
    $n = $script:nextFrame
    $script:nextFrame = -1
    if ($n -lt 1 -or $n -gt 15 -or $Operation.requestId -ne $n) { throw '串联帧号不符' }
    if ($n -eq 1) {
        if ($Operation.tool -cne 'handshake') { throw '缺串联握手' }
        $reply = Invoke-ChainRead $Operation
    } else {
        if ($env:EX030_PROBE_ONLY -or $env:EX030_CHAIN -cne 'move-seven' -or $env:EX030_KEYS -or
            $env:EX030_SELECT -or $env:EX030_COMMIT) { throw '非独立七步槽' }
        if ($n -eq 2) { $script:chainMain = $Operation.windowId }
        if ($n -eq 8) {
            $script:chainDialog = [Ex030KeyGuard]::OwnedDialog([IntPtr][long]$script:chainMain,[uint32]$env:EX030_TARGET_PID)
        }
        $expected = if ($n -lt 8) { $script:chainMain } else { $script:chainDialog }
        if ($Operation.windowId -ne $expected) { throw '串联窗口变化' }
        if ($n % 2 -eq 0) {
            if ($Operation.tool -cne 'get_app_state') { throw '缺独立整树读取' }
            $reply = Invoke-ChainRead $Operation
        } elseif ($n -eq 3) {
            $reply = Invoke-Selection $Operation
        } elseif ($n -eq 15) {
            $script:lastMove = $script:lastRead
            $script:lastRead = $null
            $script:commitStep = 1
            $reply = Invoke-Commit $Operation
        } elseif ($n -in @(9,13)) {
            $reply = Invoke-CalibrationValue $Operation
        } else {
            $reply = Invoke-CalibrationKey $Operation
        }
        if ($reply.snapshot.windowId -ne $expected -or !$reply.snapshot.snapshotId) { throw '不是原窗回执' }
    }
    if ($reply.ok -ne $true -or $script:nextFrame -ne -1) { throw '串联步骤失败或重入' }
    $script:nextFrame = $n+1
    $reply
}

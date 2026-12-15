# H2 同一提供方的唯一计数器。独立无窗构建只接受一次握手，不授予现场能力。
$script:h2Next = 1
$script:h2Dispatch = $false
$script:h2Windows = @{}
$script:h2Snapshots = @{}
$script:h2Sidecar = 0
$script:h2Steps = ConvertFrom-Json -InputObject '@H2_STEPS@'

function Invoke-OrcaOperation($Operation) {
    $n = $script:h2Next
    $script:h2Next = -1
    if ($n -lt 1 -or $n -gt $script:h2Steps.Count -or $Operation -isnot [pscustomobject] -or
        ($Operation.requestId -isnot [int] -and $Operation.requestId -isnot [long]) -or
        $Operation.requestId -ne $n) { throw 'H2 帧重复、乱序或已封闭' }
    $step = $script:h2Steps[$n-1]
    if ($Operation.tool -cne $step.tool) { throw 'H2 操作与帧不符' }
    if ($n -eq 1) {
        if ((@($Operation.PSObject.Properties.Name | Sort-Object) -join ',') -cne 'requestId,tool') { throw '非空握手' }
        $reply = [pscustomobject]@{ok=$true; capabilities=Get-CalibrationHandshake}
    } else {
        if (!$script:h2Dispatch -or $env:EX030_PROBE_ONLY -or $env:EX030_H2 -cne 'unified' -or
            $env:EX030_SELECT -or $env:EX030_KEYS -or $env:EX030_COMMIT -or $env:EX030_CHAIN -or $env:EX030_DISCARD) {
            throw '未核准 H2 动作'
        }
        $h = $Operation.windowId
        if (($h -isnot [int] -and $h -isnot [long]) -or $h -le 0 -or $Operation.app -cne ('pid:'+$env:EX030_TARGET_PID) -or
            $Operation.noScreenshot -isnot [bool] -or $Operation.noScreenshot -eq $step.image -or
            $Operation.restoreWindow -isnot [bool] -or $Operation.restoreWindow) { throw 'H2 窗口或取图意图不符' }
        if (!$script:h2Windows.ContainsKey($step.role)) {
            if ($script:h2Windows.Values -contains $h) { throw '不同阶段复用了旧窗口' }
            $script:h2Windows[$step.role] = $h
        }
        if ($script:h2Windows[$step.role] -ne $h) { throw 'H2 窗口换代' }
        $g = Read-H2Guard $step $Operation $n
        if ($n -eq 2) { $script:h2Sidecar = $g.sidecar }
        if ($g.main -ne $script:h2Windows.main -or $g.sidecar -ne $script:h2Sidecar -or
            $g.control -ne $(if ($script:h2Windows.ContainsKey('panel')) { $script:h2Windows.panel } else { 0 })) {
            throw '主窗、侧车或延后首次显示身份不符'
        }
        if ($n -le 15) { $reply = Invoke-H2Move $Operation $n }
        else { $reply = Invoke-H2Late $Operation $n $g }
        $id = $reply.snapshot.snapshotId
        if ($reply.snapshot.windowId -ne $h -or $id -isnot [string] -or !$id -or $script:h2Snapshots.ContainsKey($id)) {
            throw 'H2 缺少原窗口唯一新代次'
        }
        $script:h2Snapshots[$id] = $true
    }
    if ($reply.ok -isnot [bool] -or !$reply.ok -or $script:h2Next -ne -1) { throw 'H2 帧失败或重入' }
    $script:h2Next = $n+1
    $reply
}

function Read-H2Guard($step,$op,$n) {
    $dir = [IO.Path]::GetDirectoryName($PSScriptRoot)
    if ($dir -cne $env:EX030_ROOT) { throw 'H2 槽路径改变' }
    $g = ConvertFrom-Json -InputObject ([IO.File]::ReadAllText([IO.Path]::Combine($dir,'trace',$step.label+'.sent')))
    $keys = @('birth','control','frame','hwnd','main','phase','provider','sidecar','target')
    $extra = switch ($step.tool) {
        'press_key' { 'key' }
        'set_value' { 'element'; 'value' }
        'click' { if ($n -eq 3) { 'x'; 'y' } else { 'element' } }
    }
    foreach ($key in $extra) {
        $keys += $key
        if ((ConvertTo-Json -InputObject $op.$key -Depth 10 -Compress) -cne
            (ConvertTo-Json -InputObject $g.$key -Depth 10 -Compress)) { throw '动作与原守卫不符' }
    }
    foreach ($key in @('control','frame','hwnd','main','provider','sidecar')) {
        if (($g.$key -isnot [int] -and $g.$key -isnot [long]) -or
            $(if ($key -ceq 'control' -and $n -lt 21) { $g.$key -ne 0 } else { $g.$key -le 0 })) { throw '窗口守卫字段无效' }
    }
    if ((@($g.PSObject.Properties.Name | Sort-Object) -join ',') -cne (($keys | Sort-Object) -join ',') -or
        $g.target -isnot [string] -or $g.target -cne $env:EX030_TARGET_PID -or $g.birth -isnot [string] -or
        $g.birth -cne $env:EX030_TARGET_BIRTH -or $g.provider -ne $PID -or $g.hwnd -ne $op.windowId -or
        $g.frame -ne $n -or $g.phase -cne $step.label) { throw 'H2 帧与进程守卫不符' }
    $g
}

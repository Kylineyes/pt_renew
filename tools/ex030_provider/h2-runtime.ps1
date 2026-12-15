# 不读目标窗口。进程身份、授权计划与公共入口回执全部核对后，才允许非握手请求。
function Read-H2Binding([string]$path,[string]$digest) {
    $item = [IO.FileInfo]::new($path)
    if (!$item.Exists -or $item.Length -lt 2 -or $item.Length -gt 1048576 -or
        ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $digest -cnotmatch '^[0-9a-f]{64}\z') {
        throw 'H2 绑定文件无效'
    }
    $data = [IO.File]::ReadAllBytes($path)
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        if ([BitConverter]::ToString($sha.ComputeHash($data)).Replace('-','').ToLowerInvariant() -cne $digest) {
            throw 'H2 计划或入口回执已改变'
        }
    } finally { $sha.Dispose() }
    ConvertFrom-Json -InputObject ([Text.UTF8Encoding]::new($false,$true).GetString($data))
}

function Initialize-H2Binding {
    if ($env:EX030_READ -cne '1' -or $env:EX030_ROOT -cne [IO.Path]::GetDirectoryName($PSScriptRoot) -or
        $env:EX030_DISCARD -or $env:EX030_KEYS -or $env:EX030_CHAIN -or $env:EX030_COMMIT -or $env:EX030_SELECT) {
        throw '专用环境或根目录变化'
    }
    if ($env:EX030_PROBE_ONLY -ceq '1') {
        if ($env:EX030_H2 -or $env:EX030_TARGET_PID -or $env:EX030_TARGET_BIRTH -or $env:EX030_H2_ENTRY -or
            $env:EX030_H2_START -or $env:EX030_H2_PLAN) { throw '资格握手不得携带现场身份' }
        return
    }
    $name = [IO.Path]::GetFileName($env:EX030_ROOT)
    if ($env:EX030_PROBE_ONLY -or $env:EX030_H2 -cne 'unified' -or $name -cnotmatch '^ex030-[0-9a-f]{32}\z' -or
        $env:EX030_ROOT -cne [IO.Path]::Combine('@ROOT@',$name) -or $env:EX030_H2_START -cnotmatch '^[1-9][0-9]{0,17}\z') {
        throw '非本次现场环境'
    }
    $slot = [IO.Path]::Combine('@BASE@',$name)
    $plan = Read-H2Binding ($slot+'.plan.json') $env:EX030_H2_PLAN
    $entry = Read-H2Binding ([IO.Path]::Combine($slot,'entry-consumed.json')) $env:EX030_H2_ENTRY
    if ($plan.scope -cne 'h2-external-once' -or $plan.scenario -cne 'H2' -or $plan.name -cne $name -or
        $plan.dispatch_allowed -isnot [bool] -or !$plan.dispatch_allowed -or $plan.candidate -cne '@PIN@' -or
        $plan.target -cne '@IMAGE@' -or $plan.start -isnot [string] -or $plan.start -cne $env:EX030_H2_START -or
        $entry.start -isnot [string] -or $entry.start -cne $plan.start -or $entry.mode -cne '--external-h2' -or
        $entry.image -cne $plan.target -or $entry.nonce -cne $name.Substring(6) -or $entry.slot -cne $slot.Replace('\','/') -or
        $entry.pid -isnot [string] -or $entry.pid -cne $env:EX030_TARGET_PID -or $entry.birth -isnot [string] -or
        $entry.birth -cne $env:EX030_TARGET_BIRTH) { throw 'H2 计划与原入口不符' }
    $null = Get-CalibrationProcess ('pid:'+$entry.pid)
    if (![H2Budget]::Initialize([long]$plan.start)) { throw '准备期限已到或起点异常' }
    # 同一槽不能重开提供方。此标记不替代上层现场计划的独占消费。
    $file = [IO.File]::Open([IO.Path]::Combine($slot,'provider-used.sha256'),[IO.FileMode]::CreateNew,
                           [IO.FileAccess]::Write,[IO.FileShare]::None)
    try {
        $bytes = [Text.Encoding]::ASCII.GetBytes($env:EX030_H2_ENTRY)
        $file.Write($bytes,0,$bytes.Length)
        $file.Flush($true)
    } finally { $file.Dispose() }
    $script:h2Dispatch = $true
    $script:transitionLive = $true
}

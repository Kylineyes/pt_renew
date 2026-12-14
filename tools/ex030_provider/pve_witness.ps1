param(
    [Parameter(Mandatory=$true)][string]$Root,
    [int]$ServerId = 0,
    [int]$SidecarId = 0,
    [int]$ProviderId = 0
)
# 仅检查本次私有目录及由父进程在作业内持有的三个进程。禁止输出未筛选的系统信息。
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$me = [Security.Principal.WindowsIdentity]::GetCurrent().User
$allowed = @($me.Value, 'S-1-3-4', 'S-1-5-18', 'S-1-5-32-544')
$paths = @('.', 'bin', 'bin\orca.exe', 'bin\runtime.ps1', 'bin\orca-launcher.cfg', 'profile')
if ($ServerId) { $paths += 'profile\orca-runtime.json' }
foreach ($part in $paths) {
    $path = Join-Path $Root $part
    $item = Get-Item -LiteralPath $path -Force
    if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw '私有路径重定向' }
    $acl = Get-Acl -LiteralPath $path
    if ($acl.GetOwner([Security.Principal.SecurityIdentifier]) -ne $me) { throw '所有者不符' }
    $ownerAccess = $false
    foreach ($rule in $acl.GetAccessRules($true,$true,[Security.Principal.SecurityIdentifier])) {
        $sid = $rule.IdentityReference.Value
        if ($rule.AccessControlType -ne 'Allow' -or $sid -notin $allowed) { throw '非预期授权' }
        if ($sid -in @($me.Value,'S-1-3-4') -and $rule.FileSystemRights -eq 'FullControl' -and
            -not ($rule.PropagationFlags -band [Security.AccessControl.PropagationFlags]::InheritOnly)) {
            $ownerAccess = $true
        }
    }
    if (-not $ownerAccess) { throw '缺少私有授权' }
}
$rows = @()
if ($ServerId) {
    if ($SidecarId -le 0 -or $ProviderId -le 0) { throw '常驻身份不完整' }
    foreach ($number in @($ServerId,$SidecarId,$ProviderId)) {
        $row = Get-CimInstance -ClassName Win32_Process -Filter "ProcessId=$number" -Property ProcessId,ParentProcessId,CommandLine,CreationDate -OperationTimeoutSec 5
        if ($row.ProcessId -ne $number -or -not $row.CommandLine) { throw '无法核实原进程' }
        # 只交给本次父进程比较；不落盘原始命令行。
        $rows += @{pid=$number; parent=[int]$row.ParentProcessId; birth=$row.CreationDate.ToFileTimeUtc(); command=$row.CommandLine}
    }
}
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
[Console]::WriteLine((ConvertTo-Json -Compress -Depth 4 -InputObject @{checked=$paths.Count; rows=$rows}))

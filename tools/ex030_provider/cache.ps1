# 由 build.py 嵌入固定版本的只读校准副本。禁止将它装入正常运行实例。
Add-Type -AssemblyName WindowsBase
Add-Type -ReferencedAssemblies @(
    'System.dll',
    [Windows.Rect].Assembly.Location,
    [Windows.Automation.AutomationElement].Assembly.Location,
    [Windows.Automation.AutomationIdentifier].Assembly.Location
) -TypeDefinition @'
@@READER@@
'@

function Get-CalibrationHandshake {
    $caps = Get-OrcaHandshake
    foreach ($group in @('apps','actions','surfaces','input')) {
        foreach ($p in $caps.supports.$group.PSObject.Properties) { $p.Value = $false }
    }
    $caps.supports.windows.list = $false
    $caps.supports.windows.targetByIndex = $false
    $caps.supports.observation.screenshot = $false
    $caps
}

function Assert-CalibrationRequest($op) {
    if ($op -isnot [pscustomobject] -or $op.tool -isnot [string]) { throw '校准请求格式不符' }
    if ($op.tool -ceq 'handshake') { return }
    $fields = @('tool','requestId','app','windowId','noScreenshot','windowIndex','root','restoreWindow')
    foreach ($p in $op.PSObject.Properties) {
        if ($p.Name -cnotin $fields) { throw '不接受其它校准参数' }
    }
    if ($op.tool -cne 'get_app_state' -or $op.app -isnot [string] -or
        $op.app -cnotmatch '^pid:[1-9][0-9]{0,8}\z' -or
        ($op.requestId -isnot [long] -and $op.requestId -isnot [int]) -or $op.requestId -lt 0 -or
        ($op.windowId -isnot [long] -and $op.windowId -isnot [int]) -or $op.windowId -le 0 -or
        $op.noScreenshot -isnot [bool] -or !$op.noScreenshot -or
        ($null -ne $op.restoreWindow -and ($op.restoreWindow -isnot [bool] -or $op.restoreWindow)) -or
        $null -ne $op.root -or $null -ne $op.windowIndex) { throw '仅允许无图、无激活、指定窗口的整树读取' }
}

function Assert-CalibrationProcess($target) {
    $expected = '@@EXE@@'
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        $hash = [BitConverter]::ToString($sha.ComputeHash([IO.File]::ReadAllBytes($expected))).Replace('-', '')
    } finally { $sha.Dispose() }
    if ($target.HasExited -or $target.Id.ToString() -cne $env:EX030_TARGET_PID -or
        $target.StartTime.ToFileTimeUtc().ToString() -cne $env:EX030_TARGET_BIRTH -or
        $target.MainModule.FileName -ine $expected -or
        $hash -ine '@@SHA@@') {
        throw '目标不是本次独立校准进程'
    }
    $level = [OrcaDesktopWin32]::GetProcessIntegrityLevel($target.Id)
    if ($level -lt 0 -or $level -ne [OrcaDesktopWin32]::GetProcessIntegrityLevel($PID)) {
        throw '进程完整性未知或不一致'
    }
    Assert-OrcaProcessAllowed $target
}

function Get-CalibrationProcess([string]$query) {
    if ($env:EX030_TARGET_PID -cnotmatch '^[1-9][0-9]{0,8}\z' -or
        $env:EX030_TARGET_BIRTH -cnotmatch '^[1-9][0-9]{15,18}\z' -or
        $query -cne ('pid:' + $env:EX030_TARGET_PID)) { throw '缺少本次原创建者绑定' }
    $target = [Diagnostics.Process]::GetProcessById([int]$env:EX030_TARGET_PID)
    Assert-CalibrationProcess $target
    $target
}

function Read-CalibrationTree($target, [IntPtr]$handle, $root, $frame) {
    if ($null -eq $frame -or $root.Current.ProcessId -ne $target.Id -or
        $root.Current.NativeWindowHandle -ne $handle.ToInt64()) { throw '校准根不符' }
    $path = $root.Current.AutomationId
    if ($path -cnotin @('QApplication.mainWindow','QApplication.moveTrackDialog')) { throw '不是校准窗口' }
    $node = [Ex030Node]::Capture($root, $target.Id, $MaxDepth, $MaxNodes)
    if ($node.AutomationId -cne $path -or $node.NativeWindowHandle -ne $handle.ToInt64()) {
        throw '缓存根改变'
    }
    $tree = Render-OrcaTree $node $frame $false
    Assert-CalibrationProcess $target
    if ($tree.truncation.truncated -or $root.Current.ProcessId -ne $target.Id -or
        $root.Current.NativeWindowHandle -ne $handle.ToInt64() -or $root.Current.AutomationId -cne $path -or
        (Resolve-OrcaTargetWindow $target $handle.ToInt64() $null) -ne $handle) { throw '树截断或窗口改变' }
    $tree
}

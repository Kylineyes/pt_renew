# 仅由 verify.py 在封闭标准输入的独立 PowerShell 中运行，点入已核验的固定候选。
$ErrorActionPreference = 'Stop'
if (![Console]::IsInputRedirected -or [Console]::In.Peek() -ne -1) { throw '离线回放要求空输入' }
$Samples = Join-Path $PSScriptRoot '../../../ex030-cache/probe'
. (Join-Path $PSScriptRoot '../runtime.ps1') -Serve

function Convert-SampleNode($row, [int]$processId) {
    $d = @{}
    foreach ($p in $row.PSObject.Properties) {
        if ($p.Name -ne 'depth' -and $null -ne $p.Value) { $d[[int]$p.Name] = $p.Value }
    }
    $d[30000] = [int[]]($d[30000] -split ':')
    $d[30002] = [int]$d[30002]
    $d[30003] = [Windows.Automation.ControlType]::LookupById([int]$d[30003])
    if ($d.Contains(30001)) {
        $r = $d[30001]
        $d[30001] = [Windows.Rect]::new($r[0],$r[1],($r[2]-$r[0]),($r[3]-$r[1]))
    }
    if ($d.Contains(30020)) { $d[30020] = [int]$d[30020] }
    if ($d.Contains(30070)) { $d[30070] = [Windows.Automation.ExpandCollapseState][int]$d[30070] }
    if ($d.Contains(30047)) { $d[30047] = [double]$d[30047] }
    # 旧 38 列未采这两项，合成取值只用于离线渲染，不能填回原证据。
    $d[30019] = $false
    $d[30048] = $true
    [Ex030Node]::FromFields($d,$processId)
}

function Assert-Synthetic {
    $data = @{30002=7; 30003=[Windows.Automation.ControlType]::Edit; 30000=[int[]]@(42,1);
        30004='编辑'; 30010=$true; 30019=$true; 30043=$true; 30045='合成值'}
    $node = [Ex030Node]::FromFields($data,7)
    if ((Get-OrcaValueText $node) -ne '[redacted]') { throw '密码属性未遮盖' }
    $data[30019] = $false
    $data[30005] = 'verification code'
    $node = [Ex030Node]::FromFields($data,7)
    if ((Get-OrcaValueText $node) -ne '[redacted]') { throw '敏感名称未遮盖' }
    $data[30005] = '普通'
    $data[30045] = 'x' * 501
    $node = [Ex030Node]::FromFields($data,7)
    if ((Get-OrcaValueText $node) -cne (('x' * 500)+'...')) { throw '长文本裁剪不符' }
    $data[30043] = $false
    $data[30033] = $true
    $data[30047] = [double]12
    foreach ($flag in @($true,$false)) {
        $data[30048] = $flag
        $node = [Ex030Node]::FromFields($data,7)
        if ((@(Get-OrcaActions $node) -contains 'SetValue') -eq $flag) { throw '范围可写性错误' }
    }
    foreach ($field in @(30048,30019,30010,30000,30002)) {
        $copy = $data.Clone(); $copy.Remove($field)
        $rejected = $false
        try { $null = [Ex030Node]::FromFields($copy,7) } catch { $rejected = $true }
        if (!$rejected) { throw '缺关键属性仍通过' }
    }
    $copy = $data.Clone(); $copy[30020] = 77
    $rejected = $false
    try { $null = [Ex030Node]::FromFields($copy,7) } catch { $rejected = $true }
    if (!$rejected) { throw '未拒绝原生编辑控件' }
    $node = [Ex030Node]::FromFields($data,7)
    $data[30000] = [int[]]@(42,2)
    $node.Children.Add([Ex030Node]::FromFields($data,7))
    $MaxNodes = 1
    if (!(Render-OrcaTree $node $null).truncation.truncated) { throw '未报告节点截断' }
    $MaxNodes = 1200; $MaxDepth = 0
    if (!(Render-OrcaTree $node $null).truncation.maxDepthReached) { throw '未报告深度截断' }
}
Assert-Synthetic
foreach ($phase in @('folded','expanded','loaded','main','menu','x','values')) {
    $file = Join-Path $Samples ($phase+'-batch.raw')
    $source = ConvertFrom-Json -InputObject ([IO.File]::ReadAllText($file))
    $stack = @{}
    foreach ($row in $source.rows) {
        $depth = [int]$row.depth
        $item = Convert-SampleNode $row $source.pid
        if ($depth -gt 0) { $stack[$depth-1].Children.Add($item) }
        $stack[$depth] = $item
    }
    $frame = $null
    if ($phase -in @('expanded','main')) {
        $other = Join-Path $Samples ($phase+'-tree.raw')
        $frame = (ConvertFrom-Json -InputObject ([IO.File]::ReadAllText($other))).result.snapshot.window
    }
    $result = Render-OrcaTree $stack[0] $frame $false
    Write-OrcaJson ([pscustomobject]@{ phase=$phase; tree=$result })
}

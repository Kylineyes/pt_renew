# 只测内存判定，绝不调用投递函数。加载脚本时已由父进程关闭标准输入。
$ErrorActionPreference = 'Stop'
if (![Console]::IsInputRedirected -or [Console]::In.Peek() -ne -1) { throw '需要已关闭的输入' }
. (Join-Path $PSScriptRoot 'runtime.ps1') -Serve
$rows = [IO.File]::ReadAllLines((Join-Path $PSScriptRoot 'selection.jsonl'))
if ($rows.Length -ne 49) { throw '未完成产品命中复核' }
$panel = [pscustomobject]@{automationId='QApplication.mainWindow.selectionDock.selectionText';value="尚未选择图元。`n"}
$canvas = [pscustomobject]@{automationId='QApplication.mainWindow.boardCanvas';isDisabled=$false;frame=$null}
$s = [pscustomobject]@{app=@{pid=123};windowId=77;coordinateSpace='window';snapshotId='before';
    truncation=@{truncated=$false};windowTitle='A.PCB · 工作副本 · 可另存为 · PT Renew';
    elements=@($panel,$canvas);windowBounds=@{width=2100;height=1300;x=-421;y=100}}
$op = @{app='pid:123';windowId=77;tool='click';requestId=2;restoreWindow=$false;noScreenshot=$true;
        click_count=1;mouse_button='left';windowBounds=$null}
$env:EX030_SELECT = 'select-ft-once'
$env:EX030_TARGET_PID = '123'
foreach ($line in $rows) {
    $r = ConvertFrom-Json -InputObject $line
    $canvas.frame = @{x=53;y=22;width=$r.w;height=$r.h}
    $op.x = [int]($r.x+53); $op.y = [int]($r.y+22)
    $script:selectionUsed = $false
    $null = Assert-SelectionRequest ([pscustomobject]$op) $s
}
function Reject([scriptblock]$probe) {
    try { & $probe } catch { return }
    throw '未拒绝反例'
}
Reject { Assert-SelectionRequest ([pscustomobject]$op) $s }
$bad = @(@{windowId=88},@{windowId=$true},@{app='pid:124'},@{tool='drag'},@{requestId='2'},
    @{x=($op.x+1)},@{y=($op.y-1)},@{click_count=2},@{mouse_button='right'},@{modifiers='ctrl'},
    @{element=0},@{windowIndex=0},@{root=1},@{restoreWindow=$true},@{noScreenshot=$false},@{windowBounds=@{}})
foreach ($patch in $bad) {
    $script:selectionUsed = $false
    $other = $op.Clone()
    foreach ($key in $patch.Keys) { $other[$key]=$patch[$key] }
    Reject { Assert-SelectionRequest ([pscustomobject]$other) $s }
    Reject { Assert-SelectionRequest ([pscustomobject]$op) $s }
}
$canvas.isDisabled=$true; Reject { Get-SelectionPoint $s }; $canvas.isDisabled=$false
$s.truncation.truncated=$true; Reject { Get-SelectionPoint $s }; $s.truncation.truncated=$false
$s.elements=@($canvas,$canvas,$panel); Reject { Get-SelectionPoint $s }; $s.elements=@($canvas,$panel)
$half = [long]([Diagnostics.Stopwatch]::Frequency/2)
if (![Ex030Foreground]::Fresh(1,$half) -or [Ex030Foreground]::Fresh(1,($half+1)) -or
    [Ex030Foreground]::Fresh(2,1) -or [Ex030Foreground]::Fresh(0,1)) { throw '计时边界错误' }
$ts = [Diagnostics.Stopwatch]::GetTimestamp()
$grant = 'select-ft-once:fake:12:'+$ts+':93'
$proof = Read-SelectionGrant $grant 'select-ft-once:fake:' $ts
if ($proof.thread -ne 12 -or $proof.start -ne $ts -or $proof.tick -ne 93) { throw '许可解析错误' }
Reject { Read-SelectionGrant $grant 'select-ft-once:wrong:' $ts }
Reject { Read-SelectionGrant $grant 'select-ft-once:fake:' ($ts-1) }
Reject { Read-SelectionGrant ($grant+"`n") 'select-ft-once:fake:' $ts }
Reject { Read-SelectionGrant 'select-ft-once:fake:12:1:93' 'select-ft-once:fake:' $ts }
$after = $s.PSObject.Copy(); $after.snapshotId = 'after'
$panel.value = [IO.File]::ReadAllText((Join-Path $PSScriptRoot 'ft.txt'))
Assert-SelectedTrack $s $after
Reject { Get-SelectionPoint $s }
$after.windowId = 78; Reject { Assert-SelectedTrack $s $after }; $after.windowId = 77
$after.snapshotId = 'before'; Reject { Assert-SelectedTrack $s $after }; $after.snapshotId = 'after'
$panel.value = $panel.value.Replace('附加字段：42','附加字段：43')
Reject { Assert-SelectedTrack $s $after }
Write-OrcaJson ([pscustomobject]@{points=$rows.Length;bad=$bad.Count;noInput=$true})

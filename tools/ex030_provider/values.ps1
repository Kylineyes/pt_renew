# 只允许两个原框内、已取得焦点的 QLineEdit。校验失败或写后回读失败均结束，不回落按键输入。
function Get-MoveField($s,[string]$axis,[string]$value) {
    $id = 'QApplication.moveTrackDialog.moveDelta'+$axis
    $items = @($s.elements | Where-Object { $_.automationId -ceq $id })
    if ($items.Count -ne 1 -or $items[0].className -cne 'QLineEdit' -or
        $items[0].controlType -cne 'ControlType.Edit' -or $items[0].isDisabled -ne $false -or
        $items[0].value -isnot [string] -or $items[0].value -cne $value -or
        'SetValue' -cnotin $items[0].actions -or !$items[0].runtimeId) { throw '移动字段不可用或值不符' }
    $items[0]
}

function Assert-FieldRequest($op,$s) {
    $i = $script:keyStep
    $script:keyStep = -1
    if ($i -notin @(2,4) -or !$s -or $env:EX030_PROBE_ONLY -or $env:EX030_KEYS -cne 'values' -or
        $op.tool -cne 'set_value' -or $op.requestId -ne 3+2*$i -or $op.value -isnot [string] -or
        $op.app -cne ('pid:'+$s.app.pid) -or $op.app -cne ('pid:'+$env:EX030_TARGET_PID) -or
        $op.windowId -ne $s.windowId -or $op.noScreenshot -isnot [bool] -or !$op.noScreenshot -or
        $op.restoreWindow -isnot [bool] -or $op.restoreWindow -or $null -ne $op.windowBounds -or
        $s.truncation.truncated -ne $false -or $s.elements.Count -ne 13) { throw '写入阶段或快照变化' }
    foreach ($name in @('requestId','windowId')) {
        if (($op.$name -isnot [int] -and $op.$name -isnot [long]) -or $op.$name -le 0) { throw '写入标识非法' }
    }
    $names = @($op.PSObject.Properties.Name | Sort-Object) -join ','
    if ($names -cne 'app,element,noScreenshot,requestId,restoreWindow,tool,value,windowBounds,windowId') { throw '写入参数变化' }
    $x = if ($i -eq 2) { '0' } else { '20' }
    $fields = @((Get-MoveField $s 'X' $x),(Get-MoveField $s 'Y' '0'))
    $expected = if ($i -eq 2) { '20' } else { '15' }
    $old = $fields[($i/2-1)]
    if ($op.value -cne $expected -or (ConvertTo-Json -InputObject $op.element -Depth 10 -Compress) -cne
        (ConvertTo-Json -InputObject $old -Depth 10 -Compress)) { throw '不是当前读数的原字段或目标值' }
    $i
}

function Invoke-CalibrationValue($op) {
    $s = $script:lastRead
    $script:lastRead = $null
    $i = Assert-FieldRequest $op $s
    $target = Get-CalibrationProcess $op.app
    Assert-OrcaInputAllowed $target
    $h = Resolve-OrcaTargetWindow $target $op.windowId $null
    Assert-OrcaKeyboardFocus $h $op $null $target
    $key = if ($i -eq 2) { 'set-x' } else { 'set-y' }
    $dir = [IO.Path]::GetDirectoryName($PSScriptRoot)
    if ($dir -cne $env:EX030_ROOT) { throw '目录变化' }
    $used = [IO.Path]::Combine($dir,$key+'-key.used')
    [IO.File]::Move([IO.Path]::Combine($dir,$key+'-key.once'),$used)
    $line = [IO.File]::ReadAllText($used)
    $prefix = "$($key):$($s.snapshotId):$($target.Id):$($env:EX030_TARGET_BIRTH):$($op.windowId):$($op.element.index):$($op.value):"
    if (!$line.StartsWith($prefix,[StringComparison]::Ordinal) -or
        $line.Substring($prefix.Length) -cnotmatch '^([1-9][0-9]{0,9}):([1-9][0-9]{0,17}):([0-9]{1,10})\z') { throw '字段许可与快照不符' }
    $thread = [uint32]$Matches[1]; $start = [long]$Matches[2]; $tick = [uint32]$Matches[3]
    if ($start -gt $script:readStart) { throw '不允许重置起点' }
    $focus = [Windows.Automation.AutomationElement]::FocusedElement
    $current = $focus.Current
    if ($current.ProcessId -ne $target.Id -or !$current.IsEnabled -or !$current.HasKeyboardFocus -or
        $current.IsPassword -or $current.ClassName -cne 'QLineEdit' -or $current.AutomationId -cne $op.element.automationId -or
        !(Test-OrcaSameRuntimeId $focus.GetRuntimeId() $op.element.runtimeId)) { throw '字段焦点变化' }
    $pattern = $focus.GetCurrentPattern([Windows.Automation.ValuePattern]::Pattern)
    if ($pattern.Current.IsReadOnly -or $pattern.Current.Value -cne '0' -or
        [Ex030KeyGuard]::OwnedDialog($script:mainHandle,$target.Id) -ne $h.ToInt32()) { throw '字段已变化或只读' }
    $issued = [Ex030KeyGuard]::Before($key,$h,$script:mainHandle,[IntPtr]::Zero,$target.Id,$thread,$start,$tick)
    if ($issued -le 0) { throw '写前焦点、进程、输入标记或期限不符' }
    $pattern.SetValue($op.value)
    [IO.File]::WriteAllText([IO.Path]::Combine($dir,'trace',$key+'-key.qpc'),$issued.ToString())
    $after = New-OrcaSnapshot $op.app $null $op.windowId $null
    if ($after.windowId -ne $s.windowId -or $after.app.pid -ne $target.Id -or !$after.snapshotId -or
        $after.snapshotId -eq $s.snapshotId -or $after.truncation.truncated -or $after.elements.Count -ne 13 -or
        [Ex030KeyGuard]::OwnedDialog($script:mainHandle,$target.Id) -ne $h.ToInt32()) { throw '没有原框新回执' }
    $y = if ($i -eq 2) { '0' } else { '15' }
    $fields = @((Get-MoveField $after 'X' '20'),(Get-MoveField $after 'Y' $y))
    if (!(Test-OrcaSameRuntimeId $fields[($i/2-1)].runtimeId $op.element.runtimeId)) { throw '字段身份变化' }
    $script:keyStep = $i+1
    [pscustomobject]@{ok=$true; snapshot=$after; action=[pscustomobject]@{
        path='accessibility'; actionName='setValue'; fallbackReason=$null; delivery='foreground'
    }}
}

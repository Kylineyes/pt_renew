param(
    [Parameter(Mandatory)][string]$Slot,
    [string]$QtPrefix = (Join-Path $HOME 'scoop\apps\qt6-msvc\current')
)

$ErrorActionPreference = 'Stop'
$runner = Join-Path $PSScriptRoot '../tools/qa_local.py'
& (Join-Path $PSScriptRoot 'Enter-QtEnv.ps1') -QtPrefix $QtPrefix -BuildAction {
    & python -X utf8 -I -B $runner run $Slot
    if ($LASTEXITCODE -ne 0) { throw "独立源码回归失败：$Slot" }
}

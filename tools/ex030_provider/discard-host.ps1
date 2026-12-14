param([ValidateSet('shell','shell-root','shell-shape')][string]$Key)
$ErrorActionPreference = 'Stop'
$folder = Join-Path $PSScriptRoot '../../.local-analysis/acceptance-wave/ex030-orca/pve/p2/discard-probe/host'
$null = [Reflection.Assembly]::LoadFrom((Join-Path $folder "$Key/keys-read.exe"))
exit [Reader]::Main([string[]]@('business','batch'))

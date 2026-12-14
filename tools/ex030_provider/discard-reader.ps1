param([ValidateSet('business','exit')][string]$Phase)
$ErrorActionPreference = 'Stop'
$null = [Reflection.Assembly]::LoadFrom((Join-Path $PSScriptRoot 'keys-read.exe'))
exit [Reader]::Main([string[]]@($Phase,'batch'))

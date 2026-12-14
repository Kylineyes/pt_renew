param([ValidateSet('business','exit')][string]$Phase)
$ErrorActionPreference = 'Stop'
$image = Join-Path $PSScriptRoot 'keys-read.exe'
$sha = [Security.Cryptography.SHA256]::Create()
try {
    if ([BitConverter]::ToString($sha.ComputeHash([IO.File]::ReadAllBytes($image))).Replace('-', '') -ine '@READER_SHA@') { exit 3 }
} finally { $sha.Dispose() }
$null = [Reflection.Assembly]::LoadFrom($image)
exit [Reader]::Main([string[]]@($Phase,'batch'))

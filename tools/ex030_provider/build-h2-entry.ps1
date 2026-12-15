# 在新目录编译公共入口，并链接两个不能互换的端点。不运行目标。
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$folder = (Get-Location).Path
if ((Split-Path -Parent $folder) -ne (Join-Path $root 'build/ex030-h2-entry')) { throw '入口构建目录不符' }
$commands = Get-Content -LiteralPath ./commands.json -Raw -Encoding UTF8 | ConvertFrom-Json
$qt = Join-Path $HOME 'scoop/apps/qt6-msvc/current'
& (Join-Path $root 'scripts/Enter-QtEnv.ps1') -QtPrefix $qt -BuildAction {
    $cl = (Get-Command cl.exe).Source
    $link = (Get-Command link.exe).Source
    $cp = @([Console]::InputEncoding.CodePage,[Console]::OutputEncoding.CodePage)
    [ordered]@{cl=$cl; argv=$commands.argv; links=$commands.links; link=$link; cwd=$folder.Replace('\','/');
        msvc=$env:VCToolsVersion; sdk=$env:WindowsSDKVersion; cp=$cp} | ConvertTo-Json -Depth 6
    $flags = $commands.argv
    & $cl @flags
    if ($LASTEXITCODE -ne 0) { throw '入口编译失败' }
    foreach ($flags in $commands.links) {
        & $link @flags
        if ($LASTEXITCODE -ne 0) { throw '入口链接失败' }
    }
}

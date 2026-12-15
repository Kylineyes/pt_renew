# 独立 P2 探针：仅连接现成产品库，不运行探针或改变执行策略。
param([string]$RepoRoot, [switch]$Values, [switch]$CommitProbe, [switch]$LiveCommit, [switch]$Chain, [switch]$Discard, [switch]$Continuation, [switch]$Finish, [switch]$Transition, [switch]$Late)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false

# 放在忽略交付目录或 tools/ex030_provider 中均可运行。
if (!$RepoRoot) {
    $candidate = Get-Item -LiteralPath $PSScriptRoot
    while ($candidate -and !(Test-Path -LiteralPath (Join-Path $candidate.FullName 'scripts/Enter-QtEnv.ps1'))) {
        $candidate = $candidate.Parent
    }
    if (!$candidate) { throw '找不到项目根目录，请指定 -RepoRoot' }
    $RepoRoot = $candidate.FullName
}
$root = (Resolve-Path -LiteralPath $RepoRoot).Path
$source = Join-Path $PSScriptRoot 'KeyboardProbe.cpp'
$base = Join-Path $root 'build/ex030-target'
$build = Join-Path $root $(if ($Values) { 'build/ex030-p2-values' } else { 'build/ex030-p2-keys' })
if ($CommitProbe) {
    if ($Values) { throw '提交时序自检与字段校准不能混用' }
    $source = Join-Path $PSScriptRoot 'CommitProbe.cpp'
    $build = Join-Path $root 'build/ex030-p2-commit'
}
if ($LiveCommit) {
    if ($Values -or $CommitProbe) { throw '现场提交只允许独立构建' }
    $source = Join-Path $PSScriptRoot 'LiveCommit.cpp'
    $build = Join-Path $root 'build/ex030-p2-submit-focus'
}
if ($Chain) {
    if ($Values -or $CommitProbe -or $LiveCommit) { throw '串联探针只允许独立构建' }
    $source = Join-Path $PSScriptRoot 'ChainProbe.cpp'
    $build = Join-Path $root 'build/ex030-p2-chain'
}
if ($Discard -or $Continuation -or $Finish -or $Transition -or $Late) {
    $modes = @($Discard, $Continuation, $Finish, $Transition, $Late) | Where-Object { $_.IsPresent }
    if (@($modes).Count -ne 1 -or $Values -or $CommitProbe -or $LiveCommit -or $Chain) {
        throw '放弃、续行、正常收尾与转场探针只允许独立构建'
    }
    $source = Join-Path $PSScriptRoot 'DiscardProbe.cpp'
    $build = Join-Path $root $(if ($Late) { 'build/ex030-p2-late-control' } elseif ($Transition) { 'build/ex030-p2-transition' } elseif ($Finish) { 'build/ex030-p2-finish' }
        elseif ($Continuation) { 'build/ex030-p2-continuation' } else { 'build/ex030-p2-discard' })
}
$temp = Join-Path $build 'tmp'
$qt = Join-Path $HOME 'scoop/apps/qt6-msvc/6.12.0'
$name = if ($Discard -or $Continuation -or $Finish -or $Transition -or $Late) { 'discard' } elseif ($LiveCommit) { 'submit' } elseif ($CommitProbe) { 'commit' } else { 'keys' }
$exe = Join-Path $build "$name.exe"
$productLibs = @('pt_ui.lib', 'pt_geometry.lib', 'pt_core.lib') | ForEach-Object { Join-Path $base $_ }
foreach ($item in @($source) + $productLibs) {
    if (!(Test-Path -LiteralPath $item -PathType Leaf)) { throw "缺少输入：$item" }
}
if ((Get-Item -LiteralPath (Join-Path $qt 'bin/Qt6Core.dll')).VersionInfo.FileVersion -ne '6.12.0.0') {
    throw 'Qt 版本不是 6.12.0'
}
if (Test-Path -LiteralPath $exe) { throw '独立构建槽已有探针，不覆盖' }
New-Item -ItemType Directory -Path $temp -Force | Out-Null
$env:TEMP = $temp
$env:TMP = $temp
$env:QT_QPA_PLATFORM = 'offscreen'
& (Join-Path $root 'scripts/Enter-QtEnv.ps1') -QtPrefix $qt -BuildAction {
    $defines = if ($Late) { '/DEX030_LATE_CONTROL' } elseif ($Values) { '/DEX030_VALUES' } else { '/UEX030_VALUES' }
    $modules = @('Core', 'Gui', 'Widgets', 'Concurrent', 'Test')
    $headers = $modules | ForEach-Object { "/I$env:QTDIR/include/Qt$_" }
    $qtLibs = $modules | ForEach-Object { Join-Path $env:QTDIR "lib/Qt6$_.lib" }
    $obj = Join-Path $build "$name.obj"
    Push-Location -LiteralPath $temp
    try {
        & cl.exe $defines /nologo /MD /O2 /utf-8 /permissive- /EHsc /Zc:__cplusplus /std:c++17 /DUNICODE /D_UNICODE /DNDEBUG /DQT_NO_DEBUG /DQT_WIDGETS_LIB /DQT_GUI_LIB /DQT_CORE_LIB /DQT_TESTLIB_LIB "/I$root/src" "/I$root/tests" "/I$env:QTDIR/include" @headers $source "/Fo$obj" "/Fe$exe" /link /SUBSYSTEM:CONSOLE @productLibs @qtLibs advapi32.lib user32.lib
        if ($LASTEXITCODE -ne 0) { throw '键盘校准探针编译失败' }
    } finally { Pop-Location }
}
(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash

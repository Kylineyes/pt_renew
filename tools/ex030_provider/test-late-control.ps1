# 仅限合成 A 的离屏布局实验，不启动现场桥、正式宿主或可见平台。
param([Parameter(Mandatory)][ValidatePattern('^[a-z0-9-]{1,24}$')][string]$Run)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$qt = Join-Path $HOME 'scoop/apps/qt6-msvc/6.12.0'
$base = Join-Path $root '.local-analysis/acceptance-wave/ex030-orca/pve/p2'
$evidence = Join-Path $base "transition/late-$Run"
$out = Join-Path $root "build/ex030-p2-late/$Run"
$exe = Join-Path $out 'late.exe'
$source = Join-Path $PSScriptRoot 'LateControlTest.cpp'
$inputFile = Join-Path $base 'chain-probe/full/A.PCB'
$sha = '92f1a18c0a7cd84b847431be564a9229b685cee9a626acb2e86c3d3ff10490dd'
if ((Test-Path $evidence) -or (Test-Path $out) -or (Get-FileHash $inputFile).Hash -ine $sha) {
    throw '已有记录、构建目录冲突或合成夹具不符'
}
function Test-Cohort {
    & python -X utf8 -I -S -B (Join-Path $PSScriptRoot 'h2_candidate.py') --verify bbb6004e91f05bf42db2212a13c06e12ed8b54c88cea9a048e7c79583b1c41e0 | Out-Null
    if ($LASTEXITCODE -ne 0) { throw '候选及三库同批核验失败' }
}
Test-Cohort
$null = New-Item -ItemType Directory -Path $out,$evidence
$env:TMP = $env:TEMP = $out
$env:QT_QPA_PLATFORM = 'offscreen'
$env:QT_PLUGIN_PATH = Join-Path $qt 'plugins'
$env:QT_QPA_PLATFORM_PLUGIN_PATH = Join-Path $qt 'plugins/platforms'
& (Join-Path $root 'scripts/Enter-QtEnv.ps1') -QtPrefix $qt -BuildAction {
    $modules = @('Core','Gui','Widgets','Concurrent')
    $includes = $modules | ForEach-Object { "/I$env:QTDIR/include/Qt$_" }
    $libs = $modules | ForEach-Object { "$env:QTDIR/lib/Qt6$_.lib" }
    $product = 'pt_ui','pt_geometry','pt_core' | ForEach-Object { "$root/build/ex030-target/$_.lib" }
    Push-Location $out
    try {
        & cl.exe /nologo /MD /O2 /utf-8 /permissive- /EHsc /Zc:__cplusplus /std:c++17 /DUNICODE /D_UNICODE /DNDEBUG /DQT_NO_DEBUG /DQT_WIDGETS_LIB /DQT_GUI_LIB /DQT_CORE_LIB "/I$root/src" "/I$env:QTDIR/include" @includes $source "/Fe$exe" /link /SUBSYSTEM:CONSOLE @product @libs advapi32.lib user32.lib
        if ($LASTEXITCODE -ne 0) { throw '离屏测试编译失败' }
    } finally { Pop-Location }
}
Test-Cohort
$env:PATH = "$qt/bin;"+$env:PATH
$cases = [ordered]@{normal=0;'cancel-exit'=0;'early-show'=10;'early-close'=10;'reject-live'=2}
foreach ($case in $cases.Keys) {
    $slot = (New-Item -ItemType Directory -Path (Join-Path $evidence $case)).FullName
    Copy-Item -LiteralPath $inputFile -Destination (Join-Path $slot 'A.PCB')
    $p = Start-Process -FilePath $exe -WorkingDirectory $slot -NoNewWindow -PassThru -ArgumentList $case -RedirectStandardOutput "$slot/out.log" -RedirectStandardError "$slot/err.log"
    if (!$p.WaitForExit(15000)) { $p.Kill(); $p.WaitForExit(); throw '离屏测试超时，已停止该测试进程' }
    $p.WaitForExit()
    $code = $p.ExitCode
    if ($code -ne $cases[$case] -or (Get-FileHash "$slot/A.PCB").Hash -ine $sha) { throw "用例拒绝：$case，退出 $code" }
    $text = [IO.File]::ReadAllText("$slot/err.log")
    if (($case -eq 'early-show' -and !$text.Contains('控制窗提前或重复显示')) -or
        ($case -eq 'early-close' -and !$text.Contains('非按钮触发的关窗'))) { throw "非预期拒绝：$case" }
    Write-Output "$case $code"
}
Get-FileHash $source,$exe,$inputFile | Format-List

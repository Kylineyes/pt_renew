# 离屏关板与页签对照，或构建关闭入口的 Windows 校准候选。固定同批三库。不运行发行程序或 H2，不接收板图路径。
param([Parameter(Mandatory)][ValidatePattern('^v[1-9][0-9]{0,3}$')][string]$Run, [switch]$TabFocus, [switch]$Sampler, [switch]$WindowsCandidate)
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
$PSNativeCommandUseErrorActionPreference = $false
$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$qt = Join-Path $HOME 'scoop/apps/qt6-msvc/6.12.0'
$flags = @()
$entry = @()
if ($WindowsCandidate) {
    if ($TabFocus -or $Sampler) { throw '可见候选与离屏入口互斥' }
    $buildName = 'ex030-cli-tab-visible'
    $task = 'cli-tab-visible'
    $name = 'tab-windows'
    $source = Join-Path $PSScriptRoot 'CliTabFocusTest.cpp'
    $entry = @((Join-Path $PSScriptRoot 'CliTabClosed.cpp'))
    $flags = @('/DPT_TAB_SAMPLER','/DPT_TAB_WINDOWS','/GL-')
} elseif ($Sampler) {
    if ($TabFocus) { throw '独立采样与原焦点测试不能混用' }
    $buildName = 'ex030-cli-tab-sampler'
    $task = 'cli-tab-sampler'
    $name = 'sampler'
    $source = Join-Path $PSScriptRoot 'CliTabFocusTest.cpp'
    $flags = @('/DPT_TAB_SAMPLER')
} elseif ($TabFocus) {
    $buildName = 'ex030-cli-tab-focus'
    $task = 'cli-tab-focus'
    $name = 'tab-focus'
    $source = Join-Path $PSScriptRoot 'CliTabFocusTest.cpp'
    $cases = @('letter','search','menu','net','escape','letter-b','windows')
} else {
    $buildName = 'ex030-cli-order'
    $task = 'cli-close-order'
    $name = 'order'
    $source = Join-Path $PSScriptRoot 'CliCloseOrderTest.cpp'
    $cases = @('queued','ready','installed','mapped','notify','net-only','b-pending','b-first')
}
$out = Join-Path $root "build/$buildName/$Run"
$evidence = Join-Path $root ".local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/$task/$Run"
$exe = Join-Path $out "$name.exe"
$product = 'pt_ui','pt_geometry','pt_core' | ForEach-Object { "$root/build/ex030-target/$_.lib" }
function Test-Cohort {
    & python -X utf8 -I -S -B (Join-Path $PSScriptRoot 'h2_candidate.py') --verify bbb6004e91f05bf42db2212a13c06e12ed8b54c88cea9a048e7c79583b1c41e0 | Out-Null
    if ($LASTEXITCODE -ne 0) { throw '产品库和源码同批核验失败' }
}
if ((Test-Path $out) -or (Test-Path $evidence)) { throw '保留旧输出，不重复执行同名批次' }
Test-Cohort
$null = New-Item -ItemType Directory -Path $out,$evidence
$env:TEMP = $env:TMP = $out
$env:QT_QPA_PLATFORM = 'offscreen'
$env:QT_PLUGIN_PATH = Join-Path $qt 'plugins'
$env:QT_QPA_PLATFORM_PLUGIN_PATH = Join-Path $qt 'plugins/platforms'
$env:QT_FORCE_STDERR_LOGGING = '1'
& (Join-Path $root 'scripts/Enter-QtEnv.ps1') -QtPrefix $qt -BuildAction {
    $modules = @('Core','Gui','Widgets','Concurrent','Test')
    $includes = $modules | ForEach-Object { "/I$env:QTDIR/include/Qt$_" }
    $libs = $modules | ForEach-Object { "$env:QTDIR/lib/Qt6$_.lib" }
    Push-Location $out
    try {
        & cl.exe /nologo /MD /O2 /utf-8 /permissive- /EHsc /Zc:__cplusplus /std:c++17 /DUNICODE /D_UNICODE /DNDEBUG /DQT_NO_DEBUG /DQT_WIDGETS_LIB /DQT_GUI_LIB /DQT_CORE_LIB /DQT_TESTLIB_LIB "/I$root/src" "/I$root/tests" "/I$env:QTDIR/include" @includes @flags $source @entry "/Fe$exe" /link /SUBSYSTEM:CONSOLE @product @libs advapi32.lib user32.lib
        if ($LASTEXITCODE -ne 0) { throw '离屏关板对照编译失败' }
    } finally { Pop-Location }
}
Test-Cohort
$env:PATH = "$qt/bin;"+$env:PATH
$inputs = @($source,(Join-Path $PSScriptRoot 'CliProbeCommon.h'),$PSCommandPath,$exe) + $product
if ($Sampler) {
    $inputs += @((Join-Path $PSScriptRoot 'CliTabSampler.h'),(Join-Path $root 'tools/cli_tab_sampler.py'))
}
if ($WindowsCandidate) {
    $inputs += $entry + @((Join-Path $PSScriptRoot 'CliTabSampler.h'),(Join-Path $root 'tests/FileDialogTestEnvironment.h'),
        (Join-Path $root 'tools/cli_tab_visible.py'),(Join-Path $root 'tools/cli_tab_sampler.py'),(Join-Path $root 'tools/cli_tab_joint.py'),
        (Join-Path $root 'tools/audit_cli_tab_sampler.py'),(Join-Path $root 'tools/audit_cli_uia_fields.py'))
}
$hashes = Get-FileHash -LiteralPath $inputs | Select-Object Path,Hash
$hashes | ConvertTo-Json | Set-Content -LiteralPath "$evidence/files.json" -Encoding utf8NoBOM
if ($Sampler -or $WindowsCandidate) {
    $verify = if ($WindowsCandidate) { 'tools/cli_tab_visible.py' } else { 'tools/cli_tab_sampler.py' }
    & python -X utf8 -I -S -B (Join-Path $root $verify) $Run
    if ($LASTEXITCODE -ne 0) { throw '采样交接离线验证失败' }
    if (Compare-Object $hashes (Get-FileHash -LiteralPath $inputs) -Property Path,Hash) { throw '采样来源发生变化' }
    Test-Cohort
    return
}
$failed = 0
foreach ($case in $cases) {
    $p = Start-Process -FilePath $exe -WorkingDirectory $out -NoNewWindow -PassThru -ArgumentList $case -RedirectStandardOutput "$evidence/$case.jsonl" -RedirectStandardError "$evidence/$case.stderr"
    if (!$p.WaitForExit(20000)) { $p.Kill(); $p.WaitForExit(); throw "离屏检查器超时：$case" }
    $p.WaitForExit()
    $code = $p.ExitCode
    [IO.File]::WriteAllText("$evidence/$case.exit",[string]$code)
    $expected = if ($case -eq 'windows') { 2 } else { 0 }
    if ($code -ne $expected) { $failed++ }
    Write-Output "$case $code"
}
if (Compare-Object $hashes (Get-FileHash -LiteralPath $inputs) -Property Path,Hash) { throw '输入或映像发生变化' }
Test-Cohort
if ($failed) { throw "离屏关板对照失败：$failed 项" }

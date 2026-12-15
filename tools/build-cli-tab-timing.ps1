# 生成独立分段计时批。离屏对照与 Windows 关闭入口共用采样逻辑，不提供可见运行。
param([Parameter(Mandatory)][ValidatePattern('^v[1-9][0-9]{0,3}$')][string]$Run)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$qt = Join-Path $HOME 'scoop/apps/qt6-msvc/6.12.0'
$out = Join-Path $root "build/ex030-cli-tab-timing/$Run"
$slot = Join-Path $root ".local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/cli-tab-timing/$Run"
$script = Join-Path $PSScriptRoot 'cli_tab_timing.py'
$provider = Join-Path $PSScriptRoot 'ex030_provider'
$inputs = @($PSCommandPath,$script,"$provider/CliTabTimed.h","$provider/CliTabClosed.cpp","$provider/CliTabFocusTest.cpp",
    "$provider/CliProbeCommon.h","$provider/CliTabSampler.h","$root/tests/FileDialogTestEnvironment.h")
$product = 'pt_ui','pt_geometry','pt_core' | ForEach-Object { "$root/build/ex030-target/$_.lib" }
function Test-Cohort {
    & python -X utf8 -I -S -B "$provider/h2_candidate.py" --verify bbb6004e91f05bf42db2212a13c06e12ed8b54c88cea9a048e7c79583b1c41e0 | Out-Null
    if ($LASTEXITCODE -ne 0) { throw '产品源码或库已变更' }
}
if ((Test-Path $out) -or (Test-Path $slot)) { throw '必须使用新槽' }
Test-Cohort
$hashes = Get-FileHash -LiteralPath ($inputs + $product) | Select-Object Path,Hash
$null = New-Item -ItemType Directory -Path $out,$slot
$env:TEMP = $env:TMP = $out
$env:QT_QPA_PLATFORM = 'offscreen'
$env:QT_PLUGIN_PATH = "$qt/plugins"
$env:QT_QPA_PLATFORM_PLUGIN_PATH = "$qt/plugins/platforms"
$env:QT_FORCE_STDERR_LOGGING = '1'
& python -X utf8 -I -S -B $script derive $Run
if ($LASTEXITCODE -ne 0) { throw '采样派生失败' }
& (Join-Path $root 'scripts/Enter-QtEnv.ps1') -QtPrefix $qt -BuildAction {
    $modules = @('Core','Gui','Widgets','Concurrent','Test')
    $includes = $modules | ForEach-Object { "/I$env:QTDIR/include/Qt$_" }
    $libs = $modules | ForEach-Object { "$env:QTDIR/lib/Qt6$_.lib" }
    Push-Location $out
    try {
        foreach ($name in 'timing','tab-closed') {
            $flags = @('/DPT_TIMING_OFFLINE')
            $entry = @()
            if ($name -eq 'tab-closed') {
                $flags = @('/DPT_TAB_WINDOWS')
                $entry = @("$provider/CliTabClosed.cpp")
            }
            & cl.exe /nologo /MD /O2 /GL- /utf-8 /permissive- /EHsc /Zc:__cplusplus /std:c++17 /DUNICODE /D_UNICODE /DNDEBUG /DQT_NO_DEBUG /DQT_WIDGETS_LIB /DQT_GUI_LIB /DQT_CORE_LIB /DQT_TESTLIB_LIB /DPT_TAB_SAMPLER @flags "/I$provider" "/I$root/src" "/I$root/tests" "/I$env:QTDIR/include" @includes "$out/TimedFocus.cpp" @entry "/Fe$out/$name.exe" /link /SUBSYSTEM:CONSOLE @product @libs advapi32.lib user32.lib
            if ($LASTEXITCODE -ne 0) { throw "编译失败：$name" }
        }
    } finally { Pop-Location }
}
Test-Cohort
if (Compare-Object $hashes (Get-FileHash -LiteralPath ($inputs + $product)) -Property Path,Hash) { throw '编译期间来源变化' }
$hashes += Get-FileHash -LiteralPath @("$out/TimedFocus.cpp","$out/TimedSampler.h","$out/timing.exe","$out/tab-closed.exe") | Select-Object Path,Hash
$hashes | ConvertTo-Json | Set-Content -LiteralPath "$slot/files.json" -Encoding utf8NoBOM
$env:PATH = "$qt/bin;"+$env:PATH
& python -X utf8 -I -S -B $script test $Run
if ($LASTEXITCODE -ne 0) { throw '计时对照失败' }

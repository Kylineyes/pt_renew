# 布局只应用于独立探针。两个入口由同一份源码分别链接，构建阶段只允许执行离屏端。
param([Parameter(Mandatory)][ValidatePattern('^v[1-9][0-9]{0,3}$')][string]$Run)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$qt = Join-Path $HOME 'scoop/apps/qt6-msvc/6.12.0'
$out = Join-Path $root "build/ex030-cli-tab-layout/$Run"
$slot = Join-Path $root ".local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/cli-tab-layout/$Run"
$script = Join-Path $PSScriptRoot 'cli_tab_layout.py'
$provider = Join-Path $PSScriptRoot 'ex030_provider'
$timed = Join-Path $root 'build/ex030-cli-tab-timing/v1'
$inputs = @($PSCommandPath,$script,"$provider/CliTabTimed.h","$provider/CliTabEntry.cpp","$provider/CliProbeCommon.h",
    "$root/tests/FileDialogTestEnvironment.h","$timed/TimedFocus.cpp","$timed/TimedSampler.h",
    "$PSScriptRoot/cli_tab_timed_entry.py","$PSScriptRoot/cli_tab_timing.py","$PSScriptRoot/cli_tab_holder.py","$PSScriptRoot/audit_cli_tab_timed.py")
$product = 'pt_ui','pt_geometry','pt_core' | ForEach-Object { "$root/build/ex030-target/$_.lib" }
function Test-Cohort {
    & python -X utf8 -I -S -B "$provider/h2_candidate.py" --verify bbb6004e91f05bf42db2212a13c06e12ed8b54c88cea9a048e7c79583b1c41e0 | Out-Null
    if ($LASTEXITCODE -ne 0) { throw '产品源码或库已变更' }
}
if ((Test-Path $out) -or (Test-Path $slot)) { throw '必须使用新槽' }
Test-Cohort
$hashes = Get-FileHash -LiteralPath ($inputs + $product) | Select-Object Path,Hash
$null = New-Item -ItemType Directory -Path $out,$slot,"$out/offline","$out/windows"
$env:TEMP = $env:TMP = $out
$env:QT_QPA_PLATFORM = 'offscreen'
$env:QT_PLUGIN_PATH = "$qt/plugins"
$env:QT_QPA_PLATFORM_PLUGIN_PATH = "$qt/plugins/platforms"
$env:QT_FORCE_STDERR_LOGGING = '1'
& python -X utf8 -I -S -B $script derive $Run
if ($LASTEXITCODE -ne 0) { throw '前批来源核验失败' }
& (Join-Path $root 'scripts/Enter-QtEnv.ps1') -QtPrefix $qt -BuildAction {
    $modules = @('Core','Gui','Widgets','Concurrent','Test')
    $includes = $modules | ForEach-Object { "/I$env:QTDIR/include/Qt$_" }
    $libs = $modules | ForEach-Object { "$env:QTDIR/lib/Qt6$_.lib" }
    Push-Location $out
    try {
        foreach ($mode in 'offline','windows') {
            $flags = @('/DPT_TIMING_OFFLINE')
            $entry = @()
            $exe = "$out/offline/timing.exe"
            if ($mode -eq 'windows') {
                $flags = @('/DPT_TAB_WINDOWS')
                $entry = @("$provider/CliTabEntry.cpp")
                $exe = "$out/windows/tab-windows.exe"
            }
            & cl.exe /nologo /MD /O2 /GL- /utf-8 /permissive- /EHsc /Zc:__cplusplus /std:c++17 /DUNICODE /D_UNICODE /DNDEBUG /DQT_NO_DEBUG /DQT_WIDGETS_LIB /DQT_GUI_LIB /DQT_CORE_LIB /DQT_TESTLIB_LIB /DPT_TAB_SAMPLER @flags "/I$provider" "/I$root/src" "/I$root/tests" "/I$env:QTDIR/include" @includes "/I$timed" "$out/LayoutFocus.cpp" @entry "/Fe$exe" /link /SUBSYSTEM:CONSOLE @product @libs advapi32.lib user32.lib
            if ($LASTEXITCODE -ne 0) { throw "布局版编译失败：$mode" }
        }
    } finally { Pop-Location }
}
Test-Cohort
if (Compare-Object $hashes (Get-FileHash -LiteralPath ($inputs + $product)) -Property Path,Hash) { throw '编译期间来源变化' }
$hashes += Get-FileHash -LiteralPath @("$out/LayoutFocus.cpp","$out/offline/timing.exe","$out/windows/tab-windows.exe") | Select-Object Path,Hash
$hashes | ConvertTo-Json | Set-Content -LiteralPath "$slot/files.json" -Encoding utf8NoBOM
$env:PATH = "$qt/bin;"+$env:PATH
& python -X utf8 -I -S -B $script bind $Run
if ($LASTEXITCODE -ne 0) { throw '离屏验证或重绑失败' }

# 独立链接受控入口。旧关闭入口和离屏批的构建脚本及原件均保持不变。
param([Parameter(Mandatory)][ValidatePattern('^v[1-9][0-9]{0,3}$')][string]$Run)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$qt = Join-Path $HOME 'scoop/apps/qt6-msvc/6.12.0'
$out = Join-Path $root "build/ex030-cli-tab-entry/$Run"
$slot = Join-Path $root ".local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/cli-tab-entry/$Run"
$exe = Join-Path $out 'tab-windows.exe'
$provider = Join-Path $PSScriptRoot 'ex030_provider'
$inputs = @($PSCommandPath, "$provider/CliTabEntry.cpp", "$provider/CliTabFocusTest.cpp", "$provider/CliProbeCommon.h",
    "$provider/CliTabSampler.h", "$root/tests/FileDialogTestEnvironment.h", "$PSScriptRoot/cli_tab_visible.py",
    "$PSScriptRoot/cli_tab_sampler.py", "$PSScriptRoot/cli_tab_joint.py", "$PSScriptRoot/cli_tab_preload.py",
    "$PSScriptRoot/audit_cli_tab_visible.py", "$PSScriptRoot/audit_cli_tab_sampler.py", "$PSScriptRoot/audit_cli_uia_fields.py")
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
& (Join-Path $root 'scripts/Enter-QtEnv.ps1') -QtPrefix $qt -BuildAction {
    $modules = @('Core','Gui','Widgets','Concurrent','Test')
    $includes = $modules | ForEach-Object { "/I$env:QTDIR/include/Qt$_" }
    $libs = $modules | ForEach-Object { "$env:QTDIR/lib/Qt6$_.lib" }
    Push-Location $out
    try {
        & cl.exe /nologo /MD /O2 /GL- /utf-8 /permissive- /EHsc /Zc:__cplusplus /std:c++17 /DUNICODE /D_UNICODE /DNDEBUG /DQT_NO_DEBUG /DQT_WIDGETS_LIB /DQT_GUI_LIB /DQT_CORE_LIB /DQT_TESTLIB_LIB /DPT_TAB_WINDOWS /DPT_TAB_SAMPLER "/I$root/src" "/I$root/tests" "/I$env:QTDIR/include" @includes "$provider/CliTabEntry.cpp" "$provider/CliTabFocusTest.cpp" "/Fe$exe" /link /SUBSYSTEM:CONSOLE @product @libs advapi32.lib user32.lib
        if ($LASTEXITCODE -ne 0) { throw '受控入口编译失败' }
    } finally { Pop-Location }
}
Test-Cohort
if (Compare-Object $hashes (Get-FileHash -LiteralPath ($inputs + $product)) -Property Path,Hash) { throw '编译期间来源变化' }
$hashes += Get-FileHash -LiteralPath $exe | Select-Object Path,Hash
$hashes | ConvertTo-Json | Set-Content -LiteralPath "$slot/files.json" -Encoding utf8NoBOM
& python -X utf8 -I -S -B "$PSScriptRoot/cli_tab_entry.py" build $Run
if ($LASTEXITCODE -ne 0) { throw '绑定读取器失败' }

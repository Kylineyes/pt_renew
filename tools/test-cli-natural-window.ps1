# 仅离屏。复用单份隔离合成输入，不启动正式程序，不持有线程池。
param([Parameter(Mandatory)][ValidatePattern('^v[1-9][0-9]{0,3}$')][string]$Run,
      [Parameter(Mandatory)][string]$Inputs)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/..").Path
$qt=Join-Path $HOME 'scoop/apps/qt6-msvc/6.12.0'
$provider="$PSScriptRoot/ex030_provider"
$source="$PSScriptRoot/CliNaturalWindow.cpp"
$build="$root/build/ex030-cli-natural-window/$Run"
$slot="$root/.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/cli-natural-window/$Run"
$exe="$build/natural.exe"
$product='pt_ui','pt_geometry','pt_core' | ForEach-Object { "$root/build/ex030-target/$_.lib" }
$files=@($source,$PSCommandPath,"$provider/CliProbeCommon.h","$root/tests/FileDialogTestEnvironment.h",
    "$root/src/main.cpp","$qt/plugins/platforms/qoffscreen.dll") + $product
$expected=[ordered]@{
    'A.PCB'='7bb829861f68a08f7e3c63a86257e01ef491edbf9586dcaa8e092f3c3f9ad12e'
    'B.PCB'='92f1a18c0a7cd84b847431be564a9229b685cee9a626acb2e86c3d3ff10490dd'
    'A.NET'='9eb138d421f9f3af744fdefec48a4624a3154f3bf28d34bd6a08ac21db088a87'
}
function Test-Cohort {
    & python -X utf8 -I -S -B "$provider/h2_candidate.py" --verify bbb6004e91f05bf42db2212a13c06e12ed8b54c88cea9a048e7c79583b1c41e0 | Out-Null
    if ($LASTEXITCODE -ne 0) { throw '产品来源不符' }
}
if ((Test-Path $build) -or (Test-Path $slot)) { throw '须使用新槽' }
Test-Cohort
$inputDir=(Resolve-Path -LiteralPath $Inputs).Path
foreach ($name in $expected.Keys) {
    $path=Join-Path $inputDir $name
    if ((Get-FileHash -LiteralPath $path).Hash -ne $expected[$name]) { throw "合成输入不符：$name" }
    $files+=$path
}
$initial=Get-FileHash -LiteralPath $files | Select-Object Path,Hash
$null=New-Item -ItemType Directory -Path $build,$slot,"$build/tmp"
$initial | ConvertTo-Json | Set-Content -LiteralPath "$slot/files.json" -Encoding utf8NoBOM
$env:TMP=$env:TEMP="$build/tmp"
$env:QT_QPA_PLATFORM='offscreen'
$env:QT_PLUGIN_PATH="$qt/plugins"
$env:QT_QPA_PLATFORM_PLUGIN_PATH="$qt/plugins/platforms"
$env:QT_FORCE_STDERR_LOGGING='1'
& (Join-Path $root 'scripts/Enter-QtEnv.ps1') -QtPrefix $qt -BuildAction {
    $modules='Core','Gui','Widgets','Concurrent','Test'
    $includes=$modules | ForEach-Object { "/I$env:QTDIR/include/Qt$_" }
    $libs=$modules | ForEach-Object { "$env:QTDIR/lib/Qt6$_.lib" }
    Push-Location $build
    try {
        & cl.exe /nologo /MD /O2 /GL- /utf-8 /permissive- /EHsc /Zc:__cplusplus /std:c++17 /DUNICODE /D_UNICODE /DNDEBUG /DQT_NO_DEBUG /DQT_WIDGETS_LIB /DQT_GUI_LIB /DQT_CORE_LIB /DQT_TESTLIB_LIB "/I$provider" "/I$root/src" "/I$root/tests" "/I$env:QTDIR/include" @includes $source "/Fe$exe" /link /SUBSYSTEM:CONSOLE @product @libs advapi32.lib user32.lib
        if ($LASTEXITCODE -ne 0) { throw '离屏探针编译失败' }
    } finally { Pop-Location }
}
$env:PATH="$qt/bin;"+$env:PATH
$hash=(Get-FileHash -LiteralPath $exe).Hash
# 只读引用已有独立测试副本，子进程前后复核来源及原等待；每组使用新进程。
foreach ($id in 'geometry','small','padded1','padded2','padded3','padded4','padded5') {
    $mode=$id -replace '[0-9]+$',''
    $p=Start-Process -FilePath $exe -ArgumentList @($mode,('"'+$inputDir+'"')) -WorkingDirectory $build -NoNewWindow -PassThru -RedirectStandardOutput "$slot/$id.out" -RedirectStandardError "$slot/$id.err"
    if (!$p.WaitForExit(12000)) { throw "离屏进程未退出：$id，进程号 $($p.Id)" }
    $p.WaitForExit()
    [ordered]@{pid=$p.Id;mode=$mode;wait=$p.ExitCode;image=$hash} | ConvertTo-Json | Set-Content -LiteralPath "$slot/$id.json" -Encoding utf8NoBOM
    if ($p.ExitCode -ne 0) { throw "离屏进程失败：$id，退出 $($p.ExitCode)" }
}
Test-Cohort
if ((Compare-Object $initial (Get-FileHash -LiteralPath $files) -Property Path,Hash) -or (Get-FileHash -LiteralPath $exe).Hash -ne $hash) { throw '运行期间材料变化' }
Write-Output "离屏测量完成，前后摘要一致：$hash"

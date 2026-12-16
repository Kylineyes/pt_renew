# 仅派生离屏源码，四种情况均不接入正式客户端。
param([Parameter(Mandatory)][ValidatePattern('^v[1-9][0-9]{0,3}$')][string]$Run)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/..").Path
$qt=Join-Path $HOME 'scoop/apps/qt6-msvc/6.12.0'
$provider="$PSScriptRoot/ex030_provider"
$source="$PSScriptRoot/PriorityAsync.cpp"
$build="$root/build/priority-one/async/$Run"
$slot="$root/.local-analysis/priority-one/async/$Run"
$exe="$build/gate.exe"
$core="$root/build/priority-one/product"
$product='pt_ui','pt_geometry','pt_core' | ForEach-Object { "$core/$_.lib" }
$script="$PSScriptRoot/priority_async.py"
$files=@($source,$script,"$PSScriptRoot/PriorityGate.h","$root/src/io/LegacyNetlistReader.cpp","$root/src/geometry/CopperConnectivity.cpp","$root/src/ui/NetlistBrowser.cpp",$PSCommandPath,"$provider/CliProbeCommon.h","$root/tests/FileDialogTestEnvironment.h",
    "$root/src/main.cpp","$qt/plugins/platforms/qwindows.dll","$qt/plugins/platforms/qoffscreen.dll") + $product
if ((Test-Path $build) -or (Test-Path $slot)) { throw '须使用新槽' }
# 仅构建独立当前产品库，不写旧候选，不把已变更代码算入 H2 冻结。
& (Join-Path $root 'scripts/Enter-QtEnv.ps1') -QtPrefix $qt -BuildAction {
    & cmake -S $root -B $core -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON "-DCMAKE_PREFIX_PATH=$qt"
    if ($LASTEXITCODE -ne 0) { throw '配置失败' }
    & cmake --build $core -j 4 --target pt_ui
    if ($LASTEXITCODE -ne 0) { throw '产品库构建失败' }
}
$files+=@("$root/src/geometry/BoardGeometry.cpp","$root/src/ui/MainWindow.cpp","$root/src/ui/BoardCanvas.cpp")
$initial=Get-FileHash -LiteralPath $files | Select-Object Path,Hash
$null=New-Item -ItemType Directory -Path $build,$slot,"$build/tmp"
$initial | ConvertTo-Json | Set-Content -LiteralPath "$slot/files.json" -Encoding utf8NoBOM
& python -X utf8 -I -S -B $script derive $Run
if ($LASTEXITCODE -ne 0) { throw '离屏派生失败' }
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
        & cl.exe /nologo /MD /O2 /GL- /utf-8 /permissive- /EHsc /Zc:__cplusplus /std:c++17 /DUNICODE /D_UNICODE /DNDEBUG /DQT_NO_DEBUG /DQT_WIDGETS_LIB /DQT_GUI_LIB /DQT_CORE_LIB /DQT_TESTLIB_LIB "/I$provider" "/I$root/src" "/I$root/tests" "/I$env:QTDIR/include" @includes "/I$PSScriptRoot" $source LegacyNetlistReader.cpp CopperConnectivity.cpp NetlistBrowser.cpp "/Fe$exe" /link /SUBSYSTEM:CONSOLE @product @libs advapi32.lib user32.lib
        if ($LASTEXITCODE -ne 0) { throw '探针编译失败' }
    } finally { Pop-Location }
}
if (Compare-Object $initial (Get-FileHash -LiteralPath $files) -Property Path,Hash) { throw '编译期间材料变化' }
(Get-FileHash -LiteralPath $exe).Hash | Set-Content -LiteralPath "$slot/image.txt" -Encoding ascii
$env:PATH="$qt/bin;"+$env:PATH
& python -X utf8 -I -S -B $script test $Run
if ($LASTEXITCODE -ne 0) { throw '门内验证失败' }
if (Compare-Object $initial (Get-FileHash -LiteralPath $files) -Property Path,Hash) { throw '试验期间材料变化' }

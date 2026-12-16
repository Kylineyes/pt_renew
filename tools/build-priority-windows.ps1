# 独立构建；不启动桌面。
param([Parameter(Mandatory)][ValidatePattern('^v[1-9][0-9]{0,3}$')][string]$Run,[switch]$OfflineSession,[switch]$WorkerWindow,[switch]$ColdUia,[switch]$NetSelection)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/..").Path
$qt=Join-Path $HOME 'scoop/apps/qt6-msvc/6.12.0'
$provider="$PSScriptRoot/ex030_provider"
$source="$PSScriptRoot/PriorityWindows.cpp"
$build="$root/build/priority-one/$Run"
$slot="$root/.local-analysis/priority-one/$Run"
$exe="$build/priority.exe"
$core="$root/build/priority-one/product"
$product='pt_ui','pt_geometry','pt_core' | ForEach-Object { "$core/$_.lib" }
$files=@($source,$PSCommandPath,"$provider/CliProbeCommon.h","$root/tests/FileDialogTestEnvironment.h",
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
if ($OfflineSession) {
    $files+=@("$qt/include/QtGui/6.12.0/QtGui/private/qguiapplication_p.h",
              "$qt/include/QtGui/6.12.0/QtGui/private/qsessionmanager_p.h",
              "$qt/include/QtGui/6.12.0/QtGui/qpa/qplatformsessionmanager.h",
              "$qt/include/QtCore/6.12.0/QtCore/private/qobject_p.h")
}
$extraSources=@()
if ($WorkerWindow) {
    if ($OfflineSession) { throw '不允许混合两种诊断配置' }
    $files+=@("$PSScriptRoot/priority_async.py","$PSScriptRoot/PriorityGate.h",
              "$root/src/io/LegacyNetlistReader.cpp","$root/src/geometry/CopperConnectivity.cpp","$root/src/ui/NetlistBrowser.cpp")
}
if ($ColdUia) {
    if ($WorkerWindow -or $OfflineSession) { throw '只读冷探针不混用其它诊断构建' }
    $files+=@("$PSScriptRoot/PriorityUia.cpp","$PSScriptRoot/priority_uia.py","$qt/bin/Qt6Core.dll",
              "$PSScriptRoot/priority_uia_fields.py","$PSScriptRoot/priority_binding.py","$PSScriptRoot/priority_net_failure.py")
}
if ($NetSelection) {
    if ($WorkerWindow -or $ColdUia -or $OfflineSession) { throw '原生网表选入须使用独立配置' }
    $files+=@("$PSScriptRoot/priority_net_selection.py","$root/src/io/LegacyNetlistReader.cpp","$root/src/ui/NetlistBrowser.cpp")
}
$initial=Get-FileHash -LiteralPath $files | Select-Object Path,Hash
$null=New-Item -ItemType Directory -Path $build,$slot,"$build/tmp"
if ($WorkerWindow) {
    & python -X utf8 -B -I -S "$PSScriptRoot/priority_windows.py" derive $Run
    if ($LASTEXITCODE -ne 0) { throw '工作线程副本派生失败' }
    $extraSources=@("$build/LegacyNetlistReader.cpp","$build/CopperConnectivity.cpp","$build/NetlistBrowser.cpp")
    $files+=$extraSources
    $initial+=Get-FileHash -LiteralPath $extraSources | Select-Object Path,Hash
}
$initial | ConvertTo-Json | Set-Content -LiteralPath "$slot/files.json" -Encoding utf8NoBOM
$env:TMP=$env:TEMP="$build/tmp"
$env:QT_QPA_PLATFORM='offscreen'
$env:QT_PLUGIN_PATH="$qt/plugins"
$env:QT_QPA_PLATFORM_PLUGIN_PATH="$qt/plugins/platforms"
$env:QT_FORCE_STDERR_LOGGING='1'
& (Join-Path $root 'scripts/Enter-QtEnv.ps1') -QtPrefix $qt -BuildAction {
    $modules='Core','Gui','Widgets','Concurrent','Test'
    $includes=$modules | ForEach-Object { "/I$env:QTDIR/include/Qt$_" }
    if ($OfflineSession) {
        $includes+=@('/DPT_OFFLINE_SESSION',"/I$qt/include/QtCore/6.12.0","/I$qt/include/QtCore/6.12.0/QtCore",
                     "/I$qt/include/QtGui/6.12.0","/I$qt/include/QtGui/6.12.0/QtGui")
    }
    if ($NetSelection) { $includes+='/DPT_NET_SELECTION' }
    if ($WorkerWindow) { $includes+=@('/DPT_WORKER_WINDOW',"/I$PSScriptRoot") }
    $libs=$modules | ForEach-Object { "$env:QTDIR/lib/Qt6$_.lib" }
    if ($ColdUia) {
        $includes+='/DPT_COLD_UIA'
        $libs+='comctl32.lib'
    }
    Push-Location $build
    try {
        & cl.exe /nologo /MD /O2 /GL- /utf-8 /permissive- /EHsc /Zc:__cplusplus /std:c++17 /DUNICODE /D_UNICODE /DNDEBUG /DQT_NO_DEBUG /DQT_WIDGETS_LIB /DQT_GUI_LIB /DQT_CORE_LIB /DQT_TESTLIB_LIB "/I$provider" "/I$root/src" "/I$root/tests" "/I$env:QTDIR/include" @includes $source @extraSources "/Fe$exe" /link /SUBSYSTEM:CONSOLE @product @libs advapi32.lib user32.lib
        if ($LASTEXITCODE -ne 0) { throw '探针编译失败' }
        if ($ColdUia) {
            & cl.exe /nologo /MD /O2 /GL- /utf-8 /permissive- /EHsc /Zc:__cplusplus /std:c++17 /DUNICODE /D_UNICODE /DNDEBUG /DQT_NO_DEBUG /DQT_CORE_LIB "/I$qt/include" "/I$qt/include/QtCore" "$PSScriptRoot/PriorityUia.cpp" /Feobserve.exe /link /SUBSYSTEM:CONSOLE "$qt/lib/Qt6Core.lib" ole32.lib oleaut32.lib user32.lib
            if ($LASTEXITCODE -ne 0) { throw '冷读端编译失败' }
            (Get-FileHash -LiteralPath "$build/observe.exe").Hash | Set-Content -LiteralPath "$slot/observer.txt" -Encoding ascii
        }
    } finally { Pop-Location }
}
if (Compare-Object $initial (Get-FileHash -LiteralPath $files) -Property Path,Hash) { throw '编译期间材料变化' }
(Get-FileHash -LiteralPath $exe).Hash | Set-Content -LiteralPath "$slot/image.txt" -Encoding ascii

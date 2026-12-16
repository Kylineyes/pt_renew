# 在独立 PowerShell 进程中执行；只在离屏 Qt 后端操作合成副本。
param([Parameter(Mandatory)][ValidatePattern('^v[1-9][0-9]{0,3}$')][string]$Run)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/..").Path
$qt=Join-Path $HOME 'scoop/apps/qt6-msvc/6.12.0'
$core="$root/build/priority-one/product"
$build="$root/build/priority-one/discard/$Run"
$slot="$root/.local-analysis/priority-one/discard/$Run"
$source="$PSScriptRoot/PriorityDiscard.cpp"
if ((Test-Path $build) -or (Test-Path $slot)) { throw '须使用新槽' }
$null=New-Item -ItemType Directory -Path $build,$slot,"$build/tmp"
$env:TMP=$env:TEMP="$build/tmp"
$env:QT_QPA_PLATFORM='offscreen'
$env:QT_PLUGIN_PATH="$qt/plugins"
$env:QT_QPA_PLATFORM_PLUGIN_PATH="$qt/plugins/platforms"
$env:QT_FORCE_STDERR_LOGGING='1'
$files=@($PSCommandPath,$source,"$root/tests/FileDialogTestEnvironment.h","$root/src/ui/MainWindow.cpp",
         "$qt/plugins/platforms/qoffscreen.dll")
& "$root/scripts/Enter-QtEnv.ps1" -QtPrefix $qt -BuildAction {
    & cmake -S $root -B $core -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON "-DCMAKE_PREFIX_PATH=$qt"
    if ($LASTEXITCODE) { throw '配置失败' }
    & cmake --build $core -j 4 --target pt_ui
    if ($LASTEXITCODE) { throw '产品库构建失败' }
    $modules='Core','Gui','Widgets','Concurrent','Test'
    $includes=$modules | ForEach-Object { "/I$qt/include/Qt$_" }
    $libs=$modules | ForEach-Object { "$qt/lib/Qt6$_.lib" }
    $product='pt_ui','pt_geometry','pt_core' | ForEach-Object { "$core/$_.lib" }
    $paths=$files+$product+($modules | ForEach-Object { "$qt/bin/Qt6$_.dll" })
    $initial=Get-FileHash -LiteralPath $paths | Select-Object Path,Hash
    $initial | ConvertTo-Json | Set-Content "$slot/files.json" -Encoding utf8NoBOM
    Push-Location $build
    try {
        & cl.exe /nologo /MD /O2 /utf-8 /permissive- /EHsc /Zc:__cplusplus /std:c++17 /DUNICODE /D_UNICODE /DNDEBUG /DQT_NO_DEBUG /DQT_WIDGETS_LIB /DQT_GUI_LIB /DQT_CORE_LIB /DQT_TESTLIB_LIB "/I$root/src" "/I$root/tests" "/I$qt/include" @includes $source /Fediscard.exe /link /SUBSYSTEM:CONSOLE @product @libs advapi32.lib user32.lib
        if ($LASTEXITCODE) { throw '离屏探针编译失败' }
        (Get-FileHash ./discard.exe).Hash | Set-Content "$slot/image.txt" -Encoding ascii
        & ./discard.exe 2>&1 | Tee-Object -FilePath "$slot/result.log"
        $LASTEXITCODE | Set-Content "$slot/exit.txt" -Encoding ascii
        if ($LASTEXITCODE) { throw '确认框离屏对照失败' }
        if (Compare-Object $initial (Get-FileHash -LiteralPath $paths) -Property Path,Hash) { throw '材料变化' }
    } finally { Pop-Location }
}

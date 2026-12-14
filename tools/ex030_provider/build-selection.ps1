$Base='build/ex030-target'
$Log=Join-Path $PSScriptRoot '../../build/ex030-selection/probe'
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$false
$root=(Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$build=Join-Path $root $Base
$env:TEMP=Join-Path $root 'build/ex030-selection/tmp'
if (!(Test-Path $env:TEMP)) { New-Item -ItemType Directory -Path $env:TEMP | Out-Null }
$env:TMP=$env:TEMP
$env:QT_QPA_PLATFORM='offscreen'
& (Join-Path $root 'scripts/Enter-QtEnv.ps1') -QtPrefix "$HOME/scoop/apps/qt6-msvc/current" -BuildAction {
    $env:QT_PLUGIN_PATH=Join-Path $env:QTDIR 'plugins'
    $libs=@('Qt6Core','Qt6Gui','Qt6Widgets','Qt6Concurrent')
    $dirs=@('QtCore','QtGui','QtWidgets','QtConcurrent') | ForEach-Object { '/I'+$env:QTDIR+'/include/'+$_ }
    $qtlibs=$libs | ForEach-Object { $env:QTDIR+'/lib/'+$_+'.lib' }
    Push-Location $env:TEMP
    try {
        if (Test-Path "$Log.exe") { throw '本槽程序已存在' }
        & cl.exe /nologo /MD /O2 /utf-8 /permissive- /EHsc /Zc:__cplusplus /std:c++17 /DUNICODE /D_UNICODE /DNDEBUG /DQT_NO_DEBUG /DQT_WIDGETS_LIB /DQT_GUI_LIB /DQT_CORE_LIB "/I$root/src" "/I$root/tests" "/I$env:QTDIR/include" @dirs "$root/tools/ex030_provider/SelectionProbe.cpp" "/Fo$Log.obj" "/Fe$Log.exe" /link /SUBSYSTEM:CONSOLE "$build/pt_ui.lib" "$build/pt_geometry.lib" "$build/pt_core.lib" @qtlibs advapi32.lib user32.lib
        if ($LASTEXITCODE -ne 0) { throw '只读校准器编译失败' }
    } finally { Pop-Location }
}

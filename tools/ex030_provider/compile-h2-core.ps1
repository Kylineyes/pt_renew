# 仅由 h2_external_core.py 在新的独立目录调用，固定 /c，不链接或启动。
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$out = Join-Path $root 'build/ex030-h2-external'
$qt = Join-Path $HOME 'scoop/apps/qt6-msvc/current'
if ((Get-Location).Path -ne $out -or (Test-Path 'host.obj')) { throw '非新对象目录' }
$env:TMP = $env:TEMP = $out
foreach ($name in @('CL','_CL_','LINK','_LINK_','INCLUDE','LIB','LIBPATH','VSCMD_VER','VCToolsVersion')) {
    [Environment]::SetEnvironmentVariable($name,$null,'Process')
}
& (Join-Path $root 'scripts/Enter-QtEnv.ps1') -QtPrefix $qt -BuildAction {
    $cl = (Get-Command cl.exe).Source
    $flags = @('/nologo','/std:c++17','/utf-8','/Zc:__cplusplus','/permissive-','/W4','/EHsc','/O2','/Ob2',
        '/MD','/DNDEBUG','/DQT_NO_DEBUG','/DQT_CORE_LIB','/DQT_GUI_LIB','/DQT_WIDGETS_LIB','/DQT_CONCURRENT_LIB',
        '/DUNICODE','/D_UNICODE','/DWIN32','/DWIN64','/D_WIN64','/D_ENABLE_EXTENDED_ALIGNED_STORAGE')
    $flags += @("/I$root\src","/I$root\build\ex030-target\generated")
    $flags += @('include','include/QtCore','include/QtGui','include/QtWidgets','include/QtConcurrent','mkspecs/win32-msvc' |
        ForEach-Object { '/external:I'+(Join-Path $qt $_) })
    $folder = $out.Replace('\','/')
    $flags += @('/external:W0','/showIncludes','/c',"$folder/host.cpp",'/Fohost.obj')
    $cp = @([Console]::InputEncoding.CodePage,[Console]::OutputEncoding.CodePage)
    [ordered]@{cl=$cl; argv=$flags; cwd=$folder; msvc=$env:VCToolsVersion; sdk=$env:WindowsSDKVersion; cp=$cp} | ConvertTo-Json -Depth 5
    & $cl @flags
    if ($LASTEXITCODE -ne 0) { throw 'H2 外部观察对象编译失败' }
}

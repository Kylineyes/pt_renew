# 只允许在新槽生成静态库，不配置现场，不启动应用。
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../..").Path
$slot=(Get-Location).Path
if ((Split-Path -Parent $slot) -ne (Join-Path $root 'build/ex030-h2-entry') -or
    (Split-Path -Leaf $slot) -notmatch '^renew[1-9][0-9]?$' -or (Test-Path product)) { throw '不是独立新槽' }
$qt=Join-Path $HOME 'scoop/apps/qt6-msvc/current'
& (Join-Path $root 'scripts/Enter-QtEnv.ps1') -QtPrefix $qt -BuildAction {
    if ($env:VCToolsVersion -ne '14.44.35207') { throw '工具链版本不符' }
    & cmake -S $root -B product -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON "-DCMAKE_PREFIX_PATH=$qt"
    if ($LASTEXITCODE) { throw '新库配置失败' }
    & cmake --build product --target pt_ui -j 4 --verbose
    if ($LASTEXITCODE) { throw '新库编译失败' }
}

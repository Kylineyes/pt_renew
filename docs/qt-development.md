# Qt 6 开发环境

<a id="ex029-incremental-dependency"></a>

## 构建前提：让 CMake 和编译器使用同一编码

修复已完成并由协调复核：实际输入/输出Win32控制台代码页均为65001时，CMake自动探测的中文前缀、cl原UTF-8字节及Ninja生成规则一致。仅设置输出代码页仍会乱码，不能只改PowerShell输出编码。新`scripts/Enter-QtEnv.ps1`增加可选`-BuildAction { ... }`，在回调内设置Console输入/输出UTF-8并finally恢复；必须在独立构建终端使用，控制台代码页是同一控制台进程共享状态，不用于用户活动终端。不传参数保留旧环境导入行为，但本机后续CMake配置/构建须放回调内，不能据旧调用方式认定依赖可靠。无需VSLANG、下载或修改安装。

父同一build仅失效旧6732字节编译器检测缓存并由CMake重探，clean后83个对象完整重编。16/16引用对象恢复MainWindow.h依赖；原失败7/7、全量25/25（83.73秒），只触头文件mtime且SHA不变后16个TU实际增量重编、回归8/8。协调核原JUnit、命令exit、16条实际编译行及当前九文件摘要；环境脚本补丁已精确集成，SHA `5fc12a7dd4a086aef7fd9956e3a8c8faf2cf3f671e7e5865bb54de23f2d036a5`。原18/25、缺英文资源、探针路径分隔符误判均保留为历史，不覆盖。

当时的父候选696320字节，SHA `6f2c3351371712aed6232d893ed3a141c29fb77c80b509ed8cebab31454a4313`，不是失败f979、旧d744或子树候选。此处只认离线/增量通过，对应的[正式菜单和保存验收](verification/product/track-placement-live-verification.md#restricted-product-live-result)另有记录。证据在`.local-analysis/acceptance-wave/ex029-build-repair-utf8-*`，子`utf8-delivery.md`保存两种编码对照；clean删除后重建的字节不算净释放。

<a id="build-presets"></a>

## 配置、构建与测试

**只做当前源码的 Alpha 回归时**，可在工程根目录运行 `pwsh -NoProfile -NonInteractive -File scripts/Test-LocalQA.ps1 -Slot local1`（换用未占用的批次名）。[独立源码回归](topics/engineering.md#qa-local)自动隔离编译、运行 30 项 CTest 和两个真实程序离屏场景，不需要旧 EXE、PVE、原软件或历史验收目录。需要保留增量开发构建时仍用下面的预设。另核[独立画板六行与四图](topics/engineering.md#qa-studio)、[盘孔属性 KEY 九行与十二图](topics/engineering.md#qa-land-key)、[走线宽度 KEY 与四图](topics/engineering.md#qa-width-key)、[当前盘孔参数 KEY 十二行与四图](topics/engineering.md#qa-current-land)、[丝印放置 KEY 十五行、四图与回放板](topics/engineering.md#qa-silk-place)、[鼠标放置盘孔十七行、四图与回放板](topics/engineering.md#qa-land-pointer)、[鼠标放置丝印十八行、四图与两份回放板](topics/engineering.md#qa-silk-pointer)及[鼠标移动二十三行、四图与两份回放板](topics/engineering.md#qa-pointer-move)。同一构建树从 Alpha 切到 Dev 时，`generated/release-config.txt` 可能仍来自 Alpha（仅发行配置写入）。核对 Dev 请看 `CMakeCache.txt` 的 `PT_RENEW_RELEASE_BUILD:BOOL=OFF`、`generated/application/Version.h` 及新编程序 `--version`，不可把残留的发行配置用作 Dev 证明。

在项目根目录打开**独立的 PowerShell 终端**。以下示例使用 Scoop 的 Qt 6.12.0 MSVC x64 和 Release 预设；其他安装位置要调整 QtPrefix。调试时把三个预设名一起改成 `debug`。先核对构建目录，不能覆盖已冻结的验收候选。

~~~powershell
& ./scripts/Enter-QtEnv.ps1 -QtPrefix "$HOME/scoop/apps/qt6-msvc/current" -BuildAction {
    cmake --preset release
    if ($LASTEXITCODE -ne 0) { throw '配置失败' }
    cmake --build --preset release --parallel 4
    if ($LASTEXITCODE -ne 0) { throw '构建失败' }
    $platform = $env:QT_QPA_PLATFORM
    try {
        $env:QT_QPA_PLATFORM = 'offscreen'
        ctest --preset release --output-on-failure
        if ($LASTEXITCODE -ne 0) { throw '测试失败' }
    } finally {
        $env:QT_QPA_PLATFORM = $platform
    }
}
~~~

离线测试不代替 Windows 交互验收。旧缓存若记录了错误的依赖前缀，先换用本工作树未冻结的干净构建目录重新配置，不能只看增量构建退出码。

**虚拟显示器与交互会话。** 显卡报告输出分辨率，不等于运行探针的进程能访问输入桌面。本机 Virtual Display Driver 在 RDP 断开和恢复时均报告 1920×1080；恢复时进程在 RDP 会话 2（远程显示 2126×1242），不是当时无登录用户的控制台会话 3。会话号和分辨率是本次观测值，不应据此选择输入目标。切换连接后须重新核对进程所属会话、活动状态、Default 输入桌面、空闲和本批许可；活动会话本身也不保证目标窗已在前景。见[画布前景核验](verification/async/async-product-probe-runtime.md#canvas-foreground)。

在已具备本机诊断材料的工作树可运行以下只读预检。它不启动 GUI、不签发许可、不切换会话；断开时应停止，不能把预期会话改成任意可用会话。

~~~powershell
python -X utf8 -I -S -B -c "import sys; sys.path[:0]=['tools','tools/ex030_provider']; import priority_windows as w; w.check_machine(True); print(w.active())"
~~~

### 首次增量失败及定位（历史）

EX-029九文件源码集成后，复用`build/acceptance-fixed`首次配置/构建退出0（0.97/12.72秒），但全量offscreen CTest退出8，18/25通过：六组SegFault，一组TrackCreatedWorkflow的inline状态读出异常整数。子树全新Release构建25/25通过不替代这个父结果；当前父候选暂停真实GUI与发布。

已直接核：`CMakeFiles/rules.ninja` 的 `msvc_deps_prefix` 与 `CMakeFiles/4.5.1/CMakeCXXCompiler.cmake` 的缓存均为乱码“娉ㄦ剰: 鍖呭惈鏂囦欢:  ”，实际cl输出“注意: 包含文件:  ”。`ninja -t deps CMakeFiles/pt-writing-tests.dir/tests/WritingTests.cpp.obj` 为`#deps 0 (VALID)`；日志显示新MainWindow实现、moc及已改测试TU重编译，但main.cpp和多个未改旧测试TU只重链。MainWindow.h本次增加成员，因此旧对象布局与新库ABI不一致是有直接构建证据支持的原因候选，仍须完整重编译及增量依赖实验确认。

修复续段已证：本机cl在VSLANG1033与2052下均输出逐字节相同的UTF-8中文，只有2052诊断资源；因此单设1033并无效，不能作为修复纳入。协调只读核本机CMake4.5.1的`CMAKE_DETERMINE_MSVC_SHOWINCLUDES_PREFIX`实际使用`execute_process(ENCODING AUTO)`，原UTF-8按GBK解码恰得到缓存乱码。当前改验专属进程中真实控制台代码页与UTF-8输出一致，使CMake自身重新检测中文前缀；不安装语言包、不改全局代码页或手改rules.ninja。小探针通过后仍须完整clean rebuild、失败组/全量及头文件mtime真实增量验证。截至此处这些步骤均未完成，父失败候选仍不可验收。

父首次原证据为`.local-analysis/acceptance-wave/ex029-integrated-*`。构建前旧d744候选及22份QtTest/LastTest日志合计24项已存`ex029-before.zip`并读回SHA核对；首次读回因Windows反斜杠条目名失败，后用规范化路径通过，归档未重建冒充第一次成功。补丁首次git apply对3个新增文件换行转换，随后恢复子树原LF，九文件逐字节一致。所有失败保留，不用本次重编译改写历史截图或原始测试。

历史验证日期：2026-10-21。下面先列 2026-12-10 的环境恢复结果，历史构建/GUI证据不算作本机新验证。

<a id="scoop-restoration"></a>

## 异步客户端回归所需 Python SDK

本机已有 Scoop 的 `main/python` 3.15.3（pip 26.3），复用该解释器，不建虚拟环境或第二套 Python。只有模拟 MCP 管道等测试需要 SDK；Qt 构建不依赖它。采用与[历史驱动](verification/async/async-product-drivers.md)相同的 MCP 2.3.0，保留 `CallToolResult.model_dump(mode='json')` 的 `is_error` 断言，不用不同字段的模型替身。

先用 `scoop list python`、`(Get-Command python).Source` 和 `python -m pip show mcp` 确认路径及已有依赖。缺包时本机从官方 PyPI 解析 `mcp==2.3.0`，只取 wheel；核对下载主机和每项 SHA-256 后用 `--require-hashes` 安装，未变更系统设置。该机安装记录与带散列的 29 项清单在 `.local-analysis/priority-one/sdk/`，未将含本机环境的清单作为跨平台锁文件。首次仅解析的 1.x 方案未安装。

~~~powershell
python -m pip check
python -B -m unittest discover -s tests -p 'test_async_product*.py' -v
~~~

本机依赖检查通过，原先缺模块的序列化用例及其余回归共 202/202 通过。只验证测试进程；与正式冻结驱动的独立依赖目录、UIA 能力及现场许可无关。

## 2026-12-10：Scoop 恢复与实际构建验证

用户已明确允许用 Scoop 补齐开发依赖。使用现有 PowerShell 7 和 Scoop，保留下载哈希与 TLS 校验；不修改执行策略或代答管理员提示。

| 组件 | 本次安装/核验结果 |
| --- | --- |
| Python | `main/python` 3.15.3，实际 `python.exe --version` 相符 |
| CMake / CTest | `main/cmake` 4.5.1，两命令版本相符 |
| Ninja | `main/ninja` 1.13.2，版本相符 |
| VS 查询工具 | `main/vswhere` 3.1.7；用户完成安装后已查到完整可用、无需重启的 Build Tools 实例 |
| Qt SDK | 本地 Scoop 包 `qt6-msvc` 6.12.0，路径 `$HOME/scoop/apps/qt6-msvc/current`；qmake/qtpaths 返回6.12.0，Core/Test/SVG的CMake配置、moc/windeployqt存在 |
| MSVC / Windows SDK | **已完成并通过构建验证**：Build Tools 2022 17.14.46，MSVC 19.44.35230，x64工具集14.44.35207，Windows SDK 10.0.26100.0。初次17.14.45安装器RunAs被取消的记录保留，不改写成当时成功。 |

Qt 使用可复用的[固定 Scoop 清单](../scripts/scoop/qt6-msvc.json)：官方套件 `6.12.0-0-202609280346` 中6个归档的官方SHA-1均核验，另记录归档SHA-256；安装约434 MiB、归档约74 MiB。包含Base/SVG/Tools/翻译和两个图形运行库，不安装Creator/QML/WebEngine/Vulkan；各组件遵循各自许可证。Scoop增加用户级PATH及QTDIR，项目环境脚本本身仍只影响当前进程。没有修改系统级PATH。

初次用Windows PowerShell5.1运行Scoop时未加载出Get-FileHash，`dark`依赖在校验阶段失败；只清理该次失败记录后改用已有PowerShell7，标准哈希校验成功。Qt首次相对清单路径被Scoop当桶名拒绝，改绝对路径成功；原失败日志保留，没有跳过校验。

如从新环境复用，在PowerShell7的项目根目录执行：

```powershell
scoop install main/python main/cmake main/ninja main/vswhere
scoop install (Resolve-Path ./scripts/scoop/qt6-msvc.json).Path
```

本机已安装 MSVC，无须重复安装。新机器可用 `scoop install third/vs-buildtools2022` 获取安装器，在 Visual Studio Installer 中完成 C++ 工具集和 Windows SDK 安装，再按[构建步骤](#build-presets)验证。

已实测EX-005纯合成链151/151、文档检查器测试4/4、JS合成IO17/17通过；没有裸跑涉及真实进程/Windows API的全部Python测试。初次Enter-QtEnv缺系统VS查询器退出1和空实例列表属于安装前历史，不覆盖后续成功。

<a id="msvc-build-verified"></a>

### 用户完成安装后的实机验证

在同一PowerShell7进程用Scoop版Qt启用项目环境，实际找到 `C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools` 下的x64编译器及Windows SDK。配置显式指定Scoop Python，构建限制4并行，测试串行且 `QT_QPA_PLATFORM=offscreen`，TEMP/TMP只指向本项目忽略目录。

- `cmake --preset release -DPython3_EXECUTABLE=.../scoop/apps/python/current/python.exe`：退出0，4.30秒。
- `cmake --build --preset release --parallel 4`：退出0，42.95秒；产物位于 `build/release/`。
- `ctest --preset release --parallel 1 --output-on-failure`：**24/24组通过，51.77秒**，包括22组C++和2组纯合成Python；Qt组日志无失败或跳过。
- `build/release/pt-renew.exe --version`：退出0，`pt-renew 0.12.0-alpha`。
- 配置中的可选 `WrapVulkanHeaders` 缺失不影响二维Widgets构建，没有据此加装Vulkan。

这证明当前MSVC2022/Qt6.12组合可以构建项目及运行既有自动测试，不等于下文历史MSVC2026环境被逐字节恢复、真实GUI验收、原软件往返或四项静态风险已闭环。没有打开可见GUI、AUTOTRAX或DOSBox，没有改产品C++源码。

本机证据在 `.local-analysis/environment-restore/`：`msvc-ready-result.json`、配置/构建/CTest/版本日志和JUnit文件；旧安装失败回执仍保留。`build/release/`约52 MiB，保留供后续复现与增量构建复用。

## 历史已安装环境

| 组件 | 版本/配置 |
| --- | --- |
| Qt SDK | **6.12.0，MSVC 2022 x64 预编译开发包** |
| SDK 路径 | `C:\Users\rikideng\Qt\6.12.0\msvc2022_64` |
| 编译器 | Visual Studio Community 2026，MSVC 19.51.36252，x64 |
| MSVC 工具集 | 14.51.36231 |
| Windows SDK | 10.0.26100.0 |
| CMake | 4.3.1-msvc1，Visual Studio 自带 |
| Ninja | 1.13.2，Visual Studio 自带 |
| 本机验证平台 | Windows 11 x64 |

Qt 6.12.0 已从 Qt 官方正式发布目录及在线套件仓库确认。本次安装的是适用于当前项目的基础桌面开发组件，不是全部 Qt 附加模块。

包含：Qt Core、Gui、Widgets、Network、Test、PrintSupport 等 Qt Base 模块，Qt SVG、Qt Tools 和翻译资源，以及官方附带的图形运行库。`moc`、`uic`、`rcc`、`qmake`、`qtpaths`、`windeployqt` 可用。

**未安装 Qt Creator、MinGW、WebEngine、Android、WebAssembly、Qt Quick/QML 开发包。** 需要新增模块时再按实际功能安装。Qt Tools 中的 Designer 不等于 Qt Creator。

## 安装来源和完整性

- 正式发行目录：<https://download.qt.io/official_releases/qt/6.12/6.12.0/>
- 预编译包仓库：<https://download.qt.io/online/qtsdkrepository/windows_x86/desktop/qt6_6120/qt6_6120_msvc2022_64/>
- 套件标识：`qt.qt6.6120.win64_msvc2022_64`。
- 套件版本：`6.12.0-0-202609280346`。
- 已核对官方 `Updates.xml` 的 SHA-256，以及每个下载归档的官方 SHA-1；另行记录每个归档的 SHA-256，安装前再次检查。
- 本机安装清单：`C:\Users\rikideng\Qt\6.12.0\installation-manifest.json`。
- 不经过 Qt Creator 或在线账户登录；仅提取官方公开的预编译归档，并通过 `qt.conf` 设置可重定位安装前缀。
- `aqtinstall 3.3.0` 无法识别这一版本按架构划分的仓库结构，因此未通过关闭校验来绕过错误，而是改用官方仓库元数据和归档校验安装。
- SDK 与下载文件不在 Git 版本控制中；不修改系统级 PATH。

## 历史 SDK 路径与环境查询（非构建步骤）

在项目根目录的 PowerShell 中运行：

```powershell
& .\scripts\Enter-QtEnv.ps1
qmake -query QT_VERSION
cmake --version
ninja --version
```

脚本只设置当前进程的开发环境，包括 MSVC x64、Windows SDK、Qt 的 `PATH`、`QTDIR` 和 `CMAKE_PREFIX_PATH`，不切换工作目录。其他安装位置使用：

```powershell
& .\scripts\Enter-QtEnv.ps1 -QtPrefix 'D:\Qt\6.12.0\msvc2022_64'
```

构建及测试请用[双 UTF-8 回调示例](#build-presets)，单独启用环境只用于查询和运行已有程序。

包含中文的 Windows PowerShell 5.1 脚本使用 UTF-8 BOM 保存，避免系统默认代码页导致语法错误；`Enter-QtEnv.ps1` 已在当前 PowerShell 5.1 环境验证。

## 已完成的验证

以下是历史工具链冒烟，不是产品进度。产品构建与验证范围见[工程主题](topics/engineering.md)；[版本能力](../PROGRESS.md)单列 main、dev 和已发布附件。

当时使用隔离临时工程，未开发正式 PCB 功能：

1. `qmake -query` 与 `qtpaths --qt-version` 均返回 **6.12.0**，所有安装路径指向实际 SDK。
2. CMake 成功发现 Qt Core、Gui、Widgets、Test、SVG、PrintSupport。
3. 使用现有 **MSVC 2026** 成功编译、链接 Release Qt Widgets 程序，自动 MOC 正常。
4. `windeployqt --release --compiler-runtime` 完成 DLL、Windows 平台插件及运行库安装器收集。
5. 从部署目录实际启动中文窗口，Qt Test 模拟鼠标点击，信号槽改变界面文案，保存截图并检查结果；进程退出码为 **0**。
6. 已查看截图，确认窗口实际渲染、中文显示与交互成功，不是只检查程序进程存在。

这些结果证明本机 MSVC 2026 与该套 Qt 预编译库在上述测试中可用，因此本次没有补装 v143 工具集。不能由此宣称所有第三方 C++ 库、全部 Qt 模块或所有优化选项均已验证。

构建中的 `Could NOT find WrapVulkanHeaders` 是未安装可选 Vulkan SDK 的提示，不影响本次 Qt Widgets 二维界面构建；不需要为此安装 Vulkan。

临时验证源码、构建、部署、截图与结果位于被忽略的 `.local-analysis/qt-smoke/`。

## 尚未验证与发布注意事项

<a id="explore-ex-040"></a>

- 开发机上运行通过、从 PATH 排除 SDK 后的部署冒烟，均不能代替 Windows 10 实机或未安装开发工具的干净机器验证。

[探索 EX-040](exploration-backlog.md#ex-040)。
- Qt 6.12 官方 Windows 平台文档仍列出 Windows 10 1809 及以后版本，并注明这是最后一个支持 Windows 10 的 Qt 次版本系列。以后升级 Qt 必须重新核对平台支持矩阵，不能无条件跟随最新版。
- `windeployqt` 收集到 VC++ 运行库安装器，不等于在目标机器上已安装运行库；正式安装包仍要处理运行库和许可文件。
- 使用公开预编译包不代表已购买 Qt 商业许可证。项目应逐模块核对 LGPL/GPL/商业许可及第三方许可；正式分发前另行处理动态链接、许可告知、对应源码等义务。
<a id="platform-matrix-v56"></a>

### v56 平台依赖盘点（未完成干净机验收）

| 项目 | 当前可追溯事实 | 尚未证明 |
| --- | --- | --- |
| 系统 | 本机 `WIN-DEV-PVE`、Windows 11 Pro for Workstations、控制台 Session 2 | Windows 10 1809 及以后版本的实际运行矩阵 |
| Qt | Qt 6.12.0 MSVC x64，产品链接 Core、Gui、Widgets、Concurrent；测试另用 Test | 目标机缺少 Qt SDK 时的完整部署包和插件集合 |
| 编译器 | 当前开发环境由 `Enter-QtEnv.ps1` 导入 MSVC x64，现场工具集为 14.44.35207，Pi 静态核到 VS Build Tools 2022 17.14.46、`cl` 19.44.35230、Windows SDK 10.0.26100.0；Qt 配置摘要记录其构建编译器 19.44.35227.0 | `CMakeLists.txt` 要求 Qt **至少** 6.12，并未锁定 `EXACT`。`Enter-QtEnv.ps1` 选择最新可用 VS，未锁定工具集或 SDK。Scoop 清单只固定 Qt 归档，不固定整套工具链 |
| QPA | `windows` 被动窗口和 `offscreen` 离屏入口均有证据。`offscreen` 只用于测试 | 自然前景、系统 DPI、IME 和原生文件框的干净机行为 |
| 发布依赖 | [构建回执](#release-receipt-v59)绑定候选；[静态导入核验](#release-imports-v60)逐个检查部署映像；[成品读回](#package-verification-v58)检查成员、架构与摘要 | 不证明目标机提供全部外部依赖、动态加载或实际模块路径，不安装 VC++ 运行库 |
| 产品能力 | v0.11.0-alpha 仍是只读包。`dev` 源码包含受限编辑和另存，但能力门、文档和发布包版本不同 | 不能把公开 alpha 包的验证外推到 `dev`，也不能把开发机运行外推到干净 Windows |

因此当前支持结论仅限于本机 Windows 11、Qt 6.12.0 MSVC x64 开发环境。Windows 10、干净 Windows、自然前景 DPI／IME、原生文件框和正式发行包仍需独立验收。本机 SDK 的完整性校验也不是对所有二进制行为的安全证明。

公开 v0.11.0-alpha 的固定 ZIP 与未公开 v0.12.0-alpha C 候选均只代表各自的 Windows 11 本机有限验证，不能外推当前 dev。

**0.14.0-dev**：普通构建打开 `PT_RENEW_TRACK_CREATION` 时提供[同层自由折线](usage.md#polyline)、[受限单端编辑、拖动和顶底换层](usage.md#track-endpoint)、[自由走线分段](usage.md#split-track)及[框选移动、复制、合并与删除](usage.md#block-move)。普通构建即使选择 Release 优化也仍为 `-dev`。只有 `PT_RENEW_RELEASE_BUILD=ON` 使用 `0.14.0-alpha`，强制开启上述规范简单板编辑，不改普通构建的缓存选项。要重建 0.13，使用下述合并提交和该版本的打包器。

**[0.14 发行候选](releases/v0.14.0-alpha.md)**：保留 0.13 的 `track_creation=true` 和 `track_creation_scope=simple-pcb-file-4-only`；生成配置、构建回执和 ZIP 元数据还须有 `track_editing_scope=simple-ft-12mil-top-bottom-v1`，限定新增的折线、单端、换层、打断和框选操作，不缩小原有单线平移／删除范围。元数据显式区分可编辑、可另存与不支持覆盖保存、改宽或电气布线。发行脚本拒绝旧版和开发版回执、范围缺失或互换、非布尔能力声明、错误版本的包内指南。此标识是范围约束，不能替代实际运行。

Windows 图形程序的 `--version` 验收应重定向输出、读取进程退出码并设超时，不以 PowerShell 返回提示符为准。0.14 首次在 PowerShell 直接启动离屏开发版 `--version` 后，终端命令已返回但该进程仍驻留；核实为独立版本查询后清理。重测仅在子进程环境设 `QT_COMMAND_LINE_PARSER_NO_GUI_MESSAGE_BOXES=1`，捕获到 `pt-renew 0.14.0-dev`，退出 0。候选部署的 `--version`、`--help` 使用独立等待和输出捕获，均正常退出。

[整板试摆复核](reference/editing/pcb-save-as.md#layout-review)开发提交 `f515988b`，布局修正及最终受测提交 `8ffd1ab3`。两棵独立 Release 树均为 `0.14.0-dev`、非发行配置。三轮定向各 5/5；走线入口开／关全量各 28/28 组，分别 1,769／1,716 项。新增 6 项（铜 3、编辑 1、导航 1、写出 1），扩展原有区间对照 512 组和组合字节模板。验收脚本首次因嵌套换行转义出错未启动程序，修正后实际开发 EXE 离屏交互三轮均通过。每轮核三份模板、七次候选摘要、未动件原位接触拒绝、过期回执及 221 字节普通另存重开。首轮后提示分行，第二轮汇总表空白使窗口高达 817 像素；改按表头和行高保留可滚动区域，最终同宽 680 时最高 625 像素。证据 `.local-analysis/priority-one/layout13/`，顺序为 `run01/`、`final/`、`compact/`，**最终采用 `compact/receipt.json`**。图片核对首次按 12 次读取断言失败，查明 `two.png` 被读两次，按文件名、次数及哈希核实 13 次回执覆盖全部 12 图。对两图第二行疑似截断的意见，复读并对齐六图核查，文字底行一致，只有字节数字区域像素不同，未发现截断。见 `review.txt`、`reads.py`、`text-pixels.ps1`、`integrated.xml`、`closed.xml`、`audit.json`。未验证可见桌面、原软件往返或元件写入。

[试摆净变化汇总](reference/editing/pcb-save-as.md#component-summary)开发提交 `c983451e`，两棵独立 Release 树均为 `0.14.0-dev`、非发行配置。三轮定向各 5/5；走线入口开／关全量各 28/28 组，分别 1,763／1,710 项。新增 3 项（编辑 1、导航 2），原交错用例另核 3,072 份回放汇总。首轮实际开发 EXE 离屏验收在表内按 Return 后未通过返回画布断言，退出 81；按钮用例未覆盖此路径。改由表格处理两种回车，补空表、取消选择、同件与换件回归。保持相同驱动，后两轮都通过，每轮 9 张汇总图和 2 张画布图，核表行、定位及重开画布 8 个角点，最终 11 图逐份复核，未见关键内容遮挡。关闭预览后普通另存重开，221 字节与输入相同。见 `.local-analysis/priority-one/layout12/` 中 `first-failure.txt`、`run01/events.txt`、`run02/`、`final/receipt.json`、`integrated.xml`、`closed.xml`、`verify.py`、`pixels.ps1`、`audit.json`。不是原软件往返、可见桌面或正式元件写出验证。

[试摆撤销与重做](reference/editing/pcb-save-as.md#component-sequence)开发提交 `8dc0a249`，两棵独立 Release 树均为 `0.14.0-dev`、非发行配置。两轮定向各 5/5；走线入口开／关全量各 28/28 组，分别 1,760／1,707 项。新增 4 项（铜 1、编辑 1、导航 2），另扩展三件交错用例到 4,608 个状态。两轮实际开发 EXE 离屏交互各核 12 张图、48 个焊盘角点和两处占位盘取样。首轮后补充按钮步数及放弃重做路线的提示；最终图逐份复核，提示与按钮无遮挡，视口边缘可裁切背景。[同一复原目标](reference/board/copper-analysis.md#component-impact)随 U1 的撤销、重做而通过、拒绝；在途比较回到相同姿态与输入也作废。关闭预览后普通另存和重开，221 字节与输入相同。见 `.local-analysis/priority-one/layout11/` 的 `first.xml`、`second.xml`、`integrated.xml`、`closed.xml`、`final/receipt.json`、`pixels.ps1`、`verify.py` 和 `audit.json`。不代表正式提交、原软件往返或可见桌面验证。

[多元件试摆](reference/editing/pcb-save-as.md#component-sequence)开发提交 `2c1f8895`，两棵独立 Release 树均为 `0.14.0-dev`、非发行配置。走线入口开／关均通过 28/28 组，分别 1,756／1,703 项。新增 5 项（铜 1、三元件交错 1、导航 3）。首构建 C2065：标签显隐仍引用已移除的单件变量，改按锚点控件是否存在判断；之后两次定向均 5/5。实际 EXE 首轮离屏交互通过，但累计提示换行后画布遮挡铜结果，改用当前宽度的布局高度约束窗口，并加窄窗回归。独立像素工具初次只按底色定位，漏算右侧被背景焊盘占满的列；改按底色与盘色合并定界并在可见盘内取样。两轮各 11 张图、44 个角点和 4 处另一元件的背景取样通过；最终图逐份复核，边缘背景可裁切，目标和文字无遮挡。证据 `.local-analysis/priority-one/layout10/` 的 `first-build-failure.txt`、`second.xml`、`third.xml`、`run01-review.txt`、`integrated.xml`、`closed.xml`、`final/receipt.json`、`pixels.ps1`、`verify.py`、`audit.json`。未验证可见桌面、原软件往返或正式元件保存。

[连续试摆](reference/editing/pcb-save-as.md#component-sequence)开发提交 `2fe32230`，两棵独立 Release 树均为 `0.14.0-dev`、非发行配置。走线入口开／关均通过 28/28 组，分别 1,751／1,698 项。新增 9 项（铜 3、历史 4、导航和字节各 1），含 64 种三步转角组合。三次定向均 5/5。两轮实际开发 EXE 离屏试摆，首轮继续后输入归零，第二轮另显示累计位移和净转角以区别本步输入。最终 10 张原图按摘要复核，6 张黄色目标和 4 张仅蓝色起点共 40 个焊盘角点通过，后四图无黄色残影。见 `.local-analysis/priority-one/layout9/` 的 `third.xml`、`integrated.xml`、`closed.xml`、`final/receipt.json`、`pixels.ps1`、`verify.py`、`audit.json`。普通另存的是未变工作板，不代表元件落盘、可见桌面、干净机或原软件往返。

[旋转受限预检](reference/editing/pcb-save-as.md#component-preflight)开发提交 `fad68387`，两棵独立 Release 树均为 `0.14.0-dev`、非发行配置。走线入口开／关均通过 28/28 组，分别 1,742／1,689 项。新增铜与隔离 11 项（含 756 组旋转半 mil 边界）、事务 5 项、导航 1 项，另扩展两种网表来源用例。两次定向均 5/5。两轮实际 EXE 离屏操作，最终 10 张截图按摘要核对，40 个目标盘角点均在 2 像素容差内。180° 时原位与目标重合；部分背景走线在视口上沿裁切，目标和预检读数完整。普通另存与输入一致，未写旋转结果。证据 `.local-analysis/priority-one/layout8/` 的 `second.xml`、`integrated.xml`、`closed.xml`、`final/receipt.json`、`pixels.ps1`、`verify.py`、`audit.json`。不代表可见桌面、干净机或原软件往返。

[旋转混合历史和标签方向](reference/editing/pcb-save-as.md#component-rotation-history)开发提交 `3f840bd8`，两棵独立 Release 树均为 `0.14.0-dev`、非发行配置。走线入口开／关均通过 28/28 组，分别 1,725／1,672 项。新增写出 4 项、历史 3 项、铜比较 1 项，另扩展导航测试。前三次定向均 5/5；前两次弧掩码移位有 C4334，改为 64 位参与移位后复验无该警告。两轮实际 EXE 离屏交互，最终 9 张图核两标签、目标和越界，复用 `layout6/pixels.ps1` 检查 32 个盘角点和无效图无残影。首次图证复核只读出两图 X 位移的首位 6，核字形像素及同会话再读原图确认完整 60。见 `.local-analysis/priority-one/layout7/` 的 `first-warning.txt`、`third.xml`、`final/receipt.json`、`audit.json`。另存的是未变原板，不代表可见桌面、原 AUTOTRAX 或旋转落盘验证。

[元件增量旋转预览](reference/board/library-analysis.md#component-rotation)开发提交 `44b1c7ce` 在两棵独立 Release 树验证，`0.14.0-dev`、非发行构建。走线入口开／关均通过 28/28 组，分别 1,717／1,664 项。新增 3 项几何、10 项铜比较回归，含 480 组角度对照；另扩展外部 NET 和板内 NETDEF 两项界面测试。两轮实际开发 EXE 离屏交互，首轮越界已禁比较但仍提示平移预检，已将无效输入与零位移区分并复测。最终 9 张原图按摘要复核，8 张有效图共 32 个目标盘角点通过像素检查，越界图无目标。视口按原位和目标适配，远处背景铜可能裁切。证据 `.local-analysis/priority-one/layout6/` 下 `first.xml`、`second.xml`、`integrated.xml`、`closed.xml`、`run01/`、`final/receipt.json`、`pixels.ps1`、`audit.json`。未验可见桌面或原程序往返，不支持旋转提交或保存。

[元件位移受限预检](reference/editing/pcb-save-as.md#component-preflight)开发提交 `9627ba32` 在两棵独立 Release 树验证，`0.14.0-dev`、非发行构建，走线入口开／关分别 28/28 组、1,704／1,651 项。新增 21 项铜／字段和 4 项事务回归，含 252 个半 mil 边界对照；导航测试另核预检提示作废。途中禁复制导致会话隐式移动赋值不再生成，原放置控制器测试构建报 C2280；显式恢复移动构造和赋值后原 16 个上下文失效场景全部通过。两轮开发 EXE 离屏交互，最终 8 图，初次复核误将第 20 行读作走线；原图复读、控件和源板一致为 CP 第 20 行、FT 第 24 行。见 `.local-analysis/priority-one/layout5/` 下 `first-build-failure.txt`、`third.xml`、`final/receipt.json`、`audit.json`。不代表可见桌面、原版往返或元件落盘验证。

[元件位移铜连接比较](reference/board/copper-analysis.md#component-impact)开发提交 `ca3e3bbb` 在两个独立的 Release 工作树启用测试，均为 `0.14.0-dev`、非发行配置。走线入口开／关分别通过 28/28 组、1,679／1,626 项，各新增 22 项铜比较与 2 项界面测试。两次实际开发 EXE 离屏操作验证活动来源、相切、拒绝和只读另存重开；最终 7 张截图，原位和目标框完整，视图只适配两框，远处的背景铜在边缘有裁切。材料见 `.local-analysis/priority-one/layout4/audit.json`。不是可见 Windows 桌面或原软件验证。

[元件与走线混合历史](reference/editing/pcb-save-as.md#component-history)开发提交 `82d66e18` 的 Release 双配置均为 `0.14.0-dev`、非发行构建，走线入口开／关分别通过 28/28 组、1,655／1,602 项。新增 8 项测试，包括 24 种交错次序的 288 个状态和外部映射不变而铜分离的对照。真实开发 EXE 两轮离屏操作只验证原有走线历史、另存与元件只读预览；最终 5 张图、3 份 PCB，未开放或实测元件位移落盘。见 `.local-analysis/priority-one/layout3/audit.json`。

[元件标签限位和内存平移对照](reference/editing/pcb-save-as.md#component-translation)开发提交 `1b053333` 在相同的两套非发行配置中，走线入口开／关分别为 28/28 组、1,647／1,594 项。默认开发 EXE 完成两轮真实离屏交互，最终 7 张图；读图时曾把 X 下限误作 Y 下限，按控件记录和同图复核纠正。首次临时驱动核验使用旧文件数，删除前停止；修正为上批相对路径集合加本批生成的 `draw.inc`。证据见 `.local-analysis/priority-one/layout2/first-audit-failure.txt` 和 `audit.json`。

[元件位移预览](reference/board/library-analysis.md#component-preview)开发提交 `925b055f` 在两棵独立 Release 工作树核实版本 `0.14.0-dev`、生成宏 1／0，均非发行构建。走线入口开启时 28/28 组、1,640 项，关闭时 28/28 组、1,587 项；两边均通过 8 项元件几何与 2 项界面新增回归。默认开发 EXE 离屏复验含快捷键及 M→V、6 张图、另存重开和组件原字节对照。见 `.local-analysis/priority-one/layout1/audit.json`。不改变已冻结 RC1 的能力。

折线开发提交 `7979d8fe` 在两棵独立工作树以 Release、`BUILD_TESTING=ON`、`PT_RENEW_RELEASE_BUILD=OFF` 验证。`PT_RENEW_TRACK_CREATION` 开启时 28/28 组、1,597 项；关闭时 28/28 组、1,545 项。两边各含 24 套 QtTest 和 4 套 Python；关闭对照验证入口限制，不是发行构建。见[真实程序离屏验证](reference/editing/track-placement-ui.md#restricted-product-candidate)及 `.local-analysis/priority-one/alpha14f/audit.json`。

**[0.13 基础绘制合并版](releases/v0.13.0-alpha.md#merged)**：普通构建 `PT_RENEW_TRACK_CREATION` 默认 ON，可设 OFF 做关闭对照。发行构建 `PT_RENEW_RELEASE_BUILD=ON` 固定打开受限新增，不沿用关闭缓存。生成头宏须为 1、配置为 ON，回执和 ZIP 的 `track_creation` 须为布尔真、`track_creation_scope` 须为 `simple-pcb-file-4-only`。不声明覆盖保存、通用原软件往返或干净机验证。0.12 与 0.13 回执不可互用。

**历史 0.12 修订候选**：[成品与验证](releases/v0.12.0-alpha-verification.md#rc2)。`PT_RENEW_TRACK_CREATION` 在 dev 默认 ON，修订发行分支默认 OFF；下述 `PT_RENEW_RELEASE_BUILD=ON` 不论缓存值都关闭新增。生成的 `Version.h` 和发行配置必须同时禁用，回执与包内 `track_creation` 都必须为布尔假。旧版无此字段的回执不再用于新打包。普通另存也拒绝内部新建段。开发配置和关闭配置分别运行开放入口与禁用入口测试。打包时仅把说明中分隔标记前的用户指南放进 ZIP，历史报告不进包。

<a id="release-imports-v60"></a>

### Windows 部署映像的静态导入核验（v60）

`scripts/package-release.py` 使用开发环境中 `VCToolsInstallDir/bin/Hostx64/x64/dumpbin.exe /dependents`，逐一读取暂存的 `pt-renew.exe`、根目录 DLL 和各子目录 DLL，不执行被检文件，不扫描 `vc_redist.x64.exe` 安装器。只接受已识别的 MSVC 英文输出，分开记录普通与延迟导入。工具失败、版本中途改变、输出结构不符或依赖段为空均停止打包，不把无法读取当成零依赖。

- 包内导入名按大小写无关匹配，必须能在应用根目录找到；插件子目录的同名文件、开发机 PATH 或 Qt SDK 均不补缺。每个 DLL 自己的导入也要检查。Windows 组件清单、`api-ms-win-` 契约和已列明的 VC++ 运行库可列为外部前置条件；其他未随包提供的依赖一律拒绝。新增合法外部依赖需先核定分类。
- `release-imports.json` 记录工具版本、受检相对路径、SHA-256、两类导入和外部前置条件。扫描前后核对映像摘要；报告本身计入 `FILES.sha256`。成品读回核对报告覆盖的全部映像与 ZIP 读回摘要，并重新计算外部依赖分类。发行测试共 23 项，含新插件间接缺库、错目录、扫描中换件、报告漏项及工具失败。
- 这不验证目标系统是否解析 API Set 或提供 `icuuc.dll` 等组件，不检查导入符号版本、Qt 插件发现、运行时 `LoadLibrary`、安装器载荷或实际加载路径。仍须按同一正式包摘要在独立干净 Windows 下验证，见[探索 EX-040](exploration-backlog.md#ex-040)。

**实测**：在合并提交 `5febec41f40fa6384578ca64b101a7689b8ca6ce` 从干净树独立构建，包含网表和圆弧修复。EXE 722,944 字节，SHA-256 `543b1005ecfb8cfdcac386f70ac614c2733a07db2ffb35083c5767d31041761e`，构建回执 SHA-256 `96b179aa2900973b4531cf304cdbb7bb7cb2c4fb2d04b0609dadac22491ae262`。真实 `windeployqt` 加诊断元数据、回执和导入报告共 23 项，ZIP SHA-256 `7f3d5d89119010bc5681971a116e5c2f89940d28b7f31bd7aa3a3aed5f71da75`。`dumpbin` 14.44.35230.0 对 17 个映像按文件去重后合计 237 条普通导入，第二次用同一工具按 DLL 行提取集合逐项一致。未见延迟导入，该分支仅做合成验证。外部依赖去重后为 53 个 Windows／API Set 名称和 5 个 VC++ 运行库名称。清单见 `.local-analysis/priority-one/v60/deployment-7f3d5d891190.json`；临时 ZIP 已清理，未打正式许可及源码附件，未启动发行包。

<a id="release-receipt-v59"></a>

### 选定 Windows Release 构建与回执（v59）

常规开发和测试仍用[构建预设](#build-presets)。发行脚本不再接收仅有版本头和 EXE 的目录，也不为旧 EXE 补开回执。在干净的目标提交上，从项目根目录的独立 PowerShell 运行，`$build` 必须尚不存在：

~~~powershell
$qt = "$HOME/scoop/apps/qt6-msvc/current"
$build = "$PWD/build/release-candidate"
& ./scripts/Enter-QtEnv.ps1 -QtPrefix $qt -BuildAction {
    python -I -B scripts/package-release.py --build-only --build $build --qt $qt
    if ($LASTEXITCODE) { throw '候选构建失败' }
}
~~~

在候选选定时**独立保存**输出中的 `build_commit` 和 `receipt_sha256`。复核时将两者分别赋给 `$commit`、`$receipt`，不要从待验目录重新推导预期值。构建与打包仓库可处于不同提交，打包仓库须能解析构建提交的 Git tree。

~~~powershell
python -I -B scripts/package-release.py --verify-only --build $build --qt $qt `
    --expected-commit $commit --receipt-sha256 $receipt
~~~

正式打包需在同一开发环境中保留这四个参数，把 `--verify-only` 换成 `--output <全新输出目录> --qt-sources <官方对应源码目录>`。只有经独立核定的发行源码和能力清单才适用，不将 dev 构建当作已验发行候选。`--verify-only` 不启动程序、部署或生成发行附件。

- `--build-only` 检查构建前后 Git 工作树和 HEAD，全新 Ninja 目录只构建 `pt-renew` Release。CMake 写入产品和 Qt 版本、Qt 配置目录、编译器及版本，工具集和 SDK 版本取自该次开发环境。脚本检查配置及 PE 头，在 `release-build.json` 记录提交、tree、目标、相对文件名、字节数、EXE 与 Qt6Core 摘要。构建失败不签发回执。
- 打包前核验指定回执摘要、提交与 tree、生成配置、版本头、EXE 和 Qt6Core。`packaging_commit` 与兼容字段 `source_commit` 表示打包树 HEAD；真实构建来源看 `build_commit`、`build_tree` 与 `build_receipt_sha256`。ZIP 必须带回执，读回时交叉核对发行元数据和部署字节。26 项打包回归覆盖脏树、旧目录、构建失败、同版本换 EXE、错误配置、回执缺失、能力与说明混用、成品不一致等。
- 可信边界是本机受控构建和独立保存的候选记录。回执不是签名；前后 Git 检查不能证明构建期间完全没有瞬时修改或忽略文件影响。SDK 环境版本不等于逐个验证实际头文件、库和加载路径。未从 PE 版本资源反推应用版本。

**本机诊断**：构建提交 `6dfd36ef1d3f40de41687df8a331cfecccd3234f`，tree `e4f975f53c268d4b9f0357f2f6d105bcb6bd2911`，Qt 6.12.0、MSVC 19.44.35230.0、工具集 14.44.35207、SDK 10.0.26100.0。EXE 721,920 字节，SHA-256 `4a8d54ca67bfe4d9e70151133b42b3e359eab21ee17a2335e9828412e06ed3af`，回执 SHA-256 `f48f9cb434f7b7f34c3c98b1bd834b465c6119b68005c155760e44e0009e8f66`。CLI 正例通过，传相同版本旧提交 `c61bac8b` 拒绝。用 `f0083ea3` 的脚本、真实 `windeployqt` 和诊断元数据读回 22 项，ZIP SHA-256 `e2ed593dbf2f166be09e24dba2997ae12aa1a7b15c0d10371d90c6012616e213`；临时包已清理，清单见 `.local-analysis/priority-one/v59/deployment-e2ed593dbf2f.json`。该构建不含并行的网表修复。未打正式许可及源码附件，未做[独立干净机验收](exploration-backlog.md#ex-040)。

<a id="package-verification-v58"></a>

### Windows x64 成品读回（v58）

v58 在复制前取输入 EXE 摘要，复制后及部署完毕再核对。当时 `build_commit` 为 `null`，不能识别打包前就拿错的同版本 EXE；现行脚本另有[强制回执检查](#release-receipt-v59)。

脚本生成 `FILES.sha256` 后先写 `.zip.unverified`，关闭后从头读回，核对唯一顶层目录下的成员集合、重复名、大小写冲突及每项 SHA-256。清单本身与生成时字节比对，不自列摘要；`release-info.json` 中的 EXE 摘要须与暂存快照一致。读回失败不改成 `.zip`，不产生 `SHA256SUMS.txt` 或 `package-result.json`。12 项 `tests/test_package_release.py` 合成回归覆盖成功与失败路径，包括错置插件、架构不符、摘要漂移及重复成员。

- 必需非空：`pt-renew.exe`、`Qt6Core.dll`、`Qt6Gui.dll`、`Qt6Widgets.dll`、`platforms/qwindows.dll`、`qt.conf`、`vc_redist.x64.exe`、发行元数据和清单。产品 EXE 与每个 DLL 检查 MZ、PE 偏移和签名、AMD64、PE32+ 及映像类型。安装器外壳不套用 x64 门；存在不证明已安装。
- 对与部署摘要一致的本机 Qt 6.12.0 插件运行 `dumpbin /dependents`：`qsvgicon`、`qsvg` 直接导入 `Qt6Svg.dll`，`qtuiotouchplugin`、`qnetworklistmanager`、`qcertonlybackend`、`qschannelbackend` 直接导入 `Qt6Network.dll`。v58 脚本按这六个插件路径检查相应库；现已改为[逐映像核对实际导入](#release-imports-v60)，仍不强制安装可选插件。

**本机实测，仅诊断包**：干净工作树 `a25e6d94` 的 `pt-renew` Release，Qt 6.12.0、MSVC 19.44.35230.0、SDK 10.0.26100.0；EXE 721,920 字节，SHA-256 `e48b6d905be27231e4c5898910e4776d0cba1b87867a4ee2620c84bb4c0ed692`。`dumpbin /dependents` 与 `windeployqt` 均只列出 Core、Gui、Widgets 三个直接 Qt 依赖，没有 `Qt6Concurrent.dll`；还需 MSVCP140、VCRUNTIME140 与 VCRUNTIME140_1 等运行时。真实部署另收集 Network、Svg，跳过可选 OpenSSL 后端。最终诊断 ZIP 21 项（含 16 个 DLL），38,706,260 字节，SHA-256 `947404bb819292567973c2c37a8f87ac745482b1edd2e10c236c4c0f7fd9843b`；临时包已清理，成员摘要见 `.local-analysis/priority-one/v58/deployment-947404bb8192.json`。

该实验使用真实部署与脚本的 `write_verified_zip`，不含正式许可和源码附件，未重打发行包或启动产品。成员与头部核验不等于完整导入、延迟加载和动态插件解析。独立干净 Windows、运行库初态及真实 DPI／IME／原生框仍见[探索 EX-040](exploration-backlog.md#ex-040)。

<a id="package-provenance-v57"></a>

### v57 构建来源与部署清单边界（当时的静态审查）

以下只描述 v57 时的打包脚本；后续成员、摘要与 PE 检查见[成品读回](#package-verification-v58)。

只读复核 `scripts/package-release.py` 的实际逻辑后，确认版本检查读取的是构建目录 `generated/application/Version.h`，随后直接复制同目录的 `pt-renew.exe`。该检查只绑定版本字符串，不能识别同版本但来自不同构建的 EXE。元数据中的 `source_commit` 则由脚本所在的打包仓库执行 `git rev-parse HEAD` 得到，表示打包脚本仓库的提交，不是生成该 EXE 的源码提交。当前没有随构建产物传递、可供脚本核验的构建回执。

元数据把 `architecture` 写成固定的 `windows-x64`，`qt_version` 写成固定的 `6.12.0`。脚本未读取 PE 头、Qt 导入库或实际部署 DLL 来确认这些值。构建版本头、文件名、Qt 安装路径和打包目录名一致，仍不能证明二进制架构或工具链来源一致。

打包步骤会执行 `windeployqt --compiler-runtime`，生成暂存目录文件摘要并压成 ZIP。它没有检查 `platforms/qwindows.dll`、VC++ 运行库安装器或 DLL 传递依赖是否在最终 ZIP 中，也没有在写入后独立重读 ZIP 成员与摘要。收集安装器也不等于在目标系统安装运行库。当前 Windows x64 标记和依赖完整性因此属于脚本声明，尚不是对成品二进制及闭包的检查结果。

后续可由构建步骤为具体 EXE 生成回执，至少绑定源码提交与 tree、目标配置、Qt／MSVC／SDK 版本、实际 EXE 路径、PE 架构、字节数和 SHA-256。打包时应核对输入 EXE 与回执摘要一致，分别记录构建提交和打包提交，并在复制及 ZIP 读回后复核成员和摘要。依赖检查需要单独列出包内 DLL、系统组件、可选插件和 VC++ 运行库前置条件，并对遗漏、错架构或同版本错 EXE 设置失败测试。

本次只审阅源码和现有说明，没有重新打包、检查当前 EXE 的 PE、解析依赖闭包或启动程序。EX-040 仍缺独立干净 Windows 10／11、VC++ 运行库不同初态、真实系统 DPI、IME、原生文件框与自然前景验证。在这些证据完成前，不提高平台支持声明。
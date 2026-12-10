# PT Renew

**v0.12.0-alpha 轻量编辑源码已合入 main，标签和公开发行附件尚未发布**，见[候选范围与验证](docs/releases/v0.12.0-alpha.md)：历史固定 C 候选通过独立 Release 构建、24/24 组自动测试及[48 项 GUI 验收](docs/releases/v0.12.0-alpha-verification.md#gui-matrix)，正式新增仍禁用。2026-12-10 HTTPS 只读查询确认远端基线与上述状态；下方下载仍为 v0.11.0-alpha 只读发行包。本轮环境缺口、两项 JS 修复和待复现风险见[全工程审查](docs/engineering-review.md)。

使用 **C++ + Qt 6** 重建 DOS 版 Protel AUTOTRAX 的 Windows 桌面工程。当前支持旧 PCB / LIB / NET 资料查看、选择定位、测量及受限铜层分析；dev 另有自由走线编辑和保留原件的另存为。

[下载 Windows 测试版](https://github.com/Kylineyes/pt_renew/releases/tag/v0.11.0-alpha) · [使用指南](docs/usage.md) · [按软件主题阅读文档](docs/README.md) · [当前进度](PROGRESS.md)

## 选择使用范围

| 版本或路径 | 可以使用的能力 | 当前限制 |
| --- | --- | --- |
| 已发布 v0.11.0-alpha | PCB / LIB / NET 只读查看，选择、定位、测量及端点捕捉，受限铜分析 | 不含编辑、保存或新增；见[发布说明](docs/releases/v0.11.0-alpha.md) |
| dev | 已载入自由 FT 的整数整线移动、删除、撤销重做、保存点及另存全新 PCB | 不覆盖原件或已有目标，Ctrl+S 未开放 |
| 当前工作区受限新增 | 规范纯FT/CRLF/七字段extra1板的12mil顶/底层；正式鼠标菜单、Windows另存及产品/原软件双重重开已验 | 已合入dev，未发行；小写p→t、参数字段IME及预览换板补验通过，画布F3/铜层焦点已人工确认，其它上下文仍待验，NETDEF/其它格式新增仍拒绝；见[验收范围](docs/track-placement-live-verification.md#restricted-product-live-result) |

文字与部分轮廓为近似显示，旧格式覆盖受限。网络引脚映射与铜几何接触各有独立边界；当前不提供完整 DRC、断短路确认、交互布线、元件放置或生产输出。

## 开始使用

下载压缩包后完整解压，运行 pt-renew.exe；保留配套 DLL、插件和许可目录。Ctrl+O 打开板图，Ctrl+L 浏览封装库，Ctrl+Shift+N 载入外部网表。详细操作见[使用指南](docs/usage.md)。

从源码构建，在项目根目录的 PowerShell 中运行：

~~~powershell
& ./scripts/Enter-QtEnv.ps1 -QtPrefix "$HOME/scoop/apps/qt6-msvc/current"
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
& ./build/debug/pt-renew.exe
~~~

当前环境已通过实际构建验证：Qt 6.12.0 MSVC x64、Build Tools 2022 17.14.46／MSVC 19.44、Windows SDK 10.0.26100.0，以及 Scoop 的 Python、CMake、Ninja。Release 构建成功，offscreen CTest **24/24组通过**。组件与命令见[环境恢复及验证](docs/qt-development.md#msvc-build-verified)，打包见[发布构建](docs/releases/v0.11.0-alpha-build.md)。

## 逐步了解软件

[文档导航](docs/README.md)按“能力概览 → 软件主题 → 实现与验证 → 原始报告”组织。可直接选择[板图](docs/topics/board.md)、[交互测量](docs/topics/interaction.md)、[编辑保存](docs/topics/editing.md)、[封装库](docs/topics/library.md)、[网络检查](docs/topics/connectivity.md)、[原软件研究](docs/topics/legacy.md)或[工程验证](docs/topics/engineering.md)。

开发接手读[HANDOFF](HANDOFF.md)；探索 agent 从[工程逻辑待办](docs/exploration-backlog.md)领取事项，并遵循[研究与沉淀规则](docs/exploration-workflow.md)。按问题追查全部报告使用[资料索引](docs/reference-index.md)。协作遵循[AGENTS](AGENTS.md)：独立分支开发、验证后合入 dev，main 由用户处理。

原软件、安装介质、用户板图、库及字体不随本项目授权分发；pt/、pt_install/、.local-analysis/、SDK、构建、截图和数据库不提交。测试优先使用自主合成数据，写入验证使用隔离副本。

# PT Renew

**独立画板（源码）**：按 Ctrl+Alt+B [新建项目](docs/usage.md#独立画板项目)，可编辑六个信号层和多边形板框，放置受支持的 LIB 元件，按外部 NET 排件、生成飞线、预览自动布线并输出检查报告。旧工作板与新项目相互隔离。源码标签不含 Windows 附件。

**主窗口自由走线与 [0.14 自由走线编辑候选](docs/releases/v0.14.0-alpha.md)**：在规范简单板上按 F3，勾选[连续折线](docs/usage.md#polyline)，可依次画出水平、垂直或 45° 的自由走线。画布 Backspace 退一点，提交后 Ctrl+Z 一次撤销整条。不检查网络或避障。

选中规范简单板的自由走线，按 Ctrl+E 或画布 E→T，可修改单个端点或在顶层和底层之间换层。也可按住 Shift 拖动端点，松开后核对坐标再确认。按 Ctrl+B 可以把一条线[分成两段](docs/usage.md#split-track)，不留缺口。用 Ctrl+D [框选多条走线](docs/usage.md#block-move)，Ctrl+Shift+B 整组移动，Ctrl+Shift+C 复制，Ctrl+Shift+J 合并同层共线相接的两段，Ctrl+Delete 确认删除。未选的相邻走线不会跟随，不自动补过孔。见[操作指南](docs/usage.md#track-endpoint)。

**仅 dev（不含 0.14 RC1）**：Ctrl+F 检索板上元件，Enter 定位，画布 Ctrl+Alt+M [预览元件位移](docs/usage.md#component-preview)。只对比轮廓，不修改板图。

**main 已合并 [v0.13.0-alpha 基础绘制](docs/releases/v0.13.0-alpha.md#merged)**：Ctrl+N 新建空白板图，画布按 F3，输入可见层 1 或 6，勾选网格吸附，点选两端并确认，Ctrl+Shift+S 另存新文件。仅支持规范简单板的 12 mil 单段自由走线。

截至 2026-12-21，公开下载仍为 v0.11.0-alpha 只读版。轻量编辑版已有 [v0.12.0-alpha 标签与合并版核验](docs/releases/v0.12.0-alpha-verification.md#merged)，标签不代表已上传 Windows 附件。

使用 **C++ + Qt 6** 重建 DOS 版 Protel AUTOTRAX 的 Windows 桌面工作流。支持 PCB、LIB、NET 查看和测量；开发分支还支持自由走线编辑、受限新增和保留原件的另存为。

[下载 Windows 测试版](https://github.com/Kylineyes/pt_renew/releases/tag/v0.11.0-alpha) · [使用指南](docs/usage.md) · [按软件主题阅读文档](docs/README.md) · [当前进度](PROGRESS.md)

## 选择使用范围

| 版本或路径 | 可以使用的能力 | 当前限制 |
| --- | --- | --- |
| 已发布 v0.11.0-alpha | PCB / LIB / NET 只读查看，选择、定位、测量及端点捕捉，受限铜分析 | 不含编辑、保存或新增；见[发布说明](docs/releases/v0.11.0-alpha.md) |
| main 和 dev 源码 | 已载入自由走线（FT）的整数整线移动、删除、撤销重做、保存点及另存全新 PCB | 不覆盖原件或已有目标，Ctrl+S 未开放；[48 项窗口验收](docs/releases/v0.12.0-alpha-verification.md#gui-matrix)对应固定编辑候选 |
| main 和 dev 受限新增 | 符合[源文件条件](docs/reference/editing/track-placement-ui.md#restricted-product-candidate)的简单板可新增 12 mil 顶层／底层自由走线 | 未随只读包发布，不适用于含 NETDEF 的板；见[操作指南](docs/usage.md)和[验收边界](docs/topics/editing.md) |

文字与部分轮廓为近似显示，旧格式覆盖受限。网络引脚映射与铜几何接触各有独立边界；当前不提供完整 DRC、生产级断短路确认、任意封装放置或制造放行。

## 开始使用

下载压缩包后完整解压，运行 pt-renew.exe；保留配套 DLL、插件和许可目录。Ctrl+O 打开板图，Ctrl+L 浏览封装库，Ctrl+Shift+N 载入外部网表。详细操作见[使用指南](docs/usage.md)。

从源码构建：先在独立 PowerShell 终端按 [Qt 环境与构建步骤](docs/qt-development.md#build-presets)配置、编译并运行测试。通过后在同一终端执行 `& ./build/release/pt-renew.exe`。打包说明见[发布构建](docs/releases/v0.11.0-alpha-build.md)。

## 逐步了解软件

[已实现的功能](PROGRESS.md#implemented) · [下一阶段](PROGRESS.md#next) · [尚未开放](PROGRESS.md#remaining) · [17 个菜单逐项对照](docs/topics/interaction.md#command-coverage)

[文档导航](docs/README.md)按“能力概览 → 软件主题 → 实现与验证 → 原始报告”组织。可直接选择[板图](docs/topics/board.md)、[交互测量](docs/topics/interaction.md)、[编辑保存](docs/topics/editing.md)、[封装库](docs/topics/library.md)、[网络检查](docs/topics/connectivity.md)、[原软件研究](docs/topics/legacy.md)或[工程验证](docs/topics/engineering.md)。

开发接手读[HANDOFF](HANDOFF.md)；探索 agent 从[工程逻辑待办](docs/exploration-backlog.md)领取事项，并遵循[研究与沉淀规则](docs/exploration-workflow.md)。按问题追查全部报告使用[资料索引](docs/reference-index.md)。协作遵循[AGENTS](AGENTS.md)：独立分支开发、验证后合入 dev，main 由用户处理。

原软件、安装介质、用户板图、库及字体不随本项目授权分发；pt/、pt_install/、.local-analysis/、SDK、构建、截图和数据库不提交。测试优先使用自主合成数据，写入验证使用隔离副本。

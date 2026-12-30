# 架构、构建与验证

[v0.12.0-alpha GUI验收](../releases/v0.12.0-alpha-verification.md#gui-matrix)：该历史固定候选完成 48 项本机合成场景，原始截图、动作、身份、退出及材料摘要经父审；干净Windows、所有格式和无限并发不在此结论范围。

[文档导航](../README.md) · [接手步骤](../../HANDOFF.md) · [完整资料索引](../reference-index.md)

## 先看结论

产品采用 C++ / Qt 6，几何、文档、命令、文件和界面分层。当前已有构建与专题验证可复用；历史桌面控制及异步实验用于取证和验证，不能将它们的通过数量当作产品整体通过。

## 第一层分析：按职责定位代码

| 层次 | 目录 | 负责的问题 |
| --- | --- | --- |
| 文档与身份 | src/domain | 图元、来源、网表、测量和走线身份 |
| 文件适配 | src/io | PCB / LIB / NET 读取，布局、显式编码、插入和写出 |
| 业务与命令 | src/application | 命令目录、编辑历史、放置状态与引脚映射 |
| 几何 | src/geometry | 轮廓、命中、端点查询、铜接触 |
| 界面 | src/ui | 主窗、画布、浏览器、渲染和交互 |
| 本地工具 | tools | 只读 CLI、研究与控制诊断；按用途区分 |
| 验证 | tests | 合成数据、Qt 事件、CLI 进程与工具测试 |

依赖从界面指向业务和模型，文件层不弹对话框；图元由模型及渲染器处理，不为每段线创建控件。[首阶段架构](../reference/board/reverse-architecture.md)记录设计来源，其早期目录树不是当前完整源码清单。

## 第二层分析：怎样复现开发

在独立 PowerShell 终端按[统一构建步骤](../qt-development.md#build-presets)运行。配置与编译都要放在 `-BuildAction` 回调里。每个工作树的构建目录独立，勿覆盖冻结产物。环境与旧工具链的差异见[实机记录](../qt-development.md#msvc-build-verified)。

桌面程序无需 Python；Python 用于研究、测试和打包。公开只读包见[0.11 发布说明](../releases/v0.11.0-alpha.md)。[0.14 候选](../releases/v0.14.0-alpha.md#rc1)的独立构建和[回执检查](../qt-development.md#release-receipt-v59)与已发布版本分开，不把本机离屏交互当成干净机验证。

独立画板 `.local-analysis/priority-one/parity/` 的验证由两个 Pi 会话分别运行全量 CTest 和真实 alpha EXE 离屏交互。0.24.1–0.29 的有效槽依次为 241a、242a、25a、251a、252a、26a、261b、262b、27a、271a、28a、281a、282b、283b、284a、29a 与 29b。每槽的 `-model` 记录双配置各 30 组结果，`-gui` 包含事件、截图、另存板及摘要。261a 无完整圆角预览，262a 编译缺头文件后误跑旧版（已作废，后续要求三项构建回执与 EXE 版本一致），282a、283a 缺全板与撤销中间证据，均独立新槽重验。不将离屏画面等同原程序实测。

工程输出按[独立项目快照](../usage.md#工程输出仅供复核)生成，文件必须全新，不能用画布当前缩放代替输出比例。30a 的显式十进制钻孔由 `compare_drill.py` 分别核对英寸和毫米；301a 的独立子集解析器核对顶层线、整圆四个象限、填充闪光、过孔闪光以及底层与板框。没有第三方 CAM、原版 TRAXPLOT、打印硬件或生产结果作为背书。

## 第三层分析：怎样解释“通过”

| 证据 | 可以支持 | 不能自动支持 |
| --- | --- | --- |
| 解析／几何单元测试 | 明确输入和拒绝规则 | 原软件兼容 |
| Qt offscreen 事件测试 | 状态与命令逻辑 | Windows 桌面焦点、原生对话框 |
| 真实 Qt 窗口交互 | 指定候选的实际流程 | 所有历史格式、全部并发现场 |
| 原软件现场与文件往返 | 当次目标行为与字节 | 未覆盖层、字段、NETDEF 或全部生产规则 |
| <a id="explore-ex-035"></a> 控制驱动假环境／离线测试 | 门禁、时限、材料逻辑及[旧候选适用边界](../verification/async/async-product-drivers.md#experiment-lineage)；[独立冷读端](../verification/async/async-product-probe-runtime.md#qt-cold)另核真实 Qt 字段；[有效默认与键盘落点](../verification/async/async-product-probe-runtime.md#qt-effective-default)仅离屏，[Windows 对照](../verification/async/async-product-probe-runtime.md#qt-window-witness)只核焦点和状态，不发回车；[在线关联](../verification/async/async-product-probe-runtime.md#qt-bound-state)只读、不放行；[原生框往返](../verification/async/async-product-file-dialog.md#net-transitions)与[缺回执](../verification/async/async-product-file-dialog.md#net-missing)只取消；[隔离选入](../verification/async/async-product-file-dialog.md#net-selection)仅核自有进程、信号与映射；[外部投影](../verification/async/async-product-probe-runtime.md#current-projection)核当前正文和控件身份，不证明历史；[画布说明](../verification/async/async-product-probe-runtime.md#canvas-accessibility)看 FullDescription，不按名称猜文档类型，[空画布帮助](../verification/async/async-product-probe-runtime.md#empty-canvas-help)按实际宽度与字号绘制；[Windows RDP 前景](../verification/async/async-product-probe-runtime.md#canvas-foreground)已核进程内点击与双轮外部焦点，不是外部鼠标 | GUI 成功或目标实际退出  [探索 EX-035](../exploration-backlog.md#ex-035) |

[固定版本验收](../releases/v0.12.0-alpha-verification.md#gui-matrix)、[开发版主窗回归](../verification/product/parallel-save-hardening-live.md#ex030-target-windows)和[原软件菜单实测](../verification/legacy/native-menu-click-audit.md#live-menu-conclusion)分别对应不同目标与证据，不能叠加为全产品通过。

**加载验收的例子。** [正式 CLI 旧样本](../verification/product/parallel-save-hardening-live.md#ex030-cli-live-result)只有正常载入正对照，未命中启动作废；[Windows 九帧](../verification/product/parallel-save-hardening-live.md#ex030-cli-tab-layout-live)走诊断布局与受控排队；[自然加载](../verification/product/parallel-save-hardening-live.md#ex030-cli-natural-window)只用离屏进程测时和几何。三者不可合并为一次实际取消成功。诊断工具的 Python 回放需要对应本地原件，不是随源码交付的全量 CTest。

[心跳离线重放](../verification/control/control-diagnostics-tools.md#phase-cutoff)按日志打点区分首次判定和事后覆盖。采样附带的阶段状态是在判定后另读的；阶段按名称分别统计时可能相互嵌套，不能相加当作 CPU 耗时。

[输入和前景来源判据](../verification/control/control-diagnostics-tools.md#source-evidence)：等待续期、按键保持和当前前景是不同事实。不能从 `user` 状态推定操作者，亦不能用相同的前后采样排除期间切换。诊断不是操作许可。

<a id="pve-offline"></a>

## 不启动 PVE 现场的验证

**日常回归不需要 `build/pve30`。** [主窗编辑测试](../../tests/EditingTests.cpp)的 `identicalBoardRequestsAfterMove` 把[异步换板与嵌套读取](../verification/product/parallel-save-hardening-live.md#ex030-h2-late)移入普通 `pt-editing-tests`。使用独立合成的三个同内容文件，实际鼠标选中第二条自由线，M → T、X=20、Tab、Y=15、确认。核对三条线的身份、几何、层、线宽和附加字段，随后异步请求 B 和附带的 NET：

| 放弃框内的操作 | 必须观察到的结果 |
| --- | --- |
| 明确放弃 | 换到 B，板和网表分别成功一次，清空旧历史 |
| 默认回车 | 取消，板读取报告一次未替换，不启动 NET，A 的已修改工作副本仍可撤销 |
| 在框内同步读取 C，再在原框点放弃 | C 被拒，B 的请求已失效，板和网表均不发完成通知；A 的原始对象、编辑后对象和修订不变 |

每例还核对确认框关闭后同一读取观察者的完成、销毁，所有任务排空及输入原字节。开发自测 `dev1.log`、`dev2.log` 记录直接轮询时模态框内观察者提前销毁，改用外层 `QEventLoop` 交付完成事件，保留严格次序断言。只验证本进程 Qt 事件与业务结果，不能取代 [EX-030](../exploration-backlog.md#ex-030) 的真实外部送达、窗口前景和退出见证。

在项目根运行，构建目录须与冻结版本分开。以下 Python 测试只用合成数据，不依赖本机历史材料；Qt 需要已构建相应目标并配置 Qt 运行环境。

```powershell
python -X utf8 -I -B -m unittest discover -s tests -p test_pve_offline.py
$env:QT_QPA_PLATFORM='offscreen'
ctest --test-dir build/pve-migration -R '^pt-(editing|mainwindow-reentry)-tests$' --no-tests=error --output-on-failure
```

**历史复核与日常测试分开。** 下面的工具仅对已知批次生效，不从网络下载、不写旧目录、不启动历史程序、不签发现场许可。小包及临时副本位于忽略目录 `.local-analysis/pve-migration/`，不进 Git、不发布。下列子命令均用 `python -X utf8 -I -B` 调用。

| 工具及子命令 | 输入和边界 |
| --- | --- |
| [pve_source_check.py](../../tools/pve_source_check.py) | Windows、Python 3.12+、Git 以及 `acceptance-wave/ex030-orca/runtime-kit/payload` 原输入。只导入临时 Git 对象，核验源码树、两份锁文件和 13 份项目覆盖项，不检出上游、不依赖原 `src`，不代表依赖能重装或可完整重编。 |
| [pve_cli_check.py](../../tools/pve_cli_check.py) `prepare` / `check` | `prepare` 仅首次读取原两份 CLI 文本与五个固定解析依赖文件，生成 `cli-inputs.zip`。`check` 仅需该小包、仓库中的原静态比较器和支持权限限制的本机 Node（实测 26.15.0）。只调整比较器临时副本的模块根，重验 1299 处、464 种标识符；不加载待验 CLI，不修改 H2 原入口。初次依赖入口回退产生 DEP0128，按 `esrecurse` 声明的真实文件名还原后无警告。 |
| [pve_offline.py](../../tools/pve_offline.py) `audit` / `drill` | `audit` 从只读原目录核对固定清单、实有路径和每份内容。`drill` 按 SHA-256 临时去重制包，再逐批还原到新目录，逐文件读回，结束自动回收。排除 H2、现场槽、`dist`、编译中间件及清单外的外部宿主，不是整机备份。 |
| `pve_offline.py pack` / `verify` | 仅在确需保留时执行 `pack`，独占生成 `packages.zip`。`verify` 不读原树，按仓库固定摘要核对归档索引、清单与内容。无删除命令。 |
| `pve_offline.py restore --batch live-chain` | 只在新目录 `original-live-chain` 展开迁移时实有文件。加 `--complete` 按清单从其他批同摘要内容补齐到 `view-live-chain`，不能视为该批原始现场。两者均拒绝覆盖，先在同卷临时目录复核再交付。 |

32 批 `read-*`、`live-*` 和 `select-p2` 的原有文件共 5063 份，其中 16 批是完整包；按清单构造的视图共 9842 份文件，含原清单在内只有 549 种内容。仅说明可以离线复核这些字节，不证明外置读取端、运行账户、宿主和计时条件可迁移。其他旧工具仍会使用原路径。移除任何原材料之前，须逐一解除路径依赖，另做留存决策与恢复核验。[H2 冻结资格](../verification/product/parallel-save-hardening-live.md#h2-renew-readiness)不得由本工具替代。

本地验收 `.local-analysis/pve-migration/`：Pi `cyxbmw/gpt-6.2-sol` high（`01a2c53e-be33-7218-90c9-9998df8f8e78`）首轮 `check-a` 两套 Qt 离屏测试 201 + 63 项通过，无跳过。首轮发现单批还原中断可能留下半包，改为暂存校验后发布。二轮确认临时目录允许使用项目专用根后续验，11 项合成测试、源码复算、小包静态核验和 32 批还原均通过，临时包 240404709 字节已回收。没有重跑现场、覆写原目录或验证断电恢复。记录见 `pi/`，原 Qt 日志见 `check-a/`。

## 下一步怎样推进

变更先定位所属模块，运行对应检查；GUI 行为变化要实际启动交互。结果报告指明固定候选、输入、测试范围、失败与未覆盖项。跨模块接口变化再检查相邻消费者，避免堆叠重复实验框架。

## 按需深入

- [工程复核](../verification/product/engineering-review.md#cpp-fix-integration)：两项 JS 修复及四项 C++ 缺陷的复现、修复和分批验收。
- [Qt 开发环境](../qt-development.md)：组件、路径、构建及平台限制。
- [综合候选验证](../history/legacy/native-sample-wave.md)、[核心边界审查](../history/editing/track-core-boundary-review.md)：固定候选和检查范围。
- [主窗真实 Qt 验收](../verification/product/parallel-save-hardening-live.md)：交互、文件输出及原创建者退出证据。
- [构建与打包](../releases/v0.11.0-alpha-build.md)、[发布冒烟验证](../releases/v0.11.0-alpha-verification.md)：发行物来源与局限。

临时材料放当前工作树已忽略目录；优先复用脚本、会话、SDK 和构建。冻结现场不覆盖。分支、提交、原件保护和清理遵循[AGENTS](../../AGENTS.md)。具体现场身份和本机证据见[统一交接](../../HANDOFF.md#evidence)，控制工具历史按[资料索引](../reference-index.md)查阅。

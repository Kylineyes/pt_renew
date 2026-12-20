# 走线放置的主窗与画布接入

<a id="restricted-product-candidate"></a>

## dev 自由走线入口

菜单、画布 F3 和 P→T 共用一个 QAction。命令目录开放入口，具体板图再由 [TrackCreationPolicy](../../../src/application/TrackCreationPolicy.cpp) 判断是否可用。文件信息区固定显示可用性或拒绝原因。

**范围：** 标准 `PCB FILE 4` 头，仅自由FT与ENDPCB，全CRLF且末尾CRLF、无DOS EOF/空白变体；输入为空板或七字段width12、layer1/6、extra1的规范FT序列。正式新增宽度固定12mil，用户必须选择可见顶/底层；坐标沿现有整数、±1000000与非零长度约束，不把模型范围等同原软件全坐标实测。不适用板图禁用新增并给中文原因；旧移动/删除另存保持。NETDEF、元件/其它图元、其它宽度、六字段/LF/混合换行不在本次正式新增范围，显式研究API不受产品策略冒充。

[载入时核验](../../verification/product/editing-stability-windows.md#load-policy-cost)复用严格读取器同一次解析的顶层边界，在读取线程逐记录比对规范字节。主窗只在成功交付后按原件身份缓存结论；焦点、工作修订与撤销不重解析，重开同一路径仍重新判断。参数框返回重新核原件、工作文档、修订、读取代次及图层。新读取期间的过期参数不覆盖持续加载提示，见[实测](../../verification/product/editing-stability-windows.md#focus)。

记录余量随工作副本变化，不缓存。只有源策略已通过的纯 FT 板才可按当前走线数加 `ENDPCB` 一条计算；199999 条走线已经用满 200000 条语法记录，菜单、F3 与 P→T 共用的新增入口禁用。删除可释放名额，撤销／重做和新增后重新计算。其他板不能用此简化计数。普通另存含 Created 时仍独立重解析原件、核对大小和摘要及所有 Created，复用显式 writer 写七字段 CRLF／extra 1，内存 extra 仍空。无 Created 仍走默认 writer。真实输出容量、身份及不覆盖保护不依赖入口判定。

**0.14 开发版：[连续自由折线](free-track-creation-design.md#polyline)**。`trackPolyline` 每次默认关闭。勾选后每次画布单击或面板“加入此点”只确定一个顶点，黄色虚线标记已定段。面板同步末点，离开画布清悬停但保留已定点。编辑输入或取点失败时禁止提交，纠正并加入或退点后重新判断。达到 256 段或用尽板图余量时输入只读，不能再加点，但可以提交已定段或退点。画布 Backspace 退一点，不抢输入框；Esc、隐藏目标层、换板或另存取消草稿。提交按钮显示段数，悬停段不计入；只产生一笔历史。见[操作示例](../../usage.md#polyline)。

**折线验证（`7979d8fe`）**：真实开发版 `pt-renew.exe` 通过 Qt 离屏驱动操作 F3 与 P→T。初轮方向错误显示在滚动区末尾，画布点选也未同步面板坐标；修正后在 1360×920 窗口复核错误置顶、非法输入 `(0,75)` 未覆盖已定末点 `(-100,0)`、提交禁用，顶层网格末点与输入框均为 `(200,50)`。底层面板三段、整笔撤销后的空板、顶层网格三段分别另存、重开，与独立字节模板及 `pt-pcb-check` 重读一致（95、20、105 字节），拒绝覆盖已有目标。QtTest 另核悬停离开、同层端点方向冲突不退回网格及剩余一条容量时仍可提交。证据 `.local-analysis/priority-one/alpha14f/` 下 `run01/` 与 `final/`。`preview.png` 和 `reopen.png` 是底层样例，`canvas.png` 是另一份顶层样例；右上原件说明需滚动，不影响取点提示。不是可见桌面、原版 AUTOTRAX 或电气布线验收。

<a id="explore-ex-029"></a>

**验收范围**：[菜单、Windows 另存及双重重开](../../verification/product/track-placement-live-verification.md#restricted-product-live-result)、[键盘与预览](../../verification/product/track-placement-live-verification.md#input-followup-result)、[人工 F3](../../verification/product/track-placement-live-verification.md#manual-f3-result)与[拒绝原因](../../verification/product/track-placement-live-verification.md#visible-reason-live-result)按各自候选解释。[库文件框与预览](../../verification/product/editing-stability-windows.md#library-dialog)单列 Qt 与原生路径。未覆盖范围见[探索 EX-029](../../exploration-backlog.md#ex-029)。

早期内部候选只开放显式测试接口，参数框允许指定宽度；当前用户窗口固定宽度，只让用户输入可见层 1 或 6。历史构建中头文件依赖识别错误导致 18/25 组通过，后经[双 UTF-8 修复](../../qt-development.md#ex029-incremental-dependency)全量 25/25、实际增量 8/8 通过；这不是窗口证据。

## 显式内部接口

以下是 `src/ui/MainWindow.h` 的程序接口。取点与取消逻辑也服务于用户命令，但直接调用接口不证明菜单或快捷键可用。

| 接口 | 行为 |
| --- | --- |
| `beginTrackPlacement(int width, int layer, QString* error)` | 显式参数开始放置；拒绝无文档、库、隐藏目标层、读取中、模态窗口及画布文档身份不一致；合法开始后清除选择和测量，显示整数取点面板 |
| `setTrackPlacementStart(QPointF, QString*)` | 指定整数 mil 起点，进入等待终点状态 |
| `previewTrackPlacementEnd(QPointF, QString*)` | 更新有效临时终点，不创建永久身份、不改 dirty、修订或历史 |
| `commitTrackPlacement(QString*)` | 控制器成功新增后调用既有 `publishWorkingDocument()`；后端失败保留有效预览并返回原错误 |
| `pickTrackPlacementPoint(QPointF, QString*)` | 默认单段第一次设起点，第二次校验并提交；折线逐点加入，不隐式提交 |
| `cancelTrackPlacement()` | 幂等取消临时放置，不改工作文档 |
| `trackPlacement() const` | 只读控制器状态、参数和临时几何 |

核心仍校验宽度 1..1000000、层 1/6、端点 ±1000000、有限整数和非零长度；主窗不放宽限制。每次取点、预览和提交都经过控制器真实文档指针、编辑修订、文档修订及目标层可见性检查；画布与编辑会话文档身份也必须相同。

## 取点与预览

`BoardCanvas` 仅保存绘制所需的临时宽度、层、起终点和折线已定点列，发出坐标信号，由主窗调用控制器。预览使用目标层颜色、实际线宽和端点标记，没有图元控件或永久身份。

Ctrl+N 或 F→N 以内存模板 `PCB FILE 4\r\nENDPCB\r\n` 走严格解析和换板确认，原路径为空。未修改的空模板没有历史；首次编辑才标记修改，最近另存路径不回写原来源。载入中或库窗口活动时不开放新建。

画布默认按原始浮点坐标逆变换取点，不进行隐含取整。以下取点行为针对**默认单段**。0.13 可显式启用[固定网格与同层端点](free-track-creation-design.md#point-contract)。此时单击终点仅固定预览，再次悬停不替换，确认按钮才提交；切换吸附模式清掉画布终点。未启用时维持原有直接点击行为。两种模式下面板均不吸附。

<a id="panel-repick"></a>

整数取点面板支持有符号十进制整数 X/Y，不接受小数、非有限值或越界值。“使用此点”先指定起点，再指定终点预览；状态列出实际待提交起终点、宽度和层，再由“确认提交预览”完成提交。修改任一坐标时立即丢弃旧终点并保留起点，悬停不替代待确认的输入；需重新点“使用此点”才能用面板确认。也可改用画布明确选择终点；仅在两项放置吸附均关闭时直接提交。每次成功只新增一段，回到 Idle，不自动重复或推断下一段参数。

修复前，已有预览时把 Y 从 1010 改为 1010.5 并点“使用此点”，按钮先灰显；随后向画布移动，即使是非法小数，主窗再同步时也会用旧终点重新启用确认。`v45/preview-before.txt` 的 F3 回归和 `offline-preview-before.log` 的应用驱动均复现。修复后[产品回归](../../../tests/ProductTrackCreationTests.cpp)覆盖 X、Y 修改、两种悬停、直接提交拒绝、显式重取、撤销和改用画布点击。核心直接调用 `previewEnd` 失败仍保留已有预览；面板开始修改时的显式清除是独立操作，未放宽写入规则。

v45 复验：Release 全量 CTest 26/26。另将 QtTest 交互驱动链接同批三库及 `main.cpp`，打开自建两线规范板，经 F3 选择层 1。非法输入及悬停后按钮保持禁用，重取 (1000,1020) 并确认后新增一段。两个离屏驱动均完成这一步；首批随后撤销校验失败，第二批记录到点击后无焦点，等待 60 ms 后仍未得到画布焦点，停在快捷键之前，不能据此归因为 Windows 故障。Windows 控制台自然前景独立实测点击后焦点在 `boardCanvas`，Ctrl+Z 触发 `edit.undo`，恢复未修改、两条走线，正常关闭，系统输入时间戳与输入板摘要不变。仅进程内交互，不替代外部输入或截图验收。证据 `.local-analysis/priority-one/v45/` 的 `points-ctest.xml`、`offline-preview-after.log`、`offline-undo.log` 和 `windows-preview.log`。

<a id="panel-end-source"></a>

### 已选面板终点与画布悬停

v65 将终点输入分为画布跟随、面板编辑中、面板已选定。前者允许悬停预览；编辑中没有待提交终点；已点“使用此点”的合法面板终点不会被悬停改写。显式点击另一个合法画布点仍直接提交。误点小数坐标时仍列出实际可提交的终点和错误；取消、退出或另选起点解除面板锁定。与上面的非法重取不同，旧版**合法**面板终点也可能发生变化。

[双层回归](../../../tests/ProductTrackCreationTests.cpp)修复前 8 例均失败：6 例从 `(1030,1010)` 悬停改为 `(1050,1015)`，2 例小数误点隐去实际终点但按钮仍可用。修复后还核对隐藏目标层取消、重入后正常悬停和撤销。独立联编 `src/main.cpp`，以 84 字节规范双线板离屏启动，用 F3、面板、鼠标移动和小数误点对照：顶层按确认得到原面板点，底层再显式点击得到新点；独立拼接预期文件逐字节一致，撤销／重做经过保存点，再重开无旧历史。首轮截图发现错误末行截断，缩短说明后 1480×935 窗口两层提示实际／需要高度均为 85 逻辑像素，非全分辨率或原生前景验收。证据 `.local-analysis/priority-one/v65/` 下 `route-before.txt`、`branch-1.png`、`compact-1.png`、`compact-6.png`。这不是[连续布线](free-track-creation-design.md#route-contract)。

## 取消与既有行为

活动放置会在画布 Esc、主菜单 Esc、编辑菜单“取消当前工具 / 清除选择”、面板取消或隐藏、Undo/Redo、换图请求（包括失败的载入）、关闭板图、打开模态窗口、隐藏目标层、切换测量、定位其他图元或元件、打开库及失效的身份/修订时取消。Undo/Redo 即使没有相应历史，也先取消；文本框里的 Ctrl+Z/Ctrl+Y 仍归文本框。

模态窗口与另存为等命令仅取消走线临时放置，不额外清除既有选择；保存对话框期间发生文档修订仍由原保存保护拒绝旧快照。没有活动走线或测量的画布保持原 Esc 传播，LIB 预览第一次清选择，第二次仍能关闭所属对话框。

没有放置会话时，主菜单 Esc 维持原行为：只关菜单，不清除已有选择或测量。文本框内字母 P/T、F3 和 Esc 不触发画布工具。画布 Esc 与明确取消命令退出当前工具，已完成的只读测量结果仍按原规则保留。

提交后复用 `publishWorkingDocument()`：清除旧选择、测量和捕捉，保留视图参考范围及缩放，同步外部 NET，并使用 NetlistBrowser 的文档身份和代次使铜分析及迟到回调失效。[引脚映射复用](../board/netlist-compatibility.md#edit-mapping)不包括旧铜分析。

新建 Created 走线的选择、移动、删除直接复用 `BoardEditSession::editable()`；该规则不依赖正数 source.line，而检查真实修订、有效会话身份和自由图元归属，因此不需要补造来源行。专项验证 Created 线可移动、删除，Undo/Redo 保留身份。

主窗析构在成员销毁前移除 qApp 事件过滤、解除 qApp、画布及走线面板到主窗的回调，避免子控件随后隐藏时访问已销毁的控制器或 QAction 容器。

## 历史：内部阶段的验证与边界

以下是最初的 Windows Qt 6.12 / MSVC Debug、`QT_QPA_PLATFORM=offscreen` 测试，仅验证内部交互，不替代上方独立窗口记录。

新增 `tests/TrackPlacementUiTests.cpp`，11 项通过（含初始化/清理），覆盖能力门、画布与整数面板、预览不 dirty/不分配身份、非法点、取消、后端拒绝保留预览、成功发布、Created 编辑、Undo/Redo、模态/同步异步换图/隐藏层、失效修订、文本焦点。既有 Editing、Shell、Selection、Navigation、EndpointSnap 五组同步回归。最终 CTest 6/6，13.41 秒，构建、专项和 CTest 实际退出码均为 0。

当时用隔离 CMake 工程测试，未修改根 CMake；目前 [CMakeLists.txt](../../../CMakeLists.txt) 已注册该专项。

本机证据：`.local-analysis/track-placement-ui/` 的 `session-audit.json`、`build-debug-final.log`、`track-placement-ui-debug.txt`、`ctest-debug-final.log`、`ctest-debug-final-exit.json`。首轮退出 8 的析构崩溃，以及第二轮菜单 Esc 回归失败亦保留在 `ctest-debug.log`、`ctest-debug-exit.json`、`ctest-debug-attempt2.log` 和对应退出回执中；最终通过不覆盖这些失败事实。

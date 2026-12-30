# 主窗后台载入生命周期修复

本次从 `0655a004a2772e3624f73eb9cb3341ded0f7ef74` 的独立分支 `fix/mainwindow-load-lifecycle` 开发，仅修改主窗及既有 EditingTests。普通新增走线能力门、显式新增编码和保存路径保持现有边界。

## 确认框退出和动作刷新

重复放置与跳转命令每次新建一个 [BoardCommandDialog](../../../src/ui/BoardCommandDialog.h)。`QDialog::done()` 隐藏窗口时可能同步触发焦点变化，`isVisible()` 此时仍可为真。因此第一次进入 `done()` 就标记结束，嵌套的关闭请求不再重复发布结果。该类不用于重复执行 `exec()` 的窗口。

[主窗口](../../../src/ui/MainWindow.cpp)的 `confirmDiscard()` 在防递归期间取消放置、等待用户选择、销毁确认框并复核文件身份。若不放弃，先解除防递归再调用 `updateEditingActions()`，按最新文档、读取状态、所有权、修订和网表重新计算保存资格。不能直接启用保存，也不能用恢复焦点代替状态刷新。恢复资格仅允许新命令；旧保存确认仍按原代次和目标复核。见[专项回归](../../topics/engineering.md#modal-reentry)。

<a id="reentrant-publication"></a>

## 后续修正：动作通知、旧确认与另存保存点

2026-12-13，`1ff2a62` 在 `tests/MainWindowReentryTests.cpp` 固定了两类此前没有覆盖的重入。以下使用真实产品类、独立临时小板、公开 API 和 QAction。动作信号的后继请求由测试中的直接连接触发，不表示普通用户已在发行 EXE 自然命中该时序。

| 时序 | 修正前实际失败 | 修正及断言 |
| --- | --- | --- |
| 开始读取或完成时，打开/另存动作的 `enabledChanged` 立即发起后继读取或同步检查 | 旧调用禁用已恢复的动作、重开后继 busy 下的打开入口，或清掉新提示（3 行） | `updateLoadState` 在动作和状态栏可能同步通知外部槽时再核代次。旧回调只回收自己的 watcher，不改后继的 busy、提示或信号。 |
| 同步探测 B 或关闭时解除旧 busy，打开动作恢复的槽成功探测 C | B 借用了 C 的新代次，或旧关闭将 C 清空（2 行） | 作废操作显式返回本次代次是否仍有效。失效的同步探测返回 false，旧关闭停止，C 保留。 |
| 放弃确认或另存框打开时成功发布另一份输出，编辑修订不变 | 仍接受旧确认换板，或仍创建旧文件框选中的 STALE.PCB（2 行） | 仅在成功发布时推进独立保存代次。旧确认拒绝，旧文件框警告退出，保留新保存点、输出摘要和历史。 |
| 写出成功更新文件信息，同步槽立即请求新载入 | 旧成功提示覆盖新加载提示（1 行） | 成功状态消息只在载入代次、保存代次、编辑修订均未变化时显示。另测发布期间关板，不解引用已清空来源，已写文件仍有效。 |

另测：先另存，再移动、撤销建立 dirty 且可重做的状态。在 B 的真实放弃框内同步检查 C、Undo/Redo 回到同一几何、启动后继读或移动保存点后，点击原放弃按钮。逐项核对原件、文档、修订、NET、成功信号、历史及保存点；后继读的排队区间用限时线程池闸门控制。Qt 另存框内同步或异步换成 B 后，旧路径不写，新板 clean 且无历史。文件框测试核对实际 `selectedFiles()` 和目录文件数，不仅检查期望名称是否存在。

首批加载红测失败 5 行，修正后通过。首轮保存红测中 `selectFile` 未保证已显示文件框的最终文件名，不能仅凭缺少警告认定写出了指定文件；改用文件名字段并核对实际路径后复现 STALE.PCB 已创建。补齐保存点反例后保存红测共 3 行失败。修正版 Release 定向 14 个业务行通过（含初始化和清理 16 项），offscreen 全量 CTest 26/26 组通过。早期断言失败时临时目录清理与后台读竞争，改为析构时有界排空；核对红测日志、目录类型和合成内容后已清除 5 份临时输入共 276 字节。失败日志仍保留。

协调证据 `.local-analysis/acceptance-wave/ex030-contract/`：`red.log`、`red-save*.log`、`green-save.log`、`full.xml`、`candidate.json`。旧 `280a169` 主窗两文件在修改前与旧清单及 Git 工作树转换字节相符，连同首批红测源码归档 `red-sources.zip`（19,226 字节，不计作释放空间）。旧 69 项核验中 67 项原位未变，2 项按归档核对。新候选更改主窗类布局，不允许旧宿主或测试链接新旧混用的库与头文件。

此目标使用 `Qt::AA_DontUseNativeDialogs`；不把 Qt 文件框、测试内的 QAction/公开 API 调用等同于 Windows 原生另存框、外部受控 H2 或正式 CLI 的竞争。系统会话结束需另验。下文为原修复的历史记录。

<a id="file-command-publication"></a>

### 旧打开框、确认框销毁及文档分发

在先前 8 个反例之外，`879d173` 补测了 14 个业务行。普通打开作为正对照；其余 13 行在修正前各有失败断言，不能把不同触发顺序等同于 13 个独立根因。全部只用合成小板，在测试内连接同步槽或使用限时读队列，不向正式程序添加入口。

| 触发顺序 | 修正前观察 | 当前处理与回归依据 |
| --- | --- | --- |
| A 的打开框显示期间同步或异步换成 C、关闭、另存或移动后撤销，再选择 B（5 行） | 旧选择仍读入 B，替换已经更新的工作状态 | 在命令通知前保留载入代次、保存代次、编辑修订及文档和来源身份。返回后有任一变化就不发起旧读取；同时检查实际选择路径、成功信号、原件字节、保存记录或重做分支。对照行确认状态没变时 B 正常载入。 |
| 关闭命令发通知、清板／载入／保存改文件信息、画布取消交互时同步打开 C（5 行） | C 被清空、标题来自上一块板，或画布和编辑会话指向不同文档 | 文件命令在同步通知后再核快照。统一刷新画布、浏览器和动作，文档被接管时停止旧分发；画布在递归设置文档时也检查自己的代次。标题在文本通知返回后只读当前来源。已经成功写出的文件仍有效。 |
| 同步探测成功或失败更新信息时，后继 B 已排队但未开始读（2 行） | 旧成功提示覆盖加载提示，或旧失败路径禁用关闭入口 | 单独检查加载代次，不把“文档未换”当作请求仍有效。排队期间打开和另存禁用、关闭可用，释放后仅 B 有成功信号。 |
| 用户已点放弃，确认框销毁通知中撤销再重做（1 行） | 几何恢复但修订变了，旧确认仍使 B 成功替换 | 在销毁前只记按钮选择，销毁后防递归标志仍生效时才核状态。旧请求不得成功换板或加载配套 NET；核原工作副本、修改和重做、跨保存点的历史及文件字节。 |

证据根 `.local-analysis/acceptance-wave/ex030-publication/`。第一次构建脚本返回失败但没有 QtTest 明细，不据此计数；同一可执行文件定向 XML `red-new.xml` 显示 12 行失败、普通打开通过，`stage1.xml` 修正后含原回归 29 项通过。`teardown-red.xml` 单独复现销毁时序错误。Release `build/ex030-publication/` 完整 CTest 26/26 组通过（`full.xml`），其中重入组 28 个业务行和初始化、清理共 30 项通过。新 18 项清单 `candidate.json`：QtTest `5834addb…`、产品 EXE `785f45c5…`，后者只构建未做正式 CLI 验收。画布布局已变，不能使用旧宿主或混用不同批次的库、源码与头文件。

<a id="startup-dock-generation"></a>

### 启动网表在面板显示期间丢失请求归属

`a7a9d33` 修复的重入时序发生在板图 A 成功发布**之后**、`NetlistBrowser::requestFile(A.NET)` **之前**。原有 PCB 完成回调虽已把 NET 路径与代次绑定，显示和置前网表面板仍可同步调用外部槽。若此时换成 B，随后才开始的 A.NET 读取反而会取得 B 的新代次；仅验证 NET 回调本身是否过期不能阻止它。现在在取消放置、显示面板及置前之后分别核对原载入代次，失效便不再提交 NET 读取。

| 面板首次可见且 A 已安装、NET 尚未启动时 | 修正前 | 修正后 |
| --- | --- | --- |
| 不触发重入 | A 与 A.NET 各一个成功信号 | 相同，核 NET 来源 |
| 同步打开 B 或重新打开相同路径的 A | 旧板完成信号为零，但仍有一次 NET 完成 | 当前板分别为 B 或新 A；旧板与 NET 完成信号均为零，无网表 |
| 关闭板图或同步检查不存在的路径 | 已清板或仍保留 A，旧 NET 仍发完成信号 | 分别无板或保留原 A；均无旧 NET，打开与另存状态符合当前文档 |

验证使用 `startupNetFollowsDockOwner` 的真实停靠窗 `visibilityChanged` 直接槽，等待所有原 watcher 销毁。协调证据仍在 `ex030-publication/`：`dock-test.log` 的最小探针对照退出 0、换 B 和关闭各 12；`staged-red.xml` 的四行均实际多收到 1 次 NET 完成。首次探针编译缺少 MSVC 的 `/Zc:__cplusplus`，另一次临时源码读取被截断导致试编失败，均保留为工具失败，不计产品结果。红测暂存测试文件已逐字节核对与正式回归一致。修正按仓库完整源文件构建，独立 Release `build/ex030-startup/` 定向 7/7（含初始化、清理），全量 26/26 组、重入 35/35 项通过，见 `startup-green.xml`、`startup-full.xml`、`startup.json`。[Windows 上的同组验证](../../verification/product/parallel-save-hardening-live.md#ex030-startup-windows)另行取证。此处不是正式进程启动读取尚未结束时的自然取消，也不替代 EX-033 迟到 NET 回调的验收。

<a id="net-owner-generation"></a>

### 旧 NET 文件框返回与后继板附带的 NET

`6627223` 修复了[网表浏览器](../../../src/ui/NetlistBrowser.cpp)中两个不同的交错。两者都不要求打开或改写原软件文件。

- **尚未开始读文件**：`chooseFile()` 的模态循环内允许后台板图完成。旧实现返回后才给选中的路径分配代次，因此旧选择可能被当作新板请求。现在进入文件框前记下 `m_generation`，返回后若已变化则不提交路径。按代次而非路径判断，所以同路径重开也会作废；显式移除、修改工作板、其他读取同样会改变代次。用户取消或过期返回不覆盖当前网表状态。
- **旧 NET 已经开始读取**：旧实现用一个布尔忙标记，换板只递增代次，导致新板成功后请求的 NET 在旧通知抵达前直接被忽略。现在 `m_loadingGeneration` 记录哪个任务有权更新忙状态。同代重复请求仍拒绝；旧代未回收不阻止新代的附带读取。每个返回的任务都安排删除自己的 watcher；不是当前忙状态拥有者的回调不得解锁按钮、重设筛选或发布结果。仍持有忙状态但来源已过期的任务只恢复控件，不安装旧数据。

[重入测试](../../../tests/MainWindowReentryTests.cpp) `netChooserKeepsOwner` 直接核实文件框 `fileSelected` 返回的路径，普通打开有一次新请求；换板、同路径重开、关板、换入另一份 NET、显式清空五组均不得新建旧选择的 watcher。`startupNetOutlivesPreviousRead` 等线程池返回后先交付 B 的 PCB 通知，分别先交付旧、新 NET。核实同代不重入、打开按钮归属、唯一成功来源、两个 watcher 各自的完成后延迟销毁以及未修改历史。控制的是 GUI 交付顺序，不是磁盘完成先后。

修复前普通组通过，五组旧选择均多一个 watcher，两个后继组均少一个 watcher。修复后八行全部通过（另含初始化、清理），Release CTest 26/26。证据 `.local-analysis/priority-one/v47/` 的 `red.txt`、`green.txt`、`full.xml`。另见 [Windows 文件框内换板实测](../../verification/async/async-product-file-dialog.md#net-owner-switch)和[启动旧回收对照](../../verification/product/editing-stability-windows.md#startup-reclamation)。

<a id="net-manual-reopen"></a>

### 移除、关板和换板后手动重选 NET

v48 区分工作线程是否回收与当前界面能否接受新请求。v47 已允许新板附带 NET，但 `chooseFile()` 和打开按钮仍等待旧 watcher。现在明确移除、关板和替换板图时同步解除旧 NET 对按钮的占用，旧任务仍可正常结束；其回调只回收自身，不能解锁后继读取或覆盖新来源。用户仍可在无 PCB 时单独查看 NET。普通编辑保留外部来源的路径不同：仍发失效通知，按[板图引脚和网络来源快照](../board/netlist-compatibility.md#edit-mapping)决定是否重算映射，不能据此推定读取已结束。

当前代读取期间，筛选框仍可筛选已有来源，但 `updateStatus()` 不再用旧来源统计或错误覆盖“正在后台读取网表”。读取失败后恢复错误和保留状态。定向 [netReadControls](../../../tests/MainWindowReentryTests.cpp) 修前四行失败，修后分别核失败保留筛选、明确移除后用按钮、换板及关板后用菜单重选，在首个任务仍排队时确认新文件框确实返回 NEW.NET，最终仅新来源安装一次。见 [Windows 实测及回放](../../verification/async/async-product-file-dialog.md#net-manual-reopen)。

<a id="loading-menu-status"></a>

### 菜单、定位与读取提示的归属

v50 修复前，在视图菜单用下方向键选中命令后按 Esc 或 R，Qt 的 `StatusTip` 会清空加载提示。读取失败发生在菜单内时，收起菜单也能清掉错误；发生在“关于”框内时，关框后可能显示“命令：app.about”。后者不改变文档、修订或读取代次，单靠文件快照检查无法区分。直接打开菜单后按 Esc、不曾选中菜单项的初始对照未复现丢失。

现在主窗加载时不接受临时状态提示，空提示只清除先前菜单提示对应的文字。若命令开始时或返回时正在加载，则不发通用命令提示；定位元件和未覆盖图元也不覆盖正在读取的消息。未在菜单关闭后用定时器补写旧状态。[主窗回归](../../../tests/MainWindowReentryTests.cpp)复核实际菜单、非空临时提示及“关于”框交付，检查状态文字、Qt 无障碍 Name、原文档和读取对象回收；[编辑回归](../../../tests/EditingTests.cpp)另核两个定位入口。见[联合验证](../../verification/product/editing-stability-windows.md#edit-remap)。

<a id="placement-load-owner"></a>

### 取消放置时的读取归属与动作刷新

读取请求还没创建 watcher，取消走线预览就可能同步禁用撤销，槽内可以成功打开另一块板。若返回后才领取读取代次，反而会让较早的请求覆盖新板。`requestBoardRead`（含附带 NET）和 `inspectFile` 都在取消前取得文件状态；返回时检查载入和保存代次、修订、工作文档与原件，过期则不再启动或作废读取。

动作启用状态另有发布次序。关板使移动命令禁用时，槽内可能换板并选择另一条可编辑走线。只看文件代次也不能覆盖同一板上的换选。`updateEditingActions` 在同步通知后检查是否已发生嵌套刷新，避免将旧选择的禁用值写给新选择的删除命令。此序号不代表后台请求完成或回收。[三个反例与实际主窗](../../verification/product/editing-stability-windows.md#canvas-cost)只验证受控重入，不替代独立客户端。

<a id="startup-close-order"></a>

### 启动关板的通知、清空和修订不是同一件事

`file.close` 先发 `commandInvoked`，随后复核文件状态，才会作废原载入并清空工作副本。旧版菜单收起时加载提示可能在命令通知前消失，dev 已[隔离临时提示](#loading-menu-status)；若同步槽在通知中交付了 A，文件身份已经改变，原命令不会改为关闭刚装入的 A。后台线程已返回但 GUI 尚未处理 A 时，仍有机会通过关板作废原请求。

在全新空窗、输入均有效且无其它编辑或重置的限定下，先清空再装入 B 的可见工作修订为 3，先装入 A、清空、再装入 B 为 4。但若 A 已装入而关板未生效，直接打开 B 也为 3。因此需要在 B 之前独立验证空板，不可由最终修订或没有 NET 反推关板成功。[五组离屏对照](../../verification/product/parallel-save-hardening-live.md#ex030-cli-close-order)不替代[EX-030](../../exploration-backlog.md#ex-030) 的正式 CLI 自然竞争验证。

[同窗无障碍对照](../../verification/product/parallel-save-hardening-live.md#ex030-cli-accessible)进一步区分三件事：文件面板与文件菜单能显示没有 PCB，但不能排除另行打开的外部 NET；验证无网表需要检查当前网表页的来源、状态和按钮。旧 PCB 请求仍排队时，界面可以和它回收后完全相同。受控先交付旧 A 的 GUI 结果没有解锁 B 的加载状态；先交付 B 后再排空 A 也未替换 B。不能从无变化的界面反推回调已结束。[Windows 样本](../../verification/product/parallel-save-hardening-live.md#ex030-cli-uia-fields)中，未选中的网表页仍能读到字段且 IsOffscreen 为 false，但矩形在主窗外；须结合所属页签组的选中状态和控件几何核验。[离屏路由实验](../../verification/product/parallel-save-hardening-live.md#ex030-cli-tab-focus)还观察到菜单弹窗与网表控件相交；键盘和鼠标展开文件菜单后按 Esc，焦点分别回画布和留在菜单栏。下一动作必须重核实际焦点与弹窗，不能把搜索框输入当菜单命令。[离屏分阶段采样](../../verification/product/parallel-save-hardening-live.md#ex030-cli-tab-sampler)还发现，网表读取结束及换板清除旧网表后，标签换行仍可能引发停靠区重新布局。后台排空不能证明控件位置稳定，采样前后需独立比对。

[Windows 同窗校准](../../verification/product/parallel-save-hardening-live.md#ex030-cli-tab-timed-live)已在合成 A 受控排队时确认关板清空、网表页选中及未遮挡时无网表。再次从画布按 F 后，文件菜单实际覆盖移除按钮和来源框各 82×26 像素。此时虽能读到字段，也不能由旧帧外推本帧可见状态；本批在打开 B 前中止，不代替正式 CLI 自然竞争。[避让布局对照](../../verification/product/parallel-save-hardening-live.md#ex030-cli-tab-layout)只在诊断宿主首显前增加网表内容上边距，后续[布局版 Windows 九帧](../../verification/product/parallel-save-hardening-live.md#ex030-cli-tab-layout-live)验证键盘路径打开 B 前后菜单与网表控件净距均为 35 像素。B 前已独立核到空板且无网表，载入后修订 3、两条走线。该结果依赖诊断布局、受控排队及内部打开 B，不是发行默认布局或自然竞争证据。

[自然加载离屏计时](../../verification/product/parallel-save-hardening-live.md#ex030-cli-natural-window)将“打开重新启用”和“板图载入成功”分开。开发版在 GUI 收到结果后先解除加载状态，再安装文档、检查新增策略、刷新面板及发起附带网表读取。旧请求已进入安装时，即使尚未发成功信号，也不能推断可通过关板作废。仅凭界面耗时、最终修订或 NET 为空都不能证明正式命令送达时序。

<a id="track-command-target"></a>

### 移动和删除不能在重入后改到另一条自由走线

[主窗菜单回归](../../../tests/MainWindowReentryTests.cpp)的 `moveMenuKeepsTarget` 用两条合成 FT，初选源行 4（底层、12 mil、附加字段 42），经画布 M→T 或 D→T 进入共享命令。旧实现在发出 `commandInvoked` 后按返回时的选择操作；移动框另有修订检查，但同一工作修订内可以换选。仅检查“有可编辑的走线”没有绑定用户原来选择的目标。

| 触发顺序 | 修复前实际几何 | `8c7b0ce` 结果 |
| --- | --- | --- |
| 移动命令通知内，或移动框提交前，改选源行 2 | 两种时序均移动了顶层线，变成 (120,115)→(420,515)；目标底层线反而未动 | 前者不再开框，后者拒绝已输入的位移。没有编辑、历史或修订变化。 |
| 删除命令通知内换选，或重开同一路径并再次选择源行 4 | 前者只剩源行 4，后者把**新工作副本**的源行 4 删除 | 两种时序都保留回调返回时的文档与修订。 |
| 原目标正常移动、正常删除、移动框中同路径重开、框中排队读取不存在的板图 | 四项对照原先即通过 | 正常操作可撤销；框内重开拒绝旧位移。排队读取本身不撤销编辑资格，移动后仍有加载提示，读取失败后保留已移动的目标线 (620,115)→(920,115)。 |

移动与删除在同步通知前记录修订与 `PrimitiveId`，返回时两项都必须相同；移动框在取消放置后和提交位移前另核编辑资格。`BoardEditSession::reset` 每次递增修订，同路径、同索引也能区分。这里不以载入代次变化替代工作修订：单纯开始异步请求不能禁止在旧板上继续编辑。测试仅在通知或模态中用公开接口模拟换选、换板，不声称普通键鼠能在模态期间操作背景画布。

本机 `.local-analysis/acceptance-wave/ex030-target/`：`red.xml` 首批 7 行、`red-geometry.xml` 加入排队对照及实测几何后 8 行，均有同样 4 个失败行（同一行多个断言不重复计数）。`green.xml` 定向 8 行加初始化、清理通过，`complete.xml` 全组 43/43；`full.xml` 独立 Release 构建 `build/ex030-target/` 全量 CTest 26/26。产品 EXE `9c0fd3c8…` 只构建，非正式 CLI 竞争。见[同批宿主的回归范围](../../verification/product/parallel-save-hardening-live.md#ex030-target-host)。

<a id="reentry-private-settings"></a>

### Qt 文件框测试的 Windows 设置隔离

现场启动前发现：[Qt 6.12.0 的 QFileDialog](https://github.com/qt/qtbase/blob/v6.12.0/src/widgets/dialogs/qfiledialog.cpp#L2834) 保存 `QtProject/FileDialog` 下的 `history` 和 `lastVisited`。[显式指定作用域和组织名的 QSettings 构造函数](https://github.com/qt/qtbase/blob/v6.12.0/src/corelib/io/qsettings.cpp#L2561) 使用 NativeFormat，不受 `setDefaultFormat` 控制。只设置临时目录、使用非原生文件框或 offscreen 不能保证隔离 Windows 用户设置。此前未隔离的离线测试不能排除已更新当前用户的 Qt 文件框历史；没有读取、删除或回滚用户的历史记录。

原版仅新重入测试程序在 Windows 创建 QApplication 前，使用 `RegLoadAppKeyW` 在独占临时目录创建进程私有 hive，以 `RegOverridePredefKey` 映射本进程 HKCU。先从私有句柄创建随机目录名对应的标记，再从映射读回；失败即退出，不启动窗口。另存场景通过原 hive 句柄核对 `Software/QtProject/OrganizationDefaults/FileDialog/lastVisited` 存在，应用析构后解除映射并释放句柄。此举不改变发行程序设置策略。

`879d173` 将同一逻辑提取为 `tests/FileDialogTestEnvironment.h`。重入、主窗 Created 另存、产品新增、写出四个使用文件框的测试程序均在创建 QApplication 前启用 Qt 文件框和 Windows 私有设置；最后销毁应用再释放设置。重入组检查打开和另存后私有键存在；同进程内存在该键并不逐次证明每个路径都已写入，更不能外推到 [Windows 原生通用文件框](pcb-save-as.md#windows-native-save-history)。

首次全量 26/26 的测试程序摘要为 `b60b5c3c…`。私有设置版使用单独目录 `build/ex030-isolated/`，目标 `pt-mainwindow-reentry-tests.exe` 摘要 `84a307c61397e9bd59b9226a2a416d6522a21768c699982febbc6bdf69996ae2`，离线定向 16 项通过。两份候选的主窗源码相同；清单分别为 `candidate.json` 和 `isolated.json`。全量中另两组历史用例留下的合成 `async.pcb` 和 `empty.pcb` 经日志、路径和内容核实，进程退出后清除 58 字节。

## 触发与结果

| 触发 | 旧行为 | 修复行为 |
| --- | --- | --- |
| 后台读取尚未完成时调用同步 `inspectFile`，同步成功或失败 | 只增加代次，旧 `m_loading` 继续禁止打开和保存，直到已作废任务完成 | 同步探测接管代次并立即解除旧载入状态，成功显示新板，失败保留原修改和历史 |
| 后台读取期间关闭板图或窗口，随后取消放弃确认 | 待载入结果已经作废，但打开、另存仍被旧读取锁住 | 关闭意图即放弃待载入结果；取消只保留当前工作副本，打开和保存立即恢复 |
| 关闭作废旧任务后立即同步打开板图，再开始新后台读取；旧任务先完成 | 旧 finished 在代次检查前设置 `m_loading=false` 并启用动作，能解锁仍在读取的新任务 | 旧任务只回收自身，不能修改新任务的 loading、动作或文档，也不发载入完成信号 |
| 成功读取等待放弃确认期间再次调用同步探测，即使第二次探测失败 | 外层确认返回后仍应用旧结果，覆盖应保留的工作副本 | 确认返回后核对代次；作废结果不换图、不发过期完成信号 |
| 放弃确认框内重入成功探测、关闭板图或关闭窗口 | 递归弹出第二个放弃确认框，外层随后仍可能换图 | 同一时刻只接受一个放弃确认；重入操作拒绝，并使外层代次失效 |
| 确认框的嵌套事件循环期间通过主窗 API 再编辑当前副本 | 原确认可以丢掉确认显示之后的新修改 | 核对修订及文档快照，旧确认失效，保留新编辑及历史 |

`closeEvent` 与“文件 → 关闭”在取消时仍使原载入代次失效，这是保留旧行为中“关闭意图放弃载入”的语义；本次让 loading 和动作立即与该语义一致。取消关闭不清空工作副本、撤销重做或保存元数据。

## 最小实现

- `invalidatePendingLoad()` 统一增加代次、解除 loading，并刷新打开与编辑动作；用于同步探测、关闭／清空和现有会话关闭确认路径。
- finished 回调先判断代次，再修改 loading 和动作；完成应用之后再次判断代次，避免确认框嵌套事件循环让旧请求继续发送 `boardLoadFinished`。
- `applyReadResult` 接收请求的代次，在进入和确认返回之后核对，失败仍保留原工作副本。
- `confirmDiscard` 使用私有重入标记，返回时核对代次、修订及文档指针；不引入公开可变 loader 或生产测试开关。

后台读取仍只读取输入，不直接修改编辑会话。旧后台任务不强制终止，结束后由原 watcher 回收；其回调以主窗作为 Qt 连接上下文。

## 实际异步回归方法

`EditingTests.cpp` 中 `ReadQueue` 在单独测试进程内把全局 Qt 线程池临时限制为一个线程，先运行 `QSemaphore` 闸门任务，再调用真实 `requestOpenFile`。测试退出时释放全部闸门、等待线程池并恢复线程数，即使断言失败也不会留下被阻塞任务。

跨代测试顺序为：第一道闸门 → 旧真实读取 → 第二道闸门 → 新真实读取。测试先释放第一道闸门，确认第二道闸门已进入，并等待旧 watcher 实际销毁，此时新读取确定尚未执行；随后验证打开、另存、放置仍被新任务禁止。最后释放第二道闸门，验证只有新任务发成功信号并打开正确路径。测试没有按文件大小或固定延时猜测读取完成顺序。

模态测试通过 `QTimer` 在真实 `QMessageBox::exec()` 嵌套事件循环中发起主窗操作，并实际点击外层“放弃更改”。旧实现如递归弹框，会主动取消内层以便稳定报告失败，而非挂住自动化。

已评估并保留读取期间的既有移动／删除／Undo／Redo 策略：这些操作仍可编辑当前副本，另存和新增放置等待有效读取结束。闸门测试实际进行移动、删除、Undo、Redo，再让失败读取结束，验证文档指针、修订、dirty、redo 分支及后续保存动作不变；既有测试同时覆盖读取后拒绝放弃时保留历史。

<a id="loading-status-accessibility"></a>

## 发布候选补充：保留真实加载提示及状态栏可访问性

v0.12.0-alpha的G46两次真实窗口取证未捕获加载状态，原尝试保持受阻。父审发现观察器仅枚举UIA Text节点，而本次已核Qt6.12源码中QStatusBar由QAccessibleDisplay提供StatusBar角色，Name为currentMessage；Windows映射UIA_StatusBarControlTypeId，状态消息更新会发NameChanged。官方源码片段保存在协调证据qt-status-accessibility-source.txt及qt-status-uia-source.txt，并未操作现场。

另发现产品executeCommand在requestOpenFile发出加载提示后无条件覆盖为“命令：file.open”，即使后台仍读取也看不到加载消息。838992c修复为m_loading期间保留原消息，读取完成／作废后恢复正常命令提示；不改读取算法、不插延迟／调试门闩，也不将其作为采集开关。

新增回归复用既有独立测试ReadQueue，验证普通视图命令不会覆盖加载消息，状态栏可访问性角色／Name与可见消息相同，完成后正常恢复提示。Release编辑组35项通过（含初始化／清理）。测试内部线程池闸门不进入产品构建；G46仍需同一现场操作者在新候选上按正确StatusBar取样、实际取消及后验图证，不能用此自动回归代替真实时序。

## 构建与证据

环境：Pi 实际原记录为 `deng/gpt-6.1-sol`、`high`，会话 `01a19f99-6515-720c-9e03-ee00ab05152e`，已确认成功工具回执；Qt 6.12.0、MSVC x64，使用 `scripts/Enter-QtEnv.ps1`。本树隔离构建目录为 `build/debug`，全部自动化设置 `QT_QPA_PLATFORM=offscreen`。

本机证据根目录为 `.local-analysis/mainwindow-load-lifecycle/`，不提交构建或证据目录。

| 验证 | 结果 | 原日志及退出记录 |
| --- | --- | --- |
| 旧源码运行新增功能回归 | 3 通过、9 失败，进程 exit 9，耗时 1.296 秒 | `old-regression-3.txt`、`old-exit-3.json`；配置及构建 exit 0 |
| 修复后同一专项 | 12 通过、0 失败，exit 0 | `fixed-regression.txt`、`fixed-exit.json` |
| Debug 四组相关 CTest | editing、mainwindow-created-save、track-placement-ui、writing，4/4 通过，10.55 秒，exit 0 | `related-ctest.log`、`related-exit.json` |
| 只移除 finished 前置代次检查的敏感性实验 | 跨代测试在旧回调错误启用打开动作处失败，exit 1 | `mutation-regression.txt`、`mutation-exit.json` |
| 恢复前置代次检查并重新链接四个相关程序 | 同一跨代测试通过，exit 0 | `restored-build.log`、`restored-regression.txt`、`restored-exit.json` |
| 最后增加确认期间再次编辑的行，重建并跑完整 EditingTests | 34 通过、0 失败，6.851 秒，build/test exit 0 | `final-build.log`、`final-editing.txt`、`final-exit.json` |

四组 CTest 当时各组 QtTest 项数（包含初始化／清理）：Editing 33，MainWindowCreatedSave 31，TrackPlacementUi 13，Writing 40；最后仅增加 Editing 的确认期间编辑行，完整 Editing 变为 34。其余三组没有再作无关重复运行。

首轮测试编译因 `findChild<QFutureWatcher<T>*>` 缺少模板类本身的 `Q_OBJECT` 而失败，保留 `build-old.log`／`old-exit.json`；随后改用带元对象的 `QFutureWatcherBase`。中间版本用 finished 信号作观察点在模态嵌套中出现等待观察不稳，保留 `old-regression.txt`／`old-exit-2.json`；最终以 watcher 的 `destroyed` 信号证明回调已完整返回，旧实现产生稳定功能断言失败。此后功能回归未把编译错误或观察错误当作旧源码缺陷证据。

本任务只执行 offscreen 自动化，未抢占原软件现场桌面，不能据此宣称真实 GUI 已通过。最终候选的真实窗口交互以及全量 Debug／Release 由协调者统一验收；原 AUTOTRAX 格式兼容和产品新增开放不属于本次结论。

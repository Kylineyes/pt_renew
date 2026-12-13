# 主窗后台载入生命周期修复

本次从 `0655a004a2772e3624f73eb9cb3341ded0f7ef74` 的独立分支 `fix/mainwindow-load-lifecycle` 开发，仅修改主窗及既有 EditingTests。普通新增走线能力门、显式新增编码和保存路径保持现有边界。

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

<a id="reentry-private-settings"></a>

### Qt 文件框测试的 Windows 设置隔离

现场启动前发现：[Qt 6.12.0 的 QFileDialog](https://github.com/qt/qtbase/blob/v6.12.0/src/widgets/dialogs/qfiledialog.cpp#L2834) 保存 `QtProject/FileDialog` 下的 `history` 和 `lastVisited`。[显式指定作用域和组织名的 QSettings 构造函数](https://github.com/qt/qtbase/blob/v6.12.0/src/corelib/io/qsettings.cpp#L2561) 使用 NativeFormat，不受 `setDefaultFormat` 控制。只设置临时目录、使用非原生文件框或 offscreen 不能保证隔离 Windows 用户设置。此前未隔离的离线测试不能排除已更新当前用户的 Qt 文件框历史；没有读取、删除或回滚用户的历史记录。

仅新重入测试程序在 Windows 创建 QApplication 前，使用 `RegLoadAppKeyW` 在独占临时目录创建进程私有 hive，以 `RegOverridePredefKey` 映射本进程 HKCU。先从私有句柄创建随机目录名对应的标记，再从映射读回；失败即退出，不启动窗口。另存场景通过原 hive 句柄核对 `Software/QtProject/OrganizationDefaults/FileDialog/lastVisited` 存在，应用析构后解除映射并释放句柄。此举不改变发行程序设置策略，也不表示其它独立测试程序已获得隔离。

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

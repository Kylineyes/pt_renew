# 走线放置真实窗口验收记录

后续 [Windows 参数、输入和库隔离验收](editing-stability-windows.md#focus)及[库文件框验证](editing-stability-windows.md#library-dialog)针对新产品库，使用 QtTest 和控件图，不追认本报告里失败的外部输入。

<a id="visible-reason-live-result"></a>

## 固定可见理由修复：新父候选真实 Windows 验收通过

Task `task_b257ebba75dd`／Dispatch `ctx_5cbb2fdaa979`已完成，协调独立父核通过。唯一受验版本为`build/acceptance-reason/pt-renew.exe`，696832字节、SHA `c0d584921e52ed758b8fcb4b72132d67d3a36d82ab5de9b5dcc30e62d21901ae`。三文件修复在信息面板顶部增加独立纯文本折行标签，直接显示新增可用状态及同一拒绝理由；原只读正文保留、标签不抢焦点，仅变化时更新，不改变能力门、解析、快捷键或writer。

- 无板、LF、extra42、NETDEF四种状态的完整中文拒绝原因在默认1456×889窗口固定可见，无需悬停或调整面板；菜单仍灰显。LF正文滚动后标签原位保留。UIA观察到“新增自由走线状态”的名称，完整正文由实际读图确认，不冒称UIA单列返回了正文值。
- 切MIXED显示可用；打开BAD失败后，三线/修订5/未修改及可用状态保持，原读取错误仍出现在状态栏。关板后恢复无板理由。
- 先删除一线再撤销，建立真实redo可用历史（三线、修订9、clean）；LIB前景Ctrl+Y后，库图不变，主板只读观察仍三线/修订9/clean，并显示库预览拒绝理由。观察主板未激活主板，输入及观察前景仍是LIB。
- 关闭LIB返回主板，图像与进库前逐字节相同；主板实际重做到两线/修订10/dirty，再撤销到三线/修订11/clean，随后菜单打开正式参数框，取消不修改。补足上一轮返回再激活及redo可用隔离缺口。

父已独立构建全量CTest25/25、QtTest28通过，17个依赖MainWindow.h的对象实际重编；旧版21项红测、父首次依赖统计误纳autogen的失败回执保持。现场父核79图摘要、25指定模型实际图片载荷，实际看九张关键图；两父EXE、三源码、七普通输入、原件与旧证据前后及当前摘要一致。目标1960／FILETIME134414021608536893与直接持有者15736原wait0；最外层owner8228无原父wait，不补造。初始502恢复沿原Pi和预算，目标19:02:50 UTC退出，未改产品/构建。删除、归档、净释放均0。

证据在review-tools树`.local-analysis/isolated-acceptance/ex029-reason-live/`，父回执`.local-analysis/acceptance-wave/ex029-reason-live-parent-check.json`。其余F3上下文、LIB其它未测命令和[加载中重入](../../exploration-backlog.md#ex-030)未外推；旧6f2c的保存/原软件重开和人工F3保持其原版本身份。[EX-029](../../exploration-backlog.md#ex-029)保留剩余范围，不宣称完整发布通过。下方为旧阶段及失败记录。

<a id="context-followup-result"></a>

## 上下文补验：禁用成立，但键盘路径原因不可见

Task `task_8708f0e11264`／Dispatch `ctx_4cc50cb5d5f3`使用未改动的6f2c候选，协调只读父核通过。无板、LF、extra42、NETDEF四种状态的新增项均禁用；正常打开放置菜单并按Down，没有显示具体中文拒绝原因。工具不支持纯悬停，因此结论只限该键盘路径，不能声称人工悬停也必然失败。源码将理由放在disabled QAction的tooltip/statusTip中，UIA灰显及源码赋值不等于用户能读到原因。

LIB补验先在MIXED删除一线并选中保留线，主板有真实可撤销历史（两线、修订6、dirty）。库窗口内选中合成OWN.LIB黄线，依次p、t、Delete、Ctrl+Z、Ctrl+Y均未改变库或后台板图；库前后截图相同，关闭库返回板图后与进入前的选中状态图逐字节相同。仅覆盖这五键及undo可用状态，没有构造redo可用历史。返回主板后新增再激活因到业务截止未执行；其它F3上下文、LIB全命令、加载中重入不外推。

父核14项候选/相关文件、5分析源码、5普通输入、99原件、两旧挂载及三份旧证据目录保持；61图摘要、15指定模型实读载荷通过，协调实看六关键图。目标7820／FILETIME134413947072952728及直接持有者18248原wait0，最外层owner6260原父wait仍缺。目标在硬截止前退出，但读图索引、保护审计和报告交付超时，原事实保留；没有截止后桌面业务动作。删除/归档/净释放0。

当前决定：保持能力门及策略，在信息面板增加不依赖菜单悬停的固定可见状态，复用`trackPlacementEntryRejection(false)`的同一字符串随动作状态更新，不反复重建完整板图信息或重新解析。先取得缺失控件的失败回归，再实现、离线验证和新候选GUI验收；三文件修复随后已集成父工作分支：信息栏顶部独立纯文本标签、复用现有理由且仅变化时更新，子旧版21项失败/新版28项通过，父全量25/25及17对象依赖重编核验通过。新父候选为`build/acceptance-reason/pt-renew.exe`，696832字节、SHA`c0d584921e52ed758b8fcb4b72132d67d3a36d82ab5de9b5dcc30e62d21901ae`。首次父依赖计数误纳autogen条目导致脚本wait1，保留原回执并以只读.obj统计核实；编译/CTest本身退出0。尚待新候选真实GUI，本节不是修复现场通过证明。剩余[EX-029](../../exploration-backlog.md#ex-029)继续开放。

证据子树`.local-analysis/isolated-acceptance/ex029-context-followup/`，父回执`.local-analysis/acceptance-wave/ex029-context-followup-parent-check.json`；不改写下方历史验收。

<a id="manual-f3-result"></a>

## 人工补验：画布 F3 与参数字段焦点隔离

用户在同一会话明确要求启动人工测试环境。协调核定固定6f2c候选后，复用`hold.py`启动普通隔离副本`ex029-manual-f3/MIXED.PCB`（116字节，SHA `a8752c9ae844904d05dd2fdcd909365b59d76daba2686a2bf287e8314f315840`），确认窗口响应后交出桌面，不发送键鼠操作。用户随后复述测试步骤并回复“如预期逻辑”，确认：

1. 点击画布空白处后按F3，出现“放置自由走线：明确参数”，宽度12、铜层空白。
2. 点击铜层输入框再次按F3，不重复打开参数框。

这两项记为**用户人工实测通过**，不是Orca自动发送F3成功，也不是代理截图父核；本轮未收集按键前后截图或Qt事件轨迹。无板/不适用板图、其它文本框、LIB焦点下F3仍不外推。工具原`Unsupported key: F3`失败保持，不因人工正例删除。

创建记录：PID17956、FILETIME134413930336785902、主窗HWND198410，目标直接持有者PID7380；候选SHA仍为`6f2c3351371712aed6232d893ed3a141c29fb77c80b509ed8cebab31454a4313`。本机证据在review-tools树`.local-analysis/isolated-acceptance/ex029-manual-f3/`，人工反馈另存`user-confirmation.json`。记录反馈时`exit.json`尚不存在，窗口控制权仍属用户；不关闭、不重启、不声称已正常退出或完成最终输入保护结算。后续用户授权关闭，协调取消参数框后正常关闭：同PID/FILETIME的目标原wait0、副本SHA保持，枚举无目标和持有者；持有者自身原父wait仍缺。此收尾不补造按键截图。剩余[EX-029](../../exploration-backlog.md#ex-029)不因两项人工结果整体关闭。

<a id="input-followup-result"></a>

## 后续补验：小写 p→t、参数字段 IME、可见预览与成功换板

2026-12-10，Task `task_b776c84e6fa3`／Dispatch `ctx_67cc540caa08`在同一Pi会话、`cyxbmw/gpt-6.2-sol/high`及未改动的父6f2c候选完成定向补验，协调只读父核通过。502中断保留；恢复沿原派发，无重复启动或模型替换。本轮不重复保存、产品重开或AUTOTRAX流程，不改产品和构建。

| 场景 | 新增实证及边界 |
| --- | --- |
| 旧式键盘入口 | 点击MIXED画布后，Orca `press-key --key p`打开菜单，随后`--key t`打开正式参数框，两键间无鼠标菜单操作。菜单弹窗专拍与参数框原图均实读；主窗截图不包含弹窗，不能仅凭主窗像素判断菜单未开。 |
| 真实系统IME | 参数铜层字段单键n、i显示下划线预编辑ni，Space后成为“你”，UIA此时首次报告字段Value；参数框仍在，无全局菜单误触。仅覆盖当前输入法和这一字段，不外推全部文本控件、F3或候选窗。随后取消，三线且未修改。 |
| 可见预览与取消 | MIXED原三线适合窗口，正式鼠标入口选择12mil顶层，在(1050,1040)→(1175,1070)显示完整半透明红斜线及起点标记；修订2、三图元、未修改。取消后轮廓与标记消失，三线/修订2保持，面板显示无待提交预览。 |
| 活动预览成功换板 | 重建反向预览后，文件菜单→原生打开框→隔离N.PCB；新板一线、修订3、未修改、选择模式，旧预览消失且确认灰显。面板保留坐标值不等于活动预览残留；没有观察加载中的重入。 |

旧大写P的动作实际也是`press-key`，不是文字注入。工具大小写/修饰与画布`Qt::NoModifier`条件是可能解释，但没有采样旧Qt事件，**旧失败根因仍未证**；不得将小写正例改写为旧大写通过。F3工具映射仍不支持，未重发已知拒绝或绕道注入。不适用输入完整中文理由、LIB全入口及加载中重入未在本轮执行，继续见[EX-029](../../exploration-backlog.md#ex-029)／[EX-030](../../exploration-backlog.md#ex-030)。

父核：14项候选/相关文件、原安装99项、旧挂载10+8项、前轮2207文件及两份单链接普通副本前后/当前摘要一致；59张截图摘要、20张指定模型实际读图载荷通过，协调实际读取八张关键图。目标PID17500／FILETIME134413903568948531、直接持有者13392均有原wait0；最外层owner14372原父wait仍缺，不补造。未输出新板、未启动DOSBox；删除/归档/净释放均0字节。三个源码文件因Git工作树CRLF与旧LF原始摘要不同，子记录了仅内存归一后与旧内容一致；父按本轮实际字节核保护，EXE原始SHA始终为`6f2c3351371712aed6232d893ed3a141c29fb77c80b509ed8cebab31454a4313`。

证据在review-tools树`.local-analysis/isolated-acceptance/ex029-input-followup/`；父独立回执`.local-analysis/acceptance-wave/ex029-input-followup-parent-check.json`。未运行会改写子索引的`audit.py`，父脚本只读旧证据并另存核验结果。下方上一轮的“未验”是当时边界，由本节有限补齐，不改写旧失败。

<a id="restricted-product-live-result"></a>

## 正式受限新增：菜单主路径与产品／原软件双重重开通过

2026-12-10，固定父候选`6f2c3351371712aed6232d893ed3a141c29fb77c80b509ed8cebab31454a4313`（696320字节）以真实Qt Windows平台完成以下限定验收。它不是内部诊断harness、旧d744、失败f979或历史发布C；[受限策略](../../reference/editing/track-placement-ui.md#restricted-product-candidate)仅开放规范CRLF、纯FT、七字段extra1、12mil顶/底层。完整Release/offscreen25/25和真实增量8/8已另证，不与本轮窗口证据混算。

| 场景 | 实际结果 |
| --- | --- |
| 正式鼠标菜单与参数 | “放置自由走线（12 mil，受限）”可用；宽12只读，层初始空，空/2及隐藏底层被中文拒绝；取消参数不新增。 |
| 顶层与保存点 | 整数面板取(1000,1000)→(1000,1025)，预览状态仍0图元clean，提交1线dirty；菜单撤销/重做及保存后撤销dirty/重做clean通过。该空板视野未直接显示预览轮廓，不能以计数证明预览像素；独立重开后线和完整属性可见。 |
| 原生另存 | Windows `#32770` 文件框经复核的Escape取消保留修订/一线dirty；原输入路径、已有保护副本均拒绝且SHA不变。普通菜单发布全新UISING.PCB、UIBOTH.PCB，不重绑原来源。 |
| 底层与历史 | 原顶层红线保持；新增底层(1200,1000)→(1250,1000)，宽12；隐藏目标层取消预览，新增后删除/撤销/重做计数2→1→2→1→2，最终两线。新线移动未在本轮矩阵中单独证到，不外推。 |
| 产品独立重开 | 两个新PID分别打开UISING/UIBOTH，1/2线、clean；可读顶/底层、宽12、精确端点、extra1。GUI不证明内部Created/Loaded身份。 |
| AUTOTRAX独立重开 | 四个产品目标全部退出后，两个串行DOSBox-X2026.12.01／AUTOTRAX1.57实例打开本次正式新输出：Status为UISING.PCB/Tracks1、UIBOTH.PCB/Tracks2，其余七计数0；原红竖和新蓝横相符，Top/Bottom Layer、Width12属性通过。精确端点由文件交叉确认，不冒称原软件属性框显示端点。 |
| 负例与上下文 | 无板、LF、extra42、NETDEF新增菜单灰显；LF旧线删除后仍能另存18字节LFEDIT.PCB。失败载入BAD后保留旧MIXED三线并取消取点；关板再开不残留工具。LIB只读界面已见，但全命令隔离未验。 |
| 文本焦点 | 参数层及整数坐标内实际P/T显示为文本而不打开菜单；原生文件名也有PT输入证据。真实系统IME及F3文本行为未验。 |

### 正式输出与父核

- `UISING.PCB` 52字节，SHA `2ee6741f131ac22042c32b9806d3c74d464c0091cd115591ba9c624f76b1bb85`，与[原生N.PCB](../legacy/native-ft-created-roundtrip.md#native-single-track-result)全文件相同。
- `UIBOTH.PCB` 84字节，SHA `02a94fcdbb37802734fa54e1b639590fa808219482770048e90a42a2d5f8cabc`。原N的44字节前缀和8字节ENDPCB后缀不变，只在结束标记前新增32字节 `FT\r\n1200 1000 1250 1000 12 6 1\r\n`。

两次严格检查原wait0，协调独立构造字节期望并核相等；核受验候选/14项来源摘要、399张原图摘要、77张指定模型实际图片回执及六槽目标身份/串行时序，实际查看防覆盖、真正取消后dirty、保存后clean、产品重开属性、两个DOS Status及下层属性共九张关键图。六目标与六直接持有者均原wait0；最外层owner自身原父wait仍缺。原安装99项、七本轮输入、两个上下文输入及旧/新挂载摘要保持；清理12空scratch目录，删除/归档/净释放均0字节。

### 必须保留的失败及未验边界

- 早期另存取消/焦点误操作实际产生独立`PT.pcb`（52字节，与N同SHA）；保留原动作与文件，不算正式输出、不挂给DOS、不称当时取消成功。后续重新建立修改态并通过Escape取得明确取消证据；两个事实分别成立。
- F3被Orca以`invalid_argument / Unsupported key: F3`拒绝，未送达产品；不作产品失败或通过判定，不绕过工具门。
- P输入RPC返回成功，但未出现旧式菜单，亦未观察到IME预编辑；按键是否进入Qt快捷键处理未知。不能用随后鼠标菜单代替P→T验收。
- 实际系统IME预编辑/提交、加载中重入、活动预览直接成功换板、各不适用输入的完整中文禁用原因、LIB全入口隔离及预览轮廓仍未全面证到。HKL值不等于IME验收，offscreen不替代这些现场。
- 不扩张到任意线宽/格式、NETDEF新增、覆盖保存、全48发布矩阵或完整DRC/布线/生产。剩余条件继续保留在[EX-029](../../exploration-backlog.md#ex-029)及已有[EX-030](../../exploration-backlog.md#ex-030)，不另造重复事项。

Task `task_2ce0bd68efa6`／Dispatch `ctx_274c5342c580`已结算；Pi `01a25dd9-a6bb-730f-bd0f-97912d8b8790`实际`cyxbmw/gpt-6.2-sol/high`。子证据为review-tools树`.local-analysis/isolated-acceptance/ex029-live/`，最终读图索引`image-read-index-final.json`（旧68张快照保留），父回执`.local-analysis/acceptance-wave/ex029-live-parent-check.json`。原程序、原图和本机文件不提交。下方为历史内部诊断阶段，不能用当前结果改写当时失败。

## 历史：内部诊断与禁用产品阶段

2026-11-02 对父集成源码 `bd885c148b48e40edbfee6d30582a59d86732ff6` 完成了有限范围的真实 Windows 窗口验收。整数面板预览、取消不修改、诊断提交及菜单撤销/重做、普通产品新增菜单禁用、已有走线删除/撤销均取得原图证据；第三槽诊断及普通产品均取得创建者真实正常退出回执。完整 Task **未完成，结算为 failed**：现场 F3、完整文本焦点路径、隐藏目标层和菜单 Esc 取消尚未验证，不能报告全部 GUI 验收通过。

产品 `place.track`／F3 能力门继续为 `false`。诊断程序通过显式 `beginTrackPlacement(17, 6)` 进入内部放置，窗口标题和工具栏均标注“仅诊断入口；产品新增未开放”；其成功提交不证明普通产品新增命令、默认 FT 编码或新增保存已经开放。本轮没有进行新增文件写出，也没有验证原软件兼容性。

## 源码、构建和会话

- Task：`task_4d9205c7b9c2`；Dispatch：`ctx_fb7a2a49bf0f`。
- 验收工作树：`feat/track-placement-ui`；父源码路径：`C:/Users/rikideng/orca/workspaces/pt_renew/main-2`。
- 冻结时父分支为 `feat/track-native-integration`，唯一 dirty 文件为 `docs/free-track-creation-design.md`。完整差异保存在本地 `source-diff.patch`；没有产品源码脏改。
- 独立冻结副本位于 `.local-analysis/track-placement-live/source-snapshot/`，共记录 335 个文件。验收后复核 125 个源码、测试及 CMake 文件，SHA-256 全部匹配冻结清单。
- 本地 `harness/` 复用冻结副本的 `pt_ui`；Debug 构建输出在 `build-frozen/`，构建退出为 0。真实窗口运行未设置 `QT_QPA_PLATFORM=offscreen`；第二、三槽使用 `QT_SCALE_FACTOR=0.666667`。
- 沿用 Pi `deng/gpt-6.1-sol`、`high` 和会话 `01a19a2e-36c1-7793-8cc2-3f7677a76600`，未换模型、会话或派生代理。`session-final-audit.json` 记录实际模型事件及助手消息模型。

| 现场构建产物（相对于本地证据根） | SHA-256 |
| --- | --- |
| `build-frozen/pt-track-placement-diagnostic.exe` | `4ceca7a6dd0f8fc5224736ffd82d93f1a1cc89fb2bce66d624d5fbb0aeede888` |
| `build-frozen/product/pt-renew.exe` | `b47c321846a8cb714a4381188722bcadb7f174a502a098118e190dfd8a6eab71` |

父提供的 Debug 第二轮和 Release 第一轮配置、构建、CTest 创建者 wait 均为 0，父报告两轮均为 22/22。本地保存原检查回执；这是自动化验证证据，不能替代下面的真实窗口证据。Release 回执中的 CTest 实际时长为约 31.95 秒。

## 输入保护与进程退出

本轮仅使用新建合成 `runtime/DIAG.PCB` 和 `runtime/PRODUCT.PCB`，各 66 字节，含两条已有 FT：`0 0 1000 0 12 1`、`0 800 1000 800 12 6`。两文件验收前后 SHA-256 均为 `26424e685617887aa7573434c338d8b8ebc7c4cdb0131b1ad03b27583148a4a5`，见 `inputs-before.json` 和 `inputs-after.json`。没有覆盖原软件、库或用户板图，没有发布任何 PCB 输出文件。

每次运行由 `launch_owner.py` 持有实际 `subprocess.Popen` 与 HANDLE，记录 PID、创建 FILETIME、可执行摘要及真实 `wait()`；不是从进程消失推断退出码。每个 owner 启动时读取固定截止，未通过修改 GO 延长旧进程。

| 运行 | owner PID / 目标 PID | 创建 FILETIME | 真实 wait | 截止强制退出 | 结束时间（北京时间） |
| --- | --- | --- | --- | --- | --- |
| 诊断第一槽 | 57844 / 40700 | 134380665925682337 | 1 | 是 | 12:31:00 |
| 诊断第二槽 | 16528 / 24468 | 134380677500840020 | 1 | 是 | 13:03:00 |
| 诊断第三槽 | 47520 / 56396 | 134380697509869796 | 0 | 否 | 13:17:42 |
| 普通产品第三槽 | 49132 / 63396 | 134380704101690134 | 0 | 否 | 13:30:34 |

第一、二槽均未及时正常关闭，必须保留为 forced wait1。第三槽诊断点窗口关闭后读图看到 `discardChangesDialog`，再点“放弃更改”；普通产品撤销到 clean 后点关闭。后两次关闭操作的 RPC 因目标已退出返回 `app_not_found`，分别与创建者同刻记录的 wait0 对照，不把 RPC 退出 1 本身当作正常退出证据。诊断第三槽的正常退出依据为 `runtime/diagnostic3-exit.json`，产品为 `runtime/product3-exit.json`。

第三槽授权为 13:05–13:50、13:43 起收尾；本 worker 在 13:30 关闭产品，随后结构化交回桌面，不再键鼠。父于 13:35 将桌面移交原软件 worker。

## 实际通过的业务边界

以下证据名相对于 `.local-analysis/track-placement-live/rpc/`；原 PNG、原始 RPC JSON 和 receipt JSON 均保留。第三槽每个列出的业务结果图均在下一业务动作前实际 read，获得成功 image 回执。同一点的 X/Y 按父授权成组填写，再抓图/read，确认后才取点。

| 项目 | 现场结果 | 关键原图 |
| --- | --- | --- |
| 初始诊断状态 | 2 图元、未修改，宽 17 mil、目标层 6、等待起点，标题明确内部诊断 | `t301-initial-0.png` |
| 整数起点 | 输入 `(200,250)` 后取点，显示起点标记，工作副本未修改 | `t304-start-fields-0.png`、`t305-start-0.png` |
| 整数终点与预览 | 输入 `(800,550)` 后生成可辨的蓝色半透明线，显示宽/层/起终点；仍为 2 图元未修改 | `t309-end-fields-0.png`、`t310-preview-0.png` |
| 取消不修改 | 第一槽点取消后临时线和起点消失，放置结束，仍为 2 图元未修改 | `d07-preview-0.png`、`d09-cancel-coordinate-0.png` |
| 显式诊断提交 | 点击确认后斜线为正式图元，共 3 图元且 dirty；面板显示放置结束、没有待提交预览 | `t311-commit-0.png`（第二槽亦有 `s212-commit-0.png`） |
| 新增撤销 | 编辑菜单点击撤销，斜线消失，恢复 2 图元、clean，无临时预览 | `t317-undo-click-0.png` |
| 新增重做 | 编辑菜单点击重做，斜线恢复，3 图元、dirty，无临时预览 | `t319-redo-click-0.png` |
| 诊断关闭确认 | 关闭 dirty 工作副本时弹出放弃更改确认，随后创建者 wait0 | `t320-close-0.png` |
| 普通产品能力门 | “放置走线(T)（未实现）”灰显，显示 F3 标签；无内部诊断工具栏和放置面板 | `p301-initial-0.png`、`p304-place-menu-0.png` |
| 既有图元选择 | 选中顶层 12 mil、`(0,0)` 到 `(1000,0)` 的自由走线，属性只读显示对应数据 | `p305-select-existing-0.png` |
| 既有删除 | 删除菜单的“删除所选自由走线”可用；执行后红色走线消失，1 图元、dirty | `p306-delete-menu-0.png`、`p308-delete-existing-0.png` |
| 既有撤销 | 编辑菜单撤销后红线恢复，2 图元、clean；随后正常关闭产品，创建者 wait0 | `p310-undo-existing-0.png` |

原任务写“虚线预览”，实际实现为目标层颜色的半透明实线及端点标记，父已明确接受该样式，本轮没有修改源码来改变样式。预览坐标和宽/层由窗口文案与实际画面共同确认，不单独依赖诊断遥测。

## 失败、未覆盖和证据限制

<a id="explore-ex-029"></a>

- **现场 F3 未验证**：`p302-f3` 的 `press-key F3` 被 Orca 以 `invalid_argument / Unsupported key: F3` 拒绝；`p303-f3-hotkey` 的 `hotkey F3` 则被本地参数校验以 `Hotkey requires a modifier and one key` 拒绝，两者均未送达产品。父随后要求保留工具边界，不另造注入；不能将此记录为产品失败或“F3 不新增已通过”。F3 与文本焦点的自动化测试结果应与现场证据分列。

[探索 EX-029](../../exploration-backlog.md#ex-029)。
- **Ctrl+Z 快捷键未通过现场确认**：第二槽 `s214-undo` 因 `window_not_focused` 未发送；第三槽 `t312-undo` 加 `--restore-window` 后 RPC 成功，但原图仍为 3 图元 dirty，因此不能把快捷键计为成功。之后菜单 Undo/Redo 成功只证明共享命令行为。没有实际通过的 Ctrl+Y 现场证据。
<a id="explore-ex-029-2"></a>

- **文本 P 只观察到有限状态**：`p313-text-p-0.png` 中搜索框显示输入法预编辑 `P` 和候选窗，未见放置菜单；`p314-commit-text-0.png` 回车后搜索框为空。没有完整验证文本编辑快捷键，不能把预编辑状态冒称已提交文本输入。画布 P 唤出菜单、P→T、菜单 Esc 退出也未完成现场验证。

[探索 EX-029](../../exploration-backlog.md#ex-029)。
- **隐藏目标层、菜单 Esc 的统一取消未覆盖**，不能由显式取消按钮推导这些路径已通过。原生另存框和保存重开属于可选回归，本轮未执行；没有任何新增保存或原软件兼容通过结论。
- **旧索引失败保留**：第一槽 `d08-cancel` 原错误为 `element 107 is not in the current cached snapshot; run get-app-state again and use a fresh element index`，随后按已读图坐标取消成功。第二槽 `s202/s203` 也发生旧索引失效；未删除失败回执。
- **第一槽逐步读图不完整**：`d05-endx-0.png`、`d06-endy-0.png` 没有可核验的成功 image 回执，不能补造提交之前的读图时序。第一槽部分原图为 2272×1481，read 返回缩放图为 2000×1304，不能声称缩图 SHA 等于原 PNG。第二、三槽主要窗口原图为 1522×1006；普通产品为 1462×906，菜单截图尺寸更小。
- 本地审计共 39 张原始 PNG，39 张均与 RPC receipt 的原图 SHA 匹配，37 张关联成功 image 回执。`image-read-audit.json` 分别记录原图 SHA、尺寸、read 关联、成功回执事件 ID、回执图尺寸和真实字节比较结果；同路径关联不自动意味着相同字节。原图受其他窗口遮挡的 `s208-refresh` 也原样保留，不以它证明完整预览画面。

## 回归修复与后续交付

验收准备时发现两个原有测试回归，经父授权提交 `4c3b7645be6a1299be3e4980c56db601d0943f7f` 并已纳入上述父冻结 HEAD：模态和另存只取消走线放置、保留原选择；画布仅在活动走线/测量时消费 Esc，空闲 Esc 可继续传播到 LIB 对话框。修前两项测试真实退出 1，修后 Writing 40、Library 26、UI 13 用例全部通过，相关退出均为 0，见本地 `regression-before-exit.json`、`regression-after-exit.json` 及对应文本日志。本轮后续真实窗口阶段未再修改产品源码。

本地证据根为 `.local-analysis/track-placement-live/`，其中 `REPORT.md`、`image-read-audit.json`、`inputs-after.json`、`source-integrity-after.json`、`exits-summary.json` 和 `session-final-audit.json` 可供父复核；诊断源码、冻结清单、构建日志和原始窗口证据均在该目录。该目录、原软件截图、构建产物及合成运行输入不提交 Git，本次 Git 交付仅为本中文验收文档。未合并 dev、未推送，完整验收仍需后续任务补齐上述未覆盖路径。

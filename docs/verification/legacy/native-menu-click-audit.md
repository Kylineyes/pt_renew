# 菜单点击审计、短时观测与一次菜单后验

先看[一次菜单动作的实机结论](#live-menu-conclusion)，再按需查[退出边界](#normal-exit-boundary)和[前景来源](#foreground-source-boundary)。下文早期离线推导和失败不被后续样本覆盖。

已完成第二槽 `step-003-focus-owned-post` 与 `step-004-menu-one-*` 的原图、裁剪、公开请求响应、原生窗口状态及父 Pi 会话时序核对。**旧记录没有 Click 自动应用截图比例的路径，也不足以确定当时前景为何转为终端。** 后续[一次菜单动作的实机时序与真实后验](#live-menu-conclusion)已完成：本次前景保持目标、光标到达请求点、菜单可见，并由原创建者正常退出；该有限结论不补造旧失败原因。原软件连续客体截图、文件状态、单线保存重开及默认字段继续未完成。

从 `dev=66955ba` 建立 `verify/native-menu-click-audit`。当前 Pi 会话 `01a1a2ac-682d-754e-b2da-87798ba11eb3` 的环境、model_change、thinking_level_change 和 assistant 记录一致为 `deng/gpt-6.1-sol high`；本会话实际读取两张旧原图，SHA 与 image 回执均匹配。没有派发子任务、恢复旧槽或操作原安装。

## 坐标与图像

第二槽原件位于 `review-track-core-boundaries/.local-analysis/native-capture-driver-review/final-candidate/slot-retry-01/`，始终只读。

- 聚焦后图为未缩小的 662×566 PNG，裁剪区域 `(89,100,751,666)`，Capture 标签约在图内 `(455,60)`。请求 `(545,160)` 对应图内 `(456,60)`，位于标签文字附近；一像素差不构成整倍缩放证据。
- 输入前原生 DOSBox 矩形仍为 `(89,100,751,666)`，PID 43792、HWND 6751790，且在原生枚举前后均为稳定前景。该点在窗口内；驱动检查的是窗口矩形，没有单独验证菜单标签或最终鼠标接收者。
- 点击后因目标已非前景，驱动改取全屏。3840×2160 图缩到 1920×1080，公开元数据明确要求调用方对**这张全屏图的图内点**乘二；这条说明不应反用于上一张未缩小裁剪图。
- 全屏 Snapshot 的光标元数据为 `(545,160)`；安装实现直接读取 `GetCursorPos()`，没有按图像缩放该字段。它与公开请求相符，但不是鼠标按下瞬间的轨迹或接收窗口证明。

读图确认：前图可见 AUTOTRAX 1.57 启动页和宿主 Capture 标签；后图 Windows PowerShell 遮挡目标，未见 Capture 菜单。菜单是否曾短暂出现，现有两张图无法判定。

## 时间线

以下为 2026-11-03 UTC，转换北京时间加八小时。文件中的 `at` 是驱动本机记录请求发送／响应保存的时间，不能等同于 Windows 事件实际送达时间。

| 时间 | 原始证据 | 能证明的事实 |
| --- | --- | --- |
| 15:32:31.445125–15:32:46.200572 | App 请求／响应 | 精确标题聚焦调用约 14.76 秒后返回 |
| 15:32:46.206487–15:32:46.294005 | focus-post native-before/after、Snapshot | DOSBox 前景稳定，裁剪图实际取得；公开 Snapshot 文本却为 `No active window found`，不能用此文字推翻原生状态和图像 |
| 15:33:02.768Z | 父原 JSONL codemode | 读取当前状态与真实聚焦后图 |
| 15:33:23.044Z | 父原 JSONL codemode | 只写读图审核与唯一菜单请求，没有调用 shell |
| 15:33:23.183836 | Click 前 ControlStatus 响应 | `ready`，generation 7 |
| 15:33:23.186360 | menu-one-native-before | DOSBox 为稳定前景，矩形与身份未变 |
| 15:33:23.187509–15:33:23.754738 | Click 请求／响应 | `(545,160)` 一次请求，耗时 0.567229 秒，返回单击成功文字 |
| 15:33:23.760351 | menu-one-post-native-before | 前景已是终端 HWND 9636356，矩形 `(255,266,2007,1202)` |
| 15:33:23.762233–15:33:23.940452 | 后图 Snapshot 请求／响应 | 全屏图、光标元数据 `(545,160)`；没有 Capture 菜单后验 |
| 15:33:23.946841 | menu-one-post-native-after | 前景是同一终端进程的另一 HWND 44766346，矩形 `(293,304,2045,1240)` |

输入前枚举与首次终端枚举相隔 **0.573991 秒**。前景变化发生在这两个采样之间；Click 响应、后图控制门及枚举也占用其中部分时间，不能进一步断言变化发生在按下、释放或等待的哪一刻。后图前后终端 HWND 不同，需保留这一事实，不能将整个后图区间称为同一精确窗口稳定。

父原 JSONL 在聚焦请求到菜单后图之间只有 codemode 内的 read/write/image；第二槽没有父 shell 插入这一点得到原记录支持。没有观察到 shell 调用不等于证明所有外部前景变化来源都已排除。

## 安装函数原 AST 离线验证

复用父现有忽略证据目录，新增 `main-2/.local-analysis/native-capture-checkpoint/audit_menu_click.py` 和 `menu-click-audit.json`，不复制运行副本或原图。脚本只解析安装源码，提取原函数 AST，去掉装饰器后用假 controller、虚拟桌面和鼠标 API 执行；不 import 桌面包、不调用 COM/UIA、Win32 输入或第三方服务。

实跑路径为 `tools/input.py:click_tool` → `desktop/service.py:click` → `uia/core.py:Click` → `AbsoluteMouseEvent`。三项均通过：

1. 原请求直接传递到假 `SetCursorPos(545,160)`；鼠标按下／释放事件按 3840×2160 虚拟桌面归一化为 `(9304,4857)`，没有乘二、再加裁剪原点或使用最近 Snapshot 的隐含状态。
2. 假 `SetCursorPos` 返回 false 时，原函数仍发送后续事件并返回相同成功文字。实际 Win32 `mouse_event` 没有接收窗口确认；**这只复现回执不等于送达后验，不证明旧现场 API 返回 false**。
3. 越界 `(3840,160)` 在假鼠标 API 前被拒绝；未执行真实输入。

安装 `desktop/service.py` 与 `uia/core.py` 的 SHA 分别仍为 `c116adc0d221c993a89596a14f0ac66bf924e250672cb2691a8914b0e788231e`、`3638d7ba96d7b918783e6e95b95af9978ae7a0df5b200e0966e47e56921f170e`，与[前轮输入语义审计](native-capture-checkpoint.md)一致。完整五项安装源码、冻结 driver 和 33 项第二槽 JSON／PNG，共 39 项大小与 SHA 存在本机结果中，收集前后未变。两个旧原图均有本会话实际 image 回执。

该实验绕开装饰器、线程调度、真实控制门和 Windows，不验证实际工作线程 DPI、真实 API 返回值或目标菜单响应。`core.py` 存在进程 DPI 设置代码也不证明旧服务中该调用成功；旧现场没有对应返回值和线程上下文记录。

## 可区分的解释与下一步

| 解释 | 当前证据判断 | 仍需的最小观测 |
| --- | --- | --- |
| 把未缩小裁剪图当成半尺寸图，Click 自动乘二 | 安装原函数 AST 不支持自动乘二；旧请求也未乘二 | 不应为了匹配假设盲改坐标为两倍或一半 |
| 父在聚焦后运行 shell 抢前景 | 第二槽原 JSONL 不支持此解释 | 沿用单一操作者和文件读写投递 |
| 调用期间前景／鼠标命中对象变化 | 与现象相容，尚不能确定原因 | 对一次公开 Click 前后做短时间只读原生观测，记录单调时间、前景 HWND/PID、逻辑及物理光标、目标与终端矩形 |
| API／线程坐标上下文差异、失败或目标菜单短暂开启后消失 | 原日志缺少区分信息 | 记录可从外部读取的进程 DPI 与窗口 DPI、光标和窗口命中预测；接收窗口预测不能冒称实际送达确认，不能从外部进程查询值冒称知道服务输入线程上下文 |

<a id="explore-ex-001"></a>

以上为旧离线阶段事实；后续[实机兼容、一次动作时序及菜单后验](#live-menu-conclusion)已补齐。旧约 0.574 秒区间内的触发者仍不能追溯；[来源观测边界](#foreground-source-boundary)另见[离线反例](../control/control-diagnostics-tools.md#source-evidence)。新动作不复用旧坐标、GO 或精确窗口身份；失败即停止和原创建者正常退出约束持续适用。连续客体 PNG、文件状态和单线保存重开仍分别等待后续事项。

[一次菜单观测结论](#live-menu-conclusion)。

## EX-001 离线只读观测候选（2026-11-11）

<a id="readonly-observer-offline"></a>

本节记录当时仅离线完成的范围；后续闭环见[实机时序与菜单后验](#live-menu-conclusion)。**该离线轮当时未闭环，不能据假 API 删除事项或宣布根因已定位**。分支 `research/ex001-readonly-observer`，Task `task_3903c40083a3`／Dispatch `ctx_cdfee6b64af8`，Pi `01a1cb26-1411-7553-be7e-98cfa74d0e98`。环境、原会话 `model_change`／`thinking_level_change` 及成功工具回执均核对为 `deng/gpt-6.1-sol high`。领取状态由父同步到共享 dev 后才开始研究。

### 本轮独立核对及材料复用

完整阅读技术交接、本文、[两槽结果](native-capture-checkpoint.md)和[原软件主题](../../topics/legacy.md#explore-ex-001)。只读分析旧 `audit_menu_click.py`，没有运行其会写回旧结果的顶层代码。独立提取旧槽五份 JSON 和安装 `uia/core.py`，文件大小／SHA-256 在收集前后相同：重新得到 RPC 0.567229 秒、前景采样间隔 0.573991 秒，以及 `6751790 → 9636356 → 44766346` 三个不同精确 HWND。最后两个同属终端的窗口不能合并为一个稳定 HWND。

安装 AST 的 `Click` 顺序是 `SetCursorPos` → `AbsoluteMouseEvent(LeftDown)` → `sleep(0.05)` → `AbsoluteMouseEvent(LeftUp)` → `sleep(waitTime)`；默认 `OPERATION_WAIT_TIME=0.5`。绝对鼠标函数包含 MOVE、ABSOLUTE、VIRTUALDESK。因此旧 0.567229 秒 RPC **大部分与调用内等待相容，但不是“按下维持了 0.567229 秒”**，也不能把前景变化归在前 50 ms 或末尾 500 ms。函数忽略 `SetCursorPos` 的布尔结果，`mouse_event` 没有接收者回执；外部观测器不能事后恢复旧调用返回值。

原有 `tools/inspect_legacy_desktop.py` 已提供只读枚举，但无调用内连续光标／命中采样；直接反复全桌面枚举会增加扰动。`tools/control_geometry.py` 的物理矩形依赖临时改变观察线程 DPI 并恢复，已有假 API 回归；本候选不调用该函数，不改变任何 DPI 上下文，避免把自有线程设置成功误报为服务输入线程状态。没有新增依赖、下载、构建树或整套现场副本。

### 最小候选与证据字段

新增独立诊断工具 [observe_legacy_click.py](../../../tools/observe_legacy_click.py) 和 [假 API 测试](../../../tests/test_observe_legacy_click.py)，不改产品行为或第三方安装。模块导入无 DLL／桌面包加载，默认 CLI 拒绝查询；真实模式要求显式 `--observe-readonly`，此开关不是现场授权。本轮没有启用真实模式。

候选仅允许 1–3 个已核验 HWND、一个请求点、最多 3 秒、最短 5 ms 目标间隔；默认 2 秒／10 ms。仅新建 JSONL，已有输出在加载原生接口前拒绝覆盖。循环串行采样，不追赶漏采；记录每个 API 的单调开始／结束时间和序号。头部 UTC 与单调时钟的夹取区间只用于关联 RPC 本机时间，不能提升为输入事件送达时刻。

| 字段／只读 API | 能支持的观察 | 必须保留的限制 |
| --- | --- | --- |
| `GetForegroundWindow`，样本前后各一次 | 可见到的前景 HWND 变化及区间 | 前后相同不排除中间切换再返回；不是原子快照 |
| `GetCursorPos`／`GetPhysicalCursorPos` | 观察线程逻辑坐标、物理坐标，失败明确为空并留错误码 | 两次调用不同时；差值不能单独归因为 DPI 或外部输入 |
| `WindowFromPoint`／`WindowFromPhysicalPoint` | 观察者逻辑光标、物理光标、假设为物理坐标的请求点的窗口命中预测 | 不代表按下／释放实际接收者；捕获、线程输入队列、菜单和窗口销毁竞争均可能改变实际投递 |
| `GetWindowThreadProcessId`／`GetWindowRect` | 目标、前景及预测命中 HWND 的当次 TID/PID 和观察线程上下文矩形 | 无进程创建时间，不证明进程生命身份；矩形不冠以物理像素；窗口可能在查询间失效／复用 |
| `GetThreadDpiAwarenessContext`／`GetWindowDpiAwarenessContext`／`GetAwarenessFromDpiAwarenessContext`／`GetDpiForWindow` | 自有采样线程与当次窗口的 DPI 语义 | 不是远程服务输入线程的上下文；窗口 DPI 值不等于鼠标坐标换算比例，也不证明服务设置 DPI 成功 |
| 前景 TID 的 `GetGUIThreadInfo` | 当次 GUI flags、active/focus/capture/menu-owner HWND | 只观察前景线程，不覆盖所有输入队列；空／失败不等于“从未出现菜单”；不能跨进程获取真实 API 返回值 |

空 HWND 和失败返回不伪装成功。只在定义了错误码语义的失败 API 后读取 `GetLastError`，对空前景／空命中等不引用陈旧错误码。HWND 和 DPI context 使用指针宽度，POINT 按值传递，`GUITHREADINFO.cbSize` 明确设置。不开钩子、不附加线程输入、不发窗口消息、不读取窗口标题文本、不枚举全部进程／桌面、不设置焦点／光标／DPI、不截图或输入。动态 API 调用也受只读白名单约束。

### 离线验证及原始失败

运行 `python -m unittest discover -s tests -p test_observe_legacy_click.py -v`，10/10 通过：大 HWND／负坐标／不同逻辑与物理点、前景切换和菜单信息、光标／矩形／GUI 失败、空命中、DPI／身份未知、原生 ABI 签名与 Windows 结构大小、非白名单 API 先拒绝、慢采样不追赶、无效预算／句柄／坐标先拒绝、默认不读桌面及输出不覆盖、只读白名单。测试使用假 user32 和假时钟；其中 CLI 拒绝路径只启动自有 Python 进程，不加载 Win32。另跑现有 `test_control_geometry.py` 6/6，未执行真实几何查询。

本轮收集脚本最初把父目录层级多退一级，读取旧槽路径得到 `FileNotFoundError`；随后只修正本树脚本路径再收集成功，没有创建缺失源文件、重跑旧脚本或写入旧目录。首轮领取文档检查因历史忽略证据未分发而失败，原结果保留；父合入可移植检查修正后，本分支同步并复跑通过。以上不是 GUI 失败，也不掩盖本轮没有实机验证。

本机证据集中在本树 `.local-analysis/ex-001/`：`identity.json`、`claim-doc-check.json`、`collect_offline.py`、`offline-source-audit.json`、`fake-api-tests.log` 及最终验证记录。旧来源只读引用相邻 `main-2` 和 `review-track-core-boundaries`，不复制 PNG、安装或完整槽；本轮没有重新读取图片并冒称新读图／新捕获。

### 下一阶段最小假设、收敛条件与禁止推论

<a id="readonly-observer-next"></a>

旧阶段提出的最小假设是：**一次公开 Click 的前景切换，可能伴随物理光标／命中预测改变，也可能发生在坐标稳定时的等待阶段**。两者都与旧日志相容，当时无证据择一。[后续一次实机观测](#live-menu-conclusion)给出该次成功动作的完整时序与剩余边界；它不能恢复旧事故未采集的内部时序。

父另行组织新隔离槽和唯一操作者；先在其已核验当下目标／终端 HWND 与请求点下，确认只读查询兼容性和样本耗时，再决定是否足以覆盖一次动作。观测器须在聚焦前预启动，由同一常驻驱动／文件信号触发短采样；不能为了点击期间采样再运行 shell 抢前景。与公开请求使用同机单调锚点关联，保留 gate 返回、发送、响应及前后截图的独立时间，不能拿不同进程的 UTC 差推事件因果。此交付没有修改冻结驱动，也没有提供可直接执行的旧槽命令或 GO。

首轮只做一次公开菜单打开动作及其当前原图后验，不预排菜单项，不重复 Click，不盲改坐标。如果出现样本缺口、查询失败、目标身份变化或看不到菜单，停止业务并按既有静默、截止和原 owner 正常退出规则收尾；不能以额外观测绕过控制门或拒绝后的零桌面请求期。采样循环截止不能中断正在阻塞的 Win32 查询，故 3 秒只是启动新采样的上界，不是硬退出保证；下轮必须测量实际查询耗时和关闭路径。

即使得到一致命中／DPI／GUI flags，**仍不能证明 Windows 实际鼠标接收者、服务的 SetCursorPos 返回值、服务输入线程 DPI 或外部前景来源进程**。若两次采样间菜单开启又消失，轮询可能完全漏过；没有菜单 flags 不构成否定。只有真实动作时序、采样完整性及指定模型实际读到的菜单后验共同成立，才能重新评估本项完成；可靠菜单后的[两轮连续客体捕获](native-capture-checkpoint.md#continuous-capture-conclusion)后来已取得独立新图与真实 read。

本轮只新增诊断工具／假 API 测试并更新文档，产品 `src/`、CMake 与既有测试不改；未重跑无变化的完整构建／CTest。最终文档检查 162 份 Markdown／1171 个本地链接、43 个开放事项／105 个来源细节、145 份索引报告，零错误；`git diff --check` 通过。收尾时证据目录仅约 43 KiB，无缓存目录、下载、归档或可删重复副本；删除字节／归档占用／净减少均为 0。测试子进程均由 `subprocess.run` 等待返回，没有启动常驻进程、GUI、DOSBox 或服务，也未为收尾查询活动桌面或全机进程。正式新增门、默认 Created 拒绝和 NETDEF 新增拒绝均沿用基线。没有新 GUI 通过结论、兼容性或默认字段结论。

## EX-001 接续：采样绑定与启动前编码失败

<a id="live-observer-continuation"></a>

接续任务 `task_0dbd022cdd62`／`ctx_93fb7c0c4213`，Pi `01a1cb98-e57e-75d0-9b06-c40a941eaaf0`，环境、原 UTF-8 JSONL 的模型／推理事件、assistant 和成功工具回执均为 `deng/gpt-6.1-sol high`。从最新共享 dev 在 `research/ex001-live-observation` 登记同一事项，父同步领取后才开始准备；没有恢复旧 Dispatch、GO 或两槽现场。

新增常驻采样线程与新槽准备工具，复用旧驱动的公开门、原 Popen、当前图审核及正常收尾路径，不重写通用控制框架。文件唯一请求由常驻驱动消费，再通过队列触发短采样；请求／响应及每 API 均使用同机 `perf_counter_ns`。兼容阶段先采样并真实 join，菜单线程在聚焦前建立；输入前要求最新成功样本不超过 50 ms、采样仍运行、当次原生枚举及最近样本均为目标前景。命中预测仍不是实际接收者，观察者 DPI 不代表服务输入线程。

父首轮审阅发现：首样本后的异常未必阻止 Click，后图阶段也可能在采样失败后继续。修订统一 failure/cancel，API 失败回调在下一查询前取消，线程异常及等待超时同样可见；30 ms 样本／50 ms 间隔超限在线拒绝。公开 RPC 真实发送前及响应后、后图 gate／原生前后枚举／各系统尺寸查询／Snapshot 各阶段前后均检查；在途调用不能被撤回，也不声称检查与下一操作原子化。12 项观测器、8 项线程回归及当前驱动真实 AST 的 13 项阶段注错通过，后者涵盖第二样本失败零 Click、Click 内／后图任一阶段失败后零新增下一阶段；这些都没有证明 Win32 实机兼容。

第二候选经父验收并写新 GO 后，UTC 2026-11-11 17:50:00 唯一启动在 PowerShell 文件解析阶段失败，exit 1；owner、driver、runner、控制服务和 inbox 均未建立，桌面请求为 0。原脚本、第二候选、GO、错误及父撤销该窗口的审核保留只读；没有在原窗口重试，没有伪造实际目标 wait 或需要桌面拒绝静默的服务阶段。

离线用现有 Windows PowerShell `5.1.28000.3231` 实际 `-File` 加载相同完整脚本的两份副本，在所有进程创建之前设置显式离线退出点：UTF-8 无 BOM 版仍在到达退出点前出现同样 ParserError，UTF-8 BOM 版真实退出 0。只读 `ParseInput` 对照中，代码页 936 解码精确复现相同行号错误，显式 UTF-8 无错误；原 `.editorconfig` 本已要求 PowerShell 用 BOM／CRLF，本次生成文件没有遵守，前期仅解析语法的检查也没有覆盖真实 `-File` 的编码选择。根因限定为本宿主加载该无 BOM 文件的编码不一致，不外推为 PowerShell 或桌面控制普遍故障。

启动器现保留 UTF-8 BOM／CRLF，并增加 `-OfflineCheck`，在 `Resolve-Path`、读取现场计划、Start-Process 和原 Process.Start 前退出。以实际 `-File` 分别检查含／不含 `-Detach` 的两层加载入口，均真实返回 0 且未创建现场进程；这验证解析与离线退出边界，不声称隐藏宿主已运行或正常退出。专属 Git 属性保留该文件实际字节并承认 CR 为行尾，Git 索引与工作文件的大小／SHA 已精确相同。新候选必须重新冻结，旧候选外部路径所引用的原脚本字节另存于忽略证据，不能用修后文件冒充旧摘要。

原安装、旧包和双槽始终只读；本次仅复制约 1.98 MB 运行文件建立各个经审核的新隔离候选，不用硬链接。原证据在本树 `.local-analysis/ex-001-continuation/`，包含身份、第一次审核、停止修订、真实文件加载复现及启动失败。本节是第三候选实机前的准备记录；最终真实结论和退出见[下一节](#live-menu-conclusion)，历史失败不改写成通过。

## 一次菜单动作的实机结论与支持范围

<a id="live-menu-conclusion"></a>

曾对应 EX-001 的研究按其原完成条件闭环：离线最小观测器核验、明确假设下的一次公开 Click 时序、指定模型真实读到的菜单后验，以及排除解释和剩余边界均已取得。**本次只证明一个新冻结槽中的成功菜单打开，不证明旧终端前景事故的触发原因，不代表连续客体捕获、客体文件状态或 PCB 写入兼容通过。** 父独立实际读取同一菜单原图，并复核样本／退出审计后认可此范围；完成编号删除，原始状态与失败由 Git 保留。

### 候选、兼容与真实读图

第三候选为本树 `.local-analysis/ex-001-continuation/candidate-v3/`，plan SHA-256 `98a52590a8483bc6c7ed6860f6e42de1e5f3806bb9e1a78e626cc86044460d48`，driver `353f60a6d04987a2547f6da8bf086a8e12fd28fd52587c60491b56a93ef64d5c`。父审阅后首次写新 GO：UTC 18:00–18:20，18:13 起仅正常收尾。该目标、服务和 owner 均新建；旧两槽不执行。唯一操作者为本节上述 Pi，父不发桌面请求；用户既有键鼠授权及后来至 UTC 20:02:12 的总窗口持续有效，但没有扩大或延写运行中 GO。

目标启动后 0.35 秒真实兼容采样取得 **33 样本**，所有只读调用无失败；最大单样本 **1.0778 ms**、相邻启动间隔 **11.6336 ms**。兼容线程在 18:01:09.617764 已真实 join，再于聚焦前建立菜单观测线程。此结果限定为本机当次 Windows 会话／目标和白名单，不推广干净 Windows 或其他 DPI／窗口版本。

聚焦后实际读到未缩小的 **662×566** AUTOTRAX 1.57 启动页及宿主菜单，捕获区域为 `(89,100,751,666)`；Capture 标签由当下图定位为图内约 `(458,60)`，所以只投一次公开默认 `Click(547,160)`。没有使用旧 `(545,160)`、旧 GO 或比例补偿；聚焦到 Click 及后图之间只读／写文件，不开 shell。原目标 PID `45568`、创建 FILETIME `134388936662276428`、HWND `464066`，实际映像为冻结 DOSBox-X；标识只用于本次证据，不是可重用现场指令。

本次菜单后图为 **1920×1080** 全屏缩放图，原字节 SHA-256 `2afaa3bdef46346ba07e3b9c6fdf264f0fbf2aa63823d7fb070414642d3c19b2`。本指定模型真实 `read` 看到 Capture 下拉菜单，`Take screenshot / F11+P`、`Take raw screenshot` 和录制／状态条目清楚可辨；**没有选择任何菜单项**。五张唯一原图（基线、启动后、聚焦后、菜单后、独立收尾当前图）全部重算字节 SHA，并逐一匹配本 Pi 原 UTF-8 JSONL 的实际 image 工具回执，5/5 相同。宿主图、截图元数据及读图审核的范围分别保留，不用 `menu_open` 标记或成功文字替代真实图像。

### 同机单调时序与实际变化

公开 Click 请求为 UTC `18:03:48.740440`，响应 `18:03:49.308694`；同机单调发送到响应耗时 **0.5675161 秒**。常驻采样持续约 2 秒，**189 样本**，最大单样本 **7.9976 ms**、最大启动间隔 **18.4437 ms**，无失败、取消或在线超限。首样本开始早于发送 **54.4049 ms**，末样本结束晚于响应 **1375.3159 ms**，完整覆盖检查通过。以下时间都相对本进程发送锚点，不能提升为 Windows 实际按下／释放时刻。

| 区间／样本 | 当次外部观察 | 支持范围 |
| --- | --- | --- |
| 首样本至第 6 样本 | 前景前后均 `464066`；逻辑／物理光标同为 `(1524,1743)`；请求点预测命中目标，光标点预测命中另一 HWND；GUI flags 0、无 capture/menu-owner | 请求点已在目标内，发送前光标并未提前在菜单上；不标识初始光标来源 |
| 第 6 样本物理光标查询约 `+9.4341～+9.4611 ms` | 仍为旧光标点 | 只给最后一次旧值查询窗口，不将样本串行字段当原子快照 |
| 第 7 样本开始 `+19.9524 ms`，物理光标查询约 `+19.9794～+19.9858 ms` | 逻辑／物理光标都为 `(547,160)`；三类命中预测均为目标；GUI flags 4、capture 和 menu-owner 均为目标 | 约相邻 10.55 ms 查询窗口之间出现可见变化；命中预测及 flags 仍不是输入实际接收者证明 |
| 第 7 至末样本 | 同一前景、光标点、命中与菜单状态保持；所有采样的前景前后均为目标 | 本次没有采到旧事故那种终端前景变化；两次查询间短暂切换再返回仍可能漏采 |
| 后图实际读取 | Capture 菜单真实可见 | 与 GUI 菜单状态一致，补齐该次公开动作后验；不证明客体 PNG 已产生 |

观察线程 awareness=2，目标窗口 awareness=2、`GetDpiForWindow=144`；所有采样中逻辑和物理光标一致。这里的 144 不等于可以给 Click 乘 1.5；外部窗口 DPI 也不证明服务输入线程 DPI、服务内部 `SetCursorPos` 布尔返回或 Windows 按下／释放真实接收者。安装 AST 已排除自动应用 Snapshot 比例，本次请求与物理光标一致提供一份当次实机支持，不把它扩大为所有缩放、负坐标或多显示器均兼容。

### 原始收尾失败、独立正常退出与真实等待

<a id="normal-exit-boundary"></a>

菜单后只执行生命周期。一次公开 Alt+F4 于 UTC `18:04:39.704862` 返回 `Pressed alt+f4`，原目标 `wait(timeout=5)` 却在 `18:05:02.615507` 超时；该失败原件保留。驱动立即取消新增采样，原样本当时已 done；从错误到 `quiet-period-ended` 的 **120.001889 秒**，原服务零新增桌面请求。原 19 个请求与 19 个响应全部配对、inbox 无 pending，确认没有在途 RPC，不能以回执成功当退出。

原冻结 driver 的关闭次数已消耗，未热改代码或 GO，也未再投必被拒绝的 Close。父独立审阅只用于正常退出的新 helper、14 项冻结计划及当前原身份；另批 UTC 18:14–18:34 的全收尾时段，允许同一操作者新增最多一个公开收尾连接。原业务服务保持空闲，不恢复业务。新 helper 只复用原 Rpc 的纯定义及相同公开门，临时只读查询精确 PID／FILETIME／映像并关闭查询句柄，不冒充原创建者。

新连接先 gate／当前 Snapshot，本模型实际 read：目标仍在，Capture 下拉菜单已不显示，正常标题栏 X 可见；这个后来的图只能证明当时菜单已不显示，不能倒推 Alt+F4 的内部事件。Alt+F4 在宿主菜单活动时的实际响应属于已有[宿主输入语义 EX-003](../../exploration-backlog.md#ex-003)，本次保留失败与随后原图，不推断已经确定菜单消费机制。当前图及捕获原点确定宿主 X 屏幕点 `(705,122)`，目标已稳定前景，**新 helper 没有再 App 聚焦，只点一次当前宿主 X**；没有重发 Alt+F4、WM_CLOSE、强杀或切换输入接口。

| 原创建者实际持有的对象 | PID | 真实等待结果与 UTC 时间 |
| --- | --- | --- |
| 原目标／原 driver Popen | 45568 | 0，18:15:41.855154 |
| 原公开服务／原 driver Popen | 56796 | 0，18:15:42.101549 |
| 原 driver／原 owner Popen | 28060 | 0，18:15:42.110125 |
| 原 owner／上层原 .NET Process 及 HANDLE | 31720 | 0，18:15:42.1220729 |
| 新收尾公开服务／helper 原 Popen | 59848 | 0，18:16:09.726961 |
| helper／新 owner 原 Popen | 23612 | 0，18:16:09.734946 |
| 新 owner／上层原 .NET Process 及 HANDLE | 42580 | 0，18:16:09.7457103 |

七组创建／退出均精确匹配 PID、FILETIME、映像、原 HANDLE，有 Popen 的还匹配原对象身份；FILETIME 由 Python 整数／PowerShell 整数 JSON 核验，未经 JavaScript Number。原目标由原 driver 在新 X 后接唯一 `WaitExit` 取得真实 0，再正常停原服务、原链；新 helper 在原目标、原服务及 owner 已核退出后 Stop，最后等待新服务和新链。外层隐藏 PowerShell 本身没有原 Popen 退出证明，不把其下层 wait0 外推为该 shell 原退出码。没有用服务退出代替目标退出，没有重启、恢复已结算 agent 或补造历史进程退出。

### 历史来源边界与下一消费者

<a id="foreground-source-boundary"></a>

旧第二槽的 `6751790 → 9636356 → 44766346`、约 0.574 秒缺口及无菜单后图都保持原事实。本次前景稳定和菜单成功不能确定旧前景切换的进程／设备／输入来源，不能据此归罪用户、终端或 DPI，也没有足够日志恢复旧服务 API 返回值。外部前景与命中查询本身不携带导致激活者的身份；这部分历史因果不可恢复。见[最小观测与证据限度](../control/control-diagnostics-tools.md#source-evidence)。

本次已排除把默认约 0.567 秒 RPC 当持续按下时长、自动截图比例乘二、相同回执等于菜单打开／目标退出、观察者 DPI 等于服务输入线程 DPI，以及将假 API 结果冒称真实 Win32 兼容的推论。没有使用盲改坐标、重复 Click、服务重连业务、第三方安装修改或原件写入得到通过。当前有限通过随后由[两轮新客体捕获结论](native-capture-checkpoint.md#continuous-capture-conclusion)消费；该轮另用新分支、Task、新槽和时段，并逐张核菜单／客体原图，没有续用已退出v3／收尾槽、菜单项坐标或GO。

### 可复用材料、验证和原件保护

仓库工具为 [observe_legacy_click.py](../../../tools/observe_legacy_click.py)、[常驻线程绑定](../../../tools/legacy_click_sampling.py)、[新槽准备](../../../tools/prepare_legacy_click_observation.py)、[原 Popen owner](../../../tools/legacy_observation_owner.py)、[BOM 启动器](../../../tools/Start-LegacyObservationOwner.ps1)及[正常退出接续](../../../tools/legacy_cleanup_session.py)。后续 Capture 两步可复用旧已审门的逐图审核／集合差及新线程绑定；单菜单诊断门本轮故意拒绝选择截图项，不能直接把它当 EX-004 成品。

验证分别为观测器 **12/12**、常驻线程 **8/8**、既有几何 **6/6**、真实 `-File` 检查 **1 项含 2 子例**、精确生命身份查询 **1 项含 2 子例**，以及当前 driver 的 13 项 AST 阶段注错／六步假 main／冻结完整 preflight。`-File` 检查只启动自有短时离线 PowerShell，在现场进程创建前返回；假 kernel32 身份用例不读桌面。后续改动未改 driver/gate/submit 已验字节，复用对应阶段测试；本次产品 src/CMake 未变，未重复完整产品构建或宣称产品 GUI 通过。

原安装 99 项、旧含双槽包 399 项、本次 runtime 99 项和 inputs 1 项的完整相对路径集合／大小／SHA 前后一致，`NEWFT.PCB` 不存在、captures 仍为空。五张宿主 PNG、原会话、原安装／隔离副本及故障记录仅在忽略目录；版本控制保留本文结论、必要工具和测试。原文证据入口为 `live-evidence-audit.json`、`candidate-v3/slot/`、`cleanup-candidate/slot/`、编码复现及各次审核；临时清理只删除本任务可重建假 fixture 和自有模块缓存 **234622 字节**，归档占用 **0**，净减少 **234622 字节**；现场证据目录清理时约 **11.88 MB**，冻结输入与原图不删改。最终文档检查 **153 份 Markdown／1014 个本地链接／42 个开放事项／105 个来源细节／137 份索引报告，零错误**，`git diff --check` 通过；最终校验和清理逐项结果保存在同目录。

# 原生NET文件框与原Popen账本离线接入

2026-10-30，从核对的`dev=origin/dev=9b13adaec08a936aff4bd2c1f3bc5e8cea9d7218`建立`feat/async-product-file-dialog`。继续[有界UIA探针与主窗发现](async-product-bounded-probe.md)，补独立原生NET文件框阶段、受限一次性Type凭据，以及接入产品/探针创建器的原Popen账本。生产模块默认禁用，**ready_for_live=false、max_product_launches=0**；本阶段没有产品启动、实际COM/UIA、控制服务、桌面请求或新图片任务。

## 原生文件框的独立状态机

`file_dialog.py`的`NetFileDialog`不借用主窗的普通文本输入接口。它接收已经由产品命令打开的文件框，按当前原Popen的PID/birth/image、主HWND和精确owner关系验证：主窗精确标题保持且已禁用，文件框为唯一owned窗口、类`#32770`、标题“只读载入 Protel 网表”、启用、模态且为当前稳定前景。出现其他窗口、错误owner或未知状态立即拒绝，不聚焦、不试探Enter或Alt+F4。

主窗和文件框都必须来自可信`ProductNative`采集，并在每一步再次核对原身份和物理矩形。只读UIA桥接新增对该精确类/标题的有限子树读取：文件名Edit automation ID `1148`、打开按钮 `1`、取消按钮 `2`，交叉核对PID、后代关系、启用/可见状态及物理rect；文件名ValuePattern只读取得Value/IsReadOnly，绝不通过SetValue或Invoke操作。打开按钮冻结名称“打开(O)”、取消为“取消”。

以上控件 ID、按钮名称及原生 owner 在本阶段属于严格候选协议。[后续开发版 Windows 冷读](async-product-probe-runtime.md#qt-net-dialog)核到空文件名和两个按钮的 ID、类型及名称，但主窗启用状态和 Edit 可见性仍不能满足旧协议；当时只测了取消；[独立诊断选入](#net-selection)不代替正式外部选入。[双轮见证](async-product-probe-runtime.md#qt-window-witness)中 Edit 中心点命中，但文件框根与 Edit 仅在允许 UIA 补值时返回 IsOffscreen=false。不同系统语言、Qt原生框封装或UIA字段若不同，应先记录并冻结适配，不能放宽到模糊标题、任意Edit/按钮或坐标猜测。文件框控件归属证据不能由调用者提交JSON代替可信探针。[后续原生框刷新](#net-refresh)另核焦点及文件名变化后拒绝旧结果。

状态顺序为：

1. 当前文件框Snapshot→指定Pi实际read成功image→ack，确认文件框及目标副本。
2. 消费本张ack→仅一次Type输入冻结A/B网表绝对路径，`clear=true`、`press_enter=false`、`caret_position=idle`。
3. 原生前景/归属后验、文件名Value与焦点后验→当前路径图Snapshot→指定Pi实际read→ack。
4. 消费路径图ack，再核对原文件摘要、文件名Value和窗口→按实际图像倍率明确点击打开按钮一次；取消可在初次或路径图read后明确点击，不能靠Enter默认动作。
5. 点击后仍通过普通主窗前景后验。打开仅记`submitted/load_verified=false`，应用后续request、读取成功和A/B接受/丢弃须由原事件链及实际图像另行核对。文件框消失不等于网表载入成功。

冻结路径只允许本轮隔离副本`a.net`或`b.net`，绝对路径、无换行/NUL/引号、摘要必须匹配，每一步重新核对。不打开用户原文件、不接受任意文本或网络路径列表。路径图和初次文件框图仍绑定本轮身份、唯一hash、原request/read回执及外部原截止，不伪造应用门闩时间。

## 普通输入边界与真实触发时钟

`McpProductTransport.__call__`继续拒绝通用Type。唯一专用`file_dialog_type`入口要求进程内的`FileTypePermit`，绑定同一Ledger、当前成功token、冻结NetFileSpec及精确参数，并在调用前消费；旧token、跨客户端、收尾阶段、已消费或摘要改变均拒绝。凭据不是外部可反序列化请求协议，也不是操作系统安全沙箱，调用方仍须按冻结状态机提供可信对象。

原MCP回执仍先保存原序列化结果，再规范化字段；Type必须有冻结参数和严格原文本回执。输入未知、错误回执、后验失败或已经出现新的文件框都锁存原failed ID/token/120秒截止，不重发Type/Click。之后产品退出0不能改写先前输入失败。

明确点击打开按钮前保存`trigger_mono_ns`，供门闩客户端从实际目标请求触发之前计算20/50/55/60秒门槛。这个时间不会在观察到gate-ready、写request或读图时重置。文件框读图和填路径发生在目标请求触发之前，但它们仍消耗原600/900秒总预算；不能通过独立阶段或新探针重新起算总运行时间。

当前进入文件框的产品命令/菜单按钮、初始A和后续B分别如何串接、打开后主窗UIA焦点的真实兼容性及全动作成本尚待启动器集成。接口存在不代表可直接运行产品竞争。

## 同客户端原Popen账本

`lifecycle.py`的`ProcessRegistry`保存创建者返回的原Popen对象，在任何身份回调之前记录；身份未知也不丢引用。核对原PID/birth/image/创建句柄后标识，再仅以同对象的原returncode记录退出，不按PID重开句柄代替。重复对象、键、身份回写、改变PID或冲突退出码拒绝。

`OwnedProductProcess`与`BoundedUiaProbe`新增可选同账本接入。产品创建后立即登记，身份读取后补原身份；探针创建后登记为产品子角色，正常退出或失败后的本地reap均写回原对象退出证据。创建后身份失败、非0退出、超时unknown都阻断完整生命周期结论。

账本区分`lifecycle_complete`与`action_succeeded`。所有必需角色正常退出0且无身份/子孙缺口才可完成生命周期；原动作若已有failed ID，即使后来各进程exit0，动作仍失败且token/冷却截止不改。GUI字段始终false，未知短命子孙覆盖始终不宣称通过。

<a id="net-refresh"></a>

### 原生 NET 文件框：读端退出后刷新与取消

[独立冷读](async-product-probe-runtime.md#qt-window-witness)的两个回合均在文件名为空、Edit 获焦时结束。即使两轮相同，**也不能说明当前文件名和焦点仍然相同**。本批只在开发版自有原生窗口做对照，并未接入上面的正式输入协议。

[目标](../../../tools/PriorityWindows.cpp)从 `netlist.load` 打开原生文件框，先记主窗、文件框、文件名 Edit、打开和取消按钮的句柄、线程、矩形及空值。独立 UIA 读端完成双轮并由父端原对象等待退出后，[父端](../../../tools/priority_binding.py)发一次仅含本槽随机串和新挑战的刷新请求。目标检查前景、owner、实际焦点、同线程归属、控件 ID、启用、可见、Edit 中心命中和板图修订。父端按实际刷新值而非用例名判定，所有记录均 `dispatch=false`。目标收到收尾标记后再核状态一致，仅点击本进程的“取消”。不使用回车、打开按钮或系统级键鼠。

| 场景 | 读端原等待耗时 / 样本年龄（ms） | 刷新实测及结论 |
| --- | ---: | --- |
| native-net-bound | 495.154 / 371.846 | Edit 仍获焦、文件名为空，仅只读关联 |
| native-net-focus | 490.325 / 347.060 | 目标在框内移焦到取消，文件名仍为空，拒绝旧焦点 |
| native-net-path | 496.239 / 337.393 | 焦点仍是 Edit，目标填入经摘要核对的本槽 A.NET 绝对路径，拒绝旧空值 |
| native-net-stale | 484.287 / 839.993 | 原等待后有意延迟，焦点与空值未变仍拒绝过期样本 |

读端耗时从父端观察开始到读端原等待结束；样本年龄从首轮文件框建缓存前至父端取判定时间戳，刷新不重置 500 ms 限制。稳定场另核取消前年龄。四场目标与读端原等待均为 0，均在原时限内。没有选择信号、NET 载入信号或新网表；仍是原 B.PCB 文档，修订 2、五图元三走线、未修改，所有副本摘要不变。路径变化只证明本进程的 Edit 回读，不是外部 Type 成功。

证据 `.local-analysis/priority-one/v30/windows-netrefresh/`，材料 668dda63…、整槽 b5f8800f…、目标 10fd3359…、读端 320d60fa…。唯一操作者 Pi `01a27f77-3e27-7769-ba11-f682fadacb9b`（cyxbmw/gpt-6.2-sol high）在当批许可下串行操作，逐张 read 八张 1440×850 主窗原图，协调者核对会话、执行和每张载荷。截图仅为进入前和取消后；框内变化依赖原始事件，不据图推断。错管道无窗退出 5/2。[回放和反例](../../../tools/ex030_provider/test_cli_net_refresh.py)另核错控件、错路径、改写取消为接受、伪造加载、乱序及超时等号。v30 的 ctest.xml 为 Release 离屏 26/26，replay.log、async.log 为 Python 158+30+12+202+11 项通过，pip check 无缺项。清理两个可重建编译对象，删除 1427265 字节、归档 0、净减同额，见 cleanup.json。

[EX-035](../../exploration-backlog.md#ex-035)仍保留。四场仍有主窗启用冲突，文件框根和 Edit 的严格可见性未知。Shell 没有借用 Qt 的焦点代次，本批不能排除两次取样之间焦点或路径已变化又恢复；[后续对照](#net-transitions)已核两种往返和单轮中断后的取消，仍不能当作正式选入或竞争放行。

<a id="net-transitions"></a>

### 原生 NET 文件框：焦点与路径往返、单轮中断

**两次看到相同的空文件名和焦点，不代表中间没有变化。** 本批两个往返都短于目标 20 ms 定时检查间隔。首尾比对会漏掉它们；[诊断目标](../../../tools/PriorityWindows.cpp)在核实归属后，仅为本进程、同一 GUI 线程的文件名 Edit 安装临时子类，记录焦点通知及指定编辑消息处理后的实际值变化。没有全局监听，未改发行程序。目标在第一次变化后另读中间状态，取消前核实无额外变化并移除子类。

[父端](../../../tools/priority_binding.py)核对控件、线程、时间和次序：读端原等待结束 → 第一次变化 → 中间回读 → 第二次变化 → 刷新。按真实事件判断往返，不根据场景名填入结果。每场初始、刷新及取消前的状态均相同，焦点在 Edit，文件名为空。四场均只取消，未触发文件选中或 NET 加载；B.PCB 仍为同一文档、修订 2、五图元三走线，隔离输入摘要未变。

| 场景 | 读端原等待耗时 / 样本年龄（ms） | 目标／读端退出码 | 判定 |
| --- | ---: | --- | --- |
| native-net-watch | 456.961 / 312.070 | 0 / 0 | 无变化，仅只读关联 |
| native-net-refocus | 480.685 / 344.575 | 0 / 0 | Edit → 取消 → Edit，两次通知相隔 3.3866 ms，拒绝旧样本 |
| native-net-revert | 470.528 / 334.089 | 0 / 0 | 空 → 本槽 A.NET 绝对路径 → 空，两次变化相隔 1.4036 ms，拒绝旧样本 |
| native-net-abort | 289.751 / 142.327 | 0 / 6 | 读端仅完成首轮，拒绝按正常双轮使用，目标仍完成取消 |

时间口径同[上一批](#net-refresh)。两个往返的样本均未满 500 ms，拒绝不是因为超时。中断是[读端](../../../tools/PriorityUia.cpp)受控非零退出，保留单轮和 COM 释放、DPI 恢复记录，不代表已覆盖崩溃、无回执或卡死。三组双轮仍有主窗启用冲突和文件框根、Edit 可见性未知；单轮不产生完整冲突结论。四组均为 `dispatch=false`，不能据此授权打开文件。

证据 `.local-analysis/priority-one/v31/windows-netwatch/`（材料 9aab6afb…、整槽 0fb1f50d…、目标 d0d760e7…、读端 9d248352…）。唯一操作者 Pi `01a27f77-3e27-7769-ba11-f682fadacb9b`，cyxbmw/gpt-6.2-sol high，当批独立许可，串行执行一次。逐张 read 八张主窗原图，协调者核对会话、命令和图像载荷；图仅显示进入前和取消后，不能证明原生框中间变化。错管道无窗退出 5/2。[回放与反例](../../../tools/ex030_provider/test_cli_net_transitions.py)覆盖错窗口、单边通知、错路径、时序、提前结束、取消前记录被改及中断误当成功。v31 下 ctest.xml 全量 Release 离屏 26/26，replay.log、async.log 合计 Python 164+30+12+202+11 项通过，pip check 无缺项。删除两个可重建对象 1487828 字节，归档 0、净减同额，见 cleanup.json。

适用范围限于本机 96 DPI、自有窗口及受控消息，不能推广为任意 Shell 编辑方式的完整事件历史。[EX-035](../../exploration-backlog.md#ex-035)仍缺原部署和正式外部链。[缺回执对照](#net-missing)另核了自主取消和父端失败保留。

<a id="net-missing"></a>

### 缺少回执时，原生 NET 框自行取消不等于读取成功

**仅限独立诊断构建。** [目标](../../../tools/PriorityWindows.cpp)用自己的 GUI 定时器检查等待阶段，不靠父端发取消指令。从触发文件命令前起算 3.5 秒，仍未见刷新或收尾就绪信号时，只允许对同一个前台、同属主、同 GUI 线程、文件名仍为空且获焦的原生框取消。复核窗口及控件身份、矩形、编辑框中心命中、输入标记、板图修订和监听期间无变化，解除监听后仅发一次取消。不是点任意当前模态，也不会用过期的 500 ms 观察样本决定操作。状态改变或核对失败不走这条路径。GUI 必须仍能处理消息，不能据此保证 GUI 卡死时可自行退出。

[父端](../../../tools/priority_net_failure.py)区分结果、进程退出和回收。[读端](../../../tools/PriorityUia.cpp)在双轮采集并释放 COM、恢复 DPI 后受控丢弃结果或延迟退出，只留故障标记，不补 UIA 数据。“缺收尾”场则保留读端实际双轮及刷新问答，但不发布绑定结果和收尾标记。负对照仅核对指定失败，不生成放行凭据；五场核完后[驱动](../../../tools/priority_windows.py)仍按设计返回 **10**，不是正常观察通过。所有目标原等待均为 0。

| 场景 | 读端原等待 | 自主取消 / 取消后主窗帧（ms） | 结论 |
| --- | --- | ---: | --- |
| native-net-watch | 0 | 不适用 | 正常只读关联后取消；没有触发自主取消 |
| native-loss-empty | 0 | 3522.811 / 3737.112 | 退出零但没有 uia.json，拒绝 |
| native-loss-error | 7 | 3527.421 / 3751.584 | 非零退出，无结果，拒绝 |
| native-loss-settle | 0 | 3517.971 / 3715.829 | 刷新完成但没有收尾通知，拒绝 |
| native-loss-timeout | null，late=true | 3510.708 / 3725.772 | 原等待超时，迟到回收不改判 |

两列耗时均从目标发起文件命令前起算，第一列为发取消消息前的事件时间。超时场从父端开始观察至原等待结束为 5000.892 ms，保留 observer-exit.json 的 null；同一 Popen 后续等待约 259 ms 取得退出码 8，另记 reap.json，未强制终止。未加长 5 秒验收截止，回收只占用既有清理预算。目标在原等待超时前已回到主窗。五场均无文件选择及 NET 加载信号，原文档仍为 B.PCB 修订 2、五图元三走线，副本摘要未变。

证据 `.local-analysis/priority-one/v32/windows-netloss/`，材料 9bc31341…、整槽 6a7fd6ec…、目标 fba79f17…、读端 7b44de16…。唯一操作者 Pi `01a27f77-3e27-7769-ba11-f682fadacb9b`（cyxbmw/gpt-6.2-sol high）独立许可、一次串行实测，逐张 read 十张主窗原图。协调者核了命令原退出、各路径图像载荷和原等待。截图不包含原生文件框，不能代替回执、焦点或可见性证据。错管道无窗退出 5/2。[原件回放和反例](../../../tools/ex030_provider/test_cli_net_failure.py)另核错对象、回收覆盖、提前取消、误接受、焦点变化和伪造成功。v32 下 ctest.xml 全量 Release 离屏 26/26，replay.log、async.log 为 Python 172+30+12+202+11 项通过，pip check 无缺项。删除两个可重建对象 1528588 字节、归档 0、净减同额，见 cleanup.json。

未测试非受控崩溃、COM 内部挂起或父进程消失；不是发行程序自动关闭文件框的行为。外部选入、历史控制包、模型绑定和严格字段冲突仍按 [EX-035](../../exploration-backlog.md#ex-035) 保留。

<a id="net-selection"></a>

### 独立诊断：在原生框实际选入隔离 NET

[构建脚本](../../../tools/build-priority-windows.ps1)的 `-NetSelection` 独立配置链接当前产品库，不派生门闩、不启用冷读端或正式驱动。[目标](../../../tools/PriorityWindows.cpp)在本进程触发一次 `netlist.load`；核对前台、禁用的 owner、线程、输入标记、96 DPI、对话框和控件身份及中心命中。只在已聚焦的空 Edit 内用 EM_REPLACESEL 插入本槽固定绝对路径，复核文件摘要、焦点和完整文本后对自有打开按钮发一次 BM_CLICK。不向桌面发键，不借用回车默认值。

[父端](../../../tools/priority_windows.py)校验许可、进程原等待、事件时间、截图和输入摘要；[阶段核验](../../../tools/priority_net_selection.py)把路径回读、唯一 QFileDialog::fileSelected、主窗等候帧、netlistLoaded 和最终来源分开检查。每场初始板为 ONE.PCB（修订 2、一条走线）；除首次外，同步预置 A.NET 并筛选 SOURCE_A。等候帧打开按钮禁用、一个 watcher、尚无加载信号；等待结束恢复可用，watcher 归零。只证明 GUI 回调尚未交付，不能推断采图时磁盘仍在读取；[工作线程门内采图](async-result-boundaries.md#worker-window)是另一实验。

| 原生框选入 | 选择信号 | 异步结果 | 最终状态 |
| --- | --- | --- | --- |
| 首次 A.NET | 1 | true 一次 | SOURCE_A，U1 两节点唯一映射至焊盘 0、1 |
| 替换 B.NET | 1 | true 一次 | 等候中保留 A，随后为 SOURCE_B，旧筛选清空，仍映射 0、1 |
| INVALID.NET | 1 | false 一次 | 合成不闭合网络块，第 3 行缺少右括号；A 的对象、摘要、筛选、详情、节点映射与高亮保留 |
| 选 B.NET 后换板 | 1 | 无信号 | 交付前同步换成 B.PCB（修订 3、三条走线）；切板帧和最终帧均无网表、映射和旧筛选，未装入 B.NET |

四场均未增加编辑历史，目标与父端原退出均为 0。无效输入场的 0 只表示正确验证了失败保护。每场五份隔离输入摘要未变。主窗截图不含 Shell 文件框，不证明外部 UIA 字段、外部输入、模型放行或正式门闩；[EX-035](../../exploration-backlog.md#ex-035)保留全部原预算和阻塞。

证据 `.local-analysis/priority-one/v33/windows-selection/`，材料 b6acfc14…、整槽 9039d0ed…、目标 e18bba87…。唯一操作者 Pi `01a27fdf-2945-7149-bbf1-81fa0c05c7d9`（cyxbmw/gpt-6.2-sol high），单次许可串行实测并逐张 read 13 张主窗图，协调者复核图像载荷与原等待。错管道无窗退出 5。[原件及反例](../../../tools/ex030_provider/test_cli_net_selection.py)覆盖错路径、漏信号、伪成功、错板、错映射和旧结果污染。v33 下 ctest.xml 为 Release 离屏 26/26，replay.log、async.log 为 Python 179+30+12+202+11 项通过，pip check 无缺项。清理可重建对象 778898 字节、归档 0、净减同额，见 cleanup.json。

<a id="explore-ex-044"></a>

**失败提示与画布布局。** 无效场的三张 1440×850 原图中，取客户区 y=305、460 两行，画布底色 #1a1e23 的左界在选入前和等候时均为 x=414，错误显示后变为 541，右界仍为 1155，少了 127 像素（v33/width.log）。这不是板图坐标变化的证据。长路径、错误文字与停靠布局各自的影响未分离；旧截图上的点击位置不可直接沿用。见 [EX-044](../../exploration-backlog.md#ex-044)。

<a id="explore-ex-035"></a>

默认必需角色为product/service/client/supervisor。当前只接入产品和探针；客户端自身、外层监督器及MCP服务的创建所有者跨进程原句柄回执尚未集成，缺失角色会明确列出，不能把局部账本当全链完成。发现没有原Popen的子孙只能登记不可消除的gap，不能用进程后来不存在、迟到查询句柄或重新登记PID修补。封存后的账本禁止新增身份，不删除原缺口。

[探索 EX-035](../../exploration-backlog.md#ex-035)。

## 验证与下一步

原离线阶段测试仅使用假文件框/native/UIA、合成图像与Pi会话、假MCP/Popen/API和时钟，无真实产品或输入钩子。覆盖实际read严格顺序、冻结路径唯一输入/后验、明确打开/取消、错图/坐标/身份/owner/Value/焦点、未知输入及不重试、通用Type仍被拒绝、UIA只读ValuePattern，以及账本缺角色/非0/身份未知/已发现子孙gap、迟到退出不覆盖失败和产品/探针创建器同对象接入。

本阶段新增`tests/test_async_product_file_dialog.py` **16项测试通过**（12项文件框/专用输入/创建器接入、4项账本契约），仓库Python全集**311项通过，27.607秒**，见[最终日志](../../../.local-analysis/async-product-file-dialog/tests-all-final.log)。全程假API验证，无新增实际读图或产品GUI验收。

下一步先接通初始A/B打开命令与上述阶段，完成服务/客户端/监督器的跨进程原Popen见证交换及全部已发现子孙审计，再形成可审阅的完整启动/失败收尾顺序和冻结预算。原归档双图36.22394秒仍只是不变观察样本，不含产品Snapshot、冷探针、输入或release成本，不自动授予live-ready。必要控制授权持续，现场前仍先完成代码/测试/冻结材料并说明实际开始时间、预计时长与范围；旧Task/Dispatch/批准和failed/abandoned证据保持只读，不执行旧演练或追加组追逐ready。

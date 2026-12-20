# 控制诊断工具：当前能力、验证与使用限制

<a id="explore-ex-037"></a>

本页的工具与开关按原实验版本解释，不标识当前产品版本。[早期连续启动](../../history/control/control-supervisor-local-live.md)在普通 Alt+F4 后仍有拒绝；后续[独立诊断窗口专用关闭](../../history/control/control-close-journal-live.md)取得一组无拒绝退出证据，不代表通用关闭、长期稳定或产品竞争通过。运行时实验仍默认关闭。

[探索 EX-037](../../exploration-backlog.md#ex-037)。

<a id="source-evidence"></a>

## 输入续期、保持集合与前景：来源证据边界

**结论。** `user` 是控制状态，不是操作者身份。可以解释已记录的等待值、服务内部拒绝原因或前景采样差异；下列旧案例没有逐事件的来源关联，不能事后识别设备、操作者、输入进程、目标实际接收者或发起激活者。这里结算的是可证明范围，不是恢复了缺失事件，也不是操作许可。

| 独立问题 | 可复算的结果 | 不能推出的结论 |
| --- | --- | --- |
| [近期事件续期](../../history/control/control-user-timeline.md#explore-ex-038) | `max(0,10−min(physical_age,user_age))` 得 9.996016、9.999885 秒；与原回执差约 8.5 和 2.6 微秒，符合非原子记录及显示舍入。保持计数均为零。另两段 ready 延续约 3.879 和 43.051 秒 | 不是永久锁死，也不能把客户端静默期当成从此无新事件。`injected=false` 只表示相应标志未置位 |
| [保持状态分离](../../history/control/desktop-control-recovery.md#explore-ex-038) | 同期服务仍持有 VK192，而系统采样为已释放。计时归零不会清除独立的保持条件。后续一次诊断成功，不等于重读了内部集合 | 集合依赖已处理的事件更新，系统状态反映采样时刻；处理未完成可短暂不一致，未得到匹配更新可持续不一致。原记录不足以判定释放在产生、接收、过滤或处理哪一步缺失，也不能证明是哪种情形 |
| [编辑文件框](../../history/editing/basic-editing-remaining-acceptance.md#explore-ex-038) | 请求与 0366 的可见内容不符；0373 文件列表选择与 0385 载入是后续独立观察 | 旧文字来源不可追溯；输入回执、编辑框显示、最终文件载入不是同一证据 |
| [旧菜单与新对照](../legacy/native-menu-click-audit.md#foreground-source-boundary) | 旧槽 0.573991 秒的两个采样端点不同，后两次终端 HWND 也不同。新槽有自身的前景采样和菜单后图 | 旧槽不能定位切换时刻、激活者、实际接收者或短暂菜单。新成功不补旧缺口；同 PID 不能合并不同 HWND |

**必要且最小的判读规则。** 只在同次运行、同一时钟基准下比较；保留版本、批次、单调时间区间、状态代次和原回执。时间倒置、缺字段、来源混用、丢行或写入异常时，不把“未见”写成“没有”。日志关闭且未报告丢行也只能约束该记录器，不能证明上游交付完整。[包装代码](../../../tools/control_diagnostics.py)在处理前记类别与标志、处理后记状态，二者没有唯一逐事件关联。历史 `152815+120=152935` 与钩子总数相同不是一一配对证据，另有 29434 条 raw 和 2 条其他处理记录。

- **只问拒绝原因**：先用当次状态、等待值、事件年龄、保持计数和健康结果；计数大于零不能推出具体按键，单个计数为零也不是全链放行。没有同期且可比的系统状态时不判断分离。集合值不同而数量相同会给出相同计数。不得为解释日志采集用户字符、按键明细或清理集合。
- **只问前景是否变化**：已有批准范围内，优先用目标身份和前后是否匹配、采样起止与失败标志。已核对的目标从非目标变成目标仅说明两个时点之间出现目标前景，反向为离开；两个不同非目标只能说前景不同。空句柄、查询失败、生命身份不明确或句柄可能复用时不能归属。相同只表示采样一致。窗口归属进程不是激活发起进程，焦点、捕获、命中预测也不是接收回执。
- **只问自有操作是否生效**：仅接受该次授权流程中已存在的请求关联、自有目标回调和独立业务后验；无关联时最多报告时间相邻。旧诊断没有设备身份；即便另有获准的设备类别也不会证明操作者或进程。既有范围不需要新增设备标识、全局输入记录、无关窗口内容或跨进程跟踪，不从第三方程序存在反推来源。没有更强见证的历史来源到此为止；不追查个人，不要求关闭未知程序，不据此缩短退让、重发、激活或恢复旧链。

**离线反例。** [假接口回归](../../../tests/test_observe_legacy_click.py)给出两条历史：前景始终为 A，或两次读取间 A→B→A，返回的整份样本逐字段相同。另一例中预测命中、前景和捕获是三个不同窗口，未宣称实际接收者。14 项通过。另以 `controller_fields` 和假时钟交叉测试最近年龄 0.25、10、12 秒及保持 0/1：等待分别为 9.75、0、0 秒，与是否保持无关；等数量不同合成标记返回相同快照。脚本和结果在 `.local-analysis/priority-one/v67/evidence.py`、`evidence.json`。只用版本内记录与合成数据，未读旧会话、启动服务或查询桌面。

<a id="phase-cutoff"></a>

## 首次判定、日志打点和事后覆盖（v68）

[探索 EX-036](../../exploration-backlog.md#ex-036) 仍缺调度、诊断开销和截图拒绝的直接因果。这里修正的是[离线重放](../../../tools/replay_control_health.py)，不是运行时心跳或健康门。

[健康采样包装](../../../tools/control_indicator_health.py)先算 `now−heartbeat`，再查当前阶段，最后以 `finished−阶段起点` 计算 `phase_age_seconds`。即使同一行，阶段也不是判定瞬间的原子快照。阶段包装先取 `finished`、还原当前阶段，再调用 `TraceWriter.emit` 取 `monotonic`，之后才入队、异步写盘。跨线程文件行序、日志打点、调用结束和健康判定是不同证据。

同一旧心跳 `H` 的首次及最后过期判定时钟为 `F` 和 `L`。仅统计指示线程，区间裁剪后取并集。新报告以 `phase_coverage_basis=phase-monotonic-at-or-before-first-now` 标识口径：

- `first_stale_visible_phase_union_seconds` 及相应比例：只取阶段日志 `monotonic ≤ F` 的 `[started,finished]`，裁剪到 `[H,F]`，分母 `F−H`。同刻按包含处理，不证明先后、已入队、已落盘或判定方曾经读到。阶段打点早于结束、健康记录打点早于 `now` 均拒绝。另读的 `observations[].phase` 只作关联，不补齐耗时。
- `first_stale_measured_phase_union_seconds` 使用全部事后阶段，同样裁到 `[H,F]`，允许迟发及跨界。`measured_phase_union_seconds` 按 `[H,L]` 统计，`measured_phase_union_by_name_seconds` 在该窗内按阶段名分别取并集；不同名称可嵌套，不可相加。无该名称不等于没执行，正常短于 50 ms 的阶段本就不单列。

**反例。** `H=0,F=1.10`，阶段 `[0.80,1.05]` 在 1.15 打点，采样 1.20 打点。旧版把 0.25 秒计入首次可见，修正后为 0，事后仍为 0.25 秒。把阶段打点移到 1.10 则两者均为 0.25 秒。只附阶段起点 0.5 而无完成记录，旧版推计 0.6 秒，现不推计。[重放测试](../../../tests/test_control_health_replay.py)与[上传测试](../../../tests/test_control_upload_analysis.py)共 22 项；另用 0.1 秒刻度集合独立核对 60 组区间与行序、两组上传嵌套报告和 4 次错误退出且无报告。用原版跑反例时，迟发、仅附阶段和矛盾时间等断言失败 5 次，另有 3 次缺新字段；修正后通过。候选 `ad35c27f` 的 66 次 CLI 核对结果与分支一致，62 份成功报告剔除临时路径后按摘要比对，4 次拒绝另核退出码与无输出。回执在 `.local-analysis/priority-one/v68/replay-*.jsonl`。未加载桌面包。

**历史资料能约束什么。** 本机未在原报告给出的路径找到[旧健康组](../../history/control/control-offline-replay.md)与[上传组](../../history/control/control-upload-offline-analysis.md#explore-ex-036)的原 trace，未重算其新口径。只按上传组公布的事后并集上下界反算：首次过期窗未覆盖 `1.0200467−[0.9463035,0.9464727]` 即 73.5740～73.7432 ms，最后过期窗为 73.5830～73.7522 ms。旧心跳至所列枚举起点相差 73.5323 ms，数值接近不证明空隙全部在枚举之前，更不能据此分配消息泵或调度成本。旧组的健康拒绝与同线程后续记录有据，不能从两个成功截图的邻近性推断其他截图拒绝。

后续首先核原日志摘要、同一时基、安装开关和读序，按同轮完成标记对齐枚举、上传、泵及日志阶段；分离等待与运行需同轮调度证据，诊断增量需同负载对照，截图归因需对应请求的实际拒绝分支。缺任一证据就保留相应未知；不提前续心跳、不改变一秒阈值或关闭指示层，不据此启动现场。

## 工具和开关

| 文件 | 行为 | 验证边界 |
| --- | --- | --- |
| `tools/run_control_diagnostics.py` | `prepare`复制windows_mcp并逐文件验SHA生成manifest；`serve`复验包、Task/Dispatch/mode、manifest和launcher摘要后调用原MCP/ControlToolGate | prepare不创建控制链/钩子；serve会启动真实控制服务。资源实验还要求新许可确认/消息/600与900秒预算、健康条件和已核验源码版本 |
| `tools/control_diagnostics.py` | 原方法包装追加阶段/原因/status diagnostics，保留原拒绝/异常/输入账本/接管/保持集合，队列有界、独立线程写日志，closed记录dropped | 非原子快照、日志开销影响调度；不记录用户字符或按键值，丢失/写错不能宣称完整因果 |
| `tools/control_app_refresh.py` | 原switch_app前刷新窗口缓存，继续原窗口过滤/查找/激活/前景后验 | `app_refresh_fix=true`且冻结模块才加载；不改变CanMinimize/CanMaximize枚举要求，不解释全部历史not found |
| `tools/control_diagnostic_budget.py` | 恢复失败联动refused，停止组，保留冻结一次只读诊断/观察供收尾 | 客户端须调用restored(row)；不能自动重发输入，也不能替已拒绝的组记通过 |
| `tools/control_geometry.py` | 临时PER_MONITOR_AWARE_V2读取物理rect并finally恢复原线程DPI上下文 | 未知/无效/恢复失败拒绝，无激活或窗口移动；不能直接将逻辑rect与物理点比较 |
| `tools/control_indicator_health.py` | 每次记录判定实际alive/stopping/error、now/heartbeat/age、顺序与返回值；记录判定后另读的阶段和完成的慢阶段/异常 | `indicator_health_sampling=true`默认保持clock-first；另`indicator_health_fix=true`才heartbeat-first，必须同时采样；保留原1秒及故障拒绝 |
| `tools/control_test_window.py` | 真实Tk按钮/快捷键回调计数及逐行pid/monotonic/counts；显式stdout/stderr，异常原堆栈 | 修正旧event参数与输入kind冲突；仅测试窗，不用程序接口更新图冒充现场键鼠 |
| `tools/replay_control_health.py` | 纯JSONL离线重放，按相同旧heartbeat归并过期区间，裁剪阶段并集，区分[判定截止前已打点和事后覆盖](#phase-cutoff) | 不导入控制包，拒绝未正常closed、丢失、矛盾/拼接日志；区间墙钟不是CPU归因 |
| `tools/control_bitmap_timing.py` | flash模块局部API代理，仅指示层线程上传范围每次汇总尺寸/字节、API次数/墙钟耗时/异常 | `indicator_bitmap_timing=true`需同时批准健康采样、冻结模块摘要；共享ctypes/WinDLL对象不改，不记录像素/坐标/HWND |
| `tools/control_target_activation.py` | 未失败、已绑定/UIA核验目标、组前最多一次原App switch；激活前精确身份/桌面检查，后调用原前景后验 | 客户端独立批准并冻结模块摘要；不直接原生激活、不额外ControlStatus、不清锁存/集合，不在旧失败组补激活或重试 |
| `tools/analyze_control_uploads.py` | 纯JSONL分析上传发出延迟、采样点裁剪与API集合占时边界；复用健康重放 | 正常schema 1上传专用，需核验同线程/同一时钟/心跳写入路径；上下界不是CPU或预计提速 |
| `tools/control_bitmap_surface_model.py` | 后端注入的不可变图层寿命核心，验证一次创建/复制、逐次完整上传与失败退役 | 模块本身不加载Win32；原生适配器在单独模块，部分失败实例保持可退役 |
| `tools/control_bitmap_surface.py` | 私有WinDLL、图层线程上下文接管、DC/DIB账本和所属线程退役，64图层/64MiB预算 | `indicator_bitmap_surface=true`且冻结核心/适配器才安装；需健康采样/修复，和旧bitmap计时互斥；正常路径已有本组现场证据，安装事件仍固定写runtime_verified=false，不能单凭该字段判断验收 |
| `tools/control_surface_approval.py` | 纯离线核对新客户端/服务批准、真实Pi模型、新目录和冻结文件/包集合；附加资源日志前置检查 | 不是许可来源；旧Task/会话/状态拒绝，不启动桌面 |
| `tools/audit_control_surfaces.py` | 正常surface JSONL独立寿命/API/账本审计，拒绝矛盾/异常/缺失退役 | 本组7寿命8887上传内部证据通过；不替完整进程退出或性能/健康 |
| `tools/control_witness_launch.py` | 基础Python直启标准库见证脚本、实际PID/摘要/解释器握手后显式放行、原Popen等待 | 修复venv外壳与实际进程身份缺口的离线工具；4项命令行测试 |
| `tools/control_process_supervisor.py` | 显式MCP环境启动客户端、核验冻结方案与新批准、精确子孙账本 | 5项无GUI测试及本组监督器/9已发现子孙原exit0，未知短命进程限制保持 |
| `tools/control_supervisor_runner.py` | 本机连续完成全部批准预检、实际PID持柄、原子放行及原退出码审计，不等待代理回复 | 7项无GUI测试；本组同PID/创建时间/原Popen/句柄退出及全部已知链通过 |

所有可选运行时包装默认不启用，只在冻结并明确批准的新隔离进程中加载；服务启动后不热改。客户端Task批准与桌面许可是不同证据，批准文件不能替代用户对操作时间/范围的许可。

健康短路未执行的时间/heartbeat读取字段为空，不能用事后controller_fields快照代替原判定字段。`indicator-phase`在完成耗时至少50毫秒或异常时写入；健康行中的phase是当时线程可见关联，非原子，空值不说明线程没有工作。先heartbeat后now仅修伪负年龄，不能消除真实停更。

位图schema 1的GetDC、CreateCompatibleDC、CreateDIBSection、memmove、SelectObject、UpdateLayeredWindow、DeleteObject、DeleteDC、ReleaseDC细分取证对应较早4081次旧路径上传，每上传SelectObject2次、其余各1。最新资源复用组使用独立surface schema：7次创建/复制/退役、8887次完整上传，不能与旧计时记录混用。异常路径仍主要由离线测试覆盖；墙钟耗时含调度/诊断，不是CPU成本或提速证明。

初始激活客户端已现场验证顺序：Launch→UIA→initial-activate（原App一次及精确前景后验）→begin-group→首Snapshot→Click→诊断Shortcut→终Snapshot。Popen/窗口显示/UIA枚举都不保证前景，初始ready日志观察也不保证目标前景；目标检查不能删除，失败不自动激活救活旧链。实际最新client/step位于本机验收证据目录，未提交的旧模板含身份占位，不能直接运行。

## 离线验证与隔离准备

最后实际`tests/test_control_*.py`为**122项全部通过**，证据主`.local-analysis/control-supervisor-local-runner/tests-verified.log`。冻结客户端另6项历史检查见`.local-analysis/control-bitmap-surface/frozen-client-tests-final.log`，不混入仓库或产品覆盖。测试包含假窗口/API及无GUI命令行子进程，不安装真实输入钩子；不替产品CTest/GUI验收。原61/79/106/110/115项输出均为历史阶段，不重复累加，本次纯文档整理不重跑。

下一项开发为[精确自建窗正常关闭](../../history/control/control-next-stage.md)：先离线实现和测试专用命令，再冻结新客户端。旧guard/client是本机冻结证据，不能原地修改或在旧failed链补验。

```powershell
& '<MCP环境>/Scripts/python.exe' -X utf8 -m unittest discover -s tests -p 'test_control_*.py' -v
& '<MCP环境>/Scripts/python.exe' -X utf8 tools/run_control_diagnostics.py prepare `
  --source '<MCP环境>/Lib/site-packages/windows_mcp' `
  --destination '.local-analysis/<新任务>/isolated'
```

使用已有MCP解释器，避免全局Pillow/NumPy兼容问题，不修改原安装或重复安装依赖。副本/manifest/trace/截图/第三方源码都在Git忽略目录，不入Git。

serve批准至少含`task_id`、`dispatch_id`、`mode=diagnostics-only`、`package_manifest_sha256`、`launcher_files`。加载App刷新/健康/位图时显式声明上述开关并冻结对应模块。客户端还须冻结自身、几何/激活摘要、绑定精确目标、预算、截止与用户许可；在新的Task/Dispatch/目录运行，不复用旧inbox/失败状态/PID。

## 现场证据入口

| 报告 | 已验证范围与限制 |
| --- | --- |
| [基线](../../history/control/control-snapshot-diagnostics.md)、[缓存/预算](../../history/control/control-snapshot-fix.md) | 两次failed，未进有效截图/输入；保留原App/预算失败证据 |
| [窗口兼容](../../history/control/control-window-compat.md)、[物理矩形](../../history/control/control-physical-geometry.md) | 前者UIA/App/首图通过但本地DPI拒绝；后者图1/1限定通过，旧逐回调日志缺口保留 |
| [日志修复](../../history/control/control-window-logging.md) | 完整双回调/空stderr/终态/正常退出，486trace dropped0 |
| [健康采样](../../history/control/control-health-validation.md)、[离线重放](../../history/control/control-offline-replay.md) | 5444样本3stale/2fail-open；两旧心跳区间阶段并集覆盖90.61%/93.14%，不能直接归因全场hook/input |
| [位图首次](../../history/control/control-bitmap-timing.md)、[user时间线](../../history/control/control-user-timeline.md) | 实际图/输入/上传0，门禁user有最近事件续期证据，服务曾ready，来源未知 |
| [前景重试](../../history/control/control-bitmap-retry.md)、[初始激活设计](control-target-activation.md) | 前者首图前景Orca/实际call0；后者离线补齐组前激活，不能反推UIA或用户夺焦点 |
| [最新初始激活现场](../../history/control/control-initial-activation.md) | 原App1/两有效图/双回调/4081上传，7384trace dropped0，全exit0；健康2stale/1fail-open仍存在 |
| [最新上传离线分析](../../history/control/control-upload-offline-analysis.md) | 同旧心跳的局部上传/阶段并集与API占时边界、假API寿命模型完成；该阶段无新现场 |
| [原生资源实验](control-bitmap-surface.md) | 适配器/图层接入/独立审计及候选冻结完成；历史离线106+单独6项通过 |
| [本机连续启动器现场](../../history/control/control-supervisor-local-live.md) | 限定succeeded，双图/回调、8887上传零账本、1898健康全healthy及已知链exit0；关闭后前景守卫仍拒绝 |
| [资源复用现场](../../history/control/control-bitmap-surface-live.md) | 单组GUI/8509正常上传/零账本和本组健康有效；整体failed，66568缺精确退出码，不推导性能或稳定修复 |
| [退出见证直启修正](control-witness-launch.md) | 4项无GUI进程测试通过，已归档3个闲置agent窗格，旧原件保留，无追加现场 |

## 操作约束

控制电脑前说明预计用时及范围。用户本次已明确授权控制，并补充必要控制验收允许执行；已授权范围不重复索权，但已结算组的预算不重置，不自动追加轮次。正常键鼠不额外ControlStatus预检，所有动作仍经原ControlToolGate和精确目标归属。首次真实拒绝按冻结预算终止，120秒内零输入/截图/状态/原生桌面请求，到期只按计划收尾或有界恢复，不循环追逐ready。

Snapshot必须有image并实际读图；动作已执行但后图失败只能补观察，不重发。Alt+F4已执行后窗口消失的保守锁存保持，凭原Popen exit0退役，不再发关闭。精确自建Popen一次WM_CLOSE仅正常生命周期、不计GUI通过，不适用于产品/其他工程进程，无强杀。不得改活内存/清集合/放宽1秒阈值/关闭指示层/中途续心跳或换入口绕拒绝。

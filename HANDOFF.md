# PT Renew 唯一交接：当前进度与下一步

## 当前：EX-030 移动与删除目标保护

用户要求继续完成交付。新协调 Pi `01a27021-5da3-738c-a469-33b22ca3b9f7`，从 `6418c12` 续办，分支 `fix/ex030-move-target`。此前 Orca 提供方会话只读，不恢复、不修改。自主推进和单一窗口操作者 `cyxbmw/gpt-6.2-sol/high` 的明确覆盖继续有效，不复用旧现场期限。

`8c7b0ce` [四个误移／误删时序及四个对照](docs/mainwindow-load-lifecycle.md#track-command-target)，同一路径重开也不能沿用旧删除命令。独立 `build/ex030-target/` Release 全量 26/26 组、重入 43/43 项。证据根 `.local-analysis/acceptance-wave/ex030-target/`，`red-geometry.xml` 保留四行原失败，`candidate.json` 核 18 项，QtTest `578b0125…`、产品 `9c0fd3c8…`。

[Windows 定向验收](docs/parallel-save-hardening-live.md#ex030-target-windows)已结算，无在途现场。新操作者 Pi `01a27028-908c-738c-a469-33b4ca3a47f3`（`cyxbmw/gpt-6.2-sol/high`），唯一一次 8 行通过。父核 32 项、13 张原图实读、实际 qwindows.dll 和原等待 0/0。见 `ex030-target-windows/`、`windows-verified.json` 及 `ex030-target-windows-proof.json`。实测 Qt 活动菜单与主窗同 GUI 线程；主窗持有前景及焦点，弹窗无 Win32 owner。QtTest 内 Tab 切换与 20/15 回读通过，不是外部动作通过。

[同批库新宿主](docs/parallel-save-hardening-live.md#ex030-target-host) `build/ex030-h2-target/ex030-host.exe`（`a7e723d5…`），复用上轮只读 `host.cpp`，运行 `python -B .local-analysis/acceptance-wave/ex030-target/check_current.py` 核 69 项输入、22 项脚本与清单和 32 条事件。离线 H2 一次，指定线移动、嵌套 C 拒绝、保留 A 及原等待 0/0；适配器 65 项通过。旧 `718e4cf2…` 和旧启动器不得混用。`cleanup.json`、`probe-summary.json`：删除两个临时 obj 与一份 40 字节再生夹具共 1,164,926 字节，归档 0，清理净减同额（不抵扣新构建和证据）。

[折叠文件菜单六次对照](docs/parallel-save-hardening-live.md#ex030-folded-accessibility)已证实 invisible 与 disabled 独立；折叠菜单动作从 Windows Qt UIA 的正常导航中被略过，不能把缺项当禁用。正式 EXE 未启动，仍缺同次动作状态和启动作废自然竞争；原生文件框仍缺可丢弃 Windows 用户环境及独立于 Qt 定时器的框内触发与收尾。

**可见 H2 未启动。** 先解决[菜单归属和前景](docs/parallel-save-hardening-live.md#ex030-popup-contract)、字段切换、双路 500 ms、实读图及正常退场，不能强行激活、混用主窗索引或更换投递通道。仅一次可见 H2，独立新槽及 25 分钟时段，前 5 分钟准备硬门，末 7 分钟仅收尾。移动后自动请求 B，禁止手动开 B，不重跑 control/H1。

## 历史：EX-030 同批宿主离线 H2 与独立窗口预热

用户要求继续完成交付，沿本次协调 Pi `01a26f65-bcec-7130-a0e0-2251b4b39b0c`，分支 `test/ex030-h2-current`，从远端 `fae7201` 续办。既有单一窗口操作者 Pi `01a26f73-5137-7130-a0e0-22526c8ba452`（`cyxbmw/gpt-6.2-sol/high`）及自主推进覆盖继续适用。先前 Orca 协调会话只读，不恢复、不修改。

本机新证据根 `.local-analysis/acceptance-wave/ex030-h2-current/`。按 [H2 新宿主回归](docs/parallel-save-hardening-live.md#ex030-current-host)核对构建时的 69 项输入、新 EXE `718e4cf2…` 及 21 个脚本；原位校验用 `python -B .local-analysis/acceptance-wave/ex030-h2-current/verify_checkout.py`，两个新审计文件按 `91b6798` 原始 LF blob 核对。只跑过一次 **offscreen** H2，原等待 0/0，修订 2→3、底层独立走线移动 20/15、嵌套 C 被拒、A 的几何与历史保持。本地桥接 64 项、仓库新增几何审计 7 项通过。保留离线槽与原失败；临时 host.obj 核对后删除 1,005,049 字节，归档 0、清理净减 1,005,049 字节（不抵扣新证据及候选）。

独立[预热计时](docs/parallel-save-hardening-live.md#ex030-uia-preload)已结算，指定 Pi 单次校准，父核 `warm-test/` 66 项文件、9 项引用、245 条 Qt 日志、两级原等待 0/0。无图无输入；移动与放弃双路分别 416.975/390.362 ms，另计预热 300.040/286.745 ms；主窗首读 1231.426 ms 已过期。两框只是单次初始焦点，不是动作成功或稳定时限。`warm2.ps1` 只认独立校准器，不能直接指向 H2。

**可见 H2 未启动，EX-030 仍受阻，无在途现场。** [菜单前景与归属](docs/parallel-save-hardening-live.md#ex030-popup-contract)不能按“Qt 对象 parent 即 Win32 owner”处理，也不能等待或强行激活来绕过。仍须核独立菜单、字段切换与值、双路 500 ms、原图实读授权及正常退场；只给一次可见 H2，新槽、单独 25 分钟预算、前 5 分钟准备硬门、末 7 分钟只收尾。移动后宿主自动请求 B，禁止手动开 B，不重跑 control/H1。旧启动器继续拒绝，严禁新旧混用。Windows 原生文件框缺可丢弃用户环境，正式 CLI 尚无同次动作禁用证据，未另开现场。

## 历史：EX-030 打开框、文档发布和启动 NET 归属

协调 Pi `01a26f65-bcec-7130-a0e0-2251b4b39b0c`，从远端 `f7f6b30` 续办，分支 `fix/ex030-publication`，旧协调会话只读，不恢复或修改。用户要求完成 EX-030，既有自主推进和单一 Pi 窗口验收操作者 `cyxbmw/gpt-6.2-sol/high` 的明确覆盖继续有效，旧时限不复用。协调证据根 `.local-analysis/acceptance-wave/ex030-publication/`。

`879d173` [补测 14 行、修复 13 个失效时序](docs/mainwindow-load-lifecycle.md#file-command-publication)，Release `build/ex030-publication/` 全量离线 26/26，重入 30/30（含初始化和清理）。四个 Qt 文件框测试入口均改用私有设置。上轮 `isolated.json` 10 项中 7 项原位未变，两份主窗源码用 Git `f7f6b30` 的 CRLF 检出字节、测试源用 LF 原 blob 复核。保留旧启动器拒绝；本轮连画布布局也已改变，旧二进制和不同批次库不可混用。

同一分支指定 Pi `01a26f73-5137-7130-a0e0-22526c8ba452`（`cyxbmw/gpt-6.2-sol/high`）单次验收已结算，协调核 [14 个新增 Windows 业务行](docs/parallel-save-hardening-live.md#ex030-publication-windows)、21 张同 SHA 实读控件图、40 项清单、实际 qwindows.dll 路径和原等待 0/0。子槽 `ex030-publication-windows/`，父核 `windows-verified.json` 和 `ex030-publication-windows-proof.json`。

同一操作者在 `a7a9d33` [启动网表面板显示期间的五行](docs/parallel-save-hardening-live.md#ex030-startup-windows)也已结算，4 个失效时序和 1 个对照通过，5 张实读图、24 项清单和原等待 0/0 已父核。子槽 `ex030-startup-windows/`，父核 `startup-verified.json`、`ex030-startup-windows-proof.json`。最终 `build/ex030-startup/` Release 全量离线 26/26，重入 35/35（含初始化、清理）。`startup.json` 冻结 QtTest `91f90698…` 和产品 `f22604ed…`；产品只构建未启动。首批 `candidate.json` 的两个变更源码按 `879d173` CRLF 复核；两批新头文件 `tests/FileDialogTestEnvironment.h` 均取 LF 原 blob，注意 Windows 检出转换。`cleanup.json` 记录两轮旧测试遗留合成夹具及暂存检查器清理，删除 2,529,859 字节，新增归档 0，清理净减 2,529,859 字节（不抵扣新增构建和证据）。

**EX-030 尚未整体验收，当前无在途现场。** [原生路径隔离条件](docs/pcb-save-as.md#windows-native-save-history)：本机尚无已证可丢弃的 Windows 配置环境，私有 HKCU 不足以隔离 Shell 最近项目。不得在宿主用户配置上试开原生文件框。正式启动作废竞争仍缺同次可核的加载状态和动作禁用，外部 H2 仍须重新冻结同批库宿主、菜单前景与字段切换、双路 500 ms、实读图与双层原等待；仅一次 H2、新槽、单独 25 分钟预算、前 5 分钟准备硬门、末 7 分钟仅收尾，移动后自动请求 B，不重跑 control/H1。

## 历史：EX-030 已修复 8 个失败场景，Windows 主窗回归通过，外部现场仍待验

本轮协调 Pi `01a26eca-9966-75b3-9cf5-46c8d62fcddb`，分支 `test/ex030-reentry-contract`。上轮协调会话只读，未恢复或修改。上次校准 Pi `01a268f8-b180-7150-9315-2b2b11fc2a19` 已结算退出。本轮独立时段唯一操作者 Pi `01a26eea-61dc-704d-96fd-e4901ab545c3`，复用分支 `Kylineyes/ex030-h2-runner-resume`，已核本次派发、模型和强度 `cyxbmw/gpt-6.2-sol/high`。旧 `review-tools-20261210` 只读，不写入或重新派发。

fix3 `task_840e389e4df4/ctx_51e288cbdd14` 已结算交付（23 项通过）。独立核验仍有 4 个时间及回执反例，协调在单独副本修订后 26 项单测及 19 个独立用例通过。两轮 Windows 本地目录争用各仅一个胜者；短命 Python 目标及持有者原等待分别 0/0、17/17。启动器另核 69 项冻结材料并拒绝五类无效启动；真实宿主未启动。[详见复核结果与实际 H2 顺序](docs/parallel-save-hardening-live.md#ex030-h2-offline-review)。

适配任务 `task_6c74b68fde81/ctx_0e0c2e8afc43` 已结算。首次四次 502 后，原会话在原预算内完成：16 项合成回归、7 份历史回执重放和 12 项清单已核；协调修订副本 25 项转场/协议测试、6 项只读窗口模拟通过。见[适配器审查](docs/parallel-save-hardening-live.md#ex030-h2-transition-review)。工具及证据位于 `.local-analysis/acceptance-wave/` 的 `h2-bridge/`、`h2_native.py`、`h2_launcher.py`（可见入口关闭）、`check_h2_event_order.py`。

独立 Qt 校准 `task_4a477c97ebe6/ctx_03b39757924f` 已结算。原 Pi 在原预算内恢复后完成。协调核 25 项清单、243 条日志：校准器原 wait 0，但首次前景检查不符，采集器退出 1，零桌面 RPC、零截图。菜单为无 owner 的独立 HWND，两个模态框均由主窗拥有。见[校准实测与限制](docs/parallel-save-hardening-live.md#ex030-qt-native-calibration)。当时协调侧适配回归为 38 项（含前述 25 项），另有窗口模拟 6 项、会话检查 4 项通过。

2026-12-13 协调在独立副本 `h2-bridge-time/` 修正快照重新计时、动作回执混作独立后验等问题，53 项离线测试通过。见[回归与新鲜度约束](docs/parallel-save-hardening-live.md#ex030-h2-snapshot-time)。仅重连不放行 H2，`h2_guarded_launcher.py` 可见入口仍关闭。

用户重连后确认原会话 2 活动。独立校准 `task_2bc767330df6/ctx_481c556d2b34` 已结算，协调核 74 项清单、245 条 Qt 日志与 9 份实读图。校准器原 wait 0、采集器 1，菜单不在前景；移动框 UIA 因 Windows PowerShell 5.1 脚本解析失败而停采。协调用同一解释器仅加 UTF-8 BOM，预检通过。见[实测时限及编码复现](docs/parallel-save-hardening-live.md#ex030-qt-foreground)。后续只用 `.local-analysis/acceptance-wave/h2-uia-precheck/bound_uia.ps1`，原脚本和旧槽只读。

同一 Pi 的 `task_f1a80ccb6d30/ctx_418de3e841af` 经过首轮工具前 502 后已在原时限内结算。父核 56 项、245 条日志、两份实读图和双层原 wait 0。绑定 UIA 证实独立移动框初始键盘焦点为 ΔX、放弃框为取消，但两路整段 1924/924 ms 都超过 500 ms。见[焦点、时限及产品差异](docs/parallel-save-hardening-live.md#ex030-qt-focus)。

同一操作者 `task_226f1ce147b3/ctx_b01e922d8508` 已结算。协调核 57 项、245 条日志、两级原 wait 0。主窗首读核完 1472.611 ms；移动框及放弃框两路确实重叠，但整段 521.257 / 577.141 ms，均过期。见[并行计时与无查询对照](docs/parallel-save-hardening-live.md#ex030-qt-timing)。无图观测不代替实读图。已停止窗口试验，无需用户继续为本轮保持桌面空闲。

用户要求完成 EX-030。独立分支 `test/ex030-reentry-contract` 的 `1ff2a62` 已修正 5 个加载/关闭动作通知反例、3 个保存/放弃重入反例；增加 `pt-mainwindow-reentry-tests`。Release `build/ex030-reentry/` 定向 14 个业务行及全量 offscreen CTest 26/26 通过。见[重入回归](docs/mainwindow-load-lifecycle.md#reentrant-publication)。协调证据 `.local-analysis/acceptance-wave/ex030-contract/`，新产品 EXE `c3c7a6c1…`，QtTest `b60b5c3c…`。旧二进制不变；旧清单的 2 个主窗源码路径现为新版本，原字节已核验并保存在 `red-sources.zip`，其余 67 项仍一致。旧启动器必须保持拒绝，不能把旧宿主与新源码混用。

`task_7796bc269a41/ctx_c6efe837adb1` 已结算。启动前操作者识别到文件框用户设置风险，协调明确禁止用户级写入和原 `b60b5c3c…` 现场启动。`7a51035` 仅为新测试目标增加 Windows 私有 HKCU 映射；此前未隔离的离线测试不能排除更新了 Qt 文件框历史。独立 `build/ex030-isolated/pt-mainwindow-reentry-tests.exe`（`84a307c6…`）定向 offscreen 和 Windows QtTest 均 16/16（含初始化、清理）。协调已核 50 项、20 图原载荷、两层原 wait 0。见[窗口证据与缺口](docs/parallel-save-hardening-live.md#ex030-reentry-windows-tests)。未留存 qwindows.dll 实际加载记录；私有 hive 及日志在子槽清单内保留，无同名进程残留。

**EX-030 尚未整体验收。** QtTest 已覆盖真实主窗内同步探测、旧确认、过期 Qt 文件框及保存点，不能替代 Windows 原生另存框或正式 CLI 自然竞争。产品修复已合入 `39f8c58`。协调在 `docs/ex030-native-modal-boundary` 核对 [Qt 6.12.0 原生阻塞循环限制](docs/pcb-save-as.md#windows-native-save-dispatch)，不能沿用测试中的 QTimer 做触发或救援。下一步先证原生框设置隔离和独立有界收尾；外部 H2 另须按修订后的主窗 ABI 冻结一致的新候选和清单，再核菜单前景、字段切换、双路 500 ms、实读图与两级原等待。仍为单操作者、仅一次 H2、新槽、单独 25 分钟预算、前 5 分钟准备硬门、预留末 7 分钟收尾。移动后宿主自动请求 B，不再手动开 B。不重跑 control/H1。

## 历史：用户要求继续，EX-030 strict runner 独立离线续办

用户明确重试后，同一Pi恢复Task `task_ac09f86f9a5e/ctx_0f333b8b06e7`已结算。协调复核`preflight-failed.json`：准备起点05:25:49 UTC、硬截止05:30:49、决定05:31:17；超门约29秒后正确拒绝启动。74项父/候选/旧槽摘要一致，旧H2 wait1，输入659字节不变；残留进程快照仅有预检Python自身，排除后无目标/holder。报告`live/modal-followup/delivery.md`，旧modal-followup路径只含预检回执，无现场动作。

阻点在driver，不是产品：不支持新modal-followup槽；action从当前前景推导HWND、无显式owner/白名单/deadline；无本场景所需holder原等待链。下一步只派离线strict runner适配与mock fail-closed测试，详见父spec`.local-analysis/acceptance-wave/spec-ex030-h2-runner.md`，子证据预定`ex030-h2-runner/`。预算25分钟，不碰旧槽/桌面/产品；Task `task_f53c467f1ac6`／Dispatch `ctx_49d160d1b6de`已续派ready，只做忽略目录离线strict runner/mock测试，尚无交付。父审通过后再决定是否新预算重开单H2现场。当前没有H2现场结果；EX-030开放，control/H1及上次偏差保持原结论。

## 历史：H2恢复预检未过，准备门阻止启动；离线修正driver后再议

## 历史阻塞：用户要求重试H2但driver准备门失败

用户在前四次502后明确说“重试一下”。协调已核原Dispatch `ctx_0f333b8b06e7`仍ready/input_accepted、live/idle，原Pi记录task消息`1750feda`后四次502、零工具调用；modal-followup新证据目录不存在。目标进程检查未能在当前shell得到可靠PowerShell筛选回执（bash转义污染，命令失败），因此**不能据此宣称已证明没有残留目标进程**；原session liveness仅为live/idle，非原wait。

已建立独立协调分支`docs/ex030-h2-retry`和本次恢复spec`.local-analysis/acceptance-wave/spec-ex030-host-h2-retry.md`。用户授权只重试H2，不重跑control/race；同一Pi `cyxbmw/gpt-6.2-sol/high`，新25分钟，前5分钟准备硬门，旧失败/旧H2/候选不覆盖。已将父spec发回原Dispatch `ctx_0f333b8b06e7`，消息`msg_deb29869ff34`；worker-show为live/working、input_accepted。尚无工具执行/准备通过/目标启动证明。原会话没有新派发或换agent。注意上一协调进程快照命令因bash展开失败，不能作为无残留证明；子须用可靠查询重新检查，准备门满足前不启动。

## 历史阻塞：H2单场景续验尚未启动，cyxbmw连续502

Task `task_ac09f86f9a5e`／Dispatch `ctx_0f333b8b06e7`仍ready/input_accepted、live/idle，未结算退出。原Pi会话在用户H2任务消息`1750feda`（15:18:46 UTC）之后连续4次cyxbmw 502至15:20:29，零工具调用；`live/modal-followup/`目录未创建。进程名快照未见ex030-host或pt-renew目标，只见检查命令本身；这是快照，不等于原wait。故本轮无准备/业务/桌面动作、无新GUI结果，不改写上一轮H2 move-timeout或准备越门记录。

已停止追加自动重试，不换模型/操作者、不新派任务、不关闭未证退出派发。父记录`.local-analysis/acceptance-wave/ex030-h2-provider-block.json`。若之后恢复，须用户明确恢复或确认服务恢复后先核原派发、现场、时限；前5分钟准备硬门和25分钟总预算从恢复新派发起重新计，超时后不自动沿用。EX-030开放，宿主H1有限日志结论保持。

## 历史结算：可见宿主部分成立，H2超时且启动准备越门

Task `task_5dd78c1d99db/ctx_fbeb1e01f65c`已结算。父实际读8张关键图，核图片摘要/读回载荷、RPC、事件链、三目标原wait及63项冻结清单。control正对照成立：A.PCB五图元/三走线，GND一网，U1-1/U1-2唯一匹配，board/net信号各1，目标wait0。race门内同一busy状态下B同步发布先于release，A watcher随后完成/销毁、排空后B clean无NET且零板/NET成功信号，目标wait0；**无B主窗后验图**，仅有控制窗状态和业务日志，故限于诊断API顺序证据，不写成看见B主窗后验或正式CLI自然竞争通过。H2最终选中自由FT (600,100)→(900,100)、宽12/附加字段42，但180秒内未提交移动；`move-timeout`发生时A仍clean、无undo，无B请求/discard/续行/C重入，目标原wait1，是验收中止而非产品失败。三位直接持有者各自原wait有记录，**相对外层bash/PowerShell启动者的原wait缺失**，不补造。

必须保留的流程偏差：可见阶段启动准备超过10分钟上限约3分48秒后仍启动三个场景；严格逐动作PID/FILETIME/前景守卫及回执未完整落盘。虽图像/RPC的目标HWND可配对，不能抵销派发准备门。父报告与只读复核在`.local-analysis/acceptance-wave/ex030-host-live-parent-checkout.md`及`ex030-host-live-parent-check.json`；未修改/重编候选、正式EXE或产品，未运行原生另存。

是否继续：不重跑control/race。已拟定单次H2续验，专补真实Move→dirty→B放弃框→一次C inspect(C)代次失效；五分钟硬准备门、单业务场景、预算25分钟并含七分钟收尾，旧场景/父产品冻结。父spec`.local-analysis/acceptance-wave/spec-ex030-host-h2-followup.md`，新槽预定`live/modal-followup/`；Task `task_ac09f86f9a5e`／Dispatch `ctx_0f333b8b06e7`已沿原操作者reopened，回执ready。若准备门不满足则只交准备失败不打开宿主。用户自主推进授权有效，EX-030仍开放。

## 历史推进：退场红绿父核通过，放行限定Windows宿主验收

Task `task_257cd2dccc52/ctx_4bd98346e41d`已交付。旧同timer无人应答与取消后截止两风险均实测复现，救援原wait1；新独立watchdog两超时正常关闭且wait1，正常放弃和旧十场景wait0。父审最小patch、红测探针与原日志，核243项历史/父/输入及ZIP全部成员、模型/源码/新EXE一致；父回执`ex030-host-shutdown-parent-check.json`。只offscreen，不当GUI通过。

新冻结宿主`review-tools-20261210/build/ex030-reentry-host/green-build/ex030-host.exe`，760832字节，SHA`251b09655960538240cb057e639aa545afcf34ca3d5c11e8458550fd2faba6ba`；当前host.cpp SHA`07f8fd0472545a11eb36c33a5f8fb471f9dab15201f4c9761d6d0acb2ead6a1e`。旧1f13宿主原EXE/ZIP/失败均保留。480秒只是健康事件循环和已知宿主框的期限规则，未知模态/卡死/未排空池不能冒称保证正常退出。

用户持续授权下，沿同Pi `cyxbmw/gpt-6.2-sol/high`和唯一操作者派限定Windows现场：正对照→H1同步B接管→H2模态代次失效，45分钟含末15分钟收尾，逐场景原wait完成才继续。父spec`.local-analysis/acceptance-wave/spec-ex030-host-live.md`，子证据`ex030-reentry-host/live/`；Task `task_5dd78c1d99db`／Dispatch `ctx_fbeb1e01f65c`已续派ready，尚无GUI结果。只新建必要严格定址可见运行器，候选与旧证据不重编不覆盖；时间不足就保留未验。仍不覆盖正式CLI作废、F3、原生另存或整个EX-030。

## 历史父审：宿主十项离线已核，退场定时器风险待红绿

Task `task_40ed92ef6226/ctx_03f5b462d3ad`已交付宿主1f132182…（757760字节）。协调完整审四个源/构建/审计脚本，独立核67项保护文件、构建源码摘要、实际模型及十场景原事件/等待，结果一致；父回执`.local-analysis/acceptance-wave/ex030-host-offline-parent-check.json`。只有offscreen，未授权可见Windows。

父审发现尚未覆盖的退场风险：tick内window.close进入dirty确认，而超时检查依赖同一QTimer；close被取消后closeBlocked又直接返回。旧offscreen自动点放弃未覆盖无人应答/取消后截止。此为待红测确认的静态风险，不改写为已发生产品缺陷。已决定同操作者先做有独立救援的短超时复现、必要的最小宿主修正及十项回归；第一版EXE/源码/失败先冻结保留，不动父产品。

协调分支`test/ex030-host-shutdown-review`，父正文`spec-ex030-host-shutdown.md`，子证据`ex030-reentry-host/shutdown-followup/`，Task `task_257cd2dccc52`／Dispatch `ctx_4bd98346e41d`已续派ready。预算25分钟含末8分钟收尾；仍Pi `cyxbmw/gpt-6.2-sol/high`、原树与唯一操作者。GUI关口保持关闭，待原退出链可核后再派现场。

## 历史：用户要求子代理实施宿主并分阶段验收

用户明确“你推进，起子agent验收”。协调实时核dev为`5db380c`且干净，原Dispatch `ctx_d17241f43a47`已settled/exited/released，宿主源/构建目录未存在，父c0d584候选大小与SHA一致。独立协调分支`test/ex030-host-acceptance`续领EX-030，先同步共享状态，再沿原Pi `cyxbmw/gpt-6.2-sol/high`、review-tools树派第一阶段实现及offscreen测试。

任务正文`.local-analysis/acceptance-wave/spec-ex030-host-offline.md`，预定子`.local-analysis/isolated-acceptance/ex030-reentry-host/`与`build/ex030-reentry-host/`。本阶段35分钟含末10分钟收尾，只写忽略目录，只读链接父同批库；H1正对照/同步接管、H2模态代次失效及错误续行/超时退出须先离线验。Task `task_40ed92ef6226`／Dispatch `ctx_03f5b462d3ad`已沿原操作者reopened，回执ready；无宿主构建/测试通过结论。

父完整审源码、库/头对应、原wait和事件链之后，才能另派45分钟真实Windows验收；用户本次已授权接续，无需重复索权。禁止自行跳关启动可见现场、重编父产品、扩8MiB试跑或降低正式EXE门槛。继承原唯一操作者、失败保护与模型覆盖；文档中的原方案“尚未派发”属于方案定稿时点，实际接续以本节和实时派发为准。

## 历史结算：运行器离线交付已父核，独立诊断宿主方案已确定

用户要求完成结算入文档并确定独立诊断宿主方案。本轮仅文档/只读审证，工作分支`docs/ex030-runner-closeout-host-plan`；产品与两份冻结候选不变，未构建或启动GUI，尚无新实现派发。原Task `task_cf1d14d6ee1d`／Dispatch `ctx_d17241f43a47`已succeeded/settled/exited、资源released，不再是服务阻塞中的活动任务。

协调完整审新适配器、测试、红绿日志及回执，独立核124项文件（101项旧现场材料）、实际模型和用户恢复事件。旧AST红测原wait1，新适配器16项模拟回归原wait0；折叠菜单open/save仍unknown，不降低正式EXE发键门槛。适配器尚未接真实桌控回调，不称实机集成通过。子按恢复后25分钟计算，但最终离线取证和报告超时，如实保留。父回执`.local-analysis/acceptance-wave/ex030-runner-fix-parent-check.json`，结论见[运行器结算](docs/parallel-save-hardening-live.md#ex030-runner-closeout)。

[独立宿主方案](docs/parallel-save-hardening-live.md#ex030-host-plan)确定先只读链接父acceptance-reason同批库，用小夹具和有界线程池排队验证H1（A+NET被同步B接管），再独立实例验证H2（放弃框内代次变化使旧确认失效）。首轮不做原生另存框，不增加8MiB/64MiB试跑，不改产品私有状态或注入正式EXE；宿主API/真实Qt窗口证据不能冒充正式CLI自然竞争。门闩仅使reader排队，不能记为reader内部进入；没有产品callback-discarded信号，不伪造日志。

下一步按方案先实现/离线验证后交协调审，再派可见Windows；准备35分钟、现场另45分钟，均保留收尾，单门/框180秒且超时业务失效。预定子证据`ex030-reentry-host/`和独立`build/ex030-reentry-host/`，尚未创建/派发。继续同Pi `cyxbmw/gpt-6.2-sol/high`及唯一操作者，用户已有自主推进授权不变；原worker树18项历史改动/输入/失败只读保留。EX-030保持开放（正式EXE取样受阻，宿主方案待实施），EX-029其它边界不外推；本轮结算按独立分支合入推送dev，不操作main或发布。

## 历史阻塞：EX-030运行器离线修正尚未执行，服务连续502

Task `task_cf1d14d6ee1d`／Dispatch `ctx_d17241f43a47`仍开放ready/input_accepted、live/idle。协调核原Pi任务消息`5cf7234b`（20:25:16 UTC）之后连续四次502，最后一次20:30:45 UTC，零工具调用，`ex030-runner-fix/`目录未创建。没有本轮代码改动、测试或GUI结果。原CLI正对照父核及取样缺陷结论保持。

执行器已连续尝试，协调不追加自动恢复、不换模型、不另开任务或操作者；派发未结算，不冒称代理进程退出。父记录`.local-analysis/acceptance-wave/ex030-runner-fix-provider-block.json`。后续须先核服务恢复或用户新恢复指示、原任务状态及原25分钟预算；超时后明确新时段，不静默沿用。旧候选/输入/原失败保持冻结，EX-030受阻。

## 历史结算：EX-030 CLI正对照通过，竞争未命中，运行器定向修正

Task `task_fd1bc12599dd`／Dispatch `ctx_92a01db8f567`已succeeded/settled交付；这表示完成尝试与报告，不等于竞争通过。原Pi记录19:55:14 UTC用户消息`61c3e56b`“继续”后沿原模型/预算恢复；此前协调停止自动重试的快照保留为历史。c0d584正式EXE小号CLI+NET真实显示GND、两唯一焊盘映射、五图元三线及clean。竞争实例在首次capture.windows之前漏绑SLOT，误读旧退出槽并中止；没有关板/B动作，随后仅A稳定终态，启动作废及旧回调仍未验。

协调已实际读四关键图，独立核143项来源/候选/原件与挂载、6图摘要及4指定模型实读载荷，两目标和直接持有者原wait0且串行；最外层原父wait仍缺。父只读脚本/回执`.local-analysis/acceptance-wave/audit_ex030_cli.py`、`ex030-cli-parent-check.json`，子交付`ex030-cli-live/delivery.md`。新结论见[CLI定向尝试](docs/parallel-save-hardening-live.md#ex030-cli-live-result)。未改产品/候选/旧失败，未写PCB输出。

下一步仅离线修验收运行器：首次身份检查前显式绑定当前槽，模拟测试复现旧错并核错误身份/未知状态零输入；检查折叠菜单下open/save是否能通过现成只读接口观察，缺失必须unknown。当前主窗取样没有菜单子项，不能仅修绑定就盲开第二轮。保持同Pi `cyxbmw/gpt-6.2-sol/high`、review-tools历史改动、冻结候选和唯一操作者；本阶段不启动GUI。协调分支`test/ex030-cli-live-followup`，父任务正文`spec-ex030-runner-fix.md`、子证据`ex030-runner-fix/`；Task `task_cf1d14d6ee1d`／Dispatch `ctx_d17241f43a47`已续派ready，尚无交付。若无隐藏状态能力，下一阶段再审公开API诊断宿主，证据等级分开，不冒称正式EXE重入通过。

## 历史阻塞：EX-030 现场尚未开始，模型服务连续502

Task `task_fd1bc12599dd`／Dispatch `ctx_92a01db8f567`仍开放，实时状态ready/input_accepted、live/idle，不是已结算失败或已退出。协调只读核原Pi任务消息`778624b9`之后记录：2026-12-10 19:50:21至19:54:16 UTC连续四次cyxbmw 502，零工具调用。本轮`ex030-cli-live/`证据目录未创建，定点进程枚举未见PT Renew或匹配的持有者；这是快照，不补造原wait。

由于执行器已经连续尝试，协调停止追加自动恢复消息，未新开操作者、未更换`cyxbmw/gpt-6.2-sol/high`，也未关闭/放弃原派发。不存在本轮GUI结果。下次须先核服务恢复或用户新的恢复指示、原派发和现场状态，再决定接续；保留原35分钟预算起点及失败，不在超时后静默沿用旧期限。父只读记录`.local-analysis/acceptance-wave/ex030-cli-provider-block.json`。EX-030保持受阻，上一方案结论和冻结候选仍有效。

## 历史：EX-030 正式EXE加载作废定向现场已派发

方案Task `task_14d7f0353d4b/ctx_e1ac3fb5054e`已交付。协调完整审源码与相关测试，独立重算13父文件和9旧材料摘要零不符、原模型/推理事件匹配；方案结论见[真实重入触发与证据边界](docs/parallel-save-hardening-live.md#ex030-reentry-plan)。本阶段无构建或GUI结果，不能称重入验证通过。

已沿同Pi及`cyxbmw/gpt-6.2-sol/high`续派Task `task_fd1bc12599dd`／Dispatch `ctx_92a01db8f567`，回执ready：只用冻结c0d584正式EXE，先小板CLI+NET正对照，再8MiB合成A+NET加载中关板并打开B。总35分钟含末12分钟读图/退出/报告，最多两次有据尝试；若加载已结束则记未命中，busy取样和按键之间的竞争不可排除则只记有限序列，不用B无NET代替旧watcher完成证据。不扩64MiB，不重跑F3/保存/原软件，不构建诊断宿主或修改产品。

任务正文`.local-analysis/acceptance-wave/spec-ex030-cli-live.md`，子证据`.local-analysis/isolated-acceptance/ex030-cli-live/`。所有候选及旧证据冻结，父不操作桌面；用户既有自主推进授权持续有效。精确同步替换/确认框/原生另存交错留后续宿主范围，Windows原生框内QTimer派发需另核，不能从Qt非原生框外推。尚无本轮现场结果。

## 历史：EX-030 有界重入方案核查

新协调`3bc245e1-9d3f-4c01-984e-796758cf8c16`已核实时Git，接手基线本地/远端dev均为`c3db26c`且工作区干净；旧协调会话与用户给定快照只读，不恢复或修改。原最近Dispatch `ctx_5cbb2fdaa979`为succeeded/settled/exited；已通过run-use接管既有`run_91cd335867db`，其旧objective只是历史名称。

已在独立`test/ex030-reentry-plan`领取[EX-030](docs/exploration-backlog.md#ex-030)，先同步共享领取后续派原Pi操作者做最多20分钟方案核查，最后5分钟交付。继续用户既有自主推进授权及`cyxbmw/gpt-6.2-sol/high`具体模型覆盖，现场仍唯一操作者；无需重复人工F3。本阶段不启动GUI、不改产品，先明确普通EXE与公开API诊断宿主分别可证明的加载/模态时序、直接观察判据和有界收尾，审方案后再安排现场。

父`build/acceptance-reason/pt-renew.exe`已实时重算为696832字节、SHA`c0d584921e52ed758b8fcb4b72132d67d3a36d82ab5de9b5dcc30e62d21901ae`。父新旧候选和冻结证据均只读；review-tools树18项历史修改/未跟踪保留，不清理或覆盖。任务正文`.local-analysis/acceptance-wave/spec-ex030-reentry-plan.md`，新子证据`.local-analysis/isolated-acceptance/ex030-reentry-plan/`；Task `task_14d7f0353d4b`／Dispatch `ctx_e1ac3fb5054e`已沿原操作者reopened，回执ready；尚无新方案交付或GUI结果。EX-029其它F3/LIB及EX-030尚未闭环，旧最外层原父wait缺口不补造。


## 当前结算：固定可见理由修复及新候选真实GUI已父核

Task `task_b257ebba75dd`／Dispatch `ctx_5cbb2fdaa979`已交付，协调独立核79图摘要、25指定模型图片载荷及九关键图，候选/输入/原件/旧证据保护通过。c0d584父候选的四负例完整可见理由、信息正文滚动后提示固定、适用切换/失败保留/清板、LIB前景Ctrl+Y不消费后台redo及返回后redo/undo/正式入口恢复通过，见[新候选验收](docs/track-placement-live-verification.md#visible-reason-live-result)。目标1960与直接持有者15736原wait0，最外层原父wait仍缺。沿同Pi cyxbmw/gpt-6.2-sol/high、原预算恢复502，现场已退出，当前无新派任务。

父候选`build/acceptance-reason/pt-renew.exe`，696832字节，SHA`c0d584921e52ed758b8fcb4b72132d67d3a36d82ab5de9b5dcc30e62d21901ae`；旧6f2c目录和已验材料保留。父25/25及QtTest28、17依赖对象实际重编已核。父回执`.local-analysis/acceptance-wave/ex029-reason-live-parent-check.json`。实现与结论在独立`feat/ex029-visible-reason`提交后合入推送dev，最终提交号以实时Git为准；不操作main或发行。

用户继续授权自主推进，无需重做人工F3。下一重点是EX-030加载中重入的有界可观察触发方案；其它F3上下文/LIB未测命令及最外层wait缺口保留，不将旧版本人工结果冒认新版本全矩阵。EX-029尚不删项，原不适用提示及redo/返回缺口已由本轮补齐。

## 历史：父集成离线通过，等待新候选GUI

修复Task `task_5be817c5c359`／Dispatch `ctx_417ae4fdadb4`已交三文件增量，父审并应用到独立`feat/ex029-visible-reason`，未提交/合并实现。补丁SHA`0c4c7cca86ff090d14ea6d77b6da77a09939a9e0b2eb221af516afacf9bf545e`；产品两文件原始字节一致，测试按行尾归一一致。标签独立、纯文本、折行、无焦点，复用现有拒绝理由，仅文本变化更新，不放宽门或重建完整摘要。

子先红21项缺标签失败，修后28项QtTest、定向6/6、全量25/25通过。父独立新目录`build/acceptance-reason`完整构建、全量25/25、QtTest28通过，17个MainWindow.h依赖对象逐项实际重编；首个父统计误将autogen源/timestamp也计为对象，原脚本wait1保留，后续只读按.obj口径核验通过，未重跑构建掩盖。父回执`.local-analysis/acceptance-wave/ex029-reason-parent-verified.json`。

新父候选696832字节，SHA`c0d584921e52ed758b8fcb4b72132d67d3a36d82ab5de9b5dcc30e62d21901ae`，与子7df8候选分开；旧`build/acceptance-fixed`的6f2c候选原样保留。本轮真实GUI将只使用父c0d584候选，期间两个父构建均冻结。继续同Pi cyxbmw/gpt-6.2-sol/high及唯一操作者，定向核四负例实际可见原因、适用切换、LIB返回入口和redo可用隔离；尚无新候选现场通过结论。不重跑旧保存或要求用户再验F3。

## 历史：上下文补验父核与最小修复决定

Task `task_8708f0e11264`／Dispatch `ctx_4cc50cb5d5f3`已交付。父核61图摘要、15指定模型实际读图、六关键图及保护/原wait；四负例禁用成立但菜单键盘路径没有可见中文理由，LIB五键仅在undo可用状态隔离通过，返回主板再激活及redo可用状态未验。详见[上下文补验](docs/track-placement-live-verification.md#context-followup-result)。目标/直接持有者原wait0；退出按时，索引及报告超硬截止如实保留。

协调决定复用拒绝字符串，在原输入信息面板顶部增加独立可见状态，不放宽门、不重新解析、不在每次焦点变化重建完整信息文本。先补失败回归，再实现；仅MainWindow.cpp/.h及ProductTrackCreationTests.cpp。保持父6f2c与所有旧证据只读，另用独立构建输出验证修复候选。沿同Pi cyxbmw/gpt-6.2-sol/high及唯一操作者，现阶段只有离线实现，不授权热改父EXE或同时开启GUI。用户已授权自主推进，无需再请求人工重复F3。当前协调分支test/ex029-context-followup，后续修复接续编号尚未建立。

## 历史：人工现场收尾与上下文补验领取

用户明确不再测试，授权代理关闭并自主推进。协调通过原生取消和关闭按钮退出PID17956，原hold.py的exit.json确认相同FILETIME及original_wait=0；输入MIXED摘要保持，进程枚举无目标17956/持有者7380。只取得目标原wait，持有者自身没有原父wait，不补造。关闭原始回执在父`.local-analysis/acceptance-wave/manual-f3-*.json`，子原exit.json保留。控制权已交还代理，不再等待用户操作。

在`test/ex029-context-followup`续领EX-029，沿同一Pi cyxbmw/gpt-6.2-sol/high、唯一操作者，先验证无板/LF/extra42/NETDEF的中文禁用原因是否真实可见及LIB焦点隔离；派发编号尚未建立。证据预定子树`.local-analysis/isolated-acceptance/ex029-context-followup/`。固定6f2c候选不重编、不热改；先取得缺陷实证，再另行实现。F3核心人工结果不重复，无需用户再次协助；其它F3上下文如工具仍拒绝则保留边界。EX-030真实加载中重入下一阶段另定有界方案，本次不冒领或外推。

## 历史：人工反馈时窗口仍属用户

用户要求启动F3环境，协调核固定6f2c候选并用既有hold.py启动普通隔离MIXED副本；用户确认画布F3打开宽12/铜层空参数框、铜层文本焦点再次F3不重复弹框。按[人工F3结论](docs/track-placement-live-verification.md#manual-f3-result)记用户实测通过，不冒称自动桌控或截图父核。

现场在review-tools树`.local-analysis/isolated-acceptance/ex029-manual-f3/`，PID17956／FILETIME134413930336785902／主窗HWND198410，直接持有者7380。反馈核验时exit.json尚无；禁止另开自动操作者抢焦点或擅自关闭。等待用户结束测试/交还控制后再核原退出回执和输入摘要，不补造等待结果。未重编或改产品，主安装和旧冻结证据不动。

本轮在独立`docs/ex029-manual-f3`记录后按规范合入推送dev，最终提交号以Git为准。EX-029剩余完整禁用原因、LIB全入口和其它F3上下文，EX-030加载中重入仍开放。下方“F3未验/工具受阻”是此前自动现场边界，本次仅有限人工补齐。

## 当前结算：EX-029 输入与可见交互补验已父核

Task `task_b776c84e6fa3`／Dispatch `ctx_67cc540caa08`已交付并完成协调只读核验。沿同一Pi `01a25dd9-a6bb-730f-bd0f-97912d8b8790`、`cyxbmw/gpt-6.2-sol/high`和唯一操作者；502记录保留，恢复后没有更换模型或重复启动。当前没有新派现场。

固定6f2c候选在真实Windows窗口通过小写`p→t`打开正式参数框、铜层字段IME预编辑`ni`→Space提交“你”、完整可见预览与取消、活动预览经文件菜单成功换到N且不残留。旧大写P也走press-key，不是type-text；其修饰/焦点根因仍未知，不将本轮小写正例改写为旧失败通过。限定结论见[输入与预览补验](docs/track-placement-live-verification.md#input-followup-result)。F3工具受阻、完整中文禁用原因、LIB全入口、加载中重入和最外层原父wait仍缺，EX-029开放，EX-030不据此关闭。

父核14项候选/相关文件、99原件、10+8旧挂载、2207前轮证据和两普通输入副本摘要一致；59图摘要与20指定模型实读载荷通过，协调实际看八关键图。目标与直接持有者原wait0。父回执`.local-analysis/acceptance-wave/ex029-input-followup-parent-check.json`，子证据`.local-analysis/isolated-acceptance/ex029-input-followup/`。没有改产品、重编、新板输出或DOSBox重跑；父EXE仍696320字节、SHA`6f2c3351371712aed6232d893ed3a141c29fb77c80b509ed8cebab31454a4313`。三个源文件的Git CRLF工作树变化已在子报告单列，父按本轮实际字节核定，未改换行。删除/归档/净释放均0。

此次仅在`test/ex029-input-followup`更新文档并按规范合入dev；实际提交/推送以实时Git为准。下一步定向补完整禁用原因和LIB入口；F3等待支持的真实输入方式，不绕过工具门；加载中重入须另定可观察触发方案，不以最终静态界面代替。原用户授权、模型覆盖、原件保护和单操作者约束继续有效。

## Git 结算：作者已配置，成果已通过 SSH 推送 dev

用户确认已将本机公钥添加到GitHub。实际SSH失败源于本机缺少`known_hosts`，不是必须进行GCM登录；GCM仅属于此前HTTPS尝试。通过官方HTTPS接口`https://api.github.com/meta`核对扫描到的GitHub Ed25519主机公钥及指纹`SHA256:+DiY3wvvV6TuJJhbpZisF/zLDA0zPMSvHdkr4UvCOqU`完全一致后，追加本机主机记录，保持严格主机校验，未读取或修改私钥。SSH实际返回`Hi Kylineyes! You've successfully authenticated`。

随后普通`git push origin dev:dev`成功，远端由`7ba93d7`推进至`e146c5e00b919a903d98ded358963aa12c36b7aa`；`git ls-remote`与本地dev核对完全一致。原四个待推提交已同步，本节更新另在独立文档分支提交并按规范合入dev，最终提交号以实时Git为准。保留SSH origin，未改全局代理、未关闭校验、未强推、未操作main或发行。下方认证/推送失败为历史记录，不再是当前阻塞。

### 历史：本地提交完成、远端认证尚未恢复

用户明确要求使用`Kylineyes <zero-67@hotmail.com>`并提交；本仓库本地`user.name`/`user.email`已设置，提交作者及提交者读回一致，未改全局配置。成果提交`ad64cb2`（43文件），在独立`chore/project-review-20261210`产生；本地dev通过no-ff合并为`f17d6d4`。本节是随后文档结算，最终本地dev提交号以实时Git为准。没有操作main、标签或发行。

普通`git push origin dev`因SSH `Host key verification failed`退出128；未绕过主机校验或改remote。随后同仓HTTPS普通推送60秒超时，再一次禁止交互凭据的推送30秒超时；两次后均核无残留git/ssh/credential进程、HTTPS远端dev仍为`7ba93d733a178ff55b4f7b415a0714a3989ca27e`，不能称远端已同步。停止重试，待用户恢复远端写入认证/连接；不请求用户在聊天发送密钥或令牌。下方“作者未配置／未提交”均为此前历史。

提交前再次运行JS合成17/17、文档171篇/1507链接/40开放事项零错误和diff检查；产品代码及候选未变，沿用父25/25、真实增量8/8及6f2c限定GUI证据，不重复无变化现场。原软件、安装介质、构建、截图、`.local-analysis`与会话证据均不纳提交。EX-009/029仍有已记录剩余范围，提交不等同事项关闭或发布通过。

## 当前结算：EX-029 菜单主流程与双重重开已父核，剩余键盘/IME等未闭环

Task `task_2ce0bd68efa6`／Dispatch `ctx_274c5342c580`已worker_done，当前没有新派现场。受验父EXE仍为696320字节／`6f2c3351371712aed6232d893ed3a141c29fb77c80b509ed8cebab31454a4313`，真实Windows菜单12mil顶/底层、参数拒绝与取消、整数取点、撤销重做、普通原生另存/防覆盖、保存点及产品新实例重开通过。随后固定AUTOTRAX独立重开本次正式输出UISING/UIBOTH，文件名、1/2计数、原线保持与新底层、Top/Bottom Layer/Width12通过；精确端点由文件证据，不冒称原软件属性框显示。

父独立核UISING52字节与原生N逐字节相同（2ee6741f…），UIBOTH84字节仅ENDPCB前增加预期32字节底层FT（02a94fcd…）。核14项来源/候选摘要、399原图摘要、77指定模型实读回执、六目标及六直接持有者原wait0、精确身份和串行时序，实际看九张关键图。原件99项、7输入/2上下文输入/旧新挂载摘要不变；最外层原父wait仍缺。父回执`.local-analysis/acceptance-wave/ex029-live-parent-check.json`，子`.local-analysis/isolated-acceptance/ex029-live/delivery.md`，正文结论见[正式主流程](docs/track-placement-live-verification.md#restricted-product-live-result)。

**保留失败和未验：** F3被Orca拒绝Unsupported key，未送达；P输入RPC成功但没有旧式菜单，是否进入Qt快捷键未知，不能把鼠标入口当P→T。真实系统IME、加载中重入、活动预览直接成功换板、部分中文禁用原因/LIB全入口、预览轮廓仍未全面证到。早期原生另存取消/焦点误操作生成本轮独立PT.pcb，保留原文件/动作，不当正式输出；后续明确Escape取消后的dirty证据独立通过。没有重跑无效键或绕过门。EX-029保留受阻，EX-009较广格式/真实板缺口也不删；不宣称全48发布通过。

实现与UTF-8构建环境小补丁已在协调独立分支，父全量25/25、头文件真实增量8/8保持；旧18/25及无英文资源失败保留。此轮只删12空scratch目录，文件删除/归档/净释放均0；约24MB必要现场证据保留。不重复运行已验UISING/UIBOTH。下一步仅定向解决键盘输入送达/IME与可见提示等剩余矩阵，先提出可观测方案，不为缺口开启无限诊断或重做整轮保存；后续继续同Pi cyxbmw/gpt-6.2-sol/high和唯一操作者，已有用户授权有效。Git作者仍未配置，未提交、合并、推送或发布，main不动。

## 历史现场派发：EX-029 父构建已恢复，6f2c 候选正式GUI已派发

UTF-8修复Task `task_517144c977c0`已worker_done succeeded。协调审环境小补丁并精确集成父`scripts/Enter-QtEnv.ps1`（SHA5fc12a7d…），核原JUnit为7/7、25/25、8/8零失败/跳过，16对象真实增量编译行及九产品文件当前SHA一致。双Win32控制台代码页65001使CMake自动识别实际中文prefix，16/16依赖含MainWindow.h；头文件仅mtime变化、字节未变。上一英文资源failed、18/25父崩溃和探针分隔符误判均保持历史。复用构建须在独立终端通过Enter-QtEnv的BuildAction包住configure/build，不回退旧仅输出UTF-8方式；详见[环境修复](docs/qt-development.md#ex029-incremental-dependency)。

最终父`build/acceptance-fixed/pt-renew.exe`为696320字节，SHA `6f2c3351371712aed6232d893ed3a141c29fb77c80b509ed8cebab31454a4313`，已由协调实时重算。**现场期间不重编、不覆盖此EXE/库。** 原失败f979、旧d744及子98f0均不作当前候选。环境脚本集成不改变产品源码或候选字节，不为此重跑无变化构建。

已沿同一Pi／`cyxbmw/gpt-6.2-sol/high`／review-tools唯一操作者派正式GUI Task `task_2ce0bd68efa6`／Dispatch `ctx_274c5342c580`，回执ready，尚无现场结果。75分钟含最后10分钟收尾：A菜单顶层12mil真实提交、取消/防覆盖/Windows另存UISING、保存点及产品独立重开；B底层与原线保持、F3/P→T实际送达边界、UIBOTH另存后产品重开，再固定AUTOTRAX独立重开本次正式产品两新输出，核1/2计数和层宽；C不适用LF/extra42/NETDEF/无板/库及取消；D文本焦点和可实际观测的IME。工具拒绝与未命中分别留未验，不以QtTest或harness替代。原件/旧证据只读，唯一操作者、普通副本、原wait/清理要求不变，不重复索同范围授权。

正文/回执`.local-analysis/acceptance-wave/spec-ex029-live.md`、`ex029-live-dispatch.json`；子证据`.local-analysis/isolated-acceptance/ex029-live/`。当前没有正式GUI通过结论，EX-029保留；EX-009较广格式/真实板缺口保持。Git作者未配置、未提交/合并/推送。构建清理51MB随后重建不算净释放；小探针清理与24599字节归档详见子utf8-closeout，旧失败材料不删。

## 历史续段：英文诊断不可用，改验 UTF-8 中文依赖前缀

构建修复Task `task_59020758b484`已按failed结算：真实cl在VSLANG1033/2052下均输出完全相同的UTF-8中文，安装诊断目录仅2052；单设1033的小补丁不能称解决，未纳父源码。原失败36项已冻结校验，父缓存/对象/EXE未改，失败候选为696320字节／`f979783492b9259b98d49f1cb78fa046288d48725d2cdfc290f8280f489bbb03`。报告在review-tools树`.local-analysis/isolated-acceptance/ex029-build-repair/delivery.md`，外部英文包安装并非当前必要前置。

协调明确撤销自己此前“必须ASCII”的技术约束，不向用户重复索本地修复权。已只读核本机CMakeDetermineCompilerId.cmake第1418–1443行实际以`ENCODING AUTO`解码showIncludes；原UTF-8按GBK解码恰与缓存乱码相同。沿同Pi/唯一实现者派发新Task `task_517144c977c0`／Dispatch `ctx_484bad5f18af`，回执ready：先在专属进程小工程核UTF-8原字节、真实console code page与CMake/Ninja一致，再修同一父build检测缓存、clean rebuild、原失败7组/全量25组及MainWindow.h仅mtime的真实增量复验。最多两种有据变体，禁止改全局代码页、安装器、CMake模块或仅手改rules.ninja。父build继续由该worker独占，协调不得同时构建。

正文/回执`.local-analysis/acceptance-wave/spec-ex029-build-utf8.md`、`ex029-build-utf8-dispatch.json`。上一失败和未执行项保持；本轮尚无前缀恢复/父测试/GUI通过结论，仍禁止发失败候选进入GUI。产品九文件、Git作者缺失和未提交状态不变。

## 历史阻塞：EX-029 已集成，父增量构建依赖失效待修复

EX-029离线Task `task_743bc27ef6b7`已worker_done；协调完整审新增策略、MainWindow diff和专项，核九文件父基线及delta SHA `98db1f0e4aed01ef06d631fe1cfbbcefcfdd69f83527735ab97fece532fa0047`，集成后九文件逐字节与子树一致。代码已开启全局入口，但按纯FT/规范CRLF/七字段extra1/12mil顶底层受限，不代表真实GUI验收完成。子构建定向6/6、全量25/25，父首次增量配置/构建0，CTest仅18/25、exit8（六SegFault、一异常状态值）；绝不将子树结果当父通过，不启动当前父EXE作GUI。

已核父Ninja/CMake的showIncludes prefix为乱码，而cl输出中文前缀；WritingTests对象deps0。MainWindow.h成员布局变化后main.cpp和多个旧测试TU未编译，只重链，ABI不一致是有证原因候选。当前派发同一Pi／`cyxbmw/gpt-6.2-sol/high`构建修复Task `task_59020758b484`／Dispatch `ctx_2ecdf52d9709`，回执ready。**该worker本轮独占父build/acceptance-fixed及ex029-build-repair*证据，协调不得同时构建。** 跟踪环境脚本只许在子树改，父审再集成；固定当前进程VSLANG=1033、重新检测旧编译器缓存、完整重编、复验原失败组/全量，并以MainWindow.h内容不变的mtime触碰验证真实增量依赖。无需下载/更换编译器或修改产品测试避错。

父当前构建已不是d744冻结候选；旧EXE和22份QtTest/LastTest共24项已压缩到`.local-analysis/acceptance-wave/ex029-before.zip`且读回摘要核对，第一次路径反斜杠读回失败保留。首次git apply造成3新增文件换行变化，已恢复子原LF并核九文件完全一致。没有运行可见GUI/原软件；原安装/冻结现场不改。原构建首失败日志为`ex029-integrated-*`，任务正文/回执为`spec-ex029-build-repair.md`、`ex029-build-repair-dispatch.json`，子报告在`.local-analysis/isolated-acceptance/ex029-product/delivery.md`。

下一步收到修复后核父25组与增量依赖实证、集成环境脚本，冻结新EXE SHA，再沿同一唯一操作者派正式产品GUI及其新输出原软件重开；已有用户授权继续有效，不重复索权。EX-009整体未删、EX-029未结，Git作者缺失/未提交推送保持。技术结论见[受限候选](docs/track-placement-ui.md#restricted-product-candidate)、[构建依赖阻塞](docs/qt-development.md#ex029-incremental-dependency)。

## 历史派发：EX-009 简单新增已父核，EX-029 离线实现已派发

Task `task_4d50c79c878b`已worker_done，父独立核验通过：[简单新增输出结论](docs/pcb-legacy-native-verification.md#created-output-result)。MainWindow显式链的SINGLE与原生N.PCB逐字节相同（52字节／2ee6741f…）；MIXED为116字节／a8752c9a…，原线字节保持并新增顶/底层各12mil。原软件独立实例Status为SINGLE/N/MIXED的1/1/3线，其余七计数0，两新增线属性为Top/Bottom Layer、Width12。父完整读harness，核16源码/构建摘要、125图摘要及25指定模型实读图回执，实际看六张关键图，四目标和四直接持有者原wait0与串行身份匹配；原件99项/旧挂载8项/新挂载10项保持。外层原父wait缺口不补造，首次底层选择停点保留。

EX-009只结上述新增子范围及既有合成移动删除；真实板/其它格式仍保留在原事项，未删除EX-009或宣称通用兼容。子清理177265字节对象与26空目录，归档0，同盘移动EXE不算释放，未扣新增证据。父回执`.local-analysis/acceptance-wave/ex009-created-parent-check.json`，子交付在review-tools树`.local-analysis/isolated-acceptance/ex009-created/delivery.md`。

已沿同一Pi／`cyxbmw/gpt-6.2-sol/high`／review-tools独立分支派发EX-029实现Task `task_743bc27ef6b7`／Dispatch `ctx_2c64f272b09e`，回执ready。先同步协调八文件修复基线，再在子树实施受限策略与统一正式入口：只支持规范PCB FILE 4/纯FT/全CRLF末尾CRLF/七字段extra1、12mil顶底层，拒绝NETDEF、其它图元/宽度、六字段、LF/混合换行/EOF/空白变体的正式新增。没有Created的旧另存不受影响；底层默认writer仍拒绝Created，由主窗适用性检查后调用显式writer。保留所有身份、路径/覆盖、文件框代次保护；源策略按原文档身份缓存，避免每次焦点更新解析大文件。

本阶段只离线/offscreen，不启动真实窗口；父审差异、集成与构建后，再交唯一操作者做正式产品GUI及新输出原软件重开，不把内部harness替代正式入口。父`build/acceptance-fixed`仍冻结，子构建独占`build/ex029-product`。正文/回执`.local-analysis/acceptance-wave/spec-ex029-product.md`、`ex029-product-dispatch.json`，子证据`.local-analysis/isolated-acceptance/ex029-product/`。当前没有EX-029实现/测试/GUI已通过结论，Git身份/未提交推送状态不变。

## 历史派发：EX-009 新增输出已派发，EX-029 按证据接入

用户本轮明确“推进ex-009和ex-029”。协调已正常HTTPS fetch核远端dev仍为7ba93d7，检查其两项领取为旧受阻/未领取，延续本地已有主线。Git作者缺失保持，未配置身份、提交、合并或推送；本地领取尚未同步共享dev，不能声称已远端登记。

新协调`4a0f4aec-f56f-47fb-8cec-d620c351b7db`通过run-use接续`run_91cd335867db`（其旧objective仅为历史名）。原生单线操作者上轮Dispatch已settled/exited，本轮沿原Pi/独立review-tools树follow-up重开为Task `task_4d50c79c878b`／Dispatch `ctx_52a4e2c28a6a`，回执ready。继续显式指定`cyxbmw/gpt-6.2-sol/high`，实际会话事件由操作者在本轮先核；不新建并行桌面操作者。

EX-009计划：只读复用父`build/acceptance-fixed`当前库与头文件，由轻量内部harness调用真实MainWindow放置/显式另存API，生成七字段extra=1/CRLF的SINGLE（与原生N.PCB逐字节对照）和MIXED（保留原线，增加顶/底层各一段12mil）合成输出；严格解析和独立字节验证通过后，由固定AUTOTRAX1.57独立串行重开，核文件名、计数、几何、属性、原件保护与原wait。该harness不是正式用户入口。60分钟含最后5分钟收尾，旧原图/输入/失败保持，普通副本隔离，禁止手写输出冒充writer。

EX-029由协调接续：已核唯一CommandCatalog能力门及MainWindow::saveAsFile/显式保存/陈旧文件框保护；先等EX-009可支持范围，随后复用既有控制器、writer、统一动作接入默认策略并做正式产品GUI矩阵，不把诊断API或Qt自重开当正式新增验收。当前未改产品代码或能力门，NETDEF、覆盖保存和DRC边界不变。

任务正文/派发回执在`.local-analysis/acceptance-wave/spec-ex009-created.md`及`ex009-created-dispatch.json`，子证据在review-tools树`.local-analysis/isolated-acceptance/ex009-created/`。本轮结果尚未交付，收到worker报告后协调独立审证再推进EX-029，不提前宣布两项完成。

## 当前接手：修正版真实验收接续与 REA skill 已加载

用户要求接手“继续推进修正版真实验收”会话并确认REA skill。新协调Orca会话`4a0f4aec-f56f-47fb-8cec-d620c351b7db`已核实时Git：仍在独立分支`chore/project-review-20261210`，HEAD为`7ba93d7`，既有源码、测试及文档修改均保留未提交；Git作者仍未配置。原协调`b7af1feb-8a3f-4fa9-9a99-0cf987fc4a9d`实时列表为done，已只读核其最近会话记录（接口limited=true，不称完整历史已读），不恢复旧现场GO或旧时限。

本会话已完整读取`reverse-engineer-anything/SKILL.md`版本63，且工具发现实际返回`mcp__rea__binary_session`及调用schema，故“需重载以发现技能/工具”的上一会话停点已解除；尚未执行REA引擎分析，不将工具可发现写成真实反编译或动态插桩通过。未重新安装或修改REA配置。

接手独立重算`build/acceptance-fixed/pt-renew.exe`的SHA与下方固定候选d74401f7一致；review-tools树原生`native-left-roundtrip/mounted/N.PCB`仍为52字节、SHA 2ee6741f，与冻结结论一致。已读工程审查、原生单线结论、EX-009/029及父核回执，未重跑真实GUI或修改冻结证据。下一步优先补EX-009产品新增输出的原软件重开，再按证据决定EX-029默认策略与正式入口；修正版真实竞争时序仍是独立未闭环范围，不能宣称全48项复验通过。

沿用用户已明确的本机隔离验收及控制授权；后续子任务仍为Pi／`cyxbmw/gpt-6.2-sol`／`high`，实际模型须核验，单一现场操作者优先复用已有会话/工作树。不重复索取相同授权，不按项目旧默认替换模型；正式新增、覆盖保存、NETDEF和DRC能力门保持不变。本次仅接手核验，无新派发或桌面输入。

## 最新环境变更：REA 7.1.0 已安装并接入 Pi

用户要求安装`https://github.com/morluto/rea`。已从官方npm包全局安装`rea-agents@7.1.0`，命令`rea --version`返回7.1.0；安装目录`C:/Users/rikideng/scoop/persist/nodejs-lts/bin/node_modules/rea-agents`。官方`setup --client pi --yes`注册用户级`C:/Users/rikideng/.pi/agent/mcp.json`，并安装`C:/Users/rikideng/.agents/skills/reverse-engineer-anything`；未配置其它客户端。用户Pi原settings中的`-builtin:mcp`已移除以启用连接，原设置备份为同目录`settings.json.before-rea-mcp.bak`。

复用已有Ghidra12.2，补装其要求的Adoptium Temurin JDK25.0.5.1（Scoop java/temurin25-jdk，官方GitHub包，SHA-256校验通过），REA注册显式记录JAVA_HOME和GHIDRA_INSTALL_DIR，避免当前Orca继承旧环境。`pi mcp list`实连成功、285工具，`rea doctor --client pi --provider ghidra --skill --json`退出0、healthy=true；environment_healthy=false来自范围外未配置/不支持的可选引擎及其它客户端，不代表选定范围失败。未运行真实反编译样本；Frida可选安装脚本被npm默认跳过，未声称动态插桩就绪。

当前聊天需重载或重启以发现新MCP工具及技能；独立CLI验证不等于本轮模型工具表已刷新。安装与依赖进程已结束。首次npm命令时限中断及PowerShell5脚本失败记录保留，随后npm完整安装和PowerShell7安装JDK成功；保留标准包缓存供复用，没有复制源码仓库或污染产品源码。证据在`.local-analysis/acceptance-wave/rea-*`，主要为`rea-setup-java.json`、`rea-doctor-final.json`、`rea-pi-mcp-check.txt`。下方原生验收结算仍有效，安装不改变产品能力门或原件保护。

## 当前结算：原生单线保存重开通过，原 EX-007 完成

Task `task_c6e2d1cb44c6`／Dispatch `ctx_695d2909cf78`已worker_done，当前没有活动现场或等待中的任务。固定AUTOTRAX1.57在隔离空板放置顶层12mil单线(1000,1000)→(1000,1025)，通过完整mapper的Left→n、Right→Enter输入基名N并正常确认，原软件实际写出N.PCB。保存实例退出后由独立实例重开，Status为N.PCB/Tracks1，其余七计数0，属性为Top Layer/Width12。

原生文件52字节，SHA `2ee6741f131ac22042c32b9806d3c74d464c0091cd115591ba9c624f76b1bb85`，内容为PCB FILE 4、FT、`1000 1000 1000 1025 12 1 1`、ENDPCB四行，全部CRLF、末尾CRLF、无DOS EOF。协调独立逐字节/摘要核验，核保存与重开后相等、仅新增N.PCB、七输入不变、原件99项/旧挂载7项一致、29张实读索引图SHA，实际读四张关键图及六份目标/持有者原wait0；最外层宿主自身原父wait缺口保持。父回执`.local-analysis/acceptance-wave/native-left-parent-check.json`，原文件在review-tools树`.local-analysis/isolated-acceptance/native-left-roundtrip/mounted/N.PCB`。

已将全部有效结论沉淀到[原生单线保存重开](docs/native-ft-created-roundtrip.md#native-single-track-result)，原EX-007满足有限取证完成条件，来源入链转为结论后从开放队列移除。第七字段完整含义/其他条件仍属EX-008，NETDEF属EX-010，产品新增输出兼容属EX-009，正式默认策略及入口属EX-029；不改变产品能力门，不把原软件自存自读等同产品新增输出兼容。下一步可用已得基准推进EX-009/029，不需重跑输入诊断。

本轮子任务清理18空目录和20084字节缓存，原生输出、输入、失败及必要原图保留；删除量未扣新增证据，不称全任务净释放。Git作者仍未配置，全部修改保留独立协调分支，未提交/合并/推送。具体授权仍为用户要求继续及开放本机控制，子代理沿Pi／cyxbmw/gpt-6.2-sol／high；旧协调会话保持只读。

## 历史安排：AUTOTRAX 字符消费通过后派发原生单线保存重开

单字符Task `task_ad73ced21412`已worker_done：完整默认mapper保留导航，仅将Left扫描码80独占重绑key_n；保存框EMPTY.PCB经一次Left变为N，同次-keydbg一对0x50事件。协调实际读保存框前后原图，确认字符变化。极简mapper缺key_down导致导航停点的失败保留，正式后续复用完整映射。该轮未保存；三目标及持有者报告原wait0，18空目录清理、删除文件0字节，原件和挂载摘要不变。

沿用户已有继续/控制授权，派发原生保存重开Task `task_c6e2d1cb44c6`／Dispatch `ctx_695d2909cf78`，回执ready，同一Pi `cyxbmw/gpt-6.2-sol/high`唯一操作者。先核短基名N的正常扩展名规则；不支持或无据则校准完整N.PCB逐键输入。随后同一任务内完成自建单线、全新文件保存、独立字段检查及原软件重开/Status，45分钟含末5分钟收尾。禁止覆盖输入或改造文件凑结果；原生输出尚未取得，不能提前关闭EX-007。任务正文/回执`.local-analysis/acceptance-wave/spec-native-left-roundtrip.md`、`native-left-roundtrip-dispatch.json`；子证据`.local-analysis/isolated-acceptance/native-left-roundtrip/`。继续原wait、输入摘要和按阶段清理要求。

## 历史安排：已证 Left→n 后进入 AUTOTRAX 文件名单字符对照

链路定位Task `task_6d696e0efc40`已worker_done：独立Win32窗收到Unicode n的VK_PACKET/WM_CHAR及零扫描码Insert；固定DOSBox-keydbg对Left直接记录SDL扫描码0x50按下/释放，重绑key_n后DOS实显n。协调实际读107–108行原日志和后图，确认有效；Insert零扫描码的SDL映射解释有源码依据，但DOSBox Win32层未直接采样，Unicode文本事件停点仍未知。三目标及持有者报告原wait0，外层自身wait缺口保持；本轮清理794558字节缓存及16空目录，不扣新增证据，不称净释放。

沿原Pi/唯一操作者派发Task `task_ad73ced21412`／Dispatch `ctx_991680ec02a3`，回执ready：仅用已证Left→n路径在AUTOTRAX保存框做单字符对照，前后图和同次SDL事件核对，不放置新线、不确认保存。20分钟含末5分钟收尾，保持普通隔离副本与原件保护。协调正文/回执`.local-analysis/acceptance-wave/spec-native-left-character.md`、`native-left-dispatch.json`；子证据`.local-analysis/isolated-acceptance/native-left-character/`。成功后再设计完整新8.3名输入和原生保存重开，不能提前算通过。

## 历史安排：宿主自动输入到 SDL 的链路定位

用户在Mapper对照后明确“你继续”，沿本机会话控制授权，仍由同一Pi／`cyxbmw/gpt-6.2-sol/high`唯一操作者执行。Task `task_6d696e0efc40`／Dispatch `ctx_fbd1b62330d6`已follow_up/ready，尚无执行结论。先用独立Win32文本框及本窗消息日志核同一Orca输入接口，再视结果检查SDL接收链；允许小型本窗输入探针，禁止全局键盘记录、改Orca/固定DOSBox、注入或更改全局输入法。若有SDL独立探针，必须区分它与DOSBox内部的直接证据。本轮40分钟含末5分钟收尾，不进入AUTOTRAX保存，最多两个有依据的可逆变量。任务证据在review-tools树`.local-analysis/isolated-acceptance/input-path-diagnostic/`；协调正文/回执`.local-analysis/acceptance-wave/spec-input-path-diagnostic.md`、`input-path-dispatch.json`。继续原创建者wait、证据固定和清理量要求，Git作者缺失及未提交状态不变。

## 上轮结算：Mapper 单键对照完成，宿主自动输入未产生 DOS 字符

用户授权的重绑对照Task `task_a9918cc6f488`／Dispatch `ctx_709031edd011`已worker_done，无活动现场。固定DOSBox-X2026.12.01使用独立mapper，选择Orca支持的Insert（当前键名表不支持F1–F12）映射为客体n；基线普通n及重绑Insert均未产生可见DOS字符，故未启动AUTOTRAX。协调已读delivery、延后原图，核实际map内容、两启动日志明确加载正确mapper及目标/持有者四份original_wait=0。工具接收不是SDL收到，未直接观测SDL，不能归因到某一层；问题至少在无需AUTOTRAX的DOS场景即可出现。上轮AUTOTYPE内部输入成功仍保持其原范围。

本轮清理12空目录及210086字节可重建缓存，未扣新增证据，不能称全任务净释放。原件99项和旧挂载7项前后摘要一致，未挂板库、未保存文件。两外层宿主原父wait缺口保持；退场曾遇目标PID被WMI重用，按映像/创建时间核实，未操作重用者。完整报告位于review-tools树`.local-analysis/isolated-acceptance/mapper-comparison/delivery.md`。EX-007恢复受阻；下一步若继续应定位宿主输入到SDL的传递或先建立独立阳性对照，不重复跑完整保存流程。

## 历史安排：用户授权 Mapper 单键重绑实测对照

用户明确“你做一个对照，我电脑都给你放开控制”，授权本机实际桌面输入；无需重复索取相同控制权，工具焦点/权限拒绝仍遵守。沿唯一Pi操作者 `cyxbmw/gpt-6.2-sol/high` 新派 Task `task_a9918cc6f488`／Dispatch `ctx_709031edd011`，回执ready，尚无本轮实测结果。复用review-tools-20261210独立分支、原运行器和普通隔离副本。先验证一个无冲突功能键重绑为客体字母在DOS提示符生效，再在AUTOTRAX文件名框单键对照；不确认保存、不重做单线、不修改原件或全局输入法/剪贴板。30分钟含末5分钟收尾，前后原图、配置差异、原wait和清理量必须交付。正文/回执在协调`.local-analysis/acceptance-wave/spec-mapper-comparison.md`、`mapper-dispatch.json`，子证据`.local-analysis/isolated-acceptance/mapper-comparison/`。成功后先由协调审证，再决定原生保存重开。

## 上轮结算：DOS 内部输入通过，AUTOTRAX 按需触发仍受阻

本轮两个Task均已worker_done结算，无继续执行的现场或只读任务。用户授权的AUTOTYPE校准与固定版本入口核查已完成，原生保存重开未完成；不能将本轮报告交付算业务通过。协调已读trigger-audit及两槽原exit/holder-exit，四份original_wait均为0，并确认trigger-cache不存在。

固定9a9f97e版本的mapper文件支持宿主输入到客体单键重绑，没有序列handler；monitor命令表无键盘入口，当前Visual Studio构建静态证据也不支持监听实现已编入；BIOS Paste读取当前宿主剪贴板，没有调用方文本参数。未找到本轮约束下可在已核保存框之后按需发送文本的现成入口，不等于所有自动化方式均不可能。不继续长宏或重跑既有无效宿主按键。后续须先提出新的、可观测的输入路径再做不确认保存的单字符对照。

只读补查另清理17个可重建缓存文件共2613175字节、归档0；加第一阶段4572字节共2617747字节缓存/草稿清理量，未扣新增报告和证据，不称全任务净释放。已将结论沉淀至[内部输入及触发限制](docs/engineering-review.md#autotype-calibration)，EX-007恢复受阻，保留原生保存完成条件。Git作者缺失仍阻止提交/合并/推送，本轮不改身份或main。

## 历史阶段：AUTOTYPE 的 DOS 校准通过后，只读核查按需触发入口

第一阶段Task `task_bdb70f04b9b0`／Dispatch `ctx_ecfe6bb58f9f`已worker_done：固定DOSBox-X2026.12.01帮助确认AUTOTYPE，原DOS提示符实测空→ab→a→acd；协调已实际读ab/acd两原图及source-audit/退出汇总。未启动AUTOTRAX，不能推断保存框消费。已核的运行中菜单不提供触发，定时序列不绑定保存框状态。两目标及直接持有者原wait0，外层宿主原父wait缺口保持；本轮清理12空目录和4572字节派生草稿，未扣新增证据，不称全任务净释放。

当前沿同一Pi派发只读补查Task `task_ee43f706b01f`／Dispatch `ctx_dbda36b4dd48`，回执ready：最多15分钟核固定版本mapper序列/动作、monitor socket和无宿主剪贴板的粘贴参数入口，不重复已排除菜单，不启动目标、不改配置、不注入或扩建控制框架。交付 `autotype-calibration/trigger-audit.md`；任务正文/回执在协调 `.local-analysis/acceptance-wave/spec-autotype-trigger-audit.md`、`autotype-trigger-dispatch.json`。原生保存仍未验，不因DOS校准成功继续盲发长宏。

## 本轮第一阶段安排：DOSBox-X AUTOTYPE 无写入校准

用户在本接续会话明确“你按计划推进”，授权先校准DOSBox-X内置输入，再视结果推进原生保存重开。当前只派发第一阶段，不自动确认保存：DOS提示符短字符校准后，验证AUTOTRAX文件名框实际消费；定时宏不是状态触发，不能盲排保存动作，焦点/权限拒绝仍停止。本轮不启用MCP、hostrun或宿主剪贴板，不升级模拟器，不改原件或旧冻结材料。

新协调会话 `b7af1feb-8a3f-4fa9-9a99-0cf987fc4a9d`，原协调会话保持只读。复用独立工作树/分支 `review-tools-20261210`，新Pi唯一现场操作者；按仍有效的具体覆盖显式选择 `cyxbmw/gpt-6.2-sol`／`high`，派发回执确认该选择，实际执行模型仍由操作者核验。Run `run_91cd335867db`，Task `task_bdb70f04b9b0`，Dispatch `ctx_ecfe6bb58f9f`，启动回执ready，不代表校准通过。30分钟有界实验，最后5分钟收尾；成功交付后由协调复核再决定保存重开。

任务正文与回执：`.local-analysis/acceptance-wave/spec-autotype-calibration.md`、`autotype-dispatch.json`；子证据 `.local-analysis/isolated-acceptance/autotype-calibration/`。每轮正常退出、固定证据后清理可重建材料，保留原图/失败/摘要/原创建者wait，报告实际清理量。Git作者仍未配置；HTTPS只读核远端dev仍为7ba93d733a178ff55b4f7b415a0714a3989ca27e，未同步共享领取、未提交推送。延续EX-007既有负责人范围，协调登记当前阶段，不新增重复领取。

## 上轮最终结算：产品限定验收通过，原生单线保存仍受阻

本轮所有派发均已worker_done结算，没有等待回复或正在执行的现场Task；任务完成表示交付审查/报告，不意味着所有业务通过。已验的产品/原软件目标各有对应原wait0，最近原生保存阶段的直接持有者也有原wait0；部分较早控制器及最外层owner原父wait缺口保持。最终只读定点进程查询未见pt-renew/dosbox-x或相关编译/测试进程，不把该查询替代原退出证明。

**已交付：** 四项C++问题与两项JS拒绝问题已先复现再修复，八文件C++改动和两文件JS改动在协调独立分支；集成Release/offscreen CTest24/24，EX-005合成151项、文档检查器4项、JS17项通过。修复版固定SHA `d74401f70a403f1cd403dd7e0bf2528df54d2b0e524eac33ff60b4d472db0075` 的CLI正反例、NET/LIB失败保留、8MiB空行板移删历史/另存重开真实验收通过。旧产品生成SRC/RESULT在AUTOTRAX的文件名、6/5计数和移动删除几何限定对照通过；不扩成新版全48矩阵、所有格式或真实竞争时序。

**未通过：** EX-007已到原软件保存框但自动文件名输入无客体变化，未创建NEWFT，原生字段及保存重开未验；EX-009新增子范围仍依赖它。最后命令行替代核查Task `task_1591f6a68562/ctx_c264debab970`只读结算：候选通过DOS AH=3Dh打开探测后才设工作名，不存在的新名不能作为Save默认。协调独立核11字节锚、4重定位和3跳转目标，见[命令行现有文件前提](docs/pt-dft-load-static.md#cli-existing-file-required)。本项零目标/截图/桌面动作，不再启动这条已排除路径。后续若继续须先解决可验证的客体输入消费，不能重复无效键入、预造/删改输入或伪造输出。

**收尾清理：** 两修复子树和旧父构建缓存、已校验归档的两大空行板展开副本，合计删除174130294字节；归档16797字节，清理脚本及原回执1063707字节，另扣最终清单，净逻辑内容减少173048356字节（约165MiB）。最后离线核查另删临时输出9668字节，单列不冒充额外净释放。原QtTest/CTest/失败/截图/运行副本和原生输入保留，父`build/acceptance-fixed`为唯一继续使用的增量构建；旧`build/release`只保留原候选EXE、检查工具及证据。清单 `.local-analysis/acceptance-wave/cleanup-final-accounting.json`，大空行文件恢复映射在worker fixed/padding-board-archive.json。

完整结论见[工程审查与验收](docs/engineering-review.md)，专题/EX-007及EX-009已同步。最终文档检查171篇/1476链接/41开放事项零错（若继续改文档再按实次校验）；Git作者仍未配置，未提交、合并或推送，未改main/标签/发布资产。全部修改保留 `chore/project-review-20261210`。下方各阶段安排为历史，不恢复旧预算/GO/输入或把过时进行中字段当当前任务。

## 历史阶段：保存输入复验退出后核查命令行新板入口

保存补验Task `task_95b663076e34/ctx_9df739df002e` 已worker_done succeeded：完成有界诊断/报告，不表示保存通过。默认EMPTY.PCB始终未改，NEWFT未生成；键盘Capture已恢复原值，IME尝试已取消，因存在无法原样恢复的注册剪贴板格式未使用粘贴。目标8772与直接holder11660原Popen wait0，最外层owner8400原父wait缺口保持。协调核49图SHA、43实际read索引、原件99项/挂载7项不变，并实际看保存框诊断前后图；父回执 `.local-analysis/acceptance-wave/native-final-parent-check.json`。本阶段只删5空目录、文件释放0，约2.19MB原证据保留。

已验结论沉淀至[修正版关键GUI流程](docs/engineering-review.md#fixed-live-acceptance)、[原软件合成6/5对照](docs/engineering-review.md#native-move-delete-acceptance)和[原生保存输入受阻](docs/engineering-review.md#native-save-input-block)；EX-007/009领取/阶段状态已同步，两个事项仍保留，旧失败正文仅补后续链接不改写。

用户要求代理自行完成后，协调发现一个不同的正常业务候选：直接以从未存在的新8.3名字启动原软件，若它正常建立新板并用该名作Save默认，可避免在客体键入名字。现已有静态命令名消费依据，但缺失文件行为未知，故只授权先只读核查，若合理再一个最多20分钟新实例验证。新Task `task_1591f6a68562` / Dispatch `ctx_c264debab970` 已follow_up/ready，沿同一Pi/唯一操作者；正文及回执 `.local-analysis/acceptance-wave/spec-native-named-start.md`、`native-named-dispatch.json`。禁止预造同名种子、删除/重命名输入来伪造新文件、写PCB或内存注入替代原软件；若正常入口不支持则明确停止，不重复已失败键入和设置尝试。新证据槽native-named-start，旧native-final七文件不改；目前没有新板入口或原生保存成功结论。

## 前一输入接续：用户要求代理自行修改文件名

用户针对保存框的人工输入请求提出“你不能自己操作修改吗”，协调按继续自主操作处理，不再等待用户填写NEWFT.PCB。原保存阶段已到业务截止、尚无新输出；原扫描码N/Backspace及Orca字符输入被Windows接受但客体图未变的失败保留。协调已读当前DOSBox-X本机参考文档，区分BIOS/按键粘贴、IME和仅支持有限系统键的mapper入口，未操作桌面或更改设置。

沿唯一操作者/现有Task `task_95b663076e34/ctx_9df739df002e` 发 `msg_8c9030b666b9`，另给收到起20分钟有界诊断/保存重开续段、最后5分钟收尾，不改写原30分钟截止。先重新核前景、原PID/创建时间/HWND及新截图，最多两种有依据的新输入路径逐字符校准；实际文件名正确且新目标不存在才可确认保存。只允许当前实例可逆输入设置及必要的本机会话任务文本粘贴，旧冻结conf/全局系统/RDP共享/DOS clipboard API不动；原剪贴板不可恢复则不用该方法，不读取或记录其内容。任何权限或焦点拒绝仍停止，不走替代通道绕过。

当前目标不允许确认默认EMPTY.PCB、直接写文件伪造原软件输出、内存注入或无限重试；若不能解决则正常收尾保留精确失败。新指导正文 `.local-analysis/acceptance-wave/self-input-continuation.md`，尚无恢复输入成功或保存完成结论。其余已验结果和清理证据保持。

## 最新验收：修正版关键流程和客体6/5计数已父核，原生保存补验等待前景

修正版Task `task_53ef82266d25/ctx_274686d1cfaf` 已worker_done succeeded。父实际read新候选NET非法后筛选/节点保留、LIB非法后OWN/预览/属性保留、8MiB输出重开底线(600,150)→(900,150)/宽12/层6/extra42、无效CLI后新板无网表、两张AUTOTRAX Status及原生单线留存共7关键图。原软件状态页明确SRC.PCB/Tracks6、RESULT.PCB/Tracks5，其余七计数0，补足合成移动/删除子范围；不等于新增输出/全部格式或修正版完整48矩阵通过。

协调核111张截图SHA、82条实际read索引摘要与指定模型/强度、6个目标原创建/原wait0精确身份及串行时序、原安装99项和挂载9项前后一致。独立构造空行板移删期望与FIXED.PCB逐字节相等（8388814→8388790字节，输出SHA `84d5abef0d26ce071109f4231dc58d8efd4fd71da3201394051b5752913d4a79`）。父证 `.local-analysis/acceptance-wave/fixed-live-parent-check.json`；子报告在review-tools树 `fixed/delivery.md`。实际启动取消/忙时/同路径竞争、旧NET返回时序和加载中编辑/关闭仍仅有offscreen通过；客体精确属性、原生单线保存/重开未完成。控制器原父wait缺口保持，不能用目标wait0替代。

已沿同一操作者派发最后30分钟原生保存重开Task `task_95b663076e34/ctx_9df739df002e`，新普通副本槽 `native-final/`，不重跑已验产品。目标DOSBox PID8772／FILETIME134413267966658195／HWND1639830已到AUTOTRAX启动页；首次点击被window_not_focused拒绝、零指针输入，原回执明确禁止重试--restore-window。协调只读核RDP会话2仍Active但前景属其他进程，曾回复 `msg_a7551cd1fb55` 暂停、不换通道绕过。用户随后明确“已置前”；协调重新核前景HWND1639830/PID8772/FILETIME134413267966658195匹配，并实际read AUTOTRAX1.57启动页，以 `msg_762892fda4a7` 交回唯一操作权、要求操作者自己新观测后继续。原拒绝零输入证据保持，原30分钟截止不自动延长，尚无保存/重开完成结论。恢复回执 `.local-analysis/acceptance-wave/native-resumed-window.json`，任务正文/回执在 `.local-analysis/acceptance-wave/spec-native-save-final.md`、`native-save-final-dispatch.json`。

**本轮新增清理：** 已核旧父build/release无占用/未知相关进程和重解析点，删除391个可重建文件共51634130字节，保留受验EXE/pt-pcb-check及原QtTest/CTest日志975021字节；回执 `old-parent-build-cleanup.json`。修正版已结束的两份大空行板，完整文件集合/长度/SHA及ZIP读回逐字节通过后，压缩为fixed/padding-board-evidence.zip（16797字节，SHA `2bcf976f92a4abc51076ede7776dbe3a75a251f3956566d9c4478603e3899bd5`），删除两份展开文件16777604字节，扣除ZIP及映射回执净内容减少16759615字节。旧索引不改写，原路径→归档条目/摘要映射在fixed/padding-board-archive.json。原图/动作/失败/原wait保留，新native-final槽不动；父acceptance-fixed是后续唯一增量构建，未清理。

## 前阶段验收与清理：首轮已结算，修正版沿唯一操作者复验

用户明确要求继续完成验收，并在每轮验收后清理中间产物。旧候选现场Task `task_184b4f9e4af6/ctx_a493a7b713d9` 已worker_done succeeded，仅表示完成有界执行与报告：旧SHA5434产品编辑/保护/另存流程通过；原软件几何对照部分通过，EX-007原生新增保存、EX-009客体Status文件名/计数和精确属性仍缺。首轮LIB/NET与加载时序未覆盖，F3被Orca拒绝不计通过。

协调已实际看移动、重开、拒绝已有目标/原件、DOSBox源/输出和菜单关键图，核五个现场目标原Popen wait0及精确身份；独立对212/180字节文件构造移动/删除期望并逐字节相等。父证 `.local-analysis/acceptance-wave/initial-live-parent-check.json`，详细子报告在review-tools树 `.local-analysis/isolated-acceptance/delivery.md`。持有者自身原父wait未采集，不能用目标wait或后查询替代；旧失败/63张实读图索引保留，不据首轮图判修复版通过。

已沿同一Pi/工作树派发新Task `task_53ef82266d25` / Dispatch `ctx_274686d1cfaf`，回执follow_up/ready。唯一操作者使用固定修复版EXE SHA `d74401f70a403f1cd403dd7e0bf2528df54d2b0e524eac33ff60b4d472db0075`，优先新CLI、LIB/NET保留、带空行写出重开及可观察加载场景，再有限补原软件Status/放置保存；不能盲发输入、不能绕过权限拒绝。新任务60分钟并留至少5分钟收尾，每阶段退出/冻结证据后清理可重建临时材料，原图/失败/合成输入输出保留供父审。任务正文及回执为 `.local-analysis/acceptance-wave/spec-fixed-live.md`、`fixed-live-dispatch.json`。

**已完成清理：** 两代码任务已结束且相关进程占用查询无busy/unknown，逐路径拒绝重解析点、核CMake项目归属，删除review-core和review-history各build/release内可重建文件合计786个、105718560字节（约100.8MiB）；原QtTest文本/CTest日志及缓存标识361593字节保留原路径，补丁/原失败/内存对照探针未动。清理脚本/预览和执行回执新增737663字节，净逻辑内容减少104980897字节，不冒充磁盘簇释放量；没有压缩归档或挪盘。清单 `.local-analysis/acceptance-wave/completed-build-cleanup.json`，两子树下次需要重新configure/build；父唯一集成构建与原受验候选仍保留待新版结算。首轮现场另只清四个空目录，文件删除0字节。

## 已完成集成：四项代码修复离线通过

两项修复Task已worker_done succeeded：writer `task_04d2dfc68c7a/ctx_0a12e50bc7ae`，异步 `task_e9a1633c7c69/ctx_c8ded7674c45`。协调完整审八文件实现/测试和原失败回执、核补丁SHA，精确集成到当前工作区；逐文件字节与子树一致。没有设置Git作者、提交或推送。

writer已复现原物理行索引内存放大，同一8MiB样本原版峰值提交增量202825728字节→修复8372224字节，内容/摘要一致；64MiB修复样本保持字节及摘要，prepare仍约11秒，不声称最大板图交互已解决。NET旧回调重置筛选、启动NET误由后继PCB消费、移线覆盖加载提示三项均有旧版失败与新版通过，细节见[四项修复与父集成](docs/engineering-review.md#cpp-fix-integration)。

父在独立 `build/acceptance-fixed` 配置/构建退出0，组合offscreen CTest **24/24组通过（54.54秒）**。新EXE SHA `d74401f70a403f1cd403dd7e0bf2528df54d2b0e524eac33ff60b4d472db0075`；桌面当前使用的 `build/release/pt-renew.exe` 仍为 `54341506d62f8aec71253ff06c6d3d59446f611a35a7dc93cba1c59efdd0bf0a`，构建前后一致，未覆盖。父证 `.local-analysis/acceptance-wave/integrated-result.json`、CTest日志/JUnit及 `integrated-file-hashes.json`。

唯一现场Task `task_184b4f9e4af6/ctx_a493a7b713d9` 尚在执行。协调以 `msg_1f4ad7c1e850` 告知新候选就绪但当前不切包、不延长原预算：继续既定产品/原软件流程并正常收尾，交原创建者wait、图/动作及输入输出证据；完成后再沿同会话派新版GUI/CLI/写出复验。此阶段不结EX-007/009/027/030/033，不把offscreen通过冒充真实窗口通过。

## 当前推进：用户确认隔离环境，授权真实验收与有证修复

用户最新明确“你继续，现在环境是隔离的，你可以进行验收”。本轮按当前本机隔离环境执行，覆盖此前等待桌面确认/VM准备的停点；不为相同产品及原软件合成验收重复索权，不恢复旧GO/过期时段。子任务仍统一Pi／`cyxbmw/gpt-6.2-sol`／`high`。当前Orca Windows桌控能力报告支持按PID/窗口截图与输入；实际读图和动作结果仍须本轮核验，能力清单不是现场通过。

计划复用三个已有独立工作树/会话：`review-core-20261210`处理EX-027另存物理行索引预算，`review-history-20261210`处理NET作废回调/启动NET请求绑定/加载中编辑提示的三条路径，二者仅offscreen；`review-tools-20261210`是唯一可见桌面操作者，先新环境产品关键流程，再原软件EX-007/009有界合成验收。协调不同时操作桌面，不在运行中重编译/覆盖受验二进制；修正版待原实例正常退出后串行复验。

当前可用产品为本次Release构建EXE SHA `54341506d62f8aec71253ff06c6d3d59446f611a35a7dc93cba1c59efdd0bf0a`。安装的DOSBox-X为2026.12.01，并非旧固定2026.10.01；须记录新版本/摘要及其实际行为，不能套用旧二进制静态结论。原软件只用`pt/`获准必要运行文件的独立副本；不复制/操作用户PCB或LIB，不启动原件路径，不改唯一原安装或外部资料。测试只写本树忽略目录及副本，以正常菜单/窗口退出和原创建进程wait收尾。权限/归属/图像不明时停下报告，不绕过工具门或盲发输入。

任务正文、派发回执与协调证据存 `.local-analysis/acceptance-wave/`，各worker继续各自证据目录；正式新增/覆盖保存/DRC门保持原状。先取得失败回归再修最小代码，真实GUI结论和offscreen结论分开。原生输出未获得则保持未知，不因开始验收而关闭事项。

本轮沿原Run `run_97f3e5bb64d1` 的三个旧Dispatch发送后续任务，回执均为 `follow_up/ready`，不新增工作树；实际执行结果待交付：

| 范围 | 新Task / Dispatch | 工作树与操作权限 |
| --- | --- | --- |
| 另存行索引内存预算 | `task_04d2dfc68c7a` / `ctx_0a12e50bc7ae` | `review-core-20261210`；仅离线、独占writer/对应测试 |
| 三条异步状态路径 | `task_e9a1633c7c69` / `ctx_c8ded7674c45` | `review-history-20261210`；仅offscreen、独占相关UI/启动源码与测试 |
| 产品及原软件验收 | `task_184b4f9e4af6` / `ctx_a493a7b713d9` | `review-tools-20261210`；唯一可见桌面操作者 |

本地检查点提交尝试因Git作者未配置返回 `Author identity unknown`，没有生成提交；没有设置或伪造作者信息。仅撤回本次暂存，所有工作区改动保留。各worker以基线7ba93d7、补丁/文件摘要交付，不改作者、不push；这不影响复现与验收，不合main、不发布。

## 当前环境已验证：MSVC 安装完成，Release 与 24 组测试通过

用户确认已完成安装后，协调实查Build Tools2022 17.14.46：完整、可启动、无需重启；实际MSVC19.44.35230、x64工具集14.44.35207、Windows SDK10.0.26100.0。项目环境脚本使用Scoop版Qt6.12.0路径成功，工具链阻塞已解除，不再请求安装或提权。

本分支 `build/release` 首次配置4.30秒、4并行构建42.95秒，均退出0；串行offscreen CTest **24/24组通过（51.77秒）**，22组C++加2组合成Python，Qt结果无失败/跳过。版本另用原子进程等待捕获为 `pt-renew 0.12.0-alpha`，退出0、stderr空；初次PowerShell版版本日志为空，保留且不据它冒称输出已捕获。可选Vulkan头提示未影响构建，无须加装。新EXE SHA为 `54341506d62f8aec71253ff06c6d3d59446f611a35a7dc93cba1c59efdd0bf0a`，不是历史C发行包，也不替代其GUI证据。

环境及操作入口见[实机构建验证](docs/qt-development.md#msvc-build-verified)。父证在 `.local-analysis/environment-restore/` 的 `msvc-ready-result.json`、配置/构建/CTest日志、JUnit及 `msvc-ready-version-check.json`；约52MiB构建保留供增量复用。未修改C++产品源码，未启动可见GUI或原软件，未提交、合并或推送。四项静态风险仍须各自补失败回归后修复，既有测试全过不自动关闭风险。下方安装取消/工具缺失为历史阶段，不覆盖本次通过结果。

## 环境恢复过程（历史）：Scoop 基础依赖与 Qt 就绪，曾等待 MSVC 确认

用户在首轮审查后明确允许“用scoop安装对应包”，覆盖上一阶段不安装依赖的限制，不扩大到原软件/VM/桌控。已用现有PowerShell7经Scoop安装Python3.15.3、CMake/CTest4.5.1、Ninja1.13.2、vswhere3.1.7，以及官方6.12.0最小MSVC Qt SDK。Qt路径为 `C:/Users/rikideng/scoop/apps/qt6-msvc/current`，qmake/qtpaths版本和开发文件已核；[可复用Scoop清单](scripts/scoop/qt6-msvc.json)与[完整环境结果](docs/qt-development.md#scoop-restoration)已入工作区。6个Qt归档逐官方SHA-1通过并记录SHA-256，没有关闭校验或安装无关模块。

**剩余阻塞：** `third/vs-buildtools2022` 17.14.45下载哈希与微软签名有效，但管理员RunAs启动返回“操作已被用户取消”。未代答、未重试提权、未自动重启；失败Scoop安装记录已清理，下载缓存保留。Scoop版vswhere查询无VS实例，当前没有MSVC/Windows SDK编译环境。用户准备好确认提示后再续装同一包；Scoop只管理安装器，系统组件由VS Installer维护。使用新QtPrefix的Enter-QtEnv已通过Qt检查，仍因系统VS查询器缺失退出1，不能宣称C++构建就绪。

**本轮实测：** 新Python运行EX-005纯合成链151/151、文档检查器测试4/4通过，JS17/17再次通过。全仓文档门现已能运行，首次171篇/1444链接零错误；没有运行涉及真实进程/Windows API的完整Python discovery，没有C++/GUI/原软件新验收。原两个JS缺陷的本轮修复保留；四C++风险仍待编译器恢复后复现。

安装与验证日志保存在 `.local-analysis/environment-restore/`；Scoop正常增加用户PATH/QTDIR，没有修改系统PATH或执行策略。初次PS5.1缺Get-FileHash、Qt清单相对路径被误识别、MSVC取消回执均保留。协调分支仍 `chore/project-review-20261210`，本轮未提交、合并、推送或发布，下方首轮环境缺失是当时快照，不覆盖此更新。

## 本轮工程复核：2026-12-10 首轮结算，整体复验受环境阻塞

用户要求审视整个工程、梳理历史卡点并开展验收和开发，明确可派生 `gpt-6.2-sol high`。三个子任务均已 `worker_done succeeded`；这里表示各自完成有界审查交付，不表示所有功能通过。协调核派发及三个本轮会话的实际模型/强度事件，均为 Pi／`cyxbmw/gpt-6.2-sol`／`high`，覆盖此前默认分工。不恢复旧 Run、provider 会话或现场 GO。

协调分支 `chore/project-review-20261210` 位于 `C:/Users/rikideng/Documents/pt_renew`，基线 `7ba93d733a178ff55b4f7b415a0714a3989ca27e`。初始本地 main 为干净 `3e13f69`。本次 SSH fetch 的 `Host key verification failed` 保留；随后经正常 TLS 的 HTTPS `ls-remote` 实时核定 dev=`7ba93d7`、main=`61bddbd`、release=`79310db`，无 0.12 标签，公开 releases 接口仅返回 0.11。没有改 SSH/TLS 校验或 remote；未改 main/dev、推送、打标签或发布。Orca 历史检索未启用，以版本控制证据及本轮实测为依据。

**集成结果：** [全工程审查](docs/engineering-review.md)已沉淀历史卡点、验证矩阵、四项待复现 C++ 风险及最短接续路径。已把工具子任务的 `tools/legacy_file_step.js`、`tests/test_legacy_file_step.js` 两文件精确集成：非 ready 等待状态也核退出码/截断，读图前重核新状态身份/nonce。两个回归在旧实现各自失败，修复后子树与协调树均 **17/17**；父核 PowerShell 协议、失败日志、实现/测试，语法和 diff 检查通过。未执行真实 PowerShell/桌面，不把历史 25 项或截图当新版通过。README/PROGRESS/主题/索引已同步，四风险归入原 EX-027/030/033，未关闭任何探索事项。

**环境与提交门：** 当前未找到 Python、Qt6 SDK、MSVC、CMake/CTest，Python 与 C++ 实跑均为零。协调 `uv run --no-project --offline --no-python-downloads python -B tools/check_exploration_docs.py` 在解释器解析阶段退出2，未进入文档检查。修改保留未提交，不能跳过文档门合并/推送。旧 main-2 构建、C包/截图和原软件合成材料的指定路径缺件，仅指点查位置不可达；不可按历史路径假定存在。产品源码与历史已验C对应路径相同，本轮未修改C++，未作GUI或原软件复验。

共享 Run `run_97f3e5bb64d1` 的三项结算如下；子树从固定 `7ba93d7` 创建，位于 `C:/Users/rikideng/orca/workspaces/pt_renew/`：

| 子任务 | Task / Dispatch | 独立子工作树与结果 |
| --- | --- | --- |
| 产品核心审查与回归修复 | `task_ea680cd7e9cc` / `ctx_6da0afbecf84` | `review-core-20261210`：全层静态审查，4风险待复现；无代码改动，构建受阻。 |
| 离线工具链验收与修复 | `task_431c5f937dc8` / `ctx_747a5aa6d4cc` | `review-tools-20261210`：两JS修复、17项通过；Python未启动，补丁未提交并已纳协调树。 |
| 历史卡点与验收证据审计 | `task_d73b01d77cc2` / `ctx_cbd6f42aed32` | `review-history-20261210`：历史/41事项盘点、定向链接核验；无跟踪改动，不等于功能复验。 |

规范、回执和父验收日志在协调树 `.local-analysis/project-review/`，子报告在各树 `.local-analysis/project-*-audit/delivery.md`。所有新增材料均为合成/文字证据，旧冻结材料只读保留；子树不清理、不覆盖，以便核验补丁和原失败。

**下一步：** 先由用户提供可复用工具链路径，或明确恢复依赖的安排，再执行文档门、逐例安全筛选的Python白名单和C++ offscreen回归，按报告复现四风险后最小修复。原软件 EX-007/009 另需用户交付可回滚隔离Windows及获准材料/传输入口；没有证明VM已准备，不下新现场GO，不开放正式新增。当前没有启动AUTOTRAX/DOSBox、可见GUI、控制服务或桌控，没有改用户板库/配置、VM或系统设置，没有安装下载依赖。下方均为此前阶段历史，保留失败与结论边界，不作为新现场授权；历史“当前机器”也须实时复核。

## 接手先看：等用户准备独立 Windows 测试虚拟机

用户会自行安排新 agent；本轮没有代派、恢复旧 provider 会话、连接虚拟机或传输数据。接手先核实时 Git、远端发布及工作区。交接基线为推送前 `dev=745e104`；[PR #17](https://github.com/Kylineyes/pt_renew/pull/17) 已合到 `main=61bddbd`，完整文件树与 release `79310db` 一致。公开发行仍为 `v0.11.0-alpha`，`v0.12.0-alpha` 标签和发行附件未发布；正式发布与本轮兼容现场分开，不视为此次桌面授权。

1. **先确定 VM 路线，不假定已经提供环境。** 用户正在准备，尚未指定本机／远程、提供窗口标题、配对入口或传输授权。首选本机 Hyper-V：用户启动可回滚的 Windows 11 x64 专用测试 VM，以 VMConnect **基本会话**登录；当前宿主代理无 Hyper-V 管理权限，不尝试提权。推荐一次性只读 ISO：先用获准材料准备最小测试包和 SHA-256，用户挂载，复制到客体独立磁盘并卸载后才启动目标；无需安装客体 Orca 或共享宿主盘。远程可选内网／VPN 的既有 RDP 会话，或在客体交互式 Windows 运行 Orca、用 `orca pair --grant-desktop-control` 配对，带权限的链接由用户在 Orca 设置添加，不在聊天上传密码或配对凭据。当前 CLI 已核支持远程桌控、终端和克隆 Git，未见通用二进制／目录同步命令；远端文件可经单独授权的 SFTP 定点导入／取回，不暴露公网、不假定通道已经开通。
2. **预检隔离和材料。** 核专用账号、可回滚基线、没有宿主盘／共享目录／剪贴板重定向，使用无敏感信息的专设哨兵验证隔离；再核截图、目标窗口归属、输入和正常退出链。只导入固定 DOSBox-X、获准在该 VM 使用的 AUTOTRAX 副本、合成样本和摘要清单，不复制个人配置、用户板图、库或整个 `.local-analysis`。不得提交或公开分发原件。原始对照文件只读在 `../verify-pcb-legacy-native/.local-analysis/pcb-legacy-native/samples/SYN0.PCB`、`SYN1.PCB`；固定 DOSBox-X 2026.10.01 SHA 为 `a82adcfa7af2784566cfeff74c077cefed08505396db2948b7e6aa7d4cee0832`，详细输入摘要见下述本机回执。测试包和 ISO 仍未制作。
3. **隔离和窗口预检通过才开始。** 已有用户授权仅覆盖一个指定的隔离 DOSBox-X 窗口和两项合成验收，换接手 agent 不要求就相同业务范围重复索权；不自动覆盖 VM 管理、安装、开放端口或新增文件传输范围。截图操作者仍须用 Pi 的 `gpt-6.1-sol / high`，目前已核可用路由为 `magpie/cyxbmw-gpt/gpt-6.1-sol`，按新会话实际记录复核；未确认身份或隔离不下达新现场 GO。唯一操作者最多 60 分钟，最后至少 5 分钟收尾。先做 EX-007 空板→一段线→全新文件→原软件重开并核字段、换行和布局，再做 EX-009 合成源／输出的计数和几何对照。N/A、无法确认或未实测分别保留。没有输出证据前不开放正式新增走线、不扩 NETDEF；EX-003／005 的完整研究不必作为安全 VM 内这两项有界测试的前提。

上一个现场 Task 已 `worker_done failed`（隔离前置不足，不是 AUTOTRAX 兼容试验失败）；不恢复当时的 provider 会话、现场 GO 或占有旧预算。配合新环境按实时状态办理新的安全关口，保留原派发及回执。最终证据在 `../verify-native-ft-alpha12/.local-analysis/native-ft-alpha12/preflight-20261118-205119/` 的 `preparation-receipt.md`、`final-receipt.json` 和前后清单：未建候选、未开 DOSBox／服务、零桌面请求，原安装 99 项、两样本和 11 项来源前后一致。

## 当前现场准备受阻：原 AUTOTRAX 单线保存和产品输出重开

用户本轮明确授权“你控制电脑，把上面列出的都进行推进”。覆盖 [原单线取证，后续结论](docs/native-ft-created-roundtrip.md#native-single-track-result) 原 AUTOTRAX 在隔离空板新建一段、另存全新 8.3 文件并重开，以及 [EX-009](docs/exploration-backlog.md#ex-009) 的合成移动／删除对照。仅允许单一操作者、一个新的 DOSBox-X 窗口；不操作用户板图、库、原安装或既有产品窗口，不改系统或用户配置。拟定现场最多 60 分钟，最后至少 5 分钟仅收尾；协调先核本轮模型、挂载隔离、窗口归属、实际读图和原创建者退出准备再下达现场 GO。无图、归属或状态不明、控制门拒绝则停止业务输入。对同一范围无需再次向用户索权，不恢复旧 provider 会话或旧 GO。

新 Run `run_bfc81ec87978`／Task `task_b44b3b10bedf`。首派发 `ctx_31a7688e4ec3` 在 `dispatch_input` 因旧 `deng/gpt-6.1-sol` 路由 `Model not found`，未执行，原终端已确认释放。Pi 清单提供支持图像的同名项目指定模型 `magpie/cyxbmw-gpt/gpt-6.1-sol`，以 `high` 沿同 Task 重派 `ctx_68992348d8c2`，独占分支 `Kylineyes/verify-native-ft-alpha12`。已审 Pi `01a1f06d-a36d-719b-9315-11fdd82ea5b1` 原模型／high 与成功工具 `d10c2f8b` 的核验回执。独占树 `.local-analysis/native-ft-alpha12/preflight-20261118-205119/preparation-receipt.md` 保存固定 DOSBox-X、原安装 99 项、合成输入和隔离方案的只读校验。**协调明确不发现场 GO；没有启动目标、控制服务或发送桌面输入，两项现场均未执行。**

阻点不是样本：固定 DOSBox-X 普通单 `-conf` 启动在显式配置列表之前，仍可能经 Shell32 访问真实用户目录；最早解析未登记且路径非空时存在配置写出分支。槽内环境变量和旧现场摘要均不证明 OS 隔离。协调只读确认 Hyper-V 已安装、服务运行，但当前 `Get-VM` 权限不足；Windows Sandbox 未启用。未创建／启动 VM、启用功能或改权限。下一步优先采用已授权的独立测试 Windows，先核无宿主盘映射及文件拒绝能力，再复用本轮样本方案；这不要求先闭环完整配置观测 [EX-005](docs/exploration-backlog.md#ex-005)。

协调已用当前候选 `pt-pcb-check` 严格核对历史核心生成的 212／180 字节合成源与输出，SHA-256 与原报告一致、无内嵌 NETDEF、走线 6→5：宽 20／层 1 的指定横线从 y=1800 移至 y=2200，短竖线删除，四外框不变。既有第八槽只直接证到 SYN1 文件名与五线计数，不替代本次几何对照或原软件写出。截至本节，PR #17 已合到远端 `main=61bddbd`；预发行尚未创建，与本轮现场授权独立。

## 当前交付：v0.12.0-alpha当前候选48项GUI已父审通过

用户要求“你进行真实窗口的验收，务必全部覆盖”。唯一Pi操作者沿Task `task_53ab4ca7f0d1`／Dispatch `ctx_e76d36e67edb`交报告HEAD `1886c24538c16d36d46fefd3263c624daefbc2f2`，子树干净、仅新增docs/releases/v0.12.0-alpha-verification.md；已worker_done succeeded。实际Pi `01a1d4e9-ce67-756e-8b4e-17d0dd926e95`仍为deng／gpt-6.1-sol／high，父从原会话最新事件及工具回执核定，不换模型。协调在`feat/integrate-release-alpha12-gui-review`纳报告、完整父审并统一入链；最终48项结果见[当前C矩阵及父验收](docs/releases/v0.12.0-alpha-verification.md#parent-final-review)。

**已验产品固定为C：** release源码`98fa1a087bfcd6e309f4be22fc43db9a1d5cc127`，EXE SHA `09d75c1aa648c71f331534ecc30dd41e086de1cac0b3afa604cf4185705da316`，ZIP SHA `27ed0626411d61cd4811b41d048f01db7d72f41f709a07c8545a1bb469c292a7`，119文件部署在协调树`.local-analysis/release-v0.12.0-alpha/artifacts-g46-status/pt-renew-v0.12.0-alpha-windows-x64/`。完整Release24/24组通过31.15秒；库29、NET34、编辑35项定向回归通过。GUI由C-status/current同SHA串行实例组成，未用A/B图替代当前C。正式新增、CtrlS覆盖、元件编辑／布线／生产及完整DRC仍未开放。

**父审证据：** G01–G48齐全，144份引用材料存在，128张矩阵图与155次成功截图动作SHA及原进程存活区间独立核验；四产品／两控制器／唯一C观察器原Popen wait0，七组before/after全集相等，三个新PCB严格重解析wait0。父流审原Pi会话985条，128张矩阵图均出现在实际read工具调用，图像回执不输出base64；初版父脚本按含.bmp字面计只得3张，修正识别实际循环stem后128齐全，原派生不足记录保留，不误称原worker未看图。父分阶段实际看关键图确认测量捕捉、库NET保留、铜覆盖/未知、保存与拒绝、dirty提示、禁用及G46有限序列等相符。父证gui-final-quantitative-review.json／gui-worker-read-call-review-final.json／gui-final-parent-review.json及此前stage1–7均在协调证据根，原失败不覆盖。

**结论边界：** 当前C冻结48项本机合成场景通过。G46只支持采样到加载态后实际CtrlW与约5秒空板后验，不证后台Read指令精确界线／所有并发。144DPI小窗裁切／省略保持；干净Windows、安装器、原AUTOTRAX完整往返未验。A控制器／B旧观察器原父wait缺口、A夹具249→247及首次成功载入前未另冻摘要、A的G22/G25失败与两次G46受阻均永久保留，不能追补或改成历史通过。EX003／005整体不结。现场全部已正常收尾，不再启动无变化GUI。验收工作树证据约2.03GB（以实际delivery为准），必要冻结图/输入/失败保留，无未收尾产品或观察器。

**发布下一步：** 选择性release最终HEAD为`79310db604609931f19b3973c80ce6d0b083aa51`，在98fa1a0已验产品之上只增加报告／计划／发布说明及README/PROGRESS说明，产品源码/CMake/C++测试/InspectPcb与已验内容精确相同。已普通推送dev和release；一次SSH recv10054/Broken pipe后只读ls-remote确认两分支已到最终HEAD，再普通push返回Everything up-to-date，原错误保持。完整dev文档检查170份／1411链／41事项零错；release选取5份新改文档12本地链接核验通过，未引入研究工具。README/PROGRESS合并因分支用途不同冲突，保留dev完整能力导航，release维持产品范围说明，未改已验代码。

[PR #17](https://github.com/Kylineyes/pt_renew/pull/17) 曾以 release `79310db` 转为可审阅，后来已合并；当前发布基线及未发布状态见本页顶部。待明确发行后，标签绑定最终 `main=61bddbd` 并复核附件及摘要对应已验 C 产品；产品无变化不重复本机真实 GUI 验收，改动后先评估受影响范围。下方关于此版 GUI 验收的“待验／未执行”为历史阶段，不覆盖最终矩阵。

## 当前授权与验收：v0.12.0-alpha独占真实窗口，G22／G25修复待统一复验

用户明确要求“你进行真实窗口的验收，务必全部覆盖”。本授权已覆盖上一阶段“先确认再控制电脑”的等待点，允许当前发布候选及合成资料的实际窗口／文件框／菜单／键鼠／截图和正常退出验证；**不需要就同一范围再次索权**。不扩大到原DOSBox/PT、用户板库、旧现场、身份／VM／隔离试验或main合并。当前协调仍Pi `01a1d562-abdc-7041-980c-050cd8cd49f8`／deng／gpt-6.1-sol／high，Run沿`run_1946e80ba9fe`保留worker归属；Run旧objective“零桌面”仅为原阶段范围，本次用户明确授权优先。

单一现场操作者复用ex005-source-observation的原Pi `01a1d4e9-ce67-756e-8b4e-17d0dd926e95`（上一Dispatch ctx_70ed4bb6d117），本轮已实际follow_up／ready送达Task `task_53ab4ca7f0d1`／Dispatch `ctx_e76d36e67edb`，沿原Pi与工作树复用；status `msg_0983241b58e8`及协调只读identity.json已核本轮环境／最新model与thinking为deng／gpt-6.1-sol／high，首工具及核验脚本exit0、接手树干净。另一读取worker已完成并退出，无现场派发。操作者独立分支`verify/release-alpha12-gui`，独占新报告docs/releases/v0.12.0-alpha-verification.md及本树忽略`.local-analysis/release-alpha12-gui/`；不得修改产品、候选、旧材料或共享文档。协调不同时操作桌面，仅审图／回执及离线修复／集成；后续同任务沿原Pi，不新建多个操作者。

[冻结48项清单](docs/releases/v0.12.0-alpha-gui-plan.md)覆盖所有声明用户功能及取消／失败／未保存／禁用／焦点／载入状态等边界。每项实际入口、结果、图片／文件／退出证据单列；未过保持PR草稿，不把24组offscreen测试当真实窗口。G46缺可观察时序则记受阻，不偷偷加入调试门闩。用户要求全面覆盖优先于旧10–15分钟估计，每20分钟交有证检查点，预留至少5分钟收尾；未完成不得强称全覆盖。

协调已从release提交0ad5b3e运行既有打包脚本，生成119文件独立部署和ZIP，EXE SHA `96d7275c8c599e4013da0d06a432c0d58b3d4ed3b314e5aeb8ab99073d982f0a`，ZIP SHA `897b64e95597632f219633fcd39318fad97fcae9697fcc5ccc20dd714bfc637f`。包位于协调树`.local-analysis/release-v0.12.0-alpha/artifacts/pt-renew-v0.12.0-alpha-windows-x64/`，作为只读来源直接复用，不再完整复制；worker输入与输出都在自己任务目录，进程cwd／env隔离于合成资料。部署FILES／119文件／ZIP逐项摘要一致，Qt DLL与SDK原字节一致，父证同目录上一层deployment-before.json及verify_deployment.py。

检查已知本机源码缓存未找到后，从Qt官方来源下载qtbase/qtsvg对应源码约54MB，固定SHA分别a951bd…31307／e4ab395…29331，与既有packager官方固定值一致；qtbase两次45秒传输超时后断点续传完成，原回执保留，不重复全量下载。源码缓存`.local-analysis/qt-sources/`与本次发行附件各一份有明确用途，无新依赖安装。构建／部署／归档总估小于1GiB，开始C盘空闲约209GB；必要现场证据与产品保留用于验收，临时输出由创建者清理。

worker身份核验完成，正在准备冻结部署与矩阵；尚无产品启动或任何G项通过回执，包核验不是GUI通过。派发正文／送达回执保存在协调证据根spec-gui-verification.txt及receipt-gui-verification.json；本轮工作树证据见上，不轮询／另开操作者。发布PR仍#17草稿，main与tag未改。worker已启动真实窗口，原实例1已wait0，当前实例2为PID47656／FILETIME134390634363237161／HWND2820648由原Popen控制器持有；TLS EPROTO已沿原Dispatch恢复工具exit0，未重启。父阶段证据gui-stage1-parent-review.json、gui-stage2-parent-review.json和gui-tls-recovery.json保留。

G22实测失败：非法LIB打开会清空原库预览（主板保留），worker原g22两图已由协调实际read确认。协调在fix/library-load-preserve-preview修复成功验证后再替换，同步／异步失败保留原库／筛选／选择／预览，明确关闭仍清空并使旧代无效；提交`dd615f9`只改LibraryBrowser.cpp和LibraryTests.cpp。Release目标库测试29项通过，原有缺文件清空的测试断言已据新用户流程改为保留；新增非法／不存在／成功恢复和关闭竞争回归。不得称G22通过，仍需更新候选并同Pi真实复验。worker可沿原固定SHA继续其它独立场景，未退出前不启动新版本。

修复与证据专题见[LIB失败保留](docs/library-analysis.md#failed-replacement-preserves-preview)；旧初版部署只读，修正版另建新输出目录，禁止覆盖旧119文件。修复已合dev `1a6caea`并选择进入release提交`ed7386ba4138f726fcc3b563d7b889e554bb81f2`，普通推送均成功。复用build/release-alpha12完整Release24/24回归通过，库组29项通过，证据g22-build-result.json、g22-ctest-all.log；实际新构建不改运行中旧部署。修正版另包artifacts-g22，119文件与ZIP／Qt DLL已核，EXE SHA`21037c6263d8f4518be2382f55afaf9838344651f6d79a910aab39c7807a5aa9`，ZIP SHA`cad7326e9e73c3857cb966219df30d850220c82b72189560abf7d9d250632c38`，g22-deployment-before.json保留。真实G20–22及主板编辑／保存必要回归待原实例正常wait后串行执行；worker继续原候选其余项，G25随后已真实复现，worker g25-net-cancel/invalid两图由父实际read确认：非法NET清空已有外部GND来源及两节点映射，主板7图元保留。协调在fix/netlist-load-preserve-mapping以2829646修复开始读取与失败返回的清空，失败仅刷新错误与按钮，保留原内置／外部来源及另一来源、筛选／选择／映射／高亮和已有铜结果；成功才替换，明确移除与换板仍清除。Release网表组34项通过，含同步／异步×当前内置／外部四组合及后续恢复。G25原失败不改写，真实复验仍待。修复已选择进入release提交`743486debd97e84e87ec372f5df3e853a3c2b429`，dev代码合入`cf08951`并普通推送。完整Release24组通过，库29项／网表34项通过，回执g22-g25-build-result.json和g22-g25-ctest-all.log。统一新包`artifacts-g22-g25/pt-renew-v0.12.0-alpha-windows-x64/`，EXE SHA`0ff694b0d8d62529515c03960d8bac6fc3fb43e7021023f0154fa68c0429c310`，ZIP SHA`6ce788a8e06971597bb14de936e3be7f5b9d1519b6672f7c647c1f82599bc62c`；父119文件/ZIP/Qt DLL核验g22-g25-deployment-before.json通过，旧部署未覆盖。构建脚本参数化EvidencePrefix，旧G22日志保持；一次尝试读取进行中的测试日志遇文件占用，未改文件或影响测试。

已通知worker `msg_29a2addb91d6`不要启动artifacts-g22单修包，等待含G22/G25的统一新版；原实例继续其它独立项并正常收尾，收到原wait后才串行切换，唯一操作者与用户完整验收授权保持。G25专题见[网表失败保留](docs/netlist-compatibility.md#failed-replacement-preserves-mapping)。初版两个GUI实例现均由原Popen wait0正常退出，controller-finished含两次原身份对应退出及joined=true；父只读核119部署前后全量一致、哨兵一致，证据gui-stage3-original-exit-review.json及review_old_gui_close.py。输入集合唯一差异overlap.pcb从249字节SHA7c1a1982…变为247字节SHA706b65a1…，与早期FV夹具修正回报相符但具体修正后首次成功载入前摘要／时点仍待worker对齐；父已发msg_67e8ccfa0139，不改原before，不泛称全部输入未变。

G46初版实测150000线大板时，PrintWindow延迟使观察已在载入后，关闭／新空板稳定不能证明载入中关闭，保持受阻不计通过。父发msg_049f0c3d4a97允许新包在合法<64MiB／<200000记录内增加有界约60MiB空白padding合成板，并优化“先建立只读可访问性状态／事件观察，文件接受后立即关闭，再截图”顺序，禁止产品内部调用／注入／调试门闩；若仍无实际时序，保留受阻且不给全覆盖发布结论。统一新候选串行复验沿同Task／原Pi继续，不因初版已退出自动结Task，不另开操作者。worker随后回报743486d/0ff694b0新包G22/G25保留复验及编辑保存／关于已有实际read图证，父尚待全文/全部原始回执验收。新包原实例PID49616／FILETIME134390720121929425／HWND2493092，当前按通知正常收尾；不得推未回报实例已退出。

G46第二次使用62700018字节／190000FT合法padding板，严格检查wait0，但35秒UIA Text子树轮询未捕获加载字样，保持受阻。父核官方Qt源码精确定位：QStatusBar的可访问性是StatusBar、Name=currentMessage、NameChanged通知，原Text过滤遗漏；同时产品executeCommand末尾通用提示立即覆盖加载提示。协调在fix/ui-preserve-loading-status以`838992c`修复真实用户可见消息覆盖，m_loading期间保留状态，不加延时／产品门闩；Release编辑组35项通过，新增可访问性与命令消息回归。详见[加载提示与可访问性](docs/mainwindow-load-lifecycle.md#loading-status-accessibility)。父已发msg_d918f434b529通知唯一worker先正常收尾／原wait，停止同样Text轮询，下一候选需先校准StatusBar稳定命令消息，再观察真实加载及立即CtrlW、空板后验；原48项标准不降。三项修复已选择进release提交`98fa1a087bfcd6e309f4be22fc43db9a1d5cc127`。后台g46-status启动未留完成回执，父只读核自有进程已不在，日志空，保持此未完成记录，不称测试通过；之后前台完整构建及CTest24/24通过（31.15秒），独立日志g46-status-foreground-build/ctest.json与.log。新119文件包在artifacts-g46-status，EXE SHA`09d75c1aa648c71f331534ecc30dd41e086de1cac0b3afa604cf4185705da316`，ZIP SHA`27ed0626411d61cd4811b41d048f01db7d72f41f709a07c8545a1bb469c292a7`，g46-status-deployment-before.json核FILES/ZIP/Qt DLL通过。

743486d统一包原产品49616／134390720121929425现原Popen wait0、controller-finished joined=true及原owner对控制器wait0已父核；119文件和14既有输入前后全集一致，fixed自身哨兵b'fixed-sentinel'保持，fixed-edited严格检查wait0、底层625,100→925,100、extra42。父实际read库invalid保留6图元/ALL/焊盘选择、外部GND及内置INTERNAL失败保留等三图；父证gui-stage4-fixed-review.json。首次父核误将两个独立输出目录同名哨兵相比较而断言失败，已按fixed/verify.py正确基线复核，原工具失败保留，非产品变化。G22/G25关键图证相符，完整矩阵仍待报告，不扩大父审范围。

下一步唯一worker按加载提示版候选，先校准同PID StatusBar稳定命令消息，再读Name或NamePropertyChanged并保存动作前即时状态/时序，用真实CtrlW和空板后验补G46；原实例已退出可以串行启动，不需重复用户确认。worker已在C候选98fa1a0/09d75c1a新建原Popen34572／FILETIME134390752819519301／HWND3211430。正确StatusBar完成稳定消息校准，随后两次即时Name均为正在后台读取；status/action-008原控制器守卫后实际CtrlW，status-after-key为命令file.close，observer原Popen wait0。父实际read关闭后空白及empty两图，0图元保持，约5秒间隔的BMP摘要514df06ce6d556b42fecf85fe7b4fa8bd9cded43a0c29f8b2ada11bc2bf0478e一致；支持本次观察加载态→关闭→换空板的有限UI序列。父证gui-stage5-g46-status-review.json与反馈msg_51134c8b3818；采样与按键有有限间隔，不声称精确后台读指令时刻，截图after-old-result命名不证明内部task结束，不外推任意并发或长期保证。

worker继续C受影响G04/05/07/08/40–43及编辑保存回归，整理48项报告；当前C产品尚无正常退出回执，不据阶段状态结整Task。最终各项绑定A初版／B双修／C加载提示版及实际证据，前两次G46受阻和原G22/G25失败保持，不能称C全48重新执行。待全文矩阵、所有原wait/owner和部署/输入摘要父审后再结算，不提前发布。

worker随后回报并经父读原回执：C产品34572／134390752819519301及干净重开2596／134390761514519226均原wait0，status/controller-finished含两实例对应退出及joined=true，controller-parent-exit含52072原wait0。C受影响回归图和最终输入／部署摘要仍在整理；48项报告未提交初稿已落其独占docs/releases/v0.12.0-alpha-verification.md，父读时顶部／表仍主要A/B文字，worker正在补C，不据未完草稿判通过。

新增明确历史证据缺口：A控制器21728由短时PowerShell Start-Process创建，父创建对象wait未保存，不能事后补；A产品原wait0和controller-finished joined不等该控制器OS退出。原缺口永久保留。为满足用户当前发布候选全部覆盖，父发`msg_874fd390e809`要求沿本Task／同Pi补齐最新C候选48项仍未执行的子条件，已有同SHA的C实测直接复用，不无变化重做；A/B-only的视图／层／重叠／检索测量／LIB-NET铜／禁用焦点等补C，各项候选明确，G14两入口、G30非数字等子条件单列。最终分当前C完整矩阵及A/B历史失败／修正／退出缺口，不能把A缺口改写通过，也不以跨版本截图冒称C全覆盖。父证gui-stage6-matrix-review.json，等待新C组原owner／产品／观察器退出与before/after全集；当前不结Task、不改PRready或tag。

worker已完成C缺项补测并串行收尾，current原产品27576／134390766290187644及20116／134390767980101913均原Popen wait0，owner持控制器51892原wait0；父读原controller-finished/parent-exit并独立复核119部署／14公共输入／2extra输入／3prior输出全集before=after、current自身C-current-sentinel未变，两新输出严格检查原wait0。父实际read四图：重复点击2/2宽10、abc整数拒绝、C库非法后ALL/6图元/P1保留、NET非法后GND/节点/诊断保留。父证gui-stage7-current-close-review.json；只读父审中PowerShell管道中文呈问号已修派生说明，实际原回执／图证不变。

当前没有要求追加现场启动，worker正在逐张read并重写完整C48矩阵及证据索引，尚未worker_done/提交报告；父反馈msg_f259d5b01ef6要求保持已收尾、不要无变化重跑，最终交精确HEAD/干净树/原wait和集合摘要及截图读图清单。下一步收独占报告全文及矩阵，逐子条件核实际证据与边界，补共享入口及PR说明；全部审过之前不宣称48项通过，不解除PR草稿，不打tag。下方“尚待用户确认”的文字为已由本次用户覆盖的历史状态。

## 当前候选：v0.12.0-alpha轻量编辑版，尚未合main或打标签

用户询问“部分可以合入main分支做一个新的版本tag吗”。已fetch核origin/main为`cfb6a8893aaf8d8b5778a24c00fc97813c5f083d`，dev为`987d9aebbf835b5fa9e5ebdfa5bea719c96bb944`；本地main在D:/project/pt_renew被检出且指向旧初始提交，不能用本地main比较或切换该外部工作树。现有唯一tag仍为v0.11.0-alpha，main已有部分编辑／另存代码，发布包仍只读。

已从origin/main建立`release/v0.12.0-alpha`，候选HEAD `0ad5b3e`：选取dev产品源码／CMake／相关C++测试／tools/InspectPcb.cpp共29个差异文件，并更新README、PROGRESS、发布脚本及新发布说明，合计33个文件。产品源码／C++测试／InspectPcb与dev逐字节索引一致，CMake仅另升版本0.12.0；正式新增能力门仍关闭，内部显式核心及保护依赖随源码保留。近期配置／进程观测研究不并入该选择性PR。发布脚本版本、说明路径、源码链接及editing／saving元数据已改为候选事实，不再标只读；真实发布包尚未生成。

复用已安装Qt6.12／MSVC，不下载。新建本树独立`build/release-alpha12`，预估产物小于1GiB，开始C盘空闲约209GB；配置与140个编译／链接步骤通过，offscreen CTest 24/24通过（42.15秒），CLI `pt-renew 0.12.0-alpha`退出0。证据`.local-analysis/release-v0.12.0-alpha/`的build-result.json、build.log、ctest.log；首次后台PS5无BOM中文脚本解析失败且未编译，补BOM后通过，原runner-stderr.log保留。自有编译／测试进程已完成，无可见窗口、原软件、真实用户文件或桌面操作；构建目录保留供新包验收复用。

已通过`chore/integrate-release-alpha12`将版本与材料同步并普通推送dev `793c6f0`；README／PROGRESS因main与dev文档重组发生冲突，保留dev完整当前能力和研究说明，仅补候选入口。main草稿[PR #17](https://github.com/Kylineyes/pt_renew/pull/17)已创建并核为OPEN／draft，base=main、head=release/v0.12.0-alpha／`0ad5b3e842448bd9c8c0192f80380251e3282ac5`，33文件；release分支已推送。此次dev文档检查168份／1394链／41事项零错，远端无v0.12.0-alpha标签。按照AGENTS的main由用户合并流程，尚未修改／推送main，也未创建／推送新tag或发行附件。候选说明见[发布范围与验证](docs/releases/v0.12.0-alpha.md)。

**下一项需要用户先确认的实际动作**：只运行本项目新候选及合成PCB，检查版本／载入、自由走线移动或删除、撤销重做、另存新目标和重开、正常关闭及原创建者退出；预计10–15分钟，单一操作者，截图验收使用指定Pi／deng／gpt-6.1-sol／high，不启动原软件、不访问用户板库、不覆盖已有文件。用户此前要求控制电脑前先说明，尚无本轮桌面确认，因此当前只完成离线准备。若仅需源代码tag仍应绑定最终main提交，不能把dev、release HEAD或旧GUI证据冒充已验收main发布。

## 当前交付：读取适配与事件组装已父审，完整离线链通过

用户再次要求“继续分配子agent开发，如果有需要控制电脑跟我说先”。本轮协调Pi `01a1d562-abdc-7041-980c-050cd8cd49f8`实核为deng／gpt-6.1-sol／high，已用自身身份绑定既有Run `run_1946e80ba9fe`，不恢复旧主provider。fetch后dev／origin/dev均为`733b977730506f80427368ba3ce6e4fed1da4a64`且干净，上一轮100项合成测试和165文档／1358链接检查复核通过。本轮登记分支`chore/ex005-backend-session-dispatch`，协调证据`.local-analysis/ex005-backend-session-49f8/`。

复核当前两个最新Dispatch均succeeded／live／retained，沿现有Pi会话及独立工作树派发后续Task，不重启原abandoned worker；旧派发尚存的unverifiable状态不作退出证明。

| 复用工作树／上一Dispatch | 本轮分支及独占新增文件 | 开发与验收边界 |
| --- | --- | --- |
| ex005-query-effects／ctx_9a40bb02d3a6 | feat/ex005-memory-reader；tools/legacy_source_memory_reader.py、tests/test_legacy_source_memory_reader.py、docs/legacy-source-memory-reader.md | 借用显式HANDLE的有界ReadProcessMemory适配；注入函数验证BOOL／SIZE_T／部分读取，接已有二字段内存回调；真实API工厂只编写不调用 |
| ex005-source-observation／ctx_6736dc7cbbba | feat/ex005-observation-session；tools/legacy_source_observation_session.py、tests/test_legacy_source_observation_session.py、docs/legacy-source-observation-session.md | 实际复用begin／finish和v2审计，按线程组装事件、失败封存；身份／时点／覆盖与丢失计数必须外部显式提供 |

指定仍为Pi／deng／gpt-6.1-sol／high，各先核本轮环境／会话model与thinking事件、干净Git及工具成功，按新Dispatch回报。各从含本登记的最新origin/dev建独立分支，20–30分钟先交有界代码、合成测试、中文报告及原失败回执；只写独占文件和本树忽略任务证据。协调独占共享文档、待办、索引和集成，不共写源码、构建或证据；两项已实际follow_up／ready送达原Pi：读取适配为Task `task_242e214782a0`／Dispatch `ctx_e34da225b675`，事件组装为Task `task_22cc9edd4046`／Dispatch `ctx_70ed4bb6d117`；两worker本轮身份均已独立读取startup／identity回执，实际为deng／gpt-6.1-sol／high，各已从98d8f0d建立指定分支。完整派发正文在本证据目录spec-memory-reader.txt与spec-event-session.txt。

本轮只运行注入原生函数／寄存器／内存回调的合成测试，禁止调用真实Windows API、连接或读取真实进程、枚举进程／窗口、启动目标／控制服务／GUI、截图键鼠／桌面、身份／VM／隔离试验、实时用户配置、下载安装及现场conf／plan／GO。**需要控制电脑时先说明具体动作并等待用户确认**；当前两项不需要控制电脑。允许编写未来显式调用的WinDLL适配工厂，但导入和测试不加载真实DLL，不把未实测的代码说成Windows能力回执。

协调审阅有界读取、错误码取样、失败诊断、线程栈及错误后不可凑成功等拒绝边界，针对缺口做父树和实际reader→提取→组装→v2离线互通验证，再统一入链、独立分支no-ff合dev普通推送。真实后端运行、权限／模块／编码／ABI来源、隔离、Property／windir／完整Host IO、GET与退出见证继续缺；EX003／005及原完成条件保持。读取Task已交`c5c296be3acef1b650a6094bacba3e3f073eb737`，子树干净，仅新增指定三文件；协调完整读107行工具／322行测试／报告和delivery原失败，在独立分支`feat/integrate-ex005-memory-reader`运行20项父树测试全部通过，未改实现。已核固定ABI宽度、一次RPM、仅传输前缀、即时失败错误码、独立last_receipt及旧状态清理，并实际reader→begin／finish→v2核完整尾部与partial拒绝；真实工厂未调用。父证`.local-analysis/ex005-backend-session-49f8/memory-reader-parent-review.json`，统一入链，原导入exit1与未索引exit1保留；读取适配已普通推送dev `532ee93b2d3b91dc3a5973401011317e95cc3874`，当次166文档／1371链零错。

事件组装Task遭providerRejected／ECONNRESET，调度仍ready／in_progress／live，协调沿原Dispatch发`msg_32eab1a02a49`续作，未新建／重启／换模型。worker以`msg_1d2f99d6cd67`回报只读Git工具exit0、HEAD98d8f0d且干净，恢复后沿原Task交`66b40dbc48acf0ead58ffe3c826ece2553f7cb01`，仅新增指定三文件且子树干净。网络失败及恢复记录保存在本证据目录session-connection-recovery.json，原失败不覆盖，不重计原派发预算。

协调在独立分支`feat/integrate-ex005-observation-session`完整审196行工具／435行测试／报告及tests-interrupt-final、example-check、document-check和delivery-state回执，未改子代理实现／测试。session串行维护各线程栈，使用实际begin／finish／audit检查完整候选前缀，保留显式独立时点、parse/file受控追加、读取异常与KeyboardInterrupt封存、二次结束或错误后不得再补成功；报告顶层状态须检查，内层audit通过不代顶层通过。

父新增`tests/test_legacy_source_reader_session_integration.py`的7项实际读取适配→提取→session→v2测试，模拟RPM仅写本地缓冲；覆盖双线程／嵌套／同返回地址／两站点、signed BOOL和原260字节尾部、失败部分／成功短读／栈短读、native异常旧诊断清理、错配先于native读取、Shell32失败残留、重复文件生命周期及丢失声明拒绝。完整命令`python -B -m unittest discover -s tests -p test_legacy_source_*.py -v`实际151项通过（解码20／提取20／v1 35／v2 19／旧互通6／读取20／session24／新互通7）。父证`.local-analysis/ex005-backend-session-49f8/observation-session-parent-review.json`。

本轮两个子Task均worker_done成功且已完成有界父验收，完整离线链已接通。真实WinDLL工厂从未调用，无真实API／进程／目标／桌面操作，所有身份／时点／覆盖／零丢失均为合成声明；真实ABI、句柄／权限／身份／模块／编码、隔离、Property／windir／完整Host IO、GET与原创建者退出仍缺，EX003／005及41事项不结。若需控制电脑仍先说明并等待用户确认；下一步针对上述真实调度／身份及未绑定字段缺口开展有界实现与验证，不能将离线通过作现场能力回执。共享文档已统一，原网络／导入／索引失败保持；最终合并推送以实际Git为准。下方各“本轮”为此前已验收阶段。

## 当前交付：提取核心与审计v2已父审，离线数据链通过

用户最新要求“继续分配子agent开发，如果有需要控制电脑跟我说先”。当前协调Pi `01a1d501-a17d-7611-9f62-3c490fba0174`，环境仍为deng／gpt-6.1-sol／high；本轮fetch后dev／origin/dev均为`22d479eabfd41a60c516835e3e4ea266399c6121`、干净。继续自身已绑定Run `run_1946e80ba9fe`，不恢复原主provider。复核两个待复用worker为succeeded／settled／live／idle、独立工作树保留；通过其当前Dispatch派发后续新Task，不重启旧abandoned worker。

本轮先两项并行：`ex005-source-observation`／原ctx_33b88db36304在`feat/ex005-observation-v2`独占现有审计工具与报告、现有v1测试和新v2测试，显式支持绑定Shell32原快照的schema v2且回归v1；`ex005-query-effects`／原ctx_abad61802e86在`feat/ex005-call-capture`独占新tools/legacy_source_call_capture.py、tests/test_legacy_source_call_capture.py、docs/legacy-source-call-capture.md，开发模拟寄存器与注入内存回调的Win64提取核心。两者共同遵循[冻结字段约定](docs/legacy-source-capture-binding.md#shell32-capture-binding)，不各自发明格式，不共写文件或证据。第三工作树本轮未派，协调已在集成树直接完成6项跨模块合成验证。已实际follow_up／ready：审计v2为Task `task_370a66937002`／Dispatch `ctx_6736dc7cbbba`；快照核心为Task `task_0e9c97afe254`／Dispatch `ctx_9a40bb02d3a6`，分别沿原两个Pi会话与工作树执行，未新建工作树。审计worker已回报本轮环境／model与thinking事件为deng／gpt-6.1-sol／high、工具exit0及干净状态；快照worker随后亦已回报原Pi `01a1d4e9-989e-71e2-b4f9-f52f961a53f7`的环境／model与thinking事件同为deng／gpt-6.1-sol／high、工具及startup.py exit0和干净工作树，证据其树`.local-analysis/ex005-call-capture/startup.json`。

沿原Pi／deng／gpt-6.1-sol／high，首先复核实际身份及成功工具回执；各从最新origin/dev新建分支，旧证据只读，新证据仅本树忽略任务目录。标准库与合成fixture验证；禁止目标／GUI／控制服务／窗口查询／截图键鼠／真实进程连接／调试API／实时用户源／身份或VM及隔离试验／安装下载／现场配置和GO。**若后续需要控制电脑，必须先向用户说明并等待确认**，不得因开发授权自动执行。当前两项不需要控制电脑，缺真实后端及隔离继续明示。

协调独占HANDOFF／PROGRESS／待办／主题／索引及本轮共用契约；先登记同步再开发，20–30分钟交有界结果。父审接口、拒绝规则、原失败及实际生产者→消费者合成数据链，验证后独立分支no-ff合dev普通推送。派发正文及两个follow_up回执保存在`.local-analysis/ex005-capture-binding-0174/`，共同契约及领取登记已普通推送dev `f355d7b`，文档检查164份／1330链／41事项零错。未交付不称能力通过；EX003／005及41事项不结。下方三组件结果为上一轮已验收成果。

**本轮提取核心父验收：** Task `task_0e9c97afe254`／Dispatch `ctx_9a40bb02d3a6`交`e230f25711eb94906e0b65318ef9f9e6c2248968`，从f355d7b建立分支，子树干净且仅新增指定三文件。协调完整读131行工具／299行测试／报告及原delivery，独立分支`feat/integrate-ex005-call-capture`运行20项父树测试全过，原实现不改。核进入参数不可变标量、返回RIP／RSP先于保存RDX的缓冲读取、低32有符号BOOL、R8D／R9D及14字段符合共用契约，失败／短读原声明保留，不连接目标或桌面。父证`.local-analysis/ex005-capture-binding-0174/call-capture-parent-review.json`；原未索引exit1保留，协调统一入链并纠正协议中RDX易失寄存器措辞。提取核心已普通推送dev `b11042465e1eba34b9cb12fc55a8ee55cbfb2552`，当次165文档／1341链／41事项零错；后续审计v2和跨模块结果见下段，不把提取测试当联合采集验证。

**本轮v2与互通父验收：** Task `task_370a66937002`／Dispatch `ctx_6736dc7cbbba`交`7a177bc22c384106a134623796da3cc87488aa13`，原v1测试未改，子树干净且仅改指定工具／报告及新增v2测试。协调完整审工具增量、372行v2测试、报告及首轮3个CLI隔离导入失败／EOF差异失败与最终回执，父不改子代理实现。按共同契约验证版本不混用、唯一同TID栈顶快照、原BOOL返回一致、14字段及原SHA覆盖完整输入，实际复用解码组件，无全局猴补丁。

协调在独立分支`feat/integrate-ex005-observation-v2`新增`tests/test_legacy_source_capture_integration.py`，直接将begin／finish实际返回对象送入v2和解码器，6项核两站点／两线程、signed BOOL及尾部、失败残留／成功unknown区别、短读拒绝、260边界／空串、原返回错配、完整原JSONL摘要与输入不变。`python -B -m unittest discover -s tests -p test_legacy_source_*.py -v`实际100项通过（解码20／提取20／v1 35／v2 19／互通6）；父证`.local-analysis/ex005-capture-binding-0174/observation-v2-parent-review.json`。原工具及历史失败回执不覆写；父一次批量编辑JS SyntaxError无工具调用，修正后实际编辑成功，不影响测试结果。

本轮两子Task均worker_done成功且完成父验收，独立工作树无桌面或真实进程／API动作。Shell32纯提取→v2绑定→已有解码的离线链通过，尚无真实采集器／隔离、模块及编码来源／ABI现场、Property、windir、全部Host IO、GET输出及原创建者退出见证，不签现场GO，不结EX003／005及41事项。若后续需控制电脑，必须先说明具体动作并等待用户确认；下一步应针对这些真实后端及字段缺口开发验证，不能将合成覆盖声明当真实采集证据。本轮最终文档检查165份／1358链／41事项／139来源／149报告零错，diff检查通过，父树fixture无残留；最终合并推送以实际Git为准。

## 当前离线开发结果：三组件已交付并经协调验收

用户再次要求“分派工作给子agent，保证不引起冲突或者一并控制电脑的情况下进行推进开发，你负责验收”。当前协调Pi `01a1d501-a17d-7611-9f62-3c490fba0174`，环境实核`deng/gpt-6.1-sol/high`；接手与本次fetch后dev／origin/dev均为`4c0cfe81a246ee7f3063619269e7b40a6d3fbbde`、干净。最初新建空Run `run_fb0c4af1fdc9`，向既有Dispatch发送时因`dispatch_run_mismatch`拒绝，未派发该次请求；当前协调以自身身份成功`run-use run_1946e80ba9fe`继续协作，不恢复或修改原主provider会话。三个已成功交付且live／retained的子Pi和各自工作树均通过原Dispatch收到后续子Task，实际新Task／Dispatch见下表；空Run未启动任何worker。

| 复用工作树／新Task与Dispatch | 本轮分支与独占交付 | 验收目标 |
| --- | --- | --- |
| ex005-config-witness；task_d54c08773bce／ctx_e43302751054 | feat/ex005-query-consumer；tools/legacy_config_query_consumer.py、tests/test_legacy_config_query_consumer.py、docs/legacy-config-query-consumer.md | 无PT两键最小查询命令数据及精确拒绝边界，不放宽旧七查询白名单 |
| ex005-query-effects；task_9bcee0356bab／ctx_abad61802e86 | feat/ex005-api-buffer-decoder；tools/legacy_source_api_buffers.py、tests/test_legacy_source_api_buffers.py、docs/legacy-source-api-buffers.md | 目录API原缓冲、BOOL、NUL／截断及windir的null／空串保守解码 |
| ex005-source-observation；task_a3d54c493dd5／ctx_33b88db36304 | feat/ex005-observation-audit；tools/audit_legacy_source_observation.py、tests/test_legacy_source_observation_audit.py、docs/legacy-source-observation-audit.md | 单运行事件顺序、精确身份、调用配对及丢失／截断的离线完整性审计 |

三者继续指定Pi／deng／gpt-6.1-sol／high，先回报实际模型身份及成功工具回执；各自从最新origin/dev新建分支，新增证据只写本树任务忽略目录。不共写源码、构建或证据；HANDOFF／待办／主专题／索引由协调独占。所有验证限标准库和合成fixture；禁止目标／GUI／控制服务／桌面／窗口查询／截图键鼠／真实API采集或调试／实时用户源／身份隔离试验／安装下载／现场配置及候选GO。当前开发授权覆盖上轮任务结束后的离线停点，不延长旧桌面窗口，不重启原abandoned worker。

先20–30分钟交有界结果，按本次新子Task结算。协调审代码、拒绝边界和失败回执，针对缺口运行必要验证，统一入链、独立分支no-ff合dev普通推送。未交付不称完成；这些组件及合成测试不等于真实采集、隔离能力或EX003／005闭环。派发完整正文及三个follow_up／ready回执在`.local-analysis/ex005-offline-0174/`。本轮已收到查询入口与API解码两worker的身份status，均复核原Pi会话的实际环境／模型事件为deng／gpt-6.1-sol／high、初始Git干净及成功工具回执；协调另已读API解码的startup.json相符。观测审计worker后续已回报实际原Pi会话01a1d4e9-ce67-756e-8b4e-17d0dd926e95的环境／模型事件同为deng／gpt-6.1-sol／high、工具exit0及干净工作树，证据其树`.local-analysis/ex005-observation-audit/identity.json`。领取登记已普通推送dev `ff7f23e`；下方“三项子任务已交付”指上一轮。

**本轮首项验收：** 查询消费子Task `task_d54c08773bce`／`ctx_e43302751054`已交`5ca315688172290be619139cfee62dafb5088a66`，子树干净，仅新增指定三文件。协调完整读工具104行／测试219行／报告及validation，独立集成分支`feat/integrate-ex005-query-consumer`运行14项测试全过；整串匹配、保序去重拒绝、输出排他新建、SetEnv影响和execution_ready=false均符合范围，无执行分支，不改旧白名单。父证`.local-analysis/ex005-offline-0174/query-consumer-parent-review.json`；原索引缺口exit1保留，协调统一入链。查询消费工具已普通推送dev `eeb18d12629e49fa62cfa1bd727f5e925a6c3cdd`，本次入链检查161份／1286链／41事项零错。

**本轮第二项验收：** API缓冲子Task `task_9bcee0356bab`／`ctx_abad61802e86`交`12d7fc4d185d72a1a5ba8e971676917a9b8dfb36`，子树干净且仅新增指定三文件。协调完整读119行工具／237行测试／报告及delivery，在独立分支`feat/integrate-ex005-api-buffers`运行20项父树测试全过；失败BOOL残留不发布路径，成功空串、windir null／非null空串、严格编码和260字节边界符合范围。原实现不改，父证`.local-analysis/ex005-offline-0174/api-buffers-parent-review.json`，原未索引exit1保留并统一入链。API缓冲组件已普通推送dev `e321a293a2383f60445fda9c95bccc669135abfa`，入链检查162份／1300链／41事项零错。

**本轮第三项验收与结算：** 序列审计子Task `task_a3d54c493dd5`／`ctx_33b88db36304`交`a3e695a0ac12c540eb33dd32534a83880c2abaf3`，子树干净且仅新增指定三文件。协调完整读323行工具／455行测试／报告及原首轮失败、最终成功和delivery-state回执，在独立分支`feat/integrate-ex005-observation-audit`运行35项父树测试全过；首轮旧时点夹具失败保持原记录，代码无须改动。精确FILETIME／时间、连续seq／覆盖声明、每线程嵌套调用、parse内独立open_id的读关关联及丢失／截断拒绝符合有界契约，source_attribution恒null、execution_ready恒false。父证`.local-analysis/ex005-offline-0174/observation-audit-parent-review.json`；原未索引exit1保留并统一入链。

本轮三个子Task均worker_done成功且完成开发父验收，父树分别14／20／35项、共69项合成测试通过，无桌面／目标或真实API操作。更新能力概览、主专题、前置设计、主题、索引和EX005双向链接。三个离线接口尚未接成运行器；审计v1不含API原缓冲／Property／全部Host IO，不能直接承载解码结果。下一步须实现并验证采集端及明确版本化字段绑定，同时补实际隔离、输出捕获、终止与原创建者退出见证；当前不签现场GO。原EX003／005及41事项仍未闭环，不重启原abandoned worker，不把子Task结算当OS退出；最终合并推送以实际Git为准。

## 上轮并行结果：三项子任务已交付并经协调验收

用户最新明确“分派工作给子agent，保证不引起冲突或者一并控制电脑的情况下进行推进开发，你负责验收”。本轮建立独立Run `run_1946e80ba9fe`，从已推送dev `19f59ef1bf6e4ad47f831342591af0bf7e5cddb2`继续EX-005。新授权允许下面三项离线开发／研究及协调验收，覆盖上轮不另派的安排；不延长旧桌面控制窗口，不签现场GO，不恢复原主会话或原中断worker，不重启或复活旧Dispatch。全部使用Pi，要求实际`deng/gpt-6.1-sol/high`，启动首先核模型／会话和成功工具回执；现版Orca Pi不支持--model参数，沿Pi自身已核配置并强制核实际身份，不符停止报告，不换模型。

| 子任务／指定分支 | 独占修改文件 | Task／Dispatch／实际会话 |
| --- | --- | --- |
| 冻结配置文字见证工具；`feat/ex005-config-witness` | `tools/inspect_legacy_config_witness.py`、`tests/test_legacy_config_witness.py`、`docs/legacy-config-witness-tool.md` | `task_7dcacec88e89`／`ctx_b56fa2735e32`；Pi `01a1d4e9-572b-702c-9e89-def55fdfb0ec`；工作树`ex005-config-witness` |
| GET查询影响与最小契约；`research/ex005-query-effects` | `docs/legacy-config-query-contract.md`及本树忽略证据 | `task_818715fc469d`／`ctx_5e2d356468b7`；Pi `01a1d4e9-989e-71e2-b4f9-f52f961a53f7`；工作树`ex005-query-effects` |
| 实际来源隔离／观测前置；`research/ex005-source-observation` | `docs/legacy-source-observation-plan.md`及本树忽略证据 | `task_c2952287f2e6`／`ctx_755c0c2b2a20`；Pi `01a1d4e9-ce67-756e-8b4e-17d0dd926e95`；工作树`ex005-source-observation` |

每项新建独立Orca子工作树，各自只读父树／旧研究树证据，新增证据只写自己的`.local-analysis/ex005-任务名/`，不共写构建目录、不复制整套现场。三项禁止运行DOSBox／PT／Qt GUI／控制服务、窗口查询、截图键鼠、调试注入、实际目录隔离实验、实时用户配置访问、依赖安装／下载和候选GO；工具仅标准库及合成fixture验证。共享`HANDOFF`／待办／专题／索引／能力门由协调独占，不让子agent合dev／push。

三个worker-start均实际ready／structured，各自新建Orca子工作树；父已只读核三个原JSONL的model_change、thinking_level_change、实际assistant及成功工具回执，全为deng／gpt-6.1-sol／high，证据`.local-analysis/ex005-parallel-6951/startup-identity.json`。完整派发正文在同目录三个spec-*.txt中，不修改原provider会话。

子agent先20–30分钟交有界可审结果；缺材料写准确缺口。交付须有实际模型身份、精确HEAD、文件清单、验证和限制，以本子Task为单位worker_done，不能结算原EX003／005整体。协调审源／原bytes／有意义测试与失败回执后统一入链、no-ff合dev普通推送；不将子报告或离线测试自动当现场通过。未验收内容不称完成。

**首项验收：** 配置工具子Task交`4b7fdfe664cc18cfb4483fab10b0213af8e6fcaa`、工作树干净；协调完整读199行工具／230行测试／84行报告及原validation.json，在`feat/integrate-ex005-config-witness`合入后独立复测19项全过。另只读用原第八两冻结配置核三候选行号／文字值、CLI与库输出及大小SHA一致；完整参考副本53个扫描问题使唯一比较保留null，不推原conf非法或来源已证。父证`.local-analysis/ex005-parallel-6951/witness-parent-review.json`。子代理原文档检查仅新报告未索引的exit1保留，协调补主题／索引／EX005双向和报告父验收说明。此子Task通过不结EX005；已独立集成并普通推送dev `38592d8`，当时文档158份／1247链／41事项／131来源／142报告零错。

**余两项验收：** GET子Task交`e4c9409ccfbecf381190976b59260c8768fe7467`，方案子Task交`48c4099ceb9696e31d424cc4658f81a084b74446`，各研究树干净。协调读完整报告／delivery／核验脚本与原失败，独立核GET的5784缓存行／1880引用／65点、参数和输出表、PSP环境、旧条目前移、两次容量门及调用方连续窗口；另核方案18来源／18父依赖与固定PE摘要，均过。父证`.local-analysis/ex005-parallel-6951/query-and-source-parent-review.json`。GET尝试改shell的CONFIG，打印与SetEnv结果未查，失败可能先删旧项；受限无引号两独立参数语法有静态正证，仍非实际查询。方案已按此补CONFIG环境／返回及实际输出数量字段，单键1／0的A/B仍只是待审设计，隔离／联合观测／无PT消费者尚未实现验证。

**本轮结算与后续：** 三个独立子Task均worker_done成功并完成有界父验收，保留会话／工作树，不把任务结算当OS退出。原EX003／005及41事项继续未结；协调统一主专题、EX005双向、主题、索引与两报告的后续说明，子代理未索引的原exit1保留。三项全程离线，无目标／桌面／工具能力实验／配置／新候选GO；后续具体方向是实现并验证最小观测能力和无PT消费者，而非直接运行A/B。最终文档检查160份／1273链／41事项／133来源／144报告零错，diff检查通过；dev实际最终集成看Git。

## 当前协调6951：两键类型已核，实际查询与隔离前置仍缺

用户在本会话要求“继续推进工作，今日和昨日总计推进了哪些事项”。2026-11-13本机约20:01（UTC12:01），当前Pi `01a1d4c6-823f-7671-ba29-0f0a96cc6951`实际为`deng/gpt-6.1-sol/high`；接手核dev／远端均`dcc87a9cb7b7e1fd78aeb0fc3d5d5e6b30030fe8`且干净，既有文档检查157／1231／41／129／141零错。保存聊天快照只读，原主会话不恢复。

本次具体接续EX-005：协调在独立分支`research/ex005-witness-key-binding`直接只读核固定PE的`fulldouble`／`waitonerror`注册名称、构造类型、默认／合法值及CONFIG查询静态入口，限定已有两候选，不找第四键；复用既有PE映射、字符串及setter证据，只在本树`.local-analysis/config-path-incident-20261112/`新增本阶段证据。用户本轮继续授权覆盖此前矩阵停准备的离线停点，不扩大到目标运行／隔离试验／配置制作／候选GO／升级下载；总窗仍UTC12:35起只收尾、12:45截止。

当前Orca `worker-show ctx_ed7b7e9ec944`实际返回`state=abandoned, stage=terminal_missing, liveness=unverifiable`，lastError为原分配终端不再live；这是当前调度记录，不据此推断OS进程已退出。四已完成离线子Task为succeeded/exited。保留原Task／Dispatch及证据，不重启、不新派，不冒称原worker仍在执行；当前增量由本协调直接完成。下方d3c8及更早“当前”均为历史阶段。

**本轮结果：** 已在[两键具体绑定及查询局部链](docs/legacy-dosbox-configuration.md#ex005-witness-key-binding)证明sdl节两键均经`a8a600`构造成`Prop_bool`，当前／回退Value初值分别false／true，内部具名getter查类型2并读+44；原U*值与构造初值相同，相符仍不能归因用户预读。UTC12:10:20派生`key-binding-proof-6951.json`核2348新缓存行／740复用行、33点及两类RTTI／虚表，exit0。随后从-get指针表第22项→返回index+2→case24原跳表→a6f822分支，在规范化为节名和属性名的两参数条件下，接上Section查名／Section_prop首槽／当前Value转文本／输出调用；12:19:42的`key-binding-query-proof-6951.json`另核六来源4299缓存行／24点和相关表项，exit0。输出后还以CONFIG字面和值调用a667c0，效果未展开，不称整个命令零副作用。一条原.byte只按数据核，首ValueError、一次PS内嵌Python引号SyntaxError和有限-get零命中均留`key-binding-validation-note-6951.json`及原工具回执。原PE前后摘要一致，原证据未覆写。

**剩余与下一步：** 具体类型及规范化两参数的-get局部连接不再未知；两键的实际查询、完整参数语法／异常／命令CFG与后续a667c0效果仍缺，静态输出调用不冒充实测回执。真实用户根隔离、API返回／阶段Host IO能力回执亦缺，本轮没有目标／GUI／试隔离／配置／候选GO。后续若继续，仅可针对这些具体前置形成有证方案；原EX003／005及41事项未结。已修PROGRESS将仍缺Information／Status和只做第三槽事故修复的旧表述转为当前有限能力，保存第三／四／五／七槽失败。按本机+08:00口径核11月12／13日dev实际集成：EX001／004闭环，EX003／005与EX006／008／017有阶段推进，交接提交不当新增功能计数。实际合并推送结果以实时Git为准。本阶段最终文档检查157份／1239链／41事项／130来源／141报告零错，diff检查通过；早期新增EOF空行已修，不覆盖原失败回执。本轮忽略证据25文件约1.31MB，无新下载／构建树／目标或控制服务进程；所有自有短时Python检查已返回，无需现场收尾。

## 当前主协调d3c8：见证矩阵已父审，停在准备边界

UTC2026-11-13约07:22，用户指定的新主Pi `01a1d3c8-be1a-7776-9011-d5d96f9065ce`／Orca聊天 `pi_a1a94051_b0b2_4973_abe5_9ce2e0796885` 已实际核环境为 `deng/gpt-6.1-sol/high`，以自身身份成功 `run-use --id run_3efe904a98f0`。父d38b原历史尾部已见新聊天创建、`prompt.outcome=journaled`及07:22:07停止调度声明。本主不再创建接手链。已完整读AGENTS、本文件、探索规则和清理通知；实时fetch／ls-remote确认接手dev与远端均为 `e43860617405a093668c056abf919c83c3ac581f`、干净。下方d38b与更早的“当前／最新”均按各自历史检查点理解，不覆盖本节。

**完整原历史核验：** 只调用既有 `audit_history_stream.py` 的scan，未运行其旧主入口。父d38b完整147条／1344012字节／SHA `c21c5466e255844f36c63f2a618278708325fc8caa1634aac6892f7b047ce3ea`，含全部用户／assistant／工具及最终创建送达／停止回执；原worker完整读至3134条／147689441字节／SHA `ebb292d030297bdedfe4a20edc693364d978ad1ece11802aaaa9c3fa782cc3ff`，235image均解码核SHA。活动历史后续追加不据旧SHA判污染。派生计量 `.local-analysis/config-path-incident-20261112/coordinator-d3c8-history-audit.json`，不代完整原件，不打印base64、不复制整套现场。

**原worker与当前工作：** 同Pi `01a1cb98-e57e-75d0-9b06-c40a941eaaf0`／Task `task_db06ca9d4229`／Dispatch `ctx_ed7b7e9ec944`／终端 `term_cb09ddcf-d398-4302-b953-639d97951adf` 为ready/live；研究树 `explore-ex001-observer`／`research/ex003-live-navigation` 在接手时HEAD `b6c02818bdc1913d29dc588a5525edfaf32e7141`、干净。接续消息 `msg_2c729fc88af1` 与审查反馈 `msg_71e473bd029b` 沿原Dispatch送达，仍按原06:55起30–45分钟先交有证阶段，不因换主重计。四新增子Task保持succeeded／retained，unverifiable不证明退出，不重启／再派；原Task不整体worker_done。

**新增父审：** `.local-analysis/config-path-incident-20261112/autoexec-consumer-d3c8-parent-review.json`独立核9来源906缓存行／252直接或RIP引用，原PE节映射、bytes和解码一致。支持直接初始化`833fd1`全局对象空守卫→`8340a3`构造→`8340a9`保存，`securemode`的`8318c2`写Control+17f，`ab2499`对辅助自有字符串字段调用复制。`abe8f0`现见登记AUTOEXEC_ShutDown，不能冒称它调用分配器`abe7c0`；完整调度入口与Shell执行仍待限定。首轮字符串校验失败后核原bytes，区分反斜杠双显、UTF16源码路径、原`set `尾空格和转义LF，四条原失败回执保留，缓存与冻结材料不改。技能引用的两个附属文件在本机缺失，未bootstrap／下载，沿已核692导入及工具环境继续，不影响此次只读原bytes父审。

**当前交付：** 原worker于07:45交付 `a9fb526f0ea80b30a16eb4d2536c5a50ce442256`，只在配置专题新增60行、研究树干净；07:40检查点之后只做文档验证及提交收尾，原预算未重计。自动finished提醒为交付后有意停轮，不证明进程退出、不触发重启。d3c8读完增量，独立父审10输入912缓存行／35点／13直接相对目标和10异常表范围通过，证据 `.local-analysis/config-path-incident-20261112/autoexec-consumer-d3c8-delivery-review.json`。注册`c20000`是ret imm16=0，零额外栈清理，不是设置布尔返回值0；此纠正优先于历史“ret0”简称。构造保存17f后才读取17e，文本经临时串与自有字符串两次复制，本地门不包对象分配／Section元信息访问／后续138来源；关闭登记不代分配触发，完整调度及DOS执行保留。交付已纳入独立集成分支，补专题／EX-005双向／主题／索引／默认根旧未知；最终157文档／1157链接／41事项／122来源／141报告零错，diff0。首轮索引给同报告两个入口而失败，已改为单入口后重检，原失败保留。dev实际合并和推送以实时Git为准。

**BOOT上游阶段：** 原Pi交付`1e68cfbe75e85781537a9d0add29fa9fafb3b267`，基ffdc15c、08:35:42研究树干净，只专题新增43行。d3c8读全文并独立核六源2273缓存行／657引用／32点／11相对目标／3条15字节短叶／8异常表范围，证据`autoexec-boot-d3c8-delivery-review.json`。14dfc0以14ddd0哨兵找1..127槽并置0预留，14ff20写141812970，3a836f同表派发在索引匹配／表未改写等条件下连接9e8ce0→833ab0；RCX安装门／EAX比较／RAX索引宽度严格保留。主83be9f桥和3a8840写144d592c8方式已定位，但最终解析到消费连续时序仍缺。原自动finished是交付后有意停轮，不重启／不结Task。父初KeyError缺rva和漏计短跳断言均修派生校验后通过，原回执保留；worker scope硬编码错误另有更正，原输出不覆写。已纳独立集成分支，统一EX-005／专题／主题／索引，最终157文档／1166链接／41事项／123来源／141报告零错、diff0；首次检查因新锚点附近缺EX-005回链失败，补段首回链后通过，原失败保留。dev状态以实时Git为准。

**普通启动条件顺序交付：** 原Pi交付`5988ac8f4a467927fc87a6154c4d9c19ae84b25a`，基6ba542f，09:12:54研究树干净，只专题54增7删、旧断点转链。d3c8独立核六新389行／完整main6779行／550原跳转／27点12目标，普通入口图三组支配836011→839717→83bcc6→83be9f通过；更宽全部call可返回图同样通过，父证`autoexec-main-order-d3c8-delivery-review.json`。事件0登记经临时record→node+10→同表派发已闭合，834120标志0先置1再同步事件0/1/2，两路AL1不证实际派发；包装先处理旧对象后构造，不能错称仅空对象才分配。flag0、node未改／先前handler正常到达等条件下9ebad4构造先于该次主桥；E可空／中间配置读改／异常重入／实际槽值和IO不补。旧BFS候选2201行只核原bytes/边，不当可执行证明；父登记329行／60行节点触发初审证据保留。自动finished为交付后有意停轮，不重启／不结Task。已纳独立分支，专题／EX-005双向／主题／索引更新，最终157文档／1175链接／41事项／124来源／141报告零错，diff0；dev以实时Git为准。

**聚合／登记交付：** 原Pi交付`c3f4902d046e80892a75d69383fa56d3358113f8`，基ab50467、09:52:33研究树干净，专题45增2删。d3c8已完整审文及aggregate-gate-note，独立核8源2021行／296引用／44点15相对目标／5组字面与16异常表范围，证据`autoexec-aggregate-d3c8-preliminary.json`／`autoexec-aggregate-d3c8-delivery-review.json`。当前链序、自有节点和临时复制、裸LF规范化及逐项额外CRLF、p+n+3的64位无符号4096门（等号允许）按普通非回绕对象条件限定；格式wrapper容量-1且结果未查，不扩通用安全。ab264b控制尝试remove、ab2845控制register，双门分别采样、不称同快照；record+10借用全局144b56580、size低32在+18，普通返回不证发布成功，remove仅摘录并释放record本身。打开对象缓存／并发／异常恢复及实际状态仍未知。父一次shell引号读取命令SyntaxError修独立文本，原失败保留。自动finished为交付后有意停轮，原Task不结、不重启。已纳独立分支，统一专题／EX-005双向／主题／索引／默认根旧未知，最终157文档／1188链接／41事项／125来源／141报告零错、diff0；dev实际状态看Git。

**打开对象交付：** 原Pi交付`2b882b7c27aa4699b426161337a8b87c89366e2e`，基6127309、10:25:02研究树干净，专题55增2删。d3c8完整读文，独立核591行／72引用／Seek35与Close2可达行及边、两类RTTI／COL／54有限窗口虚槽、34点7相对目标及3异常表范围，父证`autoexec-vfile-open-d3c8-preliminary.json`／`autoexec-vfile-open-d3c8-delivery-review.json`。成功打开缓存DWORD长度+30、位置+34初0和payload指针+38；Read／Seek不查原记录，Read保有效位置／WORD计数前提，Seek保DWORD加法和非法origin回写AL1；Close仅b001c3不证外层释放。正常ABI下五类RSI最近定义均0，53a62d经1414d0968间接表项只调用名字helper；对象+38与虚槽+38不同。尾部53a6a9顺落缓存外及全异常／外层生命周期／并发／历史状态保留，未宣称整个打开CFG闭合。旧LEA-only引用遗漏不当不存在证明。自动finished为交付后有意停轮，不重启不结原Task。已纳独立分支统一专题／EX-005双向／主题／索引／默认根旧未知，最终157文档／1196链接／41事项／126来源／141报告零错、diff0，dev看实时Git。

**发布门交付：** 原Pi交付`2045699bf0ca5bd856a392473099367162a1914b`，基ef8839a、10:56:31研究树干净，专题50增1删。d3c8完整审文与label-note，独立核九范围2838行／601引用／九处8字节MOV写／两类RTTI／25点4目标+2旧调用点／9异常表范围，父证`autoexec-publish-gate-d3c8-preliminary.json`及`autoexec-publish-gate-d3c8-delivery-review.json`。144b55578存DOS_Shell或DOS_ConfigShell对象指针，非byte开关；直接置空不代表所有返回必清，别名／原子写未穷举。局部构造→置门→初始化可到abcc7b直接登记现buffer，非该站点重新聚合；R12最近五定义均-1而非唯一站点，长度扫描按此限定。双门若均0可先聚合后另登记，初始实际值／中间写／历史IO不补。父漏长跳计数与过强唯一R12定义断言失败修派生校验后通过，原失败保留；worker clear作业实际建立的原label另释。自动finished为交付后有意停轮，不重启／不结Task。已纳独立分支统一专题／EX-005双向／主题／索引，最终157文档／1204链接／41事项／127来源／141报告零错、diff0，dev以实时Git为准。

**完成条件收敛交付：** 原Pi交付`15060d092d22853b6949877482ea904cd57170b8`，基0d83934、11:21:41研究树干净，专题末31行。d3c8逐条审原完成条件、六覆盖行及后续方案，父核13来源摘要索引与已审结论／第八固定场景一致，标准不改、事项不删，证据`ex005-closure-d3c8-parent-review.json`。首次以Git LF blob对CRLF工作树摘要失败，区分换行后通过，原audit不改。最关键剩余为实际用户根预读对未显式覆盖普通属性的归因；第八日志／同SHA副本／几个查询均不足恢复当时目录API及逐时IO。55分钟A/B只是估计，尚无见证键／真实目录隔离／只读API-IO观测能力具体材料，不是现场批准。自动finished是交付后有意停轮，原Pi不重启／Task不结。已纳独立分支统一专题／EX-005双向／主题／索引，最终157文档／1221链接／41事项／128来源／141报告零错、diff0，dev看实时Git。

**见证矩阵交付与当前停点：** 原Pi交付`4b22153bda663237c033c990ca667c8fe85b8953`，基4de02b3、11:42:13研究树干净，专题27增1删。d3c8完整审文并独立核9历史输入／8有限缓存的大小SHA、3候选section／行号／值和有限精确名称匹配，父证`ex005-witness-d3c8-preliminary.json`／`ex005-witness-d3c8-delivery-review.json`。memsize显式16排除；fulldouble／waitonerror只有未覆盖及U*文字值，缺具体固定类型／合法域／该键查询，不凑合格键。U*同SHA只可比历史文字，不证加载；I/F/R内容本树未取得、不以实时文件补。当前交付也无真实用户根隔离、API返回／完整阶段Host IO和未覆盖键查询的已验证能力回执；不推全库无定义或机器无工具。两PS引号／正则和缺目录失败保留。自动finished是交付后按约定停准备，不重启不整体worker_done，Task与EX003／005及41事项保留。已纳独立分支统一专题／队列／主题／索引，最终157文档／1231链接／41事项／129来源／141报告零错、diff0，dev实际状态看Git。

**后续前置与约束：** 本只读矩阵阶段已结束，不继续找第四键／扩搜／新反编译或试运行工具。要再推进实际用户源继承归因，须先形成一个具体键类型／合法域／查询证据，以及真实用户根隔离和只读API／阶段IO观测的具体方案与能力回执；任一前置不足保持受阻，不生成配置／候选GO或目标。55分钟预算仅设想，不自动授执行；新证据不能追认第八历史分支。原Pi保留会话材料等待有证具体续作，不stop/restart、不另派、不创建接手链。总窗仍12:35只收尾／12:45截止，冻结原件只读、无升级下载／归档精简／EX007。

**持续授权：** 全部Pi／deng／gpt-6.1-sol／high，含原worker最多5子agent；本主不占子agent名额。总窗仍UTC2026-11-13 **03:45:01.1736239–12:45:01.1736239**，**12:35:01.1736239起只收尾**，准备／审核／交接计时不重计。当前仅EX003／005定向静态，无新候选／GO／现场；实机须先具体缺口、最小隔离方案／预算／必要工具审，再全新候选及独立GO，唯一原Pi操作者、60分钟／至少7分钟收尾、公开门／逐键新图actual read／拒绝120秒／原创建者四wait和join／FILETIME原整数保持。原安装板库与旧八槽conf／plan／driver／gate／submit／PNG／日志／manifest／JSONL冻结只读；无EX007／编辑保存／升级下载／归档精简，main仅用户。

## 最新要求：d38b立即交接新主协调并续作

用户UTC约07:17明确“总结当前进度和下一步计划，交接给新agent，让其推进下一步工作”。此授权覆盖本父此前“不再创建接手链”的默认安排；现在在原main-2创建新Pi主协调，送达回执报告后父Pi `01a1d38b-f3ec-77ad-bcc3-808205e370e6`／Orca聊天 `pi_a71bf3a3_9c5e_4db0_ad45_10189a4b5c6d` 停止调度。新主不得再自行交接。第一步核实际PI_SESSION_ID／PI_PROVIDER／PI_MODEL／PI_REASONING_LEVEL，必须 `deng/gpt-6.1-sol/high`。本版Orca Pi启动--model曾创建前拒绝，沿Pi自身配置创建聊天，实际不符先停报告、不换模型。用自身身份 `run-use --id run_3efe904a98f0`；拒绝保回执，不reset／冒用旧父／重启worker。

**当前成果：** parser阶段源 `9ed64b392214c0e1ccf6cfd5eaf1b827d1bc212d` 已父审并集成、普通推送 **dev `b6c02818bdc1913d29dc588a5525edfaf32e7141`**，远端一致；最终157文档／1145链接／41事项／121来源／141报告零错。原字节21源3107行／58点／12虚表／27窗671指令及Bool217行独立核；原r2输出57/58点、唯一缺a8dfab，原汇总KeyError保留。已证F仅打开登记、mask6读终止统一返回1不区分EOF与同掩码读错误、各类转换false／回退赋值false／int clamp true分别限定、autoexec同对象LF后append和跨阶段清文本分开。四离线子题和第八59图／Status文件名八计数／原四wait与join沿已验范围复用。EX003／005、原Task和41事项不结。

**新主必须完整接原历史：** 本父完整原JSONL为 `C:/Users/rikideng/.pi/agent/sessions/--C--Users-rikideng-orca-workspaces-pt_renew-main-2--/2026-11-13T06-15-26-956Z_01a1d38b-f3ec-77ad-bcc3-808205e370e6.jsonl`。程序化完整流读全部用户／assistant／工具，image.data解码核SHA或筛字段，不打印base64；本父最后创建／送达／停止回执会追加，核精确边界及尾部即可。不能以本文件或压缩摘要代完整原历史，不改原件、不复制整套现场。复用audit_history_stream.py的scan，不运行其覆写历史主入口。上一父d34c已完整218条／1501245字节／SHA504f9a83…f9a45；原worker已全流读至3066条／146718067字节／SHA67cb6c1c…13397，235image核SHA，活动追加不据旧SHA判污染，计量coordinator-d38b-history-audit.json。新主完整读AGENTS／本HANDOFF／探索规则／清理通知，核实时Git／远端／原worker，再报告接续并工作。

**唯一在研与最新实际入口：** 原Pi `01a1cb98-e57e-75d0-9b06-c40a941eaaf0`／Task `task_db06ca9d4229`／Dispatch `ctx_ed7b7e9ec944`／终端 `term_cb09ddcf-d398-4302-b953-639d97951adf`／研究树 `explore-ex001-observer`／分支 `research/ex003-live-navigation` 沿用，07:18实核ready/live、HEAD b6c0281且干净，尚无autoexec消费者新提交。06:59:39原assistant EPROTO TLS错误及不完整codemode无执行回执保持；`msg_449dac0d877b`沿原会话续接后07:02:46 inventory实际exit0，未重启。原worker发 `msg_5f1b4474926a` 已定位注册R8→`1403a8cb0`原bytes c20000/ret0，不是实消费体；`abe7c0`全局对象非空跳分配，否则取已注册autoexec Section传`abe210`构造并保存；构造读Section+38，取Control+17f并检查+17e，可跳abe485绕Section文本，CLI8317b1写17e=1。abe461先复制临时字符串，abe46f传对象+10到ab2460安装辅助。不能将noautoexec推广为禁止整个对象或所有其它来源。

**当前父审／后续计划：** 已独立核新目录 `ex-005-autoexec-consumer/` 的registration-callback-entry1行、init69、constructor244、noautoexec CLI42共356缓存行原bytes／PE映射／解码，证据协调树 `autoexec-consumer-parent-preliminary.json`。这仅是入口初审，未集成结论。`msg_eb569deeb6ac` 要原Pi只补ab2460安装辅助自有复制、abe7c0实际初始化调度、17f CLI精确名称／取样时点，约07:25–07:40先交有证专题HEAD或具体缺口（原06:55起30–45分钟，不因TLS／交接重计）。07:18已见本新证据目录新增function-install-helper.json、function-init-scheduler.json、entry-references.json、flag17f-context-view.json及原工具回执，**本父未审这些最新材料，不能称已证**。新主先读它们与原worker最新回执，沿原Dispatch取得阶段提交，父审原bytes／连续分支／必要虚槽后统一待办／主题／HANDOFF入链，文档检查，独立分支no-ff合dev普通推送。只读旧缓存，不运行覆写原ROOT脚本；不重做根／DFT／菜单，不扩所有-c／prerun／exit组合、完整DOS shell、视频模式／适配器／截图方案。特殊词法／locale／溢出／异常流、DoubleHex／Path／Multival／回调与历史API/IO仍保留，静态不补现场执行。

**持续授权：** 含原worker最多5子agent，4新增子Task已succeeded但structured会话保留/unverifiable不证明退出，不自动再派／重启；全部Pi／deng／gpt-6.1-sol／high覆盖默认GLM。新主不是子agent名额。总窗仍UTC2026-11-13 **03:45:01.1736239–12:45:01.1736239**，**12:35:01.1736239起只收尾**，准备／审核／交接计时不重计。仅EX003／005定向静态，无新候选／GO／现场；若实机先具体缺口／最小隔离方案／预算／必要工具审，再全新候选／独立GO，唯一原Pi操作者，每段60分钟至少7分钟收尾及公开门／逐键新图actual read／拒绝120秒／原创建者四wait和join／FILETIME原整数保持。旧八槽及原安装板库/conf/plan/driver/gate/submit/PNG/日志/manifest/JSONL冻结只读。无EX007／编辑保存／升级下载／归档精简，main仅用户，忽略材料不提交，不强推／跳钩子。

## 当前主协调d38b：parser阶段已父审，沿原Task继续消费者静态链

UTC2026-11-13约06:16，新主Pi `01a1d38b-f3ec-77ad-bcc3-808205e370e6`／Orca聊天 `pi_a71bf3a3_9c5e_4db0_ad45_10189a4b5c6d` 已实核环境为 `deng/gpt-6.1-sol/high`，以自身身份成功 `run-use --id run_3efe904a98f0`。父d34c最后创建回执 `prompt.outcome=journaled`，其原JSONL末条UTC06:15:42明确停止调度；本主已接手，不再创建接手链。完整读本树AGENTS、本HANDOFF、探索流程和清理通知；接手fetch／ls-remote实核dev与远端同为 `9cdf26b4ecb0dcc51706cae55933db51dc34987d`、干净。下方“最新要求d34c立即交接”等为已完成的交接记录，当前事实以本节为准。

**历史原件核验：** 只调用既有 `audit_history_stream.py` 的scan函数，未运行其旧主入口。父d34c完整原JSONL **218条／1501245字节／SHA `504f9a83a8515812ecaacfe9d80af92c264e623edb0fa928561b9656720f9a45`**，含完整用户、assistant、工具、最终创建送达回执及停止声明；原worker读至 **3066条／146718067字节／SHA `67cb6c1cef89d30f3f330d4602e5da296ce23e48c08f87fb2998218567b13397`**，235个image块解码核SHA。活动记录后续可追加，不据旧边界SHA判污染。派生计量 `.local-analysis/config-path-incident-20261112/coordinator-d38b-history-audit.json`；原JSONL只读，未复制整套现场或打印base64。

**原Task当前检查点：** `task_db06ca9d4229`／`ctx_ed7b7e9ec944`／原Pi `01a1cb98-e57e-75d0-9b06-c40a941eaaf0`／终端 `term_cb09ddcf-d398-4302-b953-639d97951adf` 沿用；原Pi回报阶段HEAD `9ed64b392214c0e1ccf6cfd5eaf1b827d1bc212d`，父实核研究树 `explore-ex001-observer`／`research/ex003-live-navigation`同HEAD、干净。原Pi交付后有意停轮，自动finished告警不证明进程退出，不重启、不整体worker_done；四新增子Task已succeeded、structured会话保留且活性unverifiable，不自动再派。阶段消息 `msg_54473e5f1c07` 已由d38b承接；此前接续 `msg_1491becf0fa9` 和原停轮告警均保留。

**parser阶段已独立父审并纳入本次集成交付：** 原Pi仅改既有配置专题，77插入／3删除。父读全文、核类型／引号／空白等新增语句；原 `parser-setter-proofs.json` SHA仍为 `ec41f391f9cfbfaf9fd8b1443d9ebcf306e32d58cc1f29ef6f526422274bf883`，21源／3107缓存行、58关键点、12虚表组和27连续窗671指令原bytes／映射／解码一致。另核Bool辅助217行与4个字符串原字节；只读解析原r2的27数组671地址，58点中覆盖57点，唯一缺 `0x140a8dfab`，与原汇总KeyError相符，保留其exit1不称58点独立r2全过，不重跑全程序。父证据为 `.local-analysis/config-path-incident-20261112/parser-setter-d38b-parent-review.json` 和 `parser-setter-d38b-delivery-review.json`。原文档检查157／1133／41／120／141零错，EOF空行diff1修后diff0回执均已读；EXE及真实U／旧第八profile conf摘要不变只按迟后观察范围。父补齐EX-005双向链接／主题／索引／默认根接口并修正旧笼统未知，实际dev集成HEAD以Git为准。本轮首次入链检查发现新parser锚点附近缺EX-005回链，已在该段首补齐后重检；失败保留。父首轮leaf无rva字段KeyError、PS5.1 Get-Date -AsUTC失败、Windows glob错误及本轮codemode拼接SyntaxError零工具调用保留；原报告／JSONL不覆盖，不bootstrap或下载。

**下一步定向范围：** 沿原Task／Dispatch／Pi核autoexec已注册Section_line文本到初始化消费者的直接链、`-noautoexec`字段守卫及取样时点；入口优先复用 `3c40cc..3c40e1` 注册片段的回调参数、已有命令行和启动缓存，不重做根／DFT／菜单，不扩视频模式／适配器／截图方案或完整DOS shell。只改现有配置专题、本树新独立证据，不动共享待办／HANDOFF／索引；30–45分钟先交有证范围和精确未知，阻塞则有界报告，缺材料／须实机先方案，不自行运行。共同mask6终止不区分EOF与同掩码读错误、各类false及autoexec字符串追加的已证结论复用；完整词法／locale／溢出／异常流、Double／Hex、Path规范化、Multival一致性和回调效果继续留EX-005，不以字符串合并推成实际执行，不结Task。

**持续授权：** 总窗仍UTC2026-11-13 **03:45:01.1736239–12:45:01.1736239**，**12:35:01.1736239起只收尾**，交接和审核计时，不重计；仅EX-003／005、定向静态，无当前候选／GO／现场。含原worker最多5子agent，全部Pi／deng／gpt-6.1-sol／high覆盖默认GLM，桌面唯一原操作者且当前无GO。若须实机先具体缺口／最小隔离方案／预算／必要工具审核，再全新候选与独立GO；不恢复旧八槽、不升级下载、不归档精简、不做EX007或编辑保存，原件及冻结材料只读。四已集成子题与第八已验范围复用，main仅用户处理。

## 最新要求：d34c立即交接新主Pi并开始续作

用户UTC约06:12明确“总结当前进度和下一步计划，开一个新agent接手，让他开始工作”。现在在原main-2创建新Pi主协调，不等待parser阶段提交；提示送达并报告回执后，本父Pi `01a1d34c-bdc5-716a-b72c-af116dd07d3a`／Orca聊天 `pi_9a242725_a53a_489d_b1e9_a1d9943b42ad` 停止调度。新主第一步核自身实际PI_SESSION_ID／PI_PROVIDER／PI_MODEL／PI_REASONING_LEVEL，必须 `deng/gpt-6.1-sol/high`；本版Orca Pi模型参数曾创建前拒绝，沿Pi自身已核配置创建聊天，不符先停报告、不换模型。使用自身身份 `run-use --id run_3efe904a98f0`，拒绝保回执，不reset／冒用旧父／重启worker。不继续创建接手链。

**现时授权保持：** 含原worker最多5个子agent，只允许互不冲突离线并行，桌面单操作者；4个新增子Task已经各自有界完成并保留structured会话，unverifiable不证明退出，不自动再派或重启。原Pi继续唯一现场操作者资格但当前无GO。总窗仍UTC2026-11-13 **03:45:01.1736239–12:45:01.1736239**，**12:35:01.1736239起只收尾**，准备／审核／交接计时，不因换主延长。范围EX003／005，无EX007／编辑保存／升级下载／归档精简；旧八槽及原安装板库、原conf／plan／日志／PNG／manifest／JSONL只读不复用。若缺证需实机，先最小隔离方案／预算／必要工具审核，再全新候选／独立GO，延时和增员不自动签GO。

**实时检查点UTC06:12：** 协调dev／远端及原研究树均 `9769936334ad4ec3fad1b2ab78ecf0de2ba82dbd`、干净，原Task `task_db06ca9d4229`／Dispatch `ctx_ed7b7e9ec944`／Pi `01a1cb98-e57e-75d0-9b06-c40a941eaaf0`／终端 `term_cb09ddcf-d398-4302-b953-639d97951adf` 为ready/live；研究树 `explore-ex001-observer`／分支 `research/ex003-live-navigation`。原Pi06:08产 `parser-setter-proofs.json`：21源／3107缓存行／58关键点／12表，尚无专题新提交，不称dev已有。`msg_f316d819cc2c` 已要求先有界提交，`msg_c20df77c23fa` 通知即将交接，不等待父继续调度。此交接更新另独立分支no-ff合dev普通推送，精确新HEAD以Git为准。

**已完成并集成：** 四离线子题全部父读全文、关键连续上下文及独立原字节审核，最终157文档／1126链接／41事项／120来源／141报告零错，dev9769936已普通推送。只读打开0da9003→父集成781d6fe，默认根4018735／DFT4becf74／输入链3117186→父集成9769936。结论见现有四专题：默认根三阶段／8候选及F打开登记，DFT启动目录与Block Read记忆名／工作名守卫／命令行后置，PT Reset模式初值与-ro拒绝的条件机制，Windows／IME／SDL／mapper／扫描码／文本BIOS双通道及未知。具体Task／Pi／Dispatch与独占报告见下表，不重复已交四题。第八GUI SYN1.PCB／Tracks5其余七0／59图／四原wait和join及适配25／准备器10项复用，不重做。

**下一步立即做：** 沿原Dispatch取得parser／setter／autoexec有证专题提交和精确HEAD；先读 `explore-ex001-observer/.local-analysis/ex-005-config-source/parser-setter-proofs.json` 与原材料，不运行覆写原报告入口，再按原bytes／映射／虚表／连续分支审核。当前关键接口：文件打开通过后先登记Control+50再逐行，行handler false不传成文件false；读循环mask6终止统一到收尾返回1，尚未区分正常EOF与同掩码读错误，不能写成只有正常EOF成功。清文本只清Section_prop.extra+48和Section_line+38，不清Property当前Value+40；转换失败保留旧值，allowed拒绝可能复制回退+70，int范围clamp、Path／Multival／回调各自限定；autoexec行同对象先LF再append及阶段间清理分开。仍缺完整词法/locale/溢出/尾字符、异常流、Double/Hex、Path全部规范化、Multival子状态和回调效果，按已证阶段收敛，不为穷尽拖延提交。新主独立分支补专题/待办/唯一HANDOFF，文档检查后no-ff合dev普通推送；不整体结原Task或删EX003／005。

**完整历史必须接：** 本父原JSONL `C:/Users/rikideng/.pi/agent/sessions/--C--Users-rikideng-orca-workspaces-pt_renew-main-2--/2026-11-13T05-06-24-325Z_01a1d34c-bdc5-716a-b72c-af116dd07d3a.jsonl`。新主程序化完整流读全部用户／assistant／工具，image.data只解码核SHA或筛字段、不全文打印base64；本父最后送达回执会追加，核精确边界和尾部即可，不用本HANDOFF／摘要代完整原历史。不改原件、不复制整套现场。既有 `audit_history_stream.py` 可复用scan函数，不能运行其历史覆写入口。本父完整读上一父147条／1178079字节／SHA dc572e16…5b8d9含其停止声明；原worker读至2996条／145458174字节／SHA82a2d661…250fa及235image，活动追加不据旧SHA判污染，详 `coordinator-d34c-history-audit.json`。本父三项独立审证据 `parallel-three-parent-byte-review.json`，只读题 `readonly-open-parent-review.json`；初PowerShell派生scope中文问号已修、原失败留回执，父补链首轮缺回链失败后修正全检通过，均不抹历史。新主先完整读AGENTS／本文件／探索规则／清理通知并核Git、远端、原worker，再报告身份、接Run、完整历史边界及当前真实下一步并续作。


## 最新覆盖：允许最多5个互不冲突的子agent并行

用户在d34c会话最新明确“你可以起多个不冲突修改，不同时控制电脑的子agent加快进度，上限为5个”。该授权覆盖此前“不要另建worker”的限制，**最多5个子agent包含原worker**，不再创建主协调接手链；模型仍沿用户既有覆盖 `Pi / deng/gpt-6.1-sol / high`，不恢复AGENTS默认GLM分工。原Pi／Task／Dispatch继续，不重启。当前安排原worker负责parser／Property setter／autoexec；新增至多四个独立分支分别核完整默认根条件、PT的DFT载入消费、历史只读挂载打开模式、EX-003输入事件静态链。各自只改分配的独立专题报告和本树忽略证据，不共写HANDOFF／待办／索引／原配置专题；共享入口由协调统一更新和集成。实际已启动四个新增Pi structured worker，Orca回执均ready；原JSONL会话／model／thinking事件已核全部为 `deng/gpt-6.1-sol/high`，各worker仍须交实际环境及成功工具回执后继续。领取已在 `dev 6c18d3e` 同步，各树先从此点建立，Orca初始分支为Kylineyes/<树名>，规格要求在本树干净时切到下表独立研究分支，不在dev/main开发。

| 离线范围／独占报告 | Task／Dispatch | 实际Pi／工作树／指定分支 |
| --- | --- | --- |
| 完整默认根条件；`docs/dosbox-default-roots-static.md` | `task_d8c060c808df`／`ctx_e08f46de0e5a` | `01a1d35d-7fa7-7540-b046-e4d1e8799c78`；`config-roots`；`research/config-default-roots` |
| PT DFT载入；`docs/pt-dft-load-static.md` | `task_9f8241ada682`／`ctx_2d6ca669a604` | `01a1d35d-802b-7329-9a9e-48f992257f5f`；`pt-dft`；`research/pt-dft-load-static` |
| 历史只读打开模式；`docs/legacy-readonly-open-static.md` | `task_187604f25201`／`ctx_da3215a4b70e` | `01a1d35d-7ff3-72e4-ae8d-4e46727d2e84`；`readonly-open`；`research/readonly-open-static` |
| 输入事件链；`docs/legacy-input-event-static.md` | `task_e42e49c40a7d`／`ctx_91b6f0840e5a` | `01a1d35d-8022-7429-a399-06a4a1892e2e`；`input-chain`；`research/input-event-static` |

四树均在 `C:/Users/rikideng/orca/workspaces/pt_renew/` 下，证据各自 `.local-analysis/config-roots/`、`pt-dft/`、`readonly-open/`、`input-chain/`；不改共享入口，各有界子Task结束才独立结算，不能整体结原Task。原Pi消息 `msg_45c7fb10e10c` 确认没有待办未提交改动且只写配置专题，完整默认根移交只读缓存。新Pi子题交付陆续形成：历史只读打开 `0da9003341f78ed5c6ac07877a37a5c49481e51b` 已父读全文并独立核22报告13029行原字节／PE-MZ映射、7输入摘要及原worker原图回执；正在本集成分支补索引／主题／EX005回链，合dev后以实际Git为准。条件机制为PT菜单探测Reset取全局模式、初值2与固定DOSBox-X普通目录只读拒绝access1/2相容；历史实际AL／驱动字段／CF／AX仍缺，不称唯一根因，原EX005不结。父证据 `config-path-incident-20261112/readonly-open-parent-review.json`，原worker标准文档检查仅因未入索引失败，父补齐后重新全检，不抹原失败。DFT `4becf741b540a167ab84e2d14aeeab2e7ccfccb7`、输入链 `3117186c626a4391ca931d62541436149a3b256f`、默认根 `40187352e67a7d13eefb9e7c175ca4c9abe7b9fb` 已父读全文，在独立集成分支审查入链，合dev后以Git为准。父证据 `config-path-incident-20261112/parallel-three-parent-byte-review.json`：输入43文件20328映射行／消息双表／mapper虚槽／留存15段120指令原bytes；默认根116锚点／48报告锚点及84直接目标独立算一致；DFT10窗2074原解码行／143物理槽／关键守卫／原日志10次DFT尝试和原件摘要均核。线性数据行不算可达指令，静态分支不补历史运行值。默认根表明确C0/C1、defaultconf三层、Uflag/Q、F为打开登记；DFT区分Block Read记忆名与有条件工作名、命令行后置；输入链保留IME/HKL/实际消息/运行绑定/IRQ-PT/INT33未知。三worker文档检查的唯一未入索引失败原回执保留，父统一补链后全检。原parser／setter继续，四新增Task仅各自有界子题已结，主Task／EX003／005与41事项保留。

下一步先审原Pi parser/setter/autoexec精确提交，与默认根阶段清文本/登记接口交叉；缺全消费或具体现场值仍记未知，不据静态通过自动创建候选/GO或删项。

当前最多5子agent覆盖保持；已完成子题的保留structured会话不代表已物理退出，不自行重启或再派超上限。新增4个均无桌面控制资格，唯一原操作者也没有新GO。


**全部新增任务仅离线只读分析原件，不能启动目标、GUI、控制服务或桌面请求，不自行派子agent／下载升级。** 桌面仍仅原操作者且须全新候选／独立GO；允许并行不等于同时控制电脑，不改变原件保护。总窗口仍UTC2026-11-13 03:45:01.1736239–12:45:01.1736239，12:35:01起只收尾，不因增员延长。Orca当前Pi启动不支持模型参数，沿已经核实的Pi自身配置启动并在任务第一步强制核四PI字段与原JSONL；不符即停报告，不擅换模型或重复失败启动。文档检查后独立分支no-ff合dev普通推送，main仅用户处理。


## 新主已接续：d34c身份、原Run与完整历史核验

UTC2026-11-13约05:07，新主Pi `01a1d34c-bdc5-716a-b72c-af116dd07d3a`／Orca聊天 `pi_9a242725_a53a_489d_b1e9_a1d9943b42ad` 已实核环境 `deng/gpt-6.1-sol/high`，以自身身份成功 `run-use --id run_3efe904a98f0`。父Pi d2e8的创建提示回执为journaled，父原JSONL末条05:06:40明确停止调度；不再创建接手agent或现场worker，不重启原Pi。**当前总授权仍为UTC2026-11-13 03:45:01.1736239–12:45:01.1736239，12:35:01.1736239起只收尾**；下方各旧“当前协调”／旧截止及待创建文字只属历史，不覆盖本节及紧随的延时覆盖。

已完整读取AGENTS／本HANDOFF全部329行／探索规则／清理通知。fetch和ls-remote实核接手dev／origin均为 `fe8055c52b73f43a6cacbef182c8fe67ee40800f`，接手干净；原研究树 `research/ex003-live-navigation` 实核 `8af90a180a089db5bfb0078109f3a9ec66a2c600`、干净，原Dispatch `ctx_ed7b7e9ec944` 为ready/live，终端当前显示同原模型high、仍在Property解析研究。未有新阶段提交，不把在研成果称dev已有。接续消息 `msg_b186e93aa087` 已沿原Dispatch送达，原Task／Pi／终端全部沿用。

复用既有脚本的scan函数而未运行其历史覆写入口，对父d2e8完整原JSONL流读 **147条／1178079字节，SHA `dc572e16abd65ee4bd3e5fc8b02d68ca92c4a4b606dc28308548e1cbdfe5b8d9`**，核尾含创建／journaled／父停止调度声明，父本段无image块。原worker完整流读至 **2996条／145458174字节，SHA `82a2d661c974cff71ff60f3c99830255938aff64b30acc575360bbbf531250fa`**，235个image块全部解码核SHA；随后原记录继续追加，不据该边界SHA判断污染。逐记录、角色／模型／工具与历史失败计量见本机 `.local-analysis/config-path-incident-20261112/coordinator-d34c-history-audit.json`；没有改原JSONL、打印base64或复制整套现场。父和更早核验边界仍按下文保留。

**正在推进：** 原worker继续parser／Section虚表／Property setter／有效无效覆盖／autoexec与全部默认根条件定向静态，形成有证阶段后交精确HEAD、调用链和剩余未知；新主先审专题／待办增量与原字节证据，再文档检查、独立分支no-ff合dev普通推送。当前仅协调／离线，不新候选／GO／现场，不下载或安装升级；若缺材料或须实机，先报告具体缺口与最小隔离方案／预算／必要工具。第八59图／四原wait和join及25／10项验收复用，EX-003／005整体和41事项保留；原件保护、旧槽只读、每段60分钟／至少7分钟收尾、单操作者及全部现场门保持。


## 最新覆盖：立即交接新Pi，电脑控制延长4小时

用户UTC约05:04最新明确“你创建新agent交接过去，电脑控制时间延长4个小时”。**立即创建新Pi主协调，不再等待当前parser／setter阶段完成。** 在已登记03:45:01.1736239–08:45:01.1736239的5小时基础上延长4小时，当前总窗口为 **UTC2026-11-13 03:45:01.1736239–12:45:01.1736239**，**12:35:01.1736239起最后10分钟只收尾**；准备／审核／交接计入总时长，不从现在另起4小时，不复活任何旧槽／GO。下述08:35／08:45及“阶段完成后再创建”仅为历史安排，受本节覆盖。

即将交接父Pi `01a1d2e8-fabe-7285-9ddd-e858ff2195de`／Orca聊天 `pi_f1825819_80dc_4d71_8ea7_f11cf8c6b27a`，实际 `deng/gpt-6.1-sol/high`。新主第一步核PI实际四字段必须同覆盖；本版Orca Pi启动--model曾创建前拒绝，沿Pi自身配置创建聊天，实际不符先停报告、不擅换模型。新主用自身身份 `run-use --id run_3efe904a98f0`，拒绝保回执，不reset／冒用本父／重启worker。送达提示回执报告后本父停止调度；新主不要再创建接手agent或新现场worker。立即完整读取AGENTS／本HANDOFF／探索规则／清理通知，核实时Git／远端及原worker；未集成成果不当dev已有。

UTC05:04接手前核：协调dev `03a49bb4cc43502b4aa40bcf5aef48ce51f791a3`、研究HEAD `8af90a180a089db5bfb0078109f3a9ec66a2c600`均干净，原worker ready/live；本次交接更新将另以独立分支no-ff合dev普通推送，实际HEAD以Git为准。原Task `task_db06ca9d4229`／Dispatch `ctx_ed7b7e9ec944`／终端 `term_cb09ddcf-d398-4302-b953-639d97951adf`／Pi `01a1cb98-e57e-75d0-9b06-c40a941eaaf0`保持，树 `explore-ex001-observer`、分支 `research/ex003-live-navigation`。最新消息 `msg_f06fa181e9d1` 已通知立即交接／新截止，仅继续当前parser／setter／autoexec定向静态和阶段文档交付；未结Task不worker_done，自动finished不证明退出、不重启。

本父完整原JSONL：`C:/Users/rikideng/.pi/agent/sessions/--C--Users-rikideng-orca-workspaces-pt_renew-main-2--/2026-11-13T03-17-26-334Z_01a1d2e8-fabe-7285-9ddd-e858ff2195de.jsonl`。新主必须程序化完整流读全部用户／assistant／工具，image.data解码核SHA或筛字段，不全文打印base64；父最后送达回执会追加，核边界和尾部即可。不以本HANDOFF／压缩摘要代完整原历史，不改原记录，不复制整套忽略现场。上一父完整181条／1500385字节／SHA62b0a33a…fd4与原worker2834条边界及235图片核摘要见下文及 `coordinator-d2e8-history-audit.json`；活动worker追加不据旧SHA判污染。

**当前成果与下一步：** 第八59图／Status文件名八计数／四原wait和join已父最终验收，离线交付3acc5ed已集成；适配器25/25／准备器10/10复用。配置路径静态阶段8af90a1已父审并集成至6fd0551，入口守卫／早期用户源预读及条件序列化／后续显式和最终回退部分已沉淀，windir只判断null指针的修正已入dev。EX-005的Property保留、有效无效覆盖、autoexec和完整默认根条件仍待worker正在研究；下一步先核其最新原回执／精确提交与有证未知，审阅现有专题／待办增量，文档检查后独立分支no-ff合dev普通推送。固定PE SHA a82adc…0832，r2／Capstone只读原字节定向，REA后端因Ghidra12.2／JDK21不匹配12.1.x／JDK25门不可用，用户仅询问含义，**未授权具体升级或安装方案**；module5.0.7与metadata5.0.9分字段保留。不重复已验菜单／59图／25／10项。

EX-003／EX-005整体与41事项保留。当前无新候选／GO／现场；若静态缺证确需实机对照，先审最小隔离方案／预算／必要工具，再全新候选／独立GO，延时不自动签GO。每段最多60分钟至少7分钟收尾；单操作者／公开门／每键新图实际read／拒绝120秒／原创建者四wait和join／FILETIME原整数保持。旧八槽和原conf／plan／driver／gate／submit／PNG／日志／manifest／JSONL及原安装板库不改；无EX007／编辑保存／归档精简，main由用户处理。

## 当前有效授权：新5小时继续EX-003／EX-005

用户最新明确“继续推进事项，你可以控制电脑5个小时”。按主协调首次核表登记 **UTC2026-11-13 03:45:01.1736239–08:45:01.1736239**，**08:35:01.1736239起总最后10分钟只收尾**；准备、审核和工具修正计入，不叠加或恢复此前8小时／旧GO。当前协调仍为Pi `01a1d2e8-fabe-7285-9ddd-e858ff2195de`／`deng/gpt-6.1-sol/high`。首次核协调与远端dev `f0cfb307acdbc2a034739c3ebfb052f0eb624bc9`、研究HEAD `3acc5ede7d9750351ef2d8f060da20d625ac2db3`均干净，原Dispatch ready/live。

消息 `msg_7cccae18bf31` 已沿原Task／Dispatch送原Pi，恢复同会话研究，不创建／重启agent。**第一段推进已有[剩余配置来源方案](docs/legacy-dosbox-configuration.md#remaining-configuration-plan)：** 先复用本机同版本材料／分析库，定向核固定DOSBox-X b6abbd5的单-conf入口、默认／用户／程序／cwd来源选择和实际目录API、解析顺序／同键覆盖／autoexec追加或替换。先报告可复用材料及精确缺口，再有据继续离线；同commit源码也须保持源码／固定二进制／实机证据范围区别，不以帮助或隔离环境变量替代实际实现。阶段结论写现有专题和EX-005／003待办，不重复已验菜单／59图或25／10项，不新建同义事项。

**新5小时允许继续必要电脑控制，但此刻尚无新现场候选／GO。** 若来源规则仍缺证而确需实机对照，原Pi先交最小隔离对照、预算及必要工具修改供父审，然后才全新候选／独立GO。每现场段仍最多60分钟、至少7分钟正常收尾；原单操作者、公开门、每键新原图实际read、拒绝后120秒静默、原创建者四wait／线程join保持。旧八槽／旧GO只读不复用；原安装／用户板库／冻结conf、plan、日志、PNG、manifest、JSONL不改。无EX-007／编辑保存／归档精简授权。原Task和41事项保留，不整体worker_done。下述“只离线沉淀／有意暂停／旧8小时截止”是当时检查点，当前执行范围以本节新授权优先。

## 用户最新要求：当前阶段交付后新Pi主协调接续

UTC约04:59用户明确要求：当前推进完成后总结进度和下一步，新开agent交接并继续推进。当前协调先等原Pi正在做的parser／setter／autoexec定向阶段形成有证可交付检查点，独立审阅、必要修正、检查并集成，再在本唯一HANDOFF更新最终进度和计划；随后在同main-2新建Pi聊天，交付本父完整原JSONL，送达回执确认后停止调度。不以“阶段完成”冒充EX-005全部完成，不提前创建多个主协调。原worker已收到 `msg_0abbad791b8e`，保持同Pi／Task／Dispatch／终端，阶段提交后仅离线保留等待续接，不整体worker_done、不重启或另派。

本父完整原JSONL为 `C:/Users/rikideng/.pi/agent/sessions/--C--Users-rikideng-orca-workspaces-pt_renew-main-2--/2026-11-13T03-17-26-334Z_01a1d2e8-fabe-7285-9ddd-e858ff2195de.jsonl`。新主协调必须程序化完整流读全部用户／assistant／工具记录，大image.data筛字段或解码核SHA、不全文打印base64；最后交接回执会追加，核精确边界和尾部，不以HANDOFF／压缩摘要代完整历史，不复制整套忽略现场。新主第一步核PI_SESSION_ID／PI_PROVIDER／PI_MODEL／PI_REASONING_LEVEL，必须实际 `deng/gpt-6.1-sol/high`，不符先停报告；沿Pi自身配置创建聊天（此Orca的Pi启动--model曾创建前拒绝），不擅换模型。新协调以自身身份run-use原 `run_3efe904a98f0`，拒绝保回执，不reset／冒用本父或重启worker。原5小时UTC08:35:01.1736239起只收尾、08:45:01.1736239截止，不因换主延长。此处只是已授权交接安排，实际新agent尚未创建，阶段尚在推进。

## 当前静态研究检查点

原Pi阶段交付 `8af90a180a089db5bfb0078109f3a9ec66a2c600` 已在协调独立分支 `docs/integrate-config-path-static` 审阅集成。固定PE正常单-conf继续路径存在首次用户路径预读／条件序列化，以及后续显式解析／最终默认回退两个阶段；不能用最终跳默认推“显式-conf从不触用户源”。入口23点／RTTI3点及五份原指令清单逐原bytes／PE节映射核过，关键上下文另审；清Section两个文本字段不等于恢复全部Property默认。父收紧windir回退说明：固定点判断返回指针null，不擅称非null空字符串亦回退。父证据 `.local-analysis/config-path-incident-20261112/config-path-stage-parent-review.json`，专题[两阶段静态结论](docs/legacy-dosbox-configuration.md#fixed-config-path-static)。原worker继续parser／setter、有效无效覆盖、autoexec及完整默认根条件，无目标／GUI／配置变更／候选GO；EX-005／003与41事项继续未结。REA因Ghidra12.2／JDK21不符合当前后端12.1.x／JDK25门而不可用，未升级安装，继续已有r2／Capstone；后者module5.0.7与metadata5.0.9分别保留，不混称。

本文件是协调agent的唯一接手入口。**用户要求的新Pi聊天已创建、完整原始历史已交接，父Pi已停止调度。** 当前主协调Pi `01a1d2e8-fabe-7285-9ddd-e858ff2195de`／Orca聊天 `pi_f1825819_80dc_4d71_8ea7_f11cf8c6b27a`，实际环境 **deng/gpt-6.1-sol/high**，UTC2026-11-13约03:18以自身身份 `run-use --id run_3efe904a98f0` 成功。交接父Pi `01a1d2a5-5798-745c-bb3b-fa3af5b3ac16`／聊天 `pi_ff2086f4_5a5f_4496_88b2_84319756a5dc` 已报告提示journaled并停止调度，仅作只读审计来源。Orca此版Pi启动--model曾创建前拒绝，本次沿Pi自身配置创建聊天，接手实际模型符合用户覆盖。完整读AGENTS／本文件／探索规则／清理通知，fetch与ls-remote确认协调dev和origin/dev均为 `09bc769476d3e7549d54f34f97ec32a3083a4c62`、接手时干净。原worker同Task／Dispatch／终端为ready/live，研究HEAD `4dc19845e997f4e2241204aa72fda4a386bd4fc6`、接手时干净；未集成交付不当dev已有。**不创建接手agent或现场worker，不重启原Pi、不恢复旧槽。** 当前只续第八离线审计／专题待办沉淀和完整配置来源剩余最小离线核验方案；消息 `msg_9b723a8d4cd7` 已送原Dispatch，不新候选／GO／现场。原8小时05:04:51.2986127Z起只收尾、05:14:51.2986127Z截止不延长。

新协调只读完整流读父原JSONL至181条／1500385字节，SHA `62b0a33a1b6b41614df8125226625506e1062059bc0bfcaeed715e5730b31fd4`，含父最后送达回执与停止调度正文；5个image块均解码核SHA。原worker完整流读至2834条／143551990字节，SHA `87d0dc5db87f4cffeab9b450e604fd92d88e76595a3655618a25ee512fcad565`，235个image块解码核SHA；第八原143234003字节前缀SHA仍为 `72886f3185029a498339400db4d0b1b9bdfcf9d7a02892447947cc9d3f6c9308`，后续追加不据旧全文件SHA判污染。上一父4011166字节／SHA2395ba2a…ce90也复核一致。逐记录计量仅作派生审计，见 `.local-analysis/config-path-incident-20261112/coordinator-d2e8-history-audit.json`，不代完整原历史、不复制整套忽略现场。已验59图／Status／原四wait和join及25／10项离线测试复用；先审原Pi最新专题／待办精确提交，再独立分支检查、no-ff合dev普通推送；EX-003／005整体未结。

第八离线专题／待办交付 `3acc5ede7d9750351ef2d8f060da20d625ac2db3` 已由当前主协调独立审阅并在 `docs/integrate-eighth-status` 集成。新增证据只读复核于UTC03:31:36通过：59PNG与父最终审计集合／SHA一致，并逐步骤匹配本第八原JSONL image回执；14轮落盘／实际read双时标、28份trace共5329样本连续序号／精确PID+HWND／无API失败／RPC后100ms覆盖及30冻结均通过。冻结driver原文确认target和控制服务都调用 `service_environment`；不能据隔离USERPROFILE／APPDATA等推出KnownFolder API实际取径，也不能据用户配置U已冻结推出已加载／未加载。父审计 `.local-analysis/config-path-incident-20261112/eighth-delivery-parent-review.json`。结论已落入[第八固定状态](docs/legacy-dosbox-configuration.md#eighth-status-conclusion)和[剩余配置来源最小离线方案](docs/legacy-dosbox-configuration.md#remaining-configuration-plan)，EX-003／005与41项队列保留。原Pi交付后有意停轮，自动finished提醒不证明进程退出，不重启或整体worker_done。当前只保留该已知来源清单／方案，没有执行新定向逆向、目标运行、配置变更或新候选／GO；下一步若推进需先明确缺失分支证据，旧八槽不复用。

UTC2026-11-13 **03:04:33** 新协调父最终审计确认：**第八EX-005命名Status有限现场已正常完成。** 原Pi仅按本槽GO（02:27:07.913678–03:27:07.913678，03:20:07起只收尾）执行；Information首项新guest后单Up、Status末项新guest后Enter，pt012实际STATUS显示工作文件 `SYN1.PCB`，Arcs0／Components0／Fills0／Holes0／Pads0／Strings0／Tracks5／Vias0，Library `TRAXSTD.LIB`／Current Path `C:\PT`。父实际read pt010／011／012及唯一Esc后的pt013，确认返回无菜单板图。45host＋14guest共59PNG全匹配本第八原JSONL image字节SHA，59审核；47包含13命名键及额外初始化Snapshot1，正常X／WaitExit／Stop各一次，无stopped-error。target37196于03:00:20.443168、control3260于03:01:05.033490、driver32440于.043388、owner42596于.0555982分别原wait0，PID／FILETIME／映像／原HANDLE／Popen身份逐字段相符；owner投递线程五秒内join真/error null、observer join真。旧400／安装99／本runtime99／input1复核一致，NEWFT不存在；不外推外层隐藏PowerShell退出。父最终证据 `config-path-incident-20261112/eighth-parent-final-audit.json`，阶段／首图证据同目录eighth报告；原Pi仅离线沉淀专题／待办，消息 `msg_9c8e0ebb0ad7`，不新候选／GO／现场。**EX-005完整配置继承、EX-003完整IME／队列／INT33条件仍未知，整体Task不结、不删事项。** 原8小时仍至 **05:14:51.2986127Z**，**05:04:51.2986127Z起只收尾**，交接和有限成功不延时。适配交付559dcb0父25/25、显式双冻结准备器4dc1984父10/10均已集成；第八30冻结／99runtime／1input，plan `856a20de794a5d239689aee5c151d3d4038070a3741c84a7a27279c6883b730c`、conf `dffab58083b64deacfdac608fbc901e7890b5b25c0073d4dccc80f6478a97507`。旧八槽／GO不复用，原件保护和归档精简暂停保持。

用户此前明确“运行，这次有8个小时的控制时间，你可以控制电脑”。按本协调首次核表登记 **UTC2026-11-12 21:14:51.2986127–2026-11-13 05:14:51.2986127**，**05:04:51.2986127起总最后10分钟只收尾**；准备、工具修正和审核计入8小时，单段仍最多60分钟且至少7分钟正常收尾。范围接续 **先EX-003、后EX-005**，不开展EX-007／编辑保存。沿原Pi／Task／Dispatch，先完成第五离线文档与投递链修正；`3da62d1` 已由父审查、独立集成并在协调树46/46复测通过，下一步按已批准全新第六EX-003候选执行；**第六新GO已签并交原Pi：UTC2026-11-12 23:25:59.260480–2026-11-13 00:25:59.260480，00:18:59.260480起仅收尾**。第六已正常完成Information进入／唯一Esc返回，50图本轮回执及四原wait0／投递线程join已父独立核实，最晚UTC00:12:06结束，早于业务截止。本次第六有限成功的专题／待办交付 `daa481334c950bf247b72b098ffa5a7fbccb989c` 已由父审查集成，结论见[第六有限导航](docs/native-menu-calibration.md#sixth-navigation-conclusion)。EX-005原逐Down路径约19–20轮、保守57–65分钟超53分钟；现已定向证明固定菜单首项Up会环绕至末项Status，公开命名up假回放为VK_UP，父独立核原451行字节／菜单7项支持14–15轮最小方案，真实消费仍需新guest。原Pi交付的显式named-status／七CONFIG探针／上下文门及假driver修正 `768dd07cdf73422007296b8dd22591f1ce42d802` 已父审并在协调树32/32通过，源文本及旧400／安装99一致；第七EX-005独立候选已父审，**新GO UTC2026-11-13 00:57:45.743166–01:57:45.743166，01:50:45.743166起仅收尾**，消息 `msg_73e37898d2a6` 已交原Pi唯一入口启动；第七因实际每轮约4–7分钟，仅逐图到Edit后判断预算不足，已提前正常X／四原wait0／投递线程join，父最终核26图及原件通过；未发Down4／Information／Up／Status，EX-005 GUI文件名与计数仍未取得。父已补核客体落盘与实际模型read双时标，并从本机Pi1.5.2二进制确认内置PowerShell执行层 `windowsHide:true`／原child wait；已授权原Pi先离线实现隐藏、同进程、只读、有界文件等待的最小适配与合成测试，不新增常驻helper／控制连接。原Pi已完成合一适配器WIP：`tools/legacy_file_step.js`／`tools/Wait-LegacyFileStep.ps1`，20项离线JS／真实隐藏PS测试通过，真实codemode无GUI烟测待补。父初审发现JS在任何写入前缺同树plan／冻结适配器归属门，已发 `msg_e8c176688f2a` 要先读plan核slot／身份和两适配器冻结，再写当前实际观察审核／唯一packet；补错路径、错身份、未冻结零写测试。当前修正未最终提交／父复测，无新候选／GO，不复用第七。

本次将交接的父Pi **`01a1d184-26bc-7092-be0b-362193a84c8c`**，实际环境 **`deng/gpt-6.1-sol/high`**，Orca聊天 `pi_126b6fef_e05d_4978_a15b_9c2f146bba59`，已自身绑定原Run；更早协调者早已停止调度。上一三小时已到期的历史不改写：第五原客体只到Block→Current→Delete；第三Down已发，迟后宿主可辨Edit但新客体缺，未到Information。120.003507秒静默后四链原wait0不证明正常X／退出原因；helper无原创建者持柄wait，后续方案必须补齐新链，不能追补旧证据。EX-003／EX-005及原Task继续未结。

<a id="baseline"></a>

## 接手基线和最短步骤

本次离线交付包含原研究分支`b14245c`和父审后修正`955d476`，已在独立分支`fix/integrate-offline-isolation`合并并完成协调树28项复测；该分支按no-ff合入dev并普通推送，实际最新HEAD和远端以Git为准。原研究树 `research/ex003-live-navigation` 的离线修复交付为 `955d4764afa73cb3d0e853446400d68637c9d2bb`，第四文档交付为 `73cef6d`；新协调接手时实时 HEAD 为 `46aa746b4b85d418a4756d64b6e296b40272b560`，工作区干净。第五离线专题／待办交付 `63ee71c4eb2e9ed42ca1d067232556425bd29bde` 已由新协调审查集成，保留第五失败及新8小时范围。第六有限导航／原退出文档 `daa481334c950bf247b72b098ffa5a7fbccb989c` 已在独立分支 `docs/integrate-sixth-navigation` 审查集成，原研究树交付时干净。owner自有纯文件投递线程修正 `3da62d12755765e7e30c9c89eb3b2590ba278fc7` 已审查，在协调独立分支 `fix/integrate-owner-submit-thread` 合入并完成46/46复测（新增18、隔离21、真实PS/时段4、预算3），无skip／ResourceWarning；交付源文本一致，旧400／安装99保持。父证据 `config-path-incident-20261112/owner-thread-parent-code-review.json`、`owner-thread-parent-validation.json` 和四组 `owner-thread-parent-*.log`。本结论只覆盖离线／合成与假创建，下一步新第六候选及现场仍需独立审核／GO。协调验证及完整输出为`.local-analysis/config-path-incident-20261112/integration-review.json`和同目录`integration-*.log`；原`resume-verification.json`及前轮`handoff-refresh-20261112/final-state.json`仍保留各自历史范围。main的合并／提交／推送由用户处理。

1. 完整读 [AGENTS](AGENTS.md)、本文件和[探索规则](docs/exploration-workflow.md)，核 `git status --short --branch`、`git log -5 --oneline`、远端 dev，以及活动研究树改动。未集成提交不能当共享 dev 已有。
2. **按新8小时先EX-003、后EX-005。** 第五历史已结算，必要submit投递链修正 `3da62d1` 已父审和协调46/46通过；新方案为owner自有非daemon文件线程，原driver.wait后finally stop/join，不增加helper进程。现在第六EX-003候选已独立审核并签新GO，消息 `msg_49c8f306c808` 交原Pi唯一启动。旧五槽／GO只读不复用，归档精简暂停；业务仍由冻结原submit先validate后排他投递，不直接write业务inbox。
3. 沿下文原 Task／Dispatch／Pi 继续，不重复领取 EX-003、不新建同义 worker、不重启原会话。新协调者使用自己的实际身份，不能冒用原父 Pi `01a1cb92-9f30-71d5-a89b-dca34f1b90e1`；该旧会话只作审计来源。
4. 用户指定Pi／`deng/gpt-6.1-sol high`和单操作者覆盖持续有效；新8小时只接续EX-003／EX-005，准备／审核计入总时长，单段最多60分钟且至少7分钟收尾，总最后10分钟只收尾。旧GO不恢复，不开展EX-007或编辑写入。

远端为 `git@github.com:Kylineyes/pt_renew.git`。直连 DNS 和代理 SSH22 曾失败；已验证进程级 `GIT_SSH_COMMAND` 显式指定 `HostName=ssh.github.com`、port443 和 `HostKeyAlias=github.com`，经 Git 自带 `C:/Users/rikideng/scoop/apps/git/current/ucrt64/bin/connect.exe -H 127.0.0.1:10808 %h %p` 可 fetch／push。保留主机密钥检查，不改全局配置；推送中断先查远端再普通重试，不强推，不把未确认写成成功。

<a id="capabilities"></a>

## 当前产品能力与严格边界

已发布 **v0.11.0-alpha 是只读包**；dev 另有自由 FT 编辑和受限另存，未发布新的编辑安装包。相同版本字符串不证明能力相同，用具体源码／EXE 摘要及入口判断。

| 范围 | 已有能力 | 保持的限制 |
| --- | --- | --- |
| PCB／视图 | 已覆盖记录严格载入、图层、选择属性、定位、测量和端点捕捉，正式 `pt-pcb-check` | 字形／部分轮廓近似，代码页／旧格式不全，CLI 解析不证明原软件兼容 |
| LIB／NET／铜 | 只读库浏览、受限 NET／NETDEF、引脚映射及保守几何分析 | 未实现元件放置／替换、库写入、完整 DRC、布线、生产输出 |
| 已载入自由 FT | 整数 mil 整线移动／删除、Undo／Redo、保存点和未保存保护 | 元件内及其他类型只读，宽／层／extra 不可改 |
| 普通另存 | 保原字节，只补四坐标词或删除 FT；新目标、临时文件后不覆盖发布 | 不覆盖原件或已有文件，Ctrl+S 覆盖未开放；保存点不重绑输入、不清历史 |
| 内部 Created | 身份／历史、预览／提交、显式编码／预检／writer、画布和 MainWindow 显式另存闭环 | 参数须显式，`trackPlacementUserEntryAvailable()` false；正式菜单／F3／P→T 禁用，默认 MainWindow／writer 拒绝 Created，新增遇 NETDEF 拒绝 |

内部新增约束：整数 mil，端点 ±1000000、宽 1..1000000、层1／6、零长拒绝，无隐含取整／吸附。总文件64MiB、语法记录最多200000（含COMP／ENDCOMP／内部记录／ENDPCB）。这些是当前工程规则，不是已恢复的全部原格式限制。原 AUTOTRAX 自建单线保存重开和默认 FT 编码仍缺；静态 extra 结论不替代样例、不解除铜覆盖保守策略或正式新增门。

<a id="validation"></a>

## 已有验证与适用范围

产品 `src/`、根CMake／预设沿用已测`d2ee381161fdb444255f7db931aa1f1290aa5bd7`基线；本轮先完成第五离线审计文档，既有28项修复／第四9例协议结论复用；必要submit/helper原创建者链修正须另跑相应离线回归及父审，后续GUI现场按新冻结方案实际验证。不同候选和研究测试不能累加成当前产品整体覆盖。

- 固定候选 Debug／Release 配置、构建及 CTest 各24/24，正式 CLI QProcess 专项15项；核心审查82 passed含初始化／清理。见[核心边界](docs/track-core-boundary-review.md)、[综合记录](docs/native-sample-wave.md)、[离线集成](docs/native-evidence-wave.md)，不同候选数量不累加为当前整体覆盖。
- [真实 Qt 核心现场](docs/parallel-save-hardening-live.md)：固定374b1d7，载入生命周期、失败保留、旧watcher隔离、关闭取消、主窗另存、保存点／历史／输出重开，18图及原owner wait0；未覆盖模态重入等仍按原范围。
- [内部显式新增现场](docs/mainwindow-created-save-live.md)：合成六字段／LF、取消／原生另存／历史／隐藏层／新进程重开，24图及正常退出。不是正式新增门或原 AUTOTRAX 兼容通过。
- [独立原生保存往返](docs/native-save-roundtrip-verification.md)仅有限通过，不等于全部dirty／失败／覆盖路径通过。原字形静态／机器码／复制／边界及A240局部证据已有，整体 `runtime_verified=false`。真实NET／铜竞争、极端坐标、系统会话结束、干净Windows等仍在队列。

<a id="research"></a>

## 已完成研究与剩余未知

当前队列41项。EX-001／EX-004已按完成条件闭环并删项，EX-003／005／006／008／017仍保留；EX-007未启动。

| 事项／交付 | 已得结论 | 仍须保持的范围 |
| --- | --- | --- |
| [一次菜单观测](docs/native-menu-click-audit.md#live-menu-conclusion)，4266c52 | 实机兼容33样本／join；一次Click的189样本完整覆盖与菜单真实后图；七组原创建退出wait0；28定向测试／13阶段注错 | 不定位旧终端前景来源，来源边界留EX-038；菜单活动Alt+F4语义留EX-003 |
| [两轮客体捕获](docs/native-capture-checkpoint.md#continuous-capture-conclusion)，ceee461 | 同新目标两轮各一新640×480PNG，路径／动作独立，十图read回执匹配；四组wait0 | 两张同为启动页，字节可相同；不证明板名／计数、状态或编辑 |
| [EX-003离线语义](docs/native-menu-calibration.md#shortcut-offline-semantics)，c4ddfeb | Shift+I为Shift down/VK_I down/up/Shift up；普通i/I为Unicode；假API失败仍可能Pressed；16测试两个Python／23回放 | 真实HKL／队列／IME／SDL／DOS消费和鼠标映射未证，不能靠大小写称绕IME |
| [隔离事故离线修复](docs/native-menu-calibration.md#isolation-offline-repair)，b14245c／955d476 | 语义重绑四路径、四生成器最终门、联接／硬链接拒绝、owner／driver／服务／目标创建前校验；协调树28/28 | 原失败保留；合成／假创建范围，不是OS沙箱或新profile实机兼容通过，现场仍暂停 |
| [第八EX-005固定状态](docs/legacy-dosbox-configuration.md#eighth-status-conclusion)，3acc5ed | 新Status GUI直接核SYN1.PCB、Tracks5／其余七类0，Information首行Up→Status／唯一Esc，59图／47包／四原wait与join；5329采样与14轮双时标复核 | 完整来源／覆盖、DFT默认与历史挂载成因仍缺；隔离profile不证明实际目录API，IME／队列／INT33未知，原失败保持 |
| [EX-006宏调度](docs/legacy-command-dispatch-static.md)，6281f84 | 宏队列／录制／递归截断、Repeat模板、Un-Delete删除链，96静态核验 | 真实宿主键码、上下文及运行响应缺证 |
| [EX-008 FT extra](docs/ft-extra-static-semantics.md)，bb3b540 | 缺失→0、仅整数1置真、核定保存路径输出0/1，局部预布消费者 | 完整电气／间接消费者、非规范输入缺证；保原值及存在性 |
| [EX-017 LIB目录](docs/library-directory-state.md)，3ff4a3d | FFFF、删除留名称计数、首空槽复用、同名压缩去重 | 合法别名、保留字段、版本／中断状态缺证，不猜恢复 |

EX-005客体底栏曾被误读，经父及原Pi复读纠正为 `1:Top Layer / P:ROUND62 / T:12 / S:60 / G:25`；原错误和冻结审核保留，不当文件名／图元计数／新线默认值。阶段报告已集成，不能重做已完成模块；完整条件未达保留事项，不因agent退出／工具失败删项。新未知先去重、建立双向链接，主题和专题是知识落点。

<a id="plan"></a>

## 最高优先级：新8小时窗口及全新第六候选

**当前有效授权优先于下述已到期历史：** 用户新授8小时，UTC2026-11-12 **21:14:51.2986127–2026-11-13 05:14:51.2986127**，**05:04:51.2986127起只收尾**。原始用户文字与登记见本机 `config-path-incident-20261112/ex003-ex005-eight-hour-authorization.json`，消息 `msg_6aa105ec625d` 已发原Dispatch。先完成第五离线文档；后续owner投递线程修正 `3da62d1` 已父代码审及协调46/46通过，当前推进全新第六EX-003候选及新GO独立审核。新GO前不启动helper／现场。后续EX-005须EX-003可靠导航和退出父审后另审独立候选／GO；全部旧槽／GO不复用，原件保护／公开门／单操作者／每键新图／120秒静默／原链wait保持。

### 第六新GO与当前执行范围

第六唯一候选 `candidate-sixth/slot` 在共享 `c57409e` 上生成，原Pi `sixth-candidate-review.json` 于UTC23:19:18实际落盘。父实际read conf四路径及完整parse计划与worker回执逐字段一致，独立validate/policy、24冻结／99runtime／1input、owner新queue和只读原JSONL身份／模型high、旧400／安装99及五历史conf均通过。plan SHA `1307e9f301e45aa6d5a63eea649ca45cc2fcb88b4074f9402c276054b3c807c0`；conf `52f5a334fab677ca15b919016b1621a5e7b679abb49e6acab5052b513e599b3d`；owner `3dcba1999446c88a5c514459a702f7134a3a9c04b2adb59ef210427a2a59ddd1`。driver／gate／submit与已审第五同字节，owner为新46项已验版本。

父已排他创建新 `go-start.json`，**UTC2026-11-12 23:25:59.260480–2026-11-13 00:25:59.260480**，业务截止 **00:18:59.260480**；消息 `msg_49c8f306c808` 已交原Pi唯一入口启动。只做EX-003命名导航，每键新host／Capture菜单host／guest实际read及原JSONL SHA，原submit先validate后排他投递。owner自有投递线程，不启外部helper／第二连接；拒绝／未知停止、120秒静默、正常X及原四链wait／线程stop+join。Information实际高亮才确认，不选择其它子项／Status、Shift字母、IME、编辑保存或EX-007。EX-005后续独立候选／GO。父证据 `config-path-incident-20261112/sixth-parent-precheck.json`／`sixth-parent-review.json`；目前已收到实际启动及首guest回报，父只读核验通过：owner49876／driver24572／control43568／target32356，target FILETIME `134390002952223314`、HWND13963040，owner内线程49232已有started；33兼容样本无失败且join真。首guest `pt_000.png` 为640×480／6350字节／SHA `eeb87e89693a12bdc2008113016e6cfc8fd29d36d037b3f9a337897066bfb628`，原Pi实际read明确启动页，首轮host及guest均匹配本第六23:41:29原JSONL第2006行image字节。父证据 `sixth-first-guest-parent-audit.json`。00:05原Pi回报按每键新guest完成Block→Current→Delete→Edit→File→Grid→Highlight→Information，pt009实际高亮Information后才一次confirm Enter，pt010实际为INFORMATION子菜单、Board Dimensions高亮。父已实际read两关键640×480原PNG，SHA分别 `21908e8bc31b2678932e0d97498bdc47bcb28a186d2dc74eff0e5f75a07ccd82`／`3292e5459c8c9aa078c59f2ee8dbd442a29938f400433938e0086ab2f00ce156`；00:08父只读核36host＋11guest共47张均有第六原JSONL图片字节回执，46份审核已存在，尚无stopped-error，证据 `sixth-parent-information-audit.json`。**第六已正常结束，有限通道通过。** 唯一Esc后的pt011由原Pi及父实际read确认无菜单、红框短线板图；38host＋12guest共50PNG全部匹配第六原JSONL图片回执，50审核，40packet均经owner队列原submit投递。正常X一次后target32356于UTC00:11:29.357734原wait0，control43568于00:12:06.200872、driver24572于.210752、owner49876于.2225241各原wait0；原PID／FILETIME／映像／HANDLE身份逐项匹配。owner自有线程00:12:06.209251 joined五秒内true/error null、observer join真，无stopped-error／额外helper，全部早于00:18:59业务截止。父最终证据 `config-path-incident-20261112/sixth-parent-final-audit.json` 核旧400／安装99／本runtime99／input1不变、NEWFT不存在；正常关闭和四wait只支持该次完整有限链，不外推外层隐藏PowerShell原Popen退出。

原Task和EX-003完整IME／队列／INT33鼠标条件仍未结，不删项；EX-005尚缺GUI文件名／八图元计数及完整来源覆盖。已发 `msg_df287b22b67f` 要原Pi沉淀第六后立即沿原8小时准备EX-005最小命名Status方案及必要离线工具／合成验证，父审后再全新独立候选／GO，不重启本第六。

### 第七EX-005新GO：命名Status与七CONFIG探针

原Pi在共享 `cb19a1e` 上实际生成唯一 `candidate-seventh-status/slot`，`seventh-status-candidate-review.json` 于UTC00:54:32.816574排他落盘。父实际read完整新conf／gate、完整parse plan与worker回执一致，独立validate/policy、28冻结／99runtime／1input／无DFT／七探针只写本槽runtime根、固定新submit-queue／原JSONL身份与模型high成功工具、旧400／安装99及六历史conf均核通过。plan SHA `40802469c4736bc14f6e94cc7dc936108db60215106c71b057b6cdf56d0e5ce2`；conf `02fa3a28cfd6b4ec0314c4f71b561a779f75fa5d94d15a697dff99520e1cd40f`；新gate `071c6996420c19b0b839892847c5fe00843db8aaf61c52953a49e6ecdf97b6fe`。driver／submit／owner沿已验版本，父证据 `config-path-incident-20261112/seventh-status-parent-precheck.json`／`seventh-status-parent-review.json`。

已排他签新GO，**UTC2026-11-13 00:57:45.743166–01:57:45.743166，业务截止01:50:45.743166**；原8小时总05:04:51只收尾／05:14:51截止不变。消息 `msg_73e37898d2a6` 已要求原Pi真实-File预检后唯一Detach启动，再按当前图逐步Enter／主菜单Down7到Information／新guest Board Dimensions首项后Up1／新guest Status高亮才Enter1，读取Work File Name及八图元计数；Status只Esc1，必要菜单Esc1，各步新host、Capture菜单host、新guest实际read和原JSONL SHA，经owner队列原submit先validate/x写。Unknown／拒绝停止并120秒静默，不换六Down／Shift／IME／EndHome，不报告保存／编辑／EX007；当下新图正常X和四原wait／owner线程join保持。**第七已实际启动，首guest和七CONFIG父核通过。** owner43356／driver46828／control51344／target2020（FILETIME `134390052357426303`、HWND1314662），owner内线程14388已有started，33兼容样本无失败且join真。首guest `pt_000.png` 640×480／6350字节／SHA `eeb87e89693a12bdc2008113016e6cfc8fd29d36d037b3f9a337897066bfb628` 由原Pi实际read明确启动页，与首host SHA `192901d2f54a58702c59dfd596e15773405f5a89befd00c30919a3dd158a3f27` 共同匹配第七01:04:43原JSONL第2329行图片回执，不用同字节旧guest冒证。

七CONFIG输出父实际read：CFGINFO为帮助，autoexec逐字匹配本conf，output=opengl、machine=vgaonly、cycles=fixed10000、memsize16、captures为本第七路径。早期stderr记录加载本槽SYN1.conf、新cwd和DOSBox-X2026.10.01 b6abbd5；只支持本次已见来源及有效值，不作完整来源枚举／多conf规则／Windows输入线程绕IME结论。父证据 `config-path-incident-20261112/seventh-first-guest-config-parent-audit.json`。**第七已因预算不足正常收尾。** 六轮guest实际到启动页／板图／Block／Current／Delete／Edit，Down3后pt005 SHA `7024ef338770923e559d648fc3368ccf0e0e84e7471255be217353eb98fc51ac` 父实际read确认Edit高亮，未发Down4、Information确认、Up或Status。01:29:22正常X一次后，target2020于01:30:04.028500、control51344于01:30:25.384532、driver46828于.394738、owner43356于.4071037分别原wait0，创建PID／FILETIME／HANDLE／映像逐项一致；owner线程.393135 joined五秒内true/error null，observer join真。无stopped-error／公开门拒绝，不补造120秒失败静默。父最终审计 `config-path-incident-20261112/seventh-parent-final-audit.json` 核20host＋6guest共26PNG当轮原JSONL SHA全匹配、26审核，旧400／安装99／本runtime99／input1一致、NEWFT不存在；外层隐藏PowerShell自身退出仍不由下层外推。

父耗时审计 `seventh-parent-latency-audit.json` 核轮间分别282.613／228.866／236.858／248.695／415.756秒；每轮通常send／read分成6次模型往返，readStep工具仅约0.25–0.33秒，模型间多37–55秒。原JSONL另有01:23:15 `413 payload too large`，后续01:26:55 compaction记录，约3分40秒额外间隔；保留原异常，不能统称DOS执行慢／无错误。已发 `msg_167cac0b97b6`／`msg_4c97780de6f6`／`msg_ec5bb1faae7d` 要原Pi先沉淀第七真实有限结果，并只离线评估把已看图审核、唯一packet、有界等新step完成和原图read合并的纯文件调用，以减少模型往返；不省read、不预排、不开shell／外部helper／新连接、不改模型／会话。先前轮间数字是guest-after落盘时刻，不能混称模型已read。父补充 `seventh-actual-read-timing-review.json` 逐原SHA核实际read工具回执：01:04:43.414／01:09:34.348／01:13:16.876／01:17:16.301／01:21:30.977／01:27:53.577；相对落盘延迟29.141／37.463／31.124／33.691／39.672／6.516秒。原父审计／原JSONL／PNG均不覆盖，只修正文档解释。

QuickJS无timers／Node／fs，工具清单没有独立文件wait，但父实际只读Pi1.5.2安装二进制（129055232字节／SHA `40a062bedd75767e2c3c889265de7c83d64a0ba55c74b60243c2453d97cffd85`）内嵌 `createLocalShellOperations` 明确 `detached:false`、stdio pipes、`windowsHide:true`，并 `await waitForChildProcess(child)`；PowerShell适配精确委托该实现。源偏移及提取小段见 `pi-hidden-shell-implementation-audit.json`，没有改Pi、模型、会话或安装依赖。父实际内置PowerShell仅同进程Stopwatch／Thread.Sleep100ms／Console JSON烟测返回0、耗时112ms，无新child／桌面API／窗口查询。该证据支持最小临时隐藏PowerShell纯文件等待，不保证全机前景没有其它干扰。

已发 `msg_e90b761863b4`／`msg_a042c4e1501c` 授权原Pi在核实际Pi路径／版本后，离线实现与测试：仅只读本新槽精确packet.result、新step-complete及state nonce，10–15秒内短sleep、工具timeout不超过20秒，明确ready／pending／refused／error；不Start-Process／另Python／GUI／桌面API／控制通道，不改控制状态。合一调用在模型已看当前图后写审核和唯一packet，再等待该动作完成并返回原host／guest actual read；pending只继续等同包，不重发或读取旧图，下一菜单键仍等模型实际看图后下一次调用决定。不是自动导航或放宽原图门，测试／父审后再全新候选GO。原8小时总截止不延长。

### EX-005最小命名Status方案：静态已核，工具已集成

原Pi定向核固定PT.EXE `324e:0650`／`16bb`，原报告 `ex-003-live/ex005-status-offline/selector-disassembly.json` 及公开Shortcut假回放只读保存。父00:32核451行指令均匹配原PT.EXE字节及MZ header `0x3de0`／分析段换算，目标SHA `abc56e2e8467e608c68a0ddf0b0705e8270c5c60f83f193fa991f10293ece968`。`17b0`初始化当前行1，`19a1`比较内部键码c8，`19ba`减1后`19be`若零，`19c4..19ca`从当前菜单结构首字取总行数赋回；MNU INFORMATION七项，首Board Dimensions、末Status，支持首项Up环绕末项。公开命名`up`原AST假回放为VK_UP（38）down/up flags1/3；假scan72不作真实宿主扫描码证明。End/Home不纳本方案。

新方案仅在新guest确认Information内Board Dimensions首项后单次Up，随后新guest必须明确Status高亮才单次Enter；Status页只Esc返回，不Enter触发报告文件名询问。主菜单Down7、status_position Up1、status_confirm Enter1、status_return Esc1及必要菜单Esc各有独立预算，14轮／必要15轮，上限16；原七CONFIG只读探针复用，输出限本槽runtime根。按第六实耗保守45–50分钟业务，仍须工具／协议回归和独立候选预算复核，不因静态支持称真实Up消费或EX-005完成。遇未知立即停／120秒静默，不改用Down6赶时，不放宽每键新图或60分钟段长。父静态证据 `config-path-incident-20261112/ex005-status-parent-static-review.json`，指令消息 `msg_3fe66776ee72`；原Pi交付 `768dd07cdf73422007296b8dd22591f1ce42d802` 后，父完整审查状态门／阶段／marker／探针与8项新测试，在 `feat/integrate-named-status` 合入并协调复测32/32（新8＋隔离21＋预算3），无skip／ResourceWarning；旧400／安装99及交付源文本一致，文档153／1061链／41事项／111来源／137报告零错。父证据 `config-path-incident-20261112/named-status-parent-validation.json` 和三组parent日志。已通过离线集成，随后第七候选已父独立审核并签新GO；真实Up消费及Status文件名计数仍待新客体。

### 第五槽历史离线审计（不改写为新授权下成功）

三小时窗口结束时曾仅允许离线审计和交接。新主对话自身 `run-use` 成功，沿原 Dispatch 的接续消息为 `msg_4dbf399ac5c4`；原 Pi 新成功工具回执再次确认同会话／模型／high，没有重启或替换。原协调者到期消息 `msg_50a3db956da0` 保留；迟到的首 guest／导航状态是历史，不能当实时 GO。

新协调者父独立审计 `.local-analysis/config-path-incident-20261112/fifth-parent-exit-audit.json` 已核：原四链身份与 wait0、120.003507 秒静默且该区间无新增请求；第五 18 张 host 和5张 guest 共23张 PNG 中，22张匹配中断前原 JSONL image 字节 SHA，仅第三 Down 宿主后图缺原操作者中断前 read，客体后验仍缺。新协调者 UTC21:02:08 已离线实际 read 该既有宿主原 PNG，可辨主菜单蓝色高亮 Edit；自身原 JSONL 第97行 image 字节 SHA 与源 `e28845172bf1465688860f43081c55b97d91e712d2b45aeb93a1f7c006e29a8d` 一致，派生回执 `fifth-offline-host-review.json` 保留。这是迟后离线观察，不补成原操作者当时逐键审核／新 guest，没有桌面或 Capture。10份原 Click observation 共1899样本逐条核 sequence／目标身份／API失败字段，均覆盖各自原 RPC 发送前至响应后至少100ms；17份 consumed 请求没有任何生命周期关闭请求，补充证据 `fifth-parent-trace-audit.json`。命中预测与成功文字不代替 DOS 消费。

冻结驱动在硬截止抛错后静默120秒，收尾循环因已过截止未执行，随后原 target.wait(1)立即取得0；没有正常 X／Close 请求记录，实际关闭原因及时间未知。helper 原创建回执仅打印 PID45260，无 FILETIME／持柄 wait；20:56:21 当前 PID 查询不存在不能补造退出证明。

旧事故包400项、原安装99项、五槽各99项runtime和1项input集合／大小／SHA均匹配，四历史配置一致，第四／第五24项冻结一致。前三槽23项冻结引用中有4项共享 tools 已由已集成离线修复更新，不称整个旧冻结无变化；旧四槽全部可变日志没有独立完整前后基线，不外推全槽整体不变。原日志、PNG、manifest、冻结审核、JSONL、安装及事故字节保持只读，归档精简暂停。

完整父对话历史在 `C:/Users/rikideng/.pi/agent/sessions/--C--Users-rikideng-orca-workspaces-pt_renew-main-2--/2026-11-12T04-53-24-888Z_01a1ce1a-7d18-7607-ad1d-cc38ad702860.jsonl`；原worker历史在 `C:/Users/rikideng/.pi/agent/sessions/--C--Users-rikideng-orca-workspaces-pt_renew-explore-ex001-observer--/2026-11-11T17-12-37-502Z_01a1cb98-e57e-75d0-9b06-c40a941eaaf0.jsonl`。两份原件只读，不改写、不用摘要冒充完整历史。先完整读取HANDOFF、AGENTS和探索规则，再程序化流读两原JSONL，核用户原授权／工具回执／实际图片；大image.data筛字段或解码核SHA，不把base64全文打到终端。不要另建当前交接副本。

两原件已由新主对话只读完整流读并逐记录计量，全部用户／assistant／工具记录均解析，无 base64 全文打印：父394条／2454911字节／SHA `4df6362a87087caff6dc18c703a6225b670d2bec8f52f0fd940bfa1a09d87147`；原 worker 截至本次边界1831条／67231606字节／SHA `9981e56a986c18affac4f6397ba6abdd2548a9c9844ee7927e902344e08bc15d`，97个图片块解码核摘要。worker 后续会追加记录，该 SHA 只对应上述精确读取边界。派生计量索引 `config-path-incident-20261112/history-stream-audit.json` 及脚本只作离线审计证据，不代替完整原历史或另建当前交接副本。

## 历史：三小时EX-003／EX-005现场窗口

**历史授权（现已到期）：** 用户明确“确认，这次做ex-003和ex-005，有充足的三个小时”。父首次核表UTC **2026-11-12 17:39:51.266444–20:39:51.266444**（北京时间次日01:39:51–04:39:51），**20:29:51.266444起最后10分钟只正常收尾**。原Pi已获消息`msg_cec1a6a25b76`，沿原Task／当前Dispatch生成全新`candidate-fifth` EX-003命名导航候选，先离线交父审，不写GO／创建现场进程或桌面请求。第五导航及四链退出父审后再准备EX-005独立候选／新GO；原`prepare_state`的Shift+I／Shift+S有已知IME失败，不能未经新方案审核直接重跑，优先以已证命名菜单通道获取Information／Status。必要工具扩展先离线测试和审查，不能改运行中的冻结槽。原件保护／120秒静默／每键新图／单操作者／原创建者四链wait保持。旧全部GO失效、归档精简暂停，无EX-007／编辑保存授权。

离线隔离修复及父审后修正已经完成，已通过协调树**28/28**集成回归：隔离21、真实PowerShell文件／时段4、预算3，均无跳过。测试后父再次独立核旧包事故后400项、原安装99项和三份历史配置，全部与保全记录一致，见`integration-review.json`。原UTC05:05父复核、UTC14:42 worker复核也保留；历史原wait只按当时范围成立，父进程清单工具超时不外推实时无进程。**EX-003总体仍受阻，原Task未结；不启动新现场或新的接手agent，新现场与进一步归档精简暂停，第四槽没有批准或GO。**

**历史第四槽授权：** 用户明确“先完成EX-003，我给你一个小时控制时间”。按父首次核表登记UTC **2026-11-12 16:49:39.443894–17:49:39.443894**（北京时间次日00:49:39–01:49:39），UTC **17:39:39.443894**起最后10分钟仅正常收尾。第四候选`candidate-fourth/slot`经父实际读conf／plan／完整driver／gate／submit及独立语义、24冻结／99runtime／1input、原事故400／安装99复核通过，已排他写新GO并用消息`msg_40b2419eda15`交原Pi启动。新GO起点 **16:59:56.003749**、硬截止 **17:46:39.443894**，使driver最后7分钟门恰与总窗口17:39:39只收尾重合，额外3分钟核外层退出链；不延长总授权。批准plan SHA `4e48be5fd4a2d2678fd81f1647730466ddc78c00836e8905be6a7385584efbe7`，driver `c3fa2e1c16bb4ce489d77d5bf5b8466a3e528233fa384b1b59236f662be93f8f`，gate `6ac935bb76a13e6d88bc4b66a1e4903a1cbd542c4a0e508009838120d34e3371`。父审核证据`.local-analysis/config-path-incident-20261112/fourth-parent-review.json`，原Pi候选回执为活动树`fourth-candidate-review.json`。当前只有启动指令，不能称启动／兼容或导航已通过，待原Pi实际回报。只做EX-003命名Enter／Down／Up／Esc最小导航和逐图后验，不切IME、不发Shift字母、不开展EX-005／007／编辑保存。历史暂停表述受此最新具体授权覆盖；前三槽／旧GO继续失效，归档精简继续暂停。

**第四槽已退出，暂无后续GO。** 原Pi于17:01:53实际`-File PreflightOnly`通过后唯一Detach启动；目标PID36096、FILETIME`134389766755393000`、HWND3149268，服务14104、driver46760、owner41924，兼容33样本／join通过。操作者投递未支持的`tool=FocusOwned`，实际门只接受`App`等约定工具；驱动UTC **17:08:02.153865**记录`两轮捕获禁止其它业务`。父撤销第四槽业务后，完整 **120.001374秒**零新增桌面请求；一次必要CleanupFocus并实际read新当前图，正常宿主X一次，目标原wait0于**17:11:03.818510**，服务／driver／owner分别wait0至**17:11:04.1097841**。父逐项核原创建身份一致，三宿主PNG与原Pi JSONL的image字节SHA匹配，旧事故400／原安装99不变，见`.local-analysis/config-path-incident-20261112/fourth-exit-audit.json`。这是操作者请求协议错误，不是profile／IME／导航失败；无客体Enter／Down／客体Capture，不称EX-003通过。第四槽失败／请求／GO冻结保留且永久不复用，不换接口恢复该槽。

同一小时剩余时间已完成离线协议复核：第四冻结gate和原submit合成9例全部通过，正确聚焦是`App`＋`arguments.mode=switch`＋当下精确窗口标题，`FocusOwned`继续拒绝；后续必须经原submit先validate再排他投递，不直接write业务inbox、不预排。13轮最坏客体需求在14轮内，但按原逐图实耗，仅到Information仍需30–40分钟、完整35–45分钟，17:15时剩余不足25分钟。父已接受保守估计并明确**本小时不开第五槽，不生成候选／GO／进程，后续只离线结算**；不以少read／多键赶截止，不延长17:49:39总授权。原Pi文档交付`b07fcea`／`2d8fe3a`／`73cef6d895e50d22a978bbbb2230e89c9f414299`已审查集成，专题见[第四槽协议拒绝与正确投递](docs/native-menu-calibration.md#fourth-request-refusal)，证据活动树`fourth-live-audit.json`／`fourth-protocol-review.json`及父`fourth-exit-audit.json`。协议复核首轮尾部重名FileExistsError、修编号后17:15:19完整通过、追加脚本SyntaxError及父校验脚本来源／换行差异／image回执过滤修正均保留原工具回执；不把部分运行写成整体通过。原Pi有意停未结Task，不重复重启；EX-003总体受阻，原失败冻结保持，归档精简暂停。

**历史第五槽批准（已截止，不得复用）：** `candidate-fifth/slot`回执`fifth-candidate-review.json`已实际落盘，父复核conf四路径、完整driver／gate／submit、24冻结／99runtime／1input及旧400／安装99和四份历史conf均通过，已排他写第五`go-start.json`，并通过`msg_546ea15cc193`令原Pi启动。GO起点UTC **17:47:39.413144**、业务截止 **18:40:39.413144**、硬截止 **18:47:39.413144**；总三小时截止20:39:51不变。plan SHA `fd1abcdaf4daa79bb9bad6cd0aa617c9f08d65dbabe9ccc00a667b94a9c22f57`，driver `c3fa2e1c16bb4ce489d77d5bf5b8466a3e528233fa384b1b59236f662be93f8f`，gate `6ac935bb76a13e6d88bc4b66a1e4903a1cbd542c4a0e508009838120d34e3371`，submit `d78df2cb4da4baf160968270f069484a15c4943fd87c257e1d910df917ea2e27`。父证据`config-path-incident-20261112/fifth-parent-precheck.json`／`fifth-parent-review.json`。准备期原模型 EPROTO TLS 握手错误保留；当时 GO 及执行消息只证明批准，不代表导航通过。后续实际启动、前三次 Down 的证据及中断／退出边界已由上方第五离线审计结算；原操作者未取得 Information。每步仍必须经原 submit 校验和排他投递，不直接 write 业务 inbox。第五仅 EX-003，EX-005 未新建现场，旧 GO 不复用。

### 本次新Pi对话必须接收的完整历史

本次即将交接父Pi的**完整原JSONL**：`C:/Users/rikideng/.pi/agent/sessions/--C--Users-rikideng-orca-workspaces-pt_renew-main-2--/2026-11-13T02-03-33-656Z_01a1d2a5-5798-745c-bb3b-fa3af5b3ac16.jsonl`。新协调必须程序化完整流读本父用户／assistant／工具原记录，解码图片核SHA、不全文打印base64；本父最后交接回执还会追加，核精确读取边界和尾部即可。原历史只读，不复制整个忽略现场，不用本HANDOFF／压缩摘要代替原记录。上一父原JSONL如下段，已核完整边界504条／4011166字节／SHA `2395ba2ad9817818c9c66bc186b6ce719f0dca6bf1e844b30fba609c9a64ce90`；原worker完整流读到2582条／110499587字节的SHA和原边界复核见 `new-coordinator-file-step-review.json`，本第八最终原图片边界143234003字节／SHA `72886f3185029a498339400db4d0b1b9bdfcf9d7a02892447947cc9d3f6c9308` 见 `eighth-parent-final-audit.json`，后续活动追加不据旧SHA判污染。

本父已完成适配559dcb0父25/25、显式双冻结4dc1984父10/10及第八候选独立审核／GO／59图／Status文件名计数／原四wait和join最终验收；不重复测试或恢复第八。新协调最先沿原Dispatch核原Pi的新离线审计／专题／待办提交，父审差异／文档后独立分支no-ff合dev普通推送。原Pi获 `msg_9c8e0ebb0ad7` 仅离线沉淀及提出完整来源覆盖的最小离线核验方案，不运行新目标／改配置；本父交接通知 `msg_945a7b720a44` 保留此范围。当前41事项保留，不因Status有限通过删EX-005完整来源或EX-003输入条件、不worker_done；未知先复用已有事项和双向链接。原8小时至05:14:51.2986127Z，05:04:51.2986127Z只收尾，准备／审核计时，不因换主延长；已结束八槽／GO不复用。

当前即将停止调度父Pi的**完整原JSONL**：`C:/Users/rikideng/.pi/agent/sessions/--C--Users-rikideng-orca-workspaces-pt_renew-main-2--/2026-11-12T20-47-41-244Z_01a1d184-26bc-7092-be0b-362193a84c8c.jsonl`。上一父Pi的完整历史及原worker历史仍保留下方原路径；不能用本HANDOFF或旧压缩摘要冒充完整历史。新协调先完整读本树AGENTS、本HANDOFF、`docs/exploration-workflow.md`、`.local-analysis/WORKTREE_CLEANUP_NOTICE.md`，核实时Git／远端及原worker检查点，然后程序化完整流读本父用户／assistant／工具记录。大image.data只筛字段／解码核SHA，不全文打印base64；不改写原JSONL／PNG／日志／冻结审核／安装，不复制整个忽略现场，不另建接手摘要副本。

### 有效授权和接续身份

**现时以顶部新8小时为准**，旧七小时为UTC2026-11-12 02:00:53–09:00:53，上一小时为16:49:39–17:49:39，三小时为17:39:51.266444–20:39:51.266444，均已到期。旧窗口当时的批准／停止／失败保持原历史范围；新8小时只授权后续全新候选／新GO，不能延长或恢复旧槽。完成条件逐项据证评估，阶段受阻主动回报，不因交接、模型中断或时间结束删掉未完成事项。

全部子agent继续 **Pi、`deng/gpt-6.1-sol / high`**，显式用户覆盖优先于AGENTS旧GLM默认分工，不自行换模型／重索权。启动配置不等于模型证明，核PI环境、原JSONL model/thinking/assistant及成功工具回执；同Task沿原Pi，不重启。本轮已复核原JSONL模型变更、high记录、最新assistant及成功工具回执，与原会话一致。

当前新主协调Pi为 **`01a1d2e8-fabe-7285-9ddd-e858ff2195de`**，实际环境 `deng/gpt-6.1-sol / high`，已以自身Orca聊天 `pi_f1825819_80dc_4d71_8ea7_f11cf8c6b27a` 成功绑定原Run。交接父Pi `01a1d2a5-5798-745c-bb3b-fa3af5b3ac16`／聊天 `pi_ff2086f4_5a5f_4496_88b2_84319756a5dc` 已停止调度，完整181条原历史已接收；更早Pi `01a1d184-26bc-7092-be0b-362193a84c8c`／`01a1ce1a-7d18-7607-ad1d-cc38ad702860` 亦只作审计来源，不冒用。原worker／Task／Dispatch／终端沿用，消息 `msg_9b723a8d4cd7` 续既有第八离线交付，不新派同义worker、不整体worker_done。当前只审计／专题待办沉淀和提出完整来源剩余最小离线核验方案，不新候选／GO／目标或配置变更；原8小时及单操作者覆盖保持。新协调维护唯一HANDOFF。

| 项目 | 实际记录 |
| --- | --- |
| 未结 Task／当前Dispatch | `task_db06ca9d4229`／`ctx_ed7b7e9ec944`；旧`ctx_e3ea7d528345`进程异常退出，恢复登记`ctx_4796912a1ef0`就绪超时，均保留失败记录 |
| Run | `run_3efe904a98f0`，名称仍为首轮EX-001，不代表当前任务范围 |
| 原 Pi／模型 | `01a1cb98-e57e-75d0-9b06-c40a941eaaf0`／`deng/gpt-6.1-sol / high` |
| 当前终端／旧终端 | `term_cb09ddcf-d398-4302-b953-639d97951adf`；旧`term_896ab8d5-51f6-4082-b741-6eec0625269e`已失效，不再投递 |
| 工作树／显示名 | `C:/Users/rikideng/orca/workspaces/pt_renew/explore-ex001-observer`／EX-003-输入导航 |
| 分支／检查点 | `research/ex003-live-navigation`，第八离线交付HEAD `3acc5ede7d9750351ef2d8f060da20d625ac2db3`、干净。当前协调在 `docs/integrate-eighth-status` 审阅集成；适配器559dcb0父25/25及准备器4dc1984父10/10复用。第八正常结束，仅保留剩余来源最小离线方案，无新候选／GO |
| 修复验证边界 | 协调树隔离21/21、PowerShell／时段4/4、预算3/3，共28/28。跨树测试根先检查归属再初始化；耗时语义预检后、两条PowerShell正式创建边界前重核实时时段。原树双Python21/21仍按原候选范围保留，不累加为产品覆盖；新profile真实兼容、敌对TOCTOU、完整输入映射未验证 |
| 本Task证据 | 活动树 `.local-analysis/ex-003-live/` |
| 当前检查点 | 新主Pi d2e8已接Run，父181条／1500385字节完整原历史含最终回执已读；原worker全流读至2834条／143551990字节、235图片块核摘要，第八原边界前缀SHA一致。第八59图／Status GUI文件名八计数／正常四原wait与join沿父最终验收复用；完整配置来源和EX-003输入条件仍未知。原8小时05:14:51截止不变，无新GO |

先加载实时 orchestration／orca-cli 技能。当前用 `orca orchestration worker-show --dispatch ctx_ed7b7e9ec944 --json`／`worker-read` 核状态；通过 `orca orchestration send --to dispatch:ctx_ed7b7e9ec944 --subject ... --body ...` 协调，不给终端追加业务。恢复前核验的旧Dispatch状态及消息只作历史，当前恢复结果见下段。新协调者若需绑定Run，先看 `orca orchestration run-use --help`，按实际权限 `run-use --id run_3efe904a98f0`；绑定／身份拒绝时保留资源和回执，不reset、不stop/restart规避。先核最后回执，避免重复已执行动作。多个旧Dispatch共享失效终端，不算多个活agent。

### 异常中断后的原会话恢复

用户报告异常中断后，已核旧Dispatch为`failed/process_exited/exited`，退出码`1073807364`；原终端句柄失效、研究树实时终端清单为空。原JSONL保留`ECONNRESET`、14项隔离测试1 error、owner三项通过，以及UTC05:27:32／05:29:02两次成功edit；不伪造后续复测。按用户恢复指令在原工作树用显式`--session`打开原Pi JSONL，指定`deng/gpt-6.1-sol/high`；新增原会话工具回执确认同Pi ID、模型、推理和新终端，成功读完最新HANDOFF。

首次同Task重试`ctx_4796912a1ef0`在`agent_readiness`等待超时，但原Pi实际存活并有成功工具回执；向该失败Dispatch续发被拒，回执明确无效果。保留失败后，等原Pi真实`tui-idle`成立，再沿同Task／同终端重试得到`ctx_ed7b7e9ec944`的`ready`回执，没有重置、另建Task或另启Pi。当前业务消息为`msg_c3563f6412a7`，要求继续离线修复／复测、拆分符号链接权限跳过结算、文档及独立分支提交。恢复提示位于协调树`.local-analysis/config-path-incident-20261112/resume-original-pi.txt`，原失败及JSONL保持可追溯。

后续通过`orca orchestration worker-show --dispatch ctx_ed7b7e9ec944 --json`及同Dispatch的`worker-read`／`send`协调，不再使用旧句柄或旧派发。离线修复及父审补充已经完成并集成；原Task仍未结、EX-003总体受阻，没有原软件现场恢复或新GO。

### 原研究分支的集成范围

原研究分支到`955d476`已在父独立集成分支`fix/integrate-offline-isolation`完成审查与合并，协调树28/28通过，再按no-ff合入dev并推送。父处理专题和待办两处文档冲突，保留完整事故事实、原Pi身份和现时HANDOFF；研究树旧HANDOFF未覆盖本文件。

| 提交 | 内容 |
| --- | --- |
| `321cc4e`／`a4affb2` | 逐客体审核的命名键导航准备器与第一段到Grid的有限事实，未达Information |
| `e573ef3`／`f7f6dca` | 六十分钟分段边界、任何owner创建前的GO时段门及离线测试 |
| `9a07c5c`／`b38f153` | 事故暂停和专题检查点；历史HANDOFF增量不覆盖当前入口 |
| `b14245c` | 配置语义重建、联接／硬链接拒绝、各层创建前预检、输出流异常关闭及合成回归 |
| `955d476` | 测试根先归属校验再安全初始化；语义预检耗时后、两条正式创建边界前重新核起跑截止 |

原UTC04:30检查点的9137字节草稿（SHA`718dc94d29ac5104fa4d680227c92ea6cee74608ec4e233e1d1918313d023f63`）仅为历史，不能代当前实现。原未接入／未测试状态已由本次实现和集成验证推进。父首轮跨树21项全在setUp报FileNotFoundError，未执行隔离断言；安全初始化后已实测21/21，新增预检后跨截止用例使PowerShell／时段增至4项。事故旧失败、14项1error、跨树准备失败和旧JSONL均保留，不因后续通过改写。

### 三个导航槽的实际结果

| 槽 | 已得事实 | 未达及失败 |
| --- | --- | --- |
| `candidate/slot`，02:22–03:02 | 02:55正常停业务；新guest逐步证Block→Current→Delete→Edit→File→Grid五次Down，35原PNG匹配read；四组原wait0至03:00:15，父另read Grid／核原wait | 未发第6/7Down、Information确认、Esc，不是Information到达或完整EX-003完成 |
| `candidate-second/slot`，原批03:25–04:25 | 操作者03:24:28提前32秒调用；owner21372原创建者wait1于03:24:30；driver／服务／目标／桌面请求0 | 许可撤销不重试，不改旧GO；是提前起跑错误，不是桌面／IME失败 |
| `candidate-third/slot`，原批03:45–04:45 | 时段内启动／33兼容样本join；首截图后本槽captures空，03:52:37集合差拒绝；完整120秒静默后正常X，target28820／服务19000／driver45320／owner41048原wait0至04:01:50 | **配置未重绑写入旧包，隔离失败。未发客体Enter／Down。旧GO已失效，不重跑、不当捕获成功** |

| `candidate-fourth/slot`，16:59:56–17:11:04 | 新配置隔离预检、33兼容样本／join、三host实际read及正常四链原wait0；父独立核静默120.001374秒、身份及原JSONL图片SHA，旧400／安装99不变 | 操作者误投FocusOwned被gate拒绝，无客体导航／Capture；第四GO业务撤销且不复用。离线9例协议验证不证明Information，预算不足本小时不开第五槽 |

### 隔离事故：差分、保全与不可恢复边界

归档清理后 `review-track-core-boundaries` 为指向归档物理树的目录联接。准备器入口将source `Path.resolve()`，旧conf仍是逻辑原路径；字符串replace找归档物理路径，**0次命中却未拒绝**。第三conf仍为旧SHA `e2931daeac67ece9c8f0b64012814ec334066c45f0b315580a3f54d7a57b9486`，logfile／captures／C、D挂载4处都指旧 `slot-retry-01`。父核摘要／集合却漏查conf内部归属而批准，工具和审查均遗漏；first／second配置各自正确，不能归因IME。

父和worker独立以原399项清单得到相同差分：现400项，新增1、修改1、无删除，其余原文件大小／SHA一致。

| 旧包内相对路径 | 事故前 | 事故后 |
| --- | --- | --- |
| `slot-retry-01/captures/pt_000.png` | 不存在 | 6155字节；`e473d5d1817063b927ca7493c3920f78b6282ccf4ed70f87badaf9161ad665e6` |
| `slot-retry-01/dosbox-startup.log` | 8846字节；`fc4680bc51d3c8c0e17672cbc5f8d3d14956c7d3f39acdab8d36058e7ab8ab34` | 9038字节；`d41cddaa69f8ab0fa24b592ded8d8c957073132dd4630684daeb6a98c08666bb` |

旧runtime／PCB／库在399集合内，除上表外字节未变；worker `path-incident-preservation.json`已复核原安装99项、first及前轮证据集合／大小／SHA不变，父已读该结果；这不证明没有瞬时写入后恢复同字节。旧“399不变”、清理和精简保留清单只在当时核验时刻成立，不据旧清单否认本次污染。

父保全 `main-2/.local-analysis/config-path-incident-20261112/`：`incident.json`、`old-source-current-manifest.json`、`changed-current-bytes/`及三份conf；worker另有 `third-path-boundary-audit.json`、`path-incident-preservation.json`。当前副本不冒充原日志。父在项目归档根及主／活动树忽略证据的普通文件中未找到8846字节精确副本，见 `log-copy-search.json`。worker另查6份已知项目ZIP元数据及相关Pi工具回执日志文本，也未找到原字节匹配，见 `original-log-copy-search.json`；未扫任意外部备份或全部7z，不扩大为已穷尽恢复来源。Git bundle通常不含忽略日志，不能当备份。**不删新增PNG、不覆盖恢复旧日志、不改旧manifest／冻结审核／原JSONL、不重跑历史清理脚本。**

### 接手后的执行顺序

1. **新Pi先接完整历史及原Run，续接第八离线沉淀交付。** 先核自身deng/gpt-6.1-sol/high，完整读指定四文件和本父原JSONL、实时Git／远端／原worker；自身run-use拒绝不reset或冒用。本父交接后不再调度。原Pi保持原Task／Dispatch和会话，已获仅离线审计／专题待办沉淀指令，最新提交以实时Git／原回执为准。先审第八59图／Status文件名八计数／正常退出的文档和剩余未知，独立分支检查文档后no-ff合dev普通推送；已验25／10项及旧32／46项复用，不重做、不启动新候选／GO。
2. **明确证据缺口。** 第三 Down 不重发、不 Capture，原操作者未读后图与没有客体后验分别保留，新协调迟后离线 host 读取不补成当时验收；四链 wait0 不补成正常 X。helper 无原创建者持柄 wait，现时 PID 不存在不能追补。旧8846日志缺原字节，不回滚9038日志或删错位 PNG。
3. **审查、验证和同步。** 原研究分支交付专题／待办，新协调独立分支维护唯一 HANDOFF；核差异及 `python tools/check_exploration_docs.py`，再 no-ff 合入 dev 普通推送。main 仅用户处理，不提交忽略现场。
4. **新8小时内仅从新批准候选开展现场。** 先审submit/helper原创建者持柄wait修正及离线回归，再审新第六隔离／配置／冻结／输入和预算，签新GO后才唯一启动。每键新host、Capture菜单host、新guest实际read及原JSONL SHA；未知立即停／120秒静默／正常X／全部原链wait。每段最多60分钟、至少7分钟收尾，UTC次日05:04:51总最后10分钟只收尾，05:14:51总截止不顺延。
5. **保留业务依赖和未完成项。** EX-003已有第六命名Information进入／Esc返回的有限可靠通道，但完整IME／队列／鼠标映射仍缺；EX-005新状态场景、GUI文件名／计数和完整配置来源覆盖待核，按当前新方案推进。EX-007不在本轮范围，正式新增门、NETDEF拒绝和铜覆盖保守策略保持。

<a id="scene"></a>

## 原软件现场约束

- 原安装 `D:/project/pt_renew/pt/`／`pt_install/`、原库和板图只读，运行／写入用隔离副本及完整前后集合／大小／SHA，不用硬链接。归档联接只作历史来源，不能作可写挂载源。
- 单桌面操作者、公开ControlStatus门、锁屏、精确PID+FILETIME+映像+HWND和当下原图保持。首次拒绝／观察失败完整120秒零新增桌面请求，含只读；在途不能打断，输入已发后验失败不重发、不换接口绕拒绝。
- 聚焦后不启shell抢前景，常驻驱动／单步文件投递；每步看图后决定，不预排菜单。指定模型实际read原PNG并匹配原JSONL image字节SHA；成功文字、menu_open标记、命中预测不代真实消费。大image.data落盘筛字段。
- 当前图CleanupSnapshot／必要精确CleanupFocus一次／正常宿主X一次／原WaitExit／Stop已验。target／service／driver／owner各原创建者持Popen/HANDLE至真实wait，服务退出不代目标退出，不强杀／WM_CLOSE；外层隐藏PowerShell自身无原Popen退出证据，不从下层wait0外推。FILETIME用Python／PowerShell原整数，不经JS Number。
- 每段至少7分钟正常收尾，实际总时段最后10分钟只收尾；旧GO／截止／PID不沿用。原Shortcut f11+p先释放F11再Unicode p，不是保持组合；Click不自动套Snapshot比例，DPI数值不是自动倍乘依据。
- 旧EX-001／004成功不否定本次事故；新事故不改写旧成功／失败原件。旧终端前景来源留EX-038，宿主黑线而客体可辨留EX-002；不能猜统一根因。
- 异步产品竞争另守原5秒／32次、20／50／55／60秒及600／900秒预算，`ready_for_live=false`范围不因本窗口扩大。

<a id="agents"></a>

## 工作树、清理和空间

本工程仅3工作树：原 `D:/project/pt_renew` main、本协调 `main-2`（新8小时授权在独立分支 `docs/ex003-ex005-eight-hour` 登记，再合回 dev）、活动 `explore-ex001-observer` 的 `research/ex003-live-navigation`。只有一个子 agent 终端，当前仅第五槽离线审计与文档结算。旧91条派发／29个失效终端引用是历史，不算活agent；不要关闭当前worker或重置跨项目数据库。

用户要求清理后，14个已合入、干净且无agent／活终端／不可核验终端的工作树从Orca和Git撤下，14普通分支安全-d删除。HEAD在 `refs/archive/pt-renew-cleanup-20261112/` 和已验证bundle保留，旧会话保留；原路径为指向项目既有归档区的目录联接、无.git，不当活工作树或递归跟随清理。EX-006/008/017等完整事项仍受阻。

归档根 `C:/Users/rikideng/orca/worktree-archives/pt_renew/20261112-cleanup/`：最初10314文件／2160940892字节；随后删除589个非冻结、未引用的构建缓存971990804字节（39ILK、432OBJ、30构建LIB、16Ninja依赖、17CMakeCache、16Ninja日志、39RES），保留集核验时9725文件／1188950088字节，扣新增记录等保守净减少 **969318076字节**。原PNG／日志／EXE/DLL/PDB／源码／冻结文件未被精简删除；原捕获源399项在精简时完整，此后第三槽误写产生上文400项差分，两个时刻不可混称。

剩余约1.19GB主要是PDB747MiB、EXE93MiB、CMake YAML72MiB、JSON/JSONL52MiB、冻结或引用命中的ILK/LIB/OBJ80MiB、源码文档等。用户后来只询问用途，未授权另一轮具体删除；事故后已暂停进一步精简。`original-manifest.json`为精简前历史，各record的`current-retained-manifest.json`为精简完成时清单，事故后来源当前状态看incident。旧摘要不能代原字节恢复。

清理用途与回执见 `.local-analysis/worktree-cleanup-20261112/REPORT.md`；精简删项和空间见 `.local-analysis/archive-trim-20261112/REPORT.md`、`space-accounting.json`。最初同盘移动没有算释放。当前已有归档／删除脚本只作历史，不直接再运行。

<a id="evidence"></a>

## 本机证据和可复用环境

协调根 `C:/Users/rikideng/orca/workspaces/pt_renew/main-2`。下表相对 `C:/Users/rikideng/orca/workspaces/pt_renew/`；忽略材料不随clone分发，不为接手重复复制整套现场。新工作树缺忽略材料不自动否定专题结论。

| 位置 | 用途 |
| --- | --- |
| `main-2/.local-analysis/config-path-incident-20261112/` | 父事故差分、当前变更字节、三conf和日志副本搜索范围 |
| `explore-ex001-observer/.local-analysis/ex-003-live/` | 未结Task三槽、原wait／导航35图、事故审计、离线修复；third隔离失败 |
| `main-2/.local-analysis/control-window-04h/` | 新授权／七小时延期、spec及三段审核；历史目录名不是只剩4小时 |
| `explore-ex001-observer/.local-analysis/ex-003/` | 原AST输入语义、23假回放和16测试证据 |
| `explore-ex001-observer/.local-analysis/ex-005/` | 配置／Enter／IME受阻、12图／退出链、底栏纠错原记录 |
| `explore-ex001-observer/.local-analysis/ex-004/` | 两轮新客体原图、集合差、10图回执及原wait |
| `explore-ex001-observer/.local-analysis/ex-001-continuation/` | 菜单时序、189采样、5图、编码／关闭失败与7链wait |
| `review-track-core-boundaries/.local-analysis/native-capture-driver-review/final-candidate/` | 旧driver/gate/submit及双槽；当前只读历史，retry日志和新增PNG已污染，见事故差分 |
| `main-2/.local-analysis/native-capture-checkpoint/` | 更早AST／点击审计、旧双槽失败／7图和摘要 |
| `main-2/.local-analysis/exploration-wave-01/` | 首轮四项spec、模型错误／配额失败与父集成；旧GLM文本被新授权覆盖 |
| `explore-ex006-command-dispatch/.local-analysis/ex-006/` | 归档联接：宏/Repeat/Un-Delete、96核验、103输入摘要 |
| `explore-ex008-ft-extra/.local-analysis/ex-008/` | 归档联接：extra原字节、178记录／30指令、消费者 |
| `explore-ex017-lib-directory/.local-analysis/ex-017/` | 归档联接：七原件／四库／25根CFG及验证 |
| `main-2/.local-analysis/worktree-cleanup-20261112/`、`archive-trim-20261112/` | 工作树退役、589删项及当时保留清单／空间核算，事故后暂停精简 |
| `main-2/.local-analysis/native-sample-wave/`、`parallel-development-20261103/` | 产品24/24及前轮23/23、CLI与真实现场父审计 |
| `verify-parallel-save-hardening/.local-analysis/parallel-save-hardening-live/` | 归档联接：Qt核心18图／输出／原owner退出 |
| `feat-track-placement-ui/.local-analysis/mainwindow-created-save-live/` | 归档联接：内部显式新增／原生另存／重开证据 |
| `main-2/.local-analysis/agent-cleanup/`、`temp-maintenance/`、`handoff-maintenance/` | 旧派发／7shell退出、旧会话归档、12旧交接及4本机摘要归档核验，仅作历史 |

先读 `.local-analysis/WORKTREE_CLEANUP_NOTICE.md`，目录联接不开发不跟随清理。原安装、截图、字体、SDK、构建、会话、反编译数据库和全部`.local-analysis`不提交，不`git add -f`。

既有Qt6.12.0／MSVC x64／Ninja，SDK `C:/Users/rikideng/Qt/6.12.0/msvc2022_64`。研究用既有Python／Capstone，不下载无关依赖。产品复现入口如下；改变GUI仍需真实交互，writer大容量Debug用例用原预算，不以短工具超时打断：

```powershell
& ./scripts/Enter-QtEnv.ps1
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
# Release用release预设
& ./build/release/pt-pcb-check.exe --track-limit 100 <隔离PCB路径>
python tools/check_exploration_docs.py
```

CLI帮助及schema见[说明](docs/pcb-check.md)。`e0cc7fd9c64e7e332461b093ab2849aaedf978c0a247573c3c520c39331a0d8d`是历史已验CLI摘要，重建后重新记录，不当自动身份。PowerShell5.1脚本须BOM/CRLF；已有启动器真实-File离线检查及前置时段门可复用，不能只用ParseInput代实际文件加载。近期本地PowerShell工具偶有超时／255，现有bash宿主可运行同只读Python核验；保留原失败，不换低层输入接口。

<a id="history"></a>

## 唯一入口维护和历史追溯

以后只更新本文件承载当前进度、授权、接手约束和下一步；PROGRESS只做能力概览，专题／主题存技术结论，待办存未闭环问题。不另建SESSION_HANDOFF、日期agent-handoff、CURRENT_AGENT_HANDOFF、NEXT_AGENT_BRIEF或其它当前摘要。旧原文可从Git与已验归档追溯，冻结材料中的历史正文不改成新指令。

此前已移除12份受版本控制旧交接／历史根文档和4份本机活跃旧摘要，完整归档及SHA核验见 `.local-analysis/handoff-maintenance/`；例如 `git show c05baff:docs/agent-handoff-20261104-capture.md` 可读旧文。本次重整删除了累积的过时“当前”和重复计划，历史事实优先查[专题索引](docs/reference-index.md)及原报告，不补造失败／迟到／退出或删除剩余未知。

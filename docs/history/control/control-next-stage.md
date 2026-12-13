# 控制工具与异步客户端的阶段演进记录

> 历史记录，仅适用于当时的版本、输入和授权。现状见[文档导航](../../README.md)。

本报告保留各固定候选的实现、失败和取证过程，按原阶段解释其中日期、版本、计划及授权。当前进度、执行顺序、模型授权和本机证据统一见 [HANDOFF](../../../HANDOFF.md)；本页不再作为新 agent 接手入口。

历史阶段更新（2026-10-31）：当时 dev 接续基础编辑并实现保留原件的受限另存；Debug/Release 各 12/12 组、WritingTests 40 项及指定 Pi 真实 Qt 五函数核验通过。该阶段以文件往返为后续重点；固定候选和全部旧 failed、异步 ready_for_live=false 按对应报告解读，不作为当前整体状态。

2026-10-31最新进展见[UIA对象生命周期修复与新单次核验](../async/uia-object-lifecycle-review.md)：新增清理/最终回执失败收尾修复，仓库428项、独立候选234项通过；全新指定Pi任务单次对象严格COM三次初始化/三次释放、原Popen同PID/exit0及原5秒限定通过。旧failed及其结算不改，Qt/完整冷探针/文件框/全链和产品全动作仍未过，ready_for_live=false。下一步先准备真实Qt/完整冷探针新任务，NET31/铜22、32次和原全部时限保持。以下按历史阶段阅读。

UIA 阶段的历史交接已归并到 [HANDOFF](../../../HANDOFF.md#history)。下列材料用于追溯已有实现与失败，不直接恢复旧 Task、批准或演练。

最新见[单次对象核验](../async/async-uia-object-compat.md)：新Pi deng/gpt-6.1-sol high Task实际创建原UIA单例，但只记录2次init/2次uninit，严格3次验收拒绝、原exit1，完成120.091秒零请求收尾，Task failed已结算。父审计实际候选6622和私有156文件均不变。静态及假API复现定位enums星号导出覆盖core局部ctypes代理，已离线修复并补停止检查不被原except Exception吞掉，仓库419项通过；没有第二次真实调用，也不提升Qt/完整冷探针/全动作。ready_for_live=false、原32次及全部截止保持。下一步先审阅新离线候选及失败，任何新任务必须新具体材料/上下文/时间范围，不恢复已结算组。

以下保留前阶段结果。

# 探针专用依赖与COM清理已接入，继续真实UIA兼容性验证

最新见[探针运行时](../../verification/async/async-product-probe-runtime.md)：从 `dev=6479a1a` 分支提取同原来源的完整156文件comtypes探针包，隔离每个子进程缓存，新增模块局部COM原调用计数/平衡和父子分段时钟。静态确认原UIA导入会额外初始化及缓存锁可能超5秒；一次仅COM依赖导入本地核验原Popen/exit0及2次init/2次uninit，父最终落盘2.867147秒，未创建UIA对象/查询桌面。当前ready_for_live=false，真实Qt/UIA/冷探针/全动作仍待指定Pi现场；原5秒、32次、20/50/55/60及600/900不扩大。

以下保留前阶段结果。

# 实际兼容性驱动与基础依赖已接入，继续冷探针兼容性审阅

最新见[实际兼容性驱动](../../verification/async/async-product-drivers.md)：从 `dev=4f3ac63` 独立分支补实际客户端/监督器、单请求邮箱及创建前材料核验。新无GUI身份实验发现虚拟环境重定向器原PID与执行PID不同，生产创建/探针现拒绝该路径；基础Python以-I -S加载完整冻结依赖已取同PID/原exit0证据。该链一次6.8892935秒仅依赖加载样本，不能当5秒UIA或20/50/55/60秒通过。保持ready_for_live=false，实际服务/产品/COM/UIA/桌面/新图片Task均0。下一步先审阅真实COM/UIA依赖和冷成本及指定Pi兼容性任务材料，现场前说明具体时间/范围，授权持续。

以下保留前阶段结果。

# 剩余时限与创建者运行器已接入，继续真实兼容性验证

最新实现见[阶段剩余时限与失败收尾](../../verification/async/async-product-deadlines.md)：从 `dev=afb22b7` 独立分支接入原输入前20/50/55/60秒阶段截止，工具/探针预检及落盘不重新计时；新增直接创建/持有原Popen的运行器、原服务管道及门闩前/文件框失败正常收尾。实际无GUI四身份链通过，真实控制服务、Qt/UIA、冷启动及全动作时限仍待验证，`ready_for_live=false`、无新图片Task/产品启动/桌面请求。下一步先完成实际驱动和解释器兼容性审阅，再安排必要现场并说明时间/范围；不能由无GUI链或31/22次观察推定竞争通过。旧批准、失败、归档与冻结只读。

以下保留上一阶段交接与历史。

此前的多份接手入口和本机简报已撤下，历史原文可从 [HANDOFF 的追溯说明](../../../HANDOFF.md#history)定位。以下继续保留各阶段技术依据，当前实现以较新专题为准。

2026-10-30最新结果见[批量窗口观察与冷探针预算](../../verification/async/async-product-batch-observation.md)。从`dev=cdfd0b8`独立分支将同一次完整native/UIA观察放入单个受限子进程，保留每窗两轮UIA及全部身份/owner/物理rect/焦点/按钮/窗口集合/前景复核，父仍核对创建时原Popen与子进程退出0。新增13项、仓库339项Python测试通过，产品/实际COM/UIA/桌面请求0，无新图片任务，ready_for_live=false。

合并同调用中没有输入隔开的重复观察后，完整NET/铜假流程实计整窗原子进程为30/21次，加一次主窗发现为31/22次，未提高原32次上限。初始主窗和普通逐窗查询共享计数，不得换模式重置。普通输入post_native、实际read/ack、精确DPI/owner与双轮UIA检查均保持；新增子目标查询句柄只支持在途身份核验，不代替父原Popen退出证明。

调用数量超限的正常路径阻断已解除，实际时限仍未验证：T1两次批量观察配置等待合计10秒，至编辑图8次合计40秒，未计Snapshot/模型/read/输入/校验/调度。原Snapshot35秒上限也不能保证严格20秒T1。下一步必须按原阶段剩余截止收紧工具/探针调用预算、评估真实冷成本，并接生产监督器/客户端/MCP服务原Popen报告交换及各阶段正常收尾；不能因31/22小于32就live-ready。

<a id="explore-ex-039"></a>

首次全回归含新增测试模块环境错误及既有runner子链失败，已修新增测试隔离；既有runner两次独立诊断均过、后续339项全过，但先前runner失败原因未定位，日志保留，未跳过测试/改旧控制源码。旧任务/批准/失败/部署及归档读图证据仍只读。必要控制授权保持，现场前先完成具体可审阅材料并说明实际时间范围。

[探索 EX-039](../../exploration-backlog.md#ex-039)。

以下保留前阶段历史，最新范围以上述报告为准。

## 统一会话已联调，先解决冷探针预算阻断

2026-10-30最新结果见[统一产品会话与创建者见证](../../verification/async/async-product-session.md)。从`dev=259ab96`独立分支接通冻结A命令行载入/原接受基线、可见NET/铜按钮read确认、B文件框、目标原请求/竞争、dirty正常收尾，以及跨创建者原Popen报告的递归交换审计。新增15项、仓库326项Python测试通过；产品/COM/UIA/桌面请求0，无新图片任务，ready_for_live=false。

源码复核还修正了实验主窗精确标题必须含`【独立异步实验构建】`后缀；此前窗口策略漏了该后缀，不放宽标题匹配。创建器现在可用原程序`--netlist`载入冻结A，B仍经独立文件框。NET/铜两条完整假流程到dirty原Popen退出均已联调；它们不替代真实GUI或生产启动器。

硬阻断已明确：当前NET37次native观察对应106次冷探针（门闩前72），铜24次观察对应54次冷探针，均超过原32次上限。门闩图4次探针按5秒配置等待上限合计20秒，已占满T1；至编辑图16次合计80秒，未计Snapshot/模型/read/输入等成本。调用数由完整假流程实计交叉验证；配置上限和不是实测时延，但当前结构不能live-ready。不得提高原32次或延长60秒追求通过。

下一步优先把同次native/UIA观察批量放进受限子探针，保留精确身份/DPI/焦点/按钮/前后检查与普通post_native，减少冷启动再重新计数；随后完成真实服务/客户端/监督器生产启动与创建者报告交换。跨创建者协议已有假链验证，真实MCP服务原Popen及外层自身退出证明仍未接通。必要控制授权保持，实际现场前先冻结全部材料并说明时间/范围。

以下保留前阶段历史，最新状态以本段报告为准。

## 文件框独立阶段与原Popen账本已补，继续运行集成

2026-10-30最新结果见[原生NET文件框与原Popen账本](../../verification/async/async-product-file-dialog.md)。从`dev=9b13ada`独立分支完成默认禁用的文件框身份/owner/控件核验、实际read→唯一冻结路径Type→路径后验/read→明确打开或取消，以及产品/探针创建器同原Popen账本接入。新增16项、仓库311项Python测试通过；产品/COM/UIA/桌面请求0，无新图片任务，ready_for_live=false。

普通Type仍拒绝，专用入口必须一次性凭据、同Ledger/token、冻结A/B副本与精确参数；按键Enter及任意文本输入未开放。文件框明确打开前保存原触发时钟，点击后只记submitted/load_verified=false，不能以框消失当载入成功。原生控件ID/按钮名是待真实兼容性核验的严格候选，不放宽未知。

原Popen账本已串接产品/探针创建及退出，同对象身份未知、非0、缺角色或已发现子孙缺口均阻断完整生命周期。当前仍缺MCP服务、客户端自身和外层监督器的跨创建者原句柄见证交换，局部账本不等于全链完成。下一步接通初始A/B打开命令、所有模块与全链见证，形成包含冷探针及文件框/截图/读图/编辑/release/收尾的冻结预算后再安排必要现场。

以下保留前阶段历史，最新范围以上述报告为准。

## 有界COM探针与主窗发现已补，继续文件框和全链接入

2026-10-30最新结果见[有界UIA探针与主窗发现](../../verification/async/async-product-bounded-probe.md)。从`dev=0090726`独立分支新增默认禁用的独立STA/DPI子探针、父原Popen有界等待、协作停止/本地reap和一次主窗发现；14项新增测试、仓库295项Python测试通过。产品/COM/UIA现场及桌面请求0，ready_for_live=false。

父等待有界不代表COM调用能立刻取消：超时保留原Popen、停止后续查询，不重试、不强杀；迟到退出0只补生命周期，不能采纳迟到结果。主窗必须原Popen身份、精确阶段标题、无owner、mainWindow UIA根及稳定物理rect/前景交叉核对才唯一绑定。

下一步补原生文件框明确阶段，以及产品/探针/服务/客户端/监督器全部已发现进程原Popen退出链，评估含多次冷探针的完整20/50/55/60秒预算。当前无真实Qt UIA兼容性或冷启动时限证明，不能启动产品竞争。原归档双图36.22394秒样本按不变证据引用，不盲重跑。

以下为此前阶段结果与共同约束，最新实现范围以本段报告为准。

## 应用门闩与可信窗口离线接入，归档图取得一次实际时序

2026-10-30最新结果见[应用UUID、门闩与可信窗口接入报告](../../verification/async/async-product-gate-binding.md)。从`dev=42d7556`独立分支完成不可变应用随机UUID绑定、原日志/清单映射GateState、已read基线、唯一SetEvent后原gate-released确认，以及默认禁用的原生/UIA窗口采集。新增27项及仓库281项Python测试通过；10组旧参考及22/23/22部署摘要不变，产品/桌面请求0，ready_for_live=false。

新归档图任务`task_c257068934b4` / Dispatch `ctx_01d8d1a98c97`已按限定**succeeded**结算。Pi实际`deng/gpt-6.1-sol high` session `01a188e4-680f-74d8-a046-d5e506d19612`，父核对18条实际assistant、17冻结文件、两张唯一read成功image/hash、原会话前缀与32文件worker证据。图一request→ack13.7759396秒、图二16.1056135秒、request1→ack2合计36.22394秒。唯一done `msg_825a2c42c45d`已父验收ack，release为external_terminal retained/processAction=none；旧failed/abandoned结算不改。

这只是本次归档read观察样本，未包含产品截图、选择/Delete、release和收尾，不是未来时延上界。第二图仍是历史取消后图，不代表门闩内编辑或产品GUI通过；不能自行live-ready。本段记录的后续重点为COM探针/主窗发现（现已补离线接口）、原生文件框明确阶段和原Popen产品/服务/客户端/监督器全链启动/退出见证，再形成包含全部实际动作的冻结预算。用户已再次明确允许必要控制电脑，实际控制前仍先完成可审阅结果并说明开始时间、预计时长与范围。

以下保留前阶段结果和共同约束，旧失败、数字与缺口按历史读取，最新范围以上述报告为准。

2026-10-30此前结果见[原始回执与原Popen适配报告](../../verification/async/async-product-evidence-adapters.md)。从`dev=883f333`独立分支完成默认禁用的原MCP结果/PNG/region物理倍率及原Popen创建/原句柄身份适配，另加全新顺序读图计时器与显式UTF-8预检。新增20项及仓库254项Python测试通过；10组旧参考摘要不变，产品/桌面请求0，ready_for_live=false。

新只读图片Task `task_70c8976c2e7e` / Dispatch `ctx_1e46f88cbaf6`已按**failed结算**：实际Pi `deng/gpt-6.1-sol high`及12条assistant记录核验通过，预检PowerShell编码错误发生在init之前，依约停止。request/read/ack均0，无timing-result；父已验收唯一done并ack，external_terminal保留、processAction=none、reclaimable0。修复后的Python UTF-8 preflight只在父新分支，不写回旧冻结或恢复该任务。后续不能重复投递本次或更早failed/abandoned上下文。

下一步继续补native/UIA可信主窗/文件框/dirty模态数据、应用原run UUID与Task绑定、门闩原事件/唯一release以及原Popen外层全链见证；再冻结并测试。实际指定模型两图read兼容性及T1/T2用时仍未取得，不因模型本次可响应而当时限通过。当前没有可运行的产品现场客户端或新现场批准。

以下保留前阶段结果和共同约束；最新实现范围以上述报告为准。

2026-10-30，从已核对的`dev=f81576f`独立分支`feat/async-product-client-offline`完成[产品客户端离线实现](../../verification/async/async-product-client-offline.md)：request/read/ack、一次真实编辑的编排接口、产品Qt主窗/dirty模态及原Popen正常退出状态机均可注入假API测试，默认禁用。新增30项测试、仓库234项Python测试全部通过；没有启动产品/控制服务/输入钩子或运行旧演练，没有新Task/Dispatch/批准。**ready_for_live=false、max_product_launches=0。**

此前控制限定通过保持：[完整关闭现场](control-close-journal-live.md)有双图/回调、一次诊断关闭严格回执→原Popen0→退役→stop，全链无拒绝；资源7寿命3625上传零账本、2880健康全healthy。未知短命进程、长期稳定及性能倍率仍未证明。产品稳定0.10.0、固定0.11.0与独立实验各自的验收边界不变。

## 本阶段可审阅结果

- 新`tools/async_product_client/`只依赖标准库；共享身份、ID/token/忙/排队和原截止，失败不清锁存。request/ack写入新证据目录，唯一图hash及实际read回执不能复用。
- 实际read须从绑定原会话JSONL核对`deng/gpt-6.1-sol/high`、session、调用及成功image的原字节hash，指定会话另作内容判断；不会把辅助`observed=true`或应用日志当作读图。
- 原Popen由唯一创建器直接返回并立即持有，创建前核对完整部署/输入及清理环境，按精确主HWND和动态允许标题验证；dirty模态核对同PID/birth/image和owner，实际read后才明确一次“放弃更改”点击。
- 普通选择/Delete保留前景后验，Delete要求canvas焦点；正常关闭后单独等待原Popen，不再要求已消失窗口保持前景。输入未知/错误不因后来退出0改成功；退役只证明生命周期结束。
- `tools/freeze_async_product.py`生成新离线候选，包含核心、测试、文档、3个标准库见证器、实验22文件、控制包77文件及新输入3份；不生成批准或开启预算。固定23、稳定22及旧对照/竞争/控制证据全摘要按历史同口径复核不变。

冻结时限设计为从目标请求**触发之前**的原本地单调时钟起算：T1门闩图实际read/ack严格小于20秒；T2编辑图实际read/ack严格小于50秒；T3严格小于55秒且应用时钟余量大于5秒时才开始唯一release；回执及应用释放均在原60秒内。本地事件wait每块至多1秒，35/5/40秒正常退出余量及失败120秒零桌面请求不变。这些是执行门槛，尚无新的实际模型计时证明。

## 下一阶段顺序

1. **read记录兼容性已有本次归档证据，产品完整时限仍待验证。** 新任务取得一次36.22394秒两图观察区间，后续引用本轮不变证据，不盲重跑以追逐更快结果。此前编码预检任务已failed结算；以后新的具体任务只能用已测试冻结的UTF-8预检和新上下文。实际产品时序须包含原Snapshot、编辑与release，不能只用归档值推定。当前验证器会拒绝变换/删减image的记录，若需适配先冻结可审计变换链。旧[未执行演练](../async/async-image-review-rehearsal.md)保持failed/abandoned，不能恢复、续投或直接执行其准备脚本。一次快速结果也不能给未来耗时提供保证。
2. **继续接通有界探针、文件框与完整见证链。** 已有默认禁用的原MCP/region、原Popen/原句柄、native/UIA、应用UUID及门闩原事件/release窄适配，仍缺有界COM探针、主窗发现、文件框阶段及产品全链启动器；已复制见证器不等于已完成接入。必须保持持续owner、原Popen/原句柄、精确窗口和普通输入后验，先补假API回归再冻结所有模块/包/EXE/输入。
3. **条件满足后再形成新现场。** NET与铜分别使用新Task/Dispatch/分支/证据及最终审阅材料，每类最多一次竞争，引用不变对照；说明具体开始时间、预计时长和桌面/进程范围后，在用户持续必要控制授权内执行。不先启动短握手进程等批准，不重复已成功的诊断组，不增加组/连接追逐ready。
4. **完整产品判据独立验收。** 同应用时钟必须满足`worker-entered < gate-ready < document-published < gate-released < worker-returned < callback-discarded`，并有门闩内真实删除、新修订/dirty/零走线/A来源图和终图。cancel后的discard不通过，核心的协议`settled`也不能替代完整事件/GUI审计。固定候选仍不能由实验通过代替。

## 交接与授权边界

当前接手只读 [HANDOFF](../../../HANDOFF.md) 与 [AGENTS](../../../AGENTS.md)，再按任务阅读[产品客户端实现报告](../../verification/async/async-product-client-offline.md)。本页曾引用的本机 NEXT_AGENT_BRIEF 等只保留在历史证据／归档中，不再作为执行入口；原失败、冻结、输出和 worker 证据仍只读。

必要控制授权持续，不重复索权；每次现场先完成具体可审阅结果并说明实际时间与范围。本阶段没有安排现场，不虚构开始时间。首次真实拒绝完整120秒无输入/截图/状态/原生桌面请求；Snapshot须有image且指定会话实际read，输入后观察失败只补观察不重发；不关闭指示层、不放宽1秒阈值、不热改或绕拒绝。

后续原字形runtime、固定900000mil极端属性/受控会话结束、新增图元、另存为/未知字段往返、元件放置/布线、完整DRC、生产输出仍分别规划。没有新的产品GUI通过或发布版本升级。

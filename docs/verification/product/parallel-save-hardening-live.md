# 主窗载入生命周期与写出保留：独立现场验收

<a id="explore-ex-030"></a>

**按验证对象阅读**：[产品主窗](#ex030-target-windows) · [同批离线宿主](#ex030-target-host) · [正式 CLI](#ex030-cli-live-result) · [关板先后](#ex030-cli-close-order) · [同窗空板与旧回调](#ex030-cli-accessible) · [Windows 字段覆盖](#ex030-cli-uia-fields) · [网表页签焦点](#ex030-cli-tab-focus) · [独立页签采样](#ex030-cli-tab-sampler) · [联合进程](#ex030-cli-tab-joint) · [Windows 资格候选](#ex030-cli-tab-visible) · [受控入口](#ex030-cli-tab-entry) · [可见持有者](#ex030-cli-tab-holder) · [页签首帧超时](#ex030-cli-tab-live) · [首帧离屏计时](#ex030-cli-tab-timing) · [计时版重绑](#ex030-cli-tab-timed-entry) · [计时版现场](#ex030-cli-tab-timed-live) · [网表避让布局](#ex030-cli-tab-layout) · [布局版九帧](#ex030-cli-tab-layout-live) · [自然加载计时](#ex030-cli-natural-window) · [折叠菜单](#ex030-folded-accessibility) · [外部 H2 候选](#ex030-p0-provider) · [隔离条件](#ex030-p0-isolation) · [管道与首次选线](#ex030-pipe-selection) · [独立构建包](#ex030-runtime-kit) · [PVE 实测](#ex030-pve) · [权限与事件](#ex030-pve-witness) · [前两批只读校准](#ex030-read-route) · [主窗完整树](#ex030-read-cache) · [P1 时限](#ex030-p1-contract) · [四阶段实测入口](#ex030-p1-live) · [P2 首选构建](#ex030-p2-selection) · [P2 选线与键盘实测](#ex030-p2-live) · [P2 字段实测](#ex030-p2-values) · [提交实测](#ex030-p2-commit) · [七步串联](#ex030-p2-chain) · [双放弃框](#ex030-p2-discard) · [原图与续行](#ex030-p2-continuation) · [外部正常收尾](#ex030-p2-finish) · [业务放弃后转场](#ex030-p2-transition) · [H2 延后显示离屏](#ex030-h2-late) · [H2 单运行时](#ex030-h2-channel) · [H2 同批入口](#ex030-h2-entry) · [H2 绑定运行时](#ex030-h2-runtime) · [H2 协调循环](#ex030-h2-coordinator) · [H2 专用持有者](#ex030-h2-owner) · [H2 父级审核](#ex030-h2-replay) · [H2 唯一操作者](#ex030-h2-operator) · [H2 冻结与资格](#ex030-h2-readiness) · [H2 无窗异常收尾](#ex030-h2-faults) · [H2 首图时限](#ex030-h2-image-budget) · [H2 预热候选](#ex030-h2-warm) · [H2 跨端绑定](#ex030-h2-warm-binding) · [H2 预热批资格](#ex030-h2-warm-qualification) · [P2 就绪](#ex030-p2-readiness) · [菜单约束](#ex030-popup-contract) · [时限](#ex030-uia-preload)。

早期固定候选 `374b1d7fdf0e06fd0a7b31890348cc243f7306ca` 的本轮核心范围通过真实 Qt 界面验收：读取排队期间编辑和 Undo/Redo、失败保留、同步失败 inspect 使旧读取过期、双闸门下旧回调不能解除后续 busy、关闭确认取消、真实主窗另存保存点与输出重开。未发现上述已执行路径的产品缺陷；模态重入、同步成功替换、Created 新增及默认拒绝没有在本次现场重演，不纳入本次独立现场通过结论。

[探索 EX-030](../../exploration-backlog.md#ex-030)。[现行离线工具及三板回归](../../topics/engineering.md#pve-offline)只复核历史字节和程序内业务，不重发现场请求，也不改变本文各批次的验收范围。历史命令如需原位运行包，先查[按批次恢复前提](../../topics/engineering.md#pve-retire)；精简前的原位复核结果不能当作当前可直接执行的证明。

[后续稳定性实验](editing-stability-windows.md#timing)已核实机裁切及离屏早晚送达。新版产品与原 H2 冻结的源码范围不同；旧预检按设计拒绝，须先为新检出重新验证材料，不能沿用旧资格。

<a id="h2-renew"></a>

## 开发版 H2 重建与无窗入口

本机用户已准独立 Pi 审核签发，另一 Pi 唯一操作。独立预审会话 `01a27d90-4424-71d4-9a97-50d19823e1d9`（cyxbmw/gpt-6.2-sol，high）仅查证，未签发。**未启动正式宿主，唯一机会未消费。** 不能拿用户同意分工作为本槽的计划、批准、操作者资格或签发方的原始空闲确认。历史冻结 e15febe0… 和旧脚本均保持不变。

- [重建器](../../../tools/ex030_provider/h2_rebuild.py)以 `6100ef8` 的 155 项 src/tests/根 CMake 输入为准；旧日志只提取编译选项。[独立目录](../../../tools/ex030_provider/build-h2-libraries.ps1)重新构建三库，再用原派生规则编译观察核心、公共入口、正式端和不含 Qt Gui、Widgets 的核验端。两个读端均绑定新宿主路径及 SHA，四份合成输入分别复制。旧 H2 三个 PCB 均为相同的 207 字节，不能以文件摘要代替路径、请求与文档身份。
- 证据 `.local-analysis/priority-one/h2/renew1/`，构建 `build/ex030-h2-entry/renew1/`。独立审核核 33 步库构建、20 项制品及两份日志，入口依赖 628 项仅覆盖该编译，不声称涵盖三库所有头文件，也没有独立的读端编译回执。新映像 745be622…，清单 82aec289…，dispatch_allowed=false。
- [独立无窗核验器](../../../tools/ex030_provider/h2_rebuild_check.py)沿用原入口协议与审计，用新槽源和清单复核替代旧构建入口。仅核验端执行正例及错持有者、错映像、创建时间、重复字段、过期、预置和重放；两层原等待分别为 0、5、7、8、8、9、10、11，异常不记为成功退出。
- 首轮无查询预热在 preload 报错，未留下逐相原等待，不能判断是提前退出还是耗时超过 4 秒。保留 readers.log。另用独立诊断 no-query-v2 逐相记录原创建、就绪、关管道与退出，不发送 PID、窗口或查询。十次均回 query=false，原等待 24，创建至退出 100.1～277.9 ms。不把诊断当作第一次预热成功，也不代表冷启动上界或完成了正式整包预热。
- [原件回放](../../../tools/ex030_provider/test_h2_rebuild.py)绑定上述 95 项证据。后续已在独立目录重建[运行时](../../../tools/ex030_provider/h2_rebuild_runtime.py)，未将旧冻结或资格移植到新候选。

**预热包和单帧。** 新目录 `build/pve30/h2-warm-renew1`，包清单 abca098a…、脚本 97180a3c…。首次按仅 4 件变化核对失败，保留 `h2/runtime-build.log`。实际 301 件中变更 5 件：两个 JS 包精确换入对应的脚本、候选及清单摘要，orcad.js 绑定新服务器摘要，.version 按原序复算；另有 CLI 变化。原、新 CLI 全文等长，两份完整文件都按各自清单固定。[静态复核](../../../tools/ex030_provider/h2-rebuild-cli.cjs)用 Acorn 和 eslint-scope 核对两侧声明／引用位置，1299 处仅为 464 种标识符中的 4、6 对换，其他文本相同。不是对任意 JS 的语义等价证明，未忽略此差异或覆盖原包。

独立新槽 `ex030-58c5c24ca95043c2a2fb24c9e6f23008` 已用原握手流程执行一次。只收到一帧 computer.capabilities，未向目标查询、截图或输入。原记录 87dd8dc1…，10 项 trace 汇总 b7a0f5ec…，作业子进程 17 个，CLI、运行时、侧车、提供方原等待和服务退出均为 0，无强退或残留。独立预审复核了包和握手。核完文件、引用、链接和进程后清理握手槽 302 项相同副本及 3 个原生探针编译对象，删除 177873980 字节，归档 0，净减同额，见 `h2/cleanup.json`；保留重建版整包、原握手记录和所有失败。清理后再次复核通过。

同批 Release CTest 26/26，Python 365 项（CLI 112、H2 候选 10、资格 18、重建 4、文档和几何 19、异步 202）通过。见 `.local-analysis/priority-one/authorized-ctest.xml` 和 `authorized-regression.log`。不是旧现场用例的全量重跑。

<a id="h2-renew-readiness"></a>

### 修复版现场链和只读冻结

**当前开发树不能沿用 renew1。** [网表布局修正](../async/async-product-file-dialog.md#net-status-layout)和[窄窗说明修正](../async/async-product-file-dialog.md#canvas-notice)之后，开发树的 `src/ui/NetlistBrowser.cpp`、`src/ui/BoardCanvas.cpp`、`src/ui/BoardCanvas.h`、`tests/NetlistTests.cpp`、`tests/NavigationTests.cpp` 与指定检出 6100ef8 不同。v34/replay.log 与 v35/h2-offline.log 中 `test_h2_renew.Material.test_hold` 正在来源审计处拒绝，不能把下述旧资格当作当前通过。冻结清单 3df5a7d0… 及其 147 项落盘摘要仍一致；清单一致不代表当前源码一致。若需验收新检出，先独立核对候选、材料与资格适用范围，不改旧链、不重发原资格、不消费现场次数。

**现版复核。** [独立比对器](../../../tools/priority_candidate.py)在 v36 以 a80fdb0、v37～v39 以 a5c85ac（画布无障碍说明）、v41、v42 和 v44 以 c6204ed（空画布帮助）为产品基线，对照 renew1 的原 manifest 82aec289…，在同一范围分别检查 Git、索引、工作树字节和实际文件集合。155 项中 150 项相同、5 项不同，精确为上述三个 UI 文件和两个测试文件。另复核 3df5a7d0… 对应的 147 份冻结材料，全部原摘要不变。各批独立的 comparison.json 同时记录当批普通 Release、独立目标与冷读端映像摘要；仅用于检查版本偏移，dispatch_allowed 和 ready_for_live 均为 false。既不证明重建了 H2 入口，也不把新检出解释成旧候选。

[派生规则](../../../tools/ex030_provider/h2_renew_chain.py)固定 13 项原模板的换行归一化摘要，再在 `build/priority-one/h2-renew1/` 生成独立模块。实际冻结用落盘字节，不对现场材料归一化。签发核对、等待者、持有者、操作者、协调器、双读和事后审核均使用[同一修复版材料](../../../tools/ex030_provider/h2_renew.py)。旧控制样本只作算法或证据基线。原握手复核拆出单独入口，避免向资格命令的唯一 JSON 回执混写诊断行；不再启动握手。

- 输入清单 `renew1-inputs/manifest.json`（a5f91afc…）从重建入口清单中逐项核到四份独立副本；不得用旧输入清单，即便内容相同。操作者预检核新包、证据、输入和冲突；预检通过不代表桌面空闲。
- `.local-analysis/priority-one/h2/readiness/` 下冻结摘要 `3df5a7d0f71ee4b2f3713b7110474ba654e4ea5de5f9aa804f0bf82efdbdf0a9`，147 项来源摘要 `688f1969a53e0076fef7f67878f46457a30dc18978692ad4cd0a197b5259513d`，包括全部派生脚本、输入清单及 CLI 比较器。写入后原位只读复算一致。占用测试另核 344 个文件，含 20 项入口制品、301 项包内容和资格原件；不是 344 个进程。独立预审复核了派生文件、路径与全局门。
- [修复版专项](../../../tools/ex030_provider/test_h2_renew.py)复用旧版拒绝模型，另核跨批命令、替换摘要、读端选择和旧宿主拒绝。15 个双读阶段、10 个动作回执及精确 500 ms 拒绝边界是异源历史样本的内存检查，不是同一现场。保留 `renew-model.log`、`renew-core.log`：旧 Operator 与 Publication 夹具要求旧产品来源，旧准备期回放要求旧脚本集合，在现树均拒绝；另一次从工具子目录调用候选测试找不到 tools 包，须从仓库根运行。未改旧 pin 或移植旧资格。

[原资格与无窗交接](../../../tools/ex030_provider/test_h2_renew_prepare.py)：唯一操作者 Pi `01a27d2f-33f5-725b-ab59-ef7c4cd33792`（cyxbmw/gpt-6.2-sol，high）以独立 bash 执行修复版 qualify；原调用 1db5f425、紧邻回执 7914ae6f，间隔 5227 ms。前缀 4131259 字节、aa1c8256…；含回执 4132211 字节、6923eee9…。实核原始记录与冻结批次，未重发资格。原日志仍需由同一在用操作者保持，不能把前缀复制到新会话。

无窗交接使用独立 30 秒上限。父进程先占用冻结、来源和整包，再通过原继承句柄和父管道交给固定的 Python 子进程，子进程重复核验同批材料。父级占用完成 4196.5162 ms，至原等待 8620.5365 ms，退出 0。七项原件在 `renew-preparation/`，总摘要 d4e965f8…。只核材料交接，未送窗口动作，不说明 500 ms 现场预算可满足。修复版专项 30 项，连同候选、旧资格模型、重建、持有者、协调、历史计时、几何、文档，本轮选定 110 项通过（`renew-verified.log`）；不含上述仍拒绝的历史同批测试。无产品或 GUI 改动。

**仍未放行。** [独立核准入口](../../../tools/ex030_provider/h2_renew_authority.py)两摘要为空，与旧批共用同一个全局一次标记。签发方需要亲自收到当批用户空闲原行，独立核准两份原件并在准备期内完成唯一 inspect；不得使用协调转述或旧确认。其余时限与条件见[独立资格](#ex030-h2-warm-qualification)。

~~~powershell
python -X utf8 -I -S -B tools/ex030_provider/h2_rebuild.py verify renew1 82aec28997fc244c41674afaa899d953c481c168e2d8e52076872ad3938b64d2
python -X utf8 -I -S -B tools/ex030_provider/h2_rebuild_runtime.py review
python -B -m unittest discover -s tools/ex030_provider -p test_h2_rebuild.py
python -X utf8 -I -S -B tools/ex030_provider/h2_renew_chain.py verify
python -X utf8 -I -S -B build/priority-one/h2-renew1/r1_h2_readiness.py --project-pve verify
python -X utf8 -I -S -B tools/ex030_provider/test_h2_renew_prepare.py review
python -B -m unittest discover -s tools/ex030_provider -p test_h2_renew.py -v
~~~

## 后续候选：真实重入触发与证据边界

<a id="ex030-p0-provider"></a>

### P0-A：只读候选已生成，未接入运行时

**离线通过，不是 P1。** 子派发 `task_464697e06ba4/ctx_44c388fa3b36`（Pi `01a27126-db72-75e6-bc0c-ec5573ccd911`）等待模型超时，未交补丁，按失败结算。协调者在其结束后独立实现以下候选。P0-B、P1 和 P2 子任务各自交付的是预检、计时框架和离线模型，不是现场放行。

- [生成器](../../../tools/ex030_provider/build.py)校验 Orca v1.4.284 [上游 Windows 脚本](https://github.com/stablyai/orca/blob/d02f63665294434d86853308bdff93e484b43ca2/native/computer-use-windows/runtime.ps1)（LF，Git blob `80f97aaa4251ff233971a4495a5a2fe4f3e6b986`，与已安装版按行相同）和固定独立校准器 `build/ex030-cache/batch.exe`。只在本机忽略目录生成，不下载、不改安装、不覆盖不同候选。生成结果含绝对目标路径；本机 SHA-256 `59f6db319d5ab4345ae8f2b16fa01f22bd834fb9ae151ccf4c299b1bc0cbe493`。
- [只读入口](../../../tools/ex030_provider/cache.ps1)仅允许握手及指定 PID、HWND 的无图整窗请求，拒绝子树、激活和所有输入。缺原创建者传入的 PID、出生时间或映像、完整性、窗口根不符即拒绝；不按进程名枚举其它窗口。保留上游应用许可、窗口归属检查、快照代次、响应关联与渲染函数。[节点适配](../../../tools/ex030_provider/Node.cs)为每次请求新建缓存，使用 `AutomationElementMode.None`；从缓存读属性与模式后交给原渲染器，不复用实时对象。不支持的原生编辑控件、跨进程、缺关键字段、重复运行标识或超限均停止，不回落原生编辑读值。节点和深度限制约束缓存转换，不代表 Windows 建立缓存之前已限制遍历量，因此不能扩到任意应用。
- [无窗口验证](../../../tools/ex030_provider/verify.py)使用真实 Windows PowerShell 5.1、默认策略、原 `-Serve` 就绪和握手。未设置目标绑定，9 个无绑定或越界请求均未返回快照，空输入退出正常。另一个无绑定进程使用[纯内存节点](../../../tools/ex030_provider/replay.ps1)回放 7 份[历史批量样本](#ex030-cache)，共 567 个节点；核字段、层级、坐标、禁用状态与动作集合。只有展开文件菜单和选中 FT 两份有同阶段 Orca 原树，107 + 108 行文本逐行一致。其余五份的矩形仅核屏幕坐标。旧样本未记录 `IsPassword` 与范围值 `IsReadOnly`，回放占位值及另外的遮盖、可写性、文本裁剪、缺字段、截断测试只属合成验证。

~~~powershell
# 需本机固定上游、校准器、ex030-cache/manifest.json 与所列原始样本；不是现场启动器。
python -B tools/ex030_provider/build.py
python -B tools/ex030_provider/verify.py
~~~

本机 `.local-analysis/acceptance-wave/ex030-orca/` 的 `upstream.ps1`、`provider/runtime.ps1` 和 `provider-dev/`。初次运行相对路径点入失败；后续验证脚本将环境复制为普通字典后读取 `SystemRoot` 大小写不符，现已改正。未执行真实窗口的 `GetUpdatedCache`、未验证实际双路时延。下一步先解决[隔离运行时](#ex030-p0-isolation)和脚本身份、策略与独立退场；不能以本候选替换现用实例的提供方，或以离线握手、原生微基准宣称端到端通过。

<a id="ex030-p0-isolation"></a>

### P0-B：原版运行时不满足本轮隔离条件

**只做静态预检，未启动第二个 Orca。** 本轮要求不碰现用配置、安装和桌面，不新增网络监听。Orca v1.4.284 的 [Electron](https://github.com/stablyai/orca/blob/d02f63665294434d86853308bdff93e484b43ca2/src/main/startup/runtime-startup/main-process-runtime-launch.ts#L59-L68) 与 [orcad](https://github.com/stablyai/orca/blob/d02f63665294434d86853308bdff93e484b43ca2/src/main/orcad/host-runtime/orcad-runtime-rpc.ts#L11-L30) 正常启动均启用 WebSocket。[本地传输启动之后](https://github.com/stablyai/orca/blob/d02f63665294434d86853308bdff93e484b43ca2/src/main/runtime/rpc/server/runtime-rpc-lifecycle.ts#L106-L155)还会初始化主机描述和网络传输。CLI 走本地命名管道不等于整个进程只用管道；禁用配对邀请不关闭监听。未发现符合条件的原版启动方式。

两处独立兼容门：指定的 [Windows 脚本不存在时会回落](https://github.com/stablyai/orca/blob/d02f63665294434d86853308bdff93e484b43ca2/src/main/computer/desktop-script/desktop-script-provider-paths.ts#L16-L40)，不能仅凭指定路径相信已加载候选；[官方启动参数](https://github.com/stablyai/orca/blob/d02f63665294434d86853308bdff93e484b43ca2/src/main/computer/desktop-script/runtime-host/windows-powershell-execution-policy.ts#L1-L33)即使在首选模式也显式传执行策略，而本轮 `timing/audit_p1.py:validate_policy` 不接受任何此类覆盖。需另核只管道、独立用户环境、保留来源与权限检查且不覆盖执行策略的构建，实证原进程、实际脚本、时钟关联和正常退出。不能靠启动失败后回落或只关一个选项代替。

本机 `.local-analysis/acceptance-wave/ex030-orca/isolation/`，Pi `01a27126-db89-7594-8c65-198127925c8b`。复核 `source-lock.json` 的 116 份源码摘要，109 份有公开树或目录条目校核。`preflight.py` 退出 3 表示证据有效但原版不通过；7 个预检反例拒绝、安装清单检查退出 0。`build-checklist.md` 是待验方案而非启动许可。

<a id="ex030-pipe-selection"></a>

### 隔离构建与首次选线：组件已验证，未放行现场

原版限制见[隔离预检](#ex030-p0-isolation)与[首次选线](#ex030-p2-readiness)。以下是两个**不能互换**的源码候选，既未修改安装、产品和冻结宿主，也不以新探针代替 H2。

#### 管道专用入口

[覆盖层生成器](../../../tools/ex030_provider/pipe_overlay.py)从 `d02f63665294434d86853308bdff93e484b43ca2`（Orca 1.4.284）已核对的源码生成 `read/`、`select/`。按 SHA-256 和 Git blob 拒绝基线漂移；新文件或锚点不符不就地修补。原方案要求可丢弃的 Windows 用户和桌面（本机改按[项目 PVE 方案](#ex030-pve)），将其中一套 `src/` 叠到同提交的全新源码副本。以[官方构建入口](https://github.com/stablyai/orca/blob/d02f63665294434d86853308bdff93e484b43ca2/config/scripts/orcad-distribution/server-bundle/orcad-entry-build.mjs)生成本槽 orcad、CLI、同目录 computer-sidecar 及原生依赖，另核 Windows CLI 启动器。不能把片段覆盖到现用进程或仅凭 `node` 转译通过宣称构建成功。

- [专用入口](../../../tools/ex030_provider/pipe-entry.ts)走 Node 版 `OrcaRuntimeService` 与 `OrcaRuntimeRpcServer`，不进入普通 serve 的浏览器、SSH、推送、更新与自动化流程。保留实例锁、配置占用、原团队权限、原鉴权、原派发和侧车。只允许命名管道，先生成并发布独立来源；鉴权后限 `status.get`、`computer.capabilities`、`computer.getAppState`，仅第二套另准 `computer.click`。CLI 在读元数据前约束目录，发送前再核 PID、运行时代次、唯一管道和来源。Node 版时延不能推算 Electron 版。
- [本槽策略](../../../tools/ex030_provider/pipe-policy.ts)要求独立空配置、已绑定目标和专用目录，脚本固定为本槽 `bin/runtime.ps1`，检查真实路径、单链接和构建摘要。不会回落安装版、单次桥或执行策略重试，常驻桥和侧车只建一次。关停由原创建者通过标准输入发起；停止受理、断开 IPC、结束标准输入并核子进程退出。不能把握手等同实际脚本身份；文件占用防替换、Windows SID、ACL、原始创建和退出记录仍由未来独立持有者验证。
- [组件回归](../../../tools/ex030_provider/verify_pipe.py)在 Windows 用 Bun 1.4.5 做独立语法转换、Node 26.15.0 [加载实际模块](../../../tools/ex030_provider/pipe-test.mjs)，**不是**固定 Node 24 的全量编译、类型检查或运行时。两套均由原始子进程持有原 `UnixSocketTransport` 的 Windows 命名管道，父级用 `GetNamedPipeServerProcessId` 核对后仅交换随机挑战。另经宿主注入点启动一次真实 PowerShell 5.1 常驻桥；就绪、握手、缺绑定拒绝、退出均正常，提供方及 Node 均为 0。模拟拒绝启动后再请求，仍仅一次启动尝试。脚本缺失/损坏、继承环境、错误端点均拒绝。两个组件未用自制 RPC 串接，无用户配置、应用查询或窗口输入。

#### 从未选择的 A 开始

[独立探针](../../../tools/ex030_provider/SelectionProbe.cpp)链接同批产品库，仅接收 207 字节 A。可见分支不调用 `focusPrimitive`、QTest 或置前函数，30 秒后只认一次画布按下、释放、选中第二条自由 FT、移动命令启用及文档、修订、历史保持。它没有 B/C 和续行。离屏分支不点鼠标；用实际画布反变换和产品 `BoardHitTester` 对照 49 种尺寸，每个中点及周围 8 点共 441 个位置均只命中走线索引 1，缩放、平移和隐藏底层均拒绝。这是**几何验证**，不是选中证据。

[选线构建](../../../tools/ex030_provider/selection.py)锁定 `build/ex030-selection/probe.exe`（`5285f30623e94bb18f7301b1f98baa1234cf21c7a7879c7e07901fd56a343721`）。[专用动作](../../../tools/ex030_provider/selection.ps1)以原 `computer.click` 路由、原进程许可与原鼠标发送函数，另要求显式单次授权；不使用 `restoreWindow`，也不对通用应用开放坐标点击。请求限独立进程、明确 HWND、无图、完整树、左键一次，不带索引或修饰键。只有刚读到未选中主窗、96 DPI 及初始视图时才允许目标板点 (750,100)；取画布局部整点后再加窗口内偏移。

- 原持有者须先独立核对同代双路完整树、活动 Qt 记录、夹具和业务守卫，才可独占发布本槽 `select.once`。许可绑定快照、PID、出生时间、窗口、点位、线程、首次守卫 QPC 和输入标记。请求先记一次、许可原子改名消费；不得用许可签发时间重置读数起点。此处**不提供自签入口**。
- [最后守卫](../../../tools/ex030_provider/Foreground.cs)在定位前和按下前查真前景、窗口归属、线程焦点、遮挡、指针、输入和严格小于 500 ms；不能排除检查与系统投递之间的竞争。后验要求原 HWND、新快照和完整属性面板摘要（底层 6、源行 4、12 mil、附加 42）。[合成测试](../../../tools/ex030_provider/test-selection.ps1)核 49 处坐标与产品一致、16 类错误请求与后续重试、过期/重置、错框/旧代次和错误属性均拒绝。真实前景与输入送达、独立 Qt 后验、原等待仍未验；失败或未知不补发。

#### 复核及下一门槛

本机 `.local-analysis/acceptance-wave/ex030-orca/pipe-selection/`：两套 `manifest.json`（读 `07b756c4…`、选 `ff6d6b5b…`）、`pipe-results.jsonl`、`geometry-result.txt`；两份提供方 SHA-256 分别为 `59f6db31…`、`0e7a0ca9…`。复核需要本机已锁上游、`verify_pipe.py` 所列五个同提交原始模块、`main/orcad/main.ts`、固定探针和先前样本。初版 Node 26 不再支持 TS transform，改用已有 Bun；增补许可测试时发生未加载判定函数错误，修正后复核。首次构建脚本 [build-selection.ps1](../../../tools/ex030_provider/build-selection.ps1) 不覆盖旧映像，重建摘要不符须另核。

~~~powershell
python -B tools/ex030_provider/pipe_overlay.py
python -B tools/ex030_provider/selection.py
python -B tools/ex030_provider/verify_pipe.py
python -B tools/ex030_provider/verify_selection.py
~~~

**本节仅组件验证。** 后续[项目客体构建](#ex030-pve)及[身份见证](#ex030-pve-witness)已补能力查询，不代替读窗。须确保只用本槽，不新增网络监听，另核实际权限与路由。后续[只读 P1](#ex030-p1-live)已达标，[后续独立构建](#ex030-p2-live)已分槽核首次选线与键盘。当前探针并非正式宿主，不能直接换映像复用。后续仍受[完整动作门槛](#ex030-p2-readiness)限制。

<a id="ex030-runtime-kit"></a>

### 独立 Windows 构建包：初版跨机器方案

**旧方案未另建客体，当前使用[现有 PVE 客体](#ex030-pve)。** Windows 11 ProfessionalWorkstation 10.0.26300，查询 `Win32_OptionalFeature` 得到 `Containers-DisposableClientVM`、`Microsoft-Hyper-V-All`、`HypervisorPlatform` 的 `InstallState` 均为 2（禁用）；没有找到现成虚拟化管理入口、Windows 安装介质或可用的一次性桌面。`HypervisorPresent=True` 和存在 `WinHvPlatform.dll` 均不能证明有可用客体。未启用系统功能、建账户、重启、调整执行策略或运行新的 Orca 服务。

**已做。** [打包器](../../../tools/ex030_provider/pack_runtime.py)只面向[只读构建](#ex030-pipe-selection)。本机 `.local-analysis/acceptance-wave/ex030-orca/runtime-kit/payload/` 共 24 个文件、242,714,483 字节；只用于本机独立验证，不随仓库发布。Git 浅层包固定 `stablyai/orca@d02f63665294434d86853308bdff93e484b43ca2`，41,793 个对象；重新导入并全量检查，目录树 `7e99b95a7dbecff8988b326141fb0963a7ba8c85`，检出 37,356 个文件，逐字节核对 10 处改动、2 个新增入口，`pnpm-lock.yaml` 不变。脚本从客体槽而非主机路径绑定校准器；仅资格模式不创建虚假目标，RPC 限 `status.get`、`computer.capabilities`，PowerShell 仅握手。补齐上游打包过程中除 `--orcad-smoke-load-check` 之外的 `--orcad-structured-provider-load-check` 分支，不跳过加载检查。

- [客体工具](../../../tools/ex030_provider/guest_runtime.py)按上游 Node 固定摘要、本版 `packageManager`、npm 原生包完整性和 Bun 官方发布摘要校验。Node 24.22.3（含单独的 headers、node.lib）、Bun 1.4.4、pnpm 12.18.0 均已取回；pnpm 的 npm 主包是启动器，另备 Windows x64 原生包。三个可执行文件均校验并实跑版本。用固定工具重跑原命名管道和常驻桥组件，提供方与持有者均退出 0。仅语法转换，不是 TS 类型检查、全量链接或服务运行。
- [客体资格查询](../../../tools/ex030_provider/guest_probe.py)的目标是构建后以同槽 `orca.exe` 与 `orca-launcher.cfg` 走实际服务模式，核对管道服务 PID、原 CLI 能力回执、退出与作业剩余进程。不读取其它应用、导出鉴权材料或发布动作许可。**此链路尚未在客体执行**。断开网卡不证明没有短时监听；仍需独立见证全树监听事件、实际脚本、权限、侧车与提供方的原始等待。不得因能力查询成功直接放行 P1。
- [六组回归](../../../tools/ex030_provider/test_guest.py)通过。实际 `build` 和 `probe` 在本机均因来源系统相同拒绝，未生成工作树。原始结果见 `runtime-kit/test-results.log`、`build-refusal.log`、`probe-refusal.log`。上游压缩包遇重置和直连超时，改用浅层 Git；首次直连超时退出，代理首试遇失效锁，核查原进程后只清本次临时下载，代理再次取得完整树。记录见 `source-fetch.log`、`source-proxy*.log`、`cleanup-*.json`。清理下载残片和冗余索引等净减 62,764,238 字节，无新增归档；只保留一份完整源码包。

**旧版跨机器方案的执行条件（非本机现行步骤）。** 需要独立确认可丢弃、无主机资料映射的 Windows x64 客体，使用普通用户及本地交互桌面。构建时需要网络取锁定依赖，客体预装 Git、Python 3.12+ x64、MSVC x64 开发环境、Windows SDK、Rust/Cargo，另留至少 18 GiB。包不是可直接运行的二进制，也不包含 Windows 授权、这些系统工具或全部依赖缓存。把 `payload` 单独复制到客体短路径（如 `C:\Lab\payload`），勿共享工作站配置或挂载整个仓库。首次执行前从可信渠道比对启动脚本和清单摘要；机器指纹不同及命令行声明不能代替外部隔离审核。只用 `python -B`，避免把缓存写入已核验的输入包。

~~~powershell
# 此批摘要只适用于本机已生成的输入；重新打包须独立核验。
$h = '42cffba6d3074958473dca0109ed86bf4347516c13f3afb9ea08748d30719c0e'
if ((Get-FileHash .\guest_runtime.py).Hash -ine '8136ee10523604659f462a4cd36ad126be6b15a3021ae91955ab3c9f3171b9be') { throw '入口不符' }
python -B guest_runtime.py verify --manifest $h
if ($LASTEXITCODE) { throw '校验未过' }
# 仅已核准客体，在普通权限的 x64 开发命令环境中执行。
python -B guest_runtime.py build --manifest $h --disposable-guest
~~~

构建成功后先对 `work/build.json` 和制品独立审核，再由虚拟化环境断网并准备监听见证；使用 `probe --manifest $h --disposable-guest --build-hash <已核准摘要>`。失败保留拒绝、销毁客体，不对活动主机尝试。资格通过后[双路计时](#ex030-p1-contract)及[首次选线](#ex030-p2-readiness)另行立槽，不得挪用此包作为实机通过记录。

<a id="ex030-pve"></a>

### P0-B 实测：项目专用 PVE 客体已构建并完成真实 CLI 能力查询

**适用范围。** 用户确认当前 Windows 专用于项目并同意在此隔离开发。实查 QEMU Q35、Proxmox distribution of EDK II；不要求 PVE 回滚、额外 Windows 客体、嵌套虚拟化或整机断网。保留活动 Orca、原安装、配置、系统策略及冻结输入。采用普通用户、独立构建树、每次全新用户数据目录和匿名作业；不是独立安全主体，也不证明 Windows 原生另存框的用户级历史隔离。以下替代[早期构建包](#ex030-runtime-kit)对本机的部署前提，不改写当时的拒绝，也不放宽现场条件。

**构建。** [构建器](../../../tools/ex030_provider/pve_build.py)在 `build/pve30` 创建独立源码、依赖、缓存和工具目录，按旧输入清单和来源机器核验，不改 `payload`。复用 Git、Python 3.15.3、VS 2022 Build Tools 和 SDK。Rust 1.100.1 的 `cargo`、`rustc`、`rust-std` 三个 Windows MSVC x64 组件来自 `static.rust-lang.org/dist/2026-11-27/`，保留 `.local-analysis/acceptance-wave/ex030-orca/pve/` 下同名 `.tar.xz` 与官方清单，按固定摘要只解出 bin/lib。新树首次顺序：`python -B tools/ex030_provider/pve_build.py <步骤> --project-pve`，依次 `init → rust → deps → bun → build:packages → mobile → build:mobile-web → process-tree → tc:node → tc:cli → build:orcad`。已有树不要重做初始化；不要覆盖已核准制品。分阶段修正后得到 13 个源码差异，主项目和 mobile 锁均未改变。复现依赖上述本地包及官方依赖源，不是离线全量镜像。

- 根目录普通安装触发 Electron 下载超时，改按上游 Node CI 的 `--frozen-lockfile --ignore-scripts`，另构建必要组件。一次过早类型检查引发重复安装，停止该子树并固定同一 store。Windows 进程模块首次全编出现 FTK1011，仅该次重编流程关闭 MSBuild 增量文件跟踪，未改系统长路径。首次 Rust 版本探测 10 秒超时，60 秒内复核成功。默认 Bun 启动文件未就绪，原生 tsc 两次占用过大而中止；单独重建锁定 Bun，改用上游 Bun 单线程检查并修正两个未读属性。最终 Node 17,823、CLI 5,259 文件无类型错误；mobile-web 校验 213 个资源。
- 初次构建缺进程树模块，补跑上游原生构建。打包器还会调用 `--orcad-profile-state-preflight`，已接回原配置及原生预检。输出在 `src/out` 时上级 npm 模块的 `getProcessCreationTime` 为 undefined，同目录模块为 function。改用源码树外 `dist/orcad` 后，上游加载、原生与 worker 检查通过；不是跳过预检。最终 `0.1.0+f436959b25ca`，12,033 个模块，配套 Node 24.22.3；`dist/build-0.1.0+f436959b25ca.json` 覆盖 301 个文件及脚本、Node，SHA-256 `eccc26475b64923f900f57424fc9910960ee572daccf1c6b82450ad33a79acd5`。仅本批有效。`pve_probe.py seal --project-pve` 独占写出新清单，不代替独立审查。

**真实资格槽。** [探针](../../../tools/ex030_provider/pve_probe.py)只运行 `probe --project-pve --build-hash <核准摘要>`，新建私有根、锁住关键文件、限定 `EX030_PROBE_ONLY`，使用同批 Rust 启动器、CLI、只管道服务、侧车和 PowerShell 握手。保留原 RPC 鉴权和团队权限逻辑，复核自然产生的运行时代次、独立管道持有 PID、新建 SQLite 配置、能力回执与动作全禁用。未导出鉴权数据或查询应用。

- 首次收尾 15 秒超时，后两次定位侧车仅断开 IPC 时超时；改由服务在资格查询后明确通知侧车，PowerShell 收 EOF 并 close 后回传确认，服务等侧车 close、清理结束才自行退出。两次额外诊断拒绝后，按上游源码确认只接受一条带时间戳的 `profile_state_authority_selected` 新建声明，旧配置、迁移或其它输出均拒绝。第六槽通过基础查询；追加常驻句柄检查后两次拒绝系统控制台宿主，现只另认 System32 下的 conhost，同样核原等待。
- 最终 `probe9.log`：槽 `ex030-d9c8b3f3481e4cb89c2c03f0f19369b4`，服务 PID 10416；CLI、服务、侧车、PowerShell 及四个控制台宿主退出均为 0，作业余量 0。82 次 IPv4/IPv6 TCP 监听和 UDP 端点抽样未发现本作业监听。2.874 秒是含启动和退出的一次资格查询，**不是 P1 的窗口采集耗时**。证据见 `pve/` 下 `deps*.log`、`proc-tree*.log`、`build*.log`、`tc-*.log`、`probe*.log` 和 `cleanup.json`；清理错误布局产物及冗余缓存，按最后硬链接净减 800,013,045 字节，无新增归档。[六组非现场回归](../../../tools/ex030_provider/test_pve.py)通过。

**仍待验证。** 快照抽样不排除瞬时监听，资格查询成功不证明拒绝路径；后续[身份与权限见证](#ex030-pve-witness)已补实测进程来源。连续网络事件仅作可选诊断，仍缺实机读窗权限核验。显式退出握手仅用于资格模式，不能直接换成窗口读取。另核固定只读校准器、同代双路与请求时钟，才可进行[四阶段 P1](#ex030-p1-contract)。首次选线构建、原生另存和正式 H2 均未启动。

<a id="ex030-pve-witness"></a>

### P0-B 见证：身份链和退出实测通过，连续网络事件仅作可选诊断

复用[项目客体制品](#ex030-pve) `0.1.0+f436959b25ca`，未重编或修改候选。`python -B tools/ex030_provider/pve_preflight.py --project-pve` 为[只读输入及源码权限预检](../../../tools/ex030_provider/pve_preflight.py)，不是操作许可。`pve_probe.py` 的 `passed` 只评价单次资格查询，`p1_allowed` 和 `dispatch_allowed` 均为 false。

- **权限分两层。** [上游方法声明](https://github.com/stablyai/orca/blob/d02f63665294434d86853308bdff93e484b43ca2/src/main/runtime/rpc/methods/computer/computer.ts)中 `computer.capabilities` 只需 `workspace`，`computer.getAppState` 和 `computer.click` 要求 `desktop-control`。不能由查询成功推出有读窗权限。[源码测试](../../../tools/ex030_provider/pve_policy.js)用已核树及原调用者判定函数，验证未授桌控的配对方对后两者均被拒绝、有授权的对应正对照通过；仅比较方法声明，不执行读窗或点击。在内存合成受管团队禁止状态，原团队检查及能力入口均返回 `computer_use_disabled`。这四个拒绝是源码回归，非真实配对或在线权限拒绝证据。
- **本机实测。** [身份见证](../../../tools/ex030_provider/pve_witness.py)以原句柄核对 CLI 启动器、服务、侧车及 PowerShell 的映像、出生 FILETIME、作业成员、同用户和会话 2、中完整性、未提升。[ACL 与 CIM 查询](../../../tools/ex030_provider/pve_witness.ps1)核私有根、bin、启动器、配置、提供方、profile 及元数据文件所有者和访问规则。仅按仍持有的三个常驻进程核父链、出生时间及完整参数，确认 `-NoLogo -NoProfile -NonInteractive -File <本槽脚本> -Serve`，无策略覆盖。SID 和命令行不入报告。不能据此推断同用户所有进程相互不可访问。
- **作业及退场。** 首槽在取得常驻句柄时成员已变化，拒绝。后续资格槽在 CLI 原等待后固定给控制台宿主 150 ms 收尾，不重发查询，不适用于 P1。第二槽验证身份，第三槽接入作业完成端口；最终槽在 ACL 检查前同时开始端口抽样和作业事件记录。`build/pve30/ex030-9cc8e8231dac48f089033178006889a1/probe.json` 的 SHA-256 为 `5e92a524c9fccdca63982e54f1f9fcc49fea734473fbc65de4c7e570990c84de`。服务 10128、侧车 16848、提供方 11680、CLI 启动器 9980 和三名常驻控制台宿主原等待均为 0，剩余子进程 0。作业累计 17 个子进程（含见证工具），17 对创建和退出通知与内核计数相符。收到通知时的相对时刻不是内核创建时刻。149 次端口快照合计覆盖全部 17 个进程号，未见 TCP 监听或 UDP 端点；这不排除两帧间短暂监听。
- **历史诊断。** 普通权限 `StartTraceW` 尝试唯一空实时会话，返回 5（拒绝访问），未启用任何事件提供者。Security 日志元数据不可读，TCPIP 的 Operational 和 Diagnostic 通道均未启用。`preflight.log` 预期退出 2。未提权，未改系统审计、网卡、用户或执行策略。现行约束仍是专用管道、不新增监听、保留进程树与端口抽样，发现异常即停；不要求用连续事件证明瞬时状态。用户批准必要时为独立监测进程单独请求管理员权限，不适用于 Orca、采集器、构建器或更改系统策略。默认预检不请求提权也不创建 ETW 会话；显式 `--trace-access` 只诊断普通用户能否创建空会话，不能证明已采集网络事件。

本机证据 `.local-analysis/acceptance-wave/ex030-orca/pve/witness/` 的 `identity1.log` 至 `identity4.log`、`log-status.txt`、旧 `preflight.log` 和新 `inputs-only.log`；[十组非现场回归](../../../tools/ex030_provider/test_pve.py)覆盖参数替换、身份错配、事件丢失、输入漂移及可选监测与默认预检分离。剩余现场见[探索 EX-030](../../exploration-backlog.md#ex-030)。

<a id="ex030-read-route"></a>

### 前两批独立主窗只读校准：已到达提供方，未取得有效 Orca 树

**结论。** 此处为 P0-B 只读资格校准，非 P1 四阶段或 H2。两版各用一个新槽，均失败且已结算，禁止重发。首版发现本地 CLI 读窗前还要读取工作目录；第二版实际通过原 RPC、权限及侧车到达指定 PowerShell，但缓存缺 `IsPasswordProperty`，按缺关键属性拒绝。独立读取器两次各核 108 节点，不能代替 Orca 原路成功。

- **构建及只读边界。** [构建器](../../../tools/ex030_provider/read_build.py)和[内存覆盖](../../../tools/ex030_provider/read-bundle.mjs)使用同提交上游打包入口及原生检查，保留 `dist/`、原资格脚本及冻结输入。两批各 301 份制品，跑过加载、原生及 worker 预检；不是对新覆盖的全量 TS 类型检查。旧脚本要求其旁的 `target/batch.exe`，与原审计器要求的绝对路径冲突；本版脚本固定为本机 `build/ex030-cache/batch.exe`，继续核 SHA-256、创建时间、PID、完整性及指定主窗。新槽含独立 Node、CLI、服务、侧车及脚本；拒绝选线及输入。退出握手覆盖真实只读模式，不修改权限模型。无窗[握手](../../../tools/ex030_provider/read_route.py)各通过一次，见 `hello1.log`、`hello2.log`。
- **时钟。** [Node 原生读数](../../../tools/ex030_provider/ReadClock.cpp)与父进程使用同机 QPC；[采样钩子](../../../tools/ex030_provider/read-clock.ts)在运行时收到请求、侧车向提供方写请求前、完整响应帧可用时取样。仅对鉴权成功的指定方法保存方法、ID 和时刻，不落盘 RPC 鉴权正文。按本槽独占文件保留原始提供方帧，不用旧时间、墙钟或从最终响应反推。
- **第一批。** `build/pve30/read-build/`，`0.1.0+c720d8580cf2`，清单 `613c8638877c96b5d90aa594fb7e1cbe9a64c177f7c792dd5b6ab732eca9ff1e`，现场 `ex030-ac8cff4ef8a340ed96ce295f6828228c`。`bad_request`、CLI 退出 1，没有第二个提供方请求。上游 [getComputerCommandTarget](https://github.com/stablyai/orca/blob/d02f63665294434d86853308bdff93e484b43ca2/src/cli/computer/computer-command-target.ts)在固定参数下会经 `getBrowserWorktreeSelector` 读取工作树与文件夹目录，旧白名单不含两者。首批未保存被拒绝的方法名，不能断定并发两请求的先后。
- **第二批。** `build/pve30/read-catalog/`，`0.1.0+94fdfa2052ec`，清单 `1810c02940f416074095af38215ad65bfefac54c2eb50996f8c320c3f850b365`，现场 `ex030-bb7f9aa4dc9c420b980dbfd9eced39dc`。仅在绑定目标的本地所有者请求下，经原派发器允许精确形状的 `worktree.list`、`folderWorkspace.list`，实测两者均空。未借用现用目录或改 CLI 参数。请求 2 的 PID、HWND、无图、无恢复、方法、请求 ID、侧车与提供方进程及 QPC 关联已核。首次守卫前起算：独立读取器等待 115.581 ms，运行时收到读窗 190.176 ms，向提供方发送 193.716 ms，收到错误帧 385.625 ms，CLI 首字节 390.150 ms，两路汇合 453.841 ms。**这是错误路径，不是 500 ms 达标成绩。** CLI 1、读取器 0；目标、提供方、侧车、服务均退出 0，无残留。收到 24 对作业通知，内核累计 30 个子进程，对账失败，不以余量 0 追认。
- **当时的限制**（后续见[主窗完整树](#ex030-read-cache)）。不把缺失的密码属性当作 false。独立样本不含 30019，复核有 6 个编辑、3 个范围、1 个其它非空值和 98 个未见值的节点；错误原帧不含节点位置，不能推定哪一类缺属性。新版本应先做仅记录缺失类型及计数、不导出未知值的诊断，另查作业通知差额；两项均通过后才考虑[四阶段计时](#ex030-p1-contract)。

[主窗入口](../../../tools/ex030_provider/read_main.py)由唯一桌面操作者 Pi `01a27529-a53d-7550-b927-50eb45d9d819`（`cyxbmw/gpt-6.2-sol/high`）执行，无外部输入、截图或强行激活。证据根 `.local-analysis/acceptance-wave/ex030-orca/pve/read/`，每槽 `route.json`、`qt.jsonl`、两路原始输出对应 `build/pve30/<同名槽>/trace/`。用 [review_read.py](../../../tools/ex030_provider/review_read.py) 只读复核拒绝记录；[test_read.py](../../../tools/ex030_provider/test_read.py) 仅离线。`cleanup.json` 记录四槽已退出且逐文件与保留构建相同的冗余运行时副本，净减 693,331,452 字节，无新增归档。剩余现场见[探索 EX-030](../../exploration-backlog.md#ex-030)。

<a id="ex030-read-cache"></a>

### 主窗系统标题栏兼容与完整树校准

**第七批通过 P0-B 主窗只读校准，最终核验 402.674 ms。** 不是 P1 四阶段、P2 或 H2。操作者 Pi `01a27543-13a6-754f-b963-a67c0f316088`（`cyxbmw/gpt-6.2-sol/high`），各构建先独立新槽跑无窗口握手，再用不同新槽各一次读窗。原始证据仍按[前两批](#ex030-read-route)双目录布局；`build3.log` 至 `build7.log`、`hello3.log` 至 `hello7.log` 和各槽 `route.json`、同名构建目录的 `trace/` 对应。只读入口按清单独占消费，无截图、输入、恢复或重发。

- **作业差额。** 旧顺序为绑定作业 → 准备夹具 → 关联完成端口。夹具的 `baseline.qualify()` 会运行两次 diff、一次 ls-files 和三次 rev-parse。独立无窗口复核：准备前后作业累计进程从 1 到 7，活动均为 1。[入口](../../../tools/ex030_provider/read_main.py)改为绑定后、任何准备前关联，准备后排空，另核目标、独立读取器和读窗 CLI 也有创建记录。未扣除这 6 项或放宽数量检查，旧批不追认。
- **第三批，仅诊断**（`4693831`，`read-profile`，`ex030-dc30573ada124ea4aadc8cbe3a2842d8`）。缺失 30019：50037×1、50010×1、50011×1、50000×3，均未声明 Value、RangeValue、Text。只回报类型、计数和模式，不返回树；与独立 108 节点对照，符合系统标题栏、菜单栏、菜单项和三个按钮。30 对作业事件与内核一致。
- **第四批，保留上游渲染**（`1b7a032`，`read-chrome`，`ex030-f8b32ea7b9574aab8bc61543db0b7d88`）。[缓存检查](../../../tools/ex030_provider/ReadCache.cs)保留未知为 null，只在已知窗口下按标题栏路径、角色、AutomationId 及无取值模式、值、原生句柄或类名放行。编辑器、应用同名按钮和类型错误仍拒绝。提供方首次返回整树；[离线复核](../../../tools/ex030_provider/review_read.py)的 `review_frames` 经原审计器核 108 节点、文本、矩形、属性、动作及焦点，30 对进程完整。首次守卫起，发至提供方 201.202 ms、收到原帧 842.339 ms、CLI 首字节 847.731 ms、汇合 920.685 ms。超时未取后守卫；进程退出均为 0，但服务诊断 317 字节未匹配唯一新建声明，未留正文、不可推断原因。两项均拒绝。
- **第五批，限定中文夹具**（`7365cb0`，`read-projection`，`0.1.0+07f1a8e977e3`，清单 `27d6815e331c36ab6a7be3426a9da00687dbe50b1806f47b96d373944444b752`）。[只读构建](../../../tools/ex030_provider/read_build.py)将逐节点 PowerShell 渲染换为[缓存投影](../../../tools/ex030_provider/ReadProjection.cs)，保留原读窗路由、窗口身份、现场全新缓存、快照封装与权限。启动时仅渲染一个合成内存节点。只接受已校准的 22 对中文角色，敏感节点整树拒绝，不作通用 Orca 渲染器。拒绝的诊断输出只记行长、来源类别、事件名及摘要。[离线回归](../../../tools/ex030_provider/test_read.py)在 7 份历史样本上合成标题栏缺标志，567 节点两种渲染的整树 JSON 解码后相同；历史样本缺少的标志并非真实观测。
  现场 `ex030-361e7adc15924899908ca5e94217bb23`：108 节点、30 对进程均核对一致。提供方耗时从 641.137 降至 215.172 ms，CLI 首字节 420.658 ms，两路汇合 496.140 ms，最终核验 511.781 ms，仍超时。服务诊断 207 字节新建声明后另有未识别的 110 字节，仍拒绝。第四批虽同为 317 字节，不能推定正文一致。
- **第六批，独立编译缓存**（`baa9458`，`read-compile`，`ex030-d222471cd8d54e688d418f50e69249ad`）。仅 CLI 两次启动使用新建 `cache/cli-compile`；能力查询后核摘要并锁定，退出复核。不继承 NODE 选项，不传至服务和提供方。只预构造空 CacheRequest，仍在请求内新建真实缓存。首次守卫至读窗 RPC 131.834 ms、提供方 135.357～328.367 ms、CLI 首字节 333.429 ms、汇合 397.879 ms、最终核验 410.534 ms。108 节点及 30 对进程完整，但日志拒绝，不能追认通过。
- **诊断根因。** 第五、六批额外行去掉时间前缀后 SHA-256 均为 `30b0e3ec2261757b96803b9f4eb5c03c0c52f0ed3fe46450caa3cdb2f2b01fcb`；第六批标签 `telemetry-cohort`。由[上游分类器](https://github.com/stablyai/orca/blob/d02f63665294434d86853308bdff93e484b43ca2/src/main/telemetry/cohort-classifier.ts)复算 `[telemetry-cohort] classifier returned undefined { reason: 'store not initialized' }` 加 LF 恰为 85 字节且同摘要。专用入口创建了 Store 但未像[桌面入口](https://github.com/stablyai/orca/blob/d02f63665294434d86853308bdff93e484b43ca2/src/main/core-desktop/desktop-core-composition.ts)那样初始化仓库计数分类器。第七批仅在 RPC 启动前传入新槽 Store，不启动桌面版服务，不屏蔽诊断，不放宽唯一声明检查。

- **第七批，独立初始化通过。** `build/pve30/read-store/`，`0.1.0+9034fdf189a6`，清单 `99482acbb6dbfe0147db4d264d32a539b90d0851c88441ba21c0603b99a27157`；主窗槽 `ex030-3a3a9e0eefea4d148c6065012fbf244b`。首次守卫前开始，独立读取器等待完成 111.985 ms，RPC 收到 119.754 ms，桥向提供方发送 123.697 ms、收到原帧 318.535 ms，CLI 首字节 324.165 ms，两路读完并等待进程 388.918 ms，全部语义及最后守卫完成 **402.674 ms**。108 节点一致；唯一 207 字节新建声明，全部 30 对子进程事件与累计计数相符，目标、两路读取、提供方、侧车和服务均退出 0，余量 0。不是四阶段连续成绩，不外推稳定性。

只读复核：`python -B tools/ex030_provider/review_read.py --frames ex030-3a3a9e0eefea4d148c6065012fbf244b`。十槽退出后核对保留构建的文件集合、长度与 SHA-256，移除同内容的 `orcad/` 和 `runtimes/` 副本；`cleanup-cache.json` 记录删除及净减 1,733,332,468 字节，新增归档 0。原始输出和失败材料保留。后续[四阶段计时](#ex030-p1-contract)须新槽、槽外核准、同一候选、完整双路时钟及退出记录；不能使用本槽旧回执或再次执行已消费的主窗命令。见[探索 EX-030](../../exploration-backlog.md#ex-030)。

<a id="ex030-p1-contract"></a>

### P1 计时约定：离线回放不代表端到端通过

**早期资格版接入检查（新构建见[主窗只读校准](#ex030-read-route)）。** 普通权限默认预检退出 0 仅表示上述 301 份资格制品与清单相符，另核过 `batch.exe`、`cache-read.exe`、207 字节 `A.PCB`、`audit_p1.py` 和 `capture.py` 的固定摘要及源码权限反例。不签发实机许可。`EX030_PROBE_ONLY` 在 RPC 入口拒绝读窗，PowerShell 也仅允许握手；直接移除该标记又会失去已验的侧车收尾握手。下一槽须在不覆盖资格制品的情况下接入只读模式的同等退出检查，核实 `desktop-control` 和实际目标。按 `validate_policy`，除系统 PowerShell 外，CLI、运行时映像及脚本须同属新槽；不能沿用槽外 `dist/runtimes` 的 Node 路径。旧提供方的 `Assert-CalibrationProcess` 要求脚本旁的 `target/batch.exe`，不能直接用于原路径校准。不能从旧资格查询倒算计时点。

本机 `.local-analysis/acceptance-wave/ex030-orca/timing/`，Pi `01a27126-dbea-76d4-9f82-183c95c55972`。`capture.py` 只有只读端口约定与计时核心，没有运行时启动器。它与 `audit_p1.py`、`replay.py`、`contract.md` 四份交付的摘要与 `verification.log` 相符。9 组回放通过，42 个同槽反例均拒绝；历史回放和缺槽外核准的入口各退出 2，符合预期。未产生新窗口时延，不能将[历史单路耗时](#ex030-latency)与[批量助手耗时](#ex030-cache)相减或拼成新样本。

- 先在独立环境证明指定 CLI、实际运行时与 Windows 提供方、原始请求和回执的关联，保留三个运行时计时点、进程身份和退出见证。直接向 `-Serve` 请求只测提供方，不能用于 P1；不能让隔离 CLI 回落到现用 Orca。
- 依次核主窗选中 FT、主窗展开 M、移动框 X 初值 0/0、Y 焦点 20/15。每阶段从首次守卫前开始，同一单调时钟核双路完整返回、身份、焦点、业务字段与最后守卫，到模拟调用边界必须 **小于 500 ms**。恰好 500 ms 也拒绝；主窗首字节已过期即停，不能重置。同一槽拒绝后不可重启，模拟边界无投递能力。四阶段均通过也只代表该批只读校准，另须满足 [P2 条件](#ex030-p2-readiness)。

<a id="ex030-p1-live"></a>

### P1 实机四阶段只读校准

**见证版新批通过 P1，仅限本次四阶段只读校准。** 用户重新确认空闲后，父级核实会话 2 活动、输入桌面 Default，签发独立计划。基线 `98fce91`，唯一操作者 Pi `01a27587-ddf8-772a-95f4-7224554c3316`（`cyxbmw/gpt-6.2-sol/high`）。槽 `ex030-536700d3e1a744b984a8c98d9686adfa`，构建见下文 `read-p1-witness`。父级独立复核了 25 份 Python 源码、计划所列四个制品、时钟、原始路由及侧车帧、逐阶段守卫、原句柄等待和冻结审计。表中为各阶段首次守卫前至相应位置的累计毫秒，不扣启动或核验时间。

| 阶段 | 节点 | CLI 首字节 | CLI 完成 | 独立读取完成 | 模拟调用前 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 主窗已选 FT | 108 | 324.4954 | 389.0961 | 126.5849 | 415.5299 |
| 主窗展开 M | 113 | 160.4679 | 231.3810 | 121.7107 | 256.6198 |
| 移动框 X，0/0 | 13 | 163.9689 | 226.7106 | 111.2591 | 248.5244 |
| 移动框 Y，20/15 | 13 | 143.6733 | 207.2723 | 107.6027 | 238.9177 |

- **结算。** 247 个节点一致，最少余量 84.4701 ms。握手加四次读窗共 5 帧，阶段错误流为空，输入标记始终为 290284953。末行自然取消，修订 2、保持选中、未脏、无撤销及在途。13 个角色身份核对通过，原等待均为 0，提供方退出先于流关闭，作业 45 对通知、无强退、无残留。本次有 45 个不同子 PID，未再次遇到编号复用；复用分支证据为历史拒绝样本与合成测试，不能把本次成功外推为稳定时限。
- **复核入口。** 下列命令退出 0，结果与原 `audit.json` 一致；`exit.json` SHA-256 `30286c7360a8e9131d81f1b20d5eb9a0445c1d6915cbdcb504708ed15cab487d`。保留证据及原帧，`cleanup-witness-live.json` 记录退出后按文件集合、长度与 SHA-256 核对删除 302 个重复制品，净减 173,334,653 字节，归档新增 0。构建已消费，禁止重发。没有外部输入、截图、恢复旧索引或动作授权；[P2 首次选线](#ex030-p2-readiness)须另槽，H2 未启动。剩余见[探索 EX-030](../../exploration-backlog.md#ex-030)。

~~~powershell
python -B tools/ex030_provider/review_p1.py --run ex030-536700d3e1a744b984a8c98d9686adfa --plan-hash 8b8dd000adfd082d82be79d9cb302e4e960dd741c4901e0f01126f964e18dc54
~~~

#### 校准约束与历史批次

- **任务边界。** 仅 `batch.exe --observe-only`、207 字节合成板副本和 `cache-read.exe`。窗口由校准器自身依次展示；不投递输入、不截图、不置前、不从旧树取索引。M 展开仍读主窗，移动框才读弹窗；只在主窗、M、X 初值、Y 焦点四个状态各允许一次双读。校准器自行取消，不证明外部动作可达。
- **来源。** [构建器](../../../tools/ex030_provider/read_build.py)的 `--p1` 使用第七版脚本和时钟，301 项中仅 `.version` 和 `computer-sidecar.js` 改变。侧车保留原 ChildProcess 创建及 close 的 PID、QPC、退出码、信号、帧计数和实际 stderr；Windows 作业同时从握手起持有同一见证句柄至退出，不事后按 PID 重开。独立无窗握手 `ex030-8cad31ac02314b3a80b26bb47748841c` 一帧，17 对进程、零残留。运行时只在启动时接受原新建声明，保留原字节；各阶段读错误管道和提供方原 stderr，尾流另核。
- **约束。** [父级计划](../../../tools/ex030_provider/p1_plan.py)先锁新槽、构建、工具源码、四个制品、模式、会话及 300 秒准备期。不同 Pi 操作者核摘要，一次消费；[原创建者](../../../tools/ex030_provider/p1_live.py)在握手及身份验证后、取样前才将动态端点、代次和证据摘要按计划绑定到槽外 JSON。[端口](../../../tools/ex030_provider/p1_port.py)接入未改动的 `capture.sample` 和 `audit_p1.Run`；时限覆盖首次守卫、双路启动与原等待、树和业务核验、最后守卫及模拟边界。只允许预热无查询助手，失败保全不续行。
- **原始现场与版本。** Pi `01a27543-13a6-754f-b963-a67c0f316088`（`cyxbmw/gpt-6.2-sol/high`）独占桌面，证据在 `.local-analysis/acceptance-wave/ex030-orca/pve/p1/`；运行时原帧在 `build/pve30/<槽号>/trace/`。会话 2 先为断开，恢复活动并确认 Default 后才开始。首版 `d313966`、`read-p1`（`0.1.0+5d0439984348`）槽 `ex030-db2c6ffdaf3248feb726048d968b4d17` 在主窗 ready 前拒绝。只有握手一帧，`main.json` 的计时和等待集为空，冻结审计缺 `main.cli.raw` 退出 2。运行时在目标创建后约 5.47 秒已退出，早于主窗阶段 16.312 秒和 21 秒上限；目标约 42.65 秒正常结束，观察器正常，25 对作业事件、余量 0。按合并条件排除超时、早退和观察器失败后指向输入标记变化，未记录当时新标记，不能归因于具体用户或输入设备。没有成绩，不复用槽或批准。
- **阶段绑定版。** `read-p1-guard`（`0.1.0+7be2d2d380f1`，清单 `275ad0ef85a62ca7e516623e8c208da4d2b02507c25390732cc28de73b61dd86`）无窗握手 `ex030-8b6f25f369da484f93fbafad6f9321d4`。消费前要求同一桌面空闲至少 15 秒，开窗前复查；准备中分开记录超时、退出、观察器、输入变化。每次只读在第一守卫后发布阶段记录，侧车写入前核对本次进程、窗口、阶段及唯一帧次，独占留证。拒绝不得重发。
  计划 `ex030-df7209e21ec54fbbbf76f786fc8e0a9e` 在 `idle_stamp` 拒绝（空闲不足 15 秒或时间无效）。之前协调侧的空闲读数不能代替消费时的检查。父级核实无占用文件、无运行槽、无采样槽、无动态批准，按实际退出 1 另存 `.refused.json` 并作废计划。后续同类拒绝由入口自动留证。该计划没有进行四阶段读窗，禁止据此启动 P2 或 H2。
- **旧阶段绑定版现场（拒绝，未追认）。** `dce7f4b` 的阶段绑定版；沿用上述唯一 Pi 操作者，不沿用旧计划。槽 `ex030-fa4a01cd5d9d403ea28e636c2bed313a`，父级计划 SHA-256 `9c927abd52f2c619ba9f391582ba263c70572b39fdb64f303311f205932a335d`。核过会话 2 活动及 Default 输入桌面。**四阶段时限和双路语义均通过；作业见证拒绝，P1 整槽未通过。** 原侧车报告 5 帧（握手 + 4 次双读中的 Orca 路），实际错误流为空。校准器自行取消，末行修订 2、选中、未脏、无撤销、无在途。下表均为从各阶段首次守卫前起算的毫秒数。

| 阶段 | 节点 | CLI 首字节 | CLI 完成 | 独立读取完成 | 模拟调用前 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 主窗已选 FT | 108 | 403.3276 | 468.5610 | 163.0410 | 496.6861 |
| 主窗展开 M | 113 | 152.3702 | 224.2233 | 114.1055 | 248.4680 |
| 移动框 X，0/0 | 13 | 160.2179 | 236.1487 | 104.3063 | 256.2122 |
| 移动框 Y，20/15 | 13 | 141.1674 | 213.3403 | 110.4625 | 240.2671 |

主窗仅余 3.3139 ms，不代表稳定达标。`route.json` 中内核累计 45 个子进程，按通知接收顺序有 45 对创建和退出，但只有 43 个不同子 PID。9084 和 10404 都是先收到退出才再次收到创建；9084 第二段对应主窗 CLI。通知不含出生时间，不能仅按 PID 认定身份。目标、运行时、提供方和侧车等待均为 0、作业余量 0；[原检查器](../../../tools/ex030_provider/pve_witness.py)在第二次创建 9084 处拒绝。因而没走到结束输入标记与 `exit.json` 写入，不补签、不重发，不启动 P2/H2。

[只读诊断](../../../tools/ex030_provider/review_p1.py)核原摘要、路由、原帧、阶段授权、通知顺序，并用冻结校验器的 `check/finish` 复核四阶段（共 247 个节点）。不调用 `close`、不生成退出记录，固定返回失败（退出 2）；默认完整复核仍拒绝。本批已消费；下述见证修正不追认原批。`cleanup-accept.json`：退出后核对文件集合、长度与 SHA-256，删除重复制品并净减 173,334,548 字节，归档新增 0；保留原始失败证据。

~~~powershell
python -B tools/ex030_provider/review_p1.py --run ex030-fa4a01cd5d9d403ea28e636c2bed313a --plan-hash 9c927abd52f2c619ba9f391582ba263c70572b39fdb64f303311f205932a335d --diagnose
~~~


- **退出见证修正版的无窗预检。** `read-p1-witness`（`0.1.0+ee31f0fd4513`，清单 `a469c13f5307419810830c3fabff54c5520382a16ae0ca2bcd26b332fbeb5824`）相对阶段绑定版仍仅改 301 项中的版本和侧车。无窗握手 `ex030-f713adc86b9f40ee9e7b7d3a54ba496d` 实录 1 帧，17 对作业通知、无强退、余量 0。原创建者另存 `provider-terminated.json`（进程退出），与 `provider-exit.json`（流关闭）核同一创建记录、退出码 0、无信号、退出不晚于关闭。`cleanup-witness.json` 核过退出、路径、文件集合、长度与 SHA-256，删除握手槽 302 个重复制品，净减 173,334,653 字节，归档新增 0。
- **两项独立检查。** [作业通知](../../../tools/ex030_provider/pve_witness.py)按接收顺序逐 PID 配对，前段退出后才能再创建。重叠、倒序、缺失、异常退出、内核累计数差异、强退及残留均拒绝。单阶段与无窗资格仍拒绝复用。仅 P1 另以原句柄核目标和八个采集进程属于本作业，按角色记录 PID、出生时间和句柄。与已核的启动器、运行时、侧车及提供方合计 13 个不同进程身份；每个编号的完整生命周期数须覆盖其所有角色。通知不证明出生时间，不能替代独立的原等待或将某一通知指定为某个进程。
- **先留证、后判定。** [收尾](../../../tools/ex030_provider/read_main.py)在四阶段齐备后先记结束输入，有原等待才独占写 `exit.json`，随后核观察器与作业；[现场与父级](../../../tools/ex030_provider/p1_live.py)均对照路由、原等待、阶段记录、提供方退出与关闭 QPC，再核冻结审计。只有退出文件不算通过。离线覆盖同号分段、真句柄作业归属、身份或等待错配、观察器与累计数拒绝后仍保留退出，不能外推本批四阶段时限。旧批限 `--diagnose`，不沿用其现场批准。
- **复用与验证。** `python -B tools/ex030_provider/p1_plan.py --project-pve` 仅核制品与无窗口握手。[端口回归](../../../tools/ex030_provider/test_p1.py) 12 项及冻结计时核心 9 组回放（42 个反例）通过，不代表现场通过。旧槽与计划均不得重试。现场须确认用户留出空闲时间、会话 2 活动且 Default 可核，再由父级另行 `--reserve`，交唯一操作者按新编号和摘要单次执行。若四阶段完整，父级以[独立复核](../../../tools/ex030_provider/review_p1.py) `--run <新槽> --plan-hash <父级原摘要>` 核原始来源和冻结审计；校准成功也不授权投递。`cleanup.json`、`cleanup-guard.json` 记录三处退出后与独立构建逐文件集合、长度和 SHA-256 匹配的重复制品，删除及净减 520,002,256 字节，新增归档 0；原证据保留。剩余见[探索 EX-030](../../exploration-backlog.md#ex-030)。

<a id="ex030-p2-selection"></a>

### P2 首次选线：早期独立构建与无窗握手

**适用范围。** [P1](#ex030-p1-live) 已完成，不能直接复用其动作入口。原 `cache-read.exe` 校验同目录 `batch.exe` 及其摘要，冻结校验器的 `main` 要求自由走线已经选中；[首选探针](#ex030-pipe-selection)则必须从未选中状态开始。新批没有沿用旧槽、换名伪装、修改 P1 的固定映像或开始 H2。

- **构建。** [独立构建器](../../../tools/ex030_provider/read_build.py) 的 `--p2` 使用相同 Node、时钟、投影和退出见证，单独生成 `build/pve30/select-p2/`（`0.1.0+fce0ef5a6b52`，清单 SHA-256 `ed555288ff54efa296efcf4d2f65c4183ce24e5d30ca4a8815310185c2653df7`）。比对 P1 的 301 个运行时文件，仅版本、`orcad.js`、服务和侧车有差异。槽外[专用读取器](../../../tools/ex030_provider/p2_reader.py)从固定摘要的 `Reader.cs` 派生，仅接受 `initial batch`，读取器和[提供方](../../../tools/ex030_provider/selection.py)都绑定原 `probe.exe` 路径和摘要。预热传入 EOF，实录无查询退出 24，旧阶段或逐项参数退出 2。
- **同通道边界。** 本机所有者的电脑请求限定为 `computer.capabilities → computer.getAppState → computer.click`，各一次。[侧车](../../../tools/ex030_provider/selection-frame.ts)对照初始和选线守卫，拒绝错框、旧代次、额外字段、索引、修饰、强激活、截图、非单次左击及点位变化。第三帧仍须通过原提供方的进程、焦点、命中点、截止和独立单次许可检查。无窗资格模式只有握手，不能用作读窗或点击模式。
- **实测与合成分列。** 独立 CLI 无窗槽 `ex030-044c9879a0064cdd892c2960b739fa4f`，握手 1 帧，所有动作能力关闭，17 对作业事件、原等待 0、余量 0。另起无目标 PowerShell 仅核选线握手，原生动作仅 `click` 为真；CLI 侧车的 `treeDiff` 能力按源码合成对照，尚非本模式实际 CLI 回执。普通只读启动器仍拒绝该能力。[7 组测试](../../../tools/ex030_provider/test_p2.py)覆盖 49 种离屏尺寸、16 类提供方拒绝、帧形状、握手、读取器、合成前后验和回执错误。早期实测已选树被拒，108 节点正例只在内存派生；[后续首选实测](#ex030-p2-live)已修正初始节点数并核实面板及修订。CLI 标注 `unverified/synthetic_input` 不能代替独立 Qt 恰好一次按下、释放和选中目标的证明。
- **证据。** 本机 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/`：`build.log`、`hello.log`、`cleanup-hello.json`；握手原帧在 `build/pve30/<无窗槽>/trace/`。退出后按路径、集合、长度和摘要核对，删除握手重复制品 302 个，净减 173,335,611 字节，归档新增 0。可用 `python -B tools/ex030_provider/p2_check.py` 重核，不重建、不发布许可。

<a id="ex030-p2-live"></a>

### P2 实测：首次选线与 M → T → Tab 分槽通过

**结论只覆盖两个独立 Windows 校准场景。** 首次选线从未选中主窗开始；另一个键盘槽用公开接口预选相同 FT，只用外部按键展开菜单、打开移动框、改变焦点。不是选线后接键盘的同槽串联，也没有设置数值、提交移动、保存或运行 H2。四次动作均经本批独立 Orca CLI、命名管道、实际运行时、侧车与 Windows PowerShell 常驻提供方，不是对现有安装的直接测试。唯一现场 Pi `01a275a2-a628-772a-95f4-722984e372ac`（`cyxbmw/gpt-6.2-sol/high`）；会话 2 活动、Default，外部输入只给隔离探针，不激活、不借旧索引、不截屏。

| 动作 | 前置节点 | 空参预热 | 双读核验 | 提供方发出前 | 回执与独立后验 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 首次选中自由走线 | 106 | 289.5314 | 301.2043 | 462.3472 | 848.6185 |
| M，主窗 → 移动菜单 | 108 | 828.7980 | 287.8869 | 377.1872 | 517.3093 |
| T，主窗菜单 → 移动框 X | 113 | 296.0370 | 135.2038 | 172.8211 | 313.9496 |
| Tab，移动框 X → Y | 13 | 302.4328 | 133.6209 | 158.1768 | 272.1427 |

单位毫秒。空参预热为另列的进程准备时间，不属于窗口样本；后三列从每步**首次守卫前**的同一 QPC 起点累计。严格 `<500 ms` 约束的是发出前的样本新鲜度，含两路原流、原等待、核验、最后守卫、动作 CLI 处理和提供方检查；并非进程冷启动至动作完成的总时限。选线及 M 完成后验均超过 500 ms，不再用此读数授权下一步。单轮通过不保证长期稳定。

- **操作约束。** [独立构建](../../../tools/ex030_provider/p2_build.py)在校准版[原 CLI 入口](../../../tools/ex030_provider/p2-cli.ts)增加等参模式。两个 CLI 分别预加载代码但没有读窗或动作参数；独立读数助手只预热，不取样。首次守卫后才向读取 CLI 和助手发布请求，走原参数解析与传输；[持有者](../../../tools/ex030_provider/p2_live.py)按[父级计划](../../../tools/ex030_provider/p2_plan.py)核双路整树、原句柄、活动焦点及 Qt 原记录后，由[逐项执行器](../../../tools/ex030_provider/p2_port.py)独占写入快照、PID、出生时间、HWND、线程、起始 QPC、输入标记和对应点位或键的单次许可，再给动作 CLI 参数。提供方原子消费，发出前再核时钟与焦点。CLI 报 `unverified/synthetic_input` 不代表业务成功，另需同目标新树与 Qt 后验。请求未知、拒绝或超时不重发。
- **首次选线通过。** `6403d2a`，`live-select-initial`，清单 `5988b6d1484c9ae1ff8c562237e903cfb80ae7a9cbb5eb444f62c576748ef674`。主窗 HWND 1966934，96 DPI，画布 742×796；窗口内 (1010,579) 对应板点 (750,100)。633 条 Qt 记录，画布按下、释放、选择变化各一次，主窗原位从 106 到 108 节点，完整面板为源行 4、底层 6、12 mil、附加 42、(600,100)→(900,100) 的第二条自由 FT。提供方 3 帧，33 对作业事件，原等待全 0、无残留。
- **键盘通过。** `ff869af`，`live-keys-modal`，清单 `cadbb624de334d80e6200dbf1d0bafdcfeb1d224f02ec1a15ab3c816c7635324`。[独立探针](../../../tools/ex030_provider/KeyboardProbe.cpp)的 Windows 分支不调用 QTest；[按键提供方](../../../tools/ex030_provider/keys.ps1)只允许本新槽 m、t、tab 三次。M 后菜单 HWND 4850364 无 owner，仍由主窗 591442 持有前景与线程焦点；T 前核菜单栏归属、唯一启用的移动项与边界。T 后针对原主窗的 121 节点回执包含独立移动框 4915900 及其标题栏。移动框前景、主窗禁用，X 初始 0/0；重新双读 13 节点后 Tab 在同框转到 Y，仍 0/0。269 条 Qt 记录，六个原生按下/抬起事件顺序正确，唯一命令 `move.track`。探针自动拒绝，修订 2、选择不变、无脏标记、撤销或重做。提供方 7 帧，49 对作业事件，原等待全 0、无残留。
- **原失败保留。** `bf9fe80` 槽 `ex030-aa41a9364e8646ee8d6dced66e74700b`，双读汇合 285.1921 ms 后缺目标摘要，630 条 Qt 记录均零点击、探针退出 12。离线核原帧才确定未选中面板没有竖滚动容器与滚动条，不能预设为 108；新批同时绑定映像摘要和 106 节点结构。另 `9a1a844` 槽 `ex030-30306f05f50047a79449cb17db5a3261` 实收 M/T 各一对，T 后 UIA 原主窗树按单标题栏规则拒绝；CLI 退出非零，未发 Tab，44 秒看门狗取消并退出 10。新构建仅在 T 后由[原生归属核验](../../../tools/ex030_provider/KeyGuard.cs)确认同进程线程的前景有主框，允许唯一直接子 `QDialog` 独立校验系统标题栏；未放宽密码、取值或同窗要求。两个失败槽均无残留、未补签。
- **复核入口。** 下列[只读复核](../../../tools/ex030_provider/review_p2.py)与现场 `audit.json` 一致；父级另对照各自 Git 及计划中的 34/36 份 Python 源码。原证据见本机 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/<槽>/` 与 `build/pve30/<槽>/trace/`。离屏键盘探针作者 Pi `01a27598-e109-772a-95f4-72265a6aeed2`（同模型、high），[构建脚本](../../../tools/ex030_provider/build-keys.ps1)、`keys-probe/verification.json` 及早期失败独立留存。四次构建均先在新槽仅握手。退出后核归属、路径、文件集合、长度和 SHA-256；`cleanup-live.json` 删除八槽 2,416 个重复文件 1,386,696,364 字节，`cleanup-builds.json` 删除两份失败构建中与保留版相同的 595 个文件 302,855,354 字节。归档新增 0，净减 1,689,551,718 字节。原帧、差异制品及清单保留。

~~~powershell
python -B tools/ex030_provider/review_p2.py --mode select --run ex030-cdb4a125fc2048fabb6b97d1960f095b --plan-hash b40d47adc3069bdf7f81cef8fa9a12bcb1ba27d4bc0bc9f99b2f44349721c15e
python -B tools/ex030_provider/review_p2.py --mode keys --run ex030-ed945e7f5c3c4a5ea3c7d5221cbfbf96 --plan-hash 3774473de048ae1821351f3fdf38b59d2ef0097398fe55ed7dd8c1af39abb4db
~~~

[选线](../../../tools/ex030_provider/test_p2.py)、[现场约束](../../../tools/ex030_provider/test_p2_live.py)与[键盘](../../../tools/ex030_provider/test_p2_keys.py)共 18 组回归通过，含旧回执拒绝、分窗标题栏、500 ms 边界和未知不重发。Node 24 离线测试会报告擦除 TypeScript 类型的实验性警告，不是现场 CLI 错误流。后续[字段写入及带值 Tab](#ex030-p2-values)已另批通过，提交后的[同窗回执与退场](#ex030-p2-readiness)仍待验证。旧槽和构建均已消费，P2 这些结果不发布动作许可，剩余见[探索 EX-030](../../exploration-backlog.md#ex-030)。

<a id="ex030-p2-values"></a>

### P2 数值输入：Windows 五步实测通过，自动取消

**范围。** [字段探针](../../../tools/ex030_provider/KeyboardProbe.cpp)由[构建脚本](../../../tools/ex030_provider/build-keys.ps1)加 `-Values` 单独生成 `build/ex030-p2-values/keys.exe`，摘要 `57169729f5115a03973d111621584e0c569d3fb91fd3103d11dae933f2bbf8c1`。仍用隔离的 207 字节 A 副本及公开预选起点，不拼接首选证据。计划仅为 M → T → X 写 20 → Tab → Y 写 15，最后由探针取消。**不含点击移动、关窗回执、B 或正式 H2。**

- **窗口与投递。** [字段约束](../../../tools/ex030_provider/p2_values.py)分别核 X 初值 0/0、X 已填 20/0、Y 焦点 20/0 和 Y 已填 20/15。每次动作前重新双读，逐次核真实阶段、同窗前景及线程、完整树和焦点。字段阶段仅复用原 13 节点移动框的布局校验；不改原帧，不复用上次索引。每步首次守卫到调用前须小于 500 ms。仅本批独立 CLI 的 `press-key` 和 `set-value`；[侧车](../../../tools/ex030_provider/values-frame.ts)按帧绑定请求及完整元素，[提供方](../../../tools/ex030_provider/values.ps1)核原快照、一次许可、焦点运行标识、可写性、初值和调用前时钟，仅对焦点字段调用一次 UIA ValuePattern。禁止输入法、剪贴板、模拟数字或失败补发。写后同时要求 CLI 值验证、原框新树双字段、Qt 的一次 textChanged 与不变输入标记；Tab 不得改值。发出前和后验时间分别记账。
- **证据边界。** 本机 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/values-probe/`。离屏 `normal` 用 QTest 和进程内 setText 检验探针，25 条 Qt 记录，两次字段变化、六个键事件，自动取消退出 0。错值、错字段、提前 Tab、重复键及额外确认均退出 10。不是外部动作。以[旧键盘原树](#ex030-p2-live)在内存构造[七组字段测试](../../../tools/ex030_provider/test_p2_values.py)，含错代次、回落主窗、字段替换、错值、信号缺失和错误流约束。P2 共 25 组通过；旧两批只读复核仍与原结算一致。
- **独立运行时。** `build/pve30/live-values` 版本 `0.1.0+33666c75d37d`，清单 `e80fb763b7a09a90901b3e5a424af68516e278d92d815cb749660f5fa5c50306`。无窗握手 `ex030-b350dbab55164289bcdd3393952bc771`，动作能力全关，17 对作业事件、原等待均 0、无残留。退出后按文件集合、长度、摘要核对，`cleanup-hello.json` 记录删除 302 个重复制品，归档新增 0，净减 173,337,570 字节。保留原握手、日志和完整构建。
- **现场及独立复核。** 用户确认空闲后在会话 2、Default 执行。基线 `3207663`，父级 Pi `01a275b6-e39d-727d-944a-2df63b9154eb`，唯一操作者 Pi `01a275c3-6cb3-727d-944a-2df9fbea72b6`（`cyxbmw/gpt-6.2-sol/high`）。从预选开始，非首选串联。下表是每步首次守卫前起算的累计毫秒；严格小于 500 ms 只约束发出前，不以回执授权下一步。

| 动作 | 前置节点 | 双读核验 | 发出前 | 完整后验 | 同次 Qt 后验 |
| --- | ---: | ---: | ---: | ---: | --- |
| M | 108 | 329.9823 | 422.9048 | 558.6124 | 移动菜单展开 |
| T | 113 | 126.8351 | 157.8752 | 294.5307 | X 焦点 0/0 |
| X 写 20 | 13 | 126.9799 | 202.0163 | 302.1131 | X 焦点 20/0 |
| Tab | 13 | 109.3187 | 134.1819 | 250.0181 | Y 焦点 20/0 |
| Y 写 15 | 13 | 114.8569 | 147.2640 | 235.9536 | Y 焦点 20/15 |

- **原始证据。** 本机 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/<槽>/` 与 `build/pve30/<槽>/trace/`。主窗 2426330，移动框 2426464。11 帧、260 个前置节点，311 条 Qt 记录。X、Y 两次 `setValue` 均返回 `verified/value`，Qt 分别在 7918、9037 ms 记录一次字段变化；Tab 只切换焦点。六个按键事件、一次 `move.track`。探针自动取消，修订 2、保持选择、无修改及撤销重做。65 对作业通知，全部原等待 0、无强退或残留。父级核过 38 份 Python 源码与基线的 Windows 换行摘要，以下只读复核与原结算一致。构建已消费，禁止再次签发。退出后按文件集合、大小和 SHA-256 核对，`values-probe/cleanup-live.json` 记录删除 302 个重复制品，归档新增 0，净减 173,337,570 字节，保留原帧及完整构建。

~~~powershell
python -B tools/ex030_provider/review_p2.py --mode values --run ex030-35dc3e5b329241278c4cbc2424ac341b --plan-hash 50b908c23d2af340dab1a10935d1b3f5d1fef74d7d44817a8f0a237bb8936fb2
~~~

<a id="ex030-p2-transition"></a>

### P2 业务放弃后转场：后台窗未转焦，延后首次显示通过

**问题。** [单独收尾](#ex030-p2-finish)只能证明新显示的控制窗能触发关闭。此处改为合成 A 同步重读：先显示控制窗，再显示主窗，不隐藏、重显或强激活。要求两窗独立且各显示一次，主窗自然在前、画布聚焦，才允许进入业务框。用此顺序建立“业务前控制窗已在后台”的起点，不声称复现正式宿主的初始显示次序或选线操作；不运行 B/C、control、H1 或 H2。以下两种 EXE 不可互换。

**同批核验。** 基线 `3d2a4af`，协调 Pi `01a27654-035e-72e5-9f94-8e4b8ac7c033`。本节本机证据相对 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/`。子任务核实为 `cyxbmw/gpt-6.2-sol/high`。

- `candidate/REPORT.md`，Pi `01a27659-b53a-72e5-9f94-8e4ca6c4cfe5`。[复核工具](../../../tools/ex030_provider/h2_candidate.py)不导入老启动脚本。`a7a9d33` 的 [current](#ex030-current-host) 与当前主窗、重入测试已有实质差异；`8c7b0ce` 的 [target](#ex030-target-host) 在 src、tests 和根 CMake 范围内只差文档测试。两批各 69 项输入、分别 21/22 项脚本及清单、旧槽和原等待分开检查。未修改会拒绝当前检出的旧验证器。新工具固定构建前快照，后继提交还要求基线祖先关系、HEAD、索引、工作树与 155 项保护文件匹配，不能用反向暂存掩盖产品改动。
- **只核映像，不启动。** 复用同一份宿主源和 `build/ex030-target/` 下三份 Release 库，独立编译 `build/ex030-h2-transition/ex030-host.exe`，766464 字节，SHA-256 `91aedd874b3e9cc2e2f6e40f147f37d7ed69c01f07f3e2c15a2f79fa787efd09`。构建前后核对实际命令、621 项包含文件、编译器、SDK、Qt 和四个合成输入。保留 `host.obj` 供清单复算。两份离线入口分别绑定 `718e4cf2…`、`a7e723d5…` 及已消费槽；旧可见入口绑定 `251b0965…`。**尚无核准的新可见启动器与适配器**，旧批次的 H2 结果不属于此 EXE。[反例测试](../../../tools/ex030_provider/test_h2_candidate.py)涵盖换库、替换输出、错信任摘要等。只读复算（从仓库根执行）：

~~~powershell
python -X utf8 -I -S -B tools/ex030_provider/h2_candidate.py --verify bbb6004e91f05bf42db2212a13c06e12ed8b54c88cea9a048e7c79583b1c41e0
~~~

**独立转场探针。** `probe/summary.md`，Pi `01a27659-b572-72e5-9f94-8e5129c0834f`。[构建](../../../tools/ex030_provider/build-keys.ps1) `-Transition` 也只链接 target 三库，`build/ex030-p2-transition/discard.exe` SHA-256 `405f928c5c33be16c090a55c7197252d8d73b767d477218fd4e71b99677fbe37`。该历史批现场入口只准此探针 `--external-transition`，总硬上限 240 秒。新场景名 `p2-transition`，拒绝三图批的许可。

| 帧 | 预定工作 | 拒绝边界 |
| --- | --- | --- |
| 1 | 独立握手 | 资格槽不得截图、输入或启动探针 |
| 2→3→4 | 首框实读、重新双读发布一次续行、原框再实读 | 两次均须默认取消，同框嵌套重读 A 被拒；续行限首框出现后 120 秒内消费 |
| 5→6 | 业务放弃一次 | 释放前原框回执，销毁后同步外层返回 false，保留修订 3、原工作副本、几何及撤销状态 |
| 转场 | 从首框销毁起，严格小于 1500 ms 观察原控制窗自然前景 | Qt 与独立 Win32 线程焦点取样；只回主窗、空焦点或重建控制窗不能继续。观察不是点击许可 |
| 7→8→9 | 控制窗实读，另读整树再点击正常收尾 | 必须已聚焦正常收尾，禁用同步探测 B。仅用户收尾事件且排空后才进入关窗 |
| 10→11→12 | 新退场框实读，另读整树再放弃一次 | 主窗直接拥有、不同于首框；主窗先关，控制窗随后，至少观察 4100 ms，原等待 0/0 |

[连续校验](../../../tools/ex030_provider/p2_transition.py)要求四图分开实读，前两图同窗，其余各自不同；同一操作者、不同原请求、快照、路径及读取回执。取图不给动作索引，每步从首次守卫前起计，双读及发布／调用前均严格小于 500 ms。状态不清即停，原操作不补发。`business.json` 的 `transfer` 仅保存实际采到的 Win32 样本，失败的部分记录不能作为通过结算。

**离屏结果。** [探针](../../../tools/ex030_provider/DiscardProbe.cpp)的[离屏自测](../../../tools/ex030_provider/verify_transition.py) 9/9 符合各自预期：四个旧模式退出 0，三种入口误用退出 2，错误场景和自然转焦未达标均退出 10。`probe/offscreen/natural/qt.jsonl` 显示首框续行和放弃完成，主窗与控制窗未换代；销毁后 1–1481 ms 共 38 次采样均为 `front=local=focus=none`。1521 ms 的下一周期只记失败，未点收尾、未出现退场框。**这证明拒绝有效，不是 Windows 转场结果。** [时序反例与分帧内存回放](../../../tools/ex030_provider/test_transition.py)覆盖四图、三击及两类焦点证据；不同旧槽只验证各自字段，不能拼作实机成功。

**首批无窗资格。** Pi `01a27659-b554-72e5-9f94-8e4eed0e6731` 的[转场桥](../../../tools/ex030_provider/transition_build.py)单独绑定主窗和控制窗，按 business、control、exit 三阶段限定 HWND、owner、线程、控件及焦点。授权整树与每次点击前整树各自独立；仅第 6、9、12 帧能点击。[桥测试](../../../tools/ex030_provider/test_transition_bridge.py)使用模拟窗口和编译后的守卫模型，不代替实测。`bridge/` 保留结果。协调核对已生成的脚本和组件，独立制品 `live-transition` 清单 `e89b5f11cbb0fc46dddeff4f67a4a52a72b7ada5bdfdba0951d5ed7fe0f28634`，资格槽 `ex030-0547fa3775e045e68f658f4a063fa5bc`，仅握手 1 帧、17 对进程事件，CLI、运行时、侧车和提供方原等待为 0，无强退或残留。

- P2 101 项、候选 10 项、P1／隔离／读取 35 项、几何及文档 19 项通过；七步、双放弃、三图续行、独立收尾的历史原槽各自只读复核通过。核进程、路径、链接、完整集合、大小与摘要后移除无窗重复件 302 个及探针编译对象 1 个，净减 174223839 字节，归档新增 0，见 `cleanup-hello.json`。保留本批独立构建及原资格证据。`python -B tools/ex030_provider/p2_plan.py --project-pve --mode transition` 清理后复核 301 项通过，无 `--reserve` 不签发。

**Windows 首批：首图超时，未进入转场。** 用户确认空闲后，基线 `8b41e24`，唯一操作者 Pi `01a27678-eeeb-72e5-9f94-8e526348cdfe`（已核 `cyxbmw/gpt-6.2-sol/high`）。原槽 `ex030-53ca245f1f0241d5b8ec626e15dfab7a`，计划 SHA-256 `411d91b0de16e538a1e46751c28f046f889b187199d1f94dce43d3ee75a2dc37`，已消费不可再签。会话 2 输入标记 304615546 未变。主窗 6555098 自然在前、焦点为画布，控制窗 3343590 在后台；业务框 7079184 由主窗拥有且默认取消，两顶层窗均可见并禁用。

| 首次守卫前同一 QPC 起点 | 累计 ms |
| --- | ---: |
| 首次守卫结束／CLI 发布／独立读取发布 | 2.5920／3.0908／3.5185 |
| 运行时收到／提供方发出 | 22.8452／26.8510 |
| 独立读取器核完原等待和双流 | 106.2893 |
| 提供方返回／CLI 首字节 | 430.4856／438.6709 |
| CLI 标准输出 EOF／原等待返回 | **504.7674／505.1000** |

- 提供方占 403.6346 ms，CLI 首字节至原等待再用 66.4291 ms。即使只看标准输出 EOF 也已超时。事后按原帧复算，原生 PNG 与 CLI 临时文件一致（383×158、10080 字节），两路树相符。**不补认**：无后守卫、无 `checked`、无图像审核请求、无 Pi 读图、无续行发布或消费、无点击。握手及首图共 2 帧。未因两条读取进程退出 0 而继续。
- 首框 2999 条等待记录，120001 ms 时按无续行失败退出；目标／直接持有者／外层命令为 10／1／1。退栈时看见主窗前景不是主动放弃后的转场。30 对作业事件完整、零强退或残留；合成 A 摘要不变。原槽在 `../ex030-53ca245f1f0241d5b8ec626e15dfab7a/`，另见本节证据目录 `verify_cold.py`、`cold-result.json`，核过 73 个计划来源和 3008 条 Qt 事件。首次复核脚本误在提供方目录寻找两份根级审计文件，仅修正只读 Git 路径，未重启目标。

**预热批的无窗准备。** [提供方预热](../../../tools/ex030_provider/transition-warm.ps1)只在握手前预编译三个托管方法（不执行其方法体），并用 8×8 内存位图、摘要、合成字段与运行标识初始化纯内存处理。无目标参数、无 UIA 取样、无真实截图、不预发请求。原首图、双流 EOF、原等待、时钟起点和动作条件不变。[无窗对照](../../../tools/ex030_provider/test_transition_warm.py)五对独立 PowerShell 进程交替先后顺序，内存处理样本中位数 71.7245→2.1238 ms，见 `memory.json`。该差值**不是**正式取图节省量，不能据此判定原超时由 PNG 独自造成或新批能达标。

- `live-transition-warm` 清单 `a066409e052c532ec30cecd7550b006f9eecda871e25550ec02796b97e5da32e`，只读资格槽 `ex030-5fe2063ea00d43c085d4fb6084c233ee`。打包 TS 输入只变提供方摘要，探针及读取器源码不变；新编译的读取器和绑定其摘要的 PS 宿主分别核对。仅一次握手，输入与截图能力全关，17 对作业事件、原等待均 0，无残留。P2 回归 104 项、候选 10 项通过，旧四批现场回放仍通过。校验进程、路径、链接、集合、大小和 SHA-256 后仅清理首批及新资格槽各 302 个重复运行时文件，删除及净减共 346680808 字节，归档新增 0；见 `cleanup-cold-failure.json`、`cleanup-warm-hello.json`。原图、原帧和失败现场保留，清理后首批拒绝记录及新制品 301 项复核通过。各批使用[原图入口](../../../tools/ex030_provider/image_wait.py)，不换输入通道或补发。

**Windows 预热批，完整核验仍超时。** 基线 `1ff9e1f`，槽 `ex030-987b82a9d6a747b896752452abb722c8`，计划 `af3fca1f1a519ba24c08bb16a34a83321bf0246c532fede275a6e73745de027d`，操作者 Pi `01a27764-ce19-7767-883f-35810a2d20e9`。提供方耗时 376.5982 ms，CLI 首字节 423.0967 ms，原等待 495.7368 ms，两路汇合 496.1150 ms，核验完成 **501.7840 ms**。未发布原图请求、未消费续行、未点击。保留首图与原帧，不以原等待提前完成替代全程。74 项计划来源、3008 条 Qt 记录、30 对作业事件复核见 `verify_warm.py`、`warm-result.json`。目标／持有者／外层 10／1／1，无强退或残留。

**Windows 独立读数批：首图在限内；业务放弃后焦点回到画布，转场拒绝。** 用户本轮确认持续空闲，前批全部退出后重新核对会话 2 和输入标记 304615546 未变。两批各由一名 Pi 操作，均实核 `cyxbmw/gpt-6.2-sol/high`，不并发、无原窗重发。基线 `6fd088c`，新槽 `ex030-b876a5404e8f478ca45f13ce3da88b4a`，计划 `094487312ca405a175fd958b30fb50adf0e572f00617405a227695b359d50846`，操作者 Pi `01a2776d-2c97-7767-883f-3582ae8ee60c`。

- [实时根和焦点检查](../../../tools/ex030_provider/TransitionRead.cs)在原提供方进程内调用相同的 UIA 属性，仍分别检查实时根、缓存根、实时根。不复用树或索引，未改动实际点击和退出等待。`live-transition-read` 清单 `a11379d3e0f5985ac2c10ff5e6d8ef75df470faa25a178b3726ba95cf7810f8c`，资格槽 `ex030-4564e466c5cb439abd52be82798a5af8`，301 个制品、一次无窗握手、17 对进程事件通过。现场首图提供方耗时 334.4405 ms，分段时钟见 `trace/first-read.qpc`；仅一次通过，不推断稳定耗时或单因素提速。

| 帧 | 实际结果 | 双读核验 ms | 发布完成／调用前 ms |
| --- | --- | ---: | ---: |
| 2 | 首框原图 9759 字节，Pi 实读 `3b602eaa` | 440.4582 | — |
| 3 | 同一框一次续行，发布后 9.9689 ms 记录消费，内层重读 A 拒绝 | 128.0770 | 136.7578 |
| 4 | 同框原图 9216 字节，Pi 实读 `34aeecbb` | 233.2672 | — |
| 5→6 | 独立重读并外部放弃一次，原框新树 12.8743 ms，释放 125.8739 ms，销毁 128.8164 ms | 134.0421 | 226.8670 |

- 原主窗 8324570、后台控制窗 2032534、主窗直接拥有的业务框 18023054。首框销毁后 1.7259 ms，外层同步重读返回 false。原 A、工作副本身份、三线几何、修订 3、已修改、可撤销不可重做保持；合成输入摘要不变。**真实转场和无许可退栈分开核验**。
- 以首框销毁为零点。Qt 在 2.1565–1481.8808 ms 的 38 个样本全部为 `main/main/canvas`。Win32 记录 76 次，剔除销毁前一次及截止后两次，0.2564–1481.8223 ms 内 73 次均见前后系统前景、活动窗和线程焦点为原主窗。1521.7165 ms 的 Qt 周期只记截止失败。没有原控制窗就绪守卫，不从离散样本推断采样间隙。**没有第 7 帧、收尾点击、第二框或正常退出**。目标／持有者／外层 10／1／1，48 对作业事件完整、零强退和残留。
- [拒绝批独立复核](../../../tools/ex030_provider/review_transition_rejection.py)：`python -B tools/ex030_provider/review_transition_rejection.py`。核过 74 项计划来源、1307 条 Qt 记录、6 帧及 2 次原图载荷与原会话回执。该命令成功只表示失败边界相符，固定返回 `passed=false`、`dispatch_allowed=false`，不补造 `post`。见 `read-rejection.json`、原槽 `business.json` 的 `transfer` 及 `qt.jsonl`。三批均已消费，不能再签。

**替代布局，仅离屏。** 现宿主先显示主窗、再显示控制窗，业务通过时只切换为 verified。主窗关闭触发的是 `window-close`，不能当作控制窗按钮的 `user-stop`。不改旧宿主、发行程序或既有验收判据。新[离屏实验](../../../tools/ex030_provider/LateControlTest.cpp)改为先完成合成 A 的重入拒绝、业务放弃、原框销毁和历史核验，再首次显示独立控制窗。没有强激活、重显或显式转焦。仅用 Qt 进程内按钮，不测试续行文件、Windows 前景或外部通道。

- [复跑](../../../tools/ex030_provider/test-late-control.ps1)：`pwsh -NoProfile -NonInteractive -File tools/ex030_provider/test-late-control.ps1 -Run <新槽名>`。第一次 `late-offline/` 的取消反例在后验后使用 `quit()`，再次发出关闭，被拒绝。改为观察 250 ms 再退出测试事件循环，不再请求关窗。`late-verified/` 5 项符合预期：首次显示自然聚焦“正常收尾”、第二框放弃后主窗先关闭，第二框取消后两窗保持（两例退出 0），提前显示或提前关闭退出 10，非测试模式退出 2。
- 延后首次显示另按[独立探针](#ex030-p2-late)验证，不能改旧批对控制窗全程可见的要求；正式 H2 还要单独核准同批宿主和启动器。
- 收尾 P2 回归 108 项（含真实拒绝与双路观察反例）、候选 10 项、几何与文档 19 项通过，旧四批按各自原记录复核通过。清理前核进程、链接、路径、文件集、大小与 SHA-256。仅删除预热现场、独立读数资格及现场各 302 个运行时重复件，另清理 4 个可重建离屏编译文件。归档新增 0，删除及净减 522007657 字节，见 `cleanup-warm-failure.json`、`cleanup-read-hello.json`、`cleanup-read-failure.json`、`cleanup-late.json`。现场原图、日志、原帧与构建来源均保留。

<a id="ex030-p2-late"></a>

#### 延后首次显示：Windows 合成 A 四图三击与自然退出通过

**适用范围。** 基线 `ad6a112`。新批仍是合成 A 同步重读，不启动 H2，不接触用户板图。上一批的后台控制窗未转焦结论不变。此次[独立构建](../../../tools/ex030_provider/build-keys.ps1)用 `-Late`，绑定 `build/ex030-p2-late-control/discard.exe`（SHA-256 `e82d36224cdff3db4127681f88ec0c58053b25702850f96e2aa089f03cca0034`），仅接受 `--self-test-late` 或 `--external-late`。构建前后重核候选与三库；第一次编译时源文件编辑未生效，产物 `fe67589b…` 未运行、未纳入清单。确认源文件实际变化后重新构建，以下结果只属于后者。

- **显示顺序。** [探针](../../../tools/ex030_provider/DiscardProbe.cpp)在首框阶段只允许主窗和原业务框，控制窗未显示、无原生句柄。仅在一次 `p2-late` 续行消费、内外重读均拒绝、首框销毁、输入摘要、原文档、工作副本、修订 3、三线几何、撤销及无挂起全部核过后记录 `business-verified`，再首次显示并记录 `control-shown`。不重显、不显式激活或切焦。以首框销毁为起点，Qt 自然聚焦与独立 Win32 焦点确认都须严格小于 1500 ms。总硬上限 240 秒。
- **十二帧差异。** 沿用上表帧序和四图三击，但不是旧布局。[转场桥](../../../tools/ex030_provider/transition_build.py)的侧车、提供方与原生线程检查只在第 2–6 帧要求控制窗字段为 0；第 7 帧绑定唯一新控制窗，不能等于主窗或已销毁的原业务框，直到退场禁止换代。第 10 帧须是另一独立确认框。[完整复核](../../../tools/ex030_provider/p2_transition.py)区分旧、新布局，核每步前后验、线程和信号，不能把退栈当作成功。每步从首次守卫前起算，完整双读和发布／调用前严格小于 500 ms。新批取图还核原图与请求写完的时刻，未达标不通知实读；仅有 PNG 或请求文件不能批准操作。
- **离屏。** `python -B tools/ex030_provider/verify_transition.py --late --run <独立槽名>`。`late-probe/offscreen/result.json`（`42341459…`）6 项符合预期。正例销毁后 40 ms 完成业务核验并首次显示，79 ms 观察到正常收尾焦点；Qt 离屏自测按钮触发新退场框，主窗先关、控制窗后关，观察 4119 ms，退出 0。旧续行场景拒绝退出 10；现场参数配离屏、两个旧自测钩子和旧入口均退出 2。不是 Windows 外部点击或 Pi 实读。
- **无窗。** [构建入口](../../../tools/ex030_provider/p2_build.py)用 `--mode late`；`build/pve30/live-transition-late/` 清单 `69ffa8591aa5c2b7e89e6d25b8d480d55dcdad90002bf418bcb2c8a70911a37d`，资格槽 `ex030-086de18c650a4050a5279c44ad69e7c2`。只握手，17 对作业事件、CLI／运行时／侧车／提供方原等待均 0，零强退、零残留。P2 回归 112 项、候选 10 项、文档及几何 19 项通过；旧四批回放与原后台窗拒绝复核通过。核过进程、路径、链接、文件集与摘要后清理资格槽 302 个重复件和 3 个可重建文件，删除及净减 175880778 字节，归档新增 0；见 `cleanup-late-hello.json`、`late-probe/{unused,obj-cleanup}.json`。

**Windows 可见验收通过，仅适用于本批合成 A。** 用户重新确认桌面空闲，基线 `d74ea99`，唯一操作者 Pi `01a277be-7015-7502-9209-a8ce3aec6962`（原会话已核 `cyxbmw/gpt-6.2-sol/high`），会话 2，输入标记始终为 304615546。[计划](../../../tools/ex030_provider/p2_plan.py)以 `transition` 协议绑定 `layout=late-control`，签发至外层启动 51.5122 秒，槽 `ex030-05e22c47a13f4d549cc55381b48fc61a` 已永久消费。原计划、映像、75 项源码、[四张原图回执](../../../tools/ex030_provider/continuation_review.py)及三次外部点击均经[父级独立复核](../../../tools/ex030_provider/review_p2.py)。

| 帧 | 工作 | 双路核验 ms | 发布完成／调用前 ms | 原图实读回执或原窗新树耗时 |
| --- | --- | ---: | ---: | --- |
| 2 | 首框续行前原图 | 493.0838 | 496.6734 | `0a4511ca` |
| 3 | 新双读，发布一次续行 | 128.4438 | 134.7578 | 内层同步重读 A 返回 false |
| 4 | 同框续行后原图 | 245.2082 | 248.9137 | `587e9e5b` |
| 5→6 | 业务放弃 | 128.3853 | 223.0344 | 15.8274 ms |
| 7 | 控制窗原图 | 228.6788 | 233.8981 | `d15acaed` |
| 8→9 | 正常收尾 | 139.3312 | 175.8355 | 11.6838 ms |
| 10 | 新退场框原图 | 219.4021 | 223.5678 | `343795cf` |
| 11→12 | 退场放弃 | 136.0863 | 172.3559 | 20.2836 ms |

- **时限与图像。** 以首次守卫前为起点。首图提供方耗时 378.0167 ms，双路汇合 486.1244 ms，原图和请求写完距离 500 ms 只余 **3.3266 ms**，未记录标记写完时钟；见[H2 首图时限](#ex030-h2-image-budget)，不能推断下次稳定通过。三个确认框图像文件都是 9460 字节、摘要相同，控制窗 9337 字节。前两次取自同一原框，末图取自不同的新框；四次请求、快照、文件和实际读取回执各自独立，不能按图像摘要去重或重用索引。表中原窗新树耗时自各自点击发出起算，均早于按钮释放。
- **转焦实测。** 主窗 6029992，业务框 2359454，业务放弃发出后 124.6165 ms 原框销毁。以销毁为零点：1.4979 ms 外层重读返回 false；6.1788 ms 核完原 A、工作副本、三线几何、修订 3、已修改、可撤销不可重做且无挂起，此时控制窗句柄和显示次数均为 0。10.3291 ms 首次显示控制窗 7341328，前景已到控制窗但 Qt 焦点仍记为画布，**不能据此点击**。20.7376 ms 首次取得一致的 Win32 观察，46.2126 ms Qt 确认“正常收尾”焦点，86.7141 ms 记录就绪，103.7721 ms 独立原线程复核完成。`business.json` 的 7 个样本中，后 5 个前后前景、活动窗与线程焦点都指向新控制窗。
- **自然退出。** 唯一 `user-stop` 后排空，由主窗直接拥有新退场框 2556062，默认取消。独立点击放弃后主窗先关闭，控制窗随后关闭，再观察 4119.8073 ms。共 2179 条 Qt 事件、12 对请求响应、74 对作业进程事件。目标／直接持有者／外层原等待 0／0／0，零强退、零残留，输入未改。旧后台窗路径仍受阻；本次并未运行异步 B 或框内 C。正式 H2 须另行使诊断宿主支持此布局，核准同批新映像、启动器和适配器，不得直接套用本次合成 A 结果。
- **只读复核。** 原槽在 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/`，原帧在 `build/pve30/<槽名>/trace/`。核过活动进程、路径、链接、完整集合、大小和摘要后移除 302 个运行时重复件，归档新增 0，删除及净减 173340468 字节，见 `transition/cleanup-late-live.json`。清理后 [P2 回归](../../../tools/ex030_provider/test_transition.py)共 113 项、候选 10 项、文档与几何 19 项通过，旧四批及原后台窗拒绝按各自证据复核。下列命令只读复核本批，结果不授予投递权限。

~~~powershell
python -B tools/ex030_provider/review_p2.py --mode transition --run ex030-05e22c47a13f4d549cc55381b48fc61a --plan-hash 59577438cd6430bfc95892246ee50694044881877b1c70a0bd0ff915d1f00fbb
~~~

<a id="ex030-h2-late"></a>

#### H2 异步 B／框内 C 与延后首次显示：离屏通过，未放行可见场景

**结论。** [上面的 Windows 实测](#ex030-p2-late)已验证外部四图三击，但业务是同步重读 A；[历史 H2 离屏宿主](#ex030-current-host)在业务成功后直接收尾，没有验证首次显示。此次把真实产品异步重入与延后显示接在同一进程，使用 Qt 离屏控件驱动和独立持有者发布续行。已验证模型和事件顺序，**未进行真实桌面取图、外部投递或 Win32 前景验收**。不把两批结果拼接为可见 H2 通过。

- 基线 `c0b8958`，本机材料在 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/h2-late/`。[新宿主](../../../tools/ex030_provider/H2LateHost.cpp)只接受 `--offline-h2` 和 `offscreen`，无 H1 或真实桌面入口。[编译与复核](../../../tools/ex030_provider/h2_late_build.py)核对原候选及受保护输入，复用 `build/ex030-target/` 三库与已固定的构建脚本，实际编译参数只更换宿主源和输出目录。独立 `build/ex030-h2-late/v3/ex030-host.exe` 742912 字节，SHA-256 `e143c82833fa0c800e3e67cc54dad336042001027fe6068bd3c666944f0674b8`。`v3/manifest.json` 绑定实际编译日志、611 份包含文件及映像与对象；`visible_allowed=false`。保留对象以复算。原宿主及冻结启动器未改。
- [离屏启动与复核](../../../tools/ex030_provider/h2_late_offline.py)逐例独占新槽，四个合成输入独立拷贝，真实加载 Qt 6.12.0 的 Core、Gui、Widgets 及 qoffscreen。新槽正例 `v3/offline-be08cc01a89343f9b80dde0762a9b154/`，原始 `events.jsonl` 35 行，SHA-256 `2456f7a02fd2491e3f7fa77deeefc045dae206f2515ce07d3db069ffb22317c1`。原创建者 18296 → 持有者 2932 → 宿主 12044，核对创建时间、原句柄、原 Popen 对象及等待次序，目标／直接持有者原等待 **0/0**。
- **业务因果。** 真实移动框将第二条自由 FT 从 (600,100)→(900,100) 移至 (620,115)→(920,115)。记录修订 3 后 **70.1 µs** 宿主已记 `request(B-discard)` 并自行调用 `requestOpenFile(B)`，不能把中间的独立截图设为操作前提。原业务框内，持有者检查同槽声明的 PID、FILETIME、场景和随机数，按原字节一次发布。消费后调用 `inspectFile(C)` 返回 false，仍是原框、默认取消。C 使旧载入代次失效；选择放弃后，B 的观察者完成但未发布板图或网表信号。工作文档与原始文档身份、修订、三线几何、画布、已修改、可撤销不可重做和无另存摘要均保留。A/B/C 文件字节相同，靠路径、请求事件、原对象与修订共同区分，不能仅比输入摘要。

| 以首框销毁为零点 | 本次离屏时刻 ms |
| --- | ---: |
| 观察到同一 B watcher 的 finished / destroyed | 0.1220 / 1.2125 |
| 连续两轮确认排空，业务通过 | 13.3533 |
| 控制窗首次显示 | 13.6078 |
| Qt 自然聚焦“正常收尾” | 22.8406 |
| 按钮按下及释放后唯一 user-stop，随后首次 pre-close | 22.9410 / 23.0129 |
| 新退场框就绪，默认取消 | 53.6614 |
| 独立放弃后主窗、控制窗依次关闭 | 54.0844 / 54.1054 |

关闭后继续观察 4108.9413 ms。[原槽与内存反例](../../../tools/ex030_provider/test_h2_late.py)绑定 6 个离屏槽的 87 份文件。`v3/regression.log`：正例退出 0，错误 P2 场景、第二框取消、提前显示、预置续行各以 10 拒绝，错误可见参数在 Qt 初始化前退出 2；后五例持有者返回 0 只表示预期拒绝。另验事件乱序、身份、工作历史、超时边界、原等待记录等突变。新 H2 只读 6 项、P2 113 项、既有候选 10 项及文档与几何 19 项回归通过。没有执行旧 control/H1。

**保留的失败。** `v1/build.log` 记录 const 控件指针编译失败；`v2/offline-8b07bad4…` 在启动前因输入清单层级错误停止。修正后 v2 正例通过，v3 增补按下／释放、信号计数及控制窗文案检查后独立构建并重新验证。核对进程、路径、链接、集合与摘要后只清理 v1 空构建目录和 v2 中间产物两件；归档新增 0，删除及净减 1369376 字节，见 `cleanup.json`。

**与[后续统一通道](#ex030-h2-channel)的边界。** 旧 P2 的 [Python 守卫](../../../tools/ex030_provider/p2_finish.py)及[提供方](../../../tools/ex030_provider/finish.ps1)检查的是 `discard` 和 P2 文案；H2 是另一映像、另一文案，声明的 pid 也是字符串而非 P2 整数。七步移动和十二帧退场的既有桥各有自己的第 1 帧握手，不能原样串接。后续已做单运行时协议模拟与无驱动对象编译，未核准可见启动。以下命令只读，不签发现场计划：

~~~powershell
python -X utf8 -I -S -B tools/ex030_provider/h2_late_build.py v3 --verify a0d8c49cc4a936719db65cac66c38aa06b71a6994c342c6a204e97ae96266f8a
python -X utf8 -I -S -B tools/ex030_provider/h2_late_offline.py --review offline-be08cc01a89343f9b80dde0762a9b154
python -B -m unittest discover -s tools/ex030_provider -p test_h2_late.py -v
~~~

<a id="ex030-h2-channel"></a>

#### H2 单运行时集成：26 帧离线模型及无窗握手通过，外部宿主仅编译对象

**范围。** 基线 `7233dbe`，协调 Pi `01a27654-035e-72e5-9f94-8e4b8ac7c033`，本机证据 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/h2-channel/`。本次没有签发现场计划、打开产品、读取桌面原图或投递动作。完整 26 帧只在内存模型执行；真实 Orca 进程只握手 1 帧。没有把两个旧实例的回执拼为 H2 成功。

**线协议。** [单一帧表](../../../tools/ex030_provider/h2_channel.py)按同一目标、同一提供方和侧车编序。原七步到第 15 帧，原转场第 2–12 帧按全局 16–26 编号，不在提交后重启、再握手或改写已收到的 requestId。仅在测试夹具中借用旧请求的字段形状并换为虚构身份。

| 全局帧 | 窗口 | 工作 |
| --- | --- | --- |
| 1 | 无 | 唯一能力握手 |
| 2–7 | 主窗 | 三次独立读，依次选 FT、M、T；菜单不作投递目标 |
| 8–15 | 移动框 | 四次独立读，依次写 X=20、Tab、写 Y=15、移动；按钮回执仍须属于移动框 |
| 16–20 | 原业务框 | 续行前原图、授权整树、续行后原图、独立整树、业务放弃；不手工开 B |
| 21–23 | 首次显示的控制窗 | 控制窗原图、独立整树、正常收尾 |
| 24–26 | 新退场框 | 退场原图、独立整树、放弃；不得复用原业务框 |

- [CLI](../../../tools/ex030_provider/h2-cli.ts)、[RPC](../../../tools/ex030_provider/h2-rpc.ts)、[侧车](../../../tools/ex030_provider/h2-frame.ts)及[提供方](../../../tools/ex030_provider/h2-channel.ps1)共用表。第 16 帧不能沿用移动框，控制窗字段到第 20 帧必须为零。侧车固定 PID、出生时间、提供方和侧车身份，拒绝窗口换代、混用旧模式和后续重试。提供方全程去重快照；只在 19、22、25 帧给后三击分别准备新树。第 17 帧不是续行文件本身，不产生点击授权。
- **实际无窗。** [专用包](../../../tools/ex030_provider/h2_channel_build.py) `build/pve30/h2-channel-check/`，清单 `295f6164f883087e48812798a84a4b24f2138ed81d35dc7bb866c48c22e09ed2`，脚本 `62951148ee210c0ec48b96ed691183ba4bf502275b312d2b166feced42d93d45`。首次将两份 C# 分别 Add-Type 时因匿名类型重名失败，改为共享编译单元，移动与退场各用独立树类型和原守卫。资格槽 `ex030-0345288080374b289ae8b2908bf6fb60` 只见原握手请求与响应，17 对作业事件，CLI、运行时、侧车和提供方原等待均 0，零强退和残留。包限定无目标环境，投递开关关闭，无绑定 EXE，不能改环境变量直接用于现场。核活动进程、路径、链接、集合、大小与 SHA-256 后删除资格槽 302 个重复件，删除及净减 173349933 字节，归档新增 0；见上级 `cleanup-channel-hello.json`，清理后仍复核 301 项制品。
- **无驱动对象。** [派生入口](../../../tools/ex030_provider/h2_external_core.py)只从已钉住的 [v3 离屏源](#ex030-h2-late)剥离自动选线、填写、触发命令、代按按钮和离屏 main，不改旧源。[移动观察器](../../../tools/ex030_provider/H2MoveWitness.h)检查目标 FT、字段次序与移动按下／释放／接受／点击／销毁，原移动框消失后才自动请求 B。记录 QPC 与 GUI 线程，接受父级起点，不从初始化重置总预算。[编译脚本](../../../tools/ex030_provider/compile-h2-core.ps1)仅用 MSVC /c 生成 `build/ex030-h2-external/host.obj`，953604 字节，612 份包含文件，清单 `71c14a8387389f970e05f0c46a7ee0ff3caf60692544bc66ea030eb1b780543e`。没有链接或运行，不能据编译结果推断真实键鼠、窗口或焦点行为。
- **回归。** [统一协议测试](../../../tools/ex030_provider/test_h2_channel.py)运行实际参数谓词与提供方路由的内存替身，覆盖错帧、错窗、错取图意图、出生时间与侧车变化、拒绝后重试等。P2 113 项、H2 22 项、文档与几何 19 项通过。旧四批、延后显示 Windows 现场和 H2 离屏正例按各自证据复核通过。
- **仍未放行。** [后续同批入口](#ex030-h2-entry)已链接候选、验证无窗持有者与读取器预热，未启动正式候选。协调端须以全局帧号绑定真实运行标识、进程与线程、M/T/Tab 与点击事件、移动框销毁和 B 请求、原图实读与四字段 H2 声明、一次性消费、C 同框拒绝、两层原等待及错误封闭。不能复用旧 P2 的整数 pid、文案或起点；模型计数器和 Qt 定时器不能代替 500 ms 双路核验和独立硬截止。现场前须另行确认桌面空闲。

仅复核本批，不创建新槽：

~~~powershell
python -X utf8 -I -S -B tools/ex030_provider/h2_external_core.py --verify 71c14a8387389f970e05f0c46a7ee0ff3caf60692544bc66ea030eb1b780543e
python -B tools/ex030_provider/h2_channel_build.py --project-pve --review
~~~

<a id="ex030-h2-entry"></a>

#### H2 同批候选、独立持有者及双读核验：仅无窗入口和离屏观察器实跑

基线 `e541851`，协调 Pi `01a27654-035e-72e5-9f94-8e4b8ac7c033`。证据目录 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/h2-entry/`。**未启动正式候选，未签发可见计划；没有新桌面读图、键鼠或 UIA 投递。** 以下分三种链接和一组内存模型，不是四次现场。

**链接边界。** [构建核验](../../../tools/ex030_provider/h2_entry_build.py)在 [MSVC 独立脚本](../../../tools/ex030_provider/build-h2-entry.ps1)前后复算原核心清单 `71c14a83…`、同批产品库、SDK、Qt 模块、命令及入口的 605 份包含文件。新清单 `552879f0f06b4b5ec71e97681bb7d1e70b2886d73e985812bf7ff42b5142e1c2`，根目录 `build/ex030-h2-entry/`；和旧候选、离屏 v3 都不能互换。

| 映像 | 直接链接内容 | 本轮实际边界 |
| --- | --- | --- |
| `v1/ex030-host.exe` | [公共入口](../../../tools/ex030_provider/H2Entry.cpp) + [Qt 观察对象](../../../tools/ex030_provider/H2EntryWindows.cpp) + 无驱动 host.obj、同批三库 | 781312 字节，SHA-256 `8f45bf43a1eae7896b25779da585b461b603ba901abd6e5234c02ccf90f079b1`，只核字节与 PE，不启动 |
| `v1/entry-check.exe` | 同一个 H2Entry.obj + [无窗端](../../../tools/ex030_provider/H2EntryCheck.cpp)，不链接产品、Qt GUI 或 Widgets | 真 Windows 两层创建与原等待；不构造 QApplication |
| `pulse1/pulse.exe` | 同一个 H2EntryWindows.obj + [仅离屏测试驱动](../../../tools/ex030_provider/H2EntryPulseTest.cpp) | 无正式入口及业务核心；只用合成 A 测初载和移动信号，不请求 B |

**入口。** 公共对象在创建 Qt 应用前核对链接端用途、平台、唯一参数、标准输入管道创建者 PID、继承的查询／等待句柄及出生时间、映像摘要、槽身份和父级起点；读到 EOF，按规范字节核对含目标 PID 和出生时间的原创建消息。拒绝预置续行、重放及达到 5 分钟的起点。`entry-consumed.json` 独占新建，只证明本次创建交接，**不是**桌面授权或业务框的一次性续行。正式启动还须从外部核过的批准、同批计划和原持有者进入，不能把本地文件视为授权。

- [无窗持有者](../../../tools/ex030_provider/h2_entry_check.py)只允许 `entry-check.exe`。正例 `check-8fd6d8299ddd409d8b6c1881e682bed4`，原创建链 17056 → 6320 → 17848，核验端／持有者原等待 0/0。反例依次为无效原持有者句柄 5/5、错映像 7/7、目标出生时间错误及重复字段各 8/8、过期 9/9、预置续行 10/10、已有消费文件 11/11。七项均保留实际非零等待，无覆盖或重试。
- 两个批量读取器各自绑定正式候选路径和摘要；七个移动阶段直接 MTA，业务、控制、退场三阶段用系统宿主。十次均只预热到 `query=false`，关闭输入后原等待 24，未发目标参数。八个独立入口槽及十项无查询结果共 76 份文件，集合摘要 `380e94db831332087f19ea100d5b2f1b042ff84102be297cfc6a3b749bb93710`。
- [实测观察对象](../../../tools/ex030_provider/h2_pulse_test.py)的离屏输出 `v1/pulse1/pulse.jsonl` 为 34 行，摘要 `79781bc004609d2ce6b459d51628b86a8757debd8668f8f97309fc80b7732704`。**初载也清空一次选择**：[画布](../../../src/ui/BoardCanvas.cpp)的 setDocument 会调用 clearSelection，后者无条件发信号。初载空选、画布按下选中、提交后清空的累计计数是 **1/2/3**，不是原 P2 忽略初载时的 0/1/2。观察到 M 按下在主窗、抬起在菜单，T 按下在菜单、抬起在移动框，Tab 在原框；原生虚拟键码全为 0，Windows 审核必须拒绝。该测试没有证明 Win32 前景或自然聚焦。

**数据接口，不是投递器。** [双路原始回执](../../../tools/ex030_provider/h2_sample.py)检查原进程与完整 stdout/stderr、两次守卫、原线程前景／活动／焦点、窗口集合、DPI 及输入标记；[双树](../../../tools/ex030_provider/h2_dual.py)使用 `ex030-host` 和 H2 专属文案。原图只返回待审核字节，不给动作索引；第 17 帧只标记需核 H2 声明。500 ms 包含首次守卫至原图与请求完整发布、续行改名完成或动作实际发出；独立读数、回执或预热均不重置起点。末 7 分钟仅允许第 21 帧起的收尾。原框声明还受 120 秒上限约束。

- [连续帧与动作回执](../../../tools/ex030_provider/h2_receipt.py)核一次握手、运行时／侧车／提供方、窗口角色、全局帧号和快照唯一；[事件复核](../../../tools/ex030_provider/h2_timeline.py)核 44 个外部事件、输入来源和次序、A/B/C 路径、几何／历史、单 watcher 排空、自然转焦两路均小于 1500 ms 和关窗后至少 4100 ms。仍须另接真实两层原等待、现场实读与一次性发布。
- [11 项回归](../../../tools/ex030_provider/test_h2_entry.py)中，15 个双读阶段的 461 个节点、十个动作、26 帧连续身份及 44 个宿主事件均是**内存模型**；独立变体借旧树和离屏数据结构，不能跨槽拼作新现场。P2 113、H2 33、文档及几何 19，合计 165 项通过，见 `regression.log`。核活动进程、目录、链接、集合及摘要后删除独立测试中间对象、重复命令及两个已合并验证日志，净减 100176 字节，新增归档 0，见 `cleanup.json`。

**下一步仍离线。** 原 `295f6164…` 资格包未绑定目标，策略只准握手，不能复用。[后续绑定包](#ex030-h2-runtime)已通过无目标握手，仍需可见专用持有者和全程协调循环，接入 Qt 实时记录、独立 Win32 采集、许可与收发计时、真实实读回执、硬截止和两层原等待。原合成 A 首图仅余 3.3266 ms，不外推性能。完成离线核准后再确认桌面空闲。

只读复核，不生成新槽：

~~~powershell
python -X utf8 -I -S -B tools/ex030_provider/h2_entry_build.py v1 --verify 552879f0f06b4b5ec71e97681bb7d1e70b2886d73e985812bf7ff42b5142e1c2
python -X utf8 -I -S -B tools/ex030_provider/h2_entry_check.py --review check-8fd6d8299ddd409d8b6c1881e682bed4
python -B -m unittest discover -s tools/ex030_provider -p test_h2_entry.py -v
~~~

<a id="ex030-h2-runtime"></a>

#### H2 候选绑定运行时：真实无目标握手通过，未开正式槽

基线 `742522d`，协调 Pi `01a27654-035e-72e5-9f94-8e4b8ac7c033`，证据 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/h2-runtime/`。原 `295f6164…` 无目标资格包保持不变。[新包装配与复核](../../../tools/ex030_provider/h2_runtime.py)将正式候选 `8f45bf43…`、入口清单 `552879f0…`、两个独立批量读取器、26 帧表及计时模块绑定到 `build/pve30/h2-bound/`。清单 `ae05140651e1199cff4bc4861c90f7987b7bdc9053abfd18cf0a42f0083b508c`，提供方脚本 `7ae8e987e66f685a31772b784c597e64b6d7a54c0ef603be6b2fa6808d486820`。**包的清单不是现场计划，dispatch_allowed=false；没有创建正式槽、读取桌面或启动候选。**

- [运行时策略](../../../tools/ex030_provider/h2-runtime.ts)区分无目标预检及统一 H2 绑定。预检不能携带目标或其它通道变量。将来外层须先独立核准新计划和原创建者，向运行时传入同名隔离槽、目标 PID／出生时间、QPC 字符串起点，以及计划和公共入口消费回执的独立摘要。核对计划场景、用途、映像、入口清单、唯一槽与规范回执字节；不能把本地文件或环境变量本身当作批准。
- [提供方](../../../tools/ex030_provider/h2-runtime.ps1)在就绪前再次核对同槽计划、入口消费、实际进程和准备期，用独占新建的 `provider-used.sha256` 阻止重启；无目标预检不进入此分支。预期能力相对无窗基准只增加 click、pressKey、setValue 和原图。能力对象在纯函数模型中复核，不能代替实际目标启动握手。
- [QPC 边界](../../../tools/ex030_provider/H2Budget.cs)在提供方进程内仅能初始化一次。第 1 帧须早于 300 秒，2–20 帧早于 1080 秒，21–26 帧早于 1500 秒。画布按下、移动动作与退场动作的最后时钟检查都保留小于 500 ms 且不早于槽起点的约束，业务放弃仍按 1080 秒截止。第 26 帧发出不等于按时退出；外层仍须覆盖最后至少 4100 ms 观察、退出与等待，并管控原图及续行文件发布时间。
- **实际握手**：`ex030-1387cb82ecea41a998d95c21454fed81`，原始 trace 仅一次握手，CLI／运行时／提供方／侧车等待 0，17 对作业进程事件，零强退、零残留。核进程、链接、完整清单、大小与摘要后删除资格槽 302 个重复制品，净减 173351984 字节，新增归档 0；上级 `cleanup-runtime-hello.json`，保留原始 trace、原等待和构建包。清理后复核 301 项制品通过。
- [拒绝与回归](../../../tools/ex030_provider/test_h2_runtime.py)：直接启动包内 Node 与 CLI，2–26 各一次仅预热到 `p2-ready:no-query`，输入不存在的命令后全部退出 1；第 1、27 帧在预热前拒绝。没有提交正确参数去接触目标。独立提供方预检中，握手后无目标读请求被拒，再握手也被拒。策略正例仅为内存替身，另实测 QPC 等号边界、错混模式和能力对象变化。P2 113、H2 40、文档及几何 19，共 172 项通过。

**剩余。** [后续协调循环](#ex030-h2-coordinator)和[专用持有者](#ex030-h2-owner)已做离线集成。现场仍须核实原始进程等待、Qt／Win32 实时守卫、四次原图实读、一次续行和十次动作的许可与时钟，不能把 25 次 CLI 拒绝当作实际 26 帧完成。桌面空闲仍需另行确认。只读复核：

~~~powershell
python -X utf8 -I -S -B tools/ex030_provider/h2_runtime.py --project-pve --review
python -B -m unittest discover -s tools/ex030_provider -p test_h2_runtime.py -v
~~~

<a id="ex030-h2-coordinator"></a>

#### H2 协调循环：顺序与失败封闭离线核验，不是可见验收

基线 `8a90fa6`，协调 Pi `01a27654-035e-72e5-9f94-8e4b8ac7c033`。本机日志 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/h2-coordinator/`。**未签发计划、未启动正式映像、没有新的 Windows 输入或读图批准。** 本批没有改宿主、运行时制品或产品。受保护输入和历史现场只读。

- [协调器](../../../tools/ex030_provider/h2_coordinator.py)按[统一帧表](#ex030-h2-channel)运行一次握手、15 次独立读、10 个动作。第 16/18/21/24 帧只交原图；第 17 帧重新双读后才可原样发布一次声明。异常时协调器和帧序同时封闭，不能改用旧树、重发、回到上一帧或二次握手。入口核对上层批准、计划、入口消费回执、原持有者与进程、操作者和准备截止；`APPROVED_PLAN_SHA=None`，本批直接拒绝真实启动，不能由槽内文件自批。
- [只读采集](../../../tools/ex030_provider/h2_observe.py)按完整 JSONL 行推进，拒绝截短、文件换代、重复字段和时钟倒退；最终复算已读字节。各阶段核对 [44 事件](../../../tools/ex030_provider/h2_timeline.py)应达到的前缀、实际输入计数和到达次序。刚打开移动框但 T 尚未抬起，不算 X 就绪。原线程的前景、活动窗、焦点、可见窗口、归属与 DPI 单独核验，不能靠 Qt 窗口标题或按钮文字认定转焦成功。
- [端口](../../../tools/ex030_provider/h2_port.py)先预热，再从首次守卫前计时。移动读数按七步阶段使用直接读取器，后段用三阶段系统宿主；两条管道并行排空、各自等待，核验取自原请求、原回复、CLI 和读取器。动作要再核一次同窗状态、原发送进程和输入标记；从同一读帧重算许可，核消费字节及提供方真实发出 QPC。原框回执和业务提交分开判断。迟到结果不能补认。
- [审核与续行](../../../tools/ex030_provider/h2_reviews.py)把四张图分别绑定到全局帧、原图字节、同槽声明、窗口、RPC 和快照。审核须由原操作者实际 read，并复核原 Pi 日志和独立回执；意见只供紧随的无图双读。首图最多 60 秒、其余各 35 秒，受原框及业务截止约束。图片和请求完整写入后才可发布就绪标记。第 17 帧按 Windows 同目录无覆盖改名，超时、已存在或消费不符都停止；不在正式目录生成测试声明。

**测试边界与故障。** [循环模型](../../../tools/ex030_provider/test_h2_coordinator.py)使用虚构身份和无 IO 端口，26 帧按序到达；在 92 个可中断点各自注入一次失败，均止于相应前缀且不能重新开始。另核 25 个非握手帧的出生时间错误、15 个业务前缀、输入计数、日志改写、授权与四图去重。续行改名仅在自动清理的临时槽测试，不构造 Pi 审核成功记录。

[第 8→9 帧端口联测](../../../tools/ex030_provider/test_h2_port.py)使用隔离槽和历史数据的内存变体，替换进程、时间与桌面 IO，不是向实际应用写 X。首轮暴露继承的 action 字符串遮蔽同名方法，改为 dispatch；后两次拒绝是夹具缺 modal 和 CLI 树标题仍为旧应用名，修正夹具，未放宽产品侧检查。原失败日志 `port-first.log`、`port-recheck.log`、`port-final.log` 保留；修正后 `port-fixed.log`。读取器错误流和末次失焦在发送前拒绝；触及 500 ms 或动作错误流在模拟发出后拒绝，均无重试。回归 P2 113、H2 51、文档及几何 19，共 183 项通过。复核绑定包无窗槽、无窗持有者、历史七步与转场等原证据，均不增加现场授权。

**进展**：[后续持有者](#ex030-h2-owner)已接入原进程、作业、批准检查和观察回调；独占消费和两层等待实测限无窗端。循环正常返回也只给 `waits_pending=True`，不得报告现场成功。正式批开始前须重新确认空闲。

~~~powershell
python -B -m unittest discover -s tools/ex030_provider -p test_h2_coordinator.py -v
python -B -m unittest discover -s tools/ex030_provider -p test_h2_port.py -v
~~~

<a id="ex030-h2-owner"></a>

#### H2 专用持有者：Windows 无窗独占、两层原等待与可见端离线接线

基线 `b3bf43c`，协调 Pi `01a27654-035e-72e5-9f94-8e4b8ac7c033`，证据 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/h2-owner/`。**实际创建的是同批无窗端 entry-check.exe，不是正式宿主。** 未生成正式计划、独立批准、全局消费回执或新可见槽。正式映像、运行时及原件均未修改。

**创建和消费。** [公共持有链](../../../tools/ex030_provider/h2_ownership.py)在两层分别保留原 Popen、对象标识、创建句柄、PID、出生时间、映像、参数及等待。父进程只传入查询与同步权限的继承句柄；持有者核对标准输入管道创建进程、父进程、出生时间、同用户和会话，工作期间持续核对原父存活。子进程入口仍由[同批公共入口](#ex030-h2-entry)核验。两层一律以原父起点计算剩余预算，达到截止不接受；原等待缺失、非零或过期均不能靠现场日志补成成功。

[持有者](../../../tools/ex030_provider/h2_owner.py)以独占新建的 holder.once 争用同一槽，写入和同步失败后也不回收。两名竞争者先各自建立原 Popen，再由屏障释放原管道。只有获胜者能建立目标作业、发一次入口消息，另一方退出 17；这不是两名桌面操作者。只在核验端目标尚阻塞于管道时固定留 100 ms 启动时间，仍计入原 40 秒核验预算。作业如另有进程，只接受唯一、仍存活、同作业的系统 conhost.exe，立即留存句柄、映像、出生时间及随后的实际等待；核对完成端口创建／退出通知与作业计数。没有事后按 PID 接管目标。

| 无窗槽 | 原创建链与等待 | 判定 |
|---|---|---|
| `check-4934ba7fd5514b2f9b7cc844ab113aab` | 目标和持有者 0/0，另一方 17 | 首版要求仅一个子进程，实际两对通知，额外身份未核，拒绝。 |
| `check-fe2852e297b8485d88bbf2af847b3745` | 0/0，另一方 17 | 创建刚返回时查询只见目标，最终两对通知；仍缺附属身份，拒绝。不得用下批结果追认。 |
| `check-f8673a4cc19649fa92f64f0a7772faed` | 4360 → 5896 → 18760，目标及持有者 0/0，另一方 18676 退出 17 | 373.4959 ms，系统控制台 16336 等待 0，两对通知，零强退、零残留。 |
| `check-010aa6c4b6444da89b8f47ce8ddd8e6d` | 7504 → 4384 → 15664，目标及持有者 8/8 | 故意将入口目标出生时间加一，355.5514 ms，未产生入口消费。控制台 19496 等待 0，两对通知，零强退、零残留。 |

首两批失败保留 `race.log`、`race-console.log` 和原槽。后两批分别冻结 14、10 份文件，集合摘要 `a10bac37…`、`be47aefb…`，完整值见[只读回放和反例](../../../tools/ex030_provider/test_h2_owner.py)。只读复核不传 `--qualify`：

~~~powershell
python -X utf8 -I -S -B tools/ex030_provider/h2_owner.py --project-pve --review check-f8673a4cc19649fa92f64f0a7772faed
python -X utf8 -I -S -B tools/ex030_provider/h2_owner.py --project-pve --review check-010aa6c4b6444da89b8f47ce8ddd8e6d
python -B -m unittest discover -s tools/ex030_provider -p test_h2_owner.py -v
~~~

**正式端边界。** [批准门](../../../tools/ex030_provider/h2_live_gate.py)要求[计划、独立批准两项摘要](../../../tools/ex030_provider/h2_authority.py)分别钉住，当前均为空；不能凭本地文件、环境变量或工作槽自批。要求签发者不同于指定 Pi 操作者，核原日志、实际模型与推理级别、会话 2、输入标记、空闲与冲突、脚本来源和同批制品。正式全局 h2-external.once 与槽内 holder.once 分离，失败不重用。批准核对只验证原件与独立摘要的一致性，不能替代用户重新确认空闲。

[可见端持有者](../../../tools/ex030_provider/h2_live_owner.py)已接同名隔离槽、四输入独立副本、Qt 与读取器占用、入口交接、统一运行时和[协调回调](#ex030-h2-coordinator)。回调返回仍待两层原等待。外层再核作业、15 组共 40 个读取／动作进程、目标、三常驻进程和握手发起器，核 26 帧提供方退出、原父预算与末击到提供方退出的必要时间间隔；该间隔不能代替从控制窗关闭起算的 4100 ms 观察。外层成功也仅标记 `review_pending=True`，不签发任何动作。

**验证范围。** 文件锁和四份合成输入实测在自动清理临时目录；正式批准数据只在内存检查，回调用替身，未建立正式进程或发请求。P2 113、H2 63、文档与几何 19，共 195 项通过；既有绑定包握手、Windows 延后显示成功批和后台窗拒绝批等只读复核未改变判定。[父级审核](#ex030-h2-replay)已做离线回放和等待边界验证，还须核准现场适配和唯一批准流程；后续[外层命令入口](#ex030-h2-operator)已离线接入，默认仍拒绝。正式场前重新确认空闲，不外推性能。

<a id="ex030-h2-replay"></a>

#### H2 父级原件审核：连续回放模型与失败收尾

基线 `95507bf`，协调 Pi `01a27654-035e-72e5-9f94-8e4b8ac7c033`，本机证据 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/h2-replay/`。**本批仅离线开发，未签发计划或独立批准，未创建正式槽或启动可见候选。** [持有者](#ex030-h2-owner)结算不是审核通过；没有可供父级审核的真实 H2 全链。

**外层边界。** [只读审核入口](../../../tools/ex030_provider/review_h2.py)与执行端分开，未独立核准时在读槽之前拒绝。正式成功路径按原创建时间核授权，复核同批包、入口、四份输入、唯一消费、两层等待、作业进程及运行时管道。审核前后比较证据集合：业务槽 214 份、运行时根 10 份已消费许可、trace 256 份，另核四份 CLI 原 PNG、同批部署清单与配置。多出的许可、请求、回执或缺件均不接受；须先审核再清理可重建制品。`--failure` 仅对可核授权及原创建记录的未结算槽报告已见文件、原等待及作业自报值；缺退出不推断成功，缺痕迹也不推断没有投递。该路径固定拒绝，禁止重试。

**独立复算。** [回放器](../../../tools/ex030_provider/h2_replay.py)不执行协调循环，按原握手及 25 次请求重建唯一运行时、侧车、提供方与五窗身份。逐帧比对目录空查询、守卫、原请求及响应、两路管道 EOF 和等待、完整树、输入标记与真实 QPC。十个动作从紧邻双读重新计算参数及许可字节；四个按钮另核原窗新快照与观察时间。移动／收尾要求观察位于按下与释放之间；两次放弃只有选择结果，要求观察早于原选择，不补造按钮信号。

- [端口](../../../tools/ex030_provider/h2_port.py)保存首次复核与发出前末次守卫，后者不再覆盖前者；第 20 帧后的独立 Win32 转焦观察也随阶段保存。审核按序号回到原 Qt 输入行，对稳定区间内的中间样本一并核对。
- [原图协议](../../../tools/ex030_provider/h2_reviews.py)在就绪标记写完后再记 `image_ready`，此时必须仍在首次守卫起算的 500 ms 内。即使此前的 PNG 与请求已写完，迟到也不能接受意见。逐图核 CLI 文件、原生载荷、业务副本、请求及原 Pi 会话 `read` 结果；第 17 帧只消费一次声明，核对原框时限与后续同框拒绝。最终对照 44 条宿主事件、实际输入、异步回收、关闭后观察及持有者汇总。

**模型与失败证据。** [模型](../../../tools/ex030_provider/test_h2_replay_model.py)只借既有结构，将 451 份内存数据映射为一条虚构通道，覆盖 26 帧、15 次双读共 461 个节点、十动作、77 行输入／采样及 44 个事件。实读接口使用测试替身；取消替身即因缺独立原日志而拒绝，不生成现场意见。原 P2 的四图仅按原槽原帧只读验证，不转为 H2 回执，虚构时钟不说明耗时。建模时，业务放弃许可夹带旧主窗身份被拒；模型修正后又发现十个动作的整数帧号经 JSON 落盘变为字符串，按两种键序比较会误拒正常记录（`serialized.log`）。改为先按字符串帧号规范化再逐项比较，测试强制经过序列化和读回。

[反例](../../../tools/ex030_provider/test_h2_replay.py)逐个删除 26 帧的响应，另覆盖进程与阶段换代、旧索引、错误流、焦点漂移、原图替换、意见错序、重复实读、原框换代、500 ms 边界、按下／释放错序及改写结果。等待替身在 1500 秒边界分别返回超时与迟到的 0，原结果各自保留且均不认可；不代表真实卡死进程已完成收尾。历史无窗出生时间反例只读保留退出 8，不补上不存在的正式持有者回执。

~~~powershell
python -B -m unittest discover -s tools/ex030_provider -p test_h2_replay.py -v
~~~

本批新增 14 项，P2 113、H2 77、文档及几何 19，合计 209 项通过；`replay.log`、`regression.log`。保留失败记录，清理两份被覆盖的中间成功日志，删除及净减 1,941 字节，无新增归档。**进展**：[唯一操作者与外层](#ex030-h2-operator)已接实读接口，三层等待只在无窗端联测。完整批准到退出的真实正例未运行。仍须在现场批开始前重新确认空闲。

<a id="ex030-h2-operator"></a>

#### H2 唯一操作者：正式外层接线与 Windows 无窗三层原等待

基线 `cd06466`，协调 Pi `01a27654-035e-72e5-9f94-8e4b8ac7c033`，证据 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/h2-operator/`。**只运行无窗端 entry-check.exe。正式计划、独立批准和全局消费文件均未生成；没有新的桌面读图或投递。**

**移交与原等待。** [外层移交](../../../tools/ex030_provider/h2_operator_chain.py)给每槽独占的等待者，原启动命令只等到交接就绪，给同一 Pi 留出实际读图时间。之后等待者保留外层的原 Popen；外层持有直接持有者，后者持有宿主。各级核对原父管道、继承查询／同步句柄、映像、出生时间、原创建记录与独占回执。外层等待落盘后再同目录改名发布结束标记。三层等待不包括等待者自身，不能把就绪或 PID 消失当成它的退出码。

[核验程序](../../../tools/ex030_provider/h2_operator_probe.py)命令固定走 check 槽与无窗链接端，不读取窗口。两次均从首次移交前的原起点计时，独立 10 秒准备、20 秒总限，仅用于本次无窗协议验证。

| 原槽 | 等待者 → 外层 → 持有者 → 无窗目标 | 目标／持有者／外层原等待 | 到外层等待结束 |
|---|---|---|---|
| `check-4f5ef09d23ee4582bd2a6972c3803445` | 8204 → 13768 → 19716 → 10428 | 0/0/0 | 869.3989 ms |
| `check-745abfb19c854979a99f382da454c988` | 12092 → 18792 → 14408 → 10020 | 8/8/8 | 926.4984 ms |

第二槽只改变目标交接中的出生时间，入口拒绝且没有消费文件。两槽各见两对作业通知，附属控制台原等待 0，零强退、零作业残留。20／19 份原件集合摘要 `f863d786…`、`4b8a0b60…`，完整值及拒绝用例见[接口测试](../../../tools/ex030_provider/test_h2_operator.py)。不以无窗耗时估计真实桌面的 500 ms 预算。

**正式端。** [操作者入口](../../../tools/ex030_provider/h2_operator.py)不签发计划、不自行判断图片。`preflight` 只核制品、运行依赖、冲突和既有无目标资格，不采集输入标记或占槽。`start` 仅在双摘要独立核准后允许一次，交接后等第 16 帧。`wait` 只能等未交付的指定原图。操作者按返回路径直接 read，逐图据实提交 `ack`；前三次自动等待下一请求，末次及 `end` 只核原等待，仍须[父级独立审核](#ex030-h2-replay)。watch 与 outer 是管道内部角色，不能人工补启。

- [批准检查](../../../tools/ex030_provider/h2_live_gate.py)把签发方与原操作者分开。独立批准中的 confirmation 绑定签发会话原日志、字节偏移、长度、行摘要、消息 ID 和原起点墙钟。准备时核用户原话明确确认桌面空闲、确认后没有新用户指令、QPC 与墙钟一致。仅说“继续”、助手转述、旧确认和操作者自批均不足。准备阶段与操作者每次续办均核实际模型及原日志；后续意见只复核原移交曾在准备期内，不因此重开或重置 300／1080／1500 秒期限。
- [实读协议](../../../tools/ex030_provider/h2_reviews.py)要求 16→18→21→24。完整就绪标记和提示行都出现后才交图，核请求、原生 PNG、声明、RPC 和同窗快照；交付与提交尝试分别独占。实际 read 的开始与完成须落在两者之间，另核意见和原日志载荷。错误意见、缺证或超期不能重交，持有者也检查拒绝标记。新增 18 份外层证据须在父级审核前后保持一致。失败审核保留缺等待与非零码，不能重发。

**范围。** 正式四图接口仅以隔离目录、模型时钟和提交替身联测；旧 P2 的读图载荷只按原请求验证。首轮重复创建测试先命中了真实过期拒绝（`first.log`），改在独立临时目录分别测过期和同名拒绝，未改冻结证据。`final.log` 11 项；`regression.log` P2 113、H2 88、文档及几何 19，共 220 项通过。两份冗余中间成功日志删除及净减 1,669 字节，无新增归档。只读预检和复核：

~~~powershell
python -X utf8 -I -S -B tools/ex030_provider/h2_operator.py preflight --project-pve
python -X utf8 -I -S -B tools/ex030_provider/h2_operator_probe.py --project-pve review --run check-4f5ef09d23ee4582bd2a6972c3803445
python -X utf8 -I -S -B tools/ex030_provider/h2_operator_probe.py --project-pve review --run check-745abfb19c854979a99f382da454c988
python -B -m unittest discover -s tools/ex030_provider -p test_h2_operator.py -v
~~~

**后续**：[冻结与资格复核](#ex030-h2-readiness)已接入。预检摘要随工作树字节变化，不能直接沿用。正式可见 H2 仍须当批重新确认空闲；当前无批准，不运行。

<a id="ex030-h2-readiness"></a>

#### H2 同批冻结、真实 Pi 离线资格和独立签发方复核

基线 `8832dca`，协调 Pi `01a27654-035e-72e5-9f94-8e4b8ac7c033`。证据 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/h2-readiness/`。**本批只核材料和工具链，不是可见 H2。** 未签发计划、批准或消费现场机会，未读取桌面、启动候选或复用旧现场意见。

**两份不同的冻结材料。** [冻结工具](../../../tools/ex030_provider/h2_readiness.py)的 freeze 先以 Windows 只读共享方式占用 124 份脚本，再调用原预检核对 301 项运行时制品、入口、候选、四份合成输入及既有无目标握手。脚本清单含 78 份提供方、37 份客户端、4 份审核脚本、5 份本地依赖（补入 fixture 与 baseline）。按绝对路径和原字节计算，不能对换行做归一化。仅独占新建内容寻址清单；同名只核原件，损坏不覆写。清单不含时钟、槽、正式批准或投递能力。

- 首版 `d6d6066d…`、`freeze.log` 仅核资格前缀。此后增加命令成功原回执要求，首版不能代替新版。
- 新版 `cohort-b063877db3b42ce46cc5508ac6c5038a182e0c83ba9444669a78397047020bd7.json`，来源 `8758283df41c01f3d1439ee6caa041ef08f7874c0ef0f7139ce8692011900534`，`receipt-freeze.log`。来源包括核验器自身，但不递归包含只存两项独立摘要的 h2_authority.py。现场等待者须在交接就绪前另占用该文件及计划、批准、清单和来源，持续到外层原等待结束。Pi 日志允许继续追加。

**真实 Pi 工具证据。** 独立 Pi `01a279db-6836-774f-8daa-890500ca5365`，`cyxbmw/gpt-6.2-sol/high`。新建 300×160 蓝黄红色块图（非截图），仅一次直接 read，原工具回执 `c17479dc`。复核 29,379 字节原日志前缀、调用模型与强度、PNG 载荷和原文件 SHA-256 `5ea3d604…` 均一致。工具行间隔 70 ms，**不是桌面采集或整步时间**。初次收集脚本的管道接反，`palette.log` 只有脚本文本、退出 120；`proof.log` 是修正后的原日志只读复核，没有再读一次图。

同一 Pi 两版分别执行一次只读 qualify。新批前缀 38,648 字节、摘要 `62c2be12…`，紧邻成功工具行 `2c18e0c0`。父级核对最后一条原命令、工具调用 ID、父行、原 JSON、日志摘要和同批清单，并以工具结束时刻测试资格截止边界，`qualified.log`。该会话已结束，不指定为正式操作者。

**正式审批约束，只验证模型。** [前置门](../../../tools/ex030_provider/h2_live_gate.py)不会生成计划或批准。原操作者应在原起点前完成资格，独立批准须绑定返回的 readiness（清单摘要和原日志前缀长度、摘要）。全程核实际助手记录、模型和推理变化，短暂换模型再切回也拒绝。正式操作者与独立签发者必须是不同会话，且用户须重新确认空闲。两份规范原件分别经独立核准后，只有签发会话可做 inspect；它不签发、不设摘要、不入场。资格和签发核对都要求单独的原生 bash 调用，命令按工具里的 COMMAND 加对应参数原样匹配，不支持包装、拼接或代交。

正式入场、续办及父级回放还要从用户确认后首 4 MiB 原日志复核本槽唯一 inspect 成功回执，与计划、批准、清单、两方会话和时钟交叉比对。核对完成必须不晚于原启动且在 300 秒准备期限内。提供一份打印结果、本地文件或空闲确认不能替代独立批准。上述是对已有审批的核验，不是数字签名或独立审批来源本身。

[专项测试](../../../tools/ex030_provider/test_h2_readiness.py) 14 项，包括真实色图与资格原件、隔离文件占用、错序、换代、核对超期、错批及自批拒绝。`final.log`、`regression.log`：P2 113、H2 102、文档与几何 19，共 234 项通过。清理三份已覆盖或完全重复的中间成功日志，删除及净减 2,441 字节，无新增归档。只读复核：

~~~powershell
python -X utf8 -I -S -B tools/ex030_provider/h2_readiness.py --project-pve verify
python -B -m unittest discover -s tools/ex030_provider -p test_h2_readiness.py -v
~~~

**后续**：[无窗异常收尾](#ex030-h2-faults)已实测断管、超时、迟退与缺失原等待，不代替正式验收。可见批仍缺独立正式批准、当批操作者与空闲确认。首图 500 ms 余量风险未消除。

<a id="ex030-h2-faults"></a>

#### H2 无窗异常收尾：两级管道、原等待缺失与三层同时超时

基线 `a2c3138`，协调 Pi `01a27654-035e-72e5-9f94-8e4b8ac7c033`。证据 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/h2-faults/`。**Windows 真实进程，目标仅为限时 Python 试验脚本。** 没有运行正式宿主、运行时、窗口、读图或动作。测试文件不在现场来源集合内；124 份脚本、301 项运行时制品与 `b063877d…` 冻结清单复核一致。

[故障试验](../../../tools/ex030_provider/test_h2_faults.py)沿用原 [create、管道接收及原等待](../../../tools/ex030_provider/h2_ownership.py)、[持有者、独占和作业观察](../../../tools/ex030_provider/h2_owner.py)与[失败审核](../../../tools/ex030_provider/review_h2.py)。每次新建独立 fault 槽，记录原 Popen、句柄、出生时间、原父管道、时间和退出码，不按 PID 补开。第一组从同一起点起算，目标／持有者／外层试验限时 3／12／15 秒，为核实超时后的自然退出另留观察时间，绝不换算或放宽正式的 1500 秒总限。以下均为**被拒绝的现场结果**，上级 51～58 为试验拒绝码，不是 Qt、系统或正式外层退出码。

| 试验及原槽 | 目标／持有者／外层原等待 | 实测与结论 |
|---|---|---|
| 写方中止 `fault-833afc626a7b450fa0f168ad0f7d285c` | 41/51/51 | 在父级发送回调抛出异常，真实写端关闭。目标读到空交接，未接受入口。 |
| 读方关闭 `fault-44ef25d7276e42f792199c75942a5395` | 42/52/52 | 存活目标关闭自身 stdin；缓冲写入未证明交付。实际在 create 的 `proc.stdin.close()` 抛出 OSError 22，未进入发送后回调。 |
| 目标超时 `fault-686b9f9396354609bf940937c21154dc` | 未知/53/53 | 3013.1326 ms 超时。原作业仍有目标及已核身份的系统控制台，原记录 remaining=2。独立保留原句柄至 4037.0611 ms 核清二者退出，不能补填原等待。 |
| 迟到零码 `fault-b111124bb6994e92a9c06c0e71d56432` | 0/54/54 | 目标和发送后回调都延迟至截止后；3600.7922 ms 才取得 0，late=true，严格拒绝。 |
| 错误流 `fault-f5870db0748b4655b2a4df5936a17d2d` | 0/55/55 | 881.4011 ms 原等待 0，故意写入的 stderr 在合并日志中保留，成功核验拒绝。 |
| 持有者交接截短 `fault-6c9a530f3019458cb54eed807214a727` | 未创建/56/56 | 少末字节仍能读至 EOF，原字节不等即拒绝；无持有者消费、目标或作业结算。 |
| 等待写入失败 `fault-8f3068780d11418caef783dda01624e0` | 未创建/未知/57 | 同样截短，并用空目录占用 holder-exit.json，独占创建实际失败 EACCES 13。即使外层另见 56，也不当作等待文件；父级拒绝非普通文件。 |

**首个读端关闭槽未命中，保留失败。** `fault-bfe86d3025cb4ecb9b78a3dda0147da2`（`3410f0a`）原等待 42/1/1，作业无残留。最初只预期 BrokenPipeError，未记录实际异常号，不能根据后续试验补判。本机匿名管道对照在缓冲关闭处得到 OSError 22；新版在新槽留存异常类型、号码、原函数、语句与发送状态，不能将一般的参数错误直接解释为断管。旧版其余四个有效反例只按各自原槽及脚本摘要回放。

**[三层共用截止](../../../tools/ex030_provider/test_h2_joint_wait.py)。** 槽 `fault-a825bc51f7b147c58502716a78037ebf`，原创建链 10580 → 11972 → 9588 → 17584。三层 create 均用同一 3 秒截止。目标、持有者、外层分别在 3004.3907、3004.3852、3004.3860 ms 记为超时，三个原等待全是未知，不能按内外返回顺序推断退出。超时时仍有两个作业子进程，完成端口当时只有创建通知。**仅试验代码**在原等待已落盘后继续持有同一对象和原句柄，4033.1072、4078.2384、4107.5015 ms 分别见证 0/53/58。另核控制台退出 0、最终作业仅剩持有者。迟退不追认、不重试，不能把清理结果当作截止时已排空。

**验证范围。** 各已创建目标在途时均保存一次真实缺等待的失败报告；目标、持有者等待及残留均未知。没有触发强退，不证明永久挂死或正式宿主异常退出时必然能自然清理。独立试验不向正式流程追加超时后的等待。未建作业的两个早拒绝槽不报零残留。现场成功仍须按其独立时限核原件。

[只读回归](../../../tools/ex030_provider/test_h2_fault_replay.py)固定九槽集合摘要和原判据，含篡改等待、残留、进程身份、异常及错误流的拒绝核对。`cases.log`、`pipe.log`、`joint.log`、`final.log`、`regression.log`；8 项新增回归，P2 113、H2 110、文档与几何 19，共 242 项通过。删除被最终结果覆盖的成功日志 691 字节，无新增归档，净减 691 字节。只读复核（不加新建试验选项）：

~~~powershell
python -B -m unittest discover -s tools/ex030_provider -p test_h2_fault_replay.py -v
python -X utf8 -I -S -B tools/ex030_provider/test_h2_joint_wait.py --project-pve --review fault-a825bc51f7b147c58502716a78037ebf
python -X utf8 -I -S -B tools/ex030_provider/h2_readiness.py --project-pve verify
~~~

<a id="ex030-h2-image-budget"></a>

#### H2 首图时限：历史关键路径、离线汇合后成本与纯内存预热对照

基线 `f3f8984`，协调 Pi `01a27654-035e-72e5-9f94-8e4b8ac7c033`，证据 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/h2-image-budget/`。**结论：先验证提供方的纯内存预热候选，不改 500 ms 限制。** 本轮没有读桌面、发动作、签发计划或运行可见 H2；没有改写既有运行时。以下三种时钟不可拼成现场耗时。

**1. [原槽复算](../../../tools/ex030_provider/test_h2_image_clock.py)。** 四个 P2 槽共七帧，核对原进程、双路原流、CLI 与侧车、目录空查询、目标窗口、快照、PNG 及已存在的发布记录。时间单位 ms，均从首次守卫前起算。两路并行，独立读取器都先完成，不加到 CLI 耗时上。冷批 505.1000 是原等待而非完成，预热批 501.7840 是核验，读数优化批 445.8260 是请求起点而非发布完成。三次旧失败均不追认。

[延后首次显示成功批](#ex030-p2-late)的首图：

| 时段 | 本段 ms | 累计 ms |
|---|---:|---:|
| 首次守卫前至 CLI 发布 | 3.5428 | 3.5428 |
| 至运行时收到 RPC（含两项目录空查询） | 26.3281 | 29.8709 |
| 至提供方发出 | 5.0744 | 34.9453 |
| 提供方往返 | 378.0167 | 412.9620 |
| 至 CLI 首字节 | 6.5408 | 419.5028 |
| 首字节至 stdout EOF | 65.5428 | 485.0456 |
| 两管道、原等待全部完成并汇合 | 1.0788 | 486.1244 |
| 双路核验 | 6.9594 | 493.0838 |
| 最终守卫、原图和请求写完 | 3.5896 | 496.6734 |

独立读取器在 113.1548 ms 完成。首图比同框次图多 247.7597 ms，其中提供方差 234.0892 ms；首图提供方占总时间 76.1%。两个有七点时钟的首图中，读数优化批与延后批从截图调用前到快照验证前分别 59.7062 和 100.5973 ms，包含线程和矩形重核、采集、编码及快照组装，不能单独归因于 PNG 或渲染。见[计时点](../../../tools/ex030_provider/transition_build.py)。P2 在写完请求后记 image_published，之后才写就绪标记；[H2](../../../tools/ex030_provider/h2_reviews.py)另核 image_ready。不能把 P2 的 3.3266 ms 直接视作 H2 的可用余量。

**2. [第 16 帧离线探针](../../../tools/ex030_provider/test_h2_image_tail.py)。** 先回放模型第 1～15 帧。临时目录内以虚构时钟和进程、既有 PNG 字节、模拟双路返回与焦点观测，走 Stage.sample、两次业务及输入前缀核验、真实原件读取、双树比对、末次守卫和 Reviews.ask。只在汇合后量实际 10 MHz QPC 差值，到就绪标记写完为止。提示截留在内存，首次等待前停止，无意见或续行。没有计入真实进程、管道存活、输入桌面、前景、原线程和窗口查询，也没有覆盖长时累积的 Qt 脉冲规模。

40 份样本 `measurement.json`（`cc3564e0…`）中位数 7.34955 ms、最近秩 P95 11.4294、最大 12.5676。就绪标记阶段中位数 0.2949，最大 1.0160。对照旧汇合后剩余 13.8756 ms，最慢样本差额仅 1.3080 ms，**不代表现场可通过**。模拟请求写完恰达 500 ms、标记写完恰达 500 ms、标记写失败和 PNG 不匹配，均保留当时已有的原流、等待和阶段时钟，不出现读图提示。标记写完才超时的反例中，文件确实存在，故不能只凭其存在交图。

**3. [纯内存](../../../tools/ex030_provider/test_h2_image_memory.py)与[提供方启动环境](../../../tools/ex030_provider/test_h2_image_provider.py)对照。** 三组各 12 个独立 Windows PowerShell 进程，每组按原、预热、预热、原顺序交替三轮。不含真实窗口参数、UIA 读取、抓图或许可。两臂均保留既有 8×8 初始化；额外预热只用空请求字段、383×158 合成位图和合成按钮对象。后两组为临时脚本，握手前预热，唯一无目标握手 EOF 后测量；握手响应去除行尾与绑定包历史回执相同，动作与截图能力关闭。最后一组两臂先走移动阶段的三条 Where-Object 筛选，避免把通用筛选首次开销都计入收益。

| 样本组 | 原中位 ms | 预热后中位 ms | 预热臂准备片段中位 ms |
|---|---:|---:|---:|
| memory.json，独立纯函数 | 25.50455 | 1.71630 | 24.45980 |
| provider.json，握手环境 | 20.65480 | 1.92395 | 24.44385 |
| prior.json，另含前序筛选 | 15.08385 | 1.92250 | 23.26550 |

末组请求字段处理 5.80525→0.25835 ms、合成 PNG 编码 1.30505→1.22740 ms、按钮筛选 7.97135→0.43520 ms（各自中位数不可相加）。优先验证请求字段与筛选的同函数预热，不应为编码改变格式、尺寸或内容。**13.16135 ms 是模型中位数差，不是现场节省值**；运行时实际 Assert-FinishSnap 仍为原实现，尚未共享试验筛选函数。后续[独立预热候选](#ex030-h2-warm)已做筛选等价对照及无目标握手，未替换现有绑定包。

[专项回归](../../../tools/ex030_provider/test_h2_image_budget.py) 10 项，P2 113、H2 120、文档与几何 19，共 252 项通过。`final.log`、`regression.log`。无遗留临时槽或试验进程；删除已被最终日志覆盖的中间成功日志，净减 847 字节，无新增归档。只读历史与冻结数据复核、临时模型拒绝测试：

~~~powershell
python -X utf8 -I -S -B tools/ex030_provider/test_h2_image_clock.py
python -B -m unittest discover -s tools/ex030_provider -p test_h2_image_budget.py -v
python -X utf8 -I -S -B tools/ex030_provider/h2_readiness.py --project-pve verify
~~~

<a id="ex030-h2-warm"></a>

#### H2 独立预热候选：共享筛选、内容版本复算与无目标握手

接续基线 `5b3b46c`，协调 Pi `01a27654-035e-72e5-9f94-8e4b8ac7c033`，沿用中断会话 `01a27a5c-28c2-72fe-984b-4ef0d5d3dd14` 留下的预热模板。证据 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/h2-warm/`。**仅无目标资格，不是现场包切换或可见 H2 验收。** 该阶段仍绑定原包，原 124 项来源和冻结清单未变；后续[跨端绑定](#ex030-h2-warm-binding)已改用预热包。

**实现。** [独立构建器](../../../tools/ex030_provider/test_h2_warm_build.py)从原绑定包的已核字节提取两条筛选谓词、唯一性与运行标识检查，嵌入[预热模板](../../../tools/ex030_provider/test-h2-warm.ps1)。[首图时限对照](#ex030-h2-image-budget)中编码收益小，保留原 PNG 初始化；仅在首次握手前增加空请求解析、合成按钮筛选和返回对象引用自检。正式路径的 Assert-FinishSnap 对本次快照调用同一函数，不存按钮、窗口或树索引。放弃后焦点允许变化的条件、控制窗分支、前后守卫、七点时钟、原图完整性、26 帧、500 ms 与总限均不改变。移除预热段并还原两处引用后须逐字节等于原脚本。

**构建与首次拒绝。** 独立目录 `build/pve30/h2-warm/`，清单 `35d196ecdaa146458764bf78a459ae58274f7293674e5062d18ad5e914a70531`，提供方脚本 235828 字节，SHA-256 `4fa0f160c277de2426005296e0e21053bfe21bcf43f96ebf99feb2ced7cb0135`。初次打包成功后，核验仅预期两个差异，实际四个，故拒绝并保存 `build.log`。没有覆盖或重建产物。对同一份字节核明后再验证（`verify.log`）：

- 301 项运行时制品中，297 项完全相同。computer-sidecar.js 和 orcad-server.js 各只替换一处提供方摘要；orcad.js 仅替换一处 orcad-server.js 摘要。另核 Node、原生计时器、入口、目标、两个读取器、帧表和 TypeScript 输入，仅 pipe-policy.ts 变更脚本摘要。
- .version 并非固定版本。按上游 computeOrcadFullVersion 的 win32-x64 资源顺序（含移动资源，最后追加 agent-browser）核 298 项，`order.json` 摘要 `b0312540…`。原算法及独立逐文件 SHA-256 均得 `0.1.0+419934b49527` → `0.1.0+16411b645b4c`。未进入该版本算法的两个可选工作脚本仍按整包清单比对，不能忽略。

**等价边界。** [PowerShell 对照](../../../tools/ex030_provider/test-h2-warm-equivalence.ps1)把两版快照断言放在同一纯对象环境。10 组字段解析前后一致；6 个正常、逆序、退场、焦点变化与控制窗样本通过，25 个缺失、重复、禁用、同运行标识、错误焦点、截断或图像异常等样本拒绝。逐项比对原因、后验桩顺序与根标识；真实 Win32、UIA 和控制窗检查不在这组测量内。破坏预热任一自检均在就绪前失败。另测无目标模式的越权读请求、重复握手、夹带目标和不完整环境均拒绝。

**唯一的整包资格握手。** 槽 `ex030-1bf23118a47e48318c3563c1d178a562`，`probe.once` 已消费。Windows 会话 2、非提权，只有一次空参握手，原生响应与已核能力基准相同。17 对作业事件，CLI、运行时、提供方、侧车原等待均 0，零强退、零残留。原始 `read.json` 摘要 `d3e43f88…`，10 份 trace 集合摘要 `d964a70d…`。不启动 H2 宿主、不发送窗口读取或动作。

**[纯内存计时](../../../tools/ex030_provider/test_h2_warm_cost.py)。** 两版临时计时脚本各 8 个独立 PowerShell 进程，按原／新／新／原交替四轮。唯一无目标握手 EOF 后先模拟第 15 帧对象筛选，再测空请求与放弃框合成对象。原版抽取相同谓词独立测量，新版直接调共享函数；不包含窗口、进程检查、树读取、PNG 编码或 CLI。`timings.json`（`464af11c…`）中位数如下，各列独立取值：

| 阶段（ms） | 原绑定版 | 独立候选 |
|---|---:|---:|
| 握手前测量段（原版仅计时开销） | 0.32390 | 55.52745 |
| 请求字段 | 5.58085 | 0.09645 |
| 选择两按钮 | 7.82095 | 0.32695 |
| 字段与筛选合计 | 13.41615 | 0.43785 |

把部分首调移到准备期，准备段多 55.20355 ms；关键段的 12.97830 ms 中位数差不能直接从历史首图扣除，也不证明端到端加速。正式接入前仍需离线核批准、协调、持有和审核端对新包的一致绑定、拒绝跨批复用，并另核新批来源与操作者。原批准为空，现场前须重新确认空闲。

[回归](../../../tools/ex030_provider/test_h2_warm.py)新增 8 项；P2 113、H2 128、文档与几何 19，共 260 项通过。`final.log`、`regression.log`。核进程、路径、链接、文件集和完整摘要后删资格槽 302 个重复件 173351984 字节及被覆盖的中间成功日志 466 字节，无新增归档，清理净减 173352450 字节；独立候选保留约 167 MiB。见上级 `cleanup-h2-warm-hello.json`。清理后只读复核：

~~~powershell
python -X utf8 -I -S -B tools/ex030_provider/test_h2_warm_build.py --project-pve verify
python -X utf8 -I -S -B tools/ex030_provider/test_h2_warm_build.py --project-pve review
python -B -m unittest discover -s tools/ex030_provider -p test_h2_warm.py -v
~~~

<a id="ex030-h2-warm-binding"></a>

#### H2 预热包跨端绑定和冻结（离线）

基线 `3fb80b9`，协调 Pi `01a27654-035e-72e5-9f94-8e4b8ac7c033`，证据 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/h2-warm-binding/`。**现行验证链只接受预热包；旧包仍为构建对照和历史回放依据。没有启动正式宿主、建立现场槽、重新握手或签发批准。**

**为何不能按能力回执选包。** 两版资格握手的原始响应相同，摘要均为 `f194cecc…`，汇总也都是 301 项制品、17 对作业事件、零残留、不可投递。[只读核验模块](../../../tools/ex030_provider/h2_warm.py)从原构建器分离，未引入测试驱动；固定以下五项，拒绝缺项、额外字段及跨批。构建器只保留构建、核验和已消费握手的复核入口。

| 依据 | 当前值 |
|---|---|
| 运行时清单 | `35d196ecdaa146458764bf78a459ae58274f7293674e5062d18ad5e914a70531` |
| 提供方脚本 | `4fa0f160c277de2426005296e0e21053bfe21bcf43f96ebf99feb2ced7cb0135` |
| 无目标资格槽 | `ex030-1bf23118a47e48318c3563c1d178a562` |
| 原始 read.json | `d3e43f88db2a3e862a98d18ac665d6146d253f74289a0fae6465daa2a0907a45` |
| 10 份 trace 文件集合 | `d964a70d5429822491b0911eb1026aee36f80a6b48dde466e8171f9da2d983bb` |

1. [预检](../../../tools/ex030_provider/h2_operator.py)与[冻结](../../../tools/ex030_provider/h2_readiness.py)同时核资格返回的绑定和来源。新清单 `h2-readiness/cohort-e15febe097c46a95d9aecde2f4405de9b4029b183d2b9faa67e68938ac59b301.json`，来源 `790fd1963b7af0d6c7b9be50589c1f17c386cbe2d4e09f1bb445c395db9965ff`，见 `freeze.log`。126 项包括只读核验器、预热 PowerShell 模板原始字节，排除测试 Python 和单独占用的批准摘要文件。旧 `b063877d…` 的 124 项中 116 项未变，8 项由 `737946f` 按 Git 工作树过滤后逐项匹配原摘要。旧资格回执仅能按原批回放。
2. [计划门](../../../tools/ex030_provider/h2_live_gate.py)校验计划的 runtime，独立批准通过同批清单关联五项。核验通过后将绑定纳入父子原请求摘要、全局独占、路由及持有者记录；不接受命令行或环境选包。签发复核和等待者在移交前只读占用本包及其资格材料 322 份（301 项制品、10 份原帧、清单、输入、脚本、计时器、Node、版本顺序、握手消费及原资格槽 4 份），不把整包扫描放进 500 ms 动作时限。
3. [持有者](../../../tools/ex030_provider/h2_live_owner.py)先核绑定及全清单，再复制到隔离目录并补占用 orcad.js。[协调器](../../../tools/ex030_provider/h2_coordinator.py)、操作者续办、结算、[独立审核](../../../tools/ex030_provider/review_h2.py)按各自原件复核，新包能力基准来自新槽。实际制品仍核整包、原始脚本、启动配置及原进程。未改包内 Node 与 PowerShell 的交接协议；它们核原计划摘要和入口，不独立推导包清单。原计划与独立批准两项摘要均为空。

**实测边界与失败。** 实际占用原件并用持有者复制函数生成一份 `model-h2-…` 目录，未执行其中程序。审核的进程身份、就绪与诊断记录仅在内存模拟。首次命令重定向位置错误，Python 语法拒绝，未复制；随后首次副本审核因传入管道名首部少一个反斜杠被拒（`copy.log`）。核实命令传参后只修夹具，用同一副本重核 306 份文件和启动配置通过（`copy-review.log`、`model-copy.json`）。不代表真实管道或现场审核成功。核对活动进程、引用、路径、链接、集合和摘要后删除临时副本 174072063 字节及已被覆盖的中间成功日志 1068 字节，无新增归档，清理净减 174073131 字节。无临时副本、试验进程残留。

**回归。** [跨批专项](../../../tools/ex030_provider/test_h2_warm_binding.py)、资格及故障新增共 13 项，覆盖旧包摘要重新组合、旧资格、混合脚本和 JS、错误控制记录、正式入口默认关闭及包内 CLI 第 1～27 帧非法命令。8 个旧故障槽仅回放时逐槽按原请求完整摘要核对，联合超时另钉住外层原件；不接受旧请求执行，未确认的第一次断管仍拒绝。P2 113、H2 141、文档几何 19，共 273 项通过；见 `checks.log`、`regression.log`。后续[新批独立 Pi 资格与准备期交接](#ex030-h2-warm-qualification)已完成离线核验；仍需独立的正式批准来源、签发回执、当批空闲确认及唯一一次可见验收。只读复核及无目标测试：

~~~powershell
python -X utf8 -I -S -B tools/ex030_provider/h2_readiness.py --project-pve verify
python -X utf8 -I -S -B tools/ex030_provider/test_h2_warm_build.py --project-pve review
python -X utf8 -I -S -B tools/ex030_provider/h2_runtime.py --project-pve --review
python -B -m unittest discover -s tools/ex030_provider -p test_h2_warm_binding.py -v
~~~

<a id="ex030-h2-warm-qualification"></a>

#### H2 预热批：独立 Pi 资格与准备期跨进程交接

基线 `53ec18f`，协调 Pi `01a27654-035e-72e5-9f94-8e4b8ac7c033`，证据 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/h2-warm-qualification/`。复用[跨端绑定](#ex030-h2-warm-binding)的预热包 `35d196ec…`、冻结清单 `e15febe0…`、126 份来源 `790fd196…`。**仅证明真实资格回执可核对、准备材料可由两个无窗进程共享读取，不能充当现场批准或正式验收。**

**真实 Pi 回执。** 独立会话 `01a27ac0-a52c-769d-ab44-2d433cbf6dc2`，父级按原 JSONL 复核实际模型 `cyxbmw/gpt-6.2-sol`、high、回复及会话连续性。只执行环境检查、一次单独原生 bash 资格命令和一次直接 read；无目标或桌面操作。首次准备测试图的命令含空字节，在工具调用前被拒；改用 bytes(1) 生成每行过滤标记，未重复调用资格或读图。

- `qualify` 原调用行 `40a889c3`，紧邻成功回执 `c257722b`，间隔 3873 ms。调用时日志前缀 40207 字节，SHA-256 `76ae17101830e1b4ad97bfd3180f122a17f36f4765b029670364caaa7bb8e3a7`。核对作用域、操作者、路径、前缀、同批清单及不可投递标志。回执时间 `1797355790282000000` ns 作为资格独立校验的最早合法上界，提前 1 ns 拒绝，不是现场时钟。
- `sample.png` 是本轮独立生成的 360×240 色图（2186 字节），摘要 `0c6df89c5504b7e9ecb19b8c5662c77c26e6a7daa7e4bc52503628321c56625b`。从上到下、同排从左至右判为橙圆、蓝方、绿方、红圆，与生成内容相符。原 read 回执 `c4a4ad66` 与 PNG 原字节一致，调用至返回 62 ms；资格返回至最终文字答复 15649 ms。固定至答复为止的原日志前缀 46641 字节，摘要 `7f279b494b509639119248eb9de5eae5d184bf11fa35b240a6eddea3edd52d63`，见 `history.log`。这些时间不是现场读图、发动作或首图发布用时。

**Windows 无窗实测。** [交接试验](../../../tools/ex030_provider/test_h2_warm_prepare.py)只允许本脚本的固定 Python 接收端，使用既有 create、receive_parent、parent_identity、verify_wait。两组父级均持续只读占用当前冻结清单、126 项来源和 322 份运行时及资格材料至原等待结束。接收端核原管道、继承句柄、用户、会话、出生时间、请求及 Pi 资格。各用独立 30 秒试验截止，均从父级准备起算；下表是累计毫秒，不可相加。

| 交接原件 | 父→子 | 父级占用完成 | 原等待完成 | 判定 |
|---|---|---:|---:|---|
| prepare-current | 12972→13820 | 3096.1998 | 6448.8583 | 0，新批通过；接收端同时只读占用并复核整包 |
| prepare-previous | 19228→10988 | 3055.1380 | 3377.2278 | 19，旧回执按原批有效，但在复核新包前因“脚本、清单或制品批次变化”拒绝 |

每组保留 7 份原件，集合摘要分别 `a731bbd8adedc980bff89b43cd098732f3726987d9beca7d64af8e932a21ee48`、`382e994fefc7a65e92c129358e2beeccc18199526b2d0d1aa1edc377d7985f0f`。试验没有启动正式等待者、宿主或运行时，未传递任何独立批准；单层等待不替代现场三层等待。`current.log`、`previous.log`。只读复核，不使用已消费的 exercise：

~~~powershell
python -X utf8 -I -S -B tools/ex030_provider/test_h2_warm_prepare.py --project-pve --review current
python -X utf8 -I -S -B tools/ex030_provider/test_h2_warm_prepare.py --project-pve --review previous
python -B -m unittest discover -s tools/ex030_provider -p test_h2_prepare_replay.py -v
python -X utf8 -I -S -B tools/ex030_provider/h2_readiness.py --project-pve verify
~~~

**准备边界与剩余条件。** [日志、交接与拒绝回归](../../../tools/ex030_provider/test_h2_prepare_replay.py) 7 项，加上[隔离模型](../../../tools/ex030_provider/test_h2_readiness.py) 3 项。后者仅以内存计划和批准、临时日志、整包占用替身核实等待者的后验顺序：原准备截止前一刻可通过，恰达 300 秒、占用期间新增用户指令或跨批均拒绝。不是实际签发或 300 秒现场验证。P2 113、H2 151、文档及几何 19，共 283 项通过（`checks.log`、`regression.log`）。无试验进程残留，清理已合并中间成功日志 830 字节，归档 0，净减 830 字节。

此段是旧预热批次，后续用户已准独立 Pi 审核签发，参见[新包预审](#h2-renew)。旧离线 Pi 已结束，不能指定为正式在用操作者。当时两项批准为空，全局机会未消费。已核 [h2_authority.py](../../../tools/ex030_provider/h2_authority.py) 只保存外部核准摘要，仓库没有为本批指定签发会话；无目标资格、预检与 inspect 都不是签发接口。须先由用户明确独立批准来源及签发会话，指定持续在线的唯一操作者核当批资格；待准备条件齐全再由签发会话取得当批用户空闲确认、核准计划和独立批准原件、单独完成 inspect。不得将旧确认、本次测试图、离线资格或本机清单当作启动许可。

<a id="ex030-p2-finish"></a>

### P2 外部“正常收尾”：Windows 独立控制窗两图两击通过

**校准问题。** [上一项](#ex030-p2-continuation)由探针在首框退出后自动调用主窗关闭，不能证明用户点击“正常收尾”会使主窗进入退场流程。旧诊断宿主的入口在另一个无所有者的顶层控制窗，而 [产品关闭逻辑](../../../src/ui/MainWindow.cpp)仅在主窗接受关闭时检查未保存更改。按钮不属于发行版，不给产品主窗新增诊断入口。

[独立夹具](../../../tools/ex030_provider/DiscardProbe.cpp)只载入一份合成 A，内部准备已移动 (20,15) mil、修订 3、已修改、可撤销且不可重做的工作副本。显示主窗和[控制窗](../../../tools/ex030_provider/FinishControl.h)，不调用置前或强制转焦。仅验证已就绪入口及之后的因果链；不产生业务放弃框、不做续行、异步 B 或同框 C 探测，不执行 H1 或 H2。本批控制窗在主窗之后首次显示并自然获得前景，不能由此推断业务框销毁后已在后台的控制窗也能自然取得焦点。

| [专用通道](../../../tools/ex030_provider/finish_build.py)帧 | 目标与实读 | 拒绝边界 |
| --- | --- | --- |
| 1 | 能力握手 | 无窗资格握手禁输入和截图。现场只增加单击和原窗截图。 |
| 2 | 控制窗原图；主窗与控制窗同 PID 和 GUI 线程、不同 HWND，均无 owner | 控制窗不是自然前景、未见已修改且可撤销、同步探测 B 可用或“正常收尾”未聚焦即停。 |
| 3→4 | 重读控制窗双路完整树，外部 Invoke“正常收尾”一次 | 不使用图帧索引。收尾须发生在 verified，记录按下、释放、点击及 user-stop，下一事件循环排空后才调用主窗关闭。 |
| 5 | 新退场框原图，默认及 Esc 均为取消 | 控制窗仍在，退场框必须由原主窗直接拥有，不允许为旧控制窗或主窗。 |
| 6→7 | 重读退场框完整树，外部 Invoke“放弃更改”一次 | 调用前只能聚焦取消。发出后若转焦，仅允许本代放弃按钮；主窗成功关闭后再关控制窗。 |

[证据核验](../../../tools/ex030_provider/p2_finish.py)把控制窗、主窗和退场框的原生身份与 Qt 事件逐步关联。两次原图必须由同一指定会话分别直接读图，意见各限 35 秒，绝不当作后续动作的授权索引。每次动作重新从首次守卫前计时至调用前，严格小于 500 ms。两次均须在按钮释放前拿到原窗新树，不接受回落窗口或用进程退出码替代送达。校准只允许一次关窗路径；不验证正式宿主在取消后允许再次请求收尾的逻辑。

**离线准备。** 起点 `9a940dd`，协调 Pi `01a27617-ad46-700d-9b71-539a8969f670`；两位子任务均核实为 `cyxbmw/gpt-6.2-sol/high`。证据根 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/`。

- **探针。** Pi `01a2763a-692b-700d-9b71-53a9252f6881`，[独立构建](../../../tools/ex030_provider/build-keys.ps1)开关 `-Finish`，探针 SHA-256 `d70e998147b5271621cea603d0e7fd0983ee81a61c4fcd6ae785f5583b079d3e`。[离屏自测](../../../tools/ex030_provider/verify_finish.py)及父级复核 `finish-probe/offscreen-confirmed/` 18/18：正常链、12 项拒绝、2 项入口限制、3 项旧模式；离屏仅模拟无障碍操作。控制窗、退场框无人操作分别实等 55001 / 55019 ms 后以 10 退出，没有自动放弃。正常时先收到退场框 finished 再收到 clicked，关窗后观察 4120 ms。首轮 `offscreen-preflight/` 的取消反例误用旧时钟，改用新 QPC；`offscreen-final/` 的提前隐藏先引发失活，修正自测预期而非放宽现场条件，保留两轮失败记录。
- **送达通道。** Pi `01a2763a-6916-700d-9b71-53a718ceaf21`。[桥测试](../../../tools/ex030_provider/test_finish_bridge.py)覆盖参数、侧车、读取器编译、PS、模拟回执和错误转焦，前七种制品输入逐字节一致。[现场判据反例](../../../tools/ex030_provider/test_finish.py)覆盖跳步、失焦、跨窗、按钮重叠、时限与拒绝重发等；旧退场树仅用于内存回放。原有三图现场记录在新代码下只读复核通过。模拟焦点变量串例及回放夹具漏拷计时文件均已在离线测试中修正。
- **无窗资格。** `live-finish` 清单 `90cc1195283eeb26d4d92448a4e11c1c8157d11f97f4f52450b589bed8b5b524`；槽 `ex030-68c31c71959f49a98c9a4f3b31112977`，17 对事件、原等待均 0、无强退或残留。核对进程、目录链接、文件集、大小和 SHA-256 后清理无窗重复件 302 个（173339294 字节）及可重建目标文件 871758 字节，归档新增 0，净减 174211052 字节。清单见 `finish-bridge/cleanup-hello.json` 和 `finish-probe/REPORT.md`。清理后执行 `python -B tools/ex030_provider/p2_plan.py --project-pve --mode finish`，301 项通过，随后用于下述唯一现场。

**现场通过，已消费不可再签。** 用户重新确认桌面空闲；基线 `a824e6f`，签发约 28.86 秒后启动，目标运行约 29.58 秒。会话 2，输入标记 302832390 全程未变。唯一操作者 Pi `01a2764c-4f42-700d-9b71-53ab48d4c9a9`（实核 `cyxbmw/gpt-6.2-sol/high`）使用[原图等待入口](../../../tools/ex030_provider/image_wait.py)，两图分别直接 read 一次并提交[逐图意见](../../../tools/ex030_provider/continuation_review.py)，不复用摘要、索引或旧窗口。

| 帧／阶段 | 窗口 HWND | 节点 | 双读核验 ms | 调用前 ms | 完整后验 ms | 实读回执 |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| 2 控制窗原图 | 5046528 | 11 | 441.0677 | — | — | `255d9ab2` |
| 3→4 正常收尾 | 5046528 | 11 | 152.2177 | 245.8344 | 405.1037 | — |
| 5 退场框原图 | 3146408 | 10 | 153.6406 | — | — | `3203beae` |
| 6→7 放弃更改 | 3146408 | 10 | 126.3529 | 159.5868 | 315.9526 | — |

- **取证。** 7 帧含握手、6 个不同快照。两图分别为 516×289、9879 字节和 383×158、10081 字节；原生 PNG、CLI 文件、槽内原图与原会话 image 载荷逐字节一致。请求至提交意见分别为 7.288 和 7.712 秒。首图显示诊断宿主、A 已修改且可撤销、“同步探测 B”禁用及“正常收尾”可用；焦点由 Qt、Win32 和 UIA 另核。第二图警告尚未另存且放弃不可恢复，默认取消。两图采集和两次动作是四次独立双读。
- **关窗因果。** 产品主窗 4720076 和控制窗同属进程 1688、线程 18976，初始均启用且无 owner。首次外部调用后 2.1320 ms 收到按下，15.1523 ms 取得原控制窗新树，110.4275 ms 释放，110.5150 ms 点击，110.5782 ms 记录 user-stop，110.8909 ms 排空后进入唯一主窗关闭。150.8531 ms 记录退场框就绪前的 shown；该框 owner 是主窗，主窗与控制窗都仍可见但被禁用。第二次外部调用后 13.1413 ms 取得原框新树，108.5449 ms 释放，111.6336 ms 销毁，114.9929 ms 主窗关闭成功，120.3752 ms 控制窗关闭成功。两窗原生句柄均释放，继续观察 4120.4463 ms 后自然退出。没有重发、自动放弃或强制激活。
- **后验。** 750 条 Qt 记录，三线几何、原件与工作副本身份、修订 3、可撤销不可重做均保持。未保存或覆盖合成 A。外层 14500、直接持有者 18672，目标与持有者原等待 0/0，外层命令 0；51 对作业进程事件，零强退和残留。父级逐项核对计划列出的 66 份 Python 文件与基线（含 Windows 换行）。补核最短隐藏观察期、唯一退出和外层计划绑定，并以原始事件做失焦、误关及未排空等反例。核对进程、目录链接、文件集、大小及 SHA-256 后，只删除现场重复件 302 个，删除和净减 173339294 字节、归档新增 0；清单 `finish-bridge/cleanup-live.json`。保留原图、原帧、原会话和原等待，清理后[只读复核](../../../tools/ex030_provider/review_p2.py)通过：

~~~powershell
python -B tools/ex030_provider/review_p2.py --mode finish --run ex030-ac9bd416d3d64b1cb0e3988cabce76e9 --plan-hash ec925b85ddf65d1fc8e3ab11da84fe319a5c7bd8fea1ccb3732a6e88eb49df7c
~~~

<a id="ex030-p2-continuation"></a>

### P2 双框原图与一次续行：Windows 独立实测通过

**边界。** 独立合成 A 重读，沿用[双放弃框](#ex030-p2-discard)的两次外部点击及自动发起关闭，不运行 B/C、正式 H2 或外部“正常收尾”。已核三次原图实读、同框一次续行、两次放弃和两级原等待。仅此独立流程通过；暂不能外推至异步 B、框内探测 C 或外部发起关窗。

[探针](../../../tools/ex030_provider/DiscardProbe.cpp)的 `--external-continuation` 模式先等待原框默认取消焦点，在独占新槽建立预期声明（随机 nonce、整数 PID、十进制 FILETIME 字符串 birth、场景 `p2-continuation`）。仅允许原创建者在首图实读通过后以相同字节无覆盖发布。探针锁住源文件句柄，无覆盖改名为消费回执，复核同一文件、原活动框与时限后才同步重读 A 一次。单有文件不算通过：还要看到重入返回 false、原框仍在、原编辑状态保留和两个框各自销毁。

| 帧 | [独立通道](../../../tools/ex030_provider/continuation_build.py)行为 | 限定 |
| --- | --- | --- |
| 1 | 新运行时握手 | 资格握手禁截图和输入；现场仅增加截图及单击 |
| 2、4、7 | 首框续行前、同框续行后、不同退场框各一张原图 | 独立全树与原窗 PrintWindow，禁止缩放、屏幕替代、回落主窗或附带动作 |
| 3 | 续行前无图双读 | 首图意见有效、同窗、默认取消、身份未变才发布一次 |
| 5→6、8→9 | 新无图双读后分别点击放弃 | 点击只取紧前一帧的新索引，须在释放前取得原框新回执 |

[读图核验](../../../tools/ex030_provider/continuation_review.py)绑定本槽、原 Pi 会话、PID/birth、窗口、请求与快照号。原生 PNG、CLI 隔离目录原图、本槽副本和成功 read 工具的唯一 image 载荷须逐字节一致。读图人须实际判断标题、警告、两个按钮及默认取消；不确定则不提交意见。同像素不代表同一回执，各次必须有自己的新请求、原路径和会话读图事件。[发布与重核](../../../tools/ex030_provider/p2_continuation.py)不以读图时间刷新旧树：每次操作另从首次守卫前起算，完整双读至发出严格小于 500 ms。超期、换窗、丢焦、未知送达均停，不补发。

**复现入口。** 本机 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/`；协调 Pi `01a27617-ad46-700d-9b71-539a8969f670`。下列三位 Pi 均核实为 `cyxbmw/gpt-6.2-sol/high`。

- `continuation-probe/offscreen-final/`：Pi `01a27619-83af-700d-9b71-539d312f8bbf`。[离屏自测](../../../tools/ex030_provider/verify_continuation.py) 21/21，父级重读各例 Qt 事件、协议摘要及退出结果。覆盖错身份、预置、重放、改写、硬链接、失焦、错平台和无令牌超时（实测 119999 ms）。首轮 `offscreen/replay` 把首框已放弃销毁后的重放误判为应取消首框，保留原失败；修正自测，仍要求只消费一次、拒绝重放且不发起关闭。探针 SHA-256 `39c27a8efd6794f65f2fa8909f9df609aeffa92931c76eff08e6cb7fe16295f6`；本批用 `64fcb07` 构建脚本仅重定向输出目录，命令见 `continuation-probe/summary.md`。后续[构建脚本](../../../tools/ex030_provider/build-keys.ps1)提供等价独立槽开关 `-Continuation`，拒绝覆盖现有探针。
- `continuation-bridge/`：Pi `01a27619-f310-700d-9b71-539f17e3b098`。[桥测试](../../../tools/ex030_provider/test_continuation_bridge.py)核 CLI 参数、RPC、侧车、PS、原尺寸 PNG 编码和六种既有构建。协调绑定新 EXE 后构建 `live-continuation`，清单 `9ab45316a3af2d64b72a8b7652f9f9ee1775b0446b2d12d73ab88b503f76fe64`。无窗握手 `ex030-016e6126a7424b9ba7092c9cc83ca4e3` 通过，17 对事件、原等待 0、无残留。核对进程、目录、文件集、大小及摘要后只清理握手槽重复件 302 个，删除及净减 173339205 字节，归档 0。保留原帧、记录与构建，清理后 301 项复核通过。
- `continuation-read-check/`：Pi `01a2761f-5461-700d-9b71-53a16b656bc6` 对 383×158 合成色块图直接 read 一次，返回 `2e10462f`，父级复核原会话前缀及 PNG SHA-256 相符。此图不是产品窗口。另有[反例测试](../../../tools/ex030_provider/test_continuation.py)覆盖原图字节、错帧、错模型、过期、先重入、发布前后超时及不重发。

**实测。** 用户重新确认空闲，Windows 会话 2，输入标记 300858000 全程未变。基线 `46bfb5c`，计划签发后 23.500 秒启动，原进程运行约 44 秒。操作者 Pi `01a27634-0fe2-700d-9b71-53a53fca9828`（`cyxbmw/gpt-6.2-sol/high`）在三次独立请求后各直接 read 一次，确认警告、放弃更改与取消均可见、默认取消。三次意见从请求至提交分别为 8.948、8.282、8.759 秒，首张上限 60 秒，后两张各 35 秒。探针首框等待续行最多 120 秒，两次待点击各 50 秒，总上限 240 秒。

| 帧／操作 | HWND | 双读核验 ms | 发布完成或点击发出前 ms | Pi 读图回执 |
| --- | ---: | ---: | ---: | --- |
| 2 续行前原图 | 2950714 | 367.5383 | — | `0032bdaf` |
| 3 发布续行 | 2950714 | 118.0554 | 125.2157 | — |
| 4 续行后原图 | 2950714 | 141.5346 | — | `17fb4dde` |
| 5→6 业务放弃 | 2950714 | 152.3890 | 270.8364 | — |
| 7 退场原图 | 3671572 | 143.2459 | — | `b54d3a73` |
| 8→9 退场放弃 | 3671572 | 145.9328 | 193.9487 | — |

- **相同像素，不同取证。** 每次双读各 10 个节点。三张原图均为 383×158、9346 字节，SHA-256 均为 `70d5ba6e30c268ec393905b7f8c35ffbfda8c52cb782c4f444cbb1697835fab9`。分别重核三组原生载荷、CLI 文件、槽内 PNG 与 Pi 成功 image 载荷一致。9 帧含能力握手，8 个快照号不同；三次 RPC 号、图路径、文件身份、read 调用及结果号也各不相同。现场后补跨图核验和反例，拒绝同摘要下移用旧意见、同一 RPC 或错误窗口。未在原槽补采。
- **业务与退场。** 目标 PID 8496，线程 9460，主窗 7799250。原句柄改名消费 1 次，发布返回后约 5.829 ms 记录消费，同一活动框内同步重读 A 一次返回 false。两次外部调用后 16.4548 / 19.9845 ms 取得原框新树，早于释放，118.4978 / 119.2169 ms 销毁原框。首框后过期外层读取返回 false，保留 A 的原件和工作副本身份、三线几何、修订 3、dirty、可撤销不可重做、无选择；退场由探针自动发起，第二框放弃后正常关闭。1114 条 Qt 记录，未保存，合成 A 摘要不变。
- **退出与复核。** [外层核验](../../../tools/ex030_provider/discard_outer.py) PID 18568、直接持有者 15412，目标和持有者原等待 0/0，外层命令 0，61 对作业事件完整，零强退和残留。父级逐项核对计划列出的 60 份 Python 文件与基线（含 Windows 换行）；本批已消费不可重签。核对进程、文件集、链接、大小和 SHA-256 后清理现场槽重复件 302 个，删除及净减 173339205 字节、归档新增 0，清单 `continuation-bridge/cleanup-live.json`。保留三图、原帧、原会话及两级等待，清理后 [原槽复核](../../../tools/ex030_provider/review_p2.py) 通过。
- **启动前拒绝。** 更早计划 `ex030-40a0c5a8590a470a958ecfdec8cc3254`，Pi `01a27633-1894-700d-9b71-53a2617b7930`，临时 `operator.py` 遮蔽同名 Python 标准库，导入失败。无外层、持有者、目标、请求或投递，保留原失败与拒绝记录。仅更名为 `continuation-bridge/pi_wait.py` 并验证导入，实测另签新计划。启动包装器只异步等待外层，不接触桌面和读图意见。

~~~powershell
python -B tools/ex030_provider/review_p2.py --mode continuation --run ex030-000294b37a7c4db48dd83069c97a8fd2 --plan-hash 76de44ff4f304b5ee502dd365207953b6d11a1d6973c9af9804c762d3e9bed4b
~~~

<a id="ex030-p2-discard"></a>

### P2 双放弃框专项校准

**独立小夹具，非正式 H2。** [探针](../../../tools/ex030_provider/DiscardProbe.cpp)只读取新建的合成 A，内部用产品移动逻辑预置修订 3、已修改、可撤销、不可重做，检查三条走线和工作副本、原件身份。不重跑七步，不使用 B/C、截图、续行令牌或外部“正常收尾”按钮。

1. **业务框。** 同步重读 A 触发产品 [confirmDiscard](../../../src/ui/MainWindow.cpp)，活动框内自动再同步探测一次同一个 A。[产品逻辑](../../../src/ui/MainWindow.cpp)先使载入代次失效，再由防递归标志拒绝内层确认；不应生成新框。即使外部点击“放弃更改”，旧外层返回也应为 false，原工作副本仍在。
2. **退场框。** 仅在首框销毁、A 和主窗焦点恢复后，探针自动调用一次主窗关闭。第二个同名框必须是新的 Qt 对象生命周期和不同 HWND。再次核默认取消并独立点击放弃后，关闭应返回 true，原主窗隐藏，无可见目标窗口。观察期内维持进程，另核自然退出。不是把第二次点击重发给首框。
3. **判据。** [只读采样](../../../tools/ex030_provider/discard_sample.py)先在单独实例取首框布局并自动取消，不授予动作权限。双动作版的[侧车](../../../tools/ex030_provider/discard-frame.ts)和[提供方](../../../tools/ex030_provider/discard.ps1)各自只认握手、读、点、读、点。每次从首次守卫前到 Invoke 前均须严格小于 500 ms，原框新树必须早于释放；[证据核验](../../../tools/ex030_provider/p2_discard.py)不接受回落主窗、旧索引或仅凭退出码推断送达。[外层](../../../tools/ex030_provider/discard_outer.py)用原进程句柄等待直接持有者；不外推外围 Pi/Orca 的等待。

**结论：Windows 专项通过，仅限上述独立流程。** 用户确认保持空闲；会话 2、Default，签发前连续空闲 2350 秒。基线 `c28292b`，构建 `live-discard-wait`，清单 `e48b9ea141ef65eccdca03dcdd9812b207b482495e089b27f29b63b9110824e3`，301 项运行时文件，无窗握手 `ex030-cb87a47cc6f246f5b4728f69c500921d`、17 对事件。已消费不可重签。父级 Pi `01a275dd-72df-775c-8c6f-506a9e1f8a3a`，现场 Pi `01a2760e-07d7-775c-8c6f-508580f495d5`，探针开发 Pi `01a275ee-0ddb-775c-8c6f-5070526db339`。各子任务均核实为 `cyxbmw/gpt-6.2-sol/high`，单人串行操作桌面。

| 阶段 | HWND | 双读核验 | 发出前 | 完整后验 | 调用后取得新树 | 释放 | 原框销毁 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 业务放弃 | 3278418 | 305.0375 | 423.9339 | 561.0856 | 19.1056 | 117.1066 | 119.7648 |
| 退场放弃 | 3343954 | 111.1711 | 139.0015 | 295.1344 | 11.1199 | 99.0410 | 101.6786 |

单位毫秒，前三项时间从每步首次守卫前起算，后三项从本步外部调用前起算。两次各 10 节点，两路整树一致，独立 UIA 首尾焦点均指向取消按钮，Qt 另核默认和 Esc；系统菜单栏同时可报焦点标志，不能凭单个布尔值选按钮。按钮同名同路径，索引碰巧均为 8，分别从当前新树绑定，不复用。握手及两组读点共 5 帧、4 个不同快照；各框一次转焦、按下、释放、完成、点击和销毁。原框回执在按钮释放前，独立后验在销毁后。无坐标、按键或主窗替代。

- **结果。** 目标 19432、线程 17768、主窗 3343892，364 条 Qt 记录。内外两次重读均返回 false，第一框关闭后主窗画布恢复焦点；修订 3，已修改、可撤销、不可重做，无选择，目标线 (620,115)→(920,115) mil，三线几何与来源、原件和工作副本身份保持。第二框关闭后 `close()` 返回 true，主窗隐藏且原 HWND 已释放，未为取证重建；退场无可见目标窗、无保存、A 文件摘要不变。直接持有者 8896、外层 5244，目标及持有者两级原等待 0/0，外层命令成功，41 对作业事件完整、无强退及残留。父级复核原记录及计划所列 50 份 Python 源码与基线（含 Windows 换行）。
- **只读对照。** `discard-probe/` 内保留 10 项离屏检查及初期失败。首个 `sample/` 自动取消、原等待均 0，但在准备夹具后才挂事件端口，4 对与累计 10 不符，拒绝；`sample-witness/` 提前挂端口后 10 对齐全。警告图标为 50006 Image，限定消息框根及其完整十节点布局，不修改冻结审计器。[对照脚本](../../../tools/ex030_provider/discard_sample.py)历史版本见 Git。`sample-compat/` 的系统兼容声明和 `sample-context/` 的 STA、线程 DPI、控件样式、框架及焦点次序对照没有消除差异。`sample-host/` 同窗六组合中，独立 EXE 与 PowerShell 加载的 C# 读取器仅系统标题栏、菜单栏及菜单项矩形不同，标题栏左边界 889 对 894；改根查询次序或属性集不改变各自结果。未确定更底层原因。最终[读取器宿主](../../../tools/ex030_provider/discard-reader.ps1)在独立 PowerShell 进程承载完整批量读取程序集，核真实映像及程序集摘要，不共享快照、不换输入通道、不放宽矩形容差。只读对照按序为 Pi `01a275f7-1145-775c-8c6f-5073c2684f12`、`01a275f8-67cf-775c-8c6f-5074711aaa98`、`01a27600-cd0a-775c-8c6f-507a85d851af`、`01a27603-0bb0-775c-8c6f-507d08d233a3`、`01a27605-7d06-775c-8c6f-507e404bb259`。
- **失败不追认。** 下列批次均使用独立构建、计划、进程和副本，不在原槽补发。前三批无点击，探针超时自动拒绝，目标/持有者 10/1；第四批虽收到两个回执，外层判定仍失败。全部零残留。

| 基线／现场槽 | 现场 Pi | 结算与修正 |
| --- | --- | --- |
| `f6220a6` / `ex030-8154f7923d3442bd9edddc58a3c896cc` | `01a275fb-7d0c-775c-8c6f-50772bbb600d` | 第 2 帧“不是校准窗口”。旧实时根仍限定主窗或移动框；改为实时与缓存均只认产品消息框。 |
| `58e6718` / `ex030-d7760dee106640be93540857325fec98` | `01a275fe-1e15-775c-8c6f-5078d01dcc4e` | 第 2 帧标题栏矩形不同，保留原拒绝及上述同窗对照。 |
| `f36cf7b` / `ex030-85c0099c2bc44895b9af8ad9a1d297e2` | `01a27608-1436-775c-8c6f-5081b3fe78fe` | 预热原句柄映像与 SystemRoot 大小写不同，未读窗。后续 `live-discard-path` 无窗预热缺 Get-FileHash，未签发；改用 .NET SHA-256。 |
| `a96b793` / `ex030-0c0167f4e2194a76be83df2ebf03ea24` | `01a2760b-c19b-775c-8c6f-5083e201d14a` | 目标和持有者等待均 0，但外层命令 1，Python 的 current 联接与实际版本路径不同；新构建仅用实际路径和固定摘要。 |

**复核。** 本机 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/` 下的计划、外层记录、各槽 Qt 和双路证据、`discard-probe/` 构建、只读对照与 `discard-cleanup.json`；原通道帧在 `build/pve30/<槽>/trace/`。核相关进程、链接、文件集合、大小和 SHA-256 后清理 11 个槽及五份旧构建的重复件 4,827 个，保留差异制品、原记录及通过构建，归档新增 0，净减 2,749,559,024 字节。[回归](../../../tools/ex030_provider/test_discard.py)包括原始失败、错窗、缺信号和错等待。清理后只读复核：

~~~powershell
python -B tools/ex030_provider/review_p2.py --mode discard --run ex030-5777ed996c484da2bc34d61ffb4ccd9a --plan-hash bbb202ea2ad09906c5fc51b722cca94325184e53d848e8125066ccdcd104c1b3
~~~

<a id="ex030-p2-chain"></a>

### P2 同一宿主七步串联

**与三批分段证据分开。** [构建器](../../../tools/ex030_provider/chain_build.py)只接受一份固定映像、一份合成 A 副本；不预选、不代填、不保存。只允许下列顺序，无图、无强激活。握手为第 1 帧，其后 7 次取样各占一个偶数帧，动作占紧随的奇数帧。一次计划、同一运行时和目标原进程，Qt 和 Win32 独立守卫，跨步不复用索引或许可。

- [侧车](../../../tools/ex030_provider/chain-frame.ts)核请求号、阶段、精确参数与本代元素；[提供方](../../../tools/ex030_provider/chain.ps1)逐帧消费，只有前帧成功才允许下一帧。选线用主窗画布当前命中点，M/T 仍发往原主窗；X、Tab、Y、提交限定在 T 打开的同一原框。任何不明立即停止，不改用 Enter、剪贴板或回落窗口。
- [串联判据](../../../tools/ex030_provider/p2_chain.py)在下一步前核本次外部发出与 Qt 首次相关事件的时序。选线后必须仍是同一主窗，Y 写入后与提交前同时满足字段、按钮、几何和历史守卫。提交要求同一原框新树早于释放，随后核销毁、原主窗和三条走线。每步仍从首次守卫前算至提供方发出前严格小于 500 ms；完整后验另计。
- [离线反例](../../../tools/ex030_provider/test_chain.py)只在内存中使用原分槽样本验证参数、时序、字段身份、越序、拒绝及消费，不把旧批拼成连续送达。此处不验证业务放弃、退场放弃、B/C 或正式 H2。双放弃的独立流程见[专项校准](#ex030-p2-discard)。

**Windows 一次通过，限独立校准宿主。** 基线 `b69ab4a`，父级 Pi `01a275dd-72df-775c-8c6f-506a9e1f8a3a`。用户确认保持空闲；会话 2、Default 已连续空闲 722 秒后独立签发，唯一现场 Pi `01a275e9-7f79-775c-8c6f-506e3dea2abc`。下表后三列均为从该步首次守卫前起算的累计毫秒。

| 外部操作 | 前置节点 | 双读核验 | 发出前 | 完整后验 |
| --- | ---: | ---: | ---: | ---: |
| 点击自由走线 | 106 | 318.9681 | 482.1943 | 871.5293 |
| M | 108 | 160.3325 | 214.5800 | 347.5379 |
| T | 113 | 144.6250 | 174.7617 | 312.2672 |
| X 写 20 | 13 | 112.3814 | 177.5754 | 269.8099 |
| Tab | 13 | 104.5493 | 130.9160 | 255.8167 |
| Y 写 15 | 13 | 126.1965 | 153.3500 | 251.5232 |
| 点击移动 | 13 | 107.0339 | 171.6480 | 445.0740 |

- **同窗连续性。** 目标 PID 11404、线程 4552、主窗 1836564、移动框 5636288，270 条 Qt 记录；一次载入、一次画布按下和释放、六个键事件、两个字段变化、一次 `move.track`。共 15 帧、14 个不同快照。第 15 帧外部 Invoke 起算，2.1260 ms 从 Y 转焦到移动按钮，3.0600 ms 按下，3.3064 ms 调用返回，14.9616 ms 取回原框新树，107.4381 ms 释放，112.0122 ms 接受，112.1712 ms 点击信号，112.4159 ms 销毁，268.3323 ms 验证主窗、原框已消失和位移。未用无障碍动作默认标记代替业务后验。首次选线只余 17.8057 ms，单批结果不保证稳定性。
- **结果。** 底层 6、宽 12、附加 42 的自由走线 (600,100)→(900,100) 移至 (620,115)→(920,115) mil，另两线及来源不变；修订 2→3，已修改、可撤销、不可重做、选择清空，未保存，输入摘要不变。81 对作业事件、所有原等待 0，无强退、无残留；父级复核与原结算相符，已逐件核实计划中的 45 份 Python 源码与基线（含 Windows 换行）。
- **制品。** [Qt 探针](../../../tools/ex030_provider/ChainProbe.cpp)用 [构建脚本](../../../tools/ex030_provider/build-keys.ps1)的 `-Chain` 生成；离屏开发 Pi `01a275de-f359-775c-8c6f-506cb53956df`，两个子任务均为 `cyxbmw/gpt-6.2-sol/high`。预检含两条离屏正例、七种干扰拒绝和四种入口拒绝；初期编译、离屏焦点和关闭失败留在 `chain-probe/`。隔离构建 `build/pve30/live-chain/`，版本 `0.1.0+8fcba811e4a6`，清单 `0b3c9c233f0fc50b9971f0e540c72fdba6f17df5cb719361761fcec394db7a9e`，301 项。无窗握手 `ex030-b92695fb6b05417f88a8e9f3117652a2`，17 对事件。该构建已消费，禁止重签。
- **证据。** `.local-analysis/acceptance-wave/ex030-orca/pve/p2/<槽>/`、`build/pve30/<槽>/trace/`，构建和自检见前一目录同级 `chain-probe/`。核进程、链接、集合、大小与 SHA-256 后清理无窗及现场两槽的 604 个重复运行时文件，归档新增 0，净减 346,677,250 字节，清单 `chain-cleanup.json`。清理后仍可[只读复核](../../../tools/ex030_provider/review_p2.py)：

~~~powershell
python -B tools/ex030_provider/review_p2.py --mode chain --run ex030-32a87d7f00d44039b58271c1b7b4d578 --plan-hash 6cfca0fca17f11594afba5b8c822c888e355cdbff131d01bec5b3747e440c805
~~~

<a id="ex030-p2-commit"></a>

### P2 移动提交：独立 Windows 专槽通过

**仅验提交，不是连续宿主验收。** [现场探针](../../../tools/ex030_provider/LiveCommit.cpp)用 [build-keys.ps1](../../../tools/ex030_provider/build-keys.ps1) 的 `-LiveCommit` 构建，单次读取 207 字节合成 A 副本，预选并打开产品移动框，在进程内置 20/15 和 Y 焦点。Windows 分支不执行内部按键或点击。[外部提交桥](../../../tools/ex030_provider/commit.ps1)经本槽 Orca CLI、独立运行时、[侧车](../../../tools/ex030_provider/commit-frame.ts)发一次 `computer.click`，只对本代唯一“移动”按钮调用 UIA InvokePattern，不用鼠标坐标、Enter、强激活、旧索引或主窗回落。结果不证明首次选线、填值、提交已在同一宿主串联，更不证明 B、续行或退场。

**通过批。** 基线 `e21b9fe`，`live-commit-pair`，版本 `0.1.0+5ce08329a049`，清单 `924d86573171425d60b8a610605caddbfce41cc1a7ed458e38a01e041e789dc6`。会话 2、Default，重新核实桌面空闲并独立签发。父级 Pi `01a275b6-e39d-727d-944a-2df63b9154eb`，唯一现场 Pi `01a275d9-a16d-727d-944a-2dfe5c972e77`（`cyxbmw/gpt-6.2-sol/high`）。下表从提供方调用前 QPC 起算，非 CLI 总耗时。

| 本次证据 | 相对调用前（毫秒） |
| --- | ---: |
| Y 转焦至原移动按钮 | 2.0860 |
| Qt 按下 | 3.1668 |
| Invoke 返回 | 3.3871 |
| 提供方取得原框新整树 | 17.6414 |
| Qt 释放 | 100.4690 |
| Qt 接受、原框隐藏 | 106.8786 |
| 探针收到 clicked | 107.0119 |
| Qt 原框销毁 | 107.1727 |
| 退栈后主窗与几何核验 | 257.0574 |

- **双读与回执。** 从首次守卫前计，13 节点双读核验 326.3094 ms、发出前 462.1328 ms（严格小于 500 ms）、完整后验 727.6847 ms。目标 PID 4564、主窗 1640016、移动框 2950098。原请求 3、CLI 动作目标和新树均指向移动框。`commit-pair.json` 核原生快照 `1b9f1237-a234-4af0-859e-bc83296eeba4` → `70b30c81-c2d5-47a2-b1c0-fa1addb0669f`；整树只变代次。动作标记是 `unverified/accessibility_action_unasserted`，不是业务断言。仅结合 Qt 和独立 Win32 后验才判定送达。
- **业务与退出。** 128 条 Qt 记录，按下、释放、接受、点击、销毁各一次。原 HWND 已不存在，原主窗恢复前景、标题已修改、焦点回到画布。源行 4 的底层 6 自由走线 (600,100)→(900,100) 移至 (620,115)→(920,115) mil，宽 12、附加 42、载入身份和另两线不变。修订 2→3、脏、可撤销、不可重做、选择清空。原板摘要不变，无保存。输入标记 294252937 未变，33 对作业事件、原等待全 0，无强退和残留。[父级只读复核](../../../tools/ex030_provider/review_p2.py)与原结算相符，42 份 Python 源码已逐件对照基线与 Windows 换行。构建已消费，不再签发。

~~~powershell
python -B tools/ex030_provider/review_p2.py --mode commit --run ex030-0ea420a8e8c1431ea115fb949e090f82 --plan-hash 579e6a4a2fb1cc2bc52e242e1495eeb8156985f7e235c2b5e74eb2c0d5686611
~~~

**前两批拒绝，未追认。** 每批换独立构建、计划、目标、板图副本和握手；每槽只发一次，退出均无残留。以下现场操作者模型及强度同通过批。

1. `c51cd30`，槽 `ex030-a2c58b9f24064c1c92a430f5b3fbe010`，Pi `01a275d2-ab7d-727d-944a-2dfb65e0ff30`。调用前 437.3455 ms。调用后 2.2395 ms 焦点离开 Y，旧探针只记“其他”，在 6.2333 ms 已自行拒绝并销毁原框。Invoke 返回 `0x8000FFFF`，CLI 1、探针 8，无按钮按下，修订仍 2。无法证明该槽转焦目标，不补发。
2. `5a2668f`，槽 `ex030-310d2abce28e4ca9976d62370f075691`，Pi `01a275d6-7029-727d-944a-2dfde9d1cca9`。新版只允许调用后 Y 转至原移动按钮，不发下一份就绪。实见 2.1627 ms 转焦，18.8014 ms 取得原框新树，121.4661 ms 销毁，修订 3。CLI 的[上游归一化](https://github.com/stablyai/orca/blob/v1.4.284/src/main/computer/action-contracts/computer-action-verification-normalization.ts)增加无业务断言标记，旧校验器错误拒绝；独立主窗后验未执行，不能补签。最终版分别核原生与 CLI 精确结构及代次对；[测试](../../../tools/ex030_provider/test_submit.py)拒绝错误窗口、早转焦、错误按钮、过期观察与位移变化。[Qt Invoke](https://github.com/qt/qtbase/blob/v6.12.0/src/plugins/platforms/windows/uiautomation/qwindowsuiainvokeprovider.cpp)调用 press，[普通按钮实现](https://github.com/qt/qtbase/blob/v6.12.0/src/widgets/accessible/simplewidgets.cpp)走 animateClick，不据此假定可用时长。

**证据目录。** 本机 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/<槽>/` 和 `build/pve30/<槽>/trace/`。`commit-probe/` 保留首轮换行编译错误 `live-build.log`、修正版 `live-build2.log`、离屏 `live-dry`、模拟转焦 `focus-dry`、三批构建和握手日志。每批先验 301 项制品、一次无窗握手 17 对事件。收尾核进程退出、联接、文件集合、大小及 SHA-256，`cleanup.json` 记录清理六槽和两旧构建重复文件 2,406 个，归档新增 0，净减 1,339,015,714 字节，保留旧差异制品及原始失败。剩余见[就绪约束](#ex030-p2-readiness)与[探索 EX-030](../../exploration-backlog.md#ex-030)。

#### 提交前的离屏时序与原树识别（非现场结算）

- **离屏实验。** [专用探针](../../../tools/ex030_provider/CommitProbe.cpp)用 [build-keys.ps1](../../../tools/ex030_provider/build-keys.ps1) 的 `-CommitProbe` 独立编译，仅接受 `offscreen` 和 `--self-test`。证据在上述 P2 根的 `commit-probe/`，初次编译换行错误见 `build.log`，修正后见 `build2.log` 和 `press/{commit.jsonl,result.json}`。使用合成 A 副本、进程内命令与填值，调用一次 Qt 6.12.0 的无障碍 press 动作。以调用前为零，0.115 ms 收到 pressed，0.144 ms 调用返回时仍为原活动模态框、按钮按下、修订 2；113.845 ms 收到 released，115.751 ms 见 accepted 且框已隐藏，115.817 ms 销毁。这里记录的是本探针槽函数收到信号的时刻，不据此推断其他槽顺序。退栈后修订 3、已修改、可撤销、无重做、选择清空；源行 4 的 FT 移到 (620,115)→(920,115)，其余两线、来源和输入摘要不变，退出 0。无保存、请求 B 或窗口输入。
- **实机树与离线反例。** 上一槽的第 11 帧只是 Y 写入回执。移动与取消共用 AutomationId，均列出 Invoke。[只读检查](../../../tools/ex030_provider/p2_commit.py)用组层级、唯一名称、运行标识、启用状态、动作和互不重叠的边界识别移动按钮；不得将历史索引拿到现场。[四组测试](../../../tools/ex030_provider/test_p2_commit.py)核原树、离屏时序、合成同窗回执及拒绝反例。合成点击回执不是实际点击结果。
- **范围。** 离屏返回早于销毁只说明可能有同窗取样时间，不能把约 114 ms 当成 Windows UIA 保证或固定等待。后来的[现场提交](#ex030-p2-commit)也仅证明通过批。

<a id="ex030-p2-readiness"></a>

### P2 就绪审计：采集达标也不能推导动作送达

**以下为 H2 的剩余门槛。** [批量采样](#ex030-cache)的 `main` 阶段是校准器已用进程内接口选好 FT 的状态。冻结宿主 `beginH2()` 只在 offscreen 调用 `focusPrimitive`，可见模式从未选线的 A 开始。须另外验证以下两端：

- **首次选线**：[Orca 1.4.284 的坐标点击](https://github.com/stablyai/orca/blob/v1.4.284/native/computer-use-windows/runtime.ps1#L2574-L2601)即使目标已在前景，未指定 `restoreWindow` 仍拒绝；元素辅助动作也不表示在画布指定位置命中。不能启用强制置前。当前 [selection.next](../../../src/ui/MainWindow.cpp) 需已有多个重叠命中；[未覆盖图元定位](../../../src/ui/NetlistBrowser.cpp)依赖铜分析和活动网表，A 无内嵌网表，H2 不加载外部 NET。[专用选线和键盘探针](#ex030-p2-live)与[字段 20/15](#ex030-p2-values)已分槽通过；[七步串联](#ex030-p2-chain)已在独立探针通过，不能直接替换映像迁入正式宿主。正式链的主窗 M、T、X、Tab、Y、提交各自仍须新鲜守卫及独立后验，不能沿用[旧菜单点击模型](#ex030-popup-contract)。
- **对话框消失**：[上游动作后观察](https://github.com/stablyai/orca/blob/v1.4.284/native/computer-use-windows/runtime.ps1#L2714-L2732)在目标已关闭时可能退到默认主窗。[移动提交](#ex030-p2-commit)和[同宿主串联](#ex030-p2-chain)均已取得原框新树；[双放弃框](#ex030-p2-discard)与[三图实读、一次续行](#ex030-p2-continuation)已在独立 A 重读和自动关闭流程实测，[外部正常收尾](#ex030-p2-finish)另在独立新显示的控制窗验证。[连续转场](#ex030-p2-transition)在 Windows 实测焦点回主窗而非后台控制窗，[延后首次显示](#ex030-p2-late)在合成 A 上四图三击与自然退出通过；正式宿主仍须核准并验证完整退场。回落、超时或应用消失一律记未知并停止，不补发，不用进程退出 0 代替。仍须原图实读、一次性续行并见同框拒绝 C、A 的历史与几何保持、不同的第二确认框，以及目标和直接持有者原等待 0/0。

本机 `.local-analysis/acceptance-wave/ex030-orca/gates/`，Pi `01a27126-dc0e-745c-a2e1-1119cbd095b8`。核验 32 项清单，`model-run-4` 的 21 项离线测试通过，覆盖 12 个模拟动作位置的 108 个调用前拒绝与 72 个调用后未知不重发子例；仅限单一合成所有者，不证明运行时或 OS 恰好送达一次。`audit-run-4` 复核 69 项历史输入、22 项脚本及清单；`legacy-candidate` 仍退出 1，未放宽候选条件。旧失败及原始日志留在同目录。

<a id="ex030-cache"></a>

### 外部 H2：批量读取原型与文件菜单同窗对照

**已经验证读取方法，尚未接入 Orca。** 独立 UIA 读取器在 7 个阶段各取一次完整子树，耗时 97.37–123.01 ms；原版 Orca 1.4.284 对照仍超过 500 ms。批量读数没有 Orca 快照代次或可投递索引，不能据此启动外部 H2。没有更改 Orca、候选、系统配置或产品代码。

**方法。** 同批产品库、207 字节普通副本，独立 `batch.exe`（`835ff58b…`）。仅在该校准进程限时占住单线程池，让一个 A 请求排队；文件菜单由进程内展开，释放后 A 正常完成一次。再选中底层 FT，按[进程内路线](#ex030-route)打开移动框，输入 20/15 后取消，不提交。没有 NET、换板、请求 B、外部动作或截图，不是正式 EXE 自然竞争，也不是 H2 宿主。offscreen 自检 0；Windows 由 Pi `01a270e8-538d-7418-89b0-e8947d504b19`（`cyxbmw/gpt-6.2-sol/high`）启动一次，目标和采集器原等待 0/0，911 条 Qt 记录，输入标记首尾相同。

- 同一 .NET 读取器，助手先预热到 `query=false`；每次才给原进程 PID、出生时间与指定 HWND，重新绑定映像与窗口，取样前后核对焦点。批量路径对根调用一次 [GetUpdatedCache](https://learn.microsoft.com/en-us/dotnet/api/system.windows.automation.automationelement.getupdatedcache?view=windowsdesktop-10.0)，配置 `TreeScope.Subtree`、`RawViewCondition`、[AutomationElementMode.None](https://learn.microsoft.com/en-us/dotnet/framework/ui-automation/caching-in-ui-automation-clients)，递归只读 `CachedChildren` 与缓存属性，**不跨请求复用**。对照路径逐层 `FindAll(Children)`、逐字段 `GetCurrentPropertyValue`。两者均保留不支持的空值，不当作禁用。
- 每节点 38 列：运行标识、PID、HWND、控件类型与本地化类型、自动化路径、类名、名称、矩形、启用、离屏、焦点、可聚焦、值、范围值、选中与展开状态，以及 21 种模式可用性。四组顺序对照共 340 节点、12,920 个属性槽位（含空值），逐项类型、值、树深度与顺序一致。两组先批量，两组先逐项。下表从各自请求前计到助手退出、解析及进程、阶段和窗口复查；不包括事后语义复核或投递。非并行、非原子取样，单次差异不作长期性能保证。

| 阶段 | 节点 | 批量（ms） | 逐项（ms） | 独立 Orca 整窗（ms） |
| --- | ---: | ---: | ---: | ---: |
| 排队，文件菜单折叠 | 101 | 116.00 | — | — |
| 排队，文件菜单展开 | 107 | 123.01 | 561.77 | 2484.14（首次） |
| 完成，文件菜单展开 | 112 | 117.58 | 517.35 | — |
| 主窗选中 FT | 108 | 106.16 | 565.37 | 1228.33 |
| 展开移动菜单 | 113 | 118.77 | — | — |
| 移动框 X，0/0 | 13 | 97.37 | 162.45 | — |
| 移动框 Y，20/15 | 13 | 98.26 | — | — |

[离线核对工具](../../../tools/audit_h2_batch.py)在上述两个有原通道对照的阶段，复核 215 行的层级、角色、标题、值、禁用项及本批出现的辅助动作标签，均一致；267 个变异均拒绝。仅适用于已见格式，不证明隐藏节点、任意模式、稀疏编号或实际可写性相同；不把 UIA 行号交给 Orca。执行 `python -B tools/audit_h2_batch.py .local-analysis/acceptance-wave/ex030-cache/probe`。上一级 `Reader.cs`、`batch.cpp`、`probe.py`、`review.py`、`compare.py`、`reject.py` 及清单保留原始依据。

**后续门槛。** 原通道须在提供方内部批量建树，同时保留原有敏感值处理、模式可写性、裁剪、快照代次、目标复核和索引管理。只有在可隔离验证的 Orca 构建上重新取得完整回执，才能检验端到端预算；不能从[既往分段](#ex030-latency)直接扣除两次测量之差。CLI 限制见[展开菜单实测](#ex030-expanded-cache)。

<a id="ex030-latency"></a>

### 外部 H2：主窗在读到首字节前已经过期

**同通道完整取树仍受阻，未启动 H2。** 在独立校准器上，预热后单独读主窗，首字节也要 1,131.19 ms。因此仅优化解析、等待退出或去掉并行 UIA 都不足以通过本机 500 ms 门。无需重复用户切窗或[筛选树实验](#ex030-focus)。

**计时与对照。** 沿用同批库与独立 207 字节副本，校准器 `timing.exe`（`1688afd4…`）由上轮 `loop.cpp` 增加本进程 `WM_GETOBJECT` 计数器记录并延长主窗停留，既不吞消息也不发送外部输入。offscreen 自检 0；Pi `01a270e8-538d-7418-89b0-e8947d504b19`（`cyxbmw/gpt-6.2-sol/high`）独立 Windows 一次，校准器和采集器原等待 0/0、936 条 Qt 记录、输入标记首尾一致。12 次整窗无图请求均核过原参数、回执与行覆盖；7 次并行 UIA 中，6 次前景焦点唯一匹配，独立菜单不在前景。

均为自首路请求发出前起算的累计毫秒。创建指 `Popen` 返回，首字节为读线程收到 stdout 第一个字节；命令完成须收齐两条管道、等到原进程退出并归队。核完含解析、行覆盖及身份与阶段复查，不含事后业务审计、读图或投递。单路只读 Orca，**不具备动作资格**。

| 对象 | 路数 | 节点 | 创建 | 首字节 | 命令完成 | 核完 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 预热 | 单 | 108 | 5.31 | 2394.01 | 2461.84 | 2466.45 |
| 选中 FT | 单 | 108 | 6.24 | 1131.19 | 1203.34 | 1208.39 |
| M 展开后主窗 | 双 | 113 | 18.54 | 1267.37 | 1338.81 | 1343.17 |
| 修改后主窗 | 单 | 106 | 4.54 | 1207.64 | 1279.33 | 1283.90 |
| 同阶段同窗、树文本相同 | 双 | 106 | 6.06 | 1085.17 | 1155.32 | 1159.84 |

- 修改后两次查询各用新代次。窗口最后一条 `WM_GETOBJECT` 至首字节分别 838.98 / 744.09 ms。消息不标识调用方，也不代表 UIA 遍历结束，不能将间隔全部归因于某个组件。三次无窗口帮助命令耗时 191.82–214.44 ms，三次能力查询 340.18–388.23 ms，不从现场数据扣除。
- 仅弹窗 465.23 ms、Tab 后 479.05 ms、第一次关闭框 484.93 ms 未超时；分别为非前景、双路只读、单路。ΔX 初始、填 X 后、20/15 和第二次关闭框分别 501.33、534.54、541.76、547.56 ms。没有证明可连续操作。
- 本机 `orca --version` 为 1.4.284。对应公开源码从[窗口根或旧目标子树](https://github.com/stablyai/orca/blob/v1.4.284/native/computer-use-windows/runtime.ps1#L1668-L1708)开始，[逐节点读取属性和支持模式](https://github.com/stablyai/orca/blob/v1.4.284/native/computer-use-windows/runtime.ps1#L1344-L1371)，[递归枚举子项](https://github.com/stablyai/orca/blob/v1.4.284/native/computer-use-windows/runtime.ps1#L1386-L1465)。该版本快照直接将 `focusedElementId` 设为空。[官方说明](https://orca.dev/docs/cli/computer-use)允许索引稀疏，本项目的连续行检查仅限已校准格式，不能自行补号。公开源码不是本机运行时逐字节鉴定或独占耗时证明。

**下一步条件**：同一 Orca 通道有批量读取完整属性等实质优化后，先测独立主窗；首字节已超限则停止动作准备，未超限仍须在原预算内核完双路和投递前守卫。不得以子树旧索引、改计时起点或单路代替。待办仍见[探索 EX-030](../../exploration-backlog.md#ex-030)。

[离线分段工具](../../../tools/audit_h2_latency.py)：`python -B tools/audit_h2_latency.py .local-analysis/acceptance-wave/ex030-latency/probe`。只统计本格式整窗记录，退出 0 表示数据可统计，不表示时限或现场通过；32 个请求、代次、身份和时序反例均拒绝。该目录上一级 `segments.py`、`timing.cpp`、`review.py`、`counterexamples.py`、`control/` 和 `outer.wait.json` 为采样、交叉核对及无窗口对照依据。

<a id="ex030-focus"></a>

### 外部 H2：能辨认画布焦点，但筛选树没有解决超时

**不放行。** 沿用[上轮事件循环校准器](#ex030-route)和 207 字节普通副本，独立启动一次，未启动 H2。操作者 Pi `01a270e8-538d-7418-89b0-e8947d504b19`（`cyxbmw/gpt-6.2-sol/high`）。校准器与采集器原等待 0/0，819 条 Qt 记录；输入时间戳首尾相同。Qt 进程内切换阶段，外部只有绑定窗口的无截图只读查询。未改变产品、候选或动作适配器。

**四个焦点真值的含义不同。** 旧菜单入口由画布处理无修饰字母（[按键入口](../../../src/ui/BoardCanvas.cpp)）。Qt 6.12.0 的 [HasKeyboardFocus 属性](https://github.com/qt/qtbase/blob/v6.12.0/src/plugins/platforms/windows/uiautomation/qwindowsuiamainprovider.cpp#L611-L623)对非顶层读取节点的 focused 状态。[表格单元](https://github.com/qt/qtbase/blob/v6.12.0/src/widgets/accessible/itemviews.cpp#L1257-L1271)与[选项卡](https://github.com/qt/qtbase/blob/v6.12.0/src/widgets/accessible/complexwidgets.cpp#L76-L86)可以仅因是各自的当前项而置位。[GetFocus](https://github.com/qt/qtbase/blob/v6.12.0/src/plugins/platforms/windows/uiautomation/qwindowsuiamainprovider.cpp#L919-L933)则询问 [focusChild](https://github.com/qt/qtbase/blob/v6.12.0/src/widgets/accessible/qaccessiblewidget.cpp#L282-L299)。两者不能混用。

- 先绑定原进程、出生时间、映像和本次窗口。只有指定窗口在前景时才读 UIA `FocusedElement`，复核所属进程；将枚举前后相同的 `RuntimeId` 与该 HWND 下全部后代比对，必须唯一，再核名称、路径、类型、矩形、启用和焦点状态，与 Win32 线程焦点及同阶段 Qt 日志交叉核对。标识不跨代复用，不能按前景反推目标。
- 选中 FT、菜单展开、修改后三次均有 U1、两个选项卡和画布同时报告有焦点且可聚焦，三次唯一匹配均为 `QApplication.mainWindow.boardCanvas`。移动框四次依次为 X、X、Y、Y，两个关闭框均为取消。九组回放拒绝 184 个变异。独立菜单不在前景，跳过焦点查询，不能对它投递；另核菜单归属并拒绝 13 个变异。Orca 本身仍未给出焦点。

**取树范围对照。** 新增 UIA 运行标识比对，其余计时同上轮，从发布首路请求前算到两路返回并重核进程、窗口、阶段和线程焦点；不含离线语义复核和投递。每种条件只有一个样本，不能据此推断内部遍历方式。

| 窗口及 Orca 参数 | 返回节点行 / 报告总数 | UIA / Orca / 核完（ms） |
| --- | ---: | ---: |
| 选中 FT，`--query "Secondary Actions"` | 102 / 108 | 471.8 / 1905.4 / 1911.1 |
| 展开后主窗，`--query 移动` | 11 / 113 | 351.0 / 1413.3 / 1417.9 |
| ΔX 初值，`--query Δ` | 6 / 13 | 264.8 / 527.1 / 530.9 |
| 修改后主窗，`--max-elements 8` | 8 / 106 | 466.2 / 1683.5 / 1687.4 |

四份都报 `truncated=false` 且未触达深度限制。第一份甚至能通过旧解析器的来源、修订 2、自由 FT 与菜单入口检查，**仍然缺行**。其余六阶段未加筛选，仅非前景菜单在 500 ms 内（469.1 ms）；字段三次 516.7、564.7、523.3 ms，两次关闭 518.0、522.2 ms。没有一组同时满足前景与时限。

[整窗覆盖检查](../../../tools/audit_h2_tree.py)仅供离线复核，运行 `python -B -m doctest tools/audit_h2_tree.py`。按本机格式核标题、行数、连续编号、层次和禁用项；两批含预热共 18 份整窗树通过，4 份部分树及 216 个删行或重复替代样本均拒绝。**行覆盖不证明提供方枚举了隐藏项**，还须从原请求排除筛选、限量或子树查询，另核身份、快照代次、期限和业务字段。

本机 `.local-analysis/acceptance-wave/ex030-focus/`：`probe.py`、`focus.ps1`、`ready.ps1`、`probe/`、`outer-*.wait.json`；`audit.py` 与 `replay.py` 只读复核。后续[同通道完整快照](#ex030-latency)已查明主窗收到首字节时已过期。外部动作、实读原图、单次续行和退场仍见[动作表缺口](#ex030-external-focus)。

<a id="ex030-route"></a>

### 外部 H2 自主校准：主窗按键与外部读数分开验证

**未启动可见 H2**。操作者 Pi `01a270b1-d58d-703d-b08c-c6801231ecfc`（`cyxbmw/gpt-6.2-sol/high`）。本次不要求用户切窗。只读实验的目标由独立校准器自报 HWND；可在后台测量，不授权在后台投递。没有人为激活窗口、修改系统设置或更换输入通道。

- 同批产品库和 207 字节普通副本。先用公开接口定位底层线，再对同一个主窗 `QWindow` 调用进程内 `QTest::keyClick` 发 M、T。与[上次 QtTest](#ex030-target-windows)直接发 T 到菜单控件不同。移动框用进程内编辑事件写 20，给对话框窗口发 Tab 后写 15，**取消而不提交**。另以 `moveSelectedTrack` 建立内存修改，再连续两次请求关闭并取消，校准同名窗口的区分。没有请求 B、探测 C、操作原确认或保存文件。
- offscreen 自检：主窗收 M 后出现唯一目标菜单，T 后 `move.track` 通知一次；ΔX/ΔY 的焦点、值和两次关闭框取消均符合预期，原等待 0。只是 Qt 窗口分派，不是 Win32 输入证据。

这批 Windows 校准器取得了自然前景，不再沿用[上轮前景未命中](#ex030-external-focus)作为本轮判断。两次独立原等待均为目标 0、采集器 1。`observe` 的 819 条、`tree` 的 818 条 Qt 记录中，菜单阶段分别 127/127、128/128 条均为菜单与主窗分离、主窗持有系统前景和线程焦点。两次 M、T 都走主窗，均打开同一主窗口所属的移动框；值经 0/0 → 20/0 → Tab → 20/15，命令一次。两个关闭提示每次都由不同 HWND 承载，均为取消焦点。不能由这两次结果推出永不复用窗口号。

两次都没取得主窗树：第一次在预热时收到 `invalid_argument`。**本机 `computer get-app-state` 不支持 `--full-tree`**，不能照搬 `press-key` 的参数；删除该选项仍须核对回执未截断、未达深度上限。第二次用正确参数仍在 10 秒等待时超时，未留下该 CLI 的原等待或完整回执，不能由进程后来消失补齐。校准器 Qt 两相邻样本间隔最大 72 ms，不能把 CLI 超时直接判为产品卡死。

单独测小窗口（`small`，目标/采集器 0/1）。Qt 自报唯一活动菜单；Win32 实测与主窗同进程、同 GUI 线程、owner=0、自根。绑定 UIA 的 `QMenu` 根为 `QApplication.mainWindow.QMenuBar.QAction.menu.M`，其下 `.move.track` 是可见启用的 `QAction`。对同一弹窗取的 Orca 树也只有这一项启用，UIA 根矩形与 Orca 窗口完全重合。`check_popup.py` 复核并拒绝 13 个变异，包括主窗代替弹窗、仅凭短名称、动作重复、禁用和截断。**这是能在外部识别菜单归属的证据，不是弹窗在前景的证明。** UIA 1,105.151 ms、Orca 4,213.899 ms，合计至复核 4,216.694 ms，已过期。下一组虽有字段回执，但结束时阶段守卫拒绝，不能认作后验。

**事件循环对照**。独立校准器的停留逻辑由 `QTest::qWait` 改为 `QEventLoop::exec` + 单次定时器，保持相同阶段和时长。`loop` 取得 821 条 Qt 记录、十组双路成功回执，复核 97 项文件，校准器和采集器原等待 0/0。表中是从统一起点算到该路返回或整组核完的毫秒数；两路并行，不能相加。

| 观察对象 | UIA | Orca | 核完 |
| --- | ---: | ---: | ---: |
| 主窗预热 | — | 2481.0 | 2485.2 |
| 选中 FT | 355.7 | 1435.8 | 1440.9 |
| M 展开后读主窗 | 360.7 | 1471.7 | 1478.4 |
| 单独读弹窗 | 247.8 | 521.8 | 527.4 |
| ΔX（0/0） | 290.1 | 641.3 | 645.9 |
| ΔX（20/0） | 257.6 | 524.0 | 529.3 |
| Tab 后 ΔY（20/0） | 249.1 | 582.7 | 588.1 |
| ΔY（20/15） | 333.4 | 515.4 | 519.7 |
| 修改后主窗 | 334.2 | 1349.0 | 1353.9 |
| 第一次关闭提示 | 228.2 | 469.1 | **473.3** |
| 第二次关闭提示 | 280.3 | 536.5 | 540.8 |

- 主窗和弹窗中该 QAction 的完整 UIA 路径、矩形、名称、启用状态一致。前者树中索引 89，后者 3；两次查询不重叠，不拼成一份快照。两组弹窗复核各拒绝相同的 13 项变异。`QTest::qWait` 组与这里的弹窗采集时间相差约八倍，但前者冷读弹窗，后者已读主窗，不能单独归因于事件循环。
- 10 份 Orca 树的 `focusedElementId` 均为空。主窗的 UIA 同时报画布、U1 表项和两个选项卡有焦点；Qt 自报画布。**不能从这些真值任选一个作为授权**。移动框同一 HWND 内，UIA 唯一焦点与 Qt 从 X 转到 Y 的四阶段读数一致。两个操作按钮共享 `QDialogButtonBox.QPushButton` 标识，须核名称和唯一性。修改后主窗修订 3、选择已清。两次关闭框 HWND 不同、UIA 的两个按钮也共用标识，均为取消有焦点。仅第一组关闭提示在 500 ms 内；控件树不是原图。

**动作前的独立校准**（与只读实验不同进程，不复用上述索引或回执）。字段与按键校准器均自有前景，目标原等待 0、采集器 1，均在第一项动作调用前拒绝。

- `fields/`：预热后移动框 ΔX 焦点、两值 0，UIA 249.8 ms，Orca 596.7 ms，至调用前复查 603.8 ms；`entered=false`。Qt 自报 801 个移动框样本，均未写入，后续取消和退场由校准器自行完成。没有外部 Tab 或提交。
- `keys/`：复用 75 字节板专用校准器。主窗及画布焦点核实后另取快照，至返回已 1,751.9 ms，未进入末次守卫。`M.request.json` 只是预备参数，无 M 或 T 投递回执；3,753 条记录全部零 M/T，输入时间戳在目标存活采样中一致，事后复核已变化，来源不明。

后续同一 Orca 只读通道的[焦点与筛选对照](#ex030-focus)已能区分主窗焦点，但筛选不能证明整树完整。不能重用旧索引或从返回时刻重算 500 ms。另须处理主窗 UIA 多焦点、弹窗与主窗各自身份、原图实读、续行及退场，见[动作表缺口](#ex030-external-focus)。本轮未发外部输入，未证明这些步骤可连续执行。

证据：`.local-analysis/acceptance-wave/ex030-route/` 下的 `route.cpp`、`capture.py`、`ready.ps1`、`tree.py`、`small.py`、`loop.cpp`、`loop_capture.py`、`loop/`、`summarize.py` 与 `compare_loop.py`。Qt 日志与外部工具分开核对；预热助手通过上次验证的匿名管道就绪，不预取目标。计时从向首路发布查询前到两路返回且重核原进程、窗口、阶段为止，未包括事后语义复核或输入。单次超时不丢弃，单次达标不代表动作来得及送达。

<a id="ex030-external-focus"></a>

### 外部 H2：先区分主窗前景与菜单归属

这轮前景拒绝的后续见[自主校准](#ex030-route)。活动会话、可读的 Default 桌面、Qt 的活动主窗和 GUI 线程焦点都不能代替系统前景。不要通过激活、借其他窗口的索引、全局按键或换通道来补证。若需人工协助，只能预先约定独立校准的准备阶段；用户结束操作后再由唯一操作者从头建立身份及输入基线。不得把已拒绝的尝试恢复为通过。

2026-12-13，操作者 Pi `01a270b1-d58d-703d-b08c-c6801231ecfc`（`cyxbmw/gpt-6.2-sol/high`）。独立校准器链接 `build/ex030-target` 同批产品库，先用公开接口选中合成板的第二条自由走线，仅用于验证可否走前景主窗的 `M → T` 正常入口。它不是 H2 宿主，75 字节板也不是 H2 的 207 字节输入。18:44:22–18:45:23 UTC，3,752 条可见记录里，线程活动窗、焦点和本地焦点都指向主窗，**系统前景属于本进程 0 次**。仅 show 瞬间尚未聚焦画布，之后 3,750 条定时采样及 closing 均已聚焦。第 10 号样本拒绝，未向窗口发 Orca 查询或按键。原等待：目标 0、采集器 1。自报只保留本进程的前景句柄，0 也可能是外部窗口，不据此识别用户应用或断言系统无前景。

随后只读 `SPI_GETFOREGROUNDLOCKTIMEOUT` 得到 2,147,483,647 ms，距最近输入约 566 秒。此参数不等于本次拒绝的确定原因；未改系统设置，不建议等固定秒数后盲试。

独立字段校准器使用 207 字节普通副本与同批库，offscreen 自检通过、合成字段检查 3 组通过。`fields/windows/` 和 `windows2/` 在读取 `tab.ready`、`readback.ready` 时分别遇到 `PermissionError`（两次均未启动目标）。首版直接独占写，次版已先关闭旁文件再改名，故不能断言唯一原因是独占写。`windows3/` 不再依赖文件可读时机：每个助手通过原 Popen 的匿名 stdout 返回阶段、PID 和 `query=false`，只在核对后才允许传入目标。五路空管道自检及五路实际就绪均成功。唯一可见 `fields.exe` 在 2.8 秒检查点发现主窗不是前景，开框前退出，目标/采集器为 6/1。70 条记录都在主窗阶段，**不是 70 次主窗前景判定**，其中 `front` 字段针对模态。没有目标 UIA 查询、Orca 窗口请求、输入或截图，不产生新时限数据。`verify_fields.py` 复核原回执；备用脚本不等于可见验收器。

外部适配器仍只有 8 项动作：要求菜单本身有 owner 且在前景；设置 ΔY 前要求已有焦点，却没有切换焦点的步骤；正常收尾止于另一个退场框出现。合成测试的焦点、关闭回执不等于真实转场。后续应分别验证前景主窗与唯一活动菜单的对应、外部字段读写与 Tab、原图实读后单次续行、**两个不同的放弃框**及最终投递回执与两层原等待。出现 `app_not_found` 即使随后进程返回 0 也不能视为投递确认。不得重开 B。

本机 `.local-analysis/acceptance-wave/ex030-external/`：`verify_keys.py` 复算 19 项清单和 3,754 条 Qt 记录；`baseline.py` 分别钉住 `8c7b0ce` 与 `e75a9ac` 的 src、tests 和根 CMake 差异，核实 69 项输入、22 项脚本及清单、宿主和旧离线结果。仅文档测试不同。它不替代[原验证器](#ex030-target-host)，不批准启动，也没有改动冻结库、产品或任何旧槽。

<a id="ex030-target-windows"></a>

### 2026-12-13 Windows 产品主窗：菜单、位移字段与重入后的目标

新 Pi `01a27028-908c-738c-a469-33b4ca3a47f3`（`cyxbmw/gpt-6.2-sol/high`）仅运行一次 `8c7b0ce` 的 QtTest `578b0125…`，16:08:15–16:08:16 UTC。`moveMenuKeepsTarget` 的[八个业务行](../../reference/editing/mainwindow-load-lifecycle.md#track-command-target)及初始化、清理全部通过。按键是测试进程内的 QTest 事件，初选、回调内改选及重开通过公开接口，未发送系统输入。

- 所有行经画布 M→T 或 D→T。每次均确认目标菜单是 Qt 当前活动弹窗，Qt 父控件是该主窗菜单栏，菜单栏持有其菜单动作，目标 QAction 在其中恰好出现一次。`move-ok` 同时核实：主窗与弹窗 HWND 不同，均属当前 GUI 线程；**主窗是前景和线程焦点，弹出菜单无 Win32 owner，根是弹窗自身**。这是一次实际产品主窗读数，不只是独立校准器观察。符合[Qt 的弹窗实现](#ex030-popup-contract)，不符合当前外部动作条件。
- 四次出现移动框，Qt 焦点从 ΔX 经 Tab 转到 ΔY，逐项回读 20 和 15。正常及排队读取失败两行保留移动和撤销；框内换选或重载两行拒绝提交。通知内改选的移动未进入提交。删除对照只剩第一条线，通知内换选／重开后的两次删除均未修改。精确几何与历史以断言为准；1 张菜单图、4 张值图、8 张终态图由指定 Pi 逐一读取，值图内容相同但各有独立路径和读取回执。
- 协调核对 `ex030-target/ex030-target-windows/` 的 32 项清单、13 次 read 返回载荷与原 PNG 逐字节一致，18 项候选、10 项引用、实际 qwindows.dll 路径与摘要和两层原等待 0/0。40 个活动桌面样本中 28 个为自有窗口前景，其余 12 个没有可见自有窗口，结束无同名进程。报告时的文档差异为协调侧同步记录，并非冻结输入变动。父核 `windows-verified.json`、`ex030-target-windows-proof.json`。未测外部 UIA 字段切换、送达、500 ms 有效期、正式程序自然竞争或原生文件框。不能把同线程或 Qt 父控件证据当作外部输入授权。

<a id="ex030-target-host"></a>

### 2026-12-13 选线修复后的 H2 候选与离线回归

[移动与删除目标保护](../../reference/editing/mainwindow-load-lifecycle.md#track-command-target)改变了产品库，`718e4cf2…` 仍只代表上轮。使用 `8c7b0ce`、`build/ex030-target/` 同批头文件和 Release 库，直接复用上次宿主源码 `2d1e65ea…` 和四个只读合成输入，另建 `build/ex030-h2-target/ex030-host.exe`（766,464 字节，SHA-256 `a7e723d52f54d33596874a00429887c2b5bff12d74eb3d5392c001538a7f14ca`）。核对 69 项输入。新适配器只改目标路径与映像摘要，**未改变菜单前景、owner、焦点或 500 ms 条件**。65 项离线检查通过，含对旧两版映像及把离线事件用作可见现场的拒绝。

仅一次 offscreen H2：32 条事件，实际加载 qoffscreen.dll。源行 4 移动 Δ20/15，修订 2→3，其余两线及来源不变；记录修改后 47,100 ns 自动请求 B，确认框内一次续行，嵌套同步探测 C 被拒，同一框放弃后保留 A、几何及撤销状态。B watcher 完成销毁，两层原等待 0/0。此宿主的离线驱动直接触发 QAction 和 Qt 按钮，不走外部菜单输入链。未启动可见 H2、control 或 H1。

本机 `.local-analysis/acceptance-wave/ex030-target/`：`candidate.json`、`frozen.json`、`offscreen/result.json`、`bridge.log` 和 `reviewed.json`。当次运行 `python -B .local-analysis/acceptance-wave/ex030-target/check_current.py` 原位核对 22 项脚本及清单、宿主、事件和两层等待。旧批次验证器会因本次产品与测试源码变化拒绝当前检出，不能回写旧清单或把两批结果互换。`check_previous.py` 对上轮 69 项输入中 67 项原位核对，主窗和重入测试源码取 `6418c12` 的 CRLF 检出字节；旧宿主、事件摘要和 21 项脚本也匹配（两份审计脚本按 LF 核）。

**文档重构后的复核**：`check_current.py` 将 `src/`、整个 `tests/` 和根 CMake 与 `8c7b0ce` 比较。仅 `tests/test_exploration_docs.py` 变化也使它拒绝（退出 1）。另行只读核对 69 项输入、22 项脚本及清单、宿主摘要和原事件几何均相符，仅供历史追溯。未改旧检查器或冻结材料，未启动任何宿主；[新候选同批复算](#ex030-p2-transition)不替代可见启动器及验证链的核准。

<a id="ex030-current-host"></a>

### 2026-12-13 同批库 H2 离线回归与几何核验

主窗与画布重入修复后，协调用 `a7a9d33` 的完整 Release 构建 `build/ex030-startup/` 中的三份库和对应头文件，单独重建诊断宿主 `build/ex030-h2-current/ex030-host.exe`（765,440 字节，SHA-256 `718e4cf2d909a2c4eb9bc5647986beb1f828cedd80b88e0d48f477054087f26a`）。未覆盖旧候选、旧现场或产品库。复用旧目录的四个只读合成输入，共 659 字节，编译前后及运行后核对 69 项输入与独立宿主摘要。新宿主源 `2d1e65ea…`，不能把它当作旧候选 `251b0965…`。

**发现的验证差异。** 旧宿主仅离线分支使用走线索引 0，即第一条 10 mil 顶层 FT，并非可见 H2 要求的第二条自由 FT。旧正例仍只证明当次模态与保留顺序，不证明目标或位移。新离线分支选索引 1，真实移动框中设置 ΔX=20、ΔY=15 后点击移动；可见分支仍不代替操作者选线或输入。宿主在移动前、移动后、嵌套同步探测返回后和最终关闭时分别记录三条线的来源、工作几何及画布是否与会话指向同一文档。

| 检查 | 本次唯一离线 H2 结果 |
| --- | --- |
| 来源与目标 | A 来源摘要 `92f1a18c…`；仅底层第 4 行 FT 由 (600,100)→(900,100) 变为 (620,115)→(920,115)，宽 12、层 6、附加字段 42 不变。第一条自由线、U1 内线及来源均不变。 |
| 编辑与重入 | 修订 2→3、dirty、可撤销、不可重做，未曾另存。宿主在记录移动后 80,200 ns 自动请求 B；一次续行被消费，确认框内探测 C 返回 false，仍是同一框，原框放弃后仍为 A。 |
| 退场 | 同一 B watcher 完成并销毁，零板图或 NET 完成信号，几何及编辑身份保持。32 条事件，宿主与直接持有者原等待 0/0，实际模块 qoffscreen.dll。未执行 control、H1 或可见 H2。 |

新增 [几何核验工具](../../../tools/audit_h2_geometry.py)：`python -B tools/audit_h2_geometry.py <events.jsonl>`，要求完整链且拒绝缺失、重复、错序、类型错配或几何／身份变化。阶段性前缀只供本地适配器拒绝不合规续行。旧 `shutdown-followup/green/H2` 日志缺少 `before-move`，实测按预期退出 2；不撤销旧结论。用 `python -B -m unittest discover -s tests -p test_audit_h2_geometry.py` 跑 7 项纯合成测试。本地新适配副本 64 项通过，包括真实离线日志不能作为 Windows 现场、旧映像拒绝和几何不符零发布。日志工具不判断窗口归属、令牌、用户输入、实际读图和退出；它们仍需独立核对。

本机证据根 `.local-analysis/acceptance-wave/ex030-h2-current/`：`frozen.json`、`offscreen/result.json`、`offscreen/live/modal-followup/offscreen-only/events.jsonl`、`bridge-bound.log`、`reviewed.json`。离线启动器仅适用已经执行过的那次不可复用槽，旧可见启动器未放行。新桥接测试仅用模拟、历史结构回放及离线日志，不表明前景菜单、字段切换、正常退场和两级等待已在可见场景一起通过。

<a id="ex030-startup-windows"></a>

### 2026-12-13 启动 NET：网表面板显示期间的 Windows 回归

同一 Pi 会话 `01a26f73-5137-7130-a0e0-22526c8ba452`（`cyxbmw/gpt-6.2-sol/high`）在 `a7a9d33` 的新 QtTest 候选 `91f90698…` 上只运行[启动网表归属五行](../../reference/editing/mainwindow-load-lifecycle.md#startup-dock-generation)。13:04:38–13:04:40 UTC，实际平台 windows、Qt 6.12.0、进程内 qwindows.dll 路径和摘要已核。五行及初始化、清理 7/7 通过，原等待 0/0，无同名残留。34 次前景采样中，22 次自有窗可见且在前景，12 次未见自有窗。

对照图同时显示 A.PCB、A.NET 和两节点 GND；同步换成 B、重开同一路径 A、关板、探测失败保留 A 的四张图均无网络来源。文档身份、四行均无旧请求完成信号，以及所有 watcher 已销毁，以断言为准。注入点仅为停靠窗 `visibilityChanged`，不是分别触发每个内部边界，更不是正式 EXE 的自然竞争。

协调核 `.local-analysis/acceptance-wave/ex030-publication/ex030-startup-windows/` 的 24 项清单、5 张原图与实读载荷、18 项候选及 10 项引用。私有 hive 与两份日志共 24,576 字节原位保留。未重跑上一批 14 行现场。两批的窗口图、库和可执行文件分别归属各自的提交，不能互换。

<a id="ex030-publication-windows"></a>

### 2026-12-13 旧文件选择、发布通知及确认析构的 Windows 回归

指定 Pi `cyxbmw/gpt-6.2-sol/high`（会话 `01a26f73-5137-7130-a0e0-22526c8ba452`）仅对 `879d173` 的[新增 14 个业务行](../../reference/editing/mainwindow-load-lifecycle.md#file-command-publication)执行一次可见测试。12:50:52–12:50:55 UTC，QtTest `5834addb…` 的 14 行与初始化、清理均通过。81 次活动桌面采样中 62 次前景属于本进程，其余 19 次无可见自有窗。两层原创建句柄等待为 0/0，无同名残留。测试进程内从实际模块句柄取得 `qwindows.dll` 路径，核对 Qt 6.12.0、平台 `windows` 和插件摘要 `12eef54b…`；不回填上一候选的模块日志缺口。

六行打开框均实际选中 B，普通打开显示 B，同步／异步换板保留 C，先关板的仍为空，另存或撤销后的仍为 A。五行同步通知均保留 C，标题、画布指针和动作状态以断言为准。两行后继读排队时加载提示可见，失败行未载入板图，底部仍用通用的“当前工作副本仍保留”提示。放弃框销毁时发生撤销和重做，原 A 的修改、保存点及历史保留。两张打开框列表抓图仅见 B，其他四张见 A/B/C；文件名、实际接受路径与各自终态均已独立核对。

证据根 `.local-analysis/acceptance-wave/ex030-publication/`。协调复核 `ex030-publication-windows/manifest.json` 的 40 个文件、21 份指定模型实读 PNG 载荷、18 项候选及 10 项引用、XML、前景采样及原等待。该槽保留私有 hive 和日志共 69,632 字节，工作区清单外的文档改动来自协调。控件图不是系统桌面截图；测试使用非原生 Qt 文件框，不能替代正式 CLI 自然竞争、Windows 原生框或 H2。

<a id="ex030-reentry-windows-tests"></a>

### 2026-12-13 新候选 Windows 主窗回归

`1ff2a62` 修复[动作信号和保存点重入](../../reference/editing/mainwindow-load-lifecycle.md#reentrant-publication)。`7a51035` 增加[测试进程设置隔离](../../reference/editing/mainwindow-load-lifecycle.md#reentry-private-settings)。此处结论针对新构建的 `pt-mainwindow-reentry-tests.exe`，不是对旧宿主 H2 结果的补认。测试通过公开 API、真实 QAction 和本进程的 Qt 按钮控制确定的顺序，不向其它进程或系统发送输入。

现场操作者在启动前提出用户设置持久化问题。协调未授权写入用户注册表，原 `b60b5c3c…` 未用于现场。仅运行隔离版 `84a307c6…` 一次。2026-12-13 11:56:14–11:56:16 UTC，Task `task_7796bc269a41/ctx_c6efe837adb1`，Pi `cyxbmw/gpt-6.2-sol/high`。QtTest 6.12.0 XML 的 14 个业务行及初始化、清理共 16 项全部通过。校验了 50 项文件清单、候选清单 10 项、测试程序和采集器的原创建身份及两层原 wait 0。79 次前景抽样中 60 次系统前景属本测试 PID，另 19 次未见自有可见顶层窗。无同名残留进程。

| 触发 | 控件与状态证据 |
| --- | --- |
| B 的放弃确认内同步探测 C、撤销再重做、开启后继读、成功另存新保存点 | 4 行均未错误替换 A；默认取消，放弃后核坐标、修订、历史和新旧检查点字节；后继 busy 图显示加载提示，阻止另存。 |
| 开始或结束加载、同步探测、关板时，动作通知触发后继请求 | 5 行分别核旧回调不得解锁或清除后继提示、旧探测和旧关闭不得覆盖或清空 C。 |
| 保存信息通知内关闭当前板或请求新载入 | 2 行均保留已发布文件，关板时无旧标题，新读时加载提示仍在，失败后保存点可用。 |
| Qt 另存框内同步或异步换 B、在 A 上另建保存点 | 3 行均有重新另存提示，拒绝创建旧目标；换板后 B 只有一条走线、无历史，另存后 A 两条线且保存点为新输出。 |

20 张图由本轮指定 Pi 实际读取；协调逐一核对调用路径、消息身份、图片载荷和原 PNG 字节。`QWidget::grab` 是自有控件渲染，不是桌面截图，几何、历史、信号、文件存在性和原始等待以断言及日志为准。Windows 可见运行有前景和 Qt 运行记录，但没有活进程模块枚举或 `qwindows.dll` 加载行，不能以插件文件摘要代替加载证据。初次审计误将事务日志的 `regf` 文件头判为异常，保留失败；修正离线审计后退出 0，未再启动。私有 hive 和两份事务日志合计 69,632 字节，原位保存在证据清单内，未挂载或删除。

父证据 `.local-analysis/acceptance-wave/ex030-contract/`：`isolated.json`、`check_windows.py`、`windows-verified.json`。子树 `ex030-h2-runner-resume/.local-analysis/isolated-acceptance/ex030-reentry-windows-tests/`：`run/qtest.xml`、`test.wait.json`、`collector.wait.json`、`image-read-audit.json`、`manifest.json`。Windows 原生 `#32770` 文件框事件派发、发行 EXE 的启动作废竞争、带外部输入和一次续行的 H2 仍无本轮通过证据。修订后的主窗类布局与旧候选不能混编。

新测试源码在构建时为 LF；核对清单可用 `git cat-file blob 7a51035:tests/MainWindowReentryTests.cpp` 取得原字节（SHA-256 `4874395f…`），不要把 Windows 检出时的 CRLF 转换当成已验证的原始字节。

<a id="ex030-reentry-plan"></a>

### 2026-12-10 原诊断方案

2026-12-10 对父c0d584候选（`c3db26c`产品源码，后续仅文档变更）补做方案核查。协调复核`MainWindow::requestBoardRead`、`applyReadResult`、`confirmDiscard`、`saveAsDialog`及`EditingTests`的启动NET五种归属、同步探测替换、确认框五种重入：这些有离线回归，不能据此补认真实Windows交错已通过。13项父源码/候选/库及9项旧材料摘要一致；本次方案研究没有启动产品或构建。

正式EXE可以通过普通入口尝试加载中关板/编辑和启动A+NET作废后再开B，但状态采样与按键之间存在时间间隔。必须区分：动作后仍明确busy且旧板编辑变化的直接证据、busy采样→关板→B的有限序列，以及加载已完成的未命中。B最终无NET或等待数秒不证明旧watcher已运行。下一轮先以同候选小板CLI+NET作正对照，再以已有8MiB合成输入作有界取消尝试；不靠扩大至64MiB或改变系统调度获得窗口。

同步`inspectFile`在普通菜单没有入口；有效加载完成回调在进入放弃确认前已清除loading，确认框出现本身也不证明后台仍在读取。精确同步接管、确认框内修订/代次改变及另存框内文档替换须单独使用公开API诊断宿主，不能写成正式EXE自然交互。旧宿主在文档所记本机归档位置未找到，目前可复用的是现有测试闸门和创建者等待工具；若重建宿主，只读链接父同批库、核头文件ABI并使用独立构建。Windows原生文件框的计时器/回调派发还需核验，不从Qt非原生文件框测试外推。

方案交付位于review-tools树`.local-analysis/isolated-acceptance/ex030-reentry-plan/delivery.md`及两份只读清单；Pi实际模型为`cyxbmw/gpt-6.2-sol/high`。EX-030继续开放，以下旧候选实证及其未重演范围保持原义。


<a id="ex030-expanded-cache"></a>

### 正式 CLI 的前置校准：展开时同一棵主窗树能看见三项状态

[独立排队实验](#ex030-cache)中，Windows 主窗在前景，线程焦点为主窗、UIA 焦点为画布。菜单折叠时，状态栏提示正在后台读取，文件入口的展开状态为 0，三个子项均缺失，仍记未知。展开后，同一次批量读取在主窗根下看到：

- `QApplication.mainWindow.QStatusBar` 的 Name 与 Qt 加载提示一致；文件入口展开状态为 1，`QApplication.mainWindow.QMenuBar.QAction.menu.F` 的 HWND 与 Qt 弹窗一致，不等于主窗。
- 同一菜单下 `file.open` 与 `file.save_as` 均不可用，`file.close` 可用；三项路径、名称和角色唯一。不能将始终禁用的占位 `file.save` 当成另存。该阶段另一次独立的 Orca 整窗也同时显示状态栏、双禁用和可用的关闭板图，不需跨窗口拼图。正常载入后批量读取三项均启用。

这是一次受控停留，不代表缓存读取原子化。[正式入口](../../../src/main.cpp)在显示后零延时开始加载，不会自行展开菜单。尚未证明能在同一次自然加载中及时展开、采到有效状态、经普通命令关板并排除动作送达前已完成；本轮没有重开 8 MiB 或沿用旧批准。后续[关板先后对照](#ex030-cli-close-order)确认单凭 F 后状态或 B 修订均不够。

<a id="ex030-cli-close-order"></a>

### 启动加载时按 F、C：怎样区分关板先到与 A 先发布

基线 `e3c4370`，协调 Pi `01a27654-035e-72e5-9f94-8e4b8ac7c033`，证据 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/cli-close-order/`。**进程内 Qt 离屏对照，不是正式 CLI 命中竞争。** [独立检查器](../../../tools/ex030_provider/CliCloseOrderTest.cpp)链接 `build/ex030-target/` 同批 Release 三库，不改发行程序、不运行历史 CLI 映像、不重开 8 MiB 输入。使用隔离设置、独立临时目录及三份合成小输入。Qt 6.12.0、MSVC 14.44；[构建脚本](../../../tools/ex030_provider/test-cli-close-order.ps1)在构建前后及结束时复核库和产品来源，拒绝覆盖旧批。

**实际调用与控制变量。** [正式入口](../../../src/main.cpp)在主窗显示后以零延时调用 requestOpenFileWithNetlist；本试验在离屏主窗暴露后直接调同一接口。限时排队阻塞本进程线程池，用画布 F 展开文件菜单，核 Qt 无障碍对象、可见性和打开／另存禁用、关板可用。用菜单 C 走产品命令，不直接触发 QAction。按用例决定何时释放工作线程、何时定向交付 A 的 FutureCallOut。等原 watcher 销毁且线程池空闲后，在同窗通过 requestOpenFile 加载 B（不测试文件框）；核 B 路径、原输入摘要、两线、修订、历史、无 NET 及文件信息文本与 Qt 无障碍文本一致。三份输入字节不变。

| 时序 | C 之前 | C 返回并排空后 | B 前 PCB／NET 成功信号 | B 工作修订 |
|---|---|---|---|---:|
| queued | A 仍在排队 | 空板，旧 A 只回收 | 0/0 | 3 |
| ready | 工作线程在 F 前已完成，GUI 尚未处理 | 空板，旧 A 只回收 | 0/0 | 3 |
| installed | F 后已发布 A，NET 回调未交付 | 空板，旧 NET 未应用 | 1/0 | 4 |
| mapped | F 后已发布 A 和 NET | 空板，清除 NET | 1/1 | 4 |
| notify | A 仍排队，在 commandInvoked 同步槽内才发布 | **仍有 A 和 NET**，旧命令因身份变化停止 | 1/1 | 3 |

**判据。** [关板与加载](../../../src/ui/MainWindow.cpp)在命令通知后复查原文件状态；[每次 reset](../../../src/application/BoardEditSession.cpp)递增工作修订。空主窗起始为 1，先清空再安装 B 得 3；先安装 A、再清空再安装 B 得 4。notify 是刻意制造的反例：安装 A 后没有清空，直接安装 B 也得 3。由此：

- 五组在 F 后均曾见加载提示及双禁用。发 C 前必须重新核同窗的当前状态，不能沿用 F 后快照。installed 与 mapped 是故意越过加载时点的反例，正式条件一旦丢失就必须停止，不能照此投递。
- queued、ready、notify 中，状态栏提示在 commandInvoked 之前已清空，此时打开和另存仍禁用，原 watcher 在场。提示消失、菜单关闭、命令通知均不等于关板生效；**打开 B 前要独立核空板**，包括未打开文件提示、打开可用、另存及关板不可用、无 A 或残留 NET。折叠菜单缺项仍为未知。缺后验不能继续用 B 补证。
- 修订只能在全新主窗、已知有效输入、无其他编辑／重置、文件与命令序列唯一时辅助排除 A 曾安装。修订 3 不能区分排队与后台工作已完成。上述结果不证明自然加载时能赶上关板、实际 Windows UIA 能读出每个必要字段，或旧回调已全部回收；仍须独立验证正式 CLI 的送达、稳定期与退出。详见[生命周期](../../reference/editing/mainwindow-load-lifecycle.md#startup-close-order)。

**原失败与复核。** v1（`384e927`）四组错误使用 text(0,-1)，Qt 提示游标位置 -1 越界，退出 26；notify 把提示消失误判为 GUI 已处理，提前退出 17。首版构建日志中文编码异常，上述原记录均保留。v2 改用 characterCount() 和线程池、原 watcher、动作、空文档与修订联合核对，状态栏单独记录，5 个进程均原等待 0。`build/ex030-cli-order/v2/order.exe` 724992 字节，SHA-256 `f4be5ce121a162349b7b84585b40e5b4da2aa9c2f9ad2d09f3822d5ac17c5d37`。离屏插件的字体、置前和键盘抓取警告不能作为 Windows 视觉或输入通过依据。

[回放测试](../../../tools/ex030_provider/test_cli_close_order.py)按 v1／v2 各 16 份材料独立复核。补强布尔类型检查后曾因 v1 缺 hint 抛 KeyError（`checks.log`），现明确拒绝缺失、非布尔值、错序和跨用例拼接，未补写 v1。专项 5、候选 10、文档与几何 19 共 34 项通过，`final.log`。H2 原冻结 `e15febe0…` 不变。核进程、目录、链接及字节摘要后删除两个可重建对象和一份重复成功日志，归档 0，净减 773471 字节，见 `cleanup.json`。只读回放：

~~~powershell
python -B -m unittest discover -s tools/ex030_provider -p test_cli_close_order.py -v
~~~

<a id="ex030-cli-accessible"></a>

### 同窗空板、独立网表及 B 前后的旧回调

基线 `409bf5e`，协调 Pi `01a27ae6-45ea-7287-8747-a3c391a6d814`。沿用[关板对照](#ex030-cli-close-order)的产品库、合成输入及证据根目录，新增 v3～v6。**只证明进程内 Qt 离屏控件和受控结果交付，不是正式 Windows CLI 或 H2。** 未改发行程序、未重开 8 MiB 输入。

[检查器](../../../tools/ex030_provider/CliCloseOrderTest.cpp)每次从主窗 QAccessible 根向下读取，不从文档模型补齐缺项。记录 PID、进程内根 ID、角色、名称、启用、可见性及相交范围判定，文件信息读完整文本，网表来源读当前 Value；固定十项为主窗、状态栏、打开／另存／关板、文件信息、网表状态／来源／打开／移除。选择性遍历，不枚举列表行或组合框选项；并非全树稳定性证明。根 ID 在不同进程中实测可重复，不能替代进程身份。可见仅指 Qt 状态位与主窗矩形相交，不证明无遮挡、真实焦点或可点击。菜单用 F 展开、C 关板，后续重新展开读数后 Esc 收起。默认图层页在前时，通过 Qt 鼠标事件点击实际网表页签，再开 F 复核。每次复核必须独立包含相应字段。

| v6 场景 | 同窗实测与判读 |
|---|---|
| queued、ready | C 前仍为加载提示、打开与另存禁用、关板可用。关板后菜单反转为仅打开可用；切到网表页才看到尚无来源、尚无网表、打开 NET 可用且移除禁用。B 修订 3。queued 的旧任务仍排队与回收后十项完全相同，watcher 从 1 变为 0。 |
| installed、mapped | 发 C 前已失去加载条件，A 已装入。继续操作仅作反例，B 修订 4。 |
| notify | 通知内重入造成关板未生效，B 前仍有 A、外部 NET。B 修订 3。 |
| net-only | 关板后故意单独打开 A.NET。主窗标题、文件信息、状态栏及三个文件项与空板一致，但网表页显示外部 NET 和可用的移除按钮。装入 B 后又是无 NET、修订 3。 |
| b-pending | 旧 A 尚排队时已看到空板并请求 B。两次后台读取结束后先交付 A 的 GUI 通知；B 仍在加载，十项不变，旧结果未解锁打开或另存。 |
| b-first | 同样先让两次后台读取结束，只定向交付 B，随后排空 A。B 首次装入与排空后十项一致，原件和工作副本身份保持，未修改、不可撤销或重做。 |

两组重叠实验控制的是 GUI 的 FutureCallOut 顺序，**不是**实测磁盘读取乱序。两组最终 PCB 成功信号仅一次、NET 零次，B 两条走线、修订 3，两个 watcher 均销毁。结论：打开 B 前必须在同窗直接核对空板与网表，隐藏或缺项记未知；B 后核对文件路径、原输入摘要、修订和稳定性。即使全部吻合，也不能从可见状态证明旧回调已经回收。真实 CLI 仍缺自然加载中及时展开并送达、Windows UIA 的字段覆盖、稳定期和原进程退出见证。

**原始失败与复核。** v3 六个进程退出 0，但后段无障碍树为空，全部拒绝。v4 六例退出 37，失败定位在 netlistSource 下列表的第 0 项，而非网表当前值本身。v5（`92581ef`）限定读取范围后六例通过；v6 再增两种通知顺序，八个进程退出均为 0，检查器 739328 字节，SHA-256 `16f0cc4a6b576fbb835f58af56808fd4ca85c9521e06f59dff9fb6ac3dadda18`。保留失败日志、映像和源码（v3 从 v4 逆推并核原摘要）；v2、v5 按原提交复核源码，未改旧批。

[投影回放](../../../tools/ex030_provider/test_cli_accessible.py)与[原时序回放](../../../tools/ex030_provider/test_cli_close_order.py)共 12 项，另候选 10、文档及几何 19 项通过。见 `tree-regression.log`。核目录、进程、引用和摘要后删除 4 个可重建对象、归档 0、净减 1926268 字节，见 `cleanup-tree.json`。只读复核（需本地原证据）：

~~~powershell
python -B -m unittest discover -s tools/ex030_provider -p 'test_cli_*.py' -v
~~~

<a id="ex030-cli-uia-fields"></a>

### Windows 字段覆盖：网表的值可读不等于当前页选中

基线 `085d0ac`，协调 Pi `01a27ae6-45ea-7287-8747-a3c391a6d814`。本次**只读回放**，没有重新操作窗口。针对[同窗空板判据](#ex030-cli-accessible)，用[字段核验器](../../../tools/audit_cli_uia_fields.py)按原清单 `e62fcfea…` 复核[Windows 排队校准](#ex030-cache)的五份主窗批量记录、原等待及前后守卫，另比对三份逐项记录和两份 Orca 整窗树。同一 PID、出生时间、主窗和 UIA 起止焦点；单次树内按深度还原所属菜单、页签组及面板，不能跨阶段补缺。下表共 541 个节点，菜单顺序为打开／另存／关板。

| 阶段 | 节点 | 文件菜单 | 文件信息 Value | 网表页选中／四项在窗内 |
|---|---:|---|---|---|
| folded | 101 | 未知 | 尚未打开文件 | 否／0 |
| expanded | 107 | 禁／禁／可 | 尚未打开文件 | 否／0 |
| loaded | 112 | 可／可／可 | A，修订 2 | 否／0 |
| main | 108 | 未知 | A，修订 2 | 否／0 |
| menu（移动菜单） | 113 | 未知 | A，修订 2 | 否／0 |

- `fileInfoText` 的 Name 为空，Value 中有完整路径、大小、摘要和工作修订。排队时虽有空板文案，却没有可见修订，不能拿 Qt 内部修订 1 补入 UIA，也不是关板后的空板。载入后文件面板节点从第 10 号变为 106，主窗选线时又是 95，不能复用行号。
- 未选中网表页，仍能从来源 Value 和状态 Name 读到“尚无网络来源”“尚无网表”，打开 NET 可用、移除禁用，四项 IsOffscreen 均为 false。但展开阶段主窗矩形为 [367,196,1807,1046]，网表状态为 [-332,-551,-142,-501]（左上右下），完全不相交。应在**同一页签组**检查唯一 SelectionItem.IsSelected，并检查停靠区、面板、四个控件的包含关系。不能仅排除负坐标、仅看 IsOffscreen 或把另一个停靠组的选中页计入。几何符合也不证明无遮挡或可点击。
- 排队时 4 个、载入后 5 个节点同时带 HasKeyboardFocus，不能用第一个或全树唯一 true 推断焦点。此批起止 RuntimeId 均指向画布，另有 Qt 和原生焦点证据。需要新样本验证用户切换网表页签后的实际焦点、同窗再展开及空板／B 状态，不沿用此批画布焦点假设。

**独立正式正对照，不作拼接。** 复核[旧 CLI control](#ex030-cli-live-result) PID 16984 的请求、原进程身份和三份 JSON。board 请求限 42 项，虽 truncated=false，实为 109 项中的前 42 项，按[行覆盖](../../../tools/audit_h2_tree.py)拒绝。stable2 和 file-menu 各覆盖 109、115 行，均见 CONTROL.PCB 修订 2、输入摘要相符、外部 NET 和两唯一映射；仅后者有展开的三个菜单项。该文本不能替代上面的 UIA 页签、矩形和焦点字段，更不能证明关板竞争已发生。

**回放与限制。** 证据 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/cli-uia-fields/` 下 replay.log、control.log、final.log。首次将只读工具放在提供方目录导致 H2 来源集合增加，核验按预期拒绝（regression.log）；移至独立审计目录，未改冻结门、未重冻，原摘要 `e15febe0…` 与非投递状态复核通过。[新增七项](../../../tools/ex030_provider/test_cli_uia_fields.py)含内存模拟页签选中与矩形移入的四种组合，仅双条件齐备才记候选；**无真实选中网表页的 Windows UIA 正例**。共 48 项相关回归通过。需本机校准原件：

~~~powershell
python -B tools/audit_cli_uia_fields.py
python -B -m unittest discover -s tools/ex030_provider -p test_cli_uia_fields.py -v
~~~

<a id="ex030-cli-tab-focus"></a>

### 网表页签的焦点、退菜单与矩形重叠

基线 `e58eefb`，协调 Pi `01a27ae6-45ea-7287-8747-a3c391a6d814`。证据 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/cli-tab-focus/`。**仅 Qt 离屏探针，不是 Windows 实际焦点、UIA 或正式 CLI。** [原关板实验](#ex030-cli-accessible)向指定画布发送 F，不能据此断言当前焦点在画布。[新探针](../../../tools/ex030_provider/CliTabFocusTest.cpp)改向顶层 QWindow 发送 Qt 测试输入，检查首个收到按下事件的 QWidget、当前焦点、弹窗、命令计数、页签及无障碍树。不调用 setFocus 或直接触发 QAction。仍用同批 Release 三库、独立设置和三份小输入。先让 A 排队，以 F、C 关板并等旧任务回收，再点击网表页签；B 走异步接口，不开文件框。

| v3 路径 | 实际接收与状态 |
|---|---|
| letter | 页签条收到鼠标按下。网表唯一选中，50 ms 后焦点仍是画布；F 到画布，文件菜单展开，Esc 到弹窗，收起后焦点仍在画布。 |
| search | 点击网表搜索框后，F 到搜索框并输入 f，没有第二次展开。不能向文本焦点发送旧式菜单键。 |
| menu | 点击文件菜单栏展开，Esc 到弹窗。菜单收起后即刻及 50 ms 后焦点均为 QMenuBar，不能默认回画布。 |
| escape | 单独用例在确认无弹窗且焦点为菜单栏后，再向主窗送 Esc；这次由菜单栏接收，50 ms 后回画布。不是现场重发策略。 |
| letter-b | 空板及 B 载入后均从已核画布焦点按 F 展开，Esc 后仍是画布；与鼠标路径不同。 |
| net | 先故意单独装 A.NET，菜单和文件信息仍为空板，网表显示外部来源。随后装入 B 又显示无网表，不能反推 B 前无 NET。 |

四个装入 B 的场景均只有一次关板命令、一次 PCB 成功信号，工作修订 3、两条走线，输入摘要相符，未修改、不可撤销或重做。50 ms 是离屏对照观察点，不是现场稳定门。v3 六个进程原等待 0；另传非法参数 windows 退出 2、无输出，初始化前拒绝，未启用 Windows 插件。

**几何限制。** v3 以 Qt 全局逻辑坐标记录 x、y、宽、高。空板用鼠标打开文件菜单时，弹窗框为 [316,19,471,100]；与网表移除按钮、来源框分别相交 1220、1342 平方逻辑单位。四控件在停靠区和主窗内且可读，不等于无遮挡。离屏插件有字体、置前和抓键警告，不将面积外推 Windows。实机应复核同一时点原窗口清单和弹窗矩形，不能把折叠时的无遮挡与展开时的菜单字段合成一帧；不能证实时记未知。

[Windows 回放](../../../tools/audit_cli_uia_fields.py)已增加弹窗与窗口清单、矩形交叠检查。历史五组仍无选中网表页的正例。初版内存反例平移 (875,1000) 后控件恰与菜单下边缘相接，断言相交失败（实际 0）；修正夹具为 (875,900)，保留仅接边面积为 0 的独立测试。未改原件。

**构建与复核。** [构建器](../../../tools/ex030_provider/test-cli-close-order.ps1)加 -TabFocus 选择独立离屏入口，拒绝同名槽。v1、v2 源码按 `711c525`、`69f506b` 核对；v3 映像 731136 字节，SHA-256 `a7a04b2e772226e3598ddb87e968a8bc6f2c38cac63566b6144d4d42a3b0e47c`。[共享读取逻辑](../../../tools/ex030_provider/CliProbeCommon.h)提取后另用 cli-close-order/v7 重建原八例，均退出 0。v6 按 `3e0340f` 复核，不覆盖旧槽。[探针回放](../../../tools/ex030_provider/test_cli_tab_focus.py)及相关回归共 55 项通过，见 final.log。核进程、链接、引用及文件摘要后清理 4 个对象，归档 0、净减 1691452 字节，见 cleanup.json。只读复核需本机证据：

~~~powershell
python -B -m unittest discover -s tools/ex030_provider -p 'test_cli_*.py' -v
~~~

<a id="ex030-cli-tab-sampler"></a>

### 独立页签采样：旧 NET 消失后仍要等布局落定

基线 `b63e9c5`，协调 Pi `01a27ae6-45ea-7287-8747-a3c391a6d814`，证据 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/cli-tab-sampler/`。[构建脚本](../../../tools/ex030_provider/test-cli-close-order.ps1)的 -Sampler 在独立目录构建[页签探针](#ex030-cli-tab-focus)的管道版和绑定其路径、摘要的 .NET 批量读取器。**实测是 Windows 上的离屏 Qt 与父进程交接、读取器无窗预热，二者未做可见联测。** 不启动原 CLI、8 MiB 输入或 H2，不能用离屏窗口号查询 UIA。

- [目标端](../../../tools/ex030_provider/CliTabSampler.h)在加载、空板、点页签、页签稳定、B 前展开、收起、收起稳定、B 后展开、收起后九个阶段各发一次。记录原进程出生时间、线程、Qt 主窗与弹窗、焦点、页签、业务状态和无障碍投影。父级核原句柄时间、阶段和身份，回送序号与原行 SHA-256；目标处理 Qt 事件后比对焦点、页签索引、窗口、比例与投影，失败不推进。1500 ms 仅为离屏回执超时，不能替代任何现场时限。
- [父级与读取器派生](../../../tools/cli_tab_sampler.py)复用原批量读取器。读取路径要求同一进程与 GUI 线程，采样前后检查 Win32 活动窗、前景、线程焦点均为原主窗，UIA 起止 RuntimeId 必须相同且在树中唯一。[三方校验](../../../tools/audit_cli_tab_sampler.py)仅以历史原树加内存身份头测试；真实桌面不满足条件时不能改用任一焦点标记代替。未验证菜单栏焦点能否满足该条件。

| 批次 | 结果 |
|---|---|
| v1（`8bd3051`） | 键盘、鼠标正例通过，独立 NET 在 pre-b 中断，原等待 20；没有结束树，不反推原因。 |
| v2（`6c6bbc7`） | 同阶段退出 20，记录拒绝树；网表来源框宽度 366→770，状态标签 366×110→770×68。父级误按成功回复取 ack 抛 KeyError，保留原日志。 |
| v3（`cdc4ede`） | NET 载入后先核布局，pre-b 通过；B 替换后 post-b 退出 21，来源框宽度反向 770→366，父级明确报告拒绝。 |
| v4 | 两次展开前均先处理事件 30 ms，再隔 30 ms 比对投影，相异即停。三条路径均原等待 0，27 组前后严格一致；目标从发出前到结束投影检查的计时 3～16 ms，中位 14 ms，不含 UIA 和预稳定时间。 |

v4 的断管、错序、重复回执、超时都在首样本停止，退出 10；九次独立预热只输出 query=false，输入关闭后退出 24。非法阶段 31，逐项模式与目标可见参数均 2。19 个子进程均有原等待，无强退。目标 `c2fdf789…`、读取器 `f713cdbd…`。各槽原件、源码摘要、退出码及日志保留，[新增 7 项](../../../tools/ex030_provider/test_cli_tab_sampler.py)及相关回归共 62 项，见 checks.log；清理四个可重建对象，归档 0、净减 1805790 字节，见 cleanup.json。只读回放：

~~~powershell
python -B -m unittest discover -s tools/ex030_provider -p test_cli_tab_sampler.py -v
~~~

下一步需独立的可见批启动与退出见证、实际 UIA 原帧与 Qt 前后样本关联，核对页签选中、弹窗遮挡和焦点；不能把本批离屏回复改名当作外部读取。旧 CLI 竞争未命中，H2 授权不变。

<a id="ex030-cli-tab-joint"></a>

### 九个独立读取器与离屏目标的联合进程链

基线 `9b912e6`，协调 Pi `01a27ae6-45ea-7287-8747-a3c391a6d814`，证据 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/cli-tab-joint/`。沿用[独立采样 v4](#ex030-cli-tab-sampler)的离屏目标 `c2fdf789…`，未重建或改写。**验证的是 Windows 进程、原管道、离屏 Qt 阶段确认及退出，不是桌面 UIA 读取。** [联测器](../../../tools/cli_tab_joint.py)另行编译只接受 offline 的核验端；保留 .NET 批量缓存初始化，去除窗口查询方法，仅处理目标提供的原行并核对阶段、顺序、摘要、进程出生时间、映像和线程归属，明确返回 query=false。不能将它替代现场读取器。

**v4 实测。** 每例由外层以原父管道及继承句柄交接给独立持有者。持有者创建匿名作业，先使九个进程按阶段就绪，再创建唯一目标。每次送出原行后，须收到对应读取器回执并确认原等待及 EOF，才向目标回送确认。目标前后两份 Qt 投影仍须一致；持有者退出前复核父身份，外层以原句柄等待并重新审核交接文件、作业、原行和回执。

| 场景 | 已确认阶段 | 第五读取器 | 目标／持有者原等待 |
|---|---:|---:|---:|
| letter-b、menu、net | 各 9 | 0 | 各 0/0 |
| wrong-birth、wrong-seq | 各 4 | 31 | 各 20/20 |
| withhold | 4 | 24 | 20/20 |

三种故障均停在 pre-b，未装入 B。前两种改动独立传输包的出生时间或序号，第三种故意不发送第五包，目标在离屏期限后自行退出。未使用的读取器只见 EOF、退出 24；目标的非零结果未被持有者改写。每例 10 个子进程，六例共 60 对创建和退出通知，内核累计数相符，结算时作业内仅剩持有者，无强退。三条完整路径共 27 次，从父级收到 Qt 原行后到读端退出、目标回报并核验结束计时 27.5685～46.6471 ms，中位 30.9975 ms；不含目标首读、预热或真实 UIA 往返，不证明现场 500 ms 余量。

**原失败。** v1（`590e295`）十个直接子进程都返回 0，但作业见 20 对事件，另十个身份未核，拒绝，不追认其来源。v2（`394772f`）让子进程共享已无窗的持有者控制台，独立标准流不变，六例事件逐一相符；当时反例的持有者仍以核验成功码退出。v3（`b541116`）加入父身份核验时误删 birth 导入，首个读取器等到 EOF 退出 24，无目标，持有者退出 1。v4 恢复导入，读取器 `fca7f36e…`；四槽原件均保留。[七项回放](../../../tools/ex030_provider/test_cli_tab_joint.py)包含换句柄、原等待缺失、恰达截止、跨槽混用、额外投递和缺失事件。相关回归共 69 项通过，见 regression.log。四批作业证据与核验映像均供回放，未删除或归档。

后续需为独立可见校准构建另一个目标与绑定读端，接入真实 Win32 与 UIA 帧，并复核布局、重叠和焦点。无可见入口、无桌面动作，未消耗正式 CLI 或 H2 机会。只读复核需本机原件：

~~~powershell
python -B -m unittest discover -s tools/ex030_provider -p test_cli_tab_joint.py -v
~~~

<a id="ex030-cli-tab-visible"></a>

### Windows 页签校准资格候选、九读端预热与双摘要协议

基线 `496956e`，协调 Pi `01a27ae6-45ea-7287-8747-a3c391a6d814`，证据 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/cli-tab-visible/`。**真实进程仅做关闭入口和无窗预热；三方焦点、原帧关联与九阶段续行是模型，不是可见实测。** 未操作桌面、运行正式 CLI 或启动 H2。

- [独立构建](../../../tools/ex030_provider/test-cli-close-order.ps1)参数 -WindowsCandidate 选择 Windows 平台主体和[关闭入口](../../../tools/ex030_provider/CliTabClosed.cpp)，独立于[原离屏联测](#ex030-cli-tab-joint)。同批 Release 三库，v1 的 tab-windows.exe 740352 字节、SHA-256 `b8cffa519e3d8e4756e3275c8303365a886cfcb13135bbeefd5d03aab57b5459`。入口保留主体链接但不调用，无法用环境变量或参数放行。在 offscreen、windows 环境中三种合法模式均返回 33，非法参数均为 2，不初始化 QApplication。
- [派生读端](../../../tools/cli_tab_visible.py)绑定该目标路径和摘要，keys-read.exe 17920 字节、SHA-256 `1b41047c6da616612dcf12ca51dc24fe379e04bc69e8203dfb47810974b981ce`。v1 九阶段只预热后关闭输入，均为 24；离屏格式、缺字段、阶段不符均 31，逐项模式 2。v1 共 21 个子进程。另在 preload-1 [联合预热](../../../tools/cli_tab_preload.py)，九个读端同作业全部就绪 747.0201 ms，均只报 query=false；原等待均 24，九对事件，所有子进程正常退出。未传目标身份或查询 HWND。
- [校验及交接](../../../tools/audit_cli_tab_visible.py)接收既有持有者的子进程端口。请求带阶段、PID、出生、主窗、线程及 Qt 原行摘要；核返回的读取器 PID、原等待及 EOF、原生焦点、UIA 起止焦点、Qt 控件身份、展开状态、页签、空板与 B 摘要等。只接受 100% 缩放，Qt 全局 xywh 转换为 UIA 左上右下，矩形不符或网表项被菜单覆盖不续行；不把隐藏页当无网表。回执使用独立 uia 前缀，绑定 Qt 行和 UIA 行两份 SHA-256，目标回显，父级复算。Qt 管道交接起点、读端起止及父级结束复核共用 10 MHz QPC，达到 500 ms 拒绝；不含此前构建 Qt 投影的时间，**不证明**现场从首次守卫到发出动作满足时限。
- [八项专项测试](../../../tools/ex030_provider/test_cli_tab_visible.py)含原件复核与模型。用历史 folded、expanded 的 Windows 树结构及离屏原行，内存修改布局、焦点、身份和时钟模拟三条九阶段流程。逐一在九阶段注入错摘要，均未发送该阶段确认或后续请求；另测重叠、选中丢失、错线程、错原等待、双摘要和截止边界。相关回归共 77 项通过，见 regression.log。原离屏 v4 的来源按 `5d04489` 复核。核引用、进程、链接和摘要后删除两个对象，归档 0、净减 464247 字节（cleanup.json）。

后续[受控入口](#ex030-cli-tab-entry)已重新绑定读端，实际桌面校准前仍须确认现场。不能用本批关闭入口的摘要批准新映像，也不能用模型代替 Windows 读窗。原件只读复核：

~~~powershell
python -B -m unittest discover -s tools/ex030_provider -p test_cli_tab_visible.py -v
~~~

<a id="ex030-cli-tab-entry"></a>

### 受控页签入口、同管道交接与退出复算

基线 `3964f20`，协调 Pi `01a27b48-773c-7673-ae9d-8f79067e6016`，证据 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/cli-tab-entry/`。**实测止于无窗核验确认；未初始化 QApplication、发出显示确认、向读端提交 HWND 或使用桌面。** 与 [H2](#ex030-h2-warm-qualification) 及正式 CLI 竞争分开，不提供批准。

- [独立构建](../../../tools/build-cli-tab-entry.ps1)复用同批 Release 三库、Windows 页签主体和采样头，另链[入口](../../../tools/ex030_provider/CliTabEntry.cpp)。v1 的 tab-windows.exe 为 749568 字节、SHA-256 `2b94d00685edea06f8791fd428de42cedbbfde9254cee3610cb525dab50bf121`；重绑目标路径及摘要的 keys-read.exe 为 17920 字节、SHA-256 `cf78a7aa5e880ac80ce6337020fe5e59ff49409949051fa77c3390534bc91248`。原关闭入口及旧批材料未变。原件复核以 v1 的 321 项清单摘要、构建来源、进程和原流为准。
- [持有者](../../../tools/cli_tab_entry.py)经外层原父管道和继承句柄交接。九个读端就绪后，以目标的原进程句柄复制父级查询／同步句柄给目标，不按 PID 接管。目标核管道服务端 PID、活动父句柄、父子出生时间、目标自身摘要、专槽、用途和模式，按规范字节核对，独占创建消费回执。**入口不能等 stdin 的 EOF**：后续还要接收九次采样回执。故按换行分帧，回显消费摘要并等待第二帧，任一步失败不释放已消费的许可。核验槽只能确认核验，不能切到显示。该机制证明交接一致，不等于独立签发或授权。

| v1 场景 | 目标／持有者原等待 | 消费结果 |
|---|---|---|
| letter-b、menu、net | 各 0/0 | 只确认核验，未进入窗口主体 |
| 错父句柄、错目标出生、错映像 | 5/5、8/8、7/7 | 无消费 |
| 已过期、重复帧、预置消费文件 | 9/9、4/4、11/11 | 无新消费，预置原文不变 |
| 消费后断管、错误确认、扣留确认至超时 | 4/4、13/13、9/9 | 保留原消费，未继续 |

12 个独立作业各有 9 个读端和 1 个目标，120 对创建、退出事件与原句柄逐项对应；108 个读端仅报 query=false，关闭输入后均为 24。无额外输出、强终止或残留。三正例从九端就绪后建立许可起点到写完确认依次为 **536.4053、32.3202、38.5483 ms**，包括新建目标；入口预算 2 秒。首例超过 500 ms，不能将这段并入采样仍声称合格，也不能据此推断 UIA 耗时。采样交接仍严格小于 500 ms，现场首个守卫至发出动作另核。

[采样与退出复算](../../../tools/audit_cli_tab_run.py)只接收外层已确认的原进程，记录实际发送的请求和回执摘要，按原始行、两端顺序、作业及原等待复算。三条九阶段联测只用历史树、模拟时钟和内存端口；本批没有可见放行命令或真实三方焦点结果。后续[独立持有者与外层](#ex030-cli-tab-holder)已接入，仍待现场实测。无窗成功不能替代空板、独立 NET、后继 B 与窗口关闭实读；不盲跑 8 MiB。

[七项专项测试](../../../tools/ex030_provider/test_cli_tab_entry.py)与相关回归共 84 项通过（regression.log）。核对引用、进程、链接和摘要后清除两件可重建对象，归档 0，净减 543651 字节（cleanup.json）。只读复算：

~~~powershell
python -X utf8 -I -S -B tools/cli_tab_entry.py audit v1
python -B -m unittest discover -s tools/ex030_provider -p test_cli_tab_entry.py -v
~~~

<a id="ex030-cli-tab-holder"></a>

### 可见校准持有者、现场条件和显示前停止演练

基线 `cc3dd58`，协调 Pi `01a27b48-773c-7673-ae9d-8f79067e6016`，证据 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/cli-tab-holder/`。复用[受控入口 v1](#ex030-cli-tab-entry)及绑定读端，未重新编译。**只实测显示确认前的三个拒绝分支**；未发布现场确认、发送显示帧、初始化 Qt 窗口、向读端提交 HWND 或采集桌面。不是正式 CLI 竞争或 H2，不能证明真实 UIA、焦点、布局或性能。

[独立持有者与外层](../../../tools/cli_tab_holder.py)共用原创建管道和等待见证。九读端就绪后才创建目标，使用隔离环境和同一作业。目标按 desktop 用途消费入口声明；核对原回执和十个活动成员，再决定是否发送显示确认。演练没有现场许可、输入标记或显示分支。每批独立核验 81 份原件，两批共 60 对子进程事件、54 个读端仅报 query=false 且原等待 24，无强制退出、无残留。

| 场景 | 两批目标／持有者原等待 | probe-2 入口至收到消费回执（ms） | 入口至记录目标退出（ms） |
|---|---|---:|---:|
| 消费后关闭输入 | 4/4 | 42.5829 | 63.1921 |
| 误用核验确认 | 13/13 | 36.5337 | 44.9781 |
| 扣留确认至超时 | 9/9 | 37.2792 | 2007.1593 |

首批 probe-1 按 `57433fa` 复核。初版测试包装器重复提取已耗尽的模拟行触发 IndexError，改为让原端口拒绝第二次调用。首批代码的 job_owner 只在退出收集后填入，但可见路径进入首帧前就需要它，原模型预填曾漏检。probe-2 先核外层创建的持有者 PID 与出生时间，退出再与作业核对。[八项专项测试](../../../tools/ex030_provider/test_cli_tab_holder.py)增加从空记录开始的入口模型，三条九阶段内存回放逐一复算 18 次守卫；在首帧发送确认前模拟输入变化、丢前景、恰满 500 ms，均只发出首次查询，不续行、不请求下一阶段。相关回归 92 项通过（regression.log）。

**现场前提**：先确认专用 PVE 桌面空闲及唯一指定 Pi 操作者的实际会话与模型。协调方须独立核验并交付本批外部确认原件及摘要，工具不签发。每槽仅一个模式，原件绑定任务、运行号、材料摘要、不同的协调与操作会话、空闲确认和最长 120 秒的启动有效期；文件摘要和环境字段只校验一致性，不能替代对来源和实际会话的人工核准。空闲不少于 15 秒、活动会话 2、Default 输入桌面；独占消费后不重试。外层 30 秒预算，10 秒内显示确认、20 秒内完成采样守卫，余下只收尾。每帧仍按 Qt 原交接起点严格小于 500 ms，不能代替正式现场首次守卫双读时限。演练结果不授权。后续首次 [letter-b 实测](#ex030-cli-tab-live)在首帧超时，不据此启动其它模式。禁止盲跑 8 MiB。

probe-2 材料 SHA-256 `0cc1130f35caa663f3fb053fcf671efb69bb5d0aa4dd472275288507f5745405`。只读检查（需本机冻结材料）：

~~~powershell
python -X utf8 -I -S -B tools/cli_tab_holder.py materials
python -X utf8 -I -S -B tools/cli_tab_holder.py audit probe-2
python -B -m unittest discover -s tools/ex030_provider -p test_cli_tab_holder.py -v
~~~

<a id="ex030-cli-tab-live"></a>

### 首次 Windows 页签校准：读到 loading，但 Qt 在 504 ms 拒绝

**本次失败，九阶段无一完整通过。** 基线 `cd3967d`（分工同步后 `a6141ff`）。用户确认独占后，协调 Pi `01a27b48-773c-7673-ae9d-8f79067e6016` 复核唯一操作者 Pi `01a27b5d-b243-7673-ae9d-8f7bda4d7e55` 的 cyxbmw/gpt-6.2-sol、high 原会话事件及实际工具结果。只授权一个 letter-b 槽。操作者在活动会话 2、Default 输入桌面通过空闲检查，两次首帧守卫输入标记均为 304615546。按[原持有者](#ex030-cli-tab-holder)的 probe-2 材料启动；未运行正式 CLI、8 MiB 竞争、H2 或其它模式。已退场并释放桌面，不复用本次确认。

原件 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/cli-tab-holder/run-8d65731c6ed34a4181172561ff4aba3e/`。29 份文件清单摘要 `367ab408f865bebd7cbca8ecfe6fca8f9c872c126ceddd790f1011f2bdb29d3d`。许可摘要 `572335f5a58824a34828474f6062256e4196c571e8e6811926434a1e10251f97`。独立复算见[五项回放测试](../../../tools/ex030_provider/test_cli_tab_live.py)，含改等待码、伪造结束行及继续请求的拒绝；原成功审核仍不接受这份失败记录。相关回归共 97 项，见槽外 letter-b-8d65731c-regression.log。

| 相对 Qt loading 首行 qpc 的里程碑 | ms |
|---|---:|
| 首次父级守卫完成 / 记下读端请求起点 | 1.3465 / 1.4366 |
| UIA begin / finish | 64.0899 / 472.1062 |
| 读端退出复核 / 确认内容核完 | 487.3329 / 488.9951 |
| 发送确认前的末次守卫完成 | 491.6538 |
| Qt 失败行独立 elapsed 读数（非上述 QPC 时标） | 504 |

- Windows 实读 107 个 UIA 节点。Qt 首个按键接收者和焦点为 boardCanvas，UIA 起止焦点标识相同，Win32 原生焦点在主窗；文件弹窗与主窗分属不同 HWND。打开、另存禁用，关闭板图可用。当前页为图层显隐，**网表未知**。Qt 前后无障碍树相同；不能由此推定所有时刻焦点不变。
- 读端区间 408.0163 ms，其中 GetUpdatedCache 计时 279.588 ms，遍历结束累计 281.8024 ms。begin 在映像与首轮窗口核验之后，finish 在结果序列化及退场之前。**不是**整个交接只花 281.8 ms。最后守卫后至截止只余 8.3462 ms；没有目标接收时间戳，不把差额归因于管道、某次 qWait 或投影中的任何一项。
- 发过一次双摘要确认，原文按两份原行复算一致。持有者在等 Qt 结束行时超时；排空管道时另收 `rejected=loading, ms=504` 而非成功 ack。目标 extra=1、eof=false 表示余流不是单独 EOF，不能改为通过。[Qt 采样](../../../tools/ex030_provider/CliTabSampler.h)拒绝后[主体](../../../tools/ex030_provider/CliTabFocusTest.cpp)返回 10，未按 C，未进空板或 B；余下八读端仅就绪，均未发请求。
- loading 读端退出 0，另八个为 24；目标、持有者原等待分别 10、1，操作者工具命令退出 1。十个成员创建退出事件、原句柄和对象对应，无强杀或残留。后续[离屏分段对照](#ex030-cli-tab-timing)保留原时限和失败原件，不在未改方案或未获新确认时重复现场。

~~~powershell
python -B -m unittest discover -s tools/ex030_provider -p test_cli_tab_live.py -v
~~~

<a id="ex030-cli-tab-timing"></a>

### 首帧末段等待：同机离屏分段对照

基线 `5207f66`，协调 Pi `01a27b48-773c-7673-ae9d-8f79067e6016`，证据 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/cli-tab-timing/`（v1 原件 122 项，清单 SHA-256 `53651c845b9865ef72a9f9eac14215ab64f0b1757a2fdadd76f01caf4d76ddbb`）。**只复现 [letter-b 首帧](#ex030-cli-tab-live)最后守卫之后余量很小的情况，不是 Windows 可见复测，不能反推上次超时的唯一原因。** 没有使用桌面、现场许可、旧索引或 UIA 窗口查询。

[独立构建](../../../tools/build-cli-tab-timing.ps1)用同批 Release 三库和原 Qt 主体，在新构建目录[派生分段采样器及读端](../../../tools/cli_tab_timing.py)。离屏进程实际展开菜单、构造新行，经父进程的原管道接收专用 timing 前缀和两份摘要，第二份来自合成数据而非 UIA。以每次 Qt 原行 QPC 为零点，**安排**首帧在 491.6538 ms 才发出确认，后续阶段立即确认。两种路径各 12 个独立进程，交替先后，每次首帧均只试一次，严格小于 500 ms。时间单位 ms，下表为最小／中位／最大；拒绝样本不从统计剔除。

| 指标 | QTest::qWait(2) 对照 | 私有高精度等待器 |
|---|---:|---:|
| 实际写入前时刻 | 491.710 / 491.891 / 492.256 | 491.760 / 492.021 / 492.191 |
| 末次等待含事件处理 | 15.605 / 15.964 / 16.755 | 2.042 / 2.551 / 2.609 |
| 父级写入前至 Qt 发现可读 | 1.783 / 8.001 / 15.626 | 0.516 / 1.294 / 2.522 |
| Qt 发现可读至完成读取 | 0.006 / 0.009 / 0.013 | 0.005 / 0.009 / 0.011 |
| Qt 结束投影 | 0.278 / 0.316 / 0.578 | 0.291 / 0.300 / 0.442 |
| 父级复核完成或收到拒绝 | 494.653 / 500.636 / 508.013 | 493.145 / 494.021 / 495.170 |
| 首帧及后续八阶段完整通过 | 5/12 | 12/12 |

- 七个对照失败均为目标首帧拒绝、退出 10，control-00/05/07/08/09/10/11 的 Qt 独立读数分别为 500/506/501/505/500/507/501。五次发现可读已到截止。写入前至发现可读包含调度、管道、等待和状态检查，不能视为纯管道开销。
- [候选等待器](../../../tools/ex030_provider/CliTabTimed.h)只为当前进程创建高精度单次计时器，2 ms 到期或窗口消息到达时唤醒，处理 Qt 事件及延后删除；不可用则停止。未调整系统计时粒度。代价是首帧检查次数由 32～33 增至 193～197，未测 CPU；最慢仅余 4.8304 ms，不能声称性能稳定。离屏无 UIA 消息负载；字体目录、字号、窗口抬升和键盘抓取等插件警告原样保留，不以此校准真实界面布局。
- 另三组不延迟的 letter-b、menu、net 各九阶段完成，27 次交接最慢 3.1573 ms。重复帧、错序和无回执均只留一行，退出 10。Windows 主体仍链接关闭入口（退出 33），九个绑定读端均仅预热并在输入关闭后退出 24。已插入读行、解析、进程身份、原生焦点、根节点、两次 UIA 焦点、缓存与遍历等时间戳；**尚无这些 Windows 读窗分段的实测值**。
- [六项回放](../../../tools/ex030_provider/test_cli_tab_timing.py)与相关回归 103 项通过，见 regression.log。核对进程、引用、链接和摘要后仅删除两个可重建对象，归档 0、净减 500048 字节（cleanup.json）。原现场构建和 H2 冻结不变。后续[计时版受控候选](#ex030-cli-tab-timed-entry)已完成重绑，另核新批及空闲后才可复测。

~~~powershell
python -X utf8 -I -S -B tools/cli_tab_timing.py audit v1
python -B -m unittest discover -s tools/ex030_provider -p test_cli_tab_timing.py -v
~~~

<a id="ex030-cli-tab-timed-entry"></a>

### 计时版受控重绑与分段复算

基线 `29cfd8d`，协调 Pi `01a27b48-773c-7673-ae9d-8f79067e6016`，证据 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/cli-tab-timed-entry/`。**本批实测仅到显示前中止，未发有效显示确认或查询桌面；九阶段使用模型。** 不改变[首帧 504 ms 失败](#ex030-cli-tab-live)，不复用旧许可、原独占或时限，不启动正式 CLI 或 H2。

- [受控构建](../../../tools/build-cli-tab-timed-entry.ps1)核对[计时 v1](#ex030-cli-tab-timing)的来源及派生字节，直接复用 TimedFocus.cpp 和 TimedSampler.h，选择 Windows 受控入口；无离屏协议或运行时切换旧等待器的开关。新 v1 目标 752640 字节，SHA-256 `3ab504c8a0161c22f157e2a45e8fa72a94660a0d2ce332438b2fd8a64ccd7e4d`，读端 18432 字节，`fdf2a2e5245e952f5d10a0ff5a49767322c160c7f135342007246feeee233949`。
- [重绑工具](../../../tools/cli_tab_timed_entry.py)从固定的[原持有者](#ex030-cli-tab-holder)派生独立 holder.py，核对新脚本、编译输入、读端及审核依赖。材料摘要 `8416a4ad6aab7d07b43c52bee4478e33e1db16d8f905700ae4d66b57e90f9c16`。旧批 0cc1130f… 仍可回放。新任务标识 EX-030-cli-tab-timed，须重新核实真实操作者会话、cyxbmw/gpt-6.2-sol/high、独占空闲和独立交付的当批确认原件，沿用单模式、单槽、原等待和截止。材料摘要不是许可。
- [分段审核](../../../tools/audit_cli_tab_timed.py)在续行前核 11 个读端时间戳、原 begin/finish 及缓存和遍历累计时间。结束行核 Qt 发布、末次等待起止、发现可读、读取、投影前后 7 个时间戳，拒绝对照路径和矛盾的等待统计。另记父级收到响应、写完确认和收到结束行；避免假定写端返回一定早于 Qt 发现可读。父级按原行复算分段（segments_qpc 为 10 MHz 计数，total 为各阶段 ms），仍要求每阶段从 Qt 交接起点至核完严格小于 500 ms。不等于正式现场从首次守卫到发出动作的时限证据。

| v1/probe-1 | 目标／持有者原等待 | 入口至消费回执（ms） | 入口至目标退出记录（ms） |
|---|---|---:|---:|
| 消费后断管 | 4/4 | 655.6233 | 663.4354 |
| 用途不符 | 13/13 | 36.3221 | 44.1691 |
| 显示摘要首位错误 | 13/13 | 39.5465 | 52.2974 |
| 扣留确认至超时 | 9/9 | 39.2837 | 2009.4613 |

首行耗时属于入口的 2 秒预算，不是 UIA 采样。108 份演练原件清单摘要 `d97ee35f1721a82852e93ebec2129b80a5bfd040a08bdbbccb8ee873aa56047e`。四个作业共 40 对子进程事件对应，36 个读端均仅就绪、query=false、退出 24，无强制终止或残留。[八项专项测试](../../../tools/ex030_provider/test_cli_tab_timed_entry.py)覆盖三模式模型、逐阶段 9 次读端倒序不续行及 9 次 Qt 倒序不发下一请求、24 份旧离屏末段原件、截止边界及跨批拒绝；相关回归共 111 项（regression.log）。核对引用、进程、链接及摘要后删除两个对象文件，归档 0、净减 579464 字节（v1-cleanup.json）。另获独占确认后的结果见[计时版现场](#ex030-cli-tab-timed-live)。只读复核：

~~~powershell
python -X utf8 -I -S -B tools/cli_tab_timed_entry.py verify v1
python -X utf8 -I -S -B build/ex030-cli-tab-timed-entry/v1/holder.py materials
python -X utf8 -I -S -B build/ex030-cli-tab-timed-entry/v1/holder.py audit probe-1
python -B -m unittest discover -s tools/ex030_provider -p test_cli_tab_timed_entry.py -v
~~~

<a id="ex030-cli-tab-timed-live"></a>

### 计时版 Windows 页签校准：四次完整交接，pre-b 因菜单遮挡中止

**单次 letter-b 校准未通过全部九阶段。** 基线 `0822405`，分工同步后 `f5148cb`。用户重新确认独占，协调 Pi `01a27b48-773c-7673-ae9d-8f79067e6016` 核验唯一操作者 Pi `01a27ca1-80b1-725b-ab59-ef7365c441be` 原会话的 cyxbmw/gpt-6.2-sol、high 和实际工具结果。按[计时版受控候选](#ex030-cli-tab-timed-entry)独立新槽，活动会话 2、Default 输入桌面、空闲通过。无旧批准复用、强激活、重发或切换通道。已核退场并释放桌面。未运行其它模式、正式 CLI 竞争、8 MiB 或 H2。

证据 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/cli-tab-timed-entry/v1/run-9a157b9c2662460b969278deb566c1b2/`。许可摘要 `e87f7493f550e3bf27ba682a0b4147ef1afddce6c78a55641a842510c3c8e7bb`，29 项文件清单摘要 `d7bd2c03d78f0047552e2fc35b67a892b506ddff829985c08cdf63921c888fac`。原始 Qt 行、五份完整 UIA 树、作业通知及原进程等待均保留。下表单位 ms，均从各帧 Qt 交接起点算；末守卫至可读和结束投影为区间耗时。

| 阶段 | UIA 节点 | 读端退出复核 | 末守卫至发现可读 | Qt 结束投影 | 完整复核 |
|---|---:|---:|---:|---:|---:|
| loading | 107 | 105.5602 | 0.5299 | 0.2950 | 111.9686 |
| empty | 101 | 93.6920 | 0.4866 | 0.3300 | 99.7938 |
| tab | 99 | 93.4044 | 0.4648 | 0.6622 | 99.9001 |
| tab-settled | 99 | 92.2395 | 0.1638 | 0.3788 | 98.1927 |
| pre-b | 105 | 99.4717 | 未续行 | — | 未完成 |

- 前四次双摘要、读端 11 个时间点、Qt 7 个时间点及原树复算均通过。首帧从原生焦点到取根节点 42.7843 ms，缓存构建 33.0873 ms，而[上批](#ex030-cli-tab-live)缓存构建 279.588 ms。两次负载不同，不能把改善全归因于计时器，也不能由单次通过断言稳定。第五帧 99.4717 不是完整耗时。
- 同一 PID 9948、线程 18052、主窗 5373994，9 次守卫输入标记一致。诊断主体以 Qt 测试输入展开文件菜单，加载时打开、另存禁用，关板可用；C 由 menu.F 接收，实际发出一次关板命令。旧请求回收后无板图安装，修订 1→2。前两帧选中图层页，不能据此判断网表。点击网表页签后焦点仍在 boardCanvas；tab 与 tab-settled 两份 Qt 投影一致，无弹窗，网表页选中、来源“尚无网络来源”、移除禁用、状态无网表。五帧共 511 节点。
- 画布再次按 F 后，打开可用，另存与关板禁用。100% 缩放下文件弹窗矩形为 [583,146,865,272)，移除外部网表 [472,181,665,207)，网络来源 [273,245,665,271)，与弹窗各重叠 **82×26=2132** 平方像素。字段仍可读但本帧网表判未知；不借上一帧补证。[原判断](../../../tools/audit_cli_tab_visible.py)在发送确认前拒绝，未进入 Esc、打开 B 或后续采样。属于校准布局冲突，非已证实的产品载入故障。
- 五个读端原等待 0，余四个仅就绪、无请求、等待 24。目标等待 20，持有者原等待 1，操作者命令退出 1；十对成员事件、句柄、EOF 对应，无强终止和残留。外层从请求到持有者等待结束 2239.1845 ms。[五项只读回放](../../../tools/ex030_provider/test_cli_tab_timed_live.py)与相关回归共 116 项通过，槽外 letter-b-9a157b9c-regression.log。成功审核仍拒绝本批。

后续[离屏布局对照](#ex030-cli-tab-layout)在诊断宿主首显前为菜单预留空间；不改发行默认布局、不减字段或放宽遮挡判定。新现场另核批次、操作者和独占。

~~~powershell
python -B -m unittest discover -s tools/ex030_provider -p test_cli_tab_timed_live.py -v
~~~

<a id="ex030-cli-tab-layout"></a>

### 诊断网表页避让：三条离屏路径与显示前拒绝

基线 `2a386de`，协调 Pi `01a27b48-773c-7673-ae9d-8f79067e6016`，证据 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/cli-tab-layout/`。**仅离屏交互和显示前的无窗进程验证，未实测新版 Windows 布局。** 不改发行主窗、菜单和网表控件；不替代[第五帧遮挡原件](#ex030-cli-tab-timed-live)、正式 CLI 或 H2。

[构建](../../../tools/build-cli-tab-layout.ps1)复用同批产品库和计时采样头。[布局派生与核验](../../../tools/cli_tab_layout.py)仅在诊断窗口首次 show 前取得 menu.F 的 sizeHint 高度，给网表内容布局的原上边距增加该高度；不改变页签组、父子层级或菜单坐标，不在采样期间重排。独立 NET 会引起来源框横向伸缩，故不靠缩窄停靠区避让。Windows 仍须通过原 Qt、UIA 和弹窗检查；另在发确认前按实际 popupRect 检查四项在停靠区内且顶部严格低于弹窗下缘，不能用预留值代替实测。

| 离屏 v1 | 九阶段 | pre-b 间距 | post-b 间距 | Esc 后焦点 | 最慢交接 ms |
|---|---:|---:|---:|---|---:|
| letter-b | 9/9 | 26 | 26 | 画布 | 2.9583 |
| menu | 9/9 | 25 | 25 | 菜单栏 | 2.6906 |
| net | 9/9 | 25 | 25 | 菜单栏 | 2.6908 |

- 距离为逻辑单位。三种模式均预留 100；相对[计时 v1](#ex030-cli-tab-timing)同模式原行，选中页停靠区、菜单和主窗矩形不变，四项上缘下移 100，宽高不变。net 路径来源宽度 366→770→366，独立 NET 载入后可识别，B 安装后来源为空、修订 3、两条走线及原输入摘要一致。离屏确认使用合成数据，不含 Windows UIA 耗时。字体及插件警告保留。
- 首次比较误要求隐藏页矩形也不变，三个模式的 loading 和 empty 均不符。复核原行：未选中时停放矩形由 [-710,-876,212,378] 变为 [-710,-976,212,478]（xywh），四项仍不可见；已分开断言。旧 Windows 原帧在新规则下仍拒绝。仅在内存将旧四项下移 126 得间距 35，和原 UIA 不符也拒绝，不视为新版 Windows 结果。
- 同源码另链 Windows 受控入口，重绑后的材料 SHA-256 `8ac4f63b55e060f23096be218c14e1e48fe6ba1739214bc6ce8a8c586474e01d`，任务 EX-030-cli-tab-layout。v1/probe-1 首个断管场景在消费前失败：进程创建及身份核对 2659.8362 ms，入口起点至发送前 2676.2053 ms，超过 2 秒。没有消费文件，目标等待 9、持有者 1；不能计入断管通过。原因未确定，不延长预算。保留该批 26 项原件和 v1-probe-1.log。
- 同映像独立 v1/probe-2 四组无窗中止均符合预期，目标／持有者等待分别为断管 4/4、错用途 13/13、错确认摘要 13/13、扣留确认 9/9；十个子进程每组均退场，读端未查桌面。两批独立保留，不复用现场确认。另获用户独占后已做[单槽 letter-b 实测](#ex030-cli-tab-layout-live)；冷启动超时仍须原样中止。
- [七项专项回放](../../../tools/ex030_provider/test_cli_tab_layout.py)及相关回归 123 项通过（regression.log）。核进程、引用、链接及摘要后删除两个可重建对象，归档 0，净减 582959 字节（v1-cleanup.json）。只读复核：

~~~powershell
python -X utf8 -I -S -B tools/cli_tab_layout.py verify v1
python -X utf8 -I -S -B build/ex030-cli-tab-layout/v1/windows/holder.py materials
python -X utf8 -I -S -B build/ex030-cli-tab-layout/v1/windows/holder.py audit probe-2
python -B -m unittest discover -s tools/ex030_provider -p test_cli_tab_layout.py -v
~~~

<a id="ex030-cli-tab-layout-live"></a>

### 布局版 Windows 页签校准：letter-b 九阶段完整通过

**本批通过的是受控合成 A 排队、键盘关板、选中网表页、打开 B 和正常退场。** 不等于发行程序默认布局、正式 CLI 自然竞争、独立 NET 或鼠标路径实测。未运行 8 MiB、原生另存或 H2。保留原[首帧超时](#ex030-cli-tab-live)与[第五帧遮挡](#ex030-cli-tab-timed-live)失败结论。

基线 `f857368`（分工同步后 `f6a735b`），用户重新确认独占。协调 Pi `01a27b48-773c-7673-ae9d-8f79067e6016` 核验唯一操作者 Pi `01a27cd8-81ff-725b-ab59-ef74ec081c23` 的 cyxbmw/gpt-6.2-sol、high 原会话记录、预检及单次命令实际结果。[布局版](#ex030-cli-tab-layout)材料 8ac4f63b…；许可 SHA-256 `925e92161a08c7fb41b82b729d88d12160b82d92960bf6d170f45a19cae84265`。证据 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/cli-tab-layout/v1/run-8b48a9d2f66e42829a22ebad3a0a5f4a/`，29 项原件清单摘要 `4ec487bcd2dde3073c58543a8bd0336f0cc86dcde6a93cfda0948adfedf9d58c`。未重发或强激活。独占已结束，许可已消费。

| 阶段 | UIA 节点 | 交接 ms | 同窗结果 |
|---|---:|---:|---|
| loading | 107 | 111.5627 | 展开文件菜单，打开及另存禁用、关板可用 |
| empty | 101 | 108.4284 | C 由 menu.F 接收，一次关板，修订 2；网表页仍隐藏 |
| tab | 99 | 110.4203 | 点击网表页签，来源为空，焦点仍在画布 |
| tab-settled | 99 | 110.6735 | 等待后投影不变 |
| pre-b | 105 | 112.3567 | F 再展开，空板、无网表，只有打开可用，净距 35 |
| dismissed | 99 | 102.7534 | Esc 收起，焦点回画布 |
| dismissed-settled | 99 | 101.0343 | 打开 B 前再核空板，投影不变 |
| post-b | 107 | 111.3246 | 载入 B 后展开，三个动作可用，净距 35 |
| settled | 101 | 106.9835 | Esc 收起，B、网表状态及画布焦点保持 |

- 共 917 个节点。18 次守卫同一输入标记，目标 PID 16236、线程 8284、主窗 2424878 均不变，三次文件菜单使用不同弹窗 HWND。每次均独立核 Qt、原生焦点和 UIA 起止标识。九次完整交接从各 Qt 行 QPC 至父级复核，最慢 112.3567 ms，中位 110.4203 ms；入口至写完显示确认 45.6065 ms。不能由本批推断其它负载下的最坏时间或正式动作时限。
- 与上批相同的 100% 缩放、弹窗 [583,146,865,272) 与可见停靠区；诊断程序首显前预留 126，四项控件上缘均下移 126，最靠上的按钮 y=307，两次实际净距均 35 像素。菜单展开帧独立通过遮挡判断，不借前后帧补证。未修改发行主窗。
- 合成 A 在受控线程池中排队，Qt 测试输入关板后才放开读取并排空。第 3～9 帧网表页均选中、来源“尚无网络来源”、移除禁用。诊断主体调用 requestOpenFile 打开本槽 B.PCB，载入成功信号一次、无 NET 信号；原输入 62 字节，SHA-256 `3677539b31be80cde5f84c7a027909f4b73fcc32494b72c71686949e4ffd9ff2`。修订 3、两条走线，收菜单前后仅三个菜单动作的可见性变化。主体退出前另核原件路径、未修改、不可撤销或重做、三份输入内容不变和主窗关闭。不要用修订号或屏幕稳定代替原请求回收证据。
- 十个成员创建退出事件均与原句柄、原等待和 EOF 对应。九读端、目标、持有者和操作者命令退出均 0；无强终止或残留。外层请求到持有者等待结束 2834.8212 ms。[新增五项回放](../../../tools/ex030_provider/test_cli_tab_layout_live.py)及相关回归 128 项通过，槽外 letter-b-8b48a9d2-regression.log。下一步先离线核对正式 CLI 可复用的观测条件，特别是默认布局菜单遮挡与自然加载时序；不直接复用诊断布局、合成排队或内部打开 B，不盲跑竞争实例。

~~~powershell
python -B -m unittest discover -s tools/ex030_provider -p test_cli_tab_layout_live.py -v
~~~

<a id="ex030-cli-natural-window"></a>

### 自然加载计时与默认布局：关板窗口不能算到载入成功信号

**仅为独立 Qt 离屏测量，不是正式 EXE 启动作废验收。** 基线 `7e9ab82`，产品源码 `8c7b0ce`，协调 Pi `01a27b48-773c-7673-ae9d-8f79067e6016`。证据 `.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/cli-natural-window/`。复用已核摘要的隔离合成样本与 ex030-target 三库，不启动旧 c0d584 或新 9c0fd3c8 正式映像，不更改发行布局、线程池或输入。不使用 H2 现场。

[离屏探针](../../../tools/CliNaturalWindow.cpp)按[开发分支入口](../../../src/main.cpp)的顺序显示主窗，零延时请求 PCB 和 NET；没有走参数解析。计时组不发按键、不展开菜单、不阻塞工作线程。以单调时钟记录加载提示出现且打开／另存禁用、关闭可用的时点，随后记录“打开”重新启用、板图成功、NET 成功。下一次零延时回调检查画布焦点和动作状态，六次均在首次绘制事件后，不能等同于系统前景或 UIA 已可读。每行独立进程，单位 ms。

| 输入 | 加载提示至打开恢复 | 下一回调至打开恢复 | 打开恢复至板图成功 | 板图成功至 NET 成功 |
| --- | ---: | ---: | ---: | ---: |
| B，207 字节 | 5.4347 | 0.0094 | 1.7456 | 4.6562 |
| A，第一次 | 499.6883 | 494.3152 | 481.7820 | 5.2123 |
| A，第二次 | 512.9806 | 507.7004 | 498.7972 | 5.2515 |
| A，第三次 | 500.6112 | 495.0504 | 509.1246 | 4.9457 |
| A，第四次 | 510.3676 | 504.5016 | 490.8328 | 5.4999 |
| A，第五次 | 515.7116 | 509.2298 | 494.3951 | 5.0262 |

A 是既有 8,388,814 字节空行填充板（7bb82986…），B 是旧 CLI 的 207 字节对照板（92f1a18c…），不是九帧宿主的 62 字节 B。两者均配同一 38 字节 A.NET，完整载入后 GND 唯一映射两节点，无歧义、冲突或缺失。前后核过输入摘要，非冷磁盘实验。

- A 的双禁用信号区间中位 510.3676 ms，**不是动作预算**。打开恢复后至板图成功另有中位 494.3951 ms；[主窗](../../../src/ui/MainWindow.cpp)先解除 loading 再安装文档，期间[新增策略](../../../src/application/TrackCreationPolicy.cpp)会同步重解析原字节。后段不能计入可关板区间，也未单独测定该函数耗时。大板界面响应性另见[规模验证结论](editing-stability-windows.md#scale-results)。不得把以往 UIA 帧时延从本表直接扣除，推断真实动作一定能送达。
- 第七个进程单测几何。空窗点击网表页，画布 F 展开。默认停靠宽 384，菜单左缘 x=316，与移除按钮、来源框分别相交 61×20、61×22。Esc 后以 Qt 测试鼠标拖动分隔条 150 个逻辑单位，宽度变为 234。再展开及单独载入 B 后展开，四项在停靠区内，横向最小净距 89，菜单不动。页签矩形宽 156→90，仍在页签组内且中心命中；**未证标题完整、没有滚动按钮遮挡或 Windows 三页签均可核**。这是直接开 B 的修订 2，不是关板后接 B。未载独立 NET，不外推到来源框加宽场景。
- 后续[实机缩窄与早晚对照](editing-stability-windows.md#timing)否定裁切页签；[空板上移图元属性窗](editing-stability-windows.md#stacked)在进程内保持三页签完整，仍需外部验证。正式路径须在同次加载实测窗口身份、焦点、展开菜单三项和提示，限时内发出普通关板命令并独立证明命令未迟到；不能排除迟到则记未命中。再核空板、无网表、后继 B、稳定性及退出。禁止移用诊断布局或把关板后验当旧回调回收。

[构建脚本](../../../tools/test-cli-natural-window.ps1)首批 v1 因 geometry 少传结果对象编译失败（C2660），保留 v1.log 和清单。修正后 v2 七进程原等待均为 0，均无命令、完成回收并关闭，保留字体和离屏插件警告。映像 3baf1cb4…，22 项回放文件清单摘要 `8331ef9287b23b15cfb12b25d8af3526e8b3e40a77e3d422b070029ac858c539`。[三项回放](../../../tools/ex030_provider/test_cli_natural_window.py)核对原件、时间次序和遮挡。清理一个未引用构建对象，删除／净减 510698 字节，归档 0，见 v2-cleanup.json。只读复核：

~~~powershell
python -B -m unittest discover -s tools/ex030_provider -p test_cli_natural_window.py -v
~~~

<a id="ex030-cli-live-result"></a>

## c0d584 正式 CLI 正对照与未命中的启动作废尝试

固定父EXE `c0d584921e52ed758b8fcb4b72132d67d3a36d82ab5de9b5dcc30e62d21901ae`在真实Windows上通过小号`--netlist A.NET CONTROL.PCB`正对照：207字节板、38字节NET，界面显示五图元/三走线、clean、GND一网和U1-1/U1-2两唯一匹配，缺失/歧义/冲突均0。本次没有保存输出。

8MiB A+NET竞争实例只启动一次，运行器在首次身份检查之前未把`capture.SLOT`绑定到当前证据槽，复用模块默认旧槽中已有exit回执，守卫随即中止；没有加载状态样本、关板命令或打开B。随后实际看到A完成、A.NET及两映射，只能证明正常终态，不能证明启动作废或旧回调隔离。原失败脚本与`race/decision.json`保留。

另一个独立限制是普通折叠菜单主窗快照没有open/save子项；状态栏Name约一秒可读并经view.grid提示校准，但不能把菜单子项缺失推为disabled。展开文件菜单所见可用状态只属于那个较晚时点，不可拼成加载时同次样本。后续已完成[运行器离线修正](#ex030-runner-closeout)，但隐藏动作状态仍未知，未重启相同竞争尝试。

协调只读核143文件保护摘要、6张原图SHA及4张指定Pi模型实读载荷，并实际查看这4图。正对照PID16984和竞争PID5892及各直接持有者的原wait均0，前者完全退出后才启动后者；最外层原父wait仍缺。原四次502及19:55:14 UTC恢复消息分别保留，执行使用原35分钟预算。子证据`ex030-cli-live/`，父回执`.local-analysis/acceptance-wave/ex030-cli-parent-check.json`；保留约9MiB输入和证据，删除/归档/净释放均0。EX-030继续开放。

<a id="ex030-runner-closeout"></a>

## 运行器交付结算：离线修正通过，正式EXE取样门槛仍未满足

Task `task_cf1d14d6ee1d`／Dispatch `ctx_d17241f43a47`已交付并结算退出。四次502之后，用户于2026-12-11 11:20:48 UTC恢复原Pi会话，实际模型仍为`cyxbmw/gpt-6.2-sol/high`。交付不修改旧`ex030-cli-live/cli.py`，新增本机`runner_guard.py`回调适配器及`test_runner_guard.py`，尚未接入真实桌控执行入口，不称产品修复或实机集成通过。

- **红测：** 从冻结旧脚本提取原`attempt` AST，模拟创建者和捕获器；首轨迹为`launch(race) → windows(old-dos)`，触及旧退出槽，零输入，预期“首次读当前槽”的断言失败，原Popen wait=1。
- **绿测：** 新适配器先绑定当前槽再读身份，退出恢复原捕获器值。16项标准库模拟回归通过、原wait=0，覆盖普通动作首次绑定、PID/FILETIME及槽不匹配、旧退出回执、前景/主窗变化、样本状态缺失、期限及动作异常不重发。零输入保证只限这些模拟拒绝路径，不能替代真实后端门禁验证；动作回执异常不改写成零输入。
- **快照回放：** 未截断的主窗HWND5244376可读StatusBar，折叠树中open/save均为`unknown`；另一次RPC的菜单HWND2492200只有当时两项`enabled`。不可跨HWND/时点拼成加载时双禁用证据。
- **接口适用范围：** 已审本机Orca只读树遍历及`tools/async_product_client/native.py`、`probe_worker.py`依赖UIA可达元素，未找到从这些入口查询隐藏Qt QAction状态的路径；这不等于所有UIA实现都不支持。未降低原正式EXE发键门槛，不再盲跑8MiB输入。

协调完整读适配器、16项测试、红绿原日志/退出回执，并独立核124项文件（含101项旧现场文件）、原模型/恢复事件及快照结构。父回执`.local-analysis/acceptance-wave/ex030-runner-fix-parent-check.json`；子证据`review-tools-20261210/.local-analysis/isolated-acceptance/ex030-runner-fix/`。没有重跑无变化产品测试；无GUI、无桌控动作、无新大板副本、无产品构建。旧候选和失败材料保持不变。

**预算偏差：** 子任务按恢复后25分钟计算的截止为11:45:48 UTC，最终离线重跑取证和报告超过截止；结算保留该偏差，不因红绿通过追认为按时。留存材料删除/归档/净释放均0，不包含标准库自动清理的短命模拟夹具。EX-030仍开放；原外层wait缺口不补造。

<a id="ex030-folded-accessibility"></a>

### 为什么不能从折叠的文件菜单推断加载时双禁用

[较早的正式 EXE 回执](#ex030-runner-closeout)中，折叠菜单的两个动作缺失。为区分“动作不存在”“动作禁用”“当前导航不可达”，用 `8c7b0ce` 同批库、合成小板及 Qt 6.12.0 offscreen 独立进程检查实际主窗 `menu.F`。逐次核菜单是否为活动弹窗、状态栏可访问名称、子项对象与 QAction 身份、启用状态和 `QAccessible::State`。以下“请求后”指 GUI 尚未收到读取完成通知，不假定工作线程仍在执行磁盘读取。

| 观察点 | 状态栏有读取提示 | 打开 / 另存的 disabled | 两项 invisible |
| --- | --- | --- | --- |
| 未载板，折叠 | 否 | 否 / 是 | 均是 |
| 请求后，折叠 → 展开 → 收起 | 是 | 均是 | 是 → 否 → 是 |
| 完成后，折叠 → 展开 | 否 | 均否 | 是 → 否 |

`QAccessibleMenuItem::state()` [根据菜单可见性和动作启用状态分别填两个标志](https://github.com/qt/qtbase/blob/v6.12.0/src/widgets/accessible/qaccessiblemenu.cpp#L251-L273)。Windows 的 `QWindowsUiaMainProvider::Navigate` [对子项和相邻项跳过 invisible 节点](https://github.com/qt/qtbase/blob/v6.12.0/src/plugins/platforms/windows/uiautomation/qwindowsuiamainprovider.cpp#L720-L784)。因此即使 Qt 进程内能按菜单索引直接读到状态，也不能指望从折叠主窗经这条 UIA 导航取得两个动作；仅改客户端树视图或加快轮询不能恢复提供方已经略过的节点。缺项仍记未知，不能把展开后的另一时点拼成同次证据。未排除其他独立渠道，也未给正式程序增加测试接口。

本机 `.local-analysis/acceptance-wave/ex030-target/menu-probe.cpp` 与 `menu-probe.ps1`；首轮构建和运行返回 0，但重定向未得 Qt 明细。保留原记录，`capture-menu.py` 对同一检查器 `02626365…` 仅在子进程显式启用标准错误日志，`menu-samples.log` 六次观察、`menu-samples.json` 原等待 0。日志按 UTF-8 读取在字节 296 失败，原文件按 GB18030 解码后逐行核对 12 个动作状态。离线插件不支持键盘抓取或置前等警告仍保留。未启动正式 EXE、未调用外部 UIA 或发送输入，不能替代启动作废竞争。后续[独立 Windows 展开校准](#ex030-expanded-cache)已读到三项状态，正式竞争及关板送达仍未证明。

<a id="ex030-host-plan"></a>

## 历史方案：独立诊断宿主（方案拟定时尚未启动）

后续[同批宿主回归](#ex030-target-host)已经运行。以下计划和预算只记录当时条件，不作为新启动许可。

### 证据目标与边界

首轮验证同批产品库的真实Qt主窗在**确定的请求/模态顺序**下保持文档、历史和请求归属。不再追逐8MiB自然加载短窗，也不以宿主替代正式EXE的CLI/F3或原生另存验收。宿主窗口与报告标明“诊断宿主，非发行EXE”；直接读QAction只用于这个宿主自己的Qt对象，不注入或读取运行中正式EXE的私有状态。

采用组合而非派生：`MainWindow`是final，宿主另建控制窗口/只读状态面板。只调用公开API或真实QAction，不访问/改写私有`m_loading`、generation、dirty或保存点。状态面板记录只读`editSession()`来源、文档身份、revision、dirty、undo/redo，StatusBar、`file.open/file.save_as`动作，`NetlistBrowser::netlist()`及信号计数。通过实际产品状态变化建立结论，不在面板预写成功状态。控件菜单与内部API触发分别注明。

### 构建、来源与复用

- 本机预定源和证据：review-tools树`.local-analysis/isolated-acceptance/ex030-reentry-host/`，独立构建`build/ex030-reentry-host/`。先检查是否已有内容，已有失败槽不覆盖；此处是计划路径，不声称目录/EXE已存在。不得覆盖该树18项历史修改或父两份冻结构建。
- 宿主一份`host.cpp`配小型构建脚本，复用原创建者/持有者运行器；只编宿主TU，使用父`src/`、`build/acceptance-reason/generated`头文件，只读链接`pt_ui.lib`、`pt_geometry.lib`、`pt_core.lib`及匹配的Qt Widgets/Gui/Core/Concurrent。通过`Enter-QtEnv.ps1 -BuildAction`在独立构建控制台配置UTF-8，MSVC x64 Release `/MD`与父选项一致，不复制旧脚本中未经适配的环境调用。
- 构建前后核父c0d584 EXE、库、产品头文件和生成版本；与父原构建manifest对应，再记录宿主EXE、实际加载Qt DLL及qwindows插件摘要。任一源/库对应关系不符即停止，不用子树旧头文件凑ABI，也不重编父库“修复”匹配。
- 只复用207字节合成PCB和38字节NET，A/B采用不同路径的普通小副本；两板均能匹配NET，用于揭露错误附着，不需要8MiB输入、原安装或用户板。预留25MiB宿主构建及20MiB证据上限，超额先解释消费者，不能复制完整工程/SDK。

### 首轮两个独立场景

| 场景 | 有界触发顺序 | 必须取得的判据 |
| --- | --- | --- |
| H1：排队A+NET被同步B接管 | 新实例先用小板完成一次宿主API正对照，核`boardLoadFinished(true)`与`netlistLoaded(true)`及GND映射，正常退出。独立竞争实例把本进程Qt全局池临时设为1，排入有超时的阻塞任务；收到gate-entered后调用`requestOpenFileWithNetlist(A, NET)`，准确登记新增PCB watcher。实读busy画面后由诊断按钮调用`inspectFile(B)`，B成功发布且原A仍在队列；随后明确释放门，等A watcher回收及队列排空。 | 闸门未释放时同一Qt快照明确加载Name、open/save禁用；同步B返回true，来源/身份改为B，clean且无undo/redo、无外部NET，动作恢复。释放后A watcher销毁，原A不产生`boardLoadFinished`或`netlistLoaded`，B身份、修订、历史与网络保持。须等待MainWindow与NetlistBrowser的相关watcher都消失、已完成池任务及GUI延迟删除处理后才核零信号，不能用固定等几秒代替。此项证明同步接管后的API归属，不宣称普通CLI关板→异步B已通过。 |
| H2：放弃确认内的代次变化拒绝旧确认 | 独立实例载入小A，通过真实产品移动入口建立dirty/undo历史；记录文档和修订。用户式打开B触发真实`discardChangesDialog`，完成首张读图后才由预置、单次诊断回调在同一个活动框内调用`inspectFile(C)`（小号有效输入）。确认内部返回false且未递归弹框，再以正常桌控点击原框“放弃更改”。 | 原框身份/owner及回调前后仍同框、内部API被拒、无第二确认框；外层确认返回后旧A的已编辑文档/修订/dirty/undo保留，不替换B或C，外层陈旧请求无成功信号。记录原watcher回收、完整时间线及主窗后验。只覆盖代次变化子场景，不自动外推确认框内修改修订、关闭或系统结束路径。 |

H1的门闩阻塞的是**池内前置任务，使产品读取排队**，不能写成“产品reader已进入内部闸门”。gate-entered、请求watcher创建、B同步发布、release、watcher完成/销毁必须分名记录。产品没有公开callback-discarded信号，宿主不得伪造该事件；用API时序、精确watcher身份、信号计数和终态共同证明有限结论。`finished`观察槽的连接顺序也可能晚于产品回调，不把其时间戳冒充reader返回瞬间。

H2不对模态背后的主窗强发键。计划用宿主专属的排他续行文件作为一次性诊断触发：首图已读取后，原操作者写入本槽随机nonce、PID/FILETIME及场景ID；GUI定时器仅在完全匹配的活动`discardChangesDialog`上消费一次，再调用公开API。该入口仅编进独立宿主、无网络监听；不是绕过正式EXE的工具控制门。焦点/权限拒绝时禁止借它继续业务。模态出现前或不匹配时不执行，超时只取消并收尾。此机制须先离线测试防重放和错误身份零业务，不能直接在现场试错。

### 分阶段验收与退出要求

1. **离线准备，最多35分钟，末10分钟收尾：** 实现宿主与观测日志；复用`tests/EditingTests.cpp`的公开API测试顺序，但不照抄其无限`acquire()/waitForDone()`。offscreen验证H1/H2、错误nonce/重复续行、超时释放和取消分支。交付源码、测试、构建wait及完整manifest，协调审过后才派可见现场。此计划不表示已派实现任务。
2. **可见Windows现场，另立45分钟预算，末15分钟读图/退出/报告：** 同一Pi `cyxbmw/gpt-6.2-sol/high`唯一操作者；H1正对照、H1竞争、H2依次独立实例，前一个目标和直接持有者原wait到齐才开下一个。每个关键状态当场read，日志与截图互补，不能只读最终截图宣称中间顺序。
3. **单门/单框最长180秒，单实例最多8分钟：** 工作线程用有限期`tryAcquire`，GUI watchdog独立标记超时并释放；正常释放/超时/退场须有唯一原因并保持幂等。超时后的业务结果一律无效，不延期采样凑通过。GUI线程不长期等待信号量，排空线程池用短时非阻塞检查；只有排空后恢复原线程数。Qt线程池设置只影响宿主进程，不修改系统线程/调度策略。
4. 收尾先撤销待执行的诊断续行，释放所有门，取消拥有的诊断模态框，再正常关闭主窗；dirty时仅对合成工作副本按可见确认正常放弃。原创建者记录target wait，原owner记录直接持有者wait；若未能正常排空/退出，报告精确活动状态，不强杀未知进程或补造wait。最外层记录仅在确由原父持有并wait时采信。
5. 宿主失败、预算不足或服务中断后先停止新业务、保留原日志/输入/图，不重建冻结证据；下一段要明确新预算。临时材料按已核manifest清理，仅报告实际净释放。

**后续而非首轮：** Windows原生另存框内同步替换，须先独立校准该`#32770`模态期间Qt事件/定时器是否真正派发；未证明不得实施主方案、替换成Qt非原生框却称原生通过。加载中编辑提示、真实CLI作废、更多F3/LIB及最外层wait仍各保原范围，不随H1/H2计划自动关闭。

## 宿主第一阶段交付：十项offscreen已核，GUI仍待退场风险验证

宿主Task `task_40ed92ef6226/ctx_03f5b462d3ad`已交付，EXE为757760字节、SHA `1f13218297b60e3bb0e597fe9c1bf76f91554230aa191146d3402e8a83899d5d`。只读链接父同批库、只编宿主TU，H1-control/H1-race/H2、续行拒绝/重放及门/框超时共十个独立offscreen进程原wait均0。父完整审源码/构建/执行/审计脚本，核67项保护文件、最终构建源SHA与十场景事件链一致；qoffscreen实际加载，qwindows未运行。原第一版警告和早期H2收尾计数混入业务框的失败保留，不冒认可见现场通过。

父审另发现未被这些测试覆盖的静态风险：`tick()`退场分支直接`window.close()`进入脏板模态框，同一timer内的`closeUntil`检查可能无法在该调用栈尚未返回时运行；取消后`closeBlocked`提前return也没有独立截止。旧offscreen驱动自动点放弃，不能证明无人应答/取消后有界退出。必须先用独立救援计时器做红测确认，必要时分离关闭调度与watchdog，并复验原十项，才能放行GUI；这是宿主取证设施风险，不是产品主窗缺陷结论。

父回执`.local-analysis/acceptance-wave/ex030-host-offline-parent-check.json`，续段`ex030-reentry-host/shutdown-followup/`。第一版宿主和旧日志先冻结，子接续Task `task_257cd2dccc52/ctx_4bd98346e41d`仅离线，尚无修正交付。

## 可见宿主部分结果：正对照通过，H1仅限日志时序，H2未命中

Task `task_5dd78c1d99db/ctx_fbeb1e01f65c`三场景已结束。父实际核8张索引原图与读取载荷、RPC/事件链、63项冻结来源和三目标原Popen wait：control=0、race=0、modal=1；读图8张中7张载荷逐字节等同原PNG，宽控制窗1张由reader缩为JPEG，原PNG及缩图摘要分存。3个直接持有者相对外层启动者的原wait未采集，不追认。

control可见正对照成立：父看到A.PCB五图元/三走线、外部A.NET、GND及U1-1/U1-2唯一匹配，缺失/歧义/冲突0，目标wait0。race里主窗及控制窗同次证据显示A读期间busy与open/save禁用；日志表明inspect(B)在门仍关闭时成功，随后release、A watcher同身份finished/destroyed，post-drain B clean、无NET、零board/net成功信号，目标wait0。父实读的race-control截图仅是控制窗后验，**没有B主窗后验图**；因此只结诊断API事件顺序的限定观察，不写成实际看到B产品画面、正式EXE CLI自然竞争或严格现场完整通过。

modal实际父读图显示误先选了U1内部走线，移动命令禁用；后续选中正确底层自由FT（600,100）→(900,100)、宽12、extra42，但没在180秒内提交移动。事件终止于`move-timeout`，A仍clean/revision2，无B请求、确认框、续行、inspect(C)、旧确认拒绝，目标wait1。因此H2未命中，不是产品失败。

准备门违规如实保留：派单后十分钟准备期限14:20:35 UTC，control在14:34:56启动；超时约3分48秒仍继续三场。race/modal各动作没有每次都独立保存PID/FILETIME/焦点守卫；仅有整体driver白名单、每次调用时守卫及RPC实际目标窗口记录，不能称每动作完全严格。工具拒绝后无额外输入通道；`app_not_found`按原回执保留，不用推算退出。无正式EXE、原生另存、F3或AUTOTRAX。候选和父/旧证据保护通过，无产品构建或修改；原报告`ex030-reentry-host/live/delivery.md`，父审`.local-analysis/acceptance-wave/ex030-host-live-parent-check.json`。

本项仍开放。若另行继续，限定为一个新的H2单场景，而非重跑正对照/H1；先调整为5分钟准备门并做无产品试预演，准备时间一到仍未满足槽/守卫清单即不启动。需明确选中独立12mil FT→提交移动→dirty/undo→业务B确认→原框内一次性inspect(C)→旧A保留，记录每动作PID/FILETIME/HWND/前景、原图、目标/holder/最外层owner原wait。预算另立，时间不足就收尾。现有H1限定结论不受H2缺失影响，EX-030未整体通过。

## H2 单场景恢复：准备门未过，未启动现场

用户明确要求重试后，原Pi/原Task收到恢复消息；旧会话连续502、零工具调用，modal-followup槽不存在。恢复Pi会话记录仍为`cyxbmw/gpt-6.2-sol/high`。协调独立复核预检：从恢复05:25:49 UTC起，准备硬截止05:30:49；子决定05:31:17，超门约29秒，正确拒绝启动。目标启动0、桌面RPC 0、续行0。74项父/候选/旧模态及冻结材料摘要一致，输入659字节；进程快照仅有预检Python自身，排除后无目标/owner残留；旧modal目标历史Popen wait1不变。本轮无新目标或holder原wait，快照不冒充wait。

具体阻点已经读源码/driver确认：H2没有支持modal-followup新槽的launch/guard/child/authorize链；action从当时foreground自行推导HWND，不把明确预期主窗/owner身份、动作白名单和deadline绑定到每个RPC；当前执行链也没有符合该场景的holder/外层wait采集。现场需求不能靠复用`live/slots/modal`旧槽、修改旧证据或使用未审桌控回调解决，故准备门失败而停止。旧H2现场原180秒`move-timeout`未进确认框事实保持。

子交付`live/modal-followup/delivery.md`及`preflight-failed.json`；会话及报告中绝无可见产品输入。后续只在新忽略目录离线设计/模拟严格新槽、显式预期HWND/owner/action/deadline守卫及Popen holder等待；先协调审查，未审前绝不恢复H2现场。spec`.local-analysis/acceptance-wave/spec-ex030-h2-runner.md`，派发尚未建立。EX-030仍开放。

## 离线strict runner先决项：新派发服务连续502

H2恢复Task `task_ac09f86f9a5e/ctx_0f333b8b06e7`的5分钟准备门已超时拒绝启动，报告`live/modal-followup/preflight-failed.json`。离线driver先决项Task `task_f53c467f1ac6/ctx_49d160d1b6de`在Pi收到05:46:53 UTC任务后连续4次cyxbmw 502至05:48:36，零工具调用；新`ex030-h2-runner/`目录未建立。派发当时仍ready/live-idle，协调停止自动重试。没有runner代码/测试，也无新增H2现场。此错误不改变前一H2预检失败结论；原产品、候选、H2历史槽只读保留。

<a id="ex030-strict-runner-audit"></a>

## strict runner首轮交付：mock 12项通过，父审要求窄修

由于接手会话明确禁止恢复旧provider session，协调在独立新Pi会话/工作树重新派发离线任务`task_d927d745b429/ctx_eae1e96c1b53`。首turn在工具前502；协调只对该新Dispatch发送一次恢复消息，后续worker交付成功。父核新会话JSONL实际模型/推理事件为`cyxbmw/gpt-6.2-sol/high`；11项manifest成员摘要和大小与磁盘逐项一致，`python -B -m unittest -v`原退出码0，12项模拟通过。证据`ex030-h2-runner-resume/.local-analysis/isolated-acceptance/ex030-h2-runner-restart/`；首版本地开发测试失败快照保留，最终结果不覆盖它。

首版的普通动作入口未强制消费一次性续行凭据，模拟等待次数也未绑定到创建者和目标。fix1 补了两者，15 项模拟通过，但对主窗发送放弃命令仍会调用一次模拟 RPC，路径检查也遗漏了证据根及其祖先。fix2 将放弃限制到有明确所属主窗的确认框，增加重解析点检查和固定续行声明，16 项通过。协调仍能以全零或空白身份触发一次模拟调用；路径预检也不等于独占创建。fix3 的首次请求在 2026-12-12 07:19:42 UTC 后连续四次 502，未调用工具。上述版本、失败记录及旧现场均保留。

<a id="ex030-h2-offline-review"></a>

## H2 运行器复核：身份、截止、回执及两级等待

用户要求继续后，于 09:47:00 UTC 在同一独立 Pi 会话以新十分钟预算恢复 `task_840e389e4df4/ctx_51e288cbdd14`，09:50:31 前交付。实际模型为 `cyxbmw/gpt-6.2-sol/high`。协调逐项核对首版、fix1、fix2、fix3 共 32 个清单成员的文件集合、大小及 SHA-256；fix3 自带 23 项单测退出 0。无效进程和窗口身份在调用检查器前拒绝；两方争用同一槽时，模拟创建器必须精确返回 `True` 才可启动。不是先查目录不存在就启动。

| 使用同一组独立输入的版本 | 19 项检查结果 | 适用范围 |
| --- | --- | --- |
| fix2 | 5 项符合、14 项不符 | 包括无效进程、窗口、等待身份，以及下列四项 |
| fix3 | 15 项符合、4 项不符 | 续行消费中到期、无效截止值、普通和续行各一个失败回执带正确窗口号 |
| 协调修订版 | 19 项全部符合；另有 26 项单测通过 | 仅模拟；各组用例有重合，不合并计数 |

协调副本在消费一次性凭据后复核进程、窗口、焦点和截止；消费后失效不退还、不补发。只接受有限时间值、未到期、无错误、显式 `ok=true` 且返回的整数窗口号精确相符的归一化回执。已调用但超时、应用消失或结果不明时保留原响应和不确定状态，不能报零输入或成功。此规则尚未证明真实桌面工具的原始响应一定能归一化。

### Windows 本机探针（非宿主）

在协调树自己的临时目录中用两线程屏障使两方同时通过只读检查，再争用同一新目录的 `mkdir(exist_ok=False)`。正常和故意非零两轮各只有一方取得目录并启动。复用 `tools/async_product_client/process.py` 的 `OriginalHandleApi`，外层 Python 等持有者、持有者等短命 Python 目标，核对创建时原对象、句柄、PID、出生 FILETIME、子进程自报及结束顺序。目标/持有者的原始等待分别为 **0/0** 和 **17/17**。这是同一受控目录下的排他创建，不是对任意父路径并发替换的保证。

禁用可见入口的启动器另核 63 项保护文件、冻结宿主和源码、四个输入，共 69 项；过期、未授权现场、错误摘要、错误槽、重复启动五项均拒绝。实际运行的仍是 Python 测试进程，非零 17 在两级均保留。以上不能补造此前宿主的持有者或最外层 Pi 退出回执。

### 冻结宿主的真实操作约束

源码 `host.cpp`（`07f8fd04…`）与可执行文件（`251b0965…`）经复核。可见 H2 只通过真实产品菜单移动 A 中的独立走线。`tick()` 观察到 dirty、可撤销且移动框已关闭，就会记录 `dirty-from-move` 并自动请求一次 `B-discard`。**不得再手工打开 B**，也不把移动后、请求 B 前的独立截图作为准备条件。旧 offscreen 样本两事件相隔 42,900 ns，仅说明该次顺序；移动目标、位移及最终几何仍须实图核验，日志中的文档身份不能代替几何。

续行不是桌控命令。宿主在 `discard-active` 后写出仅含 `nonce/pid/birth/scenario` 的预期文件，窗口号和所属关系另从同槽事件及实时窗口取证。首图实读、身份和期限都满足后才能一次性发布 `continue.json`。宿主将其无覆盖改名为 `continuation-consumed.json` 后还会验证内容、活动框和期限；文件存在或改名不能代替 `nested-inspect-return` 的拒绝结果。核同框、原确认的放弃选择、同一 B 观察者完成并销毁、A 文档/修订/历史保持及零成功信号，且退场须无超时、原等待为 0。协调回放旧 offscreen 正例符合；旧 Windows 移动超时、离线混作可见、非零退出和四个内存变体（错观察者、同框失效、修订变化、重复 B）均被拒绝。**未新增可见 H2 结果。**

本机证据：子树 `ex030-h2-runner-resume/.local-analysis/isolated-acceptance/ex030-h2-runner-resume-fix3/`；协调树 `.local-analysis/acceptance-wave/` 下的 `h2-reviewed/`、`ex030-h2-*-parent*.json`、`h2-os-probe/`、`h2-launch-dry/` 和 `check_h2_event_order.py`。仅本机核验，不纳入产品依赖。

<a id="ex030-h2-transition-review"></a>

### 从动作投递到窗口后验：离线适配与待校准项

`task_6c74b68fde81/ctx_0e0c2e8afc43` 于 2026-12-12 10:01:01 UTC 开始，四次 502 后沿同一 Pi 派发恢复，10:17:42 已交付。协调核对 12 项清单和两条原始退出码 0。子树 `.local-analysis/isolated-acceptance/ex030-h2-adapter-preflight/` 包含 16 项合成回归和独立历史重放。Windows 合成文件验证了先关闭临时文件再同目录无覆盖发布；标记保留以防消费后再次发布。发布、宿主改名、同框拒绝 C、业务成功和真正退出分开确认。校准时首次 Windows 文件时间比较和历史回执解析失败均保留，不视为产品失败。

七份旧回执中四份目标窗口号和 PID 相符，但原工具标记为 `synthetic_input/unverified`，仅确认投递；另三份（一次控件不存在、两次应用不存在）为未知。旧主窗快照 `0febc47c` 中选中 U1 内部线，移动菜单子项明确禁用；`9d6e780c` 显示源行 4、底层自由线、12 mil、附加字段 42，菜单已折叠。两者不能拼成可执行证据，且两份快照都没有明确的 `focusedElementId`。

协调侧使用独立副本补充限定的后继窗口检查：保持目标进程、每步前景和焦点核对；点击后须有新快照并按阶段检查菜单命令、移动框、ΔX/ΔY 回读、自动 B 的原确认框、原 A 保留及不同的退场框。移动走线提交后 `publishWorkingDocument()` 会清除选择，不能拿旧选择面板冒充移动后几何。中间修订因丢失活动框绑定、错误时点检查业务终态而出现 1 失败和 1 错误；修正后 25 项全部通过（含原 16 项，合成演练到退场框出现为止），另有 6 项窗口模拟通过。真实窗口探测尚未接到执行链；实际 Qt 菜单归属、控件焦点、缓存快照有效性及原图实读授权必须独立核验，不能直接开启 H2。

<a id="ex030-popup-contract"></a>

### 为什么不能等菜单“自行拿到前景”

产品 `MainWindow::createMenus` 使用非原生菜单栏；键盘入口 `showLegacyMenu` 也对同一个菜单调用 `popup()`。Qt 6.12.0 [QMenu 构造函数](https://github.com/qt/qtbase/blob/v6.12.0/src/widgets/widgets/qmenu.cpp#L1739-L1747)把它创建为 `Qt::Popup`。Windows 插件[构造顶层弹窗时不使用父句柄](https://github.com/qt/qtbase/blob/v6.12.0/src/plugins/platforms/windows/qwindowswindow.cpp#L789-L799)，[更新 transient parent 时也直接返回](https://github.com/qt/qtbase/blob/v6.12.0/src/plugins/platforms/windows/qwindowswindow.cpp#L1939-L1947)。[显示弹窗用 SW_SHOWNOACTIVATE](https://github.com/qt/qtbase/blob/v6.12.0/src/plugins/platforms/windows/qwindowswindow.cpp#L2031-L2041)，[置前用 SWP_NOACTIVATE](https://github.com/qt/qtbase/blob/v6.12.0/src/plugins/platforms/windows/qwindowswindow.cpp#L1355-L1363)。Qt 对象归属不等于 Win32 的 GW_OWNER；窗口位于最上层也不代表它是系统前景。这与[重连后实际观察到的独立菜单窗口](#ex030-qt-foreground)一致，不是多等一个采样周期就能保证改变的关系。

当前适配器要求菜单目标本身为前景、由主窗直接拥有；独立校准的拓扑不符合要求。另对此前并行计时的源日志、窗口记录和预检摘要离线复核：菜单阶段 50/50 个样本均为无 owner、控制窗在前景，实际弹窗句柄 852346 与线程焦点 656518 不同；用原身份和句柄检查 `binding_ok` 得到 false（`ex030-h2-current/menu-contract.json`），未发送动作。不能把“同 PID 无 owner”、主窗树内同名 QAction 或另一个窗口的索引当成授权。后续要先在独立校准中验证同一 GUI 线程的实际前景、Qt 活动菜单与主窗菜单对象的唯一对应，再判断是否存在同时符合现场约束的正常入口。未验证前不向该菜单发动作，不添加替代投递通道，亦不将此限制外推为“产品菜单不可用”。

<a id="ex030-qt-native-calibration"></a>

### Qt 6.12.0 独立窗口校准：线程焦点不等于系统前景

2026-12-12 的 `task_4a477c97ebe6/ctx_03b39757924f` 首次收到四次 502，无工具调用。原 Pi 会话在原 20 分钟内恢复并交付。构建包装器首次因缺少父目录退出 1；目录修正和阶段计时调整后的两次实际编译均退出 0。单次运行仅链接 Qt 和系统库的独立校准器，按自身定时器显示各窗，未发送键鼠输入。校准器 PID 7192、创建 FILETIME `134415615461017032`，原等待为 0；**采集器退出 1**。首次读取前发现前景不属于本实例，零条 Orca 窗口 RPC、零张截图。没有桌控拒绝回执或模型读图结果。

协调核对 25 个清单成员及 243 条日志（主窗 46、双窗 50、菜单 49、移动框 48、放弃框 49、关闭 1）。以下结论仅限该独立、非前景样本：

| 观察 | 对 H2 的影响 |
| --- | --- |
| 所有样本均未观察到本进程处于系统前景。双窗阶段 GUI 线程焦点指向控制窗。 | 单独显示主窗时也未取得前景，不能断定控制窗抢走焦点。 |
| 49/49 次活动 `QMenu` 有独立 HWND，`GA_ROOT` 为自身，`GW_OWNER` 为空，线程焦点仍在控制窗。 | 现有“菜单必须由主窗直接拥有”的动作条件无法由该样本满足。不能改为接受任意无 owner 窗口，也不能混用主窗和弹窗的索引。 |
| 移动框与放弃框的 owner 均为主窗，root 为各自对话框。Qt 焦点分别是 X 字段和默认取消按钮，均无独立原生 HWND。 | 顶层 HWND 不证明字段焦点。需从当前控件树核对字段归属、焦点和数值。 |

协调侧 `h2-bridge/` 现有 38 项离线检查通过（含原 25 项，以及读图绑定 5 项、历史快照或几何 5 项、创建者绑定 3 项）。旧样本中同一菜单入口的索引从 90 变成 85；A、B、C 摘要相同，仍须核路径。合成读图回执不替代指定模型实读。UIAutomationClient 仅验证能加载，未向真实窗口查询。前景下菜单与主窗的关系、UIA 字段、缓存代次和 500 ms 新鲜度仍未知。

15:14:57 和 15:16:39 UTC 查询协调进程所在的 Windows 会话 2，`WTSConnectState=4`（`WTSDisconnected`），输入桌面不可核。两次快照都晚于校准器退出，不能据此断言先前未取得前景的原因。启动器在占槽前及创建进程前检查会话编号、活动状态及 Default 输入桌面。4 项会话模拟通过，真实状态查询按预期退出 1、不就绪；独立 Python 探针两级保留退出码 17。**没有启动 H2、产品或旧软件。** 重连后仍须验证实际前景，不能凭会话活动直接放行。

证据：子树 `ex030-h2-runner-resume/.local-analysis/isolated-acceptance/ex030-qt-calibration/`；协调树 `.local-analysis/acceptance-wave/` 下 `h2-qt-parent-check/result.json`、`h2_session.py`、`h2_guarded_launcher.py` 和 `h2-session-probe/result.json`。旧采集槽只读。

<a id="ex030-h2-snapshot-time"></a>

### H2 快照时限与独立回执：只完成离线核验

2026-12-13 09:45:22 和 09:51:35 UTC，协调进程所在 Windows 会话 2 仍是 `WTSDisconnected`，输入桌面未知，预检两次退出 1。未启动校准器、宿主或产品，未发桌面请求，未占用新的 H2 现场机会。

原适配器 38 项测试通过，但新增首批 9 个合成用例有 7 个不符合预期。例如同一快照在第二次检查时换上新时间，已过 500 ms 仍调用模拟动作或发布隔离测试文件；另有动作尚未返回就采集的画面、动作自带的快照被误作后验。读图绑定另有 4 个反例：带动作、无截图状态、跳过截图、截图窗口号不符，原检查均未拒绝。

协调副本采用以下约束：

- 动作和续行使用同一场景的快照记录。以取样请求开始时的单调时间为准，复查进程、窗口与焦点不重置时间或索引。调用前再核年龄不超过 500 ms 且未到阶段截止；新代次也不接受早于上一取样的时间。
- 转场验证要求动作回执有快照号。后验须另取新快照，取样不得早于动作返回。已发送但缺少证据时记为未知并停止，不补发。仅模拟同窗投递的旧接口不证明转场。
- 确认图必须是独立只读回执，截图状态为 `captured`，截图元数据和快照的窗口号相同，并核进程、原图和实读回执。回放旧 `orca-rpc-replay.json` 中 8 份含快照的 JSON：4 份符合独立截图回执格式，3 份附带动作，1 份明确跳过截图。选中自由走线的 `9d6e780c` 是动作回执，可研究当时的属性，不作为新的独立后验。旧日志没有完整的单调请求区间，不能推算真实 500 ms 可行性。

中间回归有 1 个旧正例跨适配器复用了同一代次，改用新代次后仍保留重复拒绝断言。51 项通过后另补两项反例（异号旧时间、回执缺代次），两项均先失败再修正。最终 `python -B -m unittest -v` 通过 53 项，退出 0。原 `h2-bridge/` 的 10 份 Python 文件摘要未变。协调树 `.local-analysis/acceptance-wave/h2-bridge-time/` 保存副本、各次日志和退出码、`session.json` 与 `manifest.sha256`。只验证了离线逻辑；重连后的采集端仍须实测能否取得独立快照并及时复查焦点，不能以本轮合成时钟放行 H2。

<a id="ex030-qt-foreground"></a>

### 重连后的独立 Qt 窗口与实测时限

2026-12-13 用户重连后，协调及执行进程核实会话 2 活动、Default 输入桌面可读。`task_2bc767330df6/ctx_481c556d2b34` 在首次工具前连续四次 502，同一派发收到一次恢复消息后在原 20 分钟内交付。10:27:56 至 10:28:46 UTC，仅独立校准器一次，原始等待为 0。采集器在移动框独立 UIA 读失败时停止，原始等待为 1。协调复核 74 项清单、245 条 Qt 日志、9 份精确窗口读回执及对应指定 Pi 的 read 调用、载荷与归档 PNG 摘要。未发输入、未开宿主。

- 主窗自然成为前景，控制窗显示后系统前景转到控制窗。菜单阶段 49 个样本均保持控制窗前景。独立弹窗有自己的 HWND、无 owner、自为 root。精确读弹窗时命令索引为 1；同阶段读主窗，树中也列出该命令（索引 11），但主窗图未显示弹窗。可读取后台窗口不代表可以点击；两套索引不可互用。
- 移动框拥有者是主窗。Qt 焦点为 ΔX；两份 Orca 树均见 ΔX、ΔY 的值为 0，但 9 份 Orca 回执的 `focusedElementId` 均为 null。放弃框阶段只有 Qt 自报：默认和焦点都是取消。不能把 Qt 对象名或对话框前景当作 UIA 字段焦点。
- 两次同窗采样的 PNG 字节分别相同，9 份回执共 5 种图像内容，但 RPC 和快照编号都各有 9 个。从各自请求开始到核完，首份主窗图 1722.443 ms，其余 8 份为 393.902–468.240 ms。从首份请求开始到第二份核完，主窗、控制窗、菜单、移动框分别为 2150.206、853.253、843.184、907.940 ms。若连续取两代，第一份均已过 500 ms。不得重置时间或放松限制；单份索引配及时的独立身份复查仍待验证。

**UIA 失败发生在解析脚本时。** 现场使用 Windows PowerShell 5.1.26100.10248（默认代码页 936），此前只以 PowerShell 7 预检。原 `bound_uia.ps1` 是无 BOM 的 UTF-8；5.1 解析器报告 5 处错误。用现场相同的解释器、路径与参数前缀，仅执行 `-Mode check` 即退出 1，标准输出为空，标准错误 2362 字节、SHA-256 `2224510961d4db2d96ebd31b410a1db1e866badbcf0bb3c44676b2a4b233b428`，与现场失败记录一致。独立副本只加 UTF-8 BOM 后解析错误为 0、同一命令退出 0、`query=false`，并未查询窗口。后续必须用正式采集同一解释器和脚本预检；这次失败不能用来判断 Qt 是否提供 UIA 焦点。

子树 `ex030-h2-runner-resume/.local-analysis/isolated-acceptance/ex030-qt-calibration-foreground/` 保留原始记录与图片。协调树 `.local-analysis/acceptance-wave/h2-uia-precheck/` 含 `check.py`、`result.json` 和只加 BOM 的脚本（SHA-256 `9ab6ea7ffc9ca43c1ebe54822c79736fdd0846595517c93805f917127cd283a3`）。

<a id="ex030-qt-focus"></a>

### 两个模态框的焦点与跨来源时限

2026-12-13 `task_f1a80ccb6d30/ctx_418de3e841af` 首轮工具前四次 502，原派发恢复后在原时限内结算。独立校准器 10:40:21–10:41:11 UTC 自然退场，校准器与采集器原等待均为 0。协调核对 56 个清单成员、245 条 Qt 记录、两次绑定查询和两次窗口读的原回执、两份 Pi 实读图片载荷与原图 SHA-256。无菜单 RPC、无输入、未启动宿主。Windows PowerShell 5.1 使用同一 BOM 脚本完成预检及真实绑定查询。

| 独立窗口 | 本次能证实的初态 | UIA / Orca 单路核完（ms） | 整段（ms） |
| --- | --- | ---: | ---: |
| 移动 | `moveDeltaX` 的 `HasKeyboardFocus=true`，`moveDeltaY=false`，两个值均为 0 | 455.394 / 1463.023 | 1924.417 |
| 放弃 | 「取消」有键盘焦点，「放弃更改」没有；Qt 另报默认按钮为取消 | 438.733 / 480.997 | 923.862 |

两框的原生前景是各自顶层窗口，子控件 HWND 均为 0，Orca 的 `focusedElementId` 均为 null。单独绑定 UIA 补足了初始焦点证据，但从首路请求开始到第二路核完，即便去掉首尾开销也要 1920.583 / 921.698 ms，**均不能作为同一 500 ms 内的动作依据**。不允许从第二路返回重新计时。读图取证与实时索引核对用途不同；`--no-screenshot` 只读树不能替代任何要求的原图或读图授权。

受保护的 `src/ui/MainWindow.cpp`（SHA-256 `304464ce…`）与校准器不同：两边都有 `moveDeltaX/Y`，但产品标签还标明整数与方向，移动按钮位于 `QDialogButtonBox`；放弃框按角色添加按钮，未设置校准器的 `discardButton`、`cancelButton` 对象名。不能搬用校准器的完整 AutomationId、索引或画面。字段切换、动作可达性、菜单前景与退出路径均未据此验证。

执行树 `.local-analysis/isolated-acceptance/ex030-qt-calibration-focus/`；协调树 `.local-analysis/acceptance-wave/h2-uia-precheck/` 的 `check_focus.py`、`focus-result.json`。`timed_tree.py` 的 7 项离线检查通过，包含一份真实旧无图主窗树、此次两框字段及合成无图、时限和错误样本；尚不能由此判断并行读耗时。

<a id="ex030-uia-preload"></a>

### 两个模态的预热后单次采样在 500 ms 内，主窗首读过期

2026-12-13 13:21:41–13:22:31 UTC，沿 Pi `01a26f73-5137-7130-a0e0-22526c8ba452`、`cyxbmw/gpt-6.2-sol/high`。复用同一独立校准器 `ef99cf40…`，各窗口只读一次，**不是操作许可或 H2 实测**。只改变 PowerShell 侧的准备方式：为每个模态分别预先创建单次进程，加载原 BOM 脚本与 UIA 程序集；就绪时没有给它目标 PID、出生时间或 HWND，回执为 `query=false`。每组从发布并发请求前统一计时，在此之后才通过管道一次性传入自有目标。Orca 仍按 PID 和窗口号读取无截图树。两路返回后交叉核对字段、焦点、前景、窗口与输入干扰，最后一次守卫和线程归队都在计时内。没有重置旧快照时间。

| 阶段（ms） | 创建助手至就绪 | UIA / Orca 请求至返回 | 共同起点至核完 | 从创建助手至核完 |
| --- | ---: | ---: | ---: | ---: |
| 主窗首次读取 | — | — / 1229.352 | 1231.426（单路，过期） | — |
| 移动 | 300.040 | 173.589 / 407.425 | **416.975** | 718.559 |
| 放弃 | 286.745 | 139.794 / 381.595 | **390.362** | 678.714 |

从发送身份及 Orca 创建返回两者中的较晚时点算起，至任一路先返回，分别重叠 167.644 和 133.542 ms。两组实际观察满足时限，但若等到需要用结果时才开始建助手，总成本均超限。与[上次并发结果](#ex030-qt-timing)相比只是各一个样本，不能据此推断稳定性；仍必须按每次原始请求时间判定，主窗首读不得用于动作。

移动框 ΔX 有焦点、两值均为 0；放弃框取消有焦点且为默认按钮。三份 Orca 树焦点字段均为空，焦点来自绑定 UIA 及同阶段 Qt/线程记录。菜单阶段 50/50 条自报均为控制窗在前景、菜单无 owner，符合[Qt 弹窗约束](#ex030-popup-contract)。未向控制窗或菜单发送桌面查询，未做字段切换、键鼠输入、截图或可见 H2。校准器与采集器原等待 0/0；BOM 检查和五条读取命令均为 0，退出后无同名目标。Qt 自报 windows；本轮未取进程内插件路径。

协调复核 `ex030-h2-current/warm-test/manifest.json` 66 项文件、9 个引用、245 条 Qt 日志、实际运行工具回执 `af36a31b/57194b57` 和各路原等待，按原始时钟重算，见 `check_prewarm.py`、`prewarm-result.json`。初版预热在此 Windows PowerShell 5.1 环境找不到 Get-FileHash，未就绪即退出 1，未查询窗口；新副本用 .NET SHA-256，关闭管道和非法请求均按预期退出 24。采集后审计的引号、关闭行计数和主窗时限断言偏差已在原报告中保留，只用同一批原始日志纠正，未补跑。

<a id="ex030-qt-timing"></a>

### 并行读取无截图树与 UIA：两个窗口均超过 500 ms

2026-12-13 `task_226f1ce147b3/ctx_b01e922d8508` 首轮工具前四次 502，同一 Pi 收到一次恢复指令后在原时限内交付。10:55:27–10:56:17 UTC 只启动一次独立校准器。协调核 57 项清单、245 条 Qt 自报、3 份无截图树、2 份绑定 UIA、BOM 预检以及原始等待。校准器、采集器和各条命令原 wait 都为 0；未发输入、未截图、未启动产品或 H2。主窗首次读取从请求至核完 1472.611 ms，不能作为动作依据。

两路各自复核 PID、创建时间、窗口号、前景、焦点所在顶层、owner、会话和输入干扰；移动框 ΔX 有焦点且两值均为 0，放弃框取消有焦点。各阶段下表单位为 ms；请求跨度从最早请求开始至较晚命令返回，含进程创建和等待。重叠按单调时钟区间交集计算，不代表 CPU 执行时间。

| 阶段 | 起点至首请求 | UIA / Orca 请求耗时 | 重叠 | 请求跨度 | 较晚返回至结束 | 总计 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 移动 | 2.653 | 511.377 / 494.390 | 494.390 | 511.377 | 7.226 | 521.257 |
| 放弃 | 4.130 | 530.269 / 553.119 | 517.058 | 566.330 | 6.681 | 577.141 |

两组仅请求跨度就已超限。移动框 Orca 虽在 494.390 ms 返回，该路核完时已达 500.774 ms。不能把较快单路、重叠时长或进程正常退出当作动作条件成立。与串行截图试验相比，同时改变了并发与截图策略，且每框只有一次样本，不能单独归因或外推稳定性能。

**无窗口对照。** 协调用相同 Windows PowerShell 5.1、同一 BOM 脚本，只运行 `-Mode check`（所有响应 `query=false`、字节摘要一致）。三次独立启动到校验并退出分别为 314.963、334.979、326.537 ms；另一进程首次加载至就绪 361.879 ms，此后在同一进程内按固定顺序经管道请求三次，读回并核验用时 13.897、6.238、5.192 ms，最后原等待为 0。后者不含首次加载与末次退出；没有查询窗口，不可直接从真实耗时扣减这段差值。下一步只考虑预加载程序集而不提前读目标的方案，保留原计时、身份和期限检查；放弃框 Orca 单路本身也超限，仍需独立解决。未改变方案前不重复窗口试验。后续另见[单次预热、双路实际时限](#ex030-uia-preload)。

执行树 `.local-analysis/isolated-acceptance/ex030-qt-calibration-timing/`，协调树 `.local-analysis/acceptance-wave/h2-uia-precheck/` 中的 `check_timing.py`、`timing-result.json`、`check_cost.py`、`check-cost.json`。无图快照不用于图片验收。

## 退场续段：风险已复现并修正，限定可见验收获准

Task `task_257cd2dccc52/ctx_4bd98346e41d`在旧宿主派生探针中缩短截止并加独立救援，保留旧关闭逻辑，实际复现无人回答时同timer未触发期限、取消后closeBlocked持续等待。两个红测均由救援正常关闭、原wait1；不是产品崩溃。新宿主将close异步调度，使用独立单次watchdog，到期锁定失败码并只对本宿主拥有的合成脏板确认执行诊断失败收尾。新无人应答/取消后期限两项均wait1，正常放弃wait0，原十个offscreen场景重新通过。原1f13 EXE仍在原路径，源码/原final/build-4集合另以original.zip逐成员核验保留。

新宿主760832字节、SHA `251b09655960538240cb057e639aa545afcf34ca3d5c11e8458550fd2faba6ba`，路径`build/ex030-reentry-host/green-build/ex030-host.exe`。父独立核243项历史/父/输入、归档成员、构建来源及原等待，回执`.local-analysis/acceptance-wave/ex030-host-shutdown-parent-check.json`。超时的wait1不记业务通过；480秒规则依赖健康事件循环和预期模态，对未知框/后台不排空不保证硬退出。父产品未变，尚无可见Windows结果。

据此批准同一操作者在冻结新宿主上串行验证正对照、H1同步接管和H2模态失效；沿既定45分钟预算和原wait/实读图片约束。仅新建必要可见启动适配，不直接改offscreen启动器的平台；实机qwindows与HWND/owner仍须本轮核。新证据`ex030-reentry-host/live/`，不外推正式CLI自然竞争或原生另存。

## 历史候选374b1d7：原现场记录

本工作在 `verify/parallel-save-hardening` 独立分支，只修改本报告和自有 `.local-analysis/parallel-save-hardening-live/`，未修改根 CMake、`src/`、`tests/` 或其他工作树。父代理完成产品集成与正式全量测试，本报告不把父测试当作本代理新跑。

## 固定候选与模型证据

父冻结 manifest 为 `main-2/.local-analysis/parallel-development-20261103/candidate-freeze.json`。通过 `git archive` 导出指定提交后，355 项大小与 SHA-256 全部匹配；29 个历史 Python/文档文件的归档为 CRLF、父 manifest 为 LF，仅转换换行后匹配，逐项转换记录保留，`src/` 与 CMake 无此差异。实际宿主链接该快照真实 `pt_ui`，本树早期 `0655a00` 未作为候选。

Release 配置和编译由原 Python owner 逐步记录真实 `wait=0`，耗时分别为 4.19 秒、30.01 秒，回执 `build-exit.json`。宿主 SHA-256 为 `72777cc666cbdfe93452b34cf61f9279636ff44318b2b3120b2e309993776181`。首次冻结 assert 失败后误启动的 build owner 仅因快照清单缺失而退出，未执行 CMake；最终候选实际配置/编译一次通过，该准备失败原记录保留。

Pi 会话 `01a19fa1-5219-7342-9ee0-3e6eb23772b4` 的原始 model/thinking 事件为 `deng/gpt-6.1-sol`、`high`，具有相同模型 assistant 和 `isError=false` 成功工具记录。18 张原 PNG 均由本会话实际 read；最终审计逐张核对 RPC SHA、磁盘 PNG SHA、成功工具 image 块解码字节 SHA 完全一致，零缺失或摘要不符。截图主窗为 1722×1306，小于图像缩放阈值；菜单截图 225×213，不用缩图推定原图摘要。

## 真实现场结果

诊断宿主明确显示“产品新增未开放”，复用旧 `freeze_source.py`、`rpc.py`、`launch_owner.py` 和严格 reader 检查工具。全局线程池设为一个线程，两道 `QSemaphore` 控制真实读取顺序；按钮仅调用公开 `MainWindow` API 和产品 QAction，不触碰私有字段、不直接标记 dirty 或保存点。状态只读文档、修订、dirty、历史、动作以及真实 watcher/`boardLoadFinished`。

| 实际检查 | 可观察结果及原图 | 结论 |
| --- | --- | --- |
| 载入 INPUT、已有 FT 移动 | `s01` 两条 FT、clean；实际移动后标题带星号、dirty、Undo 可用 | 通过 |
| 读取排队期间继续编辑及历史 | `s03` A 阻塞、打开/另存禁用；`s04` 再移动；`s05` Undo 后 Redo 可用；`s06` Redo 回已编辑几何 | 通过 |
| 后台读取失败保留 | `s07` 真实失败状态，watcher finished/destroyed=1、载入回调=1；INPUT、dirty 和 Undo 保留，打开/另存恢复 | 通过 |
| 同步失败 inspect 使旧读取过期 | `s08` A 仍阻塞时同步 inspect MISSING 返回 false，原文档及历史保留，打开/另存立即恢复 | 通过 |
| 旧回调不能解锁后续 busy | 固定顺序 A→旧 OTHER→B→后续 MISSING；`s09` A 已结束、B 阻塞、旧 watcher finished/destroyed=2，但业务回调仍1，打开/另存仍禁用；当前 INPUT 不变 | 通过 |
| 后续读取正常结束 | `s10` 释放 B 后 finished/destroyed=3、回调=2，失败保留 dirty/历史，动作恢复 | 通过 |
| 关闭取消及旧读取丢弃 | `s11` 真实放弃确认框；`s13` 点击取消后 INPUT dirty/历史保留，动作恢复；`s14` 释放旧读取，destroyed=4而业务回调仍2，当前文档不替换 | 通过 |
| 真实主窗另存新文件 | `s15` 实际点击显式 API 按钮，发布全新 HARDENED-SAVED，clean、Undo 保留，来源仍 INPUT、最近输出单独记录 | 通过 |
| 保存点 Undo/Redo | 菜单 Undo 已实际调用，`s18` 菜单关闭后读图 dirty=1、Redo=1；`s19` 通过诊断按钮触发真实产品 Redo QAction 后 clean、Undo=1 | 通过 |
| 真实重开输出 | `s20` 点击重开，标题及来源 HARDENED-SAVED，clean、Undo=0/Redo=0，两条 FT；严格 reader 独立复核 Loaded 身份2/4及几何 | 通过 |

本次起点为 `(100,100)→(400,500)` 的首条 FT，三次实际移动累计 `(75,90)`，最终为 `(175,190)→(475,590)`；第二条 FT 保持 `(600,100)→(900,100)`。原件未写回，工作历史在失败/取消路径保留，只有真实重开成功才建立新的 clean、无历史文档。

## 文件字节与摘要

| 文件 | 字节数 | SHA-256 |
| --- | ---: | --- |
| INPUT.PCB | 74 | `0d0bec3a1975a44182dbe8abf7071c6e1f3d2ce6a5859acaebdc28a4178c189e` |
| OTHER.PCB | 39 | `f0a55abedfdc2e250a1136cc169d2d1f8a0189626e029622bd84a72b77676eab` |
| HARDENED-SAVED.PCB | 74 | `51dbf589b06cc7b6fdd1d24b20f2c2b8b4a84fe4e95508b51466ee6474e786d3` |

两份输入前后摘要不变。输出逐字节精确等于 INPUT 只将首 FT 的四坐标词替换为 `175 190 475 590`，第七字段 `42`、第二条 FT、混合 CRLF/LF、ENDPCB 及 DOS EOF 全部保留；没有新增记录。本次调用 `saveAsFileWithCreated` 时无 Created，真实 writer 回落既有图元写出路径，不宣称验证了新段编码。

## 时段、正常退出与控制限制

父消息 `msg_c75ebfdb31c1` 明确移交唯一桌面后，原申报时段为北京时间 12:33–13:18、13:11 起只正常收尾。输入桌面只读核对为 Default，未切换桌面；12:34:02 启动固定宿主，原 owner PID52952、目标 PID53680、birth FILETIME `134381540423538516`、原 HANDLE528、Popen identity `2930871613296`、HWND19270334。

父在消息 `msg_379c94a27944`（05:10:55Z）追加有限 GO：只允许已生成输出重开、实际读图和正常关闭，13:14 起收尾、最终13:21，禁止其他新业务。该消息在13:12:52收件检查返回，13:13:54 ack，单独保存为 `GO-continuation.json`，未覆盖 owner 原 schedule。重开发生于13:10:51、未跨原13:11业务截止；重开原图 read 与正常关闭属于随后收尾，未重复重开或再启动。

13:12:53 点击主窗 X 正常关闭后，原 owner 保存 `waitReturn=0`、`forcedDeadlineTermination=false`，早于原13:18和新增13:21最终截止。关闭 RPC 的后快照返回 `app_not_found`，该错误与原进程正常退出一致；不据错误重复点击、不强杀。父随后独立核对同一 Popen/HANDLE/birth/exe 摘要及 wait，桌面正式结束，之后无新窗口、截图或键鼠。

控制异常均保留：`s02-pending` 因控件树重排后使用旧索引，实际第二次命中移动，不是排队证据；真正排队证据从 `s03` 开始。`s12` 取消索引过期报 `element_not_found`，按工具提示刷新后 `s13` 成功取消。菜单 Undo 后截图 `s16` 仍为 popup，不能单凭该图判 dirty；指定主 HWND 的 `s17` 返回 windowNotFound，先核对 capabilities/最新窗口后对同一 owned PID 发送 Escape，`s18` 才是主窗 dirty 实图，期间无权限/锁屏/失焦拒绝或换入口绕过门禁。

## 未重演范围及证据位置

按父 `msg_6e8211e37b4b` 和新增有限 GO，后半段优先当前实际编辑的保存点及重开，不重置为“一次移动”，不重跑旧 Created 闭环。以下明确不作为本次现场通过项：同步 inspect 成功替换、确认框内重入、关闭后清空再开、Created 新增/默认 writer 拒绝、Windows 原生另存框。相关正式自动化由父固定候选双配置各23/23通过；旧 Created/原生框现场见 [mainwindow-created-save-live.md](../../history/editing/mainwindow-created-save-live.md)，不能说本代理这次重新执行。

普通产品单一新增能力门在本候选运行状态始终为 false，源码审查也确认未开放；默认 writer 拒绝 Created 的既有边界由正式测试和旧证据覆盖，本次仅看到 DEFAULT-REJECT 目标不存在，未点击其诊断按钮，不以“不存在”冒充本次拒绝测试。没有原 AUTOTRAX 兼容结论。

本机证据根 `.local-analysis/parallel-save-hardening-live/` 包括固定快照和逐文件清单、父manifest、诊断源码/构建回执/exe摘要、原模型事件、所有 RPC/18原PNG及实际 image 回执审计、输入输出前后摘要、状态/事件历史、原Popen退出、原GO及追加GO。`final-audit.json` 记录355源码项零不符、18图零不符、两输入未变、输出精确匹配、原owner wait0；`output-inspected.json` 为真实严格 reader 输出。以上忽略目录、图像、软件及构建均不提交。

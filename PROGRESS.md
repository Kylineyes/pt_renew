# 当前能力概览

**最新提示修复候选：** c0d58492…（`build/acceptance-reason`）已通过父Release全量25/25及[真实Windows定向验收](docs/track-placement-live-verification.md#visible-reason-live-result)：四负例完整可见原因、适用状态恢复、LIB redo隔离和返回后正式入口通过。原6f2c的保存/原软件及人工F3证据保持独立，其它F3上下文与加载中重入未外推。

**加载重入验证：** [CLI 正常对照](docs/parallel-save-hardening-live.md#ex030-cli-live-result)通过，正式启动作废竞争未命中。[同批库 H2 宿主的指定线移动与几何保留](docs/parallel-save-hardening-live.md#ex030-current-host)已离线核实；[预热后两模态单次采集在 500 ms 内](docs/parallel-save-hardening-live.md#ex030-uia-preload)，主窗首读过期，[菜单归属不满足现有动作条件](docs/parallel-save-hardening-live.md#ex030-popup-contract)，外部可见验收仍需独立证据。新候选修复载入动作通知、过期确认和另存保存点重入，[Release 全量 26 组](docs/mainwindow-load-lifecycle.md#reentrant-publication)与[隔离 Windows QtTest 14 个业务行](docs/parallel-save-hardening-live.md#ex030-reentry-windows-tests)分别通过。后续[旧打开框、确认框销毁和文档分发](docs/parallel-save-hardening-live.md#ex030-publication-windows)与[启动 NET 面板重入](docs/parallel-save-hardening-live.md#ex030-startup-windows)分别通过 14、5 行 Windows 定向验收；当次离线重入 35 项、Release 全量 26 组通过。后续[修复四种旧命令误移或误删走线的时序](docs/mainwindow-load-lifecycle.md#track-command-target)，[Windows 菜单与字段定向 8 行](docs/parallel-save-hardening-live.md#ex030-target-windows)、离线重入 43 项、Release 全量 26 组及[同批宿主离线 H2](docs/parallel-save-hardening-live.md#ex030-target-host)通过。[折叠文件菜单项不可见不等于禁用](docs/parallel-save-hardening-live.md#ex030-folded-accessibility)。Qt 测试不替代 Windows 原生文件框或外部 H2。

**此前受限入口候选：** [EX-029受限新增入口](docs/track-placement-ui.md#restricted-product-candidate)已集成到工作区。父首次增量18/25的MSVC依赖乱码已修复，完整重编后25/25、真实增量回归8/8通过；当前父候选SHA为6f2c3351…，已通过[正式菜单、Windows另存、产品及AUTOTRAX双重重开](docs/track-placement-live-verification.md#restricted-product-live-result)的限定主路径；后续[小写p→t、参数字段真实IME、可见预览及成功换板](docs/track-placement-live-verification.md#input-followup-result)已父核通过；[画布F3及铜层字段焦点隔离](docs/track-placement-live-verification.md#manual-f3-result)后由用户人工确认通过；其它上下文仍待验，不称EX-029闭环或发布通过。此前候选和原失败保持独立。

新 agent 接手只读 [HANDOFF.md](HANDOFF.md)：当前基线、已交付研究、剩余问题、下一步、授权和本机证据均在其中。本页只提供能力速览；软件模型与实现见[文档导航](docs/README.md)，未知问题见[探索待办](docs/exploration-backlog.md)。

[v0.12.0-alpha 轻量编辑版](docs/releases/v0.12.0-alpha.md)已通过 Release 构建、24 组 CTest 及[48 项本机真实窗口验收](docs/releases/v0.12.0-alpha-verification.md#gui-matrix)，并由 [PR #17](https://github.com/Kylineyes/pt_renew/pull/17) 合入 `main`。标签和附件尚未发布，公开下载仍为 v0.11.0-alpha。原AUTOTRAX已完成合成移动/删除源输出的文件名、6/5计数和几何对照，并完成[原生单线保存与独立重开](docs/native-ft-created-roundtrip.md#native-single-track-result)：顶层12mil，七字段extra=1、CRLF。后续[简单新增输出](docs/pcb-legacy-native-verification.md#created-output-result)在固定原软件重开通过（SINGLE/N/MIXED为1/1/3线，12mil顶/底层）；正式鼠标菜单生成的UISING/UIBOTH后续也已双重重开通过，小写p→t已补验、画布F3已人工确认，其它格式仍未验。限定结论见[原软件对照](docs/engineering-review.md#native-move-delete-acceptance)，实时接续见[HANDOFF.md](HANDOFF.md)。

[全工程复核](docs/engineering-review.md)区分了历史已验能力与本轮结果：单动作 JS 等待的退出协议、新状态身份/nonce 两项拒绝缺陷已修复，17 项合成测试通过。首轮缺少工具链；经用户授权[用Scoop恢复环境](docs/qt-development.md#scoop-restoration)后，EX-005合成链151项及文档检查器4项通过、全仓文档检查零错。用户随后完成MSVC安装，协调实际核定Build Tools2022／MSVC19.44／Windows SDK10.0.26100.0，Release构建及offscreen CTest **24/24组通过**。四项问题随后均取得原版失败证据并完成最小修复，八文件改动已由协调精确集成，独立候选Release/offscreen CTest **24/24组通过**，详见[四项修复与父集成](docs/engineering-review.md#cpp-fix-integration)。修正版已完成[CLI正反例、NET/LIB失败保留及8MiB空行板编辑另存重开](docs/engineering-review.md#fixed-live-acceptance)的真实窗口验收；真实竞争时序、64MiB最大交互仍未覆盖，不把普通流程等同竞争验证。当前工作区已接入受限新增策略：规范纯FT/CRLF/七字段extra1板的12mil顶底层；正式鼠标菜单主路径及新文件双重重开通过，键盘/IME等剩余范围不外推。

| 范围 | 已有能力 | 当前边界 |
| --- | --- | --- |
| 已发布 v0.11.0-alpha | PCB／LIB／NET 只读查看、选择定位、测量／端点捕捉、受限铜分析 | 不包含 dev 编辑功能；部分字形／轮廓近似 |
| dev 编辑与另存 | 已载入自由 FT 的整数整线移动／删除、历史、保存点、全新目标另存 | 不覆盖原件或已有目标，不改宽／层／extra；其他图元／元件仍只读 |
| 受限正式新增与内部 Created | 规范简单板12mil顶/底层的正式菜单、普通另存及双重重开已验；内部显式链保留 | 默认底层writer仍拒绝Created，由主窗策略调用显式writer；NETDEF/其它格式新增拒绝，小写p→t及参数字段IME已验，画布F3/铜层字段由用户实测通过，其它上下文未闭环 |
| 原软件兼容 | 一次菜单时序／真实后验、连续两轮新客体捕获；固定场景Information／Status文件名及八计数；配置与AUTOEXEC有界静态链 | 完整配置继承归因、IME／队列条件、跨条件默认策略与完整输出兼容仍未过；单线原生保存重开已过 |
| LIB／网络 | 严格库浏览、引脚映射及保守铜几何 | 未实现元件放置／替换、库写入、完整 DRC、布线及生产输出 |

EX-001及EX-004已闭环；EX-003已核Shift／VK／Unicode离线语义，并在第六／第八新槽逐图到达Information，第八另进入Status并Esc返回。EX-005在同一第八场景交叉确认`SYN1.PCB`、Tracks=5及其余七计数为0，静态来源／写值／DFT／AUTOEXEC机制已有专题；完整配置继承归因与实际API／I/O仍缺。EX-003／005整体及EX-006／008／017未闭环。原EX-007已按[原生单线结论](docs/native-ft-created-roundtrip.md#native-single-track-result)闭环；Left/Right重绑支持本场景基名N输入和确认，原软件写出N.PCB并独立重开。EX-009合成移动/删除及简单显式新增子范围通过，真实板和其它格式继续待验；EX-029仅据已验范围推进，不等于整体EX-009已闭环。

EX-005另已提供[两键离线命令消费](docs/legacy-config-query-consumer.md#offline-query-consumer)、[目录API缓冲解释](docs/legacy-source-api-buffers.md#result-contract)和[单运行观测记录审计v1](docs/legacy-source-observation-audit.md#schema-v1)，分别通过14／20／35项父树合成测试。后续[Shell32纯提取核心](docs/legacy-source-call-capture.md#interfaces)和[审计v2离线互通](docs/legacy-source-observation-audit.md#capture-v2-integration)已接通原缓冲，完整解码／提取／v1／v2与6项跨模块回归共100项通过。另已验收[Win64有界读取适配](docs/legacy-source-memory-reader.md#parent-review)，20项父树测试核注入native→提取→v2及短读拒绝；后续[状态化事件组装与读取互通](docs/legacy-source-observation-session.md#reader-session-integration)已父审，session24项与7项新跨模块测试通过，完整解码／提取／审计／读取／组装回归151项全过；Windows工厂未调用。所有测试均为合成输入，不启动目标；真实隔离、采集器、输出送达及联合运行仍缺，Property、windir及全部Host IO尚未接入v2。

配置隔离预检、owner投递线程与后续文件适配已修复并分别验证；第三槽事故、第四／第五／第七未达目标的记录保持。当前能力与剩余未知见[原软件主题](docs/topics/legacy.md)和[EX-005证据缺口](docs/legacy-dosbox-configuration.md#ex005-evidence-gap-matrix)；实时任务、授权与下一步只看[HANDOFF.md](HANDOFF.md)，本页不保存现场执行安排。

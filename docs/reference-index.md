# 完整资料索引

<!-- 由 python tools/check_exploration_docs.py --write-index 生成，不手改。 -->

[文档导航](README.md) · [当前能力](../PROGRESS.md) · [探索待办](exploration-backlog.md) · [维护规则](exploration-workflow.md)

共 **159 篇**。不计导航、操作指南、主题页、待办和维护规则。按目录归组，组内按路径排序。

历史计划、失败和验收只适用于当时的目标与条件，不是当前授权。本机证据不随仓库分发，入口见[交接](../HANDOFF.md#evidence)。

| 分组 | 篇数 |
| --- | ---: |
| [开发环境](#environment) | 1 |
| [板图、封装库与分析](#reference-board) | 12 |
| [编辑与写出约束](#reference-editing) | 12 |
| [配置与启动研究](#research-config) | 15 |
| [原软件语义研究](#research-legacy) | 10 |
| [产品验收](#verification-product) | 6 |
| [原软件与兼容验收](#verification-legacy) | 7 |
| [异步验证方法](#verification-async) | 12 |
| [桌面观测与控制工具](#verification-control) | 8 |
| [版本与发布](#releases) | 8 |
| [历史：编辑与集成](#history-editing) | 15 |
| [历史：原软件现场](#history-legacy) | 18 |
| [历史：异步实验](#history-async) | 11 |
| [历史：桌面控制](#history-control) | 24 |

<a id="environment"></a>

## 开发环境

- [Qt 6 开发环境](qt-development.md)

<a id="reference-board"></a>

## 板图、封装库与分析

- [铜层几何连通分析（受限预览）](reference/board/copper-analysis.md)
- [铜层圆弧分析](reference/board/copper-arcs.md)
- [铜层覆盖诊断与文字研究](reference/board/copper-coverage.md)
- [PCB 4 LIBRARY 二进制分析与只读浏览](reference/board/library-analysis.md)
- [两点测量的几何端点捕捉](reference/board/measurement-snap.md)
- [元件检索、定位与两点只读测量](reference/board/navigation-measure.md)
- [NET / NETDEF 只读兼容与引脚映射](reference/board/netlist-compatibility.md)
- [PCB 严格只读核验命令](reference/board/pcb-check.md)
- [PCB 严格语法布局元数据](reference/board/pcb-layout-analysis.md)
- [PCB FILE 4 只读解析与显示](reference/board/pcb-readonly.md)
- [逆向结构分析与首阶段架构](reference/board/reverse-architecture.md)
- [只读选择、命中测试与属性查看](reference/board/selection-inspector.md)

<a id="reference-editing"></a>

## 编辑与写出约束

- [新增自由走线与工具取消设计](reference/editing/free-track-creation-design.md)
- [自由走线 FT 显式合成编码器](reference/editing/free-track-explicit-codec.md)
- [新增自由走线：身份与编辑历史核心](reference/editing/free-track-history-core.md)
- [主窗显式新增另存闭环](reference/editing/mainwindow-created-save.md)
- [主窗后台载入生命周期修复](reference/editing/mainwindow-load-lifecycle.md)
- [自由走线编辑与受限另存为](reference/editing/pcb-save-as.md)
- [PCB 写出边界：精确几何校验](reference/editing/pcb-writer-boundaries.md)
- [显式参数下的新增 FT 输出](reference/editing/track-explicit-output.md)
- [新增自由走线插入预检](reference/editing/track-insertion-plan.md)
- [自由走线放置提交控制器](reference/editing/track-placement-controller.md)
- [TrackPlacementSession 放置状态模型](reference/editing/track-placement-session.md)
- [走线放置的主窗与画布接入](reference/editing/track-placement-ui.md)

<a id="research-config"></a>

## 配置与启动研究

- [固定 DOSBox-X 默认配置根与启动守卫静态核验](research/config/dosbox-default-roots-static.md)
- [无 PT 的 CONFIG 两键离线查询消费契约](research/config/legacy-config-query-consumer.md)
- [CONFIG 两参数 GET 的影响与最小查询契约](research/config/legacy-config-query-contract.md)
- [冻结配置文字见证工具](research/config/legacy-config-witness-tool.md)
- [DOSBox-X 本机日志与配置加载证据](research/config/legacy-dosbox-configuration.md)
- [固定 DOSBox-X 的 Windows／SDL／DOS 输入静态链](research/config/legacy-input-event-static.md)
- [历史只读挂载：菜单打开探测与固定 DOSBox-X 拒绝链](research/config/legacy-readonly-open-static.md)
- [目录 API 返回缓冲的纯数据解码组件](research/config/legacy-source-api-buffers.md)
- [Shell32 调用快照的纯提取核心](research/config/legacy-source-call-capture.md)
- [EX-005 Shell32 调用快照与审计 v2 的字段绑定](research/config/legacy-source-capture-binding.md)
- [Win64 有界只读内存适配器](research/config/legacy-source-memory-reader.md)
- [联合观测记录的离线完整性审计 v1／v2](research/config/legacy-source-observation-audit.md)
- [EX-005实际用户源继承：隔离与观测前置设计](research/config/legacy-source-observation-plan.md)
- [Shell32观测事件的纯数据session组装器](research/config/legacy-source-observation-session.md)
- [原 PT 的 DFT 载入、历史路径与命令行消费](research/config/pt-dft-load-static.md)

<a id="research-legacy"></a>

## 原软件语义研究

- [FT 第七字段：读入归一化、保存与预布走线消费者](research/legacy/ft-extra-static-semantics.md)
- [KEY 宏、Repeat 与 Un-Delete 的静态状态模型](research/legacy/legacy-command-dispatch-static.md)
- [原菜单、宏与键盘分派的静态路径](research/legacy/legacy-menu-keypath.md)
- [Information、Status 与 KEY 宏的独立静态复核](research/legacy/legacy-menu-static-validation.md)
- [DOS 覆盖模块映射与文字研究入口](research/legacy/legacy-overlays.md)
- [PCB 文字字段到解释器的静态路径](research/legacy/legacy-pcb-text-path.md)
- [原文字形运行对照步骤](research/legacy/legacy-text-runtime.md)
- [原文字形的静态证据与检查工具](research/legacy/legacy-text.md)
- [LIB 目录状态的静态路径与残留边界](research/legacy/library-directory-state.md)
- [原 AUTOTRAX 菜单选择校准](research/legacy/native-menu-calibration.md)

<a id="verification-product"></a>

## 产品验收

- [自由走线远移、输入焦点与主窗会话询问验收](verification/product/editing-stability-windows.md)
- [全工程审查与离线验收记录](verification/product/engineering-review.md)
- [原生另存与重新打开验证](verification/product/native-save-roundtrip-verification.md)
- [主窗载入生命周期与写出保留：独立现场验收](verification/product/parallel-save-hardening-live.md)
- [独立画板 v0.15 离屏交互与模型验证](verification/product/studio-v0.15.md)
- [走线放置真实窗口验收记录](verification/product/track-placement-live-verification.md)

<a id="verification-legacy"></a>

## 原软件与兼容验收

- [原文字形边界计算模式补验](verification/legacy/legacy-text-boundary-verification.md)
- [原文字对象创建的 32 字符复制边界验证](verification/legacy/legacy-text-copy-verification.md)
- [原文字形的受控机器码交叉验证](verification/legacy/legacy-text-machine-verification.md)
- [原软件连续客体捕获：输入语义、两槽历史与两轮新图](verification/legacy/native-capture-checkpoint.md)
- [原 AUTOTRAX 新建单线保存重开取证](verification/legacy/native-ft-created-roundtrip.md)
- [菜单点击审计、短时观测与一次菜单后验](verification/legacy/native-menu-click-audit.md)
- [受限另存为的原软件与原生流程后续核验](verification/legacy/pcb-legacy-native-verification.md)

<a id="verification-async"></a>

## 异步验证方法

- [批量窗口观察与冷探针预算收敛](verification/async/async-product-batch-observation.md)
- [有界UIA探针与初始主窗发现](verification/async/async-product-bounded-probe.md)
- [产品竞争客户端的实现约束](verification/async/async-product-client-contract.md)
- [产品客户端离线实现与冻结时限](verification/async/async-product-client-offline.md)
- [原阶段剩余时限、创建者运行器与失败收尾](verification/async/async-product-deadlines.md)
- [实际兼容性驱动与基础解释器依赖](verification/async/async-product-drivers.md)
- [产品原始回执与原Popen适配：离线阶段](verification/async/async-product-evidence-adapters.md)
- [原生NET文件框与原Popen账本离线接入](verification/async/async-product-file-dialog.md)
- [应用UUID、原门闩与可信窗口的离线接入](verification/async/async-product-gate-binding.md)
- [探针专用依赖、私有缓存与COM生命周期](verification/async/async-product-probe-runtime.md)
- [统一产品会话、可见命令与创建者见证](verification/async/async-product-session.md)
- [异步迟到结果：源码审查与可重复实验协议](verification/async/async-result-boundaries.md)

<a id="verification-control"></a>

## 桌面观测与控制工具

- [不可变图层资源复用：原生适配器与待许可现场候选](verification/control/control-bitmap-surface.md)
- [控制诊断工具：当前能力、验证与使用限制](verification/control/control-diagnostics-tools.md)
- [精确自建诊断窗的专用正常关闭](verification/control/control-owned-close.md)
- [直启监督器接入与新候选](verification/control/control-supervisor-direct-launch.md)
- [本机连续启动监督器](verification/control/control-supervisor-local-runner.md)
- [监督器账本快照失败时保留原进程](verification/control/control-supervisor-snapshot-journal.md)
- [初始目标激活：补齐窗口启动到首图之间的前景步骤](verification/control/control-target-activation.md)
- [见证器venv重定向缺口与基础Python直启修正](verification/control/control-witness-launch.md)

<a id="releases"></a>

## 版本与发布

- [v0.11.0-alpha 构建与打包](releases/v0.11.0-alpha-build.md)
- [v0.11.0-alpha Windows 发布包冒烟核验](releases/v0.11.0-alpha-verification.md)
- [PT Renew v0.11.0-alpha](releases/v0.11.0-alpha.md)
- [v0.12.0-alpha 真实窗口验收清单](releases/v0.12.0-alpha-gui-plan.md)
- [v0.12.0-alpha 真实窗口验收记录](releases/v0.12.0-alpha-verification.md)
- [PT Renew v0.12.0-alpha：轻量编辑测试版](releases/v0.12.0-alpha.md)
- [PT Renew v0.13.0-alpha：基础绘制测试版](releases/v0.13.0-alpha.md)
- [PT Renew v0.14.0-alpha：自由走线编辑测试版](releases/v0.14.0-alpha.md)

<a id="history-editing"></a>

## 历史：编辑与集成

- [基础编辑0.11.0真实GUI重新验收](history/editing/basic-editing-acceptance-retry.md)
- [基础编辑0.11.0独立GUI验收：启动前门禁阻塞](history/editing/basic-editing-acceptance.md)
- [0.11.0 实际编辑 GUI 验收](history/editing/basic-editing-actual-edit-acceptance.md)
- [0.11.0 固定候选剩余验收](history/editing/basic-editing-remaining-acceptance.md)
- [基础编辑最小交付（0.11.0 候选）](history/editing/basic-editing.md)
- [主窗显式新增另存现场验收](history/editing/mainwindow-created-save-live.md)
- [并行推进与父验收：原软件短观察和新增核心](history/editing/native-evidence-wave.md)
- [主窗显式新增另存与保存点集成](history/editing/parallel-mainwindow-created-save.md)
- [并行修复：载入生命周期与 PCB 写出校验](history/editing/parallel-save-hardening.md)
- [自由走线前置能力并行开发](history/editing/parallel-track-foundations.md)
- [新增走线输出与界面接入的并行集成](history/editing/parallel-track-native-output.md)
- [走线新增预检与提交控制：第二轮并行开发](history/editing/parallel-track-preflight.md)
- [自由走线编辑与受限另存为独立验收](history/editing/pcb-save-as-verification.md)
- [独立产品实际键鼠与原生文件框核验](history/editing/product-mouse-keyboard-verification.md)
- [新增走线内部核心边界审查](history/editing/track-core-boundary-review.md)

<a id="history-legacy"></a>

## 历史：原软件现场

- [PT 现状调查与 Windows 迁移建议](history/legacy/initial-assessment.md)
- [DOSBox 启动日志核验：verification-34](history/legacy/legacy-dosbox-startup-validation.md)
- [verification-35：菜单、工作文件名与启动日志现场验证](history/legacy/legacy-menu-live-verification.md)
- [原菜单运行核验与桌面观测诊断](history/legacy/legacy-menu-runtime-validation.md)
- [verification-36：文字属性、计数修正与中断恢复](history/legacy/legacy-text-object-verification.md)
- [原文字形截图现场验收](history/legacy/legacy-text-screen-acceptance.md)
- [原文字形下一现场阶段：无遮挡A、显隐恢复与缩放入口](history/legacy/legacy-text-screen-next.md)
- [原文字形现场重试：A240 与独立尺标](history/legacy/legacy-text-screen-retry.md)
- [原软件捕获驱动审查与隔离工具包](history/legacy/native-capture-driver-review.md)
- [原软件单线重试：Return 启动转换及软件输出对照](history/legacy/native-created-retry.md)
- [原软件单线样例：下一次桌面控制范围](history/legacy/native-ft-sample-control-plan.md)
- [原 AUTOTRAX 单线样例现场核验](history/legacy/native-ft-sample-verification.md)
- [原软件单线样例尝试：客体捕获与投递修复](history/legacy/native-guest-save-sample.md)
- [原软件样例取证与只读 PCB 核验命令](history/legacy/native-sample-wave.md)
- [原 AUTOTRAX 短观察方案与本轮阻塞](history/legacy/native-short-observation.md)
- [原 AUTOTRAX 启动与输入定向诊断](history/legacy/native-startup-diagnosis.md)
- [原软件最小兼容闭环继续核验](history/legacy/pcb-compat-continuation.md)
- [原 AUTOTRAX 实际鼠标键盘验证](history/legacy/pcb-mouse-keyboard-verification.md)

<a id="history-async"></a>

## 历史：异步实验

- [独立异步实验构建：NET与铜层结果门闩](history/async/async-experiment-development.md)
- [独立异步实验候选GUI验收：受控阻塞](history/async/async-experiment-gui-acceptance.md)
- [异步实验接管续验：控制工具持续拒绝](history/async/async-experiment-resume.md)
- [控制恢复后的独立异步GUI验收（120秒版）](history/async/async-gui-recovered-120.md)
- [归档图片顺序阅读演练：准备阶段未执行](history/async/async-image-review-rehearsal.md)
- [产品NET／铜竞争的离线预检](history/async/async-race-offline-preflight.md)
- [异步竞争续验：按运行中截图自适应选线](history/async/async-races-adaptive.md)
- [单次真实UIA对象兼容性核验](history/async/async-uia-object-compat.md)
- [单次真实UIA对象兼容性核验：工作者报告](history/async/uia-object-compat-worker.md)
- [UIA对象生命周期修复与新单次核验](history/async/uia-object-lifecycle-review.md)
- [新单次UIA对象生命周期核验：工作者报告](history/async/uia-object-lifecycle-worker.md)

<a id="history-control"></a>

## 历史：桌面控制

- [15分钟位图计时有界取证（已许可，现场结束）](history/control/control-bitmap-retry-plan.md)
- [位图重试：初始观察通过，首图本地前景拒绝](history/control/control-bitmap-retry.md)
- [不可变图层资源复用现场验收记录](history/control/control-bitmap-surface-live.md)
- [位图细分取证计划（本轮已许可并结束）](history/control/control-bitmap-timing-plan.md)
- [位图上传计时现场：门禁受阻，未进入有效上传路径](history/control/control-bitmap-timing.md)
- [监督器快照修复后的完整关闭现场](history/control/control-close-journal-live.md)
- [健康采样验证：采样有效，真实心跳滞后仍未解决](history/control/control-health-validation.md)
- [初始原App激活与位图成本取证](history/control/control-initial-activation.md)
- [控制工具与异步客户端的阶段演进记录](history/control/control-next-stage.md)
- [健康日志离线重放：多阶段累计覆盖心跳停更区间](history/control/control-offline-replay.md)
- [精确自建诊断窗专用关闭：本轮启动失败](history/control/control-owned-close-live.md)
- [第三份冻结候选的自建诊断窗关闭现场](history/control/control-owned-close-v3-live.md)
- [物理窗口矩形修复与有界诊断组验证](history/control/control-physical-geometry.md)
- [遗留自建诊断窗的独立生命周期收尾](history/control/control-residual-lifecycle.md)
- [控制工具截图诊断：首次基线在目标恢复阶段受阻](history/control/control-snapshot-diagnostics.md)
- [控制工具修复验收：预算恢复生效，App目标恢复仍受阻](history/control/control-snapshot-fix.md)
- [直启监督器现场验收的启动前超时记录](history/control/control-supervisor-direct-live.md)
- [本机连续启动器真实单组验收](history/control/control-supervisor-local-live.md)
- [15分钟初始目标激活与位图计时验证（本次已许可并结束）](history/control/control-target-activation-plan.md)
- [最新心跳超时的上传边界与资源复用评估](history/control/control-upload-offline-analysis.md)
- [user门禁时间线：空闲计时被新事件续期，曾正常恢复ready](history/control/control-user-timeline.md)
- [诊断窗口兼容前置与单组验证](history/control/control-window-compat.md)
- [测试窗日志修复与完整回调取证](history/control/control-window-logging.md)
- [桌面控制恢复与旧连接正常退出](history/control/desktop-control-recovery.md)

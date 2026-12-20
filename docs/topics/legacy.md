# 原软件行为与兼容研究

[文档导航](../README.md) · [编辑与保存](editing.md) · [研究资料](../reference-index.md)

## 从什么证据得出结论

原软件实际生成的文件与新程序生成的文件要分别验证。静态分析说明条件和候选路径；运行时画面证明当时可见的结果；文件字节、独立重开及图元属性合起来才能支持特定样例的往返结论。

| 问题 | 已核实 | 不能外推 |
| --- | --- | --- |
| 新 FT 默认字段 | [原生单线](../verification/legacy/native-ft-created-roundtrip.md#native-single-track-result)：顶层 12 mil、七字段、extra=1、CRLF | [第七字段的完整语义](../research/legacy/ft-extra-static-semantics.md)、其他配置和布局 |
| 产品生成的文件能否重开 | [简单板输出](../verification/legacy/pcb-legacy-native-verification.md#created-output-result)及[正式入口双重重开](../verification/product/track-placement-live-verification.md#restricted-product-live-result)有实测 | 真实板全覆盖、含 NETDEF 的新增、生产兼容 |
| 打开的板图与配置来源 | [第八场景](../research/config/legacy-dosbox-configuration.md#eighth-status-conclusion)显示 SYN1.PCB、5 条线、其余七类为 0 | 画面或配置值相同不证明实际读取了哪个配置源 |
| 菜单与输入 | [宏与命令模型](../research/legacy/legacy-command-dispatch-static.md)、[按键通道](../research/legacy/native-menu-calibration.md#shortcut-offline-semantics)、[菜单动作实测](../verification/legacy/native-menu-click-audit.md#live-menu-conclusion) | 全部 DPI、IME、队列与选择器消费条件 |
| 文字与模块 | [覆盖模块](../research/legacy/legacy-overlays.md)、[笔画表](../research/legacy/legacy-text.md)、[机器码对照](../verification/legacy/legacy-text-machine-verification.md)、[现场图](../history/legacy/legacy-text-screen-next.md) | 局部字符不能证明完整渲染或铜层文字模型 |

<a id="explore-ex-001"></a>

早期两槽没有取得有效连续图，后续[两轮真实捕获](../verification/legacy/native-capture-checkpoint.md#continuous-capture-conclusion)取得的是启动页，不是板图或配置来源证明。[旧前景变化的触发者不可追溯](../verification/control/control-diagnostics-tools.md#source-evidence)，不能由命中预测或采样端点补证。历史批准、坐标和旧槽不得重用；见[现场限制](../../HANDOFF.md#evidence)。

**开发版采用的约束不是原软件通用默认值。** [受限新增](editing.md)把已验证的窄范围做成用户入口。其他线宽、层、附加值、含元件或 NETDEF 的实例仍需逐类对照，见 [EX-008](../exploration-backlog.md#ex-008)、[EX-009](../exploration-backlog.md#ex-009) 和 [EX-010](../exploration-backlog.md#ex-010)。

## 按问题追查

- [输入事件链](../research/config/legacy-input-event-static.md#remaining-unknowns)：区分扫描码、字符、修饰键与实际接收。旧 Shift+I 失败不能用新场景补证。
- [配置证据与缺口](../research/config/legacy-dosbox-configuration.md#ex005-evidence-gap-matrix)：按[默认根](../research/config/dosbox-default-roots-static.md#final-explicit-and-eight)、[属性写入](../research/config/legacy-dosbox-configuration.md#fixed-config-parser-setter)、[启动顺序](../research/config/legacy-dosbox-configuration.md#autoexec-main-conditional-order)、[DFT 文件名](../research/config/pt-dft-load-static.md#working-name-and-cli)定位。历史[只读打开](../research/config/legacy-readonly-open-static.md#conclusion-and-limits)只有条件机制。
- [隔离与观测前置条件](../research/config/legacy-source-observation-plan.md#known-and-missing)：[查询](../research/config/legacy-config-query-contract.md#query-effects)、[缓冲解释](../research/config/legacy-source-api-buffers.md#result-contract)、[离线事件组装](../research/config/legacy-source-observation-session.md#reader-session-integration)与[记录审计](../research/config/legacy-source-observation-audit.md#capture-v2-integration)均不能代替真实来源和阶段 I/O 观察。

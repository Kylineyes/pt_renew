# 桌面控制恢复与旧连接正常退出

> 历史记录，仅适用于当时的版本、输入和授权。现状见[文档导航](../../README.md)。

2026-10-27，用户实际轻按并松开反引号键后，原连接的只读诊断通过，随后显式恢复旧失败锁存并正常停止客户端。停止前持有查询句柄的六个精确进程身份均确认退出码0。控制恢复仅证明可以继续安排独立实验，不构成NET／铜层或固定0.11.0候选验收通过；稳定产品保持0.10.0。

<a id="explore-ex-038"></a>

控制持续拒绝的根因此前已由只读进程取证确认：windows-mcp 0.8.8服务内部残留`_pressed=[192]`、`_delivered_keys=[192]`，Windows同步采样键鼠均已释放；`_fast_takeover=false`。VK192在当时键盘布局为反引号键。原钩子依收到的物理按下／释放事件维护集合，注入释放事件会被过滤，不能代替实际物理释放。最初漏失释放事件的来源仍未知，本次没有修改第三方安装或声称修复其完整事件链。

[后续来源判据](../../verification/control/control-diagnostics-tools.md#source-evidence)：可证保持集合与采样状态分离，不能追溯最初缺失更新的环节或主体。

本次接管先核对原客户端、服务链的创建时间、空inbox junction及旧截止，保留旧failed、token与历史请求。用户物理操作前，两次原连接诊断仍为`user / generation=44 / wait_seconds=0`；不能把它解释为用户仍在操作。用户回复“已按”后，唯一请求`cr120-003-after-physical-key`在原连接成功，`diagnosis=cr120-003-after-physical-key:2`、`target=null`。本次未重新读取内部键集合，恢复结论依据原Guard实际完成控制状态和原生只读检查。

后续`cr120-004-resume`显式解除`a009-net-control-segment`锁存，`cr120-005-stop`正常退出原客户端。原PT Renew PID2020此前已按用户指令结束并退役，本次没有恢复它。下表的退出码均来自停止前按创建时间核对并持续持有的原进程查询句柄，没有通过PID消失推断退出。

| PID | 创建FILETIME | 身份 | 退出码 |
| --- | --- | --- | --- |
| 50048 | 134374989304233763 | 原客户端／持有者 | 0 |
| 36396 | 134374989313613333 | MCP启动器 | 0 |
| 20036 | 134374989313725619 | 关联conhost | 0 |
| 17396 | 134374989313885164 | MCP中间进程 | 0 |
| 40648 | 134374989313976507 | 原实际控制服务 | 0 |
| 31708 | 134374989303979052 | 原包装进程 | 0 |

没有终止控制链进程、写入进程内存、清除保持集合、换输入入口或重连消除拒绝。旧请求ID及摘要、恢复前后state、failed/token/截止和完整原件均保留。本机忽略证据见[控制恢复报告](../../../.local-analysis/control-recovery-120/REPORT.md)、[原连接成功诊断](../../../.local-analysis/control-recovery-120/cr120-003-after-physical-key-receipt.json)、[旧请求与状态](../../../.local-analysis/control-recovery-120/pre-stop-preservation.json)及[六进程退出见证](../../../.local-analysis/control-recovery-120/old-chain-exit.json)。这些材料不随Git发布。

用户最新检查间隔要求为120秒。已退出的旧Guard仍执行180秒，本次没有热改或冒称120秒已生效。后续独立验收运行须在新驱动副本适配120秒、验证变化路径并冻结新摘要后启动；保留工具真实拒绝、失败停链、截图必须有image、已执行动作不重发及正常退出见证。

新的验收Run为`run_021d6c33debf`、Task为`task_cc0acf5789a3`、Dispatch为`ctx_2f2d4d1f3ae1`，沿用保留Pi会话`01a1739a-82f6-76cf-9ffc-c63e95be56d4`与`deng/gpt-6.1-sol high`。所有旧已结算Task／Dispatch保持原结果，不复用。新实验只使用隔离输入及冻结的独立实验候选，不替换固定候选、稳定dist或操作main。

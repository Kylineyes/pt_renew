# PT Renew 交接

## 当前状态

[优先级一](docs/verification/product/editing-stability-windows.md)：H2 未启动。

<a id="plan"></a>

## 下一步

1. [待办](docs/exploration-backlog.md#ex-029)：029 外部输入；030 正式 CLI 缩窄会裁切，勿盲跑 8 MiB；原生另存换板拒写已核。032 用本机隔离环境，不建账号，需带外收尾。033/034 离屏已核，035 补齐 MCP，异步回归 202/202，完整客户端待验。
2. [H2 新入口](docs/verification/product/parallel-save-hardening-live.md#h2-renew)整包无目标已核，待现场链重绑与冻结。用户已准独立 Pi 审核签发（预审 01a27d90-4424-71d4-9a97-50d19823e1d9）、另一 Pi 操作；需在用唯一操作者资格、签发方当批用户空闲原行、双批准和原回执。未核准不启。先审后清。现场前核空闲。每步首次守卫前起算 <500 ms 双读并发出；禁回落、重发、旧索引、强激活、换通道及改系统、执行策略。仅准 Scoop Python 补包。

## 有效授权与限制

- 独占前查 `.local-analysis/desktop-authorization.md`，仅限本机，不替代专项批准。
- 专用 PVE 客体已准隔离验收，无需快照或嵌套。ETW 可选，仅独立监测可申请提权，Orca 与采集器不提权。子任务 Pi `cyxbmw/gpt-6.2-sol`、high，至多 5 个不冲突，仅一人操作桌面。旧会话只读，旧批准和时限不复用。
- 可见 H2 仅一次，新槽独立 25 分钟；前 5 分钟准备未通过即停，末 7 分钟只收尾。移动后自动请求 B，不手动开 B，不重跑 control/H1。

<a id="evidence"></a>

## 按需查证

`.local-analysis/priority-one/`：sdk、h2/renew1。

<a id="history"></a>

历史：`git show eab201c:HANDOFF.md`。

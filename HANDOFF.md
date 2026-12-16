# PT Renew 交接

## 当前状态

[优先级一](docs/verification/product/editing-stability-windows.md)：H2 未签发或启动。

<a id="plan"></a>

## 下一步

1. [待办](docs/exploration-backlog.md#ex-029)：029 外部输入；030 正式 CLI 有遮挡，勿盲跑 8 MiB；原生拒写已核。032 用本机隔离环境，不建账号，需带外收尾。033/034 离屏已核，035 补齐 MCP，异步回归 202/202，完整客户端待验。
2. [H2](docs/verification/product/parallel-save-hardening-live.md#h2-renew-readiness) 冻结 3df5a7d0，已核资格，勿重发。已准分工，签发 Pi 01a27d90-4424-71d4-9a97-50d19823e1d9、唯一操作者 01a27d2f-33f5-725b-ab59-ef7c4cd33792。须当批用户空闲原行直达签发方、双批准和 inspect 原回执。现场核空闲，先审后清。每步首次守卫前起算 <500 ms 双读并发出；禁回落、重发、旧索引、强激活、换通道及改系统、执行策略。仅准 Scoop Python 补包。

## 有效授权与限制

- 独占前查 `.local-analysis/desktop-authorization.md`，仅限本机，不替代专项批准。
- 专用 PVE 客体已准隔离验收，无需快照或嵌套。ETW 可选，仅独立监测可申请提权，Orca 与采集器不提权。子任务 Pi `cyxbmw/gpt-6.2-sol`、high，至多 5 个不冲突，仅一人操作桌面。旧会话只读，旧许可不复用。
- 可见 H2 仅一次，新槽独立 25 分钟；前 5 分钟准备未通过即停，末 7 分钟只收尾。移动后自动请求 B，不手动开 B，不重跑 control/H1。

<a id="evidence"></a>

## 按需查证

`.local-analysis/priority-one/h2/`。

<a id="history"></a>

历史：`git show eab201c:HANDOFF.md`。

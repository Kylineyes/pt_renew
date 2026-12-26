# PT Renew 交接

[进度](PROGRESS.md)：[043](docs/exploration-backlog.md#ex-043) 独立画板 0.15–0.18 已推，0.19–0.20 逐项验收，网络错误即停。每目标 Pi 验证后推 dev 和新版本标签，清无用中间产物。勿改 main／发 Release。

<a id="plan"></a>

## 下一步

1. [待办](docs/exploration-backlog.md)：030 待自然送达与回收，禁盲跑 8 MiB；040 待干净机；010–015、018、021–026 缺原程序对照；036 缺旧日志；041 待 GRAPH.DRV；029/033/034 待外测，035 缺原包与外链，032 禁注销。
2. [H2](docs/verification/product/parallel-save-hardening-live.md#h2-renew-readiness)：冻结 3df5a7d0、签发原候选 6100ef8；旧资格不复用。签发者 Pi 01a27d90-4424-71d4-9a97-50d19823e1d9、唯一操作者 01a27d2f-33f5-725b-ab59-ef7c4cd33792。需当批用户空闲原行双批准及 inspect 原回执。首次守卫前 <500 ms 双读并发出。禁回落、重发、旧索引、强激活、换通道、改系统或执行策略。仅准 Scoop Python 补包。

## 有效授权与限制

- 独占前查桌面授权，限本机且不代专项批准；Pi `cyxbmw/gpt-6.2-sol/high`，最多 5 项并行且互不冲突，桌面单操作者。
- PVE 已准，不建账号／快照／嵌套；ETW 仅独立监测可申请提权，Orca／采集器不提权。旧会话只读，旧许可不复用。
- 可见 H2 仅一次，新槽 25 分钟；前 5 分钟准备未通过即停，末 7 分钟只收尾。移动后自动请求 B，不手动开 B，不重跑 control/H1。

<a id="evidence"></a>

`.local-analysis/priority-one/board20/`：两 Pi 身份、分支见 043 状态行。用 gate.py 按 05-50 原 JSONL 完整路径续用，08-46 同 ID 异树记录不混用。v015-exe-12 收据事后补录且复跑覆盖，作废。

<a id="history"></a>

历史查 Git。

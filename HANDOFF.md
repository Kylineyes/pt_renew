# PT Renew 交接

[进度](PROGRESS.md)：无人值守 GUI 已完成。v55 修复定位重入与并发另存；v56 补启动送达和平台矩阵。EX-030 仍缺外部送达，EX-040 正查发行来源，EX-041 开展只读 OVR 静态研究。H2 未启动，桌面输入未发送。

<a id="plan"></a>

## 下一步

1. [待办](docs/exploration-backlog.md)：030 待正式自然送达与回收，禁盲跑 8 MiB；040 待发行来源核实及干净 Windows／真实 DPI；041 只读静态。035 缺原包与外部链；029/033/034 待外测，032 禁注销。
2. [H2](docs/verification/product/parallel-save-hardening-live.md#h2-renew-readiness)：冻结 3df5a7d0、签发原候选 6100ef8；旧资格不复用。签发者 Pi 01a27d90-4424-71d4-9a97-50d19823e1d9、唯一操作者 01a27d2f-33f5-725b-ab59-ef7c4cd33792。需当批用户空闲原行双批准及 inspect 原回执。首次守卫前 <500 ms 双读并发出。禁回落、重发、旧索引、强激活、换通道、改系统或执行策略。仅准 Scoop Python 补包。

## 有效授权与限制

- 长程并行，独占前查 `.local-analysis/desktop-authorization.md`，限本机，非专项批准。用户指定所有子代理统一用 Pi `cyxbmw/gpt-6.2-sol`、`high`，最多并行 5 个互不冲突的任务，同时仅一人操作桌面。
- PVE 已准验收，勿建账号、快照或嵌套。ETW 可选，仅独立监测可申请提权，Orca 与采集器不提权。旧会话只读，旧许可不复用。
- 可见 H2 仅一次，新槽 25 分钟；前 5 分钟准备未通过即停，末 7 分钟只收尾。移动后自动请求 B，不手动开 B，不重跑 control/H1。

<a id="evidence"></a>

`.local-analysis/priority-one/`：v57（platform、overlays、Pi）、v56（Pi）、v55（focus-final2、save-final、release、Pi）、v54（baseline、after、longAfter、index.log、oldBand、newBand、releaseUI、windows、Pi）、v53、v52、v51、v50、v49、h2。`.local-analysis/v47-modal/` 为旧默认位冲突回放。

<a id="history"></a>

历史查 Git。

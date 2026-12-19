# PT Renew 交接

[进度](PROGRESS.md)：用户确认无人值守 GUI 已完成。v54 [大板规模验证](docs/verification/product/editing-stability-windows.md#scale-results)结项。分块加速平移，减少相切求交；密集全板仍慢。离屏已交互；Windows 空闲但前景属其他程序，仅被动核验。无在途，H2 未启动。

<a id="plan"></a>

## 下一步

1. [待办](docs/exploration-backlog.md)：优先 030 自然送达与回收，禁盲跑 8 MiB；040 待自然前景与真实 DPI；035 缺原包、默认位与外部链。029/033/034 待外测，032 禁注销。
2. [H2](docs/verification/product/parallel-save-hardening-live.md#h2-renew-readiness) 冻结 3df5a7d0，旧资格勿重发。现树偏离 6100ef8，禁沿用。已准签发 Pi 01a27d90-4424-71d4-9a97-50d19823e1d9、唯一操作者 01a27d2f-33f5-725b-ab59-ef7c4cd33792。须当批用户空闲原行直达签发方、双批准和 inspect 原回执。现场核空闲，先审后清。每步首次守卫前起算 <500 ms 双读并发出；禁回落、重发、旧索引、强激活、换通道及改系统、执行策略。仅准 Scoop Python 补包。

## 有效授权与限制

- 长程并行，独占前查 `.local-analysis/desktop-authorization.md`，限本机，非专项批准。用户指定所有子代理统一用 Pi `cyxbmw/gpt-6.2-sol`、`high`，最多并行 5 个互不冲突的任务，同时仅一人操作桌面。
- PVE 已准验收，勿建账号、快照或嵌套。ETW 可选，仅独立监测可申请提权，Orca 与采集器不提权。旧会话只读，旧许可不复用。
- 可见 H2 仅一次，新槽 25 分钟；前 5 分钟准备未通过即停，末 7 分钟只收尾。移动后自动请求 B，不手动开 B，不重跑 control/H1。

<a id="evidence"></a>

`.local-analysis/priority-one/`：v54（baseline、after、longAfter、index.log、oldBand、newBand、releaseUI、windows、pi）、v53、v52、v51、v50、v49、h2。`.local-analysis/v47-modal/` 为旧默认位冲突回放。

<a id="history"></a>

历史查 Git。

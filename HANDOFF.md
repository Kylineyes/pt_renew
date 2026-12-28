# PT Renew 交接

[进度](PROGRESS.md)：v0.136.0-alpha [旧板只布高亮连接](docs/usage.md#旧板只布高亮连接) `136a` 双配置各 30/30、离屏 8 图通过。接手核远端 dev 与注解标签。

<a id="plan"></a>

## 当前任务

1. 主窗布局、布线、受保护保存及两编辑器历史事务已接入。继续补齐 AUTOTRAX 1.57 差距：带板框单线可与[混合历史](docs/topics/editing.md#旧板记录增删)交替；平面标志 0 的受检元件可试转后布线，矩形禁布区已参与求解。已可按网或按高亮单连接布线。下一步按网络受检拆线重布；部分原版约束与原机等价性仍待核。旧板不整板重编码；只更新本会话自建副本，须备份及冲突保护。
2. P→W 无 NET，仅几何检查。原机往返见 [EX-043](docs/exploration-backlog.md#ex-043)。生产实测需设备与授权，PLIB3CON 缺安全设备，不重试。
3. [H2](docs/verification/product/parallel-save-hardening-live.md#h2-renew-readiness) 未启动：冻结 3df5a7d0、签发候选 6100ef8。签发 Pi 01a27d90-4424-71d4-9a97-50d19823e1d9、唯一操作者 01a27d2f-33f5-725b-ab59-ef7c4cd33792。须当批原行双批准及 inspect 原回执，首守卫前 <500 ms 双读并发出。仅一次新槽 25 分钟，前 5 分钟未就绪停、末 7 分钟收尾；移动后自动请求 B。禁重发、回落、手开 B、重跑 control/H1、强激活、改策略。

## 授权与限制

- 按功能独立分支，仅续用 Pi `cyxbmw/gpt-6.2-sol/high` 验证。双配置全量及真实 GUI 交互通过后逐项清理、推 dev 和注解标签；勿改 main、发 Release、改原件或复用过期桌面许可。
- 独占前查当批本机桌面授权，不代专项批准，单操作者。PVE 已准，不建账号／快照／嵌套；ETW 仅独立监测可申请提权，Orca／采集器不提权。禁注销、盲跑 8 MiB。H2 禁旧索引、换通道、改系统或执行策略，仅准 Scoop Python 补包。

<a id="evidence"></a>

`.local-analysis/priority-one/parity/`：test/parity-model（Pi 01a2b235-ffde-775f-a324-3a1f250646af）、test/parity-gui（Pi 01a2b236-0019-7358-936b-ea4f3dfb1ffe）。原会话续用，新槽验收，旧证据只读。

<a id="history"></a>

历史查 Git。

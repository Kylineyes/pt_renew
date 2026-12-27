# PT Renew 交接

[进度](PROGRESS.md)：用户指定 v0.124.0-alpha 为本轮终点，停止自动推进，等用户交新 agent 接手。先核 Git、远端 dev 与标签。末项[旧板按当前参数放线](docs/usage.md#旧板按当前参数放线) `124a` 双配置各 30/30、离屏 11 图通过。无下一版在途。

<a id="plan"></a>

## 接手建议（不自动启动）

1. 主窗 93 项剩 3 个明确占位。先做 `netlist.autoplace`，再做 `netlist.route`：复用独立排件、路由与 DRC，先验证板框、网络映射、锁定、预览失效及撤销。勿直接重编码旧板。`file.save` 最后，仅考虑本会话自建副本，备份、冲突和失败保护优先。
2. [记录增删](docs/topics/editing.md#旧板记录增删)与属性历史仍分开；P→W 无 NET，仅几何检查。原机往返见 [EX-043](docs/exploration-backlog.md#ex-043)。生产实测需设备与授权，PLIB3CON 缺安全设备，不重试。
3. [H2](docs/verification/product/parallel-save-hardening-live.md#h2-renew-readiness) 未启动：冻结 3df5a7d0、签发候选 6100ef8。签发 Pi 01a27d90-4424-71d4-9a97-50d19823e1d9、唯一操作者 01a27d2f-33f5-725b-ab59-ef7c4cd33792。须当批原行双批准及 inspect 原回执，首守卫前 <500 ms 双读并发出。仅一次新槽 25 分钟，前 5 分钟未就绪停、末 7 分钟收尾；移动后自动请求 B。禁重发、回落、手开 B、重跑 control/H1、强激活、改策略。

## 授权与限制

- 续作按功能独立分支，指定 Pi `cyxbmw/gpt-6.2-sol/high` 验证，最多 5 项互不冲突。验后逐项清理、推 dev 和注解标签；勿改 main、发 Release 或改原件。
- 独占前查当批本机桌面授权，不代专项批准，单操作者。PVE 已准，不建账号／快照／嵌套；ETW 仅独立监测可申请提权，Orca／采集器不提权。禁注销、盲跑 8 MiB。H2 禁旧索引、换通道、改系统或执行策略，仅准 Scoop Python 补包。

<a id="evidence"></a>

`.local-analysis/priority-one/parity/`：test/parity-model（Pi 01a2b235-ffde-775f-a324-3a1f250646af）、test/parity-gui（Pi 01a2b236-0019-7358-936b-ea4f3dfb1ffe）。原会话续用，新槽验收，旧证据只读。

<a id="history"></a>

历史查 Git。

# PT Renew 交接

[进度](PROGRESS.md)：本地 `feat/main-protected-stub-review` 接续 0.143 `7f51e136`（dev 基线 `3ef5fac3`）。0.144 [受保护支路定位](docs/usage.md#旧板布后整理)已完成。两轮最终双配置各 30/30，真实 EXE 离屏通过；0.144 首轮断言误判已更正并保留证据。未合并、推送或打标签。

<a id="plan"></a>

## 当前任务

1. 续补 AUTOTRAX 1.57。下一步评估重叠支路的单层对照，只改变预览可见性，不改变主画布图层、全板复核或[混合历史](docs/topics/editing.md#旧板记录增删)。旧板不整板重编码，铜层 FT 第七词即使为 0 也不放宽；Ctrl+S 仅更新本窗自建副本，须备份及冲突保护。P→W 无 NET，仅几何检查。[EX-043](docs/exploration-backlog.md#ex-043) 原机往返及生产未验，PLIB3CON 缺设备不重试。
2. [H2](docs/verification/product/parallel-save-hardening-live.md#h2-renew-readiness) 未启动：冻结 3df5a7d0、签发候选 6100ef8。签发 Pi 01a27d90-4424-71d4-9a97-50d19823e1d9、唯一操作者 01a27d2f-33f5-725b-ab59-ef7c4cd33792。须当批原行双批准及 inspect 原回执，首守卫前 <500 ms 双读并发出。仅一次新槽 25 分钟，前 5 分钟未就绪停、末 7 分钟收尾；移动后自动请求 B。禁重发、回落、手开 B、重跑 control/H1、强激活、旧索引、换通道、改系统或策略。

## 授权与限制

本轮在 win-pve 原工作区，Fable 5 xhigh 单会话，不改派或唤醒旧代理。只做本地独立分支及隔离离屏；独立截图未验。禁动 main、合并、推送、打标签、发布、部署、代批和复用旧桌面许可。PR 须明确批准，创建者负责至可合并。保护原件、用户修改、既有构建、EXE 和证据；仅可回退整理本轮中间产物。

<a id="evidence"></a>

`.local-analysis/router143/`、`router144/`：两配置与 GUI 回执、清单和可恢复 ZIP。核验与整理工具在 `router141/`，两轮共用 `router143/driver.cpp`。旧证据只读。

<a id="history"></a>

历史查 Git。

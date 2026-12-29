# PT Renew 交接

[进度](PROGRESS.md)：本地 `feat/main-loop-keep-view`，0.154 [查看保留路径](docs/usage.md#旧板布后整理)完成。双配置各 30/30，真实离屏 31 图、撤销重做及另存重读通过。未合并或推送。

<a id="plan"></a>

## 当前任务

1. 续补 AUTOTRAX 1.57。下一步可评估在原板同时对照全部受保护路径与待删路径，标记须明确区分。定位不改勾选或断点；全保护禁拆，调间距不丢选择。维持全板复核和[混合历史](docs/topics/editing.md#旧板记录增删)。旧板不整板重编码，铜层 FT 第七词即使为 0 也不放宽；Ctrl+S 仅更新本窗自建副本，须备份及冲突保护。P→W 无 NET，仅几何检查。[EX-043](docs/exploration-backlog.md#ex-043) 原机往返及生产未验，PLIB3CON 缺设备不重试。
2. [H2](docs/verification/product/parallel-save-hardening-live.md#h2-renew-readiness) 未启动：冻结 3df5a7d0、签发候选 6100ef8。签发 Pi 01a27d90-4424-71d4-9a97-50d19823e1d9、唯一操作者 01a27d2f-33f5-725b-ab59-ef7c4cd33792。须当批原行双批准及 inspect 原回执，首守卫前 <500 ms 双读并发出。仅一次新槽 25 分钟，前 5 分钟未就绪停、末 7 分钟收尾；移动后自动请求 B。禁重发、回落、手开 B、重跑 control/H1、强激活、旧索引、换通道、改系统或策略。

## 授权与限制

win-pve 原工作区，Fable 5 主开发，用户指定验收由 Pi `cyxbmw/gpt-6.2-sol` high（0.154 `01a2c055-5e85-7244-98ab-9ac15e6cff44`）执行，不唤醒旧代理。仅本地独立分支、隔离离屏。禁动 main、合并、推送、打标签、发布、部署、代批和复用旧桌面许可。PR 须明确批准，创建者负责至可合并。保护原件、用户修改、既有构建、EXE 和证据；仅可整理本轮中间产物。

<a id="evidence"></a>

`.local-analysis/router154/`：`*-a`、`pi/`。程序 `build/router154/{dev,alpha}/pt-renew.exe`；审计与恢复分别用 `.local-analysis/` 下 `router151/audit.py a --focus`、`router141/pack.py router154 restore a`。

<a id="history"></a>

历史查 Git。

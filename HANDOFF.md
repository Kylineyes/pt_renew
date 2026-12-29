# PT Renew 交接

[进度](PROGRESS.md)：本地 `feat/main-move-silk`，0.164 [移动丝印文字与圆弧](docs/usage.md#旧板自由丝印编辑)通过。双配置各 30/30，最终离屏 14 图。标签 `v0.164.0-alpha`，未合并或推送。

<a id="plan"></a>

## 当前任务

1. 按用户目标持续迁移 AUTOTRAX 1.57，按功能提交并打本地附注标签，**每次提交后**核验清理本轮中间产物。C 盘空间紧，双版实测约 560–630 MB，归档另约 70 MB，保留 2 GiB 空闲。旧板不整板重编码，保留[混合历史](docs/topics/editing.md#旧板记录增删)，自动整理不放宽铜层 FT 第七词；Ctrl+S 仅本窗自建副本，须备份及冲突保护。P→W 无 NET，仅几何检查。[EX-043](docs/exploration-backlog.md#ex-043) 原机往返及生产未验，PLIB3CON 缺设备不重试。
2. [H2](docs/verification/product/parallel-save-hardening-live.md#h2-renew-readiness) 未启动：冻结 3df5a7d0、签发候选 6100ef8。签发 Pi 01a27d90-4424-71d4-9a97-50d19823e1d9、唯一操作者 01a27d2f-33f5-725b-ab59-ef7c4cd33792。须当批原行双批准及 inspect 原回执，首守卫前 <500 ms 双读并发出。仅一次新槽 25 分钟，前 5 分钟未就绪停、末 7 分钟收尾；移动后自动请求 B。禁重发、回落、手开 B、重跑 control/H1、强激活、旧索引、换通道、改系统或策略。

## 授权与限制

win-pve 原工作区，Fable 5 主开发，指定验收 Pi `cyxbmw/gpt-6.2-sol` high（0.164 `01a2c2c6-78ab-7764-aedf-10182834c6cf`），不唤醒旧代理。仅本地独立分支、隔离离屏。禁动 main、合并、推送、发布、部署、代批和复用旧桌面许可。PR 须明确批准，创建者负责至可合并。保护原件、用户修改、既有构建、EXE 和证据。

<a id="evidence"></a>

`.local-analysis/silk164/`：`*-b`、`pi/`；审计 `../repeat155/audit.py b --silk`。程序 `build/silk164/{dev,alpha}/pt-renew.exe`；恢复 `.local-analysis/router141/pack.py silk164 restore b`。

<a id="history"></a>

历史查 Git。

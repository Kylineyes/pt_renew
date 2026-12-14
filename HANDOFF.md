# PT Renew 交接

## 当前状态

[EX-030](docs/exploration-backlog.md#ex-030) 未闭环。P0-B 单主窗已过。P1 首槽未读窗，新版空闲拒绝未占槽。无在途，不重发。

<a id="plan"></a>

## 下一步

1. [P1](docs/verification/product/parallel-save-hardening-live.md#ex030-p1-live)：待用户留空闲，活动会话 2、Default、空闲 ≥15 秒，另批新计划。四阶段各 <500 ms 后另槽选线。弹窗、原图及退场未核不启 H2。禁旧索引、强激活、换通道及改系统、安装、执行策略。
2. CLI 缺自然加载内展开与关板送达。[原生另存](docs/reference/editing/pcb-save-as.md#windows-native-save-dispatch)需一次性 Windows 用户环境、非 Qt 定时器触发及收尾。

## 有效授权与限制

- 用户授权当前项目专用 PVE 客体隔离开发和本机验收，无需快照或嵌套虚拟机。ETW 非必需，仅准独立监测进程按需申请管理员权限，Orca 与采集器不提权。子任务用 Pi `cyxbmw/gpt-6.2-sol`、high，最多 5 个互不冲突的子代理，仅一人操作桌面。旧会话只读，旧批准和时限不复用。
- 可见 H2 尚未启动，仅一次，新槽独立 25 分钟；前 5 分钟准备未通过即停，末 7 分钟只收尾。移动后自动请求 B，不手动开 B，不重跑 control/H1。

<a id="evidence"></a>

## 按需查证

本机 `.local-analysis/acceptance-wave/ex030-orca/pve/p1/`、`build/pve30/read-p1-guard/`。文档单测有变，[旧宿主校验](docs/verification/product/parallel-save-hardening-live.md#ex030-target-host)拒绝当前检出。须核准同批候选和启动器。

<a id="history"></a>

历史按需查 Git，精简前全文：`git show eab201c:HANDOFF.md`。

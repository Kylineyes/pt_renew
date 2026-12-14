# PT Renew 交接

## 当前状态

[EX-030](docs/exploration-backlog.md#ex-030) P1、P2 首选与 M/T/Tab 分槽通过。[字段](docs/verification/product/parallel-save-hardening-live.md#ex030-p2-values)已离屏自检、无窗握手，未签发。

<a id="plan"></a>

## 下一步

1. 确认空闲、会话 2 活动及 Default。父级签 values，另一 Pi 五分钟内单次执行 M/T/X20/Tab/Y15 自动取消，父级复核。逐步双读，发出前 <500 ms，禁重发。提交回执另批。原图、续行、退场未核不启 H2。禁旧索引、强激活、换通道及改系统、安装、执行策略。
2. CLI 待核加载内展开和关板。[原生另存](docs/reference/editing/pcb-save-as.md#windows-native-save-dispatch)需一次性 Windows 用户环境、非 Qt 定时器触发及收尾。

## 有效授权与限制

- 已准专用 PVE 客体隔离开发验收，无需快照或嵌套。ETW 可选，仅独立监测可申请提权，Orca 与采集器不提权。子任务 Pi `cyxbmw/gpt-6.2-sol`、high，至多 5 个不冲突，仅一人操作桌面。旧会话只读，旧批准和时限不复用。
- 可见 H2 尚未启动，仅一次，新槽独立 25 分钟；前 5 分钟准备未通过即停，末 7 分钟只收尾。移动后自动请求 B，不手动开 B，不重跑 control/H1。

<a id="evidence"></a>

## 按需查证

`.local-analysis/acceptance-wave/ex030-orca/pve/p2/values-probe/`。[旧宿主校验](docs/verification/product/parallel-save-hardening-live.md#ex030-target-host)拒绝当前检出。须核同批候选与启动器。

<a id="history"></a>

历史：`git show eab201c:HANDOFF.md`。

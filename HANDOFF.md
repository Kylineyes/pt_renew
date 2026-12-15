# PT Renew 交接

## 当前状态

[EX-030](docs/exploration-backlog.md#ex-030) [H2 首图时限](docs/verification/product/parallel-save-hardening-live.md#ex030-h2-image-budget)预热 15.08→1.92 ms 仅内存，不代表现场。候选 8f45bf43… 未启动，批准为空，无现场在途。

<a id="plan"></a>

## 下一步

1. 离线做独立预热候选，核请求字段、按钮筛选等价与无目标握手，不覆盖绑定包。正式批另需新操作者资格、独立批准及签发方原回执。先审核再清理。现场前重新确认空闲。每步首次守卫前起算 <500 ms 双读并发出；禁回落或重发。未核准不启 H2。禁旧索引、强激活、换通道及改系统、安装、执行策略。
2. CLI 待核加载内展开和关板。[原生另存](docs/reference/editing/pcb-save-as.md#windows-native-save-dispatch)需一次性 Windows 用户环境、非 Qt 定时器触发及收尾。

## 有效授权与限制

- 已准专用 PVE 客体隔离开发验收，无需快照或嵌套。ETW 可选，仅独立监测可申请提权，Orca 与采集器不提权。子任务 Pi `cyxbmw/gpt-6.2-sol`、high，至多 5 个不冲突，仅一人操作桌面。旧会话只读，旧批准和时限不复用。
- 可见 H2 尚未启动，仅一次，新槽独立 25 分钟；前 5 分钟准备未通过即停，末 7 分钟只收尾。移动后自动请求 B，不手动开 B，不重跑 control/H1。

<a id="evidence"></a>

## 按需查证

`.local-analysis/acceptance-wave/ex030-orca/pve/p2/transition/h2-image-budget/`。`b063877d…` 仅冻结材料，来源变化需重核，不是授权。

<a id="history"></a>

历史：`git show eab201c:HANDOFF.md`。

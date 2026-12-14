# PT Renew 交接

## 当前状态

[EX-030](docs/exploration-backlog.md#ex-030) P1、P2 七步及双放弃三图续行已实测（后者仅 A 重读、自动关闭）。[外部正常收尾](docs/verification/product/parallel-save-hardening-live.md#ex030-p2-finish)新控制窗两图两击实测通过，原等待 0/0。已结束，无在途。

<a id="plan"></a>

## 下一步

1. 独立核业务放弃后后台控制窗能否自然取得前景，先核同批候选。开窗前重新确认空闲。每步首次守卫前起算 <500 ms 双读并发出；禁回落或重发。未核完整转场不启 H2。禁旧索引、强激活、换通道及改系统、安装、执行策略。
2. CLI 待核加载内展开和关板。[原生另存](docs/reference/editing/pcb-save-as.md#windows-native-save-dispatch)需一次性 Windows 用户环境、非 Qt 定时器触发及收尾。

## 有效授权与限制

- 已准专用 PVE 客体隔离开发验收，无需快照或嵌套。ETW 可选，仅独立监测可申请提权，Orca 与采集器不提权。子任务 Pi `cyxbmw/gpt-6.2-sol`、high，至多 5 个不冲突，仅一人操作桌面。旧会话只读，旧批准和时限不复用。
- 可见 H2 尚未启动，仅一次，新槽独立 25 分钟；前 5 分钟准备未通过即停，末 7 分钟只收尾。移动后自动请求 B，不手动开 B，不重跑 control/H1。

<a id="evidence"></a>

## 按需查证

`.local-analysis/acceptance-wave/ex030-orca/pve/p2/`。[旧宿主校验](docs/verification/product/parallel-save-hardening-live.md#ex030-target-host)拒绝当前检出。须核同批候选与启动器。

<a id="history"></a>

历史：`git show eab201c:HANDOFF.md`。

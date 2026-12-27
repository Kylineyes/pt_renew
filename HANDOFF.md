# PT Renew 交接

[进度](PROGRESS.md)：逐功能补原版差距，独立分支实现，每项 Pi 验证后推 dev、打新标签、清无用编译产物。已至 0.54 [高亮网清单和拆线](docs/topics/connectivity.md#高亮网络清单与试拆)、[KEY 调度与全表诊断](docs/topics/interaction.md#原式键盘宏表)、[独立画板分段](docs/topics/editing.md#独立画板精确分段)、[主窗 B 菜单块交换](docs/topics/editing.md#主窗口的规范走线块)、[KEY 调度和录制](docs/topics/interaction.md#原式键盘宏表)、[PCB 图元块](docs/topics/editing.md#独立项目的-pcb-文件块)、[逐网 DRC](docs/topics/connectivity.md#逐网设计检查)、[NET 与 EDIF 双向转换](docs/usage.md#网表格式转换)、[KEY 宏表](docs/topics/interaction.md#原式键盘宏表)、[PAD 模板](docs/topics/library.md#原式焊盘模板表)，见[独立项目与输出](docs/usage.md#独立画板项目)、[布线及内平面](docs/topics/connectivity.md)。余旧格式、配套工具、原版及生产对照。勿改 main 或发 Release。[043](docs/exploration-backlog.md#ex-043) 旧板精确写出仍待领取。

<a id="plan"></a>

## 下一步

1. [待办](docs/exploration-backlog.md)：030 待自然送达与回收，禁盲跑 8 MiB；040 待干净机；010–015、018、021–026 缺原程序对照；036 缺旧日志；041 待 GRAPH.DRV；029/033/034 待外测，035 缺原包与外链，032 禁注销。
2. [H2](docs/verification/product/parallel-save-hardening-live.md#h2-renew-readiness)：冻结 3df5a7d0、签发原候选 6100ef8；旧资格不复用。签发者 Pi 01a27d90-4424-71d4-9a97-50d19823e1d9、唯一操作者 01a27d2f-33f5-725b-ab59-ef7c4cd33792。需当批用户空闲原行双批准及 inspect 原回执。首次守卫前 <500 ms 双读并发出。禁回落、重发、旧索引、强激活、换通道、改系统或执行策略。仅准 Scoop Python 补包。

## 有效授权与限制

- 独占前查桌面授权，限本机且不代专项批准；Pi `cyxbmw/gpt-6.2-sol/high`，最多 5 项并行且互不冲突，桌面单操作者。
- PVE 已准，不建账号／快照／嵌套；ETW 仅独立监测可申请提权，Orca／采集器不提权。旧会话只读，旧许可不复用。
- 可见 H2 仅一次，新槽 25 分钟；前 5 分钟准备未通过即停，末 7 分钟只收尾。移动后自动请求 B，不手动开 B，不重跑 control/H1。

<a id="evidence"></a>

`.local-analysis/priority-one/parity/`：test/parity-model（Pi 01a2b235-ffde-775f-a324-3a1f250646af）、test/parity-gui（Pi 01a2b236-0019-7358-936b-ea4f3dfb1ffe）。同批续用，旧批只读。

<a id="history"></a>

历史查 Git。

# PT Renew 交接

[进度](PROGRESS.md)：逐功能补原版差距，独立分支实现，每项 Pi 验证后推 dev、打新标签、清无用编译产物。已至 0.83 [PADS 封装与路由](docs/usage.md#pads-封装与实例) `82d`、[同源网表提取](docs/usage.md#pads-网表段转-net) `83a`。勿改 main 或发 Release。[043](docs/exploration-backlog.md#ex-043) 旧版往返仍待验证。

<a id="plan"></a>

## 下一步

1. [2NET 和 PADS2PCB 隔离对照](docs/reference/board/reverse-architecture.md#translator-reference) `parity/dialects/ref4,6,8` 已取得；原式网表 `77a/78a` 通过；[PADS 封装和元件](docs/reference/board/reverse-architecture.md#pads-parts) `ref9–15` 已对照；[门与封装索引](docs/reference/board/reverse-architecture.md#pads-gates) `ref16–18` 已核对，0.84 网表 `84b` 已验，续做板图。生产实测需明确设备和授权。[旧库转换](docs/topics/library.md#旧库迁移) `58a` 仅合成库，PLIB3CON 缺安全设备，不再仿真。
2. [待办](docs/exploration-backlog.md)：030 待自然送达与回收，禁盲跑 8 MiB；040 待干净机；010–015、018、021–026 缺原程序对照；036 缺旧日志；041 待 GRAPH.DRV；029/033/034 待外测，035 缺原包与外链，032 禁注销。
3. [H2](docs/verification/product/parallel-save-hardening-live.md#h2-renew-readiness)：冻结 3df5a7d0、签发原候选 6100ef8；旧资格不复用。签发者 Pi 01a27d90-4424-71d4-9a97-50d19823e1d9、唯一操作者 01a27d2f-33f5-725b-ab59-ef7c4cd33792。需当批用户空闲原行双批准及 inspect 原回执。首次守卫前 <500 ms 双读并发出。禁回落、重发、旧索引、强激活、换通道、改系统或执行策略。仅准 Scoop Python 补包。

## 有效授权与限制

- 独占前查桌面授权，限本机且不代专项批准；Pi `cyxbmw/gpt-6.2-sol/high`，最多 5 项并行且互不冲突，桌面单操作者。
- PVE 已准，不建账号／快照／嵌套；ETW 仅独立监测可申请提权，Orca／采集器不提权。旧会话只读，旧许可不复用。
- 可见 H2 仅一次，新槽 25 分钟；前 5 分钟准备未通过即停，末 7 分钟只收尾。移动后自动请求 B，不手动开 B，不重跑 control/H1。

<a id="evidence"></a>

`.local-analysis/priority-one/parity/`：test/parity-model（Pi 01a2b235-ffde-775f-a324-3a1f250646af）、test/parity-gui（Pi 01a2b236-0019-7358-936b-ea4f3dfb1ffe）。同批续用，旧批只读。

<a id="history"></a>

历史查 Git。

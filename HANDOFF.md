# PT Renew 交接

[进度](PROGRESS.md)：无人值守 GUI 完成。v60 修复大半径圆弧端帽丢失，发行核验静态导入。含 v59 网表修复的诊断包 23 项，Qt 五组 378 项、打包 23 项通过。未发行，H2 未启动，桌面无输入。

<a id="plan"></a>

## 下一步

1. [待办](docs/exploration-backlog.md)：030 待正式自然送达与回收，禁盲跑 8 MiB；040 待正式包、加载路径及干净机；023 待原 DRC 对照；012 待旧代码页与原软件往返；041 待 GRAPH.DRV 槽目标与调用约定。035 缺原包与外部链；029/033/034 待外测，032 禁注销。
2. [H2](docs/verification/product/parallel-save-hardening-live.md#h2-renew-readiness)：冻结 3df5a7d0、签发原候选 6100ef8；旧资格不复用。签发者 Pi 01a27d90-4424-71d4-9a97-50d19823e1d9、唯一操作者 01a27d2f-33f5-725b-ab59-ef7c4cd33792。需当批用户空闲原行双批准及 inspect 原回执。首次守卫前 <500 ms 双读并发出。禁回落、重发、旧索引、强激活、换通道、改系统或执行策略。仅准 Scoop Python 补包。

## 有效授权与限制

- 独占前查桌面授权，限本机且不代专项批准；Pi `cyxbmw/gpt-6.2-sol/high`，最多 5 项并行且互不冲突，桌面单操作者。
- PVE 已准，不建账号／快照／嵌套；ETW 仅独立监测可申请提权，Orca／采集器不提权。旧会话只读，旧许可不复用。
- 可见 H2 仅一次，新槽 25 分钟；前 5 分钟准备未通过即停，末 7 分钟只收尾。移动后自动请求 B，不手动开 B，不重跑 control/H1。

<a id="evidence"></a>

`.local-analysis/priority-one/`：v60、v59、v58、v57、v56、v55、h2。旧 v47 modal 回放见 `.local-analysis/v47-modal/`。

<a id="history"></a>

历史查 Git。

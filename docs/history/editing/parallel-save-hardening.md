# 并行修复：载入生命周期与 PCB 写出校验

> 历史记录，仅适用于当时的版本、输入和授权。现状见[文档导航](../../README.md)。

本轮从 `dev=0655a004a2772e3624f73eb9cb3341ded0f7ef74` 开始，由协调者在 `feat/parallel-save-hardening` 集成验收。产品源码及正式测试固定候选为 `374b1d7fdf0e06fd0a7b31890348cc243f7306ca`。普通产品新增能力门继续关闭，默认 writer 继续拒绝 Created，原 AUTOTRAX 单线保存重开样例及默认编码仍未核定。

## 修改与实际行为

后台读取未完成时，同步探测或关闭意图已经作废旧任务，旧实现却继续维持 loading；迟到回调还能解锁后续有效读取。放弃更改确认框的嵌套事件循环也可能递归弹框，或让已过期读取覆盖当前修改。本轮统一作废载入状态，回调在修改任何状态前核对代次，确认返回后再核对代次、修订和文档。取消关闭仍保留工作副本与历史，并立即恢复打开、另存能力。详见[主窗修复](../../reference/editing/mainwindow-load-lifecycle.md)。

writer 过去使用 Qt 的模糊几何相等判断，直接调用者对模型施加极小的小数修改时，可能返回成功却静默丢弃修改。本轮改为按点和矩形的分量精确核对，对不合约束的修改在发布前拒绝；正常整数移动、删除、显式新增编码和原字节保留规则不变。详见[写出校验](../../reference/editing/pcb-writer-boundaries.md)。

## 并行所有权与审查

| 工作线 | 独立分支／提交 | 实际修改范围 |
| --- | --- | --- |
| 主窗载入生命周期 | `fix/mainwindow-load-lifecycle`／`007f80f` | `MainWindow.cpp/.h`、`EditingTests.cpp`、专项报告 |
| PCB 写出精确核对 | `fix/pcb-writer-boundaries`／`f2b4dd4` | `LegacyPcbWriter.cpp`、Writing／TrackCreatedWriting 两组测试、专项报告 |
| 原软件定向诊断 | `research/native-startup-diagnosis`／`4183db4` | 独立报告与忽略目录证据，未修改产品 |
| 固定候选独立 GUI 验收 | `verify/parallel-save-hardening`／`49b776c` | 独立报告与忽略目录诊断宿主、证据，未修改产品 |

两路产品修改不重叠。父逐项核对提交文件均属于各自授权范围，保留 no-ff 合并记录。共享 CMake、最终集成和桌面移交由父掌握，本轮没有改 CMake 或能力门。所有代理实际为 Pi `deng/gpt-6.1-sol`、`high`，由原 model／thinking／assistant／成功工具事件复核；本轮未派发纯二进制逆向。

## 自动化验收

主窗新增回归使用真实 Qt 线程池和两道信号量门闸固定异步顺序；旧代码得到 9 个功能失败，修复后通过。再单独移除 finished 前置代次检查，跨代回归准确失败，恢复检查后通过；最终 Editing 34 项通过。中间编译错误、观察点调整及临时敏感性实验均保留原记录，不冒充功能结果。

写出新增回归实际调用发布入口：普通发布 20 行、显式 Created 发布 1 例在旧代码上失败，修复后通过，并保留输入和“拒绝时不创建目标”的断言。该问题针对不合约束的直接模型调用，不表示正常编辑接口会生成小数。

父在固定候选上完成全量配置、构建和 CTest，每个子进程由原创建者记录真实 wait=0：

| 配置 | CTest | CTest 原日志耗时 | 原创建者计时 |
| --- | --- | ---: | ---: |
| Debug | 23/23 组通过 | 125.68 秒 | 125.739 秒 |
| Release | 23/23 组通过 | 18.92 秒 | 18.989 秒 |

两配置在测试前后核对同一 126 个源码／测试／CMake 文件摘要；独立 GUI 候选按父冻结的全部 355 个受版本控制文件核对后构建。自动化使用 offscreen，真实 GUI 结论另记，不以测试代替桌面验收。

## 当前现场与兼容边界

独立 Qt 核心范围已取得实际窗口证据，完整原始记录与限制见[现场报告](../../verification/product/parallel-save-hardening-live.md)：

1. 真实读取排队时移动已有 FT，并实际 Undo／Redo；失败返回后仍保留 INPUT 修改、历史和打开／另存动作。
2. 同步失败探测作废旧任务并立即恢复动作；两道线程池门闸固定顺序，旧 watcher destroyed 后，后续读取仍被第二道闸门阻塞，打开／另存继续禁用；释放后才恢复。
3. 旧读取排队时实际关闭板图、取消放弃；随后旧读取完成不替换文档，不发送过期业务完成信号，dirty／历史保留。
4. 真实主窗显式另存发布74字节新文件；菜单 Undo 后 dirty、Redo 后 clean，13:10:51实际重开输出，两 FT 均为 Loaded、clean、无撤销重做历史。13:12:53原创建者正常 wait=0、forced=false。

父核对355项快照、18张RPC原图与实际image回执、两份输入摘要、输出原字节和原Popen身份。输出仅将首FT的四坐标改为累计位移 `(75,90)` 对应的 `(175,190) → (475,590)`；附加值42、其余FT、混合换行及DOS EOF均保留。输出SHA-256为 `51dbf589b06cc7b6fdd1d24b20f2c2b8b4a84fe4e95508b51466ee6474e786d3`。

现场的第二次移动来自控件树重排后误用旧索引，原名为 `s02-pending` 的图不作为排队证据；第三次移动发生在实际排队后。原误点、图和日志全部保留，累计位移按实际历史记录，不改成“一次移动”。原12:33–13:18时段与13:11收尾要求保留；父13:10追加仅重开／关闭的有限GO，调整截止为13:21、13:14只收尾，原owner schedule未覆盖；实际重开和关闭仍早于原对应截止。

本次真实GUI没有重演确认框内API重入、显式新增、默认Created拒绝、F3／文本焦点或原生文件框。确认重入有本轮自动化证据，显式新增及原生另存有前轮证据；不把它们列为本次现场通过。诊断宿主调用固定真实MainWindow API并明确标注合成输入输出，普通新增入口仍未开放。

原软件两槽均有单次公开 Shortcut Enter 后实际打开 `SYN1.PCB` 的日志。首槽 OpenGL 宿主黑线时，DOSBox 自身客体捕获已可辨，证明该轮客体状态与宿主呈现分离；第二槽配置请求 `direct3d`，未取得实际后端初始化证据，选择 Take screenshot 后没有生成客体 PNG，不能记为捕获成功或后端对照通过。尚未验证 File／Status、空板、新段保存及原软件重开，默认字段未知。

父独立复核两槽原安装 99 项、运行副本各 99 项及各 1 项输入的集合、大小与 SHA-256 不变；两目标和两控制服务均原 Popen wait=0。14 张宿主图和 1 张客体图能匹配指定模型实际 image 回执。详见[原软件诊断](../legacy/native-startup-diagnosis.md)。不会把客体可辨提升为原软件兼容可用。

## 本机证据

父证据根为 `main-2/.local-analysis/parallel-development-20261103/`，包含任务完整范围、文件所有权、原模型记录位置、候选冻结清单、双配置原日志／wait、源码测试审计及原软件／GUI 独立复核脚本与结果。

子工作树分别保存 `.local-analysis/mainwindow-load-lifecycle/`、`.local-analysis/pcb-writer-boundaries/`、`.local-analysis/native-startup-diagnosis/`、`.local-analysis/parallel-save-hardening-live/`。四项工作均已由对应代理结算；原软件第一次正式接管因已有会话仍忙而在 readiness 超时、未注入，该失败记录保留，空闲后同 Task、同 Pi 会话重试完成。外部终端的 release 回执为 retained／external_terminal／processAction none，不表示 Pi 操作系统进程退出；真实桌面目标与服务的退出另有原 wait 证据。

这些证据、原软件、截图、构建和会话均不提交。原安装只读；运行使用隔离副本；未操作 main、tag 或发布。

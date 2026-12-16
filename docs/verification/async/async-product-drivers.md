# 实际兼容性驱动与基础解释器依赖

从核对的 `dev=origin/dev=4f3ac63a9924191cbd0504a85277edb484e39481` 建立独立分支 `feat/async-product-drivers`，接续[阶段剩余时限与创建者运行器](async-product-deadlines.md)。本阶段完成实际客户端/监督器兼容性入口、单请求邮箱、创建前材料核验和基础解释器依赖接入。生产入口默认禁用，`ready_for_live=false`，没有新的GUI任务、真实控制服务、产品启动、COM/UIA、输入钩子、截图或键鼠请求。

## 实测确认虚拟环境重定向器缺口

使用新建的标准库无GUI进程，先保存原Popen及其创建时句柄身份，再由实际执行代码通过原管道报告PID，最后stdin EOF并等待原对象退出：

| 启动方式 | 原Popen PID | 实际执行PID | 结果 |
| --- | ---: | ---: | --- |
| 虚拟环境 `Scripts/python.exe` | 55312 | 22916 | 不一致，不能充作执行进程的原Popen |
| 基础 `python.exe` | 36908 | 36908 | 一致，原退出0 |

虚拟环境重定向器自身原退出0已保存，其执行子进程缺少创建者原Popen见证；不能借后开的查询句柄补为完整链。前阶段假API探针和使用基础解释器的无GUI链不证明虚拟环境路径可用，原测试和冻结保持不变。

`FrozenProgram` 与 `BoundedUiaProbe` 现在在创建前拒绝带 `pyvenv.cfg` 的重定向器。需要第三方库时，直接启动基础解释器并使用 `-I -S -B -X utf8`，避免自动加载用户site或继承的PYTHONPATH。

`python_environment.py` 核验完整依赖树、Python版本和摘要，显式加入冻结路径。`.pth`只支持冻结目录内的路径和唯一的原 `import pywin32_bootstrap`；未知执行行、越界路径、额外/改变文件和版本不符都拒绝。pywin32 DLL目录句柄保持到进程退出。原控制服务仍须从独立77文件副本加载，依赖激活不会提前导入控制包或COM/UIA。

本机新依赖副本共 **6,267文件、141,466,783字节**。一次真实基础原Popen的隔离加载取得MCP 2.3.0、Pydantic 2.14.1、JSON Schema 4.26.0、AnyIO 4.15.1、Pillow 13.0.0和NumPy 2.5.4的新副本来源，执行PID与原Popen同为69220，原退出0、原报告审计通过，安装来源前后摘要一致。本次从创建者启动到本地报告结算 **6.8892935秒**，不含复制依赖的离线准备；这只是该组无GUI依赖加载样本，不是UIA耗时、未来上界或20/50/55/60秒竞争时限证明。

## 创建前完成具体材料核验

`CompatibilityLaunch` 默认禁用，要求全新输出根。在任何监督器或握手进程创建前，先核对具体客户端批准、指定Pi环境/session首记录、服务批准原字节、实验22文件EXE/部署、新输入三副本、77文件包、完整源码、基础解释器和完整依赖；监督器、客户端、服务与探针必须共享同一冻结源码及解释器依赖。

客户端批准明确 `product-compatibility` 范围、同Context、输出目录、持续控制授权消息、唯一产品启动/连接、32探针及原诊断/收尾绝对截止。服务批准沿用 `diagnostics-only`、原600/900预算和同授权消息，启动器摘要也须对应冻结源码。工具schema在启动前提供冻结参考，实际initialize/tools/list后逐字比较，变化即拒绝，不能现场放宽。

原启动35秒截止现在写入launch计划，父预检/落盘与子预检/依赖加载/驱动导入共享，子进程不能在源码校验后重新领取35秒。35/5/40退出余量、600/900总预算、失败120秒及门闩20/50/55/60秒约束均不扩大。全部角色报告仍由各原创建者持有同一Popen，并逐层等待和验收。

<a id="pve-materials"></a>

### WIN-DEV-PVE 的只读材料核对

基线 `3d4faac`。在启动任何兼容性进程之前，分别核查 [freeze 的部署摘要](../../../tools/freeze_async_product.py)、[客户端原要求](../../../tools/async_product_client/client_driver.py)和[探针包装清单](../../../tools/async_product_client/probe_environment.py)。本机缺的不是单一 SDK：

- 本机 Scoop 基础解释器 3.15.3，映像 SHA-256 前缀 095bd96a，已装 mcp。基础解释器的 Lib/site-packages 不含 windows_mcp、comtypes 及五个指定生成文件；环境变量指向的两个 uv 工具／解释器目录均不存在。不能从已通过的模拟 MCP 连接推导出 UIA 可用。
- 只读遍历本工作树 build、.local-analysis、同机 Orca 项目工作树根及 Scoop 的 uv 持久目录，未跟随联接或符号链接。找到九份 pt-renew.exe，逐个 SHA-256 **均不等于**实验部署要求的 782a769f…；其中当前优先级一产品为 a5d3d9ac…。未发现展开的 UIAutomationClient.py 或 comtypes_cache.py。未检查压缩包内部或全盘，不断言历史材料已丢失。
- 原始清单 `.local-analysis/priority-one/async-inventory.json`（af881189…）。仅导入项目校验模块，未加载控制包或 COM、没有创建客户端／监督器／目标，未计入 5 秒或 32 次额度。下一步须取得可逐字核对的原 22 文件部署、77 文件控制包及配套服务和探针依赖，或按新候选重新核定完整链；单装同名包、替换旧摘要、直接使用普通 Release 均不能补足原证据。仍为 `ready_for_live=false`。

同范围复核的 v36-inventory.json（8599758c…）仍找到 9 份程序映像，均不匹配 782a769f…；不跟随重解析点，共跳过 8168 处，无读取错误。Scoop Python 3.15.3 的持久目录有 mcp 2.3.0，仍未发现 windows_mcp、comtypes 和五个包装。该次清单记录的是重新链接前的 priority-one/product/pt-renew.exe（8831060e…）。构建后重新核对清单中的九个路径，只有该文件改变（4a034785…），仍非实验部署。离线复核 Pi 01a28001-c2f3-7149-bbf1-81fdc52e045c，cyxbmw/gpt-6.2-sol high。此范围不含归档内部，不据此宣称全盘不存在；[当前基线差异](../product/parallel-save-hardening-live.md#h2-renew-readiness)及独立冷读不能补足控制服务、原创建者或许可。

<a id="experiment-lineage"></a>

### 能否从旧实验分支重建当前客户端目标？

**旧源码可查，但重建不能自动恢复旧资格，也不能据此验证当前开发版。** 原分支 `experiment/async-result-barrier` 和远端跟踪引用均指向 `c4e3ec5`。可用 `git show c4e3ec5:CMakeLists.txt` 核对默认关闭的 PT_ENABLE_ASYNC_EXPERIMENT，配套实现和测试仍在该提交的 src/experiment/AsyncExperiment.cpp、tests/AsyncExperimentTests.cpp。门闩实现见 `98a4321`。本次只读核对，未运行旧程序或自测。

- **回调行为不同。** `git show c4e3ec5:src/ui/NetlistBrowser.cpp` 第 77、91 行，发起 NET 和过期返回均会 rebuild。开发版 `6c1c286` 的[同一入口](../../../src/ui/NetlistBrowser.cpp)保留原状态，过期只恢复控件。两版均依据代次、板图和网表身份拒绝过期铜分析。即使原部署找回，也不能用旧 NET 实验替新版筛选保留作证。
- **识别条件不同。** [发现](../../../tools/async_product_client/discovery.py)与[窗口策略](../../../tools/async_product_client/product.py)要求“不支持保存”和独立实验后缀。开发版[主窗口](../../../src/ui/MainWindow.cpp)显示“另存为新文件”或“可另存为”，普通构建也没有旧实验 CLI。不能只换 EXE 摘要或把标题改成模糊匹配。
- **新候选的前提。** 只引入门闩与事件见证，保留当前业务代码；在独立构建中验证对照、竞争、中止和单次释放。重新冻结部署、输入和依赖并按新窗口身份验证，再决定是否进入真实客户端兼容性测试。旧资格、旧时限内的回执与当前进程内图片均不能移用。

[开发版冷读端](async-product-probe-runtime.md#qt-cold)进一步确认：窗口标题并非唯一不匹配。主窗、画布、NET 操作按钮也需要基于同批原始字段重新验证。

## 逐条显式兼容性命令

`supervisor_driver.py` 持续持有原客户端，等待其结束时只做本地原Popen观察，不把产品整段操作误限成启动后5秒；实际退出后仍按原5秒等待/报告核验。`client_driver.py` 在同一个持续客户端中持有原服务连接、ProductBootstrap和全部部分初始化对象，并运行 `DriverMailbox`。

邮箱只接受一条在途命令。每条必须携带完整 `context/id/parent/action/arguments`，文件名匹配唯一ID；已消费原件和回复保留，改写、重复ID、旧token、错上下文或预排队列均拒绝。`tools/async_product_command.py --root <本轮客户端目录> --request <完整命令JSON>`只原子提交该条命令，不自动读图、等ready、续发或发送桌面请求。结果写入 `replies/0001.json` 等新文件；如果回复持久化跨越原截止，另存 `0001-rejected.json` 并锁存失败，不能以先前返回记录继续输入。

| 命令范围 | 可执行内容 | 拒绝内容 |
| --- | --- | --- |
| 创建/基线 | 一次原服务/产品创建、一次主窗发现、基线图、实际read/ack | 重新连接、重复创建、伪造observed |
| 可见命令 | 命令图及实际read；NET打开文件框按钮一次 | 兼容性任务触发铜门闩 |
| 原生文件框 | 初图/read、冻结路径Type一次、路径图/read、明确取消 | 打开目标B、任意路径/Enter、跳过read |
| 关闭/停止 | 主窗/dirty模态原规则正常关闭、原Popen退出后服务EOF及报告 | 未读dirty框先放弃、未退出产品先停服务 |
| 失败 | 保留首次失败/token/120秒/原截止，冷却后明确取消及关闭 | 竞争、release、Delete、任意工具入口或新连接追ready |

<a id="explore-ex-035"></a>

实际read继续由 `PiReadVerifier` 核对指定 `deng/gpt-6.1-sol high` 的原JSONL/image/hash及内容判断；邮箱和驱动不自动提供ack，也不代替截图子代理。基础依赖接入同样用于独立探针，父的5秒上限包含源码/完整依赖预检、原创建、结果核验和落盘，冷成本尚未现场验证。

[探索 EX-035](../../exploration-backlog.md#ex-035)。

## 验证、冻结与剩余条件

新测试覆盖完整NET兼容性假会话的实际read→冻结路径Type→取消→关闭→stop；目标B打开/铜门闩/竞争/release拒绝；旧token/会话/队列/原件改写/慢回复；完整材料不符时根Popen创建0；重定向器拒绝、`.pth`与版本/摘要变化、基础隔离进程原PID一致及共享启动截止。假GUI、合成read与无GUI依赖进程不授予产品GUI通过。

`freeze_async_product.py`支持显式冻结完整Python依赖副本，同时包含新客户端/监督器/命令工具、全部模块/测试、原77文件包/22文件实验部署/输入。它不创建批准、Task或进程，不开启预算或产品启动次数。旧175/152文件冻结、全部失败/归档/旧任务和原安装只读；不直接执行旧演练脚本。

仓库Python全集 **395项通过，39.505秒**，本轮新增22项。此前一轮394项通过；随后395项回归中既有 `test_exit_identity_mismatch_keeps_original_exit_evidence_without_second_wait` 得到原退出1而期望0，保留该失败日志。新目录对完全相同的无GUI用例定向诊断取得原Popen/句柄0、capture_errors空及全部已发现子孙0，随后全集395项通过；首次失败的具体原因仍未定位，未修改原控制源码、放宽或跳过测试，不追溯消除失败。原有runner历史未定位失败也保持。

本机证据在 `.local-analysis/async-product-drivers/`。实际控制服务、Qt/UIA/文件框兼容性及原完整动作时限仍未通过，正常NET/铜含发现31/22次、32次上限及 `ready_for_live=false` 保持。依赖加载6.89秒样本不能当作5秒UIA探针通过，也不能用来延长原阈值。

下一步要先审阅真实COM/UIA所需依赖和冷成本，再形成具体兼容性Task/Dispatch/指定Pi会话及完整冻结材料，说明实际开始时间、预计时长与桌面/进程范围后执行必要现场。持续键鼠授权有效，不重复索权、不先启动进程等待批准，不恢复已结算/abandoned任务，不追加连接或竞争组追ready。

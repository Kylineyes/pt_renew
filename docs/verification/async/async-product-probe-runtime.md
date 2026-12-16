# 探针专用依赖、私有缓存与COM生命周期

从核对的 `dev=origin/dev=6479a1a78bf801579c4cc1338a55199f84d0f8bb` 建立独立分支 `feat/async-product-probe-runtime`，继续[实际兼容性驱动](async-product-drivers.md)的冷探针工作。生产入口默认禁用，`ready_for_live=false`；原5秒/32次、20/50/55/60秒门槛及35/5/40退出余量、600/900秒总预算不扩大。

## 本阶段查明的运行时缺口

上一阶段探针与服务共用6,267文件、141,466,783字节完整Python依赖，每次探针前后均核对整棵目录。该方案只取得无GUI完整依赖导入样本，没有证明真实UIA查询可在5秒内结束。

对冻结77文件包的源码复核还发现：`uia/core.py`虽将自动化对象设计为延迟单例，但`uia/events.py`在类定义中调用 `_AutomationClient.instance()`，所以导入整个`windows_mcp.uia`就会创建自动化对象。`comtypes`首次导入自动调用一次CoInitializeEx，原`_AutomationClient`构造还会调用一次CoInitialize；原探针只显式释放其自身一次CoInitializeEx，不能把该布尔值当全部COM初始化均已平衡的证据。

原包 `uia/comtypes_cache.py` 会使用按sys.prefix命名的临时锁，单块锁等待约10秒、总等待最长120秒，并在缓存损坏后删除/重生成包装。父等待5秒不代表该调用已经停止。这些原安装、包与旧冻结字节均没有修改，也未用它们的旧结果追溯补验。

## 完整comtypes依赖及私有工作副本

`probe_environment.py` 从已经冻结的完整依赖中复制**整个comtypes包**，保留已有UIAutomationClient/stdole生成包装，不按一次导入观测删文件。实际156文件、1,393,576字节。服务和持续客户端仍使用原完整依赖；客户端材料核验要求探针包每个文件逐字对应服务完整清单内全部`comtypes/`文件，基础解释器仍必须相同，不能换成未冻结或不同版本依赖。

每个子探针在原截止内创建独立 `runtime/dependencies` 工作副本及 `runtime/temp`，首次导入前安装本进程只读审计，保护源模板、冻结源码、77文件包及私有可执行依赖。原缓存锁名称和API仍沿用，但临时目录是本子进程独享目录，不与其他进程的全局缓存锁共用。审计拒绝对冻结/私有可执行字节的写入、删除或替换；原损坏缓存修复路径因此失败，不允许通过自动生成改变候选。

退出前再次核对源模板和工作副本。临时目录设置只作用于该子进程并在作用域退出时恢复，安装副本和其他工程环境不改。父仍保存原Popen，超时写stop标记，迟到exit0只补生命周期，不能采纳迟到结果、重发查询或清除失败。

## COM原调用计数与清理

`com_apartment.py` 在独立STA线程首次导入前安装限定加载器，只给 `comtypes` 和 `windows_mcp.uia.core` 提供**模块局部ctypes代理**；不替换全局ctypes模块或原DLL函数实现。CoInitialize/CoInitializeEx/CoUninitialize照常调用原API并原样返回，记录原线程、HRESULT、是否返回以及逐次余额。失败/未知初始化不能记作一次成功，也不能过量释放。

comtypes原atexit清理登记被本作用域持有，结束时执行原回调一次；先释放UIA单例引用，再按本线程实际取得的剩余额度调用CoUninitialize。scope结束后移除导入包装，避免再次自动清理造成重复释放。原UIA模块内部的等待重试在此独立只读探针中明确拒绝，不把第一次错误变成自动重试。以上包装只在新冻结子进程加载，原包源码、控制服务门禁、指示层与阈值不改。

父验收不只看 `com_uninitialized=true`，还须独立重算COM调用清单：同线程、原API/HRESULT成功、先取得再释放、各步余数相符且最终0；私有依赖前后也必须一致。假API回归覆盖显式初始化、comtypes自动初始化及原UIA额外初始化共三次的平衡。真实UIA对象创建和三次初始化路径尚待现场确认。

## 一次COM导入核验及准确边界

2026-10-30 **15:42（UTC+8）**，预先说明时间和范围后运行一次新隔离进程：仅导入comtypes/comtypes.client，不加载windows_mcp，不创建UIA自动化对象，不查询窗口或桌面，不启动产品/控制服务或图片任务。

原Popen PID40288、birth134378197901905153、基础Python映像与实际执行PID一致，原退出0；comtypes1.4.17实际来源为本次私有副本。原日志记录两次CoInitializeEx（HRESULT0/1）和两次CoUninitialize，余额0、父独立审计通过。它只覆盖显式STA初始化和comtypes导入自动初始化，没有覆盖UIA对象初始化。

| 本次观察 | 时间 |
| --- | ---: |
| 父预检结束 | 起点后0.033700秒 |
| 子进程从execute入口到导入/清理及工作副本核对完成 | 0.473190秒 |
| 父预检起点→原退出/结果/来源核验完成 | 2.864949秒 |
| 父最终结果落盘完成 | 2.867147秒 |

该父区间包含一次额外的原完整6,267文件依赖只读复核。模板/私有依赖、原完整依赖及安装来源保持摘要不变。此组导入核验在原5秒内；它不是完整UIA观察、Qt兼容性、产品全动作时限或未来耗时上界，不自动提高live-ready，也不重复运行追更快结果。

`BoundedUiaProbe`新增父预检、request落盘、原Popen创建、原退出观察、结果/源码核验及最终返回时间；子端记录源码核验、私有副本、依赖激活、查询和清理、工作副本核验时间。接收前保存的parent-timing仍标为未接受；只有最终审计落盘及原截止检查成功后，内存账本才接受。写入成本始终在原截止内，不能把阶段计时重新从ready/request/ack起算。

## 验证、冻结与下一步

测试使用假API/时钟/COM和合成会话，保持每窗双轮UIA、身份/owner/DPI/焦点、普通post_native与真实read关口。新增专项覆盖完整comtypes子包来源、缺包装/额外包拒绝、私有缓存与只读审计、模块局部导入包装、COM自动/额外初始化平衡、失败清理、错线程/HRESULT/顺序、父独立重算及分段时钟。原停止检查点现在早于COM/DPI初始化，已停止时不新建任何上下文。

冻结工具可同时保存完整服务依赖和独立探针包，校验两者来源一致，包含全部新模块、计时工具、测试与报告；不生成批准或启动任务。新证据在 `.local-analysis/async-product-probe-runtime/`。旧Task/Dispatch/批准/失败/abandoned/归档/152、175、6,454文件冻结及原安装只读，旧演练不直接执行。

仓库Python全集 **409项通过，41.586秒**，本轮新增14项；无变化C++产品未重建，也未重复产品CTest矩阵。首次最终全集的假worker测试受其他测试预导入comtypes影响，新“首次导入”检查正确拒绝，已补假测试的模块隔离后全409通过，生产检查未放宽，失败日志保留。开发中helper提取的导入遗漏已修正并经定向/全集覆盖；原runner历史未定位失败的记录保持，不能由本次通过追溯消除。

<a id="explore-ex-035"></a>

当时的下一步仍需具体兼容性Task/Dispatch与Pi `deng/gpt-6.1-sol high`会话，核对实际模型、原read记录和全部材料后，再验证真实UIA对象、Qt控件和完整冷探针5秒路径；现场前说明具体开始时间、预计时长和桌面/进程范围。必要键鼠授权持续。正常NET/铜含发现31/22次、32次上限及 `ready_for_live=false` 保持，未进入NET/铜新竞争。

[探索 EX-035](../../exploration-backlog.md#ex-035)。上面的模型与任务身份只属原记录，不作新批授权。

<a id="qt-cold"></a>

## 开发版 Qt 自有窗口与独立 UIA 冷读端

这是字段兼容性对照，**不是**旧 77 文件包的 Python 探针、正式客户端计时或竞争放行。[旧实验与开发版差异](async-product-drivers.md#experiment-lineage)已排除直接复用旧部署。保留原策略要求，不把测试用 Qt 对象名填进 UIA 的 AutomationId，不用焦点替代默认按钮证据。

- [构建](../../../tools/build-priority-windows.ps1)只在显式 -ColdUia 时编译独立 [C++ 读端](../../../tools/PriorityUia.cpp)。[目标](../../../tools/PriorityWindows.cpp)在本槽 B.PCB 副本上运行。目标和观察进程由[同一父进程](../../../tools/priority_uia.py)分别以原 Popen 创建、交接和等待。只读端核原管道、继承的父句柄、目标创建时间、前景、输入标记、可见窗口集合、窗口归属、GUI 线程和焦点；查询句柄不替代父级原句柄。
- 读端在同一线程设置逐显示器 DPI 上下文、初始化 STA、取两轮原始视图缓存，记录窗口、控件类型、标识、RuntimeId、焦点、坐标、模态与 Legacy 状态，随后释放对象、反初始化并恢复 DPI。仅投影关注的节点，不把两轮投影相同当成所有节点所有属性相同。窗口观察与产品输入分离，读端没有键鼠或写控件接口。
- 本组的五秒从父端发现目标就绪、创建读端前起算，共享到读端原等待及结果核对，不包括构建、目标启动、事后读图及旧包的依赖核验成本。一次窗口状态对应一个全新读端，不能外推 32 次、编辑或竞争预算。

### 已核实的主窗差异及首次模态超时

版本 `08b4bf6`，Qt 6.12.0，96 DPI，证据 `.local-analysis/priority-one/v25/windows-cold/`，整槽 ac19806b…，材料 0aec9ba8…。首次主窗对照有完整结果，**本批整体失败**。从父端开始观察至等待结束分别为 2086.1817 ms、5000.8814 ms。

| 字段 | 独立主窗两轮实测 | 旧客户端假定 |
| --- | --- | --- |
| 根类型与类 | Window 50032；Win32 为 Qt6120QWindowIcon，UIA 为 pt::MainWindow | UIA 类也必须等于 Win32 类 |
| 根 AutomationId | QApplication.mainWindow | mainWindow |
| 画布焦点 | GetFocusedElement 前后 RuntimeId 与画布节点唯一匹配；名称“板图工作区”，QApplication.mainWindow.boardCanvas，50026（Group） | boardCanvas，50033（Pane） |
| 网表按钮 | 两个 ID 均带 QApplication.mainWindow.netlistDock.QWidget. 前缀；类型 50000 和名称吻合。打开可用，当前无网表，铜分析不可用 | 仅 netlistOpen、copperAnalyze；相应命令还要求可用 |

目标 12168、读端 18164 原等待均为 0。主窗原始视图 104 节点，多个节点同时标记 HasKeyboardFocus，包括位于窗外的元件表格单元。不能只凭焦点布尔值、名称或截掉 ID 前缀判断目标；按[旧发现规则](../../../tools/async_product_client/discovery.py)、[焦点规则](../../../tools/async_product_client/native.py)及[可见命令](../../../tools/async_product_client/commands.py)，即使排除已知标题差异，仍有多项独立拒绝理由。

未保存确认框组只留一轮。目标 6008 原等待 9，超时兜底拒绝，未完成取消后验；读端 8796 超出五秒，原等待 null、late=true，结果文件晚于截止。观察脚本自己的守卫拒绝（第 41 行 E_FAIL），不把它认定为特定 COM 函数失败。未以事后进程消失补造等待，也没有延长时限或重发旧批。

### 未保存确认框：Qt 默认按钮不等于 UIA 默认位

独立 `v26/windows-modal` 批（20545165…，材料 658bfb4c…）。将测试主线程的 QTest::qWait(10) 循环改为由事件循环分派、定时检查回执，读端另记缓存与遍历分段。两个窗口仍各取两轮，未降低字段或时限。目标 9500、读端 20356 原等待均 0；父端开始观察至读端原等待结束 106.2504 ms，四次建缓存分别 17.6648、6.0583、13.6585、4.0159 ms。这是新批一次实测，不据此断定旧超时的唯一原因或保证后续耗时。

- 主窗和模态分别 114、10 节点。Win32 主窗已禁用，UIA 主窗根 IsEnabled 却为 true；模态根为 QMessageBox、IsModal=true，owner 为主窗。模态子树也出现在主窗的原始视图中，不把重复出现当作两组可用按钮。
- Qt 明确指定“取消”为默认和 Esc 按钮，且实际获焦；UIA 焦点 RuntimeId 指向“取消”。“放弃更改”和“取消”有相同的 AutomationId，Legacy 状态分别为 1048576、1048580，差值 4 是焦点位。两者都没有默认位 0x100，**无法满足原协议的唯一默认取消**。不能用 UIA 焦点、Qt 默认设置或按钮顺序补造此位。
- 读端退出后，由自有 Qt 窗口按明确的拒绝角色点击取消；不是 UIA 决定或执行点击。工作副本保持修订 3、四图元两线、已修改、可撤销，焦点回到画布；再撤销至修订 4 并正常退出。原协议的跨来源启用状态、类名及默认按钮仍应拒绝。

<a id="qt-net-dialog"></a>

### 原生 NET 文件框：空文件名与取消

同一 v26 映像（代码 `74cbdac`），独立 `windows-netdialog` 批（0ae39ef0…）。测试主窗调用 netlist.load，原生 #32770“只读载入 Protel 网表”归属于原主窗，只有这一扇前景模态窗。目标 19932、读端 18904 原等待均 0。观察至读端原等待结束 587.8584 ms，这个数属于五秒冷查询，**不是**五百毫秒内的输入证明。

- 主窗原始视图 204 节点，原生框 100 节点、最大深度 8。两轮的打开按钮 ID 1、“打开(O)”，取消按钮 ID 2、“取消”，均为 50000。文件名 Edit 为 1148／50004，Value 为空且非只读；实际 Win32 焦点句柄与 UIA 焦点 RuntimeId 指向同一个 Edit。主窗树还出现 1148／50033 的 ComboBoxEx32，不能按裸 ID 选取。
- 原生主窗禁用而 UIA 主窗根仍报启用。用 GetCachedPropertyValueEx 禁用默认值后，Edit 的 IsOffscreen 为未知，不是明确的 false。[原文件框策略](../../../tools/async_product_client/file_dialog.py)需要明确可见。合成反例还表明旧 ReadOnlyUia.element 会将 None 转为 false；这说明转换可能丢失未知态，不证明旧 Python 包现场就会返回 None。
- 读端正常退出、复核本槽回执后，自有窗口仅点一次取消。未填路径、未接受文件、无网表完成信号，原板图仍为修订 2、五图元三线、干净，焦点回到画布。框内字段来自记录而非截图，两张 Qt 原图只覆盖前后主窗。没有验收正式客户端的截图确认、文件输入或打开。

### 复核和后续条件

[回放](../../../tools/ex030_provider/test_cli_cold_uia.py)覆盖原等待、双轮字段、超时、焦点、默认位和错身份反例。v25、v26 错管道内容的无窗拒绝均为目标 5、读端 2。唯一操作者在独立许可下逐张读取六张原图（含失败组），协调者核对会话、实际图片载荷和原件。两个版本均未改变产品、旧客户端或 H2 冻结。Release 相关 CTest 4/4，Python 135+30+12+202+11 项通过，见同一证据根 uia-ctest.xml、uia-regression.log、uia-async.log。四个编译对象删除 1841704 字节，归档 0、净减同额，见 uia-cleanup.json。

[旧客户端 Context](../../../tools/async_product_client/core.py)还固定了旧审图模型，不能接受本批实际的 cyxbmw/gpt-6.2-sol high。不能更换指定模型、冒填旧身份、直接改写 H2 所冻结的模块或拿 UIA 焦点代替默认位。后续需独立候选、重核模型及材料绑定、显式处理未知字段，并为默认按钮取得可验证的独立依据；此前仍为 ready_for_live=false。

<a id="qt-effective-default"></a>

### 关闭未保存板图：显式默认值与回车实际落点

**不能仅凭 `QMessageBox::defaultButton()` 认定当前回车会取消。** [离屏对照](../../../tools/PriorityDiscard.cpp)在 Qt 6.12.0 对实际 [confirmDiscard](../../../src/ui/MainWindow.cpp) 做六次独立工作副本试验。每次新建合成双线板，移动一条线后触发 `file.close`，核对按钮角色、实际焦点、两个按钮的 `isDefault()` 和各自 `QAccessible::State`，再向本进程焦点控件发送一次 Esc 或 Return。表中两列按键分属不同试验。

| Tab 次数 | 显式默认／Esc 按钮 | 当前默认（按钮与 Qt 无障碍位一致） | Esc | Return |
| ---: | --- | --- | --- | --- |
| 0 | 取消 | 取消 | 取消 | 取消 |
| 1 | 取消 | 放弃更改 | 取消 | 放弃更改 |
| 2 | 取消 | 取消 | 取消 | 取消 |

五次取消均保持原文档对象、修订、已修改及可撤销、不可重做；一次放弃确实清板并清空历史；六次合成输入字节均不变。切换焦点改变了有效默认按钮，但没有改变对话框指定的默认按钮或 Esc 按钮。这是对**当前按键语义**的核验，不是 Windows UIA 默认位已可读，也不是以焦点推断默认的许可。[后续 Windows 见证](#qt-window-witness)已将截图时的按钮角色、有效默认与无障碍位关联到外部双轮；缺失、不同步或冲突时拒绝，不能拿本表替代当次证据。

[构建与执行](../../../tools/test-priority-discard.ps1)：在独立 PowerShell 进程运行 `pwsh -NoProfile -File tools/test-priority-discard.ps1 -Run vN`（N 换成未用正整数）。证据 `.local-analysis/priority-one/discard/`：v1 四组退出 0，但中文日志编码损失，不用于表中结论。v2 改 UTF-8 并补回切，映像 64b648ba…、result.log 5f7b5a9d…、退出 0。离屏插件报告缺字体目录、不能传播尺寸提示，未据此判定显示、字形、按钮矩形或真实系统键盘输入。两个编译对象清理 452828 字节，归档 0、净减同额，见 cleanup.json。

### 开发版窗口字段的独立离线复核

[字段核对](../../../tools/priority_uia_fields.py)只解释前述 96 DPI、B.PCB、无 NET 的三类投影。[原件回放](../../../tools/ex030_provider/test_cli_cold_uia.py)先核整槽、目标和观察者原等待，随后按场景对照两轮类型、完整 ID、窗口类、owner、物理矩形、树内 RuntimeId 唯一性与实际焦点。拒绝错类型、短 ID、不同属主、越界和跨轮漂移；明确区分 null、false 和 0。旧超时单轮仍不合格。此工具没有输入接口，空冲突集也不是现场许可。

- 独立主窗投影按开发版字段核对无冲突；铜分析禁用符合此输入，不代表铜分析场景可操作。
- 两个模态场景中，主窗 Legacy 状态都是 1048577，最低位不可用与 Win32 禁用一致，仍与 UIA IsEnabled=true 矛盾。未保存框还缺唯一默认取消的外部证明。原生文件框能读出“打开”默认位 0x100，但**文件框根与文件名 Edit** 的 IsOffscreen 均为未知；不能当作明确可见。
- v2 下 ctest.xml 相关 Release 离屏 4/4，replay.log、async.log 合计 Python 139+30+12+202+11 项通过，pip check 无缺项。未重跑 Windows 冷读，未改产品、旧客户端或 H2 材料。完整链仍见[探索 EX-035](../../exploration-backlog.md#ex-035)。

<a id="qt-window-witness"></a>

### Windows 双轮见证：有效默认、焦点与原生可见性

**本机开发版能把 Qt 按钮和外部控件一一对应，但仍不符合旧协议。** 两轮严格读取的 Legacy 状态都没有报告 Qt 的有效默认位；原生文件框的根和文件名 Edit 也没有提供明确的 IsOffscreen。允许 UIA 自动补值会把这两处未知变成 false。不要拿补值、截图边框或 Win32 命中结果填入严格字段。

证据 `.local-analysis/priority-one/v27/windows-witness/`（整槽 4a59764c…，材料 8c97d02e…，目标 04635834…、读端 972845db…）。单独授权给 Pi `01a27f77-3e27-7769-ba11-f682fadacb9b`，cyxbmw/gpt-6.2-sol high，三场串行、各自新进程。表中计时从父端开始观察到原读端等待结束，不含目标准备、图片审阅或后续交互。三个目标和三个读端原等待均为 0，仍用原 5 秒限时。

| 场景 | 观察耗时 | Qt 与 Win32 证据 | 外部 UIA 缓存与即时读取 |
| --- | ---: | --- | --- |
| uia-dirty | 168.9892 ms | “取消”获焦且有效默认 | “取消” 0x100004，“放弃更改” 0x100000 |
| uia-tab | 227.6126 ms | 一次 Tab 后“放弃更改”获焦且有效默认 | “取消” 0x100000，“放弃更改” 0x100004 |
| native-uia-net | 615.6660 ms | 原生 Edit 可见、启用、获焦，中心点命中本控件 | 文件框根及 Edit 严格可见性未知，“打开”状态 0x100100 |

**确认框。** [目标](../../../tools/PriorityWindows.cpp)在抓取客户区前后核对角色、有效默认、焦点、QAccessible 状态、ID 与屏幕矩形。两场对话框指定默认及 Esc 均是“取消”。[读端](../../../tools/PriorityUia.cpp)用本槽随机串与 GUI 线程同步，每轮主窗遍历后取一份按钮样本，模态缓存、遍历和即时查询结束后再取一份，四份均与截图时相同。只在同一 PID、线程、前景 HWND 和这次 96 DPI 观测中，比对完整 RuntimeId（42、模态 HWND、4、Qt 无障碍 ID 的有符号 32 位表示）及物理矩形。此处是**前后取样**，不是两个进程的原子快照，也不是跨进程复用 ID 的规则。

两场均只有焦点位 4 改变，不出现默认位 0x100。Tab 对照在读端退出后再 Tab 一次，复核恢复到取消；两场均只对本进程拒绝按钮执行点击，保留修订 3、四图元两走线及撤销，随后撤销并退出。没有向 Windows 确认框发送回车；回车落点仅见[离屏试验](#qt-effective-default)。

**原生文件框。** 读端在建树前及每次窗口遍历后重核前景、owner、线程和文件名 Edit（控件 ID 1148）。对话框未最小化，Edit 矩形 [571,740,1183,757] 与 UIA 一致，中心位于显示器内，WindowFromPoint 返回焦点 HWND。仅证明所测中心点，不能推出全部像素无遮挡。禁止补值时 GetCachedPropertyValueEx 和 GetCurrentPropertyValueEx 均未取到布尔值；仅允许补值时后者返回 false。只取消，未加载 NET，主板仍为修订 2。三场原生主窗禁用与 UIA 根启用冲突均在。

[回放](../../../tools/ex030_provider/test_cli_uia_witness.py)核许可、整槽、原等待、双轮、四对问答文件和时序，含错身份、旧样本、补值冒充、中心误命中等反例。操作者逐张 read 六张原图；协调者核会话、工具执行和六份图像载荷 SHA-256。两张确认框图的描边从右侧取消切到左侧放弃；两张 NET 图仅为打开前、取消后主窗，不能用于判定原生框显示。无窗错管道拒绝退出 5/2；此前两次辅助命令因引号或换行转义错误未启动探针，不计测试。v27 下 ctest.xml 全量 Release 离屏 26/26，replay.log、async.log 合计 Python 143+30+12+202+11 项通过，pip check 无缺项。清理两个可重建编译对象，删除 1237633 字节、归档 0、净减同额，见 cleanup.json。

<a id="legacy-modal-conflicts"></a>

### 唯一默认取消不足以证明按钮状态一致

v47 用内存假 Win32／UIA 控件走[原桥接和双轮采集](../../../tools/async_product_client/native.py)及[窗口策略](../../../tools/async_product_client/product.py)，不是直接给 `default` 赋值。`ReadOnlyUia.inspect` 从 `Legacy.State` 提取 `0x100` 后不保留其余状态位；`collect_native` 虽要求唯一默认取消及两轮相同，却未将未保存框当前焦点与该按钮核对。其余窗口身份与几何使用[原测试夹具](../../../tests/test_async_product_native.py)；控制器没有启动，没有 COM、读图授权或输入。

| 放弃／取消的原始 Legacy 状态 | 两轮所见 | 旧链结果 |
| --- | --- | --- |
| `0x100000 / 0x100104` | 取消有焦点且为唯一默认 | 通过合成对照 |
| `0x100004 / 0x100100` | 焦点在放弃，默认位在取消 | **未拒绝冲突** |
| `0x100000 / 0x100105` | 取消同时有不可用位及 `IsEnabled=true` | **未拒绝冲突** |

另五组均拒绝：v27 两种无默认位组合、默认位在放弃、取消确实禁用、原框不在前景。前两种冲突只是合成反例，不证明真实 Qt 报过这些组合，亦不证明旧链其他条件已通过。独立[回放测试](../../../tools/ex030_provider/test_cli_uia_witness.py)在 v27 两轮的内存副本同时改变缓存和即时值；[开发版检查](../../../tools/priority_uia_fields.py)对第一种保留焦点冲突，对第二种拒绝 Legacy 与启用状态不一致。旧客户端模块属 H2 冻结材料，未改动。新候选需要保留状态原值、交叉核对同窗唯一焦点、可用性和有效默认，未知或冲突不得放行。仍为 `ready_for_live=false`。

本机证据 `.local-analysis/v47-modal/replay.py`、`replay.jsonl`，Pi `01a280b2-de46-752d-a431-ad6ba3092caa`（cyxbmw/gpt-6.2-sol high），协调复算八组一致。

<a id="qt-bound-state"></a>

### 在线只读关联与拒绝收尾（Windows，Qt 6.12.0）

**即使最终又聚焦“取消”，也不能复用焦点移走前的样本。** [目标窗口](../../../tools/PriorityWindows.cpp)从抓图前开始计数 QApplication::focusChanged。读端退出后，父进程仍持原目标句柄，核对进程身份、输入标记和原等待，发送一次带本槽随机串的新挑战。Qt 在同一模态窗口刷新两个按钮、焦点代次和修订；[只读核验](../../../tools/priority_binding.py)在目标尚未退出时核关联，记录结论及样本摘要。完整双轮仍逐一匹配 Qt ID、矩形、角色、时间、HWND、线程和 UIA RuntimeId。第一轮模态前样本起满 500 ms 即过期，不能由刷新重新起算。这是本诊断另加的样本寿命，不是 H2 操作计时；挑战、核验及目标确认收尾仍在原观察 5 秒内。

所有场景均记录 `dispatch=false`。父进程只发收尾标记，不能指定任何按钮或文件；目标自行 reject，核对仍为同一文档、已修改、修订 3、四图元两走线且可撤销，再撤销退出。完整样本保留“主窗启用状态冲突”和“未证实唯一默认取消”；中断路径单独核失败，未生成完整字段结论。不能把只读关联、空冲突列表或目标正常退出当作客户端放行。

**首次失败保留。** `.local-analysis/priority-one/v28/windows-binding/`（代码 7e211f4，材料 53d77d2d…，整槽 53841a03…）。正常和焦点往返两场目标／读端各 0/0。过期场在看到 refresh 后打开失败（原 822 行），未回传 refreshed，父端报“目标未及时刷新”；目标超时守卫拒绝对话框，原等待 9/0，批次退出 1。没有保留图、判定或第四场；不计过期拒绝通过。未记录当时 OS 错误码，不能断定是哪个进程占用。新版本改为数据句柄关闭后另建 .done 信号，打开失败记原因，并在仍能核实自有模态时直接拒绝。没有重发旧批或延长预算。

**独立新批** `v29/windows-closed/`（材料 995c6a99…，整槽 898ba46e…，目标 62075552…、读端 c14a543d…）。读端耗时从父端观察开始至原等待结束；样本年龄为第一份模态前样本至父端取判定时间戳，不含后续核验、截图审阅。稳定场另核到目标确认收尾仍未满 500 ms。

| 场景 | 读端耗时 / 样本年龄（ms） | 目标／读端原等待 | 结论 |
| --- | ---: | --- | --- |
| uia-bound | 149.104 / 94.348 | 0/0 | 按钮一致，代次 0，仅只读关联 |
| uia-cycle | 146.326 / 89.019 | 0/0 | 两次 Tab，代次 0→1→2；中途有效默认变为“放弃更改”，回到原状态仍拒绝 |
| uia-stale | 170.061 / 596.607 | 0/0 | 读端退出后有意延迟，代次不变也拒绝过期样本 |
| uia-abort | 119.799 / 45.834 | 0/6 | 计划中断，只有单轮；正常双轮审核拒绝，保留 COM 释放和 DPI 恢复记录 |

四场均保留工作副本，批次退出 0。中断为受控非零退出，不是崩溃或 COM 卡死测试。两批独立许可、同一操作者 Pi `01a27f77-3e27-7769-ba11-f682fadacb9b`（cyxbmw/gpt-6.2-sol high），串行实测，逐张读取 5+8 张原图，协调者按路径核对实际图片载荷、模型及命令。图片只证实对话框初始外观与返回后的主窗；焦点往返依据 Qt 信号和按钮记录。两版无窗错管道拒绝均为 5/2。

[回放与反例](../../../tools/ex030_provider/test_cli_uia_binding.py)覆盖原始失败、过期等号、挑战替换、错身份、错代次、收尾标记和中断不能作为成功。v29 下 ctest.xml 全量 Release 离屏 26/26；replay.log、async.log 为 Python 152+30+12+202+11 项通过，pip check 无缺项。两版共删除 4 个可重建编译对象 2625526 字节，归档 0、净减同额，见 v29/cleanup.json。

[EX-035](../../exploration-backlog.md#ex-035)仍未闭环。[原生 NET 框刷新](async-product-file-dialog.md#net-refresh)已核焦点、路径变化和过期后的拒绝及取消，[Shell 往返与中断](async-product-file-dialog.md#net-transitions)另以自有 Edit 事件验证，不借用 Qt 的焦点代次。[无回执对照](async-product-file-dialog.md#net-missing)已核原等待超时、迟到回收单列与目标自主取消。[隔离选入](async-product-file-dialog.md#net-selection)另核自有进程实际选入、失败保留和切板丢弃。正式链仍缺部署、模型绑定及外部证据，保持 ready_for_live=false，不改旧协议、H2 冻结或发行默认值。

<a id="current-projection"></a>

### 当前开发版：外部 UIA 读到的网表状态与来源

**结论。** 本次独立读端可区分无来源、A 已映射、无效候选失败后保留 A 三种状态。未载入与先载入再清空的网表显示相同，不能由最终投影断定没有加载过。界面出现失败提示、详情仍包含网表摘要并不矛盾：失败的是候选，摘要属于仍在使用的 A。

产品范围 a80fdb0，[比对报告](../product/parallel-save-hardening-live.md#h2-renew-readiness) efc734d8… 绑定在本批单次许可内，消费前和全部原等待后复算一致。研究对象为链接当前产品库的 priority.exe，不是普通 Release 或 H2。[目标](../../../tools/PriorityWindows.cpp)载入 B.PCB，按场景用 requestFile 异步读入隔离 A.NET、保留 GND 筛选后读入合成不闭合网表，或 clearExternal 清空。等回调结束才采样，不测竞争，不做外部输入。

[独立读端](../../../tools/PriorityUia.cpp)每场两轮原始树缓存，每轮前后分别要求一次 Qt 取样。四次回执都要与本场 nonce、同一主窗和线程一致，Qt 焦点代次须为零，状态与截图时一致。[父端](../../../tools/priority_uia.py)核对原进程、双轮一致、各次样本夹住缓存及遍历、5 秒内的原等待，不把复算材料时间算成观察时间。下表从父端观察起点到读端原等待，包含启动和四次取样，不是旧客户端端到端耗时。

| 场景 | 信号顺序 | 单轮节点数 | 耗时 ms | 读到的状态 |
| --- | --- | ---: | ---: | --- |
| empty | 无 | 104 | 162.525 | 尚无网表，移除和铜分析禁用 |
| loaded | true | 109 | 145.094 | A.NET、GND 两节点唯一映射，筛选为空 |
| retained | true → false | 110 | 145.728 | 第 3 行缺右括号，原网表及 GND 筛选保留 |
| cleared | true | 104 | 144.883 | 清空后尚无网表，移除和铜分析禁用 |
| narrow | true → false | 110 | 162.174 | 402 宽画布旁的错误提示及来源仍完整 |

[事后回放](../../../tools/priority_projection.py)核八个控件的完整自动化 ID、Qt 唯一号对应的 RuntimeId、窗口归属、矩形、启用与焦点，不按名字尾部或单个焦点位放行。状态 QLabel 的 **Name** 等于完整正文，严格 Value 是 null；文件信息与网表详情两个 QPlainTextEdit 的 Value、LegacyValue 和 Qt 纯文本逐字一致，readOnly=true，包含滚动视区外的原输入及当前网表摘要。筛选框两个值均为当前筛选。两轮即使一致，错路径、错摘要、错身份及隐藏冲突仍拒绝。原协议的标题、根类与 ID、画布类型与 ID、两个命令 ID 仍不匹配；未补齐[控制包和依赖](async-product-drivers.md#pve-materials)、默认位和完整外部链。[EX-035](../../exploration-backlog.md#ex-035)保留原门限。

<a id="explore-ex-046"></a>

**截图不等于无障碍说明。** [画布顶端文字](async-product-file-dialog.md#canvas-notice)宽窗单行、窄窗两行，实图都能读到生产限制；但这五场画布节点的 Name 均为“板图工作区”，Value、LegacyValue、HelpText 均为空字符串。文件信息框另有生产限制，不能算画布自身的说明。这批未采集 FullDescription，不能据此推断该属性的旧值。后续另核[画布 FullDescription](#canvas-accessibility)。

证据 `.local-analysis/priority-one/v36/windows-projection/`（整槽 ebfbcee2…），材料 5cdc801d…，目标 b78fb2a9…、读端 d9bb4af1…。唯一操作者 Pi `01a27fdf-2945-7149-bbf1-81fa0c05c7d9`（cyxbmw/gpt-6.2-sol high）一次串行实测，逐张 read 五张主窗原图。协调者核实际图像载荷与原等待，五目标和五读端均退出 0，错管道无窗拒绝 5/2。[原件回放和反例](../../../tools/ex030_provider/test_cli_current_projection.py)另核两轮一致但内容错误、双端同时错源、清空与未加载混淆、时序越界和资格篡改。v36/ctest.xml 为 Release 离屏 26/26，replay.log、async.log 为 Python 196+12+202+11 项通过，pip check 无缺项。独立 H2 冻结专项 29/30，h2-offline.log 保留 test_hold 旧版源码拒绝，不计为通过。两份可重建编译对象删除 1651781 字节，归档 0，净减同额，见 cleanup.json。

<a id="canvas-accessibility"></a>

### 画布无障碍说明与换板边界

产品范围 a5c85ac。[画布](../../../src/ui/BoardCanvas.cpp)原先只用 QPainter 绘制文案，设置了无障碍名称，但没有把文档限制设为无障碍描述。现从同一份摘要和限制语生成屏幕文字与 QWidget::accessibleDescription。只对视觉布局分行；宽度、字号变化不改辅助文本。安装文档时在清空选择的同步信号之前更新描述，重入换板时检查文档代次，不在外层返回后重写旧值。[导航测试](../../../tests/NavigationTests.cpp)覆盖两种文本、三种宽度、两个字号、点选、保留视图编辑及同步槽内清空再换入。

**前景批未通过。** v37/windows-canvas 在首场暴露后组合断言 `ours(&w) && QApplication::focusWidget()==canvas` 失败，不能断言是画布失焦。v38/windows-active 将断言拆开，在原 3 秒窗口声明期限内等自然激活：Qt 活动检查通过，随后 `ours(&w)` 未通过。该检查还要求窗口仍暴露、Win32 前景及线程归属正确和输入戳不变。两批均在首个点击、声明及读端启动之前结束，目标原等待 9、父端 1，各零张图，未强激活；不拿后续数据改判。

**Windows 无输入双轮。** v39/windows-passive 是单独许可的诊断，不是前景失败回落。只测链接同一产品库的自有窗口。用 WA_ShowWithoutActivating，要求系统前景保持不变、测试线程无活动窗与焦点、输入戳不变。目标用 inspectFile、无修改时的 file.close 和库的 loadLibrary／clearLibrary 准备状态，不投递键鼠。[读端](../../../tools/PriorityUia.cpp)只访问本槽 PID 的主窗和非模态库窗，不查询外部焦点。被动证据标记 passive=true，native.front 和 focus 为 0，双轮全局焦点字段为 null。ready.front 仅指本次采图窗口，不是系统前景。每轮开始前及最后一棵树遍历后各一次 Qt 回执，要求身份、说明、矩形和焦点代次稳定。下表从父端观察起点计至读端原等待，含启动和四次同步，原限 5 秒。

| 状态 | UIA FullDescription 与自有 Qt 客户区图对照 | 耗时 ms |
| --- | --- | ---: |
| B.PCB | 当前工作副本 · 5 个图元 · 可另存为新 PCB · 轮廓近似，不可用于生产输出 | 152.889 |
| 换入 MIXED.PCB | 同一画布变为 3 个图元，保留生产限制 | 149.353 |
| 关闭 B.PCB | 同一画布仍可见，说明和来源均为空 | 123.612 |
| 打开 OWN.LIB | LIB 只读预览 · 1 个图元 · 未放置到板图，不支持编辑或保存 | 167.927 |
| 清空当前库 | Qt 预览隐藏且说明为空，两棵树均不再列出该节点，主板仍为 5 个图元 | 156.614 |

主板宽 402，图中文字分两行，辅助说明不含视觉换行。库预览宽 873。两者均保留 Name“板图工作区”、Qt Client 角色与 UIA 50026，Value、LegacyValue、HelpText 仍为空。库窗有 owner 但非模态，主窗保持启用；预览节点在主窗和库窗两棵树均出现，RuntimeId 指向**库窗**，不是两个独立画布。按完整 ID、窗口归属、Qt 唯一号和矩形联合验证，不能按同名或树内顺序定位。非活动窗口的部分页签和表项仍自报焦点，不能据此投递。

**点击边界。** v40/offline-notice 使用同一产品库的离屏交互，对主板及库分别验证宽窗、窄窗。四次按选取摘要或点选前的投影坐标点击，均选中首条走线，焦点分别为 boardCanvas 或 libraryPreview。不能把离屏点选、Windows 被动读取拼成一次前景验收；未验证读屏器实际朗读。后续[自然前景联验](#canvas-foreground)与正式客户端分开判定，后者仍见 [EX-035](../../exploration-backlog.md#ex-035)。

证据 `.local-analysis/priority-one/v37～v40/`。唯一操作者 Pi `01a2801a-284f-7188-830d-2a982323e27c`（cyxbmw/gpt-6.2-sol high），逐张 read v39 全部 10 张 Qt 客户区原图，协调核实图像字节、实际模型与原等待。v39 整槽 4390dc92…，材料 f17c4b3f…，比对 a7ce20b8…，目标 7f774885…、读端 77f59267…，五对进程均退出 0。v37～v39 错管道无窗拒绝 5/2，未启动 H2。[回放与反例](../../../tools/ex030_provider/test_cli_canvas_accessibility.py)分开验证两次拒绝、无输入样本、同错双轮及离屏命中。v37/ctest.xml 为 Release 离屏 26/26；v37/async.log 和 v39/replay.log 为 Python 202+11+202+12 项通过，pip check 无缺项。v37/h2-offline.log 为冻结专项 29/30，test_hold 仍因检出不同拒绝；[旧冻结 147 份](../product/parallel-save-hardening-live.md#h2-renew-readiness)摘要一致。各槽 cleanup.json 记录删除 7 个可重建编译对象共 7,566,954 字节，归档 0，净减同额。

<a id="canvas-foreground"></a>

### 自然前景与点选送达：Windows RDP 同轮核验

[目标端](../../../tools/PriorityWindows.cpp)在主窗自然激活检查、稳定后和画布点击前后分别记录本窗是否暴露、线程与进程归属、输入戳是否变化、Win32 前景匹配、线程活动窗及焦点、Qt 活动窗及焦点。不记其它窗口的身份。库窗用 show 和 requestLibrary，不走显式激活的 showBrowser。仅当本窗满足检查才向自有 QWindow 投递 QtTest 点击；画布事件过滤器核同一点一次左键按下和释放，随后核从未选中到首条走线命中和焦点。不是外部鼠标送达。

[父端](../../../tools/priority_uia.py)分别报告声明前已退出（附原码）与仍存活但超过 3 秒。只有前景组才按主板、换板、清板、库预览或清库后的相应目标核对点击记录与采图顺序，要求两轮外部焦点一致、属于真实前景树。焦点在画布时还须匹配 Qt 唯一号、矩形和说明；清库后焦点应在搜索框。原 5 秒观察限额不变。[回归](../../../tools/ex030_provider/test_cli_canvas_accessibility.py)中前景字段与提前退出使用合成反例，**不证明实机可通过**。

- v42 首次预检通过，构建后会话 2 断开（WTS 状态 4），输入桌面不可读。v44/preflight.json 当时复核相同，未签发、未启动窗口。
- RDP 重连后，会话 2 为 WTSActive 且 Default 可读。第一次签发前发现输入戳改变，未创建 windows-foreground 槽或启动窗口。新一次空闲检查后为 windows-rdp 独立签发，唯一操作者 Pi `01a2801a-284f-7188-830d-2a982323e27c`（cyxbmw/gpt-6.2-sol high）。这不是[虚拟显示器控制台](../../qt-development.md)验收，也不能用来推断 v37、v38 的失败原因。
- v43/offline-events 是独立离屏构建，整槽 ad49fa8b…、材料 9d2444a4…。宽窄各一次主板与库预览，四次均在相应画布收到成对事件，位置与点击前投影一致，两进程原等待 0。离屏 guard 只代表窗口暴露，不代表前景；不与 v39 被动样本拼接。
- 证据 `.local-analysis/priority-one/`。最终双进程构建 v44 材料 2be6c998…、比对 e79c8b61…，错管道无窗拒绝 5/2。产品仍为 c6204ed，旧冻结 147 份摘要一致，未启动 H2。v44/ctest.xml 为 Release 离屏 26/26；v43/replay.log 和 async.log 为 208+12+202+11 项通过。v42～44 的 cleanup.json 记录清除 5 个编译对象 6,256,852 字节，归档 0，净减同额。

**RDP 实测。** v44/windows-rdp 按同一份新许可依次运行五个独立场景。每个场景均从 B.PCB 开始。目标窗口自然处于 Win32 前景，点击前后输入戳一致；每个场景的最终状态由独立进程双轮读取，四个同步点的 Qt 投影不变。下表耗时从父端开始观察至读端原等待结束，不是点击延迟。

| 场景 | 画布点击次数 | 最终外部焦点、命中和说明 | 观察耗时 ms |
| --- | ---: | --- | ---: |
| 首条走线 | 1 | boardCanvas，5 图元，首线高亮 | 158.617 |
| 换入 MIXED.PCB | 2 | boardCanvas，3 图元，改为命中新板首线 | 139.259 |
| 关闭板图 | 1 | boardCanvas，清除选中和旧说明 | 148.666 |
| 打开 OWN.LIB | 2 | libraryPreview，1 图元，命中只读预览，主板保持原选择 | 169.394 |
| 清库后点搜索框 | 2 | librarySearch，旧预览节点及说明消失，主板未清空 | 181.622 |

按 events.jsonl 的 clickTarget 计，主板 6 次、库预览 2 次共 8 次，均在相应画布收到同一点的左键按下和释放。清库按钮与搜索框不是画布点击，未计入。UIA 只核每个场景的最终焦点，不把中间截图解释成独立双轮采样。操作者逐张 read 10 张原图；协调核实 Pi 模型与推理强度、原图字节、五对进程原等待均 0。整槽 84a80dee…，v44/replay-rdp.log、async-rdp.log 和 docs-rdp.log 记录 209+202+12+11 项通过。仅为本机 RDP 进程内 QtTest 点击与外部只读 UIA 联验，不证明物理输入、断开后持续可用或[正式外部客户端](../../exploration-backlog.md#ex-035)已通过。

<a id="empty-canvas-help"></a>

### 空画布操作帮助自适应布局

v39 的 uia-read-clear/canvas.png 显示，清板后帮助末行被截断。旧背景框固定高 100，扣除上下边距后只有 80 像素。[画布修复](../../../src/ui/BoardCanvas.cpp) c6204ed 改用同一绘制设备、同一宽度和 TextWordWrap 测量、绘制。默认留出左右 32、上下 30；空间不足先缩到 16、14，仍不足才在本次绘制中二分选择合适字号。没有修改控件字体、最小尺寸、板图提示或变换与命中代码。

[离屏回归](../../../tests/NavigationTests.cpp)在 360、402、742 宽度分别用 13、16、20 像素字体，以不裁剪的完整参考文字检查实际画布的高亮文字像素。修复前 9 组中 7 组缺像素（red.txt），修复后 9 组全过。增加 360×280 的 20、32 像素请求后，首版 32 像素用例失败：离屏 QFontInfo::pixelSize() 为 -1，不能用作二分上界（compact.txt、metrics.txt）。改取请求字号，点数按绘制设备 DPI 折算，逐号独立测量比对。最终 11 组均通过（final.txt），含换板前后同坐标选中首个焊盘、清板后无旧描述且图像与初始相同。

**Windows 被动对照。** [目标程序](../../../tools/PriorityWindows.cpp)在同一未激活的主窗内依次采集初始空板、载入 B.PCB、换入 MIXED.PCB、关闭文件四个阶段。三组均保持画布矩形和控件字体不变。初始与关闭后画布逐像素相同，Ctrl+O、F/P/N、“不是完整 DRC 或制造验收”和末句“Esc 返回工作区。”均完整。载板阶段显示 5 → 3 个图元和生产限制。关闭后再用独立 UIA 读端双轮核对同一画布，FullDescription 为空，未留下旧板说明。

| 客户区 | 画布 | 请求字号 | 关闭后双轮观察至原等待 |
| --- | --- | --- | ---: |
| 1440×850 | 742×796 | 系统默认 | 157.212 ms |
| 1100×760 | 402×706 | 系统默认 | 142.678 ms |
| 1058×760 | 360×706 | 20 像素 | 146.833 ms |

仅为诊断构建、自有 Qt 客户区图与被动读取，无输入、无强激活。[自然前景下的焦点与点击](#canvas-foreground)由 v44 另验，不能以本批或离屏点选替代。正式 H2 未启动。

证据 `.local-analysis/priority-one/v41/windows-help/`，整槽 23c22b69…，材料 5ea7f6b5…，比对 e3ec99e2…。唯一操作者 Pi `01a2801a-284f-7188-830d-2a982323e27c`（cyxbmw/gpt-6.2-sol high）逐张 read 12 张原图，协调核实实际模型和图片字节。目标和读端三对原等待均 0，错管道无窗拒绝 5/2。[回放与反例](../../../tools/ex030_provider/test_cli_canvas_accessibility.py)另拒绝旧描述、错来源、几何漂移及冒称前景。v41/ctest.xml 为 Release 离屏 26/26；async.log 和 replay.log 为 Python 202+11+204+12 项通过，pip check 无缺项。h2-offline.log 保留 test_hold 旧检出拒绝，冻结专项 29/30，147 份材料摘要一致。清除两份编译对象 1,867,399 字节，归档 0，净减同额（cleanup.json）。

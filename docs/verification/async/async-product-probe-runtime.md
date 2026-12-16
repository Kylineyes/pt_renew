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

下一步是给独立候选定义并验证来自目标进程的只读状态与外部同窗双轮如何绑定，覆盖样本过期、焦点切换和否决后的退出。未建立符合要求的证据链前保持 ready_for_live=false，不改旧协议、H2 冻结或发行默认值。

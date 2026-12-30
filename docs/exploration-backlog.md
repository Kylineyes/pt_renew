# 工程逻辑探索待办

从索引进入一项，先看状态、问题和完成条件，再读原文。按[探索规则](exploration-workflow.md)登记领取，依赖未结时只做独立部分。状态记录归属，不代表任务仍在运行或已获现场许可。已结事项和过程记录查 Git，能力见[概览](../PROGRESS.md)，区分[近期验证](../PROGRESS.md#next)与[未开放的产品功能](../PROGRESS.md#remaining)。单项读取：`python tools/check_exploration_docs.py --item EX-030`（替换编号）。

## 领取索引

### 原软件输入、配置与取证

| 编号 | 探索问题 | 类型 |
| --- | --- | --- |
| [EX-002](#ex-002) | DOSBox 宿主呈现与客体状态不一致的条件 | 行为根因 |
| [EX-003](#ex-003) | 宿主按键、DOS 鼠标与菜单选择的实际映射 | 输入语义 |
| [EX-005](#ex-005) | 启动配置继承、DFT 和实际工作文件状态 | 配置语义 |
| [EX-006](#ex-006) | KEY 宏、Repeat 与 Un-Delete 的上下文调度 | 命令语义 |

### 板图、编码与文字

| 编号 | 探索问题 | 类型 |
| --- | --- | --- |
| [EX-008](#ex-008) | 既有 FT 第七附加字段的电气与保存语义 | 格式语义 |
| [EX-009](#ex-009) | 产品移动／删除及新增输出的原软件兼容 | 兼容证据 |
| [EX-010](#ex-010) | 含 NETDEF 时新增图元的合法布局与网络关系 | 格式语义 |
| [EX-011](#ex-011) | PCB 历史变体与焊盘、坐标、图层的精确几何 | 格式语义 |
| [EX-012](#ex-012) | PCB／LIB／NET 旧代码页与非 ASCII 名称 | 编码语义 |
| [EX-013](#ex-013) | 文字实际导入方向、长度截断与保存往返 | 运行语义 |
| [EX-014](#ex-014) | 非对称字形、高度量化、字距与旋转镜像 | 运行语义 |
| [EX-015](#ex-015) | 真实缩放、简化字形分派、字体指针与 VGA 像素 | 绘图语义 |

### 库、网络、铜层与生产规则

| 编号 | 探索问题 | 类型 |
| --- | --- | --- |
| [EX-017](#ex-017) | LIB 目录残留、未分配、别名与保留标志 | 格式语义 |
| [EX-018](#ex-018) | LIB 图元附加标志、电气意义与原软件预览 | 格式语义 |
| [EX-021](#ex-021) | 真实 NETDEF、元数据和其他网表语法 | 格式语义 |
| [EX-022](#ex-022) | 铜层、负片平面、孔与镀通的实际连接规则 | 电气语义 |
| [EX-023](#ex-023) | 圆弧、端帽和近似包络边界的原规则 | 几何语义 |
| [EX-024](#ex-024) | 跨网候选的地面真值与完整 DRC 规则 | 电气验证 |
| [EX-025](#ex-025) | 交互与自动布线的约束及网络状态机 | 工程设计 |
| [EX-026](#ex-026) | 打印、Gerber、钻孔与配套工具的生产语义 | 输出语义 |

### 性能、交互与产品验证

| 编号 | 探索问题 | 类型 |
| --- | --- | --- |
| [EX-029](#ex-029) | 正式新增默认策略、统一入口与真实交互验收 | 产品接入 |
| [EX-030](#ex-030) | 载入、确认框与保存的剩余真实重入路径 | 验证缺口 |
| [EX-032](#ex-032) | 系统会话结束时未保存文档与后台任务保护 | 平台验证 |
| [EX-033](#ex-033) | NET 迟到结果的有效竞争与候选适用范围 | 并发验证 |
| [EX-034](#ex-034) | 铜分析迟到结果的有效竞争与覆盖失效 | 并发验证 |
| [EX-035](#ex-035) | 真实 Qt／UIA、冷探针时限与完整客户端链 | 运行兼容 |

### 控制运行时、平台与扩展边界

| 编号 | 探索问题 | 类型 |
| --- | --- | --- |
| [EX-036](#ex-036) | 心跳真实滞后、位图上传与诊断开销的因果 | 行为根因 |
| [EX-037](#ex-037) | 不可变图层资源复用的性能与长期稳定性 | 性能验证 |
| [EX-039](#ex-039) | 创建者见证、短命子进程与间歇失败的可证明范围 | 生命周期语义 |
| [EX-040](#ex-040) | 干净 Windows、平台版本与发行依赖矩阵 | 平台验证 |
| [EX-041](#ex-041) | OVR 可达控制流、间接调用与模块职责 | 静态逻辑 |
| [EX-043](#ex-043) | 走线属性及其它图元编辑的身份与精确写出 | 工程设计 |

编号不表示优先级。已有负责人时先核实占用；旧会话、旧批准和历史时间窗不能直接复用。

## 探索事项

<a id="ex-002"></a>

### EX-002 DOSBox 宿主呈现与客体状态不一致的条件

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：行为根因。依赖：无，可先独立研究。
- 原文细节：[启动黑屏](history/legacy/native-startup-diagnosis.md#explore-ex-002)；[运行观察](history/legacy/legacy-menu-runtime-validation.md#explore-ex-002)；[菜单现场](history/legacy/legacy-menu-live-verification.md#explore-ex-002)；[主客差异](verification/legacy/native-capture-checkpoint.md#host-guest-difference)。
- 已知：已有一轮宿主黑底白线而客体图可辨、Enter 后打开 SYN1 的直接证据；后续新冻结目标两轮客体PNG均为可辨1.57启动页而对应宿主仍黑底白线，配置/动作/两侧原图可追溯，但未改后端或确定刷新成因，不能推广到所有旧失败。
- 要回答：OpenGL／SDL／刷新、输出后端、窗口尺寸和启动阶段分别影响什么？历史黑屏、白横线、surface 残影是否有共同原因？
- 完成条件：复用现有日志与客体／宿主原图，给出可复现的最小单变量解释或明确的适用条件；区分已证现象、因果和无法追溯的历史。

<a id="ex-003"></a>

### EX-003 宿主按键、DOS 鼠标与菜单选择的实际映射

- 状态：研究中；负责人：task_db06ca9d4229／ctx_ed7b7e9ec944；分支：research/ex003-live-navigation；会话／证据：原 Pi `01a1cb98-e57e-75d0-9b06-c40a941eaaf0`，`.local-analysis/ex-003-live/`。保留原归属，原派发已中止，不重启，无新现场许可。
- 类型：输入语义。依赖：无，可先独立研究。
- 已知：第八槽核到 Information→Status→Esc。Shift+I 与普通字符的 VK／Unicode 路径不同；旧 IME、Alt+F4 及点击失败不能据成功回执推断客体实际消费。静态链不补历史消息或队列状态。
- 要回答：鼠标捕获、INT 33h 坐标、SDL 事件、IME、命名键／Unicode 字符和当前菜单高亮如何影响实际选择？误入 BLOCK 和 Return 差异能否解释？
- 完成条件：对有明确问题的最小动作建立输入通道→客体响应对照，记录坐标、捕获及输入状态；不将回执或时间先后当作送达因果。

<details>
<summary>展开原文与证据</summary>

- 原文细节：[菜单校准](research/legacy/native-menu-calibration.md#explore-ex-003)；[字形重试](history/legacy/legacy-text-screen-retry.md#explore-ex-003)；[退出边界](verification/legacy/native-menu-click-audit.md#normal-exit-boundary)；[IME](research/config/legacy-dosbox-configuration.md#ime-state-boundary)；[按键语义](research/legacy/native-menu-calibration.md#shortcut-offline-semantics)；[路径事故](research/legacy/native-menu-calibration.md#path-isolation-incident)；[隔离修复](research/legacy/native-menu-calibration.md#isolation-offline-repair)；[第六槽](research/legacy/native-menu-calibration.md#sixth-navigation-conclusion)；[第八槽](research/config/legacy-dosbox-configuration.md#eighth-status-conclusion)；[静态拓扑](research/config/legacy-input-event-static.md#remaining-unknowns)。

</details>

<a id="ex-005"></a>

### EX-005 启动配置继承、DFT 和实际工作文件状态

- 状态：研究中；负责人：协调 Pi；分支：research/ex005-witness-key-binding；会话／证据：`01a1d4c6-823f-7671-ba29-0f0a96cc6951`，`.local-analysis/config-path-incident-20261112/key-binding-*-6951.json`。原派发已中止；组件仅离线通过，无新现场许可。
- 类型：配置语义。依赖：无，可先独立研究。
- 已知：第八槽 Status 确认 SYN1.PCB、Tracks=5、其余七项为 0。已核默认根、属性写入及 AUTOEXEC 条件链，离线组装通过；配置文字等于初值不能证明用户源加载。真实根隔离、阶段 I/O、实际覆盖、异常与执行路径仍缺。
- 要回答：固定 DOSBox 版本如何合并配置；DFT 历史路径与命令行如何决定载入文件及默认参数；[已定位的只读打开条件机制](research/config/legacy-readonly-open-static.md#pt-probe-chain)在历史那次是否实际成立，仍缺哪些运行状态？
- 完成条件：记录有效配置来源和覆盖规则；对具体新场景用日志、Information／Status 文件名和图元计数共同确认状态，区分静态 DFT 内容与实际生效值。

<details>
<summary>展开原文与证据</summary>

- 原文细节：[配置来源](research/config/legacy-dosbox-configuration.md#explore-ex-005)；[初查](history/legacy/initial-assessment.md#explore-ex-005)；[启动差异](history/legacy/native-created-retry.md#explore-ex-005)；[实际状态](research/config/legacy-dosbox-configuration.md#effective-state-attempt)；[状态页计划](research/config/legacy-dosbox-configuration.md#named-status-plan)；[预算中止](research/config/legacy-dosbox-configuration.md#seventh-status-budget-stop)；[第八槽](research/config/legacy-dosbox-configuration.md#eighth-status-conclusion)；[剩余方案](research/config/legacy-dosbox-configuration.md#remaining-configuration-plan)；[启动路径](research/config/legacy-dosbox-configuration.md#fixed-config-path-static)；[只读打开](research/config/legacy-readonly-open-static.md#conclusion-and-limits)；[默认根](research/config/dosbox-default-roots-static.md#final-explicit-and-eight)；[DFT与命令行](research/config/pt-dft-load-static.md#working-name-and-cli)；[属性写入](research/config/legacy-dosbox-configuration.md#fixed-config-parser-setter)；[初始化](research/config/legacy-dosbox-configuration.md#autoexec-initial-consumer)；[BOOT](research/config/legacy-dosbox-configuration.md#autoexec-boot-upstream)；[条件顺序](research/config/legacy-dosbox-configuration.md#autoexec-main-conditional-order)；[聚合](research/config/legacy-dosbox-configuration.md#autoexec-generated-vfile-data)；[打开对象](research/config/legacy-dosbox-configuration.md#autoexec-open-object-data)；[发布门](research/config/legacy-dosbox-configuration.md#autoexec-publication-pointer)；[证据缺口](research/config/legacy-dosbox-configuration.md#ex005-evidence-gap-matrix)；[见证矩阵](research/config/legacy-dosbox-configuration.md#ex005-witness-matrix)；[类型初值](research/config/legacy-dosbox-configuration.md#ex005-witness-key-binding)；[文字见证](research/config/legacy-config-witness-tool.md#ex005-text-witness-tool)；[查询影响](research/config/legacy-config-query-contract.md#query-effects)；[隔离前提](research/config/legacy-source-observation-plan.md#known-and-missing)；[离线消费](research/config/legacy-config-query-consumer.md#offline-query-consumer)；[目录解码](research/config/legacy-source-api-buffers.md#result-contract)；[配对审计](research/config/legacy-source-observation-audit.md#schema-v1)；[字段绑定](research/config/legacy-source-capture-binding.md#shell32-capture-binding)；[快照提取](research/config/legacy-source-call-capture.md#interfaces)；[审计互通](research/config/legacy-source-observation-audit.md#capture-v2-integration)；[有界读取](research/config/legacy-source-memory-reader.md#parent-review)；[事件组装](research/config/legacy-source-observation-session.md#reader-session-integration)。

</details>

<a id="ex-006"></a>

### EX-006 KEY 宏、Repeat 与 Un-Delete 的上下文调度

- 状态：受阻；负责人：task_97a62f2a4660／ctx_54f4486b50d7；分支：research/ex006-command-dispatch；会话／证据：Pi `01a1cb42-030b-7113-982d-8f6a4bd79ba1`，`.local-analysis/ex-006/`。缺运行响应。
- 类型：命令语义。依赖：无，可先独立研究。
- 原文细节：[架构](reference/board/reverse-architecture.md#explore-ex-006)；[菜单静态复核](research/legacy/legacy-menu-static-validation.md#explore-ex-006)；[按键分派](research/legacy/legacy-menu-keypath.md#explore-ex-006)。
- 已知：MNU／KEY 装载和宏展开已有静态链，默认启用与主循环 Esc 行为已细化；[本轮静态状态模型](research/legacy/legacy-command-dispatch-static.md#remaining-runtime)补足队列满、录制终止／递归截断、Repeat 放置模板及 Un-Delete 类型栈（96 项静态核验通过）。真实宏状态、宿主键码与运行响应仍未联合核定；本轮离线范围不启动原程序，保留本事项。
- 要回答：宏启停、录制、递归限制和上下文如何影响命令？Repeat／Un-Delete 实际重放哪些状态，能否对应新版命令与历史？
- 完成条件：以具体宏或菜单路径交叉验证运行响应及状态条件，沉淀命令调度规则；不重做已确认的 Information／Status 编号。

<a id="ex-008"></a>

### EX-008 既有 FT 第七附加字段的电气与保存语义

- 状态：受阻；负责人：task_d913518e29a3／ctx_abb7c92f8325；分支：research/ex008-ft-extra；会话／证据：Pi `01a1cb42-06ef-7017-9f48-3ada4f0d4276`，`.local-analysis/ex-008/`。缺完整电气消费者证据。
- 类型：格式语义。依赖：无，可先独立研究。
- 原文细节：[板图字段](topics/board.md#explore-ex-008)；[铜层解释](reference/board/copper-analysis.md#explore-ex-008)。
- 已知：六／七字段均可读取并保留原值；[独立静态阶段收获](research/legacy/ft-extra-static-semantics.md#load-save)确认固定原程序缺失→0、仅整数1→对象标志真、保存→显式0／1，并恢复[预布走线平滑消费者](research/legacy/ft-extra-static-semantics.md#consumers)。660A的170条自由FT均extra=1，PLACED的8条均缺失；新增[原生单线样例](verification/legacy/native-ft-created-roundtrip.md#native-single-track-result)在顶层12mil场景写出extra=1，但不解释全部电气消费者。完整电气消费者及非规范文本边界仍未知，铜分析继续保守拒绝含extra的铜走线完整覆盖。
- 要回答：extra 的值域、缺省和存在性分别代表什么？对网络、平面、接触与编辑有什么影响，和原程序新建默认值有何关系？
- 完成条件：用原字节、读写调用或最小原软件对照解释已观察值及缺省，明确未覆盖值的拒绝策略；不能只验证新增缺省就宣布全部语义恢复。

<a id="ex-009"></a>

### EX-009 产品移动／删除及新增输出的原软件兼容

- 状态：受阻；负责人：协调／现场 Pi；分支：review-tools-20261210；会话／证据：`01a25dd9-a6bb-730f-bd0f-97912d8b8790`，`.local-analysis/isolated-acceptance/ex009-created/`。缺真实板及其他格式。
- 类型：兼容证据。依赖：[两轮客体捕获结论](verification/legacy/native-capture-checkpoint.md#continuous-capture-conclusion)、[EX-005](#ex-005)。
- 原文细节：[新增重开](verification/legacy/pcb-legacy-native-verification.md#explore-ex-009)；[键鼠记录](history/legacy/pcb-mouse-keyboard-verification.md#explore-ex-009)；[旧尝试](history/legacy/pcb-compat-continuation.md#explore-ex-009)；[移动删除](verification/product/engineering-review.md#native-move-delete-acceptance)。
- 已知：AUTOTRAX 1.57 的 SRC/RESULT 计数 6/5 与几何已核；[简单板新增](verification/legacy/pcb-legacy-native-verification.md#created-output-result)及[正式入口](verification/product/track-placement-live-verification.md#restricted-product-live-result)分别有重开证据，不推断其他条件。
- 要回答：AUTOTRAX 是否实际接受产品输出，并保留工作文件、走线数量、移动／删除／新增几何和全部未改对象？
- 完成条件：在隔离副本对照源／输出的文件名、计数、指定几何、未改对象及正常退出。简单新增已采用[原生单线基准](verification/legacy/native-ft-created-roundtrip.md#native-single-track-result)并取得产品输出原软件重开证据；其余宣称支持的格式/真实样例须另证或给出有证拒绝边界，Qt 自重开不能替代目标验证。

<a id="ex-010"></a>

### EX-010 含 NETDEF 时新增图元的合法布局与网络关系

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：格式语义。依赖：[原生单线结论](verification/legacy/native-ft-created-roundtrip.md#native-single-track-result)、[EX-021](#ex-021)。
- 原文细节：[插入预检](reference/editing/track-insertion-plan.md#explore-ex-010)；[语法布局](reference/board/pcb-layout-analysis.md#explore-ex-010)。
- 已知：[删线后基础布局](reference/editing/track-insertion-plan.md#netdef-rebase-v62)可从交错变成尾部，但两种布局都拒绝新增。已核冻结来源与原字节，候选偏移不证明原软件排序或网络归属。
- 要回答：尾部 NETDEF 前插入 FT 是否被原软件接受？交错布局、记录顺序、节点／附加元数据和新增几何的网络归属有哪些约束？
- 完成条件：分别核定尾部和交错输入，保留网络原字节及语义，给出可支持布局或有证据的拒绝边界；不能用无 NETDEF 单线样例解锁。

<a id="ex-011"></a>

### EX-011 PCB 历史变体与焊盘、坐标、图层的精确几何

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：格式语义。依赖：无，可先独立研究。
- 原文细节：[读取器](reference/board/pcb-readonly.md#explore-ex-011)；[板图模型](topics/board.md#explore-ex-011)；[命中几何](reference/board/selection-inspector.md#explore-ex-011)。
- 已知：[两份实板](reference/board/pcb-readonly.md#pad-fields)仅见形状 1/2、偶数尺寸；[逻辑距离](reference/board/selection-inspector.md#pad-distance)已覆盖 1..4 与过孔，3/4 仍为预览模型，5/6 拒绝。保护上限不是原格式上限。
- 要回答：尚未覆盖的记录、层号、精度、坐标范围、旋转／镜像和焊盘形状有哪些真实变体？预览、命中、孔洞与原输出边界如何统一？
- 完成条件：按单图元样例归档字段与几何证据，逐项给出精确公式、支持范围及拒绝样例，不将文本可读或相似预览当兼容完成。

<a id="ex-012"></a>

### EX-012 PCB／LIB／NET 旧代码页与非 ASCII 名称

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：编码语义。依赖：无，可先独立研究。
- 原文细节：[网表编码](reference/board/netlist-compatibility.md#explore-ex-012)；[库编码](reference/board/library-analysis.md#explore-ex-012)；[高位字节与目录同显碰撞](reference/board/library-analysis.md#encoding-summary)。
- 已知：PCB／LIB 留存完整输入快照，每个高位字节显示一个替代符；NET／NETDEF 连注释和元数据也按整行拒绝高位字节。[编码碰撞与路径实测](reference/board/netlist-compatibility.md#replacement-key-v59)已修复内存网表含替代字符时误配唯一焊盘，合成中文路径和另存字节通过。四库有效目录名、盘名和文字及两板一网表均无高位字节；检查器能识别不同原名同显，不能据此确认旧代码页、DOS 文件名或原软件往返。
- 要回答：原文件、DOS 显示、元件／引脚名及 Windows 路径各用什么编码？怎样避免替代字符导致名称误匹配或保存损失？
- 完成条件：用来源明确的字节与目标显示／往返确立各格式编码及错误策略，区分文件内容编码与操作系统路径，不静默猜 UTF-8。

<a id="ex-013"></a>

### EX-013 文字实际导入方向、长度截断与保存往返

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：运行语义。依赖：[两轮客体捕获结论](verification/legacy/native-capture-checkpoint.md#continuous-capture-conclusion)。
- 原文细节：[文字字段](research/legacy/legacy-pcb-text-path.md#explore-ex-013)；[复制边界](verification/legacy/legacy-text-copy-verification.md#explore-ex-013)；[自由文字摘要](reference/board/pcb-check.md#free-text-summary)；[Qt 另存重开](reference/editing/pcb-save-as.md#free-text-preservation)。
- 已知：FS 静态读入上限 80、对象创建上限 32，受控复制已证。PT Renew 已核八种方向下的文字原字节保留，不证明原软件实际导入、DS:d59a 条件映射、方向 32／48 或保存边界。
- 要回答：实际导入时坐标／方向变换全局值是什么？33–80 字符是否截到 32；驱动就绪的层校验、方向组合和保存后的字段如何变化？
- 完成条件：对真实载入、属性和保存重开联合核验，记录导入状态、对象字段及长度／方向边界；函数实验不升级为完整运行已过。

<a id="ex-014"></a>

### EX-014 非对称字形、高度量化、字距与旋转镜像

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：运行语义。依赖：[EX-013](#ex-013)。
- 原文细节：[后续现场](history/legacy/legacy-text-screen-next.md#explore-ex-014)；[尺标](history/legacy/legacy-text-screen-retry.md#explore-ex-014)；[边界模式](verification/legacy/legacy-text-boundary-verification.md#explore-ex-014)。
- 已知：解释器机器码矩阵、边界计算与 A240 有限尺标已证；F、251／252、AA／A A 和完整方向矩阵未做实际联合对照。
- 要回答：真实字符笔画端点、字距、空白、负向边界、高度整除和多种镜像是否与静态工具一致？
- 完成条件：以独立尺标、无遮挡客体图和明确文件／对象状态比对代表性变体，说明残差与适用条件，不重复已过函数矩阵代替运行。

<a id="ex-015"></a>

### EX-015 真实缩放、简化字形分派、字体指针与 VGA 像素

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：绘图语义。依赖：[两轮客体捕获结论](verification/legacy/native-capture-checkpoint.md#continuous-capture-conclusion)。
- 原文细节：[缩放](history/legacy/legacy-text-screen-next.md#explore-ex-015)；[现场验收](history/legacy/legacy-text-screen-acceptance.md#explore-ex-015)。
- 已知：Zoom 菜单已出现；尺标可估比例，但没有读取内部缩放、实际字体远指针或完整／简化分派。
- 要回答：运行中采用哪张字形表、缩放和绘图路径？线宽、裁剪、像素取整、端帽及替代显示如何决定实际 VGA 图像？
- 完成条件：关联实际缩放动作、运行状态与原生像素，解释完整／简化条件及误差；像素比例估计不冒称内部变量。

<a id="ex-017"></a>

### EX-017 LIB 目录残留、未分配、别名与保留标志

- 状态：受阻；负责人：task_b61ab7998498／ctx_897a4a52cf7d；分支：research/ex017-lib-directory；会话／证据：Pi `01a1cb42-0ab9-77f9-a99c-99f1ca944f37`，`.local-analysis/ex-017/`。缺合法别名、非零保留字段及其他版本样例。
- 类型：格式语义。依赖：无，可先独立研究。
- 原文细节：[目录布局](reference/board/library-analysis.md#explore-ex-017)。
- 已知：四库 318 个有指针条目、474 个 count/start 双 FFFF 槽和 8 个普通名称残留；原查名排除 FFFF，删除只改指针保留名称／计数，新库初始化双 FFFF，新增复用首空槽，改名只写第一记录，压缩按同名去重；见[静态路径与剩余边界](research/legacy/library-directory-state.md#directory-result)。重复指针／未知标志仍拒绝。
- 要回答：剩余为合法别名指针、非零保留字段及其他版本布局，以及中断／失败的目录状态；取得有来源样例后追踪实际消费者，必要时另安排隔离原库增删／复用及合并、压缩前后差分，按[写出验收条件](reference/board/library-analysis.md#library-output-contract)核对原软件重开，不按名称或未引用数据猜测恢复。详见[后续证据条件](research/legacy/library-directory-state.md#remaining-directory-unknowns)。
- 完成条件：用原库操作前后差异或可达读写路径恢复目录状态机和布局，明确安全预览／拒绝规则，不按名称恢复失效槽。

<a id="ex-018"></a>

### EX-018 LIB 图元附加标志、电气意义与原软件预览

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：格式语义。依赖：无，可先独立研究。
- 原文细节：[库布局](reference/board/library-analysis.md#explore-ex-018)；[库主题](topics/library.md#explore-ex-018)；[四库与实板配对](reference/board/library-analysis.md#field-evidence)。
- 已知：四库 12 个类型 8 标志均为 1，4842 个焊盘平面标志均为 1。34 个同名实装可旋转配对但其中 20 个也有镜像解，孔径不能从库回填。仍缺原软件逐项对照及电气含义。
- 要回答：库图元层／类型标志、孔与焊盘形状、文字方向及平面连接在原软件中实际代表什么？原程序如何选库锚点并对应到 PCB 实例？
- 完成条件：取得可解释的原库选择／预览或导出对照及字段依据，区分结构通过、视觉和电气语义；未知字段继续保留。

<a id="ex-021"></a>

### EX-021 真实 NETDEF、元数据和其他网表语法

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：格式语义。依赖：无，可先独立研究。
- 原文细节：[网表语法](reference/board/netlist-compatibility.md#explore-ex-021)；[引脚映射](topics/connectivity.md#explore-ex-021)；[有效焊盘与封装声明](reference/board/netlist-compatibility.md#assigned-pad-footprints)。
- 已知：实板与外部 DEMO.NET 的 370 个已归属盘中有 6 个封装异名，涉及 5 网。内嵌 NETDEF 仅有公开结构与合成对照。[元数据原字节与块位置](reference/board/netlist-compatibility.md#netdef-blocks-v61)在前方删线后仍保真；失败不返回局部网络。列表内的位置不证明节点归属或电气属性。
- 要回答：真实原软件生成的 NETDEF 及 NET 变体如何表达节点、元数据、命名和终止边界？与实际引脚／封装声明如何对应？
- 完成条件：取得可追溯真实样例并核定已支持与拒绝语法、元数据意义及映射结果；不能用合成样例证明所有变体。

<a id="ex-022"></a>

### EX-022 铜层、负片平面、孔与镀通的实际连接规则

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：电气语义。依赖：[EX-008](#ex-008)、[EX-018](#ex-018)。
- 原文细节：[铜层模型](reference/board/copper-analysis.md#explore-ex-022)；[网络边界](topics/connectivity.md#explore-ex-022)；[层孔与标志矩阵](reference/board/copper-analysis.md#pad-stack-matrix)。
- 已知：36 种层对及全部标志仅核对当前模型，标志 2–255 的多层桥可入图但网络仍未知。[孔环连续性](reference/board/copper-analysis.md#annulus-v61)不明时不入图。孔只扣所属图元；9／10 平面、部分 13 层几何、零孔多层焊盘仍不完整。
- 要回答：层号、负片平面、热焊盘、孔环、平面标志及多层对象实际如何导通或隔离？钻削影响哪些层和其他图元，理想镀通假设适用于哪些输入？
- 完成条件：建立来自单图元及网络对照的层／孔／平面规则矩阵，给出覆盖与未知条件；不从图像接触直接推实际电气导通。

<a id="ex-023"></a>

### EX-023 圆弧、端帽和近似包络边界的原规则

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：几何语义。依赖：[EX-011](#ex-011)。
- 原文细节：[圆弧端点](reference/board/copper-arcs.md#explore-ex-023)；[包络](reference/board/copper-arcs.md#explore-ex-023-2)；[选择和预览](reference/board/copper-arcs.md#arc-pick)。
- 已知：[整数探针与四象限 CLI](reference/board/copper-arcs.md#arc-axis-v60)已核受限铜包络；另有极大细弧显示和逻辑命中对照。两份实板未覆盖开放的铜弧端点；圆头仍是模型假设，缺原 DRC、生产输出及公差证据。
- 要回答：原 DRC／输出的象限端点、端帽、相切和公差如何定义？当前保护门槛与精确形状之间哪些边界可安全覆盖？
- 完成条件：用独立几何和原软件／输出样例核定代表性边界及公差，记录模型保护条件，不能把内部阈值当原格式尺寸上限。

<a id="ex-024"></a>

### EX-024 跨网候选的地面真值与完整 DRC 规则

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：电气验证。依赖：[EX-008](#ex-008)、[文字几何与铜覆盖契约](reference/board/copper-coverage.md#text-consumers)、[EX-021](#ex-021)、[EX-022](#ex-022)、[EX-023](#ex-023)。
- 原文细节：[跨网候选](reference/board/copper-analysis.md#explore-ex-024)；[检查范围](topics/connectivity.md#explore-ex-024)；[实板长圆焊盘链](reference/board/copper-analysis.md#placed-pad-chains)。
- 已知：[分开统计明确与不确定跨网组](reference/board/copper-analysis.md#cross-net-envelope-v62)，仅可能跨网时也不退出 0。单网连接不能证明跨网隔离。实板 21 组涉及 12 个元件，每组都源于元件内部纵向长圆焊盘链，去掉 FT 后不变；88 网因铜文字未覆盖仍未知。尚缺原程序方向、层孔、短接例外和 DRC 真值，几何证据不证明短路。
- 要回答：候选到底是短路、合法连接还是模型／映射差异？完整 DRC 需要哪些电气、间距、层、孔和制造规则及参考结果？
- 完成条件：人工／原软件对照建立候选解释和最小规则集、参考用例与未知传播；将完整性、资源限制和 DRC 通过分开，不能凭 CLI 0 放行。

<a id="ex-025"></a>

### EX-025 交互与自动布线的约束及网络状态机

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：工程设计。依赖：[封装实例契约](reference/board/library-analysis.md#instance-contract)、[EX-024](#ex-024)、[取点与精度契约](reference/editing/free-track-creation-design.md#point-contract)。
- 原文细节：[放置约束](reference/editing/free-track-creation-design.md#explore-ex-025)；[布线契约](reference/editing/free-track-creation-design.md#route-contract)。
- 新版范围：主窗口 [自动布线](usage.md#旧板自动布线)、[单网重布](usage.md#旧板按网重布)及[布后整理](usage.md#旧板布后整理)已有受限几何、归属和整笔提交检查。下面的 0.14 基线不代表当前入口；程序内用例不回答原机状态机问题。
- 已知：固定 MNU 选项及部分预布整理已有静态证据；新版单网只读候选设计、离散搜索和跨网反例已记录。产品默认自由单段的[面板终点](reference/editing/track-placement-ui.md#panel-end-source)不被悬停替换；0.14 开发版另有[同层八方向自由折线](reference/editing/free-track-creation-design.md#polyline)，可退点、整笔提交和撤销，只核自身中心线，不处理网属、间距、避障或插孔。
- 要回答：原软件连续第二段如何接续、捕捉，换层是否插孔？手动与自动模式如何处理网属、避障、回退、无解和中止后的部分结果？这些差异如何限制新版设计？
- 完成条件：沉淀具体命令与工具状态、几何／电气约束及参考用例，再确定实现边界；不能把可新增一段自由线当布线完成。

<a id="ex-026"></a>

### EX-026 打印、Gerber、钻孔与配套工具的生产语义

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：输出语义。依赖：[EX-011](#ex-011)、[EX-012](#ex-012)、[文字几何与铜覆盖契约](reference/board/copper-coverage.md#text-consumers)、[EX-022](#ex-022)。
- 原文细节：[配套工具](history/legacy/initial-assessment.md#explore-ex-026)；[生产边界](history/legacy/initial-assessment.md#explore-ex-026-2)；[绘图输入](reference/board/reverse-architecture.md#plot-inputs)；[钻孔独立比对](reference/board/reverse-architecture.md#drill-compare)。
- 已知：[2NET 与 PADS 方言](reference/board/reverse-architecture.md#net-dialects)已取得[原工具隔离合成对照](reference/board/reverse-architecture.md#translator-reference)及[PADS 实例](reference/board/reverse-architecture.md#pads-parts)、[门与封装索引](reference/board/reverse-architecture.md#pads-gates)对照，仍缺真实旧样本、实际门交换和特殊盘对照。[旧板与库转换](reference/board/reverse-architecture.md#v3-converters)已有 PCB3CON 隔离仿真 19 例和 PLIB3CON 静态记录映射，仍缺第三方旧样本、特殊字段和合法设备环境下的旧库转换结果。TRAXPLOT、GVIEW 菜单、DFT 表名、APT 光圈与 TOL 样表已静态核对。显式十进制子集可与[孔位摘要](reference/board/pcb-check.md#hole-summary)比较，已核合成与实板派生对照；仍缺原程序实际刀具匹配、单位、输出与独立验收。
- 要回答：各工具处理哪些文件与规则；层、极性、单位、孔表、字体和输出设备参数怎样映射为可制造结果？
- 完成条件：先恢复工具／文件／参数关系和最小输出样例，定义独立查看与几何／孔位比对判据；没有证据不宣称生产可用。

<a id="ex-029"></a>

### EX-029 正式新增默认策略、统一入口与真实交互验收

- 状态：受阻；负责人：协调 Pi；分支：test/parallel-priority；会话／证据：`01a27b48-773c-7673-ae9d-8f79067e6016`，`.local-analysis/priority-one/`。仍缺外部输入和自然交错。
- 类型：产品接入。依赖：[原生单线结论](verification/legacy/native-ft-created-roundtrip.md#native-single-track-result)、[EX-009](#ex-009)。
- 原文细节：[能力门](reference/editing/track-placement-ui.md#explore-ex-029)；[菜单验收](verification/product/track-placement-live-verification.md#explore-ex-029)；[编辑主题](topics/editing.md#explore-ex-029)；[焦点验收](verification/product/track-placement-live-verification.md#explore-ex-029-2)；[并行集成](history/editing/parallel-track-native-output.md#explore-ex-029)。
- 已知：[0.13 RC1](releases/v0.13.0-alpha.md#rc1) 已在部署程序离屏核对新建、F3、P→T、可选网格与端点吸附、确认另存、重开后再次新增；不是原生输入。规范简单板的菜单新增、普通另存和双重重开已验。小写 p→t、参数框 IME、画布 F3 与铜层焦点、[拒绝理由及 LIB 隔离](verification/product/track-placement-live-verification.md#visible-reason-live-result)分候选成立。[本批输入与重入](verification/product/editing-stability-windows.md#focus)另核 F3、LIB 双向历史和旧参数保护，修复新载入提示被覆盖。[库文件框](verification/product/editing-stability-windows.md#library-dialog)已核 Qt 选入、原生取消、空库原生选入与主板历史；[实际异步换入](verification/product/editing-stability-windows.md#placement-switch)已核画布读取态 F3 和旧框接受；[坐标面板重取](reference/editing/track-placement-ui.md#panel-repick)已核 Windows 旧预览作废和撤销，限进程内。
- 要回答：其余 F3 上下文、LIB 命令及加载期间重入时，动作、提示和历史是否仍与当前板图一致？
- 完成条件：限定已证策略，复用现有菜单、保存与双重重开证据；未测条件逐项取得真实交互与输出证据。工具拒绝不等于产品通过。

<a id="ex-030"></a>

### EX-030 载入、确认框与保存的剩余真实重入路径

- 状态：研究中；负责人：主会话与 Pi（自然送达静态边界）；分支：research/v56-platform、test/v56-startup；会话／证据：`.local-analysis/priority-one/v56/`；前景仍属其他程序，正式现场未启动。前景仍属其他程序，缺正式外部送达及原请求回收。H2 不沿用旧资格。
- 类型：验证缺口。依赖：无，可先独立研究。
- 原文细节：[窗口验收](verification/product/parallel-save-hardening-live.md#explore-ex-030)；[另存保护](reference/editing/pcb-save-as.md#explore-ex-030)；[启动网表](verification/product/engineering-review.md#startup-net-request)；[载入提示](verification/product/engineering-review.md#loading-status-edits)。
- 已知：[离线三板回归与历史包复核](topics/engineering.md#pve-offline)区分明确放弃、默认取消和嵌套读取使旧确认失效，不证明外部操作送达。[产品主窗](verification/product/parallel-save-hardening-live.md#ex030-target-windows)及[同批离线宿主](verification/product/parallel-save-hardening-live.md#ex030-target-host)已核部分重入保护。[正式 CLI 旧样本](verification/product/parallel-save-hardening-live.md#ex030-cli-live-result)只完成正常载入；[关板先后](verification/product/parallel-save-hardening-live.md#ex030-cli-close-order)及[旧回调对照](verification/product/parallel-save-hardening-live.md#ex030-cli-accessible)表明，B 的修订、空板、无网表和旧任务回收须分别取证。v56 静态核实正式入口为 `pt-renew.exe --netlist A.NET A.PCB`，没有 `--pcb`；PCB、附带 NET、主窗关闭和 watcher 回收是分开的证据。[离屏小板](verification/product/editing-stability-windows.md#startup-reclamation)见证原 watcher 完成与销毁；[大板在途交叠](verification/product/editing-stability-windows.md#startup-overlap)见证 B 提交时 A 未完成、B 先回收、A 迟到未启动 NET；[网表归属](reference/editing/mainwindow-load-lifecycle.md#net-owner-generation)已修复旧选框及后继板附带 NET 被旧任务挡住。[手动重选](reference/editing/mainwindow-load-lifecycle.md#net-manual-reopen)另核清空和换板后的按钮归属。[菜单与模态框提示](reference/editing/mainwindow-load-lifecycle.md#loading-menu-status)已保护加载和失败文字；[取消放置与动作刷新](reference/editing/mainwindow-load-lifecycle.md#placement-load-owner)已核同步换板、旧请求启动前退出及后继选线。离屏 F→C 后焦点可为空，动作验证不等于快捷键或正式外部送达。[Windows 诊断九帧](verification/product/parallel-save-hardening-live.md#ex030-cli-tab-layout-live)已核受控关板到 B 和正常退出，不是默认布局。[自然加载计时](verification/product/parallel-save-hardening-live.md#ex030-cli-natural-window)及[早晚送达、页签拖动](verification/product/editing-stability-windows.md#timing)排除用安装耗时或裁切页签补证。[属性窗上移](verification/product/editing-stability-windows.md#stacked)在 Windows 受控关板后保留三页签，展开文件菜单与网表项净距 286 px。[H2 转场](verification/product/parallel-save-hardening-live.md#ex030-p2-late)是同步对照，[异步宿主](verification/product/parallel-save-hardening-live.md#ex030-h2-late)和[独立资格](verification/product/parallel-save-hardening-live.md#ex030-h2-warm-qualification)不代替正式外部验收。[修复版现场链](verification/product/parallel-save-hardening-live.md#h2-renew-readiness)已核冻结、操作者原资格及无窗交接，未签发。[Windows 原生框](reference/editing/pcb-save-as.md#native-save-result)已核取消及同步换板后接受新路径拒写。[图元定位同步换板](verification/async/async-result-boundaries.md#canvas-navigation-v55)另核清选、居中及结果通知三个槽，不能代替启动时外部输入送达。
- [离屏模态框与异步换板](topics/engineering.md#qa-native-flows)：在重复放置或文字跳转框打开时启动读取，Qt 6.12.0 离屏观察到同一框两次 `rejected`／`finished(0)`，只有一次板图读取完成，无错误提交。需在允许产品修复时验证焦点重入只结束一次，保持成功替换、失败保留保存点和回收行为；不以此代替外部送达。
- [旧保存确认内换板](topics/engineering.md#qa-native-editing)：Ctrl+S 待确认时取消后继换板或让第三次读取作废该请求，离屏下旧确认未写盘，未保存修改仍在，但保存动作可保持禁用，重新聚焦画布才恢复。需在允许产品修复时检查放弃框退出后的动作刷新，验证不依赖重新聚焦即可恢复保存、旧确认仍不能写盘，且后继请求不会被错误解锁。
- 要回答：嵌套原生框／放弃确认期间同步替换、旧载入返回或修订变化时，当前实际窗口是否始终保留正确文档、历史、busy 和保存点？
- 完成条件：原生同步换板限于已验路径，继续补[正式启动作废](verification/product/parallel-save-hardening-live.md#ex030-cli-natural-window)与[外部 H2](verification/product/parallel-save-hardening-live.md#ex030-h2-warm-qualification)真实时序，核对窗口、文档、历史、保存点及退出。不复跑已验路径，不混用候选。

<a id="ex-032"></a>

### EX-032 系统会话结束时未保存文档与后台任务保护

- 状态：受阻；负责人：协调 Pi；分支：test/parallel-priority；会话／证据：`01a27b48-773c-7673-ae9d-8f79067e6016`，`.local-analysis/priority-one/`。真实系统退出仍需带外见证，未获注销授权。
- 类型：平台验证。依赖：无，可先独立研究。
- 原文细节：[退出保护](history/editing/basic-editing.md#explore-ex-032)。
- 已知：[自有窗口询问](verification/product/editing-stability-windows.md#session)已走 Qt Windows commitDataRequest，确认与取消返回不同，模拟系统取消后保留历史并排空旧回调。[离屏会话后端](verification/product/editing-stability-windows.md#session-offline)另核脏板禁止交互时请求取消、干净板继续读取；不能代表系统强制注销。
- 要回答：Windows 注销、关机与无交互会话结束时，dirty、后台读取、确认和取消语义是否与设计一致？
- 完成条件：在独立可控环境验证允许／取消／无交互路径及进程退出，不在共享桌面触发破坏性验证；写明系统限制。

<a id="ex-033"></a>

### EX-033 NET 迟到结果的有效竞争与候选适用范围

- 状态：受阻；负责人：协调 Pi；分支：test/async-window-overlap；会话／证据：`01a27b48-773c-7673-ae9d-8f79067e6016`，`.local-analysis/priority-one/`。已核 NET 门内采图；外部放行待 EX-035。
- 类型：并发验证。依赖：[EX-035](#ex-035)。
- 原文细节：[竞争续验](history/async/async-races-adaptive.md#explore-ex-033)；[实验协议](verification/async/async-result-boundaries.md#explore-ex-033)；[作废回调](verification/product/engineering-review.md#stale-net-ui)；[本批离屏](verification/async/async-result-boundaries.md#worker-overlap)。
- 已知：本批离屏已证 B 读取入口→删除发布→放行→成功返回→过期丢弃，来源 A 保持。[开发版 Windows](verification/async/async-result-boundaries.md#worker-window)已核删除后 B 过期丢弃及 A 筛选不变，限进程内放行。旧独立实验正向对照已过；自适应竞争虽实际删除但截图拒绝后 cancel，discard 仅证明中止路径。固定候选仍未完整通过。2026-12-10 静态发现旧 NET 回调虽不 apply，仍 rebuild 当前筛选/选择及铜状态；已用真实线程池闸门复现筛选丢失并最小修复，组合候选通过，见[父集成](verification/product/engineering-review.md#cpp-fix-integration)；本项要求的真实有效竞争时间线仍待验，此问题不等于已修G25的当前代读取失败，也不证明旧NET覆盖内容。
- 要回答：有效门闩下编辑先发布，随后唯一 release，NET B 旧结果是否按身份／代次丢弃并保留 A；此证据适用于哪个候选？
- 完成条件：取得同应用 worker-entered→gate-ready→document-published→gate-released→worker-returned→callback-discarded 严格时间线及门内／终态真实图；cancel 或事后图不补成通过。

<a id="ex-034"></a>

### EX-034 铜分析迟到结果的有效竞争与覆盖失效

- 状态：受阻；负责人：主会话与 Pi；分支：perf/v52-budget、test/v52-copper；会话／证据：Pi 01a28259-fc00-72ee-83c9-c32e41145b07，`.local-analysis/priority-one/v52/`。已核启动与发布中的同步换板；外部放行仍待 EX-035，旧门内采图证据见原文。
- 类型：并发验证。依赖：[EX-035](#ex-035)。
- 原文细节：[竞争续验](history/async/async-races-adaptive.md#explore-ex-034)；[正对照](history/async/async-gui-recovered-120.md#explore-ex-034)；[本批离屏](verification/async/async-result-boundaries.md#worker-overlap)。
- 已知：旧候选删除后丢弃仅在 aborted 路径观察到。本批离屏及[开发版 Windows](verification/async/async-result-boundaries.md#worker-window)已核真实算法进入、删除发布、放行、返回、回调丢弃和覆盖清空；[发布中换板与重算](verification/async/async-result-boundaries.md#copper-publication)已核旧任务不启动、不误发完成及覆盖行插入前后失效。仍缺正式客户端门内先读图及有效外部 release。
- 要回答：完整有效竞争中旧板／修订／网表身份结果是否被淘汰，旧铜报告／覆盖诊断是否保持清空？
- 完成条件：独立核定铜工作线程、编辑、有效释放、返回和丢弃的严格时序，结合 dirty／几何／A 来源及最终界面；不由 NET 竞争替铜验收。

<a id="ex-035"></a>

### EX-035 真实 Qt／UIA、冷探针时限与完整客户端链

- 状态：受阻；负责人：协调者与 Pi；分支：test/v47-load-witness、test/v47-default-state；会话／证据：Pi 01a280b2-de46-752d-a431-ad6ba3092caa，`.local-analysis/v47-modal/`。缺原部署、可靠默认位及完整外部链，旧模块冻结只读。
- 类型：运行兼容。依赖：无，可先独立研究。
- 原文细节：[对象生命周期](history/async/uia-object-lifecycle-worker.md#explore-ex-035)；[时限](verification/async/async-product-deadlines.md#explore-ex-035)；[探针](verification/async/async-product-probe-runtime.md#explore-ex-035)；[证据边界](topics/engineering.md#explore-ex-035)；[门闩](verification/async/async-product-gate-binding.md#explore-ex-035)；[驱动](verification/async/async-product-drivers.md#explore-ex-035)；[文件框](verification/async/async-product-file-dialog.md#explore-ex-035)。
- 已知：单 UIA 对象严格 COM／原 Popen／原 5 秒限定已过，无 GUI 四身份报告链已过；真实整窗、文件框及完整流程仍 ready_for_live=false。[本机补齐 MCP 2.3.0](qt-development.md#异步客户端回归所需-python-sdk)后模拟连接与异步回归 202/202 通过，不代替现场或冻结依赖。[创建前核对](verification/async/async-product-drivers.md#pve-materials)九个映像均不匹配，缺原控制包和 UIA 包装。[旧分支](verification/async/async-product-drivers.md#experiment-lineage)保留门闩源码，但 NET 回调和标题与当前开发版不同。[独立冷读](verification/async/async-product-probe-runtime.md#qt-cold)核主窗及两种模态；[回放与离屏](verification/async/async-product-probe-runtime.md#qt-effective-default)确认 Tab 可改变回车落点。[合成冲突对照](verification/async/async-product-probe-runtime.md#legacy-modal-conflicts)证明旧链不拒绝默认位与焦点、不可用位与启用属性矛盾，未改冻结模块。[双轮见证](verification/async/async-product-probe-runtime.md#qt-window-witness)匹配按钮和焦点，但外部缺默认位、主窗启用冲突，原生 Edit 严格可见性未知。[在线关联](verification/async/async-product-probe-runtime.md#qt-bound-state)已核 Qt 过期、焦点往返和读端中断拒绝；[原生框刷新](verification/async/async-product-file-dialog.md#net-refresh)已核变化和过期后的取消；[原生往返与中断](verification/async/async-product-file-dialog.md#net-transitions)确认初末一致也须核中间事件；[缺回执对照](verification/async/async-product-file-dialog.md#net-missing)中自主取消不覆盖父端失败。[隔离选入](verification/async/async-product-file-dialog.md#net-selection)已核首次、替换、解析失败保留与切板丢弃；不是外部选入。[当前版本投影](verification/async/async-product-probe-runtime.md#current-projection)可读网表状态和详情，空来源不证明未加载。[画布被动读取](verification/async/async-product-probe-runtime.md#canvas-accessibility)核了主板和库的说明，[Windows RDP 自然前景](verification/async/async-product-probe-runtime.md#canvas-foreground)已联验进程内 QtTest 点击和外部焦点，不是外部鼠标送达；[空画布回归](verification/async/async-product-probe-runtime.md#empty-canvas-help)不代替该项。
- 要回答：真实 Qt 控件／owner／焦点／DPI 和默认按钮是否符合严格适配；整窗冷探针及模型读图、编辑、release、失败退出能否满足原预算并完成原创建者见证？
- 完成条件：先做有边界的真实兼容验证再评估竞争准备；保持 5 秒／32 次、20／50／55／60 秒和 600／900 秒原预算，完整审计输入、实际 read、原退出链及失败，不靠加时或降低检查追通过。

<a id="ex-036"></a>

### EX-036 心跳真实滞后、位图上传与诊断开销的因果

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：行为根因。依赖：无，可先独立研究。
- 原文细节：[健康采样](history/control/control-health-validation.md#explore-ex-036)；[上传时序](history/control/control-upload-offline-analysis.md#explore-ex-036)；[判定与阶段打点](verification/control/control-diagnostics-tools.md#phase-cutoff)。
- 已知：原 1 秒阈值下真实 stale／fail-open 已记录；上传累计占时有上下界，不能当 CPU 占比或可节省量。重放已区分判定前打点与事后覆盖，旧报告的首次可见估计不可直接沿用。两条历史路径未找到原 trace，需先按摘要核对原件；合成反例不能给出历史根因。
- 要回答：整轮心跳更新间隔由上传、显示器枚举、消息泵、线程调度及高频日志各贡献多少？哪些截图拒绝与它有直接因果？
- 完成条件：先复用原 trace 离线收敛假设，再按必要最小观测区分原因；不放宽阈值、提前续心跳或关闭指示层掩盖问题。

<a id="ex-037"></a>

### EX-037 不可变图层资源复用的性能与长期稳定性

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：性能验证。依赖：[EX-036](#ex-036)。
- 原文细节：[现场寿命](history/control/control-bitmap-surface-live.md#explore-ex-037)；[资源模型](verification/control/control-bitmap-surface.md#explore-ex-037)；[诊断工具](verification/control/control-diagnostics-tools.md#explore-ex-037)。
- 已知：多组单次资源寿命与零账本已有证据；单组 healthy 及 API 次数减少不证明性能倍率、长稳或历史根因修复。
- 要回答：同等负载下资源复用的墙钟、CPU、内存／GDI 常驻成本和长期拒绝率如何；显示器变化、模式切换、线程结束与失败退役是否可靠？
- 完成条件：定义等条件基准及最小寿命／变化／失败场景，分别记录性能、资源和稳定性结论；复用已有单组证据，不重复刷次数。

<a id="ex-039"></a>

### EX-039 创建者见证、短命子进程与间歇失败的可证明范围

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：生命周期语义。依赖：无，可先独立研究。
- 原文细节：[连续启动](history/control/control-supervisor-local-live.md#explore-ex-039)；[专用关闭](verification/control/control-owned-close.md#explore-ex-039)；[阶段记录](history/control/control-next-stage.md#explore-ex-039)；[监督器快照](verification/control/control-supervisor-snapshot-journal.md#explore-ex-039)；[关闭现场](history/control/control-close-journal-live.md#explore-ex-039)；[短命进程](research/legacy/native-menu-calibration.md#fifth-interruption-audit)。
- 已知：已有连续启动器和完整单组原退出链；50 ms 枚举不能排除未知短命子进程。旧退出证据缺失不可事后补造，握手权限及 runner 偶发失败未全部定位。第五槽无桌面submit helper的短时创建者只打印PID45260，无FILETIME／原HANDLE及持续原Popen wait，当前枚举未找到也不能补原退出证明；四条正式owner／driver／control／target链wait0不覆盖该助手，本轮只记录此缺口，保持本事项待领取。
- 要回答：未来创建链如何在源头完整见证而不靠枚举补证；握手权限错误、账本写盘和 runner 间歇失败的真实条件是什么？
- 完成条件：区分原创建对象与查询句柄的可证明范围，沉淀可重现原因和必要改进；历史无法恢复的 exit 缺口留在原报告，不声称新通过修复旧失败。

<a id="ex-040"></a>

### EX-040 干净 Windows、平台版本与发行依赖矩阵

- 状态：受阻；负责人：主会话与 Pi（部署导入核验）；分支：build/v60-imports；会话／证据：Pi `01a28fe9-55f8-701f-b379-fe212de4bad7`，`.local-analysis/priority-one/v60/`；已另备 [0.13 RC1](releases/v0.13.0-alpha.md#rc1) 的部署与同包验证材料，仍缺独立干净 Windows 验收。
- 类型：平台验证。依赖：无，可先独立研究。
- 原文细节：[开发环境](qt-development.md#explore-ex-040)；[发布包](releases/v0.11.0-alpha.md#explore-ex-040)；[大板前景输入与 DPI](verification/product/editing-stability-windows.md#scale-results)。
- 已知：[平台矩阵](qt-development.md#platform-matrix-v56)区分本机冒烟和发行验收。[构建回执](qt-development.md#release-receipt-v59)绑定指定提交、tree、配置、EXE 和 QtCore；[成品读回](qt-development.md#package-verification-v58)核 ZIP 摘要与 PE 架构。[静态导入核验](qt-development.md#release-imports-v60)在合并版诊断包中核 17 个映像、237 条直接导入，外部依赖仍待目标机确认。[0.12 修订候选](releases/v0.12.0-alpha-verification.md#rc2)已记录本机 CLI 的 Windows 插件及离屏窗口的三份 Qt 核心库加载路径；[0.14 RC1](releases/v0.14.0-alpha.md#rc1)已在本机核对实际部署程序、走线编辑范围及不支持项；仍缺干净 Windows 10／11、运行库初态、真实 DPI／IME／原生框及自然前景大板验证。
- 要回答：锁定 Qt／MSVC 后哪些 Windows 版本、DPI／IME、原生文件框和运行库部署可支持；发布包实际包含哪些已验能力？
- 完成条件：用可追溯包摘要和独立干净环境验证平台／依赖／入口矩阵，明确支持与不支持；更新环境及发布说明，功能与包版本不混同。

<a id="ex-041"></a>

### EX-041 OVR 可达控制流、间接调用与模块职责

- 状态：研究中；负责人：主会话与 Pi（OVR 静态控制流）；分支：research/v57-overlays；会话／证据：Pi `01a28db5-affa-76dc-9967-e9d9ad7cba09`，`.local-analysis/priority-one/v57/`；仅只读静态阶段。
- 类型：静态逻辑。依赖：无，可先独立研究。
- 原文细节：[覆盖模块](research/legacy/legacy-overlays.md#explore-ex-041)；[静态复核](research/legacy/legacy-menu-static-validation.md#explore-ex-041)。
- 已知：MZ／TPOV 描述符、入口与远调用候选已有只读映射。v57 按已提交静态记录梳理了启动探测、Information→Status 和 Un-Delete 绘图到常驻代码的有条件路径，未证明 `GRAPH.DRV` 槽位目标或运行时远指针；旧导出原字节本轮不可得。候选计数不等于 CFG，另补了 9A 有而重定位缺的合成测试，详见[静态消费者路径](research/legacy/legacy-overlays.md#ex041-v57-static-flow)。
- 要回答：为具体功能所需的候选调用是否可达；常驻／覆盖块／GRAPH.DRV 的调用约定与模块状态如何衔接？工具导出缺锚点如何补齐？
- 完成条件：围绕实际消费者补足指令、重定位、调用约定与可达证据，标明间接路径和未知；不以函数识别数或编译器线索声称恢复源码。


<a id="ex-043"></a>

### EX-043 走线属性及其它图元编辑的身份与精确写出

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 独立项目阶段结论：[0.15–0.20 的自有规范与验收](topics/board.md#独立项目的扩展记录)支持新板六字段 FT、圆形 FP、FV、双脚 COMP 和矩形 FF。只对本程序的规范重编码生效，不解锁旧板图元改写；仍需按下述条件验证原程序往返。
- 类型：工程设计。依赖：[EX-008](#ex-008)、[EX-011](#ex-011)、[EX-013](#ex-013)。
- 原文细节：[写出边界](reference/editing/pcb-save-as.md#explore-ex-043)；[只读元件整块保护](reference/editing/pcb-save-as.md#component-preservation)。
- 新版范围：[旧板记录增删与混合编辑](topics/editing.md#旧板记录增删)已覆盖部分旧板改宽、丝印、盘孔、元件及单网线孔整理。下列“未开放”是相应旧阶段的边界；程序内重读、撤销和另存不能替代目标软件往返。
- 已知：自由 FT 可整线移动／删除，规范简单板可受限新增。[同形记录](reference/editing/pcb-save-as.md#loaded-ft-contract)按原行身份区分，重开重建；[逐词补丁](reference/editing/pcb-save-as.md#primitive-patch-contract)保留未动坐标原拼写。[0.14 单端数值编辑、拖动及顶底换层](reference/editing/pcb-save-as.md#track-endpoint)已在规范简单板验证身份、历史及逐词另存，未验原软件往返。[规范板打断走线](reference/editing/pcb-save-as.md#split-track)可在内部整数点拆成相接的两段；[共线合并](reference/editing/pcb-save-as.md#join-tracks)要求同层且接点无同层第三段经过，两者各可整笔撤销。[规范板框选组移](reference/editing/pcb-save-as.md#block-move)及[整组复制、删除](reference/editing/pcb-save-as.md#block-edit)按可见端点成组提交和撤销。实板 660A 顶层七字段 FT 见 12／14／20 mil；三种宽度的[现有线宽保真验证](reference/editing/pcb-save-as.md#width-preservation)已核新版整线移动、另存重开和独立比对，14／20 仍缺原软件重开与再保存。改宽、其它层、其他图元及内嵌网络修改均未开放。已定位 COMP 六行头字段及内部成员，另存前逐块核对原字节。[元件位移内存对照](reference/editing/pcb-save-as.md#component-translation)覆盖隐藏与空标签、两轴和六类成员。[内部平移事务](reference/editing/pcb-save-as.md#component-history)已核与既有自由线的混合历史和外部引脚映射不变而铜分离的反例，未接入界面提交或磁盘保存。[只读铜连接比较](reference/board/copper-analysis.md#component-impact)区分明确和不确定的焊盘对；[平移与旋转预检](reference/editing/pcb-save-as.md#component-preflight)另核受限字段、完整外部声明、既有跨网与原位／目标隔离，奇数次四分之一转按交换宽高后的焊盘外框判断，只形成内部事务对照，不允许正式写出。[增量旋转](reference/board/library-analysis.md#component-rotation)支持四分之一圈整数倍预览和铜比较；[内部旋转历史与原词对照](reference/editing/pcb-save-as.md#component-rotation-history)验证了本程序重读和四转复原，未确认原软件转角与镜像文字写回。[跨元件连续试摆](reference/editing/pcb-save-as.md#component-sequence)按冻结 COMP 行切换，保留已继续的各件姿态，按当前布局复核腾空和再次占用。试摆窗口可独立撤销、重做；切换或仅比较不影响重做，接受新步才截断分支。[试摆汇总](reference/editing/pcb-save-as.md#component-summary)按原板行列出当前净位移或净角度非零的实例，可回到预览定位；[整板只读复核](reference/editing/pcb-save-as.md#layout-review)直接对照打开时工作板与已接受候选的重读铜关系，另查含未动件的全板焊盘隔离。界面不提交或写出。仍缺逐类原软件往返及[元件整组](reference/board/library-analysis.md#instance-contract)的正式网络约束、可写字段和发布依据。
- 要回答：线宽／层修改、拖拽和焊盘／过孔／圆弧／填充／文字编辑如何维护精确字段、对象身份、历史、网络和失败保护？
- 完成条件：按具体图元定义最小编辑与原字节补丁契约、未解释字段拒绝策略及目标软件往返；不要从近似渲染重建未改原记录。

## 新事项模板

先核对当前清单和 Git 历史，选未使用的编号；填写具体内容并在领取索引中加一行，再给原文细节加回链。模板不是待领取事项。

```markdown
<a id="ex-nnn"></a>

### EX-NNN 具体且能独立回答的问题

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：格式语义／行为根因／工程设计／验证缺口。依赖：无，或前置事项／结论链接。
- 原文细节：[报告里的具体段落](某报告.md#稳定锚点)。
- 已知：已有事实及其输入、候选和验证边界。
- 要回答：仍未知的具体工程问题。
- 完成条件：应沉淀的结论、证据和验证。
```

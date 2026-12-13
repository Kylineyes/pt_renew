# 工程逻辑探索待办

这里是探索 agent 领取任务的唯一清单，只保留尚未闭环的工程问题。先读[领取与研究规则](exploration-workflow.md)和[项目规范](../AGENTS.md)，再从下表选择一项；[当前能力](../PROGRESS.md)和[软件主题](README.md)用于理解整体状态。

每项都列出原文细节、已有结论、待回答问题和完成条件。原文对应段落反向链接到该项。编号固定，事项完成后删除其正文和索引行，并把所有入链替换为沉淀结论；Git 历史保留旧编号，不在这里积累已完成事项。状态只在事项正文维护。

本轮基于 `7e8477b` 的现有文档盘点，归并当前未知、缺证和有明确文档来源的待设计规则。未实现功能以研究问题登记，不代表已授权实现或开放产品能力。验证辅助工具的问题与产品能力分开说明，历史 failed 不升级为当前缺陷或通过。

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
| [EX-016](#ex-016) | 经验证字形接入渲染、命中与铜层的边界 | 工程设计 |

### 库、网络、铜层与生产规则

| 编号 | 探索问题 | 类型 |
| --- | --- | --- |
| [EX-017](#ex-017) | LIB 目录残留、未分配、别名与保留标志 | 格式语义 |
| [EX-018](#ex-018) | LIB 图元附加标志、电气意义与原软件预览 | 格式语义 |
| [EX-019](#ex-019) | 封装放置、替换及板上元件编辑的实例规则 | 工程设计 |
| [EX-020](#ex-020) | LIB 写入、合并和压缩的格式及保留规则 | 工程设计 |
| [EX-021](#ex-021) | 真实 NETDEF、元数据和其他网表语法 | 格式语义 |
| [EX-022](#ex-022) | 铜层、负片平面、孔与镀通的实际连接规则 | 电气语义 |
| [EX-023](#ex-023) | 圆弧、端帽和近似包络边界的原规则 | 几何语义 |
| [EX-024](#ex-024) | 跨网候选的地面真值与完整 DRC 规则 | 电气验证 |
| [EX-025](#ex-025) | 交互与自动布线的约束及网络状态机 | 工程设计 |
| [EX-026](#ex-026) | 打印、Gerber、钻孔与配套工具的生产语义 | 输出语义 |

### 性能、交互与产品验证

| 编号 | 探索问题 | 类型 |
| --- | --- | --- |
| [EX-027](#ex-027) | 最大板图、索引、编辑历史与网表映射性能 | 规模验证 |
| [EX-028](#ex-028) | 编辑网格、吸附、约束与测量精度契约 | 工程设计 |
| [EX-029](#ex-029) | 正式新增默认策略、统一入口与真实交互验收 | 产品接入 |
| [EX-030](#ex-030) | 载入、确认框与保存的剩余真实重入路径 | 验证缺口 |
| [EX-031](#ex-031) | 900000 mil 极端移动后的可见性与属性 | 验证缺口 |
| [EX-032](#ex-032) | 系统会话结束时未保存文档与后台任务保护 | 平台验证 |
| [EX-033](#ex-033) | NET 迟到结果的有效竞争与候选适用范围 | 并发验证 |
| [EX-034](#ex-034) | 铜分析迟到结果的有效竞争与覆盖失效 | 并发验证 |
| [EX-035](#ex-035) | 真实 Qt／UIA、冷探针时限与完整客户端链 | 运行兼容 |

### 控制运行时、平台与扩展边界

| 编号 | 探索问题 | 类型 |
| --- | --- | --- |
| [EX-036](#ex-036) | 心跳真实滞后、位图上传与诊断开销的因果 | 行为根因 |
| [EX-037](#ex-037) | 不可变图层资源复用的性能与长期稳定性 | 性能验证 |
| [EX-038](#ex-038) | 持续 user 输入事件与非目标前景的来源边界 | 行为根因 |
| [EX-039](#ex-039) | 创建者见证、短命子进程与间歇失败的可证明范围 | 生命周期语义 |
| [EX-040](#ex-040) | 干净 Windows、平台版本与发行依赖矩阵 | 平台验证 |
| [EX-041](#ex-041) | OVR 可达控制流、间接调用与模块职责 | 静态逻辑 |
| [EX-042](#ex-042) | 覆盖保存与扩展写入的身份、原件和冲突策略 | 工程设计 |
| [EX-043](#ex-043) | 走线属性及其它图元编辑的身份与精确写出 | 工程设计 |

## 如何选择下一项

[一次菜单动作的实机时序与后验](native-menu-click-audit.md#live-menu-conclusion)及[两轮新客体 PNG](native-capture-checkpoint.md#continuous-capture-conclusion)已取得；原软件取证主线继续 [EX-005](#ex-005) → [原生单线结论](native-ft-created-roundtrip.md#native-single-track-result) → [EX-029](#ex-029)。输入语义 [EX-003](#ex-003) 等可独立收敛，其他事项不按编号代表优先级。

依赖表示完成该事项所需的已有结论；前置未结时仍可领取并开展不依赖它的阅读、静态分析或方案工作，不能越过证据边界宣布闭环。依赖项完成删除后，应将依赖链接改成其结论文档。

## 探索事项

<a id="ex-002"></a>

### EX-002 DOSBox 宿主呈现与客体状态不一致的条件

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：行为根因。依赖：无，可先独立研究。
- 原文细节：[native-startup-diagnosis.md：细节1](native-startup-diagnosis.md#explore-ex-002)；[legacy-menu-runtime-validation.md：细节2](legacy-menu-runtime-validation.md#explore-ex-002)；[legacy-menu-live-verification.md：细节3](legacy-menu-live-verification.md#explore-ex-002)；[native-capture-checkpoint.md：细节4](native-capture-checkpoint.md#host-guest-difference)。
- 已知：已有一轮宿主黑底白线而客体图可辨、Enter 后打开 SYN1 的直接证据；后续新冻结目标两轮客体PNG均为可辨1.57启动页而对应宿主仍黑底白线，配置/动作/两侧原图可追溯，但未改后端或确定刷新成因，不能推广到所有旧失败。
- 要回答：OpenGL／SDL／刷新、输出后端、窗口尺寸和启动阶段分别影响什么？历史黑屏、白横线、surface 残影是否有共同原因？
- 完成条件：复用现有日志与客体／宿主原图，给出可复现的最小单变量解释或明确的适用条件；区分已证现象、因果和无法追溯的历史。

<a id="ex-003"></a>

### EX-003 宿主按键、DOS 鼠标与菜单选择的实际映射

- 状态：研究中；负责人：task_db06ca9d4229／ctx_ed7b7e9ec944；分支：research/ex003-live-navigation；会话／证据：原Pi 01a1cb98-e57e-75d0-9b06-c40a941eaaf0（deng/gpt-6.1-sol high），worker term_cb09ddcf-d398-4302-b953-639d97951adf，当前协调Pi 01a1d3c8-be1a-7776-9011-d5d96f9065ce；本树.local-analysis/ex-003-live/。最新用户允许含原worker最多5子agent，原Pi只保留未来单桌面操作者资格且当前无GO；离线输入事件链协作Task task_e42e49c40a7d，独立分支research/input-event-static，实际Pi 01a1d35d-8022-7429-a399-06a4a1892e2e／Dispatch ctx_91b6f0840e5a，工作树input-chain，原JSONL为deng/gpt-6.1-sol/high，证据其树.local-analysis/input-chain/，独占报告docs/legacy-input-event-static.md（未交付不作结论）。统一总截止UTC2026-11-13 12:45:01.1736239，12:35:01起仅收尾，不恢复旧GO。第六已核有限Information／Esc；第八新GO内进一步逐图核主菜单Down7、Information首行Up后Status高亮、确认Enter后SYN1.PCB／八计数、唯一Esc回板图，四原wait0／提交线程join于03:01:06前完成，见[第八有限实机结论](legacy-dosbox-configuration.md#eighth-status-conclusion)。IME／队列／INT33完整条件仍未结，原Task与事项保留；第四／第五／第七失败和缺口保留，旧八槽／GO只读不复用。输入事件链有界子题已交付3117186c626a4391ca931d62541436149a3b256f，父独立核43报告20328原映射行、15段120指令留存bytes、消息跳表和mapper虚槽，结论见[输入静态链及未知](legacy-input-event-static.md#remaining-unknowns)。有条件尝试ImmDisableIME且返回未查，SDL扫描码／文本／mapper／96项客体队列入口已定位；不补旧HKL/消息/绑定/队列状态或IRQ→BIOS→PT与INT33完整消费，原事项不删。当前先定向离线推进EX-005来源规则，EX-003完整条件仍保留，无新候选／GO／现场。
- 类型：输入语义。依赖：无，可先独立研究。
- 原文细节：[native-menu-calibration.md：细节1](native-menu-calibration.md#explore-ex-003)；[legacy-text-screen-retry.md：细节2](legacy-text-screen-retry.md#explore-ex-003)；[native-menu-click-audit.md：细节3](native-menu-click-audit.md#normal-exit-boundary)；[legacy-dosbox-configuration.md：细节4](legacy-dosbox-configuration.md#ime-state-boundary)；[native-menu-calibration.md：细节5](native-menu-calibration.md#shortcut-offline-semantics)；[native-menu-calibration.md：细节6](native-menu-calibration.md#path-isolation-incident)；[native-menu-calibration.md：细节7](native-menu-calibration.md#isolation-offline-repair)；[native-menu-calibration.md：细节8](native-menu-calibration.md#sixth-navigation-conclusion)；[legacy-dosbox-configuration.md：细节9](legacy-dosbox-configuration.md#eighth-status-conclusion)；[legacy-input-event-static.md：静态拓扑与未知](legacy-input-event-static.md#remaining-unknowns)。
- 已知：File 点击已含裁剪原点；小写字符与修饰键走不同通道；主机成功文字不证明 DOS 指针或选择器收到同义事件；一次真实宿主菜单后Alt+F4返回成功但原wait超时，后来菜单已不显示，正常宿主X最终退出0，尚不能确定菜单如何消费该关闭输入；新配置场景一次Enter后客体板图可辨，但单次公开Shift+I后出现Windows输入法候选框，未有Information后验，未重发/切IME，事件接收与消费原因仍待证；[原AST及假API](native-menu-calibration.md#shortcut-offline-semantics)已证Shift+I为Shift down/I down/I up/Shift up的VK调用，普通i/I为Unicode INPUT，改变大小写不改为VK，底层返回0仍可能得到Pressed；这些不证明IME已修复或真实客体已消费。 第八另以本槽新guest确认Information首行Up后Status末项高亮，Status唯一Esc返回板图；该有限响应不解释字母IME、队列或INT33完整条件。
- 要回答：鼠标捕获、INT 33h 坐标、SDL 事件、IME、命名键／Unicode 字符和当前菜单高亮如何影响实际选择？误入 BLOCK 和 Return 差异能否解释？
- 完成条件：对有明确问题的最小动作建立输入通道→客体响应对照，记录坐标、捕获及输入状态；不将回执或时间先后当作送达因果。

<a id="ex-005"></a>

### EX-005 启动配置继承、DFT 和实际工作文件状态

- 状态：研究中；负责人：协调Pi 01a1d4c6-823f-7671-ba29-0f0a96cc6951（沿task_db06ca9d4229／ctx_ed7b7e9ec944研究，原Dispatch现abandoned／terminal_missing且活性unverifiable，不重启）；分支：research/ex005-witness-key-binding；本轮用户续作后由协调直接定向核fulldouble／waitonerror具体注册类型与静态查询入口，仅只读，不新现场／配置／GO；会话／证据：当前协调Pi 01a1d4c6-823f-7671-ba29-0f0a96cc6951（deng/gpt-6.1-sol high），本轮证据协调树.local-analysis/config-path-incident-20261112/key-binding-*-6951.json；原Pi 01a1cb98-e57e-75d0-9b06-c40a941eaaf0及worker term_cb09ddcf-d398-4302-b953-639d97951adf为前段来源，前协调Pi 01a1d3c8-be1a-7776-9011-d5d96f9065ce；旧证据.local-analysis/ex-005/和原研究树.local-analysis/ex-003-live/只读。原Pi独占parser／setter／autoexec；完整默认根条件协作Task task_d8c060c808df／research/config-default-roots，PT DFT载入协作Task task_9f8241ada682／research/pt-dft-load-static，历史只读打开模式协作Task task_187604f25201／research/readonly-open-static；三者实际Pi分别01a1d35d-7fa7-7540-b046-e4d1e8799c78／ctx_e08f46de0e5a、01a1d35d-802b-7329-9a9e-48f992257f5f／ctx_2d6ca669a604、01a1d35d-7ff3-72e4-ae8d-4e46727d2e84／ctx_da3215a4b70e，原JSONL模型/推理均deng/gpt-6.1-sol/high，证据各自树.local-analysis/config-roots、pt-dft、readonly-open/，独占报告分别docs/dosbox-default-roots-static.md、docs/pt-dft-load-static.md、docs/legacy-readonly-open-static.md，未交付不作已有结论。历史只读打开子题已交付0da9003341f78ed5c6ac07877a37a5c49481e51b，父已核22报告13029行原字节及PE/MZ映射、7输入摘要和原worker图片回执，条件机制见[只读打开结论](legacy-readonly-open-static.md#conclusion-and-limits)；子Task已结不代表EX-005完成，历史实际AL／驱动字段／CF／AX仍缺，不能称唯一历史根因。只并行离线，禁止新worker操作桌面／运行目标，状态与入口由协调统一写。总窗延长至UTC12:45:01.1736239，12:35:01起仅收尾，不叠加旧8小时。第七预算停止及413／压缩、旧Shift+I失败保留；第八已实际读Status Work File Name SYN1.PCB／Tracks5／其余七计数0，14轮59图／47包及正常四原wait0／线程join均父独立核，见[第八有限结果](legacy-dosbox-configuration.md#eighth-status-conclusion)。固定GUI状态缺口已填，完整配置来源／覆盖、DFT默认与历史只读挂载成因仍未闭环；[剩余最小离线方案](legacy-dosbox-configuration.md#remaining-configuration-plan)已按授权推进固定PE定向静态：正常入口首轮用户路径预读在显式列表检查前，最终成功表非空跳候选不等于启动不触用户源；目录API／清文本部分已核，Property保留／同键覆盖／autoexec和完整路径条件待续，见[两阶段静态阶段](legacy-dosbox-configuration.md#fixed-config-path-static)。默认根40187352e67a7d13eefb9e7c175ca4c9abe7b9fb与DFT4becf741b540a167ab84e2d14aeeab2e7ccfccb7已父读全文并核关键原bytes/分支：固定Windows正常启动分最早用户探读／工作目录预解析／最终解析，8候选逐项受F已打开登记和非空守卫；defaultconf只在对应层跳块，见[显式与八候选](dosbox-default-roots-static.md#final-explicit-and-eight)。DFT启动DOS目录前缀与通用搜索支持第八十次尝试，WD1EL为Block Read记忆名、POWER3恢复有*.PCB与搜索成功守卫、命令行随后处理，见[DFT工作名／CLI](pt-dft-load-static.md#working-name-and-cli)；143行槽不等143独立字段，完整数值消费者/畸形输入和实际生效仍缺。parser／setter／autoexec阶段9ed64b392214c0e1ccf6cfd5eaf1b827d1bc212d已由d38b协调读全文并独立父审，结论见[配置行写值与文本追加](legacy-dosbox-configuration.md#fixed-config-parser-setter)：F仅为已打开登记、共同mask6读终止返回1不区分EOF与同掩码读错误；转换false不写与校验拒绝复制回退后false不同，Integer有界模式clamp true，Path／Multival另有限定，同对象autoexec文本追加与跨阶段清理分开。父核21源／3107缓存行／58关键点／12虚表组及27连续窗671指令、另核Bool217行；原r2输出671地址只覆57点，a8dfab缺窗导致的原汇总失败保留，不称58点独立r2全过。消费者阶段a9fb526f0ea80b30a16eb4d2536c5a50ce442256已由d3c8读完整增量并独立父审10输入912缓存行／35关键点／13相对目标和10异常表范围，见[初始化消费者与本地守卫](legacy-dosbox-configuration.md#autoexec-initial-consumer)。Section当前文本先临时复制再入条目自有字符串；17f为securemode先保存，17e为noautoexec后读取，门只跳Section内容段，不能扩大为停止对象或所有来源。注册c20000是ret imm16=0，非布尔返回0；abe8f0仅见关闭处理登记，完整调度上游及DOS读取／执行仍缺。后续BOOT上游阶段1e68cfbe75e85781537a9d0add29fa9fafb3b267已父审六来源2273行／32点／11相对目标／3条短叶与8异常表范围，见[BOOT调用与动态槽](legacy-dosbox-configuration.md#autoexec-boot-upstream)：14dfc0按14ddd0哨兵分配1..127并置0预留，14ff20安装到141812970；派发低32位EAX检查与RAX索引严格区分，仅在索引匹配／表未改写前提下连接9e8ce0→833ab0。后续条件顺序5988ac8f4a467927fc87a6154c4d9c19ae84b25a已父审389新行／main6779行与550跳转、27点／12相对目标，见[主启动条件顺序](legacy-dosbox-configuration.md#autoexec-main-conditional-order)：普通入口图内836011支配839717、839717支配83bcc6、83bcc6支配83be9f，更宽全部call可返回图亦同。flag0且事件0节点仍在、先前handlers正常返回到该node时，9ebad4同步构造先于该次主桥。E可空，AL1不证明派发，最终解析入口先行不证明快照只来自最后文件；中间配置读改／异常重入／实际槽值和IO仍缺，不扩完整shell或新现场。聚合登记c3f4902d046e80892a75d69383fa56d3358113f8已父审2021行／296引用／44点15目标／5组字面及16异常表范围，见[生成与数据借用](legacy-dosbox-configuration.md#autoexec-generated-vfile-data)：按当前链序复制规范化并逐节点追加CRLF，p+n+3无符号门大于4096拒绝，格式wrapper容量-1及返回未查；移除／登记两次采样门分开。record+10借用全局聚合buffer，size低32存+18，正常返回不证发布成功；后续打开对象2b882b7c27aa4699b426161337a8b87c89366e2e已父审591行／72引用／37叶可达行／2类54有限虚槽／34点7目标与3异常表范围，见[对象指针与长度缓存](legacy-dosbox-configuration.md#autoexec-open-object-data)。成功打开复制record长度到obj+30、指针值到+38，位置+34初0；Read以DWORD余量及WORD请求、Seek按固定DWORD规则，仅用缓存字段不回查record。对象存活／buffer有效／无字段改写时可见新内容旧长度；Close仅AL1不证外层释放。发布门2045699bf0ca5bd856a392473099367162a1914b已父审2838行／601引用／九个8字节MOV写／两类型／25点4目标与9异常表范围，见[Shell对象与后置登记](legacy-dosbox-configuration.md#autoexec-publication-pointer)。144b55578保存DOS_Shell或DOS_ConfigShell对象地址；正常局部建立后abafa0可另调用5379c0登记现buffer，不等重跑聚合。生成时双门若各读0可先聚合不发布，但首次实际门值及所有中间写未知。完成条件收敛15060d092d22853b6949877482ea904cd57170b8已父核13来源／六覆盖行且原标准未改，见[证据链与缺口对照](legacy-dosbox-configuration.md#ex005-evidence-gap-matrix)。优先剩余为实际用户根预读能否影响未显式覆盖普通属性；先只读冻结材料形成最多3候选的见证键矩阵，不以F/R当默认，不制作配置。三候选矩阵4b22153bda663237c033c990ca667c8fe85b8953已父核9历史输入／8有限缓存，见[见证键与能力前置](legacy-dosbox-configuration.md#ex005-witness-matrix)：memsize显式覆盖排除，fulldouble／waitonerror缺具体类型合法域及该键查询，当前无合格键；当时交付无真实目录隔离／API-IO观测已验证回执，停准备。用户本轮续作后，协调定向核两候选具体注册，见[两键类型与初始值](legacy-dosbox-configuration.md#ex005-witness-key-binding)：sdl节fulldouble／waitonerror均为Prop_bool，构造当前／回退初值分别false／true；另从-get指针表项、case24跳表接上规范化两参数的Section查名→Property当前值转文本→输出调用，完整命令CFG／全部参数语法仍未展开；后续[GET影响及最小契约](legacy-config-query-contract.md#query-effects)已核a667c0为SetEnv(shell,CONFIG,当前值文本)，输出和环境结果均未检查，容量失败可在删旧条目后发生。原U*文字恰同初值，不能据相符推用户源曾加载。公开CONFIG针对两键的实际查询及真实目录隔离／阶段IO仍缺，不采用运行键。无命中不当全库无定义或机器无工具，55分钟A/B仅估计，未签候选/GO，不扩全shell；外层生命周期／并发／异常恢复和实际状态仍缺。完整词法／locale／溢出／尾字符／异常流、Double／Hex、Path规范化、Multival一致性及回调效果仍保留。不执行目标或配置变更，不新候选／GO，事项及Task不结。
- 当前读取与组装协作：用户再次授权离线分派，协调Pi `01a1d562-abdc-7041-980c-050cd8cd49f8`沿Run `run_1946e80ba9fe`在`chore/ex005-backend-session-dispatch`登记，证据`.local-analysis/ex005-backend-session-49f8/`。复用ex005-query-effects／ctx_9a40bb02d3a6与ex005-source-observation／ctx_6736dc7cbbba，分别在`feat/ex005-memory-reader`、`feat/ex005-observation-session`独占开发有界RPM适配及状态化v2事件组装。实际follow_up／ready：读取适配Task `task_242e214782a0`／Dispatch `ctx_e34da225b675`，事件组装Task `task_22cc9edd4046`／Dispatch `ctx_70ed4bb6d117`；指定Pi／deng／gpt-6.1-sol／high，两worker本轮实际身份已核为deng／gpt-6.1-sol／high，协调统一验收。只允许注入回调和合成数据，真实WinDLL工厂只编写不调用，不连接进程或控制电脑；若需实际控制先说明并等待用户确认。读取适配已交c5c296b并经协调完整审源和20项父树测试，见[有界读取父验收](legacy-source-memory-reader.md#parent-review)，原导入／索引失败保留，真实工厂未调用。组装worker遭ECONNRESET后沿原Task恢复并交66b40db，协调完整审源及24项回归通过，再增7项实际reader→提取→session→v2互通测试，完整回归151项全过，见[事件组装及联合父验收](legacy-source-observation-session.md#reader-session-integration)。两子Task均完成有界父验收，原失败保留；真实工厂未调用，真实采集与隔离等缺口、EX003／005原完成条件不变。
- 上轮快照绑定协作：用户要求继续派发开发，若需控制电脑先告知；协调Pi `01a1d501-a17d-7611-9f62-3c490fba0174`沿Run `run_1946e80ba9fe`在`chore/ex005-capture-binding-dispatch`登记，证据`.local-analysis/ex005-capture-binding-0174/`。先两独立工作树分别推进Win64纯提取核心与审计schema v2，按[共用字段绑定](legacy-source-capture-binding.md#shell32-capture-binding)接通原缓冲和既有解码组件；Task／Dispatch为审计v2 `task_370a66937002`／`ctx_6736dc7cbbba`、提取核心 `task_0e9c97afe254`／`ctx_9a40bb02d3a6`，均已follow_up／ready，指定Pi／deng／gpt-6.1-sol／high，独占文件，协调验收。仅模拟寄存器／内存回调与合成数据，不操作电脑、不连接真实进程或做现场试验；任何后续桌面控制须先说明并等待用户确认。提取核心已交e230f25，协调完整审源及20项父树合成测试通过，见[模拟提取接口](legacy-source-call-capture.md#interfaces)，无真实后端；审计v2已交7a177bc，协调审源及v1／v2回归54项通过，另新增6项实际提取输出的跨模块测试；完整解码／提取／审计集成回归100项全过，见[离线数据链验收](legacy-source-observation-audit.md#capture-v2-integration)。两子Task均worker_done并完成有界父验收，仍缺真实后端、隔离、Property等运行证据，EX003／005与原完成条件保持。
- 上轮组件协作：用户再次要求并行子agent且由协调验收；协调Pi `01a1d501-a17d-7611-9f62-3c490fba0174`，复用Run `run_1946e80ba9fe`（新建空Run未派发），领取分支`chore/ex005-offline-components-dispatch`，证据`.local-analysis/ex005-offline-0174/`。沿三个已完成子Pi的独立工作树分别开发无PT最小查询消费契约、目录API缓冲离线解码、观测序列及调用配对离线审计；各自独占新工具／测试／报告，具体分支与Dispatch见HANDOFF顶部。全部Pi／deng／gpt-6.1-sol／high，仅标准库和合成fixture；不控制桌面、不运行目标或真实采集／隔离试验，不改旧白名单，不签现场GO。查询消费子Task已交5ca3156，协调完整审源及14项父树测试通过，见[离线消费契约](legacy-config-query-consumer.md#offline-query-consumer)；只提供受限命令数据，不提供实际执行入口。目录API缓冲子Task另交12d7fc4，协调完整审源及20项父树测试通过，见[原快照解码规则](legacy-source-api-buffers.md#result-contract)，不等于真实采集能力。序列审计子Task已交a3e695a，协调完整审源及35项父树测试通过，见[事件格式与检查范围](legacy-source-observation-audit.md#schema-v1)；不证明真实采集完整，v1不含原缓冲／Property，三接口尚未接成运行器。三个子Task均worker_done成功并完成有界父验收；原EX005／003与旧Task不结。
- 上轮协作：用户要求分派互不冲突子agent并由协调验收，Run `run_1946e80ba9fe`；三独立分支`feat/ex005-config-witness`（只读文字对照工具／合成测试）、`research/ex005-query-effects`（GET影响）、`research/ex005-source-observation`（隔离／观测方案），Task／Dispatch分别为`task_7dcacec88e89`／`ctx_b56fa2735e32`、`task_818715fc469d`／`ctx_5e2d356468b7`、`task_c2952287f2e6`／`ctx_755c0c2b2a20`；三实际Pi／独立工作树已登记于HANDOFF并核原模型事件和成功工具回执。每项独占新工具／测试／报告，不共写现有专题及共享入口；全部Pi／deng／gpt-6.1-sol／high，零目标／GUI／桌面操作，不延长旧控制窗口，不另立同义事项。配置工具4b7fdfe已完整父审，19项父树复测及第八两冻结文件三候选原行值／摘要核对通过，见[文字见证工具与限制](legacy-config-witness-tool.md#ex005-text-witness-tool)；完整参考文件53行超扫描规则时唯一比较保持未知，不作为来源归因。另两子题e4c9409／48c4099已完整父审：GET的5784缓存行／1880引用／65点和有限分支表原bytes通过；来源方案18份材料／18条父依赖摘要相符，单键A/B与失败规则可供实现审查。见[查询契约](legacy-config-query-contract.md#query-effects)与[隔离观测前置](legacy-source-observation-plan.md#known-and-missing)，均不代表运行能力通过，EX005整体未结。
- 类型：配置语义。依赖：无，可先独立研究。
- 原文细节：[legacy-dosbox-configuration.md：细节1](legacy-dosbox-configuration.md#explore-ex-005)；[initial-assessment.md：细节2](initial-assessment.md#explore-ex-005)；[native-created-retry.md：细节3](native-created-retry.md#explore-ex-005)；[legacy-dosbox-configuration.md：细节4](legacy-dosbox-configuration.md#effective-state-attempt)；[legacy-dosbox-configuration.md：细节5](legacy-dosbox-configuration.md#named-status-plan)；[legacy-dosbox-configuration.md：细节6](legacy-dosbox-configuration.md#seventh-status-budget-stop)；[legacy-dosbox-configuration.md：细节7](legacy-dosbox-configuration.md#eighth-status-conclusion)；[legacy-dosbox-configuration.md：细节8](legacy-dosbox-configuration.md#remaining-configuration-plan)；[legacy-dosbox-configuration.md：细节9](legacy-dosbox-configuration.md#fixed-config-path-static)；[legacy-readonly-open-static.md：条件机制及未知](legacy-readonly-open-static.md#conclusion-and-limits)；[dosbox-default-roots-static.md：阶段与候选](dosbox-default-roots-static.md#final-explicit-and-eight)；[pt-dft-load-static.md：工作名与命令行](pt-dft-load-static.md#working-name-and-cli)；[legacy-dosbox-configuration.md：parser与setter](legacy-dosbox-configuration.md#fixed-config-parser-setter)；[legacy-dosbox-configuration.md：初始化消费者](legacy-dosbox-configuration.md#autoexec-initial-consumer)；[legacy-dosbox-configuration.md：BOOT上游](legacy-dosbox-configuration.md#autoexec-boot-upstream)；[legacy-dosbox-configuration.md：普通启动条件顺序](legacy-dosbox-configuration.md#autoexec-main-conditional-order)；[legacy-dosbox-configuration.md：聚合与登记](legacy-dosbox-configuration.md#autoexec-generated-vfile-data)；[legacy-dosbox-configuration.md：打开对象](legacy-dosbox-configuration.md#autoexec-open-object-data)；[legacy-dosbox-configuration.md：发布门指针](legacy-dosbox-configuration.md#autoexec-publication-pointer)；[legacy-dosbox-configuration.md：完成条件与精确缺口](legacy-dosbox-configuration.md#ex005-evidence-gap-matrix)；[legacy-dosbox-configuration.md：见证键矩阵](legacy-dosbox-configuration.md#ex005-witness-matrix)；[legacy-dosbox-configuration.md：两键具体类型及初值](legacy-dosbox-configuration.md#ex005-witness-key-binding)；[legacy-config-witness-tool.md：保守文字核查工具](legacy-config-witness-tool.md#ex005-text-witness-tool)；[legacy-config-query-contract.md：GET影响与查询契约](legacy-config-query-contract.md#query-effects)；[legacy-source-observation-plan.md：隔离与观测前置](legacy-source-observation-plan.md#known-and-missing)；[legacy-config-query-consumer.md：无PT离线命令消费](legacy-config-query-consumer.md#offline-query-consumer)；[legacy-source-api-buffers.md：目录返回原快照解码](legacy-source-api-buffers.md#result-contract)；[legacy-source-observation-audit.md：单运行事件格式及配对](legacy-source-observation-audit.md#schema-v1)；[legacy-source-capture-binding.md：Shell32快照与v2共用字段](legacy-source-capture-binding.md#shell32-capture-binding)；[legacy-source-call-capture.md：纯提取接口与返回匹配](legacy-source-call-capture.md#interfaces)；[legacy-source-observation-audit.md：提取与v2离线互通](legacy-source-observation-audit.md#capture-v2-integration)；[legacy-source-memory-reader.md：有界读取与拒绝边界](legacy-source-memory-reader.md#parent-review)；[legacy-source-observation-session.md：状态组装与读取互通](legacy-source-observation-session.md#reader-session-integration)。
- 已知：旧C21／A240不能代新槽。第八实际CONFIG／AXTYPE与early显式conf日志保持已见范围，Status新guest直接显示SYN1.PCB，Arcs／Components／Fills／Holes／Pads／Strings／Vias各0、Tracks5，Current Path C:\PT；原runtime／input摘要与日志打开记录对应，DFT不存在但保留尝试记录。来源完整性和多conf覆盖、默认搜索API与历史只读挂载成因仍未知，不能据用户配置U已冻结推为已加载或未加载；[固定状态与范围](legacy-dosbox-configuration.md#eighth-status-conclusion)及[剩余离线方案](legacy-dosbox-configuration.md#remaining-configuration-plan)已沉淀。 固定PE阶段另核正常入口的用户路径预读与最终显式／默认循环为两阶段，SHGetSpecialFolderPathA的0x1c／0x1a及回退链已定位；清两个Section字符串不能当恢复全部Property默认；后续[parser阶段](legacy-dosbox-configuration.md#fixed-config-parser-setter)已核直接写值与autoexec同对象追加，[普通启动连接](legacy-dosbox-configuration.md#autoexec-main-conditional-order)已补有条件上游顺序，特殊输入／回调、异常及其它生命周期、DOS执行和历史实际值仍待证。
- 要回答：固定 DOSBox 版本如何合并配置；DFT 历史路径与命令行如何决定载入文件及默认参数；[已定位的只读打开条件机制](legacy-readonly-open-static.md#pt-probe-chain)在历史那次是否实际成立，仍缺哪些运行状态？
- 完成条件：记录有效配置来源和覆盖规则；对具体新场景用日志、Information／Status 文件名和图元计数共同确认状态，区分静态 DFT 内容与实际生效值。

<a id="ex-006"></a>

### EX-006 KEY 宏、Repeat 与 Un-Delete 的上下文调度

- 状态：受阻；负责人：task_97a62f2a4660 / ctx_54f4486b50d7；分支：research/ex006-command-dispatch；会话／证据：Pi 01a1cb42-030b-7113-982d-8f6a4bd79ba1（deng/gpt-6.1-sol，high，本轮用户授权）；本工作树 `.local-analysis/ex-006/`，身份核验 `identity-verification.json`；静态阶段已沉淀，运行响应超出本轮只读离线范围，剩余条件见下方报告。
- 类型：命令语义。依赖：无，可先独立研究。
- 原文细节：[reverse-architecture.md：细节1](reverse-architecture.md#explore-ex-006)；[legacy-menu-static-validation.md：细节2](legacy-menu-static-validation.md#explore-ex-006)；[legacy-menu-keypath.md：细节3](legacy-menu-keypath.md#explore-ex-006)。
- 已知：MNU／KEY 装载和宏展开已有静态链，默认启用与主循环 Esc 行为已细化；[本轮静态状态模型](legacy-command-dispatch-static.md#remaining-runtime)补足队列满、录制终止／递归截断、Repeat 放置模板及 Un-Delete 类型栈（96 项静态核验通过）。真实宏状态、宿主键码与运行响应仍未联合核定；本轮离线范围不启动原程序，保留本事项。
- 要回答：宏启停、录制、递归限制和上下文如何影响命令？Repeat／Un-Delete 实际重放哪些状态，能否对应新版命令与历史？
- 完成条件：以具体宏或菜单路径交叉验证运行响应及状态条件，沉淀命令调度规则；不重做已确认的 Information／Status 编号。

<a id="ex-008"></a>

### EX-008 既有 FT 第七附加字段的电气与保存语义

- 状态：受阻；负责人：task_d913518e29a3 / ctx_abb7c92f8325；分支：research/ex008-ft-extra；会话／证据：Pi 01a1cb42-06ef-7017-9f48-3ada4f0d4276，deng/gpt-6.1-sol high（本轮用户授权），本工作树 `.local-analysis/ex-008/`；原因：读写及局部路由语义已恢复，尚缺完整电气消费者证据，见[剩余问题](ft-extra-static-semantics.md#remaining)。
- 类型：格式语义。依赖：无，可先独立研究。
- 原文细节：[topics/board.md：细节1](topics/board.md#explore-ex-008)；[copper-analysis.md：细节2](copper-analysis.md#explore-ex-008)。
- 已知：六／七字段均可读取并保留原值；[独立静态阶段收获](ft-extra-static-semantics.md#load-save)确认固定原程序缺失→0、仅整数1→对象标志真、保存→显式0／1，并恢复[预布走线平滑消费者](ft-extra-static-semantics.md#consumers)。660A的170条自由FT均extra=1，PLACED的8条均缺失；新增[原生单线样例](native-ft-created-roundtrip.md#native-single-track-result)在顶层12mil场景写出extra=1，但不解释全部电气消费者。完整电气消费者及非规范文本边界仍未知，铜分析继续保守拒绝含extra的铜走线完整覆盖。
- 要回答：extra 的值域、缺省和存在性分别代表什么？对网络、平面、接触与编辑有什么影响，和原程序新建默认值有何关系？
- 完成条件：用原字节、读写调用或最小原软件对照解释已观察值及缺省，明确未覆盖值的拒绝策略；不能只验证新增缺省就宣布全部语义恢复。

<a id="ex-009"></a>

### EX-009 产品移动／删除及新增输出的原软件兼容

- 状态：受阻；负责人：协调／唯一现场Pi；分支：`review-tools-20261210`；会话／证据：Pi `01a25dd9-a6bb-730f-bd0f-97912d8b8790`，实际`cyxbmw/gpt-6.2-sol/high`，Task `task_4d50c79c878b`已交付并父核，`.local-analysis/isolated-acceptance/ex009-created/`。简单CRLF/七字段extra=1/12mil顶底层新增子范围已通过，剩余真实板和其它格式未验，保留整体事项；本地结论未因Git作者缺失而同步共享dev。
- 类型：兼容证据。依赖：[两轮客体捕获结论](native-capture-checkpoint.md#continuous-capture-conclusion)、[EX-005](#ex-005)。
- 原文细节：[pcb-legacy-native-verification.md：细节1](pcb-legacy-native-verification.md#explore-ex-009)；[pcb-mouse-keyboard-verification.md：细节2](pcb-mouse-keyboard-verification.md#explore-ex-009)；[pcb-compat-continuation.md：细节3](pcb-compat-continuation.md#explore-ex-009)；[新合成源输出客体对照](engineering-review.md#native-move-delete-acceptance)。
- 已知：当前DOSBox-X2026.12.01／AUTOTRAX1.57实开SRC/RESULT，Status文件名与6/5走线计数、移动删除几何及退出已核；后续[显式新增结论](pcb-legacy-native-verification.md#created-output-result)实开SINGLE/N/MIXED，1/1/3计数、新顶底层12mil属性及原线保持，父独立字节与原wait核验通过。仅覆盖各自合成样例，不外推真实用户板、其它格式或原生底层新建缺省。
- 要回答：AUTOTRAX 是否实际接受产品输出，并保留工作文件、走线数量、移动／删除／新增几何和全部未改对象？
- 完成条件：在隔离副本对照源／输出的文件名、计数、指定几何、未改对象及正常退出。简单新增已采用[原生单线基准](native-ft-created-roundtrip.md#native-single-track-result)并取得产品输出原软件重开证据；其余宣称支持的格式/真实样例须另证或给出有证拒绝边界，Qt 自重开不能替代目标验证。

<a id="ex-010"></a>

### EX-010 含 NETDEF 时新增图元的合法布局与网络关系

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：格式语义。依赖：[原生单线结论](native-ft-created-roundtrip.md#native-single-track-result)、[EX-021](#ex-021)。
- 原文细节：[track-insertion-plan.md：细节1](track-insertion-plan.md#explore-ex-010)；[pcb-layout-analysis.md：细节2](pcb-layout-analysis.md#explore-ex-010)。
- 已知：解析器能识别尾部及交错 NETDEF；有新增时两种布局都拒绝，候选偏移不是原软件兼容证明。
- 要回答：尾部 NETDEF 前插入 FT 是否被原软件接受？交错布局、记录顺序、节点／附加元数据和新增几何的网络归属有哪些约束？
- 完成条件：分别核定尾部和交错输入，保留网络原字节及语义，给出可支持布局或有证据的拒绝边界；不能用无 NETDEF 单线样例解锁。

<a id="ex-011"></a>

### EX-011 PCB 历史变体与焊盘、坐标、图层的精确几何

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：格式语义。依赖：无，可先独立研究。
- 原文细节：[pcb-readonly.md：细节1](pcb-readonly.md#explore-ex-011)；[topics/board.md：细节2](topics/board.md#explore-ex-011)；[selection-inspector.md：细节3](selection-inspector.md#explore-ex-011)。
- 已知：当前严格支持有限记录和形状；八角／圆角焊盘近似，5／6 靶标等拒绝；保护上限不是原格式上限。
- 要回答：尚未覆盖的记录、层号、精度、坐标范围、旋转／镜像和焊盘形状有哪些真实变体？预览、命中、孔洞与原输出边界如何统一？
- 完成条件：按单图元样例归档字段与几何证据，逐项给出精确公式、支持范围及拒绝样例，不将文本可读或相似预览当兼容完成。

<a id="ex-012"></a>

### EX-012 PCB／LIB／NET 旧代码页与非 ASCII 名称

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：编码语义。依赖：无，可先独立研究。
- 原文细节：[netlist-compatibility.md：细节1](netlist-compatibility.md#explore-ex-012)；[library-analysis.md：细节2](library-analysis.md#explore-ex-012)。
- 已知：PCB／LIB 可保留原字节并提示替代显示；NET 电气名称只接受已确认 ASCII；原软件非 ASCII 文件名未验证。
- 要回答：原文件、DOS 显示、元件／引脚名及 Windows 路径各用什么编码？怎样避免替代字符导致名称误匹配或保存损失？
- 完成条件：用来源明确的字节与目标显示／往返确立各格式编码及错误策略，区分文件内容编码与操作系统路径，不静默猜 UTF-8。

<a id="ex-013"></a>

### EX-013 文字实际导入方向、长度截断与保存往返

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：运行语义。依赖：[两轮客体捕获结论](native-capture-checkpoint.md#continuous-capture-conclusion)。
- 原文细节：[legacy-pcb-text-path.md：细节1](legacy-pcb-text-path.md#explore-ex-013)；[legacy-text-copy-verification.md：细节2](legacy-text-copy-verification.md#explore-ex-013)。
- 已知：FS 静态读入上限 80、对象创建上限 32，受控复制已证；DS:d59a 条件映射和方向 32／48 的实际接受未证。
- 要回答：实际导入时坐标／方向变换全局值是什么？33–80 字符是否截到 32；驱动就绪的层校验、方向组合和保存后的字段如何变化？
- 完成条件：对真实载入、属性和保存重开联合核验，记录导入状态、对象字段及长度／方向边界；函数实验不升级为完整运行已过。

<a id="ex-014"></a>

### EX-014 非对称字形、高度量化、字距与旋转镜像

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：运行语义。依赖：[EX-013](#ex-013)。
- 原文细节：[legacy-text-screen-next.md：细节1](legacy-text-screen-next.md#explore-ex-014)；[legacy-text-screen-retry.md：细节2](legacy-text-screen-retry.md#explore-ex-014)；[legacy-text-boundary-verification.md：细节3](legacy-text-boundary-verification.md#explore-ex-014)。
- 已知：解释器机器码矩阵、边界计算与 A240 有限尺标已证；F、251／252、AA／A A 和完整方向矩阵未做实际联合对照。
- 要回答：真实字符笔画端点、字距、空白、负向边界、高度整除和多种镜像是否与静态工具一致？
- 完成条件：以独立尺标、无遮挡客体图和明确文件／对象状态比对代表性变体，说明残差与适用条件，不重复已过函数矩阵代替运行。

<a id="ex-015"></a>

### EX-015 真实缩放、简化字形分派、字体指针与 VGA 像素

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：绘图语义。依赖：[两轮客体捕获结论](native-capture-checkpoint.md#continuous-capture-conclusion)。
- 原文细节：[legacy-text-screen-next.md：细节1](legacy-text-screen-next.md#explore-ex-015)；[legacy-text-screen-acceptance.md：细节2](legacy-text-screen-acceptance.md#explore-ex-015)。
- 已知：Zoom 菜单已出现；尺标可估比例，但没有读取内部缩放、实际字体远指针或完整／简化分派。
- 要回答：运行中采用哪张字形表、缩放和绘图路径？线宽、裁剪、像素取整、端帽及替代显示如何决定实际 VGA 图像？
- 完成条件：关联实际缩放动作、运行状态与原生像素，解释完整／简化条件及误差；像素比例估计不冒称内部变量。

<a id="ex-016"></a>

### EX-016 经验证字形接入渲染、命中与铜层的边界

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：工程设计。依赖：[EX-013](#ex-013)、[EX-014](#ex-014)、[EX-015](#ex-015)。
- 原文细节：[legacy-text.md：细节1](legacy-text.md#explore-ex-016)；[copper-coverage.md：细节2](copper-coverage.md#explore-ex-016)。
- 已知：当前文字仍近似显示／选择，字形未接入铜模型；已有中心线与边界工具不能自动证明实际铜覆盖。
- 要回答：应共享哪些文字几何与变换，怎样处理描边、边界模式、未知字符、缓存、命中及铜覆盖，哪些状态必须继续未知？
- 完成条件：沉淀模型与消费者契约、参考结果和支持／拒绝矩阵；实现如在任务范围内，须分别验证显示、命中和铜分析，不能以一项替另一项。

<a id="ex-017"></a>

### EX-017 LIB 目录残留、未分配、别名与保留标志

- 状态：受阻；负责人：task_b61ab7998498／ctx_897a4a52cf7d；分支：research/ex017-lib-directory；会话／证据：Pi 01a1cb42-0ab9-77f9-a99c-99f1ca944f37（deng/gpt-6.1-sol，high；本轮用户覆盖旧模型限制），本工作树 `.local-analysis/ex-017/`（身份 `identity.json`、目录 `directory-audit.json`、路径 `paths.json`）；原因：静态阶段已有收获，合法别名、非零保留字段及其他版本缺样例／完整路径，未做真实库操作差分。
- 类型：格式语义。依赖：无，可先独立研究。
- 原文细节：[library-analysis.md：细节1](library-analysis.md#explore-ex-017)。
- 已知：四库 318 个有指针条目、474 个 count/start 双 FFFF 槽和 8 个普通名称残留；原查名排除 FFFF，删除只改指针保留名称／计数，新库初始化双 FFFF，新增复用首空槽，改名只写第一记录，压缩按同名去重；见[静态路径与剩余边界](library-directory-state.md#directory-result)。重复指针／未知标志仍拒绝。
- 要回答：剩余为合法别名指针、非零保留字段及其他版本布局，以及中断／失败的目录状态；取得有来源样例后追踪实际消费者，必要时另安排隔离原库增删／复用差分，不按名称或未引用数据猜测恢复。详见[后续证据条件](library-directory-state.md#remaining-directory-unknowns)。
- 完成条件：用原库操作前后差异或可达读写路径恢复目录状态机和布局，明确安全预览／拒绝规则，不按名称恢复失效槽。

<a id="ex-018"></a>

### EX-018 LIB 图元附加标志、电气意义与原软件预览

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：格式语义。依赖：无，可先独立研究。
- 原文细节：[library-analysis.md：细节1](library-analysis.md#explore-ex-018)；[topics/library.md：细节2](topics/library.md#explore-ex-018)。
- 已知：类型 1–8 和续记录已解释有限布局；类型 8 附加位、平面连接与逐项原软件对照未完成。
- 要回答：库图元层／类型标志、孔与焊盘形状、文字方向及平面连接在原软件中实际代表什么，和 PCB 实例有何差异？
- 完成条件：取得可解释的原库选择／预览或导出对照及字段依据，区分结构通过、视觉和电气语义；未知字段继续保留。

<a id="ex-019"></a>

### EX-019 封装放置、替换及板上元件编辑的实例规则

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：工程设计。依赖：[EX-011](#ex-011)、[EX-018](#ex-018)。
- 原文细节：[topics/library.md：细节1](topics/library.md#explore-ex-019)。
- 已知：库定义和 PCB 实例不能按同名直接覆盖；PCB 内图元是绝对板坐标，主板和库画布隔离。
- 要回答：库局部坐标怎样变换为实例；替换如何保留标号／引脚／已改焊盘；元件移动旋转如何维护身份、网络、历史和原字节？
- 完成条件：给出放置／替换／元件编辑的最小领域契约、冲突与取消规则及可验证样例；只读浏览不能算放置实现。

<a id="ex-020"></a>

### EX-020 LIB 写入、合并和压缩的格式及保留规则

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：工程设计。依赖：[EX-017](#ex-017)、[EX-018](#ex-018)。
- 原文细节：[topics/library.md：细节1](topics/library.md#explore-ex-020)。
- 已知：目前库只读，未引用数据、名称残留、目录和原快照不改写。
- 要回答：增删条目、同名冲突、指针重排、压缩和合并怎样保留未知字段及历史状态；原程序如何重开并解释新库？
- 完成条件：明确新文件写出与原件保护策略、目录／数据不变量、失败语义和原软件往返判据；尚未实现的操作继续标未实现。

<a id="ex-021"></a>

### EX-021 真实 NETDEF、元数据和其他网表语法

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：格式语义。依赖：无，可先独立研究。
- 原文细节：[netlist-compatibility.md：细节1](netlist-compatibility.md#explore-ex-021)；[topics/connectivity.md：细节2](topics/connectivity.md#explore-ex-021)。
- 已知：NETDEF 当前主要依公开结构与合成测试；非嵌套元数据原样保留，不据未知字段推电气属性。
- 要回答：真实原软件生成的 NETDEF 及 NET 变体如何表达节点、元数据、命名和终止边界？与实际引脚／封装声明如何对应？
- 完成条件：取得可追溯真实样例并核定已支持与拒绝语法、元数据意义及映射结果；不能用合成样例证明所有变体。

<a id="ex-022"></a>

### EX-022 铜层、负片平面、孔与镀通的实际连接规则

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：电气语义。依赖：[EX-008](#ex-008)、[EX-018](#ex-018)。
- 原文细节：[copper-analysis.md：细节1](copper-analysis.md#explore-ex-022)；[topics/connectivity.md：细节2](topics/connectivity.md#explore-ex-022)。
- 已知：当前模型是分层几何，贯穿孔按理想镀通假设；9／10 平面、部分 13 层几何、零孔多层焊盘仍不完整。
- 要回答：层号、负片平面、热焊盘、孔环、平面标志及多层对象实际如何导通或隔离？理想镀通假设适用于哪些输入？
- 完成条件：建立来自单图元及网络对照的层／孔／平面规则矩阵，给出覆盖与未知条件；不从图像接触直接推实际电气导通。

<a id="ex-023"></a>

### EX-023 圆弧、端帽和近似包络边界的原规则

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：几何语义。依赖：[EX-011](#ex-011)。
- 原文细节：[copper-arcs.md：细节1](copper-arcs.md#explore-ex-023)；[copper-arcs.md：细节2](copper-arcs.md#explore-ex-023-2)。
- 已知：圆弧象限已有受限内外包络；圆端帽是模型假设，细线大圆弧可能因连续性条件被拒绝。
- 要回答：原 DRC／输出的象限端点、端帽、相切和公差如何定义？当前保护门槛与精确形状之间哪些边界可安全覆盖？
- 完成条件：用独立几何和原软件／输出样例核定代表性边界及公差，记录模型保护条件，不能把内部阈值当原格式尺寸上限。

<a id="ex-024"></a>

### EX-024 跨网候选的地面真值与完整 DRC 规则

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：电气验证。依赖：[EX-008](#ex-008)、[EX-016](#ex-016)、[EX-021](#ex-021)、[EX-022](#ex-022)、[EX-023](#ex-023)。
- 原文细节：[copper-analysis.md：细节1](copper-analysis.md#explore-ex-024)；[topics/connectivity.md：细节2](topics/connectivity.md#explore-ex-024)。
- 已知：真实样例的 21 组跨网接触只是候选，88 网络保持无法确定；完整 DRC 尚未实现。
- 要回答：候选到底是短路、合法连接还是模型／映射差异？完整 DRC 需要哪些电气、间距、层、孔和制造规则及参考结果？
- 完成条件：人工／原软件对照建立候选解释和最小规则集、参考用例与未知传播；将完整性、资源限制和 DRC 通过分开，不能凭 CLI 0 放行。

<a id="ex-025"></a>

### EX-025 交互与自动布线的约束及网络状态机

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：工程设计。依赖：[EX-019](#ex-019)、[EX-024](#ex-024)、[EX-028](#ex-028)。
- 原文细节：[free-track-creation-design.md：细节1](free-track-creation-design.md#explore-ex-025)。
- 已知：内部单段自由 FT 放置存在；折线连续布线、自动避障和网络归属不在首版范围。
- 要回答：原软件走线／自动布线如何处理网格、层切换、过孔、网络、避障、回退、取消和失败；新版最小可验证范围是什么？
- 完成条件：沉淀具体命令与工具状态、几何／电气约束及参考用例，再确定实现边界；不能把可新增一段自由线当布线完成。

<a id="ex-026"></a>

### EX-026 打印、Gerber、钻孔与配套工具的生产语义

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：输出语义。依赖：[EX-011](#ex-011)、[EX-012](#ex-012)、[EX-016](#ex-016)、[EX-022](#ex-022)。
- 原文细节：[initial-assessment.md：细节1](initial-assessment.md#explore-ex-026)；[initial-assessment.md：细节2](initial-assessment.md#explore-ex-026-2)。
- 已知：打印、Gerber／钻孔、GVIEW 等配套工具具体功能和完整生产输出尚未验证。
- 要回答：各工具处理哪些文件与规则；层、极性、单位、孔表、字体和输出设备参数怎样映射为可制造结果？
- 完成条件：先恢复工具／文件／参数关系和最小输出样例，定义独立查看与几何／孔位比对判据；没有证据不宣称生产可用。

<a id="ex-027"></a>

### EX-027 最大板图、索引、编辑历史与网表映射性能

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：规模验证。依赖：无，可先独立研究。
- 原文细节：[measurement-snap.md：细节1](measurement-snap.md#explore-ex-027)；[netlist-compatibility.md：细节2](netlist-compatibility.md#explore-ex-027)；[basic-editing.md：细节3](basic-editing.md#explore-ex-027)；[topics/interaction.md：细节4](topics/interaction.md#explore-ex-027)；[另存物理空行索引预算](engineering-review.md#blank-line-budget)。
- 已知：已有 12000 候选查询与 200000 走线内存用例，但最大板图真实交互和 UI 线程映射响应性没有基准。2026-12-10 静态审查发现另存对每个物理行存两个 qsizetype 区间，64 MiB 空行输入的区间内容可接近 1 GiB；后续已取得资源红灯并复用严格解析布局修复，同一8MiB样本峰值提交增量约193MiB→8MiB，修复64MiB样本字节相同；详见[父集成](engineering-review.md#cpp-fix-integration)。最大板图实际交互、其他负载和时延仍未闭环。
- 要回答：密集同 X 候选、最大记录、Qt 写时复制、重建索引、NET 映射和铜比较上限下，耗时／峰值内存／界面延迟是多少？
- 完成条件：固定输入和机器条件测量代表性／极端分布，分清算法预算与用户响应，按瓶颈给出是否优化及限额依据。

<a id="ex-028"></a>

### EX-028 编辑网格、吸附、约束与测量精度契约

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：工程设计。依赖：无，可先独立研究。
- 原文细节：[measurement-snap.md：细节1](measurement-snap.md#explore-ex-028)；[free-track-creation-design.md：细节2](free-track-creation-design.md#explore-ex-028)；[navigation-measure.md：细节3](navigation-measure.md#explore-ex-028)。
- 已知：只读端点捕捉使用模型坐标；屏幕自由取点存在像素误差；当前新增不隐含取整或网格吸附。
- 要回答：编辑取点怎样从浮点屏幕位置形成明确整数 mil；网格、端点、角度／轴约束的优先级和误差如何告知用户？多段测量、尺寸标注与制造测量应采用哪些模型及精度判据？
- 完成条件：写明取点来源、取整／冲突／取消规则及单位误差判据，用边界样例验证；不能直接将测量浮点坐标送 writer。

<a id="ex-029"></a>

### EX-029 正式新增默认策略、统一入口与真实交互验收

- 状态：受阻；负责人：协调／同一现场Pi；分支：现场`review-tools-20261210`、协调`feat/ex029-visible-reason`；会话／证据：Pi `01a25dd9-a6bb-730f-bd0f-97912d8b8790`，Task `task_b776c84e6fa3`／Dispatch `ctx_67cc540caa08`已交付并父核，子`.local-analysis/isolated-acceptance/ex029-input-followup/`及父`ex029-input-followup-parent-check.json`。固定6f2c候选的小写p→t、参数字段真实IME、可见预览取消及成功换板通过；后续画布F3与铜层字段由用户人工确认通过（协调记录分支`docs/ex029-manual-f3`，证据`ex029-manual-f3/user-confirmation.json`）；其它F3上下文、完整中文禁用原因/LIB全入口及加载中重入仍缺，保持开放。旧大写P根因未证，不据小写正例改写历史。用户已授权关闭人工窗口并自主推进，目标原wait0/输入保护核定；上下文Task `task_8708f0e11264/ctx_4cc50cb5d5f3`已父核：四负例菜单键盘路径不显示理由，LIB五键在undo可用状态隔离通过；返回主板再激活及redo可用状态未验。证据`ex029-context-followup/`，固定可见拒绝提示三文件修复已集成父`feat/ex029-visible-reason`，父25/25及依赖核验通过；新父c0d584候选[真实GUI已父核](track-placement-live-verification.md#visible-reason-live-result)：四负例完整可见原因、适用切换/失败保留、LIB redo隔离及返回入口恢复通过（Task `task_b257ebba75dd/ctx_5cbb2fdaa979`）。这些缺口已补齐，其余F3上下文/LIB未测命令及加载中重入保留；不外推旧6f2c的人工F3和保存验收。
- 类型：产品接入。依赖：[原生单线结论](native-ft-created-roundtrip.md#native-single-track-result)、[EX-009](#ex-009)。
- 原文细节：[track-placement-ui.md：细节1](track-placement-ui.md#explore-ex-029)；[track-placement-live-verification.md：细节2](track-placement-live-verification.md#explore-ex-029)；[topics/editing.md：细节3](topics/editing.md#explore-ex-029)；[track-placement-live-verification.md：细节4](track-placement-live-verification.md#explore-ex-029-2)；[parallel-track-native-output.md：细节5](parallel-track-native-output.md#explore-ex-029)。
- 已知：受限策略已接入唯一QAction及普通主窗另存，规范纯FT/CRLF/七字段extra1板可新增12mil顶/底层。固定6f2c候选[正式菜单、Windows另存及双重重开](track-placement-live-verification.md#restricted-product-live-result)父核通过；底层默认writer仍拒绝Created。后续[输入与预览补验](track-placement-live-verification.md#input-followup-result)已覆盖小写p→t、参数字段真实IME及可见预览/成功换板；[人工F3](track-placement-live-verification.md#manual-f3-result)覆盖画布及铜层字段；其它上下文不能由offscreen或菜单正例替代，跨条件缺省与其它格式不外推。
- 要回答：有证据的默认策略如何接到现有路径；菜单／F3／P→T、文本焦点／IME、隐藏层、取消、历史和原生文件框是否共同成立？
- 完成条件：复用已有模块，明确支持范围后再接唯一能力门；取得正式产品入口和输出重开的真实证据，F3 工具拒绝不当作产品通过。

<a id="ex-030"></a>

### EX-030 载入、确认框与保存的剩余真实重入路径

- 状态：研究中；负责人：协调／Pi 窗口验收操作者；分支：协调 `test/ex030-reentry-contract`、执行 `Kylineyes/ex030-h2-runner-resume`；会话／证据：协调 Pi `01a26eca-9966-75b3-9cf5-46c8d62fcddb`，执行 Pi `01a26eea-61dc-704d-96fd-e4901ab545c3`（`cyxbmw/gpt-6.2-sol/high`）。fix3 已交付，协调修订和 Windows 短进程验证见[运行器复核](parallel-save-hardening-live.md#ex030-h2-offline-review)。[适配器离线预演](parallel-save-hardening-live.md#ex030-h2-transition-review)已结算，[独立 Qt 校准](parallel-save-hardening-live.md#ex030-qt-native-calibration) `task_4a477c97ebe6/ctx_03b39757924f` 的采集器因前景不符停止，零 RPC，随后查到会话 2 断开。子树 `.local-analysis/isolated-acceptance/ex030-qt-calibration/`，协调 `.local-analysis/acceptance-wave/h2-qt-parent-check/result.json`。2026-12-13 [快照时限和独立回执](parallel-save-hardening-live.md#ex030-h2-snapshot-time)离线 53 项通过，协调证据 `.local-analysis/acceptance-wave/h2-bridge-time/`。[重连校准及编码复现](parallel-save-hardening-live.md#ex030-qt-foreground)已结算，子树 `.local-analysis/isolated-acceptance/ex030-qt-calibration-foreground/`，协调 `.local-analysis/acceptance-wave/h2-uia-precheck/`。[两框初始焦点](parallel-save-hardening-live.md#ex030-qt-focus)已核，串行采集超时，子树 `.local-analysis/isolated-acceptance/ex030-qt-calibration-focus/`。[无图并行计时](parallel-save-hardening-live.md#ex030-qt-timing)已结算，子树 `.local-analysis/isolated-acceptance/ex030-qt-calibration-timing/`。移动和放弃整段 521/577 ms 均过期，已停止窗口尝试；预加载仅有无查询对照，真实双路时限、菜单前景和字段切换仍待核。[新候选主窗重入回归](mainwindow-load-lifecycle.md#reentrant-publication)已修复 8 个失败场景，全量 26/26 组通过。Windows QtTest `task_7796bc269a41/ctx_c6efe837adb1` 已派发，现场仅允许[私有设置候选](mainwindow-load-lifecycle.md#reentry-private-settings)，协调证据 `.local-analysis/acceptance-wave/ex030-contract/`。H2 未验，旧可见移动超时与预检拒绝启动仍保留。
- 类型：验证缺口。依赖：无，可先独立研究。
- 原文细节：[parallel-save-hardening-live.md：细节1](parallel-save-hardening-live.md#explore-ex-030)；[pcb-save-as.md：细节2](pcb-save-as.md#explore-ex-030)；[启动 NET 请求归属](engineering-review.md#startup-net-request)；[载入中的编辑提示](engineering-review.md#loading-status-edits)。
- 已知：代次、失败保留和双闸门旧回调已有修复及真实现场；没有重演全部模态重入、同步成功替换与默认拒绝。2026-12-10 静态审查另发现启动 NET 的 SingleShotConnection 未绑定启动 PCB 请求、加载时编辑提示覆盖持续消息两条路径，两条均已取得旧版失败回归并完成离线修复，[组合候选24组通过](engineering-review.md#cpp-fix-integration)，后续[修正版有限GUI/CLI](engineering-review.md#fixed-live-acceptance)与[c0d584 CLI正对照](parallel-save-hardening-live.md#ex030-cli-live-result)通过，但启动作废竞争未命中；运行器修正不代表真实重入通过。不撤销历史G46有限通过，也不以离线结果关闭全部重入路径。
- 要回答：嵌套原生框／放弃确认期间同步替换、旧载入返回或修订变化时，当前实际窗口是否始终保留正确文档、历史、busy 和保存点？
- 完成条件：只补未覆盖的具体触发顺序，核对状态和实际窗口证据；已过路径及其它候选的 Created 通过不重复或交叉冒认。

<a id="ex-031"></a>

### EX-031 900000 mil 极端移动后的可见性与属性

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：验证缺口。依赖：无，可先独立研究。
- 原文细节：[basic-editing-remaining-acceptance.md：细节1](basic-editing-remaining-acceptance.md#explore-ex-031)。
- 已知：10000 mil 的远移、reset、属性和历史已有通过；900000 mil 仅提交成功，reset 后亚像素三次未命中，完整属性未验。
- 要回答：极端坐标下视口适配、选择容差、属性定位和历史保持是否可用；需要怎样的可解释定位方式？
- 完成条件：在明确范围内取得极端对象可见／定位及几何属性和撤销重做证据，区分模型正确与可交互性，不从较小位移外推。

<a id="ex-032"></a>

### EX-032 系统会话结束时未保存文档与后台任务保护

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：平台验证。依赖：无，可先独立研究。
- 原文细节：[basic-editing.md：细节1](basic-editing.md#explore-ex-032)。
- 已知：Qt commitDataRequest 接入及标准关窗测试存在；共享宿主未执行注销／关机。
- 要回答：Windows 注销、关机与无交互会话结束时，dirty、后台读取、确认和取消语义是否与设计一致？
- 完成条件：在独立可控环境验证允许／取消／无交互路径及进程退出，不在共享桌面触发破坏性验证；写明系统限制。

<a id="ex-033"></a>

### EX-033 NET 迟到结果的有效竞争与候选适用范围

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：并发验证。依赖：[EX-035](#ex-035)。
- 原文细节：[async-races-adaptive.md：细节1](async-races-adaptive.md#explore-ex-033)；[async-result-boundaries.md：细节2](async-result-boundaries.md#explore-ex-033)；[作废 NET 回调重建当前界面](engineering-review.md#stale-net-ui)。
- 已知：独立实验正向对照已过；自适应竞争虽实际删除但截图拒绝后 cancel，discard 仅证明中止路径。固定候选仍未完整通过。2026-12-10 静态发现旧 NET 回调虽不 apply，仍 rebuild 当前筛选/选择及铜状态；已用真实线程池闸门复现筛选丢失并最小修复，组合候选通过，见[父集成](engineering-review.md#cpp-fix-integration)；本项要求的真实有效竞争时间线仍待验，此问题不等于已修G25的当前代读取失败，也不证明旧NET覆盖内容。
- 要回答：有效门闩下编辑先发布，随后唯一 release，NET B 旧结果是否按身份／代次丢弃并保留 A；此证据适用于哪个候选？
- 完成条件：取得同应用 worker-entered→gate-ready→document-published→gate-released→worker-returned→callback-discarded 严格时间线及门内／终态真实图；cancel 或事后图不补成通过。

<a id="ex-034"></a>

### EX-034 铜分析迟到结果的有效竞争与覆盖失效

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：并发验证。依赖：[EX-035](#ex-035)。
- 原文细节：[async-races-adaptive.md：细节1](async-races-adaptive.md#explore-ex-034)；[async-gui-recovered-120.md：细节2](async-gui-recovered-120.md#explore-ex-034)。
- 已知：铜正向对照已有；删除后旧铜结果丢弃仅在 aborted 路径观察到，缺有效 release 和门内编辑图。
- 要回答：完整有效竞争中旧板／修订／网表身份结果是否被淘汰，旧铜报告／覆盖诊断是否保持清空？
- 完成条件：独立核定铜工作线程、编辑、有效释放、返回和丢弃的严格时序，结合 dirty／几何／A 来源及最终界面；不由 NET 竞争替铜验收。

<a id="ex-035"></a>

### EX-035 真实 Qt／UIA、冷探针时限与完整客户端链

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：运行兼容。依赖：无，可先独立研究。
- 原文细节：[uia-object-lifecycle-worker.md：细节1](uia-object-lifecycle-worker.md#explore-ex-035)；[async-product-deadlines.md：细节2](async-product-deadlines.md#explore-ex-035)；[async-product-probe-runtime.md：细节3](async-product-probe-runtime.md#explore-ex-035)；[topics/engineering.md：细节4](topics/engineering.md#explore-ex-035)；[async-product-gate-binding.md：细节5](async-product-gate-binding.md#explore-ex-035)；[async-product-drivers.md：细节6](async-product-drivers.md#explore-ex-035)；[async-product-file-dialog.md：细节7](async-product-file-dialog.md#explore-ex-035)。
- 已知：单 UIA 对象严格 COM／原 Popen／原 5 秒限定已过，无 GUI 四身份报告链已过；真实整窗、文件框及完整流程仍 ready_for_live=false。
- 要回答：真实 Qt 控件／owner／焦点／DPI 和默认按钮是否符合严格适配；整窗冷探针及模型读图、编辑、release、失败退出能否满足原预算并完成原创建者见证？
- 完成条件：先做有边界的真实兼容验证再评估竞争准备；保持 5 秒／32 次、20／50／55／60 秒和 600／900 秒原预算，完整审计输入、实际 read、原退出链及失败，不靠加时或降低检查追通过。

<a id="ex-036"></a>

### EX-036 心跳真实滞后、位图上传与诊断开销的因果

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：行为根因。依赖：无，可先独立研究。
- 原文细节：[control-health-validation.md：细节1](control-health-validation.md#explore-ex-036)；[control-upload-offline-analysis.md：细节2](control-upload-offline-analysis.md#explore-ex-036)。
- 已知：原 1 秒阈值下真实 stale／fail-open 已记录；上传累计占时有上下界，不能当 CPU 占比或可节省量。
- 要回答：整轮心跳更新间隔由上传、显示器枚举、消息泵、线程调度及高频日志各贡献多少？哪些截图拒绝与它有直接因果？
- 完成条件：先复用原 trace 离线收敛假设，再按必要最小观测区分原因；不放宽阈值、提前续心跳或关闭指示层掩盖问题。

<a id="ex-037"></a>

### EX-037 不可变图层资源复用的性能与长期稳定性

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：性能验证。依赖：[EX-036](#ex-036)。
- 原文细节：[control-bitmap-surface-live.md：细节1](control-bitmap-surface-live.md#explore-ex-037)；[control-bitmap-surface.md：细节2](control-bitmap-surface.md#explore-ex-037)；[control-diagnostics-tools.md：细节3](control-diagnostics-tools.md#explore-ex-037)。
- 已知：多组单次资源寿命与零账本已有证据；单组 healthy 及 API 次数减少不证明性能倍率、长稳或历史根因修复。
- 要回答：同等负载下资源复用的墙钟、CPU、内存／GDI 常驻成本和长期拒绝率如何；显示器变化、模式切换、线程结束与失败退役是否可靠？
- 完成条件：定义等条件基准及最小寿命／变化／失败场景，分别记录性能、资源和稳定性结论；复用已有单组证据，不重复刷次数。

<a id="ex-038"></a>

### EX-038 持续 user 输入事件与非目标前景的来源边界

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：行为根因。依赖：无，可先独立研究。
- 原文细节：[control-user-timeline.md：细节1](control-user-timeline.md#explore-ex-038)；[basic-editing-remaining-acceptance.md：细节2](basic-editing-remaining-acceptance.md#explore-ex-038)；[desktop-control-recovery.md：细节3](desktop-control-recovery.md#explore-ex-038)；[native-menu-click-audit.md：细节4](native-menu-click-audit.md#foreground-source-boundary)。
- 已知：user 的最近事件续期和曾恢复 ready 已证；injected=false 不标识操作者、设备或来源进程。多个旧文件框／前景异常来源未证；新槽一次稳定前景及真实菜单后验已取得，但不能恢复旧第二槽终端激活者，外部命中预测也不标识真实接收者或激活来源。
- 要回答：在不更改门禁或干扰他人输入的前提下，哪些设备／进程／事件来源可合法只读观测；怎样区分输入续期、目标激活与其它前景变化？旧 VK192 释放事件为何漏失、保持集合与实际键态何时会分离？
- 完成条件：定义必要且最小的来源观测与证据限度，能解释的事件写结论，不能恢复的旧来源明确不可追溯；不凭日志猜用户或要求关闭未知程序。

<a id="ex-039"></a>

### EX-039 创建者见证、短命子进程与间歇失败的可证明范围

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：生命周期语义。依赖：无，可先独立研究。
- 原文细节：[control-supervisor-local-live.md：细节1](control-supervisor-local-live.md#explore-ex-039)；[control-owned-close.md：细节2](control-owned-close.md#explore-ex-039)；[control-next-stage.md：细节3](control-next-stage.md#explore-ex-039)；[control-supervisor-snapshot-journal.md：细节4](control-supervisor-snapshot-journal.md#explore-ex-039)；[control-close-journal-live.md：细节5](control-close-journal-live.md#explore-ex-039)；[native-menu-calibration.md：细节6](native-menu-calibration.md#fifth-interruption-audit)。
- 已知：已有连续启动器和完整单组原退出链；50 ms 枚举不能排除未知短命子进程。旧退出证据缺失不可事后补造，握手权限及 runner 偶发失败未全部定位。第五槽无桌面submit helper的短时创建者只打印PID45260，无FILETIME／原HANDLE及持续原Popen wait，当前枚举未找到也不能补原退出证明；四条正式owner／driver／control／target链wait0不覆盖该助手，本轮只记录此缺口，保持本事项待领取。
- 要回答：未来创建链如何在源头完整见证而不靠枚举补证；握手权限错误、账本写盘和 runner 间歇失败的真实条件是什么？
- 完成条件：区分原创建对象与查询句柄的可证明范围，沉淀可重现原因和必要改进；历史无法恢复的 exit 缺口留在原报告，不声称新通过修复旧失败。

<a id="ex-040"></a>

### EX-040 干净 Windows、平台版本与发行依赖矩阵

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：平台验证。依赖：无，可先独立研究。
- 原文细节：[qt-development.md：细节1](qt-development.md#explore-ex-040)；[releases/v0.11.0-alpha.md：细节2](releases/v0.11.0-alpha.md#explore-ex-040)。
- 已知：Qt／运行库和本机移除 SDK PATH 冒烟存在；已发布只读 alpha 与 dev 编辑能力不同，Win10／干净机器未完整验。
- 要回答：锁定 Qt／MSVC 后哪些 Windows 版本、DPI／IME、原生文件框和运行库部署可支持；发布包实际包含哪些已验能力？
- 完成条件：用可追溯包摘要和独立干净环境验证平台／依赖／入口矩阵，明确支持与不支持；更新环境及发布说明，功能与包版本不混同。

<a id="ex-041"></a>

### EX-041 OVR 可达控制流、间接调用与模块职责

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：静态逻辑。依赖：无，可先独立研究。
- 原文细节：[legacy-overlays.md：细节1](legacy-overlays.md#explore-ex-041)；[legacy-menu-static-validation.md：细节2](legacy-menu-static-validation.md#explore-ex-041)。
- 已知：MZ／TPOV 描述符、入口与远调用候选已有只读映射；字节模式不是可达 CFG，间接调用和完整类型未恢复。
- 要回答：为具体功能所需的候选调用是否可达；常驻／覆盖块／GRAPH.DRV 的调用约定与模块状态如何衔接？工具导出缺锚点如何补齐？
- 完成条件：围绕实际消费者补足指令、重定位、调用约定与可达证据，标明间接路径和未知；不以函数识别数或编译器线索声称恢复源码。

<a id="ex-042"></a>

### EX-042 覆盖保存与扩展写入的身份、原件和冲突策略

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：工程设计。依赖：[EX-009](#ex-009)。
- 原文细节：[pcb-save-as.md：细节1](pcb-save-as.md#explore-ex-042)。
- 已知：目前只另存全新文件，不重绑原输入或清历史；Ctrl+S 覆盖未开放。
- 要回答：若扩展覆盖保存，应如何处理来源重绑、保存点、外部文件变化、失败恢复、备份和原子发布，并保持唯一原件保护？
- 完成条件：先形成可评审的保存语义与失败／冲突模型及验证方案；研究结论可明确继续不支持，不能在缺策略时直接打开覆盖入口。

<a id="ex-043"></a>

### EX-043 走线属性及其它图元编辑的身份与精确写出

- 状态：待领取；负责人：无；分支：无；会话／证据：无。
- 类型：工程设计。依赖：[EX-008](#ex-008)、[EX-011](#ex-011)、[EX-013](#ex-013)。
- 原文细节：[pcb-save-as.md：细节1](pcb-save-as.md#explore-ex-043)。
- 已知：当前仅 Loaded 自由 FT 整体移动／删除及内部 Created；宽、层、extra、其它图元与内嵌网络修改均拒绝。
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

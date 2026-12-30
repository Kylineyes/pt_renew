# 全工程审查与离线验收记录

[工程主题](../../topics/engineering.md) · [资料索引](../../reference-index.md) · [探索待办](../../exploration-backlog.md) · [唯一交接](../../../HANDOFF.md)

本报告记录2026-12-10从首轮工程复核到修复、环境恢复和真实验收的完整边界；实时任务、授权和接续安排仍只在HANDOFF维护。基线为 `7ba93d733a178ff55b4f7b415a0714a3989ca27e`，随后四项C++缺陷的八文件修复和两文件JS修复已集成到独立工作区；版本与正式新增/覆盖保存/DRC能力门不变。

**当次验收：** Qt/MSVC/Python工具链已恢复，组合候选24组自动测试及关键产品GUI流程通过，原软件合成移动/删除的文件名/6→5计数/几何对照通过。原生单线已完成放置、全新N.PCB保存及独立重开，七字段extra=1/CRLF的场景基准已核；原EX-007完成，产品新增输出当时未验，后续结果见[独立重开](../legacy/pcb-legacy-native-verification.md#created-output-result)。全部派发已结算，现场目标正常退出，原失败及必要证据保留。下文环境表中的失败记录是首轮快照，不覆盖后续成功。

详情见[环境验证](../../qt-development.md#msvc-build-verified)、[修复与父集成](#cpp-fix-integration)、[修正版真实窗口](#fixed-live-acceptance)和[原生单线保存重开结论](../legacy/native-ft-created-roundtrip.md#native-single-track-result)。

**阅读后续进度**：下文 P2、P3 的行号和缺陷描述对应修复前的基线，处理结果见[四项修复](#cpp-fix-integration)。启动 NET 的[主窗回归](../../reference/editing/mainwindow-load-lifecycle.md#startup-dock-generation)、[Windows 诊断九帧](parallel-save-hardening-live.md#ex030-cli-tab-layout-live)及[自然加载离屏测量](parallel-save-hardening-live.md#ex030-cli-natural-window)各有独立取样条件。现行范围以[能力概览](../../../PROGRESS.md)为准。

## 结论摘要

| 工程面 | 已有成果 | 本轮结果／剩余卡点 |
| --- | --- | --- |
| 产品 | C++/Qt分层，PCB/LIB/NET查看、测量、有限铜分析，载入自由走线编辑与另存 | 四项代码缺陷先复现后修复，组合24组通过；CLI、NET/LIB保留、8MiB空行板编辑另存重开实测通过。 |
| GUI边界 | 历史C有48项父审，新修正版另有本轮关键流程 | 新版没有全48项矩阵，加载/旧回调实际竞争未命中；旧A/B失败不改写。 |
| 原软件兼容 | SRC/RESULT的客体文件名、6/5计数、几何及正常退出已核 | 合成移动/删除子范围及原生单线保存重开通过；当时未开放正式新增，不能据此推断跨条件默认策略。 |
| 离线工具 | EX-005读取→提取→组装→审计合成链，control/async有界守卫 | JS两项拒绝缺陷修复，17项通过；恢复Python后EX-005 151项与文档检查器4项通过，未无筛选执行全部平台测试。 |
| 工程/发行 | 远端 dev/main/release 可只读核实；0.12 源码已合 main | SSH 主机校验失败未绕过；HTTPS 核定 refs。公开发行只有 0.11；旧 C 包/截图等指定路径缺件。 |

## 基线、范围和证据等级

- 三个独立 Pi 子任务实际均为 `cyxbmw/gpt-6.2-sol`／`high`。协调核了派发回执和本轮会话的模型、强度切换记录；启动默认模型不冒充任务实际模型。
- 审查覆盖 `src/domain`、`src/application`、`src/io`、`src/geometry`、`src/ui`、CLI 入口、构建定义、Python/JS 工具测试、交接、主题、发布矩阵和 41 个未结探索事项。并非对每个测试或原软件格式重新运行验证。
- 初始目录的本地 main 停在 `3e13f69`；协调使用独立分支 `chore/project-review-20261210`，子任务使用各自独立工作树。没有改 main/dev、推送、标签或发行资产。
- `git fetch origin` 的 `Host key verification failed` 保留。随后 `git ls-remote https://github.com/Kylineyes/pt_renew.git ...` 退出 0，实时核定 dev=`7ba93d7`、main=`61bddbd`、release=`79310db`，无 0.12 标签；没有改 SSH 或 TLS 校验、仓库 remote 或凭据。GitHub 公开 releases 接口返回唯一非草稿预发行 0.11；不据匿名接口推断私有草稿。
- 缓存 main/release 的完整树一致；C 候选 `98fa1a0` 与当前 dev 的 `src/`、CMake、C++ 测试和 `InspectPcb.cpp` 无差异。此为源码一致性，不是旧二进制、截图存在性或本轮运行证明。
- 首轮只做离线审查；后续按用户明确授权安装工具链，并在用户确认的隔离环境运行合成产品/原软件验收。原安装、用户板库保持保护；运行和写入均用自建合成文件及独立普通副本。具体现场/控制边界、退出及失败按下节记录，不能引用首轮“零现场”描述覆盖后续事实。

## 历史卡点去重

| 问题 | 已有结论 | 本轮处置 |
| --- | --- | --- |
| G22 非法 LIB 清空预览 | `ed7386b` 成功替换策略；C 的非法、取消、成功替换/关闭场景有证 | 保持已验结论，见[库失败保留](../../reference/board/library-analysis.md#failed-replacement-preserves-preview)。 |
| G25 非法 NET 清空来源/映射 | `743486d` 当前代失败保留；C 外部/内嵌场景有证 | 不与下述作废回调重建问题混同，见[网表失败保留](../../reference/board/netlist-compatibility.md#failed-replacement-preserves-mapping)。 |
| G46 加载提示覆盖、观察器读错属性 | `98fa1a0` 修通用命令提示；StatusBar Name 证加载→Ctrl+W→空板有限序列 | 保留[最终 C 矩阵](../../releases/v0.12.0-alpha-verification.md#parent-final-review)，不外推所有编辑/并发或精确后台时刻。 |
| EX-007/009 原软件保存/重开 | 最新失败是隔离预检失败，不是兼容实验失败；未生成原生新单线样本 | 不重复导航/捕获框架；先准备安全 VM 和固定材料，按两项有界实验推进。 |
| EX-003/005 输入/配置研究 | 有限输入、状态计数、静态配置链及 EX-005 合成接口已有 | 不把 151 项历史合成测试当真实采集；安全 VM 的两项业务不必等待完整配置归因。 |
| 0.12 尚未合 main | 旧 README 陈述已过时 | HTTPS refs 和本地提交谱系支持 main=`61bddbd` 已含 PR #17，0.12 tag/公开发行仍未有；同步入口。 |

<a id="js-file-wait"></a>

## 已修复：单动作文件等待的两项拒绝缺陷

文件：[legacy_file_step.js](../../../tools/legacy_file_step.js)、[合成测试](../../../tests/test_legacy_file_step.js)，约定来源为[纯文件等待脚本](../../../tools/Wait-LegacyFileStep.ps1)。

1. **非 ready 状态提前返回，遗漏退出码/截断核验。** 原 JS 遇 pending/refused 直接返回；新增回归先实测 pending+退出 2 被当可续等。修复先按 ready/pending=0、refused=3、error=2 校验原等待状态，任何不匹配或截断返回 error。覆盖 pending 非零、pending 截断、refused 错码和 refused 截断，保持投递事实，零图输出。
2. **新状态的一致性不等于原身份有效。** 原实现只比较等待回执与重读相等、预期 step、nonce 不重复；两个一致但 Task 错误的状态仍被报 observed。修复读图前重核原 task/dispatch/session、32 位小写十六进制 nonce 且非旧 nonce，拒绝缺失状态。分别测试三个身份字段及非法/缺失 nonce，拒绝时无文本摘要/图片输出。

子树基线 15 项通过；两个新增回归各在旧实现失败，修复后 17 项通过。协调完整审源码/测试、PowerShell 退出协议和两份失败日志，将两文件精确集成；父树 `node tests/test_legacy_file_step.js` 17/17、两项 `node --check` 与 `git diff --check` 均退出 0。测试在 vm 沙箱和内存 Map 模拟 IO，没有调用真实 PowerShell、图像或桌面。两树同测试不累加数量。

没有改变动作白名单、预算、唯一包续等、旧计划的模型字段或现场能力门；旧冻结材料不可覆盖。它不是新模型的现场适配，也未证明真实文件竞争、物理路径归属、原 owner/driver 或原软件兼容。历史[单动作协议](../../research/config/legacy-dosbox-configuration.md#single-step-file-wait)的通过范围保持；本轮 Python/PowerShell 套件未重跑。

## C++ 问题：原始风险与修复边界

下列代码路径和行号记录原基线7ba93d7的发现。后续四项均已复现并离线修复，见[父集成结果](#cpp-fix-integration)；GUI/CLI实际窗口与最大规模交互仍须另验。资源红灯不等于已实际发生OOM或数据丢失。

<a id="blank-line-budget"></a>

### P1：物理空行导致另存行索引放大

`src/io/LegacyPcbReader.cpp:24–47,275` 的 64 MiB 输入限制及非空语法记录计数允许大量空行；`LegacyPcbWriter.cpp:78–86,137,156,192` 对每一物理行保存两个 qsizetype 的区间，普通另存在主线程同步调用。x64 上约 64 MiB 单字节空行可带来接近 1 GiB 的逻辑区间内容，不含容量与其他分配。本轮只算规模，没有生成/运行最大输入。

后续已有[空行索引的资源与字节对照](#cpp-fix-integration)及[大板规模验证结论](editing-stability-windows.md#scale-results)。本次原始建议：先用有界合成板测原字节相同的无修改/移动/删除另存，分阶段量内存/耗时；考虑只为已有 FT 保留所需区间，保持 CRLF/LF、DOS EOF、删线重载身份和严格重解析。不可用只覆盖普通板的测试宣布资源上界已解决。

<a id="stale-net-ui"></a>

### P2：作废 NET 完成回调仍重建当前界面

`src/ui/NetlistBrowser.cpp:60–83,99,132–154`：切板/编辑/移除推进代次并重建；旧 watcher 随后完成虽不 apply，却 `else rebuild()`，清当前筛选、选择/高亮和铜状态。这不是迟到 NET 内容替换，也不是已修 G25 的当前代载入失败。

归入[EX-033](../../exploration-backlog.md#ex-033)。复现：真实线程池闸门阻塞旧 NET→换含 NETDEF 的板→设置非首条筛选/选择→释放旧读取；检查旧回调只解除自身 busy，不重置后继界面。先取得 offscreen 失败/修复，再单独安排有效竞争现场；不要把 cancel 或静态路径当完成原事项。

<a id="startup-net-request"></a>

### P2：启动 NET 未绑定启动板图请求

`src/main.cpp:25–38` 对第一个 `boardLoadFinished` 使用 SingleShotConnection，却没有请求身份；`MainWindow.cpp:488–514` 对作废读任务不发此信号。启动 A+NET、放弃 A、再开 B 时，待处理的启动 NET 可能被 B 的成功事件消费。

归入[EX-030](../../exploration-backlog.md#ex-030)。用合成启动参数和有界阻塞复现该顺序；明确启动 NET 只消费同一请求成功，失败/作废必须解除该计划，下一次板图不继承。产品层/启动逻辑回归与真实 CLI 窗口证据分开记录。

**后续另一触发点：** `879d173` 已将 NET 路径绑定在板图读取回调中，但 `openNetlist` 在发起读取前还会显示并置前网表面板。这两个操作会发出同步通知。使用同批库和合成 A.PCB、B.PCB、A.NET，等面板显示时在 `visibilityChanged` 直接槽中同步换 B 或关闭，均在 A 的完成信号已被抑制时仍读到了 A.NET；正常对照则是 A 和 A.NET 各一个成功信号。这里是**旧 NET 在新板状态下才开始读取**，不是 EX-033 的“已启动的 NET 回调迟到”。[面板显示后的载入代次修复和五行对照](../../reference/editing/mainwindow-load-lifecycle.md#startup-dock-generation)另覆盖重开同一路径、后继探测失败。

<a id="loading-status-edits"></a>

### P3：加载中的编辑覆盖持续提示

`MainWindow.cpp:475` 只保护通用命令消息；`:599–638` 在加载时仍允许旧板移动/删除/历史操作，`publishWorkingDocument()` 用 10 秒编辑提示覆盖加载消息，超时后也不恢复持续提示。原策略允许旧工作副本继续编辑，本轮不改变此策略。

归入[EX-030](../../exploration-backlog.md#ex-030)。在载入闸门未释放时依次移动、删除、撤销/重做，核 StatusBar Name 持续体现加载，任务完成/放弃后再清除。复用现有[状态栏可访问性测试](../../reference/editing/mainwindow-load-lifecycle.md#loading-status-accessibility)，无需为取证给产品加延时。后续开发版另修复了[菜单临时提示与模态框返回覆盖读取错误](../../reference/editing/mainwindow-load-lifecycle.md#loading-menu-status)，不回填旧候选。

<a id="cpp-fix-integration"></a>

## 四项修复及协调集成验收

两路Pi／gpt-6.2-sol high子任务分别交付writer两文件和异步六文件补丁。协调完整审查实现、测试和原失败日志，核补丁SHA及基线，应用后逐文件字节与子树相等。没有修改产品版本、正式新增/覆盖保存/DRC能力门，没有提交或推送；Git作者缺失仍未擅自设置。

| 问题 | 已证失败与最小修复 | 离线通过范围及限制 |
| --- | --- | --- |
| 物理空行索引放大 | 同一8MiB输入的原版峰值提交增量202825728字节，资源预算失败；改为复用严格解析的topLevelRecords，只查实际编辑FT区间，顺序累计删除LF推导后继Loaded身份 | 修复增量8372224字节，同输入/输出摘要不变；64MiB修复样本字节/摘要一致，增量约64MiB，prepare仍约11秒。功能回归覆盖LF/CRLF、空行、DOS EOF、CT、NETDEF、移动及多处删除；最大板图交互另见[分项实测](editing-stability-windows.md#scale-results)。 |
| 作废NET重建UI | 换板/移除两行旧版均将SECOND筛选清空；作废callback只恢复必要busy/按钮，不再rebuild | 原真实线程池闸门用例修后通过，保留筛选/网络与节点选择/详情/状态/高亮信号；不等于完整EX-033真实有效竞争通过。 |
| 启动NET请求归属 | 作废、同路径重开、busy拒绝三行旧版均产生错误NET回执；将netlistPath由获准PCB watcher直接持有，仅同代成功换板后消费 | 成功、读取失败、放弃、同路径、busy五种请求条件通过；main.cpp复用同一接口，不再依赖下一个全局成功信号。真实CLI窗口仍待验。 |
| 编辑覆盖加载提示 | 原版实际移线即覆盖加载消息；publishWorkingDocument在loading时不替换持续提示，完成/作废时清除，取消替换明确提示保留副本 | 移动、删除、撤销/重做及可访问Name通过，成功/失败/取消替换/取消关闭后状态与迟到回调保护通过；不是所有并发与原生辅助技术保证。 |

异步子树最终相邻8组和全量24组通过；writer子树全量24组通过。协调组合后在 **`build/acceptance-fixed`** 单独配置3.24秒、构建50.22秒，串行offscreen CTest **24/24组通过（54.54秒）**。候选EXE SHA为 `d74401f70a403f1cd403dd7e0bf2528df54d2b0e524eac33ff60b4d472db0075`。当前桌面所用旧 `build/release/pt-renew.exe` SHA仍为 `54341506d62f8aec71253ff06c6d3d59446f611a35a7dc93cba1c59efdd0bf0a`，构建前后一致，未覆盖正在受验的候选。

子树与协调重复测试不累加数量。QtTest计数包括初始化/收尾；旧版初次管道未捕获文本、writer探针首次缺/permissive-的失败均保留，后续文件输出证据单独记录。资源指标是进程PeakPagefileUsage增量，包含输出/Qt分配，不冒充净索引字节或GUI峰值。

父证 `.local-analysis/acceptance-wave/integrated-result.json`、`integrated-ctest.log/xml`、`integrated-file-hashes.json`。子补丁SHA分别为 `190d672b80580c3afc403ef47dc0f58eff1dd338cce6816db67aa6b7e574b26c`（异步）和 `ef0a49cfe520604ca380c10adbd04bf238533d861d78370cdafae5149f9efaee`（writer），原资源红绿、QtTest失败和完整日志保留在两子树各任务目录。真实验收沿唯一桌面操作者，原Task正常收尾后才能切新候选，不因离线通过关闭探索事项。

<a id="fixed-live-acceptance"></a>

## 修正版真实窗口：关键流程通过，实际竞争时序未覆盖

在用户明确确认的隔离Windows/RDP会话内，唯一Pi操作者以`cyxbmw/gpt-6.2-sol high`串行验收。受验修正版是`build/acceptance-fixed/pt-renew.exe`，前后SHA均为 `d74401f70a403f1cd403dd7e0bf2528df54d2b0e524eac33ff60b4d472db0075`，不是历史C发行二进制。关键流程如下：

| 流程 | 实际结果与限制 |
| --- | --- |
| PCB+NET命令行启动 | 合成PADDING.PCB和editing.net正常载入，GND两焊盘唯一映射；无效PCB启动失败后手动加载B板，无旧NET来源。放弃读取、busy和同路径的真实竞争未命中，保持offscreen证据范围。 |
| NET/LIB非法替换及取消 | NET保留GN筛选、GND、U1-2选择和映射；LIB保留OWN筛选、OWN_TEST预览及宽12mil走线属性。协调实际看非法后保留关键图。 |
| 大空行板编辑与写出 | 8MiB换行填充板上实际移动底层自由线ΔY=50，删除另一条线，撤销重做，另存全新FIXED.PCB并重开；最终4图元/2走线，选中线(600,150)→(900,150)、宽12/层6/extra42。协调实际看重开属性图，并独立按原字节构造预期输出，逐字节相等。 |
| 加载/旧回调时序 | 未实际命中编辑/关闭发生于加载中或新筛选先于旧NET回调，不据最终状态或GUI普通正例宣布竞争通过。最大64MiB真实交互响应仍未测。 |
| 焦点中断 | 移动确认前Orca返回window_not_focused并确认零输入；用户重连RDP并置前后，重新核原PID/创建时间/模态、新截图和0/50才继续，不重放旧引用。 |

源文件8388814字节/SHA `7bb829861f68a08f7e3c63a86257e01ef491edbf9586dcaa8e092f3c3f9ad12e`；输出8388790字节/SHA `84d5abef0d26ce071109f4231dc58d8efd4fd71da3201394051b5752913d4a79`，严格检查退出0。两产品及四个DOSBox目标原Popen均wait0；各持有者原父wait未采集，不能用后查询PID不存在补齐。协调校验111张截图大小/SHA、82条实际read索引和六目标原创建/退出身份及串行时序，实际看7张关键图，不将111张均称父已读。此为限定关键流程通过，修正版没有完整48项新GUI矩阵。

父回执 `.local-analysis/acceptance-wave/fixed-live-parent-check.json`；子报告在review-tools树 `.local-analysis/isolated-acceptance/fixed/delivery.md`。两份大空行文件已核集合/大小/SHA及ZIP解压字节后归档为 `fixed/padding-board-evidence.zip`（16797字节/SHA `2bcf976f92a4abc51076ede7776dbe3a75a251f3956566d9c4478603e3899bd5`），展开副本已删除。原路径映射见 `fixed/padding-board-archive.json`，旧索引/失败截图保持原样。

<a id="native-move-delete-acceptance"></a>

## 原软件：合成移动/删除的文件名、计数及几何对照通过

本节承接[EX-009](../../exploration-backlog.md#ex-009)的合成移动/删除子范围，新增及其它样本仍待验。

运行环境为DOSBox-X2026.12.01/SHA `6520e5ce96e5e8a553b66d3ecad1ec47092f1b55d14def3a19dc1e9f5759679d`，AUTOTRAX图示1.57、VGA640×480，与历史2026.10.01不同。只挂独立普通运行文件副本及合成板；隔离前提来自用户确认，本轮核配置/挂载/日志/摘要，不补称OS哨兵拒绝实测。

产品旧SHA5434在首轮通过真实移动/删除/另存生成SRC.PCB（212字节，SHA `7957e38cf291761bb3a61a62dab98dd0441ebeb7c7651ed342246d12f51d3b87`）和RESULT.PCB（180字节，SHA `ba5fdec1e678a72eeb3757266e67a66f5fe23878c150e49feacca2d431641ed4`）。独立字节比较只改变横线y1800→2200并删除短竖线，四框线、CRLF/七字段extra0/ENDPCB保留。

AUTOTRAX在独立串行实例打开两板，实际Status分别显示 `SRC.PCB / Tracks 6` 和 `RESULT.PCB / Tracks 5`，其余七类计数均0。两张画布显示四框线位置和右框颜色保持、横线上移、短竖线消失；协调已实际读状态页和画布图。原安装99项与挂载9项前后完全相同，目标原wait0。这满足[EX-009](../../exploration-backlog.md#ex-009)的本轮合成移动/删除子范围，不含新增、真实用户板、全部格式或原软件属性框中的精确参数；该两板也不是修复版新输出，修复版写出由上一节另证。

<a id="native-save-input-block"></a>

## 历史阶段：原软件单线已放置，保存文件名输入受阻

后续已通过[Left/Right重绑后的原生保存与重开](../legacy/native-ft-created-roundtrip.md#native-single-track-result)解除本节阻点；以下保留当时失败事实。

[原单线取证事项](../legacy/native-ft-created-roundtrip.md#native-single-track-result)已实际进入空板Place→Track，Top Layer/T12，起点(1000,1000)→终点(1000,1025)，退出连续画线后仍见红色单线。随后正常File→Save出现 `SAVE PCB FILE NAME`，默认 `EMPTY.PCB`。扫描码N/延长Backspace及Orca字符输入虽获Windows接受，客体文件名仍不变；这不等于文件名已编辑或软件写出失败。

原30分钟阶段及另20分钟有界诊断分开留证。后者核修饰键未按下、前景线程HKL `0x8040804`，宿主菜单有BIOS粘贴路径但剪贴板含无法保证原样恢复的注册格式，因此未使用粘贴。临时Capture keyboard开启后单字符仍无变化，收尾恢复原值；IME=auto设置尝试未改变，取消退出且未保存配置。未绕过前景/权限保护、未改全局设置，也未确认默认名覆盖输入。

`NEWFT.PCB`没有生成，严格原生解析、六/七字段、extra、换行/排序/ENDPCB和原生重开仍未知。目标8772和直接持有者11660均由各原Popen wait0；最外层owner8400原父wait未采集，此缺口保留。协调核49张截图摘要和43条实际读图索引、原安装99项/新挂载7项不变，实际看保存框及诊断后文件名未变图。清理5个空目录、文件删除0字节，约2.19MB必要证据保留。

父证 `.local-analysis/acceptance-wave/native-final-parent-check.json`；子原回执 `native-final/delivery.md`、`exit-audit.json`、图/动作索引和前后清单。此后[命令行现有文件前提](../../research/config/pt-dft-load-static.md#cli-existing-file-required)已核定：默认直接I/O结果路径中，候选先经DOS AH=3Dh打开探测，失败AL=0后跳过读板/工作名赋值；不能用不存在的新板名预填Save。协调核11字节锚、4重定位和3跳转目标，无新增目标或桌面动作，删除临时派生输出9668字节。EX-007保持受阻，不再重复这条已排除的入口，也不通过预造/删改文件冒充原生新建。当前所有子Task已结算，实时状态只见HANDOFF。

<a id="autotype-calibration"></a>

## DOSBox-X 内部输入校准：DOS 提示符通过，保存框缺少可靠触发

延续[原生单线取证](../legacy/native-ft-created-roundtrip.md#native-single-track-result)，本轮固定DOSBox-X2026.12.01（日志commit `9a9f97e`，EXE SHA与上轮一致）真实帮助确认内置`AUTOTYPE`及`bspace`键名。`-w`默认2秒、上限30秒，`-p`默认0.5秒、上限10秒，逗号只增加等待。帮助实例仅挂当轮输出目录，输入实例无宿主挂载、只用内建Z盘，两槽进入SecureMode，未启动AUTOTRAX或开启剪贴板共享/MCP。

唯一序列`AUTOTYPE -w 30 -p 5 a b bspace c d`没有Enter。操作者四张实际读图确认输入行空→ab→a→acd，协调另实际查看ab及acd两原图。宿主键盘调用0，DOS实例8次Orca调用，最终图在目标创建后54.41秒；等待主要为四点观测而设置，不能据此宣称生产验收耗时或提速倍数。实际模型为`cyxbmw/gpt-6.2-sol/high`，Pi会话`01a25dd9-a6bb-730f-bd0f-97912d8b8790`。

同版源码定点核查表明：AUTOTYPE由客体命令启动，宿主线程定时调度，不以文本框状态触发；配置工具Execute now限shell空闲，Quick launch受SecureMode及当前运行程序守卫。未验证普通暂停/关闭能可靠取消所有排队按键。本轮因此没有安排AUTOTRAX长宏，也没有保存框文字变化或原生输出证据。下述补查仍未找到本轮可用的按需触发入口，DOS成功不替代原软件成功。

已通过只读触发核查。固定版mapper可将实际到达SDL的键盘／摇杆事件重绑为单键，但自定义配置没有序列handler；monitor命令表不含键盘输入，固定Visual Studio构建没有编入监听实现的静态证据；BIOS Paste只有读取当前宿主剪贴板的入口，没有任意文本参数，且退格语义不同。上述范围未找到确认保存框后按需发字符的既有接口；不据此声称所有自动输入技术全局不可能。

两槽原Popen及直接持有者均wait0，最外层宿主原父wait未采集。首次坐标关闭拒绝且零输入的回执保持，后续语义关闭及原wait共同证明退出。只读缓存清理删除17个文件2613175字节；此前12空目录及4572字节草稿已另记；未扣新增证据，不宣称全任务净释放。报告位于review-tools树`.local-analysis/isolated-acceptance/autotype-calibration/delivery.md`，固定版本源代码链接、条件和限制见同目录`trigger-audit.md`。下一步需先有新的可观测前景输入方式，再做不确认保存的单字符对照；当前不重开长宏、不再重复无效宿主输入。

### 后续 Mapper 单键实测：DOS 前置未通过

用户授权实际重绑对照后，同一Pi操作者以固定版本进行了两组无宿主挂载DOS测试。当前Orca命名键表支持Insert而无F1–F12，本轮因此选Insert作为特殊键。基线mapper为`key_n "key 17"`及`key_insert "key 73"`；重绑为`key_n "key 17" "key 73"`并清空`key_insert`绑定，未使用覆盖自定义映射的`-defaultmapper`。两日志确认对应mapper加载。

基线的普通字符n、默认Insert，以及重绑组的一次Insert均未产生可见字符；六张实读图中提示符保持空白，重绑动作后约13.5秒仍然如此，协调实际查看延后原图。默认Insert本就不应插入字母，不能作为事件送达的阳性对照。宿主三个输入回执成功只证明工具接收，未直接采集SDL事件，无法区分Windows传递、SDL接收、mapper或来宾消费的具体失效层。上轮AUTOTYPE成功与本轮失败证明有不同的输入路径表现，不足以单独定位根因。因DOS前置未过，未启动AUTOTRAX或尝试保存。

本轮目标及直接持有者四份原wait均为0，外层自身原父wait仍缺。退场时目标PID曾被WMI重用，后按映像/创建时间核实，未操作该进程。原件99项及旧挂载7项摘要一致，清理12空目录和210086字节可重建缓存，未扣新证据不称净释放。报告位于review-tools树`.local-analysis/isolated-acceptance/mapper-comparison/delivery.md`。下一步需定位宿主输入传递或建立独立阳性对照，不重复完整保存业务；EX-007原生输出与重开继续受阻。

### 输入链路定位：Left 重绑已产生 DOS 字符

后续Task `task_6d696e0efc40`在同一固定DOSBox版本使用`-keydbg`，无需独立SDL开发包。自建Win32输入窗确认Orca Unicode n以VK_PACKET、扫描码0并带WM_CHAR到达，Insert为VK_INSERT、扫描码0、扩展位1；这两个接口在DOS对照槽均无对应SDL_KEYDOWN/UP和可见字符，日志未覆盖SDL_TEXTINPUT，故Unicode文本路径具体停点未知。

唯一配置变体把源SDL扫描码73改为80并绑定key_n。Orca `press-key Left`后，固定DOSBox日志直接记录`scancode=0x50 sym=0x40000050 mod=0x0`的down/up，原图由空提示符变为`Z:\\>n`。协调实际读原日志及后图，确认此按需输入路径有效。随版SDL源码有VK_LEFT回退映射而无VK_INSERT回退映射，与独立Win32窗的零扫描码结果相符；但未采样DOSBox的Win32 WndProc，不能把“Left实际采用回退分支”写成直接观测。

此结果解决了前一轮“尚无有效宿主源键”的前置，仍不证明AUTOTRAX保存框消费。三目标及直接持有者报告原wait0，最外层原父wait仍缺；清理四个源码缓存及16空目录共794558字节，未扣新证据。报告和可复用Win32本窗探针源码在review-tools树`.local-analysis/isolated-acceptance/input-path-diagnostic/`。后续只需先在原软件保存框验证一次Left→n，避免重复DOS校准与长宏。

### AUTOTRAX 保存框单字符消费通过

后续Task `task_ad73ced21412`已在AUTOTRAX1.57中证明Left→n路径。先前极简mapper缺少key_down，滚轮虽产生SDL Down却无法导航；保留该失败后，从固定模拟器本身导出完整默认mapper，仅给key_n增加`key 80`并清空key_left，其余导航绑定保持。完整映射加载后进入File→Save，空板无需先放置对象即可打开文件名框。

同一前景实例中，一次Left使`SAVE PCB FILE NAME`由`EMPTY.PCB`变为`N`，首字符替换整个默认名；-keydbg记录唯一一对0x50按下/释放，协调实际读前后原图。该次未确认保存，七项挂载文件集合及摘要完全不变，没有生成PCB。三目标及持有者报告原wait0，外层自身原父wait缺口保持；清理18空目录，删除文件0字节。报告在review-tools树`.local-analysis/isolated-acceptance/native-left-character/delivery.md`。

该证据解除“尚无保存框有效字符输入”的阻点，但不证明完整名称输入或原生写出/重开。后续应复用完整mapper和已证首字符路径，核定短基名的默认扩展名规则或先校准完整新8.3名，再验真实原生保存；当前实时安排见HANDOFF。

<a id="environment"></a>

## 环境与测试覆盖

| 检查 | 实际结果 | 不能据此声称 |
| --- | --- | --- |
| JS 合成 IO | 子树旧基线15；两条先失败；新实现及父树17/17，语法/差异检查0 | 真实桌控/原软件/PowerShell 通过 |
| C++ 配置与测试 | Enter-QtEnv 在 Qt6Config 缺失处退出1；cmake/ctest 不存在，退出127；执行0组 | CTest 失败断言、历史24/24已在本机复现 |
| Python unittest | 无现有解释器，uv offline/no-python-downloads 在解析解释器时退出2；进入测试0项 | 708项跳过/失败或通过 |
| 文档检查器 | 协调同样在解释器解析阶段退出2，未进入脚本 | 全仓待办依赖/双向链接检查通过 |
| 历史链接审计 | 子树8份入口/发布文档374本地链接（296锚）定向检查通过 | 原图仍在或功能复验通过 |
| 集成文档链接 | 协调对本轮新增Markdown内容43个本地链接定向检查，零断链；最终diff检查0 | Python全仓状态/依赖/双向链接规则通过 |
| 远端只读查询 | HTTPS refs/公开 releases 查询退出0，基线一致 | SSH push已恢复、0.12可直接发布 |

66 个 Python 测试模块的静态命名方法数为 708（EX-005 151、async 234、control 132、其它191），只是库存。后续**不得无筛选裸跑全量 discovery**：`test_control_process_supervisor.py`、`test_control_supervisor_runner.py` 含实际进程枚举/句柄；`test_async_product_environment.py`/`test_async_product_runtime.py` 部分用例调用真 Win64 身份；witness/window 部分用例创建真实短命 CLI；runtime-config 有夹具写在任务目录外。按目标授权逐例选白名单，临时目录限定本任务；纯模拟先执行，真实平台用例单列。

已点查但未找到：旧 main-2 的构建/Qt源码/C部署，GUI/原软件工作树的指定原图、前置回执、SYN0/SYN1，固定 DOSBox-X 精确路径。只表示这些位置不可访问，不表示全盘无备份或历史验收无效。不能根据报告重建并冒充原截图或同一 EXE。必要材料应由原持有人定点交付并按已有 SHA 核验，或作为新候选重新冻结、重新验收。

## 历史复核结算与后续证据

1. **开发环境已恢复并验证。** 当次Qt/MSVC/Python工具链及组合候选24组测试通过，使用父`build/acceptance-fixed`；退役子树构建缓存已清理，原测试结果仍在。
2. **修复已集成，继续严格区分证据。** 四项代码缺陷已复现并离线修复，修正版关键GUI流程已验；加载时编辑/关闭、NET作废回调、启动busy/同路径的真实竞争时间线仍未命中，不能用普通正例补成通过。
3. **原生单线已闭环。** [原生保存重开](../legacy/native-ft-created-roundtrip.md#native-single-track-result)现有全新N.PCB、独立实例Status/属性及原始字节证据；后续正式新增范围见[产品策略](../../reference/editing/track-placement-ui.md#restricted-product-candidate)。此前文件名输入失败与两轮DOS阴性对照作为历史保留。
4. **Git与发行。** 当次改动留在独立协调分支；Git作者信息缺失导致提交未完成，未替用户设置身份，也未merge/push。该记录不代表今天的仓库状态，版本进度见[能力概览](../../../PROGRESS.md)；验收包、许可及[干净Windows](../../exploration-backlog.md#ex-040)依旧各自有边界。

原工程复核轮未关闭探索事项；后续输入校准和原生保存重开满足原EX-007完成条件，已移除该开放项。完整配置来源/Property/windir/Host I/O、真实采集器/ABI和退出链、更多格式/NETDEF/字体、完整 DRC/布线/生产输出仍各按既有待办处理，不再扩建重复诊断框架。

## 本机回执定位

协调证据在 `.local-analysis/project-review/`：三个 spec/start 回执、`node-integration.log`、`document-check.log`、`added-links.json`、`remote-refs-https.log`、`releases-https.json`。详细盘点和原失败日志原在三棵评审树各自的 `.local-analysis/project-*-audit/delivery.md` 及同目录材料。`review-core-20261210` 与 `review-history-20261210` 已按原相对路径[归档](../../topics/engineering.md#qa-orca)，`review-tools-20261210` 保持原位；本轮仅把结论及可复现回归入版控，不提交这些本机材料或原软件。历史派发与分支按 Git 追溯。

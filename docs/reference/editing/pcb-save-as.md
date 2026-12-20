# 自由走线编辑与受限另存为

本文说明 dev 源码。main 的 0.13 合并版已开放规范简单板新增，单端编辑、顶底换层、打断走线和框选组移仅限 0.14 开发版；[已发布只读包](../../releases/v0.11.0-alpha.md)没有另存功能。

主窗只允许另存到新文件。无新增段时用默认写出器；有新增段时先检查[受限新增策略](track-placement-ui.md#restricted-product-candidate)，再调用[显式写出路径](track-explicit-output.md)。[单端编辑和换层](#track-endpoint)需要对应的会话快照校验。两条路径都不能覆盖已有文件。

## 用户操作

- 在主画布选择可见自由走线，从移动菜单输入整数 mil 位移，或通过删除菜单／画布 Delete 删除。
- 画布 Ctrl+Z／Ctrl+Y 或编辑菜单撤销／重做；文本框保留自己的编辑行为，元件内部走线及其他图元继续只读。
- 使用“文件 → 另存为新 PCB（保留原件）”或 Ctrl+Shift+S，选择一个尚不存在的 `.pcb` 文件。
- 成功后信息面板显示目标路径、大小及实际写出内容的 SHA-256。工作副本与最近另存内容一致时不显示未保存提示；撤销离开保存点重新变为已修改，重做回保存点恢复干净。
<a id="explore-ex-042"></a>

- 原输入路径与摘要继续作为来源显示。另存为不会重新载入文件或清空历史；后续再另存须选择其他新文件名。Ctrl+S 覆盖保存仍未开放。

[并发新目标语义](#concurrent-new-file-v55)已固定。
- 保存取消、路径错误、已有目标、临时文件发布失败，均保留当前文档、修改标志和撤销重做。关闭有未另存更改的文档时仍提供放弃／取消，默认取消，可取消后先另存为。

外部 NET 仍独立载入，不会被写入 PCB。原本存在的板内 NETDEF 则逐字保留。原件只读不等于“可以把它当作默认覆盖目标”；即使源路径已被其他程序删除，本程序仍拒绝另存到原路径。

## 写出方式与限制

`BoardDocument::sourceBytes`保留载入时的原始字节，并在文档副本间共享。默认 `LegacyPcbWriter::prepare`／`saveAs` 先重新解析原字节并核对来源摘要和结构，再按 `Track::source.line`及对应载入身份识别原记录，拒绝新增、重复、重排或伪造来源、身份的走线。

<a id="explore-ex-043"></a>

[EX-043](../../exploration-backlog.md#ex-043) 的默认写出路径仅接受已有自由走线的整体整数平移或删除；开发版的单端和换层例外见[下节](#track-endpoint)。宽度、第七附加字段、元件内部走线、焊盘、过孔、圆弧、填充、文字、元件与内嵌网表的修改全部拒绝。删除仅移除对应的FT标签行和数值行；移动只替换前四个坐标词中最终数值变化的词，保留未变化的坐标拼写、分隔符、换行和其他字段。其余字节原样复制，包括空白、混合换行、非ASCII原字节、隐藏元件标签、未解释附加信息和尾部DOS EOF；不会从近似显示模型重新生成它们。

<a id="track-endpoint"></a>

### 0.14 开发版：规范简单板的单端编辑与顶底换层

[用户操作](../../usage.md#track-endpoint)仅限通过[受限新增源策略](track-placement-ui.md#restricted-product-candidate)的原始空板和规范纯 FT 板。菜单、Ctrl+E 和 E→T 共用 `edit.track`；快捷键限画布焦点。选中可见自由走线，按原顺序选起点、终点或整段换至另一可见铜层（1 ↔ 6）。确认前复核板图、选择、修订、读取与保存代次。每次只改一端或只换层，按原身份及次序记录一次历史，拒绝不变、非整数、越界或零长结果。不联动相邻记录或添加过孔，不推断电气连接。

Shift 加左键仅在已选走线中判定起拖端：10 个逻辑像素内必须恰有一端。以原线另一端为固定点，画布只绘制临时虚线。松开时重新取点，不用最后一次悬停；位移须达到系统拖动阈值。复用放置取点的原值范围检查、同层端点优先和 25 mil 网格开关，未吸附不取整。确认框锁定所拖端，列出原落点、偏差、取点和最终两端；再次手输不吸附。换选、换板、缩放、失焦、隐藏层、切换吸附或另存都取消拖动。拒绝或取消不增加历史。

`BoardEditSession::trackEdits()` 以弱引用绑定冻结来源和不可变工作快照。默认不带此参数仍拒绝非平移和换层。对于两端位移不同或图层变化的载入 FT，写出时额外核对来源文档、修订、删除前序线后的下标、身份、来源行、层及两端精确坐标。单独换层只替换第 6 词，第 5 词和第 7 词始终保留；与端点修改组合时另补变化的坐标词。追加规划剥离尾部 Created 段后，载入段仍按相同顺序核对；Created 仍走显式编码。冻结字节、未变字段及输出重读保护沿用原路径。[原版简单板属性证据](../../verification/legacy/pcb-legacy-native-verification.md)只支持限定的 12 mil 顶底层样例，不能据此放开改宽。上述修改的原 AUTOTRAX 读回和再保存仍属 [EX-043](../../exploration-backlog.md#ex-043) 未完成条件。

**端点验证。** `d8f7c36a` 普通开发配置 28/28 组（1,481 项），关闭受限编辑对照 28/28 组（1,441 项），含 QtTest 初始化和清理。合成回归覆盖两条同形走线、删除前段导致的下标变化、平移与单端编辑组合、追加段、撤销重做和保存点。缺少声明、过期修订、原文相同但来源对象不同、擅改另一条记录或改宽均不能借单端路径写出。首轮离屏连续快捷键测试未观察到某次参数框，未据此判断产品通过；改为明确检查画布焦点下的快捷键，后续改选／隐藏层由共享 QAction 触发。独立 `pt-renew.exe` 离屏实跑 Ctrl+E 和 E→T、越界／小数／无变化、取消、撤销重做、拒绝已有目标、另存重开。已载入顶层终点改为 `(250,100)`，重开后改起点为 `(-151,31)`，另建底层线并改终点为 `(180,-100)`。三份文件与独立字节模板及 `pt-pcb-check` 一致。证据 `.local-analysis/priority-one/alpha14/` 的 `first-failure.txt`、`final/receipt.json`。不等同桌面外部输入或旧程序实测。

**换层与拖动验证。** `39bf2faa` 普通构建 28/28 组（1,501 项），关闭对照 28/28 组（1,458 项）。[历史](../../../tests/EditingTests.cpp)覆盖同形线、Loaded 和 Created 两个方向换层、撤销重做、保存点及 11 个拒绝对照；[写出](../../../tests/WritingTests.cpp)覆盖第六词单改、旧修订和不匹配快照、前序删除与端点组合。[主窗](../../../tests/ProductTrackCreationTests.cpp)覆盖确认前隐藏目标层、换选、起点和终点拖动、同层端点优先、异层不抢占及上下文失效。

实际 `pt-renew.exe` 离屏操作：顶层 `(-200,0) → (200,0)` 拒绝切到隐藏底层，显示后通过 E→T 换到底层，拒绝覆盖已有目标；另存重开后 Shift 拖动终点，网格将 `(103.00,71.73)` 吸附到 `(100,75)`，取消后再拖动确认，撤销重做并保存重开。另用新板放置底层走线，Ctrl+E 换到顶层。三份文件经独立模板逐字节及 `pt-pcb-check` 摘要核验，输入及哨兵未变。证据 `.local-analysis/priority-one/alpha14b/final/receipt.json` 及五图；面板可滚动，取点框的旧值不是已选图元的坐标证据。未操作可见桌面或启动原版。

**历史样例全文件摘要对照。** `834dc63e` 仅追加 `WritingTests::editedTracksMatchLegacyReadSamples` 三行数据及用例，开发与关闭配置各 28/28 组（分别 1,504、1,461 项）。合成底层线换至顶层并把终点 Y 从 1050 改为 1025，得到 52 字节 SINGLE；另两板分别只将最后一段顶层线换到底层，得到 84 字节 UIBOTH 和 116 字节 MIXED。对 `prepare` 输出字节重新计算 SHA-256，均匹配[旧原版重开的 SINGLE、MIXED](../../verification/legacy/pcb-legacy-native-verification.md#created-output-result)及[UIBOTH](../../verification/product/track-placement-live-verification.md#restricted-product-live-result)。这只复现了三个已知结果，不是本次在原软件中重开、编辑或再保存。

<a id="split-track"></a>

### 0.14 开发版：在原走线上增加一个分点

[打断走线](../../usage.md#split-track)限同一规范简单板策略，同时要有一个新增名额。`move.break` 复用移动菜单的占位，不将菜单名解释为已还原旧程序行为。若原线为 A→B，取 `g = gcd(|Bx−Ax|, |By−Ay|)`，`g < 2` 时无内部整数点，否则用 `A + floor(g/2) × ((B−A)/g)` 提示一个合法分点。对手输 P 先核有限整数和范围，再以 64 位整数验证 `(P−A) × (B−P) = 0` 且 `(P−A) · (B−P) > 0`。不因屏幕上足够接近就自动折线、吸附或投影。

`BoardEditSession::splitTrack` 在同一快照中将原记录缩短至 P，沿用其身份和次序；后段 P→B 作为新 Created 追加在全部已有记录之后，沿用线宽和层，不复制原行或附加字段。历史只额外保留新序号，撤销先核对末段身份和全部字段，重做按原前后值和序号恢复，不重新取点。每次提交、撤销或重做只增加一次修订。原段若为 Loaded，仍须通过单端快照校验；追加段按 CRLF 七字段附加值 1 显式编码。两段首尾相接不表示验证了电气连通性。未验原 AUTOTRAX 分段或往返，见 [EX-043](../../exploration-backlog.md#ex-043)。

**分段验证。** `303708f6` 普通开发配置与关闭受限编辑配置均为 28/28 组（分别 1,527 和 1,483 项，含 QtTest 初始化和清理）。[EditingTests](../../../tests/EditingTests.cpp) 在固定起点、两轴增量各 −8 至 8 的 289 个线段上，逐一枚举 289 个候选点，以主轴逐格取点对照 83,521 次内点判定及 289 次推荐点判定；另核坐标差接近两百万、叉积绝对值仅 1、同形记录和 Created 再分段。[写出回归](../../../tests/WritingTests.cpp)覆盖前序删除、换层、已有追加段、缺少会话证明、另存重开与覆盖保护。[主窗回归](../../../tests/ProductTrackCreationTests.cpp)覆盖无整数分点、选择改变、隐藏层、确认期间另存及 199999 条线满板。

第一次实际程序离屏运行在另存后撤销至历史起点时，驱动先要求无可撤销操作，随后又调用要求能撤销的 `REQDIRTY`，退出 81（`alpha14c/run01/events.txt`）。修正驱动后同一 EXE 在 `run02` 通过，最终构建另跑 `final`。Ctrl+B 和 M→B 均进入分段框，非法点不能确认；顶层 `(-200,0) → (200,0)` 在 `(-25,0)` 分段，拒绝覆盖已有目标，另存后撤销至起点显示已修改、不能再撤销、可以重做。此时另存结果与原件逐字节相同。新板放置的底层线在 `(0,0)` 分段，两份分段输出重开均为两条线。三个输出按独立字节模板和 `pt-pcb-check` 验证，见 `.local-analysis/priority-one/alpha14c/final/receipt.json`。不是外部桌面输入或原软件实测。

**实板的线宽与分点样本。** 对[固定摘要的两块板](../../research/legacy/ft-extra-static-semantics.md#scope)分别建立隔离副本，用 `pt-pcb-check --track-limit 1000` 读出全部自由 FT，按原标签行和严格布局字节区间独立比对每个整数词。按上述 `g` 统计，未把元件 CT 算入。原件和副本摘要前后一致，核对后删除副本；统计见 `.local-analysis/priority-one/alpha14c/widths.json`。

| 样本 | 层／字段数 | 线宽（mil） | 自由 FT 数 | 线内有整数点 |
| --- | --- | ---: | ---: | ---: |
| 660A | 1／7，附加值 1 | 12 | 105 | 76 |
| 660A | 1／7，附加值 1 | 14 | 2 | 2 |
| 660A | 1／7，附加值 1 | 20 | 63 | 45 |
| PLACED | 1／6，无附加词 | 12 | 4 | 4 |
| PLACED | 6／6，无附加词 | 12 | 4 | 4 |

这两块板均不是规范纯 FT 板，**没有对它们开放分段或改宽**。14、20 mil 有顶层七字段记录依据；仍需在隔离简单板上分别核对单独替换第 5 词、原软件重开显示和再保存结果，不能从实板中出现过某线宽推导任意输入、其他层或连续宽度范围可写。

**14／20 mil 第五词对照。** [内部显式编码回归](../../../tests/TrackCreatedWritingTests.cpp)从内存空板新增 `(1000,1000) → (1000,1025)` 顶层线，分别与 `PCB FILE 4\r\nFT\r\n1000 1000 1000 1025 W 1 1\r\nENDPCB\r\n` 逐字节比对。相对历史 SINGLE，只有 `W` 从 12 换为 14 或 20。严格读回后，旧单线平移只改两处 Y，保留 W；组移和受限新增仍被拒绝。另以端点修改会话的真实证明伪造 Loaded 线宽，写出拒绝；内部 Created 即使能编码也不能通过产品新增另存策略。这不是在产品里编辑线宽，也不是原软件重开或再保存。

另用独立模板生成三份 52 字节输入，逐一运行 `pt-pcb-check --track-limit 1`，确认唯一 FT 标签第 2 行、记录区间 `[12,44)`、七字段、顶层、附加值 1。`W12.PCB` 的摘要与[历史 SINGLE](../../verification/legacy/pcb-legacy-native-verification.md#created-output-result)相同。`W14.PCB` 相比它只变零基偏移 37，SHA-256 `6be131b8c111f120ca96f231c3370966b49d63daf7c48e72cfab24e57a2807af`；`W20.PCB` 只变偏移 36、37，SHA-256 `1b7f7c354c80c0c75753ce6a855af7a36ff86993df96d0211d5074c6b4bae93a`。保留三份隔离输入及 `.local-analysis/priority-one/alpha14d/width.json`，供原软件独立重开、检查 Width、另名保存和重读比对，不能直接改写这些基准。

<a id="block-move"></a>

**框选与整组平移（0.14 开发版）。** [画布](../../../src/ui/BoardCanvas.cpp)在松开左键时按归一化屏幕矩形检查可见自由走线的两个中心线端点（含边界），不做吸附、舍入或单击距离扩张。反向拖动等效。穿框、隐藏、元件内走线不选；缩放、平移等导致取点变换变化时废弃未完成的矩形。选择和单线选择互斥，显隐变化或换板清除。仅[规范简单板](track-placement-ui.md#restricted-product-candidate)可用；不新增记录，不依赖剩余记录容量。命令通知后及对话框确认前检查原件、工作快照、修订、加载和另存代次及选中集合。

`BoardEditSession::moveTracks` 只接受当前修订的非空、严格递增下标。每轴整数位移在 ±2000000 mil 内，不得同时为零。逐条核对可编辑性、规范来源、线宽、图层和移动后两端的 ±1000000 mil 边界；不调用多次单线提交。`HistoryEntry` 中的 `BlockMove` 记录所选目标的下标、完整原值和公共位移。撤销和重做用同一位移推导终值，核对身份、来源和几何，整组只发布一次修订。失败不截断重做或改动保存点。Loaded 沿用已有逐词平移，Created 沿用显式追加，不改层、线宽、顺序或身份。未选走线不跟随，不保证电气连接，也不代表原版块语义或往返已验证。

**组移验证。** `dc9cfad5` 的开发／关闭配置各 28/28 组，分别 1,554／1,506 项（含 QtTest 初始化与清理）。[主窗回归](../../../tests/ProductTrackCreationTests.cpp)核对穿框排除、隐藏层、反向框选、Esc、缩放、换板、改选、对话框内另存和失效拒绝；199999 条 FT 的板不能新增，但可在编辑会话中整组移动，逐条检查结果后一次撤销。[历史](../../../tests/EditingTests.cpp)和[写出](../../../tests/WritingTests.cpp)另验非连续下标、同形线、最后一个端点越界、分支保存点、前序删除、分段换层后混合身份、重开与覆盖保护。

实际 `pt-renew.exe` 离屏使用 Ctrl+D、Ctrl+Shift+B 和 B→D、B→M。隐藏底层只框到顶层一条，重新显示后选两条。零、小数及越界位移均拒绝，取消不记历史。两线一起右移 25、下移 30，拒绝覆盖既有目标，另存后撤销到起点写出与原输入相同。重开已移板再加一条底层线，三条一起作相同位移，最终三线 Y 分别为 −10、−110、−30。重开自动居中，屏幕位置不能证明位移；坐标以实际字节及 `pt-pcb-check` 为准。首次 EXE 退出 0，外层第三份字节断言失败：模板漏算两条旧线第二次纵移。保留 `alpha14d/run01/` 和失败说明，改用独立逐词计算，原输出、同一程序复测和最终构建三份文件均匹配。回执和五图见 `.local-analysis/priority-one/alpha14d/final/`。不是桌面外部输入或原 AUTOTRAX 测试。

<a id="loaded-ft-contract"></a>

**既有 FT 身份与属性的组合回归（v58）**。[探索 EX-043](../../exploration-backlog.md#ex-043) 的现有契约由 `tests/TrackCreatedWritingTests.cpp` 的三组用例补充。两条 FT 几何和属性相同，第七词分别写成 `42`、`+0042`，仍须按来源行与 Loaded 身份区分。仅交换身份时普通和带新增段的准备均拒绝。只移动第二条再删除第一条，工作副本中第二条仍为 `Loaded(4)`，重开按输出标签行得到 `Loaded(2)`；撤销和重做分别恢复原件与预期结果的全部字节。不能拿重开后的行号追认旧对象。

已有六字段、显式 `+0000` 和 `-0042` 的 FT 平移后仍逐字保留原词及分隔符，显式七字段编码只影响追加段。以可通过的整体平移为对照，再改宽、改层、替换或删除第七字段、给缺省字段补零、让两端位移不同或交换端点，普通及带新增段的准备和另存均拒绝，返回空字节、空摘要、空目标路径，隔离目录不留文件。缺省与显式零不可互换；这些是写出保护，不是电气语义结论。

本机 Release 离屏回归 `pt-track-created-writing-tests` 77 项、`pt-writing-tests` 62 项均通过，无跳过。仅为合成板及本项目重解析，未验证原软件往返，不开放属性编辑或端点拖拽。

<a id="primitive-patch-contract"></a>

### 精确字段补丁与拒写边界（v63）

**可用范围未扩大。** [写出器](../../../src/io/LegacyPcbWriter.cpp)原先在任一轴发生平移时重写四个坐标。横移会把未动的 Y `-0000`、`+0030` 改成 `0`、`30`，纵移会把未动的 X `+0012`、`00020` 改成 `12`、`20`。重解析后的数值相同，无法发现拼写丢失。[实写回归](../../../tests/TrackCreatedWritingTests.cpp)先删除前一条 FT，再作两次平移。修复前横移、纵移两例失败，双轴对照通过；现逐词比较**最终坐标与冻结原值**，即使中间改变后又移回来，也沿用原词。撤销重做、重开后的新行号、显式追加段和 DOS EOF 均有对照。原始失败见 `.local-analysis/priority-one/v63/axis-before.txt`。

**离屏保存对照。** 本机将 `src/main.cpp` 与诊断驱动联编，通过主窗选择走线、平移并另存到新文件，检查撤销离开保存点、重做恢复、重开后清空历史。横移、纵移、双轴分别配六字段、显式 `+0000` 和 `-0042`，9 份文件经独立字节模板和 `pt-pcb-check` 核验，均与预期一致，输入未变。横移截图可读起点 `(−3,0)`、终点 `(5,30)` 及附加值 0；未变化的原词 `-0000`、`+0030` 由文件字节确认，不能只看属性窗。反序填充角点、镜像文字、高位字节及 DOS EOF 也原样保留。回执与截图见 `.local-analysis/priority-one/v63/axis-product.jsonl`、`axis-product.png`。未测 Windows 原生文件框或原软件重开。

**未来编辑的最低要求，不是现有许可。** 身份必须绑定板图会话、原记录种类、标签行与严格解析的原字节区间；元件成员还须绑定父 COMP 和成员记录。屏幕命中下标仅在同一修订有效。预览和拖动先保留旧值，确认前再次核对身份、修订、整数字段和容量；零变化、取消、失效、冲突或不可写都不产生历史。提交记录原值、新值和次序，整笔撤销／重做，不能重新采样屏幕；编辑后清除陈旧铜结论，归属相关字段变化须重建映射。失败不得修改保存点或覆盖旧目标。

| 图元 | 未来最小字段单元 | 当前限制与核对要点 |
| --- | --- | --- |
| FT | 整体平移只补变化的坐标词；单端修改须独立声明端点；宽度、层分别是第 5、6 词 | 0.14 开发版支持[单端数值编辑、拖动和顶底换层](#track-endpoint)及[线内分段](#split-track)，改宽未开放。第 7 词缺省与显式零不同，不补齐、不删除、不从别的线继承。CT 不作自由走线 |
| FP | 中心为词 1、2；宽高、形状、孔径、平面标志、层和下一行名称各自独立 | 不从预览轮廓反推形状，不从替代字符恢复名称；没有层孔和标志依据不允许改动 |
| FV | 中心为词 1、2，外径与孔径为 3、4 | 不增加层号、不假设镀通工艺；几何退化和实际层对未证时不开放 |
| FA | 中心、半径、象限掩码、线宽、层 | 掩码是一个原字段，不把每个可见弧段改写为一条记录，不用拟合圆或端帽回写 |
| FF | 保留原始对角点配对，仅改指定端点对应的词 | `QRectF::normalized()` 会丢失原角点次序，禁止按左上／右下重新编码 |
| FS | 位置、字高、方向与镜像组合词、笔画宽、层和下一行文本 | 不按字体框反算，不把镜像拆成附加词；未明代码页、截断或方向不写 |

上述非 FT 图元全部只读。C 前缀成员及隐藏标签须走整实例契约，不从顶层 COMP 的单一区间伪造子字段边界。任何未解释信息都不能猜值；只有获准且独立的补丁可逐字保留无关字段。所有补丁按原偏移排序并检查范围与重叠，先复核未改区间的字节，再严格重读，并独立推导输出行号和对象次序。后续每种拟开放操作须用隔离副本做单字段、撤销、失败和原软件重开再保存对照，单靠本程序重读不放行。

在可通过的 Y 轴平移上叠加 12 种改动，覆盖焊盘名字、平面标志、孔径、形状、过孔孔径、弧掩码、反序填充、文字镜像与层、元件归属、行号和字节偏移。普通和带新增段的显式另存均拒绝，目标目录无残留。新增写出组 92 项通过，未取得属性编辑或其他图元的原软件往返。

<a id="component-preservation"></a>

### 只读元件的整块保护（v69）

[探索 EX-043](../../exploration-backlog.md#ex-043) 仍缺属性和各图元原软件往返。现在可定位[六行头字段与成员区间](../board/pcb-layout-analysis.md#component-layout)，但所有 COMP 字段和成员仍禁止修改。不能从 `BoardDocument::texts` 重建隐藏标签，也不能从规范矩形、替代字符或近似渲染还原原字节。

[写出器](../../../src/io/LegacyPcbWriter.cpp)在原有身份、语义和重解析校验之外，逐块比较重读结果中的 COMP 与基准原字节，直接比较完整区间，不靠摘要。默认 `prepare` 用冻结原件；`prepareWithCreated` 的基础字节先过默认校验，追加后再与 `plan.baseLayout` 和 `plan.baseBytes` 比较。两个布局分别确定块的位置，允许前面删线或变长的坐标使它整体移动。比对失败不创建目标。没有新增绕过产品策略的入口。

- [写出回归](../../../tests/WritingTests.cpp)先删除元件前一条 FT，再把两个元件间的 FT 横移 100 mil。两块同名、同显但盘名字节和隐藏标签拼写不同，重开后仍逐字吻合。另在工作副本中改动原盘名字节、隐藏几何拼写、原角点顺序、成员归属或来源行、镜像位、放置值，7 例均被已有输入或工作副本保护拒绝；这不是在发布前注入损坏输出的测试。
- [检查器回归](../../../tests/PcbCheckTests.cpp)新增 6 组，基线均缺[元件摘要](../board/pcb-check.md#component-summary)。另用 Python 从字段模板或独立消费的原始行构造摘要，核对两板、96 组显隐／重复与顺序／换行／前置线／空白变体、23 个截断输入以及 3 份另存前后文件，共 127 次 CLI。失败均无局部布局。
- 使用 `src/main.cpp` 和已有离屏驱动，从命令行加载含两个元件、全部六类成员及 DOS EOF 的合成板，选择已有 FT，横移、纵移或双轴移动，实际另存、撤销、重做、重开。按独立模板逐字对照，3 份输出与预期相同，输入不变。横移预览可读 `(-3,0)→(5,30)`、宽 10、附加值 1；元件原字节由文件核对，不用截图替代。材料见 `.local-analysis/priority-one/v69/` 的 `layout.py`、`layout.ps1`、`component-before.txt`、`branch.png` 与 `layout-branch.jsonl`。仅是本产品离屏验证，不是原软件重开或 Windows 外部输入验收。

另以 `block.cpp` 在内存直接调用同一候选的内部 `verifyOutput`，分别替换两种隐藏标签位置、备注及盘名高位字节、填充角点次序、块内空白、COMP 换行、ENDCOMP 缩进、盘宽拼写。9 例均能重读且显示几何比较相同，但新整块核对全部拒绝，返回空字节和空摘要；只在块前插入空行的正对照通过。这不开放内部接口或修改文件。

统一候选 `a52a746a` 重跑 127 次 CLI 和 3 次离屏主入口，`layout-combined.jsonl` 与分支回执 SHA-256 一致，`combined.png` 已核对。CTest 26/26，QtTest 1350 项、Python 31 项，另测打包 23、库目录 6、假接口 14、心跳和上传 22 项，无失败。没有改变产品可写范围。

<a id="free-text-preservation"></a>

### 自由文字的完整记录保护（v71）

[原软件导入与往返](../../exploration-backlog.md#ex-013)未验证。本程序不会按旧创建函数的 32 字节模型裁剪原正文。默认写出和显式新增的 `verifyOutput` 在既有重解析、记录数、元件与对象校验后，按两次严格布局的 FS 顺序逐条比较完整三行原字节，不按旧行号硬查，不依赖[只读摘要](../board/pcb-check.md#free-text-summary)。前面删线或移动变长时允许记录偏移改变，文字本身没有新增编辑权限。

- [写出回归](../../../tests/WritingTests.cpp)覆盖所有 8 种已支持方向，删除第一条 FT 并移动第二条，核对 81 字节正文、同显高位字节、混合换行、正文 `ENDPCB` 与 DOS EOF。另在本地联编驱动中直接向内部校验传入 7 份仍可重读且显示几何相同的变体：分别改第一或第二条正文的高位字节、坐标拼写、方向拼写、标签缩进和换行、正文换行、数值行换行。全部命中原字节拒绝，无输出和摘要；只在 FS 外加空行通过。
- 真实 Qt 主入口联编、进程内离屏：每个方向各载入一份独立合成板，检查所选文字的属性和模型，再移动自由 FT、另存、撤销、重做、重开并复查文字和后继 FS。8 份目标与独立原字节模板一致，输入未改。方向 17 的属性可见 90°、镜像、原始 `%1` 和 33 字节末尾 `Z`。两份长空白前缀及 256 字节正文也未被 Qt 裁短。截图验证属性而非精确字形；没有使用桌面输入、原生文件框或原 AUTOTRAX。

基线、驱动及独立对照在 `.local-analysis/priority-one/v71/` 的 `text-before.txt`、`text.cpp`、`text.ps1`、`text.py`、`text-branch.jsonl`、`branch.png`。本轮尺寸限制与方向拒绝仅指 PT Renew，不能从原函数的受控实验推出完整软件行为。

统一候选 `4aa94be4` 复跑 190 次 CLI，`text-combined.jsonl` 与分支回执 SHA-256 一致。确认两版 `src` 相同后复用联编驱动重跑 8 次主窗，核对 `combined.png`。PCB 检查器、普通写出、带新增写出分别通过 37、80、92 项，另核对 15 项 Python 对象复制模型。

输出在写盘前重新解析，逐项与当前工作几何及网表比较；只有一致才允许创建临时文件。坐标继续限制在±1000000 mil整数范围。原读取器未支持的记录依然在载入阶段拒绝，不能通过另存为静默丢弃。

文件在目标同目录的独立临时文件中完整写入并flush，再使用`QTemporaryFile::rename`发布；Qt 6.12该API只有原子改名路径，不采用普通QFile可能存在的复制回退，且拒绝覆盖已有目标。发布失败由临时文件析构清理。目标存在检查用于提前反馈，最终不覆盖保证来自不替换的改名操作；这不等于已验证断电恢复、网络文件系统或所有存储设备的持久性。

目标文件名拒绝冒号，避免NTFS备用数据流；常规Windows设备名也在创建临时文件前拒绝。原路径、已有普通文件或链接不作为写出目标。保存不重新读取或改写原输入，外部程序对原件的变更也不会混入当前已冻结的工作副本。

<a id="concurrent-new-file-v55"></a>

### 并发另存到相同的新目标（v55）

默认能力仍只创建新文件，原输入与已存在目标均拒绝。另存先写目标目录的唯一临时文件，完整刷新后调用不覆盖目标的原子改名作为发布点；若多个写出争用同一名称，至多一个成功，败方不删除也不替换赢家内容。`WritingTests::concurrentSaveAsCannotReplaceWinner` 用 12,000 行合成板和两个线程并发四轮验证：每轮一方成功、最终目标重解析到赢家的预期坐标、原件保持逐字节一致且没有遗留暂存文件。此为进程内同目录对照，不外推到网络文件系统、目录项被外部替换、断电持久性或所有文件系统。

发布成功才移动编辑历史保存点、保存路径及摘要；失败保持修改、撤销历史及原最近保存点。发布成功后目标被第三方删除或变更，当前界面仍显示写出时的保存状态，这是快照写出的定义，不是持续监视磁盘文件。另存默认只创建新文件，原位覆盖、重载来源和覆盖后重绑定均继续关闭。保存语义与并发冲突模型已在[新目标并发发布](#concurrent-new-file-v55)固定。

## 编辑与后台状态

沿用基础编辑候选的不可变工作文档、以一次提交为单位的历史（单线、分段联动后段或整组平移）、修订、选择／测量失效及外部NET重映射。编辑后立即清空旧铜层结论；后台NET／铜回调继续按原代次／身份规则拒绝旧结果。另存本身不改变工作几何、文档身份或修订，只设置历史保存点；新编辑截断重做分支时，位于被截断分支的保存点随之失效。

<a id="explore-ex-030"></a>

文件框运行嵌套事件循环。选择路径前后核对文档、来源、修订、载入代次及保存代次；即使没有编辑，期间成功另存也会使旧选择失效。旧框不得创建目标或覆盖较新的保存记录。后台 PCB 载入期间禁用另存入口。见[主窗重入与保存点回归](mainwindow-load-lifecycle.md#reentrant-publication)。

同样的约束用于打开 PCB：选框返回时若另一请求已接管、工作修订已变化或已成功另存，不再按旧选择发起读取。见[打开框与发布阶段回归](mainwindow-load-lifecycle.md#file-command-publication)。

[探索 EX-030](../../exploration-backlog.md#ex-030)。

<a id="windows-native-save-dispatch"></a>

### Windows 原生另存的事件分派限制

**后续开发版已验证一种原生重入**：在本机产品库主窗的 Windows 原生另存框里同步换板，再接受原建议的全新路径，旧保存被拒绝，换入的板图仍在。见[原生实测与失败保留](#native-save-result)。下述为试验前的接口分析，不代表异步换板或全部系统文件框已通过。

产品 `MainWindow::saveAsDialog` 使用静态 `QFileDialog::getSaveFileName`。Qt 6.12.0 的[该接口文档与实现](https://github.com/qt/qtbase/blob/v6.12.0/src/widgets/dialogs/qfiledialog.cpp#L2439-L2466)明确说明：在 Windows 原生框的阻塞模态循环中不派发 `QTimer`。Windows 平台助手的 [exec](https://github.com/qt/qtbase/blob/v6.12.0/src/plugins/platforms/windows/qwindowsdialoghelpers.cpp#L310-L318) 调用原生对象，[doExec](https://github.com/qt/qtbase/blob/v6.12.0/src/plugins/platforms/windows/qwindowsdialoghelpers.cpp#L902-L916) 等待 `IFileDialog::Show` 返回后再派发接受或拒绝。这个结论仅针对该静态原生路径；不意味着所有 Windows 通知或所有 Qt 回调都被禁止。

`MainWindowReentryTests` 故意使用 Qt 文件框，以 `QTimer` 在选择过程中调用同步／异步换板和另存，并用另一个定时器限制等待。直接去掉 `AA_DontUseNativeDialogs` 会同时失去有保证的触发方式和超时收尾，且原生框没有这些 Qt 子控件。不能据此试跑或把定时器未触发判为产品通过。

原生验收前须另证用户设置和最近文件记录隔离、独立于 Qt 同线程定时器的有界收尾，以及在原生框仍可见且归属测试主窗期间可观测的回调。先用独立空白场景区分选框前、框内和返回后时序，再考虑合成 A／B 的替换；不得用工作线程直接调用 GUI。进程私有 HKCU 的 Qt 文件框验证不证明已隔离 Windows Shell 的所有副作用。此处只核了上游源码和本地调用点，未启动原生框。

**触发候选与收尾要分开。** 独立空白校准器可评估本 GUI 线程的 Win32 [SetTimer 回调](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-settimer)，但必须实际观察到原生框内分派，不能把建立计时器当作触发成功。[WM_TIMER 优先级低](https://learn.microsoft.com/en-us/windows/win32/winmsg/wm-timer)，且 [KillTimer 不清除已入队的消息](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-killtimer)。回调必须核对本次代次、仍在调用内、框归属与截止，只消费一次；返回后迟到不得执行，不能以同一个计时器承诺有界退出。独立创建者仍须有不依赖该 GUI 循环的截止与环境回收保障。

另一个边界是 [IFileDialog::Close](https://learn.microsoft.com/en-us/windows/win32/api/shobjidl_core/nf-shobjidl_core-ifiledialog-close)：持有该接口的自建 COM 试验可在回调中取消，但[产品](../../../src/ui/MainWindow.cpp)调用静态 Qt 接口，只得到返回路径，不持有此对象。取消返回空路径会直接退出，**没有运行非空路径后的代次检查**。即使将来空白框能正常取消，仍须单独验证换板后接受隔离新路径、拒写提示、输出不存在及新板状态。以上均为接口分析，未做原生框实测。

<a id="windows-native-save-history"></a>

### 原生文件框与用户历史的隔离条件

Qt 6.12.0 的 [QWindowsNativeFileDialogBase::setMode](https://github.com/qt/qtbase/blob/v6.12.0/src/plugins/platforms/windows/qwindowsdialoghelpers.cpp#L919-L954) 组装标志并调用 `IFileDialog::SetOptions`。这里的 `DontConfirmOverwrite` 只影响覆盖提示，未设置 [FOS_DONTADDTORECENT](https://learn.microsoft.com/en-us/windows/win32/api/shobjidl_core/ne-shobjidl_core-_fileopendialogoptions)。微软说明，在某些情形下，Shell 会代通用文件框调用 [SHAddToRecentDocs](https://learn.microsoft.com/en-us/windows/win32/api/shlobj_core/nf-shlobj_core-shaddtorecentdocs)，可能更新最近项目，包括用户 Recent 文件夹中的快捷方式。此外，最近目录、框的位置及大小等[持久状态](https://learn.microsoft.com/en-us/windows/win32/api/shobjidl_core/nf-shobjidl_core-ifiledialog-setclientguid)通常与可执行文件名相关。更换程序名或 Client GUID 不等于禁用持久化。

[RegOverridePredefKey](https://learn.microsoft.com/en-us/windows/win32/api/winreg/nf-winreg-regoverridepredefkey) 只影响调用进程。[Qt 测试的私有 HKCU](mainwindow-load-lifecycle.md#reentry-private-settings)不保证 Shell 的跨进程行为或最近项目文件也被重定向。即使产品最终因代次变化拒绝落盘，文件框仍可能已经接受了路径。以上是源码和接口约束，不是对本机用户历史发生变化的实测。

早期复核时 PATH 和 System32 均未找到 `WindowsSandbox.exe` 或 `wsb.exe`，也未取得其它一次性用户配置环境的证明。未启用系统功能、创建账号、修改用户历史或发起原生试跑。应先在可丢弃的独立 Windows 环境核对合成路径、Shell 历史和超时收尾，再验框内换板；不能以临时工作目录或事后删除用户历史代替隔离。

<a id="native-save-result"></a>

### 原生框取消与同步换板后接受建议路径

用户已明确本机就是生产隔离环境。使用现有 Windows 用户，不建账号或虚拟环境，不清用户历史；仍隔离 Qt 设置，使用独立新槽和合成副本。系统 Shell 可能保留近期路径，未声称 HKCU 映射能隔离 Shell。产品范围 `6100ef8`，[探针](../../../tools/PriorityWindows.cpp)使用 Windows 平台和原生对话框；[父进程](../../../tools/priority_windows.py)独立于 GUI 循环，9 秒仍未退出即停止自建目标并保留原等待，12 秒为总截止。只对当前进程 GUI 线程自有、前台、可见、owner 为已禁用主窗且标题匹配的 #32770 操作。原生 SetTimer 回调核输入标记和截止，直接向本框真实按钮发 BM_CLICK 一次；不发全局键鼠。不是外部手动验收。

- v13/windows-cancel：独立取消校准。文件名 Edit 显示 B-edited，原生取消后无路径信号、无警告，B.PCB 仍为修订 2、5 图元 3 走线，焦点回到画布。
- v14/windows-suggested：从合成 B.PCB 打开原生框，在同一框仍可见时用 inspectFile 同步换成 MIXED.PCB，修订 2→3。保留原建议名，确认前输出不存在。QFileDialog::fileSelected 唯一原信号是本槽 B-edited.pcb，随后出现“选择路径期间板图或保存状态已变化，或正在载入，请重新另存为。”关闭警告，焦点回到画布，仍为 MIXED.PCB，修订 3、三图元三走线、未修改、无撤销或重做、无保存点显示、另存可用。未生成新 PCB，输入摘要一致。
- 两个成功目标原等待均 0。协调复核唯一操作者 `01a27d2f-33f5-725b-ab59-ef7c4cd33792`（cyxbmw/gpt-6.2-sol，high）会话实际 read 的本轮八张原图载荷摘要，含失败样本。原生选框本身没有截图，其位置、标题、焦点和路径以自有窗口事件与 Qt 信号为证，控件图只核主窗及警告。没有证明常规保存成功、原生框内异步完成、同板新保存点或真实系统注销。
- 旧失败不改判：v11/windows-blank 按完整扩展名核对隐藏扩展名的控件，未派发，父限时收尾，原等待 1；v12 编译 C2512；v13/windows-shell 创建超 2 秒，原等待 4，未交接；v13/windows-replacement 改框内文本后预期 STALE.PCB，实际信号仍是 B-edited.pcb，原等待 9，不能用警告图补成预期路径成功。v14/offline-a 也曾创建超时。后续独立预检和新许可不复用旧批动作。

原件在 `.local-analysis/priority-one/` 各版本对应新槽；[回放](../../../tools/ex030_provider/test_cli_native_save.py)核五批清单、原等待、输入和路径差异。其余见[探索 EX-030](../../exploration-backlog.md#ex-030)。

## 验证边界

`tests/WritingTests.cpp`覆盖原字节往返、移动与删除后的精确内容、来源及范围伪造、未支持图元修改、保存点分支、原路径／已有目标／NTFS路径拒绝、保存取消、保存失败保留历史，以及真实Qt移动框／文件框／重开流程。300字符目标名用于确定性触发临时文件已写入后的发布失败，并检查临时文件已清理；文件框期间编辑用例核对修订变化不会写出。

产品Debug／Release的全部CTest均为 **12/12组通过**，每配置QtTest310项（含初始化/清理），其中WritingTests **40项**、EditingTests23项。最后完整CTest区间约Release4.70秒、Debug19.61秒，以本机原日志为准；两组Python格式研究测试是CTest独立组，不和历史控制工具全集混算。GUI核验使用Qt Windows平台及链接同一产品UI的独立`pt-writing-tests`驱动，操作真实MainWindow、移动框、Qt文件框和命令；五业务函数（含初始化/清理共7项）一次通过、原进程退出0，四图由指定Pi `deng/gpt-6.1-sol high`实际读取。详见[独立核验报告](../../history/editing/pcb-save-as-verification.md)。该方式不等于直接操作发行EXE，也不证明Windows原生文件框、原AUTOTRAX重开或全部历史格式兼容。

以上为初期移动、删除及保存点测试。新增段的[正式入口双重重开](../../verification/product/track-placement-live-verification.md#restricted-product-live-result)和[显式写出](mainwindow-created-save.md)分别取证，不外推到其他布局或生产输出。完整 NET／铜竞争、900000 mil 极端现场、系统会话结束及原字形运行时边界保留原报告结论。

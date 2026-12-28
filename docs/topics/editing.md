# 编辑、历史与保存

[文档导航](../README.md) · [当前进度](../../PROGRESS.md) · [完整资料索引](../reference-index.md)

## 统一历史事务

0.128 两窗口共用 `EditHistory`，只有校验和回放成功才移动游标。撤销后另做修改会丢弃原分支上的保存点，等深不等于已保存。独立画板保留 256 笔，淘汰最早一步时同步平移或解除保存点；旧板仍用差异操作，保留原有身份和输出约束。每个窗口独立持有历史，修订不会随撤销倒退。

`128a` 双配置各 30/30，包括 257 笔截断、分支、失败及重载。离屏七张图：旧板保存 A/B、撤销分叉 A/C，独立画板由 3400 分叉至 4100 mil，重做回到保存点，两个输出互不混入。独立项目输出在主窗重开核对板框。旧板 A/C 核对保存字节。

## 受保护保存

0.127 [主窗口受保护保存](../usage.md#主窗口受保护保存)与独立画板共用 `OwnedBoardFile`。普通另存成功后记录规范路径、单链接文件身份和完整字节；内部显式编码不授权更新。确认后复核编辑、载入、保存代数与网表，按另存的相同校验准备候选。目标加协作锁、禁止直接写入回退，备份回读后再查冲突、提交和复核。不能排除非协作写入者在最后检查与提交间竞写。

`127a/b` 双配置通过但离屏弹窗返回后主窗未激活，未验证快捷键。`127c` 仅 Qt offscreen 模拟焦点返回，两配置各 30/30，八张图核对 Ctrl+S 取消、备份字节、更新、外改拒绝和重开；模型另测确认中撤销、锁冲突、同内容换文件和重开后无权限。不代表桌面焦点行为。

## 旧板记录增删

0.126 [自动布线](../usage.md#旧板自动布线)复用布局的受检投影，以独立画板多轮搜索处理全部待布连接，包括已有同网信号线端点。仅将新增线孔反平移到旧板，按原 ENDPCB 偏移追加，复查每条线路和孔的几何、层及行属，再对实际重读候选要求默认 DRC 违规和未判定均为零；失败不返回部分结果。`126a` 单层通过，`126b` 增加偏移板框和跨层，两配置各 30/30、十张离屏图。布局后新增两条第三层 20 mil 线，撤销逐字节恢复布局后结果，重做另存重开通过；另一板顶底贴片单层拒绝，双层从 (−500,−500) 经 (1200,−500) 的 50/20 mil 孔到 (1200,500)，仅追加两线一孔。未实测原机。

0.125 [自动布局](../usage.md#旧板自动布局)仅将归零板框、元件和线路投影到独立求解副本；按旧板 COMP 坐标词补丁重读，核对连接对和默认 DRC，差异区间记一笔，后续记录沿用 NET 摘要。`125a/b` 构建分别因几何依赖和表单重载失败，`125c` 占用 N → A 导致双配置铜层测试超时，`125d` 改键后测试通过但按键证据不足。`125e` 双配置各 30/30、十张离屏图：N → A 铜分析、N → P 排件，全锁拒绝，锁 R1 后 R2 移至 (500,350)，半周长估算 5400 → 300 mil；原框与锁定件字节不变，撤销恢复全文件，撤网阻止重做，恢复后另存重开通过。

0.124 [按当前参数放线](../usage.md#旧板按当前参数放线)使用 `BoardEditSession::addBoardTrack`，按单环直线板框和各层外框检查六字段 FT。合格盘孔中心及同层无附加词的自由线共享端点可例外，后者两条离开接点的向量夹角至少 90°。不使用 F3 的七字段编码，也不把几何接触当作已核网属。`124a` 两配置各 30/30、十一张离屏图：隐藏贯穿孔和穿过焊盘被拒，第三层 20 mil 线从 (500,500) 连至 (1500,500)，再续至 (1500,1200)。撤销保留首段，重做与重开保留两段及原始板框、盘孔、混合换行和 DOS 尾。模型另测重合盘孔、禁布区、跨层、回折、过期修订及无板框拒绝。

0.123 [库元件增删](../usage.md#旧板放置与删除库元件)复用引脚锚定和实例编码，按完整 COMP 区间增删。板框原点可负，新增前核验封装外框及各脚，删除逐脚检查隔离。`123a` 两配置各 30/30，含重复位号、负坐标、接线拒绝及删除后的成员索引。十张离屏图中 J1 以 2 脚为锚逆时针转 90°，板边越界拒绝，改到 (500,900) 后 1 脚在 (500,600)，CT 同步旋转。删除还原原板字节，撤销、另存、重开保留完整元件。

0.122 [盘孔放置和删除](../usage.md#旧板盘孔放置与删除)对新增目标或待删除对象检查含宽外框、所有其它层的铜和禁布区及单环板框；不删除已接线、元件内部或非零平面标志的焊盘。`122a` 双配置各 30/30，十二张离屏图，60/51 孔环拒绝，底面矩形 TP1 与过孔净距 9 拒绝、10 接受。两次删除后与原件字节相同，两次撤销后重开保留 120×80 贴片和 60/24 mil 过孔。

0.121 [自由丝印增删](../usage.md#旧板自由丝印增删)只在严格读取的 ENDPCB 边界前追加、按顶层记录区间移除；历史保留差异字节和前后摘要，几何和行号由当前布局重读，原始摘要与计数仍指向冻结输入。保存前再复核两边结构，不向原路径写入。`121a` 适配板图后文字外框改变视图中心，未点中填充。`121b` 主动居中原点后命中正确，两配置各 30/30、十二张离屏图。新增上半弧、矩形和底层镜像文字，删除取消不改文件、确认只少 FF，撤销后与增删前候选一致，保留混合换行和 DOS 尾。模型另测正文恰为 ENDPCB、弧删除与来源保护。

## 主画布走线恢复

0.113 [主画布按数量恢复](../usage.md#主画布恢复删除走线)从当前历史前缀倒序找单线和块删除，遇到已恢复批次时跳过对应记录。按身份将结果归并回工作副本，复用反向块删除回放，候选经写出重读后才提交，不通过图形重合推断身份。`113a` 两配置各 30/30，含同形记录、跨批恢复、新建和载入混排、换层、撤销分支。九张离屏图：删除顶底重合两线后另画一线，默认仅选最近删除的底层线；确认两项后输出顺序为原顶、原底、新增段，取消和撤销分别只保留新增段，重开共三条。

## 主画布重复放置

0.112 [单段走线模板](../usage.md#主画布重复放置走线)在已应用的历史前缀中查最近的单段新增或重复批次，存储操作下标而不重复复制几何。追加前逐份核算整数坐标、总容量和身份余量。`112a` 两配置各 30/30，含分支身份不复用、删除不改模板及重新载入清空。十张离屏图，零偏移及第 100 份越界拒绝，三份副本一次撤销恢复原字节，重做续放后末段 (−200,400) 至 (300,400)，重开共五段。无模板禁用另由驱动断言。

## 旧板自由过孔补丁

0.102 [移动与编辑自由过孔](../usage.md#旧板隔离自由过孔)逐词修改顶层记录 FV，未变词保留原拼写。独立历史验证来源、中心及尺寸，写出复核冻结输入与候选外框隔离。`102a` 两配置各 30/30，含已接线、未知附加字段及邻盘接触拒绝；十张离屏图核对只移动 X、单边孔环 4.5 mil 拒绝、间距 9 拒绝和 10 接受。另存只改目标 X、外径、孔径，保留 Y `000`、邻孔、空白与 DOS 尾，撤销与原件字节相同，重开 (400,0) 100/40 mil。无原机往返结论。

## 旧板隔离自由走线改宽

0.101 [E → W](../usage.md#旧板隔离自由走线改宽)按当前选中 FT 的载入身份、来源、物理顺序和工作修订建立独立历史。逐笔验证原板和候选的外框隔离；复用逐词补丁，但只能更改第五词，无法用普通 `TrackEdits` 凭证发布。撤销到原值后使用冻结输入的原词。

`101a` 两配置各 30/30、七张离屏图。平行线中心距 60 mil，邻线宽 12；目标宽 90 时净距 9 拒绝，宽 88 时净距 10 接受。撤销另存与原件逐字节一致，重做另存只替换 `0012` 为 `88`，端点、空白、混合换行、显式 `01` 和 DOS 文件尾不变。未做原 AUTOTRAX 往返，见 [EX-043](../exploration-backlog.md#ex-043)。

## 旧板隔离自由焊盘

0.76 [移动和编辑自由焊盘](../usage.md#旧板自由焊盘编辑)只改 FP 前四词。原板与当前候选逐一核对改过的盘，按所有层的轴对齐外框保守拒绝近邻；DRC 和元件变换共用的 `BoardBorder` 负责单一板框重建。尺寸与坐标需能逐词写回并通过全板重读，合法新文件路径才可发布。引用对象受原板摘要、当前修订、来源行、次序和独立历史约束，普通 writer 不能消费这类变更。

`76a` 两配置各 30/30，十一张离屏图。移动模式锁定尺寸，取消无历史。孔环不足、与邻盘重叠、距板边 9 mil 都拒绝。TP1 从 (1000,800) 移到 (1000,450)，120×90 改为 200×100；撤销重做与另存重开一致，`01000`、`030`、双空格、混合换行、盘名和 TP2 原样。模型另核对两笔盘操作、保存点、过期修订、已有目标、原位接触与缺边。没有凭外框隔离推断全板电气或工艺合格。

## 旧板自由丝印补丁

0.103 [自由丝印填充](../usage.md#旧板自由丝印填充)与 FS、FA 共用丝印历史。`QRectF` 不含原角点次序，因此只在写出时从冻结记录提取 X、Y 各自的顺逆序，按轴对应新矩形两端。`103a` 双配置各 30/30，四种角点排列及混合历史均覆盖。九张离屏图：移动锁定宽高，拒绝超界；逆序 X 样例只改末角为 (−200,600)，保留 `+01000  0200` 及层 `07`。撤销恢复原字节，重开 1200×400 mil。

0.74 的 [E → S](../usage.md#旧板自由丝印编辑) 仅认当前修订、物理来源行和严格解析给出的自由 FS 区间。每次提交或回放都从冻结原始字节重算，按词替换改变的几何值，正文单独替换且保留换行。重读核对全板对象、来源、记录计数及嵌入网络；普通走线 writer 仍拒绝文字变更。只允许丝印历史调用专用另存，沿用原件保护。模型覆盖同名文字、正文恰为 `FT` 或 `ENDPCB`、未知编码保留、非法参数、过期修订及保存点分支。

`74a` 两配置各 30/30，十张离屏图。底层镜像 REV-A 改 REV-B，Y 800 改 650，字高 80 改 100，方向 16 改 17，笔画 8 改 9；原 X `01000`、双空格、混合行尾和层号字节不变。取消、非 ASCII 拒绝、撤销重做和另存重开均核对。原版字形、代码页和旧程序往返仍待验证。

0.75 把 FA 和 FS 的修改按冻结来源行合并，再依次消费严格顶层区间；正文刚好是 `FA` 时也不能误当标签。`75a` 两配置各 30/30，模型核对两弧夹文字、错类型与非法修改保持重做。实际 GUI 九图，线宽 500 等于直径时拒绝，整圆改掩码 5，圆心 Y 800 改 720、半径 300 改 250、线宽 20 改 25。撤销重做、重开和手列字节一致，`0700`、双空格及相邻文字未改。

## 受检旧板元件编辑

0.55 的[直接编辑入口](../usage.md#旧板元件直接编辑)独立于 M → V 只读连续试摆。M → C 或 E → O 对已定位元件输入绝对目标位置和相对四分之一转角，先验证当前会话、整板焊盘隔离与完整外部 NET。修改参数后计划失效，确认前再次核对焦点对象、来源和修订。提交使用已检查的元件事务，旧板保存只允许整个活动历史都由同一 NET 摘要的受检元件变换组成。另存重读候选后重新检查所有焊盘对，不能绕过原件、已有路径、设备名或临时文件保护。无网表时仍能撤销，不能另存或重做受检变换；相同字节 NET 可重新核验输出，继续追加预检步骤仍要求原网络对象。

`55a` 缺无 NET、取消和重做独立证据，不作整批通过。`55b` 补齐 11 张截图及前后字节对照：U2 从 (1100,500) 移至 (900,900) mil 并逆时针转 90°，CP 从 (1130,510) 的 80×40 变为 (890,930) 的 40×80；U1 及自由线保留原词。取消、撤销重做、移除及重载 NET、新文件重开均核对。旧软件重读、其它标签、通孔或布线板语义仍见 [EX-043](../exploration-backlog.md#ex-043)。

0.71 将相同检查与精确补丁用于层 13 的圆形、矩形有孔 CP。每侧孔环至少 5 mil；平面标志须为 1，层 1 带孔、层 13 无孔、长圆或未知形状不放行。继续用闭外框拒绝重叠和相切，按六层信号铜与理想镀通孔模型核对变换前后连接。`71a` 两配置各 30/30，真实窗口十图。含顶层贴片与双脚通孔的板上，隐藏多层焊盘禁用入口、重叠变换被拒；J2 从 (500,300) 移至 (400,450) 并逆时针转 90°，矩形孔心 (390,480)，圆形孔心 (400,610)。目标逐字节匹配，孔径原词 `030`、`028` 和未动贴片前导零、双空格不变，撤销重做与重开一致。尚未核对原机或实际钻孔工艺。

0.72 在冻结 NET 重读时连同元件的来源行、声明、附加行一起比对。允许全无元件声明，或恰好逐一对应板图；空附加行可保留，非空不解释。按位号匹配，封装与备注必须一致。`72a` 两配置各 30/30，十一图，J2 封装不一致拒绝；倒序两声明及空附加行通过，另存与手列目标相同。覆盖来源行篡改、相同字节重新载入、部分声明、重号与未知字段；不将外部声明嵌入 PCB。

0.73 的第 11 层自由直线不按信号层线段的整外框排除，改用与全板 DRC 一致的单轮廓重建。保持来源行和原始数值写法，轮廓归一化仅供求距。`73a` 两配置各 30/30（含凹框、缺边、重叠、未知附加词、越界），实际窗口十四图，矩形框原点为负、边乱序，9 mil 拒绝、10 mil 允许，调整参数后仍需重检。框隐藏禁用移动由事件断言确认，截图本身未显示按钮状态。旋转及新 PCB 重开与手列字节一致。无板框的原有限制不变。

## 独立画板精确分段

0.53 与旧板共用整数共线和严格内部点判断。建议值沿最大公约数得到的整格步长选取，不分别舍入两轴。前段沿用原身份，后一段追加全新身份；历史分支截断不复用，不产生恢复删除或重复放置模板。`53a` 在层 4 的 19 mil 斜线上拒绝端点和偏离 1 mil 的候选 (900,701)，经 Ctrl+B 确认 (900,700) 后成为两段，撤销、重做及重开核对。分段不是开路，复用 `M B` 的 KEY 路径也要求明确确认。

## 主窗口的规范走线块

0.52 在工作副本 B 菜单恢复两个动作。B → W 仅把所选的规范 12 mil 顶底层走线按板坐标写到全新 `.pcb`，不推进保存点；B → R 复用规范新增的文件门，块内必须同为 CRLF、七字段且附加值为 1 的顶底层 FT。隐藏层、零长段、越界和总数超限不插入。独立的 `BlockAddition` 一次提交，使用连续 Created 身份，撤销核对尾部段再截短，历史分支不复用身份。写出格式与独立画板的六字段块不混用。

`52a` 实际 EXE 中新建空板，读两层合成块，取消后重新读入，整数偏移 (+125, −50) mil，整组撤销重做、框选另存、核对原件及未保存状态。原板的复杂图元仍受旧能力门限制，未扩大元件写出权限。

## 独立项目的 PCB 文件块

原版 `BLOCK_READ` 记忆的是 PCB 文件名，选择后以参数 1 调板图读取入口，见[DFT 与读取入口](../research/config/pt-dft-load-static.md)；`CONFIRM_OVERWRITE_BLOCK` 明确警告写块会覆盖 PCB。因此 `Block → Read / Write` 不能简单理解为需要另一种 `.BLK` 私有容器。0.50 独立项目沿用 `PCB FILE 4`，按完整顶层记录选取对象，去掉仅供 `.ptblock` 使用的私有头和四段临时板框，保存前用严格布局读取器检查记录数。读取时先在副本平移并重建，按整板预览确认后才插入。原件只读；包含板框、NETDEF、非零 FT 附加词、非零焊盘平面标志或无法完整重建的 COMP 时不作有损插入。

`50a` 合成框内线、孔、元件另存，检查无附加板框，偏移 (1300,600) mil 后为 R2，取消、一次撤销、重做和重开均核对。另测手工 LF 块含负坐标、显式零附加词和 DOS EOF，平移后的底层 16 mil 线从 (2000,1000) 至 (2200,1000)。零附加词在独立副本转为六词，依据[原读写路径](../research/legacy/ft-extra-static-semantics.md)，不是对历史 PCB 的原位规范化授权。以上不替代原机执行 Block Write 及重读对照。

## 先看结论

| 范围 | 当前状态 |
| --- | --- |
| [独立画板 0.20](../usage.md#独立画板项目) | Ctrl+Alt+B，独立历史、通孔、内置双脚电阻、直角布线、矩形铜区及项目检查。不能直接套用到旧板工作副本。 |
| [独立项目安全保存](../usage.md#独立画板项目) | 0.33 起仅允许在本窗口已另存的新文件上确认更新，更新前另建旧版备份；原输入保护不变。 |
| 发布的 v0.11.0-alpha | 只读，不含下述开发编辑功能 |
| main 与 dev 普通用户路径 | 已载入自由 FT 整线移动／删除、Undo/Redo、保存点及另存全新 PCB |
| 内部显式新增路径 | 身份、预览、提交、编码、插入、画布及 MainWindow 显式另存闭环已实现 |
| main 与 dev 受限新增 | 仅[规范简单板](../reference/editing/track-placement-ui.md#restricted-product-candidate)，新增段宽度 12 mil，顶层或底层。含 NETDEF 的板仍拒绝新增。 |
| 0.14 开发版与[发行候选](../releases/v0.14.0-alpha.md#rc1) | 同范围内允许[连续自由折线整笔提交与撤销](../reference/editing/free-track-creation-design.md#polyline)、[端点数值编辑、Shift 拖动确认及顶底换层](../reference/editing/pcb-save-as.md#track-endpoint)；有新增余量时可在[线内整数点分段](../reference/editing/pcb-save-as.md#split-track)；可[框选移动、复制或删除](../reference/editing/pcb-save-as.md#block-edit)，也能[合并两段共线走线](../reference/editing/pcb-save-as.md#join-tracks)，每组一次撤销。不改线宽、附加字段或未选走线，不自动补过孔。 |
| 仅 dev：板上元件 | [预览位移与旋转](../usage.md#component-preview)核对隐藏和空标签，比较铜连接时按当前转角和位移另报[受限预检](../reference/editing/pcb-save-as.md#component-preflight)，通过后可[跨元件连续试摆、逐步撤销与重做](../reference/editing/pcb-save-as.md#component-sequence)，查看[净变化汇总](../reference/editing/pcb-save-as.md#component-summary)、[复核已接受的整板布局](../reference/editing/pcb-save-as.md#layout-review)或重置；[平移](../reference/editing/pcb-save-as.md#component-history)与[旋转](../reference/editing/pcb-save-as.md#component-rotation-history)的内存事务及混合撤销历史仅供核心验证。界面不能提交或另存元件位移或旋转。 |

<a id="explore-ex-007"></a>

[原生单线样例](../verification/legacy/native-ft-created-roundtrip.md#native-single-track-result)证明当次原软件的字段和换行；[产品输出重开](../verification/product/track-placement-live-verification.md#restricted-product-live-result)证明另一方向的有限兼容。

[面板终点](../reference/editing/track-placement-ui.md#panel-end-source)选定后不会随鼠标移动；显式点击合法画布点时，启用任一放置吸附需再次确认，否则仍直接以新点提交。这是一段自由线的取点保护，不是[连续布线](../reference/editing/free-track-creation-design.md#route-contract)。原版 Route 的菜单参数和部分预布走线整理已有静态依据，多段接续、换层与中止后的实际结果仍未核定。

## 第一层分析：一次修改需要哪些身份

Loaded 走线绑定原标签行，Created 使用会话内单调非零身份。选择引用还必须匹配当前文档与修订，不能将旧索引套到新文档。编辑产生新工作快照，原始输入字节保持冻结。

预览只是临时几何：不 dirty、不分配身份。确认成功才进入历史；后端拒绝保留合法预览。撤销／重做重放身份，分支不复用已分配序号；dirty 比较历史位置与有效保存点，不能只比较几何是否看起来相同。开发版在重置会话时释放[深历史存储](../verification/product/editing-stability-windows.md#history-budget)，成功另存仍保留撤销和重做。

## 第二层分析：从取点到新文件

| 环节 | 实现入口 | 必须满足的条件 |
| --- | --- | --- |
| 编辑与历史 | [BoardEditSession.h](../../src/application/BoardEditSession.h) | 作用域、修订、整数范围、身份、容量 |
| 预览与取消 | [TrackPlacementSession.h](../../src/application/TrackPlacementSession.h) | 起终点、上下文和目标层持续有效 |
| 提交控制 | [TrackPlacementController.h](../../src/application/TrackPlacementController.h) | 成功才结束预览；失败保留状态 |
| 新 FT 编码 | [LegacyFreeTrackCodec.h](../../src/io/LegacyFreeTrackCodec.h) | 调用方明确给出六／七字段、extra 与换行 |
| 插入预检 | [LegacyTrackInsertionPlanner.h](../../src/io/LegacyTrackInsertionPlanner.h) | 严格确认顶层插入点；含 NETDEF 时[删尽交错 FT 后仍拒绝新增](../reference/editing/track-insertion-plan.md#netdef-rebase-v62) |
| 校验与发布 | [LegacyPcbWriter.h](../../src/io/LegacyPcbWriter.h) | 冻结板图与内嵌来源一致，字节与几何复核，全新目标、不覆盖原件 |
| 主窗闭环 | [MainWindow.h](../../src/ui/MainWindow.h) | 普通另存按策略选用写出路径，内部 saveAsFileWithCreated 接受显式参数；发布成功才标保存点 |

已有 FT 移动[只替换最终数值变化的坐标词](../reference/editing/pcb-save-as.md#primitive-patch-contract)，单轴平移保留另一轴的原始符号和前导零。删除只移除该记录；其他字段、空白、换行和未知附加值原样保留。输出先重解析比较，逐一核对[元件整块](../reference/editing/pcb-save-as.md#component-preservation)和[自由文字三行](../reference/editing/pcb-save-as.md#free-text-preservation)的原始字节，再写目标同目录临时文件并改名发布。取消和失败保留工作、历史及 dirty；Ctrl+S 仅可[更新本会话另存的副本](#受保护保存)。

内部新增支持有限整数 mil、坐标 ±1000000、宽 1..1000000、层 1/6，零长拒绝；[取点与精度契约](../reference/editing/free-track-creation-design.md#point-contract)区分整数面板和可选的画布吸附。修改取点面板坐标立即清除旧终点，悬停不能恢复提交。换图、模态、隐藏目标层、测量及历史操作取消放置，避免预览跨上下文提交。

## 第三层分析：实现完成与产品开放分开验收

[移动和删除验收](../verification/product/parallel-save-hardening-live.md#ex030-target-windows)核对了换选、同路径重开、排队期间编辑等时序。命令通知或移动框返回后，修订与选中图元必须仍与原目标一致；[仅发起后台读取并不禁止在旧板编辑](../reference/editing/mainwindow-load-lifecycle.md#track-command-target)。

[远移 900000 mil 的实机交互](../verification/product/editing-stability-windows.md#extreme-track)已核极小投影下的选择、尺寸及历史。系统退出保护只核了[测试窗口的会话询问](../verification/product/editing-stability-windows.md#session)，没有执行注销或关机。

## 下一步怎样推进

<a id="explore-ex-029"></a>

[EX-029](../exploration-backlog.md#ex-029)：[输入与预览](../verification/product/track-placement-live-verification.md#input-followup-result)、[画布 F3 与铜层焦点](../verification/product/track-placement-live-verification.md#manual-f3-result)、[禁用原因及 LIB 隔离](../verification/product/track-placement-live-verification.md#visible-reason-live-result)已有分批证据；[后续 Windows 进程内验收](../verification/product/editing-stability-windows.md#focus)补核输入框、库窗口、预览取消及加载重入；[库文件框](../verification/product/editing-stability-windows.md#library-dialog)另核主窗选库及库内原生取消、选入，[换板两种时序](../verification/product/editing-stability-windows.md#placement-switch)核到画布收到 F3 和旧参数返回，不能替代正式外部输入。

[EX-030](../exploration-backlog.md#ex-030)：[Windows 诊断九帧](../verification/product/parallel-save-hardening-live.md#ex030-cli-tab-layout-live)在调整过的布局上核到关板、无网表、后继 B 和正常退场。[默认布局和自然加载计时](../verification/product/parallel-save-hardening-live.md#ex030-cli-natural-window)仅离屏，[实机拖动与早晚对照](../verification/product/editing-stability-windows.md#timing)已否定裁切页签作为解决方案。[属性窗上移](../verification/product/editing-stability-windows.md#stacked)保留完整宽度且在 Windows 进程内避开网表字段，尚非外部 UIA 证据。[Windows 原生另存框](../reference/editing/pcb-save-as.md#native-save-result)已验取消、框内同步换板后接受原建议路径并拒写；[异步放弃确认的外部操作](../verification/product/parallel-save-hardening-live.md#h2-renew)仍待正式验收。

## 按需深入

- [普通编辑与另存](../reference/editing/pcb-save-as.md)、[精确写出边界](../reference/editing/pcb-writer-boundaries.md)。
- [新增设计](../reference/editing/free-track-creation-design.md) → [历史身份](../reference/editing/free-track-history-core.md) → [插入预检](../reference/editing/track-insertion-plan.md)。
- [主窗与画布](../reference/editing/track-placement-ui.md)、[显式新增另存](../reference/editing/mainwindow-created-save.md)。
- [核心审查](../history/editing/track-core-boundary-review.md)、[主窗保存现场](../verification/product/parallel-save-hardening-live.md)、[显式新增现场](../history/editing/mainwindow-created-save-live.md)。

# 网络、铜层与检查

[文档导航](../README.md) · [使用指南](../usage.md) · [完整资料索引](../reference-index.md)

## 先看结论

网络声明可以映射到板上焊盘，支持高亮、定位和冲突报告；受限铜分析可以计算支持几何中的接触关系。完整 DRC、生产级断短路确认和制造放行尚未实现。[独立画板](../usage.md#独立画板项目)单独加载只读 NET，支持网格自动寻路，不继承主窗口网络。

## 独立画板的连接与布线

从当前已提交的规范 PCB 重新解析出引脚快照，按修订切换。飞线根据受限铜模型的明确连通组计算；最短、偏水平、偏垂直只影响候选树。遇到覆盖不全或不可靠节点不推断连通。按 NET 声明装入元件是网格排件，并非全局布局优化。

自动布线按飞线逐条在有限正交网格上搜索，起终点坐标加入网格轴。已有铜、禁布区和其他网络的新铜构成障碍；同网端点允许连接，不在导入铜上推断隐含网络。转弯和换层增加代价。检查板界、间距和换层孔参数，再以预览快照重算飞线；有未覆盖、跨网接触或未减少预期连接时不提交。并不保证最优或有解必达，未实现原算法全部优化轮次。模型选项与范围见 `src/geometry/StudioRouter.cpp`。

Pi `29a` 复核单条连接绕开禁布区，`29b` 复核双网全板跨层提交：4 个顶层贴片引脚、6 段线、4 个过孔，撤销后恢复 2 条飞线，重做后为 0。仅为合成样例，不能替代外部原软件与制造验证。

## 外部平面

`TRAXEDIT.MNU` 的 `PLACE` 和 `SETUP` 均有 External Plane，`EXTERNAL_PLANE` 指定 Grid Size 与 Track Width，`LAYER_ERROR` 明示只能用信号层。这些证据不说明原版走线裁剪、接网和孤岛算法。0.42 的[正片网格](../../src/geometry/StudioPlane.cpp)使用选框内整数行列，按半线宽、板边距、禁布区和间距规则逐格检查，合并连续线段。隔离模式避开全部已有铜；选网模式按完整、无冲突的引脚映射和明确铜组确认同网，补入目标脚行列，并在候选重读后排除不接目标的片段。若有未覆盖、接触不确定、交点超过 4 万、比较或时间超限等情况，整笔拒绝。结果是静态 FT，并非 9／10 层的负片或热焊盘；原电气语义见 [EX-022](../exploration-backlog.md#ex-022)。

`42a` 两个 AXIAL300，层 2，网格 100、线宽 16 mil。隔离预览 56 条；GND 模式是重新计算，另剔除 23 条孤岛线，最终 29 条。撤销重做前后飞线为 1、2、1，GND 接通、SIG 保持分离，文件重开核对 FT。另有模型回归覆盖六个信号层隔离、无脚范围、节点冲突、无效层和过密网格。

## 按层选择布线方向

原版 `ROUTE_SETUP_LAYER` 列出六层及水平、垂直、不用、单层选项。0.41.2 的自定义层组合只让选中层进入搜索状态；单层时不会改变层号。不利方向的步长代价翻倍，但不禁止必要转弯。全局飞线偏好仍决定连接树，逐层偏好单独影响搜索。`412a` 全关不可提交，单层候选后修改参数使旧结果失效；双层提交后垂直 FT 落在层 2，水平 FT 落在层 5，无新增孔。飞线数提交、撤销、重做为 0、2、0。

## 减少新增过孔

`ROUTE_SETUP_PASSES` 含 `Via Minimization`。0.41.1 不是对已有路线做事后删孔，而是在搜索单条连接时按二元代价排序。开启后先比较换层次数，再比较原有线长、拐角和方向代价；默认模式首项始终为零，仍收取换层代价。逐连接搜索受限于原有状态和时间预算，不保证整板最少过孔。

`411a` 两个顶面贴片中间有长条顶层铜障碍。默认 3 段、2 孔，开启后沿外侧绕行 4 段、0 孔，飞线提交、撤销、重做分别为 0、1、0。另有模型回归将障碍延伸到两侧板边，开启后仍可用 2 孔换层。

## 冗余走线整理

原版 `ROUTE_SETUP_PASSES` 列有预布处理和折返清除等轮次。0.41 仅处理信号层的等宽、共线重复记录，不声称复原布线轮次。用最大公约数约分方向并规范正负，按层、宽度、方向和 64 位叉积分组；以非恒定轴的投影区间识别同一段，选配包含区间。清单逐项列出保留行与删除行。共线但仅部分重叠的两条都保留；包含模式可能减少吸附端点，并改变按记录累加的长度。

`41a` 合成六条线，默认仅列当前层的反向重复；选择全部层及包含模式另列底层重复、顶层被完全覆盖的短线。取消不提交，确认、撤销、重做及重开记录数为 3、6、3、3。模型另核负斜率、相差 1 mil 的平行线、不同宽度、垂直线、丝印排除。

## 排件位置优化

原版 `NETLIST_PLACE` 有 Placement 和 Setup 入口。0.40 的[排件优化](../../src/application/StudioPlacement.cpp)是独立实现，不等同于原算法。对只有元件的矩形板，使用真实放置姿态的引脚偏移，最小化各网引脚外框半周长之和。每轮枚举全部未锁定锚点对，选择能严格降低估算且满足外框约束的最佳交换，最多 12 轮；总上限 64 个元件、256 网、512 个唯一节点。提交前检查原修订和网表来源，并复核所有外框、锁和板界。没有移动到新网格位置或优化旋转，不代表真实铜线长度。

`40a` 四电阻合成板：R1 固定，400 mil 间距无可提交方案，50 mil 建议交换 R2 和 R3。取消保留原状态，提交、撤销、重做后飞线分别为 1200、2400、1200 mil。由于各网只有两个同轴引脚，本例的估算值与飞线合计相同，不能推广到任意网络。

`Move All Components To Grid` 在新版通过同一预览窗口提供，不要求外部网表。按锚点逐轴取最近的网格点，半格进位，锁定元件原位保留。`401a` 三电阻无网表：1000 mil 网格导致 R3 越界，整批拒绝；200 mil 网格下 R1 不动，R2、R3 移到 (1400, 600)、(2600, 1400)。改参数时旧候选作废，取消、一次撤销、重做及重开已核对。

## 网络长度

`NETLIST / Length` 的原菜单提示是 `TOTAL CONNECTION LENGTH`，未据此推定具体算法。0.37.2 独立画板分别报告两种量。已布中心线只统计与网络引脚明确导通的铜组，每个铜组只加一次，每条直线取欧氏长度，弧按启用象限各取 πr/2；可能图若涉及额外的线或弧，则该网已布长度未判定。飞线按当前方向偏好的连接树量取实际直线距离，而非路径搜索代价。缺失、冲突、跳过的网络不当成零。数值是记录统计，不去除支路或重叠，不等于两引脚间信号路径。

`372a` 实际 EXE 验证 A 已布 1000 mil、B 剩余飞线 1000 mil，第三网 BAD 未映射从小计排除；隐藏飞线不改变统计。补上底层线后已布共 2000 mil，剩余为零，撤销重做同步。另由模型回归检查象限弧、支路、异层与孤立线、仅相切归属；GUI 样例只用了直线。

## 按网络定位引脚

原版 `JUMP` 中有 `Net` 和 `String`。0.37.1 从网表映射的 `uniquePads` 生成可见网络引脚目标，使用当前修订和当前网络来源，网络名称按字面子串筛选；坐标始终使用板图的引脚中心。`371a` 离屏用 J 和按钮操作，筛选 SIGNAL 仅含 R1-1 与 R2-1，定位后者至 (1000, 1500) mil；跨网重复和缺失节点无结果，移除 NET 时对话框退出。该样例未验证直接切换两份网表或隐藏层贴片。

## 从板图生成复核网表

原菜单 `HIGHLIGHT / Make NetList` 有生成确认及文件名入口。0.37 独立项目的“从铜生成 NET…”只看当前修订快照，不以外部 NET 声明推断连接。先以全部元件引脚构造映射探针，再按铜模型的明确连通组拆分。若可能图把多个明确引脚组连在一起，或存在歧义、缺失、未覆盖铜几何、预算不足，就拒绝写出。引脚按快照顺序分组，至少两个引脚才输出一个 `COPPER_n`；孤立引脚只统计数量。ASCII 元件声明与网络块按 CRLF 组成，回读后必须逐组重新映射到原焊盘索引，另存前复核修订，只写新文件。

`37a` 离屏样例：两只 AXIAL300 开始无连接，不能另存；顶层连接 1 脚后为一组、两孤立脚；底层再连接 2 脚后为两组、四联网脚。另存 `copper.net` 后手动载入为两网，撤销底层线出现 1000 mil 飞线，重新生成只得一组，外部两网保留，重做恢复零飞线。该结果会记录短路、遗漏尚未布通的意图，也不能还原原网络名或电气属性；不能拿它作为同一板图的设计验收基准。

## 第一层分析：三个问题分别判断

| 问题 | 输入与模型 | 结论边界 |
| --- | --- | --- |
| 这个节点属于哪个焊盘？ | NET / NETDEF 的元件-引脚声明与 PCB 实例 | 唯一、缺失、歧义、重复或跨网冲突 |
| 这些铜几何在模型中接触吗？ | 图层、带宽轮廓、孔洞及保守内外包络 | 支持模型内连接、分离或无法确定 |
| 板图符合设计／制造规则吗？ | 完整几何、电气语义与规则集 | 当前没有完整 DRC 或生产放行能力 |

外部 NET 与内嵌 NETDEF 明确切换来源，不自动合并。节点按完整组合键精确匹配；封装或注释差异只报告，不自动替换。自由焊盘不会凭空获得元件归属。

**引脚匹配不保证铜仍然连通。** [元件平移事务对照](../reference/editing/pcb-save-as.md#component-history)中，外部 NET 的两个节点仍各自匹配同一焊盘，但一个焊盘移离原自由走线后，重算由连接变为分离，撤销后恢复。该测试不开放元件修改，也不把外部声明写入板图。

**预览位移与旋转时可按焊盘对比较。** 在[元件预览](../usage.md#component-preview)中点击“比较铜连接”，按当前选择的网表重算本步起点和目标。[连续试摆](../reference/editing/pcb-save-as.md#component-sequence)的单步比较只看相邻布局；汇总中的[整板复核](../reference/editing/pcb-save-as.md#layout-review)直接比较打开时的工作板和已接受布局的内存重读结果，不把每步的计数相加。换件、撤销或重做后以下次比较时的整板布局为准，不复用上次报告。元件腾出的原位置不再占用，它在新位置的铜仍参与分析。即使整网前后都分离，也可发现其中部分引脚失去或获得接触路径。显示的是[受限模型内的变化](../reference/board/copper-analysis.md#component-impact)，不是所有已有故障，也不能据此提交移动。另列的[平移与旋转预检](../reference/editing/pcb-save-as.md#component-preflight)还检查既有跨网关系、漏盘和外框接触。例如矩形焊盘转 90° 后即使中心不动，宽高互换也可能碰到一条孤立自由线，而声明焊盘对的关系没有变化。

**无跨网组不代表可以布线。** [同一几何对照](../reference/editing/free-track-creation-design.md#route-contract)中，两条相交路径各有明确网络时报告跨网；删除第二网的声明但不改任何铜，CLI 退出 0。另一个 1 mil 净距样例也退出 0，不能由此认定满足 2 mil 的间距要求。布线候选仍需独立查明障碍归属和规则。

**启动、独立载入和换板需分别核验。** dev 通过 [requestOpenFileWithNetlist](../../src/main.cpp) 把随板启动的 NET 限定在该次 PCB 请求内。[文件框与旧读取的代次保护](../reference/editing/mainwindow-load-lifecycle.md#net-owner-generation)防止过期选择覆盖新来源，也避免旧任务挡住后继板附带的 NET。NET 也可以单独打开，因此不能用空画布证明无外部网表。核对时选中网表页，查看来源、状态和移除按钮。启动请求作废属 [EX-030](../exploration-backlog.md#ex-030)，已经发出的 NET 或铜分析迟到分别属 [EX-033](../exploration-backlog.md#ex-033)、[EX-034](../exploration-backlog.md#ex-034)。

网表状态按停靠区现有宽度换行。dev 在后台读取时保留进度提示，移除、关板或换板后可[立即手动重选](../reference/editing/mainwindow-load-lifecycle.md#net-manual-reopen)。无效候选保留已有网表、筛选和映射；在已验常规窗和窄窗内，长文件名和报错不再把画布挤窄。见[布局与原坐标命中验证](../verification/async/async-product-file-dialog.md#net-status-layout)。

节点列表[按需显示](../reference/board/netlist-compatibility.md#node-model)，不再为单网全部节点逐行创建列表项。已测[两万网络与单网二十万节点](../verification/product/editing-stability-windows.md#net-scale)；节点映射仍在界面线程，筛选命中数不改变全表统计。编辑走线时若元件、焊盘及活动网络快照未变，[复用引脚映射](../reference/board/netlist-compatibility.md#edit-mapping)，但旧铜分析结论一律清除。

## 第二层分析：从声明到几何报告

| 实现入口 | 职责 |
| --- | --- |
| [LegacyNetlistReader.h](../../src/io/LegacyNetlistReader.h) | 严格读外部 NET 及保留元数据 |
| [NetlistMapping.h](../../src/application/NetlistMapping.h) | 元件引脚匹配、歧义和冲突 |
| [CopperConnectivity.h](../../src/geometry/CopperConnectivity.h) | 分层接触图与覆盖诊断 |
| [NetlistBrowser.h](../../src/ui/NetlistBrowser.h) | 来源、筛选、高亮、后台结果 |
| [InspectNetlist.cpp](../../tools/InspectNetlist.cpp)、[InspectCopper.cpp](../../tools/InspectCopper.cpp) | 两种不同含义的只读 CLI |

<a id="explore-ex-022"></a>

铜几何采用确定与可能包络，圆弧按实际象限处理。有孔 13 层焊盘和有效过孔假设理想镀通；[孔环无法确认连续](../reference/board/copper-analysis.md#annulus-v61)时不把分离的端部或角部合为一组。孔只从所属图元扣除，不模拟钻削其他铜。未解释 extra、铜文字、平面及不支持轮廓也可能使覆盖不完整。只要全板覆盖不足，网络状态保持“无法确定”，不能凭局部路径报告通过。

[层孔标志矩阵](../reference/board/copper-analysis.md#pad-stack-matrix)把原始输入与实际入图数量分开。过孔没有原层号；标志 2–255 的受支持多层焊盘虽然可以搭桥，仍不具备完整的平面语义。[探索 EX-022](../exploration-backlog.md#ex-022)。

编辑或换图使旧分析失效；后台结果依文档身份与代次核对后才可发布。[报告发布中的换板和重算](../verification/async/async-result-boundaries.md#copper-publication)也要检查覆盖列表和详情通知，不能仅核回调入口。已属同一明确组的候选仍计入[比较预算](../reference/board/copper-analysis.md#pair-budget)，但无需重复求交。[开发版离屏工作线程对照](../verification/async/async-result-boundaries.md#worker-overlap)和 [Windows 客户区对照](../verification/async/async-result-boundaries.md#worker-window)已核旧 NET 返回后仍保留 A 筛选，过期铜诊断未恢复。门内采图、进程内放行、事后读图不等同正式客户端先读图后放行。

数值带既用于孔环和圆弧的连续性判断，也用于可能接触的筛选；仅在需要求交时扩展外轮廓。切网时只更新当前网络段。[密集含孔板实测](../verification/product/editing-stability-windows.md#dense-copper)中已触发对象限制，提速不等于支持范围扩大；两万网络仍全部无法确定。

## 第三层分析：已有证据说明什么

PLACED.PCB + DEMO.NET 的 36 个声明元件、88 网络、370 节点已有唯一映射证据。既有铜模型报告 430 对象、5211 次比较、21 组跨网接触候选；88 网络均无法确定。[独立几何对照](../reference/board/copper-analysis.md#placed-pad-chains)定位到 12 个元件中的 21 条长圆焊盘链，移除自由线仍是相同的 21 组。组内 227 条直接接触边仅 185 条两端明确异网，不能把分组或边数当作实板短路数。

<a id="explore-ex-021"></a>

[外部 NET 封装对照](../reference/board/netlist-compatibility.md#assigned-pad-footprints)中，J2、J3 各有 9 个焊盘，但各仅 3 个有显式网络归属。两处封装异名涉及 6 个有效焊盘、5 个不同网络；差异不影响唯一映射，也不授权自动替换。

真实 NETDEF 样例仍缺。[元数据块的位置和原字节](../reference/board/netlist-compatibility.md#netdef-blocks-v61)只说明本程序如何保留输入；块内的引脚或走线文本不是显式声明。即使几何覆盖完整、节点都能映射，选中的网络含未解释元数据时仍然无法确定。CLI 退出码要结合实际网表来源、覆盖和限制字段解读。

[探索 EX-021](../exploration-backlog.md#ex-021)。

## 下一步怎样推进

<a id="explore-ex-024"></a>

[跨网检查](../reference/board/copper-analysis.md#cross-net-envelope-v62)与每个网络内部是否连接分别判断。两网各自连接、明确候选为零，仍可能因外接包络出现不确定跨网组，`pt-copper-check` 此时退出 3。两种清单都只供复核，不能代替真实 NETDEF 与单几何原程序对照。文字、平面、附加字段和接触语义仍待确认。

[探索 EX-024](../exploration-backlog.md#ex-024)。

## 按需深入

- [NET / NETDEF 语法和映射](../reference/board/netlist-compatibility.md)。
- [铜层模型与退出码](../reference/board/copper-analysis.md)、[圆弧包络](../reference/board/copper-arcs.md)、[未覆盖对象定位](../reference/board/copper-coverage.md)。
- [异步结果边界](../verification/async/async-result-boundaries.md)：与[工程验证主题](engineering.md)一起阅读竞争实验的适用范围。

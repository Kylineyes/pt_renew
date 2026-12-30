# 板图与文件模型

[文档导航](../README.md) · [操作指南](../usage.md) · [完整资料索引](../reference-index.md)

## 先看结论

当前可以严格读取已覆盖的 PCB FILE 4，显示基本图元、元件和图层，保留输入字节与来源。读取成功证明满足本项目的解析规则；精确字形、全部历史变体和原软件写出兼容仍需独立证据。

## 第一层分析：板图由什么构成

| 对象 | 文件表达 | 分析重点 |
| --- | --- | --- |
| 自由图元 | FT / FP / FV / FA / FF / FS | 走线、焊盘、过孔、圆弧、填充、文字 |
| 元件实例 | COMP、内部 C 前缀图元、ENDCOMP | 归属、标号、封装及绝对板坐标；不能重复套用元件变换 |
| 内嵌网络 | NETDEF | 声明和元数据保留，转入[网络主题](connectivity.md)解释 |
| 文本布局 | 行终止、结束标记、DOS EOF | 解析边界与原字节保存，关系到后续安全修改 |

<a id="explore-ex-008"></a>

几何单位为整数 mil，1 mil = 0.0254 mm；模型 Y 向上，绘制时变换。图像像素和毫米显示小数都不改变文件单位。FT 允许已观测的六／七字段，第七字段保留原值及存在性。固定原程序的读入链将缺失置为 0、仅整数 1 转为内部标志真，保存路径输出 0／1；该标志已发现预布走线平滑消费者，电气影响的完整性仍未确认，见 [FT 第七字段阶段结论](../research/legacy/ft-extra-static-semantics.md#load-save)。

[探索 EX-008](../exploration-backlog.md#ex-008)。

## 第二层分析：怎样进入程序

读取器冻结输入 → 解析几何与来源 → 生成不可变文档 → 几何层计算轮廓 → 渲染器绘制 → 画布处理视口与交互。原始布局另提供严格顶层区间、[元件头字段和成员区间](../reference/board/pcb-layout-analysis.md#component-layout)及插入候选，避免在文字正文里搜索标签猜结构。

| 代码入口 | 职责 |
| --- | --- |
| [BoardDocument.h](../../src/domain/BoardDocument.h) | 图元、元件、来源、原字节快照 |
| [LegacyPcbReader.h](../../src/io/LegacyPcbReader.h) | 严格读取和解析 |
| [LegacyPcbLayout.h](../../src/io/LegacyPcbLayout.h) | 字节区间、换行及结束标记布局 |
| [BoardGeometry.h](../../src/geometry/BoardGeometry.h) | 共享轮廓、边界与命中 |
| [BoardRenderer.h](../../src/ui/BoardRenderer.h) | 绘图，不负责文件语法 |

未知记录、错误字段或结构损坏导致整体拒绝；不会跳过后返回“完整板图”。文件上限 64 MiB、结构记录上限 200000，是本项目保护策略。NETDEF、EOF 等后续扩展以新专题为准，早期只读报告的旧限制保留为历史。

## 第三层分析：已经验证到哪里

<a id="explore-ex-011"></a>

真实 PLACED.PCB、660A.PCB 已有解析及预览证据；合成测试覆盖结构错误、绝对坐标、图层、异步迟到结果和来源。[文字预览与选择](../reference/board/copper-coverage.md#text-consumers)共用旋转、镜像和定位变换，空文字不影响适配。文字和部分焊盘轮廓仍为近似，旧代码页未确认。不能用画面相似替代字段及语义核验。

[探索 EX-011](../exploration-backlog.md#ex-011)：[实板字段分布](../reference/board/pcb-readonly.md#pad-fields)只覆盖形状 1、2，不能校准八角和圆角。[焊盘与过孔命中](../reference/board/selection-inspector.md#pad-distance)按逻辑外形计算到点击点的距离，避免低倍率描边误选、漏选；孔心仍可选。[非对称实例对照](../reference/board/library-analysis.md#instance-contract)核实了读取时不重复变换绝对坐标，未证明原软件的放置属性、旋转和翻面规则。

主板和 LIB 预览在窄窗内将限制说明分行显示。含 `%1` 等字符的文件名不参与二次格式化。合成输入 `probe%1.pcb` 曾被误显示为 `probe288.pcb`，原大小和摘要错位；修复后主窗、网表及库详情均保留路径原文。[另存回归](../../tests/WritingTests.cpp)分别核对含百分号的源路径与目标路径、不同文件大小及两个完整摘要。原输入摘要不代表编辑后的工作副本。见[主板与库预览实测](../verification/async/async-product-file-dialog.md#canvas-notice)。

只读工具 `pt-pcb-check` 输出输入摘要、记录计数、自由 FT、布局及[自由文字复制模型对照](../reference/board/pcb-check.md#free-text-summary)。模型中的截断或不创建对象不会改变本程序的文字原字节。可用[孔位输入摘要](../reference/board/pcb-check.md#hole-summary)与[显式十进制钻孔文件](../reference/board/reverse-architecture.md#drill-compare)核对坐标、刀径和重复次数，不把[光圈孔、物理钻孔和输出刀号](../reference/board/reverse-architecture.md#plot-inputs)混为一谈。成功退出仍明确标记原软件兼容未验证，不自动选择新增默认编码。

[圆弧预览和命中](../reference/board/copper-arcs.md#arc-pick)使用相同的半径和启用象限，绘图按半径细分曲线，选择直接比较到有限弧段的距离。点击容差不参与铜层分析，不是生产精度。

**读入、能改、能新增是三个条件。** [开发版新增策略](../../src/application/TrackCreationPolicy.cpp)重新核对原始字节和记录布局。能显示或移动已有自由线的板，不一定能通过新增检查。空行多、图元少的板也可能有显著解析开销，参见[自然加载分段计时](../verification/product/parallel-save-hardening-live.md#ex030-cli-natural-window)及[规模验证](../verification/product/editing-stability-windows.md#scale-results)。

<a id="独立画板开发阶段015"></a>

## 独立画板开发阶段（0.15）

`StudioDocument` / `StudioSession` 以独立文档和历史实现单用户基础画板，不承接旧工作板的编辑会话。初始尺寸为 3000 × 2000 mil，尺寸范围 200–50000 mil；自有矩形框使用四段 layer 11、8 mil、七字段附加值 0 的 FT。自由线只允许 layer 1 / 6、1–200 mil、六字段 FT，线宽边界也必须位于板界内，最多 4096 条。读取器只接受与规范编码逐字节一致的独立 PCB；覆盖写入、已有路径、设备名和备用数据流均拒绝。Ctrl+Alt+B 在独立模态窗口打开，另存与重开不替换主工作文档或网表。保存点由单调状态身份表示，因此编辑分支即使字节相同，也不会错误命中废弃历史上的保存状态。该能力只覆盖基本自由走线和矩形边界，不包含焊盘、元件、布线算法或 DRC。

本阶段由实际 Qt 离屏 `pt-renew.exe` 回归：顶/底层宽度线绘制、ESC 取消起点、撤销重做、两种关闭路径在取消后保留未保存内容、另存和重开；另核对父窗口文档／修订、NET 状态与实际打开后取消的 `file.save_as`，输入 SHA-256 前后相同。详见 [阶段验收记录](../verification/product/studio-v0.15.md#result)。这不表示 Windows 前景窗口或被动原生布局已验收。

[项目能力概览](../../PROGRESS.md#implemented)。以下为各版本引入时的边界；当前独立画板请按[使用指南](../usage.md#独立画板项目)操作。

## 独立项目的扩展记录

- 0.16：在自由 FT 后按添加次序写入 FP/FV；每次打开按顺序重建非零身份，编辑和撤销保留身份。圆形通孔约束见[使用指南](../usage.md#独立画板项目)。Pi `v16a` 双配置各 30/30，离屏 EXE 复核 5 张图及 80/30 mil 焊盘、过孔重开。仅为本程序约定，旧板图元改写仍见 [EX-043](../exploration-backlog.md#ex-043)。

- 0.17：自有 AXIAL300 用一个 COMP 和两条绝对坐标 CP 表示，方向由两脚位置重建；位号唯一，编辑按整件处理。Pi `v17a` 两配置各 30/30，离屏 6 图与重开字节核实竖向 R1；未确认旧软件旋转字段。

- 0.18：直角布线产生一或两条 FT，一次历史事务；吸附只考虑同层端点和通孔中心。Pi `v18a` 两配置各 30/30，离屏 7 图、整笔撤销重做与重开验证。没有网络分配和自动避障。

- 0.19：所有 COMP 之后写规范 FF，两个角各轴从小到大，重开按相同规则校验。Pi `v19a` 两配置各 30/30，离屏 8 图及文件确认底层矩形铜区和整块历史。不支持自动铺铜。

- 0.20：[项目检查器](../../src/application/StudioInspection.cpp)按走线、自由通孔、元件、铜区列出当前修订，删除时核对修订和行号。用矩形板界与图元半径计算板边距，按孔中心欧氏距离减两孔半径计算孔壁间距。规则和不覆盖的项目见[使用指南](../usage.md#独立画板项目)。项目本体就是规范 PCB，不保存工具设置或撤销栈。

### 独立画板验收

六阶段均由 Pi `cyxbmw/gpt-6.2-sol/high` 的模型和 GUI 两路验收。主树 `.local-analysis/priority-one/board20/` 下 `v15a` 至 `v20a` 的 `-model` 为两配置 CTest，`-gui` 为离屏 alpha EXE 事件、程序及合成输入前后摘要、图像和输出。两配置每阶段各 30/30 组通过。0.15 早期失败和作废记录见[验收说明](../verification/product/studio-v0.15.md#result)。

`v20a-gui` 实际 EXE 退出 0，10 张截图复核，4 mil 线被 8 mil 下限检出，删除、撤销重做后复查为 0 项。另存、新建清空后重开得到 4 条 FT（不计外框）、FP、FV、R1 及 FF。`project.pcb` SHA-256 为 `e778f54c7b99e5f48963a31e8822b6583c245ded5cd4c8275d327c0a734ae48a`。主板原始及工作文档、修订、网表状态文字未改变，父窗口另存对话框可打开后取消。不是电气检查、原软件往返、干净机或生产验收。

当前回归由[六行独立画板原生测试](engineering.md#qa-studio)按各阶段原 `project.pcb` 的 SHA-256 比对，使用合成主板和网表，另核对主板有未保存编辑时的工作文档、历史和网表身份。历史 `v19a` 与 `v20a` 的成品相同，但后者还必须经历违规、删除和复查，不能只验证成品文件。

### 0.21–0.24 独立项目扩展

[操作指南](../usage.md#独立画板项目)中列出了缩放、轮选、精确编辑、贴片及四种焊盘、FA 象限弧、FS 文字、库元件、镜像和内层编辑。0.24 独立项目支持层 1–6 信号铜；顶底丝印只随对应外层显示，层 13 通孔在所有信号层可见。层 9、10 负片平面不作为普通信号层处理。

本地 `.local-analysis/priority-one/parity/` 下 21b、211b、212b、22a、221a、222b、23c、231a、24b 的 `-model`、`-gui` 分别保存 Pi 两配置全量与离屏 EXE 验收。23b 的 GUI 未覆盖新锚点和位号碰撞，23c 用 U1、R3、R4 补齐。24a 的 alpha 并行回归在旧板 `moveMenuKeepsTarget(move-ok)` 中焦点仍为画布而非输入框，29/30；24b 不改源码单项复跑 10 次及两配置串行各 30/30 通过。保留偶发失败，不推断根因。

## 下一步怎样推进

已有[原生单线保存与独立重开](../verification/legacy/native-ft-created-roundtrip.md#native-single-track-result)的有限基准；其他图元与布局仍须分别比较字段、布局和显示。编辑与原字节保护见[编辑主题](editing.md)，字形见[原软件研究](legacy.md)。

## 按需深入

- [PCB 字段与预览](../reference/board/pcb-readonly.md)：记录布局、样例和早期验收。
- [严格布局分析](../reference/board/pcb-layout-analysis.md)：顶层区间、NETDEF 与插入候选。
- [只读 PCB 核验命令](../reference/board/pcb-check.md)：调用、JSON、退出码与过程测试。

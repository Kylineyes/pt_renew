# 使用指南

[返回项目首页](../README.md) · [按软件主题了解实现](README.md) · [当前开发状态](../PROGRESS.md)

## 先选择运行版本

发布的 v0.11.0-alpha 是只读资料查看器，下载后完整解压并运行 pt-renew.exe，保留 DLL、插件和许可目录，使用附件 SHA256SUMS.txt 核对压缩包。无需安装 Python、Qt SDK 或开发工具。范围见[发布说明](releases/v0.11.0-alpha.md)。

需要编辑时按[开发环境](qt-development.md#build-presets)从源码构建。main（0.13）与 dev 均支持规范简单板的受限新增；0.14.0-dev 还提供单端数值编辑、鼠标拖动、整段顶底换层和走线分段。灰色“未实现”命令不是当前可用功能。

## 打开板图并观察

Ctrl+O 或“文件”菜单打开已支持的 PCB FILE 4。也可运行：

~~~powershell
& ./pt-renew.exe 'D:/板图/样例.PCB'
~~~

载入后先查看文件名、摘要、图元数量和限制提示。未知记录或错误字段整体拒绝，不把局部结果当作完整板图。文字及部分轮廓为近似预览。

| 操作 | 入口 |
| --- | --- |
| 缩放／平移 | 滚轮、中键拖动，F5/F6 缩小／放大 |
| 重绘／居中 | F9 / F10 |
| 图层显隐 | 左侧复选框；从“设置”恢复面板 |
| 选择／重叠切换 | 单击，同位置再单击或画布 Ctrl+Tab |
| 清除选择 | 画布 Esc 或单击空白 |
| 属性面板 | Ctrl+I |
| 元件检索 | Ctrl+F，或画布 J→C；Enter 定位 |
| 板原点 | 画布 Ctrl+Home |

鼠标顶部菜单、Alt 访问和旧式字母使用共同命令。例如画布 F→L 与 Ctrl+O 打开同一文件对话框。旧式字母仅在画布有焦点时生效，检索和文件名输入仍可正常打字。

dev 移动走线后会保留旧视口。若移出画面，先按 Ctrl+0 适配全板，在目标附近点选并核对右侧属性，再围绕该点滚轮放大。极短的投影可能只显示为一个点，不能靠画面估算实际长度。见[远移实测](verification/product/editing-stability-windows.md#extreme-track)。

## 测量距离

画布 Ctrl+M 或“信息 → 两点只读测量”，依次点击两点，读取距离、ΔX/ΔY、方向和来源。Esc 退出模式并保留已完成结果，“清除测量”移除结果。

需要精确取已知模型端点时，从“信息”开启端点捕捉，或在画布按 Ctrl+Shift+M。靠近可见走线端点、焊盘／过孔中心、圆弧端点或填充角点会出现黄色标记；未命中时仍自由取点。分别检查两点来源，不把开关开启当作每点已捕捉。几何范围见[端点捕捉](reference/board/measurement-snap.md)。

## 浏览封装库

Ctrl+L 或画布 L→B 打开独立只读库窗口，Ctrl+Shift+L 选择 LIB。进入库窗口会取消主板上尚未提交的走线预览，不会把预览写入工作副本。

库内 Ctrl+F 筛选名称，Ctrl+O 选择另一个库（不是打开 PCB）。取消选库会保留当前库、筛选和预览；“关闭当前库”会清空它们。可缩放、平移及选择图元查看字节偏移。参见[库文件框验证范围](verification/product/editing-stability-windows.md#library-dialog)。

~~~powershell
& ./pt-renew.exe --library 'D:/库/示例.LIB'
~~~

库浏览不会替换主板、放置元件或写回库。当前结构覆盖与限制见[封装库主题](topics/library.md)。

## 载入网表并检查

Ctrl+Shift+N 或画布 N→G 载入外部 NET，Ctrl+Alt+N 或 N→N 打开网络与引脚映射。选择网络高亮无歧义、无冲突的焊盘，激活节点定位。板内 NETDEF 与外部 NET 切换来源，不自动合并；换板后需重新载入外部 NET。dev 中，如果选择 NET 期间换了板图，原文件框返回的路径会被忽略。读取时可筛选已有网表；要放弃正在读取的结果并清除原外部来源，点“移除外部网表”，随后可立即选择新 NET。

~~~powershell
& ./pt-renew.exe 'D:/板图/样例.PCB' --netlist 'D:/网表/样例.NET'
~~~

dev 将启动参数中的 NET 绑定到同一次板图读取，板图成功载入后才发起网表读取。检查结果时请选中“网表与引脚映射”页，核对网络来源和状态；仅看到画布为空，不能判断有没有单独打开的 NET。

引脚映射不检查铜线导通。可从网络面板、“网络”菜单或 Ctrl+Alt+C 运行受限铜层分析；覆盖不完整时网络保持“无法确定”。诊断候选不等于断短路确认，不能用于生产放行。进一步阅读[网络与检查](topics/connectivity.md)。

## 编辑与另存：main 和 dev 源码

选择可见自由走线后，从“移动”菜单输入整数 mil 位移，或在画布按 Delete 删除；Ctrl+Z / Ctrl+Y 撤销／重做。元件内部走线及其他图元仍只读。

Ctrl+Shift+S 或“文件 → 另存为新 PCB”选择尚不存在的目标。原件和已有目标不覆盖；成功后设置保存点，历史保留。取消或失败保留修改和历史。再次另存仍要选择新文件名。Ctrl+S 覆盖保存未开放，见[编辑与另存](reference/editing/pcb-save-as.md)。

### 0.13 基础绘制：新增一段自由走线

1. Ctrl+N 或画布 F→N 新建未命名板图。空板仅在内存中，未修改时直接关闭不会写文件。也可以打开规范 CRLF 简单板（空板或仅含符合要求的七字段自由 FT）。达到 199999 条走线时，最后一个记录名额留给 `ENDPCB`，不能再新增。若入口禁用，先看文件信息区的原因。含元件、NETDEF、混合换行的板不适用；[完整条件](reference/editing/track-placement-ui.md#restricted-product-candidate)。
2. 从“放置 → 放置自由走线”进入，或在画布按 F3，或依次按 P 和 T。宽度固定 12 mil，输入已显示的铜层编号（顶层 1、底层 6），点“开始取点”。
3. 鼠标绘制建议勾选 25 mil 网格。可以同时勾选同层端点优先（10 个逻辑像素内）。开关也在“网格”菜单，Ctrl+G 只改变显示。开启任一吸附时单击两端，核对预览再确认提交。蓝色菱形代表网格，黄色方框代表端点。只开端点时，未命中仍要求精确整数。
4. 在整数取点面板输入起点和终点的 X/Y，每次点“使用此点”。核对预览后点“确认提交预览”。悬停不会改变[已选定的面板终点](reference/editing/track-placement-ui.md#panel-end-source)。改动 X 或 Y 会清除终点，需重新点“使用此点”。面板不吸附。**两项吸附均关闭时，有起点后在画布点击合法整数坐标会立即提交。** Esc 取消未提交的预览。

新增后同样使用 Ctrl+Shift+S 另存。若要核对输出，请重新打开新文件，检查路径、图元数和走线属性。该工具只放置单段自由线，不自动连接网络、避障或检查间距。

<a id="track-endpoint"></a>

### 0.14 开发版：修改单个端点或整段换层

先选中规范简单板上的一条可见自由走线。已载入和刚放置的走线都可以编辑。

- **数值修改**：用“编辑 → 编辑自由走线端点或图层”，或画布 Ctrl+E、E→T。选择起点或终点，输入新的**绝对** X、Y（±1000000 mil 内的整数），不吸附。这与移动菜单的相对位移不同。切换修改项会丢弃未确认的输入。
- **拖动单端**：建议先在“网格”菜单开启 25 mil 吸附。按住 Shift，用左键从端点附近拖出黄虚线。按下时若 10 个逻辑像素内同时有该线的两端，需放大或改用数值输入。松开时优先使用已启用的同层端点吸附，其次使用已启用的网格。未吸附时必须恰好落在合法整数坐标上，不自动舍入。核对原始落点、偏移和预览，还可手动修正 X、Y。
- **整段换层**：显示顶层和底层，用 Ctrl+E 在“修改项”选择“整段换到…”并核对目标层。仅支持在顶层 1 和底层 6 间切换，端点和宽度不变。不支持零长线换层。

点“应用修改”才产生一次历史，Esc 取消。操作不带动相邻线，不自动补过孔、重连或做 DRC，可能断开已有连接。可撤销、重做、另存新文件。未支持的板型仍可按原规则移动整线，但不能编辑单端或换层。这些修改尚未验证原 AUTOTRAX 往返。

<a id="split-track"></a>

### 0.14 开发版：打断自由走线

选中规范简单板上的可见自由走线，按画布 **Ctrl+B**、依次按 **M、B**，或选“移动 → 打断所选自由走线”。对话框预填最接近中点的线内整数坐标；若有两个同样近的点，取靠起点的那个。可以手动输入绝对 X、Y，不套用放置网格。核对前后两段再点“分成两段”。

例如 `(-200, 0) → (200, 0)` 在 `(-25, 0)` 分段后，会得到 `(-200, 0) → (-25, 0)` 和 `(-25, 0) → (200, 0)`。**这是增加一个共同端点，不是切开铜线形成间隙。** 两段仍同层同宽，之后可分别选中编辑；在共同端点处可用 Ctrl+Tab 切换重叠候选。Ctrl+Z 一次撤销整次分段，Ctrl+Y 重做。另存仍须选新文件。

端点、延长线、线外点和非整数坐标不能提交。原线内部无整数坐标（例如 `(0,0) → (4,3)`）、已达记录上限或不符合受限新增条件时命令不可用。不推断网络，也不保证与原软件的打断操作等价。

## 按需使用只读诊断

在源码工作区启用 Qt 环境后调用相应 Release 构建：

~~~powershell
& ./scripts/Enter-QtEnv.ps1
& ./build/release/pt-pcb-check.exe --track-limit 100 'D:/板图/样例.PCB'
& ./build/release/pt-library-check.exe 'D:/库/示例.LIB'
& ./build/release/pt-netlist-check.exe 'D:/网表/样例.NET' 'D:/板图/样例.PCB'
& ./build/release/pt-copper-check.exe 'D:/板图/样例.PCB' 'D:/网表/样例.NET'
~~~

dev 的 LIB 检查提供[编码摘要](reference/board/library-analysis.md#encoding-summary)，区分高位字节与显示同名碰撞。碰撞为零不证明代码页正确，有坏条目时整库的焊盘名和文字计数均为 `null`。

dev 的 PCB 检查提供[元件](reference/board/pcb-check.md#component-summary)和[自由文字](reference/board/pcb-check.md#free-text-summary)原字节摘要，可在移动或删除自由走线前后对照。文字 `copyModel` 只模拟旧对象创建，不裁剪原文。

[孔位输入摘要](reference/board/pcb-check.md#hole-summary)可与已有钻孔文件做[严格子集比对](reference/board/reverse-architecture.md#drill-compare)。仅当文件明确指定单位、绝对坐标、显式小数并与板图同原点同轴向时使用。`--checker` 指定自己构建的可信程序。匹配仅表示坐标、刀径和重复次数相同，不生成生产文件。

~~~powershell
python -I -B tools/compare_drill.py --checker ./build/release/pt-pcb-check.exe 'D:/核验副本/样例.PCB' 'D:/核验副本/样例.drl'
~~~

dev 的 NET 检查在提供 PCB 时，用 `assigned_pad_footprints` 区分[有效焊盘所属元件的封装同名、异名、名称不明及未声明](reference/board/netlist-compatibility.md#assigned-pad-footprints)。铜检查的 `pad_stacks` 按[层号、平面标志与有无孔](reference/board/copper-analysis.md#pad-stack-matrix)列出输入及实际入图数。入图不表示已确认镀通或支持负片平面。

这些是不同范围的结构或几何检查，须同时检查退出码、JSON 状态和限制。PCB 检查成功不证明原 AUTOTRAX 接受文件；NET 和铜分析的退出码也不能直接表示 DRC 通过。字段与退出码从[PCB](reference/board/pcb-check.md)、[LIB](reference/board/library-analysis.md)、[NET](reference/board/netlist-compatibility.md)、[铜分析](reference/board/copper-analysis.md)各专题查阅。

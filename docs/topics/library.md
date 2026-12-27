# 封装库与元件

[文档导航](../README.md) · [使用指南](../usage.md) · [完整资料索引](../reference-index.md)

## 先看结论

<a id="explore-ex-020"></a>

LIB 可以在独立窗口只读浏览、筛选、缩放并查看图元字节来源；PCB 内元件可以检索定位，开发版另可[预览现有元件的整数位移与增量旋转](../usage.md#component-preview)，查看原板行号、隐藏或空标签的目标坐标、方向码和坐标限位，并可[比较变换前后的铜连接](../reference/board/copper-analysis.md#component-impact)。符合[受限预检](../reference/editing/pcb-save-as.md#component-sequence)时可在窗口内切换元件连续试摆，按原板行区分实例，按试摆顺序逐步撤销或重做，从[试摆汇总](../reference/editing/pcb-save-as.md#component-summary)查看净变化并定位，关闭即丢弃。这一限制针对旧板工作副本。[独立画板](../usage.md#独立画板项目)从 0.23 起支持按目录槽和锚点引脚放置受限库封装，写出的是自有 COMP，不改旧库和旧板。

[编码摘要](../reference/board/library-analysis.md#encoding-summary)识别不同原始目录名显示成同一名称的情况。四个样本库所有已解码的目录名、焊盘名及文字都不含高位字节，不能用库文件的二进制内容猜测文本代码页。

[只读区间核验](../reference/board/library-analysis.md#library-record-ranges)能区分含续记录的封装数据与当前未引用的记录，不能证明空洞可删除。[写出设计](../reference/board/library-analysis.md#library-output-contract)限定全新目标、逐槽差分、整批失败保护和原软件重开条件。

## 旧库迁移

[3.xx 库转换](../usage.md#旧版封装库转换)从旧 12 字节记录生成新 16 字节库，先核实所有旧目录的数据范围，再重读所有新封装。它不是对源库进行增删，也不接受现有 `PCB 4 LIBRARY` 作为旧格式。输出使用新版规范目录，原目录槽和源记录号不能当成新库的放置身份。见[字段和原程序对照边界](../reference/board/reverse-architecture.md#v3-converters)。

`58a` 的合成旧库使用第 1 和 200 槽，正文反序存放。独立脚本按预期值逐字节比较九条新库物理记录（含两条脚名和一条文字续记录），`pt-library-check` 复核两项、六图元、可预览 2/2、无问题。开发配置 CLI 与离屏 GUI 长形选项的结果均为 6560 字节，SHA-256 `22b3445b069ba9733f21fedb3a07fc6bec30aa397a0b8e21f26318adf652bc43`。界面改变 DIP 选项使原检查失效，第 200 槽与首槽数据重叠时禁止另存；重选有效库才恢复。该对照不能用于推断原程序的未用字节或未知代码页。

## 原式焊盘模板表

`PADMACROFILE` 样例按名称和五整数行交替，形状 1–6 与菜单顺序对应。类型 1 的普通焊盘有孔、类型 2 的贴片或边缘焊盘无孔，原式表没有贴片所在面字段。0.47 按此子集维护临时表，不把 5／6 定位标记当作通孔；尺寸超过编辑器限制时仍能保留表记录另存。取入模板集时单独选择贴片面。每个数值按六列写出，使用 CRLF，原程序重读仍待独立对照。

`47a` 未在画面和日志中标明空表重开来源，不作为最终通过。`47b` 两组合成输入合并、重名拒绝、另存、空表重载 `merged.pad` 五项并放置，重开核对八角通孔 84×84／32、底面贴片 60×220／0 mil。未把原安装模板打包进程序或测试。

## 元件位号与备注显示

原版 `SETUP_COMP_TEXT` 和 `SETUP_STRING_DEFAULTS` 区分位号、备注及默认尺寸。0.38.2 在画布侧按元件所在面绘制定位标注，可独立隐藏、改变字高和取同侧图层颜色；只取色，不给铜层或丝印层添加文字。`382a` 离屏核对取消时画面一致，位号 120、备注 90 mil 同时可见，可切换为仅备注或全部隐藏。底层不显示正面标注，窗口内重开不重置该选项，PCB 未增加文字记录。未验证跨进程保留或原字形。

## 元件锁定

`EDIT_COMPONENT` 有自动排件的 `Locked In Place` 选项。0.38.1 的锁是新版项目会话的编辑保护，不修改未证实的原始字段。锁定时保存实例快照，事务、撤销和重做逐个核对编号、位置、转角、面、定义、位号、封装和备注。所选锁定元件仍可作为复制源，新副本另取编号。只在成功换板时清锁，锁本身不推进修订或保存点。

`381a` 实际 EXE 中 R1 锁定后不能移动或删除，仍可撤销 R2；解锁旋转、再次锁定阻止跨越历史。锁定时另存及重开再另存的文件字节一致，旋转保留，锁已清除。混合块整批拒绝、加载失败保锁另有模型测试。

## 兼容封装替换

原版 `EDIT COMPONENT` 有 `Pattern` 字段。0.38 的独立项目只提供保守的等铜孔替换：重读冻结库并核对摘要，按所选目录槽和锚点重建，再在原姿态下逐个比对引脚名、实际中心、层、外形、尺寸、钻孔与平面标志。允许引脚记录重排，拒绝几何变化。候选必须通过板界和规范重读；一次提交，保留实例身份，不重写外部 NET。库局部预览不代表实际板上丝印已通过避让检查。

离屏 `38a` 用 R1 旋转 90° 的双脚样例：孔径 32 mil 候选拒绝，30 mil 的 NEW1 取消后再确认，丝印可撤销重做。重开第 2 脚仍在 (1200, 1200) mil，原连线不变。模型另测错锚、少脚、记录逆序、过期修订和重开后再换。未以此证明底面多脚实例或原程序往返兼容。

## 第一层分析：库定义和板上实例

库定义保存可复用封装，PCB 的 COMP 保存板上实例及其几何。实例可能已修改焊盘、标签和属性，不能因封装名相同就用库覆盖板上对象。元件内部图元采用板坐标，不能在解析后重复平移或旋转。

当前 LIB 样例采用 16 字节记录、200 个目录槽；目录指针是记录号，需乘 16 得字节偏移。目录次序不保证等于数据物理次序；名称残留也不证明槽仍有效。[目录静态路径](../research/legacy/library-directory-state.md#directory-result)已证查名排除 `FFFF`、删除保留名称／计数、初始化使用双 `FFFF`、新增复用首个空槽；别名和非零保留字段仍缺证，继续严格拒绝。字符串续记录必须与相应焊盘或文字绑定。

## 第二层分析：从目录到独立预览

| 实现入口 | 职责 |
| --- | --- |
| [FootprintLibrary.h](../../src/domain/FootprintLibrary.h) | 整库快照、目录及条目状态 |
| [LegacyLibraryReader.h](../../src/io/LegacyLibraryReader.h) | 指针、范围、图元数及字段解码 |
| [LibraryBrowser.h](../../src/ui/LibraryBrowser.h) | 独立窗口、筛选、后台读取与预览 |
| [ComponentTableModel.h](../../src/application/ComponentTableModel.h) | PCB 实例筛选与定位数据 |
| [ComponentPreviewDialog.cpp](../../src/ui/ComponentPreviewDialog.cpp) | 在工作副本背景上[只读对比实例偏移](../reference/board/library-analysis.md#component-preview) |
| [InspectLibrary.cpp](../../tools/InspectLibrary.cpp) | 只读结构诊断 pt-library-check |

库与主板使用不同文档和画布。库坏头／坏指针导致整库失败；单条目含未知图元或坏续记录时拒绝该条目的部分预览，其他完整条目仍可查看。库来源显示字节偏移，PCB 来源显示文本行，不能混用。

## 第三层分析：结构证据与兼容范围

本地四个真实库共 318 个有效指针条目、8026 个图元完成当前结构检查；既有 GUI 展示 AXIAL0.4、ER28 等条目并核对来源。目录、非法记录、异步取消和窗口隔离另有合成测试。

<a id="explore-ex-018"></a>

这些结果不证明全部历史库变体、原软件逐项电气语义或逐像素一致。类型附加标志、平面连接及库锚点与板上落点的对应关系未完整恢复；字形和部分焊盘轮廓仍沿用近似预览。

[四库字段与实板对照](../reference/board/library-analysis.md#field-evidence)中，34 个实例有纯旋转配对解，20 个还存在镜像解，404 对同名焊盘孔径全部不同。不能仅靠中心对齐推断翻面或替换封装。库预览失败现在区分出错物理记录和读取上界；后者可能正是下一条目的起点。原软件选库和字段含义仍见[探索 EX-018](../exploration-backlog.md#ex-018)。

**用户入口边界。** [菜单对照](interaction.md#command-coverage)中的 L→B、L→F 只打开浏览器或只读库；库预览不能作为新增走线的工作板。主板与库窗口同时存在时，已有[焦点与禁用原因验证](../verification/product/track-placement-live-verification.md#visible-reason-live-result)，[后续双向历史与快捷键验证](../verification/product/editing-stability-windows.md#focus)还覆盖在库窗口操作时主板有可撤销及可重做历史。[库文件框交互](../verification/product/editing-stability-windows.md#library-dialog)区分主窗的 Ctrl+Shift+L 与库内的 Ctrl+O，已核空库原生选入及已有库时取消；选入路径以选择信号和实际库摘要为准，不只看文件名框。未覆盖的窗口命令继续由 [EX-029](../exploration-backlog.md#ex-029) 跟踪。

## 下一步怎样推进

<a id="explore-ex-019"></a>

独立项目可框选自制新库。“库维护”把可完整解码条目的有效成员记录原样移入新文件，支持合并、改名、移除、撤销及紧凑另存；不保留目录残留，不回写输入，未验证原程序兼容。

[实例设计与合成对照](../reference/board/library-analysis.md#instance-contract)明确了放置、替换和整组编辑的边界。只对库局部坐标应用一次显式锚点变换；已载入 COMP 从板上绝对坐标做增量变换。替换必须保留实例改动并按引脚名核对归属，不能按目录次序或几何邻近配对。预览取消不动历史，提交须能整组撤销。

这些是设计条件，不是已经开放的操作。下一步仍需原软件导出、层和方向等字段证据及完整实例写出往返；引脚名匹配不能证明移动后仍与原走线连接。

## 按需深入

- [LIB 二进制布局与浏览](../reference/board/library-analysis.md)：字段、失败策略、CLI 和原验收。
- [LIB 目录状态的静态路径与残留边界](../research/legacy/library-directory-state.md)：删除／初始化／复用与改名、压缩副作用、分类工具及剩余未知。
- [板图模型](board.md)：COMP 和来源。
- [选择与定位](interaction.md)、[编辑与保存](editing.md)：后续放置需要遵循的交互及历史边界。

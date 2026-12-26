# 命令、视图与测量

[文档导航](../README.md) · [操作指南](../usage.md) · [完整资料索引](../reference-index.md)

## 先看结论

鼠标菜单、现代快捷键和画布内旧式字母入口共用命令模型。查看、选择、定位、两点测量及可选端点捕捉已有实现；文字输入保持局部焦点语义，未实现业务继续显示禁用状态。

<a id="command-coverage"></a>

## 17 个菜单逐项对照

按 0.14 开发版默认配置的[命令目录](../../src/application/CommandCatalog.cpp)统计：82 个不同命令，46 个已接入，36 个标为“未实现”。0.14 RC1 不含后续的只读元件位移预览。0.13 合并版没有连续折线、单端编辑、换层、分段或框选编辑；0.12 标签不开放新建、走线新增和放置吸附。仅计菜单命令，不计面板按钮、命令行工具或旧软件的全部命令。已接入项也可能因焦点、图层、文档或选择条件暂时禁用。

| 菜单 | 已接入 | 仍是占位 |
| --- | --- | --- |
| B 块操作 | [框选、移动、复制、合并和删除规范简单板自由走线](../usage.md#block-move) | 读取、写出块 |
| C 当前 | — | 当前图层、线宽、焊盘和过孔参数 |
| D 删除 | 删除所选自由走线 | 圆弧、元件、焊盘、过孔 |
| E 编辑 | 撤销、重做、取消工具／清除选择、切换重叠图元、[修改单个走线端点或换层](../usage.md#track-endpoint) | 圆弧、元件、焊盘、文字编辑 |
| F 文件 | [打开独立画板项目（Ctrl+Alt+B）](board.md#独立画板开发阶段015)、新建／打开／关闭旧板工作副本、另存为新 PCB、退出 | 覆盖保存 |
| G 网格 | 显示网格、放置及拖动端点时吸附 25 mil 网格及同层走线端点 | — |
| H 高亮 | 清除网络焊盘高亮 | 高亮连接、高亮网络命令 |
| I 信息 | 板图信息、图元属性、两点测量、端点捕捉、清除测量、测量结果、元件列表、关于 | 板图尺寸命令 |
| J 跳转 | 元件检索定位、原点 | 跳转到网络命令 |
| L 封装库 | 只读浏览、打开 LIB | 添加封装、合并库 |
| M 移动 | 整段移动所选自由走线、[按整数坐标打断](../usage.md#split-track)、[只读预览元件位移与旋转](../usage.md#component-preview) | 移动元件／焊盘 |
| N 网络 | 加载、浏览、移除外部网表、受限铜分析 | DRC、自动布局、布线 |
| P 放置 | [受限单段自由走线](editing.md)（0.13 起）、[同层折线](../usage.md#polyline)（0.14 开发版） | 圆弧、元件、填充、焊盘、文字、过孔 |
| R 重复 | — | 重复上一操作 |
| S 设置 | 图层显隐面板 | 快捷键与宏、编辑选项 |
| U 恢复 | — | 原式恢复删除 |
| Z 视图 | 重绘、放大、缩小、居中、恢复默认视图 | — |

例如，网表面板可以选网高亮和按节点定位，不代表 H、J 中的专门命令已开放。Ctrl+Z 能撤销删除，也不等于实现了原软件的 U 命令。生产输出等不在此命令目录的缺口见[能力概览](../../PROGRESS.md#remaining)。

## 第一层分析：从操作意图到命令

原软件有 17 个一级菜单，TRAXEDIT.MNU / KEY 体现菜单及按键序列。重建时保留用户的操作路径，再将同一业务绑定到统一命令与 QAction。例如文件加载的鼠标入口、Ctrl+O 和画布 F→L 调用相同功能。

一个命令是否可用由当前文档、选择、活动工具及能力门决定。旧式字母只在画布焦点中解释；文本框里的 F/P/T、撤销或取消仍应服从文本及窗口上下文。画布 F3、P→T 和菜单调用同一受限新增命令；并非所有板图都可用，见[编辑主题](editing.md)。

原版 `TRAXEDIT.MNU` 的 `ZOOM` 包含 Pan、Expand、Contract、All 等命令。独立项目在 0.21 起也能平移、缩放、回到全板。[视口变换](../../src/ui/StudioViewport.h)以板坐标记录中心，统一映射画图、点击与悬停；缩放范围为适配比例的 0.125–64 倍，中心限制在板内。改变窗口大小保留视口中心，换板和改变板尺寸重新适配。导航不改变修订或撤销栈。

独立窗口的 O 设浮动原点、A 切换坐标、J 跳转、Home 居中以及画布设置都只改变视图；坐标记录始终是原点不变的整数 mil。颜色修改只在“应用”后生效，网格、铜和丝印等与主工作板配色分离。边缘自动平移仅在画布聚焦且存在待定点时运行。详见[独立画板操作](../usage.md#独立画板项目)。

独立画板从 0.35 起支持[参数宏](../../src/application/StudioMacros.cpp)，区别于旧板的 S 菜单占位和[原版 KEY 调度](../research/legacy/legacy-menu-keypath.md)。`.ptkeys` 的第 1 版按现有工具、层及网格的下拉顺序编码，扩展工具时不能改变已有索引。快捷键只在画布聚焦且独立窗口为当前模态窗时回放，不捕获桌面输入。

离屏验收 `35a` 回放未生效，`35b` 查明输入框和独立窗口均未获焦。仅在离屏驱动中恢复活动窗口后，`35c` 宏交互通过，但开发配置 `NavigationTests::componentMovePreviewIsReadOnly` 在关闭旧板预览后丢失选中元件，故未采信整轮。`35d` 不改断言，旧板该项独立复测 10 次通过，双配置各 30/30；原失败原因未确定。实际 EXE 中输入框 Ctrl+3 不改参数，画布 Ctrl+3 恢复底层、25 mil 网格和 36 mil 线宽，另存并重开得到第 6 层、宽 36 mil 的 FT。此处不代表原生桌面焦点已实测。

原版 `SETUP_OPTIONS` 有 `Question Delete`。0.35.1 起独立画板的单项删除共用确认入口，询问期间以对象清单行和项目修订锁定目标，实际删除前再校验修订。离屏 `351a` 覆盖设置取消、画布 Delete 取消与确认、元件按钮和项目检查清单、关闭询问以及撤销恢复，重开保留 R1 和一条走线。该选项不影响旧板或整块删除。

原版 `GRIDS` 分开设置 `Snap Grid` 和 `Visible Grid`。独立窗口默认显示间距随吸附变化；两者可独立调整。画布按视口范围绘制网格线，过密省略显示但不改变模型吸附。宏保留原三档 `studioGrid` 索引，自定义值用 `snapGridMil`，不依赖本次窗口动态增加的下拉项顺序。

`36a` 的开发配置再次出现 `24a` 的 `moveMenuKeepsTarget(move-ok)` 焦点失败：已找到模态框，焦点仍在画布，整轮不作为通过依据。离屏测试改为先限时等待移动窗和元件预览窗自然激活，保留焦点、提交与选择断言，不在测试中替产品设置初始焦点。`36b` 移动菜单与元件预览在两配置下各独立复测 10 次，双配置全量各 30/30；专项日志没有记录提前进入等待，不能断言找到了原失败的唯一原因。离屏画板按 37 mil 吸附、200 mil 显示，切预设后用 Ctrl+1 恢复；隐藏网格仍能放线，显示间距设为 1 mil 时过密隐藏。两条线重开后四个端点的八个坐标均为 37 的倍数。

## 第二层分析：视口、选择和测量分开

| 行为 | 改变的状态 | 保持的边界 |
| --- | --- | --- |
| 缩放、平移、图层显隐 | 视口和可见对象 | 不改文件几何 |
| 选择、重叠切换、属性 | 当前文档内的图元引用 | 来源随文档有效，隐藏／换图后失效 |
| 元件检索、节点定位 | 视图中心与选择 | 不移动元件、不自动打开隐藏层 |
| [元件位移与旋转预览](../reference/board/library-analysis.md#component-preview) | 独立视图内切换元件，比较位移、转角、轮廓与铜连接；通过后点“从目标继续预览”可保留本步 | 撤销、重做按全板试摆顺序自动选件；汇总中按 Enter 定位到试摆元件，单击行仅选中；整板复核只看已接受布局，回放后作废；换件丢弃未继续的目标；重置清试摆历史；切网表来源关闭，不改变工作板、主画布或工作板历史 |
| 两点测量 | 点、距离、角度及来源 | 自由屏幕取点可有像素误差 |
| 几何端点捕捉 | 本次取点使用的模型坐标 | 不捕捉文字、网格或推测交点 |

单击选择容差为 6 个 Qt 逻辑像素；[框选走线](../reference/editing/pcb-save-as.md#block-move)只比较两个端点与矩形，不加单击容差；测量捕捉半径为 10 个 Qt 逻辑像素，再换算成板坐标。捕捉开关开启不保证每个点都已捕捉，面板分别记录两端真实来源。

| 代码入口 | 职责 |
| --- | --- |
| [CommandCatalog.h](../../src/application/CommandCatalog.h) | 命令目录与共享能力门 |
| [MainWindow.h](../../src/ui/MainWindow.h) | 命令可用状态与派发 |
| [BoardCanvas.h](../../src/ui/BoardCanvas.h) | 视口、焦点、选择和取点 |
| [EndpointSnapIndex.h](../../src/geometry/EndpointSnapIndex.h) | 模型候选查询，不创建图元控件 |
| [Measurement.h](../../src/domain/Measurement.h) | 两点坐标与来源 |

## 第三层分析：怎样判断操作正确

既有真实 GUI 已核对菜单、选择、测量和捕捉；合成 300/400/500 几何得到 500.00 mil，隐藏目标层后回到自由取点。键盘焦点、菜单状态和失效清理由 Qt 事件测试覆盖。各阶段的 GUI 和自动测试分别计数，不能把某次工具文字回执当作操作后验。

<a id="explore-ex-027"></a>

文字按近似边界选择，八角／圆角焊盘仍有近似轮廓。[40 万端点对照](../reference/board/measurement-snap.md#column-cost)显示同列捕捉可通过列内二分缩短查询，但部分分布建索引变慢；不代表最大板图的帧率、延迟或制造测量精度。

[大板规模验证结论](../verification/product/editing-stability-windows.md#scale-results)。[单次解析与载入实测](../verification/product/editing-stability-windows.md#load-policy-cost)已区分后台和主线程发布，满板不再开放无法写出的新增操作。[编辑时复用映射](../verification/product/editing-stability-windows.md#edit-remap)降低同步耗时。[画布分项实测](../verification/product/editing-stability-windows.md#canvas-cost)：命中索引按层收集，逆绘制顺序轮选；端点索引在首次捕捉时建立。大板满足条件时复用未变化的底图，选择、测量、放置和网络高亮仍逐次绘制。缩放、平移和编辑后仍须重绘。dev 在文档安装时对不少于 5000 条的走线或焊盘列表按原序分块，跳过视口外的块；[含文字和分数倍率拖动](../verification/product/editing-stability-windows.md#pan-cost)仍走直绘，整板入镜或空间乱序时收益较小。加载时[菜单和定位](../reference/editing/mainwindow-load-lifecycle.md#loading-menu-status)不再覆盖持续提示。历史[空行填充板对照](../verification/product/parallel-save-hardening-live.md#ex030-cli-natural-window)只测了加载信号间隔；默认布局下拖动分隔条虽能避开文件菜单，也会缩短页签，[Windows 实测](../verification/product/editing-stability-windows.md#timing)证实缩窄后实际出现标题省略，不能据 UIA 仍返回全名判为未裁切。

## 下一步怎样推进

随新工具补充焦点、取消、换图和隐藏层规则，再验证不同入口是否到达同一命令。大型板图仍需测量实际交互性能；[放置取点](../reference/editing/free-track-creation-design.md#point-contract)中的端点和 25 mil 网格吸附不适用于整线移动或测量。

## 按需深入

- [初期菜单模型](../reference/board/reverse-architecture.md)、[原菜单与宏路径](../research/legacy/legacy-menu-keypath.md)。
- [选择与属性](../reference/board/selection-inspector.md)、[检索定位与测量](../reference/board/navigation-measure.md)。
- [端点捕捉](../reference/board/measurement-snap.md)：候选规则、来源与实测。

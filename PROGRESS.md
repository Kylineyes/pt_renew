# 当前能力概览

PT Renew 的开发版可以查看旧板、测量、核对网表、编辑自由走线并另存新文件。**可以做有限的板图修改，不能代替完整 PCB 设计和生产工具。**

[操作指南](docs/usage.md) · [菜单逐项对照](docs/topics/interaction.md#command-coverage) · [开放问题](docs/exploration-backlog.md) · [接手开发](HANDOFF.md)

按 **Ctrl+Alt+B** 打开[独立画板](docs/topics/board.md#独立画板开发阶段015)。独立项目可另存为新 PCB，不改变旧工作板的编辑权限。源码标签与公开下载包分开管理。

## 按版本选择

独立项目的能力按首次引入版本列出，各行限制只描述对应版本。

| 引入版本 | 新增功能 | 操作范围 | 限制 |
| --- | --- | --- | --- |
| 0.128 两编辑器 | [统一历史事务](docs/topics/editing.md#统一历史事务) | 共用提交、分支截断、保存点与撤销重做逻辑 | 两窗口不共享数据或撤销栈 |
| 0.127 主窗口 | [受保护保存](docs/usage.md#主窗口受保护保存) | Ctrl+S 备份旧版后更新本窗口创建的最近副本 | 不覆盖输入；身份、路径、内容改变均拒绝 |
| 0.126 主窗口 | [自动布线](docs/usage.md#旧板自动布线) | N → R 分轮搜索、预览、整批追加走线与必要过孔 | 不拆旧线，输入不能有过孔 |
| 0.125 主窗口 | [自动布局](docs/usage.md#旧板自动布局) | N → P 按外部 NET 搜索空位，锁定、预览与整批平移 | 受限封装，须保持引脚连接 |
| 0.124 主窗口 | [按当前参数放线](docs/usage.md#旧板按当前参数放线) | C → L / T 设置层与线宽，P → W 放置六字段单段 FT | 带板框、无活动网表，几何保护不核网属 |
| 0.123 主窗口 | [库元件放置与删除](docs/usage.md#旧板放置与删除库元件) | 选槽、锚定、四向旋转与整件删除 | 仅隔离元件，放置需板框，无活动 NET |
| 0.122 主窗口 | [盘孔增删](docs/usage.md#旧板盘孔放置与删除) | 默认参数、放置和删除隔离自由盘孔 | 含宽外框复核，不删除已接线对象 |
| 0.121 主窗口 | [自由丝印增删](docs/usage.md#旧板自由丝印增删) | 顶底丝印弧、填充、文字的放置和确认删除 | 无 NETDEF，按精确记录区间另存 |
| 0.120 库维护 | [封装丝印编辑](docs/usage.md#编辑封装丝印) | 直线、填充、圆弧的增删改与撤销 | 不改铜层及引脚 |
| 0.119 主窗口 | [添加与合并封装](docs/usage.md#从主窗口建库和合并) | 从空列表建库、添加首脚、合并及撤销 | 另存新 LIB，不改原库 |
| 0.118 库维护 | [封装引脚编辑](docs/usage.md#编辑封装引脚) | 改脚号与几何、增删和撤销 | 仅完整受支持的封装副本，另存新库 |
| 0.117 库维护 | [按名称单独合并](docs/usage.md#按封装名合并库) | 提取独立完整项，保留有效成员字节 | 不复制残留，不写源库 |
| 0.116 独立画板 | [已接线元件联合排件与重布](docs/usage.md#已接线元件联合排件与重布) | 全板拆线、四向试转、重布及前后规则复核 | 走线严格缩短、过孔不增加，整批确认 |
| 0.115 主窗口 | [主画布图层配色](docs/usage.md#主画布图层配色) | 13 层及背景、网格、飞线和高亮 | 同步图层色块，不改显隐或输出 |
| 0.114 主窗口 | [菜单配色](docs/usage.md#主窗口菜单配色) | 背景、文字、边线和阴影边 | 对比度保护，可恢复默认 |
| 0.113 主窗口 | [按数量恢复走线](docs/usage.md#主画布恢复删除走线) | 单条和框选删除、恢复时按身份归并 | 保留中间修改，整批可撤销 |
| 0.112 主窗口 | [重复放置走线](docs/usage.md#主画布重复放置走线) | 单段模板、累计偏移与末份续放 | 规范简单板，整批撤销 |
| 0.111 主窗口 | [主画布 KEY 宏](docs/usage.md#主画布原式-key-宏) | 维护、合并和绑定旧板适用的原式命令 | 不覆盖内置键，不自动确认或删除 |
| 0.110 主窗口 | [编辑选项与重绘](docs/usage.md#主窗口编辑选项) | 删除前询问、六类草图与状态提示 | 单线确认绑定原选择，选项不改板图 |
| 0.109 独立画板 | [KEY 预填画布设置](docs/usage.md#key-预填画布设置) | 光标、交互、六类草图、位号与备注显示 | 同一窗口确认，冲突不执行 |
| 0.108 独立画板 | [四向试转排件](docs/usage.md#按网表搜索网格空位) | 联合比较方向与位置，重读复算引脚包围框 | 不翻面，锁定与接触保护仍生效 |
| 0.107 独立画板 | [KEY 按目标跳转](docs/usage.md#key-按目标跳转) | 按类别匹配名称或输入绝对／相对坐标 | 目标确认后居中，越界拒绝 |
| 0.106 独立画板 | [避障排件](docs/usage.md#按网表搜索网格空位) | 保护已接触元件，绕开固定图元、禁布区及多边形板边 | 不移动线路，不保证全局最优 |
| 0.105 独立画板 | [宏按数量恢复删除](docs/usage.md#按数量恢复删除) | 5000 项删除栈、按可用数预填 | 不回退中间绘制，不替代撤销 |
| 0.104 独立画板 | [闪烁吸附十字](docs/usage.md#光标与平移) | 十字模式可选闪烁，失焦暂停 | 不隐藏系统指针 |
| 0.103 主窗口 | [自由丝印填充](docs/usage.md#旧板自由丝印填充) | 移动或改矩形宽高，保留两轴原始角点次序 | 仅 7／8 层自由 FF |
| 0.102 主窗口 | [隔离自由过孔](docs/usage.md#旧板隔离自由过孔) | 移动中心、修改外径和孔径、逐词另存 | 不移已接线过孔或元件内 CV |
| 0.101 主窗口 | [旧板隔离自由走线改宽](docs/usage.md#旧板隔离自由走线改宽) | FT 第五词独立编辑与精确另存 | 非零长信号线，原位与目标均需隔离 |
| 0.100 独立画板 | [按网表搜索网格空位](docs/usage.md#按网表搜索网格空位) | 按真实引脚偏移选择新锚点，保留锁和间距 | 仅含元件的矩形板，估算非布线长度 |
| 0.99 独立画板 | [连续布线换层加孔](docs/usage.md#连续布线换层加孔) | 自动补孔或只用已有贯穿孔 | 缺孔整条拒绝，保留贴片保护 |
| 0.98 独立画板 | [PAD 按名称合并](docs/usage.md#原式-pad-定义维护) | 选择单条追加并预览尺寸 | 拒绝重名，不改源表 |
| 0.97 独立画板 | [原式 PAD 定义维护](docs/usage.md#原式-pad-定义维护) | 新建、原位改名和编辑、确认清空临时表 | 定位标记只保存，不转为电气焊盘 |
| 0.96 独立画板 | [草图重绘](docs/usage.md#草图重绘) | 弧、填充、盘、文字、线、孔独立选择 | 仅显示，不影响图元几何和写出 |
| 0.95 独立画板 | [KEY 重复放置](docs/usage.md#key-重复放置) | 默认数量、有符号偏移与单次指定数量 | 确认后整批一次撤销 |
| 0.94 独立画板 | [KEY 编辑字段预填](docs/usage.md#key-编辑字段预填) | 走线、弧、盘、孔、文字及元件属性 | 只打开已选对象的属性框，人工确认 |
| 0.93 独立画板 | [KEY 共享队列](docs/usage.md#key-共享队列) | 连续触发按序执行、按展开键数释放容量 | 2000 键，交互宏不混排，失焦不续跑 |
| 0.92 独立画板 | [KEY 定位与选择合并](docs/usage.md#key-定位与选择合并) | 按名称或键查找，带入嵌套依赖 | 预览新增项，拒绝改变原有调用 |
| 0.91 独立画板 | [KEY 文字放置](docs/usage.md#key-文字放置) | 只读试放转属性、嵌套字高和正文 | 独立确认，取消不写板 |
| 0.90 独立画板 | [KEY 菜单与参数调度](docs/usage.md#原式-key-菜单和参数调度) | 嵌套数值命令、网格、选层、缩放与终端窗口 | 只消费局部语义操作，不自动确认 |
| 0.89 独立画板 | [贴片引出到电源／地](docs/usage.md#贴片引出到电源和地) | 同组一孔，重建平面并复核铜归属 | 矩形板四向引线，定义独立保存 |
| 0.88 独立画板 | [布后六轮优化](docs/usage.md#布后分轮优化) | 减孔、回路、折返、双端支路、孔对、圆弧替换 | 已接通网络，逐步核对后合为一笔 |
| 0.87 独立画板 | [分轮寻路](docs/usage.md#分轮寻路) | 预布处理、记忆、水平垂直、L/Z/C、任意节点和迷宫 | 分轮统计，整批确认，不承诺复现原机路径 |
| 0.86 配套工具 | [原式 NET 与 EDIF 往返](docs/usage.md#网表格式转换) | 逐元件保留三空行或紧凑声明 | 不接受其它未解释元数据 |
| 0.85 配套工具 | [PADS 实例封装选择](docs/usage.md#pads-封装与实例) | 按实例索引取轮廓和焊盘，核对门脚 | 有意区别原版忽略选型的样本行为 |
| 0.84 配套工具 | [PADS 原式门组与多封装](docs/usage.md#pads-门和多封装候选) | 三类附加计数、按实例索引选择后映射 | 不自动交换引脚，不推断隐式网 |
| 0.83 配套工具 | [从带板图 ASC 提取 NET](docs/usage.md#pads-网表段转-net) | 识别前置几何段，独立提取端点关系 | 不把网表声明当成物理连接 |
| 0.82 配套工具 | [PADS 封装与实例](docs/usage.md#pads-封装与实例) | 多实例、焊盘堆叠、标注、轮廓、旋转镜像与路由端点 | 逐脚声明，未解释的形状或过孔不转换 |
| 0.81 配套工具 | [PADS 文字转 FS](docs/usage.md#pads-线图转-pcb) | 四向文字、镜像、完整正文，允许纯文字输入 | 仅 7/8 层可打印 ASCII |
| 0.80 配套工具 | [PADS 实体路由](docs/usage.md#pads-线图转-pcb) | R/P 点列、信号宽度、跨对象分层及原程序对照 | 只接受同层完整路径，不推断过孔尺寸 |
| 0.79 配套工具 | [PADS2PCB 原式几何](docs/usage.md#pads-线图转-pcb) | 全局原点、对象偏移、整圆、线图第七词 | 仅精确坐标，补写 ENDPCB |
| 0.78 配套工具 | [PADS 带路由点列转 NET](docs/usage.md#pads-网表段转-net) | 核对每对端点至 T31，按原式排列声明 | 只生成网表，不写物理线 |
| 0.77 配套工具 | [SCHEMA 原式转换](docs/usage.md#schema-转-net) | 无名网、位号排序、保留行与分节映射 | 显式启用；自动命名冲突拒绝 |
| 0.76 主窗口 | [自由焊盘直接编辑](docs/usage.md#旧板自由焊盘编辑) | 位置、尺寸、隔离、孔环和板边检查 | 保留孔径、层、形状、标志和盘名，不改元件脚 |
| 0.75 主窗口 | [自由丝印圆弧编辑](docs/usage.md#旧板自由丝印编辑) | 圆心、半径、象限、线宽，与文字共用历史 | 不编辑铜弧或元件内部圆弧 |
| 0.74 主窗口 | [自由丝印文字编辑](docs/usage.md#旧板自由丝印编辑) | 正文、位置、方向、字高、笔画及另存 | 只改 7/8 层自由文字，保持镜像和层 |
| 0.73 主窗口 | [带板框的旧板元件编辑](docs/usage.md#旧板元件直接编辑) | 共用 DRC 的单闭环识别和板边检查 | 板框中心线至焊盘外框、走线至少 10 mil |
| 0.72 主窗口 | [旧板编辑核验完整 NET 声明](docs/usage.md#旧板元件直接编辑) | 允许元件声明顺序与板图不同 | 位号、封装、备注须逐项匹配 |
| 0.71 主窗口 | [受检通孔元件变换](docs/usage.md#旧板元件直接编辑) | 第 13 层圆形和矩形通孔，可混合顶层矩形贴片 | 全板隔离，孔环每侧至少 5 mil，理想镀通假设 |
| 0.70 配套工具 | [PADS 线图转 PCB](docs/usage.md#pads-线图转-pcb) | DAT 映射层、板框与开放或闭合线 | 仅 MILS 线图，不含器件和路由段 |
| 0.69 配套工具 | [PADS 网表段转 NET](docs/usage.md#pads-网表段转-net) | 单封装类型、位号、信号端点对与分节映射 | 不含物理路由记录 |
| 0.68 配套工具 | [SCHEMA 转 NET](docs/usage.md#schema-转-net) | 八行元件、连接组、可选封装映射 | 明确子集，拒绝未知附加行 |
| 0.67 主窗口 | [单条待布连接高亮](docs/usage.md#单条待布连接高亮) | H → C，按网名或引脚筛选、居中、清除 | 六层铜模型飞线，不替代 DRC |
| 0.66 光绘查看器 | [普通与封装 PostScript](docs/usage.md#光绘图纸-ps-和-eps) | 自定义纸幅，保留轮廓与明暗顺序 | 白底等比复核图，无设备实测 |
| 0.65 光绘查看器 | [光绘网格与原点](docs/usage.md#光绘网格与原点) | 显示网格、显式坐标吸附、整图平移归零 | 基于中心线和闪光中心，非铜面边界 |
| 0.64 光绘查看器 | [同类图元批量换码](docs/usage.md#光绘编辑副本) | 同极性与同 D 码的闪光或描线 | 不跨极性，不改位置 |
| 0.63 配套工具 | [2NET 风格封装映射](docs/usage.md#2net-风格封装映射) | EDIF 转 NET 可选通用段和 EDIF 段 | 显式选择映射表，不推断引脚兼容性 |
| 0.62 光绘查看器 | [按格式另存](docs/usage.md#光绘另存格式) | 单位换算、位数、抑零、增量、G54、空移和换行 | 拒绝精度损失，强制 FS，不优化图元次序 |
| 0.61 光绘查看器 | [光绘块操作](docs/usage.md#光绘块操作) | 移动复制、内外删除、另存和偏移读入 | 整图元、同单位同光圈，跨界保留 |
| 0.60 光绘查看器 | [光绘编辑副本](docs/usage.md#光绘编辑副本) | 放置、移动、编辑、删除、撤销重做及另存 | 3000 图元内，不保留原始空移、格式和注释 |
| 0.59 光绘查看器 | [光绘格式与行程](docs/usage.md#光绘查看器) | FS 位数、绝对或增量、前后抑零、G54、开关光距离 | 必须显式声明，非机床工时 |
| 0.58 配套工具 | [3.xx 封装库转 PCB 4 LIBRARY](docs/usage.md#旧版封装库转换) | 工程输出或 pt-v3-convert，逐项检查另存 | 静态映射及合成库子集，无原库程序输出对照 |
| 0.57 配套工具 | [3.xx 板图转 PCB FILE 4](docs/usage.md#旧版板图转换) | 工程输出或 pt-v3-convert，元件、文字和图元 | 已核对的 ASCII 子集，隐藏值规范化，不覆盖原板 |
| 0.56.1 独立项目 | DRC 联检有效内平面 | 直连、热桥、经孔接入、避空与板边，摘要失效保护 | 不改变六层飞线或原板平面字段 |
| 0.56 两类画板 | 全板 DRC、问题定位和报告 | 线、孔、板边、禁布、六类铜距、NET、额外引脚与分离子网 | 未覆盖的模型明确列为未判定，非工艺放行 |
| 0.55 主窗口 | 旧板元件直接位移与旋转 | 外部 NET 预检、精确逐词补丁、工作副本历史及另存 | 仅受支持的隔离顶层矩形贴片板；不覆盖原件 |
| 0.54.1 独立项目 | KEY 手动入口和文本试放 | 不占用系统保留键；退出必须人工确认 | 文本仅进入专用只读试放区 |
| 0.54 独立项目 | 高亮网引脚清单与拆线 | 导出清单、试拆、确认与整批撤销 | 不删除元件、焊盘或未确定归属的铜 |
| 0.53.2 宏工具 | KEY 全表诊断 | 画布队列预览及只读 pt-key-check | 数量和展开结果不是旧版运行证明 |
| 0.53.1 独立项目 | KEY 选中对象指令 | 类型校验、打开对应属性、确认删除 | 不自动回答确认，不执行组合删除 |
| 0.53 独立项目 | 信号层走线精确打断 | 选择工具、Ctrl+B 或 KEY 对应序列 | 仅内部整数点，不更改网表 |
| 0.52.2 主窗口 | 网络检索、高亮与跳转 | H→N、J→N 共用引脚映射 | 可见且唯一的引脚，不是铜接触判定 |
| 0.52.1 主窗口 | 板图尺寸与报告另存 | 板框层自由线中心范围、全图预览范围，mil 和 mm | 不判定板框闭合或生产尺寸 |
| 0.52 主窗口 | B 菜单读写规范 PCB 走线块 | 保留坐标导出、整数偏移插入、整批历史 | 仅 12 mil 顶底层七字段规范简单板 |
| 0.51.1 独立项目 | 原式 KEY 录制与编辑 | 新建、改名改键、删除、逐键文本、Ctrl+End 结束 | 仅在明确启用的输入区录制 |
| 0.51 独立项目 | KEY 按键队列与嵌套调度 | 10 层、2000 键、逐指令上下文复核 | 超限或未适配序列只预览，未模拟桌面输入 |
| 0.50 独立项目 | 读写 PCB FILE 4 图元块 | 框内另存无板框 PCB、原点偏移预览、整块插入 | 非原位改写，含未解释字段的块拒绝 |
| 0.49 独立项目 | 逐网 DRC 复核报告 | 额外引脚、分离子网明细、异网正间距不足 | 不确定时停止归属推断，非完整制造 DRC |
| 0.48.1 配套工具 | 扁平 EDIF 2.0.0 转 NET | 解析显式实例和端口引用，校验并另存 | 单库顶层子集，非通用原理图导入 |
| 0.48 配套工具 | Protel NET 转 EDIF 2.0.0 | 工程输出或 pt-net-convert，保留显式引脚关系 | 无原理图方向，不猜测缺失位号或附加字段 |
| 0.47.1 独立项目 | KEYMACROFILE 原式宏表 | 读写、合并和画布内语义适配 | 仅执行明确映射，保留其他定义不执行 |
| 0.47 独立项目 | PADMACROFILE 模板兼容 | 载入、合并、保留六类形状、导入可放置项和另存 | 未验证原程序重读，大尺寸和定位标记不转电气焊盘 |
| 0.46 工程输出 | 钻孔按 TOL 匹配 | T01–T99，NC、CSV、TOL 共用编号 | 明确按整数 mil 输入，不替代孔径 |
| 0.45.2 工程输出 | Gerber 按 APT 精确选码 | 圆形和矩形光圈、形状尺寸及用途复核 | 不猜测公差、特殊形状或光圈孔 |
| 0.45.1 光绘工具 | APT 光圈表维护 | 编辑、载入、合并、删除、清空、撤销及规范另存 | 独立表，不替换已有光绘图元 |
| 0.45 独立项目 | Gerber 光绘查看器 | 文件解析、极性叠绘、光圈高亮、统计、缩放和平移 | RS-274X 明确子集，不能代替第三方 CAM |
| 0.44.2 独立项目 | 内平面 Gerber 复核 | 明暗极性、避空、四桥热焊盘，毫米及英寸 | 不是旧版负片设备指令，钻孔另存 |
| 0.44.1 独立项目 | 四桥热焊盘 | 地层和电源层分别指定桥宽，独立定义可重开 | 仅同网圆形通孔引脚；过孔仍直连 |
| 0.44 独立项目 | 电源和地内平面定义 | 双层分配、直连孔和避空、摘要绑定另存 | 独立复核，不写旧标志，不影响六层飞线 |
| 0.43.3 独立项目 | 往返过孔对消除 | 单线跨层桥回到两端原层，间距及铜归属重验 | 每次一对，不处理分支和多段桥 |
| 0.43.2 独立项目 | 悬空支路剪除 | 非引脚叶端逐段回溯、引脚重验 | 只支持明确端点，不识别有意测试支路 |
| 0.43.1 独立项目 | 网络回路消除 | 等宽单层端点图，预览清单、铜复核和整批撤销 | 不用于设计要求的并联或冗余铜 |
| 0.43 独立项目 | 自动拆线重布 | 单网或全板，先在副本试拆并复核，再整批替换 | 只拆明确归属的端点连线和换层过孔 |
| 0.42 独立项目 | External Plane 网格铺铜 | 六个信号层，框选、避让、隔离或接网、剔除未接网片段 | 静态正片走线，不是负片平面或热焊盘 |
| 0.41.2 独立项目 | 逐层布线方向 | 六层任选，不用／不限／偏水平／偏垂直 | 方向是代价偏好，不是硬性限向 |
| 0.41.1 独立项目 | 路由时优先减少过孔 | 逐连接先比较换层次数，再比较路径代价 | 不拆已有过孔，不保证全局最优 |
| 0.41 独立项目 | 冗余走线整理 | 同层等宽重复线与单线完全覆盖的短线 | 不做回路剪枝或自动拆线 |
| 0.40.1 独立项目 | 未锁定元件对齐网格 | 锚点取整、预览及整批撤销 | 仅含元件的矩形板，冲突时整批拒绝 |
| 0.40 独立项目 | 按网表优化排件 | 交换未锁定锚点、预览估算和批量撤销 | 仅含元件的矩形板，不保证全局最优 |
| 0.39 独立项目 | 图层叠加复核和测距 | 11 个已支持层、可见端点捕捉、窗口内记住组合 | 只读快照，不改变编辑层与工程输出 |
| 0.38.2 独立项目 | 元件位号和备注显示 | 独立字高、隐藏和同侧图层取色 | 仅供画布定位，不生成铜或丝印 |
| 0.38.1 独立项目 | 元件锁定 | 单项、混合块及历史操作统一保护 | 本项目会话内生效，不写入板图 |
| 0.38 独立项目 | 兼容封装替换 | 逐脚比对板上铜孔几何，保留位号和姿态 | 不支持改变引脚几何或自动改写 NET |
| 0.37.2 独立项目 | 逐网长度和小计 | 已布中心线、剩余飞线，mil 与 mm | 不计孔深、焊盘和填充，不代表信号路径 |
| 0.37.1 独立项目 | 查找并跳转到网络引脚 | 按网名、位号、引脚或文字筛选 | 网络只列当前层可见且唯一映射的节点 |
| 0.37 独立项目 | 按实际铜连接生成 NET | 预览、另存并可重新映射元件引脚 | 不恢复设计意图，接触不确定时拒绝 |
| 0.36.1 独立项目 | 放置默认值 | 网格、线、孔、独立圆弧与自由文字，另存和载入 | 手动复用 `.ptdefaults`，不改已有对象 |
| 0.36 独立项目 | 分设吸附和显示网格 | 自定义间距、隐藏网格线、录制吸附值 | 整数 mil，自动布线另设网格 |
| 0.35.1 独立项目 | 删除前询问 | 画布、元件按钮、项目检查清单 | 窗口内可选；不改变块删除确认 |
| 0.35 独立项目 | 录制工具及参数宏、分配快捷键 | 另存、加载、合并、改名与删除 | 不回放任意按键或原版 KEY |
| 0.34 独立项目 | 自由焊盘模板 | 收录、另存、载入、合并和复用 | 自有 .ptpads 格式 |
| 0.33.1 独立项目 | 可选定时备份 | 按修订去重，独立新文件 | 换板停用，不改保存点 |
| 0.33 独立项目 | Ctrl+S 确认保存并留备份 | 仅本窗口另存的新目标 | 打开的原件仍只读 |
| 0.32.2 独立项目 | 图层、背景、网格、飞线和高亮配色 | 应用、取消、恢复默认 | 仅当前窗口 |
| 0.32.1 独立项目 | 箭头、大小十字与边缘自动平移 | 取点时可选，失焦停止 | 仅影响当前视口 |
| 0.32 独立项目 | 浮动原点、相对坐标及精确跳转 | 元件、焊盘和文字定位 | 不平移文件基准 |
| 0.31.2 独立项目 | 拆散封装，保留引脚和丝印 | 可整笔撤销 | 载入 NET 时禁拆 |
| 0.31.1 独立项目 | 封装库合并、改名、删除和紧凑另存 | 仅改内存副本 | 不原位改写旧库 |
| 0.31 独立项目 | 选区制成自定义 LIB | 焊盘、丝印外形、自动编号、重读 | 不覆盖已有库 |
| 0.30.3 独立项目 | 分层 DXF 图纸转换 | 全板、毫米或英寸 | 草图仅走线中心线，非全宽实体 |
| 0.30.2 独立项目 | 分层 A4 打印预览和 PDF | 镜像、横纵向、1:1 或适配纸面 | 未验证物理设备 |
| 0.30.1 独立项目 | 单层 Gerber 正片子集 | 信号层、丝印图形、板框及禁布层 | 文字、近似盘形及负片拒绝，非生产放行 |
| 0.30 独立项目 | NC 钻孔与刀具摘要 | 英制／公制按孔径分组 | 显式十进制子集，非生产验证 |
| 0.29 独立项目 | 按飞线、网络或全板自动寻路 | 正交网格、障碍、层切换及预览 | 限受支持铜组，有预算上限 |
| 0.28.4 独立项目 | 按数量恢复删除 | 保留删除后的绘制、可撤销 | 最近 256 项，不写进文件 |
| 0.28.3 独立项目 | 末次模板累计重复放置 | 数量与偏移、整笔撤销 | 不回放菜单事件 |
| 0.28.2 独立项目 | 自由图元按原尺寸或同类批改 | 跨层整笔撤销 | 不改封装成员 |
| 0.28.1 独立项目 | 另存框内块、按左下角插入 | 新建身份、不替换整板 | 自有格式 `.ptblock` |
| 0.28 独立项目 | 混合块选、移动、阵列复制、框内外删除 | 成组撤销 | 跨界对象不动，副本不复制网络 |
| 0.27.1 独立项目 | 设计报告、铜组分离与跨网接触候选 | 导出新文本文件 | 受限模型，非制造放行 |
| 0.27 独立项目 | 六类可配置铜间距 | 正间距、接触、近似结果分列 | 非完整电气 DRC |
| 0.26.2 独立项目 | 引脚中心拖线 | 移动、旋转及关联端点整笔撤销 | 不处理线段中部或铜弧 |
| 0.26.1 独立项目 | 可调半径圆角布线 | 相切直线和圆弧整笔撤销 | 仅正交圆角 |
| 0.26 独立项目 | 连续水平、垂直、45° 布线及自动过孔 | 整笔撤销及重开 | 不自动避让其他网络 |
| 0.25.2 独立项目 | NET 与 LIB 批量排件预览 | 整批提交或撤销 | 固定 1 脚锚点、按网格找空位 |
| 0.25.1 独立项目 | 动态飞线、按网络或元件显示、方向偏好 | 修改后按铜组重新计算 | 不确定连接不推断 |
| 0.25 独立项目 | 外部 NET 引脚映射、高亮与定位 | 编辑后重算映射、换板清空 | NET 独立只读 |
| 0.24.2 独立项目 | 全信号层矩形禁布区 | 可移动、改角点、删除和重开 | 接触拒绝，不自动改道 |
| 0.24.1 独立项目 | 凹凸多边形板框 | 顶点绘制、闭合、撤销和重开 | 不支持内挖孔；非走线按外框保守检查 |
| 0.24 独立项目 | 顶底层与四内层信号铜 | 按层放置、选择和重开 | 不含负片平面 |
| 0.23.1 独立项目 | 库元件翻面，丝印和贴片顶底切换 | 锚点固定、撤销和重开 | 不自动拖动关联铜线 |
| 0.23 独立项目 | 选择只读 LIB 条目、按引脚放置 | 位号、备注、整体移动旋转与重开 | 限焊盘和丝印线、弧、矩形 |
| 0.22.2 独立项目 | 顶底丝印及铜层文字 | 方向、镜像、字高、线宽和正文 | 可打印 ASCII，字形近似 |
| 0.22.1 独立项目 | 整圆、象限弧、圆心与半径 | 放置、编辑、移动、删除和重开 | 非任意角度圆弧 |
| 0.22 独立项目 | 贴片及通孔焊盘四种外形、名称和尺寸 | 交换 X/Y、切换铜层 | 不含热焊、定位标记 |
| 0.21.2 独立项目 | 双击或 E 打开图元属性 | 修改坐标、尺寸、位号和图层 | 非法修改整笔拒绝 |
| 0.21.1 独立项目 | 图元单选和重叠轮选 | 拖动移动、删除、整笔撤销 | 关联走线不跟随 |
| 0.21 独立项目 | 指针缩放、中键及键盘平移、全板适配 | 视口不改变修订或文件 | 不沿用旧板视图 |
| 0.20 独立项目 | 图元清单、几何规则和违规位置 | 删除选中项、重建或重开项目 | 不判断电气连通和生产合格 |
| 0.19 独立项目 | 单层实心矩形铜区 | 整块撤销、另存和重开 | 不做网络避让 |
| 0.18 独立项目 | 直角路径预览和吸附 | 两段整笔提交及撤销 | 不自动避障 |
| 0.17 独立项目 | 内置双脚电阻 | 整件移动、旋转、删除和重开 | 不修改旧板或库 |
| 0.16 独立项目 | 通孔焊盘、过孔在两层显示 | 可撤销、另存、重开 | 仅[独立项目](docs/usage.md#独立画板项目) |
| 0.15 源码 | 独立矩形画板项目与顶底层受限走线；[真实 EXE 验收](docs/verification/product/studio-v0.15.md#result) | 独立历史、另存新 PCB 与重开 | 独立编辑器不扩展旧板可写范围 |

### 旧板工作副本与历史版本

| 取得方式 | 查看、测量与受限铜分析 | 移动／删除自由走线、撤销重做、另存 | 新增自由走线 |
| --- | --- | --- | --- |
| [公开下载 v0.11.0-alpha](docs/releases/v0.11.0-alpha.md) | 有 | 无 | 无 |
| [0.12 标签](docs/releases/v0.12.0-alpha.md) | 有 | 有 | 用户入口禁用 |
| [main 的 0.13 合并版](docs/releases/v0.13.0-alpha.md#merged) | 有 | 有 | 规范简单板可新建、放置、吸附 |
| 0.14.0-dev 源码与 [0.14 候选](docs/releases/v0.14.0-alpha.md) | 有 | 有 | 同上，另支持[连续自由折线](docs/usage.md#polyline)、[端点编辑、拖动、顶底换层](docs/usage.md#track-endpoint)、[分段](docs/usage.md#split-track)和[框选移动、复制、合并及删除](docs/usage.md#block-move) |

0.13 合并提交 `14981d6b` 已独立完成 Windows x64 打包、27 组测试及部署程序离屏验证，不是已发布标签。0.14 候选仍独立冻结；0.15 是当前开发工作区能力，不意味着改写 0.14 发布状态。可按[开发环境](docs/qt-development.md#build-presets)构建。历史候选的 48 项窗口验收不覆盖后续版本。

<a id="implemented"></a>

## 已实现：dev 可用的操作

| 工作 | 能做什么 | 关键限制 |
| --- | --- | --- |
| [板图](docs/topics/board.md) | [后台单次解析](docs/verification/product/editing-stability-windows.md#load-policy-cost) PCB FILE 4，显示走线、焊盘、过孔、圆弧、填充、文字和元件，查看来源、图层与摘要 | 只支持已识别记录；[焊盘和过孔](docs/reference/board/selection-inspector.md#pad-distance)按外形距离命中；[文字预览](docs/reference/board/copper-coverage.md#text-consumers)和部分轮廓近似 |
| [交互与测量](docs/topics/interaction.md) | 顶部菜单、旧式字母和快捷键；缩放平移、重叠切换、属性、检索定位、两点测量和端点捕捉 | 只读测量捕捉不等于编辑吸附 |
| [编辑与保存](docs/topics/editing.md) | 自由走线按整数 mil 整线移动、删除，撤销／重做；另存新 PCB，保留原件、历史和保存点 | [极端远移已修复漏选](docs/verification/product/editing-stability-windows.md#extreme-track)；[逐条保护自由文字](docs/reference/editing/pcb-save-as.md#free-text-preservation)及[元件整块](docs/reference/editing/pcb-save-as.md#component-preservation)，不覆盖已有文件 |
| [带板框旧板增删](docs/topics/editing.md#旧板记录增删) | 丝印、隔离焊盘及过孔、隔离元件的增删，按当前参数放置单段信号线 | 仅受检子集，记录增删历史与原属性编辑分开，禁止覆盖原件 |
| [规范简单板新增](docs/reference/editing/track-placement-ui.md#restricted-product-candidate) | 菜单、画布 F3 或 P→T，选择可见层、取点、预览或提交、另存并重开；[面板终点](docs/reference/editing/track-placement-ui.md#panel-end-source)不随悬停改变 | Ctrl+N 新建内存空板或载入规范 CRLF 空板或纯自由走线板，不支持含元件或 NETDEF 的输入 |
| [封装库](docs/topics/library.md) | 独立浏览 LIB，筛选名称、预览封装、[定位坏记录或读取上界](docs/reference/board/library-analysis.md#field-evidence)、[核对数据区间摘要](docs/reference/board/library-analysis.md#library-record-ranges)和[目录同显碰撞](docs/reference/board/library-analysis.md#encoding-summary)；板上元件可检索定位，dev 的[只读位移与旋转预览](docs/usage.md#component-preview)也检查隐藏与空标签，可按活动网表[比较铜连接变化](docs/reference/board/copper-analysis.md#component-impact)，平移、旋转及两者组合通过[受限预检](docs/reference/editing/pcb-save-as.md#component-preflight)后可[跨元件连续试摆、撤销与重做](docs/reference/editing/pcb-save-as.md#component-sequence)，并可[汇总净变化和定位](docs/reference/editing/pcb-save-as.md#component-summary)、[复核已接受的整板试摆](docs/reference/editing/pcb-save-as.md#layout-review)（RC1 不含） | 只有[受检子集](docs/usage.md#旧板元件直接编辑)允许直接提交工作副本并另存新文件，连续试摆仍只读，旧板不开放任意放置、替换或改写源库 |
| [网络与检查](docs/topics/connectivity.md) | 外部 NET 与[内嵌 NETDEF](docs/reference/board/netlist-compatibility.md#netdef-blocks-v61) 分源查看，[换板时作废旧选择并保留新请求](docs/reference/editing/mainwindow-load-lifecycle.md#net-owner-generation)，[引脚映射](docs/reference/board/netlist-compatibility.md#replacement-key-v59)、[按需显示节点](docs/reference/board/netlist-compatibility.md#node-model)、冲突报告、焊盘高亮；[受限铜几何分析](docs/reference/board/copper-arcs.md#arc-axis-v60)区分[明确和不确定的跨网组](docs/reference/board/copper-analysis.md#cross-net-envelope-v62) | 不合并来源，不把外部 NET 写入 PCB；[孔环无法确认连续](docs/reference/board/copper-analysis.md#annulus-v61)时保持未知，不模拟钻削其他图元 |
| [工程工具](docs/usage.md) | 只读检查 PCB（含[文字](docs/reference/board/pcb-check.md#free-text-summary)及[孔位摘要](docs/reference/board/pcb-check.md#hole-summary)）、LIB、NET（含[封装声明对照](docs/reference/board/netlist-compatibility.md#assigned-pad-footprints)）和铜层（含[层孔入图统计](docs/reference/board/copper-analysis.md#pad-stack-matrix)）；独立脚本比对[显式十进制钻孔子集](docs/reference/board/reverse-architecture.md#drill-compare) | 不生成钻孔文件，不证明原软件兼容、DRC 通过或生产可用 |

<a id="next"></a>

## 接下来：先补齐载入保护和现场验证

1. **载入、关板与另存**（[EX-030](docs/exploration-backlog.md#ex-030)）。[Windows 诊断九帧](docs/verification/product/parallel-save-hardening-live.md#ex030-cli-tab-layout-live)已核关板、无网表、后继板与退出；[离屏计时](docs/verification/product/parallel-save-hardening-live.md#ex030-cli-natural-window)证明不能把“打开”恢复后的安装耗时计入取消窗口。[早晚送达对照与实机拖动](docs/verification/product/editing-stability-windows.md#timing)发现缩窄会截断页签；[拖动图元属性窗](docs/verification/product/editing-stability-windows.md#stacked)可保留三页签并避让网表项，仍需外部观测正式加载中关板、后继板不继承旧网表。[Windows 原生另存框](docs/reference/editing/pcb-save-as.md#native-save-result)已核同步换板后的拒写；[H2](docs/verification/product/parallel-save-hardening-live.md#h2-renew-readiness)已核新批材料和操作者资格，正式外部验收未启动。
2. **编辑和结果归属**。已修复[放置参数过期覆盖加载提示](docs/verification/product/editing-stability-windows.md#focus)，[库窗口与主板历史](docs/verification/product/editing-stability-windows.md#library-dialog)已核选库、取消和清空，[会话询问](docs/verification/product/editing-stability-windows.md#session)已核自有窗口，另核[禁止交互时请求取消](docs/verification/product/editing-stability-windows.md#session-offline)的离屏分支，[NET 与铜分析](docs/verification/async/async-result-boundaries.md#worker-window)已核开发版 Windows 门内采图与旧回调丢弃。另需外部输入、系统退出带外见证和正式客户端门内读图放行；[异步客户端](docs/verification/async/async-product-drivers.md#pve-materials)缺原实验部署和配套依赖。[独立 UIA 冷读](docs/verification/async/async-product-probe-runtime.md#qt-cold)实测主窗类名、画布类型和确认框默认位与旧协议不符；[Windows 双轮对照](docs/verification/async/async-product-probe-runtime.md#qt-window-witness)已匹配 Qt 按钮，[在线只读关联](docs/verification/async/async-product-probe-runtime.md#qt-bound-state)能拒绝焦点往返和过期样本；[原生 NET 框](docs/verification/async/async-product-file-dialog.md#net-transitions)已核焦点与路径往返拒绝，[缺回执时自主取消](docs/verification/async/async-product-file-dialog.md#net-missing)仅限诊断构建；[隔离选入](docs/verification/async/async-product-file-dialog.md#net-selection)已核解析失败保留及切板丢弃，未验收外部选入。[网表提示布局](docs/verification/async/async-product-file-dialog.md#net-status-layout)已修复错误及长路径挤压画布；[窄窗说明与摘要](docs/verification/async/async-product-file-dialog.md#canvas-notice)已核主板、库预览分行与原坐标点击；[当前 UIA 投影](docs/verification/async/async-product-probe-runtime.md#current-projection)可读网表状态和摘要，不能代替加载历史。[画布辅助说明](docs/verification/async/async-product-probe-runtime.md#canvas-accessibility)在换板、清空及库预览时随文档更新，Windows 已核被动读取，[RDP 自然前景](docs/verification/async/async-product-probe-runtime.md#canvas-foreground)已核主板、换板、清板及库预览和清库的进程内点击与外部焦点，不是物理输入。[空画布帮助](docs/verification/async/async-product-probe-runtime.md#empty-canvas-help)已按宽度和字号自适应，初始和清板后的末行完整。
3. **扩大可用范围前**。核对[原软件往返](docs/exploration-backlog.md#ex-009)、[大板响应边界](docs/verification/product/editing-stability-windows.md#scale-results)和[干净 Windows 部署](docs/exploration-backlog.md#ex-040)。[编辑取点和精度契约](docs/reference/editing/free-track-creation-design.md#point-contract)已开放放置及开发版拖动端点时可选的 25 mil 网格和同层走线端点吸附，仅[自由折线](docs/reference/editing/free-track-creation-design.md#polyline)限定水平、垂直或 45°；[精确字段补丁](docs/reference/editing/pcb-save-as.md#primitive-patch-contract)已明确单轴平移的保真要求；[走线属性和其他图元写出](docs/exploration-backlog.md#ex-043)待逐类原软件往返。先明确可撤销、可重开和原件保护条件，再决定开放范围，不是发版承诺。

<a id="remaining"></a>

## 其余未实现或未开放

- **主窗口命令**：0.127 默认开发配置的 93 个命令标识均有入口，依板图、历史、选择和图层受限；不代表原版功能已全部实现。
- **常规编辑**：以上独立项目功能不自动适用于旧板；尚缺原程序块文件往返实测、原程序负片及热焊盘标志对照、全套设置、完整旧式宏调度及真实运行语义对照。
- **文件和元件**：主窗口 Ctrl+S 覆盖保存、任意已有目标替换、任意板型新增、任意库封装放置／替换、旧板任意元件编辑（仅受检位置、转角和隔离元件增删）、原库原位修改及未知 LIB 字段的无损维护。
- **电气设计和制造**：原机 DRC 规则等价性、制造工艺与实际断短路判定、含混合线宽、内平面或特殊走线约束的联合排件重布、任意手工铜形状的拆线重布、[17 项布线轮次](docs/topics/connectivity.md#独立画板的连接与布线)与原机的选点、顺序和路径等价性、生产打印、完整光绘、原设备刀表及钻孔生产验证。

另有一类是**兼容性尚未证实**，不能简单算成缺少功能：历史文件变体、非 ASCII 代码页、精确字形和焊盘轮廓、FT 第七字段、真实 NETDEF、铜层与孔的电气语义。见[原软件研究](docs/topics/legacy.md)和[按问题分组的探索清单](docs/exploration-backlog.md)。待办数、菜单实现数和测试通过数不是项目完成百分比。

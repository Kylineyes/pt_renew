# 当前能力概览

[接手开发](HANDOFF.md) · [操作指南](docs/usage.md) · [开发环境](docs/qt-development.md#build-presets) · [开放问题](docs/exploration-backlog.md)

## 按版本选择

- **已发布 [v0.11.0-alpha](docs/releases/v0.11.0-alpha.md)**：只读查看、选择、定位、测量与受限铜分析，不含编辑和另存。
- **[v0.12.0-alpha 固定候选](docs/releases/v0.12.0-alpha.md)**：轻量编辑版已合入 main，[48 项窗口验收](docs/releases/v0.12.0-alpha-verification.md#gui-matrix)按该候选解释。合并不等于已发布下载包。
- **dev**：在编辑和另存基础上支持受限新增。开发分支的后续变更不能倒推到任一旧包。

## 开发分支的能力边界

| 方向 | 已有能力 | 不能据此推断 |
| --- | --- | --- |
| [板图](docs/topics/board.md)与[交互](docs/topics/interaction.md) | PCB FILE 4 解析、图层预览、选择、定位、两点测量及可选端点捕捉 | 全部格式变体、精确文字轮廓或编辑网格吸附 |
| [编辑与保存](docs/topics/editing.md) | 自由 FT 移动、删除、撤销重做、保存点、另存到新 PCB；规范简单板可新增 12 mil 顶／底层线 | 原件覆盖、任意属性修改、含 NETDEF 的新增或完整布线 |
| [封装库](docs/topics/library.md)与[网络](docs/topics/connectivity.md) | LIB 浏览、外部 NET 与板内 NETDEF、引脚映射、受限铜几何分析 | 元件放置或替换、库写入、完整 DRC、生产放行 |
| [原软件研究](docs/topics/legacy.md) | 单线保存重开、限定输出兼容、菜单与配置的局部证据 | 全部来源归因、跨条件默认参数或真实用户板兼容 |

## 验证范围

- [新增与重开](docs/verification/product/track-placement-live-verification.md#restricted-product-live-result)：菜单主路径、键盘、IME 和拒绝提示按各批次证据判断，剩余上下文见 [EX-029](docs/exploration-backlog.md#ex-029)。
- [加载与重入](docs/reference/editing/mainwindow-load-lifecycle.md#track-command-target)：已修复旧请求、文件选择、保存点和走线目标保护问题。[Windows 主窗测试](docs/verification/product/parallel-save-hardening-live.md#ex030-target-windows)与[离线宿主](docs/verification/product/parallel-save-hardening-live.md#ex030-target-host)不能代替 [EX-030](docs/exploration-backlog.md#ex-030) 的剩余现场。
- [验证方法](docs/topics/engineering.md)区分离线、实际主窗、独立程序与原软件。查指定候选、旧失败或证据路径用[资料索引](docs/reference-index.md)。

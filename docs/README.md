# 文档导航

**使用软件**：[版本与下载](../README.md) · [操作指南](usage.md) · [源码构建](qt-development.md#build-presets)

**查工程进度**：[已经能做什么](../PROGRESS.md#implemented) · [下一步验证什么](../PROGRESS.md#next) · [哪些功能还没有](../PROGRESS.md#remaining) · [命令对照](topics/interaction.md#command-coverage)

**接手开发**：先看[唯一交接](../HANDOFF.md)，再选相关主题。查能力看[概览](../PROGRESS.md)，领任务看[待办](exploration-backlog.md)和[探索规则](exploration-workflow.md)。不需要通读历史。

| 想解决的问题 | 从这里开始 |
| --- | --- |
| 独立画板与后续对象边界如何划分？ | [板图与文件模型](topics/board.md#独立画板开发阶段015) · [v0.15 真实离屏验收](verification/product/studio-v0.15.md) |
| PCB 如何解析、显示并保留原始字节？ | [板图与文件模型](topics/board.md) |
| 菜单、按键、选择、定位和测量怎么工作？ | [交互与测量](topics/interaction.md) |
| 哪些板能新增自由走线？如何撤销、另存和保护原件？ | [编辑与保存](topics/editing.md) |
| 封装库能做什么？ | [封装库与元件](topics/library.md) |
| 引脚映射、铜层分析与 DRC 有何区别？ | [网络与检查](topics/connectivity.md) |
| 原软件有哪些可复现的行为和文件样例？ | [原软件研究](topics/legacy.md) |
| 如何构建、分层测试和解释证据？ | [工程与验证](topics/engineering.md) |

## 按需深入

- 查实现与约束：[板图、库、网络](reference-index.md#reference-board) · [编辑与写出](reference-index.md#reference-editing)。
- 查研究：[配置与启动](reference-index.md#research-config) · [原软件语义](reference-index.md#research-legacy)。
- 查证据：[产品](reference-index.md#verification-product) · [原软件](reference-index.md#verification-legacy) · [异步](reference-index.md#verification-async) · [控制工具](reference-index.md#verification-control)。
- 查旧记录：[版本与发布](reference-index.md#releases) · [编辑集成](reference-index.md#history-editing) · [原软件现场](reference-index.md#history-legacy) · [异步实验](reference-index.md#history-async) · [桌面控制](reference-index.md#history-control)。

只查一个待办：在仓库根运行 `python tools/check_exploration_docs.py --item EX-030`，替换编号即可。旧链接迁移后可用原文件名在[自动索引](reference-index.md)的源码中检索，或用 `git ls-files 'docs/**/原文件名.md'` 定位。发布包、开发分支、测试宿主和原软件的结果不互相替代。历史记录不是现行授权。

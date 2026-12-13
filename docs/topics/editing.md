# 编辑、历史与保存

[文档导航](../README.md) · [当前进度](../../PROGRESS.md) · [完整资料索引](../reference-index.md)

## 先看结论

| 范围 | 当前状态 |
| --- | --- |
| 发布的 v0.11.0-alpha | 只读，不含下述开发编辑功能 |
| dev 普通用户路径 | 已载入自由 FT 整线移动／删除、Undo/Redo、保存点及另存全新 PCB |
| 内部显式新增路径 | 身份、预览、提交、编码、插入、画布及 MainWindow 显式另存闭环已实现 |
| 当前受限正式新增 | 规范纯FT/CRLF/七字段extra1板的12mil顶/底层；菜单主路径和普通另存双重重开已验，小写p→t及参数字段IME补验通过，画布F3/铜层焦点已人工确认，其它上下文仍未闭环 |

<a id="explore-ex-007"></a>

原 AUTOTRAX 已取得[原生单线保存及独立重开](../verification/legacy/native-ft-created-roundtrip.md#native-single-track-result)证据：本场景顶层12mil的FT为七字段、extra=1、CRLF。后续[正式菜单输出双重重开](../verification/product/track-placement-live-verification.md#restricted-product-live-result)已在简单顶/底层12mil场景通过；其它条件不外推，存在NETDEF时继续拒绝新增。

## 第一层分析：一次修改需要哪些身份

Loaded 走线绑定原标签行，Created 使用会话内单调非零身份。选择引用还必须匹配当前文档与修订，不能将旧索引套到新文档。编辑产生新工作快照，原始输入字节保持冻结。

预览只是临时几何：不 dirty、不分配身份。确认成功才进入历史；后端拒绝保留合法预览。撤销／重做重放身份，分支不复用已分配序号；dirty 比较历史位置与有效保存点，不能只比较几何是否看起来相同。

## 第二层分析：从取点到新文件

| 环节 | 实现入口 | 必须满足的条件 |
| --- | --- | --- |
| 编辑与历史 | [BoardEditSession.h](../../src/application/BoardEditSession.h) | 作用域、修订、整数范围、身份、容量 |
| 预览与取消 | [TrackPlacementSession.h](../../src/application/TrackPlacementSession.h) | 起终点、上下文和目标层持续有效 |
| 提交控制 | [TrackPlacementController.h](../../src/application/TrackPlacementController.h) | 成功才结束预览；失败保留状态 |
| 新 FT 编码 | [LegacyFreeTrackCodec.h](../../src/io/LegacyFreeTrackCodec.h) | 调用方明确给出六／七字段、extra 与换行 |
| 插入预检 | [LegacyTrackInsertionPlanner.h](../../src/io/LegacyTrackInsertionPlanner.h) | 严格确认顶层插入点；当前拒绝新增 NETDEF |
| 校验与发布 | [LegacyPcbWriter.h](../../src/io/LegacyPcbWriter.h) | 字节与几何复核，全新目标、不覆盖原件 |
| 主窗闭环 | [MainWindow.h](../../src/ui/MainWindow.h) | 普通另存按策略选用写出路径，内部 saveAsFileWithCreated 接受显式参数；发布成功才标保存点 |

已有 FT 移动只替换四个坐标词，删除只移除该记录；其他字段、空白、换行和未知附加值原样保留。输出先重解析比较，再写目标同目录临时文件并改名发布。取消和失败保留工作、历史及 dirty；Ctrl+S 覆盖保存未开放。

内部新增支持有限整数 mil、坐标 ±1000000、宽 1..1000000、层 1/6，零长拒绝；取点不隐含取整或网格吸附。换图、模态、隐藏目标层、测量及历史操作取消放置，避免预览跨上下文提交。

## 第三层分析：实现完成与产品开放分开验收

[移动和删除验收](../verification/product/parallel-save-hardening-live.md#ex030-target-windows)核对了换选、同路径重开、排队期间编辑等时序。命令通知或移动框返回后，修订与选中图元必须仍与原目标一致；[仅发起后台读取并不禁止在旧板编辑](../reference/editing/mainwindow-load-lifecycle.md#track-command-target)。

## 下一步怎样推进

<a id="explore-ex-029"></a>

[受限策略](../reference/editing/track-placement-ui.md#restricted-product-candidate)及[正式菜单主闭环](../verification/product/track-placement-live-verification.md#restricted-product-live-result)已通过；后续[输入与预览补验](../verification/product/track-placement-live-verification.md#input-followup-result)覆盖小写p→t、参数字段IME、可见预览及成功换板。[人工F3](../verification/product/track-placement-live-verification.md#manual-f3-result)已覆盖画布与铜层字段。[固定可见理由及LIB redo/返回入口](../verification/product/track-placement-live-verification.md#visible-reason-live-result)现已由新c0d584候选补验通过；继续只补其它F3上下文、LIB未测命令及加载中重入，不重跑已冻UISING/UIBOTH主流程。

[探索 EX-029](../exploration-backlog.md#ex-029)。

[EX-030](../exploration-backlog.md#ex-030)：[诊断宿主离线 H2](../verification/product/parallel-save-hardening-live.md#ex030-target-host)已通过；不能代替外部桌控、正式 EXE 启动作废竞争或 Windows 原生另存框内的重入。

## 按需深入

- [普通编辑与另存](../reference/editing/pcb-save-as.md)、[精确写出边界](../reference/editing/pcb-writer-boundaries.md)。
- [新增设计](../reference/editing/free-track-creation-design.md) → [历史身份](../reference/editing/free-track-history-core.md) → [插入预检](../reference/editing/track-insertion-plan.md)。
- [主窗与画布](../reference/editing/track-placement-ui.md)、[显式新增另存](../reference/editing/mainwindow-created-save.md)。
- [核心审查](../history/editing/track-core-boundary-review.md)、[主窗保存现场](../verification/product/parallel-save-hardening-live.md)、[显式新增现场](../history/editing/mainwindow-created-save-live.md)。

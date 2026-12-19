# 基础编辑最小交付（0.11.0 候选）

> 历史记录，仅适用于当时的版本、输入和授权。现状见[文档导航](../../README.md)。

2026-10-31开发进展：当前dev接续该候选，实现自由走线受限另存为新PCB及保存点，见[编辑与另存为](../../reference/editing/pcb-save-as.md)。以下保留原候选的开发与验收范围，“尚不支持另存为”等表述属于该历史候选，不代表新实现。

本阶段实现自由走线的内存移动、删除、撤销与重做。原始 PCB 始终只读，保存和另存为均未实现；关闭或换图时只提供“放弃更改 / 取消”，没有保存按钮。源码和自动验证已完成，Release 部署候选已准备，**尚未进行真实 Windows 桌面 GUI 验收，不作为最终发布通过结论**。

基线为 `0d924c2`，实现分支为 `Kylineyes/feat-basic-editing`。实际 Pi 会话为 `01a173e4-f9b0-7743-838a-dfdcf7f3d2df`，已核对环境变量及会话的 `model_change` / `thinking_level_change`：`deng/gpt-6.1-sol`、`high`。未启动子代理，未操作宿主桌面或截图，未修改根 README、HANDOFF、PROGRESS，未合并或推送 dev/main。

## 实际支持范围

- 在主画布选择一个可见的 `Track`，且 `source.component < 0`，可从“移动 → 移动所选自由走线”输入整数 mil 的 ΔX/ΔY，或从“删除 → 删除所选自由走线”及画布 Delete 删除。
- 位移各轴限制为 ±2000000 mil，移动后的每个端点坐标必须仍在 ±1000000 mil 内。小数、非有限值、整数溢出和越界输入会拒绝；取消和零位移不修改文档、不增加历史。
- “编辑 → 撤销 / 重做”和画布 Ctrl+Z / Ctrl+Y 使用同一会话历史。删除撤销恢复原列表顺序、几何、宽度、图层、来源及未解释的 `extra` 字段。撤销回初始点恢复未修改状态；撤销后进行新编辑会清除重做分支。
- 元件内部走线、焊盘、其他图元、隐藏层及无文档状态不允许编辑。LIB 仍是独立只读预览；库窗口活动时主板编辑入口禁用，库预览快捷键不会改变主板工作副本。
- Delete、Ctrl+Z / Ctrl+Y 仅在主画布焦点内匹配；文本框和移动对话框保留自己的输入、删除、撤销行为。旧式画布字母菜单继续使用共享 `CommandCatalog`。
- 标题、状态栏与信息面板标识工作副本是否已修改，并持续说明不支持保存。属性面板保持只读；移动通过独立数值对话框完成。

尚未支持新增走线、拖拽、元件移动、网格约束、布线、PCB 写出、完整 DRC 或生产输出。PCB 接受范围、文字近似形状、铜层覆盖语义保持原范围。

## 文档、历史和失效处理

<a id="explore-ex-027"></a>

`src/application/BoardEditSession.*` 保存原始 `shared_ptr<const BoardDocument>` 与当前不可变工作文档。每条历史只有走线位置、修改前走线和可选修改后走线；不会把整板文档放进撤销栈。更新通过 Qt 容器写时复制创建当前文档：修改走线列表需要与走线数成正比的复制成本，其他列表继续共享。200000 条走线测试检查旧工作文档在后续操作后可释放，历史不会长期持有整板快照；这不等于已完成最大板图的现场交互性能验收。

后续已分开验证[深历史与重置内存](../../verification/product/editing-stability-windows.md#history-budget)和[大板编辑与映射](../../verification/product/editing-stability-windows.md#edit-remap)。

每次实际编辑、撤销或重做均生成新文档身份并递增修订。应用层向画布、元件浏览器、网表浏览器分发同一份新文档；旧 `PrimitiveId` 不跨修订使用，会话接口拒绝旧修订身份。

画布清空选择、重叠候选、元件聚焦、测量锚点与结果、捕捉预览和网络高亮，重建命中及捕捉索引；退出测量取点状态，保留端点捕捉开关。普通编辑保留视图变换和图层显隐，避免移动边缘走线引发视图跳动。用户显式“恢复默认视图”时会重新计算当前几何包围盒并适配。

外部已载入 NET 在编辑后保留，重新建立引脚映射。铜层结论和覆盖问题清单立即清空，需显式重新分析。后台铜层结果同时检查代次、板图指针和网表指针；编辑前的迟到结果不会重新出现。后台 NET 读取也按文档代次淘汰，编辑发生时明确提示“正在读取的 NET 结果已放弃，请重新打开 NET”；之前已载入的外部网表继续保留并映射。

`sha256`、`byteSize`、`recordCounts` 只描述原输入。信息面板单列“原输入（始终只读）”和“当前工作副本”统计；铜层报告列出原输入 SHA-256 与当前工作文档修订，避免把原文件摘要冒充编辑后的文件摘要。

## 关闭、换图和失败保护

直接 `inspectFile`、后台 `requestOpenFile`、菜单打开及 CLI 启动载入共用成功应用路径。读取成功前保留旧工作副本；失败不清历史，也不要求先放弃修改。读取期间仍能编辑，成功结果应用时根据当时的修改状态提示，取消完整保留工作副本与撤销/重做历史；成功换图才开始新会话。

关闭板图、窗口关闭事件和应用退出共用放弃确认；系统会话结束通过 Qt `commitDataRequest` 接入相同保护，无交互能力时请求取消会话结束。关闭请求会先撤销待载入结果，避免后台读取完成在关闭确认框内再次弹出换图确认。取消关闭会保留工作副本与历史，但该次待载入任务的结果不再应用。

<a id="explore-ex-032"></a>

自动测试覆盖标准窗口关闭事件，没有触发宿主 Windows 注销或关机；系统会话结束的实际操作仍需单独受控验收。

[后续自有窗口会话询问](../../verification/product/editing-stability-windows.md#session)未触发真实系统退出；剩余限制见[探索 EX-032](../../exploration-backlog.md#ex-032)。

## 自动验证结果

本机环境为 Qt 6.12.0 / MSVC 19.51 x64，使用已有 `scripts/Enter-QtEnv.ps1`，未新增依赖。

| 配置 | 配置 / 构建 | CTest | QtTest | Python |
| --- | --- | --- | --- | --- |
| Debug | 通过 | 11/11 组 | 9 组，共 270 项通过，0 失败、0 跳过 | 2 组，共 30 项通过 |
| Release | 通过 | 11/11 组 | 9 组，共 270 项通过，0 失败、0 跳过 | 2 组，共 30 项通过 |

QtTest 数量包含各组初始化/清理。新 `pt-editing-tests` 为 23 项通过；库测试另新增 1 项，既有测试保留有效断言，仅调整已改变的失败载入保留行为及工作副本文案。所有 Qt 交互测试均使用 `QT_QPA_PLATFORM=offscreen`。

关键用例包含原件字节与摘要不变、自由/元件/库隔离、移动/删除和分支历史、零位移/非法值/取消、修改标识回到 clean 点、直接与后台换图失败/取消保护、载入期间新编辑、关闭确认期间迟到载入、文本焦点、视图重适配、测量和捕捉重建、外部 NET 保留及迟到读取淘汰。支持模型完整的合成板图还验证了“已连接 → 删除走线 → 仍分离 → 撤销 → 已连接”，并检查每次编辑立即清空旧铜层结论。

复现命令：

```powershell
& ./scripts/Enter-QtEnv.ps1
$env:QT_QPA_PLATFORM = 'offscreen'
cmake --preset debug
cmake --build --preset debug
ctest --preset debug --output-on-failure
cmake --preset release
cmake --build --preset release
ctest --preset release --output-on-failure
```

本轮本地证据根目录：

`C:/Users/rikideng/orca/workspaces/pt_renew/feat-basic-editing/.local-analysis/basic-editing/`

配置、构建与 CTest 日志分别为 `debug-*` / `release-*`；QtTest 明细在对应 `build/debug` / `build/release/*-test-results.txt`，汇总见本地 `validation.json`。早期对话框调试日志只记录排查过程，不代表最终失败；最后完整验证以本节数据和最终 CTest 日志为准。

## Release 部署候选与合成输入

候选 EXE 的绝对路径：

`C:/Users/rikideng/orca/workspaces/pt_renew/feat-basic-editing/.local-analysis/basic-editing/release-candidate/pt-renew.exe`

Release 与部署 EXE 的 SHA-256 一致：

`dcf310949526eb2f9f5af4e6b0f28df8095b12a5f621733c9d964fc96e8f0fe8`

已运行 `windeployqt --release --compiler-runtime --no-translations`，并额外复制现有 SDK 的 `qoffscreen.dll` 供无桌面验证使用。部署目录在仅含 Windows 系统目录的 PATH、移除 Qt SDK 环境变量的子进程中，用 offscreen 执行 `--version`，退出码 0，输出 `pt-renew 0.11.0`，stderr 为空。详见 `deployment-smoke.json`、`deploy.txt` 和部署文件摘要清单；这只证明该环境下的命令行初始化与依赖加载，不替代真实 GUI 或干净机器验收。

合成输入位于证据目录的 `inputs/`，生成脚本已交付为 `tests/make_basic_editing_inputs.py`（本轮初始生成副本为证据目录的 `make-inputs.py`）。脚本只写全新目录，拒绝覆盖已有目录，不读取原始软件、原库或历史证据。

```powershell
python tests/make_basic_editing_inputs.py .local-analysis/basic-editing-repro/inputs
```

主要 PCB 内容与 `tests/EditingTests.cpp` 的 `boardBytes()` 相同；`supported.pcb` 仅去掉第二条走线的未解释第七字段，使铜层覆盖可完整分析。

| 文件 | 字节数 | SHA-256 |
| --- | ---: | --- |
| `editing.pcb` | 207 | `92f1a18c0a7cd84b847431be564a9229b685cee9a626acb2e86c3d3ff10490dd` |
| `supported.pcb` | 204 | `cc3bd87d4f9c077b05b8619969114fca493bddba552aa95c1485a764c7de6d30` |
| `empty.pcb` | 18 | `71d7937934bfa159968b1dedc0801134b91c2b3685efec2fc23349da55c78994` |
| `invalid.pcb` | 26 | `15ab719e282cf417e7b40756e560565cd88514b08896a8f303fc66ccf4133339` |
| `editing.net` | 38 | `9eb138d421f9f3af744fdefec48a4624a3154f3bf28d34bd6a08ac21db088a87` |
| `editing.lib`（自行合成） | 6432 | `44dba6001867150936b95b071109ff847d459914cabd8f27eb589088bb897818` |

合成 LIB 已由现有 `pt-library-check` 确认为 1 个可预览条目、1 条走线、199 个未分配槽，无问题。`supported.pcb + editing.net` 已由现有铜层检查工具核对。输入摘要清单保存在 `inputs/manifest.json`，验收后应再次核对；本轮不写 PCB 文件。

## 待独立执行的真实 GUI 验收步骤

以下是提供给协调者安排的验收步骤，本实现任务没有操作宿主桌面或截图。

1. 使用上述部署候选启动 `supported.pcb`，确认版本 0.11.0、原输入摘要与当前工作副本信息分开、保存/另存为均标记未实现并禁用。
2. 选择红色自由走线中段 `(250,300)`，菜单“移动 → 移动所选自由走线”，先输入 `1.5`、`nan`、`999999` 检查拒绝，再取消；确认无修改标记、走线位置及历史不变。再次打开，输入 `ΔX=100, ΔY=-50`：端点应为 `(200,50) → (500,450)`，标题显示已修改。
3. 在画布 Ctrl+Z / Ctrl+Y 及编辑菜单交替操作；撤销至初始点应恢复未修改。选择移动后的走线并 Delete，再撤销：顺序和属性应恢复。画布按 D 后按 T 也能调用同一删除命令。
4. 选择元件内部走线 `(50,0)` 或焊盘，移动/删除应禁用；隐藏顶层后不能编辑该层。缩放、平移、隐藏底层后编辑顶层，确认视图与显隐保持；把自由线移动 `ΔX=10000, ΔY=10000` 后显式“恢复默认视图”，应适配移动后的当前几何，再撤销。
5. 先完成一组带端点捕捉的测量，再选择并编辑自由走线；确认选择/重叠候选、测量结果与黄色预览清空，在移动后的端点重新测量可捕捉到当前几何。撤销、重做后重复检查。
6. 载入 `editing.net`，运行铜层分析应显示支持模型内已连接。删除连接两个焊盘的自由走线，旧结论应立即消失，外部 NET 仍在；重跑应显示支持模型内仍分离。撤销后旧结论再次清空，重跑恢复已连接。快速在后台分析后编辑，确认旧结果不回填。
7. 在元件/网表检索框及移动数值框内输入，测试 Delete、Ctrl+Z / Ctrl+Y：仅操作文本。打开 `editing.lib`，确认只读标题及预览提示，选择库走线后按上述快捷键不会修改库或主板。
8. 保持工作副本已修改，尝试打开 `invalid.pcb` 或不存在的文件，原工作副本和历史应保留。再打开 `empty.pcb`，点“取消”完整保留原件和历史；点“放弃更改”才切换到空板并清除历史。
9. 修改后分别测试 Ctrl+W、窗口关闭按钮和退出菜单：确认只有“放弃更改 / 取消”，默认和 Esc 为取消。取消后继续撤销/重做应可用；确认放弃后关闭。系统注销/关机回调如需验收，应另约受控环境，勿在当前共享桌面直接触发。
10. 验收完成后复核 `inputs/manifest.json` 中所有输入摘要，并记录候选 EXE 摘要、真实动作与截图证据；未覆盖项单列，不把 offscreen 通过写成真实桌面通过。

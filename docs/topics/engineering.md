# 架构、构建与验证

[v0.12.0-alpha GUI验收](../releases/v0.12.0-alpha-verification.md#gui-matrix)：该历史固定候选完成 48 项本机合成场景，原始截图、动作、身份、退出及材料摘要经父审；干净Windows、所有格式和无限并发不在此结论范围。

[文档导航](../README.md) · [接手步骤](../../HANDOFF.md) · [完整资料索引](../reference-index.md)

## 先看结论

产品采用 C++ / Qt 6，几何、文档、命令、文件和界面分层。当前已有构建与专题验证可复用；历史桌面控制及异步实验用于取证和验证，不能将它们的通过数量当作产品整体通过。

## 第一层分析：按职责定位代码

| 层次 | 目录 | 负责的问题 |
| --- | --- | --- |
| 文档与身份 | src/domain | 图元、来源、网表、测量和走线身份 |
| 文件适配 | src/io | PCB / LIB / NET 读取，布局、显式编码、插入和写出 |
| 业务与命令 | src/application | 命令目录、编辑历史、放置状态与引脚映射 |
| 几何 | src/geometry | 轮廓、命中、端点查询、铜接触 |
| 界面 | src/ui | 主窗、画布、浏览器、渲染和交互 |
| 本地工具 | tools | 只读 CLI、研究与控制诊断；按用途区分 |
| 验证 | tests | 合成数据、Qt 事件、CLI 进程与工具测试 |

依赖从界面指向业务和模型，文件层不弹对话框；图元由模型及渲染器处理，不为每段线创建控件。[首阶段架构](../reference/board/reverse-architecture.md)记录设计来源，其早期目录树不是当前完整源码清单。

## 第二层分析：怎样复现开发

在独立 PowerShell 终端按[统一构建步骤](../qt-development.md#build-presets)运行。配置与编译都要放在 `-BuildAction` 回调里。每个工作树的构建目录独立，勿覆盖冻结产物。环境与旧工具链的差异见[实机记录](../qt-development.md#msvc-build-verified)。

桌面程序无需 Python；Python 用于研究、测试和打包。公开只读包见[0.11 发布说明](../releases/v0.11.0-alpha.md)。[0.14 候选](../releases/v0.14.0-alpha.md#rc1)的独立构建和[回执检查](../qt-development.md#release-receipt-v59)与已发布版本分开，不把本机离屏交互当成干净机验证。

独立画板 `.local-analysis/priority-one/parity/` 的验证由两个 Pi 会话分别运行全量 CTest 和真实 alpha EXE 离屏交互。0.24.1–0.29 的有效槽依次为 241a、242a、25a、251a、252a、26a、261b、262b、27a、271a、28a、281a、282b、283b、284a、29a 与 29b。每槽的 `-model` 记录双配置各 30 组结果，`-gui` 包含事件、截图、另存板及摘要。261a 无完整圆角预览，262a 编译缺头文件后误跑旧版（已作废，后续要求三项构建回执与 EXE 版本一致），282a、283a 缺全板与撤销中间证据，均独立新槽重验。不将离屏画面等同原程序实测。

工程输出按[独立项目快照](../usage.md#工程输出仅供复核)生成，文件必须全新，不能用画布当前缩放代替输出比例。30a 的显式十进制钻孔由 `compare_drill.py` 分别核对英寸和毫米；301a 的独立子集解析器核对顶层线、整圆四个象限、填充闪光、过孔闪光以及底层与板框。没有第三方 CAM、原版 TRAXPLOT、打印硬件或生产结果作为背书。

## 第三层分析：怎样解释“通过”

| 证据 | 可以支持 | 不能自动支持 |
| --- | --- | --- |
| 解析／几何单元测试 | 明确输入和拒绝规则 | 原软件兼容 |
| Qt offscreen 事件测试 | 状态与命令逻辑 | Windows 桌面焦点、原生对话框 |
| 真实 Qt 窗口交互 | 指定候选的实际流程 | 所有历史格式、全部并发现场 |
| 原软件现场与文件往返 | 当次目标行为与字节 | 未覆盖层、字段、NETDEF 或全部生产规则 |
| <a id="explore-ex-035"></a> 控制驱动假环境／离线测试 | 门禁、时限、材料逻辑及[旧候选适用边界](../verification/async/async-product-drivers.md#experiment-lineage)；[独立冷读端](../verification/async/async-product-probe-runtime.md#qt-cold)另核真实 Qt 字段；[有效默认与键盘落点](../verification/async/async-product-probe-runtime.md#qt-effective-default)仅离屏，[Windows 对照](../verification/async/async-product-probe-runtime.md#qt-window-witness)只核焦点和状态，不发回车；[在线关联](../verification/async/async-product-probe-runtime.md#qt-bound-state)只读、不放行；[原生框往返](../verification/async/async-product-file-dialog.md#net-transitions)与[缺回执](../verification/async/async-product-file-dialog.md#net-missing)只取消；[隔离选入](../verification/async/async-product-file-dialog.md#net-selection)仅核自有进程、信号与映射；[外部投影](../verification/async/async-product-probe-runtime.md#current-projection)核当前正文和控件身份，不证明历史；[画布说明](../verification/async/async-product-probe-runtime.md#canvas-accessibility)看 FullDescription，不按名称猜文档类型，[空画布帮助](../verification/async/async-product-probe-runtime.md#empty-canvas-help)按实际宽度与字号绘制；[Windows RDP 前景](../verification/async/async-product-probe-runtime.md#canvas-foreground)已核进程内点击与双轮外部焦点，不是外部鼠标 | GUI 成功或目标实际退出  [探索 EX-035](../exploration-backlog.md#ex-035) |

[固定版本验收](../releases/v0.12.0-alpha-verification.md#gui-matrix)、[开发版主窗回归](../verification/product/parallel-save-hardening-live.md#ex030-target-windows)和[原软件菜单实测](../verification/legacy/native-menu-click-audit.md#live-menu-conclusion)分别对应不同目标与证据，不能叠加为全产品通过。

**加载验收的例子。** [正式 CLI 旧样本](../verification/product/parallel-save-hardening-live.md#ex030-cli-live-result)只有正常载入正对照，未命中启动作废；[Windows 九帧](../verification/product/parallel-save-hardening-live.md#ex030-cli-tab-layout-live)走诊断布局与受控排队；[自然加载](../verification/product/parallel-save-hardening-live.md#ex030-cli-natural-window)只用离屏进程测时和几何。三者不可合并为一次实际取消成功。诊断工具的 Python 回放需要对应本地原件，不是随源码交付的全量 CTest。

[心跳离线重放](../verification/control/control-diagnostics-tools.md#phase-cutoff)按日志打点区分首次判定和事后覆盖。采样附带的阶段状态是在判定后另读的；阶段按名称分别统计时可能相互嵌套，不能相加当作 CPU 耗时。

[输入和前景来源判据](../verification/control/control-diagnostics-tools.md#source-evidence)：等待续期、按键保持和当前前景是不同事实。不能从 `user` 状态推定操作者，亦不能用相同的前后采样排除期间切换。诊断不是操作许可。

<a id="pve-offline"></a>

## 不启动 PVE 现场的验证

**日常回归不需要 `build/pve30`。** [主窗编辑测试](../../tests/EditingTests.cpp)的 `identicalBoardRequestsAfterMove` 把[异步换板与嵌套读取](../verification/product/parallel-save-hardening-live.md#ex030-h2-late)移入普通 `pt-editing-tests`。使用独立合成的三个同内容文件，实际鼠标选中第二条自由线，M → T、X=20、Tab、Y=15、确认。核对三条线的身份、几何、层、线宽和附加字段，随后异步请求 B 和附带的 NET：

| 放弃框内的操作 | 必须观察到的结果 |
| --- | --- |
| 明确放弃 | 换到 B，板和网表分别成功一次，清空旧历史 |
| 默认回车 | 取消，板读取报告一次未替换，不启动 NET，A 的已修改工作副本仍可撤销 |
| 在框内同步读取 C，再在原框点放弃 | C 被拒，B 的请求已失效，板和网表均不发完成通知；A 的原始对象、编辑后对象和修订不变 |

每例还核对确认框关闭后同一读取观察者的完成、销毁，所有任务排空及输入原字节。开发自测 `dev1.log`、`dev2.log` 记录直接轮询时模态框内观察者提前销毁，改用外层 `QEventLoop` 交付完成事件，保留严格次序断言。只验证本进程 Qt 事件与业务结果，不能取代 [EX-030](../exploration-backlog.md#ex-030) 的真实外部送达、窗口前景和退出见证。

在项目根运行，构建目录须与冻结版本分开。以下 Python 测试只用合成数据，不依赖本机历史材料；Qt 需要已构建相应目标并配置 Qt 运行环境。

```powershell
python -X utf8 -I -B -m unittest discover -s tests -p test_pve_offline.py
$env:QT_QPA_PLATFORM='offscreen'
ctest --test-dir build/pve-migration -R '^pt-(editing|mainwindow-reentry)-tests$' --no-tests=error --output-on-failure
```

**历史复核与日常测试分开。** 下面的工具仅对已知批次生效，不从网络下载、不启动历史程序、不签发现场许可。只有显式 `refill` 才向旧目录补回缺件。正式归档、小包及临时副本位于忽略目录 `.local-analysis/pve-migration/`，不进 Git、不发布。下列子命令均用 `python -X utf8 -I -B` 调用。

| 工具及子命令 | 输入和边界 |
| --- | --- |
| [pve_source_check.py](../../tools/pve_source_check.py) | Windows、Python 3.12+、Git 以及 `acceptance-wave/ex030-orca/runtime-kit/payload` 原输入。只导入临时 Git 对象，核验源码树、两份锁文件和 13 份项目覆盖项，不检出上游、不依赖原 `src`，不代表依赖能重装或可完整重编。 |
| [pve_cli_check.py](../../tools/pve_cli_check.py) `prepare` / `check` | `prepare` 仅首次读取原两份 CLI 文本与五个固定解析依赖文件，生成 `cli-inputs.zip`。`check` 仅需该小包、仓库中的原静态比较器和支持权限限制的本机 Node（实测 26.15.0）。只调整比较器临时副本的模块根，重验 1299 处、464 种标识符；不加载待验 CLI，不修改 H2 原入口。初次依赖入口回退产生 DEP0128，按 `esrecurse` 声明的真实文件名还原后无警告。 |
| [pve_recovery.py](../../tools/pve_recovery.py) `audit` | 精简后用此入口。检查 `packages.zip`、32 批原位保留文件和离线原料；只有固定的 4458 个重复文件允许由归档代存。既不自动补件，也不接受原位文件被改写。 |
| `pve_recovery.py drill` | 只从归档按迁移前实际文件集逐批隔离还原，并从已有原料还原 2818 个构建文件。核验后回收临时副本，不写入 `build/pve30`。 |
| [pve_offline.py](../../tools/pve_offline.py) `verify` | 只读验证正式归档。旧 `audit`、`drill`、`pack` 都要求迁移前目录完整，精简后会拒绝；不应重建或覆盖已有归档。 |
| `pve_offline.py restore --batch live-chain` | 只在新目录 `original-live-chain` 展开迁移时实有文件。加 `--complete` 按清单从其他批同摘要内容补齐到 `view-live-chain`，不能视为该批原始现场。两者均拒绝覆盖，先在同卷临时目录复核再交付。 |

32 批 `read-*`、`live-*` 和 `select-p2` 的原有文件共 5063 份，其中 16 批是完整包；按清单构造的视图共 9842 份文件，含原清单在内只有 549 种内容。仅说明可以离线复核这些字节，不证明外置读取端、运行账户、宿主和计时条件可迁移。其他旧工具仍会使用原路径。移除任何原材料之前，须逐一解除路径依赖，另做留存决策与恢复核验。[H2 冻结资格](../verification/product/parallel-save-hardening-live.md#h2-renew-readiness)不得由本工具替代。

本地验收 `.local-analysis/pve-migration/`：Pi `cyxbmw/gpt-6.2-sol` high（`01a2c53e-be33-7218-90c9-9998df8f8e78`）首轮 `check-a` 两套 Qt 离屏测试 201 + 63 项通过，无跳过。首轮发现单批还原中断可能留下半包，改为暂存校验后发布。二轮确认临时目录允许使用项目专用根后续验，11 项合成测试、源码复算、小包静态核验和 32 批还原均通过，临时包 240404709 字节已回收。没有重跑现场、覆写原目录或验证断电恢复。记录见 `pi/`，原 Qt 日志见 `check-a/`。

<a id="pve-retire"></a>

### 第二阶段：历史运行包和构建缓存按需恢复

`pve-offline-v2`：正式归档 `packages.zip` 的 SHA-256 为 `eeab7d7a98c2e06d80cf214b1143a312a6d22ac3e3ed6082c0e749824ae7fee1`。它封存了第一阶段核对的 32 批实际文件，包括 16 批此前只保留部分文件的记录。**必须保留归档和 `.local-analysis/acceptance-wave/ex030-orca/runtime-kit/payload/` 固定原料**。Git 不含这些文件。只读核对不需要解包：

```powershell
python -X utf8 -I -B tools/pve_recovery.py audit
```

15 批已消费的旧构建只移除与 `select-p2` 同路径、同 SHA-256 的 `orcad/` 和 `runtimes/` 文件。版本差异、原清单、输入、探针、脚本、原 `.once` 记录和现场目录保留；没有更改冻结脚本使其跳过校验。下表仅用于旧工具确需原位材料时，**不是日常验证前置步骤**。

| 旧用途 | 必须补齐的批次或材料 |
| --- | --- |
| `read_route.verify_build` 默认读取 | `read-store` |
| `review_p1.py` | `read-store` 加 `read-p1-witness`；旧诊断路径改用 `read-p1-guard` 作为第二批 |
| `review_p2.py` 与 P2 旧测试 | 按 `p2_plan.BUILDS` 选择 `live-select-initial`、`live-keys-modal`、`live-values`、`live-commit-pair`、`live-chain`、`live-discard-wait`、`live-continuation`、`live-finish` 或 `live-transition-late`；早期转场另有 `live-transition`、`live-transition-warm`。直接引用其他批 Node 的测试也须补回该批，例如 `test_chain.py` 读取 `live-values`。 |
| 完整旧构建或重新编译时钟 | `--build-cache` 从固定原料还原 Bun、pnpm、Node 下载缓存及 GYP 头文件、导入库与版本标记。完整旧构建还须按[第三阶段恢复说明](#pve-source-slim)补齐源码及依赖，仍有 18 GiB 等原约束。 |

在无相关进程时按需执行一条，工具只补缺，已有文件不同即拒绝。Windows 下从同卷临时副本逐件移入，中断可再次执行，不是整体事务；不得以恢复为由重发旧命令或复用现场批准。

```powershell
python -X utf8 -I -B tools/pve_recovery.py refill --batch live-chain
python -X utf8 -I -B tools/pve_recovery.py refill --build-cache
```

本地结算见 `.local-analysis/pve-migration/retire-result.json` 及同目录清单与日志。移除 7276 个文件（分配 2647787576 字节），新增归档分配 240406528 字节，专用脚本和清单日志 2662400 字节，净减 2404718648 字节。14 项合成测试通过；隔离还原核对 5063 项与构建缓存 2818 项，另在隔离目录模拟补齐 `live-chain`、`read-store` 及全部工具缓存。保留 `select-p2`、`dist`、4 套 H2、79 个原始槽和 `bin/node.exe`。`src` 的固定源码及 `node_modules` 仍由旧策略预检、冻结比较器或重建工具读取，不能整树删除；离线源码复算不等于完整依赖可重装。

<a id="pve-source-slim"></a>

### 第三阶段：缩小第三方开发树

`build/pve30/src` 是本机生成的独立浅层检出，**不是 PT Renew 的 `src/`**。`pve-offline-v3` 首次对 10 个与固定 Git 对象逐字节一致的目录（含 `src/renderer`、`docs`、`resources`、`config/patches`）使用非锥形稀疏检出；[现行精简范围](#qa-heavy)再排除 30 个目录，不删除 Git 对象。保留 CLI、静态策略依赖、两份依赖锁、13 份本地源码差异和未跟踪的本地生成物。原 `check_source` 仍须通过，不能仅用 `git status` 推断可重建。

[依赖恢复工具](../../tools/pve_modules.py)按固定清单处理已有 Windows pnpm 布局。保留旧 CLI 比较器、esbuild、策略检查直接依赖、四个工作区包入口和八个入站链接所需的传递依赖。原始 `node_modules` 59279 个文件、10061 个目录、3851 个相对链接；精简目标为 8607 个文件、1322 个目录、239 个相对链接。恢复时保持原路径、大小、字节与相对链接文本；普通文件独立写入，不承诺复刻原硬链接、时间戳或 NTFS 权限。

**必须共同保留**精简树、`.local-analysis/pve-migration/modules.zip`（本机 SHA-256 `971deb3b3e3110c9a6572b09aa09951eecf974bea5829333ceddf63eef2ecd5a`）、`packages.zip` 以及第二阶段的固定原料。新包只保存尚无来源的独特内容，不是单独可用的安装包。受控代码以索引和逐内容摘要核验，不依赖 ZIP 时间戳或压缩器版本。日常产品开发不需要运行以下命令。

```powershell
python -X utf8 -I -B tools/pve_modules.py audit
python -X utf8 -I -B tools/pve_workspace.py audit
```

[开发树核对](../../tools/pve_workspace.py)只运行固定编译器做策略静态打包，比对 571 项输入及产物摘要，不执行产物。`pve_workspace.py drill` 从独立源码对象包检出，在临时树验证两级稀疏、精简编译及 13901 + 6842 项原样恢复。`pve_modules.py drill` 独立验证全量文件及相对链接恢复，结束自动回收。两项演练不改原仓库。不代表已执行 Windows 现场、完整重编或取得 H2 资格。

仅在需要完整第三方开发环境，且已核实没有相关进程、原 Git 检出及精简依赖未发生其它改动时，才按需恢复。`refill` 要求能创建本地相对目录符号链接，预留 2 GiB 后另需 3 GiB，不覆盖已存在的差异，部分补回可重试。`sparse-checkout disable` 只用于此处的嵌套 Git 仓库；不要在项目根省略 `-C`。如还需旧编译工具，另按[第二阶段](#pve-retire)补回构建缓存。

```powershell
git -C build/pve30/src -c core.autocrlf=false -c core.longpaths=true sparse-checkout disable
python -X utf8 -I -B tools/pve_modules.py refill
python -X utf8 -I -B tools/pve_workspace.py audit
python -X utf8 -I -B tools/pve_modules.py audit
```

`pve-offline-v3` 的本地记录在 `.local-analysis/pve-migration/source-plan.json`、`source-moves.txt`、`source-result.json` 及 `pi/`。指定 Pi `cyxbmw/gpt-6.2-sol` high（沿用 `01a2c53e-be33-7218-90c9-9998df8f8e78`）清理前后复核通过，含 21 项合成测试及清理后完整依赖还原。另在隔离副本从精简树和归档补回 1919 个缺项根，完整索引恢复为 `772551f5…`。本机清退 50672 个文件路径、3612 个相对链接，去重并排除仍被保留文件引用的空间后，依赖分配减少 1482945768 字节，稀疏文件分配减少 176399176 字节。新增归档分配 318898176 字节、专用工具和清单日志 127360 字节，按清理台账净减 1340319408 字节。未重编整个第三方环境，也未续用旧现场许可。

<a id="storage"></a>

## 历史构建空间与验收材料

本轮仅治理本机材料，产品暂停在 `v0.165.0-alpha`。按 NTFS 文件分配空间记账，排除重解析点、重复文件身份及仍被引用的内容。新归档和清理记录都在忽略目录 `.local-analysis/storage/`，Git 只含核对、恢复工具和测试。验收沿用上述 Pi 会话。不可用历史构建目录执行新版本编译。

### 1. 配置日志（`storage-v1`）

0.139–0.164（不含 0.150）共 25 个版本，按来源和固定索引核对 `alpha`、`dev`、`driver` 各一份 `CMakeFiles/CMakeConfigureLog.yaml`。这是编译器探测记录，不是 QtTest 日志。75 项分配 565657600 字节，`logs.zip` 分配 18100224，清单、日志和专用脚本 32768，净减 547524608 字节。归档 SHA-256 `af70bfbc0dcc52a65890ba66ef026d00c4a6f2f9e8ad9cce8664e799aeb5cec4`。4 项测试及 25 版隔离恢复通过，结算后复核 7804 个保护路径。

`python -X utf8 -I -B tools/build_archive.py audit logs` 核对归档；`drill logs` 逐版恢复再回收；`restore logs --slot router139` 仅在专用目录下新建 `logs-router139/build/...`，拒绝覆盖，恢复范围仅为相对路径及文件字节，不恢复时间戳和权限。`pack` 仅初始化使用，不能覆盖或以精简后的目录重打。原位操作记录见同名 `.json`、`.txt`；一次性结算脚本不重跑。

### 2. Qt 自动生成物及 Ninja 缓存（`storage-v2`）

同 25 版仅 `alpha`、`dev`，白名单及独立固定索引限定 14700 项 Qt 自动生成物和 50 份 `.ninja_deps`。没有把 `CMakeCache.txt`、`build.ninja`、QtTest/CTest 日志、EXE、DLL、驱动或手写源文件转储。`generated.zip` SHA-256 `5380423d975591a829befdb0546006b6161e73664258a5dde8475b3f66a17a49`。5 项测试及 25 版实际隔离恢复通过。分配减少 368929936 字节，归档 22986752，清单和逐件日志 3883008，净减 342060176 字节。7804 个保护路径复核一致。

将上一节命令中的 `logs` 改为 `generated` 可核对或隔离恢复。两包不是可直接复编的构建树；旧版本完整重编应按对应 Git 提交另建隔离目录，不在旧回执目录运行 Ninja。若需原验收程序，使用 0.165 测试程序轮换记录，不能用重编结果替代。

### 3. 保留 0.150 失败复现环境（`storage-v3`）

`python -X utf8 -I -B tools/history_audit.py repro` 固定核对 `build/router150/` 的 2087 个文件、首轮三份回执及其输入输出、`candidate-fix1.zip`。首轮 GUI 退出 81 是[应保留的历史失败](editing.md)，不可算作产品通过。两份 CTest 原日志均 30 项，不重新执行程序。

先在隔离副本压缩、解压一份静态库，再仅对首轮 `alpha`、`dev` 的 326 个目标文件和 6 个项目静态库做 NTFS 透明压缩。无需还原即可读取；不改目录压缩设置，不含程序、驱动、修复版、回执或日志。7 项合成测试通过，逐件核验压缩前后路径、身份、修改时间和内容。分配从 357408768 减至 125591552 字节，扣除本机 `repro.py`、`repro.json` 和 `repro-result.json` 77960 字节，净减 231739256 字节。

### 4. 早期交付包与原部署（`storage-v4`）

`.local-analysis/priority-one/` 的 `rc12`、`alpha12-final`、`alpha13`、`alpha13-final`、`alpha14h` 五个 `artifacts` 合计 741.95 MiB。原部署是历史验证输入，源码附件也在各自交付清单内；五份 ZIP 摘要互异，即使版本号相同也不能互换。按文件内容计的额外副本 441.37 MiB 与已在 ZIP 内的展开文件有重叠，不能相加或当作释放量。保持原位只读，未删除文件或新增长期副本，净释放为零。参见 [0.12](../releases/v0.12.0-alpha-verification.md)、[0.13](../releases/v0.13.0-alpha.md)、[0.14](../releases/v0.14.0-alpha.md)。

`python -X utf8 -I -B tools/history_audit.py deliveries` 核对 30 个外层文件、部署与回执，`drill` 逐批从对应 ZIP 隔离恢复 122 项，共 610 项，另核 10 个 Qt 源码附件摘要，不解包源码、不执行程序。首轮合成测试因 Python 3.15 移除 `Path.is_reserved()` 两项报错，改为优先使用 `os.path.isreserved` 后 9 项全过，五批实测通过。该工具核对历史字节，不代替当前发行策略、签名或干净 Windows 运行验收。

### 5. 回执链和空间复核（`storage-v5`）

以下工具只读，固定材料不在 Git 中。`python -X utf8 -I -B tools/receipt_chain.py` 核对本机 0.139–0.165 的 110 份回执与 1102 个输出、2764 个原位保护文件、11 份候选及专项包、150 个轮换程序和 338 件最新构建中间件。610 次输入与日志匹配中，330 次取原位、156 次取轮换包、124 次取对应候选；同一文件可被多次引用。0.144 和 0.148 的三次旧铜测试程序匹配独立失败包，不能从当前重编结果推定。首次实现将 `alpha-copper-failed-a.zip` 当作目录而拒绝，改为匹配固定批次名后通过。原退出码 0 共 103 份，8 共 5 份，81 共 2 份；核对这些记录不等于重新评判截图或覆盖历史业务失败。

`python -X utf8 -I -B tools/storage_report.py --depth 3` 汇总物理分配，`--json` 给出各层完整字节数。Windows 按 `FileStandardInfo.AllocationSize`、卷号及文件身份统计，跨目录硬链接计在排序后首个路径，不进入重解析点。父项含子项；不含目录和文件系统元数据。读取失败不报告为零。文件变化、其它进程造成的卷可用量变化不归为治理收益。

`python -X utf8 -I -B -m unittest discover -s tests -p "test_storage.py" -v` 12 项及原 `test_pve*.py` 21 项通过。指定 Pi `cyxbmw/gpt-6.2-sol` high（`01a2c53e-be33-7218-90c9-9998df8f8e78`）各阶段验收及末轮七条命令通过。本轮 14825 个散文件分配减少 934587536 字节，透明压缩减少 231817216 字节，新增两包分配 41086976、全部专用脚本及清单日志 3997832（含跨阶段复核脚本 4096），台账净减 1121319944 字节。工程约 7.77 → 6.73 GiB；完整工程实测另包括 Git、受控代码及验收会话变化。未更改 PVE 环境、冻结验证脚本或产品行为，未重跑 GUI 或 Windows 现场。

<a id="qa-storage"></a>

### 旧验收脚本的引用与缓存（`qa-storage-v1`）

以下命令在工程根执行，使用本机固定材料，不重跑旧程序，不读原软件安装，不下载工具。日常回归仍用[独立源码入口](#qa-local)，不需要先还原旧构建树。历史审计用对应标签，避免拿改动后的测试代码核对旧回执。

```powershell
python -X utf8 -I -B tools/qa_parity.py
python -X utf8 -I -B tools/qa_drivers.py
python -X utf8 -I -B tools/qa_cache.py audit
python -X utf8 -I -B tools/qa_cache.py drill
python -X utf8 -I -B -m unittest discover -s tests -p "test_qa_storage.py" -v
```

- **仅复核历史**：[早期回执](../../tools/qa_parity.py)提取 `.local-analysis/priority-one/parity/` 下 `gate.py`、`settle.py`、`audit.py` 的核对逻辑；不执行旧文件、不需要旧代理工作区或旧 EXE。索引固定 7266 个文件，另核两份原始会话。只把有原结算标记的 167 批纳入通过核验：双配置 334 份 CTest 日志各 30 项，GUI 输出 2119 项，按实际请求路径比对 1232 张 PNG 的工具返回字节。分窗口核 2553 次调用配对、原模型、推理强度及验收结论，不是重新看图。另 46 批没有结算标记（GUI 退出 0 有 36 批、81 有 7 批、无回执 3 批），不因单个命令成功而改判。两份全会话中仍有 34、23 条历史错误记录。
- **可复用与已迁移**：[驱动依赖](../../tools/qa_drivers.py)以实际 Ninja 规则识别 0.139–0.165 的输入，不从目录名猜测。27 个版本共用 9 份驱动源码。`repeat155/driver.cpp` 供 11 版使用，`router149/driver.cpp` 供 6 版使用；`router145` 经 CMake 引用 `router143` 的驱动，优先用 `corrected/review.inc`。规则、驱动、片段和共用元数据共 95 项。用 10 份已核回执比对 `reentry1`：8 个历史场景的 12 份板图或网表摘要对应[原生方法与通过行](#qa-native-flows)，另 2 个场景对应[程序回放](#qa-harness)的 14 份 PCB。这里只证明基线与执行记录的对应，不宣称覆盖全部旧操作；其余 17 版不据此清退。旧 `rcverify`、`oldboard.inc` 和各版工作流不再是日常入口的依赖，仍是历史追溯材料。
- **仍有调用者**：`build/priority-one/product`、`build/ex030-target` 等目录的静态库仍有旧构建工具、现场候选或检查器引用。旧 `build/release` 也有历史驱动按原路径链接。保留路径，不用同名新编库或硬链接替代。H2、`pve30`、最新 `silk165`、回执、部署和失败程序不纳入本次压缩。

[缓存工具](../../tools/qa_cache.py)限本机 15 个历史配置。用 CMake 源根与构建根、类型白名单、固定路径和内容索引核实 1857 个不小于 16 KiB 的文件，与 8008 条保护路径无交集。排除 `build.ninja`、早期清理清单同路径同摘要项及多硬链接、重解析点。压缩前后的文件身份及修改时间索引均为 `56eb649837d3580f23c994ba810d2c7102d842a8c7d24566ffeb23c64f7278f8`，逐件长度和 SHA-256 一致。

| 类别 | 文件 | 压缩前分配字节 | 压缩后分配字节 |
| --- | ---: | ---: | ---: |
| Qt 自动生成与 Ninja 依赖缓存 | 1634 | 85188608 | 23945216 |
| CMake 配置日志 | 15 | 145825792 | 23322624 |
| 编译目标 | 202 | 91463680 | 33935360 |
| 0.138 两配置静态库 | 6 | 146456576 | 49967104 |

NTFS 原位透明压缩从 468934656 降至 131170304 分配字节，减少 337764352 字节（322.12 MiB）。未删除、未新建持久归档；逻辑字节不变。操作前状态 `d228ba516e5845277631b850302df2dbaa89f968c6d6b3af5574a4f80f4437eb`，操作后 `f57bf58a58b5001cdbcb10ddb5f13fe48cbae96462c9bddda700fc2ea4789d8f`。工程净变化另含 Git、脚本及会话增长。

`audit` 只读；`drill` 在 `.local-analysis/storage/` 临时目录对四类各一份独立副本做压缩与解压往返。普通读取无需还原。仅确需变更压缩状态时，先停止相关构建和验收、核对引用及目录联接，确保留足 2 GiB 余量再预留清单逻辑大小；从最新 `audit` 核实完整状态，使用 `expand --state <状态摘要>` 解压或 `compress --state <状态摘要>` 压缩。仅对明确列出的普通文件调用系统 `compact.exe`；不递归、不改目录默认属性。进程检查不是独占锁，操作非事务；中断后重新核验再决定是否继续，不回放历史状态摘要。

本轮验收沿用 Pi `cyxbmw/gpt-6.2-sol` high 会话 `01a2c53e-be33-7218-90c9-9998df8f8e78`。压缩前 `f3b0f6c7` 至 `f896bec6` 验 10 项及四类独立副本往返；压缩后 `1b049c6c` 至 `a7813fe5` 验 12 项、四类往返、驱动对应、早期结算、0.150 失败复现树、五份交付及两组回执链。主开发核对两段全部调用与返回；另验 QA 32 项（含上述 12 项）、存储 12 项、PVE 21 项，H2 147 项、PVE 5042 项保护材料仍与摘要一致。只做验证工具及存储治理，没有重编产品、发起现场请求或覆盖旧记录。

<a id="qa-heavy"></a>

### PVE 开发树和大板测试输入（`qa-storage-v2`）

仅处理 `build/pve30` 与 `.local-analysis/priority-one`。先核对使用方、文件来源、活动进程和链接，再用固定源包隔离检出、按清单压缩独立副本并解压。两处合计减少 130274800 分配字节（124.24 MiB），未增永久归档。工程总量另计工具、Git 和验收会话变化。

| 位置 | 原分配字节 | 现分配字节 | 实际减少 |
| --- | ---: | ---: | ---: |
| `build/pve30` | 2375781304 | 2265572808 | 105.10 MiB |
| `.local-analysis/priority-one` | 1297394304 | 1277328000 | 19.14 MiB |

[开发树](../../tools/pve_workspace.py)在非锥形 Git 稀疏规则中追加 30 个目录，主要是移动端静态资源、第三方桌面功能和测试夹具。仅省略与独立上游检出完全一致、无本地差异的 6842 个受控文件，分配 56677736 字节，扣除嵌套 Git 自身变化后净减 56661488 字节。核对原位规则为 `EXCLUDE + EXTRA`，跳过集合正好 20743 项。其他 17020 个普通文件（不含嵌套 Git 和顶层依赖）与 8 个相对链接不变。保留 11 份修改、2 份本地新增、5 个未跟踪生成物、原 Git 对象及固定原料。`audit` 接受原 10 目录、扩展 40 目录及完整检出，不接受任意混合；`drill` 在临时检出依次验证两级状态、571 项策略输入及静态产物，再分两步还原。需要完整源码时按[原恢复步骤](#pve-source-slim)在嵌套仓库禁用稀疏检出；不对本工程或嵌套仓库执行 reset、clean。完整构建仍需独立授权。

[缓存工具](../../tools/qa_cache.py)的 `--development` 与上轮默认集合分开。只压缩精简依赖树内 273 个至少 32 KiB 的单链接普通文件、6 个指定第三方构建中间件和 9 个可再生输入。未处理两个多硬链接候选。288 项分配从 146202624 降至 72589312 字节，长度、内容、文件身份和修改时间不变，状态摘要由 `a9648ef9ba505367d6896f90a5f9f2510e10be78875cee91d1c1f94770044c68` 变为 `468a0492a32e09fb01dda77c05e586017c73f37b4ba09b013ba5c8026df816b8`。只有恢复精简依赖布局时才适用此固定集合；通常读取无需解压。需要解压时按[原位约束](#qa-storage)使用 `expand --development --state <刚核验的状态摘要>`。

[合成输入工具](../../tools/qa_fixtures.py)提取 `v48/bench.py`、`v49/drive.py`、`v50/bench.py`、`v54/bench.py` 的大样本生成规则，不执行旧脚本。包括空行、5000 和 199999 条走线、1／500／20000 网、5000 和 199996 个焊盘及两段丝印，合计 27189032 逻辑字节。`drill` 无需旧输入，生成后回收；`create` 仅向全新的 `.local-analysis/storage/synthetic-boards/` 写出同一组文件，拒绝覆盖；`audit` 对照本机九份原输入。旧 v48–v54 测量脚本仍引用原始路径，因此保持原位，不能将新生成物用作旧现场证据。

```powershell
python -X utf8 -I -B tools/qa_fixtures.py drill
python -X utf8 -I -B tools/qa_fixtures.py audit
python -X utf8 -I -B tools/qa_cache.py audit --development
python -X utf8 -I -B tools/qa_cache.py drill --development
python -X utf8 -I -B tools/pve_workspace.py audit
```

**未清退的主要材料**：`read-*` 和 `live-*` 里 45 份大脚本有 37 种内容，虽在 `packages.zip` 中有对应字节，仍在原位保护集。`dist`、`select-p2`、四套 H2 和所有消费标记不动；5 批交付的 610 个展开文件及 10 份 Qt 源码附件仍属于[原始验收材料](#qa-storage)，不能把整套同版本程序视为可交换。没有修改任何验收脚本以接受原件缺失。

同一 Pi `cyxbmw/gpt-6.2-sol` high 会话预验 `90a2bc33` 至 `15782021`、复验 `591dd10e` 至 `687503b6`。17 项专项单测、隔离恢复和静态核验均通过。主开发另核 QA 37 项（含专项）、存储 12 项、PVE 21 项，CLI 固定比对 1299/464，原位 5042 项保护文件和 H2 147 项匹配，早期 167 批与产品 110 份历史回执保持原判。未启动产品或现场。

<a id="qa-orca"></a>

### 外部评审树与离屏输入（`qa-storage-v3`）

主工程 [归档核验工具](../../tools/qa_orca.py) 只读 `.local-analysis/storage/` 中两份固定 ZIP 及现有五套部署的 10 个已核原件。`python -X utf8 -I -B tools/qa_orca.py drill` 在空槽中恢复 724 项并自动回收；`restore` 发布到全新 `orca-restored/`，按原树名和相对路径取用，不重新注册工作树、执行程序或覆盖文件。Git 跟踪的未修改文件按包内 `index.json` 的提交追溯。恢复的是历史材料而非新验收或重新许可。

- `orca-retired-v1.zip`：原 v57/v58 四树，492 项和 10 个部署引用。`v58-track/.local-analysis/priority-one/board20/driver/steps.inc` 是含 0.20 项目检查的末版，非早期 0.15 摘要的替代品。0.14 候选由本地标签 `archive/orca-v0.14.0-alpha-rc1` 保留；原 EX-041 提交 `87e6ff8a` 已在当前历史中，不表示研究闭环。
- `orca-reviews-v1.zip`：两棵[普通评审树](../verification/product/engineering-review.md#本机回执定位)的 222 项材料，包括 8 份工作区源文件原字节、原始补丁、失败记录及测试日志。`7ba93d73` 上 core 的 `--full-index` 与 history 的 `--abbrev=7` 差异均与当时交付补丁逐字节相同；改动已在 `ad64cb2c` 集成，不重复应用到主树。首轮临时 ZIP 未关闭读句柄导致 Windows 拒绝改名，关闭后在新临时目录重建并验收。

`qa_orca.py inputs` 由[工程代码](../../tools/qa_fixtures.py)生成 A/B 板、A.NET、混合板和单轨 OWN_TEST 库，五项与旧原件摘要一致。[旧探针入口](../../tools/priority_windows.py)的新离屏批次使用私有临时输入并记录来源，禁止与现场混用。旧回执仍比对历史启动参数；不重签原候选，既有测试程序可能与当前源码不再匹配。日常回归用[独立入口](#qa-local)，不需要 Orca 或旧探针。

`site` 是单独的原位审计，按工作树根相对路径核 `review-tools-20261210` 6831 项和 `ex030-h2-runner-resume` 318 项本地专项材料及 H2 147 项。首次核对少算 `.local-analysis/` 前缀被拒，按原清单路径修正，未改基线。冻结的 `h2_candidate.py` 及对应历史启动参数必须保留原路径；不把隔离恢复当作解除现场依赖。两棵现场树、原始参数和签发条件不变。

指定 Pi `c02f4db2` 至 `2e505f0c` 复核 5 项专项、8 项历史回执、合成输入、隔离恢复与原位校验。主开发另验空用户目录、空 PATH、模拟启动参数与回放一致；隔离 Git 根按原补丁逆向还原 8 份源码与基线一致（不在主树子目录直接用 `--no-index`，否则可能跳过补丁）。仅对 1100 项身份及内容均未变化的两棵普通评审树收回已集成补丁，正常移除工作树及本地分支，再验 724 项。移除文件分配 11732824、管理文件 91040，新增 ZIP 分配 397312，材料净减 11426552 字节，不计源码、Git 增长和验收会话。

<a id="qa-archives"></a>

### 归档直接读取与按批恢复（`qa-storage-v4`）

[统一归档入口](../../tools/qa_archives.py) 不导入旧批次脚本或启动其中程序。归档视图与现场原件是两种证明：前者用于日常核对、按需取样，后者仍须全部在原位且字节一致。保留至少 2 GiB 空间；`restore` 仅接受下列两类选择，先隔离逐项核对，再发布到 `.local-analysis/storage/` 下的新目录，不覆盖已有目录。

```powershell
python -X utf8 -I -B tools/qa_archives.py audit
python -X utf8 -I -B tools/qa_archives.py drill
python -X utf8 -I -B tools/qa_archives.py restore --batch read-store
python -X utf8 -I -B tools/qa_archives.py restore --slot rc12
python -X utf8 -I -B tools/qa_archives.py originals
```

- `audit` 从 `pve-migration/packages.zip` 的固定原始清单推导 26 批 45 项脚本（37 种内容），排除原本缺失项和 `read-store` 等 3 批已结算的 CLI 重复件。`--batch` 仅交付 `scripts-<批次>/` 下的这些差异脚本，不能据此启动现场。完整旧包还原见[离线工具](#pve-offline)。
- 五批交付各保留其独立 ZIP、`package-result.json`、`SHA256SUMS.txt` 与 `windeployqt.log`。Qt Base/SVG 源码统一只从 `alpha14h/artifacts` 各读一份，用 22 个实物复算原 30 项外层指纹，不按版本号替换候选。ZIP 内 610 项（135 种内容）连同 30 项外层必须匹配旧全树指纹。`--slot` 交付 `delivery-<批次>/` 下完整 128 项。`drill` 逐批恢复后回收。[工作树恢复](#qa-orca)的 10 个引用也改为按批从原 ZIP 直接读取并对照归档的固定摘要。
- 空 PATH、空用户目录、11 个工程脚本和 25 个源文件（22 个交付来源、1 个 PVE 包、2 个 Orca 包，共 495076786 字节），无需原展开部署、`build`、外部工作树或其余 Qt 附件，隔离恢复 45、640、724 项。实际发布临时 `rc12` 和 `read-store`，二次发布被拒；无原始清单不能通过 `originals`。无长期新归档。
- `originals` 另核原位保护 5042 项（含 34 个消费标记）和[五套交付原件](#qa-storage)，不从包中补缺或修改原验收器；完整原位 PVE 与离线原料仍用 `pve_recovery.py audit`。45 份脚本、原展开交付和各批 Qt 附件仍是保护材料；本阶段解除的是归档读取依赖，未解除原件保护，释放量为零。

指定 Pi `894ed96b` 至 `61f81dad` 五条命令通过。主开发另验 QA 48、存储 12、PVE 21，确认错用同版本 0.12 包时交付和工作树恢复均拒绝。隔离检出不需要的原脚本、展开部署与 8 份重复附件共占 1118563688 分配字节；不是已释放空间。

<a id="qa-harness"></a>

## 真实程序离屏回放与证据核对（`qa-harness-v1`）

[独立 Qt 驱动](../../tests/gui_harness/Driver.cpp)和[回放工具](../../tools/qa_gui.py)不再依赖本机历史驱动源码、按版本拼装的 `workflow.inc` 或旧版菜单分支。只加载本机已验收的 `build/silk165/alpha/pt-renew.exe` 和同目录固定 `pt-pcb-check.exe`，不重建产品，不把插件加入发行程序或主工程的 30 项 CTest。旧驱动、失败包、截图和原回执仍供历史追溯，不能用新回放替换。Git 不含受验程序和旧材料。

### 构建、运行和只读复查

仅在 Windows 本机工程根目录执行。首次构建需要 Qt 6.12.0 MSVC x64、Ninja 和 CMake。驱动源码、元数据、注册表隔离头和独立 CMake 文件共同确定缓存目录，临时编译树自动回收，`build/qa-harness/` 只保留按内容标识的 DLL 和构建回执。重用时检查源码和 DLL 身份。首次构建后记下输出的驱动摘要，运行结束另行保留回执摘要；批次名使用未占用的小写字母开头的短名。以下 `b` 仅为示例，不属于已验收证据。

```powershell
& ./scripts/Enter-QtEnv.ps1 -QtPrefix "$HOME/scoop/apps/qt6-msvc/current" -BuildAction { python -X utf8 -I -B tools/qa_gui.py build }
python -X utf8 -I -B tools/qa_gui.py run b --driver "构建输出的驱动摘要"
python -X utf8 -I -B tools/qa_gui.py audit b --receipt "运行输出的回执摘要"
```

`run` 限定 Qt offscreen，使用进程私有 HKCU、非原生文件框、独立临时目录和新建合成板。两个场景各启动一次真实程序；拒绝复用证据槽，失败保留错误和已产生的输出。按事件顺序、完整文件集合、逐阶段预期字节和检查器重读核对；`audit` 不执行受验程序，要求回执绑定的工具、驱动、候选及输出仍一致。后续若改变工具，应使用对应 Git 版本复核旧批次，不能重签旧摘要。

- `move` 对应 0.164 `gui-b` 的基线：键盘与鼠标选菜单，锁定其它属性，未变化拒绝、取消、分别移动文字和圆弧、撤销、重做及重开。13 图，含输入共 7 份 PCB。
- `keys` 对应 0.165 `gui-a` 的基线：9 条 KEY 的绑定状态、字段焦点、建议、错误尺寸拒绝、字面文本、编辑和放置、历史及重开。14 图，含输入共 7 份 PCB。宏正文通过编辑器填入，不代替按键录制用例。

### 本机已核验的批次 a

`python -X utf8 -I -B tools/qa_evidence.py` 只读复核 `.local-analysis/qa-harness/a/receipt.json`（SHA-256 `70550aaea55576adab74d85968bb32b279ebe1b1b8eddfef22b2f31e1e9bca36`）、两份基线及 `.local-analysis/pve-migration/pi/` 既有会话的固定前缀。逐工具调用核对三条正式命令、返回、模型与 27 个真实 PNG 载荷；同名图片按场景区分。它复查原图身份与实际读取记录，不自动判断视觉质量，也不要求不同视口像素相同。

Pi `cyxbmw/gpt-6.2-sol` high（`01a2c53e-be33-7218-90c9-9998df8f8e78`）实跑 0.165 Alpha 两个场景并逐图查看，14 个板图与对应历史原件逐字节一致。两组合成测试各 6 项通过，110 份旧回执和 1102 个输出复核通过，原有 7 份非零退出不改判。最初辅助查询只看第一个返回片段漏掉图片，现遍历全部片段。不是重验 0.164 程序、原 AUTOTRAX 兼容、Windows 桌面现场或生产放行。

<a id="qa-local"></a>

## 独立源码回归（`qa-harness-v2`）

日常验证用[独立入口](../../scripts/Test-LocalQA.ps1)，不是重放冻结候选。需要 Windows x64、PowerShell 7、Python 3.12+、MSVC、CMake、Ninja、Qt 6.12.0 MSVC（含 Test 和 offscreen 插件）及驱动使用的微软雅黑字体。本次为 0.165 Alpha、Release、走线能力开启；不包含 Dev、真实桌面输入、原软件往返或 H2。无须旧版构建、PVE、Node、代理会话或网络。保留 2 GiB 后另预留 2 GiB。默认 Qt 位于 Scoop，其他位置用 `-QtPrefix`。

```powershell
# 在工程根目录使用未占用的批次名。保存实际输出的回执摘要，不从待验目录自行重算作为信任来源。
pwsh -NoProfile -NonInteractive -File scripts/Test-LocalQA.ps1 -Slot local1
python -X utf8 -I -B tools/qa_local.py audit local1 --receipt "运行输出的回执摘要"
```

[执行器](../../tools/qa_local.py)按当前工作树内容拷贝源码、测试和必要脚本，前后核对输入。只在 `build/qa-local/` 的新临时目录编译和测试，不对原构建目录执行 Ninja。校验 30 个测试名称与通过状态、4 组 Python 实际运行数量、26 份 QtTest 日志以及同内容换板三种决策、过期保存、回路、重复放置、跳转及 KEY 的关键行。实际 GUI 复用[两个场景与预期板图](#qa-harness)，但主程序、检查器、插件全部从本批源码生成。QtTest 计数含初始化和清理，不能与 CTest 数量相加。

每批仅在 `.local-analysis/qa-local/<批次>/` 留构建日志、测试结果、场景证据、回执和三份 GUI 程序文件的 `candidate.zip`。不把普通测试 EXE 当作正式版本交付；CTest 返回失败或超时另存 `failed-tests.zip`。临时构建树自动回收。拒绝复写批次；失败记录不可作成功回执。`audit` 只读，依赖运行时源码与脚本原字节、该批证据和独立保存的摘要，不执行归档、不重评截图。复核旧批时按对应 Git 版本及换行配置检出，不用新版本重签回执。

### 独立回归批次 a

`qa-local/a` 回执 SHA-256 `f3952ebd3bc3ca5093f95eafc855101d3e614abf5e1bb5d662fad7e7c0e4eb21`。207 个构建输入共 3472730 字节，另绑定 7 个运行脚本。CTest 30/30、QtTest 1962 条、Python 71 项；移动 13 图、KEY 14 图共 27 图，含输入在内的 14 份 PCB 均经新编译检查器重读，另与第一版逐字节对照一致。所有临时构建文件已回收，82 份本批材料分配 4673328 字节。指定 Pi `cyxbmw/gpt-6.2-sol` high 同会话实际执行并逐图检查；核对工具返回及 PNG 载荷通过（消息 `b5568453` 至 `e373969f`）。自动回归自身无需 Pi；指定模型验收仍按分工执行。

另用 Git 索引独立检出上述 214 项，保留当前 Windows `core.autocrlf=true` 及项目属性，全部与回执一致。仅带本批材料、空 `PATH` 且无 `.git` 和 `build` 复核：第一次完全移除用户目录变量时，公共回放模块初始化 `Path.home()` 失败；指定空的临时 `USERPROFILE` 后仅用 Python 复核通过，未读取真实用户设置。7 项入口测试含这一条件下的源码加载检查。空环境结论限只读审计，不代表无 SDK 可以编译。

<a id="qa-native-flows"></a>

## 菜单、模态与换板的 Qt 原生回归

在原有 30 项 CTest 内分两轮增加 9 + 10 个必测数据行，不增产品菜单或发布依赖。[共用测试助手](../../tests/NativeFlow.h)用本进程真实菜单、模态对象的父级链和事件循环等待，不启动外部输入工具。板图、网表及另存副本均在 `QTemporaryDir` 内新建，旧场景仅提供合成数据与摘要，测试不读历史目录。

- [NetlistTests](../../tests/NetlistTests.cpp) `protectedLoopThroughConfirmation` 三行：通过 N → R 在交错的两个回路中保护第 18、42 行，查看保留路径并返回候选。核对默认取消、确认中隐藏已布层作废、221 mil 拒绝后改为 220 mil 重算并提交。只删除第 20、22 行，撤销、重做和重开逐字节核对；板图前后与网表摘要取自 `router154/gui-a`。
- [ShellTests](../../tests/ShellTests.cpp) `repeatMixedArtworkFromMenu`：R → R 依次重复圆弧、填充和镜像文字，覆盖取消、隐藏层、零偏移、第 100 份越界整批拒绝、保存点、重做后继续按末份偏移及重开清模板。`jumpStringMenuAndExactKey`：J → S 键盘和菜单鼠标路径与 KEY 完整匹配对照，含元件备注、关键字正文、重名、隐藏图层，居中不改变缩放、选择及历史。基线为 `repeat155/gui-c` 和 `jump159/gui-a`。
- [MainWindowReentryTests](../../tests/MainWindowReentryTests.cpp) `pendingReadRejectsArtworkDialog` 四行：在重复或文字跳转框准备提交时，以线程池闸门隔开请求和结果。读取与保存点相同字节的另一文件或不存在的文件。旧框不得接受、在途不得另存，只有一次读取完成；成功时清空模板与历史，失败时保留文档、中心和撤销／重做保存点。该测试经 `requestOpenFile` 发起读取，不证明桌面按键送达。

### 已知边界与诊断

`.local-analysis/qa-local/native-dev/`：首轮专项 `protectedLoopThroughConfirmation` 等待 90 秒超时，只留下编译日志。测试助手改为沿 `QObject` 父级链检查跨窗口归属，避免 `QWidget::isAncestorOf` 漏认顶层对话框。B 轮原失败日志及两份程序 `failed-b.zip` 保留。记录编辑后的 `sourceBytes` 仍描述冻结原件，修正测试分别核对来源字节、当前几何与另存字节，不改写入逻辑。

`native1`、`native2` 的历史告警：Qt 6.12.0 离屏下，读取使旧框失效，关闭期间 `focusChanged` 又同步触发 `editingContextRefreshed`。`signal-b.txt` 和 `signals-c.txt` 记录同一框两次 `rejected` 和 `finished(0)`；四行均只有一次 `boardLoadFinished`，没有接受或误写。当时允许最多两次拒绝，现已改为[只允许一次](#modal-reentry)。

### 独立回归批次 native1（`qa-harness-v3`）

仍使用 `scripts/Test-LocalQA.ps1`，换用新批次名。`qa_local.py` 按套件逐行要求九项各通过一次，不能用其它用例凑总数。原批次 `a` 的审计绑定 `qa-harness-v2` 源码及脚本；不能拿新源码覆盖原证据或代替其复核。当前批次只读命令：

```powershell
python -X utf8 -I -B tools/qa_local.py audit native1 --receipt d2ff25a42f725b5bd3ad6d6f0858277aa8f0813bc959e0eaf1afe1e289327c55
```

Pi `cyxbmw/gpt-6.2-sol` high 同一会话（消息 `7b7b6bd5` 至 `d0acaf71`）实跑入口测试 8/8、208 项独立构建输入、Alpha CTest 30/30，QtTest 1971 条及 Python 71 项通过。新增用例见 `.local-analysis/qa-local/native1/` 的 `netlist`、`shell`、`mainwindow-reentry` 三份 `*-test-results.txt`。原移动和 KEY 两场景另验 27 张图，逐个核对实际图片返回，14 份板图与批次 `a` 一致；这些图不是新增九行的截图。未改产品版本或验收原件。独立批次 82 份材料分配 4689712 字节；开发阶段专用调试树确认可清理的 258 个文件分配 183878184 字节，非历史瘦身收益。

<a id="qa-native-editing"></a>

### 盘孔、定位、恢复、放线与保存确认

在[主窗口测试](../../tests/ShellTests.cpp)和[重入测试](../../tests/MainWindowReentryTests.cpp)复用[原生测试助手](../../tests/NativeFlow.h)操作本进程菜单、快捷键、模态框和临时文件。历史批次仅用于核对合成输入与预期结果的固定摘要，执行时不从历史目录加载板图或程序。以下十行连同上一轮九行纳入[独立回归](../../tools/qa_local.py)的逐项检查，不能用其它通过行补数量。

- `repeatLandSequence`：以 `repeat156/gui-a` 为基线，从 P 菜单放置通孔盘、过孔和底层矩形贴片，通过 R → R 重复。80 mil 盘中心间隔 89 mil 拒绝、90 mil 通过，另查边界越界、第三份碰线、零偏移、隐藏层、撤销重做和末份续放。失败后修正同一窗口并重试，整批不能部分写入；重开核对 7 盘、5 孔。
- `jumpPinMenuAndExactKey`、`jumpNetworkSourceRoundTrip`：取 `jump160/gui-b` 和 `jump161/gui-a`。用 J → P 的片段查找与 KEY 完整匹配区分同名自由盘、引脚、无名盘和过孔；用 JC、JN 区分位号、网名和引脚名。对照大小写不同的网名、隐藏层与冲突引脚，在弹框中换网表再切回，核对旧框作废、视图中心、缩放和输入字节。未修改原有大小写歧义及 NETDEF 切换测试。
- `restoreDeletedTracksInBatches`：取 `track163/gui-a`，实际点选三条走线并按 Delete，U → U 取消、KEY 5000 按剩余上限预填、隐藏层减量预览。分两次恢复 2 + 1 条，核对原行、走线身份、另存字节、撤销／重做保存点和重开后的空历史。
- `currentTrackAcrossBoards`：对照 `track162/gui-b`。KEY 设置取消或隐藏目标层均不得提交；C → T 回读，P → W 先按第 3 层 24 mil 放线，再按第 6 层 40 mil 拒绝重叠后另放一线。新建简单板 F3 仍固定 12 mil，拒绝内层，明确选顶层后两段折线一次提交和撤销。不是电气连通或生产验证。
- `ownedSaveLosesAuthority` 五行：Ctrl+S 更新自有副本确认期间，用线程池闸门控制下一次 `requestOpenFile`。成功换板、取消、第三次同步读取使换板失效、读取失败、结果尚未到达五种情况下，继续点击旧确认都不得更新原副本或生成备份。核对 watcher 回收、通知次数、修订、工作副本与保存点。保留原板时还要求不重新聚焦即可用保存动作打开新确认，并独立检查画布获焦后的 Ctrl+S。

**`native2` 历史告警**：`.local-analysis/qa-local/editing-dev/` A 轮在 `cancel`、`superseded` 两行发现保存动作未立即恢复；B 轮单独等待仍失败。`signals-a.txt`、原日志和 `failed-a.zip`、`failed-b.zip` 保留。C 轮只验证了重新聚焦后恢复，未修复产品；[后续修复](#modal-reentry)不改变旧批次结论。

### 独立回归批次 native2（`qa-harness-v4`）

`python -X utf8 -I -B tools/qa_local.py audit native2 --receipt 28e0b88e3786f40bc5cd3d98374357894764330ea1beeb2739af26160fca998b` 只读核对此版。历史 `native1` 和 `a` 分别以 `qa-harness-v3`、`qa-harness-v2` 的独立检出和对应材料复核通过。

指定 Pi `cyxbmw/gpt-6.2-sol` high 同会话，执行入口测试 8/8、208 项源码快照编译、Alpha CTest 30/30（85.34 秒）、QtTest 1981 条及 Python 71 项。`shell` 50 条、`mainwindow-reentry` 72 条，新增十行均在原始日志通过；两条保存动作和四条重复拒绝告警仍在。首段 `bc9c472d` 至 `49f87a08` 完成三条正式命令和 18 图后外层超时停止；同一会话 `7a5db1ae` 至 `e3303d8f` 只补读 9 图并收尾。一次性辅助核对最初拒绝中间的恢复消息，核实两段边界后逐项比对全部工具配对与 27 张 PNG 字节。两组既有程序回放另核 14 份 PCB 与 `native1` 一致，不充当新增交互的截图证据。

正式槽 `.local-analysis/qa-local/native2/` 共 82 份材料，分配 4702000 字节。`editing-dev/` 的两次失败候选、原日志、跟踪和专项复验记录共 3719632 字节，保留供复现。专用调试树 `build/qa-local/editing/` 的 240 个临时文件分配 179146696 字节，不计为历史瘦身收益。未改产品源码、能力门或现场证据。

<a id="modal-reentry"></a>

### 修复模态窗口重复拒绝与保存动作未恢复

`fix/modal-reentry` 在 `qa-harness-v4` 上只修复[主窗重入](../reference/editing/mainwindow-load-lifecycle.md#确认框退出和动作刷新)，不改变 0.165 的版本和能力门。`native2` 的只读审计仍需使用 `qa-harness-v4` 检出和对应原始材料。

[重入测试](../../tests/MainWindowReentryTests.cpp)三组共 14 行。`pendingReadRejectsArtworkDialog` 四行严格要求 `rejected` 和 `finished(Rejected)` 各一次，零接受。`ownedSaveLosesAuthority` 五行核对旧确认失效、无误写和备份；`staleDiscardPreservesCheckpoint` 五行核对修订变化、析构重入、保存点及后继任务。后继读取在途仍禁用保存，修改保留且可保存时不等焦点事件，不强制启用动作。

`.local-analysis/qa-local/reentry-dev/` 保留 `baseline.txt` 及 `baseline.zip`（修前测试源码和程序）。首轮 11 行失败：4 行双拒绝、5 行保存错误禁用；另 2 行保存已启用但离屏窗口未激活时直接发送快捷键未打开确认，不能归为动作错误。修后先检查保存启用并直接触发动作、核实新确认，再聚焦测试 Ctrl+S。`fixed.txt` 共 16 项通过，含初始化与清理。

真实程序专项 `gui-a/` 复用工程离屏驱动，`workflow.inc` 替换 `Workflow::run`，增加 `QSignalSpy`。在文字跳转与重复放置中用打开命令重读合成板，各一次拒绝、一次结束、零接受。另在 Ctrl+S 确认内触发关板并取消，继续点击旧确认未更新副本，未重新聚焦即可通过保存命令打开新确认。三份 PCB 按字节核对，四图与实际程序和驱动 `probe.zip` 绑定在 `probe.json`（SHA-256 `a9f780a761694037a74f519e6dd55c6c01d0a6b193c93896280b2572e4d93fae`）。这是进程内受控交互，不替代[EX-030](../exploration-backlog.md#ex-030) 外部送达。

**完整回归**：同一组 209 个源码输入及 7 个运行器文件。Alpha `reentry1`（85.22 秒）和 Dev `reentry-dev/dev`（107.07 秒）各 CTest 30/30，QtTest 1981 条、Python 71 项，重入组 72 条。14 个专项行均已执行，不再出现两类旧告警。Dev 日志回执 `8240b66ae30d1249ca90613fcb58edd232c05999182bb4cadf04cb30d0512160`。正式 Alpha 与专项 Alpha 分开编译，不互换程序或回执。正式回放移动与 KEY 的 14 份 PCB 均与 `native2` 逐字节一致。

Pi `cyxbmw/gpt-6.2-sol` high 同一会话：正式验收 `1910fb5a` 至 `31ac3920` 运行入口单测 8/8、独立 Alpha 构建回归及审计，核 27 张移动与 KEY 原图；`825dcc87` 至 `e31f42a8` 仅读取专项流程、事件、回执和四图。按实际任务边界排除之前的工具变更事件后，核实两段全部 42 + 7 次调用与返回，逐图比对原始 PNG 字节。Dev 为主开发单独执行。`reentry1` 保留 82 个文件，`reentry-dev` 保留 46 个文件，含修前失败程序、专项候选及 Dev 日志。修复标签 `fix-modal-reentry-v1`，不替换原 `v0.165.0-alpha` 正式材料。

```powershell
python -X utf8 -I -B tools/qa_local.py audit reentry1 --receipt 5ae378930f3c94df309a8b0694ee0439cfb498180b08200bcafb65abbe351b2d
```

<a id="qa-studio"></a>

## 独立画板原生回归（`qa-harness-v5`）

[主窗口重入套件](../../tests/MainWindowReentryTests.cpp) `studioProjectIsolation` 接手[退役工作树驱动](#qa-orca)中的交互。用 `F → I` 进入实际对话框，每行从相同的合成主板（含内嵌网络）及外部网表开始，额外先移动主板走线，核对独立操作期间和退出后主板的原始及工作文档、修订、撤销、网表、视图和另存入口不变。父窗另存框实际弹出并取消，最后主板仍可撤销到原保存点。输入和成品均在私有临时目录，文件框用进程私有设置。无需旧版程序、原始样板或 Orca 工作树。

六行按[原始六阶段](board.md#独立画板验收)累加：

- `v15a`：Esc 取消起点、顶层 12 mil 与底层 20 mil、撤销重做、按钮和标题栏关闭默认取消。
- `v16a`：通孔焊盘和过孔；`v17a`：R1 放置、旋转、移动、删除、撤销。
- `v18a`：25 mil 直角走线，第二点前竖段区域发生绘制变化但未提交，点击后两段整笔撤销和重做。使用画板坐标投影，不依赖旧窗口的百分比位置。
- `v19a`：底层矩形铜区与撤销重做；`v20a`：增加 4 mil 线、核对 8 mil 下限、选中删除、撤销重做并复查零告警。此处只测基本几何。两行成品相同，不能以摘要相同替代独立交互。

每行通过文件框另存，按原回执 SHA-256 核对成品、解码，再新建清空和重开。[独立入口](#qa-local)逐行要求唯一 PASS，另验 `studio/` 下 `v20a-{preview,violation,clean,reopened}.png` 四份不同截图。它们来自 QtTest，不是 `pt-renew.exe` 的 `move`、`keys` 两场景 27 张图。前一批 `reentry1` 需在 `fix-modal-reentry-v1` 或 `qa-storage-v4` 对应检出下审计，不用新代码重签。

开发证据为 `.local-analysis/qa-local/studio-dev/`。首次测试六行在末尾均因主窗口文件框实际名为 `QFileDialog` 而非空串被拒，`failed-a.zip` 保留程序、当时源码与日志；改正测试定位后专项 8/8（含初始化和清理），主窗口全套 78/78。复用专用树转 Dev 时首次预检因读到残留 `release-config.txt` 停在 CTest 之前，原记录另存为 `dev/stale-alpha-release-config.txt`，按[实际版本检查](../qt-development.md#配置构建与测试)区分配置。未改产品实现。

首轮 Dev 实测 `pt-renew 0.165.0-dev`，30/30 组 CTest（111.82 秒）、QtTest 1987 条（含初始化清理）、Python 71 项。`dev/receipt.json` SHA-256 `bcaa3a959e647b28c36a21a004981fb2a7df29fff1c8a3f2148469a9c484cb20`。首轮 Alpha `studio1` 自动核验通过（回执 `8b5389a87b4557f221a616122542b1b1421467b5a57cd80f6e950e6efd7f9763`），但四张原生图的文字显示为方框，**不作视觉通过依据**。仅在新 `v20a` 采图行给当前进程加载本机微软雅黑，并核对关键字形；结束恢复原字体。首轮源码差异仅 `tests/MainWindowReentryTests.cpp`，已在独立检出用 `studio-dev/studio1-source.zip`（`2be90a0cb85493c3b6e05a1250f8c865d7406a2d098261240ddf0979ca659453`）恢复核对，不覆盖原批。本次与旧 `reentry1` 的 216 个回归输入只有 `tests/MainWindowReentryTests.cpp` 和 `tools/qa_local.py` 两项字节变化。旧批已在 `qa-storage-v4` 独立检出、空 PATH 下复核通过。

采图修正后的 Dev `studio-dev/dev-final/receipt.json` SHA-256 `306f5522496e5656d59f699c92b5069f22bc767228189740641b22152b257b3f`，30/30 组 CTest（63.15 秒），QtTest 1987 条、Python 71 项，主窗重入 78 条，原生四图已核。实际暂存检出 209 个源码输入与 7 个运行器文件的联合指纹 `672117c5b98ad8e2d8749905e994d4074ac99548fb2db6e9c7fcb1d9e3f26fb5`。普通 QtTest 不传 `PT_QA_STUDIO_SHOTS` 时不采图也不加载额外字体；独立回归仅传入本批的新截图目录。

指定 Pi `cyxbmw/gpt-6.2-sol` high 首轮 `6f31460b` 至 `2cf472d6` 明确指出文字不可读；独立 Alpha 终验 `studio2`（`92468f1d` 至 `f1e15128`）50 项 QA 单测、30/30 组 CTest（80.11 秒）、QtTest 1987 条、Python 71 项、主窗重入 78 条。逐图查看 31 张原件：黄色直角虚线、线宽 `4.000 < 8 mil`、复查 0 项、重开 4 条走线且无未保存修改。两轮各核 35 次工具配对和 31 份实际图像载荷。终验四图与最终 Dev 逐张相同；14 份实际程序回放板图与 `reentry1` 相同。另验存储 12 项和 PVE 21 项。未执行现场。下列命令前者只需对应工程输入及本批 86 份记录；后者再核对旧 `board20` 六份成功回执和 `rc12` 两输入。

```powershell
python -X utf8 -I -B tools/qa_local.py audit studio2 --receipt be5984534a9104a33b17b99453b38aea930cefbad5f9a9b6f6f540ab51990f05
python -X utf8 -I -B tools/qa_drivers.py --studio studio2 be5984534a9104a33b17b99453b38aea930cefbad5f9a9b6f6f540ab51990f05
```

<a id="qa-land-key"></a>

## 主画布盘孔属性 KEY 回归（0.166 起）

[独立入口](#qa-local)从源码 `project(PtRenew VERSION …)` 确定完整 Alpha 版本，逐一核对发行配置、实际 `pt-renew.exe --version`、离屏插件内的应用版本与场景事件。驱动构建时显式传 `PT_QA_VERSION`，不从受验 EXE 推测期望值。[固定候选回放](#qa-harness)仍只验 0.165 Alpha 和原程序摘要；原 `a` 回执只读审计从本地 `qa-harness-v1` 的固定提交读取已变更的三个 LF 文件，不执行旧脚本、不下载。`qa-local/studio2` 仍须在 `qa-harness-v5` 原检出复核。

实际操作见[盘孔属性 KEY](../usage.md#主画布盘孔属性-key)。发行配置逐键读取，拒绝重复键（包括同值重复），并要求版本、Release、Qt 6.12.0 和走线能力 ON 精确匹配，不能用一行正确值抵消另一行 Debug 或 OFF。原有 30 项 CTest 内新增九条必测行：

- `pt-studio-workflow-tests landKeyGrammar` 核对四字段、数值边界、超长、缺回车、前后缀及独占键数。
- `pt-shell-tests landKeyGuards` 的 `pad`、`via` 两行核对不支持的字段、类型、选择及焦点往返、Esc、切层、9 mil 间距、孔环、未变化及在途读取只拒绝一次。
- `pt-shell-tests landKeyRecording landKeyConflicts`：混录主键区和小键盘，核对全部十个数字、两种回车及 Ctrl+小键盘 1 快捷键；拒绝 `4→3`、`H→X` 和经功能键片段间接改写，保留显式参数调用、整条别名与视图嵌套。
- `pt-shell-tests landKeyCheckpoint` 的 `pad`、`via` 两行：定位 900/450 mil 原值，手改第二项为 470 并撤销；孔环非法、另存使旧框失效及拒绝信号内重入均保留重做，重做后只改第二项。换到相同原字节的新板再选同序号，旧确认不得生效。
- `pt-mainwindow-reentry-tests landKeyProperties` 的 `pad`、`via` 两行实际点选，比较 E 菜单和 S → K，导入后改写无效的 401、混用小键盘录制 F8 并另存 KEY。F2/F4 定位，F7/F8 预填。矩形 80×60 → 120×90，圆盘 Y 建议 90 手改 96 联动；过孔 80/30 → 100/30，100/91 拒绝，在原窗口改 100/90。逐字节比对取消、提交、撤销、重做及重开。

独立回归用 `pwsh -NoProfile -NonInteractive -File scripts/Test-LocalQA.ps1 -Slot 新批次名`（替换为未占用的英文批次名，勿复用 `astra166a`）。逐图核对 `land/` 下的字段选择、建议、联动／拒绝及重开共 12 图。另有 `studio/` 四图及真实 EXE `move/`、`keys/` 27 图和 14 份板图。单跑专项可在隔离 Qt 离屏环境给 `PT_QA_LAND_SHOTS` 指定已建空目录后运行该批 `pt-mainwindow-reentry-tests.exe landKeyProperties`；不会覆盖同名图。不以开发回执代替 Alpha。

0.166 开发证据 `.local-analysis/astra-mainline/v166/`：`ui2` 首轮保护测试错误地要求 Esc 不触发任何命令，实际须且只须触发内置 `selection.clear`，失败程序和日志保留；`qa1.log` 的合成日志缺初始化和清理，补齐后 `qa2.log` 52 项通过。`dev1` 通过后再补同名动作重入与嵌套模态拒绝，预审前 `dev2/receipt.json` 为 Release 优化、`0.166.0-dev`，CTest 30/30，QtTest 1992 条（含初始化和清理），Python 71 项。专项 12 张为真实 Qt 窗口截图，不是外部桌面或原软件实测。`samples/` 中两组同名合成 PCB、KEY 供另建副本核对，原式表均经 `pt-key-check` 规范重编码，逐字节相同且未执行。

### 0.166.0-alpha 交付结论：Dev 与独立 Alpha 均通过

预审修正后复用 `build/astra166/dev`，增量全编 `full3`，专项 `ui8` 九行全过（含套件初始化清理共 15 条）。`ui6` 曾把内置居中键 F10 误当空闲键，测试失败，保留原日志和 `failed-test.zip`；改用 Shift+F10，不放宽内置键保护。`qa3.log` 53 项通过。开发会话 `0cfe73b3-62b6-4d15-a375-d674a8cd4298` 日志第 370、372 行为服务端 HTTP 503 暂时不可用，随后同会话恢复，不是测试失败。

| 批次及回执 | 实际程序 | CTest | 回执 SHA-256 |
| --- | --- | --- | --- |
| `.local-analysis/astra-mainline/v166/dev3/receipt.json` | `0.166.0-dev` | 30/30，81.05 秒 | `ccbb7192b07784bf143a1ddbfba5a5d73c8e8f32ac4fad40d0aa700367afc1e0` |
| `.local-analysis/qa-local/astra166a/receipt.json` | `0.166.0-alpha` | 30/30，86.76 秒 | `0a7ff3a3d01b0025089e3dcfcb52ae13ae6d6f8cbc7620164e144d3301e55107` |

独验 Pi `43134aa8-526a-4e73-8083-27247e5ed219`，与开发同为 `cyxbmw/gpt-6.3-astra` xhigh。QA 单测 53/53；71 次工具调用与返回配对，43/43 张截图原字节及目视检查通过。两批各 QtTest 1996 条、Python 71 项，九条盘孔专项各唯一通过。复核 Dev 95 项、Alpha 98 项输出及候选包，14 份 PCB、盘孔 12 图和画板 4 图跨配置逐字节一致。209 项源码和 7 项运行器联合指纹 `75f87613f0a5e3db3fc2f171ac8380cc7d2ad49fb64b5c795223e363fc47c611`。结论限本版隔离离屏交付，不代表原机往返或生产放行。下版 0.167 为已有走线宽度 KEY。

对应源码下只读复核独验回执：

```powershell
python -X utf8 -I -B tools/qa_local.py audit astra166a --receipt 0a7ff3a3d01b0025089e3dcfcb52ae13ae6d6f8cbc7620164e144d3301e55107
```

<a id="qa-width-key"></a>

## 已有走线宽度 KEY 回归（0.167 起）

[操作](../usage.md#主画布走线宽度-key) · [命令解释](interaction.md#原式键盘宏表) · [写出限制](editing.md#旧板隔离自由走线改宽)。沿用 [166 版本门](#qa-land-key)和原有全部用例，在[独立回归](#qa-local)内加九条 QtTest 行，另将现有 `writing::isolatedWidthPatch()` 纳入逐行唯一 PASS 检查：

- `studio-workflow::widthKeyGrammar` 核对定位、1、200、前导零、非法数字、额外键、循环和队列过长；整条独占，不消费截断前缀。
- `shell::widthKeyRecording`、`widthKeyConflicts` 核对小键盘漏录、超长重录、单字嵌套改写 201／层字段／对象、整条别名、显式功能键片段及内置保留键。`widthKeyGuards` 核对焦点、选择、模式、命令重入、Esc、隐藏图层、另存、嵌套模态、异步读取失败及同内容换板。`widthKeyProtections` 核对成员、层、零长、附加值、原宽、图元上限、NETDEF、原板过近、过孔、填充和不完整板框。
- `shell::widthKeyClearance(track/pad/border)` 隐藏其他层线、盘或板边也须检查：建议 90 净距 9 被拒，手改 88 净距 10 可提交。撤销后再拒绝和取消不损伤重做，另存只把 `012 04 00` 改为 `88 04 00`。
- `mainwindow-reentry::widthKeyProperties` 实按 E → W、S → K、C → T。导入并把无效的 201 改成 200，录制 00045、另存并比对 KEY；提交线宽 88、1、200，三次撤销和重做后分别比对 PCB 并重开。含六字段、`03 +01`、相邻 `6 00`、反向端点、混合换行和 DOS 尾；放线默认值保持 37。

新增 `width/ft-{focus,suggestion,rejected,reopened}.png` 四张真实 Qt 窗口图：依次看原宽 12 选中、可改建议 45、200 手改 89 后跨层净距 9.5 被拒、重开第一条线宽 88。单跑用空目录 `PT_QA_WIDTH_SHOTS`。后续原生专项以独立 `*_SHOTS` 集合注册到 `NATIVE_GROUPS`，采集与审计共用，另登记 `CHECKS` 和缺行自测。实际 EXE 的 `keys` 场景在原重开截图之后，用 Alt+F7 将 45 改为 48，菜单核对后撤销回 12，强制检查事件 `width-key:45->48->12`。既有 27 张程序回放图、14 份 PCB、4 张画板图和 12 张盘孔图不减。

本版开发证据 `.local-analysis/astra-mainline/v167/`。`ui1` 过早发 Esc，`ui2/trace.log` 确认弹框激活前触发了画布 `selection.clear`。`ui3`、`ui4` 仅等待窗口激活仍未取得输入焦点。保留失败记录和对应程序，改为等待输入框实际持焦再发键，保留选择与唯一通知断言。`full3` 增量全编后 `ui5` 16 条通过（含初始化清理及盘孔录制回归）。

### 0.167.0-alpha 首批未通过独验

开发 Pi `78a6a130-2314-433e-8d8c-8c6b519fb119`，`cyxbmw/gpt-6.3-astra` xhigh。`build/astra167/dev` 实跑 `0.167.0-dev`，Release 优化、发行开关 OFF、走线能力 ON。`dev1/receipt.json` SHA-256 `7b03e0619a1b32110a3c646cc11cbe82093c7eadceb375c33b8304a79328c00a`；CTest 30/30（82.16 秒），QtTest 2005 条含初始化清理、Python 71 项。真实 EXE 与原生专项共 47 图，开发已查看新增四图；`qa3.log` 单测 54 项通过。源码与运行器联合指纹 `848aa638344d14a655d1e67be8336a5afd05006587be185e6ba0e5052b428626`。仅本机合成板离屏验证，不是原机往返、生产放行或发布。

首批 `astra167a` 自动回执 `cdd02faf41987221fa76ffc6d13b2def9642c058dbad1cefd9004f13718540d2` 不能代表独验通过。独验发现 F7 定位线宽，K → F7，T → A，F8 → `K 4 5 <ENTER>` 时，F7 拒绝而 F8 可误发 `edit.arc`。原算法只查原定义、一个字面前缀和最终结果：拼接时把 K 当字面键，就丢了它引入的 `E T`；完全展开又只剩 `E A`。首批暂存树 `7124dd0c994a351b4de8da0d8c337e131f9f243a`，原测试程序 `pre-fix-shell.zip`，本轮涉及的十份修前文件 `pre-fix-changes.zip`，保留 `dev1`、`astra167a` 原批。

只加原生测试、未修产品时，`compile1` → `ui6/shell.log` 实按 F8，九个反例均误开窗口，其中原例为 `edit.arc / silkDialog:45`；正常组合对照通过，未提交图元，失败程序见 `ui6/failed-test.zip`。改为[跨调用匹配](interaction.md#原式键盘宏表)后，新增十条必测行：`nestedFieldGuards` 的 `track-alias`、`track-depth`、`split-T/P/V`（三行）、`pad-height`、`via-drill`、`text-body`、`place-body` 核对拒绝、冲突提示、无命令及无弹框；`nestedFieldAllowed` 实际执行完整别名、功能键片段、正常弧宽和单字缩放组合。

### 0.167.0-alpha 修正后 Dev 与独立 Alpha 均通过

同一开发会话、同一构建目录，新槽 `full4` → `ui7`（28 条含初始化清理）→ `dev2`。`dev2/receipt.json` SHA-256 `6bd7fe053511a0211a8ebf7e435deefbbec11127e2d00ba5799be2867857b2e1`，实际 `0.167.0-dev`，CTest 30/30（87.79 秒）、QtTest 2015 条、Python 71 项；十条嵌套专项各唯一通过。`qa4.log` 54 项、`doc-tests2.log` 12 项通过。`verify2.log` 核对 209 项源码及 7 项运行器检出字节，联合指纹 `32c7652e29a5ad1d70b052453361daac0908438bbae51a1fbdd91d76f45ece16`。实际 EXE 两场景通过，14 份 PCB 与首次 Dev 相同。47 图中 36 图相同（含全部原生专项），11 张主窗图显示新槽路径，差异范围见 `dev2-pixel-check.log`。已查看本批四张线宽图。

独验 Pi `c63d1b2d-4fce-41a0-b5c9-ed9a476d778b` 同会话复验 `astra167b` 通过。`.local-analysis/qa-local/astra167b/receipt.json` SHA-256 `b168500e5a9ac1e1099b36c1727e93cd1df6b5545355ca2af2fc6583beaee24b`。CTest 30/30（88.77 秒），QtTest 2015 条、Python 71 项、QA 单测 54 项通过，原图 47/47、PCB 14/14 核对通过。保留 `astra167a` 未通过结论及修前失败证据。

<a id="qa-current-land"></a>

## 当前盘孔参数 KEY 回归（0.168 起）

[操作](../usage.md#主画布当前盘孔参数-key) · [语法与范围](interaction.md#原式键盘宏表) · [设置与放置](editing.md#当前盘孔参数-key)。在[上版检查](#qa-width-key)上追加十二条唯一 PASS 行，原命令、截图及板图对照不减：

- `studio-workflow::currentLandGrammar`：分开主窗与独立画板，检查定位、边界、前导零、双字段顺序、非法数字、重复、混用、缺回车、循环和超长。合法双字段只在主窗合成一次调度。
- `shell::currentLandBindings`、`currentLandShapes`：实按拒绝混组、`C A`、`S P` 和多余指令；核内置 F1、完整别名、功能键片段及移除冲突后恢复。底层矩形 400×2 切通孔被拒，切回底层无孔成功，核对新增 FP 原字节。
- `shell::nestedFieldGuards` 的 `current-bare`、`current-axis`、`current-via`、`current-drill`、`current-tail`：单字符嵌套不得换对象、轴、数字或将尾部 `C V` 偷换成 `C L`。按 F8 必须无命令、无窗口、有冲突提示。
- `shell::currentLandGuards(pad/via)`：排队、通知内失焦回焦、模式、选择、重入、Esc、切层、另存、嵌套窗口、在途读取失败和同内容换板；拒绝时重入及接受信号中另存也不能改默认值。
- `mainwindow-reentry::currentLandProperties(pad/via)`：S → K 载入、改 401 为 0090、录制双字段、另存并重载。核对输入焦点、默认取消、孔环拒绝及修正。菜单检查设置与放置，先试重叠再放至 (600,300)。原对象、模板、修订、脏标记及重做不随设置改变，放置可撤销、重做；逐字节核对 KEY、混合换行、旧词拼写、追加记录和 DOS 尾，重开非原件。

`NATIVE_GROUPS` 新增 `current`，单跑用空目录 `PT_QA_CURRENT_SHOTS`。`pad-suggestion.png` 选中高 39，`via-ring.png` 显示 50/41 被拒，`pad-placement.png`、`via-placement.png` 核对修正后的 120×40 孔 30、50/40。真实 EXE 在 `keys` 线宽回放后，Alt+F8 建议宽 95 手改 96，Alt+F3 先拒 60/51 再改 60/50，检查放置初值并取消，保留重做。强制事件 `current-land:95->96x80,60/51->60/50`，不要求旧版产生新事件。QA 自测覆盖缺行、缺图、重复图及事件缺失、重复和错序。

### 0.168.0-alpha Dev 与独立 Alpha 均通过

开发 Pi `5ae06357-f741-44ff-b3bb-9a4709780aed`，`cyxbmw/gpt-6.3-astra` xhigh。证据 `.local-analysis/astra-mainline/v168/`；`build/astra168/dev` 实跑 `0.168.0-dev`，Release 优化、发行 OFF、走线 ON。首批 `full1` → `ui1` → `dev1` 通过，构建有两处测试变量遮蔽警告 C4459；更名并在列表标专用语法、明确字段配对后复验。

最终 `full2` → `ui2`（28 条含初始化清理）→ `dev2`。`dev2/receipt.json` SHA-256 `d4e8cbf71f951f8390b3322b387f000797808a093765fd4de7157fcc387e1379`。CTest 30/30（91.37 秒）、QtTest 2027 条、Python 71 项。实际 EXE 两场景通过。`dev2-pixel-check.log` 对照首批：PCB 14/14、原图 40/51 同字节，另 11 张主窗图显示不同槽名；已查看本批新增四图。`qa1.log` 55 项、`doc-tests1.log` 12 项通过。`verify2.log` 暂存检出核对 209 项源码与 7 项运行器，联合指纹 `ac51926cbc418b8cd49922241d2ac5b675d1767703e9b997a3a8b7e7ca7e5746`。

独验 Pi `89aa3367-9fdc-47da-bda3-d2f6b5615fe8`，同为 `cyxbmw/gpt-6.3-astra` xhigh。`astra168a` 实跑 `0.168.0-alpha`，`.local-analysis/qa-local/astra168a/receipt.json` SHA-256 `92dc0de4d60e7031aaa7d6e1751a2d628e34749ee36a483c2ce4b3cabc4d678c`。CTest 30/30（85.58 秒）、QtTest 2027 条、Python 71 项、QA 单测 55 项、必测 82 行通过，原图 51/51、PCB 14/14 核对通过。两批源码及运行器清单一致，仅覆盖合成板离屏验证，不代表原机兼容或生产放行。

前轮开发工具记录：一次 `git grep` 把位置错误的 `-E` 当成修订，调整参数后查得结果；一次进程查询返回非零，收尾复核本版残留程序为 0。两次均非构建或测试失败。

<a id="qa-silk-place"></a>

## 丝印放置 KEY 回归（0.169 起）

[操作](../usage.md#主画布丝印放置-key) · [语法与证据](interaction.md#原式键盘宏表) · [放置边界](editing.md#丝印放置-key)。在[盘孔回归](#qa-current-land)上增加 15 条唯一 PASS，合计 97 条。`currentLandBindings` 中原来不支持的 `C A` 现需单独验证弧宽，空数值 `C A <ENTER>` 仍不可绑定，不能误开盘孔设置。

- `studio-workflow::silkPlaceGrammar` 检查主窗与独立画板差异、定位、边界、顺序、别名字段重复、跨组指令及排队键数。`shell::nestedFieldGuards` 增加 `fill-bare`、`fill-axis`、`arc-field`、`arc-tail`、`default-arc`、`default-text`，核对单字替换不会把原序列或尾段换成别的有效参数。
- `shell::silkDefaults(arc/text)` 覆盖默认取消、弧宽 0 跟随 27 mil、字高小于笔画及模板、撤销和重做隔离。`silkPlacementBounds` 覆盖隐藏层、伪造铜层、超坐标、触边、残缺框、内嵌 NETDEF；圆心 X=6 的右上单象限含半宽最小 X=2，可放。`silkPlacementGuards(fill/arc/default)` 核对失焦、模式、选择、重入、层变更、另存、异步失败及同内容换板。
- `mainwindow-reentry::silkPlaceProperties(fill/arc)` 实走 S → K 载入、把非法 0 改 3、录制组合、另存、重载和实际功能键。逐字节对照 KEY、混合换行、铜层弧及填充、正文 ENDPCB、DOS 尾、撤销和重做，重开核几何。`NATIVE_GROUPS` 新增 `silk`，单跑用空目录 `PT_QA_SILK_SHOTS`。`fill-rejected.png`、`arc-rejected.png` 显示触边或超界、弧宽等于直径被拒；两张 `*-suggestion.png` 显示宽 120 改 125、半径 60 改 65。

真实程序 `keys` 场景保留既有输出，追加 Shift+F5/F6 建议默认 16/64，Shift+F9/F10 放置顶层 125×40、底层半径 70 弧宽 12 象限 9。撤销重做、另存 `geometry.pcb`、重开检查默认值；强制 `silk-place:125x40,70/12/9,defaults=16/64` 事件和整板字节、检查器摘要。0.168 及更早版本不要求新事件和板图。QA 自测含缺行、缺图、重复图、事件缺失或错序、改写象限。

### 0.169.0 开发 Dev 与独立 Alpha 均通过

开发 Pi `80c3dd6f-9f91-4636-ae8e-b76e61955523`，`cyxbmw/gpt-6.3-astra` xhigh。`build/astra169/dev` 实跑 `0.169.0-dev`，Release 优化、发行 OFF、走线 ON。证据 `.local-analysis/astra-mainline/v169/`。`full1` → `dev1` 测试通过，回执 SHA-256 `bff8cf8f24bfb36bf0ca573887eb166115a1662ba27ddc267607535fb217090a`，保留 C4456 警告和板边提示末字被截的原图。更名、预留两行并增加提示高度断言后复验。

`full2` → `dev2` 回执 SHA-256 `4bc9eb994d2049e96130396f9334e6c5ee9edd47c99f9a69581ad83ec77a6930`。CTest 30/30（84.35 秒）、QtTest 2042 条、Python 71 项。离屏原生图 28、真实程序回放图 27、PCB 15，已查看本批新增四图。`qa2.log` 56 项、`doc-tests2.log` 12 项通过。开发会话 L195 的只读 `git grep` 将模式后的 `-E` 误作修订名，退出 1；更正选项顺序后复查成功，见 `doc-preflight2.log`。非构建或测试失败。

独验 Pi `9b3d8e64-cd27-4b35-92d7-9ccf990088eb`，同为 `cyxbmw/gpt-6.3-astra` xhigh。`astra169a` 实跑 `0.169.0-alpha`，`.local-analysis/qa-local/astra169a/receipt.json` SHA-256 `164dfc8344ca5176f367c4611ed0f2cf8701e6fe25e2de1c66edee785946c941`。CTest 30/30（96.50 秒）、QtTest 2042 条、Python 71 项、QA 单测 56 项、必测 97 行通过，核对 55 张图、15 份 PCB。两批源码、运行器清单及 15 份回放 PCB 摘要一致。仅验证离屏合成板和工作副本，未运行原软件，不代表原机兼容或生产验收。

<a id="qa-land-pointer"></a>

## 旧板鼠标放置盘孔回归（0.170 起）

[操作](../usage.md#主画布连续放置盘孔) · [交互](interaction.md#旧板画布取点) · [隔离与记录](editing.md#盘孔连续放置)。在[丝印回归](#qa-silk-place)上追加 17 条唯一 PASS，共 114 条：

- `mainwindow-reentry::landPointerFlow(pad/via)`：菜单和实际鼠标操作，底层八角焊盘 120×70、过孔 90/44。检查空名称、孔环、跨层焊盘、板边、走线和重叠拒绝；连续放到 (700,800)、(1400,450)，两次撤销和重做。原件不可覆盖，核对混合换行、旧字段拼写、正文 ENDPCB、插入 FP 或 FV 的精确字节、DOS 尾及重开属性。`NATIVE_GROUPS` 新增 `pointer`，单跑指定空目录 `PT_QA_POINTER_SHOTS`：`pad`、`via` 各一张 `-preview.png` 和 `-rejected.png`。
- `shell::landPointerInput`、`landPointerLimits`：F1、文本输入、默认取消、KEY 互斥、缩放平移、离开、预览另存、保留重做和坐标确认。隐藏层拒绝、越界不拉回，负坐标与隐藏孔净距恰好 10 mil 可放，取点中 Ctrl+Z 撤销。`landPointerInvalidation` 13 行覆盖图层、失焦、测量、模态、异步读取成败、接受信号内另存或换层、发布时定位、撤销、另存、换层及再次点击。
- 真实 `pt-renew.exe` 离屏 `keys` 在 `geometry.pcb` 重开后，用 F1 和 P 菜单鼠标项按上轮默认值放置 96×80 孔 30 的焊盘、60/50 的过孔。重复点击原点位、Esc、撤销重做、另存 `pointer.pcb`、重开分别命中。强制 `land-pointer:800,600+1300,800` 事件和整板字节，由检查器复读。旧 15 份板图与原截图要求保留。QA 自测拒绝缺行、重复或漏图、事件错序及未吸附的坐标。

### 0.170.0 开发 Dev 与独立 Alpha 均通过

开发 Pi `f72d1eb1-73e0-4202-8f8e-374d75ecbc20`，`cyxbmw/gpt-6.3-astra` xhigh。`build/astra170/dev` 实跑 `0.170.0-dev`，Release 优化、发行 OFF、走线 ON。证据 `.local-analysis/astra-mainline/v170/`。构建前一次 PowerShell 路径花括号写法解析出错，换显式文件名核对通过。`full1/dev1` 离屏相同位置未产生移动事件，两组测试失败，回执 `6cbe28af2cfd8f4abd02a9c6a582e7de382f8440e677a6538a38a41a1b68ae6e`，保留失败程序和日志。改从另一格移入，`full2/dev2` 通过，SHA-256 `2c2bd3993abdac819fd25df9bef73f695017a4474e0e08048a8b7344253e8698`。

收紧刷新重入与撤销可用条件并补临界用例后，`full3/dev3` 回执 SHA-256 `a88837d6c327eb051abc2b8b76c359738aa1020be4dc19f41755cb70cfa89cbc`，CTest 30/30（86.47 秒）、QtTest 2059、Python 71。原生图 32、真实程序图 27、PCB 16。`compare3.log`：原 15 板均与上版预期字节相同，新增四图已查看，和全部 16 板一样与第二批逐字节一致。`qa3.log` 57 项、`doc-tests3.log` 12 项通过。源码和运行器联合指纹 `9864a8dc9edf0e4496238179408accc081b6a775418a3809b61a2b912e504a9e`。

独验 Pi `f08c82de-143b-4473-a472-20e50e816a6f`，同为 `cyxbmw/gpt-6.3-astra` xhigh。`astra170a` 实跑 `0.170.0-alpha`，`.local-analysis/qa-local/astra170a/receipt.json` SHA-256 `007be4c15fbea8e02144b59ea3aeaba048c4df4c7bf06f4d6ce2d45c6d8f8bb9`。CTest 30/30（90.16 秒）、QtTest 2059、Python 71、QA 单测 57、必测 114 行通过。首轮看图时工具路径误填，读到第 48 张后中止；原会话续办只读审计，重新查看全部 59 张原图并核对 16 份 PCB 字节，通过。

两批回执的 209 项源码、7 项运行器及 16 份回放 PCB 摘要一致。仅验证离屏合成板和工作副本，未专项量化接近 2 MiB 或 2048 图元上限时的悬停延迟，不代表原机兼容或生产验收。

<a id="qa-silk-pointer"></a>

## 旧板鼠标放置丝印回归（0.171 起）

[操作](../usage.md#主画布连续放置丝印) · [取点与绘制](interaction.md#旧板画布取点) · [记录与历史](editing.md#丝印连续放置)。在[盘孔回归](#qa-land-pointer)的 114 条唯一 PASS 上增加 18 条，合计 132 条。

- `mainwindow-reentry::silkPointerFlow(arc/fill/text)`：实际按 P → A/F/S，选择底层双象限弧、顶层 200×125 填充、底层 90° 镜像 F7R。检查无效参数、越界与触边拒绝、吸附、两次点击、Esc、逐笔撤销重做、原件拒绝覆盖、另存和重开。逐字节核对混合换行、旧数字格式、正文 ENDPCB、FA/FF/FS 及 DOS 尾。`NATIVE_GROUPS` 增加 `silk_pointer`，单跑指定空目录 `PT_QA_SILK_POINTER_SHOTS`，必有 `arc-preview.png`、`fill-preview.png`、`text-preview.png`、`fill-rejected.png`。
- `shell::silkPointerKey`、`silkPointerLimits`：KEY 与默认弧宽、同层重复模板、滚轮和中键、失去悬停、非法点击保留重做；伪造铜层、隐藏层、残框、超界不拉回、负坐标和跨全坐标范围填充。`silkPointerInvalidation` 复用 13 个盘孔失效场景，覆盖层切换、失焦、模态、测量、异步读板成败、对话框接受与发布中重入。
- 从 0.171 起，真实 EXE 在 `keys` 场景的盘孔板重开后复用 KEY 参数。拒绝贴边填充，同点弧放两次撤销一次，再放矩形、镜像文字。`silk-pointer-undo.pcb` 含弧和填充，`silk-pointer.pcb` 重做后多一条方向码 19 的 FS。重开逐项选中，检查器和独立预期字节均须通过。旧版不增加事件或输出。

### 0.171.0 开发 Dev 与独立 Alpha 均通过

开发 Pi `776005b2-e955-4f04-90a1-ef62ff79b72d`，`cyxbmw/gpt-6.3-astra` xhigh。`build/astra171/dev` 实跑 `0.171.0-dev`，Release 优化、发行 OFF、走线 ON。证据 `.local-analysis/astra-mainline/v171/`；`full1/dev1` 回执 SHA-256 `178783597f9ed68ab26e1c1c1bddb797b87efb60df5444aac2105acbc19cacd9`，联合输入指纹 `63eaa0cdece31f50862e9b5c4821f003b072388d64462a0bf8b6e7fc9dc8d627`。CTest 30/30（101.99 秒）、QtTest 2077、Python 71。原生图 36、真实程序图 27，已查看四张新增原生图。`compare1.log` 核对原 16 份板图与 0.170 预期相同，另核两份新板。

`qa1.log`：单测提前移除两份新板，旧板篡改反例先报集合不符。保留原日志，仅调整单测夹具移除顺序，`qa2.log` 58 项通过。

独验 Pi `dadaa4d8-2bf6-420b-aa79-b61c439f4144`，同为 `cyxbmw/gpt-6.3-astra` xhigh。`astra171a` 实跑 `0.171.0-alpha`，`.local-analysis/qa-local/astra171a/receipt.json` SHA-256 `6b800ada51cad5b3057f6754e102914c5531898b7d52e49d42c973bde97d126a`。CTest 30/30（94.14 秒）、QtTest 2077、Python 71、QA 单测 58、必测 132 行通过，核对 63 张图和 18 份 PCB。

两批回执的 209 项源码、7 项运行器及 18 份回放 PCB 摘要一致。仅验证隔离离屏合成板和工作副本，不代表原机兼容或生产验收。

<a id="qa-pointer-move"></a>

## 旧板鼠标移动回归（0.172 起）

[操作](../usage.md#主画布鼠标移动) · [预览与提交](editing.md#已有图元鼠标移动)。保留原 132 条唯一 PASS，新增 23 条，共 155 条。

- `mainwindow-reentry::movePointerFlow` 六行实按 M → P/I/S/A/F/T，检查非坐标参数、目标轮廓、零位移、盘孔间距与板边、逐笔撤销重做、另存重开及原件逐字节不变。`movePointerComponent` 两行从 M → C 进入，验证外部 NET 失效、R 旋转、非法点和独立／混合历史。`NATIVE_GROUPS` 的 `move_pointer` 对应空目录 `PT_QA_MOVE_POINTER_SHOTS`，核对 `pad-rejected.png`、`text-preview.png`、`track-preview.png`、`checked-turn.png`。
- `shell::movePointerSnap` 核对同层端点、排除自身、隐藏盘、滚轮、负坐标、越界和重做。`movePointerMixedTrack` 核对隐藏过孔、板边和模板。`movePointerInvalidation` 十三行覆盖失焦、显隐、换选、同 ID 重选重开、读取失败、另存、测量、模态和发布中点击／撤销。
- 真实 EXE 的 `keys` 场景在原丝印板重开后增加 `pointer-move` 事件：原位拒绝、Esc、移动填充、整段移线、撤销另存 `moved-fill.pcb`、重做另存 `moved-line.pcb`、重开点选。原 18 份 PCB 与旧版事件要求保留，新增两份预期字节独立构造，检查器亦须通过。

### 0.172.0 开发 Dev 与独立 Alpha 均通过

开发 Pi `53a60211-8bd9-448a-8736-cd70d9347419`，`cyxbmw/gpt-6.3-astra` xhigh。`build/astra172/dev` 实跑 `0.172.0-dev`，Release 优化、发行 OFF、走线 ON。证据 `.local-analysis/astra-mainline/v172/`。`full1/dev1` 保留失败回执 `b64b07bd059db72be268900f5bbaba44e18253768f0ee64e9e6ee25f5b20a874`：吸附测试把 −113 mil 换成整数屏幕像素后跨过 −112.5 分界，实得 −100 而非 −125。改用视口中心定位该端点，另一个负数用例避开半格，未改吸附实现。

`full2/dev2` 回执 SHA-256 `ed3a76ecf26938b78ba51e03ca336fc9c8fe0a3c3f44e50e7853b89b546ccfc5`，联合输入指纹 `16f46577d24de49ceafac34504731dccf29b3c83f8d3fe05100b94195c8cacfb`。CTest 30/30（78.97 秒）、QtTest 2100、Python 71，`qa1.log` 单测 59 项通过。原生图 40、真实程序图 27，已查看四张新增原生图。`compare2.log` 核对原 18 份 PCB 与 0.171 预期相同，另核两份新板。

独验 Pi `21a97a29-f84f-4b7c-b9e1-bd161ff58127`，同为 `cyxbmw/gpt-6.3-astra` xhigh。`astra172a` 实跑 `0.172.0-alpha`，`.local-analysis/qa-local/astra172a/receipt.json` SHA-256 `a1f8cbf0a2c4be77895d86c508edfd5931d6e064a8d3f073ac4a35b8c1c72dd7`。CTest 30/30（114.68 秒）、QtTest 2100、Python 71、QA 单测 59 项、必测 155 行通过。首次补充核对把 `moved-fill.pcb` 的填充坐标误定位到第 33 行，实际为第 32 行。改按对象记录复核 20 份 PCB，并重新查看全部 67 张图，均通过。

两批回执的 210 项源码、7 项运行器及 20 份回放 PCB 摘要一致。仅覆盖隔离合成板与工作副本，未量化大板悬停延迟，非原机兼容或生产验收。

<a id="qa-mixed-restore"></a>

## 旧板主画布多类删除恢复（0.173 起）

[操作](../usage.md#主画布按数量恢复删除) · [身份及字节复核](editing.md#主画布多类删除恢复)。保留 155 条原门禁，第一轮补 8 条，独验退回后再补 12 条。`CHECKS` 共 175 条，原生 `restore` 组要求 `list.png`、`conflict.png`、`track-batch.png` 三张不同的图。

- `writing` 的 `mixedRestoreBytes/Identity/Guards` 与 `trackAndRecordTransitions` 核对普通前缀及混合 FT、整件内部 CT、同形与交错删除、新增再删、撤销分支、保存点、模板、边距及越界；`library::addAndRemoveBoardComponents` 另核新增整件的位号冲突及整块字节。
- `studio-workflow::legacyParameterDispatch`、`shell::mixedRestoreKeys` 核对 U、UE 预填、超限、取消、层显隐、另存、外部 NET 读取和重做。`mainwindow-reentry::mixedRestoreMenu` 由 D 菜单删整件、过孔及填充，再移线和加孔；U → U 先拒绝隐藏成员层和间距冲突，再核恢复、撤销、重做及另存重开。
- 实际 EXE 在原 `keys` 场景后删除焊盘、弧、走线，移动填充并加孔。菜单回车取消；KEY `UE2` 改为 3 确认。`restore-cancel.pcb` 与 `restore-undo.pcb` 相同；`restored.pcb` 重开保留填充 X=975 和 (1650,300) 过孔。保持 0.172 的 20 份对照，新增三份独立预期。

### 0.173.0 首次独验退回，修复后 Dev 与独立 Alpha 复验均通过

开发 Pi `8eddc349-56ef-4164-af62-19c93814b588`，独验 Pi `ef7a1a39-e69a-40fe-9fdb-0c12a6b98689`，仅 `cyxbmw/gpt-6.3-astra` xhigh。`build/astra173/dev` 实跑 `0.173.0-dev`，Release 优化、发行 OFF、走线 ON。证据 `.local-analysis/astra-mainline/v173/`。

`full1/dev1` 通过，回执 `928865708248fde1f61c2627015947c375fe1e1e4e66031129bec3e393d4012a`。看图发现元件行尾需横滚，拓宽清单并支持换行，补测 UE 边界、外网切换等。`qa1.log` 保留单测失败：篡改旧板前提前移除三份新夹具，先报集合不符。调整夹具移除顺序后 `qa2.log` 60 项通过。

修前 `full2/dev2` 回执 SHA-256 `9bd4d917f93faf995edd2eefebd2e9e24557992b3b187f20d019018662cbff9c`，211 项源码及 7 项运行器联合指纹 `57a7a7c75163e464804f58324c19701a0698529854f3c910c408ad360d89e404`。CTest 30/30（96.37 秒）、QtTest 2105、Python 71、关键 163 行通过。原生图 42、程序图 27，`compare2.log` 核对 23 份板图字节。

独验 `astra173a` 拒绝，原失败证据保留。开发 `compile1/ui1` 只加复现用例，主程序与 `full2` 相同。按 U → U 恢复被 B 占位的 A：一条拒绝，改为两条连同底丝印 FT 却成功，两线重合，余量从 2 降至 0。`ui1/shell.log` 的 PASS 表示旧缺陷得到复现，非验收通过；留 `ui1/repro.diff` 和 `ui1/repro.zip`。

修后 `shell::mixedRestoreTrackBatch` 要求两次均拒绝且余量不变，移开 B 后同批可恢复。`mainwindow-reentry::restoreBorderBatchMenu` 再加入板边，验证缺边、补边后仍冲突及合法三项恢复。`writing::restoreTrackClearance` 九行覆盖普通走线、普通转混合和记录历史的 9/10 mil、批内冲突、丝印触边及焊盘占位；`restoreBorderCandidates` 核对删尽、部分恢复、断环、整框平移和仅补边时的存活线。

`full3/dev3` 回执 SHA-256 `54bccca9002bc254903bfb72b8dd6c87fc1d38ee7ba27a5965d1987e79dceeb4`，211 项源码及 7 项运行器联合指纹 `1fa46b6c0a2cd5da8476803fd484383155a42acba1bf06d21f24c6ca20d6b26a`。CTest 30/30（102.92 秒）、QtTest 2117、Python 71、关键 175 行、`qa3.log` 单测 60 项通过。原生图 43、程序图 27，开发已查看恢复组三图；`compare3.log` 核对 23 份板图和新增 12 行。

独立 Alpha 复验 `astra173b` 通过，回执 SHA-256 `bb6f1a2998815a6040eef907d29471b6a162d1b3bd80e52021a906246b927377`。CTest 30/30（99.71 秒）、QtTest 2117、Python 71、QA 单测 60 项、必测 175 行通过，核对 70 张图和 23 份 PCB。B 占用 A 原位时，单独恢复 A 和连同底丝印 FT 恢复两条均被拒绝，两次拒绝后余量均为 2；移开 B 后同批恢复成功。

双批结论限本机合成板隔离离屏，不代表原机兼容或生产验收。

<a id="qa-mixed-block"></a>

### 0.174.0 多类框选与整批移动 · 首次独验退回，修复后 Dev 与独立 Alpha 复验均通过

开发 Pi `f8993c39-d1ac-40c4-a1a1-e06a11ea3a27`，独验 Pi `94f77521-fd2c-4c8a-abfc-79f238ab7b43`，仅 `cyxbmw/gpt-6.3-astra` xhigh。`feat/main-mixed-block-174` 基于 `baa3dc8f`，`build/astra174/dev` 实跑 `0.174.0-dev`，Release 优化、发行 OFF、走线 ON。证据 `.local-analysis/astra-mainline/v174/`，仅限本机合成板隔离离屏，不代表原软件兼容或制造放行。

- [混合块事务](editing.md#主画布混合块移动)：`writing::mixedBlockHistory` 在删线前缀上令 A 占用同批 B 的旧位置，检查同形 FF、恢复、分支、重做与新增身份。`mixedBlockClearance` 14 行覆盖源端和目标跨层相交、9/10 mil、孔盘、铜弧、铜填充、禁布、板边、丝印和 NETDEF。另查凹框、残框、非法附加词、整件与隐藏标注越界等。
- `shell::mixedBlockVisibility` 拖框核对孔外缘、部分元件、隐藏盘阻挡、数值确认与外部 NET 禁重做。`mixedBlockInvalidation` 13 行覆盖命令通知、图层、焦点、换选、关框、网表、切板、Esc 与发布时撤销。
- `mainwindow-reentry::mixedBlockFlow` 实按 B → D 反向拖框，六类自由对象和一整件，B → M 先拒绝非法数值再改用鼠标，ΔX=1150 与底层线冲突，ΔX=1000 成功。逐字节另存、撤销、重做、重开，原件不变。`NATIVE_GROUPS` 新增 `mixed_block`，空目录变量 `PT_QA_MIXED_BLOCK_SHOTS`，已查看 `selected.png`、`preview.png`、`rejected.png`。
- 实际程序 `keys` 重开恢复板，整板框选 12 项，拒绝 ΔY=-90，改为 +50，整笔撤销重做并重开。强制事件 `mixed-block:12,reject,dy=50,undo,redo,reopen`。`compare3.log` 核对原 23 份 PCB 与 0.173 预期逐字节一致，加 `block-undo.pcb`、`block-moved.pcb` 共 25 份。

开发初查两次只读检索分别误用花括号和 `git grep` 选项顺序，已改正。`full1/dev1` 失败回执 `1db2152af90927bc358f32bce8a7366f3693f7b10dccdbfdf6527aa45b336875`，CTest 28/30：离屏模态返回时窗口未重新激活，即时 `hasFocus()` 误拒数值提交和取点。改为检查本窗焦点归属，取点时仍要求画布实际获焦。`full2/dev2` 通过，回执 `7a727f629f74a8926ea901850dec0dda77b8583bf8f42a07db44a2969c32004e`。其后补强焦点、图层通知重入和网表失败保护，增加凹框等测试。

首次送验 `full3/dev3` 回执 SHA-256 `9a57776a7c97c3abe735f801c541abcbfa4c67ec8d0e81456e9268f4ae91cec2`，联合输入指纹 `2c733f677259ef7662a427f95fc30e9ca50bf27b4ac50718cae6d12b41e38938`。CTest 30/30（91.96 秒），QtTest 2149、Python 71、必测 207 行（新增 32）、`qa3.log` 单测 61 项通过。原生图 46、程序回放图 27。

原树 `c9dd8730483af7f3d7b24ddd869dedd963b185bc`，据协调者反馈，`astra174a` 回执 `bd118f02bd4797767ef56b2e588f64abe21c2d80e5a013fbd20432e699799691` 自动测试及 73 图通过。首次独验先因暂停、后因超时中断，原会话续审后退回：无效松手退出混合框选却仍提示继续拖框。先仅增 `shell::mixedBlockRetry`，`compile4` 与 `full3` 主程序一致；`ui4/shell.log` 单击、短拖、零面积、画布外松手四行均在提示仍为拖框时实测 `definingBlock()` 为假，有效空框、规范 FT 对照通过。保留 `ui4/failed-test.zip`。

修复仅调整混合板无效松手：撤回临时矩形，保留框选模式、十字光标和提示。六行全部纳入必测，检查直接重拖、Esc、有效空框后普通选取、规范 FT 原行为及历史不变。程序 `keys` 回放先单击、Esc、重新进入、短拖，再直接框出 12 项，沿用原移动与重开断言。

修复后 `full4/dev4` 回执 `4c90c147e5289cc513fb5f1cfc5380b5ff13b57f3e3429ad341e97c650d2b49e`，联合输入 `0fa5028e63bec0c02adc955cbd565864b0112127249072f85eb6da34943b29ab`。CTest 30/30（85.29 秒），QtTest 2155、Python 71、必测 213 行、`qa4.log` 单测 61 项通过。`compare4.log` 核对 25 份 PCB 和混合块三图均与 `dev3` 字节一致。

独立 Alpha 新槽 `astra174b` 实跑 `0.174.0-alpha`，`.local-analysis/qa-local/astra174b/receipt.json` SHA-256 `1b4c24d265adb43dd86423ee7d628422745e32b6d7b685cb42e5cf625290e57b`。CTest 30/30（92.64 秒），QtTest 2155、Python 71、QA 单测 61 项、必测 213 行（含混合块 38 行）通过。仅有离屏插件与字体目录提示。

协调者核实复验前后树均为 `edb84dc6c286b68e178d3a51813cc843760150f6`。独验逐图查看并核对原始字节 73/73，混合块图显示六类自由图元与整件共 7 项。四种无效手势和两项对照均通过；真实程序 `keys` 单击后按 Esc，重新进入、短拖后直接框出 12 项，拒绝板边间距不足的 ΔY=-90，改为上移 50 mil，撤销、重做、重开均通过。Dev 与独立 Alpha 两批各 25 份 PCB 按类型与预期逐字节一致。0.174 已通过验收并提交 `0f686dc2`，协调者已推送并核对附注标签 `v0.174.0-alpha`，完成轮换。

<a id="qa-mixed-copy"></a>

### 0.175.0 混合块复制与重复 · Dev 与独立 Alpha 双批通过

开发 Pi `937c673e-62bc-4630-8dde-2c0008de6907`，独验 Pi `f91bf48b-0169-45fd-972f-690c29359df4`，仅 `cyxbmw/gpt-6.3-astra` xhigh，串行。`feat/main-mixed-copy-175` 基于 `0f686dc2`。协调者核实独验前后树均为 `edc12379d7fdd63ba427c3cfd08c7a583a20b78c`。`build/astra175/dev` 为 Release 优化、发行 OFF、走线 ON，实际 `0.175.0-dev`。开发证据 `.local-analysis/astra-mainline/v175/`。双批仅覆盖本机隔离离屏合成板，不代表原机兼容、生产放行或发布。

- [编辑事务](editing.md#主画布混合块复制)：`writing::mixedCopyHistory` 核对混合换行、原序、尾字节、CT 身份、待恢复位号、恢复与撤销分支、单体模板切换。`mixedCopyComponents` 反序选择两件，按原序分配 `u3/U4`、`u5/U6`，另验 `R9` 进位导致字框越边。`mixedCopyLimits` 覆盖乘积、无效身份、部分元件、隐藏标注、位号及容量；`mixedCopyClearance` 14 行复用移动的源端、目标、跨层间距、禁布及板边矩阵。
- `shell::mixedCopyRepeat` 用 Ctrl+Shift+C 检查隐藏盘阻挡、重复 KEY 建议与取消、层显隐、网表、从末组鼠标取点和重开。`mixedCopyInvalidation` 15 行覆盖通知重入、换选、换板、失焦、Esc、图层、网表、关框改值与发布时撤销。
- `mainwindow-reentry::mixedCopyFlow` 用 B → D 框选六类自由图元和完整元件，B → C 由基点 (200,450) 复制两份，ΔX=600 冲突、1000 成功，R → R 改为一份继续，核验 U1–U4、撤销重做、另存重开及原件字节。`NATIVE_GROUPS` 的 `mixed_copy` 使用 `PT_QA_MIXED_COPY_SHOTS`，开发已查看 `preview.png`、`rejected.png`、`result.png` 原图。
- 实际程序 `keys` 在重开的 `block-moved.pcb` 上框选焊盘和填充，拒绝 ΔX=-100，再按 -225 mil 复制两份、重复一份，撤销、重做并重开。必需事件 `mixed-copy:pad+fill,reject,2x-225,repeat1,undo,redo,reopen`，新增 `copy-array.pcb`、`copy-repeat.pcb` 两份字节对照。

`full1` 缺 `QSet` 定义，保留编译日志。补头文件后 `full2/dev2` CTest 29/30，失败回执 `3b3a20e5f7ea8316dd19c28c9dfcee862973bb8f0a3956dccffc6529de1d8104` 及 `dev2/failed-tests.zip` 保留。`mixedCopyRepeat` 第二轮光标仍在同一像素，未取得预览；改为先移到另一点，再核验目标坐标和拒绝原因。`full3/dev3` 通过，回执 `8ff135062c32a6dc6eef5c4f43e708a7e688c524d1549e4d339b2784845e1816`。另补位号映射、关框重核及三行测试。

`full4/dev4` 终端回执 SHA-256 `d536edad3374eca979f1741845ed8a7ad8ec4254dd6578f74e686a8c469533a7`，211 项源码与 7 项运行器联合指纹 `fe3cc6becaa5b70eddae89fa2129fdf7062e0bf49917de4b3f26139a8fcce483`。CTest 30/30（86.53 秒）、QtTest 2189、Python 71，`qa4.log` 单测 62 项。`compare4.log` 核对保留原 213 条必测、73 图清单和 25 板预期字节，现共 247 条必测、49 原生图、27 程序图、27 份 PCB；新增三图及全部板图与 `dev3` 逐字节一致。

独立 Alpha `astra175a` 实跑 `0.175.0-alpha`，`.local-analysis/qa-local/astra175a/receipt.json` SHA-256 `548d8448bbe2c4af133579339c8853baee40a880d1861cbdba92d4272b1878ea`。CTest 30/30（95.64 秒）、QtTest 2189、Python 71、QA 单测 62 项、必测 247 条（含新增 34 条）及 `audit` 均通过。仅有离屏插件与字体目录提示。

独验逐图查看并核对原始字节 76/76。新增三图与 Dev 一致：源为 U1，ΔX=600 mil 时焊盘间距不足，整批拒绝后仍为 13 个图元；ΔX=1000 mil 时预览 U2、U3，重复后 U1 至 U4 共 40 个图元。真实程序 `keys` 先拒绝 ΔX=-100 mil，再按 -225 mil 新增两份并重复一份，焊盘 X 依次为 575、350、125 mil，填充同步平移。撤销、重做、重开均通过，27 份 PCB 与 Dev 和预期逐字节一致。

<a id="qa-net-identify"></a>

### 0.176.0 所选图元网络识别 · Dev 与独立 Alpha 双批通过

开发 Pi `3968211d-e791-424d-b6a4-323e7be0b1cd`，独验 Pi `f7d3894f-fb3b-46f1-9199-692d43ba7223`；仅 `cyxbmw/gpt-6.1-sol` high，角色串行且开发不代独验。分支 `feat/main-net-identify-176`，基线 `55e2d7f1`，只做本机 win-pve 隔离合成板离屏，不接触原机与现场。本轮用户授权按计划逐版实施 0.176–0.185，止于 185，取代旧的无下版授权及到期模型覆盖；仅协调者验后可提交、打附注标签、推标签和轮换，禁止合并或推分支，子会话无结算权限。

- [只读分组](connectivity.md#所选图元网络与铜组)新增 `copper::identifySelectedCopper` 正反例：线／盘／孔、无来源和无归属、当前组冲突与其他组冲突隔离、相切、相关及无关缺失声明、歧义元件／重名网络、同网重复及跨网冲突节点、元数据、七字段 FT、未覆盖／非铜层、资源上限和未完成响应。保留 `CopperOwnership::error` 与编辑归属清空门禁。
- `mainwindow-reentry::identifyNetworkFlow` 实际点选和 N → I / Ctrl+Alt+I，核对定位行、声明焊盘高亮、选中缓存复用、文本输入不抢键、Esc 及文档／文件／历史不变；`identifyNetworkInvalidation` 覆盖换选、修订、换板、内外来源切换、移除来源、无来源、异步失败及文字通知内清选择。
- `NATIVE_GROUPS.identify` 要求 `connected.png`、`conflict.png`、`unowned.png` 三张清晰原生图。实际程序 `keys` 新事件 `net-identify:canvas-key,no-source,seven-field-unknown,clear,readonly`，核实已重开板上的新快捷键与七字段未知；不增写出板图。
- 门禁保留 0.175 原 247 必测、76 图与 27 份程序 PCB，新必测总数 277，原生图 52 加程序图 27。`compare4.log` 对 HEAD 原工具核对全部旧必测和图清单不减，27 板预期逐字节不变。开发证据 `.local-analysis/astra-mainline/v176/`，主构建 `build/astra176/dev`；独验成功槽见下方回执。本次仅补齐结论文档，不清理或轮换。

`full1` 缺 `BoardGeometry.h` 编译失败，保留原日志；补齐后 `full2/dev2` CTest 29/30，修订失效测试误把初始修订写死为 0，失败回执 `27415835cf46d0cfb261ed9c39ce9d8e75f1302ac14515bc7e2455830d0a7895` 和程序包不覆盖。改为实际修订加一并扩大识别区后 `full3/dev3` 全过，回执 `f9f2d1cfacc2105dfee71dd66c6b4a7261421549a8e6069fee4253853d80f554`。复核再修正歧义候选不能构成明确跨网接触，补四条反例；按组去重声明问题，避免节点数乘法膨胀，并在换网开始及高亮通知内重核上下文。

最终 `full4/dev4` 实跑 `0.176.0-dev`，CTest 30/30（87.96 秒）、QtTest 2219、Python 71；`qa4.log` 工具单测 63/63，`doc-tests4.log` 文档单测 12/12。终端外部回执 SHA-256 `f101176a314d134d4c3019fae23c0f61c090fba1b524d08d45dfdf44fa4dc507`，211 项源码加 7 项运行器联合指纹 `d3842d2bd21b6cf49e85acbe20a07163ce86a61835da41dac27f199f13276648`。主程序 4,153,344 字节，SHA-256 `98a8cc179c2923c040695bd17bf79e19e373d420873ae1e1c5658619734eda3b`。

开发已逐张用 Pi `read` 查看 `dev4/identify/{connected,conflict,unowned}.png`：选中 U1/U2 间走线属于 A 网且声明盘被青色高亮；U3/U4 间走线仅报 B、C 当前组冲突；独立自由线报无归属，后两种定位按钮禁用。新图识别文字完整可读。实际程序 `keys/events.txt` 含新操作必需事件和末行 PASS，旧 27 份 PCB 均不改变。

独立 Alpha `astra176a` 回执：`.local-analysis/qa-local/astra176a/receipt.json` SHA-256 `d8171b92e0ccaa42863c8908d845132a662ddde929c80c61e59324d21304b3bc`。

独验实跑 `0.176.0-alpha`，回执 `passed=true`；CTest 30/30（95.09 秒）、QtTest 2219、Python 71。独验前后树均为 `59ef3fe4fe1506bf69feee155e84c70a5b06ee1f`。本次仅从双批回执和日志复核：全部回执输出摘要一致、源码及运行器清单一致，各 79 张图、27 份 PCB；27 板跨配置逐字节相同，`keys` 除版本行外全部事件一致，包含只读识别、七字段未知、Esc 清除及末行 PASS。协调者已核对独验末轮 Pi `read` 全图原字节覆盖 79/79；本角色未代独验或重跑 Alpha。

当前版开发与独验均通过；结论仅限 win-pve 隔离合成板离屏，不证明原软件等价、原机兼容、生产级断短路或制造放行。尚无本版提交、推标签或轮换结论，后续结算以实时 Git 与本地轮换记录为准；仅协调者执行，禁止合并推分支或启用现场。

<a id="qa-pad-pair"></a>

### 0.177.0 同网两盘与动态飞线 · Dev 与独立 Alpha 双批通过

177 开发 `e44f37f8-eb14-43d9-8836-4d0895075f0b`，独验 `d3c30b42-b7b9-4bd6-82a9-7ce787e87108`；仅 `cyxbmw/gpt-6.1-sol` high，串行分工、不代验。分支 `feat/main-pad-pair-177`，基线 `b3d07c4a`，本版只做[旧板只读两盘控制器](connectivity.md#同网两盘只读控制器)。限 win-pve 离屏合成板隔离副本；无现场、原软件、联网及系统／用户配置操作。176–185 逐版授权止于185；166–175 模型覆盖已结束。仅协调者验后结算，开发禁止提交、合并、打签、推送和轮换。

- `copper::padPairSelection` 24 行覆盖顶底层、通孔、同网、同组、异网、重叠、隐藏／无接入层、异层、不接入点、孔内、声明缺失／重复／元数据、严格归属冲突／相切／未知、内嵌与失真来源、板框与规模、重入及诊断不等于授权。
- `mainwindow-reentry::padPairFlow` 实际 N → W、Ctrl+Alt+W、鼠标跟随、异网拒绝、选定、H → C 接入和输入框键隔离；`padPairInvalidation` 16 行覆盖 Esc、失焦、停用、隐藏、改层、换源（含失败）、移除、换板（含失败）、修订、命令／规则、重入、异步旧响应、文字回调换源及活动会话析构。文件、PCB／NET 字节、历史及待布数保持只读。
- `NATIVE_GROUPS.pad_pair` 新增 `following.png`、`rejected.png`、`selected.png`；318 必测，原 277 全保留，原生图 55 加真实程序图 27，共 82 图，原 27 份程序 PCB 不变。真实程序 `keys` 增加 `pad-pair:menu,key,follow,same-net-targets,reject-other,readonly,escape,focus,bytes`，读取状态属性与文件字节断言，不以 UI 文字作业务判据。
- 本版材料 `.local-analysis/astra-mainline/v177/`，构建 `build/astra177/dev`，原工具复用 v166，不修改协调脚本。QA 单测和最终全量回执见下方；独立 Alpha 双批结论见本节末。

失败事实：首轮 PowerShell 花括号检索失败，后续显式路径纠正；`full1` 将 QtGui 几何依赖错放 Core 导致缺 QFont，`full8` 缺 QTimer 定义，均已修复。`dev2`、`dev4`、`dev5` 含合成输入错误（单节点网、可见标签）及主窗超时；修正输入而未放宽门禁。`dev6`、`dev7`、`dev9` 及 `ui10–12` 定位离屏菜单延迟 WindowDeactivate；明确只读确认框后再安装会话，仍保留真实失焦／停用取消。`ui13` 暴露失焦测试激活时序及活动析构回调崩溃，补析构断连和专门回归，`compile14/ui14` 19 条专项通过。超时／崩溃临时材料完整移入对应失败批 `failure-temp` 保留，未删除；`full3` 预检因残留拒绝，未创建批目录。全部原批与失败回执保留，不作为通过。普通命令错误见 `command-failures.txt`。`full15/dev15` CTest 30/30、2259 Qt、71 Python，keys 二次快捷键未恢复画布焦点而失败（回执 `a3354275e6ce168c0b6d1072a3418e04a6218bc8cf792e5c6770854f9093bd5f`）；修正回放后 `full16/dev16` 全量通过（回执 `9f9c7674570e8b44a53bfd5206d47d16d27c288abf1bc15ed414c52595643401`）。开发用 Pi read 查看该批三张新原图后，发现空白悬停被误标拒绝；修正为仅空白点击拒绝，并补顶底层、重叠索引入口和默认取消断言，以新批全量复验。

最终 `full18/dev18` 实跑 `0.177.0-dev`：CTest 30/30（91.37 秒）、QtTest 2260、Python 71；`qa18.log` 工具单测 64/64、`doc-tests18.log` 文档单测 12/12，文档门禁 175 文件、3639 链接无误。终端原回执 SHA-256 `e20536cfbd6dd4e308adfb3c9c13e43422837832ba343a742da5c173110bdd38`；214 项源码与 7 项运行器联合指纹 `47b00090107d36b34dc65f835cebc129d44b98f3533056bdfd2b207da08e2767`。主程序 4,197,376 字节，SHA-256 `a0acb9f7b0023bcbed47978ea04c709d35db10eb1e0ff895d3162779e13a23a4`。

`full17/dev17` 曾全量通过（终端回执 `bd4e1f358a163dc6e6315fe2615c9857b4b6ed83b4c0bfe89286258be1c43024`），但暂存后 verify 发现新增三项源文件 LF 与 Git 检出 CRLF 不同，输入核对失败；只规范行尾后递增18全量重验，不修改旧回执，不放宽快照门禁。

开发逐张 Pi `read` 查看 `dev18/pad_pair/{following,rejected,selected}.png`：黄色虚线跟随，U2／U3 青色可选；点 B 网盘被拒；U1–U2 选定展示 A 网、铜组1／2、接入层1、余量2。文字完整可读，无物理线新增。`compare18.json` 对 HEAD 工具复核旧277必测、52原生图、27程序图清单全保留，原27 PCB预期及实际逐字节不变；新合成 PCB／NET 在临时隔离副本内也逐字节核验。`keys/events.txt` 新事件及末行 PASS 齐全。以上为 Dev 验收，不代独验；未提交、打签、推送或轮换，结算由协调者验后执行。暂存后直接调用 v166 `verify.py 177 dev18 full18` 加上述终端外部摘要，回执、构建、实际程序、测试、82图／27板及214+7暂存检出指纹全部核对通过；独验预期版本 `0.177.0-alpha`。本版私有临时目录收尾为空，无受验进程残留；未做轮换或删除，构建与本版材料逻辑占用以 verify 终端输出为准（318,959,335／267,868,300 字节）。

独立 Alpha `astra177a` 回执：`.local-analysis/qa-local/astra177a/receipt.json` SHA-256 `c5105142c3695334cd2715cbbb07b4874250957b0a251baaa35b08e321acad99`。

本轮仅核读双批回执与日志：Alpha 实跑 `0.177.0-alpha`，`passed=true`，CTest 30/30（99.88 秒）、QtTest 2260、Python 71；独验前后树均为 `f5433c55026476c2d29d4399c728f6b0153065f8`。Dev／Alpha 回执各147／150项输出摘要均与原文件匹配，各82张原图、27份PCB；214项源码与7项运行器清单相同。26套Qt日志的通过计数与回执一致、失败／跳过／屏蔽均为0；move／keys除版本行外事件完全相同，含两盘只读新事件及末行PASS，27板跨配置逐字节相同。本角色未调用或重跑独验。

独验只读索引计算首轮字段误读后已纠正，末轮复核树、原始82图及audit；协调者已核对末轮Pi read全图原字节覆盖82/82。该索引误读不是Alpha测试失败，不抹去前述开发失败槽。本文档复核首次按UTF-8解码Qt日志失败，随后以原始字节核对ASCII Totals行通过；两文档边界检查首次因PowerShell比较表达式括号不足误报，核对实际仅两文档后纠正并通过。未改日志、回执或其它证据。

当前0.177开发和独验均通过，局限仍为win-pve离屏合成旧板的受限只读两盘与飞线，不是物理走线、原软件等价、原机兼容、生产级DRC或制造放行。本轮仅更新并精确暂存 `HANDOFF.md` 与本专题，不改源码、其它文档或证据；未提交、打签、推送或轮换，结算以实时Git与本地轮换记录为准。仅协调者可验后提交、推附注标签及清理；禁止合并推分支或启用现场。下一版为0.178折线预览，按计划逐版至0.185即止，本轮不提前实现。

<a id="qa-track-continue"></a>

### 0.181.0 主窗口已有自由线端续布 · Dev与独立Alpha双批通过

[线端身份及接头豁免边界](connectivity.md#已有自由信号线端继续布线)、[操作说明](../usage.md#主画布已有线端继续布线)。保留0.180的456必测／96图／38板，新增23项模型、14项真实主窗关键行和3张原生图；现493必测／99图／47板。真实程序keys新增线中及源线折返拒绝、默认取消、正向直行、反向转向、退点吸附、无重开连续第二笔、逐笔撤销重做、失败保留重做历史、重开和NET重载事件；新增9份PCB按独立字节预期对照，不改前版板图。

本版开发证据 `.local-analysis/astra-mainline/v181/`：首批 `full1` 编译失败，新结构与既有枚举重名、默认比较要求C++20，并缺显式铜形状包含；改名 `ManualTrackEnd`、使用显式比较并补包含，不改语言标准或门禁。原日志及 `full1-terminal-summary.txt` 保留。普通文本替换非唯一匹配未执行，纠正事实见 `command-failures.txt`。

实际依次直接运行 `full2/dev2`，版本 `0.181.0-dev`：CTest 30/30（112.65秒）、QtTest 2435、Python 71；终端原回执 SHA-256 `fafb87a5fd7ac4d192a1cb473a9688ab1cc2c4a0d7e86c71d588c008da5c7245`，外部摘要 `dev2-terminal-summary.txt`。218源码＋7运行器、184输出，主程序4,296,192字节，SHA-256 `672d3193030c8c29b8f08527a1b34726b9f87d82b1b2d0f89af415388b8822c7`。3张新增原图均在开发会话用Pi read查看，正向直行、反向转向及源线折返拒绝有明确线端／网络／铜组说明；真实EXE新增9份PCB逐字节与独立预期相符。

完整QA工具自测72、文档工具单测12通过；文档门禁175文件／3664链接，无错误。文档与QA单测在本版空tool-private进程内TEMP/TMP下运行，收尾为空；Qt日志保持原字节。已精确暂存本版22文件，按终端外部摘要直接执行 `verify.py 181 dev2 full2 fafb87a5fd7ac4d192a1cb473a9688ab1cc2c4a0d7e86c71d588c008da5c7245` 通过：218源码＋7运行器暂存检出核对，联合指纹 `e4147218e6784c9a9811d035141cfbe75d6025ee01dac5c51ef2d4e5d25d4c26`；回执、构建、实际程序、测试和99图／47板一致，预期独验版本 `0.181.0-alpha`。核验终端原摘要见 `dev2-verify-terminal-summary.txt`，`git diff --cached --check` 无错误。当时尚未独验，不以Dev通过替代独验；双批核实结论如下。

独立Alpha `astra181a` 回执：`.local-analysis/qa-local/astra181a/receipt.json` SHA-256 `7971bb3e63c61a9c230f6142ff6b0c538400e3230e6b7149fa7b287f1647dd27`。

开发Pi `3cca79f6-35fd-44cb-833d-b4ff77d6d0fd`，独验Pi `8e0e0867-459b-43fc-bab7-1e7fe8aff8a2`；仅 `cyxbmw/gpt-6.1-sol` high，串行、不代验。独验前后固定树均为 `025eb25e856a381f77a0d716dd660e5ac48c93d6`，本轮文档更新前实时暂存树同值。协调者已核对双批标准 `proof.py` 及独验末轮Pi read全图原字节覆盖99/99；本角色仅读取既有回执与日志，未调用或重跑独验，不另制辅助验收脚本。

Dev实跑 `0.181.0-dev`，Alpha实跑 `0.181.0-alpha`，两份回执均 `passed=true`；各CTest 30/30、QtTest 2435、Python 71，Alpha CTest耗时111.06秒。Dev 184项、Alpha 187项输出摘要逐项匹配原文件；各99图／47板，218项源码和7项运行器清单一致，联合指纹保持上述值。原456必测／96图／38板未减，现493关键检查全部唯一通过；26套Qt日志计数与回执一致，失败、跳过、屏蔽均为0。Qt日志按原字节处理，不统一假定UTF-8。

move／keys先分别核准Dev与Alpha不同的版本首行，再比较剩余原字节，均一致且末行PASS；两场景共16／33行（含版本行），覆盖线中及折返拒绝、取消、双向续布、连续两笔、逐笔撤销重做、另存重开及NET重载。47份回放PCB跨配置逐字节相同，各配置同时通过独立预期检查；新增9份连接重算仅合并指定铜组，第三组及异网不变，不以双批相同替代正确性。

独验三处辅助命令失败保留于该独验会话原日志：`release_config` 误向Dev索取Alpha专用的 `release-config.txt`；改核Dev实际 `version.log` 与Alpha配置。随后硬编码LF导致 `AssertionError`，实物版本日志均为CRLF；先查原字节再按行核准版本。末次未指定固定树的 `git diff --cached --exit-code` 将已有22个暂存文件误报为变化；既有 `qa-tree.py` 及指定上述固定树的差异核对证实暂存树未变、无未暂存文件。纠正后的逐板、事件及测试核对通过，不改原回执或掩盖失败。本轮只读辅助查询另有 `$home` 与PowerShell只读 `$HOME` 冲突，更名 `$batchRoot` 后核对成功；两文档集合校验还因 `-join` 运算优先级误报，分开计算实际与预期集合后确认仅两文档改动、既有暂存树仍等于固定树。两者均非产品或测试失败。

本轮仅更新并精确暂存 `HANDOFF.md` 与本专题，相对固定树保持其它既有暂存项和所有源码不变，不改原批、历史失败或退回记录。双批仅适用于win-pve离屏合成旧板隔离副本的唯一有证自由线端与引脚双向12mil顶底同层续布；不扩展换层、完整DRC、原机兼容、现场或生产放行。最新用户要求完成0.181后停止，原0.176–0.185计划提前暂停于0.181；0.182–185未启动，未经新指令不得继续，不得以旧目标恢复。仅协调者可验后提交、打附注标签、仅推本标签及清理，禁止合并推分支；结算以实时Git及本地轮换记录为准。H2等在途身份、原件保护及授权限制保持，见统一交接。

<a id="qa-manual-route"></a>

### 0.180.0 主画布手工布线整条确认 · Dev与独立Alpha双批通过

[整条事务技术结论](connectivity.md#手工折线整条提交)与[使用说明](../usage.md#主画布手工布线整条确认)。Dev3单笔基线 `21fde2c9`；仅旧PCB主窗12 mil顶底同层手工线，确认前仍只读；不提前开放已有线续布或换层。34项模型行和16项主窗行加入关键检查，原401保留，现451项。`NATIVE_GROUPS.manual_route`增加默认取消确认、第三组拒绝、成功及重开待布四图；旧90图、27板预期不改，现94图／32板。真实EXE keys增加取消、菜单提交、撤销／重做、另存重开及NET重载事件；新增五份PCB全部按独立预期逐字节对照。

开发证据 `.local-analysis/astra-mainline/v180/`：初轮通过 `full3/dev3` 实跑 `0.180.0-dev`，CTest 30/30（99秒）、QtTest 2393、Python 71；终端原回执 SHA-256 `2182a5791cae5b886acbeb34dbb5f2d3092708975f5d839cb413d06b65e5d033`，外部摘要 `dev3-terminal-summary.txt`。218项源码＋7项运行器绑定；主程序4,284,928字节，SHA-256 `599eb9524a810cbc4e38df228b7653343bf6cb71e07d5eaeb434837c5e3cb9fb`。94图／32板；新增四图已在开发会话Pi read逐张查看。原生菜单实际鼠标点击菜单栏及提交项；真实EXE保留N → Q及画布Enter、默认取消、整条撤销／重做、另存重开、NET重载后待布2→1事件，输出PCB逐字节核对。候选消费前安装守卫，并补同步层切换恢复、递归命令失效检查；失败事务在已有重做分支与保存点上也验证无变化。

首批 `full1` 构建成功，`dev1` CTest 28/30失败：新模型测试误用仅支持COMP变换的写出接口（9行空输出），菜单仍被画布失焦取消，末段冲突用例输入本身跨网。已分别改用真实记录另存逐字节读取、限定完成候选本窗菜单、修正为原板无跨网而仅末段触碰的障碍；未放宽业务门禁。失败回执 `ea42227ff26592a9227087d8bf2600b02731a8c662b5825a2220a2efc0c332bc`、日志及精确失败程序原批保留。`full2/dev2` 全量也通过（2391Qt），回执 `230b180e59a507946d01aa67362411a790b66f4dbc5fae3c2b393ee08aea469e`；收尾补同步通知守卫与真实鼠标菜单测试后顺延最终批，不覆盖旧结果。普通命令失败见 `command-failures.txt`；Qt日志按原字节核对，不假定全部UTF-8。QA工具自测26＋7、文档单测12通过；文档门禁175文件／3659链接，无错误。仅暂存本版23个明确文件后，`verify.py 180 dev3 full3`与上述外部摘要一致，225项暂存检出输入核对通过，联合指纹 `032c67e1d050ea39763b7025aae3d8dfcada69451de3f467ddb7e638d6977a91`；`git diff --cached --check`通过。独验当时尚未运行，本角色不代验；仅win-pve离屏合成旧板验证，不代表完整DRC、原机等价或生产放行。

连续使用补验先只新增用例，`full4/dev4` 实测CTest 28/30：三项模型行均在第一笔后第二笔候选失败，顶／底主窗两行均在第一笔后两盘入口禁用；失败回执 `5fbe10dd36885d465900246c3d0dd2189ac01eb2b1a2c34a76962fef5d17355f`。原日志、精确失败程序和回执保留，不把先前单笔通过当作连续使用证明。修复复用当前记录写出对照而不是删除快照／身份保护，详见[当前记录与冻结来源区别](connectivity.md#手工折线整条提交)。

最终连续使用批 `full5/dev5` 实跑 `0.180.0-dev`，CTest 30/30（100秒）、QtTest 2398、Python 71；终端原回执 SHA-256 `40b6a4926f51bc8a826c36fe7622d9cdc96af1ba5feceb5d93893b3a62a5b914`，外部摘要 `dev5-terminal-summary.txt`。主程序4,283,904字节，SHA-256 `f06f2af57d49a5503670d0b0c09882535cd971a79ddbb0b36b8c8bc431ff91ea`，218源码＋7运行器、172输出项。原451必测／94图／32板全保留，新增模型顶层／底层／同一声明网连续两笔3行、主窗Enter→NQ／NQ→Enter两行，现456必测、96图／38板。第一笔后第二笔直接使用同一未另存工作副本；过期第一笔、错误NET、伪造当前几何拒绝；逐笔双撤销双重做、保存点、另存重开及NET重载有断言。`manual_sequence`两张新原图均Pi read查看；真实程序keys新增连续两笔事件及6份逐字节PCB历史状态，原事件／板图不改。全部QA工具单测按 `test_qa*.py` 运行70项通过，非仅两个文件；文档单测12项通过，文档门禁175文件／3660链接无错误。只暂存本版24个明确文件后，`verify.py 180 dev5 full5`核对上述终端外部摘要通过，218＋7项暂存检出一致，联合指纹 `17904c0531f8f36a5fac54730e3e7f312e4e947f6eef9b9b4d7b55965c7b72d0`；`git diff --cached --check`通过。先前开发及失败批不覆盖，该开发批完成时尚未独验，双批核实结论如下。

独立Alpha `astra180a` 回执：.local-analysis/qa-local/astra180a/receipt.json SHA-256 66d5acca882ef74637092a99304bbfeac594c69d90f2e351d34af43fedfd0497 。

本轮仅读取既有双批回执与日志，不调用或重跑独验。上述Dev `full5/dev5` 外部摘要和独立Alpha回执均核实，实跑版本分别为 `0.180.0-dev`、`0.180.0-alpha`，两份回执均 `passed=true`；各CTest 30/30、QtTest 2398、Python 71，CTest日志分别100秒与109秒。Dev 172项、Alpha 175项输出摘要逐项匹配原文件；各96图／38板、218项源码和7项运行器清单一致。26套Qt日志逐项核对计数及456条关键检查，失败、跳过、屏蔽均为0。工具自测70通过见 `dev5-verify-terminal-summary.txt`，不与CTest内Python 71混算。

前轮事件比较因首行Dev／Alpha版本差异误报，保留该事实；本轮先分别核准首行版本，再按原字节核对move／keys余下事件，各15／31行一致且末行PASS，含默认取消、整条确认及无重开连续两笔、双撤销双重做、保存重开与NET重载。38份程序PCB跨配置逐字节相同；两种配置各自还通过独立预期板图与事件检查，不以彼此相同代替正确性。独验前后树均为 `12dba6e862c822122f2258c0c2484648b90942f5`，本轮文档更新前实时Git同值。协调者已核对独验末轮Pi read全图原字节覆盖96/96，本角色不代替其截图验收。

本轮普通只读命令曾误找Dev的 `dev5`／`full5` 中不存在的 `release-config.txt`，两次路径错误已纠正为核对 `full5/version.log` 和Dev回执版本；并非构建或独验失败，未改批次材料。既有失败／退回记录及证据保留，不以成功槽覆盖；上述双批结论仅限win-pve离屏合成旧板隔离副本，不代表完整DRC、现场、原机等价或生产放行。本版提交、附注标签与轮换结算以实时Git和本地轮换记录为准，不声称已经提交或推送。

<a id="qa-route-check"></a>

### 0.179.0 主画布试走实时规则反馈 · Dev与独立Alpha双批通过

基线 `53754f39`；[规则接口与技术边界](connectivity.md#手工折线实时规则反馈)在旧PCB主窗消费0.178候选，不接入编辑或写出。36项模型行、7项真实主窗行新增到CHECKS；保留原358项，现401必测。`NATIVE_GROUPS.route_rules`新增合法、段中部异网、无归属未知、退点绕行修正四图；原86图与27板预期不改，现90图。真实EXE keys新增 `route-rules:12mil,full-segment,legal,third-group-reject,back-corrected,readonly` 事件，保留旧事件与逐字节板图门禁。

开发证据 `.local-analysis/astra-mainline/v179/`：最终 `full2/dev2` 实跑 `0.179.0-dev`，CTest 30/30、QtTest 2343、Python 71；终端原回执 SHA-256 `28ef7a8563e82150f27b0944b46bdbcf5662a98d3be5a7714c05a69b40500007`。218项源码＋7项运行器绑定；主程序4,259,328字节，SHA-256 `c54626da0f18327189620b028531367d2c9b7f06381646604f7de42b61dc667a`。本轮无构建／回归失败；普通探查路径错误见 `command-failures.txt`，不删除失败事实。首轮 `full1/dev1` 同样全量通过并完成verify，原回执 `365e1b5054c4a9aab1ba24b042cd7f49b3ed0ffbc2d44a97e25bc241d437d6a2` 完整保留；收紧增量起始段号为控制器私有、公开仅全路径复核后递增批次，不覆盖原批。

Pi read已查看最终 `dev2/route_rules/` 四张原图：合法盘到盘600 mil、中部异网走线#5层1违规、无归属走线未知、退点绕行后1100 mil恢复规则内合规；四图均清晰中文并明确本版禁止提交。隐藏层通孔、同网第三组、端帽／拐角、净距小于／等于／大于、相切未知、预算／覆盖及失效检查由实际测试断言，不以截图文案代替业务结论。原板／NET逐字节、修订、历史及待布数保持。

`dev2-compare.json`（SHA-256 `543637ad7e5b693f3e3947c68f4088ba7933ac3319d8198d83343359cc79d06e`）从Git基线核实原358必测、59原生图、27程序图及原27板预期与实物字节不变。`qa2.log` 工具单测66/66、`doc-tests2.log` 文档单测12/12；均使用进程内本版 `tool-private`，结束为空。新增源码在编译前已规范检出CRLF。最终直接 `verify.py 179 dev2 full2` 并传入终端原摘要通过，回执、实际程序、全部测试、90图／27板和暂存检出218＋7项一致；联合指纹 `8bb4f542d5f497dcd67cc136f5b4fd773fc820caf4842d0e064dbc59e82995dc`。终端摘要另存 `terminal-summary.txt`，不改回执输出。

原生专项可在空目录设置进程内 `PT_QA_ROUTE_RULES_SHOTS` 后运行 `pt-mainwindow-reentry-tests routeRulesFlow`，目录必须产生清单内四张不同原图；全量QA通过 `NATIVE_GROUPS.route_rules`统一采集并核对。CHECKS缺行／重复图／缺图及新keys事件缺失、重复、错序均有工具自测；旧版事件与板图期望不改变。工具日志按原字节保存，不统一假定Qt日志UTF-8。双批只覆盖win-pve离屏合成旧板；本版所有路径禁止提交，规则内合规不是完整DRC、现场、原机或制造结论。

独立Alpha `astra179a` 回执：.local-analysis/qa-local/astra179a/receipt.json SHA-256 c1c1107f17000f38b2f14e8af3742f8edd4b5db5dc66c3be67ced11540757127 。

本轮只读核对既有双批回执和日志，未调用或重跑独验。Dev实跑 `0.179.0-dev`，Alpha实跑 `0.179.0-alpha`，两份回执均 `passed=true`；各CTest 30/30、QtTest 2343、Python 71，CTest日志分别为95秒和101秒。Dev的155项、Alpha的158项回执输出摘要均与原文件匹配；各90图／27板、218项源码和7项运行器清单一致，联合指纹保持上述值。26套Qt日志的通过计数与回执逐项一致，失败、跳过、屏蔽均为0；401条关键检查全部唯一通过。move／keys除版本行外事件完全一致、末行均为PASS，含实时规则、第三组拒绝、退点修正、几何试走和两盘只读事件。27份程序PCB跨配置逐字节相同。独验前后树均为 `c5aa59067e28e9e3fb61f7aef514c3bd42740696`；协调者已核对独验末轮Pi read全图原字节覆盖90/90，本角色不代替其截图验收。

当前0.179开发与独验均通过，原358必测、86图、27板保持，现401必测、90图；只读实时反馈不新增铜、修订或历史，不代表可写、可布通或制造放行。本轮仅更新并精确暂存 `HANDOFF.md` 与本专题，保持源码及既有暂存项不变，保留原批、普通命令失败和局限记录。用户逐版计划止于0.185，不延展；0.180才计划开放合规同层写入。仅协调者可验后提交、推附注标签和清理，禁止合并推分支或启用现场。尚无本版提交、推送或轮换结论，结算以实时Git和本地轮换记录为准。

<a id="qa-route-preview"></a>

### 0.178.0 主画布手工折线试走 · Dev与独立Alpha双批通过

基线 `fdd61ce0` 的同网异组两盘与H → C保持；[只读候选](connectivity.md#手工折线只读候选)复用其冻结输入与接入层，不调用编辑／写出。20项模型正反例、2项主窗流和18项失效行加入关键检查；原318全保留，现358必测。4张新原生图加入 `route_preview`；原55原生图、27程序图、27板预期不减少。实际程序 `keys` 新事件为 `route-preview:space,axis+45,grid,target,zero-write,reverse-reject,back,exact-complete`，验证真实空格／鼠标、拒绝、退点及中心完成，不依赖单独画板或只看UI文字。

最终开发批 `full5/dev5` 实跑 `0.178.0-dev`：CTest 30/30、QtTest 2300、Python 71，真实程序move 13图／7板、keys 14图／20板，共86图／27板。终端原回执 SHA-256 `26d34c2da373237986894fd99780521a0603120904a69a4d4bdeef436154fd45`。开发Pi read逐张查看 `dev5/route_preview/` 四张原图：黄色虚线预览，红色折返及完整拒绝文案，缩放平移后青色完成路径1024.26 mil，非网格目标(913,537)路径650.00 mil；均明确未写入。板／NET原字节、修订、历史和待布数由测试断言保持。

失败材料完整保留于 `.local-analysis/astra-mainline/v178/`：`dev1` 新交互19行未恢复离屏焦点，退出8，回执 `d0e5d0f3132ff3f91af54eaaa03ced077c0260ce297bb240c3733bcaad8ca259`；`dev2` 30/30、2299 Qt、71 Python后，旧丝印KEY焦点时序导致keys退出81，回执 `a68641ca2f60fabf854e245b96af7c4fc47fccc938d63266e24eb32a3180e6f8`；`dev3` 新停靠标题重排使悬停偏移而退出8，回执 `b26764155fa5c7ecb67afd8658030480eb973cee229ccbd1225ab34581ff0a79`。修正驱动焦点等待而非删除断言、固定停靠标题并补缩放／尺寸重算，递增新批复验。普通路径／精确替换／单测调用及文档锚点检查错误见 `command-failures.txt`，原日志和失败程序不覆盖。

`full4/dev4` 已通过（原回执 `e38f3a81332eff2c29d19c18c7b5ca61fb12cc9b586cda624e53507bd9b2bded`）；随后无源码变化重复构建5，故完整运行 `dev5 all full5` 并以新批为最终，未覆盖4。两批输入联合指纹均为 `bb21186c408f8aae6552600efdba729aec74a1623930a727174f99622b172174`（216项源码、7项运行器）。主程序4,215,808字节，SHA-256 `a093113bed9e7d8c2e4258b759dd2604bf274e71dcd2ef68d58c3e0c73a70109`。`qa4.log` 全部QA工具单测65/65；文档单测12/12。`dev4-compare.json` 对Git基线复算旧318必测、55原生图、27程序图以及原27板的预期与实际字节均保留；最终批同样复核。

最终直接运行 `verify.py 178 dev5 full5` 并传入上述终端原摘要，回执、构建输入、实际程序、全部测试、86图／27板与216＋7项暂存检出联合指纹一致；新增源文件检出行尾核对通过，无须重编。`qa-final.log` QA单测65/65；`doc-tests-resume6.log` 与 `doc-tests-final.log` 文档单测各12/12，同条PowerShell命令内将单测TEMP/TMP限定到本版空private，结束仍为空。文档门禁175文件、3648链接无错误，明确23项本版文件暂存及 `git diff --cached --check` 通过，无未暂存或未跟踪遗漏。`dev5-compare.json` 再核旧318必测、82图与原27板字节保持；原失败批未覆盖，未做轮换或公共目录操作。本节开发记录与下述独立Alpha结论分列，不代表现场、原机、完整电气规则、可布通或写入许可。

独立Alpha `astra178a` 回执：.local-analysis/qa-local/astra178a/receipt.json SHA-256 f9cb2e7b19b621cb116461a266a6d6097bbc00fc63b8a59ec3cba3ca3eb62c98 。

本轮仅只读核对双批回执与日志，未调用或重跑独验。Dev实跑 `0.178.0-dev`，Alpha实跑 `0.178.0-alpha`，两份回执均 `passed=true`；各CTest 30/30、QtTest 2300、Python 71，Alpha CTest耗时104.25秒。Dev的151项、Alpha的154项回执输出摘要均与原文件匹配；各86图、27板，216项源码与7项运行器清单完全一致。26套Qt日志通过计数与回执逐项一致，失败、跳过与屏蔽均为0；move／keys除版本行外事件完全相同、末行均为PASS，含折线试走、拒绝、退点、精确中心完成及两盘只读事件。27份程序PCB跨配置逐字节相同。独验前后树均为 `666e8766747cf0408fc764b89fa0822d02d4c64b`；协调者已核对独验末轮Pi read全图原字节覆盖86/86，本角色不代替其截图验收。

当前0.178开发与独验均通过，仅适用于win-pve离屏合成旧板隔离副本。原318必测、82图、27板保持，现358必测、86图；完成仅表示只读几何候选精确到所选盘中心，未新增铜线、修订或历史，不是完整电气规则、生产布通、原机兼容或制造放行。本轮仅更新并精确暂存 `HANDOFF.md` 与本专题，保持源码及既有暂存项不变，保留全部失败记录。用户逐版计划止于0.185，不延展；仅协调者验后提交、推附注标签及清理，禁止合并推分支或启用现场。尚无本版提交、推送或轮换结论，结算以实时Git与本地轮换记录为准。

## 下一步怎样推进

变更先定位所属模块，运行对应检查；GUI 行为变化要实际启动交互。结果报告指明固定候选、输入、测试范围、失败与未覆盖项。跨模块接口变化再检查相邻消费者，避免堆叠重复实验框架。

## 按需深入

- [工程复核](../verification/product/engineering-review.md#cpp-fix-integration)：两项 JS 修复及四项 C++ 缺陷的复现、修复和分批验收。
- [Qt 开发环境](../qt-development.md)：组件、路径、构建及平台限制。
- [综合候选验证](../history/legacy/native-sample-wave.md)、[核心边界审查](../history/editing/track-core-boundary-review.md)：固定候选和检查范围。
- [主窗真实 Qt 验收](../verification/product/parallel-save-hardening-live.md)：交互、文件输出及原创建者退出证据。
- [构建与打包](../releases/v0.11.0-alpha-build.md)、[发布冒烟验证](../releases/v0.11.0-alpha-verification.md)：发行物来源与局限。

临时材料放当前工作树已忽略目录；优先复用脚本、会话、SDK 和构建。冻结现场不覆盖。分支、提交、原件保护和清理遵循[AGENTS](../../AGENTS.md)。具体现场身份和本机证据见[统一交接](../../HANDOFF.md#evidence)，控制工具历史按[资料索引](../reference-index.md)查阅。

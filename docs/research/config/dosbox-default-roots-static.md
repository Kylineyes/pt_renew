# 固定 DOSBox-X 默认配置根与启动守卫静态核验

本报告补齐固定 DOSBox-X 启动线中的配置候选构造、调用顺序与守卫。解析返回与属性写入的后续有界结论见[parser／setter及autoexec](legacy-dosbox-configuration.md#fixed-config-parser-setter)，两者结合时仍须保留特殊输入及回调边界。**最早的版本化用户配置探读、供工作目录决策使用的预解析、最终解析是不同阶段；`-defaultconf` 不阻止最早探读，也不阻止最终显式 `-conf` 列表。** 最终默认回退有八个候选，逐项受已打开／登记文件表为空及候选字符串非空约束。这里只核解析器的调用接口，不解释 Property setter、同键覆盖或 autoexec 内容合并。

本文是 [EX-005](../../exploration-backlog.md#ex-005) 的有界离线子题，接续[已有两阶段证据](legacy-dosbox-configuration.md#fixed-config-path-static)；不是 EX-005 或原 Task 的整体结算。第八场景的[真实 Status 与退出事实](legacy-dosbox-configuration.md#eighth-status-conclusion)保持原范围，本次没有运行目标或补录当时文件 I/O。

<a id="scope-and-inputs"></a>

## 范围、身份与输入

- 子题 Task `task_d8c060c808df`／Dispatch `ctx_e08f46de0e5a`；Orca 会话 `08545eff-4ad0-4c7f-9bb1-a9c8a56d5eec`；实际 Pi `01a1d35d-7fa7-7540-b046-e4d1e8799c78`，环境四字段与原 JSONL 的 model／thinking 均为 `deng / gpt-6.1-sol / high`。原 JSONL 第 8 行 read、第 11 行 PowerShell 成功工具回执已核。用户指定模型覆盖 AGENTS 的 GLM 默认，本 worker 没有派发子代理。
- 初始工作区干净，从 Orca 自动分支切到独立 `research/config-default-roots`；领取同步回执 `msg_babcfc684a22`确认共享 dev `63a1fc6` 后快进同基线，身份盘点状态已发协调 `msg_2cf46f794c95`。只提交本文，待办、HANDOFF、索引及原专题由协调维护。
- 固定目标 `C:/Users/rikideng/scoop/apps/dosbox-x/2026.10.01/dosbox-x.exe`，25836544 字节，SHA-256 `a82adcfa7af2784566cfeff74c077cefed08505396db2948b7e6aa7d4cee0832`；PE32+ AMD64，首选镜像基址 `0x140000000`，既有版本证据对应 Commit `b6abbd5`。下列 VA 均为首选 VA，不是任一次 ASLR 现场地址。
- 只读复用 `C:/Users/rikideng/orca/workspaces/pt_renew/explore-ex001-observer/.local-analysis/ex-005-config-source/` 的函数、PE 导入／节／字符串及检查点；不在该目录写入。原 Pi `01a1cb98…` 继续 parser／setter／autoexec，本报告没有进入其子题内部。
- 本树证据入口为 `.local-analysis/config-roots/`。全部分析离线；未启动 DOSBox、PT、GUI、控制服务、探针目标，未查询桌面或输入，未写候选／GO／原配置，未安装、下载、升级或清理归档。准备和审核计入既定总窗，未改变授权截止。

以下输入均完整 JSON 加载，摘要对应本次读到的确定文件；活跃原会话追加不按旧全文件 SHA 判污染。

| 原材料 | SHA-256 | 本次用途 |
| --- | --- | --- |
| `function-startup-config.json`，1753081 字节／6779 行 | `bd825076df91c0dcd4b8d644e8544a25275a3309d12761fe05792253c071fafd` | 启动线、各轮调用与候选数组 |
| `function-command-line.json`，630668 字节／2540 行 | `2dfb20993932b6e8a5d25a0f1a04e95d9ddd6ba7a94ca5bfef0c0b5e7050f921` | 命令行字段和列表 |
| `checkpoint-path-chain.json` | `a766d778dceec86165192cb5216ef98c5d64371aa47fa9179be229d2adaad59a` | 复用既有原字节锚点；其中旧 observations 的“空值”表述须按本文指针守卫收紧 |
| `entry-guards-and-clear.json` | `1462023ebdefeecba54c9998417a013331b8750466271e94aba86c258e504940` | 正常入口、初始化与清文本边界 |
| `decoder-crosscheck.json` | `8aea5ddd11aed336f1b307bb9756a9c258c16f139f9f49e9bf4b749bed6c75ec` | 既有 r2／Capstone 交叉核验范围 |
| `triage-evidence.json` | `ba9520b46f7259275089aee5df74fce819a9b6f3ab64b80601e8591173ca2894` | 复用 `E-triage-imports`，完整 692 导入及分类、原失败 |

另外完整读取 `function-control-init/folder-path/platform-dir-no-create/config-dir/path-state/secondary-dir.json`，全部摘要在本树 `input-audit.json`。八份函数共 **9669 个缓存行**逐原 PE 字节及节映射核对一致；这只是缓存完整性检查，**不证明每行是指令或可达代码**。尤其 startup 的线性 6779 行含表数据，本文仅据连续上下文、直接分支和已证调用入口作控制流判断。

<a id="roots-and-fields"></a>

## 路径根、状态字段及取样时点

本文使用以下局部记号，不沿用其它专题同名字母的文件别名；其中 `x` 仅指完整文件名 `dosbox-x.conf`，不表示通配符。

| 记号 | 具体含义与构造来源 | 生命周期／空值边界 |
| --- | --- | --- |
| `F` | Control `+0x50` 已打开／登记文件表；启动线经 `0x140364f00` 读其元素数 | 下文 `F=∅` 指该数为 0；解析器返回 AL 与全局表非空是两个不同判断，均不代表每个配置项被接受 |
| `E`／`E[i]` | Control `+0x108` 显式 `-conf` 文件名列表，32 字节字符串元素 | `0x140832185` 追加元素；单独 `-conf` 不设置 `D` 或 `Uflag` |
| `D` | Control `+0x17d`，`-defaultconf` | 参数匹配后 `0x1408321c3` 写 1；构造时所属八字节区域先清零 |
| `Uflag` | Control `+0x18b`，`-userconf` | `0x140831f31` 写 1；与下面用户根 `Uroot` 区分 |
| `P` | 程序映像所在目录，保存于 startup 栈 `+0x500` | `8349d5` 先取映像全名，`8349f8` 再取目录，`834a08` 将目录赋给该栈字符串；底层 `81e810` 调 `GetModuleFileNameW(NULL,…)`，`81f930(false)` 截至最后 `/` 或 `\` 并保留分隔符；未找到分隔符时可为空，异常路径不推作正常返回 |
| `Uroot` | 平台用户配置根，startup 栈 `+0x4a0` | `834a22 → a56d50 → a56b70`，Shell32 根后拼 `\DOSBox-X` 与尾 `\`；在中途 cwd 改变前构造一次，后续复用 |
| `Sroot` | 固定辅助根 `C:\DOSBox-X\`，startup 栈 `+0x7e0` | `834a5a → a56cf0`，原字面为 `C:\DOSBox-X`，再补尾 `\`；不是程序目录别名 |
| `V`／`UV` | `V=dosbox-x-2026.10.01.conf`；`UV=Uroot + V` | `a56e30` 返回原字面；`834a86` 首次构造 `UV`，`835d32..835d7c` 最终轮前重新构造 |
| `C0` | 预解析开始时实际 cwd | 命令行解析中的 `-defaultdir` 已可能改 cwd；不是必然等于原 Popen 的 cwd |
| `C1` | 最终默认候选构造时实际 cwd | `836222 → a570b0` 此刻重新取，可能与 `C0` 不同；该辅助链用当前驱动的 `.` 路径，经 CRT 到 `GetFullPathNameW`，成功后补 `\`，失败为空 |
| `Q` | 工作目录偏好保存请求，直接对应中间局部 ESI | `83552f` 初置 0，选择器后记 1／2；写偏好成功清为 0；后面的用户配置支路测试 `Uflag || Q≠0` |
| `R` | 中间保存的配置路径字符串，全局 `0x1417751d8` | 供工作目录偏好回读／保存；部分赋值只看累计 `F` 非空，不能当作逐项成功文件的精确回执 |

`Uroot` 的 API 链是本题的核心边界：`SHGetSpecialFolderPathA(NULL, buffer, 0x1c, false)` 先尝试 `CSIDL_LOCAL_APPDATA`；返回 0 **或结果首字节为 0** 才试 `0x1a`（`CSIDL_APPDATA`）。第二次同样失败或首字节为空，才将字面 `windir` 传给 CRT 环境查询链。`0x140a56c0f` **只测试返回指针是否 null**，`cmovne` 在非 null 时选该指针，否则选字面 `c:\windows`；没有针对“非 null 但空字符串”的额外回退。随后仅在 `strlen(所选字符串)+0x11 < 0x104` 时附加 `\Application Data`，长度不满足则保留截断后的基串。不得把前两次 Shell32 的首字符判断套到 windir 返回值。

`a56d50` 调上述根函数时 DL=0，本次正常根构造不请求创建。另一包装 `a56e80` 传 DL=1，且会尝试创建 `DOSBox-X` 子目录，属于前置 `-printconf` 等支路；不能混称无副作用的同一入口。字符串拼接 `511580`／`2fa6f0` 是字节串连接，不是会识别绝对右路径并替换左根的文件系统 join。

<a id="entry-and-preparse"></a>

## 入口与前置开关

`8347ab` 构造 Control，`8347c8` 保存全局指针；命令行解析 `8347e0` 的 AL 为 0 时清理返回，为非 0 才经 `8347e7` 进入正常启动。帮助、参数失败等提前返回路径不在后续表的正常继续前提内。

| 到达最早用户探读前的守卫 | 字段与静态行为 | 对后续路径的影响 |
| --- | --- | --- |
| `83488c` | `+0x18e` 控制台请求，调用 `830db0` | 建立／显示控制台后可继续；它不是“禁用用户配置”开关 |
| `8348a1` | `+0x187`，`-resetconf`，调用 `830920` | 在 cwd 先查两个默认文件作警告，再处理用户版本配置并退出；不进入普通两轮解析 |
| `8348b6` | `+0x188`，`-printconf`，调用 `830750` | 使用可创建用户目录包装、必要时写出版本配置，输出路径后退出；不能拿普通启动无创建模式覆盖它 |
| `8348cb` | `+0x17b`，`-resetmapper`，调用 `830ae0` | 处理用户 mapper 后退出；不进入普通配置线 |
| 命令行 `831d82..831eff` | `-defaultdir` 先置 `+0x175=1`，有路径时校验／必要转换并尝试 chdir，无参数时另置提示标志 | 在最早用户探读之前即可影响 `C0`；失败不据开关存在推 chdir 成功 |
| `832685`／`8326c1` | `-nopromptfolder` 令 `+0x170=0`；`-promptfolder` 令其为 2 | 影响中间选目录支路；不直接删去最早 `UV` 探读 |
| `8322b3` | `-eraseconf` 置 `+0x186` | 最终解析成功后可走删除所载配置支路；这是静态可达分支，本题没有执行 |

这些特殊支路的退出调用到 `0x140db57f8 → 0x140db5578` 的不返回入口；报告不把实际未执行的写入／删除说成已发生。正常继续路径还经过初始化；不外推任意异常、进程终止或失败组合必达最早探读。

<a id="early-and-working-preparse"></a>

## 最早用户探读与工作目录预解析

先定义接口 `Parse(path)=0x140a8d7d0`、`Write(path)=0x140a8b7b0`、`ClearText=0x14081e6c0`、`ClearF=0x140387e80(Control+0x50)`。只读复核原 Pi 提供的连续接口上下文：`a8d896` 构造输入流，`a8d8a5/a8d8aa` 根据流状态分向打开失败或登记；打开失败边 `a8d949` 返回 AL=0，通过边在 `a8d950..a8d9b4` 已把文件名追加到 F，然后才到 `a8dad6` 后的逐行读取；正常结束 `a8e229` 置 AL=1。原 Pi 的 handler 返回接口说明继续适用：Section handler false 不等于整个文件返回 false，**无效属性值不会因此触发最终单项文件打开失败的前缀回退，也不会让八候选继续找下一文件**。本题不深入 handler／setter；原解析清单 `a8e26c..a8e2d8` 的尾部 switch 表不当代码。

本报告只描述调用／返回和 F 守卫，清文本的 Section 字符串范围复用既有证据，不据函数名称声称恢复所有 Property 默认。

| 顺序 | 进入条件与候选 | 分支及下一步 |
| --- | --- | --- |
| A1 | 正常入口后，不检查 `D/Uflag/E`，`834aa6` 调 `Parse(UV)` | 之后看累计 `F`，不是看本次 AL |
| A2 | `F=∅` 且 `UV` 长度非 0 | `834af0` 调 `Write(UV)`，忽略该调用返回后直接跳 `834b13`；此边没有清文本／清 F |
| A3 | `F≠∅`，或 `F=∅` 且 `UV` 为空 | `834afe` 清文本，`834b0e` 清 F，然后到 `834b13` |
| B0 | `834b1a` 检查 `D` | `D≠0` 直接去 `8350c4`，跳过 B1～B5；A1～A3 已发生在此守卫前 |
| B1 | `D=0` 且 `Uflag≠0` | `834b47` 再 `Parse(UV)`；`F≠∅` 时将 `UV` 存 R，但仍继续显式列表 |
| B2 | `D=0`，按索引遍历所有 `E[i]` | 非空元素在 `834c10` 用原名解析；**这里没有用户根前缀重试**，也不会因先前显式项已登记而停止遍历；每项后若累计 `F≠∅` 就将该项存 R |
| B3a | `D=0`，B1/B2 后 `F=∅` | `834c92` 试相对 `dosbox-x.conf`，相对 `C0` |
| B3b | B3a 后仍 `F=∅` | `834cc3` 试相对 `dosbox.conf`，仍相对 `C0`；若 cwd 候选使 F 非空，将 cwd+所选文件名存 R，令 DIL=1 |
| B4a | B3 后仍 `F=∅`，且 `P` 非空 | `834db9` 试 `P + dosbox-x.conf` |
| B4b | B4a 后仍 `F=∅` | `834e19` 试 `P + dosbox.conf`；登记表非空时存相应拼接串到 R |
| B5a | B4 后 `F=∅`，且 `Uroot + dosbox-x.conf` 的 stat 返回 0、mode 含 `0x8000` | `834f12` 解析此串；若 F 非空则以下两项被 F 门跳过 |
| B5b | 仍 `F=∅`，`Uroot + dosbox.conf` 的 stat 同样通过 | `834fd7` 解析 |
| B5c | 仍 `F=∅`，`UV` 的 stat 同样通过 | `835096` 解析；本阶段不含 `Sroot` 候选 |
| B6 | `8350c4` 的 `F≠∅` | 读取 `[dosbox]` 的 `working directory option/default` 和 `resolve config path` 接口值；处理 default 路径后在 `835274/835284` 清文本及清 F |
| B7 | `8350c4` 的 `F=∅` | 直接去 `835297`；本条边不调用 B6 的清文本／清 F，工作目录选项沿先前初始化值继续 |

B2 将 R 更新为当前元素的条件是累计 F 非空，不能反推出该当前元素一定已打开／登记；原名为空时虽不解析，累计登记表仍可能触发后续 R 赋值。B3/B4/B5 的逐级 F 门和 B2 的全表遍历必须分开。预解析用户候选的 stat 守卫只见于 B5，不能扩为 A1、B1、最终用户解析或最终八候选的统一前提。

<a id="cwd-transition-and-userconf"></a>

## cwd 转换、清文本与延后的用户配置

B6 的接口消费可改变最终相对来源。`resolve config path` 文本匹配 `true`／`1`、`dosvar`、`tilde` 后设置模式；调用 `a56a10` 处理 `working directory default`，其中可达 `ExpandEnvironmentStringsA`，这里只跟踪目录参数，不深入解析器或属性 setter。

| 工作目录支路 | 守卫和调用 | 对最终阶段的作用 |
| --- | --- | --- |
| `custom`／`force` | `(option=custom 且 +0x175=0) 或 option=force`，且 default 字符串非空，`83532d` 调窄字符串 chdir 链 | 成功可将 cwd 改为 default；调用失败仅留错误路径，不能当改变成功；设置已指定目录字段，关闭稍后按配置目录切换的标志 |
| `userconfig` | `8353ab` 在 Uroot 非空时尝试 chdir | 以 Uroot 为工作目录目标；无论该次尝试成败，下游字段按代码继续更新，不能据字段推出 OS cwd 已变 |
| `program` | 再次取程序目录，非空时 `835447` 尝试 chdir | 目标来自映像路径，不受 `USERPROFILE` 替换为用户目录 |
| `config` | `83562c..835641` 禁自动提示并置全局 `0x1447f92d6=1` | 此刻不 chdir；最终 F 非空后 `83678b..8367ed` 取 F 最后一项的末分隔符前缀再尝试 chdir，晚于八候选构造和解析 |
| 自动提示判定 | `+0x170<0` 时，E 非空、Uflag、`+0x150` 列表非空、D、`+0x175/+0x181/+0x199` 任一置位，或 option=`noprompt`，均走关闭提示；未关闭时将其设为 `!DIL` | 两个尚未在本题命名的字段按原偏移保留；不凭用途猜标识。`-promptfolder` 的正值仍可要求选择器 |
| default／autoprompt 的已有默认路径 | 仅 `+0x170=1`、option 属两者且 default 非空时，`8355d6` 先尝试 chdir；失败重新允许提示 | `+0x170=2` 不走该次优化。最后仍大于 0 才进入选择器 |
| 目录选择器 | `835843` 及其返回分支；用户可选择／取消并决定是否保存偏好 | 有退出边或失败边；本题不运行 GUI、不预测用户选择。返回有效路径后经 `835a30` 宽字符 chdir 链尝试改变 cwd |
| 中间偏好回读／保存 | `Q≠0` 且 R 非空时 `835b80` 再 Parse(R)；随后仅 F 非空才消费偏好并 `835cd7` Write(R) | Write 成功令 Q=0；F 非空边在写出后清文本／清 F（`835d15/835d25`），F 空边直接跳到 `835d2a`，不调用该次清理；不能把偏好回读混成最终用户继承 |

`DIL` 的“cwd 预解析已有打开／登记文件”是 B3 设置的局部标志，不能当最终 GUI 文件状态。上表只说明静态可达的改变 cwd 条件和调用点；`C0` 与 `C1` 是否相同取决于 OS 调用结果及可能的用户选择。

之后 `835d2a..835d7c` 重新把栈 `+0x400` 置为 UV。延后用户配置支路具有独立守卫：

| 顺序 | 守卫 | 动作与后继 |
| --- | --- | --- |
| U1 | `Uflag≠0 或 Q≠0` | `835df0` Parse(UV)；本条不检查 D，也不先检查 E |
| U2 | U1 后 `F≠∅` | 直接去 `836001`，**保留该轮文本及 F**，最终仍遍历 E |
| U3 | U1 后 `F=∅` | 可按 Q 消费待存偏好，再 `835f54` Write(UV)；Write 返回非 0 才在 `835fd7` 重试 Parse(UV)，返回 0 不重试 |
| U4 | U3 结束且 `Uflag=0` | `835fec/835ffc` 清文本及清 F，之后去最终显式列表；若 `Uflag≠0` 则跳过这次清理 |
| U5 | `Uflag=0 且 Q=0` | `835da0` 直接跳最终显式列表，不执行 U1～U4 |

因此，`D=1,Uflag=1` 仍可能通过 U1 加载用户文件；`D=1` 不是贯穿整个启动函数的“所有用户读取禁令”。同样，`Uflag=0` 不能排除 A1，或目录偏好分支中的 R／UV 调用。U1 成功后不走 U4 的清理，是读取分支上的明确差异，不能将“最后会清一次”套到所有路径。

<a id="final-explicit-and-eight"></a>

## 最终显式列表与八个默认候选

本节列明固定启动线的局部守卫；实际来源与属性消费的完整证据仍在[EX-005](../../exploration-backlog.md#ex-005)，不以静态候选表当历史执行记录。

`836011` 开始再次遍历 E：每项先检查原名的文件状态（`4fe7b0`），状态为 0 时可经 `4fe830` 作当前 Windows 代码页转换并更新该元素；这是路径预处理接口，不是配置解析成功。然后 `8360ac` Parse(E[i])，**只在本次 AL=0 时**构造 `Uroot + E[i]` 并在 `8360e4` 重试。拼接没有绝对路径例外守卫，不能假定绝对 E[i] 会使前缀自动失效或被规范化移除。

此最终显式循环不检查 D，也不因累计 F 已非空停止；每项都按自身返回值决定前缀重试。它发生在上节 cwd 决策之后，因此相对 E[i] 的原名尝试相对当时 cwd，未必相对 C0。`-eraseconf` 的成功后删除支路另受 `+0x186` 控制，不改变这里记录的尝试顺序。

**只有显式循环结束后，`83620d/836214` 才用 D 决定是否整个跳过以下默认块。** D=0 时先在 `836222` 取 C1，再在栈 `+0xb30..+0xc10` 以 0x20 步长构造八个字符串；`8365a1` 从首项开始，`836623` 以 `+0xc30` 为终点，完整顺序如下。表中“前项未成功”均精确指每次回到 `8365b0` 时 `F=∅`，不是用日志有无推断。

| 序号／栈元素 | 完整候选表达式 | 构造来源与时点 | 该项进入 Parse 的全部局部守卫 |
| --- | --- | --- | --- |
| 1／`+0xb30` | `C1 + dosbox-x.conf` | `836222` 当前目录包装返回含尾斜线字符串，`83623f` 拼文件名 | `D=0`，到此仍 `F=∅`，拼接结果非空；C1 失败为空时拼接仍可能为相对文件名，不额外补“cwd 根必须非空”守卫 |
| 2／`+0xb50` | `C1 + dosbox.conf` | 同一 C1，`83625c` 构造 | `D=0`，第 1 项后仍 `F=∅`，结果非空 |
| 3／`+0xb70` | `P + dosbox-x.conf` | 复用早先映像目录；P 非空才拼，P 空则明确放空串，`8362be` 存元素 | `D=0`，前项后 `F=∅`，P 非空使本元素非空 |
| 4／`+0xb90` | `P + dosbox.conf` | 同上，`83635a` 存元素 | `D=0`，前项后 `F=∅`，P 非空 |
| 5／`+0xbb0` | `C:\DOSBox-X\dosbox-x.conf` | 复用 Sroot，根非空才拼，`8363f7` 存元素 | `D=0`，前项后 `F=∅`，Sroot 非空；固定正常字符串满足后者 |
| 6／`+0xbd0` | `Uroot + dosbox-x.conf` | 复用最早 Shell32 根，根非空才拼，`836498` 存元素 | `D=0`，前项后 `F=∅`，Uroot 非空 |
| 7／`+0xbf0` | `Uroot + dosbox.conf` | 同上，`83653e` 存元素 | `D=0`，前项后 `F=∅`，Uroot 非空 |
| 8／`+0xc10` | `Uroot + dosbox-x-2026.10.01.conf` | `83659b` 直接复制已重建的 UV；不再执行根非空过滤 | `D=0`，前项后 `F=∅`，UV 字符串非空；不额外加 Uroot 非空守卫 |

八项都在共同 `836612` 调 Parse。各项前 `8365c3` 若 F 非空跳本项，`8365cf` 若该字符串为空也跳本项；其余项仍经过循环但不会解析。这里没有 B5 的独立 stat／mode 守卫，也没有每个默认候选失败后的显式 E 前缀重试。

八项后若 `F=∅` 且 UV 非空，`836670` 调 Write(UV)，**不检查 Write 返回值便在 `83668c` 再 Parse(UV)**；这和 U3“Write 成功才重读”的守卫不同。若 UV 为空则警告，无该写出／重读。F 非空才输出 loaded 信息，并在 option=`config` 所置全局标志为真时，尝试切到 F 最后一项的目录；该后置 chdir 不会倒改八候选所用的 C1。

<a id="raw-anchors"></a>

## 原字节与映射锚点

本树 `roots-anchors.json` 保留 116 点 VA／RVA／文件偏移／原 bytes／解释及来源，`helper-functions.json` 保留定向辅助链和 CHAININFO 片段。以下是足以定位主要分支的审阅入口；`call`／条件跳转目标均由原字节相对位移核定，不能把表数据的线性译码行当新入口。

| 含义 | VA | RVA | 原文件偏移 | 原 bytes／直接目标 |
| --- | --- | --- | --- | --- |
| 命令行 userconf | `0x140831f31` | `0x831f31` | `0x831331` | `c6808b01000001`，置 `+0x18b=1` |
| 命令行 defaultconf | `0x1408321c3` | `0x8321c3` | `0x8315c3` | `c6807d01000001`，置 `+0x17d=1` |
| 正常继续门 | `0x1408347e7` | `0x8347e7` | `0x833be7` | `754d` → `0x140834836` |
| 最早 UV 解析 | `0x140834aa6` | `0x834aa6` | `0x833ea6` | `e8258d2500` → `0x140a8d7d0` |
| 最早 F 非空边 | `0x140834abe` | `0x834abe` | `0x833ebe` | `7537` → `0x140834af7` |
| 最早 UV 为空边 | `0x140834ad0` | `0x834ad0` | `0x833ed0` | `7425` → `0x140834af7` |
| 最早写出 | `0x140834af0` | `0x834af0` | `0x833ef0` | `e8bb6c2500` → `0x140a8b7b0` |
| 最早清文本 | `0x140834afe` | `0x834afe` | `0x833efe` | `e8bd9bfeff` → `0x14081e6c0` |
| D 跳工作目录预解析 | `0x140834b21` | `0x834b21` | `0x833f21` | `0f859d050000` → `0x1408350c4` |
| 预解析 userconf | `0x140834b47` | `0x834b47` | `0x833f47` | `e8848c2500` → Parse |
| 预解析显式项 | `0x140834c10` | `0x834c10` | `0x834010` | `e8bb8b2500` → Parse |
| 预解析 cwd 两项 | `0x140834c92`／`0x140834cc3` | `0x834c92`／`0x834cc3` | `0x834092`／`0x8340c3` | `e8398b2500`／`e8088b2500` → Parse |
| 预解析程序两项 | `0x140834db9`／`0x140834e19` | `0x834db9`／`0x834e19` | `0x8341b9`／`0x834219` | `e8128a2500`／`e8b2892500` → Parse |
| 预解析用户三项 | `0x140834f12`／`0x140834fd7`／`0x140835096` | `0x834f12`／`0x834fd7`／`0x835096` | `0x834312`／`0x8343d7`／`0x834496` | `e8b9882500`／`e8f4872500`／`e835872500` → Parse |
| 打开登记接口分流 | `0x140a8d8aa` | `0xa8d8aa` | `0xa8ccaa` | `0f84a0000000` → `0x140a8d950`，输入流状态通过边 |
| 打开失败／正常结束返回 | `0x140a8d949`／`0x140a8e229` | `0xa8d949`／`0xa8e229` | `0xa8cd49`／`0xa8d629` | `32c0`／`b001`，AL=0／1 |
| 行处理前登记推进 | `0x140a8d9a2` | `0xa8d9a2` | `0xa8cda2` | `4883460820`，F.end += 0x20；扩容边 `a8d9b4→a90f00` |
| 工作目录消费后清文本／表 | `0x140835274`／`0x140835284` | `0x835274`／`0x835284` | `0x834674`／`0x834684` | `e84794feff`／`e8f72bb5ff` |
| 延后用户条件 | `0x140835d95` | `0x835d95` | `0x835195` | `80b88b01000000`，接 `jne 835da6`；Q=0 边 `835da0→836011` |
| 延后用户解析 | `0x140835df0` | `0x835df0` | `0x8351f0` | `e8db792500` → Parse |
| 延后失败写出／成功后重读 | `0x140835f54`／`0x140835fd7` | `0x835f54`／`0x835fd7` | `0x835354`／`0x8353d7` | `e857582500`／`e8f4772500` |
| 非 Uflag 的失败路径清理 | `0x140835fea` | `0x835fea` | `0x8353ea` | `7515` → `0x140836001`，Uflag 真时跳清理 |
| 最终显式原名／前缀 | `0x1408360ac`／`0x1408360e4` | `0x8360ac`／`0x8360e4` | `0x8354ac`／`0x8354e4` | `e81f772500`／`e8e7762500` → Parse |
| 最终单项 AL 成功跳重试 | `0x1408360b3` | `0x8360b3` | `0x8354b3` | `0f85e9000000` → `0x1408361a2` |
| 最终 D 跳默认块 | `0x140836214` | `0x836214` | `0x835614` | `0f85a7190000` → `0x140837bc1` |
| 此刻取 C1 | `0x140836222` | `0x836222` | `0x835622` | `e8890e2200` → `0x140a570b0` |
| 八候选 F 门／空串门 | `0x1408365c3`／`0x1408365cf` | `0x8365c3`／`0x8365cf` | `0x8359c3`／`0x8359cf` | `7552`／`7546` → `0x140836617` |
| 八候选共同解析 | `0x140836612` | `0x836612` | `0x835a12` | `e8b9712500` → Parse |
| 最终生成／不查写返回即重读 | `0x140836670`／`0x14083668c` | `0x836670`／`0x83668c` | `0x835a70`／`0x835a8c` | `e83b512500`／`e83f712500` |
| Shell32 第一／第二常量 | `0x140a56bb6`／`0x140a56be4` | `0xa56bb6`／`0xa56be4` | `0xa55fb6`／`0xa55fe4` | `41b81c000000`／`41b81a000000` |
| Shell32 两次 IAT 调用 | `0x140a56bbe`／`0x140a56bec` | `0xa56bbe`／`0xa56bec` | `0xa55fbe`／`0xa55fec` | `ff1554624400`／`ff1526624400`，均指 `0x140e9ce18` |
| windir 指针门／选择 | `0x140a56c0f`／`0x140a56c24` | `0xa56c0f`／`0xa56c24` | `0xa5600f`／`0xa56024` | `4885c0`／`480f45d0` |
| 程序映像 API | `0x14081e85a` | `0x81e85a` | `0x81dc5a` | `ff1560de6700`，IAT `0x140e9c6c0`：GetModuleFileNameW |
| cwd 点路径 API | `0x140dbc4d0` | `0xdbc4d0` | `0xdbb8d0` | `ff15ea050e00`，IAT `0x140e9cac0`：GetFullPathNameW |
| 实际目录改变 API | `0x140ddabb5` | `0xddabb5` | `0xdd9fb5` | `ff15351f0c00`，IAT `0x140e9caf0`：SetCurrentDirectoryW |

表中的 Parse 简写只用于已在前文绑定的调用接口，完整绝对目标在机器可读证据中逐点保留。中间 chdir 的 ANSI 包装另经 CRT 转换到宽字符路径，不以 API 名称猜实际路径内容。

<a id="verification-and-limits"></a>

## 验证、失败与适用边界

使用已有 `reverse-engineering`／`radare2` 技能进行 triage→static→synthesis；技能引用的 `precedent-reverse.md`、`tool-index.md` 在指定位置缺失，已记录，不 bootstrap。既有 692 导入的 `E-triage-imports` 在函数深挖前读取；未启动 REA 目标，也未重做已经明确不满足 Ghidra／JDK 版本门的安装诊断。固定映像 SHA 在读入时断言，未复制原映像。

本机 r2／rabin2 均为 6.2.6、commit `06a7c9d35468676cc3fe6ea299885cf53aa8ad9b`。Capstone **模块 5.0.7、distribution 5.0.9、native API `(5,0,1280)`** 分字段记录。辅助函数按原 PE unwind／CHAININFO 展开；无 unwind 的已知入口只取首 ret／jmp 前最多 32 条，不猜完整函数边界。

原字节核验后，用 r2 对 11 个连续小区间独立反汇编，**282 条**地址／bytes 与 Capstone 缓存一致，返回 0；包含前置 D／Uflag、预解析 cwd 回退、延后用户条件、最终显式、最终 D、候选构造尾与循环、最终写出重读以及目录 API 守卫。r2 保留警告 `HINT: Relocs not applied, some references may not resolve: use -e bin.relocs.apply=true`，本次没有据此声称全部外部引用均已解析。116 点逐原 bytes／节偏移另核；分支目标按直接相对指令核，IAT 名称与已缓存完整导入表交叉。

自有工具原失败保持：首次完整缓存审计遇旧行无 `rva` 字段而 KeyError，修为从 VA 推算并仅对已有字段断言；首次辅助函数提取对无 unwind 叶入口断言拒绝，改用有界叶入口规则及 CHAININFO 展开后完成。既有检查点里 windir“空值回退”的旧解释没有覆盖改写，正文明确收紧为 null 指针条件。上述修正没有改目标、旧 JSON、原会话或原图。

本机证据包括 `audit_roots.py`、`extract_helpers.py`、`verify_anchors.py`、`input-audit.json`、`helper-functions.json`、`roots-anchors.json` 及 r2 stdout／stderr；脚本仅向自己的证据目录写派生材料，缓存均按绝对路径读取。可复现入口为 `python .local-analysis/config-roots/verify_anchors.py`；需要重建辅助材料时先运行本目录 `extract_helpers.py`。新增接口核验 `verify_parser_interface.py`／`parser-interface-audit.json` 仅核打开／登记／返回连续范围的 **82 行**原 bytes 和映射；对应 `function-parse-config.json` 为136037字节／SHA `ed740562f085d7e54a1c2f2e30fdbaedea88589399018a506035976b6e945afe`，不把 handler／setter 算作本题研究。这些忽略证据不随 clone 分发，本文已经展开全部来源与守卫，不要求远端读者只凭本机路径理解结论。

提交前另按本文表格逐点复核 **48 组 VA／RVA／文件偏移／bytes** 均一致，见 `verify_report.py`／`delivery-validation.json`。`python tools/check_exploration_docs.py` 实际返回 **1**：154 份 Markdown／1091 本地链接／41 开放事项／116 来源细节／138 索引报告，唯一错误是本文尚未在完整资料索引中恰好出现一次；除此之外没有报告其它文档错误。索引属于协调独占写入边界，已用状态消息 `msg_d72295e5d8b5` 交协调在集成时入链并复验，不能把本检查写成通过。`git diff --check` 返回 0；暂存后的 diff 同样另核。这里只新增研究文档，没有产品或 GUI 改动，不重复 Qt 构建、CTest 或现场。

**仍不能从本文推出的事实：**

1. 隔离 `USERPROFILE/APPDATA/LOCALAPPDATA` 只是子进程环境变更。固定调用确实走 Shell32 的 CSIDL API；本次没有读取该次 API 返回值、用户令牌／系统目录注册状态，不能保证它跟随环境变量重定向，也不能保证一定仍返回真实用户 U 路径。windir 仅是两个 API 失败／空结果后的后备环境来源。
2. 第八迟后版本配置与 U 同 SHA、文件时间接近启动，只证明观察时字节／时间；不能补造创建者、最早读写、覆盖次序或瞬时 IO。本文给出可达路径，不宣布历史每条分支实际执行，也不因日志只报一个显式文件推全部其它来源从未访问。
3. F、AL、清文本分别控制不同边；后续[parser／setter阶段](legacy-dosbox-configuration.md#fixed-config-parser-setter)已核未直接恢复Property默认、有效／无效写值及同对象Line追加，[消费者阶段](legacy-dosbox-configuration.md#autoexec-initial-consumer)进一步核初始化取样、自有复制与本地开关门。后续[普通启动条件顺序](legacy-dosbox-configuration.md#autoexec-main-conditional-order)及[聚合登记](legacy-dosbox-configuration.md#autoexec-generated-vfile-data)已有模型内连接和数据借用结论。组合这些结论仍须逐路径判断，特殊输入／回调、完整生命周期和DOS实际执行仍缺；[打开对象](legacy-dosbox-configuration.md#autoexec-open-object-data)已核缓存数据／长度与局部读定位，不能用“清文本”替代相应证明。
4. 此固定 SHA 的 Windows 正常启动线及列明特殊支路不能外推其它 DOSBox 版本、Unix 根目录或全部异常路径。失败 API、过长字符串、非 ASCII 转换及用户选择的实际结果仍需独立运行证据；静态表保留这些守卫，不宣称已现场验证。
5. PT 的 DFT 载入与历史只读挂载失败属于其它协作子题；本报告不作其结论。EX-003、EX-005 和原 Task 均不因本子题静态完成而删除或整体结算。

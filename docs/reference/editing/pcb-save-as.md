# 自由走线编辑与受限另存为

本文说明 dev 源码。main 已开放既有自由走线的编辑及另存，未开放新增入口；[已发布只读包](../../releases/v0.11.0-alpha.md)没有另存功能。

主窗只允许另存到新文件。无新增段时用默认写出器；有新增段时先检查[受限新增策略](track-placement-ui.md#restricted-product-candidate)，再调用[显式写出路径](track-explicit-output.md)。两条路径都不能覆盖已有文件。

## 用户操作

- 在主画布选择可见自由走线，从移动菜单输入整数 mil 位移，或通过删除菜单／画布 Delete 删除。
- 画布 Ctrl+Z／Ctrl+Y 或编辑菜单撤销／重做；文本框保留自己的编辑行为，元件内部走线及其他图元继续只读。
- 使用“文件 → 另存为新 PCB（保留原件）”或 Ctrl+Shift+S，选择一个尚不存在的 `.pcb` 文件。
- 成功后信息面板显示目标路径、大小及实际写出内容的 SHA-256。工作副本与最近另存内容一致时不显示未保存提示；撤销离开保存点重新变为已修改，重做回保存点恢复干净。
<a id="explore-ex-042"></a>

- 原输入路径与摘要继续作为来源显示。另存为不会重新载入文件或清空历史；后续再另存须选择其他新文件名。Ctrl+S 覆盖保存仍未开放。

[探索 EX-042](../../exploration-backlog.md#ex-042)。
- 保存取消、路径错误、已有目标、临时文件发布失败，均保留当前文档、修改标志和撤销重做。关闭有未另存更改的文档时仍提供放弃／取消，默认取消，可取消后先另存为。

外部 NET 仍独立载入，不会被写入 PCB。原本存在的板内 NETDEF 则逐字保留。原件只读不等于“可以把它当作默认覆盖目标”；即使源路径已被其他程序删除，本程序仍拒绝另存到原路径。

## 写出方式与限制

`BoardDocument::sourceBytes`保留载入时的原始字节，并在文档副本间共享。默认 `LegacyPcbWriter::prepare`／`saveAs` 先重新解析原字节并核对来源摘要和结构，再按 `Track::source.line`及对应载入身份识别原记录，拒绝新增、重复、重排或伪造来源、身份的走线。

<a id="explore-ex-043"></a>

默认路径仅接受已有自由走线的整体整数平移或删除。宽度、图层、第七附加字段、元件内部走线、焊盘、过孔、圆弧、填充、文字、元件与内嵌网表的修改全部拒绝。删除仅移除对应的FT标签行和数值行；移动仅替换数值行的四个坐标词，保留分隔符、换行和其他字段。其余字节原样复制，包括空白、混合换行、非ASCII原字节、隐藏元件标签、未解释附加信息和尾部DOS EOF；不会从近似显示模型重新生成它们。

[探索 EX-043](../../exploration-backlog.md#ex-043)。

输出在写盘前重新解析，逐项与当前工作几何及网表比较；只有一致才允许创建临时文件。坐标继续限制在±1000000 mil整数范围。原读取器未支持的记录依然在载入阶段拒绝，不能通过另存为静默丢弃。

文件在目标同目录的独立临时文件中完整写入并flush，再使用`QTemporaryFile::rename`发布；Qt 6.12该API只有原子改名路径，不采用普通QFile可能存在的复制回退，且拒绝覆盖已有目标。发布失败由临时文件析构清理。目标存在检查用于提前反馈，最终不覆盖保证来自不替换的改名操作；这不等于已验证断电恢复、网络文件系统或所有存储设备的持久性。

目标文件名拒绝冒号，避免NTFS备用数据流；常规Windows设备名也在创建临时文件前拒绝。原路径、已有普通文件或链接不作为写出目标。保存不重新读取或改写原输入，外部程序对原件的变更也不会混入当前已冻结的工作副本。

## 编辑与后台状态

沿用基础编辑候选的不可变工作文档、单走线历史、修订、选择／测量失效及外部NET重映射。编辑后立即清空旧铜层结论；后台NET／铜回调继续按原代次／身份规则拒绝旧结果。另存本身不改变工作几何、文档身份或修订，只设置历史保存点；新编辑截断重做分支时，位于被截断分支的保存点随之失效。

<a id="explore-ex-030"></a>

文件框运行嵌套事件循环。选择路径前后核对文档、来源、修订、载入代次及保存代次；即使没有编辑，期间成功另存也会使旧选择失效。旧框不得创建目标或覆盖较新的保存记录。后台 PCB 载入期间禁用另存入口。见[主窗重入与保存点回归](mainwindow-load-lifecycle.md#reentrant-publication)。

同样的约束用于打开 PCB：选框返回时若另一请求已接管、工作修订已变化或已成功另存，不再按旧选择发起读取。见[打开框与发布阶段回归](mainwindow-load-lifecycle.md#file-command-publication)。

[探索 EX-030](../../exploration-backlog.md#ex-030)。

<a id="windows-native-save-dispatch"></a>

### Windows 原生另存的事件分派限制

待验证的是**选框仍打开时文档已变化**的处理，不是普通另存是否存在。受控关板、换板和菜单核验没有进入原生选框，不能代替这一项。

产品 `MainWindow::saveAsDialog` 使用静态 `QFileDialog::getSaveFileName`。Qt 6.12.0 的[该接口文档与实现](https://github.com/qt/qtbase/blob/v6.12.0/src/widgets/dialogs/qfiledialog.cpp#L2439-L2466)明确说明：在 Windows 原生框的阻塞模态循环中不派发 `QTimer`。Windows 平台助手的 [exec](https://github.com/qt/qtbase/blob/v6.12.0/src/plugins/platforms/windows/qwindowsdialoghelpers.cpp#L310-L318) 调用原生对象，[doExec](https://github.com/qt/qtbase/blob/v6.12.0/src/plugins/platforms/windows/qwindowsdialoghelpers.cpp#L902-L916) 等待 `IFileDialog::Show` 返回后再派发接受或拒绝。这个结论仅针对该静态原生路径；不意味着所有 Windows 通知或所有 Qt 回调都被禁止。

`MainWindowReentryTests` 故意使用 Qt 文件框，以 `QTimer` 在选择过程中调用同步／异步换板和另存，并用另一个定时器限制等待。直接去掉 `AA_DontUseNativeDialogs` 会同时失去有保证的触发方式和超时收尾，且原生框没有这些 Qt 子控件。不能据此试跑或把定时器未触发判为产品通过。

原生验收前须另证用户设置和最近文件记录隔离、独立于 Qt 同线程定时器的有界收尾，以及在原生框仍可见且归属测试主窗期间可观测的回调。先用独立空白场景区分选框前、框内和返回后时序，再考虑合成 A／B 的替换；不得用工作线程直接调用 GUI。进程私有 HKCU 的 Qt 文件框验证不证明已隔离 Windows Shell 的所有副作用。此处只核了上游源码和本地调用点，未启动原生框。

**触发候选与收尾要分开。** 独立空白校准器可评估本 GUI 线程的 Win32 [SetTimer 回调](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-settimer)，但必须实际观察到原生框内分派，不能把建立计时器当作触发成功。[WM_TIMER 优先级低](https://learn.microsoft.com/en-us/windows/win32/winmsg/wm-timer)，且 [KillTimer 不清除已入队的消息](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-killtimer)。回调必须核对本次代次、仍在调用内、框归属与截止，只消费一次；返回后迟到不得执行，不能以同一个计时器承诺有界退出。独立创建者仍须有不依赖该 GUI 循环的截止与环境回收保障。

另一个边界是 [IFileDialog::Close](https://learn.microsoft.com/en-us/windows/win32/api/shobjidl_core/nf-shobjidl_core-ifiledialog-close)：持有该接口的自建 COM 试验可在回调中取消，但[产品](../../../src/ui/MainWindow.cpp)调用静态 Qt 接口，只得到返回路径，不持有此对象。取消返回空路径会直接退出，**没有运行非空路径后的代次检查**。即使将来空白框能正常取消，仍须单独验证换板后接受隔离新路径、拒写提示、输出不存在及新板状态。以上均为接口分析，未做原生框实测。

<a id="windows-native-save-history"></a>

### 原生文件框与用户历史的隔离条件

Qt 6.12.0 的 [QWindowsNativeFileDialogBase::setMode](https://github.com/qt/qtbase/blob/v6.12.0/src/plugins/platforms/windows/qwindowsdialoghelpers.cpp#L919-L954) 组装标志并调用 `IFileDialog::SetOptions`。这里的 `DontConfirmOverwrite` 只影响覆盖提示，未设置 [FOS_DONTADDTORECENT](https://learn.microsoft.com/en-us/windows/win32/api/shobjidl_core/ne-shobjidl_core-_fileopendialogoptions)。微软说明，在某些情形下，Shell 会代通用文件框调用 [SHAddToRecentDocs](https://learn.microsoft.com/en-us/windows/win32/api/shlobj_core/nf-shlobj_core-shaddtorecentdocs)，可能更新最近项目，包括用户 Recent 文件夹中的快捷方式。此外，最近目录、框的位置及大小等[持久状态](https://learn.microsoft.com/en-us/windows/win32/api/shobjidl_core/nf-shobjidl_core-ifiledialog-setclientguid)通常与可执行文件名相关。更换程序名或 Client GUID 不等于禁用持久化。

[RegOverridePredefKey](https://learn.microsoft.com/en-us/windows/win32/api/winreg/nf-winreg-regoverridepredefkey) 只影响调用进程。[Qt 测试的私有 HKCU](mainwindow-load-lifecycle.md#reentry-private-settings)不保证 Shell 的跨进程行为或最近项目文件也被重定向。即使产品最终因代次变化拒绝落盘，文件框仍可能已经接受了路径。以上是源码和接口约束，不是对本机用户历史发生变化的实测。

复核时 PATH 和 System32 均未找到 `WindowsSandbox.exe` 或 `wsb.exe`，也未取得其它一次性用户配置环境的证明。未启用系统功能、创建账号、修改用户历史或发起原生试跑。应先在可丢弃的独立 Windows 环境核对合成路径、Shell 历史和超时收尾，再验框内换板；不能以临时工作目录或事后删除用户历史代替隔离。

## 验证边界

`tests/WritingTests.cpp`覆盖原字节往返、移动与删除后的精确内容、来源及范围伪造、未支持图元修改、保存点分支、原路径／已有目标／NTFS路径拒绝、保存取消、保存失败保留历史，以及真实Qt移动框／文件框／重开流程。300字符目标名用于确定性触发临时文件已写入后的发布失败，并检查临时文件已清理；文件框期间编辑用例核对修订变化不会写出。

产品Debug／Release的全部CTest均为 **12/12组通过**，每配置QtTest310项（含初始化/清理），其中WritingTests **40项**、EditingTests23项。最后完整CTest区间约Release4.70秒、Debug19.61秒，以本机原日志为准；两组Python格式研究测试是CTest独立组，不和历史控制工具全集混算。GUI核验使用Qt Windows平台及链接同一产品UI的独立`pt-writing-tests`驱动，操作真实MainWindow、移动框、Qt文件框和命令；五业务函数（含初始化/清理共7项）一次通过、原进程退出0，四图由指定Pi `deng/gpt-6.1-sol high`实际读取。详见[独立核验报告](../../history/editing/pcb-save-as-verification.md)。该方式不等于直接操作发行EXE，也不证明Windows原生文件框、原AUTOTRAX重开或全部历史格式兼容。

以上为初期移动、删除及保存点测试。新增段的[正式入口双重重开](../../verification/product/track-placement-live-verification.md#restricted-product-live-result)和[显式写出](mainwindow-created-save.md)分别取证，不外推到其他布局或生产输出。完整 NET／铜竞争、900000 mil 极端现场、系统会话结束及原字形运行时边界保留原报告结论。

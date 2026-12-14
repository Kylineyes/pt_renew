// EX-030 P2：同一 A.PCB 上校准业务重入与退场的两个产品放弃框。
#include <QApplication>
#include <qt_windows.h>
#include "CommitFixture.h"
#include "ui/BoardCanvas.h"
#include "ui/MainWindow.h"

#include <QAccessible>
#include <QFutureWatcher>
#include <QInputMethodEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QTimer>
#include <QWindow>
#include <QtTest/QTest>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#include <optional>
#include <thread>

namespace {
constexpr int SampleMs = 40;
constexpr int SettleMs = 3'500;
constexpr int RetainMs = 2'600;
constexpr int HiddenMs = 4'100;
constexpr int SampleHoldMs = 12'000;
constexpr int SoftMs = 45'000;
constexpr int HardMs = 50'000;
const pt::PrimitiveId Target{pt::PrimitiveKind::Track, 1};
enum class Phase { Business, Retained, Exit, Closed, End };
constexpr std::array PhaseNames{"business", "retained", "exit", "closed", "end"};

qint64 ticks() {
    LARGE_INTEGER qpc{};
    return QueryPerformanceCounter(&qpc) ? qpc.QuadPart : 0;
}
qint64 ms() { return ticks() / 10000; }
HWND handle(const QWidget* w) { return w ? reinterpret_cast<HWND>(w->internalWinId()) : nullptr; }
QString id(HWND h) { return QString::number(quintptr(h)); }
bool sameThread(HWND h) {
    DWORD pid = 0;
    return h && GetWindowThreadProcessId(h, &pid) == GetCurrentThreadId() && pid == GetCurrentProcessId();
}

QJsonArray tracks(const pt::BoardDocument& doc) {
    QJsonArray rows;
    for (const auto& t : doc.tracks)
        rows.append(QJsonArray{t.start.x(), t.start.y(), t.end.x(), t.end.y(), t.width, t.layer,
            t.extra.value_or(-1), qint64(t.source.line), qint64(t.source.component), t.source.byteOffset,
            qint64(t.identity.value)});
    return rows;
}

// 只约束本进程；Qt 失去响应时不触碰外部窗口或进程。
class Deadline {
public:
    Deadline() : worker([this] {
        std::unique_lock<std::mutex> lock(mutex);
        if (!wake.wait_for(lock, std::chrono::milliseconds(HardMs), [this] { return done; })) std::_Exit(45);
    }) {}
    ~Deadline() {
        { std::lock_guard<std::mutex> lock(mutex); done = true; }
        wake.notify_one();
        worker.join();
    }
private:
    std::mutex mutex;
    std::condition_variable wake;
    bool done = false;
    std::thread worker;
};

struct Prompt {
    QPointer<QMessageBox> box;
    QPointer<QPushButton> discard, cancel;
    HWND hwnd = nullptr;
    int life = 0, shifts = 0, pressed = 0, released = 0, clicked = 0, finished = 0, destroyed = 0;
    qint64 readyAt = 0;
    bool shown = false, driven = false;
    QString choice, title;
};

class Probe final : public QObject {
public:
    Probe(pt::MainWindow& w, QFile& log, bool dry, bool sampleOnly, QByteArray testCase)
        : w(w), log(log), dry(dry), sampleOnly(sampleOnly), testCase(std::move(testCase)) {}

    bool initialize() {
        canvas = w.findChild<pt::BoardCanvas*>("boardCanvas");
        if (!canvas) return false;
        connect(qApp, &QApplication::focusChanged, this, [this](QWidget* old, QWidget* next) {
            auto& p = prompt();
            if (finishing || sampleCancelling || !error.isEmpty() || !p.readyAt || p.finished || p.released || !p.box) return;
            if (!sampleOnly && !p.shifts && !p.pressed && old == p.cancel && next == p.discard && modalState(p)) {
                ++p.shifts;
                record("button-focus");
            } else if (old != next) fail("放弃框就绪后焦点发生非预期变化");
        });
        connect(&w, &pt::MainWindow::commandInvoked, this, [this](const QString&) { fail("出现非计划产品命令"); });
        connect(&w, &pt::MainWindow::boardLoadFinished, this, [this](bool) { fail("出现非计划异步读取"); });
        qApp->installEventFilter(this);
        w.show();
        main = handle(&w);
        if (!main || !error.isEmpty() || !w.inspectFile(path)) { fail("未能载入唯一 A.PCB"); record("failed"); return false; }
        const auto& edit = w.editSession();
        original = edit.original();
        before = edit.document();
        if (!original || !before || edit.revision() != 2 || edit.dirty() || edit.canUndo() || edit.canRedo() ||
            before->filePath != path || original->sha256.toLatin1() != Sha || !canvas->focusPrimitive(Target) ||
            !w.moveSelectedTrack({20, 15})) {
            fail("未能用产品位移准备 A 的工作副本"); record("failed"); return false;
        }
        working = edit.document();
        if (!working || working == before || working == original || !movedOnce(*before, *working)) {
            fail("位移预置结果不符"); record("failed"); return false;
        }
        geometry = tracks(*working);
        if (!boardState() || !fixture()) { fail("修订 3 起点不符"); record("failed"); return false; }
        record("prepared");
        transitionAt = ms();
        sample.setTimerType(Qt::PreciseTimer);
        connect(&sample, &QTimer::timeout, this, [this] { tick(); });
        sample.start(SampleMs);
        soft.setSingleShot(true);
        soft.setTimerType(Qt::PreciseTimer);
        connect(&soft, &QTimer::timeout, this, [this] { fail("等待放弃验证超时"); stop(false, "timeout"); });
        soft.start(SoftMs);
        return true;
    }

private:
    Prompt& prompt() { return prompts[sampleOnly || phase < Phase::Exit ? 0 : 1]; }
    void fail(const QString& why) { if (error.isEmpty()) error = why; }
    bool pending() const { return !w.findChildren<QFutureWatcherBase*>().isEmpty(); }
    bool boardState() const {
        const auto& s = w.editSession();
        return working && s.document() == working && s.original() == original && canvas->document() == working.get() &&
            tracks(*s.document()) == geometry && s.revision() == 3 && s.dirty() && s.canUndo() && !s.canRedo() &&
            !canvas->selection() && !pending();
    }
    bool mainLive() const { return handle(&w) == main && (dry || sameThread(main)); }
    bool mainGone() const {
        return dry ? !w.windowHandle() || !w.windowHandle()->handle() : !IsWindow(main);
    }
    bool gone(const Prompt& p) const {
        return p.life && p.hwnd && p.destroyed == 1 && !p.box && !p.discard && !p.cancel && (dry || !IsWindow(p.hwnd));
    }
    bool knownWindows(const Prompt* p = nullptr) const {
        if (QApplication::activePopupWidget()) return false;
        for (auto* top : QApplication::topLevelWidgets())
            if (top->isVisible() && top != &w && (!p || top != p->box)) return false;
        if (dry) return true;
        struct Allowed { HWND main, other; bool unexpected = false; } allowed{main, p ? p->hwnd : nullptr};
        // 回调只枚举本 GUI 线程。正常关闭后也允许无线程窗口。
        EnumThreadWindows(GetCurrentThreadId(), [](HWND hwnd, LPARAM data) -> BOOL {
            auto& a = *reinterpret_cast<Allowed*>(data);
            a.unexpected = IsWindowVisible(hwnd) && hwnd != a.main && hwnd != a.other;
            return !a.unexpected;
        }, reinterpret_cast<LPARAM>(&allowed));
        return !allowed.unexpected;
    }
    bool mainState() const {
        return mainLive() && w.isVisible() && w.isActiveWindow() && QApplication::focusWidget() == canvas &&
            !QApplication::activeModalWidget() && knownWindows() &&
            (dry || (IsWindowVisible(main) && IsWindowEnabled(main) && !GetWindow(main, GW_OWNER) &&
                GetForegroundWindow() == main && GetFocus() == main));
    }
    bool modalState(const Prompt& p) const {
        return boardState() && mainLive() && w.isVisible() && p.box && p.box->parentWidget() == &w && p.box->isVisible() &&
            p.box->isModal() && QApplication::activeModalWidget() == p.box && p.hwnd && p.hwnd == handle(p.box) &&
            p.discard && p.cancel && p.box->defaultButton() == p.cancel && p.box->escapeButton() == p.cancel &&
            p.discard->isVisible() && p.discard->isEnabled() && p.cancel->isVisible() && p.cancel->isEnabled() &&
            knownWindows(&p) && (dry || (sameThread(p.hwnd) && IsWindowVisible(p.hwnd) && IsWindowEnabled(p.hwnd) &&
                IsWindowVisible(main) && !IsWindowEnabled(main) && GetWindow(p.hwnd, GW_OWNER) == main &&
                GetForegroundWindow() == p.hwnd && GetFocus() == p.hwnd));
    }
    bool focusAt(const Prompt& p, const QPushButton* b) const {
        return p.box && b && p.box->focusWidget() == b && QApplication::focusWidget() == b;
    }
    bool actionState(const Prompt& p) const {
        return modalState(p) && (p.shifts ? focusAt(p, p.discard) : focusAt(p, p.cancel) && p.cancel->isDefault());
    }
    bool discarded(const Prompt& p) const {
        return p.shown && p.readyAt && p.pressed == 1 && p.released == 1 && p.clicked == 1 && p.finished == 1 &&
            p.choice == "discard" && gone(p);
    }
    bool closedState() const {
        // Qt 6.12 正常关闭可释放原生表面；保留隐藏的产品对象，不重建 HWND。
        const auto current = handle(&w);
        return boardState() && w.isHidden() && !QApplication::activeModalWidget() && knownWindows() &&
            gone(prompts[0]) && discarded(prompts[1]) && (!current || current == main) &&
            (mainGone() || (mainLive() && (dry || !IsWindowVisible(main))));
    }
    static QJsonValue result(std::optional<bool> value) {
        return value.has_value() ? QJsonValue(*value) : QJsonValue(QJsonValue::Null);
    }
    qint64 record(const char* event, bool ready = false) {
        const auto now = ticks();
        if (now <= 0 || now < lastQpc) fail("QPC 不可用或倒退");
        lastQpc = now;
        const auto& p = prompt();
        const auto& s = w.editSession();
        const auto* f = QApplication::focusWidget();
        const char* focus = !f ? "none" : f == p.cancel ? "cancel" : f == p.discard ? "discard" :
            f == canvas ? "canvas" : "none";
        const auto category = [this, &p](HWND hwnd) {
            return !hwnd ? "none" : hwnd == main ? "main" : hwnd == p.hwnd ? "other" : "outside";
        };
        QJsonObject row{{"mode",sampleOnly && !dry ? "sample-discard" : "external-discard"},
            {"platform",QApplication::platformName()},{"selfTest",dry},{"pid",QCoreApplication::applicationPid()},
            {"thread",qint64(GetCurrentThreadId())},{"main",id(main)},{"other",id(p.hwnd)},{"qpc",now},{"ms",now/10000},
            {"phase",PhaseNames[size_t(phase)]},{"event",event},{"ready",ready && error.isEmpty()},
            {"valid",error.isEmpty()},{"error",error},{"focus",focus},{"dirty",s.dirty()},{"undo",s.canUndo()},
            {"redo",s.canRedo()},{"revision",qint64(s.revision())},{"selected",canvas->selection().has_value()},
            {"pending",pending()},{"tracks",s.document() ? tracks(*s.document()) : QJsonArray{}},
            {"gone",gone(p)},{"down",p.discard && p.discard->isDown()},
            {"front",category(dry ? nullptr : GetForegroundWindow())},{"local",category(dry ? nullptr : GetFocus())},
            {"mainVisible",w.isVisible()},{"mainGone",mainGone()},{"mainCurrent",id(handle(&w))},
            {"modal",p.box && QApplication::activeModalWidget() == p.box && p.box->isVisible()},
            {"default",p.box && p.cancel && p.box->defaultButton() == p.cancel ? "cancel" : "none"},
            {"escape",p.box && p.cancel && p.box->escapeButton() == p.cancel ? "cancel" : "none"},
            {"cancelDefault",p.cancel && p.cancel->isDefault()},{"title",p.title},
            {"lifetime",p.life},{"firstOther",id(prompts[0].hwnd)},{"secondOther",id(prompts[1].hwnd)},
            {"pressed",p.pressed},{"released",p.released},{"clicked",p.clicked},{"finished",p.finished},
            {"destroyed",p.destroyed},{"buttonFocus",p.shifts != 0},{"choice",p.choice},
            {"innerResult",result(innerResult)},{"outerResult",result(outerResult)},{"closeResult",result(closeResult)},
            {"innerCalls",innerCalls},{"outerCalls",outerCalls},{"closeCalls",closeCalls},
            {"sameOriginal",original && s.original() == original},{"sameWorking",working && s.document() == working}};
        const auto line = QJsonDocument(row).toJson(QJsonDocument::Compact) + '\n';
        if (log.write(line) != line.size() || !log.flush()) fail("无法写入或刷新 Qt 记录");
        return now / 10000;
    }

    void bind(QMessageBox* box, Prompt& p) {
        if (p.life || p.box || box->parentWidget() != &w || box->objectName() != "discardChangesDialog" ||
            !box->windowTitle().contains(QStringLiteral("放弃工作副本更改？")) || box->icon() != QMessageBox::Warning ||
            box->buttons().size() != 2) { fail("不是本次产品放弃框，或出现额外窗口"); return; }
        p.box = box;
        p.life = ++lifetimes;
        p.title = box->windowTitle();
        for (auto* b : box->buttons()) {
            auto* button = qobject_cast<QPushButton*>(b);
            if (button && box->buttonRole(b) == QMessageBox::DestructiveRole && b->text() == "放弃更改") p.discard = button;
            if (button && box->buttonRole(b) == QMessageBox::RejectRole && b->text() == "取消") p.cancel = button;
        }
        if (!p.discard || !p.cancel || box->defaultButton() != p.cancel || box->escapeButton() != p.cancel) {
            fail("原框按钮、默认按钮或 Esc 绑定不符"); return;
        }
        connect(p.cancel, &QPushButton::pressed, this, [this, &p] {
            p.cancel->blockSignals(true);
            fail("不允许外部按下取消按钮"); record("unexpected-cancel");
        });
        connect(p.discard, &QPushButton::pressed, this, [this, &p] {
            ++p.pressed;
            if (!error.isEmpty() || sampleOnly || !p.readyAt || p.pressed != 1 || !actionState(p) || !p.discard->isDown()) {
                p.discard->blockSignals(true);
                fail("放弃按钮按下的阶段、原框或焦点不符");
            }
            record("pressed");
            if (!error.isEmpty()) p.discard->blockSignals(true);
        });
        connect(p.discard, &QPushButton::released, this, [this, &p] {
            ++p.released;
            if (!error.isEmpty() || p.pressed != 1 || p.released != 1 || !actionState(p) || p.discard->isDown()) {
                p.discard->blockSignals(true);
                fail("放弃按钮释放的次序、原框或焦点不符");
            }
            record("released");
            if (!error.isEmpty()) p.discard->blockSignals(true);
        });
        connect(p.discard, &QPushButton::clicked, this, [this, &p] {
            if (++p.clicked != 1 || p.pressed != 1 || p.released != 1 || p.destroyed || !boardState())
                fail("放弃按钮点击的次序或板图状态不符");
            record("clicked");
        });
        connect(box, &QDialog::finished, this, [this, &p](int code) {
            const auto* clicked = p.box->clickedButton();
            p.choice = !clicked ? "none" : clicked == p.discard ? "discard" : clicked == p.cancel ? "cancel" : "other";
            ++p.finished;
            if (!finishing && (p.finished != 1 || !boardState() || (sampleOnly ?
                !sampleCancelling || code != QDialog::Rejected || p.choice == "discard" || p.pressed || p.released || p.clicked :
                p.pressed != 1 || p.released != 1 || p.choice != "discard"))) fail("原框结束结果不符");
            record("finished");
        });
        connect(box, &QObject::destroyed, this, [this, &p] {
            p.box.clear(); p.discard.clear(); p.cancel.clear();
            if (++p.destroyed != 1 || (!finishing && (p.finished != 1 || !boardState()))) fail("原框销毁次序不符");
            record("destroyed");
        });
    }

    bool eventFilter(QObject* receiver, QEvent* event) override {
        switch (event->type()) {
        case QEvent::MouseMove:
            if (!static_cast<QMouseEvent*>(event)->buttons()) break;
            [[fallthrough]];
        case QEvent::KeyPress: case QEvent::KeyRelease: case QEvent::Shortcut:
        case QEvent::MouseButtonPress: case QEvent::MouseButtonRelease: case QEvent::MouseButtonDblClick:
        case QEvent::TouchBegin: case QEvent::TabletPress: case QEvent::Wheel: case QEvent::Drop:
        case QEvent::DragEnter: case QEvent::ContextMenu: case QEvent::NonClientAreaMouseButtonPress:
        case QEvent::NonClientAreaMouseButtonRelease: case QEvent::NonClientAreaMouseButtonDblClick:
            fail(QStringLiteral("非许可输入事件（%1）").arg(int(event->type()))); return true;
        case QEvent::InputMethod: {
            const auto* input = static_cast<QInputMethodEvent*>(event);
            if (input->preeditString().isEmpty() && input->commitString().isEmpty() && !input->replacementLength()) break;
            fail("不允许输入法改写"); return true;
        }
        case QEvent::Show:
            if (auto* widget = qobject_cast<QWidget*>(receiver); widget && widget != &w && widget->isWindow()) {
                auto* box = qobject_cast<QMessageBox*>(widget);
                if (box && ((phase == Phase::Business && outerInFlight) || (phase == Phase::Exit && closeInFlight)))
                    bind(box, prompt());
                else fail("出现未知顶层窗口");
            }
            break;
        case QEvent::ApplicationStateChange:
            if (!dry && !finishing && ((prompt().readyAt && prompt().box && !prompt().released && !sampleCancelling) ||
                (phase == Phase::Retained && retainedAt)) && QApplication::applicationState() != Qt::ApplicationActive)
                fail("审计阶段失去前台应用");
            break;
        case QEvent::Close: {
            const auto& p = prompt();
            const bool dialogClose = p.box && (receiver == p.box || receiver == p.box->windowHandle());
            // Qt 的 done() 可通过窗口系统路径同步发出 Close；只在授权释放或取样退栈之后放行。
            if (!finishing && dialogClose && !(sampleCancelling || (p.released == 1 && error.isEmpty()))) {
                event->ignore(); fail("计划外的对话框关闭"); return true;
            }
            if (!finishing && (receiver == &w || receiver == w.windowHandle())) {
                // QWidget::close() 可先经过 QWindow，再向 QWidget 转发一次自发 Close。
                if (closeInFlight && !closeEvents && receiver == w.windowHandle() && !windowCloseEvents) ++windowCloseEvents;
                else if (closeInFlight && !closeEvents && receiver == &w) ++closeEvents;
                else { event->ignore(); fail("计划外的主窗关闭"); return true; }
            }
            break;
        }
        case QEvent::Quit:
            if (!finishing) { fail("计划外的退出请求"); return true; }
            break;
        default: break;
        }
        return false;
    }

    void runOuter() {
        if (finishing || !error.isEmpty()) return;
        if (!mainState() || !boardState()) { fail("同步重读前主窗或工作副本变化"); return; }
        ++outerCalls;
        outerInFlight = true;
        transitionAt = ms();
        record("outer-read-start");
        outerResult = w.inspectFile(path);
        outerInFlight = false;
        const auto& p = prompts[0];
        const bool sawChoice = sampleOnly ? p.finished == 1 && p.choice != "discard" && !p.pressed &&
            !p.released && !p.clicked && gone(p) : discarded(p);
        if (*outerResult || innerResult != false || !sawChoice || lifetimes != 1 || !boardState() || !fixture())
            fail("外层重读、原框销毁或工作副本保留结果不符");
        record("outer-read-result");
        if (!error.isEmpty()) return;
        phase = Phase::Retained;
        transitionAt = ms();
        // 离屏插件不保证恢复逻辑活动窗口；可见入口仅观察自然恢复。
        if (dry && QApplication::platformName() == "offscreen") w.activateWindow();
    }
    void runClose() {
        if (finishing || !error.isEmpty()) return;
        if (sampleOnly || !retainedAt || !mainState() || !boardState() || !gone(prompts[0]) || !fixture()) {
            fail("正常退场的前置条件不符"); return;
        }
        phase = Phase::Exit;
        ++closeCalls;
        closeInFlight = true;
        transitionAt = ms();
        record("close-start");
        closeResult = w.close();
        closeInFlight = false;
        if (!*closeResult || closeEvents != 1 || lifetimes != 2 || !closedState() || !fixture()) fail("正常关闭结果不符");
        record("close-result");
        if (error.isEmpty()) phase = Phase::Closed;
    }
    void inspectPrompt(Prompt& p, qint64 now) {
        if (!p.shown) {
            if (p.box && !p.hwnd) p.hwnd = handle(p.box);
            if (p.hwnd && (p.hwnd == main || (phase == Phase::Exit && p.hwnd == prompts[0].hwnd))) {
                fail("对话框复用了主窗或首框句柄"); return;
            }
            if (!p.hwnd || !modalState(p) || !focusAt(p, p.cancel) || !p.cancel->isDefault()) {
                if (now - transitionAt >= SettleMs) fail("原框未自然就绪或未默认聚焦取消");
                return;
            }
            p.shown = true;
            record("shown");
            if (phase == Phase::Business) {
                ++innerCalls;
                record("inner-read-start");
                innerResult = w.inspectFile(path);
                if (*innerResult || lifetimes != 1 || innerCalls != 1 ||
                    !modalState(p) || !focusAt(p, p.cancel) || !p.cancel->isDefault())
                    fail("同一 A 的重入未同步拒绝、原框被替换或出现额外框");
                record("inner-read-result");
            }
            if (!error.isEmpty()) return;
        }
        if (p.released || p.finished) return;
        if (!actionState(p) || p.discard->isDown() != (p.pressed == 1) || (phase == Phase::Exit && !gone(prompts[0]))) {
            fail("原放弃框、默认按钮、焦点或按键状态变化"); return;
        }
        if (!p.pressed && !p.shifts) {
            const auto at = record("ready", true);
            if (!p.readyAt) p.readyAt = at;
            if (sampleOnly && now - p.readyAt >= SampleHoldMs) {
                sampleCancelling = true;
                record("sample-cancel");
                p.box->reject();
            } else if (dry && !sampleOnly && !p.driven) {
                p.driven = true;
                QTimer::singleShot(0, this, [this] { driveSelfTest(); });
            }
        } else record("sample");
    }
    void driveSelfTest() {
        if (!dry || QApplication::platformName() != "offscreen" || !error.isEmpty() || finishing) return;
        auto& p = prompt();
        if (!p.readyAt || !actionState(p)) { fail("离屏自检失去原就绪框"); return; }
        if (testCase == "extra-input" && phase == Phase::Business) { QTest::keyClick(p.box, Qt::Key_Return); return; }
        const bool cancel = (testCase == "cancel-business" && phase == Phase::Business) ||
            (testCase == "cancel-exit" && phase == Phase::Exit);
        if (!cancel && testCase != "no-button-focus") p.discard->setFocus(Qt::OtherFocusReason);
        auto* iface = QAccessible::queryAccessibleInterface(cancel ? p.cancel.data() : p.discard.data());
        auto* act = iface ? iface->actionInterface() : nullptr;
        if (act) act->doAction(QAccessibleActionInterface::pressAction());
        else fail("没有离屏按钮自检接口");
    }
    void stop(bool success, const char* event) {
        finishing = true;
        sample.stop(); soft.stop();
        if (success) phase = Phase::End;
        record(event, success);
        // 失败或超时时只退自己的已识别原框，不作放弃；未知窗口不发送任何动作。
        if (!success && prompt().box && QApplication::activeModalWidget() == prompt().box) prompt().box->reject();
        qApp->exit(success && error.isEmpty() ? 0 : 10);
    }
    void tick() {
        if (finishing) return;
        const auto now = ms();
        if (error.isEmpty() && !boardState()) fail("工作副本、历史或挂起状态变化");
        if (error.isEmpty()) {
            switch (phase) {
            case Phase::Business:
                if (!outerQueued && mainState()) {
                    outerQueued = true;
                    // 不在周期定时器的栈上进入 exec()；内层模态循环仍需重复采样。
                    QTimer::singleShot(0, this, [this] { runOuter(); });
                } else if (outerInFlight) inspectPrompt(prompts[0], now);
                else if (!outerQueued && now - transitionAt >= SettleMs) fail("主窗未自然取得焦点");
                break;
            case Phase::Retained:
                if (!mainState() || !gone(prompts[0])) {
                    if (retainedAt || now - transitionAt >= SettleMs) fail("首框退栈后主窗未恢复或原框残留");
                    break;
                }
                if (!retainedAt) retainedAt = record("verified", true);
                else if (sampleOnly) {
                    if (!fixture()) { fail("取样退出前夹具摘要变化"); break; }
                    stop(true, "end"); return;
                } else if (!closeQueued && now - retainedAt >= RetainMs) {
                    closeQueued = true;
                    QTimer::singleShot(0, this, [this] { runClose(); });
                } else record("verified", true);
                break;
            case Phase::Exit: if (closeInFlight) inspectPrompt(prompts[1], now); break;
            case Phase::Closed:
                if (!closedState()) fail("已关闭的主窗、所有权或原框后验变化");
                else if (!closedAt) closedAt = record("verified", true);
                else if (now - closedAt >= HiddenMs) {
                    if (!fixture()) { fail("退出前夹具摘要变化"); break; }
                    stop(true, "end"); return;
                } else record("verified", true);
                break;
            case Phase::End: break;
            }
        }
        if (!error.isEmpty()) stop(false, "failed");
    }

    pt::MainWindow& w;
    QFile& log;
    const bool dry, sampleOnly;
    const QByteArray testCase;
    const QString path = QFileInfo("A.PCB").absoluteFilePath();
    pt::BoardCanvas* canvas = nullptr;
    std::shared_ptr<const pt::BoardDocument> original, before, working;
    QJsonArray geometry;
    std::array<Prompt, 2> prompts;
    Phase phase = Phase::Business;
    HWND main = nullptr;
    QTimer sample, soft;
    QString error;
    std::optional<bool> innerResult, outerResult, closeResult;
    qint64 lastQpc = 0, transitionAt = 0, retainedAt = 0, closedAt = 0;
    int outerCalls = 0, innerCalls = 0, closeCalls = 0, lifetimes = 0, closeEvents = 0, windowCloseEvents = 0;
    bool outerQueued = false, outerInFlight = false, closeQueued = false, closeInFlight = false;
    bool finishing = false, sampleCancelling = false;
};
} // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const QByteArray mode(argv[1]);
    const bool dry = mode == "--self-test";
    const QByteArray platform = dry ? "offscreen" : "windows";
    // 创建任何窗口前即严格分开现场、取样、离屏自检入口。
    if ((!dry && mode != "--sample-discard" && mode != "--external-discard") || qgetenv("QT_QPA_PLATFORM") != platform) return 2;
    const auto testCase = qgetenv("EX030_DISCARD_SELFTEST_CASE");
    if (!testCase.isEmpty() && (!dry || (testCase != "no-button-focus" && testCase != "cancel-business" &&
        testCase != "cancel-exit" && testCase != "extra-input" && testCase != "sample-auto-cancel"))) return 2;
    const bool sampleOnly = mode == "--sample-discard" || (dry && testCase == "sample-auto-cancel");
    const Deadline deadline;
    LARGE_INTEGER hz{};
    if (!QueryPerformanceFrequency(&hz) || hz.QuadPart != 10000000 || ticks() <= 0) return 3;
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc, argv);
    if (QApplication::platformName() != QString::fromLatin1(platform) || QByteArray(qVersion()) != "6.12.0") return 3;
    if (!fixture()) return 4;
    QFile log("qt.jsonl");
    if (!log.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return 5;
    app.setApplicationName("discard");
    app.setQuitOnLastWindowClosed(false);
    pt::MainWindow w;
    Probe probe(w, log, dry, sampleOnly, testCase);
    return probe.initialize() ? app.exec() : 6;
}

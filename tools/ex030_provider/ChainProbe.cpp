// EX-030 P2：同一窗口、同一修订起点，串联七次外部动作。离屏才有自检输入。
#include "FileDialogTestEnvironment.h"
#include "CommitFixture.h"
#include "geometry/BoardGeometry.h"
#include "ui/BoardCanvas.h"
#include "ui/MainWindow.h"

#include <QAccessible>
#include <QAction>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFutureWatcher>
#include <QInputMethodEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QStatusBar>
#include <QTimer>
#include <QWindow>
#include <QtTest/QTest>
#include <array>
#include <cmath>
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#include <thread>

namespace {
constexpr int SampleMs = 40;
constexpr int ReadyLimitMs = 3'500;
constexpr int SoftLimitMs = 85'000;
constexpr int HardLimitMs = 90'000;
constexpr int MovedDelayMs = 150;
constexpr int HoldMovedMs = 3'850;
const pt::PrimitiveId Target{pt::PrimitiveKind::Track, 1};
constexpr std::array<int, 3> QtKeys{Qt::Key_M, Qt::Key_T, Qt::Key_Tab};
constexpr std::array<int, 3> VirtualKeys{'M', 'T', VK_TAB};
constexpr std::array<const char*, 3> KeyNames{"M", "T", "Tab"};
enum class Phase { Initial, Main, Menu, X, Filled, Y, Values, Event, Moved, End };
constexpr std::array<const char*, 10> PhaseNames{"initial", "main", "menu", "x", "filled", "y", "values",
    "event", "moved", "end"};
const char* phaseName(Phase phase) { return PhaseNames[size_t(phase)]; }

qint64 ticks() {
    LARGE_INTEGER qpc{};
    return QueryPerformanceCounter(&qpc) ? qpc.QuadPart : 0;
}
qint64 ms() { return ticks() / 10000; }
HWND handle(const QWidget* w) { return w ? reinterpret_cast<HWND>(w->internalWinId()) : nullptr; }
QString hwndId(HWND h) { return QString::number(quintptr(h)); }
bool sameThread(HWND h) {
    DWORD pid = 0;
    return h && GetWindowThreadProcessId(h, &pid) == GetCurrentThreadId() && pid == GetCurrentProcessId();
}

// 同独立选线校验器：验证窗口相对点、产品反变换及周围九点的唯一命中。
QPoint midpoint(QSize size) {
    const double scale = qMin((size.width()-80)/911., (size.height()-100)/535.);
    return {int(std::nearbyint((size.width()-1)/2 + 299.5*scale)),
            int(std::nearbyint((size.height()-1)/2 + 162.5*scale))};
}
bool exactPoint(const pt::BoardCanvas& canvas, const pt::BoardHitTester& tester) {
    if (canvas.width()<360 || canvas.height()<280 || canvas.zoom()!=1 || !canvas.layerVisible(6)) return false;
    QSet<int> layers;
    for (int layer=1; layer<=13; ++layer) if (canvas.layerVisible(layer)) layers.insert(layer);
    const auto p = midpoint(canvas.size());
    const auto delta = canvas.boardToScreen({750,100})-p;
    if (qAbs(delta.x())>0.500001 || qAbs(delta.y())>0.500001) return false;
    const auto scale = canvas.boardToScreen({1,0}).x()-canvas.boardToScreen({0,0}).x();
    for (int x=-1; x<=1; ++x) for (int y=-1; y<=1; ++y) {
        const auto hits = tester.hitTest(canvas.screenToBoard(p+QPoint(x,y)), 6./scale, layers);
        if (hits.size()!=1 || hits.front()!=Target) return false;
    }
    return true;
}

QJsonArray tracks(const pt::BoardDocument& doc) {
    QJsonArray rows;
    for (const auto& t : doc.tracks)
        rows.append(QJsonArray{t.start.x(), t.start.y(), t.end.x(), t.end.y(), t.width, t.layer,
            t.extra.value_or(-1), qint64(t.source.line), qint64(t.source.component), t.source.byteOffset,
            qint64(t.identity.value)});
    return rows;
}

// 正常失败退回 Qt 循环；挂死时的硬期限只结束本探针。
class Deadline {
public:
    explicit Deadline(bool dry) : worker([this, delay = dry ? 8'000 : HardLimitMs] {
        std::unique_lock<std::mutex> lock(mutex);
        if (!wake.wait_for(lock, std::chrono::milliseconds(delay), [this] { return done; })) std::_Exit(45);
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

class Chain final : public QObject {
public:
    Chain(pt::MainWindow& w, QFile& log, bool dry, QByteArray testCase)
        : w(w), log(log), dry(dry), testCase(std::move(testCase)) {}

    bool initialize() {
        canvas = w.findChild<pt::BoardCanvas*>("boardCanvas");
        panel = w.findChild<QPlainTextEdit*>("selectionText");
        menu = w.findChild<QMenu*>("menu.M");
        file = w.findChild<QMenu*>("menu.F");
        move = w.findChild<QAction*>("move.track");
        open = w.findChild<QAction*>("file.open");
        save = w.findChild<QAction*>("file.save_as");
        close = w.findChild<QAction*>("file.close");
        if (!canvas || !panel || !menu || !file || !move || !open || !save || !close) return false;
        // 以现有产品信号取证；不代理命令，也不配置窗口焦点或选线。
        connect(&w, &pt::MainWindow::boardLoadFinished, this, [this](bool ok) { loaded += ok ? 1 : 100; });
        connect(&w, &pt::MainWindow::commandInvoked, this, [this](const QString& name) {
            lastCommand = name;
            if (++commands != 1 || name != "move.track" || phase != Phase::Menu || count != 3 || !error.isEmpty())
                fail("命令身份、次数或阶段不符");
        });
        connect(canvas, &pt::BoardCanvas::selectionChanged, this, [this] {
            if (!before) return; // 初次载入清理空选不计入点击链。
            ++changes;
            if (changes == 1 && phase == Phase::Initial && downs == 1 && !ups && canvas->selection() == Target) return;
            if (changes == 2 && released == 1 && !accepted && !canvas->selection() &&
                w.editSession().revision() == 3) return; // 提交发布新工作副本，产品自行清空选择。
            fail("出现非指定点击或提交清空引起的选择变化");
        });
        connect(qApp, &QApplication::focusChanged, this, [this](QWidget* old, QWidget* current) {
            if (!armed || finishing || !error.isEmpty()) return;
            if (phase == Phase::Event && pressed && !released) {
                if (!beforeCommit(view(), buttonFocus)) fail("移动按钮按下后焦点偏离原框");
                return;
            }
            if (phase == Phase::Moved) {
                if (current != canvas) fail("提交后主窗画布焦点丢失");
                return;
            }
            if (phase >= Phase::Event || desired() != phase) return;
            if (phase == Phase::Values) {
                const auto v = view();
                if (!buttonFocus && old == y && current == button && beforeCommit(v, true)) {
                    buttonFocus = true;
                    record("button-focus", Phase::Event);
                } else fail("提交前的焦点并非从 Y 转给原移动按钮");
            } else if (current != expectedFocus(phase)) fail("已核定阶段的焦点丢失");
        });
        qApp->installEventFilter(this);
        w.show();
        main = handle(&w);
        w.requestOpenFile(QFileInfo("A.PCB").absoluteFilePath());
        startMs = ms();
        sample.setTimerType(Qt::PreciseTimer);
        connect(&sample, &QTimer::timeout, this, [this] { tick(); });
        sample.start(SampleMs);
        return true;
    }

private:
    struct View {
        QWidget *pop, *modal, *focus;
        HWND other, front, local;
        bool exactMenu, moving, pending, fileMenu, closing;
    };

    View view() const {
        View v{};
        v.pop = QApplication::activePopupWidget();
        v.modal = QApplication::activeModalWidget();
        v.focus = QApplication::focusWidget();
        v.other = handle(v.modal ? v.modal : v.pop);
        v.front = dry ? nullptr : GetForegroundWindow();
        v.local = dry ? nullptr : GetFocus();
        v.exactMenu = v.pop == menu && menu->isVisible() && menu->parentWidget() == w.menuBar() &&
            w.findChildren<QMenu*>("menu.M").size() == 1 && w.menuBar()->actions().count(menu->menuAction()) == 1 &&
            menu->actions().count(move) == 1 && w.findChildren<QAction*>("move.track").size() == 1 &&
            move->parent() == &w && move->isEnabled();
        v.moving = dialog && v.modal == dialog && dialog->isVisible() && dialog->isModal();
        v.pending = !w.findChildren<QFutureWatcherBase*>().isEmpty();
        v.fileMenu = v.pop == file && file->isVisible();
        v.closing = v.modal && v.modal->objectName() == "discardChangesDialog";
        return v;
    }

    Phase desired() const {
        if (count >= 5) return writes.size() == 2 ? Phase::Values : Phase::Y;
        if (count >= 3) return writes.isEmpty() ? Phase::X : Phase::Filled;
        if (count >= 1) return Phase::Menu;
        return ups == 1 ? Phase::Main : Phase::Initial;
    }

    QWidget* expectedFocus(Phase p) const {
        if (p == Phase::X || p == Phase::Filled) return x;
        if (p == Phase::Y || p == Phase::Values) return y;
        return canvas;
    }
    QRect canvasBounds() const { return {canvas->mapToGlobal(QPoint()), canvas->size()}; }

    bool common(const View& v) const {
        return before && loaded == 1 && !v.pending && !v.fileMenu && !v.closing && w.isVisible() &&
            w.editSession().original() == original && !canvas->measurementMode() && !canvas->trackPlacementMode() &&
            open->isEnabled() && save->isEnabled() && close->isEnabled() &&
            (dry || (handle(&w) == main && sameThread(main) && IsWindowVisible(main) && !GetWindow(main, GW_OWNER)));
    }
    bool unchanged(const View& v) const {
        const auto& s = w.editSession();
        return common(v) && s.document() == before && canvas->document() == before.get() &&
            s.revision() == 2 && !s.dirty() && !s.canUndo() && !s.canRedo() && s.editable(Target, 2) &&
            (downs ? canvas->selection() == Target && changes == 1 && canvas->overlapCount() == 1 && move->isEnabled()
                   : !canvas->selection() && !changes && !move->isEnabled());
    }
    bool mainFocus(const View& v) const {
        return !v.modal && !v.pop && v.focus == canvas && w.isActiveWindow() &&
            (dry || (v.front == main && v.local == main && IsWindowEnabled(main)));
    }
    bool modalFocus(const View& v) const {
        return v.moving && !v.pop && x && y && button && cancel && button->isEnabled() && button->isVisible() &&
            x->isEnabled() && y->isEnabled() && x->isVisible() && y->isVisible() &&
            (dry || (other && other == v.other && other != main && sameThread(other) && IsWindowVisible(other) &&
                IsWindowEnabled(other) && !IsWindowEnabled(main) && GetWindow(other, GW_OWNER) == main &&
                v.front == other && v.local == other));
    }
    bool beforeCommit(const View& v, bool atButton) const {
        return unchanged(v) && modalFocus(v) && commands == 1 && count == 6 && writes.size() == 2 &&
            x->text() == "20" && y->text() == "15" && v.focus == (atButton ? static_cast<QWidget*>(button.data()) : y.data());
    }
    bool movedState(const View& v, bool gone) const {
        const auto& s = w.editSession();
        const auto after = s.document();
        return common(v) && commands == 1 && count == 6 && writes.size() == 2 && downs == 1 && ups == 1 &&
            changes == 2 && pressed == 1 && released == 1 && !rejected && !canvas->selection() && !move->isEnabled() &&
            after && after != before && canvas->document() == after.get() && s.revision() == 3 &&
            s.dirty() && s.canUndo() && !s.canRedo() && movedOnce(*before, *after) && !v.pop && !v.modal &&
            (!gone || (accepted == 1 && clicked == 1 && destroyed == 1 && !dialog && !button &&
                (dry || (other && !IsWindow(other)))));
    }

    void fail(const QString& why) { if (error.isEmpty()) error = why; }

    void record(const char* event, Phase label, bool ready = false) {
        const auto now = ticks();
        if (now <= 0 || now < lastQpc) fail("QPC 时钟不可用或回退");
        lastQpc = now;
        const auto v = view();
        const auto& s = w.editSession();
        const auto activeOther = other ? other : v.other;
        const auto category = [this, activeOther](HWND h) {
            return !h ? "none" : h == main ? "main" : h == activeOther ? "other" : "outside";
        };
        const auto focus = !v.focus ? "none" : v.focus == canvas ? "canvas" : v.focus == x ? "x" :
            v.focus == y ? "y" : v.focus == button ? "button" : "other";
        const auto pid = QCoreApplication::applicationPid();
        const bool isReady = ready && error.isEmpty();
        QJsonObject row{{"event",event},{"phase",phaseName(label)},{"ms",now/10000},{"qpc",now},
            {"mode","external-chain"},{"platform",QApplication::platformName()},{"selfTest",dry},
            {"pid",pid},{"thread",qint64(GetCurrentThreadId())},{"main",hwndId(main)},{"other",hwndId(activeOther)},
            {"status",w.statusBar()->currentMessage()},{"loaded",loaded},{"open",open->isEnabled()},
            {"save",save->isEnabled()},{"canClose",close->isEnabled()},{"fileMenu",v.fileMenu},{"close",v.closing},
            {"menu",v.exactMenu},{"move",v.moving},{"focus",focus},{"front",category(v.front)},{"local",category(v.local)},
            {"x",x ? x->text() : QString()},{"y",y ? y->text() : QString()},
            {"selected",canvas->selection() == Target},{"pending",v.pending},{"dirty",s.dirty()},
            {"undo",s.canUndo()},{"redo",s.canRedo()},{"revision",qint64(s.revision())},{"commands",commands},
            {"command",lastCommand},{"preset",false},{"rejected",rejected},{"keys",keys},{"keyCount",count},
            {"writes",writes},{"ready",isReady},{"valid",error.isEmpty()},{"error",error},
            {"downs",downs},{"ups",ups},{"changes",changes},{"selectionChanges",changes},
            {"gone",!dry && other && destroyed == 1 && !IsWindow(other)},{"down",button && button->isDown()}};
        if (isReady && (label == Phase::Initial || label == Phase::Main)) {
            row.insert("selection",QJsonObject{{"ms",now/10000},{"pid",pid},{"hwnd",hwndId(main)},
                {"x",rect.x()},{"y",rect.y()},{"w",rect.width()},{"h",rect.height()},
                {"revision",QString::number(s.revision())},{"focus",v.focus == canvas},{"active",w.isActiveWindow()},
                {"front",!dry && v.front == main},{"threadFocus",!dry && v.local == main},
                {"downs",downs},{"ups",ups},{"changes",changes},{"valid",true},
                {"selected",label == Phase::Main},{"panel",panel->toPlainText()}});
        }
        if (isReady && label >= Phase::Values && s.document()) row.insert("tracks", tracks(*s.document()));
        if (!badInput.isEmpty()) row.insert("badInput",badInput);
        const auto line = QJsonDocument(row).toJson(QJsonDocument::Compact) + '\n';
        if (log.write(line) != line.size() || !log.flush()) fail("无法写入或刷新 Qt 记录");
    }

    // 原框一出现即绑定原字段和按钮。先监听，再接受 T 抬起或任何值变化。
    void bind(QDialog* box) {
        if (dialog || commands != 1 || count != 3 || box->parentWidget() != &w ||
            box->windowTitle() != "移动所选自由走线" || w.findChildren<QDialog*>("moveTrackDialog").size() != 1) {
            fail("移动框不是 T 唤出的唯一原框"); return;
        }
        dialog = box;
        x = box->findChild<QLineEdit*>("moveDeltaX");
        y = box->findChild<QLineEdit*>("moveDeltaY");
        const auto groups = box->findChildren<QDialogButtonBox*>(QString(), Qt::FindDirectChildrenOnly);
        auto* group = groups.size() == 1 ? groups.front() : nullptr;
        button = group ? group->button(QDialogButtonBox::Ok) : nullptr;
        cancel = group ? group->button(QDialogButtonBox::Cancel) : nullptr;
        if (box->findChildren<QLineEdit*>().size() != 2 || !x || !y || x->text() != "0" || y->text() != "0" ||
            !group || group->buttons().size() != 2 || !button || !cancel || button->text() != "移动" || cancel->text() != "取消") {
            fail("位移初值、原字段或按钮组不符"); return;
        }
        connect(x, &QLineEdit::textChanged, this, [this](const QString& value) { field(true, value); });
        connect(y, &QLineEdit::textChanged, this, [this](const QString& value) { field(false, value); });
        connect(cancel, &QPushButton::pressed, this, [this] { fail("不允许操作取消按钮"); });
        connect(button, &QPushButton::pressed, this, [this] {
            if (!error.isEmpty() || !armed || phase != Phase::Values || pressed || !button->isDown() ||
                !beforeCommit(view(), buttonFocus)) {
                // 提前或已失效的 Invoke 不能继续发出产品会消费的 clicked。
                button->blockSignals(true);
                fail("移动按钮按下早于许可阶段或原框/焦点不符"); return;
            }
            ++pressed;
            phase = Phase::Event;
            record("pressed", phase);
        });
        connect(button, &QPushButton::released, this, [this] {
            if (!error.isEmpty() || pressed != 1 || released || button->isDown() || !beforeCommit(view(), buttonFocus)) {
                button->blockSignals(true);
                fail("移动按钮释放次序、原框或焦点不符"); return;
            }
            ++released;
            record("released", Phase::Event);
            if (!error.isEmpty()) button->blockSignals(true);
        });
        connect(box, &QDialog::accepted, this, [this] {
            if (++accepted != 1 || !movedState(view(), false) || clicked || destroyed) fail("接受信号或提交状态不符");
            record("accepted", Phase::Event);
        });
        connect(button, &QPushButton::clicked, this, [this] {
            if (++clicked != 1 || accepted != 1 || destroyed || !movedState(view(), false)) fail("点击信号或提交状态不符");
            record("clicked", Phase::Event);
        });
        connect(box, &QDialog::rejected, this, [this] {
            rejected = true;
            if (!finishing) fail("原移动框未提交即被拒绝");
        });
        connect(box, &QObject::destroyed, this, [this] {
            dialog.clear(); x.clear(); y.clear(); button.clear(); cancel.clear();
            if (finishing) return;
            if (++destroyed != 1 || !movedState(view(), true)) fail("原移动框销毁次序或状态不符");
            destroyedMs = ms();
            record("destroyed", Phase::Event);
            // 离屏插件不恢复被模态框占用的活动窗口；只在自检退栈后补这个环境差异。
            if (dry && QApplication::platformName() == "offscreen") QTimer::singleShot(0, this, [this] {
                if (!finishing && error.isEmpty()) w.activateWindow();
            });
        });
    }

    void field(bool first, const QString& value) {
        const auto v = view();
        const auto need = first ? Phase::X : Phase::Y;
        auto* target = first ? x.data() : y.data();
        if (!error.isEmpty() || !armed || finishing || phase != need || published != need || !unchanged(v) || !modalFocus(v) ||
            v.focus != target || count != (first ? 4 : 6) || writes.size() != (first ? 0 : 1) ||
            value != (first ? "20" : "15") || (first ? y->text() != "0" : x->text() != "20")) {
            fail("字段改写顺序、值或焦点不符"); return;
        }
        writes.append(QJsonObject{{"field",phaseName(need)},{"before",phaseName(need)},{"keyCount",count},
            {"value",value},{"ms",ms()}});
        record("write", phase);
    }

    bool observe(bool sampleReady = false) {
        if (!error.isEmpty() || finishing || !before || phase >= Phase::Event) return false;
        auto v = view();
        const auto want = desired();
        if (!unchanged(v) || canvasBounds() != rect || (!dry && w.devicePixelRatioF() != 1) ||
            (want <= Phase::Main && !exactPoint(*canvas, tester))) {
            fail("画布、修订、载入或历史状态变化"); return false;
        }
        if (v.modal && !v.moving) { fail("出现非原移动框的模态窗口"); return false; }
        if (v.pop && !v.exactMenu) { fail("出现非原菜单的弹出窗口"); return false; }
        if ((want < Phase::Menu && v.pop) || (want < Phase::X && v.modal) || (want > Phase::X && v.pop)) {
            fail("窗口出现的阶段不符"); return false;
        }
        bool ready = false;
        if (want <= Phase::Main) {
            ready = !commands && mainFocus(v);
        } else if (want == Phase::Menu) {
            if (!dry && menuHandle && v.exactMenu && menuHandle != v.other) {
                fail("原菜单句柄被替换"); return false;
            }
            ready = !commands && v.exactMenu && !v.modal && v.focus == canvas &&
                (dry || (v.other && v.other != main && sameThread(v.other) && IsWindowVisible(v.other) &&
                    !GetWindow(v.other, GW_OWNER) && v.front == main && v.local == main));
            if (ready) menuHandle = v.other;
        } else if (v.moving) {
            if (!dry && other && other != v.other) { fail("原移动框句柄被替换"); return false; }
            if (!other) other = v.other;
            if (!x || !y || x->text() != (writes.isEmpty() ? "0" : "20") ||
                y->text() != (writes.size() == 2 ? "15" : "0")) {
                fail("原字段的值与写入历史不符"); return false;
            }
            const bool commitFocus = want == Phase::Values && buttonFocus;
            ready = commands == 1 && modalFocus(v) && v.focus == (commitFocus ? button.data() : expectedFocus(want));
            if (commitFocus) {
                if (!ready) fail("提交期间原框或按钮焦点变化");
                return false; // 转焦后不再产生 values 就绪行。
            }
        }
        if (!ready) {
            if ((armed && want == phase) || (transitionMs && ms() - transitionMs >= ReadyLimitMs))
                fail("已核定窗口或焦点丢失，或未在期限内转场");
            return false;
        }
        // 按下后画布已经选线；抬起前只能审计点击，不能重复宣告未选中就绪。
        if (want == Phase::Initial && downs) {
            if (ms() - transitionMs >= ReadyLimitMs) fail("等待画布点击抬起超时");
            return error.isEmpty();
        }
        // 按下已打开下一阶段时先取证，但对应键抬起前不向外发布该阶段的完整就绪态。
        if (count % 2) {
            if (ms() - transitionMs >= ReadyLimitMs) { fail("等待配对键抬起超时"); return false; }
            if (phase != want) record("transition", want);
        } else {
            if (sampleReady || phase != want || !armed || transitionMs) {
                record("ready", want, true);
                if (error.isEmpty()) published = want;
            }
            transitionMs = 0;
        }
        phase = want;
        armed = error.isEmpty();
        return armed;
    }

    bool keyInput(QObject* receiver, QKeyEvent* key) {
        auto* window = qobject_cast<QWindow*>(receiver);
        if (!window) return !error.isEmpty(); // QWidget 转发/冒泡不是另一次入站。
        const bool down = key->type() == QEvent::KeyPress;
        const bool routeMain = window == w.windowHandle();
        const bool routeMenu = window == menu->windowHandle();
        const bool routeDialog = dialog && window == dialog->windowHandle();
        const char* route = routeMain ? "main" : routeMenu ? "menu" : routeDialog ? "move" : "other";
        QJsonObject entry{{"ms",ms()},{"type",down ? "down" : "up"},{"qtKey",key->key()},
            {"nativeVirtualKey",qint64(key->nativeVirtualKey())},{"nativeScanCode",qint64(key->nativeScanCode())},
            {"nativeModifiers",qint64(key->nativeModifiers())},{"timestamp",QString::number(key->timestamp())},
            {"modifiers",int(key->modifiers())},{"spontaneous",key->spontaneous()},{"autoRepeat",key->isAutoRepeat()},
            {"route",route},{"source",dry ? "qtest-offscreen" : "qt-window-system"}};
        constexpr std::array<Phase, 6> order{Phase::Main, Phase::Menu, Phase::Menu, Phase::X, Phase::Filled, Phase::Y};
        const bool rightWindow = count == 0 ? routeMain : count <= 2 ? routeMain || routeMenu :
            count == 3 ? routeMain || routeMenu || routeDialog : routeDialog;
        if (!armed || phase >= Phase::Event || count >= int(order.size()) || ups != 1 || !rightWindow ||
            down != (count % 2 == 0) || key->key() != QtKeys[count/2] || key->modifiers() != Qt::NoModifier ||
            key->isAutoRepeat() || (!dry && (!key->spontaneous() || key->nativeVirtualKey() != uint(VirtualKeys[count/2]))) ||
            !observe() || phase != order[count]) {
            if (badInput.isEmpty()) badInput = entry;
            fail("意外、重复或来源/时序不符的键盘事件"); return true;
        }
        entry.insert("key",KeyNames[count/2]);
        entry.insert("before",phaseName(phase));
        keys.append(entry);
        ++count;
        if (down) transitionMs = ms();
        record("key", phase);
        return !error.isEmpty();
    }

    bool mouseInput(QObject* receiver, QMouseEvent* mouse) {
        const bool down = mouse->type() == QEvent::MouseButtonPress;
        const int step = down ? 1 : 2;
        // 画布不消费左键抬起，Qt 可以继续向其祖先转发同一事件；只计画布本身。
        if (!down && ups == 1 && !mouse->spontaneous() && mouseRoute == 0)
            if (auto* parent = qobject_cast<QWidget*>(receiver); parent && parent->isAncestorOf(canvas)) return false;
        const auto point = midpoint(canvas->size());
        if (phase == Phase::Initial && armed && !finishing && downs == (down ? 0 : 1) && !ups &&
            observe() && mouse->button() == Qt::LeftButton && mouse->modifiers() == Qt::NoModifier &&
            mouse->buttons() == (down ? Qt::LeftButton : Qt::NoButton) &&
            (dry || (mouse->spontaneous() && mouse->source() == Qt::MouseEventNotSynthesized)) &&
            mouse->globalPosition().toPoint() == canvas->mapToGlobal(point)) {
            if (receiver == w.windowHandle() && !mouseRoute) { mouseRoute = step; return false; }
            if (receiver == canvas && mouseRoute == step && mouse->position().toPoint() == point) {
                mouseRoute = 0;
                if (down) { ++downs; transitionMs = ms(); } else ++ups;
                record(down ? "select-down" : "select-up", phase);
                return !error.isEmpty();
            }
        }
        fail("画布点击的目标、位置、来源或顺序不符");
        return true;
    }

    bool eventFilter(QObject* receiver, QEvent* event) override {
        switch (event->type()) {
        case QEvent::KeyPress: case QEvent::KeyRelease:
            return keyInput(receiver, static_cast<QKeyEvent*>(event));
        case QEvent::MouseButtonPress: case QEvent::MouseButtonRelease:
            return mouseInput(receiver, static_cast<QMouseEvent*>(event));
        case QEvent::MouseMove:
            if (!static_cast<QMouseEvent*>(event)->buttons()) break;
            [[fallthrough]];
        case QEvent::MouseButtonDblClick: case QEvent::Wheel: case QEvent::TouchBegin: case QEvent::TabletPress:
        case QEvent::ContextMenu: case QEvent::Shortcut: case QEvent::DragEnter: case QEvent::Drop:
            fail(QStringLiteral("非许可输入事件（%1）").arg(int(event->type()))); return true;
        case QEvent::InputMethod: {
            const auto* input = static_cast<QInputMethodEvent*>(event);
            if (input->preeditString().isEmpty() && input->commitString().isEmpty() && !input->replacementLength()) break;
            fail("不允许输入法改写"); return true;
        }
        case QEvent::Show:
            if (auto* box = qobject_cast<QDialog*>(receiver); box && box->objectName() == "moveTrackDialog") bind(box);
            break;
        case QEvent::ApplicationStateChange:
            if (!dry && armed && !finishing && QApplication::applicationState() != Qt::ApplicationActive)
                fail("探针不再是前台应用");
            break;
        case QEvent::Close: {
            const bool ownDialog = dialog && (receiver == dialog || receiver == dialog->windowHandle());
            // QDialog::accept() 也会同步生成 Close；仅在合法释放且产品已实际提交时放行。
            const bool committedClose = ownDialog && released == 1 && !accepted && error.isEmpty() &&
                w.editSession().revision() == 3 && changes == 2 && !canvas->selection();
            if (!finishing && !committedClose && event->spontaneous() &&
                (receiver == &w || receiver == w.windowHandle() || ownDialog)) {
                event->ignore(); fail("不允许用关闭窗口代替提交或自动退出"); return true;
            }
            break;
        }
        case QEvent::Quit:
            if (!finishing) { fail("出现计划外退出请求"); return true; }
            break;
        default: break;
        }
        return false;
    }

    void finish(bool success) {
        finishing = true;
        sample.stop();
        if (success) {
            phase = Phase::End;
            record("end", phase, true);
        } else {
            record("failed", phase);
            if (dialog) dialog->reject(); // 只在失败时退栈，不触发主窗关闭/放弃确认。
        }
        qApp->exit(success && error.isEmpty() ? 0 : 10);
    }

    void tick() {
        if (finishing) return;
        const qint64 now = ms();
        if (now - startMs >= (dry ? 5'000 : SoftLimitMs)) fail("等待串联步骤超时");
        if (!before && error.isEmpty()) {
            const auto v = view();
            const auto& s = w.editSession();
            if (loaded == 1 && s.original() && s.document() && !v.pending) {
                original = s.original(); before = s.document();
                tester.setDocument(before);
                rect = canvasBounds();
            } else if (loaded > 1) fail("单次 A.PCB 读取失败");
        }
        if (error.isEmpty()) {
            if (phase < Phase::Event) {
                const bool ready = observe(true);
                if (!armed && now - startMs >= ReadyLimitMs) fail("未自然取得未选中主窗的焦点");
                if (ready && dry) QTimer::singleShot(0, this, [this] { driveSelfTest(); });
            } else if (!destroyed) {
                if (!beforeCommit(view(), buttonFocus) || !button->isDown()) fail("按下后原框或焦点丢失");
            } else if (now - destroyedMs >= MovedDelayMs) {
                const auto v = view();
                if (!movedState(v, true) || !mainFocus(v)) fail("原框销毁后主窗或位移不符");
                else if (phase != Phase::Moved) {
                    if (!fixture()) { fail("提交后输入摘要不符"); finish(false); return; }
                    phase = Phase::Moved;
                    movedMs = now;
                    record("verified", phase, true);
                } else if (now - movedMs >= (dry ? 160 : HoldMovedMs)) {
                    if (!fixture()) fail("退出前输入摘要不符");
                    finish(error.isEmpty()); return;
                }
            }
        }
        if (!error.isEmpty()) finish(false);
    }

    void driveSelfTest() {
        if (!dry || QApplication::platformName() != "offscreen" || error.size() || finishing || !observe()) return;
        // 自检走同一事件及信号审计；Windows 不进入本函数，也没有任何预置/代发入口。
        switch (phase) {
        case Phase::Initial:
            if (!downs) {
                auto p = canvas->mapTo(&w, midpoint(canvas->size()));
                if (testCase == "bad-click") p += QPoint(10,0);
                QTest::mouseClick(w.windowHandle(), Qt::LeftButton, Qt::NoModifier, p);
            }
            break;
        case Phase::Main: QTest::keyClick(w.windowHandle(), Qt::Key_M); break;
        case Phase::Menu:
            if (count == 2) QTest::keyPress(w.windowHandle(), testCase == "duplicate" ? Qt::Key_M : Qt::Key_T);
            break;
        case Phase::X:
            if (count == 3) QTest::keyRelease(dialog->windowHandle(), Qt::Key_T);
            else if (testCase == "early-tab") QTest::keyClick(dialog->windowHandle(), Qt::Key_Tab);
            else if (testCase == "early-commit") invokeSelfTest();
            else if (testCase == "wrong-field") y->setText("20");
            else x->setText(testCase == "wrong-value" ? "21" : "20");
            break;
        case Phase::Filled: QTest::keyClick(dialog->windowHandle(), Qt::Key_Tab); break;
        case Phase::Y: y->setText("15"); break;
        case Phase::Values:
            if (testCase == "extra") QTest::keyClick(dialog->windowHandle(), Qt::Key_Return);
            else if (!buttonFocus) {
                if (testCase != "no-button-focus") button->setFocus(Qt::OtherFocusReason);
                invokeSelfTest();
            }
            break;
        default: break;
        }
    }

    void invokeSelfTest() {
        auto* iface = QAccessible::queryAccessibleInterface(button);
        auto* act = iface ? iface->actionInterface() : nullptr;
        if (act) act->doAction(QAccessibleActionInterface::pressAction());
        else fail("无移动按钮自检接口");
    }

    pt::MainWindow& w;
    QFile& log;
    const bool dry;
    const QByteArray testCase;
    pt::BoardCanvas* canvas = nullptr;
    QPlainTextEdit* panel = nullptr;
    QMenu *menu = nullptr, *file = nullptr;
    QAction *move = nullptr, *open = nullptr, *save = nullptr, *close = nullptr;
    QPointer<QDialog> dialog;
    QPointer<QLineEdit> x, y;
    QPointer<QPushButton> button, cancel;
    HWND main = nullptr, other = nullptr, menuHandle = nullptr;
    QTimer sample;
    std::shared_ptr<const pt::BoardDocument> original, before;
    pt::BoardHitTester tester;
    QRect rect;
    Phase phase = Phase::Initial, published = Phase::Event;
    bool armed = false, finishing = false, rejected = false, buttonFocus = false;
    int loaded = 0, commands = 0, count = 0, changes = 0, downs = 0, ups = 0, mouseRoute = 0;
    int pressed = 0, released = 0, accepted = 0, clicked = 0, destroyed = 0;
    qint64 startMs = 0, transitionMs = 0, destroyedMs = 0, movedMs = 0, lastQpc = 0;
    QJsonArray keys, writes;
    QJsonObject badInput;
    QString error, lastCommand;
};
} // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const QByteArray mode(argv[1]);
    const bool dry = mode == "--self-test";
    const QByteArray platform = dry ? "offscreen" : "windows";
    // 构造 QApplication 前拒绝错平台，不能用现场入口跑离屏，也不能在 Windows 插件中自检。
    if ((!dry && mode != "--external-chain") || qgetenv("QT_QPA_PLATFORM") != platform) return 2;
    const auto testCase = qgetenv("EX030_CHAIN_SELFTEST_CASE");
    if (!testCase.isEmpty() && (!dry || (testCase != "bad-click" && testCase != "duplicate" && testCase != "early-tab" &&
        testCase != "wrong-field" && testCase != "wrong-value" && testCase != "early-commit" && testCase != "extra" &&
        testCase != "no-button-focus"))) return 2;
    const Deadline deadline(dry);
    LARGE_INTEGER hz{};
    if (!QueryPerformanceFrequency(&hz) || hz.QuadPart != 10000000 || ticks() <= 0) return 3;
    pt::test::FileDialogTestEnvironment env;
    if (!env.initialize(argc, argv) || QApplication::platformName() != QString::fromLatin1(platform) ||
        QByteArray(qVersion()) != "6.12.0") return 3;
    if (!fixture()) return 4;
    QFile log("qt.jsonl");
    if (!log.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return 5;
    qApp->setApplicationName("keys");
    qApp->setQuitOnLastWindowClosed(false);
    pt::MainWindow window;
    Chain probe(window, log, dry, testCase);
    return probe.initialize() ? qApp->exec() : 6;
}

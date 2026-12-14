// EX-030 独立键盘校准：预选仅是起点，不是首次选线证据。
#include "FileDialogTestEnvironment.h"
#include "ui/BoardCanvas.h"
#include "ui/MainWindow.h"

#include <QAction>
#include <QCryptographicHash>
#include <QDialog>
#include <QElapsedTimer>
#include <QFile>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QInputMethodEvent>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QStatusBar>
#include <QTimer>
#include <QWindow>
#include <QtTest/QTest>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#include <thread>

namespace {
#ifdef EX030_VALUES
constexpr bool Values = true;
#else
constexpr bool Values = false;
#endif
constexpr int SampleMs = 40;
constexpr int SoftLimitMs = 44'000;
constexpr int HardLimitMs = 45'000;
constexpr int ReadyLimitMs = 3'500;
constexpr int HoldYMs = 3'000;
const pt::PrimitiveId Ft{pt::PrimitiveKind::Track, 1};
constexpr std::array<int, 6> Order{Qt::Key_M, Qt::Key_M, Qt::Key_T, Qt::Key_T, Qt::Key_Tab, Qt::Key_Tab};
constexpr std::array<int, 6> VirtualKeys{'M', 'M', 'T', 'T', VK_TAB, VK_TAB};
constexpr std::array<const char*, 6> Names{"M", "M", "T", "T", "Tab", "Tab"};

// 正常失败仍走 Qt 退场；主线程卡死时只结束本探针，不触碰其它进程。
struct Deadline {
    explicit Deadline(std::chrono::steady_clock::time_point end) : worker([this, end] {
        std::unique_lock<std::mutex> lock(mutex);
        if (!wake.wait_until(lock, end, [this] { return done; })) std::_Exit(45);
    }) {}
    ~Deadline() {
        { std::lock_guard<std::mutex> lock(mutex); done = true; }
        wake.notify_one();
        worker.join();
    }
    std::mutex mutex;
    std::condition_variable wake;
    bool done = false;
    std::thread worker;
};

bool fixtureIsExact() {
    const QFileInfo info(QStringLiteral("A.PCB"));
    if (!info.isFile() || info.isSymbolicLink() || info.isJunction()) return false;
    QFile file(info.absoluteFilePath());
    return file.open(QIODevice::ReadOnly) && file.size() == 207 &&
        QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256).toHex() ==
        "92f1a18c0a7cd84b847431be564a9229b685cee9a626acb2e86c3d3ff10490dd";
}

HWND handle(const QWidget* widget) {
    return widget ? reinterpret_cast<HWND>(widget->internalWinId()) : nullptr;
}
QString id(HWND handle) { return QString::number(quintptr(handle)); }
bool sameThread(HWND handle) {
    DWORD pid = 0;
    const DWORD thread = handle ? GetWindowThreadProcessId(handle, &pid) : 0;
    return thread == GetCurrentThreadId() && pid == GetCurrentProcessId();
}

enum class Phase { Main, Menu, X, Filled, Y, ValuesReady, End };
const char* phaseName(Phase p) {
    return std::array<const char*, 7>{"main", "menu", "x", "filled", "y", "values", "end"}[size_t(p)];
}

class Probe final : public QObject {
public:
    Probe(pt::MainWindow& window, QFile& log, const QElapsedTimer& clock, bool dry, QByteArray dryCase)
        : w(window), out(log), elapsed(clock), selfTest(dry), testCase(std::move(dryCase)) {}

    bool initialize() {
        canvas = w.findChild<pt::BoardCanvas*>("boardCanvas");
        menu = w.findChild<QMenu*>("menu.M");
        file = w.findChild<QMenu*>("menu.F");
        move = w.findChild<QAction*>("move.track");
        open = w.findChild<QAction*>("file.open");
        save = w.findChild<QAction*>("file.save_as");
        close = w.findChild<QAction*>("file.close");
        if (!canvas || !menu || !file || !move || !open || !save || !close) return false;
        connect(&w, &pt::MainWindow::boardLoadFinished, this, [this](bool ok) { loaded += ok ? 1 : 100; });
        connect(&w, &pt::MainWindow::commandInvoked, this, [this](const QString& command) {
            ++commands;
            lastCommand = command;
            if (commands != 1 || command != QStringLiteral("move.track") ||
                count != 3 || phase != Phase::Menu) fail(QStringLiteral("命令身份、次数或发生阶段错误"));
        });
        connect(canvas, &pt::BoardCanvas::selectionChanged, this, [this] { ++selectionChanges; });
        qApp->installEventFilter(this);
        w.show();
        w.requestOpenFile(QFileInfo(QStringLiteral("A.PCB")).absoluteFilePath());
        mainHwnd = handle(&w);
        sample.setTimerType(Qt::PreciseTimer);
        connect(&sample, &QTimer::timeout, this, [this] { tick(); });
        sample.start(SampleMs);
        return true;
    }

private:
    struct View {
        QWidget *pop, *modal;
        QDialog* box;
        QLineEdit *x, *y;
        QWidget* focus;
        HWND main, other;
        QString front, local, focusName;
        bool exactMenu, moving, closing, selected, pending;
    };

    View view() const {
        View v{};
        v.pop = QApplication::activePopupWidget();
        v.modal = QApplication::activeModalWidget();
        v.box = qobject_cast<QDialog*>(v.modal);
        v.x = v.box ? v.box->findChild<QLineEdit*>("moveDeltaX") : nullptr;
        v.y = v.box ? v.box->findChild<QLineEdit*>("moveDeltaY") : nullptr;
        v.focus = QApplication::focusWidget();
        v.main = handle(&w);
        v.other = handle(v.modal ? v.modal : v.pop);
        const auto category = [&v](HWND hwnd) {
            return !hwnd ? "none" : hwnd == v.main ? "main" : hwnd == v.other ? "other" : "outside";
        };
        // 离屏没有本探针的 Win32 窗口，不把测试机的前台状态写入自检证据。
        v.front = selfTest ? "none" : category(GetForegroundWindow());
        v.local = selfTest ? "none" : category(GetFocus());
        v.exactMenu = v.pop == menu && menu->isVisible() && menu->parentWidget() == w.menuBar() &&
            w.findChildren<QMenu*>("menu.M").size() == 1 && w.menuBar()->actions().count(menu->menuAction()) == 1 &&
            menu->actions().count(move) == 1 && w.findChildren<QAction*>("move.track").size() == 1 &&
            move->parent() == &w && move->isEnabled();
        v.moving = v.box && v.box->isVisible() && v.box->parentWidget() == &w &&
            v.box->objectName() == QStringLiteral("moveTrackDialog") && v.box->isModal() && v.x && v.y &&
            v.box->findChildren<QLineEdit*>("moveDeltaX").size() == 1 &&
            v.box->findChildren<QLineEdit*>("moveDeltaY").size() == 1;
        auto* msg = qobject_cast<QMessageBox*>(v.box);
        v.closing = msg && msg->parentWidget() == &w &&
            msg->objectName() == QStringLiteral("discardChangesDialog") && msg->defaultButton() &&
            msg->defaultButton()->text() == QStringLiteral("取消");
        v.focusName = !v.focus ? "none" : v.focus == canvas ? "canvas" : v.focus == v.x ? "x" :
            v.focus == v.y ? "y" : v.closing && v.focus == msg->defaultButton() ? "cancel" :
            v.focus == v.pop ? "menu" : "other";
        v.selected = canvas->selection() == Ft;
        v.pending = !w.findChildren<QFutureWatcherBase*>().isEmpty();
        return v;
    }

    bool unchanged(const View& v) const {
        const auto& state = w.editSession();
        return preset && loaded == 1 && !v.pending && v.selected && selectionChanges == presetChanges &&
            state.original() == original && state.document() == doc && canvas->document() == doc.get() &&
            state.revision() == revision && !state.dirty() && !state.canUndo() && !state.canRedo() &&
            state.editable(Ft, revision) && move->isEnabled() && !canvas->measurementMode() &&
            !canvas->trackPlacementMode() && w.isVisible() &&
            (selfTest || (v.main == mainHwnd && sameThread(v.main)));
    }

    bool ready(const View& v, Phase p) const {
        const bool ownOther = selfTest || (v.other != v.main && sameThread(v.other));
        const bool mainFront = selfTest || (v.front == "main" && v.local == "main");
        switch (p) {
        case Phase::Main:
            return commands == 0 && !v.pop && !v.modal && v.focus == canvas && w.isActiveWindow() && mainFront;
        case Phase::Menu:
            // Qt 弹出菜单可保留画布的逻辑焦点；仍必须是这一菜单，且不离开本窗口族。
            return commands == 0 && v.exactMenu && !v.modal && (v.focus == menu || v.focus == canvas) && ownOther &&
                (selfTest || ((v.front == "main" || v.front == "other") && (v.local == "main" || v.local == "other")));
        case Phase::X: case Phase::Filled: case Phase::Y: case Phase::ValuesReady:
            return commands == 1 && lastCommand == QStringLiteral("move.track") && v.moving && !v.pop && ownOther &&
                v.x->text() == (Values && p != Phase::X ? QStringLiteral("20") : QStringLiteral("0")) &&
                v.y->text() == (p == Phase::ValuesReady ? QStringLiteral("15") : QStringLiteral("0")) &&
                v.focus == (p == Phase::X || p == Phase::Filled ? v.x : v.y) &&
                (selfTest || (v.front == "other" && v.local == "other"));
        case Phase::End:
            return commands == 1 && !v.pop && !v.modal && count == int(Order.size()) && rejected &&
                (!Values || writes.size() == 2);
        }
        return false;
    }

    void fail(const QString& why) {
        if (error.isEmpty()) error = why;
    }

    void record(const View& v, bool isReady) {
        const auto& state = w.editSession();
        QJsonObject row{{"ms", int(elapsed.elapsed())}, {"phase", phaseName(phase)},
            {"pid", int(QCoreApplication::applicationPid())}, {"thread", qint64(GetCurrentThreadId())},
            {"status", w.statusBar()->currentMessage()}, {"loaded", loaded},
            {"open", open->isEnabled()}, {"save", save->isEnabled()}, {"canClose", close->isEnabled()},
            {"pending", v.pending}, {"fileMenu", v.pop == file && file->isVisible()},
            {"main", id(v.main)}, {"other", id(v.other)}, {"menu", v.exactMenu}, {"move", v.moving},
            {"close", v.closing}, {"focus", v.focusName}, {"front", v.front}, {"local", v.local},
            {"x", v.x ? v.x->text() : QString()}, {"y", v.y ? v.y->text() : QString()},
            {"selected", v.selected}, {"dirty", state.dirty()}, {"undo", state.canUndo()}, {"redo", state.canRedo()},
            {"revision", QString::number(state.revision())}, {"commands", commands}, {"command", lastCommand},
            {"platform", QApplication::platformName()}, {"mode", selfTest ? "self-test" : Values ? "external-values" : "external-keys"},
            {"preset", preset}, {"selectionChanges", selectionChanges}, {"keys", keys}, {"keyCount", count},
            {"ready", isReady}, {"valid", error.isEmpty()}, {"rejected", rejected}, {"error", error}};
        if (Values) row.insert("writes", writes);
        if (!badInput.isEmpty()) row.insert("badInput", badInput);
        const auto line = QJsonDocument(row).toJson(QJsonDocument::Compact) + '\n';
        if (out.write(line) != line.size() || !out.flush()) fail(QStringLiteral("无法写入或刷新 Qt 记录"));
    }

    Phase desiredPhase() const {
        if (count >= 5) return writes.size() == 2 ? Phase::ValuesReady : Phase::Y;
        if (count >= 3) return writes.isEmpty() ? Phase::X : Phase::Filled;
        if (count >= 1) return Phase::Menu;
        return Phase::Main;
    }

    // 两次字段变化都必须来自已就绪的原框。只见最终值不能排除中途覆盖、错序或串焦点。
    void watchFields(const View& v) {
        watching = true;
        for (auto* field : {v.x, v.y}) {
            const bool first = field == v.x;
            connect(field, &QLineEdit::textChanged, this, [this, field, first](const QString& value) {
                const auto now = view();
                if (!now.moving || finishing || now.focus != field || field != (first ? now.x : now.y) ||
                    (!selfTest && now.other != dialogHwnd) || !unchanged(now) ||
                    phase != (first ? Phase::X : Phase::Y) || count != (first ? 4 : 6) ||
                    writes.size() != (first ? 0 : 1) || value != (first ? "20" : "15")) {
                    fail(QStringLiteral("字段改写顺序、值或焦点不符"));
                } else {
                    writes.append(QJsonObject{{"field", first ? "x" : "y"}, {"value", value},
                        {"before", phaseName(phase)}, {"keyCount", count}, {"ms", int(elapsed.elapsed())}});
                    if (!first) yUntil = elapsed.elapsed() + (selfTest ? 160 : HoldYMs);
                }
                record(now, false);
            });
        }
    }

    // 在按下/抬起交界也取样，确保速度很快时仍保存下一键之前的真实菜单/X 证据。
    bool observe(const View& v) {
        if (!error.isEmpty()) return false;
        if (!unchanged(v)) { fail(QStringLiteral("选线、修订、载入或历史状态变化")); return false; }
        const auto desired = desiredPhase();
        if (desired != Phase::Main) {
            if ((v.pop && !v.exactMenu) || (v.modal && !v.moving) ||
                (v.moving && (v.x->text() != (writes.isEmpty() ? "0" : "20") ||
                              v.y->text() != (writes.size() == 2 ? "15" : "0")))) {
                fail(QStringLiteral("窗口身份、归属或位移初值错误"));
                return false;
            }
        }
        if (!ready(v, desired)) {
            // 允许单次输入到绑定状态的短暂原生窗口/焦点切换，不推进阶段。
            if (phase == desired && armed) fail(QStringLiteral("已核阶段的窗口或焦点丢失"));
            return false;
        }
        if (desired != Phase::Main) {
            auto& saved = desired == Phase::Menu ? menuHwnd : dialogHwnd;
            if (!selfTest && saved && saved != v.other) { fail(QStringLiteral("次窗口句柄被替换")); return false; }
            saved = v.other;
            if (Values && !watching && desired == Phase::X) watchFields(v);
        }
        if (phase != desired || !armed) {
            phase = desired;
            armed = true;
            record(v, true);
        }
        return error.isEmpty();
    }

    bool eventFilter(QObject* object, QEvent* event) override {
        const auto type = event->type();
        if (type == QEvent::KeyPress || type == QEvent::KeyRelease) {
            // 每个来自窗口系统的键只在 QWindow 入站处计一次；忽略同一键的 QWidget 转发/冒泡。
            auto* receiver = qobject_cast<QWindow*>(object);
            if (!receiver) return !error.isEmpty();
            auto* key = static_cast<QKeyEvent*>(event);
            const bool down = type == QEvent::KeyPress;
            const auto v = view();
            const bool routeMain = receiver == w.windowHandle();
            const bool routeMenu = receiver == menu->windowHandle();
            const bool routeDialog = v.moving && receiver == v.box->windowHandle();
            const char* route = routeMain ? "main" : routeMenu ? "menu" : routeDialog ? "move" : "other";
            QJsonObject entry{{"ms", int(elapsed.elapsed())}, {"type", down ? "down" : "up"},
                {"qtKey", key->key()}, {"nativeVirtualKey", qint64(key->nativeVirtualKey())},
                {"nativeScanCode", qint64(key->nativeScanCode())}, {"nativeModifiers", qint64(key->nativeModifiers())},
                {"timestamp", QString::number(key->timestamp())}, {"modifiers", int(key->modifiers())},
                {"spontaneous", event->spontaneous()}, {"autoRepeat", key->isAutoRepeat()}, {"route", route},
                {"source", selfTest ? "qtest-offscreen" : "qt-window-system"}};
            const bool rightWindow = count == 0 ? routeMain : count <= 2 ? routeMain || routeMenu :
                count == 3 ? routeMain || routeMenu || routeDialog : routeDialog;
            if (!armed || finishing || elapsed.elapsed() >= SoftLimitMs || count >= int(Order.size()) ||
                key->key() != Order[count] || down != (count % 2 == 0) || !rightWindow ||
                key->modifiers() != Qt::NoModifier || key->isAutoRepeat() ||
                (!selfTest && (!event->spontaneous() || key->nativeVirtualKey() != uint(VirtualKeys[count]))) ||
                !observe(v) || (Values && count == 4 && phase != Phase::Filled)) {
                if (badInput.isEmpty()) badInput = entry;
                fail(QStringLiteral("意外、重复或来源/时序不符的键盘事件"));
                return true;
            }
            entry.insert("key", Names[count]);
            entry.insert("before", phaseName(phase));
            keys.append(entry);
            ++count;
            if (!Values && count == int(Order.size())) yUntil = elapsed.elapsed() + (selfTest ? 160 : HoldYMs);
            record(v, false); // 写在产品处理该事件前；此行不是下一阶段的就绪回执。
            return !error.isEmpty();
        }
        switch (type) {
        case QEvent::MouseButtonPress: case QEvent::MouseButtonRelease: case QEvent::MouseButtonDblClick:
        case QEvent::Wheel: case QEvent::TouchBegin: case QEvent::TabletPress: case QEvent::Drop:
        case QEvent::ContextMenu: case QEvent::Shortcut:
            fail(QStringLiteral("不允许的鼠标、输入法或额外动作 (%1)").arg(int(type)));
            return true;
        case QEvent::InputMethod: {
            const auto* input = static_cast<QInputMethodEvent*>(event);
            if (input->preeditString().isEmpty() && input->commitString().isEmpty() && !input->replacementLength())
                break; // 焦点切换导致的空输入法重置不是输入动作。
            fail(QStringLiteral("不允许输入法改写"));
            return true;
        }
        case QEvent::Close: {
            const auto v = view();
            // Qt 自己关闭已消费的 QMenu 时也会产生自发 Close，只拦主窗和模态框的外部关闭。
            const bool target = object == &w || object == w.windowHandle() ||
                (v.modal && (object == v.modal || object == v.modal->windowHandle()));
            if (!finishing && target && event->spontaneous()) {
                event->ignore();
                fail(QStringLiteral("不允许外部关闭窗口"));
                return true;
            }
            break;
        }
        default: break;
        }
        return false;
    }

    void finish(bool success) {
        finishing = true;
        const auto v = view();
        if (v.moving) {
            // 只拒绝已核身份的产品移动框，不投递 Escape，也绝不调用 accept()。
            connect(v.box, &QDialog::rejected, this, [this] { rejected = true; });
            v.box->reject();
        }
        // 等 T 的嵌套对话框事件循环和命令调用退栈，再检查收尾状态。
        QTimer::singleShot(0, this, [this, success] {
            auto after = view();
            const bool finalOk = success && error.isEmpty() && unchanged(after) && ready(after, Phase::End) && fixtureIsExact();
            if (finalOk) phase = Phase::End;
            else if (success) fail(QStringLiteral("退场后状态变化或输入副本摘要不符"));
            record(after, finalOk);
            sample.stop();
            qApp->exit(finalOk && error.isEmpty() ? 0 : 10);
        });
    }

    void tick() {
        if (finishing) return;
        if (elapsed.elapsed() >= SoftLimitMs) fail(QStringLiteral("等待键盘校准超时"));
        if (!preset && error.isEmpty()) {
            const auto& state = w.editSession();
            if ((loaded == 1 && state.document() && !view().pending)) {
                original = state.original();
                doc = state.document();
                revision = state.revision();
                if (canvas->selection() || move->isEnabled() || state.dirty() || state.canUndo() || state.canRedo() ||
                    !state.editable(Ft, revision)) fail(QStringLiteral("预选前的载入状态不符"));
                else {
                    canvas->setFocus();
                    preset = canvas->focusPrimitive(Ft);
                    presetChanges = selectionChanges;
                    if (!preset || !move->isEnabled()) fail(QStringLiteral("不能用公开接口建立预选条件"));
                }
            } else if (loaded > 1 || elapsed.elapsed() >= ReadyLimitMs) fail(QStringLiteral("单次载入未完成"));
        }
        const auto v = view();
        const bool isReady = preset && observe(v);
        if (!armed && elapsed.elapsed() >= ReadyLimitMs) fail(QStringLiteral("主窗口没有自然取得输入焦点"));
        record(v, isReady && error.isEmpty());
        if (!error.isEmpty()) { finish(false); return; }
        if (yUntil && elapsed.elapsed() >= yUntil) {
            if (!isReady || phase != (Values ? Phase::ValuesReady : Phase::Y)) fail(QStringLiteral("收尾前未核定 Y 焦点"));
            finish(error.isEmpty());
            return;
        }
        if (selfTest && isReady && (count == 0 || count == 2 || count == 3 || count == 4 ||
                                   (count == 6 && (testCase == "extra" || (Values && writes.size() == 1))))) {
            const int at = count;
            // 不在周期定时器的回调里进入 T 的嵌套循环，否则同一定时器可能不再回调。
            QTimer::singleShot(0, this, [this, at] {
                if (count == at && error.isEmpty() && !finishing) driveSelfTest(view());
            });
        }
    }

    void driveSelfTest(const View& v) {
        // 入口和平台双重约束；自检的 QTest 事件绝不作为现场证据。
        if (!selfTest || QApplication::platformName() != QStringLiteral("offscreen")) return;
        switch (count) {
        case 0: QTest::keyClick(w.windowHandle(), Qt::Key_M); break;
        case 2:
            if (testCase == "duplicate") QTest::keyClick(w.windowHandle(), Qt::Key_M);
            else QTest::keyPress(w.windowHandle(), Qt::Key_T); // 模态循环内的下一次采样负责抬起
            break;
        case 3: if (phase == Phase::X) QTest::keyRelease(v.box->windowHandle(), Qt::Key_T); break;
        case 4:
            if (Values && phase == Phase::X) {
                if (testCase == "early-tab") QTest::keyClick(v.box->windowHandle(), Qt::Key_Tab);
                else if (testCase == "wrong-field") v.y->setText("20");
                else v.x->setText(testCase == "wrong-value" ? "21" : "20");
            } else if (phase == Phase::Filled || (!Values && phase == Phase::X)) {
                QTest::keyClick(v.box->windowHandle(), Qt::Key_Tab);
            }
            break;
        case 6:
            if (Values && phase == Phase::Y) v.y->setText("15");
            else if (testCase == "extra") QTest::keyClick(v.box->windowHandle(), Qt::Key_Return);
            break;
        default: break;
        }
    }

    pt::MainWindow& w;
    QFile& out;
    const QElapsedTimer& elapsed;
    const bool selfTest;
    const QByteArray testCase;
    pt::BoardCanvas* canvas = nullptr;
    QMenu *menu = nullptr, *file = nullptr;
    QAction *move = nullptr, *open = nullptr, *save = nullptr, *close = nullptr;
    HWND mainHwnd = nullptr, menuHwnd = nullptr, dialogHwnd = nullptr;
    QTimer sample;
    Phase phase = Phase::Main;
    bool preset = false, armed = false, finishing = false, rejected = false;
    int loaded = 0, commands = 0, selectionChanges = 0, presetChanges = 0, count = 0;
    qint64 yUntil = 0;
    quint64 revision = 0;
    std::shared_ptr<const pt::BoardDocument> original, doc;
    bool watching = false;
    QJsonArray keys, writes;
    QJsonObject badInput;
    QString error, lastCommand;
};
} // namespace

int main(int argc, char** argv) {
    QElapsedTimer clock;
    clock.start();
    const Deadline deadline(std::chrono::steady_clock::now() + std::chrono::milliseconds(HardLimitMs));
    if (argc != 2) return 2;
    const QByteArray mode(argv[1]);
    const bool dry = mode == "--self-test";
    // 构造 QApplication 前拒绝错平台和参数；自检不会无意落到 Windows 插件。
    if ((!dry && mode != (Values ? "--external-values" : "--external-keys")) || qgetenv("QT_QPA_PLATFORM") != (dry ? "offscreen" : "windows")) return 2;
    const QByteArray dryCase = qgetenv("EX030_KEYS_SELFTEST_CASE");
    if (!dryCase.isEmpty() && (!dry || (dryCase != "duplicate" && dryCase != "extra" &&
        !(Values && (dryCase == "early-tab" || dryCase == "wrong-value" || dryCase == "wrong-field"))))) return 2;
    pt::test::FileDialogTestEnvironment env;
    if (!env.initialize(argc, argv) || QByteArray(qVersion()) != "6.12.0" ||
        QApplication::platformName() != (dry ? "offscreen" : "windows")) return 3;
    if (!fixtureIsExact()) return 4;
    QFile log(QStringLiteral("qt.jsonl"));
    if (!log.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return 5;
    qApp->setQuitOnLastWindowClosed(false);
    pt::MainWindow window;
    Probe probe(window, log, clock, dry, dryCase);
    return probe.initialize() ? qApp->exec() : 6;
}

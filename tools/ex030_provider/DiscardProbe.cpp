// EX-030 P2：校准产品放弃框、外部正常收尾与自然转场。
#include <QApplication>
#include <qt_windows.h>
#include "CommitFixture.h"
#include "FinishControl.h"
#include "ui/BoardCanvas.h"
#include "ui/MainWindow.h"

#include <QAccessible>
#include <QDir>
#include <QFutureWatcher>
#include <QInputMethodEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QThreadPool>
#include <QTimer>
#include <QWindow>
#include <QtTest/QTest>
#include <array>
#include <bcrypt.h>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <new>
#include <optional>
#include <thread>

#pragma comment(lib, "bcrypt.lib")

namespace {
constexpr int SampleMs = 40;
constexpr int SettleMs = 3'500;
constexpr int RetainMs = 2'600;
constexpr int HiddenMs = 4'100;
constexpr int SampleHoldMs = 12'000;
constexpr int SoftMs = 45'000;
constexpr int HardMs = 50'000;
constexpr int ContinuationHardMs = 240'000;
constexpr int ContinuationSoftMs = 239'000;
constexpr int ContinuationWaitMs = 120'000;
constexpr int ContinuationClickMs = 50'000;
constexpr int FinishHardMs = 125'000;
constexpr int FinishSoftMs = 124'000;
constexpr int FinishWaitMs = 55'000;
// 独立映像只接受延后显示入口；旧映像的后台窗契约不变。
#ifdef EX030_LATE_CONTROL
constexpr bool LateControl = true;
#else
constexpr bool LateControl = false;
#endif
constexpr int TransitionObserveMs = 1'500;
constexpr auto Expected = L"expected-continuation.json";
constexpr auto Continue = L"continue.json";
constexpr auto Consumed = L"continuation-consumed.json";
const pt::PrimitiveId Target{pt::PrimitiveKind::Track, 1};
enum class Phase { Business, Retained, Exit, Closed, End, Control };
constexpr std::array PhaseNames{"business", "retained", "exit", "closed", "end", "control"};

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

// 协议文件只允许单链接普通文件。读验证期间拒绝其他句柄改写或删除。
class ProtocolFile {
public:
    explicit ProtocolFile(HANDLE handle) : h(handle) {}
    ~ProtocolFile() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
    ProtocolFile(const ProtocolFile&) = delete;
    ProtocolFile& operator=(const ProtocolFile&) = delete;
    const HANDLE h;
};

bool absent(const wchar_t* name) {
    return GetFileAttributesW(name) == INVALID_FILE_ATTRIBUTES && GetLastError() == ERROR_FILE_NOT_FOUND;
}

std::optional<BY_HANDLE_FILE_INFORMATION> regular(HANDLE h) {
    BY_HANDLE_FILE_INFORMATION info{};
    if (h == INVALID_HANDLE_VALUE || GetFileType(h) != FILE_TYPE_DISK || !GetFileInformationByHandle(h, &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) || info.nNumberOfLinks != 1)
        return std::nullopt;
    return info;
}

bool sameFile(const BY_HANDLE_FILE_INFORMATION& a, const BY_HANDLE_FILE_INFORMATION& b) {
    return a.dwVolumeSerialNumber == b.dwVolumeSerialNumber && a.nFileIndexHigh == b.nFileIndexHigh &&
        a.nFileIndexLow == b.nFileIndexLow && CompareFileTime(&a.ftCreationTime, &b.ftCreationTime) == 0;
}

bool matches(HANDLE h, const QByteArray& bytes, const BY_HANDLE_FILE_INFORMATION* issued = nullptr) {
    const auto info = regular(h);
    if (!info || info->nFileSizeHigh || info->nFileSizeLow != DWORD(bytes.size()) || (issued &&
        (!sameFile(*info, *issued) || CompareFileTime(&info->ftLastWriteTime, &issued->ftLastWriteTime) != 0))) return false;
    LARGE_INTEGER start{};
    QByteArray data(bytes.size() + 1, Qt::Uninitialized);
    DWORD read = 0;
    return SetFilePointerEx(h, start, nullptr, FILE_BEGIN) && ReadFile(h, data.data(), DWORD(data.size()), &read, nullptr) &&
        read == DWORD(bytes.size()) && std::memcmp(data.constData(), bytes.constData(), read) == 0;
}

HANDLE openProtocol(const wchar_t* name, DWORD access = GENERIC_READ, DWORD share = FILE_SHARE_READ) {
    return CreateFileW(name, access, share, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
}

bool renameConsumed(HANDLE h) {
    const auto path = QDir::toNativeSeparators(QFileInfo(QString::fromWCharArray(Consumed)).absoluteFilePath()).toStdWString();
    const auto bytes = path.size() * sizeof(wchar_t);
    QByteArray buffer(sizeof(FILE_RENAME_INFO) + bytes, '\0');
    auto* info = new (buffer.data()) FILE_RENAME_INFO{};
    info->ReplaceIfExists = FALSE;
    info->FileNameLength = DWORD(bytes);
    std::memcpy(buffer.data() + offsetof(FILE_RENAME_INFO, FileName), path.c_str(), bytes + sizeof(wchar_t));
    // 直接按已锁定的原句柄改名；不覆盖、不复制、不按路径重新选择源文件。
    return SetFileInformationByHandle(h, FileRenameInfo, info, DWORD(buffer.size()));
}

// 只约束本进程；Qt 失去响应时不触碰外部窗口或进程。
class Deadline {
public:
    explicit Deadline(int hardMs) : worker([this, hardMs] {
        std::unique_lock<std::mutex> lock(mutex);
        if (!wake.wait_for(lock, std::chrono::milliseconds(hardMs), [this] { return done; })) std::_Exit(45);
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
    qint64 readyAt = 0, destroyedAt = 0;
    bool shown = false, driven = false;
    QString choice, title;
};

class Probe final : public QObject {
public:
    Probe(pt::MainWindow& w, QFile& log, bool dry, bool sampleOnly, bool continuation, bool finish, bool transition,
          qint64 startedAt, QByteArray testCase)
        : w(w), log(log), dry(dry), sampleOnly(sampleOnly), continuation(continuation), transition(transition),
          continuationSoftAt(startedAt + ContinuationSoftMs),
          finishSoftAt(startedAt + (transition ? ContinuationSoftMs : FinishSoftMs)), testCase(std::move(testCase)) {
        if (finish || transition) finishControl.emplace();
        if (finish) phase = Phase::Control;
    }
    ~Probe() override { finishing = true; qApp->removeEventFilter(this); }

    bool initialize() {
        canvas = w.findChild<pt::BoardCanvas*>("boardCanvas");
        if (!canvas) return false;
        connect(qApp, &QApplication::focusChanged, this, [this](QWidget* old, QWidget* next) {
            if (finishing || !error.isEmpty()) return;
            if (finishControl && phase == Phase::Control && finishControl->readyAt && old != next &&
                next != finishControl->finish) fail("控制窗就绪后正常收尾按钮失去焦点");
            auto& p = prompt();
            if (waitingContinuation() && old != next && next != p.cancel) fail("续行前默认取消按钮失去焦点");
            if (finishing || sampleCancelling || !error.isEmpty() || !p.readyAt || p.finished || p.released || !p.box) return;
            if (!sampleOnly && !p.shifts && !p.pressed && old == p.cancel && next == p.discard && modalState(p)) {
                ++p.shifts;
                record("button-focus");
            } else if (old != next) fail("放弃框就绪后焦点发生非预期变化");
        });
        connect(&w, &pt::MainWindow::commandInvoked, this, [this](const QString&) { fail("出现非计划产品命令"); });
        connect(&w, &pt::MainWindow::boardLoadFinished, this, [this](bool) { fail("出现非计划异步读取"); });
        qApp->installEventFilter(this);
        if (!transition || LateControl) {
            w.show();
            main = handle(&w);
        }
        if (((!transition || LateControl) && !main) || !error.isEmpty() || !w.inspectFile(path)) {
            fail("未能载入唯一 A.PCB"); record("failed"); return false;
        }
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
        if (finishControl) {
            transitionAt = ms();
            bindFinishControl();
        }
        if (LateControl) {
            if (!controlAbsent()) fail("主窗准备时控制窗已创建");
            record("main-shown");
        } else if (finishControl) {
            finishControl->window.show();
            control = handle(&finishControl->window);
            if (!control || control == main) fail("控制窗没有独立句柄");
            if (transition) {
                record("control-shown");
                if (error.isEmpty()) {
                    w.show();
                    main = handle(&w);
                    if (!main || main == control || !finishControl->initialShowsComplete()) fail("两个窗口未依次各显示一次");
                    record("main-shown");
                }
            }
        }
        record("prepared");
        if (!finishControl) transitionAt = ms();
        else if (dry && !transition && testCase == "early-finish") finishControl->finish->click();
        sample.setTimerType(Qt::PreciseTimer);
        connect(&sample, &QTimer::timeout, this, [this] { tick(); });
        sample.start(SampleMs);
        soft.setSingleShot(true);
        soft.setTimerType(Qt::PreciseTimer);
        connect(&soft, &QTimer::timeout, this, [this] { fail("等待放弃验证超时"); stop(false, "timeout"); });
        soft.start(finishControl ? int(qMax(qint64(1), finishSoftAt - ms())) :
                   continuation ? int(qMax(qint64(1), continuationSoftAt - ms())) : SoftMs);
        return true;
    }

private:
    Prompt& prompt() {
        if (phase == Phase::Control) return noPrompt;
        return prompts[phase == Phase::Business || phase == Phase::Retained || sampleOnly ? 0 : 1];
    }
    int expectedLifetimes() const { return finishControl && !transition ? 1 : 2; }
    bool firstRetained() const {
        return continuation && consumedFile && innerCalls == 1 && outerCalls == 1 && innerResult == false &&
            outerResult == false && discarded(prompts[0]);
    }
    bool waitingContinuation() const {
        return continuation && !finishing && phase == Phase::Business && prompts[0].shown && !innerResult.has_value();
    }
    void fail(const QString& why) { if (error.isEmpty()) error = why; }
    bool pending() const {
        return !w.findChildren<QFutureWatcherBase*>().isEmpty() ||
            (finishControl && QThreadPool::globalInstance()->activeThreadCount() != 0);
    }
    bool boardState() const {
        const auto& s = w.editSession();
        return working && s.document() == working && s.original() == original && canvas->document() == working.get() &&
            tracks(*s.document()) == geometry && s.revision() == 3 && s.dirty() && s.canUndo() && !s.canRedo() &&
            !canvas->selection() && !pending();
    }
    bool mainLive() const { return handle(&w) == main && (dry || sameThread(main)); }
    bool controlGone() const {
        return finishControl && control && (dry ? !finishControl->window.windowHandle() ||
            !finishControl->window.windowHandle()->handle() : !IsWindow(control));
    }
    bool controlVisible() const { return finishControl && finishControl->window.isVisible(); }
    bool controlAbsent() const {
        return !showAllowed && !control && !finishControl->shows && !handle(&finishControl->window) &&
            !controlVisible() && finishControl->mainShows == 1;
    }
    bool panelExpected() const {
        return LateControl && !showAllowed ? controlAbsent() : controlLive();
    }
    bool controlLive() const {
        if (!finishControl || !control || control == main) return false;
        const auto& c = *finishControl;
        return c.shows == 1 && !c.window.parentWidget() && c.window.isWindow() && c.window.size() == QSize(500, 250) &&
            handle(&c.window) == control && controlVisible() && c.proceed->isVisible() && !c.proceed->isEnabled() &&
            c.finish->isVisible() && c.finish->isEnabled() && (dry ||
                (sameThread(control) && IsWindowVisible(control) && !GetWindow(control, GW_OWNER)));
    }
    bool controlState() const {
        if (!controlLive() || (transition && !firstRetained()) || !boardState() || !mainLive() || !w.isVisible() ||
            QApplication::activeModalWidget() || !knownWindows()) return false;
        const auto& c = *finishControl;
        return c.window.isActiveWindow() && c.window.focusWidget() == c.finish && QApplication::focusWidget() == c.finish &&
            (dry || (IsWindowVisible(main) && IsWindowEnabled(main) && !GetWindow(main, GW_OWNER) &&
                IsWindowEnabled(control) && GetForegroundWindow() == control && GetFocus() == control));
    }
    bool mainGone() const {
        return dry ? !w.windowHandle() || !w.windowHandle()->handle() : !IsWindow(main);
    }
    bool gone(const Prompt& p) const {
        return p.life && p.hwnd && p.destroyed == 1 && !p.box && !p.discard && !p.cancel && (dry || !IsWindow(p.hwnd));
    }
    bool knownWindows(const Prompt* p = nullptr) const {
        if (QApplication::activePopupWidget()) return false;
        for (auto* top : QApplication::topLevelWidgets())
            if (top->isVisible() && top != &w && (!p || top != p->box) &&
                (!finishControl || top != &finishControl->window)) return false;
        if (dry) return true;
        struct Allowed { HWND main, other, control; bool unexpected = false; } allowed{main, p ? p->hwnd : nullptr, control};
        // 回调只枚举本 GUI 线程。正常关闭后也允许无线程窗口。
        EnumThreadWindows(GetCurrentThreadId(), [](HWND hwnd, LPARAM data) -> BOOL {
            auto& a = *reinterpret_cast<Allowed*>(data);
            a.unexpected = IsWindowVisible(hwnd) && hwnd != a.main && hwnd != a.other && hwnd != a.control;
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
    bool businessStartState() const {
        if (LateControl) return mainState() && controlAbsent();
        return mainState() && (!transition || (controlLive() && finishControl->initialShowsComplete() &&
            !finishControl->window.isActiveWindow() && (dry || IsWindowEnabled(control))));
    }
    bool modalState(const Prompt& p) const {
        return boardState() && mainLive() && w.isVisible() && (!finishControl || panelExpected()) &&
            p.box && p.box->parentWidget() == &w && p.box->isVisible() &&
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
    bool finishTime(qint64 now, bool externalWait = true) {
        if (now <= 0 || now < lastQpc / 10000 || now < transitionAt) { fail("收尾时钟不可用或倒退"); return false; }
        if (now >= finishSoftAt) { fail("正常收尾总期限已到"); return false; }
        if (externalWait && (phase == Phase::Control || phase == Phase::Exit) && now - transitionAt >= FinishWaitMs) {
            fail(phase == Phase::Control ? "等待外部正常收尾超时" : "等待退场框外部放弃超时");
            return false;
        }
        return true;
    }
    bool promptClickTime(const Prompt& p, qint64 now) {
        if (!continuation || (transition && phase == Phase::Exit)) return !finishControl || finishTime(now);
        if (now >= continuationSoftAt || (p.readyAt && now - p.readyAt >= ContinuationClickMs)) {
            fail("等待外部点击放弃按钮超时"); return false;
        }
        return true;
    }
    bool discarded(const Prompt& p) const {
        return p.shown && p.readyAt && p.pressed == 1 && p.released == 1 && p.clicked == 1 && p.finished == 1 &&
            p.choice == "discard" && gone(p);
    }
    bool mainClosedState() const {
        // Qt 6.12 正常关闭可释放原生表面；保留隐藏的产品对象，不重建 HWND。
        const auto current = handle(&w);
        return boardState() && w.isHidden() && !QApplication::activeModalWidget() && knownWindows() &&
            ((!finishControl || transition) ? gone(prompts[0]) : lifetimes == 1) &&
            discarded(prompts[1]) && (!current || current == main) &&
            (mainGone() || (mainLive() && (dry || !IsWindowVisible(main))));
    }
    bool closedState() const {
        if (!mainClosedState()) return false;
        if (!finishControl) return true;
        const auto& c = *finishControl;
        const auto current = handle(&c.window);
        return c.closeEvents == 1 && c.window.isHidden() && (!current || current == control) &&
            (controlGone() || (current == control && (dry || !IsWindowVisible(control))));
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
        const char* focus = !f ? "none" : finishControl && f == finishControl->finish ? "finish" :
            f == p.cancel ? "cancel" : f == p.discard ? "discard" : f == canvas ? "canvas" : "none";
        const auto category = [this, &p](HWND hwnd) {
            return !hwnd ? "none" : hwnd == main ? "main" : hwnd == control ? "control" : hwnd == p.hwnd ? "other" : "outside";
        };
        // 离屏收尾使用 Qt 逻辑激活和焦点，不查询桌面前景或本地 HWND 焦点。
        const auto front = dry ? (finishControl ? handle(QApplication::activeWindow()) : nullptr) : GetForegroundWindow();
        const auto local = dry ? (finishControl && f ? handle(f->window()) : nullptr) : GetFocus();
        QJsonObject row{{"mode",LateControl ? "external-late" : transition ? "external-transition" : finishControl ? "external-finish" :
                sampleOnly && !dry ? "sample-discard" : "external-discard"},
            {"platform",QApplication::platformName()},{"selfTest",dry},{"pid",QCoreApplication::applicationPid()},
            {"thread",qint64(GetCurrentThreadId())},{"main",id(main)},{"other",id(p.hwnd)},{"qpc",now},{"ms",now/10000},
            {"phase",PhaseNames[size_t(phase)]},{"event",event},{"ready",ready && error.isEmpty()},
            {"valid",error.isEmpty()},{"error",error},{"focus",focus},{"dirty",s.dirty()},{"undo",s.canUndo()},
            {"redo",s.canRedo()},{"revision",qint64(s.revision())},{"selected",canvas->selection().has_value()},
            {"pending",pending()},{"tracks",s.document() ? tracks(*s.document()) : QJsonArray{}},
            {"gone",gone(p)},{"down",p.discard && p.discard->isDown()},
            {"front",category(front)},{"local",category(local)},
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
        if (finishControl) {
            const auto& c = *finishControl;
            if (LateControl) row.insert("controlShows", c.shows);
            row.insert("control", id(control));
            row.insert("controlCurrent", id(handle(&c.window)));
            row.insert("controlVisible", controlVisible());
            row.insert("controlGone", controlGone());
            row.insert("finishPressed", c.pressed);
            row.insert("finishReleased", c.released);
            row.insert("finishClicked", c.clicked);
            row.insert("drained", c.drained);
            row.insert("state", phase == Phase::Control && !c.readyAt && !ready ? "preparing" :
                phase == Phase::Control ? "verified" : PhaseNames[size_t(phase)]);
            row.insert("reason", QByteArrayView(event) == "stop" ? "user-stop" : "");
        }
        const auto line = QJsonDocument(row).toJson(QJsonDocument::Compact) + '\n';
        if (log.write(line) != line.size() || !log.flush()) fail("无法写入或刷新 Qt 记录");
        return now / 10000;
    }

    void bindFinishControl() {
        auto& c = *finishControl;
        const auto check = [this, &c](const char* event, bool sequence) {
            if (!error.isEmpty() || phase != Phase::Control || !c.readyAt || c.userStop || !sequence ||
                !finishTime(ms()) || !controlState() || (transition && !continuationArtifacts()))
                fail("正常收尾按钮的阶段、次序或焦点不符");
            record(event);
            if (!error.isEmpty()) c.finish->blockSignals(true);
        };
        connect(c.proceed, &QPushButton::pressed, this, [this] { fail("错误的控制窗按钮"); record("unexpected-control"); });
        connect(c.proceed, &QPushButton::released, this, [this] { fail("错误的控制窗按钮"); record("unexpected-control"); });
        connect(c.proceed, &QPushButton::clicked, this, [this] { fail("错误的控制窗按钮"); record("unexpected-control"); });
        connect(c.finish, &QPushButton::pressed, this, [&c, check] {
            ++c.pressed;
            check("finish-pressed", c.pressed == 1 && !c.released && !c.clicked && c.finish->isDown());
        });
        connect(c.finish, &QPushButton::released, this, [&c, check] {
            ++c.released;
            check("finish-released", c.pressed == 1 && c.released == 1 && !c.clicked && !c.finish->isDown());
        });
        connect(c.finish, &QPushButton::clicked, this, [this, &c, check] {
            ++c.clicked;
            check("finish-clicked", c.pressed == 1 && c.released == 1 && c.clicked == 1 && !c.finish->isDown());
            if (!error.isEmpty()) return;
            c.userStop = true;
            record("stop");
            // 不在 Invoke 的信号栈上关闭；下一轮再次验证焦点、在途和夹具。
            QTimer::singleShot(0, this, [this] { runClose(); });
        });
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
            if (!error.isEmpty() || sampleOnly || !p.readyAt || p.pressed != 1 || !actionState(p) || !p.discard->isDown() ||
                !promptClickTime(p, ms()) || (continuation && !continuationArtifacts())) {
                p.discard->blockSignals(true);
                fail("放弃按钮按下的阶段、原框或焦点不符");
            }
            record("pressed");
            if (!error.isEmpty()) p.discard->blockSignals(true);
        });
        connect(p.discard, &QPushButton::released, this, [this, &p] {
            ++p.released;
            if (!error.isEmpty() || p.pressed != 1 || p.released != 1 || !actionState(p) || p.discard->isDown() ||
                !promptClickTime(p, ms()) || (continuation && !continuationArtifacts())) {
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
            p.destroyedAt = record("destroyed");
        });
    }

    bool guardFinishWindow(QObject* receiver, QEvent* e) {
        auto& c = *finishControl;
        const auto& p = prompt();
        const bool atControl = receiver == &c.window || receiver == c.window.windowHandle();
        const bool atMain = receiver == &w || receiver == w.windowHandle();
        const bool atBox = p.box && (receiver == p.box || receiver == p.box->windowHandle());
        switch (e->type()) {
        case QEvent::Show: {
            if (LateControl) {
                if (receiver == &c.window && (++c.shows != 1 || !showAllowed || phase != Phase::Retained ||
                        c.mainShows != 1 || !firstRetained())) fail("控制窗提前或重复显示");
                if (receiver == &w && (++c.mainShows != 1 || phase != Phase::Business || c.shows))
                    fail("主窗重复或乱序显示");
                break;
            }
            const auto start = transition ? Phase::Business : Phase::Control;
            if (receiver == &c.window && (++c.shows != 1 || phase != start || (transition && c.mainShows)))
                fail("控制窗重复或乱序显示");
            if (receiver == &w && (++c.mainShows != 1 || phase != start || (transition && c.shows != 1)))
                fail("主窗重复或乱序显示");
            break;
        }
        case QEvent::WinIdChange: {
            if (LateControl && receiver == &c.window && !showAllowed) fail("业务后验前创建了控制窗句柄");
            const auto replace = [](HWND saved, HWND current, bool allowLoss) {
                return saved && current != saved && (current || !allowLoss);
            };
            if ((receiver == &c.window && replace(control, handle(&c.window), c.closeEvents == 1)) ||
                (receiver == &w && replace(main, handle(&w), closeEvents == 1 && p.released == 1)) ||
                (p.box && receiver == p.box && replace(p.hwnd, handle(p.box), p.released == 1)))
                fail("收尾窗口的原生句柄消失或换代");
            break;
        }
        case QEvent::Hide:
            if ((atControl && !c.closeEvents) || (atMain && !(closeEvents == 1 && p.released == 1)) ||
                (atBox && !p.released)) fail("收尾窗口提前隐藏");
            break;
        case QEvent::WindowDeactivate:
            if ((atControl && phase == Phase::Control && c.readyAt) || (atBox && p.readyAt && !p.released))
                fail("原收尾窗口失去活动状态");
            break;
        case QEvent::Close:
            if (!atControl) break;
            if (c.closeInFlight && !c.closeEvents && receiver == c.window.windowHandle() && !c.windowCloseEvents)
                ++c.windowCloseEvents;
            else if (c.closeInFlight && !c.closeEvents && receiver == &c.window) ++c.closeEvents;
            else { e->ignore(); fail("计划外的控制窗关闭"); return true; }
            break;
        default: break;
        }
        return false;
    }

    bool eventFilter(QObject* receiver, QEvent* event) override {
        if (finishControl && !finishing && guardFinishWindow(receiver, event)) return true;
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
            if (auto* widget = qobject_cast<QWidget*>(receiver); widget && widget != &w && widget->isWindow() &&
                (!finishControl || widget != &finishControl->window)) {
                auto* box = qobject_cast<QMessageBox*>(widget);
                if (box && ((phase == Phase::Business && outerInFlight) || (phase == Phase::Exit && closeInFlight)))
                    bind(box, prompt());
                else fail("出现未知顶层窗口");
            }
            break;
        case QEvent::Hide: case QEvent::WindowDeactivate: {
            const auto& p = prompts[0];
            if (waitingContinuation() && p.box && (receiver == p.box || receiver == p.box->windowHandle()))
                fail("续行前原框被隐藏或失去活动状态");
            break;
        }
        case QEvent::ApplicationStateChange:
            if (!dry && !finishing && (waitingContinuation() ||
                (prompt().readyAt && prompt().box && !prompt().released && !sampleCancelling) ||
                (phase == Phase::Retained && retainedAt) || (finishControl && phase == Phase::Control && finishControl->readyAt)) &&
                QApplication::applicationState() != Qt::ApplicationActive)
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
        if (!businessStartState() || !boardState()) { fail("同步重读前主窗、后台控制窗或工作副本变化"); return; }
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
        if (dry && !transition && QApplication::platformName() == "offscreen") w.activateWindow();
    }
    void runClose() {
        if (finishing || !error.isEmpty()) return;
        if (finishControl) {
            auto& c = *finishControl;
            if (!c.userStop || phase != Phase::Control || closeCalls || c.pressed != 1 || c.released != 1 || c.clicked != 1 ||
                !finishTime(ms()) || !controlState() || (transition && !continuationArtifacts()) ||
                !fixture() || !QThreadPool::globalInstance()->waitForDone(0) || pending()) {
                fail("正常收尾排空或关窗前置条件不符"); return;
            }
            c.drained = true;
        } else if (sampleOnly || !retainedAt || !mainState() || !boardState() || !gone(prompts[0]) || !fixture()) {
            fail("正常退场的前置条件不符"); return;
        }
        phase = Phase::Exit;
        ++closeCalls;
        closeInFlight = true;
        transitionAt = ms();
        record("close-start");
        if (finishControl && !error.isEmpty()) { closeInFlight = false; return; }
        closeResult = w.close();
        closeInFlight = false;
        if (finishControl && finishing) return; // 失败退出会令模态循环退栈，不再执行任何关闭。
        if (!*closeResult || closeEvents != 1 || lifetimes != expectedLifetimes() || !mainClosedState() || !fixture() ||
            (transition && !continuationArtifacts()))
            fail("正常关闭结果不符");
        record("close-result");
        if (!error.isEmpty()) return;
        if (finishControl) {
            auto& c = *finishControl;
            if (!controlLive() || !finishTime(ms(), false)) { fail("主窗关闭后未保留原控制窗"); return; }
            record("control-close-start");
            if (!error.isEmpty()) return;
            c.closeInFlight = true;
            const bool closed = c.window.close();
            c.closeInFlight = false;
            if (!closed || !closedState()) fail("控制窗没有正常关闭");
            record("control-close-result");
        }
        if (error.isEmpty()) phase = Phase::Closed;
    }
    void inspectInner(Prompt& p) {
        if (continuation && (!error.isEmpty() || !continuationWindow(p) || !continuationTime())) return;
        ++innerCalls;
        record("inner-read-start");
        if (continuation && !error.isEmpty()) return;
        innerResult = w.inspectFile(path);
        if (*innerResult || lifetimes != 1 || innerCalls != 1 ||
            !modalState(p) || !focusAt(p, p.cancel) || !p.cancel->isDefault())
            fail("同一 A 的重入未同步拒绝、原框被替换或出现额外框");
        record("inner-read-result");
    }
    bool continuationWindow(const Prompt& p) {
        if (lifetimes == 1 && p.life == 1 && !p.pressed && !p.finished && modalState(p) && p.box->isActiveWindow() &&
            focusAt(p, p.cancel) && p.cancel->isDefault() && !p.discard->isDown()) return true;
        fail("续行不在同一活动原框或默认取消焦点已变化");
        return false;
    }
    bool continuationTime() {
        const auto now = ms();
        if (now < continuationUntil && now < continuationSoftAt) return true;
        fail("首框续行期限已到");
        return false;
    }
    bool continuationFilesClear() {
        if (absent(Expected) && absent(Continue) && absent(Consumed)) return true;
        fail("预置了续行协议文件或无法确认路径为空");
        return false;
    }
    bool publishContinuation() {
        if (!continuationFilesClear()) return false;
        QByteArray nonce(16, Qt::Uninitialized);
        FILETIME created{}, exited{}, kernel{}, user{};
        if (BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(nonce.data()), ULONG(nonce.size()),
                            BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0 ||
            !GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) {
            fail("无法获取续行随机数或进程创建时刻"); return false;
        }
        const auto birth = (quint64(created.dwHighDateTime) << 32) | created.dwLowDateTime;
        const auto bytes = QJsonDocument(QJsonObject{{"nonce", QString::fromLatin1(nonce.toHex())},
            {"pid", QCoreApplication::applicationPid()}, {"birth", QString::number(birth)},
            {"scenario", LateControl ? "p2-late" : transition ? "p2-transition" : "p2-continuation"}}).toJson(QJsonDocument::Compact);
        std::optional<BY_HANDLE_FILE_INFORMATION> createdFile;
        {
            const ProtocolFile file(CreateFileW(Expected, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr));
            DWORD written = 0;
            if (regular(file.h) && WriteFile(file.h, bytes.constData(), DWORD(bytes.size()), &written, nullptr) &&
                written == DWORD(bytes.size()) && FlushFileBuffers(file.h)) createdFile = regular(file.h);
        }
        const ProtocolFile file(openProtocol(Expected));
        expectedFile = regular(file.h);
        if (!createdFile || !expectedFile || !sameFile(*createdFile, *expectedFile) || !matches(file.h, bytes) ||
            !absent(Continue) || !absent(Consumed)) {
            fail("无法独占发布预期续行文件，或续行文件被预置或改写"); return false;
        }
        expectedBytes = bytes;
        return true;
    }
    bool continuationArtifacts() {
        const ProtocolFile expected(openProtocol(Expected));
        if (!expectedFile || !matches(expected.h, expectedBytes, &*expectedFile)) {
            fail("预期续行文件已被替换或改写"); return false;
        }
        if (!consumedFile) {
            if (absent(Consumed)) return true;
            fail("续行回执已被预置"); return false;
        }
        const ProtocolFile consumed(openProtocol(Consumed));
        if (!absent(Continue) || !matches(consumed.h, expectedBytes, &*consumedFile)) {
            fail("续行重放或消费回执已被替换或改写"); return false;
        }
        return true;
    }
    void awaitContinuation(Prompt& p) {
        if (!continuationWindow(p) || !continuationTime()) return;
        if (expectedBytes.isEmpty()) {
            if (!publishContinuation() || !continuationWindow(p) || !continuationTime()) return;
            record("await-continuation");
            if (dry && testCase == "continuation-focus-loss")
                QTimer::singleShot(250, this, [this] {
                    if (waitingContinuation() && prompts[0].cancel) prompts[0].cancel->clearFocus();
                });
            return;
        }
        if (absent(Continue)) { record("await-continuation"); return; }
        const ProtocolFile expected(openProtocol(Expected));
        const ProtocolFile token(openProtocol(Continue, GENERIC_READ | DELETE));
        const auto received = regular(token.h);
        if (!received || !expectedFile || !matches(expected.h, expectedBytes, &*expectedFile) || !matches(token.h, expectedBytes)) {
            fail("续行令牌字节不符、不可独占验证或预期文件已改变"); return;
        }
        if (!continuationWindow(p) || !continuationTime()) return;
        if (!renameConsumed(token.h)) { fail("续行回执无法原子改名且不覆盖"); return; }
        const ProtocolFile receipt(openProtocol(Consumed, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE));
        consumedFile = regular(receipt.h);
        if (!consumedFile || !sameFile(*received, *consumedFile) || !matches(receipt.h, expectedBytes, &*received) || !absent(Continue)) {
            fail("续行改名后同一文件、字节或无重放复核失败"); return;
        }
        if (!continuationWindow(p) || !continuationTime()) return;
        record("continuation-consumed");
        if (error.isEmpty() && absent(Continue)) inspectInner(p);
        else fail("记录消费后检测到续行重放");
    }
    void inspectPrompt(Prompt& p, qint64 now) {
        if (!p.shown) {
            if (p.box && !p.hwnd) p.hwnd = handle(p.box);
            if (p.hwnd && (p.hwnd == main || p.hwnd == control || (phase == Phase::Exit && p.hwnd == prompts[0].hwnd))) {
                fail("对话框复用了主窗或首框句柄"); return;
            }
            if (!p.hwnd || !modalState(p) || !focusAt(p, p.cancel) || !p.cancel->isDefault()) {
                if (now - transitionAt >= SettleMs) fail("原框未自然就绪或未默认聚焦取消");
                return;
            }
            p.shown = true;
            record("shown");
            if (phase == Phase::Business && continuation) {
                // 下一次采样再发布预期；原框和取消焦点在两次采样间不得变化。
                continuationUntil = now + ContinuationWaitMs;
                return;
            }
        }
        if (phase == Phase::Business && !innerResult.has_value()) {
            if (continuation) awaitContinuation(p);
            else inspectInner(p);
            if (!innerResult.has_value()) return;
        }
        // 上面的 shown 已记新 QPC；收尾守卫不能拿本次 tick 开头的旧值与它比较。
        if (!error.isEmpty() || p.released || p.finished || !promptClickTime(p, finishControl ? ms() : now)) return;
        if (!actionState(p) || p.discard->isDown() != (p.pressed == 1) ||
            ((!finishControl || transition) && phase == Phase::Exit && !gone(prompts[0]))) {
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
        if (finishControl) {
            if (testCase == "exit-timeout") return;
            if (testCase == "early-box-close") { p.box->close(); return; }
            invokeSelfTest(testCase == "cancel-exit" ? p.cancel.data() : p.discard.data());
            return;
        }
        if (testCase == "extra-input" && phase == Phase::Business) { QTest::keyClick(p.box, Qt::Key_Return); return; }
        const bool cancel = (testCase == "cancel-business" && phase == Phase::Business) ||
            (testCase == "cancel-exit" && phase == Phase::Exit);
        if (!cancel && testCase != "no-button-focus") p.discard->setFocus(Qt::OtherFocusReason);
        invokeSelfTest(cancel ? p.cancel.data() : p.discard.data());
    }
    void invokeSelfTest(QPushButton* b) {
        if (!dry || QApplication::platformName() != "offscreen") return;
        auto* iface = QAccessible::queryAccessibleInterface(b);
        auto* act = iface ? iface->actionInterface() : nullptr;
        if (act) act->doAction(QAccessibleActionInterface::pressAction());
        else fail("没有离屏按钮自检接口");
    }
    void showAfterBusiness() {
        const auto& p = prompts[0];
        if (!controlAbsent() || !firstRetained() || !p.destroyedAt || lifetimes != 1 || outerInFlight ||
            !boardState() || !fixture() || !continuationArtifacts() || QApplication::activeModalWidget() ||
            !mainLive() || !w.isVisible() || !knownWindows() || ms() - p.destroyedAt >= TransitionObserveMs) {
            fail("首次显示前业务后验失败或超时"); return;
        }
        record("business-verified");
        if (!error.isEmpty() || ms() - p.destroyedAt >= TransitionObserveMs) {
            fail("首次显示前记录超时"); return;
        }
        showAllowed = true;
        finishControl->window.show();
        control = handle(&finishControl->window);
        if (!controlLive() || control == p.hwnd || !finishControl->initialShowsComplete())
            fail("未取得独立的新控制窗");
        record("control-shown");
    }
    void inspectNaturalTransition() {
        const auto& p = prompts[0];
        if (!firstRetained() || !p.destroyedAt || !controlLive() || !mainLive() || !w.isVisible() ||
            QApplication::activeModalWidget() || !knownWindows()) {
            fail("自然转场中首框、原窗口或工作副本状态变化"); return;
        }
        if (ms() - p.destroyedAt >= TransitionObserveMs) {
            fail("首框销毁后 1500 ms 内控制窗未自然取得前景和正常收尾焦点"); return;
        }
        const bool observed = controlState();
        if (ms() - p.destroyedAt >= TransitionObserveMs) {
            fail("首框销毁后 1500 ms 内控制窗未自然取得前景和正常收尾焦点"); return;
        }
        if (!observed) { record("sample"); return; }
        transitionAt = record("verified");
        if (transitionAt - p.destroyedAt >= TransitionObserveMs)
            fail("自然前景记录已超出 1500 ms 观察期限");
        if (error.isEmpty()) phase = Phase::Control;
    }
    void inspectFinishControl(qint64 now) {
        auto& c = *finishControl;
        if (!controlState()) {
            if (transition || c.readyAt || now - transitionAt >= SettleMs) fail("控制窗未自然就绪或原控制窗状态变化");
            return;
        }
        if (c.finish->isDown() != (c.pressed == 1 && !c.released)) { fail("控制窗按钮状态变化"); return; }
        if (c.pressed) { record("sample"); return; }
        const auto at = record("ready", true);
        if (!c.readyAt) c.readyAt = at;
        if (dry && !c.driven) {
            c.driven = true;
            QTimer::singleShot(0, this, [this] { driveFinishControl(); });
        }
    }
    void driveFinishControl() {
        if (!dry || QApplication::platformName() != "offscreen" || !error.isEmpty() || finishing) return;
        auto& c = *finishControl;
        if (!c.readyAt || !controlState()) { fail("离屏自检失去原控制窗"); return; }
        if (testCase == "control-timeout") return;
        if (testCase == "extra-input") { QTest::keyClick(c.finish, Qt::Key_Return); return; }
        if (testCase == "early-control-close") { c.window.close(); return; }
        if (testCase == "early-main-close") { w.close(); return; }
        if (testCase == "control-focus-loss") { c.finish->clearFocus(); return; }
        if (testCase == "early-control-hide") { c.window.hide(); return; }
        if (testCase == "wrong-button") {
            QMetaObject::invokeMethod(c.proceed, "clicked", Qt::DirectConnection, Q_ARG(bool, false));
            return;
        }
        if (testCase == "duplicate-finish") { c.finish->click(); c.finish->click(); return; }
        invokeSelfTest(c.finish);
    }

    void stop(bool success, const char* event) {
        finishing = true;
        sample.stop(); soft.stop();
        if (success) phase = Phase::End;
        record(event, success);
        // 收尾专项失败只以非零码退栈，不替用户操作按钮，也不重试关闭。
        // 旧模式保留只退自己的已识别原框的行为。
        if (!finishControl && !success && prompt().box && QApplication::activeModalWidget() == prompt().box) prompt().box->reject();
        qApp->exit(success && error.isEmpty() ? 0 : 10);
    }
    void tick() {
        if (finishing) return;
        const auto now = ms();
        if (error.isEmpty() && !boardState()) fail("工作副本、历史或挂起状态变化");
        if (error.isEmpty() && finishControl) finishTime(now);
        if (error.isEmpty() && transition && phase <= Phase::Retained && !panelExpected()) fail("控制窗生命周期不符");
        if (error.isEmpty() && continuation) {
            if (expectedBytes.isEmpty()) continuationFilesClear();
            else continuationArtifacts();
        }
        if (error.isEmpty()) {
            switch (phase) {
            case Phase::Control: inspectFinishControl(now); break;
            case Phase::Business:
                if (!outerQueued && businessStartState()) {
                    if (transition) record(LateControl ? "main-only" : "background");
                    outerQueued = true;
                    // 不在周期定时器的栈上进入 exec()；内层模态循环仍需重复采样。
                    QTimer::singleShot(0, this, [this] { runOuter(); });
                } else if (outerInFlight) inspectPrompt(prompts[0], now);
                else if (!outerQueued && now - transitionAt >= SettleMs)
                    fail(transition ? "主窗未自然取得焦点或控制窗未在后台" : "主窗未自然取得焦点");
                break;
            case Phase::Retained:
                if (LateControl && !showAllowed) { showAfterBusiness(); break; }
                if (transition) { inspectNaturalTransition(); break; }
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
    const bool dry, sampleOnly, continuation, transition;
    const qint64 continuationSoftAt, finishSoftAt;
    const QByteArray testCase;
    QByteArray expectedBytes;
    std::optional<BY_HANDLE_FILE_INFORMATION> expectedFile, consumedFile;
    const QString path = QFileInfo("A.PCB").absoluteFilePath();
    pt::BoardCanvas* canvas = nullptr;
    std::shared_ptr<const pt::BoardDocument> original, before, working;
    QJsonArray geometry;
    std::array<Prompt, 2> prompts;
    Prompt noPrompt;
    Phase phase = Phase::Business;
    HWND main = nullptr, control = nullptr;
    std::optional<FinishControl> finishControl;
    QTimer sample, soft;
    QString error;
    std::optional<bool> innerResult, outerResult, closeResult;
    qint64 lastQpc = 0, transitionAt = 0, retainedAt = 0, closedAt = 0, continuationUntil = 0;
    int outerCalls = 0, innerCalls = 0, closeCalls = 0, lifetimes = 0, closeEvents = 0, windowCloseEvents = 0;
    bool outerQueued = false, outerInFlight = false, closeQueued = false, closeInFlight = false;
    bool showAllowed = false;
    bool finishing = false, sampleCancelling = false;
};
} // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const QByteArray mode(argv[1]);
    const bool finish = mode == "--external-finish" || mode == "--self-test-finish";
    if (LateControl && mode != "--external-late" && mode != "--self-test-late") return 2;
    const bool transition = LateControl || mode == "--external-transition" || mode == "--self-test-transition";
    const bool dry = mode == "--self-test" || mode == "--self-test-continuation" || mode == "--self-test-finish" ||
        mode == "--self-test-transition" || (LateControl && mode == "--self-test-late");
    const bool continuation = transition || mode == "--external-continuation" || mode == "--self-test-continuation";
    const QByteArray platform = dry ? "offscreen" : "windows";
    // 创建任何窗口前即严格分开现场、取样、离屏自检入口。
    if ((!dry && !continuation && !finish && mode != "--sample-discard" && mode != "--external-discard") ||
        qgetenv("QT_QPA_PLATFORM") != platform) return 2;
    const auto legacyCase = qgetenv("EX030_DISCARD_SELFTEST_CASE");
    const auto finishCase = qgetenv("EX030_FINISH_SELFTEST_CASE");
    if (transition ? (!legacyCase.isEmpty() || !finishCase.isEmpty()) : finish ? !legacyCase.isEmpty() : !finishCase.isEmpty()) return 2;
    const auto testCase = finish ? finishCase : legacyCase;
    if (!testCase.isEmpty() && (!dry || (finish ?
        (testCase != "early-finish" && testCase != "duplicate-finish" && testCase != "control-focus-loss" &&
         testCase != "early-control-close" && testCase != "early-main-close" && testCase != "early-box-close" &&
         testCase != "early-control-hide" && testCase != "wrong-button" && testCase != "extra-input" && testCase != "cancel-exit" &&
         testCase != "control-timeout" && testCase != "exit-timeout") : continuation ? testCase != "continuation-focus-loss" :
        (testCase != "no-button-focus" && testCase != "cancel-business" && testCase != "cancel-exit" &&
         testCase != "extra-input" && testCase != "sample-auto-cancel")))) return 2;
    const bool sampleOnly = mode == "--sample-discard" || (dry && testCase == "sample-auto-cancel");
    const Deadline deadline(finish ? FinishHardMs : continuation ? ContinuationHardMs : HardMs);
    LARGE_INTEGER hz{};
    if (!QueryPerformanceFrequency(&hz) || hz.QuadPart != 10000000 || ticks() <= 0) return 3;
    const auto startedAt = ms();
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc, argv);
    if (QApplication::platformName() != QString::fromLatin1(platform) || QByteArray(qVersion()) != "6.12.0") return 3;
    if (!fixture()) return 4;
    QFile log("qt.jsonl");
    if (!log.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return 5;
    app.setApplicationName("discard");
    app.setQuitOnLastWindowClosed(false);
    pt::MainWindow w;
    Probe probe(w, log, dry, sampleOnly, continuation, finish, transition, startedAt, testCase);
    return probe.initialize() ? app.exec() : 6;
}

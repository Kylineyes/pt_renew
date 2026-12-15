// EX-030：H2 异步重入与延后显示诊断宿主。当前只编入离屏驱动，不接受现场参数。
#include <QApplication>
#include <qt_windows.h>
#include "CommitFixture.h"
#include "FinishControl.h"
#include "ui/BoardCanvas.h"
#include "ui/MainWindow.h"
#include "ui/NetlistBrowser.h"
#include <QAction>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QThreadPool>
#include <QTimer>
#include <QUuid>
#include <cstdlib>

namespace {
using J = QJsonObject;
using S = QString;
constexpr auto Expected = "expected-continuation.json";
constexpr auto Permit = "continue.json";
constexpr auto Consumed = "continuation-consumed.json";
S address(const void* p) { return S::number(quintptr(p),16); }
S surface(const QWidget* w) { return S::number(w ? quintptr(w->internalWinId()) : 0); }
S path(const char* name) { return QFileInfo(name).absoluteFilePath(); }
S birth() {
    FILETIME t{}, end{}, kernel{}, user{};
    if (!GetProcessTimes(GetCurrentProcess(), &t, &end, &kernel, &user)) return {};
    return S::number((quint64(t.dwHighDateTime)<<32) | t.dwLowDateTime);
}
QByteArray bytes(const char* name) {
    QFile f(name);
    const auto attr = GetFileAttributesW(reinterpret_cast<LPCWSTR>(path(name).utf16()));
    if (attr == INVALID_FILE_ATTRIBUTES || (attr & (FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)) ||
        !f.open(QIODevice::ReadOnly) || f.size() > 4096) return {};
    return f.readAll();
}
bool inputs() {
    const auto a = bytes("A.PCB"), net = bytes("A.NET");
    return fixture() && a.size()==207 && a==bytes("B.PCB") && a==bytes("C.PCB") && net.size()==38 &&
        QCryptographicHash::hash(net,QCryptographicHash::Sha256).toHex()==
            "9eb138d421f9f3af744fdefec48a4624a3154f3bf28d34bd6a08ac21db088a87";
}
QJsonArray tracks(const pt::BoardDocument& doc) {
    QJsonArray rows;
    for (const auto& t : doc.tracks)
        rows.append(QJsonArray{t.start.x(),t.start.y(),t.end.x(),t.end.y(),t.width,t.layer,
                               t.extra ? QJsonValue(*t.extra) : QJsonValue(QJsonValue::Null),int(t.source.component)});
    return rows;
}

class Host final : public QObject {
    pt::MainWindow w;
    FinishControl panel;
    pt::BoardCanvas* canvas = w.findChild<pt::BoardCanvas*>("boardCanvas");
    pt::NetlistBrowser* net = w.findChild<pt::NetlistBrowser*>();
    QPlainTextEdit* info = w.findChild<QPlainTextEdit*>("fileInfoText");
    const pt::BoardEditSession& edit = w.editSession();
    std::shared_ptr<const pt::BoardDocument> original, before, moved;
    QPointer<QMessageBox> dialog;
    QLabel* status = nullptr;
    const S verifiedText = QStringLiteral("场景：H2 / 阶段：verified\nA.PCB 已修改，可撤销");
    QPointer<QFutureWatcherBase> watcher;
    QElapsedTimer clock;
    QTimer timer;
    QFile file{"events.jsonl"};
    S phase = "begin", first, second, watchId, mainId, controlId;
    QByteArray expected;
    qint64 destroyedAt = 0, closedAt = 0;
    int shown = 0, destroyed = 0, choices = 0, finished = 0, collected = 0, idle = 0, closeCount = 0;
    bool verified = false, closing = false, consumed = false, ended = false;
    int boardSignals = 0, netSignals = 0;
    const QByteArray test;

    void log(const char* event, J row={}) {
        row["event"] = event;
        row["phase"] = phase;
        row["ns"] = S::number(clock.nsecsElapsed());
        row["main"] = surface(&w);
        row["control"] = surface(&panel.window);
        row["control_shows"] = panel.shows;
        row["control_visible"] = panel.window.isVisible();
        row["box"] = surface(dialog);
        row["lifetime"] = shown;
        row["destroyed"] = destroyed;
        const auto data = QJsonDocument(row).toJson(QJsonDocument::Compact)+'\n';
        if (file.write(data)!=data.size() || !file.flush()) std::_Exit(11);
    }
    void need(bool ok, const char* reason) {
        if (ok) return;
        log("failed",{{"reason",reason}});
        // 未知模态、取消和超时不进入第二次关闭，也不代按任何按钮。
        std::_Exit(10);
    }
    J state() const {
        return {{"path",original->filePath},{"original",address(edit.original().get())},
                {"document",address(edit.document().get())},{"source_sha",original->sha256},
                {"tracks",int(edit.document()->tracks.size())},{"revision",S::number(edit.revision())},
                {"dirty",edit.dirty()},{"undo",edit.canUndo()},{"redo",edit.canRedo()},
                {"saved_summary",info->toPlainText().contains(QStringLiteral("最近另存为："))},
                {"board_signals",boardSignals},{"net_signals",netSignals},{"has_net",bool(net->netlist())},
                {"watchers",int(w.findChildren<QFutureWatcherBase*>().size())}};
    }
    J geometry() const {
        return {{"source",tracks(*original)},{"working",tracks(*edit.document())},
                {"canvas_matches",canvas->document()==edit.document().get()}};
    }
    bool preserved() const {
        return moved && original==edit.original() && moved==edit.document() && moved!=before && moved!=original &&
            movedOnce(*before,*moved) && edit.revision()==3 && edit.dirty() && edit.canUndo() && !edit.canRedo() &&
            !state()["saved_summary"].toBool() && !net->netlist() && canvas->document()==moved.get() && !canvas->selection();
    }
    bool drained() const {
        return !watcher && finished==1 && collected==1 && w.findChildren<QFutureWatcherBase*>().isEmpty() &&
            QThreadPool::globalInstance()->waitForDone(0);
    }
    bool activeBox() const {
        return dialog && dialog==QApplication::activeModalWidget() && dialog->parentWidget()==&w && dialog->isVisible() &&
            dialog->isActiveWindow() && surface(dialog)==(shown==1 ? first : second) && dialog->defaultButton() &&
            dialog->defaultButton()==dialog->escapeButton() && dialog->defaultButton()==QApplication::focusWidget() &&
            dialog->defaultButton()->text()==QStringLiteral("取消") && dialog->buttons().size()==2;
    }
    bool focused() const {
        return panel.initialShowsComplete() && surface(&panel.window)==controlId && panel.window.isActiveWindow() &&
            panel.window.isVisible() && panel.finish==QApplication::focusWidget() && panel.finish->isEnabled() &&
            status && status->isVisible() && status->text()==verifiedText && panel.proceed->isVisible() &&
            !panel.proceed->isEnabled() && !QApplication::activeModalWidget() && w.isVisible();
    }
    void observeBox(QMessageBox* box) {
        need(!dialog && shown==destroyed && shown<2 && box->parentWidget()==&w &&
             box->objectName()=="discardChangesDialog" && (shown==0 ? phase=="discard" : closing),"确认框归属、次数或阶段不符");
        dialog=box;
        const int life=++shown;
        connect(box,&QMessageBox::buttonClicked,this,[this,box,life](QAbstractButton* button) {
            need(dialog==box && choices+1==life && consumed && (life==1 ? phase=="confirm-result" : closing),"确认框选择错序");
            const bool discard=box->buttonRole(button)==QMessageBox::DestructiveRole;
            log(life==1 ? "outer-choice-observed" : "exit-choice",{{"destructive",discard}});
            need(discard,"未选择放弃，停止且不重试");
            ++choices;
        });
        connect(box,&QObject::destroyed,this,[this,life] {
            need(++destroyed==life && choices==life,"确认框未经许可销毁");
            if (life==1) destroyedAt=clock.nsecsElapsed();
            log(life==1 ? "business-destroyed" : "exit-destroyed");
        });
        // 离屏驱动仅在事件循环完成首次显示后应答；不在 Show 中创建原生句柄。
        QTimer::singleShot(30,this,[this,life] {
            auto& id=life==1 ? first : second;
            id=surface(dialog);
            need(id!="0" && id!=mainId && id!=controlId && (life==1 || id!=first) && activeBox() && preserved(),
                 "确认框已换代、失焦或默认按钮不符");
            log(life==1 ? "discard-active" : "exit-active",{{"state",state()},{"object",address(dialog.data())},{"hwnd",id}});
            if (life==1) declare();
            else answer(test=="cancel-exit");
        });
    }
    void declare() {
        need(expected.isEmpty() && !QFile::exists(Permit) && !QFile::exists(Consumed),"提前续行");
        expected=QJsonDocument(J{{"nonce",QUuid::createUuid().toString(QUuid::WithoutBraces)},
            {"pid",S::number(QCoreApplication::applicationPid())},{"birth",birth()},{"scenario","H2"}}).toJson(QJsonDocument::Compact);
        QFile f(Expected);
        need(f.open(QIODevice::WriteOnly|QIODevice::NewOnly) && f.write(expected)==expected.size() && f.flush(),"声明发布失败");
        f.close();
        phase="wait";
        log("await-continuation");
    }
    void consume() {
        need(activeBox() && bytes(Expected)==expected && !QFile::exists(Consumed),"等待续行时原框或声明改变");
        if (!QFile::exists(Permit)) return;
        need(bytes(Permit)==expected && MoveFileExW(L"continue.json",L"continuation-consumed.json",0) &&
             bytes(Consumed)==expected && !QFile::exists(Permit) && activeBox(),"续行字节、身份或改名不符");
        consumed=true;
        log("continuation-consumed",{{"sha256",S::fromLatin1(QCryptographicHash::hash(expected,QCryptographicHash::Sha256).toHex())}});
        phase="nested";
        log("nested-inspect-start",{{"path",path("C.PCB")}});
        const bool replaced=w.inspectFile(path("C.PCB"));
        const bool same=activeBox() && shown==1 && !destroyed;
        log("nested-geometry",geometry());
        log("nested-inspect-return",{{"returned",replaced},{"same_modal",same},{"state",state()}});
        need(!replaced && same && preserved(),"C 重入未拒绝或 A 被替换");
        phase="confirm-result";
        QTimer::singleShot(40,this,[this] { answer(false); });
    }
    void answer(bool cancel) {
        need(activeBox() && preserved() && consumed && !QFile::exists(Permit),"应答前状态改变");
        for (auto* b : dialog->buttons()) {
            if (b->isEnabled() && dialog->buttonRole(b)==(cancel ? QMessageBox::RejectRole : QMessageBox::DestructiveRole)) {
                b->click();
                return;
            }
        }
        need(false,"确认框缺少预期按钮");
    }
    void requestB() {
        moved=edit.document();
        need(preserved() && !QApplication::activeModalWidget() && w.findChildren<QFutureWatcherBase*>().isEmpty(),"位移后工作副本或在途状态不符");
        log("dirty-from-move",state());
        log("after-move",geometry());
        phase="discard";
        log("request",{{"request","B-discard"},{"path",path("B.PCB")},{"with_net",false}});
        w.requestOpenFile(path("B.PCB"));
        auto list=w.findChildren<QFutureWatcherBase*>(QString(),Qt::FindDirectChildrenOnly);
        need(list.size()==1,"B 异步观察者不唯一");
        watcher=list.first();
        watchId=address(watcher.data());
        log("watcher-created",{{"watcher",watchId}});
        connect(watcher,&QFutureWatcherBase::finished,this,[this] {
            need(++finished==1 && destroyed==1 && preserved(),"B 完成次序不符");
            log("watcher-finished-observed",{{"watcher",watchId}});
        });
        connect(watcher,&QObject::destroyed,this,[this] {
            need(finished==1 && ++collected==1,"B 回收次序不符");
            log("watcher-destroyed",{{"watcher",watchId}});
        });
    }
    void driveMove() {
        auto* move=w.findChild<QAction*>("move.track");
        need(canvas->focusPrimitive({pt::PrimitiveKind::Track,1}) && move && move->isEnabled(),"未选定目标线");
        QTimer::singleShot(0,this,[this] {
            auto* d=QApplication::activeModalWidget();
            need(d && d->objectName()=="moveTrackDialog" && d->parentWidget()==&w,"移动框不符");
            auto* x=d->findChild<QLineEdit*>("moveDeltaX");
            auto* y=d->findChild<QLineEdit*>("moveDeltaY");
            auto* buttons=d->findChild<QDialogButtonBox*>();
            need(x && y && buttons && buttons->button(QDialogButtonBox::Ok),"移动控件缺失");
            x->setText("20"); y->setText("15"); buttons->button(QDialogButtonBox::Ok)->click();
        });
        move->trigger();
        need(edit.dirty(),"移动没有生效");
        requestB(); // 不插入额外取图、等待或第二个打开命令。
    }
    void showControl() {
        need(!dialog && choices==1 && destroyed==1 && preserved() && inputs() && !QApplication::activeModalWidget() &&
             !panel.shows && surface(&panel.window)=="0" && !panel.window.isVisible(),"业务后验或首次显示条件不符");
        log("post-drain",{{"state",state()}});
        log("business-result",{{"ok",true},{"reason","discard-verified"},{"state",state()}});
        verified=true;
        phase="verified";
        panel.window.show();
        controlId=surface(&panel.window);
        need(controlId!="0" && controlId!=first && controlId!=mainId,"控制窗身份不符");
        log("control-shown",{{"status",status->text()},{"proceed_enabled",panel.proceed->isEnabled()}});
    }
    void closeOnce() {
        need(verified && focused() && preserved() && drained() && panel.clicked==1 && !closeCount,"关窗前状态变化");
        phase="exit";
        closing=true;
        log("pre-close",{{"attempt",1},{"state",state()}});
        const bool closed=w.close();
        need(closed && !w.isVisible() && !dialog && destroyed==2 && choices==2 && closeCount==1 &&
             panel.window.isVisible() && preserved(),"主窗未正常关闭");
        log("main-closed");
        need(panel.window.close() && !panel.window.isVisible(),"控制窗未正常关闭");
        log("control-closed");
        phase="closed";
        closedAt=clock.nsecsElapsed();
    }
    void tick() {
        const auto now=clock.nsecsElapsed();
        need(now<15'000'000'000LL,"离屏总期限到达");
        if (!verified) need(!panel.shows && !panel.window.isVisible() && surface(&panel.window)=="0","提前显示控制窗");
        if (!closing) need(w.isVisible() && surface(&w)==mainId,"主窗身份变化");
        if (moved) need(preserved(),"编辑状态或历史漂移");
        if (consumed) need(!QFile::exists(Permit) && bytes(Expected)==expected && bytes(Consumed)==expected,"重放或改写续行");
        if (phase=="wait") consume();
        else if (phase=="confirm-result" && destroyedAt) {
            need(now-destroyedAt<1'500'000'000LL,"业务排空超时");
            if (drained()) { if (++idle==2) showControl(); } else idle=0;
        } else if (phase=="verified") {
            need(now-destroyedAt<1'500'000'000LL,"控制窗自然聚焦超时");
            if (!focused()) return;
            log("control-ready",{{"focus",panel.finish->text()}});
            phase="ready";
            panel.finish->click();
        } else if (phase=="closed") {
            need(!w.isVisible() && !panel.window.isVisible() && !QApplication::activeModalWidget() && drained(),"观察期重新出现窗口或任务");
            if (now-closedAt<4'100'000'000LL) return;
            need(inputs(),"合成输入变化");
            log("final-geometry",geometry());
            log("final",{{"code",0},{"state",state()}});
            ended=true;
            qApp->exit(0);
        }
    }
    bool eventFilter(QObject* obj,QEvent* e) override {
        if (e->type()==QEvent::Show) {
            if (obj==&panel.window) need(verified && ++panel.shows==1,"控制窗提前或重复显示");
            if (obj==&w) need(++panel.mainShows==1,"主窗重显");
            if (auto* box=qobject_cast<QMessageBox*>(obj)) observeBox(box);
        }
        if (e->type()==QEvent::Close && obj==&w) need(closing && ++closeCount==1,"非按钮触发关闭或重复关闭");
        if (e->type()==QEvent::Close && obj==&panel.window) need(closing && !w.isVisible(),"控制窗过早关闭");
        return false;
    }
public:
    explicit Host(QByteArray mode) : test(std::move(mode)) {}
    ~Host() override { qApp->removeEventFilter(this); }
    int run() {
        if (!file.open(QIODevice::WriteOnly|QIODevice::NewOnly) || !inputs() || !canvas || !net || !info || birth().isEmpty()) return 3;
        clock.start();
        log("start",{{"scenario","H2"},{"platform",qApp->platformName()},{"offscreen_driver",true},
                     {"pid",S::number(qApp->applicationPid())},{"birth",birth()},{"case",S::fromLatin1(test)}});
        need(!GetModuleHandleW(L"qwindows.dll"),"误加载可见平台");
        for (const auto* module:{L"Qt6Core.dll",L"Qt6Gui.dll",L"Qt6Widgets.dll",L"qoffscreen.dll"}) {
            const auto handle=GetModuleHandleW(module);
            wchar_t buffer[4096];
            const auto size=handle ? GetModuleFileNameW(handle,buffer,4096) : 0;
            need(size>0 && size<4096,"无法确认离屏模块");
            log("qt-module",{{"path",S::fromWCharArray(buffer,int(size))}});
        }
        need(!QFile::exists(Expected) && !QFile::exists(Consumed) && !QFile::exists(Permit),"预置续行文件");
        qApp->installEventFilter(this);
        connect(&w,&pt::MainWindow::boardLoadFinished,this,[this](bool){ ++boardSignals; need(false,"旧 B 发出载入信号"); });
        connect(net,&pt::NetlistBrowser::netlistLoaded,this,[this](bool){ ++netSignals; need(false,"出现网表载入信号"); });
        connect(panel.finish,&QPushButton::pressed,this,[this] {
            need(phase=="ready" && focused() && ++panel.pressed==1,"收尾按下时状态不符");
            log("finish-pressed");
        });
        connect(panel.finish,&QPushButton::released,this,[this] {
            need(phase=="ready" && focused() && panel.pressed==1 && ++panel.released==1,"收尾释放次序不符");
            log("finish-released");
        });
        connect(panel.finish,&QPushButton::clicked,this,[this] {
            need(panel.released==1,"未释放收尾按钮");
            need(phase=="ready" && ++panel.clicked==1 && focused() && preserved() && drained(),"非唯一正常收尾");
            log("stop",{{"reason","user-stop"},{"code",0},{"state",state()}});
            phase="stopping";
            QTimer::singleShot(0,this,[this]{closeOnce();});
        });
        for (auto* label:panel.window.findChildren<QLabel*>())
            if (label->text()==panel.status) status=label;
        need(status!=nullptr,"缺少诊断状态标签");
        status->setText(verifiedText);
        w.show(); mainId=surface(&w);
        need(w.inspectFile(path("A.PCB")),"无法打开 A");
        original=edit.original(); before=edit.document();
        need(original && before && edit.revision()==2 && !edit.dirty() && !edit.canUndo() && !edit.canRedo(),"A 初态不符");
        log("before-move",{{"state",state()},{"geometry",geometry()}});
        phase="move";
        if (test=="early-show") panel.window.show();
        connect(&timer,&QTimer::timeout,this,[this]{tick();});
        timer.start(10);
        QTimer::singleShot(50,this,[this]{driveMove();});
        const int code=qApp->exec();
        return ended && code==0 ? 0 : 12;
    }
};
} // namespace

int main(int argc,char** argv) {
    if (argc!=3 || QByteArray(argv[1])!="--offline-h2" || qgetenv("QT_QPA_PLATFORM")!="offscreen") return 2;
    const QByteArray test(argv[2]);
    if (test!="normal" && test!="early-show" && test!="cancel-exit") return 2;
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc,argv);
    if (app.platformName()!="offscreen" || QByteArray(qVersion())!="6.12.0") return 2;
    app.setQuitOnLastWindowClosed(false);
    return Host(test).run();
}

// 仅在离屏进程对照 GUI 安装 A 与文件菜单关板的先后。不是正式 CLI 或外部输入通道。
#include "FileDialogTestEnvironment.h"
#include "ui/BoardCanvas.h"
#include "ui/MainWindow.h"
#include "ui/NetlistBrowser.h"

#include <QAccessible>
#include <QAction>
#include <QFile>
#include <QFutureWatcher>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QSemaphore>
#include <QSignalSpy>
#include <QStatusBar>
#include <QTabBar>
#include <QThreadPool>
#include <QtTest/QTest>
#include <cstdio>

namespace {
// 只控制本测试进程的线程池。释放后先等后台任务结束，不抽取 GUI 队列。
class QueueGate {
    struct State { QSemaphore entered, release, expired; };
    const std::shared_ptr<State> state = std::make_shared<State>();
    QThreadPool* const pool = QThreadPool::globalInstance();
    const int previous = pool->maxThreadCount();
public:
    bool block() {
        pool->setMaxThreadCount(1);
        pool->start([s=state] {
            s->entered.release();
            if (!s->release.tryAcquire(1, 10000)) s->expired.release();
        });
        return state->entered.tryAcquire(1, 3000);
    }
    bool finish() {
        state->release.release();
        return pool->waitForDone(3000) && !state->expired.available();
    }
    ~QueueGate() {
        state->release.release();
        pool->waitForDone(3000);
        pool->setMaxThreadCount(previous);
    }
};

// 仅从该主窗无障碍根向下取值。未枚举到的对象不通过 findChild 补值。
// 未选中的停靠页可能坐标在主窗以外，不能只看 invisible 位。
QJsonObject snapshot(pt::MainWindow& window) {
    auto* root=QAccessible::queryAccessibleInterface(&window);
    if (!root || !root->isValid()) return {};
    const auto bounds=root->rect();
    QJsonObject fields;
    int count=0;
    auto walk=[&](auto&& visit, QAccessibleInterface* item, int depth)->bool {
        if (!item || !item->isValid() || depth>24 || ++count>1024) return false;
        auto* obj=item->object();
        QString key=obj ? obj->objectName() : QString();
        if (item==root) key="mainWindow";
        if (item->role()==QAccessible::StatusBar) key="status";
        if (key=="mainWindow" || key=="status" || key=="fileInfoText" || key=="netlistStatus"
            || key=="netlistSource" || key=="netlistOpen" || key=="netlistClear"
            || key=="file.open" || key=="file.save_as" || key=="file.close") {
            if (fields.contains(key)) {
                std::fprintf(stderr,"重复字段：%s，角色 %d\n",qPrintable(key),int(item->role()));
                return false;
            }
            const auto state=item->state();
            QJsonObject node{{"role",int(item->role())},{"name",item->text(QAccessible::Name)},
                {"enabled",!state.disabled},{"visible",!state.invisible && !state.offscreen && bounds.intersects(item->rect())}};
            if (key=="fileInfoText") {
                auto* text=item->textInterface();
                if (!text) return false;
                node["text"]=text->text(0,text->characterCount());
            }
            if (key=="netlistSource") node["value"]=item->text(QAccessible::Value);
            fields[key]=node;
        }
        // 只采面板和菜单；组合框只读当前值，不枚举折叠选项或动态列表行。
        if (item->role()==QAccessible::ComboBox || item->role()==QAccessible::List) return true;
        for (int i=0;i<item->childCount();++i)
            if (!visit(visit,item->child(i),depth+1)) {
                std::fprintf(stderr,"遍历失败：%s，角色 %d，子项 %d，节点数 %d\n",
                             qPrintable(key),int(item->role()),i,count);
                return false;
            }
        return true;
    };
    if (!walk(walk,root,0)) return {};
    return {{"root",qint64(QAccessible::uniqueId(root))},{"pid",QCoreApplication::applicationPid()},
            {"count",count},{"fields",fields}};
}

bool create(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::NewOnly) && file.write(bytes)==bytes.size() && file.flush();
}

bool unchanged(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) && file.readAll()==bytes;
}
}

int main(int argc, char** argv) {
    if (argc!=2 || qgetenv("QT_QPA_PLATFORM")!="offscreen") return 2;
    const QString mode=QString::fromLatin1(argv[1]);
    const bool netOnly=mode=="net-only";
    const bool overlap=mode=="b-pending" || mode=="b-first";
    const bool early=mode=="queued" || mode=="ready" || netOnly || overlap;
    const bool nested=mode=="notify";
    const bool late=mode=="installed" || mode=="mapped";
    if (!early && !nested && !late) return 2;
    pt::test::FileDialogTestEnvironment env;
    if (!env.initialize(argc,argv) || QApplication::platformName()!="offscreen") return 3;
    QTemporaryDir dir;
    const auto a=dir.filePath("A.PCB"), b=dir.filePath("B.PCB"), net=dir.filePath("A.NET");
    const QByteArray first="PCB FILE 4\nFT\n100 100 400 500 10 1\nENDPCB\n";
    const QByteArray second="PCB FILE 4\nFT\n10 10 20 20 10 1\nFT\n60 90 80 100 12 6 42\nENDPCB\n";
    const QByteArray network="[\nU1\nDIP\nValue\n\n\n\n]\n(\nGND\nU1-1\nU1-2\n)\n";
    if (!dir.isValid() || !create(a,first) || !create(b,second) || !create(net,network)) return 4;
    pt::MainWindow window;
    window.show();
    if (!QTest::qWaitForWindowExposed(&window)) return 5;
    auto* canvas=window.findChild<pt::BoardCanvas*>();
    auto* menu=window.findChild<QMenu*>("menu.F");
    auto* browser=window.findChild<pt::NetlistBrowser*>();
    auto* info=window.findChild<QPlainTextEdit*>("fileInfoText");
    auto* open=window.findChild<QAction*>("file.open");
    auto* save=window.findChild<QAction*>("file.save_as");
    auto* close=window.findChild<QAction*>("file.close");
    auto* netOpen=window.findChild<QPushButton*>("netlistOpen");
    if (!canvas || !menu || !browser || !info || !open || !save || !close || !netOpen) return 6;
    const auto& session=window.editSession();
    QSignalSpy boards(&window,&pt::MainWindow::boardLoadFinished);
    QSignalSpy nets(browser,&pt::NetlistBrowser::netlistLoaded);
    QSignalSpy commands(&window,&pt::MainWindow::commandInvoked);
    QueueGate gate;
    int sequence=0;
    auto hint=[&] { return window.statusBar()->currentMessage().startsWith(QStringLiteral("正在后台读取板图")); };
    bool treeFailed=false;
    auto log=[&](const char* phase) {
        const auto source=session.original();
        QJsonObject row{{"mode",mode},{"seq",++sequence},{"phase",phase},{"hint",hint()},
            {"open",open->isEnabled()},{"save",save->isEnabled()},{"close",close->isEnabled()},
            {"popup",menu->isVisible() && QApplication::activePopupWidget()==menu},
            {"revision",qint64(session.revision())},{"source",source ? QFileInfo(source->filePath).fileName() : QString()},
            {"boards",int(boards.size())},{"nets",int(nets.size())},{"commands",int(commands.size())},
            {"netPending",!netOpen->isEnabled()},{"net",bool(browser->netlist())},
            {"watchers",int(window.findChildren<QFutureWatcherBase*>().size())}};
        const QByteArray stage(phase);
        if (stage=="expanded" || stage=="before-c" || stage=="still-queued" || stage=="post-close"
            || stage=="pre-b" || stage=="post-b" || stage=="both-ready" || stage=="first-result") {
            const auto tree=snapshot(window);
            row["tree"]=tree;
            if (tree.value("fields").toObject().size()!=10) treeFailed=true;
        }
        const auto raw=QJsonDocument(row).toJson(QJsonDocument::Compact)+'\n';
        std::fwrite(raw.constData(),1,size_t(raw.size()),stdout);
        std::fflush(stdout);
    };
    auto inspect=[&](const char* phase) {
        QTest::keyClick(canvas,Qt::Key_F);
        if (!menu->isVisible() || QApplication::activePopupWidget()!=menu) return false;
        log(phase);
        QTest::keyClick(menu,Qt::Key_Escape);
        return !menu->isVisible() && commands.size()==1;
    };
    auto drained=[&] {
        return QTest::qWaitFor([&] { return window.findChildren<QFutureWatcherBase*>().isEmpty() &&
                                          QThreadPool::globalInstance()->activeThreadCount()==0; },3000);
    };
    auto empty=[&] {
        return !session.original() && !session.document() && !browser->netlist() && !hint() && open->isEnabled()
            && !save->isEnabled() && !close->isEnabled() && info->toPlainText().startsWith(QStringLiteral("尚未打开文件。"));
    };
    log("initial");
    if (!empty() || session.revision()!=1 || !gate.block()) return 7;
    window.requestOpenFileWithNetlist(a,net);
    const auto pending=window.findChildren<QFutureWatcherBase*>(QString(),Qt::FindDirectChildrenOnly);
    if (pending.size()!=1) return 8;
    QPointer<QFutureWatcherBase> watcher=pending.first();
    bool notified=false, delivered=false, workerDone=false;
    QObject observer;
    QObject::connect(watcher,&QFutureWatcherBase::finished,&observer,[&] { notified=true; log("watcher-finished"); });
    auto finishWorker=[&] {
        workerDone=gate.finish();
        log("worker-drained");
        // 菜单收起可先清除状态栏提示，不能靠提示消失推断 GUI 已消费结果。
        return workerDone && watcher && !notified && !open->isEnabled() && !save->isEnabled()
            && close->isEnabled() && !session.original() && session.revision()==1 && boards.isEmpty();
    };
    auto apply=[&] {
        // 仅定向递送 A 的结果，不递送随后发起的 NET 通知。
        if (!watcher || !workerDone) return false;
        QCoreApplication::sendPostedEvents(watcher,QEvent::FutureCallOut);
        log("a-published");
        return notified && boards.size()==1 && boards.first().first().toBool() && session.original()
            && session.original()->filePath==a && session.revision()==2 && !hint() && nets.isEmpty()
            && !netOpen->isEnabled() && browser->findChildren<QFutureWatcherBase*>().size()==1;
    };
    QObject::connect(&window,&pt::MainWindow::commandInvoked,&observer,[&](const QString& id) {
        log("command");
        if (id!="file.close" || commands.size()!=1) return;
        // 反例：通知同步重入，安装 A 导致原命令在文件身份复查时停止。
        delivered=!nested || (finishWorker() && apply());
    });
    QObject::connect(menu,&QMenu::aboutToHide,&observer,[&] { log("hiding"); });
    QObject::connect(window.statusBar(),&QStatusBar::messageChanged,&observer,[&](const QString& message) {
        if (message.isEmpty() && !open->isEnabled()) log("hint-cleared-while-disabled");
    });
    if (mode=="ready" && !finishWorker()) return 9;
    QTest::keyClick(canvas,Qt::Key_F);
    log("expanded");
    if (!hint() || !menu->isVisible() || QApplication::activePopupWidget()!=menu || open->isEnabled()
        || save->isEnabled() || !close->isEnabled() || !boards.isEmpty() || notified) return 10;
    auto* accessible=QAccessible::queryAccessibleInterface(menu);
    if (!accessible || !accessible->isValid()) return 11;
    for (auto* action:{open,save,close}) {
        if (menu->actions().count(action)!=1) return 12;
        auto* item=accessible->child(menu->actions().indexOf(action));
        if (!item || !item->isValid() || item->object()!=action || item->role()!=QAccessible::MenuItem
            || item->state().invisible || bool(item->state().disabled)==action->isEnabled()) return 13;
    }
    if (late && (!finishWorker() || !apply())) return 14;
    if (mode=="mapped" && (!drained() || nets.size()!=1 || !nets.first().first().toBool()
        || !browser->netlist() || browser->netlist()->filePath!=net)) return 15;
    log("before-c");
    if (!menu->isVisible() || QApplication::activePopupWidget()!=menu) return 16;
    QTest::keyClick(menu,Qt::Key_C);
    log("after-c");
    if (!delivered || commands.size()!=1 || menu->isVisible() || !window.isVisible()) return 17;
    if (mode=="queued" || netOnly) {
        if (!inspect("still-queued") || !watcher || notified) return 29;
        if (!(workerDone=gate.finish())) return 18;
    }
    if (overlap) {
        if (!watcher || notified || workerDone) return 38;
    } else {
        if (!workerDone || !drained() || !notified || watcher) return 19;
        log("settled");
    }
    if (boards.size()!=int(!early) || nets.size()!=int(nested || mode=="mapped") || !netOpen->isEnabled()) return 20;
    if (nested) {
        if (!session.original() || session.original()->filePath!=a || !browser->netlist() || session.revision()!=2) return 21;
    } else if (!empty() || session.revision()!=(early ? 2 : 3)) return 22;
    // 仅反例：单独打开网表，不装板图，文件面板和菜单仍可能显示空板。
    if (netOnly) {
        window.openNetlist(net);
        if (!drained() || !browser->netlist() || nets.size()!=1 || session.original()) return 30;
    }
    if (!inspect("post-close")) return 31;
    // 默认图层页会挡住网表，实际点击网表页签，不用直接查询隐藏控件充当可见证据。
    if (browser->visibleRegion().isEmpty()) {
        QTabBar* tabs=nullptr;
        int index=-1;
        for (auto* bar:window.findChildren<QTabBar*>()) {
            for (int i=0;i<bar->count();++i) {
                if (!bar->isVisible() || bar->tabText(i)!=browser->windowTitle()) continue;
                if (tabs) return 32;
                tabs=bar;
                index=i;
            }
        }
        if (!tabs) return 33;
        const auto point=tabs->tabRect(index).center();
        if (tabs->tabAt(point)!=index || !tabs->visibleRegion().contains(point)) return 34;
        QTest::mouseClick(tabs,Qt::LeftButton,Qt::NoModifier,point);
    }
    if (browser->visibleRegion().isEmpty() || !inspect("pre-b")) return 35;
    // B 走与打开文件后相同的异步接口，不弹文件框，不把它记为正式 CLI 操作。
    window.requestOpenFile(b);
    if (overlap) {
        auto jobs=window.findChildren<QFutureWatcherBase*>(QString(),Qt::FindDirectChildrenOnly);
        if (jobs.size()!=2 || !watcher || jobs.removeAll(watcher.data())!=1 || !gate.finish()) return 39;
        QPointer<QFutureWatcherBase> successor=jobs.first();
        if (!inspect("both-ready") || !watcher || !successor || notified || !boards.isEmpty()
            || !hint() || open->isEnabled() || save->isEnabled() || !close->isEnabled()) return 40;
        // 两次后台读取已返回。定向交付其中一个 GUI 通知，另一条仍不抽取。
        const bool firstB=mode=="b-first";
        QCoreApplication::sendPostedEvents(firstB ? successor.data() : watcher.data(),QEvent::FutureCallOut);
        if (!inspect("first-result") || notified==firstB || boards.size()!=int(firstB) || !nets.isEmpty()
            || !netOpen->isEnabled() || browser->netlist() || !close->isEnabled()) return 41;
        if (firstB) {
            if (!session.original() || session.original()->filePath!=b || session.revision()!=3 || hint()
                || !open->isEnabled() || !save->isEnabled() || session.dirty() || session.canUndo() || session.canRedo()) return 42;
        } else if (session.original() || session.revision()!=2 || !hint() || open->isEnabled() || save->isEnabled()) return 43;
        const auto source=session.original();
        const auto working=session.document();
        if (!drained() || !notified || watcher || successor) return 44;
        if (firstB && (session.original()!=source || session.document()!=working)) return 45;
    } else if (!drained()) return 23;
    log("b-settled");
    if (!inspect("post-b")) return 36;
    const int revision=late ? 4 : 3;
    if (!session.original() || session.original()->filePath!=b || !session.document() || session.revision()!=revision
        || session.document()->workingRevision!=revision || session.document()->tracks.size()!=2
        || session.dirty() || session.canUndo() || session.canRedo() || browser->netlist() || !netOpen->isEnabled()
        || boards.size()!=1+int(!early) || !boards.last().first().toBool() || nets.size()!=int(nested || mode=="mapped" || netOnly)
        || !open->isEnabled() || !save->isEnabled() || !close->isEnabled() || commands.size()!=1) return 24;
    const auto text=info->toPlainText();
    if (!text.contains(QStringLiteral("\n工作修订：%1\n当前图元：2；走线：2\n").arg(revision))
        || !text.contains(QStringLiteral("\n文件：%1\n").arg(b)) || !text.contains(session.original()->sha256)) return 25;
    auto* panel=QAccessible::queryAccessibleInterface(info);
    if (!panel || !panel->isValid() || !panel->textInterface()) return 26;
    auto* content=panel->textInterface();
    const auto observed=content->text(0,content->characterCount());
    if (observed!=text) {
        int i=0;
        while (i<text.size() && i<observed.size() && text.at(i)==observed.at(i)) ++i;
        std::fprintf(stderr,"%d %d %d %d %d\n",int(text.size()),int(observed.size()),i,
            i<text.size()?text.at(i).unicode():-1,i<observed.size()?observed.at(i).unicode():-1);
        return 28;
    }
    if (!unchanged(a,first) || !unchanged(b,second) || !unchanged(net,network) || !window.close()) return 27;
    if (treeFailed) return 37;
    log("verified");
    return 0;
}

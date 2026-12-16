// 只在离屏平台运行。计时组不操作窗口；几何组不产生启动竞争。
#include "CliProbeCommon.h"
#include <QElapsedTimer>
#include <QMenuBar>
#include <QTimer>
#include <QWindow>

namespace {
using namespace pt;
QJsonArray rect(const QRect& r) { return {r.x(),r.y(),r.width(),r.height()}; }
QRect bounds(QWidget* w) { return {w->mapToGlobal(QPoint()),w->size()}; }

// 只记录首次画布绘制和输入的首接收者，不在信号中枚举可访问树或等待。
class Observer final : public QObject {
public:
    QElapsedTimer clock;
    qint64 painted=-1;
    QWidget* canvas=nullptr;
    QPointer<QWidget> receiver;
    bool eventFilter(QObject* o,QEvent* e) override {
        if (o==canvas && e->type()==QEvent::Paint && painted<0) painted=clock.nsecsElapsed();
        if (!receiver && (e->type()==QEvent::MouseButtonPress || e->type()==QEvent::KeyPress))
            receiver=qobject_cast<QWidget*>(o);
        return false;
    }
};

bool measure(MainWindow& w,NetlistBrowser* browser,Observer& obs,const QString& path,const QString& net,QJsonObject& row) {
    auto* open=w.findChild<QAction*>("file.open");
    auto* save=w.findChild<QAction*>("file.save_as");
    auto* close=w.findChild<QAction*>("file.close");
    if (!open || !save || !close || !open->isEnabled()) return false;
    QObject scope;
    qint64 start=-1,busy=-1,returned=-1,next=-1,unlock=-1,board=-1,network=-1;
    int starts=0,ends=0,boards=0,nets=0;
    bool ready=false,focused=false,loaded=false,mapped=false;
    auto now=[&] { return obs.clock.nsecsElapsed(); };
    QObject::connect(w.statusBar(),&QStatusBar::messageChanged,&scope,[&](const QString& message) {
        if (message==QStringLiteral("正在后台读取板图，当前工作副本仍保留；关闭板图可放弃本次载入。")) {
            busy=now(); ++starts;
            ready=!open->isEnabled() && !save->isEnabled() && close->isEnabled();
        }
    });
    QObject::connect(open,&QAction::enabledChanged,&scope,[&](bool enabled) {
        if (enabled && busy>=0) { unlock=now(); ++ends; }
    });
    QObject::connect(&w,&MainWindow::boardLoadFinished,&scope,[&](bool ok) {
        board=now(); loaded=ok; ++boards;
        if (!ok) QCoreApplication::exit(2);
    });
    QObject::connect(browser,&NetlistBrowser::netlistLoaded,&scope,[&](bool ok) {
        network=now(); mapped=ok; ++nets;
        QCoreApplication::exit(ok?0:3);
    });
    w.show();
    const auto shown=now();
    QTimer::singleShot(0,&scope,[&] {
        start=now();
        w.requestOpenFileWithNetlist(path,net);
        returned=now();
        QTimer::singleShot(0,&scope,[&] {
            next=now();
            focused=QApplication::focusWidget()==obs.canvas && w.windowHandle()->isExposed()
                && !QApplication::activePopupWidget() && !open->isEnabled() && !save->isEnabled() && close->isEnabled();
        });
    });
    QTimer::singleShot(5000,&scope,[]{ QCoreApplication::exit(4); });
    const auto code=QApplication::exec();
    const auto& edit=w.editSession();
    const auto& m=browser->mapping();
    row["ns"]=QJsonObject{{"shown",shown},{"start",start},{"busy",busy},{"returned",returned},
        {"painted",obs.painted},{"next",next},{"unlock",unlock},{"board",board},{"net",network}};
    row["ready"]=ready; row["nextFocusedBusy"]=focused;
    row["resolved"]=m.resolved;
    if (edit.original()) row["hash"]=edit.original()->sha256;
    if (browser->netlist()) row["netHash"]=browser->netlist()->sha256;
    return code==0 && starts==1 && ends==1 && boards==1 && nets==1 && ready && loaded && mapped
        && edit.original() && edit.original()->filePath==path && edit.revision()==2 && !edit.dirty()
        && browser->netlist() && browser->netlist()->filePath==net && m.nets.size()==1
        && m.nets.first().name=="GND" && m.resolved==2 && !m.missing && !m.ambiguous && !m.conflicting;
}

// 通过普通页签点击、画布 F 和分隔条拖动取样。不设焦、不调用布局接口或调整边距。
bool geometry(MainWindow& w,NetlistBrowser* dock,Observer& obs,const QString& b,QJsonObject& row) {
    auto* menu=w.findChild<QMenu*>("menu.F");
    w.show();
    if (!menu || !QTest::qWaitForWindowExposed(&w)) return false;
    QTabBar* tabs=nullptr;
    int index=-1;
    for (auto* bar:w.findChildren<QTabBar*>()) for (int i=0;i<bar->count();++i) {
        if (bar->isVisible() && bar->tabText(i)==dock->windowTitle()) {
            if (tabs) return false;
            tabs=bar; index=i;
        }
    }
    if (!tabs || index==tabs->currentIndex()) return false;
    const auto point=tabs->mapTo(&w,tabs->tabRect(index).center());
    if (w.childAt(point)!=tabs || tabs->tabAt(tabs->mapFrom(&w,point))!=index) return false;
    QTest::mouseClick(w.windowHandle(),Qt::LeftButton,Qt::NoModifier,point);
    if (obs.receiver!=tabs) return false;
    auto inspect=[&](const char* phase) {
        QTest::qWait(45);
        const auto before=snapshot(w);
        QTest::qWait(45);
        if (before.isEmpty() || before!=snapshot(w) || QApplication::focusWidget()!=obs.canvas
            || !dock->isVisible() || tabs->currentIndex()!=index || QApplication::activePopupWidget()) return false;
        obs.receiver.clear();
        QTest::keyClick(w.windowHandle(),Qt::Key_F);
        if (obs.receiver!=obs.canvas || QApplication::activePopupWidget()!=menu) return false;
        const auto tab=tabs->tabRect(index).translated(tabs->mapToGlobal(QPoint()));
        const auto entry=w.menuBar()->actionGeometry(menu->menuAction()).translated(w.menuBar()->mapToGlobal(QPoint()));
        row[phase]=QJsonObject{{"tree",snapshot(w)},{"menu",rect(menu->frameGeometry())},{"entry",rect(entry)},
            {"tabs",rect(bounds(tabs))},{"tab",rect(tab)},{"dock",rect(bounds(dock))},
            {"tabHit",w.childAt(w.mapFromGlobal(tab.center()))==tabs},{"minWidth",dock->minimumSizeHint().width()}};
        obs.receiver.clear();
        QTest::keyClick(menu->windowHandle(),Qt::Key_Escape);
        return obs.receiver==menu && !QApplication::activePopupWidget() && QApplication::focusWidget()==obs.canvas;
    };
    if (!inspect("default")) return false;
    const auto right=dock->geometry().right(),left=obs.canvas->geometry().left();
    const QPoint from((right+left)/2,dock->geometry().center().y()), to(from.x()-150,from.y());
    if (from.x()<=right || from.x()>=left || w.childAt(from) || !w.rect().contains(to)) return false;
    row["drag"]=QJsonArray{from.x(),from.y(),to.x(),to.y()};
    obs.receiver.clear();
    QTest::mousePress(w.windowHandle(),Qt::LeftButton,Qt::NoModifier,from);
    QTest::mouseMove(w.windowHandle(),to);
    QTest::mouseRelease(w.windowHandle(),Qt::LeftButton,Qt::NoModifier,to);
    if (obs.receiver!=&w || !inspect("dragged")) return false;
    QSignalSpy boards(&w,&MainWindow::boardLoadFinished);
    w.requestOpenFile(b);
    if (!boards.wait(3000) || boards.size()!=1 || !boards.first().first().toBool() || !inspect("loaded")) return false;
    return w.editSession().original() && w.editSession().original()->filePath==b && !dock->netlist();
}
}

int main(int argc,char** argv) {
    if (argc!=3 || qgetenv("QT_QPA_PLATFORM")!="offscreen") return 2;
    pt::test::FileDialogTestEnvironment env;
    if (!env.initialize(argc,argv) || QApplication::platformName()!="offscreen") return 3;
    const auto args=QCoreApplication::arguments();
    const auto mode=args.at(1);
    const QDir dir(args.at(2));
    if (!dir.isAbsolute() || (mode!="geometry" && mode!="small" && mode!="padded")) return 4;
    pt::MainWindow w;
    auto* browser=w.findChild<pt::NetlistBrowser*>();
    Observer observer;
    observer.canvas=w.findChild<pt::BoardCanvas*>();
    if (!observer.canvas || !browser) return 5;
    QSignalSpy commands(&w,&pt::MainWindow::commandInvoked);
    QJsonObject row{{"mode",mode},{"pid",QCoreApplication::applicationPid()}};
    observer.clock.start();
    qApp->installEventFilter(&observer);
    const bool ok=mode=="geometry" ? geometry(w,browser,observer,dir.filePath("B.PCB"),row)
        : measure(w,browser,observer,dir.filePath(mode=="small"?"B.PCB":"A.PCB"),dir.filePath("A.NET"),row);
    const bool drained=QTest::qWaitFor([&]{return w.findChildren<QFutureWatcherBase*>().isEmpty()
        && QThreadPool::globalInstance()->activeThreadCount()==0;},2000);
    row["drained"]=drained; row["commands"]=int(commands.size()); row["closed"]=w.close();
    const auto bytes=QJsonDocument(row).toJson(QJsonDocument::Compact);
    std::fwrite(bytes.constData(),1,size_t(bytes.size()),stdout);
    return ok && drained && commands.isEmpty() && row["closed"].toBool()?0:6;
}

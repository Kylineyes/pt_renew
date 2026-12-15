// 通过顶层 QWindow 路由测试输入，不强制移焦。默认限离屏，Windows 构建另链独立入口。
#include "CliProbeCommon.h"
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenuBar>
#include <QWindow>

namespace {
QString name(QWidget* widget) {
    if (!widget) return {};
    return widget->objectName().isEmpty() ? QString::fromLatin1(widget->metaObject()->className()) : widget->objectName();
}

// 只记每次输入首个收到按下事件的 QWidget，不把向父级传播当成新投递。
class Receiver final : public QObject {
public:
    QPointer<QWidget> first;
    bool eventFilter(QObject* object,QEvent* event) override {
        if (!first && (event->type()==QEvent::MouseButtonPress || event->type()==QEvent::KeyPress))
            first=qobject_cast<QWidget*>(object);
        return false;
    }
};
}

#ifdef PT_TAB_SAMPLER
#include "CliTabSampler.h"
#endif

#ifdef PT_TAB_WINDOWS
// 仅由独立入口调用，不能用离屏参数改换平台。
int tabWindowsBody(int argc,char** argv) {
    const auto platform=QByteArray("windows");
#else
int main(int argc,char** argv) {
    const auto platform=QByteArray("offscreen");
#endif
    if (argc!=2 || qgetenv("QT_QPA_PLATFORM")!=platform) return 2;
    const QString mode=QString::fromLatin1(argv[1]);
#ifdef PT_TAB_SAMPLER
    if (mode!="letter-b" && mode!="menu" && mode!="net") return 2;
#endif
    const bool escape=mode=="escape", keyboard=mode=="letter-b";
    if (mode!="letter" && mode!="search" && mode!="menu" && mode!="net" && !escape && !keyboard) return 2;
    pt::test::FileDialogTestEnvironment env;
    if (!env.initialize(argc,argv) || QApplication::platformName()!=QString::fromLatin1(platform)) return 3;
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
    auto* search=window.findChild<QLineEdit*>("netlistSearch");
    auto* bar=window.menuBar();
    if (!canvas || !menu || !browser || !search || !bar || QApplication::focusWidget()!=canvas) return 6;
    QTabBar* tabs=nullptr;
    int index=-1;
    for (auto* tab:window.findChildren<QTabBar*>()) {
        for (int i=0;i<tab->count();++i) {
            if (!tab->isVisible() || tab->tabText(i)!=browser->windowTitle()) continue;
            if (tabs) return 7;
            tabs=tab;
            index=i;
        }
    }
    if (!tabs || tabs->currentIndex()==index) return 8;
    const auto& session=window.editSession();
    QSignalSpy commands(&window,&pt::MainWindow::commandInvoked);
    QSignalSpy boards(&window,&pt::MainWindow::boardLoadFinished);
    QSignalSpy nets(browser,&pt::NetlistBrowser::netlistLoaded);
    QSignalSpy shown(menu,&QMenu::aboutToShow);
    Receiver receiver;
    qApp->installEventFilter(&receiver);
    QueueGate gate;
    int sequence=0;
    auto record=[&](const char* stage) {
        QJsonArray selected;
        auto* tabRoot=QAccessible::queryAccessibleInterface(tabs);
        if (!tabRoot || !tabRoot->isValid()) return false;
        for (int i=0;i<tabRoot->childCount();++i) {
            auto* child=tabRoot->child(i);
            if (!child || !child->isValid()) return false;
            if (child->role()==QAccessible::PageTab && child->state().selected)
                selected.append(child->text(QAccessible::Name));
        }
        const auto tree=snapshot(window);
        const auto pos=browser->mapToGlobal(QPoint());
        const QJsonArray dock{pos.x(),pos.y(),browser->width(),browser->height()};
        QJsonObject row{{"mode",mode},{"seq",++sequence},{"phase",stage},{"tree",tree},{"dock",dock},
            {"focus",name(QApplication::focusWidget())},{"receiver",name(receiver.first)},
            {"current",tabs->tabText(tabs->currentIndex())},{"selected",selected},{"query",search->text()},
            {"popup",menu->isVisible() && QApplication::activePopupWidget()==menu},{"shows",int(shown.size())},
            {"revision",qint64(session.revision())},{"net",bool(browser->netlist())},
            {"commands",int(commands.size())},{"boards",int(boards.size())},{"nets",int(nets.size())}};
        if (menu->isVisible()) {
            const auto box=menu->frameGeometry();
            row["popupRect"]=QJsonArray{box.x(),box.y(),box.width(),box.height()};
        }
#ifdef PT_TAB_SAMPLER
        receiver.first.clear();
        return !tree.isEmpty() && selected.size()==1 && selected.first().toString()==tabs->tabText(tabs->currentIndex())
            && pairedSample(row,window,menu,tabs);
#else
        const auto raw=QJsonDocument(row).toJson(QJsonDocument::Compact)+'\n';
        std::fwrite(raw.constData(),1,size_t(raw.size()),stdout);
        std::fflush(stdout);
        receiver.first.clear();
        return !tree.isEmpty() && selected.size()==1 && selected.first().toString()==tabs->tabText(tabs->currentIndex());
#endif
    };
    auto click=[&](QWidget* target,QPoint point) {
        if (QApplication::activePopupWidget() || !target->visibleRegion().contains(point)) return false;
        const auto pos=target->mapTo(&window,point);
        if (window.childAt(pos)!=target) return false;
        QTest::mouseClick(window.windowHandle(),Qt::LeftButton,Qt::NoModifier,pos);
        return receiver.first==target;
    };
    auto drain=[&] {
        return QTest::qWaitFor([&] { return window.findChildren<QFutureWatcherBase*>().isEmpty()
            && QThreadPool::globalInstance()->activeThreadCount()==0; },3000);
    };
    // 先用原画布焦点展开文件菜单，走关板命令，等待失效的 A 返回。
    if (!gate.block()) return 9;
    window.requestOpenFileWithNetlist(a,net);
    QTest::keyClick(window.windowHandle(),Qt::Key_F);
    if (receiver.first!=canvas || !record("loading") || QApplication::activePopupWidget()!=menu) return 10;
    QTest::keyClick(menu->windowHandle(),Qt::Key_C);
    if (receiver.first!=menu || commands.size()!=1 || commands.first().first().toString()!="file.close"
        || !gate.finish() || !drain() || !record("empty") || session.original() || session.revision()!=2
        || !boards.isEmpty() || !nets.isEmpty() || browser->netlist()) return 11;
    const auto point=tabs->tabRect(index).center();
    if (tabs->tabAt(point)!=index || !click(tabs,point) || !record("tab") || tabs->currentIndex()!=index
        || browser->visibleRegion().isEmpty()) return 12;
    QTest::qWait(50);
    if (!record("tab-settled") || tabs->currentIndex()!=index) return 24;
    if (mode=="search" || mode=="letter") {
        if (mode=="search" && (!click(search,search->rect().center()) || !record("search"))) return 13;
        auto* focus=QApplication::focusWidget();
        if (!focus || focus->window()!=&window) return 14;
        QTest::keyClick(window.windowHandle(),Qt::Key_F);
        if (receiver.first!=focus || !record("letter")) return 15;
        if (mode=="search" && (focus!=search || search->text()!="f")) return 16;
        if (focus==canvas) {
            if (QApplication::activePopupWidget()!=menu || shown.size()!=2) return 17;
            QTest::keyClick(menu->windowHandle(),Qt::Key_Escape);
        } else if (QApplication::activePopupWidget() || shown.size()!=1) return 18;
        QTest::qWait(50);
        if (!record("after-letter")) return 25;
    } else {
        auto inspect=[&](const char* phase) {
#ifdef PT_TAB_SAMPLER
            // 后台完成不表示标签换行及停靠区布局已落定。只在首次请求前处理布局，不重采已发样本。
            QTest::qWait(30);
            const auto layout=snapshot(window);
            QTest::qWait(30);
            if (layout.isEmpty() || layout!=snapshot(window) || QApplication::activePopupWidget()) return false;
#endif
            if (keyboard) {
                if (QApplication::activePopupWidget() || QApplication::focusWidget()!=canvas) return false;
                QTest::keyClick(window.windowHandle(),Qt::Key_F);
                if (receiver.first!=canvas) return false;
            } else {
                const auto pos=bar->actionGeometry(menu->menuAction()).center();
                if (bar->actionAt(pos)!=menu->menuAction() || !click(bar,pos)) return false;
            }
            if (!record(phase) || QApplication::activePopupWidget()!=menu || tabs->currentIndex()!=index) return false;
            QTest::keyClick(menu->windowHandle(),Qt::Key_Escape);
            return receiver.first==menu && !QApplication::activePopupWidget();
        };
        if (mode=="net") {
            window.openNetlist(net);
            if (!drain() || !browser->netlist() || browser->netlist()->filePath!=net || nets.size()!=1) return 19;
        }
        // net 是专门的反例，继续装 B 用于证明其终态不能反推先前无 NET。
        if (!inspect("pre-b") || !record("dismissed") || session.original() || session.revision()!=2) return 20;
        QTest::qWait(50);
        if (!record("dismissed-settled")) return 26;
        // 单独的键盘退出对照；不在其它用例中自动补发或强制设焦。
        if (escape) {
            if (QApplication::activePopupWidget() || QApplication::focusWidget()!=bar) return 27;
            QTest::keyClick(window.windowHandle(),Qt::Key_Escape);
            QTest::qWait(50);
            if (receiver.first!=bar || !record("bar-escape")) return 28;
        }
        window.requestOpenFile(b);
        if (!drain() || !inspect("post-b") || !record("settled")) return 21;
        if (!session.original() || session.original()->filePath!=b || session.revision()!=3 || session.dirty()
            || session.canUndo() || session.canRedo() || boards.size()!=1 || !boards.first().first().toBool()
            || browser->netlist() || nets.size()!=int(mode=="net") || shown.size()!=3) return 22;
    }
    if (commands.size()!=1 || QApplication::activePopupWidget() || !unchanged(a,first) || !unchanged(b,second)
        || !unchanged(net,network) || !window.close()) return 23;
    return 0;
}

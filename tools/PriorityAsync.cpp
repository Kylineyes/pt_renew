// 单次合成输入、单次发布。这里是内部逻辑回归，不是正式竞争、真实截图或客户端资格。
#include "CliProbeCommon.h"
#include "PriorityGate.h"
#include <QListWidget>
#include <QLineEdit>
#include <QLabel>
#include <QWindow>

using namespace pt;
using namespace priority;
#define CHECK(x) do { if (!(x)) { event("failed",__LINE__);return 5; } } while (false)

int main(int argc,char** argv) {
    if (argc!=2 || qgetenv("QT_QPA_PLATFORM")!="offscreen") return 2;
    const QByteArray mode(argv[1]);
    const bool copper=mode.startsWith("copper-"), edit=mode.endsWith("-delete");
    if (mode!=(QByteArray(copper?"copper-":"net-")+(edit?"delete":"control"))) return 2;
    pt::test::FileDialogTestEnvironment env;
    if (!env.initialize(argc,argv) || QApplication::platformName()!="offscreen") return 3;
    const QByteArray pcb="PCB FILE 4\nFT\n100 100 400 500 10 1 42\nCOMP\nU1\nDIP\nValue\n"
        "0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2\nCP\n100 100 60 60 1 20 1 13\n1\n"
        "CP\n400 500 60 60 1 20 1 13\n2\nENDCOMP\nENDPCB\n";
    const QByteArray netA="[\nU1\nDIP\nValue\n\n\n\n]\n(\nSOURCE_A\nU1-1\nU1-2\n)\n";
    const QByteArray netB=QByteArray(netA).replace("SOURCE_A","SOURCE_B");
    const auto base=QDir::current();
    const auto board=base.filePath("ONE.PCB"), a=base.filePath("A.NET"), b=base.filePath("B.NET");
    CHECK(create(board,pcb) && create(a,netA) && create(b,netB));
    MainWindow w;
    auto* browser=w.findChild<NetlistBrowser*>();
    auto* canvas=w.findChild<BoardCanvas*>("boardCanvas");
    auto* details=w.findChild<QPlainTextEdit*>("netlistDetails");
    auto* issues=w.findChild<QListWidget*>("copperCoverageIssues");
    auto* coverage=w.findChild<QWidget*>("copperCoverageBox");
    auto* query=w.findChild<QLineEdit*>("netlistSearch");
    auto* open=w.findChild<QPushButton*>("netlistOpen");
    CHECK(browser && canvas && details && issues && coverage && query && open);
    CHECK(w.inspectFile(board) && browser->loadFile(a));
    w.show();CHECK(QTest::qWaitForWindowExposed(&w));
    browser->show();browser->raise();QTest::qWait(40);
    const auto& session=w.editSession();
    const auto old=session.document();
    const auto* original=browser->netlist();
    CHECK(original && original->filePath==a && browser->mapping().resolved==2 && old->tracks.size()==1);
    CHECK(!session.dirty() && session.revision()==2 && !session.canUndo());
    QSignalSpy netSignal(browser,&NetlistBrowser::netlistLoaded);
    QSignalSpy copperSignal(browser,&NetlistBrowser::copperAnalysisFinished);
    QSignalSpy commands(&w,&MainWindow::commandInvoked);
    event("request",session.revision());
    armed=true;
    if (copper) browser->runCopperAnalysis();
    else browser->requestFile(b);
    CHECK(ready.tryAcquire(1,1500));
    CHECK(!armed && !expired && (copper?browser->copperAnalysisRunning():!open->isEnabled()));
    CHECK(browser->netlist()==original && session.document()==old);
    CHECK(details->toPlainText().contains("正在后台执行")==copper);
    if (edit) {
        auto pos=canvas->mapTo(&w,canvas->boardToScreen({250,300}).toPoint());
        CHECK(w.childAt(pos)==canvas);
        QTest::mouseClick(w.windowHandle(),Qt::LeftButton,Qt::NoModifier,pos);
        CHECK(QApplication::focusWidget()==canvas && canvas->selection() && canvas->selection()->kind==PrimitiveKind::Track);
        QTest::keyClick(w.windowHandle(),Qt::Key_Delete);
        CHECK(commands.size()==1 && commands.first().first().toString()=="delete.track");
        CHECK(session.dirty() && session.revision()==3 && session.canUndo() && session.document()!=old);
        CHECK(canvas->document()==session.document().get() && session.document()->tracks.isEmpty());
        CHECK(browser->netlist()==original && browser->mapping().resolved==2);
        CHECK(!issues->count() && !coverage->isVisible() && !details->toPlainText().contains("正在后台执行"));
        query->setText("SOURCE_A");
        event("document-published",session.revision());
    }
    const auto published=session.document();
    const auto text=details->toPlainText();
    CHECK(!expired && !proceed.available() && netSignal.isEmpty() && copperSignal.isEmpty());
    event("offline-release");
    proceed.release();
    CHECK(QTest::qWaitFor([&]{return w.findChildren<QFutureWatcherBase*>().isEmpty()
          && QThreadPool::globalInstance()->activeThreadCount()==0;},2500));
    CHECK(!expired && !proceed.available() && session.document()==published && session.dirty()==edit);
    CHECK(open->isEnabled() && !browser->copperAnalysisRunning() && browser->mapping().resolved==2);
    if (edit) {
        CHECK(netSignal.isEmpty() && copperSignal.isEmpty() && browser->netlist()==original);
        CHECK(details->toPlainText()==text && query->text()=="SOURCE_A" && !coverage->isVisible() && issues->count()==0);
        CHECK(!text.contains("当前工作文档修订") && text.contains("SOURCE_A"));
    } else if (copper) {
        CHECK(browser->netlist()==original && copperSignal.size()==1 && netSignal.isEmpty());
        CHECK(issues->count()>0 && coverage->isVisible() && details->toPlainText().contains("当前工作文档修订：2"));
    } else {
        CHECK(netSignal.size()==1 && netSignal.first().first().toBool() && copperSignal.isEmpty());
        CHECK(browser->netlist()->filePath==b && details->toPlainText().contains("SOURCE_B"));
    }
    event("checked",session.revision());
    if (edit) QTest::keyClick(w.windowHandle(),Qt::Key_Z,Qt::ControlModifier);
    CHECK(!session.dirty() && session.document()->tracks.size()==1 && unchanged(board,pcb) && unchanged(a,netA) && unchanged(b,netB));
    CHECK(w.close());event("closed");
    return 0;
}

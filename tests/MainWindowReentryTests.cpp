#include "PadPairFixture.h"
#include "FileDialogTestEnvironment.h"
#include "NativeFlow.h"
#include "application/CommandCatalog.h"
#include "application/StudioBoard.h"
#include "ui/StudioViewport.h"
#include "ui/BoardCanvas.h"
#include "ui/MainWindow.h"
#include "ui/NetlistBrowser.h"

#include <QAccessible>
#include <QAction>
#include <QStatusTipEvent>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QListWidget>
#include <QWheelEvent>
#include <QMouseEvent>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QLabel>
#include <QLibraryInfo>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScopeGuard>
#include <QSemaphore>
#include <QSignalSpy>
#include <QSpinBox>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QThreadPool>
#include <QTimer>
#include <QtTest/QTest>

namespace {
const QByteArray board = "PCB FILE 4\r\nFT\r\n100 100 400 500 10 1\r\nFT\r\n600 100 900 100 12 6 42\r\nENDPCB\r\n";
const QByteArray other = "PCB FILE 4\r\nFT\r\n10 10 20 20 10 1\r\nENDPCB\r\n";

QByteArray identificationBoard() {
    QByteArray bytes="PCB FILE 4\nFT\n0 0 2000 0 8 11\nFT\n2000 0 2000 1400 8 11\n"
        "FT\n2000 1400 0 1400 8 11\nFT\n0 1400 0 0 8 11\n";
    for (int i=0;i<4;++i) {
        const auto x=QByteArray::number(i%2 ? 900 : 300),y=QByteArray::number(i<2 ? 500 : 1000);
        bytes+="COMP\nU"+QByteArray::number(i+1)+"\nPAIR\nX\n"+x+' '+y+" 50 0 5 7\n"+x+' '+y+" 50 0 5 7\n"
            +x+' '+y+" 1 2 2\nCP\n"+x+' '+y+" 100 100 2 0 1 1\n1\nENDCOMP\n";
    }
    return bytes+"FT\n300 500 900 500 20 1\nFV\n600 500 80 20\nFT\n1300 500 1600 500 20 1\n"
        "FT\n300 1000 900 1000 20 1\nNETDEF\nA\n(\nU1-1\nU2-1\n)\nNETDEF\nB\n(\nU3-1\n)\nNETDEF\nC\n(\nU4-1\n)\nENDPCB\n";
}

bool create(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::NewOnly) && file.write(bytes) == bytes.size();
}

QByteArray bytesOf(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

QAction* action(pt::MainWindow& window, const char* id) {
    return window.findChild<QAction*>(QString::fromLatin1(id));
}

bool startPadPair(pt::MainWindow& window,const std::function<void()>& trigger) {
    return pt::test::withDialog(window,"padPairEntry",trigger,[](QDialog* entry) {
        entry->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
    });
}

// 只截本测试进程自己的控件。文件名带数据行，重复执行不能覆盖旧图。
void capture(QWidget& widget, const QString& stage, const char* variable = "PT_TEST_SCREENSHOT_DIR") {
    const QString dir = qEnvironmentVariable(variable);
    if (dir.isEmpty()) return;
    const auto tag = QString::fromLatin1(QTest::currentDataTag());
    const QString name = (tag.isEmpty() ? stage : tag + '-' + stage) + ".png";
    QFile file(QDir(dir).filePath(name));
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::NewOnly));
    QVERIFY(widget.grab().save(&file, "PNG"));
}

class KeyShotFont {
    QFont previous = QApplication::font();
    int font = -1;
public:
    void prepare(const char* variable, const QString& required) {
        if (qEnvironmentVariableIsEmpty(variable)) return;
        font = QFontDatabase::addApplicationFont(QDir(qEnvironmentVariable("SystemRoot")).filePath("Fonts/msyh.ttc"));
        QVERIFY(font >= 0 && !QFontDatabase::applicationFontFamilies(font).isEmpty());
        QApplication::setFont(QFont(QFontDatabase::applicationFontFamilies(font).first(), 12));
        const QFontMetrics metrics(QApplication::font());
        for (QChar c : required) QVERIFY(metrics.inFont(c));
    }
    ~KeyShotFont() {
        if (font < 0) return;
        QApplication::setFont(previous);
        QFontDatabase::removeApplicationFont(font);
    }
};

void keyFile(QDialog* box, const QTemporaryDir& dir, const char* button, const QString& path) {
    QVERIFY(pt::test::withDialog(*box, "QFileDialog", [&] { box->findChild<QPushButton*>(button)->click(); }, [&](QDialog* dialog) {
        auto* chooser = qobject_cast<QFileDialog*>(dialog);
        QVERIFY(chooser);
        chooser->setDirectory(dir.path());
        chooser->findChild<QLineEdit*>("fileNameEdit")->setText(path);
        QCOMPARE(chooser->selectedFiles(), QStringList{dir.filePath(path)});
        dialog->accept();
    }));
}

// 仅在本测试进程内排队，不推测磁盘读取耗时。断言失败也会解除等待。
class ReadGate {
public:
    ReadGate() { pool->setMaxThreadCount(1); }
    ~ReadGate() {
        state->release.release();
        pool->waitForDone(5000);
        pool->setMaxThreadCount(previous);
    }
    bool enter() {
        pool->start([gate = state] {
            gate->started.release();
            if (!gate->release.tryAcquire(1, 15000)) gate->expired.release();
        });
        return state->started.tryAcquire(1, 5000);
    }
    void release() {
        state->release.release();
        QVERIFY(pool->waitForDone(5000));
        QCOMPARE(state->expired.available(), 0);
    }
private:
    struct State { QSemaphore started, release, expired; };
    const std::shared_ptr<State> state = std::make_shared<State>();
    QThreadPool* const pool = QThreadPool::globalInstance();
    const int previous = pool->maxThreadCount();
};

bool move(pt::MainWindow& window, QPointF delta) {
    auto* canvas = window.findChild<pt::BoardCanvas*>();
    return canvas && canvas->focusPrimitive({pt::PrimitiveKind::Track, 1}) && window.moveSelectedTrack(delta);
}

// 测试若遇意外嵌套框，解除本进程的模态并显式报错，不能把超时当取消成功。
void boundModal(QTimer& timer, pt::MainWindow& window) {
    QTimer::singleShot(8000, &timer, [&window] {
        if (auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            dialog && window.isAncestorOf(dialog)) {
            dialog->reject();
            QFAIL("主窗模态流程超时");
        }
    });
    timer.start(20);
}
}

class MainWindowReentryTests final : public QObject {
    Q_OBJECT
public:
    explicit MainWindowReentryTests(const pt::test::FileDialogTestEnvironment& environment)
        : m_environment(environment) {}
private:
    const pt::test::FileDialogTestEnvironment& m_environment;
private slots:
    void trackContinueFlow_data() {
        QTest::addColumn<QByteArray>("scenario");
        for (const auto* row:{"forward","reverse-turn","bottom","default-cancel","middle","branch","back-source","layer","source","rules","revision","board","reenter","text"})
            QTest::newRow(row)<<QByteArray(row);
    }
    void trackContinueFlow() {
        QFETCH(QByteArray,scenario);const int layer=scenario=="bottom" ? 6 : 1;
        constexpr auto shots="PT_QA_TRACK_CONTINUE_SHOTS";KeyShotFont font;
        font.prepare(shots,QStringLiteral("自由线端铜组网络同层接头未写入违规拒绝"));
        QTemporaryDir dir;QVERIFY(dir.isValid());const auto path=dir.filePath("continue.pcb"),net=dir.filePath("continue.net");
        auto bytes=pt::test::trackContinueBoard(layer);
        if (scenario=="branch") bytes.replace("ENDPCB","FT\n600 500 600 700 12 1\nENDPCB");
        QVERIFY(create(path,bytes) && create(net,pt::test::padPairNet()));
        pt::MainWindow w;w.resize(1800,1150);w.show();QVERIFY(QTest::qWaitForWindowExposed(&w) && w.inspectFile(path));
        auto* c=w.findChild<pt::BoardCanvas*>();auto* b=w.findChild<pt::NetlistBrowser*>();QVERIFY(b->loadFile(net));
        const auto original=w.editSession().document();const auto revision=w.editSession().revision();
        QVERIFY(pt::test::focusCanvas(c));
        QVERIFY(pt::test::menuDialog(c,Qt::Key_N,Qt::Key_W,"padPairEntry",[](QDialog* d) { d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click(); }));
        QTRY_VERIFY_WITH_TIMEOUT(w.padPairReady(),15000);QVERIFY(pt::test::focusCanvas(c));
        const auto click=[&](QPointF p) { QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->boardToScreen(p).toPoint()); };
        const bool reverse=scenario=="reverse-turn";
        if (reverse) click({900,500});
        click(scenario=="middle" ? QPointF(450,500) : QPointF(600,500));
        if (scenario=="middle" || scenario=="branch") {
            QVERIFY(c->property("padPairRejected").toBool());QCOMPARE(w.padPair().first(),-1);QTest::keyClick(c,Qt::Key_Escape);
            QCOMPARE(w.editSession().document(),original);QCOMPARE(bytesOf(path),bytes);return;
        }
        if (!reverse) click({900,500});
        QVERIFY(w.padPair().second()>=0);QVERIFY(w.padPair().description().contains(QStringLiteral("自由线端")));
        QTest::keyClick(c,Qt::Key_Space);QVERIFY(w.routePreview().active());
        if (reverse) { click({900,250});click({600,250});QTest::keyClick(c,Qt::Key_Backspace);click({600,250}); }
        if (scenario=="back-source") click({450,500});
        click(reverse ? QPointF(601,501) : QPointF(901,501));
        if (scenario=="back-source") {
            QVERIFY(!c->property("routeCommitAllowed").toBool());capture(w,"rejected",shots);QTest::keyClick(c,Qt::Key_Escape);QVERIFY(!w.editSession().dirty());return;
        }
        QVERIFY(w.routePreview().candidate().completed && c->property("routeCommitAllowed").toBool());
        if (scenario=="forward" || reverse) capture(w,"ready",shots);
        const auto candidate=w.routePreview().candidate();
        const bool invalidation=QList<QByteArray>{"layer","source","rules","revision","board","reenter","text"}.contains(scenario);
        if (invalidation) {
            if (scenario=="layer") c->setLayerVisible(layer,false);
            if (scenario=="source") b->clearExternal();
            if (scenario=="rules") action(w,"view.grid")->trigger();
            if (scenario=="revision") { auto& s=const_cast<pt::BoardEditSession&>(w.editSession());s.reset(s.original());c->setDocument(s.document()); }
            if (scenario=="board") QVERIFY(w.inspectFile(path));
            if (scenario=="reenter") { QVERIFY(startPadPair(w,[&] { action(w,"netlist.pair")->trigger(); }));QTRY_VERIFY_WITH_TIMEOUT(w.padPairReady(),15000);QVERIFY(!w.routePreview().active());QTest::keyClick(c,Qt::Key_Escape); }
            if (scenario=="text") w.findChild<QPlainTextEdit*>("padPairText")->setFocus();
            QTRY_VERIFY(!w.routePreview().active());QVERIFY(!w.editSession().dirty() && !w.editSession().canUndo());QCOMPARE(bytesOf(path),bytes);return;
        }
        QVERIFY(pt::test::keyDialog(c,Qt::Key_Return,"manualRouteConfirm",[&](QDialog* d) {
            auto* buttons=d->findChild<QDialogButtonBox*>();QVERIFY(buttons->button(QDialogButtonBox::Cancel)->isDefault());
            if (scenario=="default-cancel") QTest::keyClick(d,Qt::Key_Return);else buttons->button(QDialogButtonBox::Ok)->click();
        }));
        if (scenario=="default-cancel") { QCOMPARE(w.editSession().document(),original);QCOMPARE(w.editSession().revision(),revision);return; }
        QVERIFY(w.editSession().dirty());QCOMPARE(w.editSession().revision(),revision+1);
        auto expected=bytes;QByteArray addition;
        for (qsizetype i=1;i<candidate.vertices.size();++i) {
            const auto a=candidate.vertices[i-1],z=candidate.vertices[i];
            addition+="FT\r\n"+QByteArray::number(qint64(a.x()))+' '+QByteArray::number(qint64(a.y()))+' '+QByteArray::number(qint64(z.x()))+' '+QByteArray::number(qint64(z.y()))+" 12 "+QByteArray::number(layer)+"\r\n";
        }
        expected.insert(expected.indexOf("ENDPCB"),addition);
        action(w,"edit.undo")->trigger();QVERIFY(!w.editSession().dirty());QCOMPARE(w.editSession().document()->tracks.size(),original->tracks.size());
        action(w,"edit.redo")->trigger();QString error;const auto saved=dir.filePath("continued.pcb");
        QVERIFY2(w.saveAsFile(saved,&error),qPrintable(error));QCOMPARE(bytesOf(saved),expected);
        QVERIFY(w.inspectFile(saved) && b->loadFile(net));const auto own=pt::copperOwnership(*w.editSession().document(),*b->activeFor(w.editSession().document().get()));
        QVERIFY(own.error.isEmpty());QCOMPARE(own.padGroups.value(0),own.padGroups.value(1));QVERIFY(own.padGroups.value(0)!=own.padGroups.value(2));
        QCOMPARE(bytesOf(path),bytes);QCOMPARE(bytesOf(net),pt::test::padPairNet());
    }
    void initTestCase() {
        QVERIFY(QApplication::testAttribute(Qt::AA_DontUseNativeDialogs));
        qInfo() << "实际 Qt 平台：" << QApplication::platformName();
#ifdef Q_OS_WIN
        if (QApplication::platformName() == "windows") {
            const auto plugin = GetModuleHandleW(QLibraryInfo::isDebugBuild() ? L"qwindowsd.dll" : L"qwindows.dll");
            QVERIFY2(plugin, "未加载 Windows 平台插件");
            wchar_t path[32768];
            const auto length = GetModuleFileNameW(plugin, path, 32768);
            QVERIFY(length > 0 && length < 32768);
            qInfo().noquote() << "本进程 Windows 平台插件：" << QString::fromWCharArray(path, length);
        }
#endif
    }

    void manualRouteSequenceFlow_data() {
        QTest::addColumn<QByteArray>("scenario");
        QTest::newRow("enter-menu")<<QByteArray("enter-menu");
        QTest::newRow("menu-enter-bottom")<<QByteArray("menu-enter-bottom");
    }
    void manualRouteSequenceFlow() {
        QFETCH(QByteArray,scenario);const int layer=scenario.endsWith("bottom") ? 6 : 1;
        constexpr auto shots="PT_QA_MANUAL_SEQUENCE_SHOTS";
        KeyShotFont font;font.prepare(shots,QStringLiteral("连续两条同层提交撤销重做默认取消待布"));
        QTemporaryDir dir;const auto path=dir.filePath("sequence.pcb"),net=dir.filePath("sequence.net"),saved=dir.filePath("both.pcb");
        auto bytes=pt::test::padPairBoard();if (layer==6) bytes.replace("100 100 2 0 0 1","100 100 2 0 0 6");
        QVERIFY(create(path,bytes) && create(net,pt::test::padPairNet()));
        const auto wrong=dir.filePath("wrong.net");QVERIFY(create(wrong,pt::test::padPairNet().replace("\nA\n","\nOTHER\n")));
        pt::MainWindow w;w.resize(1800,1150);w.show();QVERIFY(QTest::qWaitForWindowExposed(&w) && w.inspectFile(path));
        auto* c=w.findChild<pt::BoardCanvas*>();auto* b=w.findChild<pt::NetlistBrowser*>();QVERIFY(b->loadFile(net));
        const auto original=w.editSession().document();const auto revision=w.editSession().revision();
        const auto click=[&](QPointF point) { QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->boardToScreen(point).toPoint()); };
        const auto draw=[&](QPointF first,QPointF second) {
            if (!action(w,"netlist.pair")->isEnabled() || !pt::test::focusCanvas(c)
                || !startPadPair(w,[&] { action(w,"netlist.pair")->trigger(); })) return false;
            if (!QTest::qWaitFor([&] { return w.padPairReady(); },15000) || !pt::test::focusCanvas(c)) return false;
            click(first);click(second);QTest::keyClick(c,Qt::Key_Space);click(second);
            return w.routePreview().candidate().completed && c->property("routeCommitAllowed").toBool();
        };
        const auto commit=[&](bool menu) {
            const auto accept=[](QDialog* dialog) {
                auto* buttons=dialog->findChild<QDialogButtonBox*>();QVERIFY(buttons->button(QDialogButtonBox::Cancel)->isDefault());
                buttons->button(QDialogButtonBox::Ok)->click();
            };
            return menu ? pt::test::menuDialog(c,Qt::Key_N,Qt::Key_Q,"manualRouteConfirm",accept)
                        : pt::test::keyDialog(c,Qt::Key_Return,"manualRouteConfirm",accept);
        };
        const bool menuFirst=layer==6;
        QVERIFY(draw({300,500},{900,500}));QVERIFY(commit(menuFirst));
        QCOMPARE(w.editSession().revision(),revision+1);QVERIFY(w.editSession().dirty() && w.editSession().canUndo());
        // 不另存、不重开、不替换工作会话，直接进入第二对独立引脚。
        QVERIFY2(action(w,"netlist.pair")->isEnabled(),"首笔提交后当前工作副本仍须允许经核对的新两盘会话");
        QVERIFY(draw({900,1000},{1500,1000}));QVERIFY(commit(!menuFirst));
        QCOMPARE(w.editSession().revision(),revision+2);QCOMPARE(w.editSession().document()->tracks.size(),original->tracks.size()+2);
        if (layer==1) capture(w,"two",shots);
        QString error;const auto beforeWrong=w.editSession().document();QVERIFY(b->loadFile(wrong));
        QVERIFY(!action(w,"netlist.pair")->isEnabled());QVERIFY(!w.saveAsFile(dir.filePath("wrong.pcb"),&error));
        QVERIFY(!QFileInfo::exists(dir.filePath("wrong.pcb")));QCOMPARE(w.editSession().document(),beforeWrong);QCOMPARE(w.editSession().revision(),revision+2);
        QVERIFY(b->loadFile(net));QVERIFY(w.editSession().canUndo() && !w.editSession().canRedo());
        auto firstBytes=bytes;firstBytes.insert(firstBytes.indexOf("ENDPCB"),"FT\r\n300 500 900 500 12 "+QByteArray::number(layer)+"\r\n");
        auto bothBytes=firstBytes;bothBytes.insert(bothBytes.indexOf("ENDPCB"),"FT\r\n900 1000 1500 1000 12 "+QByteArray::number(layer)+"\r\n");
        action(w,"edit.undo")->trigger();QCOMPARE(w.editSession().document()->tracks.size(),original->tracks.size()+1);
        QVERIFY(w.saveAsFile(dir.filePath("undo-second.pcb"),&error));QCOMPARE(bytesOf(dir.filePath("undo-second.pcb")),firstBytes);
        action(w,"edit.undo")->trigger();QCOMPARE(w.editSession().document()->tracks.size(),original->tracks.size());
        QVERIFY(w.saveAsFile(dir.filePath("undo-all.pcb"),&error));QCOMPARE(bytesOf(dir.filePath("undo-all.pcb")),bytes);
        action(w,"edit.redo")->trigger();QCOMPARE(w.editSession().document()->tracks.size(),original->tracks.size()+1);
        action(w,"edit.redo")->trigger();QCOMPARE(w.editSession().document()->tracks.size(),original->tracks.size()+2);
        QVERIFY(w.saveAsFile(saved,&error));QCOMPARE(bytesOf(saved),bothBytes);QVERIFY(!w.editSession().dirty());
        QVERIFY(w.inspectFile(saved) && b->loadFile(net));
        const auto ownership=pt::copperOwnership(*w.editSession().document(),*b->activeFor(w.editSession().document().get()));
        QVERIFY(ownership.error.isEmpty());QCOMPARE(ownership.padGroups.value(0),ownership.padGroups.value(1));
        QCOMPARE(ownership.padGroups.value(3),ownership.padGroups.value(4));QVERIFY(ownership.padGroups.value(0)!=ownership.padGroups.value(3));
        QVERIFY(pt::test::focusCanvas(c));QVERIFY(startPadPair(w,[&] { action(w,"netlist.pair")->trigger(); }));QTRY_VERIFY_WITH_TIMEOUT(w.padPairReady(),15000);
        QVERIFY(pt::test::focusCanvas(c));click({300,500});QCOMPARE(c->property("padPairRemaining").toInt(),1);
        if (layer==6) capture(w,"reopened",shots);QTest::keyClick(c,Qt::Key_Escape);
        QCOMPARE(bytesOf(path),bytes);QCOMPARE(bytesOf(net),pt::test::padPairNet());
    }
    void manualRouteFlow_data() {
        QTest::addColumn<QByteArray>("scenario");
        for (const auto* tag:{"enter","menu","default-cancel","third","last","layer","source","switch-net","rules","reenter","revision","board","command-reentry","text","consume-layer","consume-reenter"})
            QTest::newRow(tag)<<QByteArray(tag);
    }
    void manualRouteFlow() {
        QFETCH(QByteArray,scenario);
        constexpr auto shots="PT_QA_MANUAL_ROUTE_SHOTS";
        KeyShotFont font;font.prepare(shots,QStringLiteral("整条提交确认默认取消同层手工布线撤销重做第三组拒绝"));
        QTemporaryDir dir;const auto path=dir.filePath("manual.pcb"),net=dir.filePath("manual.net"),saved=dir.filePath("saved.pcb");
        auto bytes=pt::test::routeRuleBoard("third");
        if (scenario=="last") bytes.replace("ENDPCB","FT\n900 350 1500 1000 20 1\nENDPCB");
        QVERIFY(create(path,bytes) && create(net,pt::test::padPairNet()));
        pt::MainWindow w;w.resize(1800,1150);w.show();QVERIFY(QTest::qWaitForWindowExposed(&w) && w.inspectFile(path));
        auto* c=w.findChild<pt::BoardCanvas*>();auto* b=w.findChild<pt::NetlistBrowser*>();QVERIFY(b->loadFile(net));
        const auto original=w.editSession().document();const auto revision=w.editSession().revision();
        QVERIFY(pt::test::focusCanvas(c));QVERIFY(startPadPair(w,[&] { action(w,"netlist.pair")->trigger(); }));
        QTRY_VERIFY_WITH_TIMEOUT(w.padPairReady(),15000);QVERIFY(pt::test::focusCanvas(c));
        const auto click=[&](QPointF p) { QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->boardToScreen(p).toPoint()); };
        click({300,500});click({900,500});QTest::keyClick(c,Qt::Key_Space);
        if (scenario=="third") click({900,500});
        else { click({300,250});click({900,250});click({900,500}); }
        QVERIFY(w.routePreview().candidate().completed);
        if (scenario=="third" || scenario=="last") {
            QVERIFY(!c->property("routeCommitAllowed").toBool());QVERIFY(!action(w,"netlist.pair.commit")->isEnabled());
            QTest::keyClick(c,Qt::Key_Return);QVERIFY(!QApplication::activeModalWidget());
            if (scenario=="third") capture(w,"rejected",shots);
            QVERIFY(w.editSession().document()==original && !w.editSession().dirty());QTest::keyClick(c,Qt::Key_Escape);return;
        }
        QVERIFY(c->property("routeCommitAllowed").toBool() && action(w,"netlist.pair.commit")->isEnabled());
        if (scenario=="text") {
            auto* text=w.findChild<QPlainTextEdit*>("padPairText");text->setFocus();QTRY_VERIFY(!w.padPairActive());
            QTest::keyClick(text,Qt::Key_Return);QVERIFY(!QApplication::activeModalWidget());QVERIFY(!w.editSession().dirty());return;
        }
        if (scenario=="command-reentry") {
            connect(&w,&pt::MainWindow::commandInvoked,&w,[&](const QString& id) { if (id=="netlist.pair.commit") b->clearExternal(); });
            QTest::keyClick(c,Qt::Key_Return);QVERIFY(!QApplication::activeModalWidget());QVERIFY(!w.editSession().dirty());return;
        }
        if (scenario.startsWith("consume-")) {
            bool invalidated=false;
            auto* text=w.findChild<QPlainTextEdit*>("padPairText");
            connect(text,&QPlainTextEdit::textChanged,&w,[&] {
                if (invalidated || !text->toPlainText().contains(QStringLiteral("候选已作废"))) return;
                invalidated=true;
                if (scenario=="consume-layer") { c->setLayerVisible(6,false);c->setLayerVisible(6,true); }
                else c->padPairCommitRequested();
            });
            QTest::keyClick(c,Qt::Key_Return);QVERIFY(invalidated && !QApplication::activeModalWidget());
            QCOMPARE(w.editSession().document(),original);QCOMPARE(w.editSession().revision(),revision);
            QVERIFY(!w.editSession().dirty() && !w.editSession().canUndo() && !w.editSession().canRedo());return;
        }
        if (scenario=="menu") {
            auto* menu=w.findChild<QMenu*>("menu.N");
            QTest::mouseClick(w.menuBar(),Qt::LeftButton,Qt::NoModifier,w.menuBar()->actionGeometry(menu->menuAction()).center());
            QTRY_VERIFY(menu->isVisible());
            QVERIFY(action(w,"netlist.pair.commit")->isEnabled());
            QVERIFY(pt::test::withDialog(w,"manualRouteConfirm",[&] {
                QTest::mouseClick(menu,Qt::LeftButton,Qt::NoModifier,menu->actionGeometry(action(w,"netlist.pair.commit")).center());
            },[&](QDialog* dialog) {
                auto* buttons=dialog->findChild<QDialogButtonBox*>();QVERIFY(buttons->button(QDialogButtonBox::Cancel)->isDefault());
                capture(*dialog,"confirm",shots);buttons->button(QDialogButtonBox::Ok)->click();
            }));
        } else {
            QVERIFY(pt::test::withDialog(w,"manualRouteConfirm",[&] { QTest::keyClick(c,Qt::Key_Return); },[&](QDialog* dialog) {
                auto* buttons=dialog->findChild<QDialogButtonBox*>();QVERIFY(buttons->button(QDialogButtonBox::Cancel)->isDefault());
                if (scenario=="enter") buttons->button(QDialogButtonBox::Ok)->click();
                else if (scenario=="default-cancel") QTest::keyClick(dialog,Qt::Key_Return);
                else {
                    if (scenario=="layer") { c->setLayerVisible(6,false);c->setLayerVisible(6,true); }
                    if (scenario=="source") QVERIFY(b->loadFile(net));
                    if (scenario=="switch-net") b->clearExternal();
                    if (scenario=="rules") action(w,"view.grid")->trigger();
                    if (scenario=="reenter") c->padPairCommitRequested();
                    if (scenario=="revision") { auto& session=const_cast<pt::BoardEditSession&>(w.editSession());session.reset(session.original());c->setDocument(session.document()); }
                    if (scenario=="board") QVERIFY(w.inspectFile(path));
                    // 即使测试调用者随后伪造accept，已失效的上下文仍无权提交。
                    dialog->accept();
                }
            }));
        }
        if (scenario!="enter" && scenario!="menu") {
            QVERIFY(!w.editSession().dirty() && !w.editSession().canUndo() && !w.editSession().canRedo());
            QCOMPARE(bytesOf(path),bytes);QVERIFY(!QFileInfo::exists(saved));return;
        }
        QVERIFY(w.editSession().dirty() && w.editSession().canUndo());QCOMPARE(w.editSession().revision(),revision+1);
        auto expected=bytes;expected.insert(expected.indexOf("ENDPCB"),"FT\r\n300 500 300 250 12 1\r\nFT\r\n300 250 900 250 12 1\r\nFT\r\n900 250 900 500 12 1\r\n");
        QVERIFY(!w.padPairActive());if (scenario=="enter") capture(w,"result",shots);
        action(w,"edit.undo")->trigger();QCOMPARE(w.editSession().document()->tracks.size(),original->tracks.size());QVERIFY(!w.editSession().dirty());
        action(w,"edit.redo")->trigger();QCOMPARE(w.editSession().revision(),revision+3);QVERIFY(w.editSession().dirty());
        QString error;QVERIFY2(w.saveAsFile(saved,&error),qPrintable(error));QCOMPARE(bytesOf(saved),expected);QCOMPARE(bytesOf(path),bytes);
        QVERIFY(w.inspectFile(saved) && b->loadFile(net));QVERIFY(!w.editSession().dirty());
        QVERIFY(pt::test::focusCanvas(c));QVERIFY(startPadPair(w,[&] { action(w,"netlist.pair")->trigger(); }));QTRY_VERIFY_WITH_TIMEOUT(w.padPairReady(),15000);
        QVERIFY(pt::test::focusCanvas(c));click({300,500});QCOMPARE(c->property("padPairRemaining").toInt(),1);
        click({900,500});QVERIFY(c->property("padPairRejected").toBool());QCOMPARE(c->property("padPairSecond").toInt(),-1);
        if (scenario=="enter") capture(w,"reopened",shots);QTest::keyClick(c,Qt::Key_Escape);
        QCOMPARE(bytesOf(net),pt::test::padPairNet());
    }
    void routeRulesFlow_data() {
        QTest::addColumn<QByteArray>("scenario");
        for (const auto* tag:{"legal","middle","third","hidden-via","unowned","keepout","back-corrected"})
            QTest::newRow(tag)<<QByteArray(tag);
    }
    void routeRulesFlow() {
        QFETCH(QByteArray,scenario);
        constexpr auto shots="PT_QA_ROUTE_RULES_SHOTS";
        KeyShotFont font;font.prepare(shots,QStringLiteral("实时规则反馈违规未知禁止提交整段端帽拐角隐藏归属铜组净距线宽合法"));
        QTemporaryDir dir;const auto path=dir.filePath("rules.pcb"),net=dir.filePath("rules.net");
        const auto bytes=pt::test::routeRuleBoard(scenario=="back-corrected" ? QByteArray("middle") : scenario),network=pt::test::padPairNet();
        QVERIFY(create(path,bytes) && create(net,network));
        pt::MainWindow w;w.resize(1800,1150);w.show();QVERIFY(QTest::qWaitForWindowExposed(&w) && w.inspectFile(path));
        auto* c=w.findChild<pt::BoardCanvas*>();auto* b=w.findChild<pt::NetlistBrowser*>();QVERIFY(b->loadFile(net));
        const auto original=w.editSession().document();const auto revision=w.editSession().revision();
        if (scenario=="hidden-via") { c->setLayerVisible(6,false);c->setLayerVisible(13,false); }
        QVERIFY(pt::test::focusCanvas(c));
        // 实际旧PCB主窗口键鼠入口，非独立画板。
        auto* menu=w.findChild<QMenu*>("menu.N");QVERIFY(pt::test::openMenu(c,menu,Qt::Key_N));
        QVERIFY(startPadPair(w,[&] { QTest::keyClick(menu,Qt::Key_W); }));
        QTRY_VERIFY_WITH_TIMEOUT(w.padPairReady(),15000);QVERIFY(pt::test::focusCanvas(c));
        const auto click=[&](QPointF p) { QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->boardToScreen(p).toPoint()); };
        click({300,500});click({900,500});QTest::keyClick(c,Qt::Key_Space);QVERIFY(w.routePreview().active());
        QTest::mouseMove(c,c->boardToScreen({850,450}).toPoint());
        QTest::mouseMove(c,c->boardToScreen({900,500}).toPoint());
        QCOMPARE(c->property("routeRulesPassed").toBool(),scenario=="legal");
        QVERIFY(!c->property("routeCommitAllowed").toBool());
        if (scenario=="hidden-via") {
            QVERIFY(c->property("routeRuleViolations").toInt()>0);
            QVERIFY(c->padPairPreview()->notice.contains("过孔") && c->padPairPreview()->notice.contains("层 13"));
            QVERIFY(!c->layerVisible(13) && !c->layerVisible(6));
        }
        click({900,500});QVERIFY(w.routePreview().candidate().completed);
        QCOMPARE(c->property("routeRulesPassed").toBool(),scenario=="legal");
        QCOMPARE(c->property("routeCommitAllowed").toBool(),scenario=="legal");
        const auto notice=c->padPairPreview()->notice;
        QVERIFY(notice.contains("线宽 12") && notice.contains("禁止提交") && notice.contains("规则："));
        if (scenario=="middle") {
            QVERIFY(!c->padPairPreview()->obstacles.isEmpty());QVERIFY(notice.contains("走线") && notice.contains("异网"));
        }
        if (scenario=="unowned") { QVERIFY(c->property("routeRuleUnknown").toInt()>0);QVERIFY(notice.contains("无归属铜")); }
        if (scenario=="third") QVERIFY(notice.contains("第三铜组"));
        if (scenario=="back-corrected") {
            QVERIFY(!c->property("routeRulesPassed").toBool());QTest::keyClick(c,Qt::Key_Backspace);
            QVERIFY(!w.routePreview().candidate().completed);
            click({300,250});click({900,250});click({900,500});
            QVERIFY(w.routePreview().candidate().completed && c->property("routeRulesPassed").toBool());
            QCOMPARE(c->property("routeRuleViolations").toInt(),0);QCOMPARE(c->property("routeRuleUnknown").toInt(),0);
        }
        if (scenario=="legal" || scenario=="middle" || scenario=="unowned" || scenario=="back-corrected") capture(w,"result",shots);
        QCOMPARE(c->property("routeCommitAllowed").toBool(),scenario=="legal" || scenario=="back-corrected");QTest::keyClick(c,Qt::Key_Escape);
        QVERIFY(!w.routePreview().active() && !c->property("routeRulesPassed").toBool());
        QVERIFY(w.editSession().document()==original);QCOMPARE(w.editSession().revision(),revision);
        QVERIFY(!w.editSession().dirty() && !w.editSession().canUndo() && !w.editSession().canRedo());
        QCOMPARE(bytesOf(path),bytes);QCOMPARE(bytesOf(net),network);
    }
    void routePreviewFlow_data() {
        QTest::addColumn<bool>("nonGrid");QTest::newRow("grid")<<false;QTest::newRow("non-grid")<<true;
    }
    void routePreviewFlow() {
        QFETCH(bool,nonGrid);
        constexpr auto shots="PT_QA_ROUTE_PREVIEW_SHOTS";
        KeyShotFont font;font.prepare(shots,QStringLiteral("手工折线试走预览完成未写入目标中心水平垂直累计当前长度拒绝自交折返板框"));
        QTemporaryDir dir;const auto path=dir.filePath("route.pcb"),net=dir.filePath("route.net");
        const auto bytes=pt::test::routePreviewBoard(nonGrid),network=pt::test::padPairNet();
        QVERIFY(create(path,bytes) && create(net,network));
        pt::MainWindow w;w.resize(1800,1150);w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w) && w.inspectFile(path));
        auto* c=w.findChild<pt::BoardCanvas*>();auto* b=w.findChild<pt::NetlistBrowser*>();QVERIFY(b->loadFile(net));
        const auto board=w.editSession().document();const auto revision=w.editSession().revision();
        const auto click=[&](QPointF p) { QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->boardToScreen(p).toPoint()); };
        const auto hover=[&](QPointF p) { QTest::mouseMove(c,c->boardToScreen(p).toPoint()); };
        QVERIFY(pt::test::focusCanvas(c));
        QVERIFY(startPadPair(w,[&] { action(w,"netlist.pair")->trigger(); }));QTRY_VERIFY_WITH_TIMEOUT(w.padPairReady(),15000);
        QVERIFY(pt::test::focusCanvas(c));
        auto* start=w.findChild<QPushButton*>("routePreviewStart");QVERIFY(start && !start->isEnabled());
        QTest::keyClick(c,Qt::Key_Space);QVERIFY(!w.routePreview().active());
        click({300,500});click(nonGrid ? QPointF(913,537) : QPointF(900,500));QVERIFY(start->isEnabled());
        if (nonGrid) QTest::mouseClick(start,Qt::LeftButton);else QTest::keyClick(c,Qt::Key_Space);
        QVERIFY(w.routePreview().active());QVERIFY(c->hasFocus());QCOMPARE(w.routePreview().candidate().vertices,QList<QPointF>({{300,500}}));
        QTest::keyClick(c,Qt::Key_Backspace);QCOMPARE(w.routePreview().candidate().vertices.size(),1);
        click({300,500});QVERIFY(c->property("routePreviewRejected").toBool());
        if (nonGrid) {
            click({600,500});click({600,537});hover({914,538});
            QCOMPARE(c->padPairPreview()->end,std::optional<QPointF>({913,537}));click({914,538});
        } else {
            hover({600,800});QCOMPARE(c->padPairPreview()->end,std::optional<QPointF>({600,800}));
            QVERIFY(w.routePreview().length()==0 && c->property("routePreviewLength").toDouble()>424);
            capture(w,"preview",shots);click({600,800});
            click({450,650});QVERIFY(c->property("routePreviewRejected").toBool());QCOMPARE(w.routePreview().candidate().vertices.size(),2);
            capture(w,"rejected",shots);
            click({900,800});QCOMPARE(w.routePreview().candidate().vertices.size(),3);
            QTest::keyClick(c,Qt::Key_Backspace);QCOMPARE(w.routePreview().candidate().vertices,QList<QPointF>({{300,500},{600,800}}));
            click({900,800});
            const auto vertices=w.routePreview().candidate().vertices;
            const auto screen=c->boardToScreen({900,500});
            QWheelEvent wheel(screen,c->mapToGlobal(screen.toPoint()),{},QPoint(0,120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
            QApplication::sendEvent(c,&wheel);QCOMPARE(w.routePreview().candidate().vertices,vertices);
            QTest::mousePress(c,Qt::MiddleButton,Qt::NoModifier,screen.toPoint());
            QMouseEvent move(QEvent::MouseMove,screen+QPointF(40,20),c->mapToGlobal((screen+QPointF(40,20)).toPoint()),Qt::NoButton,Qt::MiddleButton,Qt::NoModifier);
            QApplication::sendEvent(c,&move);QTest::mouseRelease(c,Qt::MiddleButton,Qt::NoModifier,(screen+QPointF(40,20)).toPoint());
            QCOMPARE(w.routePreview().candidate().vertices,vertices);click({900,500});
        }
        QVERIFY(w.routePreview().candidate().completed);QCOMPARE(w.routePreview().candidate().vertices.last(),nonGrid ? QPointF(913,537) : QPointF(900,500));
        QVERIFY(c->padPairPreview()->notice.contains("完成") && c->padPairPreview()->notice.contains("未写入"));
        capture(w,"completed",shots);
        const auto vertices=w.routePreview().candidate().vertices;QTest::keyClick(c,Qt::Key_Space);QCOMPARE(w.routePreview().candidate().vertices,vertices);
        QTest::keyClick(c,Qt::Key_Backspace);QVERIFY(!w.routePreview().candidate().completed);QCOMPARE(w.routePreview().candidate().vertices.size(),vertices.size()-1);
        QTest::keyClick(c,Qt::Key_Escape);QVERIFY(!w.routePreview().active() && !w.padPairActive());
        w.activateWindow();QTRY_VERIFY(w.isActiveWindow());b->show();b->raise();
        auto* search=b->findChild<QLineEdit*>("netlistSearch");search->setFocus();QTRY_VERIFY(search->hasFocus());
        search->setText("AB");QTest::keyClick(search,Qt::Key_Space);QTest::keyClick(search,Qt::Key_Backspace);
        QCOMPARE(search->text(),QStringLiteral("AB"));QVERIFY(!w.routePreview().active());
        QVERIFY(w.editSession().document()==board);QCOMPARE(w.editSession().revision(),revision);
        QVERIFY(!w.editSession().dirty() && !w.editSession().canUndo() && !w.editSession().canRedo());
        QCOMPARE(bytesOf(path),bytes);QCOMPARE(bytesOf(net),network);
    }
    void routePreviewInvalidation_data() {
        QTest::addColumn<QString>("scenario");
        for (const auto* tag:{"escape","focus","deactivate","hide","layer","source","source-failure","clear-source","board","board-failure",
            "revision","rules","reenter","response-reentry","command-reentry","command-recursive","destroy-active","completed-source"})
            QTest::newRow(tag)<<QString::fromLatin1(tag);
    }
    void routePreviewInvalidation() {
        QFETCH(QString,scenario);QTemporaryDir dir;
        const auto path=dir.filePath("route.pcb"),net=dir.filePath("route.net");
        const auto bytes=pt::test::padPairBoard(),network=pt::test::padPairNet();QVERIFY(create(path,bytes) && create(net,network));
        pt::MainWindow w;w.resize(1600,1050);w.show();QVERIFY(QTest::qWaitForWindowExposed(&w) && w.inspectFile(path));
        auto* c=w.findChild<pt::BoardCanvas*>();auto* b=w.findChild<pt::NetlistBrowser*>();QVERIFY(b->loadFile(net));
        const auto revision=w.editSession().revision();QVERIFY(pt::test::focusCanvas(c));
        QVERIFY(startPadPair(w,[&] { action(w,"netlist.pair")->trigger(); }));QTRY_VERIFY_WITH_TIMEOUT(w.padPairReady(),15000);
        QVERIFY(pt::test::focusCanvas(c));
        const auto click=[&](QPointF p) { QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->boardToScreen(p).toPoint()); };
        click({300,500});click({900,500});
        if (scenario=="command-reentry" || scenario=="command-recursive") {
            connect(&w,&pt::MainWindow::commandInvoked,&w,[&](const QString& id) {
                if (id!="netlist.pair.preview") return;
                if (scenario=="command-reentry") b->clearExternal();else QTest::keyClick(c,Qt::Key_Space);
            });
            QTest::keyClick(c,Qt::Key_Space);
        } else {
            QTest::keyClick(c,Qt::Key_Space);QVERIFY(w.routePreview().active());click({600,800});
        }
        if (scenario=="destroy-active") return;
        if (scenario=="escape") QTest::keyClick(c,Qt::Key_Escape);
        if (scenario=="focus") { w.activateWindow();QTRY_VERIFY(w.isActiveWindow());w.findChild<QPlainTextEdit*>("padPairText")->setFocus(); }
        if (scenario=="deactivate") { QEvent event(QEvent::WindowDeactivate);QApplication::sendEvent(&w,&event); }
        if (scenario=="hide") c->hide();
        if (scenario=="layer") c->setLayerVisible(6,false);
        if (scenario=="source") QVERIFY(b->loadFile(net));
        if (scenario=="source-failure") QVERIFY(!b->loadFile(dir.filePath("missing.net")));
        if (scenario=="clear-source") b->clearExternal();
        if (scenario=="board") QVERIFY(w.inspectFile(path));
        if (scenario=="board-failure") QVERIFY(!w.inspectFile(dir.filePath("missing.pcb")));
        if (scenario=="revision") { auto& session=const_cast<pt::BoardEditSession&>(w.editSession());session.reset(session.original());c->setDocument(session.document()); }
        if (scenario=="rules") action(w,"view.grid")->trigger();
        if (scenario=="reenter") {
            QVERIFY(startPadPair(w,[&] { action(w,"netlist.pair")->trigger(); }));QTRY_VERIFY_WITH_TIMEOUT(w.padPairReady(),15000);
            QVERIFY(!w.routePreview().active());QTest::keyClick(c,Qt::Key_Escape);
        }
        if (scenario=="response-reentry") {
            bool called=false;connect(w.findChild<QPlainTextEdit*>("padPairText"),&QPlainTextEdit::textChanged,&w,[&] { if (!called) {called=true;b->clearExternal();} });
            click({900,800});QVERIFY(called);
        }
        if (scenario=="completed-source") { click({900,500});QVERIFY(w.routePreview().candidate().completed);b->clearExternal(); }
        QTRY_VERIFY(!w.padPairActive());QVERIFY(!w.routePreview().active() && !c->padPairPreview());
        QVERIFY(!c->property("routeRulesPassed").toBool() && !c->property("routeCommitAllowed").toBool());
        QTest::keyClick(c,Qt::Key_Backspace);QTest::keyClick(c,Qt::Key_Space);QVERIFY(!w.routePreview().active());
        QVERIFY(!w.editSession().dirty() && !w.editSession().canUndo() && !w.editSession().canRedo());
        if (scenario!="revision" && scenario!="board") QCOMPARE(w.editSession().revision(),revision);
        QCOMPARE(bytesOf(path),bytes);QCOMPARE(bytesOf(net),network);
    }

    void padPairFlow() {
        constexpr auto shots="PT_QA_PAD_PAIR_SHOTS";
        KeyShotFont font;
        font.prepare(shots,QStringLiteral("同网两盘只读动态飞线端点元件引脚铜组剩余待布异网接入层可见目标作废"));
        QTemporaryDir dir;
        const auto path=dir.filePath("pair.pcb"),net=dir.filePath("pair.net");
        const auto bytes=pt::test::padPairBoard(),netBytes=pt::test::padPairNet();
        QVERIFY(create(path,bytes) && create(net,netBytes));
        pt::MainWindow w;w.resize(1800,1150);w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w) && w.inspectFile(path));
        auto* c=w.findChild<pt::BoardCanvas*>();auto* b=w.findChild<pt::NetlistBrowser*>();
        QVERIFY(b->loadFile(net));
        const auto document=w.editSession().document();const auto revision=w.editSession().revision();
        const auto click=[&](QPointF p) { QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->boardToScreen(p).toPoint()); };
        QVERIFY(pt::test::focusCanvas(c));
        QVERIFY(pt::test::withDialog(w,"padPairEntry",[&] {
            QTest::keyClick(c,Qt::Key_W,Qt::ControlModifier|Qt::AltModifier);
        },[](QDialog* d) {
            auto* buttons=d->findChild<QDialogButtonBox*>();
            QVERIFY(buttons->button(QDialogButtonBox::Cancel)->isDefault());
            buttons->button(QDialogButtonBox::Cancel)->click();
        }));
        QVERIFY(!w.padPairActive() && !w.padPairReady());
        QVERIFY(pt::test::focusCanvas(c));
        auto* menu=w.findChild<QMenu*>("menu.N");
        QVERIFY(pt::test::openMenu(c,menu,Qt::Key_N));
        QVERIFY(startPadPair(w,[&] { QTest::keyClick(menu,Qt::Key_W); }));
        QTRY_VERIFY_WITH_TIMEOUT(w.padPairReady(),15000);
        QVERIFY(w.padPairActive() && c->padPairPreview());QCOMPARE(w.padPair().first(),-1);
        click({300,500});QCOMPARE(w.padPair().first(),0);
        QCOMPARE(c->padPairPreview()->targets,QList<qsizetype>({1,2}));
        QTest::mouseMove(c,c->boardToScreen({1200,700}).toPoint());
        QVERIFY(!c->padPairPreview()->rejected);
        QVERIFY(c->padPairPreview()->start && c->padPairPreview()->end);
        QVERIFY(QLineF(*c->padPairPreview()->end,QPointF(1200,700)).length()<4);
        QCOMPARE(w.padPair().second(),-1);capture(w,"following",shots);
        click({900,1000});QCOMPARE(w.padPair().second(),-1);QVERIFY(c->padPairPreview()->rejected);
        capture(w,"rejected",shots);
        click({900,500});QCOMPARE(w.padPair().second(),1);QCOMPARE(w.padPair().remaining(),2);
        QCOMPARE(w.padPair().accessLayer(),1);QCOMPARE(c->padPairPreview()->end,std::optional<QPointF>({900,500}));
        capture(w,"selected",shots);
        QVERIFY(w.editSession().document()==document);QCOMPARE(w.editSession().revision(),revision);
        QVERIFY(!w.editSession().dirty() && !w.editSession().canUndo() && !w.editSession().canRedo());
        QCOMPARE(bytesOf(path),bytes);QCOMPARE(bytesOf(net),netBytes);
        QTest::keyClick(c,Qt::Key_Escape);QVERIFY(!w.padPairActive() && !c->padPairPreview());
        // H → C 的既有连接仍可送入原 N → R；新入口只按严格模型复核两盘。
        QVERIFY(pt::test::withDialog(w,"connectionDialog",[&] {
            auto* h=w.findChild<QMenu*>("menu.H");
            QVERIFY(pt::test::openMenu(c,h,Qt::Key_H));QTest::keyClick(h,Qt::Key_C);
        },[&](QDialog* d) {
            auto* apply=d->findChild<QPushButton*>("connectionApply");
            QTRY_VERIFY_WITH_TIMEOUT(apply->isEnabled(),15000);apply->click();
        }));
        QVERIFY(c->hasConnection());const auto highlighted=c->netPads();
        QVERIFY(action(w,"netlist.route")->isEnabled());
        QVERIFY(pt::test::focusCanvas(c));
        QVERIFY(startPadPair(w,[&] { QTest::keyClick(c,Qt::Key_W,Qt::ControlModifier|Qt::AltModifier); }));
        QTRY_VERIFY_WITH_TIMEOUT(w.padPairReady(),15000);
        QCOMPARE(w.padPair().first(),highlighted.first());QCOMPARE(w.padPair().second(),highlighted.last());
        QCOMPARE(w.padPair().remaining(),2);
        QTest::keyClick(c,Qt::Key_Escape);
        // 文本输入框不持有画布快捷键，普通 W 输入不进入工具。
        w.activateWindow();QTRY_VERIFY(w.isActiveWindow());
        b->show();b->raise();auto* search=b->findChild<QLineEdit*>("netlistSearch");search->setFocus();
        QTRY_VERIFY(search->hasFocus());QTest::keyClicks(search,"W");
        QTest::keyClick(search,Qt::Key_W,Qt::ControlModifier|Qt::AltModifier);
        QVERIFY(!w.padPairActive());QVERIFY(search->text().contains("W"));
        QCOMPARE(bytesOf(path),bytes);QCOMPARE(w.editSession().revision(),revision);
    }
    void padPairInvalidation_data() {
        QTest::addColumn<QString>("scenario");
        for (const auto* tag:{"escape","focus","deactivate","hide","layer","source","source-failure","clear-source",
            "board","board-failure","revision","rules","reenter","async-source","response-reentry","destroy-active"})
            QTest::newRow(tag)<<QString::fromLatin1(tag);
    }
    void padPairInvalidation() {
        QFETCH(QString,scenario);
        QTemporaryDir dir;
        const auto path=dir.filePath("pair.pcb"),net=dir.filePath("pair.net");
        const auto bytes=pt::test::padPairBoard();
        QVERIFY(create(path,bytes) && create(net,pt::test::padPairNet()));
        pt::MainWindow w;w.resize(1600,1050);w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w) && w.inspectFile(path));
        auto* c=w.findChild<pt::BoardCanvas*>();auto* b=w.findChild<pt::NetlistBrowser*>();
        QVERIFY(b->loadFile(net));QVERIFY(pt::test::focusCanvas(c));
        const auto revision=w.editSession().revision();
        if (scenario=="async-source") {
            ReadGate gate;QVERIFY(gate.enter());
            QVERIFY(startPadPair(w,[&] { action(w,"netlist.pair")->trigger(); }));QTRY_VERIFY(w.padPairActive() && !w.padPairReady());
            b->clearExternal();QVERIFY(!w.padPairActive());gate.release();
            QCoreApplication::processEvents();QVERIFY(!w.padPairActive() && !c->padPairPreview());return;
        }
        QVERIFY(startPadPair(w,[&] { action(w,"netlist.pair")->trigger(); }));QTRY_VERIFY_WITH_TIMEOUT(w.padPairReady(),15000);
        QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->boardToScreen({300,500}).toPoint());
        QCOMPARE(w.padPair().first(),0);
        if (scenario=="destroy-active") return; // 析构时仍在取点，不能回调已销毁的编辑成员。
        if (scenario=="escape") QTest::keyClick(c,Qt::Key_Escape);
        if (scenario=="focus") {
            w.activateWindow();QTRY_VERIFY(w.isActiveWindow());
            w.findChild<QPlainTextEdit*>("padPairText")->setFocus();
        }
        if (scenario=="deactivate") { QEvent event(QEvent::WindowDeactivate);QApplication::sendEvent(&w,&event); }
        if (scenario=="hide") c->hide();
        if (scenario=="layer") c->setLayerVisible(6,false);
        if (scenario=="source") QVERIFY(b->loadFile(net));
        if (scenario=="source-failure") QVERIFY(!b->loadFile(dir.filePath("missing.net")));
        if (scenario=="clear-source") b->clearExternal();
        if (scenario=="board") QVERIFY(w.inspectFile(path));
        if (scenario=="board-failure") QVERIFY(!w.inspectFile(dir.filePath("missing.pcb")));
        if (scenario=="revision") {
            auto& session=const_cast<pt::BoardEditSession&>(w.editSession());
            session.reset(session.original());
            c->setDocument(session.document());
        }
        if (scenario=="rules") action(w,"view.grid")->trigger();
        if (scenario=="reenter") {
            QVERIFY(startPadPair(w,[&] { action(w,"netlist.pair")->trigger(); }));QTRY_VERIFY_WITH_TIMEOUT(w.padPairReady(),15000);
            QCOMPARE(w.padPair().first(),-1);QCOMPARE(w.padPair().second(),-1);
            QTest::keyClick(c,Qt::Key_Escape);
        }
        if (scenario=="response-reentry") {
            bool called=false;
            connect(w.findChild<QPlainTextEdit*>("padPairText"),&QPlainTextEdit::textChanged,&w,[&] {
                if (!called) { called=true;b->clearExternal(); }
            });
            QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->boardToScreen({900,500}).toPoint());
            QVERIFY(called);
        }
        QTRY_VERIFY(!w.padPairActive());QVERIFY(!c->padPairPreview());
        QVERIFY(!w.editSession().dirty() && !w.editSession().canUndo());
        if (scenario!="revision" && scenario!="board") QCOMPARE(w.editSession().revision(),revision);
        QCOMPARE(bytesOf(path),bytes);
    }

    void identifyNetworkFlow() {
        constexpr auto shots="PT_QA_IDENTIFY_SHOTS";
        KeyShotFont font;
        font.prepare(shots,QStringLiteral("所选图元网络识别只读来源工作修订引脚声明铜组支持模型实际接触归属冲突无未知"));
        QTemporaryDir dir;
        const auto path=dir.filePath("identify.pcb");
        const auto bytes=identificationBoard();
        QVERIFY(create(path,bytes));
        pt::MainWindow w;w.resize(1800,1150);w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w) && w.inspectFile(path));
        auto* c=w.findChild<pt::BoardCanvas*>();
        auto* browser=w.findChild<pt::NetlistBrowser*>();
        auto* text=browser->findChild<QPlainTextEdit*>("netIdentification");
        auto* locate=browser->findChild<QPushButton*>("netIdentifyLocate");
        const auto document=w.editSession().document();
        const auto revision=w.editSession().revision();
        const auto pick=[&](pt::PrimitiveKind kind,int x,int y) {
            if (!pt::test::focusCanvas(c)) return false;
            QTest::keyClick(c,Qt::Key_Escape);
            for (int i=0;i<5;++i) {
                QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->boardToScreen({qreal(x),qreal(y)}).toPoint());
                if (c->selection() && c->selection()->kind==kind) return true;
            }
            return false;
        };
        QVERIFY(pick(pt::PrimitiveKind::Track,450,500));
        QSignalSpy finished(browser,&pt::NetlistBrowser::copperAnalysisFinished);
        auto* menu=w.findChild<QMenu*>("menu.N");
        QVERIFY(pt::test::openMenu(c,menu,Qt::Key_N));QTest::keyClick(menu,Qt::Key_I);
        QTRY_VERIFY_WITH_TIMEOUT(!browser->copperAnalysisRunning() && text->toPlainText().contains("实际接触归属：A"),15000);
        QVERIFY(text->toPlainText().contains("板内 NETDEF") && text->toPlainText().contains("FT 第七字段"));
        QCOMPARE(finished.count(),1);
        QVERIFY(locate->isEnabled());QTest::mouseClick(locate,Qt::LeftButton);
        QCOMPARE(c->netPads(),QList<qsizetype>({0,1}));
        QCOMPARE(browser->findChild<QListWidget*>("netlistNets")->currentRow(),0);
        w.resizeDocks({browser},{600},Qt::Horizontal);QCoreApplication::processEvents();
        capture(w,"connected",shots);
        QVERIFY(pick(pt::PrimitiveKind::Track,450,1000));
        QTest::keyClick(c,Qt::Key_I,Qt::ControlModifier|Qt::AltModifier);
        QVERIFY(text->toPlainText().contains("冲突：当前铜组") && text->toPlainText().contains("B、C"));
        QVERIFY(!locate->isEnabled());capture(w,"conflict",shots);
        QVERIFY(pick(pt::PrimitiveKind::Track,1400,500));
        QVERIFY(text->toPlainText().contains("无归属") && !locate->isEnabled());
        capture(w,"unowned",shots);
        QVERIFY(pick(pt::PrimitiveKind::Pad,300,500));
        QVERIFY(text->toPlainText().contains("引脚声明：A：U1-1") && locate->isEnabled());
        QVERIFY(pick(pt::PrimitiveKind::Via,600,500));
        QVERIFY(text->toPlainText().contains("实际接触归属：A") && locate->isEnabled());
        QCOMPARE(finished.count(),1); // 选中变化复用后台快照，不同步重算整板。
        auto* search=browser->findChild<QLineEdit*>("netlistSearch");
        search->setFocus();QSignalSpy commands(&w,&pt::MainWindow::commandInvoked);
        QTest::keyClick(search,Qt::Key_I,Qt::ControlModifier|Qt::AltModifier);
        QCOMPARE(commands.count(),0);
        QVERIFY(pt::test::focusCanvas(c));QTest::keyClick(c,Qt::Key_Escape);
        QVERIFY(text->toPlainText().contains("请选择单条") && !locate->isEnabled());
        QCOMPARE(w.editSession().document(),document);QCOMPARE(w.editSession().revision(),revision);
        QVERIFY(!w.editSession().dirty() && !w.editSession().canUndo() && !w.editSession().canRedo());
        QCOMPARE(bytesOf(path),bytes);
    }

    void identifyNetworkInvalidation_data() {
        QTest::addColumn<QString>("change");
        for (auto row:{"selection","revision","reload","source","external","clear","no-source","failed-net","response-selection"})
            QTest::newRow(row)<<QString::fromLatin1(row);
    }
    void identifyNetworkInvalidation() {
        QFETCH(QString,change);
        QTemporaryDir dir;
        const auto path=dir.filePath("input.pcb"),net=dir.filePath("other.net");
        QVERIFY(create(path,identificationBoard()));
        QVERIFY(create(net,"(\nX\nU1-1\nU2-1\n)\n"));
        pt::MainWindow w;w.resize(1500,1000);w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w) && w.inspectFile(path));
        auto* c=w.findChild<pt::BoardCanvas*>();auto* b=w.findChild<pt::NetlistBrowser*>();
        auto* text=b->findChild<QPlainTextEdit*>("netIdentification");
        auto* locate=b->findChild<QPushButton*>("netIdentifyLocate");
        QVERIFY(c->focusPrimitive({pt::PrimitiveKind::Track,4}));
        if (change=="source" || change=="clear") QVERIFY(b->loadFile(net));
        if (change=="no-source") {
            auto bare=identificationBoard();bare=bare.left(bare.indexOf("NETDEF"))+"ENDPCB\n";
            const auto empty=dir.filePath("bare.pcb");QVERIFY(create(empty,bare));QVERIFY(w.inspectFile(empty));
            QVERIFY(c->focusPrimitive({pt::PrimitiveKind::Track,4}));
        }
        const auto sourceRevision=w.editSession().document()->workingRevision;
        ReadGate gate;QVERIFY(gate.enter());
        QVERIFY(pt::test::focusCanvas(c));QTest::keyClick(c,Qt::Key_I,Qt::ControlModifier|Qt::AltModifier);
        QVERIFY(b->copperAnalysisRunning() && !locate->isEnabled());
        if (change=="selection") QVERIFY(c->focusPrimitive({pt::PrimitiveKind::Track,5}));
        else if (change=="revision") {
            auto revised=std::make_shared<pt::BoardDocument>(*w.editSession().document());
            ++revised->workingRevision;
            revised->tracks[4].start.ry()+=100;revised->tracks[4].end.ry()+=100;
            b->setBoard(revised,true);
        }
        else if (change=="reload") { QVERIFY(w.inspectFile(path));c->clearSelection(); }
        else if (change=="source") b->findChild<QComboBox*>("netlistSource")->setCurrentIndex(0);
        else if (change=="external") QVERIFY(b->loadFile(net));
        else if (change=="clear") b->clearExternal();
        else if (change=="failed-net") b->requestFile(dir.filePath("missing.net"));
        else if (change=="response-selection") {
            bool changed=false;
            connect(text,&QPlainTextEdit::textChanged,&w,[&,changed]() mutable {
                if (!changed && text->toPlainText().contains("实际接触归属：A")) {
                    changed=true;c->clearSelection();
                }
            });
        }
        QVERIFY(!locate->isEnabled());
        gate.release();
        QTRY_VERIFY_WITH_TIMEOUT(!b->copperAnalysisRunning() && !b->readingNetlist(),15000);
        if (change=="reload" || change=="response-selection") {
            QVERIFY(text->toPlainText().contains("请选择单条") && !locate->isEnabled());
        } else if (change=="external") {
            QTRY_VERIFY(text->toPlainText().contains("实际接触归属：X"));
            QVERIFY(text->toPlainText().contains("外部 NET") && locate->isEnabled());
        } else if (change=="selection" || change=="no-source") {
            QVERIFY(text->toPlainText().contains("无归属") && !locate->isEnabled());
        } else if (change=="revision") {
            QVERIFY(!text->toPlainText().contains("实际接触归属：A") && !locate->isEnabled());
            QVERIFY(text->toPlainText().contains(QStringLiteral("工作修订：%1").arg(sourceRevision+1)));
        } else {
            QTRY_VERIFY(text->toPlainText().contains("实际接触归属：A"));
            QVERIFY(locate->isEnabled());
            QVERIFY(text->toPlainText().contains("板内 NETDEF"));
        }
        QCOMPARE(bytesOf(path),identificationBoard());
        QVERIFY(!w.editSession().dirty());
    }

    void mixedCopyFlow() {
        constexpr auto shots="PT_QA_MIXED_COPY_SHOTS";
        KeyShotFont font;
        font.prepare(shots,QStringLiteral("整组复制基点新增位号间距不足末份"));
        const QByteArray head="PCB FILE 4\r\nFT\n0 0 4050 0 8 11\nFT\n4050 0 4050 1750 8 11\n"
            "FT\n4050 1750 0 1750 8 11\nFT\n0 1750 0 0 8 11\n";
        const auto group=[](int i) {
            const auto x=[&](int n){ return QByteArray::number(i*1000+n); };
            return " FT \n"+x(200)+"  +0450 "+x(550)+" 450 024 1 01\r\nFP\n"+x(350)+" 800 140 120 2 40 0 13\nP\n"
                "FV\n"+x(700)+" 800 100 40\nFA\n"+x(300)+" 1125 140 9 20 7\nFF\n"+x(740)+" 1250 "+x(570)+" 1150 8\n"
                "FS\n"+x(910)+" 920 90 17 8 8\nF7\nCOMP\nU"+QByteArray::number(i+1)+"\r\nPAIR\nX\n"+x(760)+" 320 50 0 5 7\n"
                +x(700)+" 600 80 0 7 7\n"+x(800)+" 450 1 2 2\nCP\n"+x(800)+" 450 100 100 1 30 0 13\n1\nCT\n"
                +x(680)+" 550 "+x(920)+" 550 12 7\nENDCOMP\n";
        };
        const QByteArray tail="ENDPCB\r\n\x1a";
        QTemporaryDir dir;
        const auto input=dir.filePath("copy.pcb"),saved=dir.filePath("array.pcb"),continued=dir.filePath("repeat.pcb");
        const auto original=head+group(0)+tail;
        const auto batch=head+group(0)+group(1)+group(2);
        QVERIFY(create(input,original));
        pt::MainWindow w;
        w.resize(1640,930); w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w) && w.inspectFile(input));
        auto* c=w.findChild<pt::BoardCanvas*>();
        const auto& s=w.editSession();
        const auto rev=s.revision();
        const auto pos=[&](int x,int y){ return c->boardToScreen({qreal(x),qreal(y)}).toPoint(); };
        auto* menu=w.findChild<QMenu*>("menu.B");
        QVERIFY(pt::test::openMenu(c,menu,Qt::Key_B));
        QTest::keyClick(menu,Qt::Key_D);
        QVERIFY(c->definingBlock() && pt::test::focusCanvas(c));
        QTest::mousePress(c,Qt::LeftButton,Qt::NoModifier,pos(40,200));
        QTest::mouseRelease(c,Qt::LeftButton,Qt::NoModifier,pos(1100,1450));
        QVERIFY(c->mixedBlock() && c->mixedBlock()->records.components.size()==1 && c->mixedBlock()->records.free.size()==6);
        const auto source=*c->mixedBlock();
        QVERIFY(action(w,"block.copy")->isEnabled() && !action(w,"edit.repeat")->isEnabled());
        QVERIFY(pt::test::menuDialog(c,Qt::Key_B,Qt::Key_C,"mixedCopyDialog",[&](QDialog* box){
            auto* count=box->findChild<QLineEdit*>("copyCount");
            auto* buttons=box->findChild<QDialogButtonBox*>();
            auto* point=box->findChild<QPushButton*>("movePointer");
            QVERIFY(count && point && buttons->button(QDialogButtonBox::Cancel)->isDefault());
            for (auto bad : {"0","-1","2.2","1001","2147483649"}) {
                count->setText(bad);
                buttons->button(QDialogButtonBox::Ok)->click();
                QVERIFY(box->isVisible() && !point->isEnabled() && s.revision()==rev);
            }
            count->setText("2");
            const auto allocation=box->findChild<QPlainTextEdit*>("copyPlan")->toPlainText();
            QVERIFY(allocation.contains("第 1 份：U1 → U2") && allocation.contains("第 2 份：U1 → U3"));
            auto* x=box->findChild<QLineEdit*>("moveDeltaX");
            for (auto bad : {"0","1.5","-2147483648","2000","50"}) {
                x->setText(bad); buttons->button(QDialogButtonBox::Ok)->click();
                QVERIFY(box->isVisible() && !s.dirty() && !s.lastPlacedBlock());
            }
            QVERIFY(box->findChild<QLabel*>("moveError")->text().contains("10 mil"));
            QTest::mouseClick(point,Qt::LeftButton);
        }));
        QVERIFY(pt::test::focusCanvas(c) && c->pointerMode() && c->pointerOrigin());
        QTest::mouseMove(c,pos(1200,450));
        QVERIFY(c->pointerPreview());
        QVERIFY2(c->pointerPreview()->rejection.isEmpty(),qPrintable(c->pointerPreview()->rejection));
        const auto path=c->pointerPreview()->outline;
        for (int x : {1350,2350}) QVERIFY(path.contains({qreal(x+50),800}) && !path.contains({qreal(x),800}));
        for (auto text : {"2 份","U2、U3","基点 (200, 450)","Δ (1000, 0)","可复制"}) QVERIFY(c->pointerNotice().contains(text));
        capture(*c,"preview",shots);
        QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,pos(800,450));
        QVERIFY(c->pointerPreview() && c->pointerPreview()->rejection.contains("10 mil"));
        QVERIFY(s.revision()==rev && !s.canUndo() && c->mixedBlock()->records==source.records && !s.lastPlacedBlock());
        capture(*c,"rejected",shots);
        QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,pos(1200,450));
        QVERIFY(!c->pointerMode() && !c->mixedBlock() && s.lastPlacedBlock() && s.revision()==rev+1);
        QVERIFY(!w.saveAsFile(input) && w.saveAsFile(saved));
        QCOMPARE(bytesOf(saved),batch+tail);
        QVERIFY(pt::test::menuDialog(c,Qt::Key_R,Qt::Key_R,"mixedCopyDialog",[&](QDialog* box){
            QCOMPARE(box->findChild<QLineEdit*>("moveDeltaX")->text(),QStringLiteral("1000"));
            auto* count=box->findChild<QLineEdit*>("copyCount");
            QCOMPARE(count->text(),QStringLiteral("2"));
            auto* ok=box->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
            ok->click();
            QVERIFY(box->isVisible() && s.revision()==rev+1 && !s.dirty());
            count->setText("1");
            QVERIFY(box->findChild<QPlainTextEdit*>("copyPlan")->toPlainText().contains("U4"));
            ok->click();
        }));
        QVERIFY(s.lastPlacedBlock() && s.lastPlacedBlock()->count==1 && s.revision()==rev+2);
        capture(*c,"result",shots);
        action(w,"edit.undo")->trigger();
        QVERIFY(!s.dirty() && s.lastPlacedBlock()->count==2);
        action(w,"edit.undo")->trigger();
        QVERIFY(!s.canUndo() && !action(w,"edit.repeat")->isEnabled());
        action(w,"edit.redo")->trigger(); action(w,"edit.redo")->trigger();
        QVERIFY(w.saveAsFile(continued));
        QCOMPARE(bytesOf(continued),batch+group(3)+tail);
        QVERIFY(w.inspectFile(continued) && !s.lastPlacedBlock() && !action(w,"edit.repeat")->isEnabled());
        QCOMPARE(s.document()->components.last().origin,QPointF(3800,450));
        QCOMPARE(bytesOf(input),original);
    }

    void mixedBlockFlow() {
        constexpr auto shots="PT_QA_MIXED_BLOCK_SHOTS";
        KeyShotFont font;
        font.prepare(shots,QStringLiteral("整批移动框选焊盘走线过孔填充圆弧文字基点间距"));
        const QByteArray head="PCB FILE 4\r\nFT\n0 0 2400 0 8 11\nFT\n2400 0 2400 1400 8 11\n"
            "FT\n2400 1400 0 1400 8 11\nFT\n0 1400 0 0 8 11\n";
        const QByteArray source=" FT \n+0200  300 550 300 024 1 01\r\nFP\n350 600 120 100 2 40 0 13\nP\nFV\n700 +0600 90 40\n"
            "FA\n300 900 130 9 16 7\nFF\n750 1000 570 920 8\nFS\n925 760 90 17 8 8\nF7\n"
            "COMP\nU1\nPAIR\nX\n800 360 50 0 5 7\n850 500 50 0 5 7\n850 400 2 2 2\n"
            "CP\n850 400 80 80 1 30 0 13\n1\nCT\n780 475 925 475 10 7\nENDCOMP\n";
        const QByteArray moved=" FT \n1200  300 1550 300 024 1 01\r\nFP\n1350 600 120 100 2 40 0 13\nP\nFV\n1700 +0600 90 40\n"
            "FA\n1300 900 130 9 16 7\nFF\n1750 1000 1570 920 8\nFS\n1925 760 90 17 8 8\nF7\n"
            "COMP\nU1\nPAIR\nX\n1800 360 50 0 5 7\n1850 500 50 0 5 7\n1850 400 2 2 2\n"
            "CP\n1850 400 80 80 1 30 0 13\n1\nCT\n1780 475 1925 475 10 7\nENDCOMP\n";
        const QByteArray tail="FT\r\n1500 500 1500 850 020 6\r\nENDPCB\r\n\x1a";
        QTemporaryDir dir;
        const auto input=dir.filePath("block.pcb"),saved=dir.filePath("shifted.pcb");
        QVERIFY(create(input,head+source+tail));
        pt::MainWindow w;
        w.resize(1540,930);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w) && w.inspectFile(input));
        auto* c=w.findChild<pt::BoardCanvas*>();
        auto* info=w.findChild<QPlainTextEdit*>("selectionText");
        const auto& s=w.editSession();
        const auto rev=s.revision();
        const auto pos=[&](int x,int y){ return c->boardToScreen({qreal(x),qreal(y)}).toPoint(); };
        auto* menu=w.findChild<QMenu*>("menu.B");
        QVERIFY(pt::test::openMenu(c,menu,Qt::Key_B));
        QTest::keyClick(menu,Qt::Key_D);
        QVERIFY(c->definingBlock() && pt::test::focusCanvas(c));
        QTest::mousePress(c,Qt::LeftButton,Qt::NoModifier,pos(1040,1160));
        QTest::mouseMove(c,pos(110,190));
        QTest::mouseRelease(c,Qt::LeftButton,Qt::NoModifier,pos(110,190));
        QVERIFY(c->mixedBlock() && c->selectedTracks().isEmpty() && !c->selection());
        const auto selection=*c->mixedBlock();
        QCOMPARE(selection.records.free.size(),6);
        QCOMPARE(selection.records.components,QList<qsizetype>{0});
        QCOMPARE(selection.anchor,QPointF(200,300));
        QVERIFY(!selection.outline.contains({350,600}) && selection.outline.contains({400,600}));
        QVERIFY(selection.outline.contains({430,900}) && selection.outline.contains({810,475}));
        for (auto word : {"已框选 7 项","整件 1","走线 1","焊盘 1","过孔 1","圆弧 1","填充 1","文字 1"})
            QVERIFY(info->toPlainText().contains(QString::fromUtf8(word)));
        QVERIFY(action(w,"block.copy")->isEnabled());
        for (auto id : {"block.write","block.delete","block.join"}) QVERIFY(!action(w,id)->isEnabled());
        capture(w,"selected",shots);
        QVERIFY(pt::test::menuDialog(c,Qt::Key_B,Qt::Key_M,"mixedBlockDialog",[&](QDialog* box){
            auto* buttons=box->findChild<QDialogButtonBox*>();
            QVERIFY(buttons->button(QDialogButtonBox::Cancel)->isDefault());
            auto* x=box->findChild<QLineEdit*>("moveDeltaX");
            for (auto bad : {"0","1.5","-500","1150"}) {
                x->setText(bad);
                buttons->button(QDialogButtonBox::Ok)->click();
                QVERIFY(box->isVisible() && s.revision()==rev && !s.dirty());
            }
            QVERIFY(box->findChild<QLabel*>("moveError")->text().contains("10 mil"));
            QTest::mouseClick(box->findChild<QPushButton*>("movePointer"),Qt::LeftButton);
        }));
        QVERIFY(pt::test::focusCanvas(c) && c->pointerMode() && c->pointerOrigin());
        QTest::mouseMove(c,pos(1203,304));
        QVERIFY(c->pointerPreview());
        QVERIFY2(c->pointerPreview()->rejection.isEmpty(),qPrintable(c->pointerPreview()->rejection));
        QCOMPARE(c->pointerPreview()->point,QPointF(1200,300));
        QCOMPARE(c->pointerPreview()->outline.boundingRect(),selection.outline.boundingRect().translated(1000,0));
        QCOMPARE(c->pointerPreview()->outline.elementCount(),selection.outline.elementCount());
        capture(*c,"preview",shots);
        QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,pos(1350,300));
        QVERIFY(c->pointerPreview() && c->pointerPreview()->rejection.contains("10 mil"));
        capture(*c,"rejected",shots);
        QVERIFY(s.revision()==rev && !s.dirty() && !s.canUndo());
        QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,pos(1201,298));
        QVERIFY(!c->pointerMode() && !c->mixedBlock() && s.dirty() && s.revision()==rev+1);
        QVERIFY(!w.saveAsFile(input) && w.saveAsFile(saved));
        QCOMPARE(bytesOf(saved),head+moved+tail);
        action(w,"edit.undo")->trigger();
        QVERIFY(!s.canUndo() && s.canRedo() && s.dirty());
        QVERIFY(w.saveAsFile(dir.filePath("undo.pcb")));
        QCOMPARE(bytesOf(dir.filePath("undo.pcb")),head+source+tail);
        action(w,"edit.redo")->trigger();
        QVERIFY(w.saveAsFile(dir.filePath("redo.pcb")));
        QCOMPARE(bytesOf(dir.filePath("redo.pcb")),head+moved+tail);
        QVERIFY(w.inspectFile(saved) && !s.canUndo() && !s.canRedo());
        QCOMPARE(s.document()->components.first().origin,QPointF(1850,400));
        QCOMPARE(s.document()->texts.first().position,QPointF(1925,760));
        QCOMPARE(bytesOf(input),head+source+tail);
    }

    void restoreBorderBatchMenu() {
        constexpr auto shots="PT_QA_RESTORE_SHOTS";
        KeyShotFont font;
        font.prepare(shots,"恢复走线板边间距不足");
        QTemporaryDir dir;
        const auto path=dir.filePath("frame.pcb");
        const QByteArray input="PCB FILE 4\nFT\n0 0 2000 0 8 11\nFT\n2000 0 2000 1000 8 11\n"
            "FT\n2000 1000 0 1000 8 11\nFT\n0 1000 0 0 8 11\nFT\n100 200 900 200 12 1\n"
            "FT\n100 500 900 500 12 1\nFT\n200 800 900 800 8 7\nENDPCB\r\n\x1a";
        QVERIFY(create(path,input));
        pt::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w) && w.inspectFile(path));
        const auto& s=w.editSession();
        auto* canvas=w.findChild<pt::BoardCanvas*>();
        const auto focus=[&](int i) { return canvas->focusPrimitive({pt::PrimitiveKind::Track,i}); };
        for (int i : {3,5,3}) QVERIFY(focus(i) && w.deleteSelectedTrack()); // 左边、顶丝印、A
        QVERIFY(focus(3) && w.moveSelectedTrack({0,-300}));
        for (bool conflict : {true,false}) {
            if (!conflict) QVERIFY(focus(3) && w.moveSelectedTrack({0,300}));
            const auto before=s.document();
            QVERIFY(pt::test::menuDialog(canvas,Qt::Key_U,Qt::Key_U,"restoreTracksDialog",[&](QDialog* box) {
                auto* count=box->findChild<QSpinBox*>("restoreTrackCount");
                auto* notice=box->findChild<QLabel*>("restoreTrackNotice");
                auto* ok=box->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
                QCOMPARE(count->maximum(),3);
                count->setValue(2);
                QVERIFY(ok->isEnabled());
                ok->click();
                QVERIFY(box->isVisible() && notice->text().contains("板框") && s.document()==before);
                count->setValue(3);
                QVERIFY(ok->isEnabled());
                ok->click();
                if (conflict) {
                    QVERIFY(box->isVisible() && notice->text().contains("走线外框间距不足 10 mil"));
                    QVERIFY(s.document()==before && s.deletedItemCount()==3);
                    capture(*box,"track-batch",shots);
                    box->reject();
                }
            }));
        }
        QVERIFY(!s.deletedItemCount() && !s.canEditRecords(s.revision()));
        const auto out=dir.filePath("restored.pcb");
        QVERIFY(w.saveAsFile(out));
        QCOMPARE(bytesOf(out),input);
        QVERIFY(w.inspectFile(out) && !s.canUndo() && s.document()->tracks.size()==7);
        QCOMPARE(bytesOf(path),input);
    }

    void mixedRestoreMenu() {
        constexpr auto shots="PT_QA_RESTORE_SHOTS";
        KeyShotFont font;
        font.prepare(shots,"恢复删除元件引脚丝印填充过孔间距");
        QTemporaryDir dir;
        const auto path=dir.filePath("source.pcb"),out=dir.filePath("out.pcb");
        const QByteArray frame="PCB FILE 4\nFT\n0 0 2000 0 8 11\nFT\n2000 0 2000 1200 8 11\n"
            "FT\n2000 1200 0 1200 8 11\nFT\n0 1200 0 0 8 11\n";
        const QByteArray part="COMP\nJ3\r\nPAIR\nX\n200 750 60 0 6 7\n200 800 60 0 6 7\n300 500 1 2 2\n"
            "CT\n200 600 700 600 8 8\nCP\n300 500 80 80 1 30 0 13\n1\nCP\n600 500 80 80 1 30 0 13\n2\nENDCOMP\r\n";
        const QByteArray line="FT\n+0100  150 0900 150 012 1 0\n",via="FV\n1100 500 60 20\n",fill="FF\n1100 900 900 700 7\n";
        const QByteArray tail="ENDPCB\r\n\x1a";
        const auto input=frame+part+via+line+fill+tail;
        QVERIFY(create(path,input));
        pt::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w) && w.inspectFile(path));
        auto* canvas=w.findChild<pt::BoardCanvas*>();
        const auto& s=w.editSession();
        const auto yes=[](QDialog* dialog) { qobject_cast<QMessageBox*>(dialog)->button(QMessageBox::Yes)->click(); };
        QVERIFY(canvas->focusComponent(0));
        QVERIFY(pt::test::menuDialog(canvas,Qt::Key_D,Qt::Key_C,"deleteComponentPrompt",yes));
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Via,0}));
        QVERIFY(pt::test::menuDialog(canvas,Qt::Key_D,Qt::Key_V,"deleteLandPrompt",yes));
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Fill,0}));
        QVERIFY(pt::test::menuDialog(canvas,Qt::Key_D,Qt::Key_F,"deleteSilkPrompt",yes));
        QCOMPARE(s.deletedItemCount(),3);
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,4}) && w.moveSelectedTrack({0,100}));
        const auto place=[&](int x) {
            QVERIFY(pt::test::withDialog(w,"boardLandDialog",[&] { action(w,"place.via")->trigger(); },[&](QDialog* box) {
                box->findChild<QSpinBox*>("landWidth")->setValue(60);
                box->findChild<QSpinBox*>("landDrill")->setValue(20);
                box->findChild<QSpinBox*>("landX")->setValue(x);
                box->findChild<QSpinBox*>("landY")->setValue(500);
                box->findChild<QPushButton*>("landConfirm")->click();
            }));
        };
        place(300);
        for (int step=0;step<3;++step) {
            if (step==0) canvas->setLayerVisible(8,false);
            if (step==1) canvas->setLayerVisible(8,true);
            if (step==2) { action(w,"edit.undo")->trigger(); place(1650); }
            const auto before=s.revision();
            QVERIFY(pt::test::menuDialog(canvas,Qt::Key_U,Qt::Key_U,"restoreTracksDialog",[&](QDialog* box) {
                auto* count=box->findChild<QSpinBox*>("restoreTrackCount");
                auto* rows=box->findChild<QListWidget*>("restoreTrackRows");
                auto* buttons=box->findChild<QDialogButtonBox*>();
                auto* ok=buttons->button(QDialogButtonBox::Ok);
                QVERIFY(count && rows && count->value()==1 && count->maximum()==3 && buttons->button(QDialogButtonBox::Cancel)->isDefault());
                QTest::keyClick(count,Qt::Key_Up);
                QVERIFY(ok->isEnabled() && rows->count()==2);
                QTest::keyClick(count,Qt::Key_Up);
                QCOMPARE(rows->count(),3);
                QVERIFY(rows->item(0)->text().contains("填充") && rows->item(1)->text().contains("过孔"));
                QVERIFY(rows->item(2)->text().contains("J3") && rows->item(2)->text().contains("2 个引脚"));
                QCOMPARE(ok->isEnabled(),step!=0);
                if (step==0) { QTest::keyClick(box,Qt::Key_Return); return; }
                if (step==2) capture(*box,"list",shots);
                QTest::mouseClick(ok,Qt::LeftButton);
                if (step==1) {
                    QVERIFY(box->isVisible() && box->findChild<QLabel*>("restoreTrackNotice")->text().contains("10 mil"));
                    capture(*box,"conflict",shots);
                    box->reject();
                }
            }));
            QCOMPARE(s.revision(),before+(step==2));
            QCOMPARE(s.deletedItemCount(),step==2 ? 0 : 3);
        }
        const QByteArray moved="FT\n+0100  250 0900 250 012 1 0\n",extra="FV\r\n1650 500 60 20\r\n";
        QVERIFY(s.lastPlacedLand() && s.lastPlacedLand()->pad.center==QPointF(1650,500));
        QVERIFY(w.saveAsFile(out));
        QCOMPARE(bytesOf(out),frame+part+via+moved+fill+extra+tail);
        action(w,"edit.undo")->trigger();
        QVERIFY(s.deletedItemCount()==3 && s.canRedo() && s.dirty());
        QVERIFY(w.saveAsFile(dir.filePath("undo.pcb")));
        QCOMPARE(bytesOf(dir.filePath("undo.pcb")),frame+moved+extra+tail);
        action(w,"edit.redo")->trigger();
        QVERIFY(w.saveAsFile(dir.filePath("redo.pcb")));
        QCOMPARE(bytesOf(dir.filePath("redo.pcb")),bytesOf(out));
        QVERIFY(w.inspectFile(out) && !s.canUndo() && !action(w,"edit.undelete")->isEnabled());
        QCOMPARE(s.document()->components.first().designator,"J3");
        QCOMPARE(bytesOf(path),input);
    }

    void movePointerFlow_data() {
        QTest::addColumn<int>("key");
        QTest::addColumn<QByteArray>("before");
        QTest::addColumn<QByteArray>("after");
        QTest::newRow("pad") << int(Qt::Key_P) << QByteArray("FP\n-300  0 120 80 2 30 1 13\nP\n") << QByteArray("FP\n200  200 120 80 2 30 1 13\nP\n");
        QTest::newRow("via") << int(Qt::Key_I) << QByteArray("FV\n-300 0 90 40\n") << QByteArray("FV\n200 200 90 40\n");
        QTest::newRow("text") << int(Qt::Key_S) << QByteArray("FS\n-300 0 100 17 6 8\nR42\n") << QByteArray("FS\n200 200 100 17 6 8\nR42\n");
        QTest::newRow("arc") << int(Qt::Key_A) << QByteArray("FA\n-300 0 140 5 16 7\n") << QByteArray("FA\n200 200 140 5 16 7\n");
        QTest::newRow("fill") << int(Qt::Key_F) << QByteArray("FF\n-100 125 -300 0 8\n") << QByteArray("FF\n400 325 200 200 8\n");
        QTest::newRow("track") << int(Qt::Key_T) << QByteArray("FT\n-300 0 -100 100 024 1 42\n") << QByteArray("FT\n200 200 400 300 024 1 42\n");
    }

    void movePointerFlow() {
        QFETCH(int,key);
        QFETCH(QByteArray,before);
        QFETCH(QByteArray,after);
        constexpr auto shots="PT_QA_MOVE_POINTER_SHOTS";
        KeyShotFont font;
        font.prepare(shots,QStringLiteral("移动原点焊盘过孔基准整段网格不可走线间距"));
        QTemporaryDir dir;
        const auto input=dir.filePath("input.pcb"),saved=dir.filePath("moved.pcb");
        const QByteArray head="PCB FILE 4\r\nFT\n-800 -600 800 -600 8 11\nFT\n800 -600 800 600 8 11\n"
            "FT\n800 600 -800 600 8 11\nFT\n-800 600 -800 -600 8 11\nFT\r\n-600 -200 +0600 -200 012 6\r\n";
        const QByteArray tail="ENDPCB\r\n\x1a";
        QVERIFY(create(input,head+before+tail));
        pt::MainWindow window;
        window.resize(1350,820);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window) && window.inspectFile(input));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        const auto& session=window.editSession();
        const auto original=session.document();
        const auto rev=session.revision();
        using Kind=pt::PrimitiveKind;
        const auto kind=key==Qt::Key_P ? Kind::Pad : key==Qt::Key_I ? Kind::Via : key==Qt::Key_T ? Kind::Track
            : key==Qt::Key_A ? Kind::Arc : key==Qt::Key_F ? Kind::Fill : Kind::Text;
        const pt::PrimitiveId id{kind,kind==Kind::Track ? 5 : 0};
        const auto pos=[&](int x,int y) { return canvas->boardToScreen({qreal(x),qreal(y)}).toPoint(); };
        const auto click=[&](int x,int y) { QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,pos(x,y)); };
        if (kind==Kind::Text) {
            QVERIFY(canvas->focusPrimitive(id));
            canvas->resetView();
        } else if (kind==Kind::Arc) click(-160,0);
        else if (kind==Kind::Fill || kind==Kind::Track) click(-200,50);
        else click(-300,0);
        QVERIFY(canvas->selection()==id);
        const auto name=kind==Kind::Pad ? "freePadDialog" : kind==Kind::Via ? "freeViaDialog"
            : kind==Kind::Track ? "moveTrackDialog" : "silkDialog";
        QSignalSpy invoked(&window,&pt::MainWindow::commandInvoked);
        QVERIFY(pt::test::menuDialog(canvas,Qt::Key_M,Qt::Key(key),name,[&](QDialog* dialog) {
            auto* button=dialog->findChild<QPushButton*>("movePointer");
            QVERIFY(button && button->isVisible() && !button->isDefault() && !button->autoDefault());
            if (kind==Kind::Track) dialog->findChild<QLineEdit*>("moveDeltaX")->setText("-500");
            else dialog->findChild<QSpinBox*>(kind==Kind::Via || kind==Kind::Pad ? "freePadX" : "silkX")->setValue(999999);
            QTest::mouseClick(button,Qt::LeftButton);
        }));
        QCOMPARE(invoked.size(),1);
        QVERIFY(invoked.first().first().toString().startsWith("move."));
        QVERIFY(pt::test::focusCanvas(canvas) && canvas->pointerMode() && canvas->pointerOrigin());
        QCOMPARE(canvas->pointerOrigin()->point,QPointF(-300,0));
        QTest::mouseMove(canvas,pos(50,50));
        QTest::mouseMove(canvas,pos(206,196));
        QVERIFY(canvas->pointerPreview());
        const auto preview=*canvas->pointerPreview();
        QVERIFY2(preview.rejection.isEmpty(),qPrintable(preview.rejection));
        QCOMPARE(preview.point,QPointF(200,200));
        QVERIFY(canvas->pointerNotice().contains("Δ (500, 200) mil · 可移动"));
        QVERIFY(!preview.outline.isEmpty());
        QCOMPARE(preview.outline.boundingRect(),canvas->pointerOrigin()->outline.boundingRect().translated(500,200));
        if (kind==Kind::Pad || kind==Kind::Via) QVERIFY(!preview.outline.contains(preview.point));
        if (kind==Kind::Fill) QCOMPARE(preview.outline.boundingRect(),QRectF(200,200,200,125));
        if (kind==Kind::Arc) QVERIFY(preview.outline.contains({299,299}) && !preview.outline.contains({101,299}));
        if (kind==Kind::Text || kind==Kind::Track) capture(*canvas,"preview",shots);
        QCOMPARE(session.document(),original);
        click(-300,0);
        QVERIFY(canvas->pointerPreview() && canvas->pointerPreview()->rejection.contains("没有变化"));
        if (kind==Kind::Pad || kind==Kind::Via) {
            click(200,-200);
            QVERIFY(canvas->pointerPreview()->rejection.contains("走线"));
            if (kind==Kind::Pad) capture(*canvas,"rejected",shots);
            click(775,0);
            QVERIFY(canvas->pointerPreview()->rejection.contains("板边"));
        }
        QCOMPARE(session.revision(),rev);
        QVERIFY(!session.dirty() && !session.canUndo() && !session.canRedo());
        click(206,196);
        QVERIFY(!canvas->pointerMode() && !canvas->pointerOrigin() && !canvas->pointerPreview());
        QCOMPARE(session.revision(),rev+1);
        QVERIFY(session.canUndo() && session.dirty() && !session.lastPlacedLand() && !session.lastPlacedArtwork());
        QVERIFY(!window.saveAsFile(input) && window.saveAsFile(saved));
        QCOMPARE(bytesOf(saved),head+after+tail);
        action(window,"edit.undo")->trigger();
        QVERIFY(!session.canUndo() && session.canRedo() && session.dirty());
        QVERIFY(window.saveAsFile(dir.filePath("undo.pcb")));
        QCOMPARE(bytesOf(dir.filePath("undo.pcb")),head+before+tail);
        action(window,"edit.redo")->trigger();
        QVERIFY(window.saveAsFile(dir.filePath("redo.pcb")));
        QCOMPARE(bytesOf(dir.filePath("redo.pcb")),head+after+tail);
        QVERIFY(window.inspectFile(saved) && !session.canUndo());
        QCOMPARE(session.original()->sourceBytes,head+after+tail);
        QCOMPARE(bytesOf(input),head+before+tail);
    }

    void movePointerComponent_data() {
        QTest::addColumn<bool>("mixed");
        QTest::newRow("checked") << false;
        QTest::newRow("mixed") << true;
    }

    void movePointerComponent() {
        QFETCH(bool,mixed);
        constexpr auto shots="PT_QA_MOVE_POINTER_SHOTS";
        KeyShotFont font;
        font.prepare(shots,QStringLiteral("整件元件原点逆时针旋转"));
        QTemporaryDir dir;
        const auto input=dir.filePath("part.pcb"),net=dir.filePath("part.net"),saved=dir.filePath("turned.pcb");
        const QByteArray bytes=mixed ? "PCB FILE 4\nFT\n-1000 -1000 2000 -1000 8 11\nFT\n2000 -1000 2000 1000 8 11\n"
            "FT\n2000 1000 -1000 1000 8 11\nFT\n-1000 1000 -1000 -1000 8 11\n"
            "COMP\nU1\nSMD\nC\n-500 -500 11 0 1 7\n-500 -500 11 0 1 7\n-500 -500 2 2 2\nCP\n-500 -500 80 80 2 0 0 1\n1\nENDCOMP\n"
            "COMP\nU2\nSMD\nC\n1200 500 11 0 1 7\n1200 500 11 0 1 7\n1200 500 2 2 2\nCP\n1200 500 80 80 2 0 0 6\n1\nENDCOMP\nENDPCB\n\x1a"
            : "PCB FILE 4\nCOMP\nU1\nDIP\nV\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2\nCP\n0 0 40 40 2 0 1 1\n1\nENDCOMP\n"
            "COMP\nU2\nDIP\nV\n200 0 10 0 1 7\n200 0 10 0 1 7\n200 0 2 2 2\nCP\n230 10 40 20 2 0 1 1\n1\nENDCOMP\nENDPCB\n";
        const QByteArray nets="(\nSIG\nU1-1\nU2-1\n)\n";
        QVERIFY(create(input,bytes) && create(net,nets));
        pt::MainWindow window;
        window.resize(1350,820);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window) && window.inspectFile(input));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        const auto& session=window.editSession();
        const auto start=session.document();
        const auto rev=session.revision();
        QVERIFY(canvas->focusComponent(1));
        QVERIFY(!action(window,"move.component")->isEnabled());
        auto* browser=window.findChild<pt::NetlistBrowser*>();
        QVERIFY(browser->loadFile(net));
        const auto begin=[&] {
            QVERIFY(canvas->focusComponent(1));
            canvas->resetView();
            if (!mixed) { canvas->zoomOut(); canvas->zoomOut(); canvas->centerOn({125,50}); }
            QVERIFY(action(window,"move.component")->isEnabled());
            QVERIFY(pt::test::menuDialog(canvas,Qt::Key_M,Qt::Key_C,"componentEditDialog",[](QDialog* box) {
                box->findChild<QComboBox*>("componentEditTurns")->setCurrentIndex(3);
                QTest::mouseClick(box->findChild<QPushButton*>("movePointer"),Qt::LeftButton);
            }));
            QVERIFY(pt::test::focusCanvas(canvas) && canvas->pointerMode() && canvas->pointerOrigin());
            QCOMPARE(canvas->pointerOrigin()->turns,3);
        };
        begin();
        QVERIFY(browser->loadFile(net));
        QVERIFY(!canvas->pointerMode() && session.document()==start);
        begin();
        const auto target=mixed ? QPointF(900,500) : QPointF(175,100);
        const auto pos=canvas->boardToScreen(target).toPoint();
        QTest::mouseMove(canvas,pos+QPoint(20,30));
        QTest::mouseMove(canvas,pos);
        QTest::keyClick(canvas,Qt::Key_R);
        QTest::keyClick(canvas,Qt::Key_R);
        QVERIFY(canvas->pointerPreview() && canvas->pointerNotice().contains("逆时针 90°"));
        const auto preview=*canvas->pointerPreview();
        QVERIFY2(preview.rejection.isEmpty(),qPrintable(preview.rejection));
        QCOMPARE(preview.point,target);
        if (!mixed) {
            QCOMPARE(preview.outline.boundingRect(),QRectF(155,110,20,40));
            capture(*canvas,"turn",shots);
        }
        const auto invalid=mixed ? QPointF(2000,0) : QPointF(0,-25);
        QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,canvas->boardToScreen(invalid).toPoint());
        QVERIFY(canvas->pointerPreview() && !canvas->pointerPreview()->rejection.isEmpty());
        QVERIFY(session.document()==start && !session.canUndo() && !session.dirty());
        QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,pos);
        QVERIFY(!canvas->pointerMode() && session.dirty() && session.canUndo());
        QCOMPARE(session.revision(),rev+1);
        QCOMPARE(session.hasRecordEdits(),mixed);
        QCOMPARE(session.hasComponentEdits(),!mixed);
        QCOMPARE(session.document()->components.last().origin,target);
        const auto center=mixed ? target : QPointF(165,130);
        QCOMPARE(session.document()->pads.last().center,center);
        QVERIFY(window.saveAsFile(saved));
        action(window,"edit.undo")->trigger();
        QVERIFY(!session.canUndo() && session.canRedo());
        QCOMPARE(session.document()->components.last().origin,start->components.last().origin);
        action(window,"edit.redo")->trigger();
        QVERIFY(!session.dirty() && window.inspectFile(saved));
        QCOMPARE(session.document()->components.last().origin,target);
        QCOMPARE(session.document()->pads.last().center,center);
        QCOMPARE(session.document()->pads.last().width,mixed ? 80 : 20);
        QCOMPARE(session.document()->components.last().commentLabel.direction,1);
        QCOMPARE(bytesOf(input),bytes);
        QCOMPARE(bytesOf(net),nets);
    }

    void landPointerFlow_data() {
        QTest::addColumn<bool>("via");
        QTest::newRow("pad") << false;
        QTest::newRow("via") << true;
    }

    void landPointerFlow() {
        QFETCH(bool,via);
        constexpr auto shots="PT_QA_POINTER_SHOTS";
        KeyShotFont font;
        font.prepare(shots,QStringLiteral("画布网格焊盘过孔间距不可放置"));
        QTemporaryDir dir;
        const auto input=dir.filePath("pointer.pcb");
        const QByteArray head="PCB FILE 4\nFT\r\n+0000 0 2000 0 8 11\r\nFT\n2000 0 2000 1400 8 11\n"
            "FT\n2000 1400 0 1400 8 11\nFT\n0 1400 0 0 8 11\nFT\r\n100 100 1000 100 012 1 0\r\n"
            "FS\n80 1100 60 0 6 7\nENDPCB\nFP\n+01000 700 100 90 2 0 0 1\nREF\n";
        const QByteArray tail="ENDPCB\r\n\x1a";
        QVERIFY(create(input,head+tail));
        pt::MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.inspectFile(input));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        QVERIFY(canvas);
        const auto& session=window.editSession();
        const auto original=session.document();
        const auto rev=session.revision();
        QSignalSpy commands(&window,&pt::MainWindow::commandInvoked);
        const auto parameters=[&](QDialog* box) {
            auto* pointer=box->findChild<QPushButton*>("landPointer");
            QVERIFY(pointer && pointer->isVisible() && !pointer->isDefault() && !pointer->autoDefault());
            QVERIFY(box->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->isDefault());
            box->findChild<QSpinBox*>("landX")->setValue(999999);
            box->findChild<QSpinBox*>("landY")->setValue(-999999);
            box->findChild<QSpinBox*>("landWidth")->setValue(via ? 90 : 120);
            if (via) {
                box->findChild<QSpinBox*>("landDrill")->setValue(81);
                QTest::mouseClick(pointer,Qt::LeftButton);
                QVERIFY(box->isVisible() && box->findChild<QLabel*>("landNotice")->text().contains("5 mil"));
                box->findChild<QSpinBox*>("landDrill")->setValue(44);
            } else {
                auto* name=box->findChild<QLineEdit*>("landName");
                name->clear();
                QTest::mouseClick(pointer,Qt::LeftButton);
                QVERIFY(box->isVisible() && box->findChild<QLabel*>("landNotice")->text().contains("焊盘名"));
                QTest::keyClicks(name,"pv");
                QCOMPARE(name->text(),QStringLiteral("pv"));
                auto* layer=box->findChild<QComboBox*>("landLayer");
                layer->setCurrentIndex(layer->findData(6));
                box->findChild<QComboBox*>("landShape")->setCurrentIndex(2);
                box->findChild<QSpinBox*>("landHeight")->setValue(70);
                QCOMPARE(box->findChild<QSpinBox*>("landDrill")->value(),0);
            }
            QTest::mouseClick(pointer,Qt::LeftButton);
        };
        QVERIFY(pt::test::menuDialog(canvas,Qt::Key_P,via ? Qt::Key_V : Qt::Key_P,"boardLandDialog",parameters));
        QCOMPARE(commands.size(),1);
        QCOMPARE(commands.first().first().toString(),via ? QString("place.via") : QString("place.pad"));
        QVERIFY(pt::test::focusCanvas(canvas));
        QVERIFY(canvas->pointerMode() && canvas->hasMouseTracking());
        QVERIFY(!action(window,"place.track")->isEnabled() && !action(window,"place.fill")->isEnabled());
        const auto pos=[&](int x,int y) { return canvas->boardToScreen({qreal(x),qreal(y)}).toPoint(); };
        const auto click=[&](int x,int y) { QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,pos(x,y)); };
        // 离屏平台合并同屏点的鼠标移动；每行先从另一格移入，并放大观察孔环。
        canvas->zoomIn(); canvas->zoomIn();
        QTest::mouseMove(canvas,pos(600,700));
        QTest::mouseMove(canvas,pos(706,795));
        QVERIFY(canvas->pointerPreview() && canvas->pointerPreview()->rejection.isEmpty());
        QCOMPARE(canvas->pointerPreview()->point,QPointF(700,800));
        QCOMPARE(canvas->pointerPreview()->outline.boundingRect().size(),via ? QSizeF(90,90) : QSizeF(120,70));
        QVERIFY(canvas->pointerNotice().contains(via ? "孔径 44" : "120 × 70"));
        QVERIFY(canvas->pointerNotice().contains("(700, 800) mil · 可放置"));
        capture(*canvas,"preview",shots);
        QCOMPARE(session.document(),original);
        QVERIFY(!session.dirty() && !session.canUndo() && !session.lastPlacedLand());
        // 对面层焊盘也需隔离；不能沿用上一点的绿灯。
        click(1075,700);
        QVERIFY(canvas->pointerPreview() && canvas->pointerPreview()->rejection.contains("焊盘外框间距不足"));
        capture(*canvas,"rejected",shots);
        canvas->resetView();
        click(25,600);
        QVERIFY(canvas->pointerPreview()->rejection.contains("板边"));
        click(500,100);
        QVERIFY(canvas->pointerPreview()->rejection.contains("走线"));
        QCOMPARE(session.revision(),rev);
        QCOMPARE(session.document(),original);
        QVERIFY(!session.dirty() && !session.canUndo() && !session.lastPlacedLand());
        click(706,795);
        QCOMPARE(session.revision(),rev+1);
        QVERIFY(session.dirty() && session.canUndo() && session.lastPlacedLand());
        QCOMPARE(session.lastPlacedLand()->pad.center,QPointF(700,800));
        QCOMPARE(session.lastPlacedLand()->via,via);
        QVERIFY(canvas->pointerMode() && canvas->pointerPreview() && !canvas->pointerPreview()->rejection.isEmpty());
        click(700,800);
        QCOMPARE(session.revision(),rev+1);
        click(1396,454);
        QCOMPARE(session.revision(),rev+2);
        QCOMPARE(session.lastPlacedLand()->pad.center,QPointF(1400,450));
        QVERIFY(canvas->pointerMode());
        QTest::keyClick(canvas,Qt::Key_Escape);
        QVERIFY(!canvas->pointerMode() && !canvas->pointerPreview() && !canvas->hasMouseTracking());
        const QByteArray one=via ? "FV\r\n700 800 90 44\r\n" : "FP\r\n700 800 120 70 3 0 0 6\r\npv\r\n";
        const QByteArray two=via ? "FV\r\n1400 450 90 44\r\n" : "FP\r\n1400 450 120 70 3 0 0 6\r\npv\r\n";
        const auto saved=dir.filePath("two.pcb");
        QVERIFY(!window.saveAsFile(input));
        QVERIFY(window.saveAsFile(saved));
        QCOMPARE(bytesOf(saved),head+one+two+tail);
        action(window,"edit.undo")->trigger();
        QVERIFY(session.dirty() && session.canRedo() && session.canUndo());
        QCOMPARE(session.lastPlacedLand()->pad.center,QPointF(700,800));
        QVERIFY(window.saveAsFile(dir.filePath("one.pcb")));
        QCOMPARE(bytesOf(dir.filePath("one.pcb")),head+one+tail);
        action(window,"edit.undo")->trigger();
        QVERIFY(!session.canUndo() && !session.lastPlacedLand());
        QVERIFY(window.saveAsFile(dir.filePath("zero.pcb")));
        QCOMPARE(bytesOf(dir.filePath("zero.pcb")),head+tail);
        action(window,"edit.redo")->trigger();
        action(window,"edit.redo")->trigger();
        QVERIFY(window.saveAsFile(dir.filePath("redo.pcb")));
        QCOMPARE(bytesOf(dir.filePath("redo.pcb")),head+one+two+tail);
        QVERIFY(window.inspectFile(saved));
        QVERIFY(!session.canUndo() && !session.lastPlacedLand());
        QCOMPARE(session.document()->pads.size(),via ? 1 : 3);
        QCOMPARE(session.document()->vias.size(),via ? 2 : 0);
        if (via) QCOMPARE(session.document()->vias.last().drill,44);
        else QCOMPARE(session.document()->pads.last().name,QStringLiteral("pv"));
        QCOMPARE(bytesOf(input),head+tail);
    }

    void silkPointerFlow_data() {
        QTest::addColumn<int>("key");
        QTest::addColumn<QByteArray>("one");
        QTest::addColumn<QByteArray>("two");
        QTest::newRow("arc") << int(Qt::Key_A) << QByteArray("FA\r\n800 600 150 5 20 8\r\n") << QByteArray("FA\r\n1400 450 150 5 20 8\r\n");
        QTest::newRow("fill") << int(Qt::Key_F) << QByteArray("FF\r\n800 600 1000 725 7\r\n") << QByteArray("FF\r\n1400 450 1600 575 7\r\n");
        QTest::newRow("text") << int(Qt::Key_S) << QByteArray("FS\r\n800 600 150 17 7 8\r\nF7R\r\n") << QByteArray("FS\r\n1400 450 150 17 7 8\r\nF7R\r\n");
    }

    void silkPointerFlow() {
        QFETCH(int,key);
        QFETCH(QByteArray,one);
        QFETCH(QByteArray,two);
        const bool arc=key==Qt::Key_A, fill=key==Qt::Key_F;
        constexpr auto shots="PT_QA_SILK_POINTER_SHOTS";
        KeyShotFont font;
        font.prepare(shots,QStringLiteral("画布圆弧象限填充左下角文字基准点水平镜像不可放置"));
        QTemporaryDir dir;
        const auto input=dir.filePath("source.pcb"),saved=dir.filePath("two.pcb");
        const QByteArray head="PCB FILE 4\nFT\r\n+0000 0 2000 0 8 11\r\nFT\n2000 0 2000 1400 8 11\n"
            "FT\n2000 1400 0 1400 8 11\nFT\n0 1400 0 0 8 11\nFS\n80 1100 060 0 6 7\nENDPCB\n";
        const QByteArray tail="ENDPCB\r\n\x1a";
        QVERIFY(create(input,head+tail));
        pt::MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window) && window.inspectFile(input));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        const auto& session=window.editSession();
        const auto original=session.document();
        const auto rev=session.revision();
        QSignalSpy invoked(&window,&pt::MainWindow::commandInvoked);
        QVERIFY(pt::test::menuDialog(canvas,Qt::Key_P,Qt::Key(key),"silkDialog",[&](QDialog* box) {
            auto* pointer=box->findChild<QPushButton*>("silkPointer");
            QVERIFY(pointer && pointer->isVisible() && !pointer->autoDefault() && !pointer->isDefault());
            QVERIFY(box->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->isDefault());
            auto* layer=box->findChild<QComboBox*>("silkLayer");
            layer->setCurrentIndex(layer->findData(fill ? 7 : 8));
            box->findChild<QSpinBox*>("silkX")->setValue(999999);
            box->findChild<QSpinBox*>("silkY")->setValue(-999999);
            box->findChild<QSpinBox*>("silkHeight")->setValue(fill ? 125 : 150);
            auto* stroke=box->findChild<QSpinBox*>("silkStroke");
            const auto reject=[&](const QString& reason) {
                QTest::mouseClick(pointer,Qt::LeftButton);
                QVERIFY(box->isVisible() && box->findChild<QLabel*>("silkNotice")->text().contains(reason));
                QVERIFY(!canvas->pointerMode() && session.document()==original);
            };
            if (arc) {
                box->findChild<QSpinBox*>("silkQuadrants")->setValue(5);
                stroke->setValue(300);
                reject("直径");
            } else if (!fill) {
                auto* value=box->findChild<QLineEdit*>("silkValue");
                value->setText("   "); reject("正文");
                value->setText(QStringLiteral("丝印")); reject("ASCII");
                value->selectAll(); QTest::keyClicks(value,"F7R");
                QCOMPARE(value->text(),QString("F7R"));
                stroke->setValue(151); reject("笔画");
                box->findChild<QComboBox*>("silkDirection")->setCurrentIndex(1);
                box->findChild<QCheckBox*>("silkMirror")->click();
            }
            stroke->setValue(fill ? 200 : arc ? 20 : 7);
            QTest::mouseClick(pointer,Qt::LeftButton);
        }));
        QCOMPARE(invoked.size(),1);
        QCOMPARE(invoked.first().first().toString(),arc ? "place.arc" : fill ? "place.fill" : "place.string");
        QVERIFY(pt::test::focusCanvas(canvas) && canvas->pointerMode() && canvas->hasMouseTracking());
        for (const auto* id : {"place.arc","place.fill","place.string","place.pad","place.track","edit.repeat","current.arc_width"})
            QVERIFY(!action(window,id)->isEnabled());
        const auto pos=[&](int x,int y) { return canvas->boardToScreen({qreal(x),qreal(y)}).toPoint(); };
        const auto click=[&](int x,int y) { QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,pos(x,y)); };
        canvas->zoomIn(); canvas->zoomIn();
        QTest::mouseMove(canvas,pos(700,700));
        QTest::mouseMove(canvas,pos(806,595));
        QVERIFY(canvas->pointerPreview() && canvas->pointerPreview()->rejection.isEmpty());
        const auto preview=*canvas->pointerPreview();
        QCOMPARE(preview.point,QPointF(800,600));
        QVERIFY(canvas->pointerNotice().contains("(800, 600) mil · 可放置"));
        QVERIFY(canvas->pointerNotice().contains(fill ? "顶层丝印" : "底层丝印"));
        if (arc) {
            QVERIFY(canvas->pointerNotice().contains("象限 5"));
            QVERIFY(preview.outline.contains({906,706}) && preview.outline.contains({694,494}));
            QVERIFY(!preview.outline.contains({694,706}) && !preview.outline.contains({906,494}));
            QVERIFY(preview.outline.contains({959,600}) && !preview.outline.contains({961,600}));
        } else if (fill) {
            QVERIFY(canvas->pointerNotice().contains("左下角 · 200 × 125"));
            QCOMPARE(preview.outline.boundingRect(),QRectF(800,600,200,125));
        } else {
            QVERIFY(canvas->pointerNotice().contains("基准点 · 90° · 水平镜像"));
            const auto box=preview.outline.boundingRect();
            QVERIFY(box.center().x()>800 && box.center().y()>600 && box.height()>box.width());
            if (!qEnvironmentVariableIsEmpty(shots)) QVERIFY(preview.glyphs && preview.outline.elementCount()>10);
        }
        capture(*canvas,"preview",shots);
        canvas->resetView();
        if (arc || fill) {
            click(fill ? 1800 : 150,600);
            QVERIFY(canvas->pointerPreview() && canvas->pointerPreview()->rejection.contains("板边"));
            if (fill) capture(*canvas,"rejected",shots);
        } else {
            canvas->centerOn({1000001,500});
            QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,canvas->rect().center());
            QVERIFY(canvas->pointerPreview() && canvas->pointerPreview()->rejection.contains("1000000"));
            canvas->resetView();
        }
        QCOMPARE(session.document(),original);
        QCOMPARE(session.revision(),rev);
        QVERIFY(!session.dirty() && !session.canUndo() && !session.lastPlacedArtwork());
        click(806,595);
        QCOMPARE(session.revision(),rev+1);
        QVERIFY(canvas->pointerMode() && canvas->pointerPreview() && canvas->pointerPreview()->rejection.isEmpty());
        QVERIFY(session.dirty() && session.lastPlacedArtwork());
        click(1396,454);
        QCOMPARE(session.revision(),rev+2);
        QVERIFY(canvas->pointerMode());
        QTest::keyClick(canvas,Qt::Key_Escape);
        QVERIFY(!canvas->pointerMode() && !canvas->pointerPreview() && !canvas->hasMouseTracking());
        QVERIFY(!window.saveAsFile(input) && window.saveAsFile(saved));
        QCOMPARE(bytesOf(saved),head+one+two+tail);
        action(window,"edit.undo")->trigger();
        QVERIFY(session.canRedo() && session.lastPlacedArtwork());
        QVERIFY(window.saveAsFile(dir.filePath("one.pcb")));
        QCOMPARE(bytesOf(dir.filePath("one.pcb")),head+one+tail);
        action(window,"edit.undo")->trigger();
        QVERIFY(!session.canUndo() && !session.lastPlacedArtwork());
        QVERIFY(window.saveAsFile(dir.filePath("zero.pcb")));
        QCOMPARE(bytesOf(dir.filePath("zero.pcb")),head+tail);
        action(window,"edit.redo")->trigger();
        action(window,"edit.redo")->trigger();
        QVERIFY(window.saveAsFile(dir.filePath("redo.pcb")));
        QCOMPARE(bytesOf(dir.filePath("redo.pcb")),head+one+two+tail);
        QVERIFY(window.inspectFile(saved));
        QVERIFY(!session.canUndo() && !session.lastPlacedArtwork());
        if (arc) QCOMPARE(session.document()->arcs.last().quadrants,5);
        else if (fill) QCOMPARE(session.document()->fills.last().rectangle,QRectF(1400,450,200,125));
        else {
            const auto& t=session.document()->texts.last();
            QVERIFY(t.mirrored && t.direction==1 && t.value=="F7R" && t.layer==8);
        }
        QCOMPARE(bytesOf(input),head+tail);
    }

    void studioProjectIsolation_data() {
        QTest::addColumn<int>("stage");
        QTest::addColumn<QByteArray>("expected");
        QTest::newRow("v15a") << 15 << QByteArray("d979e3f5e33845d3ca1de08482c95d9691e04123ed4ab86104af7edf8d60d1f9");
        QTest::newRow("v16a") << 16 << QByteArray("50d7b4533d86efa172b587315cc3ffeddcf58d59d9088151904754d32e873102");
        QTest::newRow("v17a") << 17 << QByteArray("c7e4badf62d6d4c1d911ed46fc0e3ce67099286b8a9c8d2546eaa0a9c996d115");
        QTest::newRow("v18a") << 18 << QByteArray("c1213176ef5d7b9e5c9cfa5f9e5f0358a070210228011a0f3f79b659a44f2968");
        const QByteArray clean("e778f54c7b99e5f48963a31e8822b6583c245ded5cd4c8275d327c0a734ae48a");
        QTest::newRow("v19a") << 19 << clean;
        QTest::newRow("v20a") << 20 << clean;
    }

    void studioProjectIsolation() {
        QFETCH(int, stage);
        QFETCH(QByteArray, expected);
        // 私有设置下的 offscreen 后端不一定能发现系统中文字体。仅在采图行加载并恢复。
        const auto previousFont = QApplication::font();
        int font = -1;
        auto restoreFont = qScopeGuard([&] {
            if (font >= 0) {
                QApplication::setFont(previousFont);
                QFontDatabase::removeApplicationFont(font);
            }
        });
        if (stage == 20 && !qEnvironmentVariableIsEmpty("PT_QA_STUDIO_SHOTS")) {
            font = QFontDatabase::addApplicationFont(QDir(qEnvironmentVariable("SystemRoot")).filePath("Fonts/msyh.ttc"));
            QVERIFY(font >= 0 && !QFontDatabase::applicationFontFamilies(font).isEmpty());
            QApplication::setFont(QFont(QFontDatabase::applicationFontFamilies(font).first(), 10));
            const QFontMetrics metrics(QApplication::font());
            for (QChar c : QStringLiteral("几何告警线宽重开048")) QVERIFY(metrics.inFont(c));
        }
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto input = dir.filePath("internal.pcb"), net = dir.filePath("editing.net");
        const auto output = dir.filePath("project.pcb");
        const QByteArray bytes = "PCB FILE 4\nFT\n100 100 400 500 10 1\nFT\n600 100 900 100 12 6 42\n"
            "COMP\nU1\nDIP\nValue\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2\nCT\n0 0 100 0 10 1\n"
            "CP\n100 100 60 60 1 20 1 13\n1\nCP\n400 500 60 60 1 20 1 13\n2\nENDCOMP\n"
            "NETDEF\nINTERNAL\n(\nU1-1\nU1-2\n)\nENDPCB\n";
        const QByteArray nets = "[\nU1\nDIP\nValue\n\n\n\n]\n(\nGND\nU1-1\nU1-2\n)\n";
        QCOMPARE(pt::test::boardDigest(bytes), QByteArray("bc2bdafb982f93fc69a7a17ed865824d58fadb2e9698f5b861887a1bca19ec9d"));
        QCOMPARE(pt::test::boardDigest(nets), QByteArray("9eb138d421f9f3af744fdefec48a4624a3154f3bf28d34bd6a08ac21db088a87"));
        QVERIFY(create(input, bytes) && create(net, nets));
        pt::MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.inspectFile(input));
        auto* browser = window.findChild<pt::NetlistBrowser*>();
        auto* mainCanvas = window.findChild<pt::BoardCanvas*>();
        auto* mainSave = action(window, "file.save_as");
        auto* entry = action(window, "file.studio");
        QVERIFY(browser && mainCanvas && mainSave && entry && browser->loadFile(net));
        QVERIFY(move(window, {20, 15}));
        const auto& session = window.editSession();
        const auto original = session.original(), working = session.document();
        const auto revision = session.revision();
        const auto active = browser->activeFor(working.get());
        auto* netStatus = browser->findChild<QLabel*>("netlistStatus");
        QVERIFY(active && netStatus && session.dirty() && session.canUndo());
        const auto title = window.windowTitle(), mapping = netStatus->text();
        const auto unchanged = [&] {
            return session.original() == original && session.document() == working && session.revision() == revision
                && session.dirty() && session.canUndo() && !session.canRedo() && window.windowTitle() == title
                && browser->activeFor(working.get()) == active && netStatus->text() == mapping
                && window.findChild<pt::BoardCanvas*>() == mainCanvas && mainSave->isEnabled();
        };
        QVERIFY(unchanged() && entry->isEnabled());
        const auto exercise = [&](QDialog* studio) {
            // 断言失败时跳过放弃交互，避免失败路径再弹出无接收者的模态框。
            auto cleanup = qScopeGuard([&] { if (studio->isVisible()) studio->done(QDialog::Rejected); });
            const auto snapshot = [stage](QWidget* widget, const QString& name) {
                if (stage == 20) capture(*widget, name, "PT_QA_STUDIO_SHOTS");
            };
            studio->resize(1450, 1150);
            auto* canvas = studio->findChild<QWidget*>("studioCanvas");
            auto* tools = studio->findChild<QComboBox*>("studioTool");
            auto* layer = studio->findChild<QComboBox*>("studioLayer");
            auto* grid = studio->findChild<QComboBox*>("studioGrid");
            auto* width = studio->findChild<QSpinBox*>("studioWidth");
            auto* parts = studio->findChild<QComboBox*>("studioParts");
            auto* status = studio->findChild<QLabel*>("studioStatus");
            QVERIFY(canvas && tools && layer && grid && width && parts && status);
            const auto button = [&](const char* name) { return studio->findChild<QPushButton*>(name); };
            for (const char* name : {"studioUndo", "studioRedo", "studioRotate", "studioRemove", "studioClose",
                                     "studioInspect", "studioNew", "studioSave", "studioOpen"}) QVERIFY2(button(name), name);
            auto* undo = button("studioUndo");
            auto* redo = button("studioRedo");
            auto* close = button("studioClose");
            const auto tracks = [&](int n) { return status->text().contains(QStringLiteral(" · %1 条自由走线").arg(n)); };
            const auto pixel = [canvas](int x, int y) {
                pt::StudioViewport view;
                view.configure(QRectF(canvas->rect()).adjusted(24, 30, -24, -24), {3000, 2000});
                return view.project({qreal(x), qreal(y)}).toPoint();
            };
            const auto click = [&](int x, int y) { QTest::mouseClick(canvas, Qt::LeftButton, {}, pixel(x, y)); };
            QTRY_VERIFY(canvas->isVisible() && canvas->height() >= 500);
            QVERIFY(tracks(0) && !undo->isEnabled());
            click(400, 300);
            QTest::keyClick(canvas, Qt::Key_Escape);
            QVERIFY(tracks(0) && !undo->isEnabled() && studio->isVisible());
            click(900, 1400); click(2100, 1400);
            QVERIFY(tracks(1));
            layer->setCurrentIndex(layer->findData(6));
            width->setValue(20);
            click(900, 1200); click(2100, 1200);
            QVERIFY(tracks(2));
            undo->click(); QVERIFY(tracks(1));
            redo->click(); QVERIFY(tracks(2));
            for (bool titleBar : {false, true}) {
                const auto cancel = [&](QDialog* dialog) {
                    auto* prompt = qobject_cast<QMessageBox*>(dialog);
                    QVERIFY(prompt && prompt->text().contains(QStringLiteral("放弃独立画板")));
                    QCOMPARE(prompt->defaultButton(), prompt->button(QMessageBox::Cancel));
                    QTest::keyClick(prompt, Qt::Key_Return);
                };
                QVERIFY(pt::test::withDialog(*studio, "", [&] {
                    if (titleBar) studio->close(); else close->click();
                }, cancel));
                QVERIFY(studio->isVisible() && tracks(2) && status->text().contains(QStringLiteral(" · 未保存")));
            }
            if (stage >= 16) {
                tools->setCurrentIndex(1); click(1000, 800);
                tools->setCurrentIndex(2); click(1700, 800);
                QVERIFY(status->text().contains(QStringLiteral("焊盘与过孔 2")));
            }
            if (stage >= 17) {
                tools->setCurrentIndex(3); click(1900, 500);
                QCOMPARE(parts->currentText(), QStringLiteral("R1"));
                button("studioRotate")->click();
                tools->setCurrentIndex(4); click(2200, 500);
                button("studioRemove")->click(); QCOMPARE(parts->count(), 0);
                undo->click(); QCOMPARE(parts->currentText(), QStringLiteral("R1"));
            }
            if (stage >= 18) {
                tools->setCurrentIndex(5);
                grid->setCurrentIndex(grid->findData(25));
                click(950, 800);
                const QPoint end = pixel(1325, 450);
                const QRect leg = QRect(pixel(1325, 725), pixel(1325, 525)).normalized().adjusted(-3, 0, 3, 0);
                const auto before = canvas->grab(leg).toImage();
                QMouseEvent hover(QEvent::MouseMove, end, canvas->mapToGlobal(end), Qt::NoButton, {}, {});
                QApplication::sendEvent(canvas, &hover);
                QVERIFY(canvas->grab(leg).toImage() != before && tracks(2));
                snapshot(canvas, "preview");
                click(1325, 450); QVERIFY(tracks(4));
                undo->click(); QVERIFY(tracks(2));
                redo->click(); QVERIFY(tracks(4));
            }
            if (stage >= 19) {
                tools->setCurrentIndex(6); click(400, 1450); click(950, 1675);
                QVERIFY(status->text().contains(QStringLiteral("铜区 1")));
                undo->click(); QVERIFY(status->text().contains(QStringLiteral("铜区 0")));
                redo->click(); QVERIFY(status->text().contains(QStringLiteral("铜区 1")));
            }
            if (stage == 20) {
                tools->setCurrentIndex(0); width->setValue(4);
                click(650, 300); click(1100, 300); QVERIFY(tracks(5));
                const auto inspect = [&] { button("studioInspect")->click(); };
                QVERIFY(pt::test::withDialog(*studio, "studioInspection", inspect, [&](QDialog* dialog) {
                    auto* items = dialog->findChild<QListWidget*>("studioItems");
                    auto* findings = dialog->findChild<QPlainTextEdit*>("studioFindings");
                    auto* remove = dialog->findChild<QPushButton*>("studioRemoveItem");
                    QVERIFY(items && findings && remove && items->count() == 9);
                    QVERIFY(findings->toPlainText().contains(QStringLiteral("线宽 4.000 < 8 mil")));
                    QVERIFY(items->item(4)->text().endsWith(QStringLiteral("宽 4")));
                    items->setCurrentRow(4);
                    snapshot(dialog, "violation");
                    remove->click();
                }));
                QVERIFY(tracks(4));
                undo->click(); QVERIFY(tracks(5));
                redo->click(); QVERIFY(tracks(4));
                QVERIFY(pt::test::withDialog(*studio, "studioInspection", inspect, [&](QDialog* dialog) {
                    auto* findings = dialog->findChild<QPlainTextEdit*>("studioFindings");
                    QVERIFY(findings && findings->toPlainText().startsWith(QStringLiteral("几何告警 0 项")));
                    snapshot(dialog, "clean");
                    dialog->reject();
                }));
            }
            const auto select = [&](QDialog* dialog) {
                auto* file = qobject_cast<QFileDialog*>(dialog);
                QVERIFY(file);
                file->setDirectory(dir.path());
                auto* edit = file->findChild<QLineEdit*>("fileNameEdit");
                QVERIFY(edit);
                edit->setText("project.pcb");
                QCOMPARE(file->selectedFiles(), QStringList{output});
                dialog->accept();
            };
            QVERIFY(pt::test::withDialog(*studio, "studioSaveDialog", [&] { button("studioSave")->click(); }, select));
            const auto saved = bytesOf(output);
            QCOMPARE(pt::test::boardDigest(saved), expected);
            const auto doc = pt::StudioDocument::decode(saved);
            QVERIFY(doc && doc->tracks.size() == (stage >= 18 ? 4 : 2));
            QCOMPARE(doc->holes.size(), stage >= 16 ? 2 : 0);
            QCOMPARE(doc->parts.size(), stage >= 17 ? 1 : 0);
            QCOMPARE(doc->zones.size(), stage >= 19 ? 1 : 0);
            QVERIFY(status->text().contains(QStringLiteral("无未保存修改")) && unchanged());
            button("studioNew")->click();
            QVERIFY(tracks(0) && parts->count() == 0 && !undo->isEnabled() && !redo->isEnabled());
            QVERIFY(pt::test::withDialog(*studio, "studioOpenDialog", [&] { button("studioOpen")->click(); }, select));
            QVERIFY(status->text().contains(QStringLiteral("已重开")) && tracks(int(doc->tracks.size())));
            QVERIFY(!undo->isEnabled() && !redo->isEnabled() && unchanged());
            QCOMPARE(parts->count(), int(doc->parts.size()));
            snapshot(studio, "reopened");
            close->click();
            QVERIFY(!studio->isVisible());
        };
        QVERIFY(pt::test::menuDialog(mainCanvas, Qt::Key_F, Qt::Key_I, "studioDialog", exercise));
        QVERIFY(unchanged());
        QVERIFY(pt::test::withDialog(window, "QFileDialog", [&] { mainSave->trigger(); }, [](QDialog* box) {
            auto* file = qobject_cast<QFileDialog*>(box);
            QVERIFY(file && file->acceptMode() == QFileDialog::AcceptSave);
            QVERIFY(file->windowTitle().contains(QStringLiteral("另存为新 PCB")));
            file->reject();
        }));
        QVERIFY(unchanged());
        QCOMPARE(bytesOf(input), bytes);
        QCOMPARE(bytesOf(net), nets);
        QCOMPARE(pt::test::boardDigest(bytesOf(output)), expected);
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden).size(), 3);
        action(window, "edit.undo")->trigger();
        QVERIFY(!session.dirty() && session.canRedo());
    }

    void silkPlaceProperties_data() {
        QTest::addColumn<bool>("arc");
        QTest::newRow("fill") << false;
        QTest::newRow("arc") << true;
    }

    void silkPlaceProperties() {
        QFETCH(bool, arc);
        const auto shots = "PT_QA_SILK_SHOTS";
        KeyShotFont font;
        font.prepare(shots, QStringLiteral("丝印填充宽度高度圆弧半径象限建议板边提交取消默认值0123456789"));
        QTemporaryDir dir;
        const auto input = dir.filePath("art.pcb"), output = dir.filePath("added.pcb");
        const QByteArray head = "PCB FILE 4\nFT\r\n+0000 0 2000 0 8 11\r\nFT\n2000 0 2000 1400 8 11\n"
            "FT\n2000 1400 0 1400 8 11\nFT\n0 1400 0 0 8 11\nFT\r\n100 100 1000 100 012 1 0\r\n"
            "FA\n+0900  900 080 15 010 1\nFF\r\n+0300  250 200 400 6\nFS\n80 1100 60 0 6 7\nENDPCB\n";
        const QByteArray tail = "ENDPCB\r\n\x1a";
        QVERIFY(create(input, head + tail));
        pt::MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window) && window.inspectFile(input));
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        const auto& session = window.editSession();
        const auto original = session.document();
        const auto revision = session.revision();
        const pt::PrimitiveId copper{arc ? pt::PrimitiveKind::Arc : pt::PrimitiveKind::Fill, 0};
        QVERIFY(canvas->focusPrimitive(copper));
        QVERIFY(!action(window, arc ? "edit.arc" : "edit.fill")->isEnabled());
        const QByteArray prefix = arc ? "<ESC>\r\n<ESC>\r\np\r\na" : "<ESC>\r\n<ESC>\r\np\r\nf";
        const auto definition = [](const QByteArray& key, const QByteArray& body) -> QByteArray {
            return "<DEF>\r\n" + key + "\r\n<" + key + ">\r\n" + body + "\r\n<ENDDEF>\r\n";
        };
        const auto initial = "KEYMACROFILE\r\n" + definition("F2", prefix + (arc ? "\r\n<ENTER>" : ""))
            + definition("F4", prefix + (arc ? "\r\nw" : "\r\ny"))
            + definition("F7", prefix + (arc ? "\r\nq" : "\r\nx") + "\r\n0\r\n<ENTER>");
        const auto recorded = arc ? prefix + "\r\nq\r\n9\r\n<ENTER>\r\n" + prefix + "\r\nr\r\n6\r\n0\r\n<ENTER>\r\n"
            + prefix + "\r\nw\r\n1\r\n2\r\n<ENTER>" : prefix + "\r\ny\r\n4\r\n0\r\n<ENTER>\r\n" + prefix + "\r\nx\r\n1\r\n2\r\n0\r\n<ENTER>";
        QVERIFY(create(dir.filePath("input.key"), initial));
        QVERIFY(pt::test::menuDialog(canvas, Qt::Key_S, Qt::Key_K, "boardKeyDialog", [&](QDialog* box) {
            keyFile(box, dir, "boardKeyOpen", "input.key");
            auto* list = box->findChild<QListWidget*>("boardKeyList");
            QCOMPARE(list->count(), 3);
            QVERIFY(list->item(2)->text().contains("仅保留"));
            list->setCurrentRow(2);
            QVERIFY(pt::test::withDialog(*box, "keyEditor", [&] { box->findChild<QPushButton*>("boardKeyEdit")->click(); }, [](QDialog* editor) {
                auto* body = editor->findChild<QPlainTextEdit*>("legacyInput");
                auto text = body->toPlainText();
                QVERIFY(text.endsWith("0\n<ENTER>"));
                body->setPlainText(text.replace("0\n<ENTER>", "3\n<ENTER>"));
                editor->findChild<QPushButton*>("commitLegacy")->click();
            }));
            QVERIFY(pt::test::withDialog(*box, "keyEditor", [&] { box->findChild<QPushButton*>("boardKeyNew")->click(); }, [&](QDialog* editor) {
                editor->findChild<QLineEdit*>("legacyName")->setText("F8");
                editor->findChild<QLineEdit*>("legacyTrigger")->setText("<F8>");
                auto* body = editor->findChild<QPlainTextEdit*>("legacyInput");
                editor->findChild<QPushButton*>("recordLegacy")->click();
                const auto fields = arc ? QStringList{"paq9", "par60", "paw12"} : QStringList{"pfy40", "pfx120"};
                for (const auto& part : fields) {
                    QTest::keyClick(body, Qt::Key_Escape);
                    QTest::keyClick(body, Qt::Key_Escape);
                    QTest::keyClicks(body, part);
                    QTest::keyClick(body, Qt::Key_Enter, Qt::KeypadModifier);
                }
                QTest::keyClick(body, Qt::Key_End, Qt::ControlModifier);
                QCOMPARE(body->toPlainText(), QString::fromLatin1(recorded).remove('\r'));
                editor->findChild<QPushButton*>("commitLegacy")->click();
            }));
            QCOMPARE(list->count(), 4);
            for (int i = 0; i < 4; ++i) {
                const auto row = list->item(i)->text();
                QVERIFY2(row.contains("可绑定 · 1 步") && row.contains(arc ? "放置自由丝印圆弧" : "放置自由丝印填充")
                         && row.contains(i < 2 ? "定位字段" : "参数须核对"), qPrintable(row));
                QCOMPARE(row.contains("PT Renew 专用"), i != 0);
            }
            keyFile(box, dir, "boardKeySave", "saved.key");
            QCOMPARE(bytesOf(dir.filePath("saved.key")), QByteArray(initial).replace("0\r\n<ENTER>", "3\r\n<ENTER>") + definition("F8", recorded));
            keyFile(box, dir, "boardKeyOpen", "saved.key");
            box->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        }));
        QSignalSpy invoked(&window, &pt::MainWindow::commandInvoked);
        const auto exercise = [&](Qt::Key key, bool apply) {
            invoked.clear();
            QVERIFY(pt::test::keyDialog(canvas, key, "silkDialog", [&](QDialog* box) {
                auto* height = box->findChild<QSpinBox*>("silkHeight");
                auto* width = box->findChild<QSpinBox*>("silkStroke");
                auto* mask = box->findChild<QSpinBox*>("silkQuadrants");
                auto* layer = box->findChild<QComboBox*>("silkLayer");
                auto* ok = box->findChild<QPushButton*>("silkApply");
                auto* hint = box->findChild<QLabel*>("silkKeyHint");
                QVERIFY(hint && hint->isVisible() && hint->text().contains(key == Qt::Key_F7 || key == Qt::Key_F8 ? "建议" : "定位"));
                QVERIFY(box->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->isDefault() && !ok->autoDefault());
                auto* selected = arc ? (key == Qt::Key_F2 ? height : key == Qt::Key_F4 ? width : mask)
                                     : (key == Qt::Key_F4 || key == Qt::Key_F8 ? height : width);
                QTRY_VERIFY_WITH_TIMEOUT(selected->hasFocus(), 2000);
                QCOMPARE(layer->count(), 2);
                QCOMPARE(mask->isVisible(), arc);
                QCOMPARE(height->value(), key == Qt::Key_F8 ? (arc ? 60 : 40) : 100);
                QCOMPARE(width->value(), key == Qt::Key_F8 ? (arc ? 12 : 120) : arc ? 8 : key == Qt::Key_F7 ? 3 : 100);
                if (arc) QCOMPARE(mask->value(), key == Qt::Key_F8 ? 9 : key == Qt::Key_F7 ? 3 : 15);
                if (!apply) { QTest::keyClick(selected, Qt::Key_Return); return; }
                auto* x = box->findChild<QSpinBox*>("silkX");
                auto* y = box->findChild<QSpinBox*>("silkY");
                auto* notice = box->findChild<QLabel*>("silkNotice");
                layer->setCurrentIndex(layer->findData(arc ? 8 : 7));
                x->setValue(1900); y->setValue(600);
                if (arc) height->setValue(6);
                ok->click();
                QVERIFY(box->isVisible() && notice->text().contains(arc ? "直径" : "板边"));
                QVERIFY(notice->heightForWidth(notice->width()) <= notice->height());
                capture(*box, "rejected", shots);
                QCOMPARE(session.document(), original);
                x->setValue(500);
                if (arc) height->setValue(65);
                else { width->setFocus(); width->selectAll(); QTest::keyClicks(width, "125"); }
                QVERIFY(notice->text().isEmpty());
                capture(*box, "suggestion", shots);
                QTest::mouseClick(ok, Qt::LeftButton);
            }));
            QCOMPARE(invoked.size(), 1);
            QCOMPARE(invoked.first().first().toString(), arc ? "place.arc" : "place.fill");
        };
        for (auto key : {Qt::Key_F2, Qt::Key_F4, Qt::Key_F7, Qt::Key_F8}) exercise(key, false);
        QVERIFY(session.document() == original && session.revision() == revision && canvas->selection() == copper);
        QVERIFY(!session.dirty() && !session.canUndo() && !session.lastPlacedArtwork());
        exercise(Qt::Key_F8, true);
        const auto expected = head + (arc ? "FA\r\n500 600 65 9 12 8\r\n" : "FF\r\n500 600 625 640 7\r\n") + tail;
        QCOMPARE(session.revision(), revision + 1);
        QVERIFY(session.dirty() && session.canUndo() && session.lastPlacedArtwork());
        QVERIFY(window.saveAsFile(output));
        QCOMPARE(bytesOf(output), expected);
        action(window, "edit.undo")->trigger();
        QVERIFY(!session.canUndo() && session.canRedo() && session.dirty() && !session.lastPlacedArtwork());
        QVERIFY(window.saveAsFile(dir.filePath("undo.pcb")));
        QCOMPARE(bytesOf(dir.filePath("undo.pcb")), head + tail);
        action(window, "edit.redo")->trigger();
        QVERIFY(session.dirty() && !session.canRedo() && session.lastPlacedArtwork());
        QVERIFY(window.saveAsFile(dir.filePath("redo.pcb")));
        QCOMPARE(bytesOf(dir.filePath("redo.pcb")), expected);
        QVERIFY(window.inspectFile(output));
        const auto doc = session.document();
        QCOMPARE(doc->sourceBytes, expected);
        QVERIFY(!session.dirty() && !session.canUndo() && !session.canRedo() && !session.lastPlacedArtwork());
        QCOMPARE(doc->arcs.size(), arc ? 2 : 1);
        QCOMPARE(doc->fills.size(), arc ? 1 : 2);
        if (arc) {
            const auto& a = doc->arcs.last();
            QCOMPARE(a.center, QPointF(500, 600));
            QVERIFY(a.radius == 65 && a.width == 12 && a.quadrants == 9 && a.layer == 8);
        } else {
            QCOMPARE(doc->fills.last().rectangle, QRectF(500, 600, 125, 40));
            QCOMPARE(doc->fills.last().layer, 7);
        }
        exercise(Qt::Key_F2, false);
        QCOMPARE(bytesOf(input), head + tail);
        QCOMPARE(bytesOf(dir.filePath("input.key")), initial);
    }

    void currentLandProperties_data() {
        QTest::addColumn<bool>("via");
        QTest::newRow("pad") << false;
        QTest::newRow("via") << true;
    }

    void currentLandProperties() {
        QFETCH(bool, via);
        const auto shots = "PT_QA_CURRENT_SHOTS";
        KeyShotFont font;
        font.prepare(shots, QStringLiteral("焊盘过孔外径宽高单侧孔环建议应用参数取消放置隔离自由图元0125"));
        QTemporaryDir dir;
        const auto input = dir.filePath("lands.pcb"), output = dir.filePath("added.pcb");
        const QByteArray head = "PCB FILE 4\r\nFP\n+0100  200\t080 060 2 0 0 1\r\nOLD\nFV\r\n300 200 060 020\n";
        const QByteArray tail = "ENDPCB\r\n\x1a";
        QVERIFY(create(input, head + tail));
        pt::MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.inspectFile(input));
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        const auto& session = window.editSession();
        const auto original = session.document();
        const auto revision = session.revision();
        const auto kind = via ? Qt::Key_V : Qt::Key_P;
        const pt::PrimitiveId id{via ? pt::PrimitiveKind::Via : pt::PrimitiveKind::Pad, 0};
        QVERIFY(canvas->focusPrimitive(id));
        const auto checkMenu = [&](int width, int secondSize) {
            QVERIFY(pt::test::menuDialog(canvas, Qt::Key_C, kind, "boardLandDialog", [&](QDialog* box) {
                QVERIFY(!box->findChild<QLabel*>("landKeyHint"));
                QCOMPARE(box->findChild<QSpinBox*>("landWidth")->value(), width);
                QCOMPARE(box->findChild<QSpinBox*>(via ? "landDrill" : "landHeight")->value(), secondSize);
                box->reject();
            }));
        };
        checkMenu(via ? 50 : 80, via ? 20 : 80);
        const QByteArray start = via ? "<ESC>\r\n<ESC>\r\nc\r\nv" : "<ESC>\r\n<ESC>\r\nc\r\np";
        const QByteArray first = via ? start : start + "\r\nx", second = start + (via ? "\r\nh" : "\r\ny");
        const auto definition = [](const QByteArray& key, const QByteArray& body) -> QByteArray {
            return "<DEF>\r\n" + key + "\r\n<" + key + ">\r\n" + body + "\r\n<ENDDEF>\r\n";
        };
        const auto initial = "KEYMACROFILE\r\n" + definition("F2", start) + definition("F4", second)
            + definition("F7", first + "\r\n4\r\n0\r\n1\r\n<ENTER>");
        const auto recorded = second + (via ? "\r\n4\r\n1" : "\r\n3\r\n9") + "\r\n<ENTER>\r\n" + first
            + (via ? "\r\n5\r\n0" : "\r\n1\r\n2\r\n0") + "\r\n<ENTER>";
        QVERIFY(create(dir.filePath("input.key"), initial));
        QVERIFY(pt::test::menuDialog(canvas, Qt::Key_S, Qt::Key_K, "boardKeyDialog", [&](QDialog* box) {
            keyFile(box, dir, "boardKeyOpen", "input.key");
            auto* list = box->findChild<QListWidget*>("boardKeyList");
            QCOMPARE(list->count(), 3);
            QVERIFY(list->item(2)->text().contains("仅保留"));
            list->setCurrentRow(2);
            QVERIFY(pt::test::withDialog(*box, "keyEditor", [&] { box->findChild<QPushButton*>("boardKeyEdit")->click(); }, [](QDialog* editor) {
                auto* body = editor->findChild<QPlainTextEdit*>("legacyInput");
                auto text = body->toPlainText();
                QVERIFY(text.endsWith("4\n0\n1\n<ENTER>"));
                body->setPlainText(text.replace("4\n0\n1", "0\n0\n9\n0"));
                editor->findChild<QPushButton*>("commitLegacy")->click();
            }));
            QVERIFY(pt::test::withDialog(*box, "keyEditor", [&] { box->findChild<QPushButton*>("boardKeyNew")->click(); }, [&](QDialog* editor) {
                editor->findChild<QLineEdit*>("legacyName")->setText("F8");
                editor->findChild<QLineEdit*>("legacyTrigger")->setText("<F8>");
                auto* body = editor->findChild<QPlainTextEdit*>("legacyInput");
                editor->findChild<QPushButton*>("recordLegacy")->click();
                for (const bool last : {false, true}) {
                    QTest::keyClick(body, Qt::Key_Escape);
                    QTest::keyClick(body, Qt::Key_Escape);
                    QTest::keyClicks(body, last ? (via ? "cv5" : "cpx12") : (via ? "cvh4" : "cpy3"));
                    QTest::keyClick(body, last ? Qt::Key_0 : via ? Qt::Key_1 : Qt::Key_9, Qt::KeypadModifier);
                    QTest::keyClick(body, Qt::Key_Enter, Qt::KeypadModifier);
                }
                QTest::keyClick(body, Qt::Key_End, Qt::ControlModifier);
                QCOMPARE(body->toPlainText(), QString::fromLatin1(recorded).remove('\r'));
                editor->findChild<QPushButton*>("commitLegacy")->click();
            }));
            QCOMPARE(list->count(), 4);
            for (int i = 0; i < 4; ++i) {
                const auto row = list->item(i)->text();
                QVERIFY2(row.contains("可绑定 · 1 步") && row.contains(via ? "过孔默认参数" : "焊盘默认参数")
                         && row.contains(i < 2 ? "定位字段" : "参数须核对"), qPrintable(row));
                QCOMPARE(row.contains("PT Renew 专用"), i == 1 || i == 3 || (i == 2 && !via));
            }
            keyFile(box, dir, "boardKeySave", "saved.key");
            QCOMPARE(bytesOf(dir.filePath("input.key")), initial);
            QCOMPARE(bytesOf(dir.filePath("saved.key")), QByteArray(initial).replace("4\r\n0\r\n1", "0\r\n0\r\n9\r\n0") + definition("F8", recorded));
            keyFile(box, dir, "boardKeyOpen", "saved.key");
            box->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        }));
        QSignalSpy invoked(&window, &pt::MainWindow::commandInvoked);
        const auto settings = [&](Qt::Key key, int width, int secondSize, bool apply) {
            const auto before = session.document();
            const auto rev = session.revision();
            const auto selection = canvas->selection();
            const bool undo = session.canUndo(), redo = session.canRedo(), dirty = session.dirty();
            invoked.clear();
            QVERIFY(pt::test::keyDialog(canvas, key, "boardLandDialog", [&](QDialog* box) {
                auto* w = box->findChild<QSpinBox*>("landWidth");
                auto* h = box->findChild<QSpinBox*>(via ? "landDrill" : "landHeight");
                auto* selected = key == Qt::Key_F4 || key == Qt::Key_F8 ? h : w;
                auto* hint = box->findChild<QLabel*>("landKeyHint");
                auto* ok = box->findChild<QPushButton*>("landConfirm");
                QVERIFY(hint && hint->isVisible() && hint->text().contains(key == Qt::Key_F7 || key == Qt::Key_F8 ? "建议" : "定位"));
                QVERIFY(!box->findChild<QSpinBox*>("landX")->isVisible());
                QVERIFY(box->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->isDefault() && !ok->autoDefault());
                QTRY_VERIFY_WITH_TIMEOUT(selected->hasFocus(), 2000);
                QCOMPARE(w->value(), width);
                QCOMPARE(h->value(), secondSize);
                QCOMPARE(selected->findChild<QLineEdit*>()->selectedText(), QString::number(selected->value()));
                if (!apply) { QTest::keyClick(selected, Qt::Key_Return); return; }
                if (key == Qt::Key_F8) {
                    auto* notice = box->findChild<QLabel*>("landNotice");
                    if (!via) capture(*box, "suggestion", shots);
                    ok->click();
                    QVERIFY(box->isVisible() && notice->text().contains("5 mil"));
                    QCOMPARE(session.revision(), rev);
                    QCOMPARE(h->value(), secondSize);
                    if (via) capture(*box, "ring", shots);
                    h->selectAll();
                    QTest::keyClicks(h, "40");
                    QVERIFY(notice->text().isEmpty());
                }
                QTest::mouseClick(ok, Qt::LeftButton);
            }));
            QCOMPARE(invoked.size(), 1);
            QCOMPARE(invoked.first().first().toString(), via ? "current.via" : "current.pad");
            QCOMPARE(session.revision(), rev);
            QCOMPARE(session.document(), before);
            QVERIFY(session.canUndo() == undo && session.canRedo() == redo && session.dirty() == dirty && canvas->selection() == selection);
        };
        settings(Qt::Key_F2, via ? 50 : 80, via ? 20 : 80, false);
        settings(Qt::Key_F4, via ? 50 : 80, via ? 20 : 80, false);
        settings(Qt::Key_F7, 90, via ? 20 : 80, false);
        settings(Qt::Key_F8, via ? 50 : 120, via ? 41 : 39, false);
        checkMenu(via ? 50 : 80, via ? 20 : 80);
        settings(Qt::Key_F8, via ? 50 : 120, via ? 41 : 39, true);
        checkMenu(via ? 50 : 120, 40);
        QVERIFY(session.document() == original && session.revision() == revision && canvas->selection() == id);
        QVERIFY(!session.dirty() && !session.canUndo() && !session.lastPlacedLand());
        QVERIFY(window.saveAsFile(dir.filePath("settings.pcb")));
        QCOMPARE(bytesOf(dir.filePath("settings.pcb")), head + tail);
        QVERIFY(pt::test::menuDialog(canvas, Qt::Key_P, kind, "boardLandDialog", [&](QDialog* box) {
            QVERIFY(!box->findChild<QLabel*>("landKeyHint"));
            QCOMPARE(box->findChild<QSpinBox*>("landWidth")->value(), via ? 50 : 120);
            QCOMPARE(box->findChild<QSpinBox*>(via ? "landDrill" : "landHeight")->value(), 40);
            auto* x = box->findChild<QSpinBox*>("landX");
            auto* y = box->findChild<QSpinBox*>("landY");
            auto* ok = box->findChild<QPushButton*>("landConfirm");
            x->setValue(300); y->setValue(200);
            ok->click();
            QVERIFY(box->isVisible() && !box->findChild<QLabel*>("landNotice")->text().isEmpty());
            QCOMPARE(session.revision(), revision);
            x->setValue(600); y->setValue(300);
            capture(*box, "placement", shots);
            ok->click();
        }));
        const auto expected = head + (via ? "FV\r\n600 300 50 40\r\n" : "FP\r\n600 300 120 40 1 30 0 13\r\nP\r\n") + tail;
        QCOMPARE(session.revision(), revision + 1);
        QVERIFY(session.dirty() && session.canUndo() && session.lastPlacedLand());
        settings(Qt::Key_F7, 90, 40, true);
        QCOMPARE(session.lastPlacedLand()->pad.width, via ? 50 : 120);
        QVERIFY(window.saveAsFile(output));
        QCOMPARE(bytesOf(output), expected);
        action(window, "edit.undo")->trigger();
        QVERIFY(!session.canUndo() && session.canRedo() && session.dirty());
        settings(Qt::Key_F8, via ? 50 : 120, via ? 41 : 39, false);
        settings(Qt::Key_F7, 90, 40, true);
        QVERIFY(window.saveAsFile(dir.filePath("undo.pcb")));
        QCOMPARE(bytesOf(dir.filePath("undo.pcb")), head + tail);
        action(window, "edit.redo")->trigger();
        QVERIFY(session.dirty() && !session.canRedo());
        QVERIFY(window.saveAsFile(dir.filePath("redo.pcb")));
        QCOMPARE(bytesOf(dir.filePath("redo.pcb")), expected);
        QVERIFY(window.inspectFile(output));
        QCOMPARE(session.document()->sourceBytes, expected);
        QCOMPARE(session.document()->pads.size(), via ? 1 : 2);
        QCOMPARE(session.document()->vias.size(), via ? 2 : 1);
        QVERIFY(!session.dirty() && !session.canUndo() && !session.canRedo());
        checkMenu(90, 40);
        QCOMPARE(bytesOf(input), head + tail);
    }

    void widthKeyProperties() {
        const auto shots = "PT_QA_WIDTH_SHOTS";
        KeyShotFont font;
        font.prepare(shots, QStringLiteral("走线宽度层端点建议定位默认值间距不足取消检查提交副本0128"));
        QTemporaryDir dir;
        const auto input = dir.filePath("tracks.pcb"), output = dir.filePath("edited.pcb");
        const QByteArray source = "PCB FILE 4\r\nFT\n+0100  200\t0900 200 0012 03 +01\r\nFT\r\n100 260 900 260 12 6 00\n"
                                  "FT\r\n900 600 100 +0600\t018 1\nENDPCB\r\n\x1a";
        QVERIFY(create(input, source));
        pt::MainWindow window;
        window.resize(1260, 800);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.inspectFile(input));
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        const auto& session = window.editSession();
        const auto revision = session.revision();
        const auto pick = [&](int index) {
            QVERIFY(pt::test::focusCanvas(canvas));
            QTest::mouseClick(canvas, Qt::LeftButton, {}, canvas->boardToScreen({500, index == 0 ? 200.0 : 600.0}).toPoint());
            const pt::PrimitiveId id{pt::PrimitiveKind::Track, index};
            QVERIFY(canvas->selection() == id && action(window, "edit.width")->isEnabled());
        };
        pick(0);
        QVERIFY(pt::test::menuDialog(canvas, Qt::Key_E, Qt::Key_W, "freeWidthDialog", [](QDialog* box) {
            QVERIFY(!box->findChild<QLabel*>("freeWidthKeyHint"));
            QCOMPARE(box->findChild<QSpinBox*>("freeWidthValue")->value(), 12);
            box->reject();
        }));
        const auto definition = [](const QByteArray& key, const QByteArray& value) -> QByteArray {
            return "<DEF>\r\n" + key + "\r\n<" + key + ">\r\n<ESC>\r\n<ESC>\r\ne\r\nt\r\n<ENTER>\r\nw\r\n" + value + "<ENDDEF>\r\n";
        };
        const auto initial = "KEYMACROFILE\r\n" + definition("F2", {}) + definition("F4", "1\r\n<ENTER>\r\n")
            + definition("F7", "2\r\n0\r\n1\r\n<ENTER>\r\n");
        QVERIFY(create(dir.filePath("source.key"), initial));
        QVERIFY(pt::test::menuDialog(canvas, Qt::Key_S, Qt::Key_K, "boardKeyDialog", [&](QDialog* box) {
            keyFile(box, dir, "boardKeyOpen", "source.key");
            auto* list = box->findChild<QListWidget*>("boardKeyList");
            QCOMPARE(list->count(), 3);
            QVERIFY(list->item(2)->text().contains("仅保留"));
            list->setCurrentRow(2);
            QVERIFY(pt::test::withDialog(*box, "keyEditor", [&] { box->findChild<QPushButton*>("boardKeyEdit")->click(); }, [](QDialog* editor) {
                auto* body = editor->findChild<QPlainTextEdit*>("legacyInput");
                auto text = body->toPlainText();
                QVERIFY(text.endsWith("2\n0\n1\n<ENTER>"));
                body->setPlainText(text.replace("2\n0\n1", "2\n0\n0"));
                editor->findChild<QPushButton*>("commitLegacy")->click();
            }));
            QVERIFY(pt::test::withDialog(*box, "keyEditor", [&] { box->findChild<QPushButton*>("boardKeyNew")->click(); }, [](QDialog* editor) {
                editor->findChild<QLineEdit*>("legacyName")->setText("F8");
                editor->findChild<QLineEdit*>("legacyTrigger")->setText("<F8>");
                auto* body = editor->findChild<QPlainTextEdit*>("legacyInput");
                editor->findChild<QPushButton*>("recordLegacy")->click();
                QTest::keyClick(body, Qt::Key_Escape);
                QTest::keyClick(body, Qt::Key_Escape);
                QTest::keyClicks(body, "et");
                QTest::keyClick(body, Qt::Key_Enter, Qt::KeypadModifier);
                QTest::keyClicks(body, "w0004");
                QTest::keyClick(body, Qt::Key_5, Qt::KeypadModifier);
                QTest::keyClick(body, Qt::Key_Return, Qt::KeypadModifier);
                QTest::keyClick(body, Qt::Key_End, Qt::ControlModifier);
                QCOMPARE(body->toPlainText(), "<ESC>\n<ESC>\ne\nt\n<ENTER>\nw\n0\n0\n0\n4\n5\n<ENTER>");
                editor->findChild<QPushButton*>("commitLegacy")->click();
            }));
            QCOMPARE(list->count(), 4);
            for (int i = 0; i < list->count(); ++i) {
                const auto row = list->item(i)->text();
                QVERIFY(row.contains("可绑定") && row.contains("隔离自由走线宽度") && row.contains(i ? "参数须核对" : "定位字段"));
            }
            keyFile(box, dir, "boardKeySave", "saved.key");
            QCOMPARE(bytesOf(dir.filePath("source.key")), initial);
            QCOMPARE(bytesOf(dir.filePath("saved.key")), QByteArray(initial).replace("2\r\n0\r\n1", "2\r\n0\r\n0")
                + definition("F8", "0\r\n0\r\n0\r\n4\r\n5\r\n<ENTER>\r\n"));
            box->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        }));
        const auto defaults = [&](bool set) {
            QVERIFY(pt::test::menuDialog(canvas, Qt::Key_C, Qt::Key_T, "boardTrackDialog", [&](QDialog* box) {
                auto* width = box->findChild<QSpinBox*>("boardTrackWidth");
                QCOMPARE(width->value(), set ? 12 : 37);
                if (set) {
                    width->setValue(37);
                    box->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
                } else box->reject();
            }));
        };
        defaults(true);
        QSignalSpy commands(&window, &pt::MainWindow::commandInvoked);
        const auto width = [&](Qt::Key key, int expected, bool apply) {
            commands.clear();
            const auto before = session.revision();
            QVERIFY(pt::test::keyDialog(canvas, key, "freeWidthDialog", [&](QDialog* box) {
                auto* spin = box->findChild<QSpinBox*>("freeWidthValue");
                auto* hint = box->findChild<QLabel*>("freeWidthKeyHint");
                auto* buttons = box->findChild<QDialogButtonBox*>();
                auto* ok = buttons->button(QDialogButtonBox::Ok);
                QVERIFY(buttons->button(QDialogButtonBox::Cancel)->isDefault() && !ok->autoDefault());
                QVERIFY(hint && hint->isVisible() && hint->text().contains(key == Qt::Key_F2 ? "定位" : "建议"));
                QVERIFY(QTest::qWaitForWindowActive(box));
                QVERIFY(spin && spin->isEnabled());
                QTRY_VERIFY_WITH_TIMEOUT(box->focusWidget() == spin && spin->hasFocus(), 2000);
                QCOMPARE(spin->findChild<QLineEdit*>()->selectedText(), QString::number(expected));
                QCOMPARE(spin->value(), expected);
                QCOMPARE(session.revision(), before);
                if (key == Qt::Key_F2) capture(*box, "ft-focus", shots);
                if (key == Qt::Key_F8) capture(*box, "ft-suggestion", shots);
                if (!apply) { QTest::keyClick(spin, Qt::Key_Return); return; }
                if (key == Qt::Key_F7 && session.document()->tracks.first().width == 12) {
                    auto* notice = box->findChild<QLabel*>("freeWidthNotice");
                    QTest::keyClicks(spin, "89");
                    ok->click(); // 跨层净距 9.5 mil，不能截断为合法尺寸或产生历史。
                    QVERIFY(box->isVisible() && notice->text().contains("目标") && notice->text().contains("10 mil"));
                    QCOMPARE(session.revision(), before);
                    QCOMPARE(spin->value(), 89);
                    capture(*box, "ft-rejected", shots);
                    spin->selectAll();
                    QTest::keyClicks(spin, "88");
                    QVERIFY(notice->text().isEmpty());
                }
                QTest::mouseClick(ok, Qt::LeftButton);
            }));
            QCOMPARE(commands.size(), 1);
            QCOMPARE(commands.first().first().toString(), "edit.width");
            QCOMPARE(session.revision(), before + (apply ? 1 : 0));
        };
        pick(0);
        width(Qt::Key_F2, 12, false);
        width(Qt::Key_F8, 45, false);
        QVERIFY(!session.dirty() && !session.canUndo());
        QVERIFY(window.saveAsFile(dir.filePath("cancel.pcb")));
        QCOMPARE(bytesOf(dir.filePath("cancel.pcb")), source);
        pick(0);
        width(Qt::Key_F7, 200, true);
        auto first = source;
        first.replace("0012", "88");
        QCOMPARE(session.document()->tracks.first().width, 88);
        pick(2);
        width(Qt::Key_F4, 1, true);
        QCOMPARE(session.document()->tracks.last().width, 1);
        pick(2);
        width(Qt::Key_F7, 200, true);
        auto expected = first;
        expected.replace("018 1", "200 1");
        QCOMPARE(session.revision(), revision + 3);
        QVERIFY(window.saveAsFile(output));
        QCOMPARE(bytesOf(output), expected);
        for (int i = 0; i < 3; ++i) action(window, "edit.undo")->trigger();
        QVERIFY(!session.canUndo() && session.canRedo() && session.dirty());
        QVERIFY(window.saveAsFile(dir.filePath("undo.pcb")));
        QCOMPARE(bytesOf(dir.filePath("undo.pcb")), source);
        for (int i = 0; i < 3; ++i) action(window, "edit.redo")->trigger();
        QVERIFY(!session.canRedo() && session.dirty());
        QVERIFY(window.saveAsFile(dir.filePath("redo.pcb")));
        QCOMPARE(bytesOf(dir.filePath("redo.pcb")), expected);
        QCOMPARE(bytesOf(input), source);
        QVERIFY(window.inspectFile(output));
        QCOMPARE(session.document()->sourceBytes, expected);
        QVERIFY(!session.dirty() && !session.canUndo() && !session.canRedo());
        QCOMPARE(session.document()->tracks.first().width, 88);
        QCOMPARE(session.document()->tracks.last().width, 200);
        defaults(false);
        pick(0);
        capture(window, "ft-reopened", shots);
    }

    void landKeyProperties_data() {
        QTest::addColumn<bool>("via");
        QTest::newRow("pad") << false;
        QTest::newRow("via") << true;
    }

    void landKeyProperties() {
        QFETCH(bool, via);
        const auto shots = "PT_QA_LAND_SHOTS";
        KeyShotFont font;
        font.prepare(shots, QStringLiteral("焊盘过孔尺寸外径建议核对撤销取消检查提交副本090"));
        QTemporaryDir dir;
        const auto input = dir.filePath("input.pcb"), output = dir.filePath("edited.pcb");
        const QByteArray sample = via ? "PCB FILE 4\r\nFV\n+0300  200\t080 030\r\nFV\r\n450 200 80 30\nENDPCB\r\n\x1a"
            : "PCB FILE 4\r\nFP\n+0300  200\t080 060 2 0 0 1\r\nRECT\nFP\r\n450 200 080 080 1 030 01 13\nROUND\r\nENDPCB\r\n\x1a";
        QVERIFY(create(input, sample));
        pt::MainWindow window;
        window.resize(1260, 800);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.inspectFile(input));
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        const auto& session = window.editSession();
        const auto revision = session.revision();
        const auto pick = [&](int index) {
            const pt::PrimitiveId id{via ? pt::PrimitiveKind::Via : pt::PrimitiveKind::Pad, index};
            QVERIFY(pt::test::focusCanvas(canvas));
            QTest::mouseClick(canvas, Qt::LeftButton, {}, canvas->boardToScreen({300.0 + 150 * index, 200}).toPoint());
            QVERIFY(canvas->selection() == id);
        };
        pick(0);
        const auto name = via ? "freeViaDialog" : "freePadDialog";
        QVERIFY(pt::test::menuDialog(canvas, Qt::Key_E, via ? Qt::Key_V : Qt::Key_P, name, [](QDialog* box) {
            QVERIFY(!box->findChild<QLabel*>("freePadKeyHint"));
            QCOMPARE(box->findChild<QSpinBox*>("freePadWidth")->value(), 80);
            box->reject();
        }));

        // 真实载入、修改原定义、录制新定义和另存，字节按原式每键一行独立构造。
        const QByteArray prefix = via ? "<ESC>\r\n<ESC>\r\ne\r\nv\r\n<ENTER>\r\n" : "<ESC>\r\n<ESC>\r\ne\r\np\r\n<ENTER>\r\n";
        const QByteArray first = via ? "s" : "x", second = via ? "h" : "y";
        const auto definition = [&](const QByteArray& trigger, const QByteArray& body) {
            return "<DEF>\r\n" + trigger + "\r\n<" + trigger + ">\r\n" + prefix + body + "\r\n<ENDDEF>\r\n";
        };
        const auto initial = "KEYMACROFILE\r\n" + definition("F2", first) + definition("F4", second)
            + definition("F7", first + "\r\n4\r\n0\r\n1\r\n<ENTER>");
        QVERIFY(create(dir.filePath("source.key"), initial));
        QVERIFY(pt::test::menuDialog(canvas, Qt::Key_S, Qt::Key_K, "boardKeyDialog", [&](QDialog* box) {
            const auto click = [&](const char* id) { box->findChild<QPushButton*>(id)->click(); };
            keyFile(box, dir, "boardKeyOpen", "source.key");
            auto* list = box->findChild<QListWidget*>("boardKeyList");
            QCOMPARE(list->count(), 3);
            QVERIFY(list->item(2)->text().contains("仅保留"));
            list->setCurrentRow(2);
            const auto digits = via ? "1\n0\n0" : "1\n2\n0";
            QVERIFY(pt::test::withDialog(*box, "keyEditor", [&] { click("boardKeyEdit"); }, [&](QDialog* editor) {
                auto* body = editor->findChild<QPlainTextEdit*>("legacyInput");
                auto text = body->toPlainText();
                QVERIFY(text.endsWith("4\n0\n1\n<ENTER>"));
                body->setPlainText(text.replace("4\n0\n1", digits));
                editor->findChild<QPushButton*>("commitLegacy")->click();
            }));
            QVERIFY(pt::test::withDialog(*box, "keyEditor", [&] { click("boardKeyNew"); }, [&](QDialog* editor) {
                editor->findChild<QLineEdit*>("legacyName")->setText("F8");
                editor->findChild<QLineEdit*>("legacyTrigger")->setText("<F8>");
                auto* body = editor->findChild<QPlainTextEdit*>("legacyInput");
                editor->findChild<QPushButton*>("recordLegacy")->click();
                QTest::keyClick(body, Qt::Key_Escape);
                QTest::keyClick(body, Qt::Key_Escape);
                QTest::keyClicks(body, via ? "ev" : "ep");
                QTest::keyClick(body, Qt::Key_Enter, Qt::KeypadModifier);
                QTest::keyClicks(body, via ? "h9" : "y9");
                QTest::keyClick(body, via ? Qt::Key_1 : Qt::Key_0, Qt::KeypadModifier);
                QTest::keyClick(body, via ? Qt::Key_Return : Qt::Key_Enter, Qt::KeypadModifier);
                QTest::keyClick(body, Qt::Key_End, Qt::ControlModifier);
                QCOMPARE(body->toPlainText(), via ? "<ESC>\n<ESC>\ne\nv\n<ENTER>\nh\n9\n1\n<ENTER>"
                                                   : "<ESC>\n<ESC>\ne\np\n<ENTER>\ny\n9\n0\n<ENTER>");
                editor->findChild<QPushButton*>("commitLegacy")->click();
            }));
            QCOMPARE(list->count(), 4);
            for (int row = 0; row < 4; ++row) {
                QVERIFY(list->item(row)->text().contains("可绑定"));
                QVERIFY(list->item(row)->text().contains(row < 2 ? "定位字段" : "参数须核对"));
            }
            keyFile(box, dir, "boardKeySave", "saved.key");
            const auto expected = QByteArray(initial).replace("4\r\n0\r\n1", via ? "1\r\n0\r\n0" : "1\r\n2\r\n0")
                + definition("F8", via ? "h\r\n9\r\n1\r\n<ENTER>" : "y\r\n9\r\n0\r\n<ENTER>");
            QCOMPARE(bytesOf(dir.filePath("saved.key")), expected);
            QCOMPARE(bytesOf(dir.filePath("source.key")), initial);
            box->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        }));
        QSignalSpy invoked(&window, &pt::MainWindow::commandInvoked);
        const auto key = [&](Qt::Key trigger, int w, int h, const QString& shot, bool commit, bool round = false) {
            const bool secondAxis = trigger == Qt::Key_F4 || trigger == Qt::Key_F8;
            const bool suggestion = trigger == Qt::Key_F7 || trigger == Qt::Key_F8;
            const auto before = session.revision();
            invoked.clear();
            QVERIFY(pt::test::keyDialog(canvas, trigger, name, [&](QDialog* dialog) {
                auto* width = dialog->findChild<QSpinBox*>("freePadWidth");
                auto* height = dialog->findChild<QSpinBox*>("freePadHeight");
                auto* selected = secondAxis ? height : width;
                auto* hint = dialog->findChild<QLabel*>("freePadKeyHint");
                auto* ok = dialog->findChild<QPushButton*>("freePadApply");
                QVERIFY(hint && hint->isVisible() && hint->text().contains(suggestion ? "建议" : "定位"));
                QVERIFY(dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->isDefault());
                QVERIFY(!ok->autoDefault() && selected->isEnabled() && dialog->focusWidget() == selected);
                QVERIFY(selected->findChild<QLineEdit*>()->hasSelectedText());
                QCOMPARE(width->value(), w);
                QCOMPARE(height->value(), h);
                QCOMPARE(dialog->findChild<QSpinBox*>("freePadX")->value(), round ? 450 : 300);
                QCOMPARE(dialog->findChild<QSpinBox*>("freePadY")->value(), 200);
                QCOMPARE(session.revision(), before);
                if (via && trigger == Qt::Key_F8) {
                    ok->click();
                    QVERIFY(dialog->isVisible() && dialog->findChild<QLabel*>("freePadNotice")->text().contains("5 mil"));
                    QCOMPARE(height->value(), 91);
                    QCOMPARE(session.revision(), before);
                    capture(*dialog, "ring-rejected", shots);
                    QTest::keyClicks(height, "90");
                    QCOMPARE(height->value(), 90);
                }
                if (round) {
                    QVERIFY(!width->isEnabled());
                    QTest::keyClicks(height, "96");
                    QCOMPARE(width->value(), 96);
                    QCOMPARE(height->value(), 96);
                }
                if (!shot.isEmpty()) capture(*dialog, shot, shots);
                if (commit) QTest::mouseClick(ok, Qt::LeftButton);
                else QTest::keyClick(selected, Qt::Key_Return);
            }));
            QCOMPARE(invoked.count(), 1);
            QCOMPARE(invoked.first().first().toString(), via ? "edit.via" : "edit.pad");
            QCOMPARE(session.revision(), before + (commit ? 1 : 0));
        };
        key(Qt::Key_F2, 80, via ? 30 : 60, "first-focus", false);
        key(Qt::Key_F4, 80, via ? 30 : 60, "second-focus", false);
        key(Qt::Key_F7, via ? 100 : 120, via ? 30 : 60, {}, false);
        QVERIFY(!session.dirty() && !session.canUndo());
        QVERIFY(window.saveAsFile(dir.filePath("cancel.pcb")));
        QCOMPARE(bytesOf(dir.filePath("cancel.pcb")), sample);
        pick(0);
        key(Qt::Key_F7, via ? 100 : 120, via ? 30 : 60, "first-apply", true);
        auto firstEdit = sample;
        firstEdit.replace(via ? "080 030" : "080 060", via ? "100 030" : "120 060");
        pick(0);
        key(Qt::Key_F8, via ? 100 : 120, via ? 91 : 90, "second-apply", true);
        auto expected = firstEdit;
        expected.replace(via ? "100 030" : "120 060", via ? "100 90" : "120 90");
        if (!via) {
            pick(1);
            key(Qt::Key_F8, 90, 90, "round-linked", true, true);
            firstEdit = expected;
            expected.replace("080 080", "96 96");
        }
        QCOMPARE(session.revision(), revision + (via ? 2 : 3));
        QVERIFY(window.saveAsFile(output));
        QCOMPARE(bytesOf(output), expected);
        action(window, "edit.undo")->trigger();
        QVERIFY(session.dirty() && session.canRedo());
        QVERIFY(window.saveAsFile(dir.filePath("undo.pcb")));
        QCOMPARE(bytesOf(dir.filePath("undo.pcb")), firstEdit);
        action(window, "edit.redo")->trigger();
        QVERIFY(session.dirty() && !session.canRedo());
        QVERIFY(window.saveAsFile(dir.filePath("redo.pcb")));
        QCOMPARE(bytesOf(dir.filePath("redo.pcb")), expected);
        QCOMPARE(bytesOf(input), sample);
        QVERIFY(window.inspectFile(output));
        QCOMPARE(session.document()->sourceBytes, expected);
        QVERIFY(!session.canUndo() && !session.canRedo() && !session.dirty());
        pick(via ? 0 : 1);
        if (via) {
            QCOMPARE(session.document()->vias.first().diameter, 100);
            QCOMPARE(session.document()->vias.first().drill, 90);
        } else {
            QCOMPARE(session.document()->pads.first().width, 120);
            QCOMPARE(session.document()->pads.first().height, 90);
            QCOMPARE(session.document()->pads.last().width, 96);
            QCOMPARE(session.document()->pads.last().height, 96);
        }
        capture(window, "reopened", shots);
    }

    void pendingReadRejectsArtworkDialog_data() {
        QTest::addColumn<bool>("repeat");
        QTest::addColumn<bool>("replace");
        QTest::newRow("repeat-replace") << true << true;
        QTest::newRow("repeat-failed") << true << false;
        QTest::newRow("jump-replace") << false << true;
        QTest::newRow("jump-failed") << false << false;
    }

    void pendingReadRejectsArtworkDialog() {
        if (!pt::trackPlacementUserEntryAvailable()) return;
        QFETCH(bool, repeat);
        QFETCH(bool, replace);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto input = dir.filePath("A.PCB"), saved = dir.filePath("saved.pcb");
        const auto next = dir.filePath("B.PCB"), blocked = dir.filePath("blocked.pcb");
        QVERIFY(create(input, board));
        pt::MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.inspectFile(input));
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        auto* place = action(window, "place.string");
        QVERIFY(canvas && place && place->isEnabled());
        QVERIFY(pt::test::withDialog(window, "silkDialog", [&] { place->trigger(); }, [](QDialog* box) {
            auto* value = box->findChild<QLineEdit*>("silkValue");
            auto* x = box->findChild<QSpinBox*>("silkX");
            auto* ok = box->findChild<QPushButton*>("silkApply");
            QVERIFY(value && x && ok);
            value->setText("Probe");
            x->setValue(1200);
            ok->click();
        }));
        QVERIFY(window.saveAsFile(saved));
        const auto checkpoint = bytesOf(saved);
        QVERIFY(checkpoint.contains("Probe") && create(next, checkpoint));
        const auto& session = window.editSession();
        const auto working = session.document();
        const auto revision = session.revision();
        QVERIFY(!session.dirty() && session.canUndo() && session.lastPlacedArtwork());
        canvas->centerOn({0, 0});
        const auto center = canvas->screenToBoard(canvas->rect().center());
        QSignalSpy loads(&window, &pt::MainWindow::boardLoadFinished);
        ReadGate gate;
        auto* menu = window.findChild<QMenu*>(repeat ? "menu.R" : "menu.J");
        QVERIFY(pt::test::openMenu(canvas, menu, repeat ? Qt::Key_R : Qt::Key_J));
        const auto trigger = [&] { QTest::keyClick(menu, repeat ? Qt::Key_R : Qt::Key_S); };
        const auto prepareRead = [&](QDialog* box) {
            if (repeat) {
                auto* count = box->findChild<QSpinBox*>("repeatCount");
                auto* dx = box->findChild<QSpinBox*>("repeatX");
                QVERIFY(count && dx);
                count->setValue(3);
                dx->setValue(200);
            } else {
                auto* query = box->findChild<QLineEdit*>("jumpStringSearch");
                auto* body = box->findChild<QLineEdit*>("jumpStringBody");
                QVERIFY(query && body);
                query->setText("probe");
                QCOMPARE(body->text(), "Probe");
            }
            auto* buttons = box->findChild<QDialogButtonBox*>();
            QVERIFY(buttons && buttons->button(QDialogButtonBox::Ok)->isEnabled());
            QSignalSpy rejected(box, &QDialog::rejected);
            QSignalSpy accepted(box, &QDialog::accepted);
            QSignalSpy finished(box, &QDialog::finished);
            // B 与保存点逐字节相同。先阻塞线程池，证明关闭旧框发生在读取开始而非替换完成时。
            QVERIFY(gate.enter());
            window.requestOpenFile(replace ? next : dir.filePath("missing.pcb"));
            QVERIFY(!box->isVisible() && accepted.isEmpty());
            QCOMPARE(rejected.count(), 1);
            QCOMPARE(finished.count(), 1);
            QCOMPARE(finished.first().first().toInt(), int(QDialog::Rejected));
            QVERIFY(!action(window, "file.open")->isEnabled());
        };
        QVERIFY(pt::test::withDialog(window, repeat ? "repeatArtworkDialog" : "jumpStringDialog", trigger, prepareRead));
        QVERIFY(loads.isEmpty() && !window.saveAsFile(blocked) && !QFile::exists(blocked));
        QCOMPARE(session.document(), working);
        QCOMPARE(session.revision(), revision);
        QCOMPARE(canvas->screenToBoard(canvas->rect().center()), center);
        gate.release();
        QTRY_COMPARE(loads.count(), 1);
        QTRY_VERIFY(window.findChildren<QFutureWatcherBase*>().isEmpty());
        QCOMPARE(loads.first().first().toBool(), replace);
        QVERIFY(action(window, "file.open")->isEnabled() && !session.dirty() && !session.canRedo());
        QCOMPARE(session.document()->texts.size(), 1);
        QCOMPARE(session.document()->texts.first().position, QPointF(1200, 0));
        QCOMPARE(session.canUndo(), !replace);
        QCOMPARE(action(window, "edit.repeat")->isEnabled(), !replace);
        if (replace) {
            QVERIFY(session.document() != working && !session.lastPlacedArtwork());
            QCOMPARE(session.original()->filePath, next);
            QCOMPARE(session.document()->sourceBytes, checkpoint);
        } else {
            QCOMPARE(session.document(), working);
            QCOMPARE(session.revision(), revision);
            QCOMPARE(canvas->screenToBoard(canvas->rect().center()), center);
            action(window, "edit.undo")->trigger();
            QVERIFY(session.document()->texts.isEmpty() && session.dirty());
            action(window, "edit.redo")->trigger();
            QVERIFY(!session.dirty() && session.lastPlacedArtwork());
        }
        QCOMPARE(bytesOf(input), board);
        QCOMPARE(bytesOf(saved), checkpoint);
        QCOMPARE(bytesOf(next), checkpoint);
        QVERIFY(window.close());
    }

    void staleDiscardPreservesCheckpoint_data() {
        QTest::addColumn<QString>("operation");
        for (const auto* name : {"inspect", "revision", "successor", "checkpoint", "teardown"})
            QTest::newRow(name) << QString::fromLatin1(name);
    }

    void staleDiscardPreservesCheckpoint() {
        QFETCH(QString, operation);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString a = dir.filePath("A.PCB"), b = dir.filePath("B.PCB"), c = dir.filePath("C.PCB");
        const QString saved = dir.filePath("SAVED.PCB"), net = dir.filePath("B.NET");
        const QString newer = dir.filePath("NEWER.PCB");
        QVERIFY(create(a, board)); QVERIFY(create(b, other)); QVERIFY(create(c, board));
        QVERIFY(create(net, "[\nU1\nDIP\nValue\n\n\n\n]\n(\nGND\nU1-1\nU1-2\n)\n"));
        pt::MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.inspectFile(a));
        const auto& session = window.editSession();
        const auto source = session.original();
        QVERIFY(move(window, {1, 0}));
        QVERIFY(window.saveAsFile(saved));
        const auto checkpoint = bytesOf(saved);
        QVERIFY(checkpoint.contains("601 100 901 100 12 6 42"));
        QVERIFY(move(window, {20, 15}));
        QVERIFY(move(window, {7, 0}));
        action(window, "edit.undo")->trigger();
        QVERIFY(session.dirty() && session.canUndo() && session.canRedo());
        auto current = session.document();
        auto revision = session.revision();
        auto* browser = window.findChild<pt::NetlistBrowser*>();
        QVERIFY(browser);
        QSignalSpy boards(&window, &pt::MainWindow::boardLoadFinished);
        QSignalSpy nets(browser, &pt::NetlistBrowser::netlistLoaded);
        ReadGate gate;
        bool handled = false, choseDiscard = false, teardownEdited = false;
        QTimer timer;
        connect(&timer, &QTimer::timeout, &window, [&] {
            auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (!box) return;
            auto reject = qScopeGuard([box] { if (box->isVisible()) box->reject(); });
            QVERIFY(!handled);
            handled = true;
            QCOMPARE(box->parentWidget(), &window);
            QCOMPARE(box->objectName(), QStringLiteral("discardChangesDialog"));
            QVERIFY(box->defaultButton());
            QCOMPARE(box->buttonRole(box->defaultButton()), QMessageBox::RejectRole);
            capture(*box, "discard");
            if (operation == "inspect") {
                // 成功解析 C，但不允许在 B 的放弃框内递归确认或换板。
                QVERIFY(!window.inspectFile(c));
            } else if (operation == "revision") {
                // 几何和历史位置回到原值，确认依据的修订却已经失效。
                action(window, "edit.undo")->trigger();
                QVERIFY(!session.dirty());
                action(window, "edit.redo")->trigger();
                QVERIFY(session.revision() > revision);
                current = session.document();
                revision = session.revision();
            } else if (operation == "teardown") {
                // 点击后、确认框析构时仍可能发生同步通知，不能丢弃此时才加入的编辑。
                connect(box, &QObject::destroyed, &window, [&] {
                    action(window, "edit.undo")->trigger();
                    action(window, "edit.redo")->trigger();
                    QVERIFY(session.revision() > revision);
                    current = session.document();
                    revision = session.revision();
                    teardownEdited = true;
                });
            } else if (operation == "checkpoint") {
                QVERIFY(window.saveAsFile(newer));
                QVERIFY(!session.dirty());
            } else {
                window.requestOpenFile(dir.filePath("MISSING.PCB"));
                QVERIFY(!action(window, "file.open")->isEnabled());
            }
            QCOMPARE(QApplication::activeModalWidget(), box);
            QCOMPARE(window.findChildren<QMessageBox*>().size(), 1);
            QCOMPARE(session.document(), current);
            QCOMPARE(session.revision(), revision);
            for (auto* button : box->buttons()) {
                if (box->buttonRole(button) != QMessageBox::DestructiveRole) continue;
                button->click();
                choseDiscard = box->clickedButton() == button;
                return;
            }
            QFAIL("未找到放弃按钮");
        });
        window.requestOpenFileWithNetlist(b, net);
        auto* watcher = window.findChild<QFutureWatcherBase*>(QString(), Qt::FindDirectChildrenOnly);
        QVERIFY(watcher);
        QSignalSpy destroyed(watcher, &QObject::destroyed);
        // B 已排入单线程池；后继读取只能在闸门之后开始。
        if (operation == "successor") QVERIFY(gate.enter());
        boundModal(timer, window);
        QTRY_COMPARE(destroyed.size(), 1);
        timer.stop();
        QVERIFY(handled && choseDiscard);
        QCOMPARE(teardownEdited, operation == "teardown");
        if (operation == "successor") {
            QCOMPARE(boards.size(), 0);
            QVERIFY(!action(window, "file.open")->isEnabled());
            QVERIFY(!action(window, "file.save")->isEnabled());
            QVERIFY(!action(window, "file.save_as")->isEnabled());
            QVERIFY(window.statusBar()->currentMessage().contains(QStringLiteral("正在后台读取")));
            const QString blocked = dir.filePath("BLOCKED.PCB");
            QVERIFY(!window.saveAsFile(blocked));
            QVERIFY(!QFile::exists(blocked));
            capture(window, "pending");
        }
        gate.release();
        QTRY_VERIFY(window.findChildren<QFutureWatcherBase*>().isEmpty());
        QCOMPARE(boards.size(), operation == "inspect" ? 0 : 1);
        if (!boards.isEmpty()) QVERIFY(!boards.first().first().toBool());
        QCOMPARE(nets.size(), 0); QVERIFY(!browser->netlist());
        QVERIFY(action(window, "file.open")->isEnabled() && action(window, "file.save_as")->isEnabled());
        QCOMPARE(session.original(), source); QCOMPARE(session.document(), current); QCOMPARE(session.revision(), revision);
        const bool savedAgain = operation == "checkpoint";
        QCOMPARE(session.dirty(), !savedAgain);
        QCOMPARE(action(window, "file.save")->isEnabled(), !savedAgain);
        QVERIFY(session.canUndo() && session.canRedo());
        QCOMPARE(current->tracks.at(1).start, QPointF(621, 115));
        QCOMPARE(current->tracks.at(1).end, QPointF(921, 115));
        auto* info = window.findChild<QPlainTextEdit*>("fileInfoText");
        QVERIFY(info && info->toPlainText().contains(savedAgain ? newer : saved));
        if (savedAgain) QVERIFY(bytesOf(newer).contains("621 115 921 115 12 6 42"));
        capture(window, "retained");
        action(window, "edit.redo")->trigger();
        QCOMPARE(session.document()->tracks.at(1).start, QPointF(628, 115));
        action(window, "edit.undo")->trigger();
        QCOMPARE(session.dirty(), !savedAgain);
        if (!savedAgain) action(window, "edit.undo")->trigger();
        QVERIFY(!session.dirty() && session.canUndo() && session.canRedo());
        QCOMPARE(session.document()->tracks.at(1).start, savedAgain ? QPointF(621, 115) : QPointF(601, 100));
        QCOMPARE(bytesOf(a), board); QCOMPARE(bytesOf(b), other); QCOMPARE(bytesOf(c), board);
        QCOMPARE(bytesOf(saved), checkpoint);
        QVERIFY(window.close());
    }

    void actionSignalCannotResurrectAnOlderRequest_data() {
        QTest::addColumn<QString>("trigger");
        for (const auto* name : {"finish-open", "finish-save", "inspect", "close", "begin"})
            QTest::newRow(name) << QString::fromLatin1(name);
    }

    void actionSignalCannotResurrectAnOlderRequest() {
        QFETCH(QString, trigger);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString a = dir.filePath("A.PCB"), b = dir.filePath("B.PCB"), c = dir.filePath("C.PCB");
        QVERIFY(create(a, board)); QVERIFY(create(b, other)); QVERIFY(create(c, board));
        pt::MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.inspectFile(a));
        const auto& session = window.editSession();
        const auto previous = session.document();
        QSignalSpy boards(&window, &pt::MainWindow::boardLoadFinished);
        auto* open = action(window, "file.open");
        auto* save = action(window, "file.save_as");
        const bool begin = trigger == "begin";
        const bool finish = trigger.startsWith("finish-");
        ReadGate gate;
        if (!finish) QVERIFY(gate.enter());
        bool nested = false;
        auto* sender = (begin || trigger == "finish-save") ? save : open;
        // enabledChanged 是同步信号。只在指定边沿发起一次后继请求。
        const auto connection = connect(sender, &QAction::enabledChanged, &window, [&](bool enabled) {
            if (nested || enabled == begin) return;
            nested = true;
            if (finish) window.requestOpenFile(c);
            else QVERIFY(window.inspectFile(c));
        });
        const auto disconnectOnExit = qScopeGuard([connection] { QObject::disconnect(connection); });
        window.requestOpenFile(b);
        if (finish) {
            // 原读取已经排在闸门前，只有其完成回调中的后继读取会被闸门拦住。
            QVERIFY(gate.enter());
            QTRY_VERIFY(nested);
            QCOMPARE(session.document(), previous);
            QVERIFY(!open->isEnabled());
            QVERIFY(!save->isEnabled());
            QVERIFY(window.statusBar()->currentMessage().contains(QStringLiteral("正在后台读取")));
            capture(window, "successor");
        } else {
            if (trigger == "inspect") QVERIFY(!window.inspectFile(b));
            if (trigger == "close") action(window, "file.close")->trigger();
            QVERIFY(nested);
            QVERIFY(session.original());
            QCOMPARE(session.original()->filePath, c);
            QVERIFY(open->isEnabled() && save->isEnabled());
            QVERIFY(!window.statusBar()->currentMessage().contains(QStringLiteral("正在后台读取")));
        }
        QCOMPARE(boards.size(), 0);
        gate.release();
        QTRY_VERIFY(window.findChildren<QFutureWatcherBase*>().isEmpty());
        QCOMPARE(boards.size(), finish ? 1 : 0);
        if (finish) QVERIFY(boards.first().first().toBool());
        QVERIFY(session.original());
        QCOMPARE(session.original()->filePath, c);
        QCOMPARE(session.document()->tracks.size(), 2);
        QVERIFY(!session.dirty() && !session.canUndo() && !session.canRedo());
        QVERIFY(open->isEnabled() && save->isEnabled());
        QVERIFY(window.close());
    }

    void placementCancellationKeepsNewerBoard_data() {
        QTest::addColumn<bool>("async");
        QTest::newRow("async-net") << true;
        QTest::newRow("inspect") << false;
    }
    void placementCancellationKeepsNewerBoard() {
        QFETCH(bool, async);
        QTemporaryDir dir;
        const auto input = dir.filePath("N.PCB"), a = dir.filePath("A.PCB"), b = dir.filePath("B.PCB");
        const auto net = dir.filePath("A.NET");
        QVERIFY(dir.isValid());
        QVERIFY(create(input, "PCB FILE 4\r\nFT\r\n1000 1000 1000 1025 12 1 1\r\nENDPCB\r\n"));
        QVERIFY(create(a, board)); QVERIFY(create(b, other)); QVERIFY(create(net, "(\nVCC\nU1-1\n)\n"));
        pt::MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.inspectFile(input));
        QVERIFY(window.beginTrackPlacement(12, 1));
        auto* undo = action(window, "edit.undo");
        QVERIFY(undo->isEnabled());
        auto* browser = window.findChild<pt::NetlistBrowser*>();
        QSignalSpy boards(&window, &pt::MainWindow::boardLoadFinished);
        QSignalSpy nets(browser, &pt::NetlistBrowser::netlistLoaded);
        const auto& session = window.editSession();
        std::shared_ptr<const pt::BoardDocument> replacement;
        connect(undo, &QAction::enabledChanged, &window, [&](bool enabled) {
            QVERIFY(!enabled);
            QVERIFY(window.inspectFile(b));
            replacement = session.document();
        }, Qt::SingleShotConnection);
        if (async) window.requestOpenFileWithNetlist(a, net);
        else QVERIFY(!window.inspectFile(a));
        QVERIFY(replacement);
        QTRY_VERIFY(window.findChildren<QFutureWatcherBase*>().isEmpty());
        QCOMPARE(session.document(), replacement);
        QCOMPARE(session.original()->filePath, b);
        QCOMPARE(boards.size(), 0); QCOMPARE(nets.size(), 0);
        QVERIFY(!browser->netlist());
        QVERIFY(!session.dirty() && !session.canUndo() && !session.canRedo());
        QVERIFY(action(window, "file.open")->isEnabled() && action(window, "file.save_as")->isEnabled());
        QVERIFY(window.statusBar()->currentMessage().contains("B.PCB"));
        QVERIFY(window.close());
    }

    void closeActionRefreshKeepsNewSelection() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto a = dir.filePath("A.PCB"), b = dir.filePath("B.PCB");
        QVERIFY(create(a, board)); QVERIFY(create(b, other));
        pt::MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        auto* moveAction = action(window, "move.track");
        auto* remove = action(window, "delete.track");
        QVERIFY(window.inspectFile(a));
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track, 1}));
        QVERIFY(moveAction->isEnabled() && remove->isEnabled());
        connect(moveAction, &QAction::enabledChanged, &window, [&](bool enabled) {
            QVERIFY(!enabled);
            QVERIFY(window.inspectFile(b));
            QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track, 0}));
            QVERIFY(moveAction->isEnabled() && remove->isEnabled());
        }, Qt::SingleShotConnection);
        action(window, "file.close")->trigger();
        const auto& session = window.editSession();
        QVERIFY(session.original());
        QCOMPARE(session.original()->filePath, b);
        QCOMPARE(canvas->document(), session.document().get());
        QVERIFY(canvas->selection() && canvas->selection()->index == 0);
        QVERIFY(moveAction->isEnabled());
        QVERIFY(remove->isEnabled());
        QVERIFY(!session.dirty() && !session.canUndo() && !session.canRedo());
        QVERIFY(window.close());
    }

    void saveNotificationMayCloseBoard() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto input = dir.filePath("A.PCB"), saved = dir.filePath("SAVED.PCB");
        QVERIFY(create(input, board));
        pt::MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.inspectFile(input));
        QVERIFY(move(window, {20, 15}));
        auto* info = window.findChild<QPlainTextEdit*>("fileInfoText");
        QVERIFY(info);
        connect(info, &QPlainTextEdit::textChanged, &window, [&] {
            action(window, "file.close")->trigger();
        }, Qt::SingleShotConnection);
        QVERIFY(window.saveAsFile(saved));
        QVERIFY(!window.editSession().document());
        QVERIFY(info->toPlainText().contains(QStringLiteral("尚未打开文件")));
        QVERIFY(!window.windowTitle().contains("A.PCB"));
        QVERIFY(!action(window, "file.save_as")->isEnabled());
        QVERIFY(!window.statusBar()->currentMessage().contains(saved));
        QVERIFY(bytesOf(saved).contains("620 115 920 115 12 6 42"));
        QCOMPARE(bytesOf(input), board);
        QVERIFY(window.close());
    }

    void saveNotificationCannotHideNewRead() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto input = dir.filePath("A.PCB"), saved = dir.filePath("SAVED.PCB");
        QVERIFY(create(input, board));
        pt::MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.inspectFile(input));
        QVERIFY(move(window, {20, 15}));
        ReadGate gate;
        QVERIFY(gate.enter());
        auto* info = window.findChild<QPlainTextEdit*>("fileInfoText");
        QVERIFY(info);
        QSignalSpy boards(&window, &pt::MainWindow::boardLoadFinished);
        connect(info, &QPlainTextEdit::textChanged, &window, [&] {
            window.requestOpenFile(dir.filePath("MISSING.PCB"));
        }, Qt::SingleShotConnection);
        QVERIFY(window.saveAsFile(saved));
        const auto checkpoint = window.editSession().document();
        QVERIFY(!action(window, "file.open")->isEnabled());
        QVERIFY(!action(window, "file.save_as")->isEnabled());
        QVERIFY(window.statusBar()->currentMessage().contains(QStringLiteral("正在后台读取")));
        gate.release();
        QTRY_COMPARE(boards.size(), 1);
        QVERIFY(!boards.first().first().toBool());
        QTRY_VERIFY(window.findChildren<QFutureWatcherBase*>().isEmpty());
        QCOMPARE(window.editSession().document(), checkpoint);
        QVERIFY(!window.editSession().dirty() && window.editSession().canUndo());
        QVERIFY(info->toPlainText().contains(saved));
        QVERIFY(action(window, "file.save_as")->isEnabled());
        QVERIFY(bytesOf(saved).contains("620 115 920 115 12 6 42"));
        QCOMPARE(bytesOf(input), board);
        QVERIFY(window.close());
    }

    void moveMenuKeepsTarget_data() {
        QTest::addColumn<QString>("operation");
        for (const auto* name : {"move-ok", "move-pending", "move-reselect", "move-reload", "move-notify",
                                 "delete-ok", "delete-notify", "delete-reload"})
            QTest::newRow(name) << QString::fromLatin1(name);
    }

    void moveMenuKeepsTarget() {
        QFETCH(QString, operation);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto a = dir.filePath("A.PCB");
        QVERIFY(create(a, board));
        pt::MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.inspectFile(a));
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        QVERIFY(canvas && canvas->focusPrimitive({pt::PrimitiveKind::Track, 1}));
        const auto& session = window.editSession();
        auto expected = session.document();
        auto revision = session.revision();
        const bool deleting = operation.startsWith("delete-");
        const bool pending = operation == "move-pending";
        const bool ordinary = operation.endsWith("-ok") || pending;
        ReadGate gate;
        QSignalSpy loads(&window, &pt::MainWindow::boardLoadFinished);
        const bool duringCommand = operation.endsWith("-notify") || operation == "delete-reload";
        auto* command = action(window, deleting ? "delete.track" : "move.track");
        QVERIFY(command && command->isEnabled());
        bool invoked = false, submitted = false;
        const auto changeTarget = [&] {
            if (operation.endsWith("-reload")) {
                // 同一路径、同一索引，但已经是重新载入的工作副本。
                QVERIFY(window.inspectFile(a));
                QVERIFY(session.document() != expected);
                expected = session.document();
                revision = session.revision();
                QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track, 1}));
            } else {
                QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track, 0}));
                QCOMPARE(session.revision(), revision);
            }
        };
        const auto connection = connect(&window, &pt::MainWindow::commandInvoked, &window, [&](const QString& id) {
            if (id != command->objectName()) return;
            QVERIFY(!invoked);
            invoked = true;
            if (duringCommand) changeTarget();
        });
        const auto disconnectOnExit = qScopeGuard([connection] { QObject::disconnect(connection); });
        canvas->setFocus();
        QTest::keyClick(canvas, deleting ? Qt::Key_D : Qt::Key_M);
        auto* menu = window.findChild<QMenu*>(deleting ? "menu.D" : "menu.M");
        QVERIFY(menu);
        QTRY_COMPARE(QApplication::activePopupWidget(), menu);
        QVERIFY(menu->isVisible() && menu->actions().count(command) == 1);
        QCOMPARE(menu->parentWidget(), window.menuBar());
        QVERIFY(window.menuBar()->actions().contains(menu->menuAction()));
        if (operation == "move-ok") {
            capture(*menu, "popup");
#ifdef Q_OS_WIN
            if (QApplication::platformName() == "windows") {
                const auto popup = reinterpret_cast<HWND>(menu->internalWinId());
                const auto main = reinterpret_cast<HWND>(window.internalWinId());
                QVERIFY(main && popup && main != popup);
                QCOMPARE(GetWindowThreadProcessId(popup, nullptr), GetCurrentThreadId());
                QCOMPARE(GetWindowThreadProcessId(main, nullptr), GetCurrentThreadId());
                qInfo() << "移动菜单原生关系：主窗前景、主窗焦点、弹窗无所有者、弹窗自根"
                        << (GetForegroundWindow() == main) << (GetFocus() == main)
                        << (GetWindow(popup, GW_OWNER) == nullptr) << (GetAncestor(popup, GA_ROOT) == popup);
            }
#endif
        }
        QTimer timer;
        connect(&timer, &QTimer::timeout, &window, [&] {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dialog) return;
            timer.stop();
            auto reject = qScopeGuard([dialog] { if (dialog->isVisible()) dialog->reject(); });
            QCOMPARE(dialog->objectName(), QStringLiteral("moveTrackDialog"));
            QCOMPARE(dialog->parentWidget(), &window);
            auto* dx = dialog->findChild<QLineEdit*>("moveDeltaX");
            auto* dy = dialog->findChild<QLineEdit*>("moveDeltaY");
            auto* buttons = dialog->findChild<QDialogButtonBox*>();
            QVERIFY(dx && dy && buttons && buttons->button(QDialogButtonBox::Ok));
            if (QApplication::platformName() == QStringLiteral("offscreen")) {
                // 模态栈先于离屏窗口的激活事件更新，不能代替应用给输入框设置焦点。
                if (!dialog->isActiveWindow()) qInfo() << "等待移动对话框自然激活";
                QTRY_VERIFY_WITH_TIMEOUT(dialog->isActiveWindow(), 1500);
                QCOMPARE(QApplication::activeModalWidget(), dialog);
            }
            QCOMPARE(QApplication::focusWidget(), dx);
            dx->selectAll(); QTest::keyClicks(dx, "20");
            QTest::keyClick(dx, Qt::Key_Tab);
            QCOMPARE(QApplication::focusWidget(), dy);
            dy->selectAll(); QTest::keyClicks(dy, "15");
            QCOMPARE(dx->text(), QStringLiteral("20"));
            QCOMPARE(dy->text(), QStringLiteral("15"));
            if (pending) {
                QVERIFY(gate.enter());
                window.requestOpenFile(dir.filePath("MISSING.PCB"));
                QVERIFY(!action(window, "file.open")->isEnabled());
            } else if (!ordinary && !duringCommand) changeTarget();
            capture(*dialog, "values");
            buttons->button(QDialogButtonBox::Ok)->click();
            submitted = true;
            QCOMPARE(dialog->result(), ordinary ? QDialog::Accepted : QDialog::Rejected);
        });
        boundModal(timer, window);
        QTest::keyClick(menu, Qt::Key_T);
        timer.stop();
        QVERIFY(invoked);
        if (pending) {
            QVERIFY(loads.isEmpty() && session.dirty());
            QVERIFY(window.statusBar()->currentMessage().contains(QStringLiteral("正在后台读取")));
            gate.release();
            QTRY_COMPARE(loads.size(), 1);
            QVERIFY(!loads.first().first().toBool());
            QTRY_VERIFY(window.findChildren<QFutureWatcherBase*>().isEmpty());
            QVERIFY(action(window, "file.open")->isEnabled());
        }
        if (!ordinary && session.dirty()) {
            for (const auto& track : session.document()->tracks)
                qWarning() << "旧命令意外修改后：源行、起点、终点" << track.source.line << track.start << track.end;
        }
        QCOMPARE(submitted, !deleting && !duringCommand);
        QCOMPARE(canvas->document(), session.document().get());
        QCOMPARE(session.dirty(), ordinary);
        QCOMPARE(session.canUndo(), ordinary);
        QVERIFY(!session.canRedo());
        if (ordinary) {
            QVERIFY(session.revision() > revision);
            QCOMPARE(session.document()->tracks.size(), deleting ? 1 : 2);
            QCOMPARE(session.document()->tracks.first().start, QPointF(100, 100));
            if (!deleting) {
                QCOMPARE(session.document()->tracks.last().start, QPointF(620, 115));
                QCOMPARE(session.document()->tracks.last().end, QPointF(920, 115));
            }
        } else {
            QCOMPARE(session.document(), expected);
            QCOMPARE(session.revision(), revision);
        }
        QCOMPARE(bytesOf(a), board);
        capture(window, "settled");
        if (ordinary) action(window, "edit.undo")->trigger();
        QVERIFY(!session.dirty());
        QVERIFY(window.close());
    }

    void startupNetFollowsDockOwner_data() {
        QTest::addColumn<QString>("operation");
        for (const auto* name : {"net-control", "net-replace", "net-same-path", "net-close", "net-failed"})
            QTest::newRow(name) << QString::fromLatin1(name);
    }

    void startupNetFollowsDockOwner() {
        QFETCH(QString, operation);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto a = dir.filePath("A.PCB"), b = dir.filePath("B.PCB"), net = dir.filePath("A.NET");
        QVERIFY(create(a, board)); QVERIFY(create(b, other));
        QVERIFY(create(net, "[\nU1\nDIP\nValue\n\n\n\n]\n(\nGND\nU1-1\nU1-2\n)\n"));
        pt::MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto* browser = window.findChild<pt::NetlistBrowser*>();
        QVERIFY(browser);
        browser->hide();
        const auto& session = window.editSession();
        QSignalSpy boards(&window, &pt::MainWindow::boardLoadFinished);
        QSignalSpy networks(browser, &pt::NetlistBrowser::netlistLoaded);
        bool entered = false;
        const auto connection = connect(browser, &QDockWidget::visibilityChanged, &window, [&](bool visible) {
            if (!visible || entered) return;
            entered = true;
            // 已完成 A 的主窗发布，但尚未把路径交给 NET 读取器。
            QVERIFY(session.original());
            QCOMPARE(session.original()->filePath, a);
            QVERIFY(!browser->netlist() && browser->findChildren<QFutureWatcherBase*>().isEmpty());
            QVERIFY(boards.isEmpty() && networks.isEmpty());
            const auto original = session.original();
            if (operation == "net-replace") QVERIFY(window.inspectFile(b));
            if (operation == "net-same-path") {
                QVERIFY(window.inspectFile(a));
                QVERIFY(session.original() != original);
            }
            if (operation == "net-close") action(window, "file.close")->trigger();
            if (operation == "net-failed") {
                QVERIFY(!window.inspectFile(dir.filePath("MISSING.PCB")));
                QCOMPARE(session.original(), original);
            }
        });
        const auto disconnectOnExit = qScopeGuard([connection] { QObject::disconnect(connection); });
        window.requestOpenFileWithNetlist(a, net);
        QTRY_VERIFY(window.findChildren<QFutureWatcherBase*>().isEmpty());
        QVERIFY(entered);
        const bool control = operation == "net-control";
        QCOMPARE(boards.size(), control ? 1 : 0);
        QCOMPARE(networks.size(), control ? 1 : 0);
        if (control) {
            QVERIFY(boards.first().first().toBool() && networks.first().first().toBool());
            QVERIFY(browser->netlist());
            QCOMPARE(browser->netlist()->filePath, net);
        } else QVERIFY(!browser->netlist());
        if (operation == "net-close") QVERIFY(!session.original() && !session.document());
        else {
            QVERIFY(session.original());
            QCOMPARE(session.original()->filePath, operation == "net-replace" ? b : a);
        }
        QVERIFY(!session.dirty() && !session.canUndo() && !session.canRedo());
        QVERIFY(action(window, "file.open")->isEnabled());
        QCOMPARE(action(window, "file.save_as")->isEnabled(), operation != "net-close");
        capture(window, "settled");
        QVERIFY(window.close());
    }

    void netChooserKeepsOwner_data() {
        QTest::addColumn<QString>("operation");
        for (const auto* name : {"control", "replace", "same-path", "close", "new-net", "clear-net"})
            QTest::newRow(name) << QString::fromLatin1(name);
    }

    void netChooserKeepsOwner() {
        QFETCH(QString, operation);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto a = dir.filePath("A.PCB"), b = dir.filePath("B.PCB");
        const auto oldNet = dir.filePath("OLD.NET"), newNet = dir.filePath("NEW.NET");
        QVERIFY(create(a, board)); QVERIFY(create(b, other));
        QVERIFY(create(oldNet, "(\nOLD\nU1-1\nU1-2\n)\n"));
        QVERIFY(create(newNet, "(\nNEW\nU1-1\nU1-2\n)\n"));
        pt::MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.inspectFile(a));
        auto* browser = window.findChild<pt::NetlistBrowser*>();
        QVERIFY(browser);
        const bool replace = operation == "replace" || operation == "same-path";
        const auto initial = window.editSession().original();
        QSignalSpy boards(&window, &pt::MainWindow::boardLoadFinished);
        QSignalSpy networks(browser, &pt::NetlistBrowser::netlistLoaded);
        ReadGate gate;
        if (replace) {
            QVERIFY(gate.enter());
            window.requestOpenFile(operation == "replace" ? b : a);
        }
        QTimer timer;
        bool entered = false;
        QString acceptedPath;
        connect(&timer, &QTimer::timeout, &window, [&] {
            auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
            if (!dialog) return;
            if (!entered) {
                entered = true;
                QCOMPARE(window.editSession().original(), initial);
                connect(dialog, &QFileDialog::fileSelected, &timer, [&](const QString& path) { acceptedPath = path; });
                dialog->setDirectory(dir.path());
                if (replace) gate.release();
                if (operation == "close") action(window, "file.close")->trigger();
                if (operation == "new-net") QVERIFY(browser->loadFile(newNet));
                if (operation == "clear-net") browser->clearExternal();
                return;
            }
            if (replace && boards.isEmpty()) return;
            auto* name = dialog->findChild<QLineEdit*>("fileNameEdit");
            auto* buttons = dialog->findChild<QDialogButtonBox*>();
            QVERIFY(name && buttons && buttons->button(QDialogButtonBox::Open));
            name->setText(QStringLiteral("OLD.NET"));
            QCOMPARE(dialog->selectedFiles(), QStringList{oldNet});
            auto* open = buttons->button(QDialogButtonBox::Open);
            if (open->isEnabled()) open->click();
        });
        boundModal(timer, window);
        action(window, "netlist.load")->trigger();
        timer.stop();
        QVERIFY(entered); QCOMPARE(acceptedPath, oldNet);
        const bool control = operation == "control";
        const auto pending = browser->findChildren<QFutureWatcherBase*>().size();
        QTRY_VERIFY(window.findChildren<QFutureWatcherBase*>().isEmpty());
        QCOMPARE(pending, control ? 1 : 0);
        QCOMPARE(boards.size(), replace ? 1 : 0);
        if (replace) {
            QVERIFY(boards.first().first().toBool());
            QVERIFY(window.editSession().original() != initial);
            QCOMPARE(window.editSession().original()->filePath, operation == "replace" ? b : a);
        } else if (operation == "close") QVERIFY(!window.editSession().document());
        else QCOMPARE(window.editSession().original(), initial);
        const bool hasNet = control || operation == "new-net";
        QCOMPARE(networks.size(), hasNet ? 1 : 0);
        if (hasNet) {
            QVERIFY(networks.first().first().toBool() && browser->netlist());
            QCOMPARE(browser->netlist()->filePath, control ? oldNet : newNet);
        } else QVERIFY(!browser->netlist());
        QVERIFY(!window.editSession().dirty() && !window.editSession().canUndo());
        capture(window, "net-owner");
        QVERIFY(window.close());
    }

    void netReadControls_data() {
        QTest::addColumn<QString>("operation");
        for (const auto* name : {"filter", "clear", "replace", "close"})
            QTest::newRow(name) << QString::fromLatin1(name);
    }

    void netReadControls() {
        QFETCH(QString, operation);
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto a = dir.filePath("A.PCB"), b = dir.filePath("B.PCB");
        const auto oldNet = dir.filePath("OLD.NET"), newNet = dir.filePath("NEW.NET");
        QVERIFY(create(a, board)); QVERIFY(create(b, other));
        QVERIFY(create(oldNet, "(\nOLD\nU1-1\nU1-2\n)\n"));
        QVERIFY(create(newNet, "(\nNEW\nU1-1\nU1-2\n)\n"));
        pt::MainWindow window;
        window.show(); QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.inspectFile(a));
        auto* browser = window.findChild<pt::NetlistBrowser*>();
        QVERIFY(browser && browser->loadFile(oldNet));
        auto* open = browser->findChild<QPushButton*>("netlistOpen");
        auto* clear = browser->findChild<QPushButton*>("netlistClear");
        auto* search = browser->findChild<QLineEdit*>("netlistSearch");
        auto* status = browser->findChild<QLabel*>("netlistStatus");
        QVERIFY(open && clear && search && status);
        QSignalSpy networks(browser, &pt::NetlistBrowser::netlistLoaded);
        ReadGate gate; QVERIFY(gate.enter());
        const bool filter = operation == "filter";
        browser->requestFile(filter ? dir.filePath("MISSING.NET") : oldNet);
        auto* old = browser->findChild<QFutureWatcherBase*>(); QVERIFY(old);
        QSignalSpy destroyed(old, &QObject::destroyed);
        QVERIFY(!open->isEnabled() && clear->isEnabled());
        if (filter) {
            search->setText(QStringLiteral("OLD"));
            QVERIFY(status->text().contains(QStringLiteral("正在后台读取网表")));
            QVERIFY(!open->isEnabled());
        } else {
            if (operation == "clear") clear->click();
            else if (operation == "close") action(window, "file.close")->trigger();
            else QVERIFY(window.inspectFile(b));
            QVERIFY(!browser->netlist() && destroyed.isEmpty());
            QVERIFY(open->isEnabled());
            QVERIFY(!clear->isEnabled());
            QTimer timer;
            QString accepted;
            bool prepared = false;
            connect(&timer, &QTimer::timeout, &window, [&] {
                auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
                if (!dialog) return;
                if (!prepared) {
                    prepared = true;
                    connect(dialog, &QFileDialog::fileSelected, &timer, [&](const QString& path) { accepted = path; });
                    dialog->setDirectory(dir.path());
                    return;
                }
                auto* name = dialog->findChild<QLineEdit*>("fileNameEdit");
                auto* buttons = dialog->findChild<QDialogButtonBox*>();
                QVERIFY(name && buttons && buttons->button(QDialogButtonBox::Open));
                name->setText(QStringLiteral("NEW.NET"));
                QCOMPARE(dialog->selectedFiles(), QStringList{newNet});
                auto* button = buttons->button(QDialogButtonBox::Open);
                if (button->isEnabled()) button->click();
            });
            QTimer::singleShot(4000, &timer, [&] {
                timer.stop();
                if (auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget())) dialog->reject();
                QFAIL("重新选择 NET 超时");
            });
            timer.start(20);
            if (operation == "clear") open->click();
            else action(window, "netlist.load")->trigger();
            timer.stop();
            QCOMPARE(accepted, newNet);
            QCOMPARE(browser->findChildren<QFutureWatcherBase*>().size(), 2);
            QVERIFY(!open->isEnabled() && networks.isEmpty());
        }
        gate.release();
        QTRY_VERIFY(browser->findChildren<QFutureWatcherBase*>().isEmpty());
        QCOMPARE(destroyed.size(), 1);
        QCOMPARE(networks.size(), 1);
        QCOMPARE(networks.first().first().toBool(), !filter);
        QVERIFY(browser->netlist() && open->isEnabled());
        QCOMPARE(browser->netlist()->filePath, filter ? oldNet : newNet);
        QVERIFY(!status->text().contains(QStringLiteral("正在后台读取网表")));
        if (filter) {
            QCOMPARE(search->text(), QStringLiteral("OLD"));
            QVERIFY(status->text().contains(QStringLiteral("载入失败")));
        }
    }

    void startupNetOutlivesPreviousRead_data() {
        QTest::addColumn<bool>("oldFirst");
        QTest::newRow("先交付旧网表") << true;
        QTest::newRow("先交付新网表") << false;
    }

    void startupNetOutlivesPreviousRead() {
        QFETCH(bool, oldFirst);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto a = dir.filePath("A.PCB"), b = dir.filePath("B.PCB");
        const auto oldNet = dir.filePath("OLD.NET"), newNet = dir.filePath("NEW.NET");
        QVERIFY(create(a, board)); QVERIFY(create(b, other));
        QVERIFY(create(oldNet, "(\nOLD\nU1-1\nU1-2\n)\n"));
        QVERIFY(create(newNet, "(\nNEW\nU1-1\nU1-2\n)\n"));
        pt::MainWindow window;
        QVERIFY(window.inspectFile(a));
        auto* browser = window.findChild<pt::NetlistBrowser*>();
        QVERIFY(browser);
        auto* open = browser->findChild<QPushButton*>("netlistOpen");
        QVERIFY(open);
        QSignalSpy boards(&window, &pt::MainWindow::boardLoadFinished);
        QSignalSpy networks(browser, &pt::NetlistBrowser::netlistLoaded);
        browser->requestFile(oldNet);
        auto* old = browser->findChild<QFutureWatcherBase*>();
        QVERIFY(old);
        QSignalSpy oldDestroyed(old, &QObject::destroyed);
        window.requestOpenFileWithNetlist(b, newNet);
        auto* pcb = window.findChild<QFutureWatcherBase*>(QString(), Qt::FindDirectChildrenOnly);
        QVERIFY(pcb);
        // 先交付 B 的 PCB；A 的 NET 已读完，但它的 GUI 回调仍在排队。
        QVERIFY(QThreadPool::globalInstance()->waitForDone(5000));
        QCoreApplication::sendPostedEvents(pcb, QEvent::FutureCallOut);
        QCOMPARE(boards.size(), 1); QVERIFY(boards.first().first().toBool());
        QCOMPARE(window.editSession().original()->filePath, b);
        QVERIFY(networks.isEmpty() && !browser->netlist() && !open->isEnabled());
        auto jobs = browser->findChildren<QFutureWatcherBase*>();
        QCOMPARE(jobs.removeAll(old), 1);
        QCOMPARE(jobs.size(), 1);
        auto* current = jobs.first();
        QSignalSpy currentDestroyed(current, &QObject::destroyed);
        browser->requestFile(oldNet);
        QCOMPARE(browser->findChildren<QFutureWatcherBase*>().size(), 2);
        QVERIFY(QThreadPool::globalInstance()->waitForDone(5000));
        QCoreApplication::sendPostedEvents(oldFirst ? old : current, QEvent::FutureCallOut);
        QCOMPARE(open->isEnabled(), !oldFirst);
        QCOMPARE(networks.size(), oldFirst ? 0 : 1);
        if (oldFirst) QVERIFY(!browser->netlist());
        QCOMPARE(oldDestroyed.size(), 0); QCOMPARE(currentDestroyed.size(), 0);
        QCoreApplication::sendPostedEvents(oldFirst ? old : current, QEvent::DeferredDelete);
        QCOMPARE(oldDestroyed.size(), oldFirst ? 1 : 0);
        QCOMPARE(currentDestroyed.size(), oldFirst ? 0 : 1);
        QTRY_VERIFY(window.findChildren<QFutureWatcherBase*>().isEmpty());
        QCOMPARE(oldDestroyed.size(), 1); QCOMPARE(currentDestroyed.size(), 1);
        QCOMPARE(networks.size(), 1); QVERIFY(networks.first().first().toBool());
        QVERIFY(open->isEnabled() && browser->netlist());
        QCOMPARE(browser->netlist()->filePath, newNet);
        QVERIFY(!window.editSession().dirty() && !window.editSession().canUndo());
    }

    void openChooserKeepsNewerWork_data() {
        QTest::addColumn<QString>("operation");
        for (const auto* name : {"ordinary", "inspect", "async", "close", "checkpoint", "revision"})
            QTest::newRow(name) << QString::fromLatin1(name);
    }

    void openChooserKeepsNewerWork() {
        QFETCH(QString, operation);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto a = dir.filePath("A.PCB"), b = dir.filePath("B.PCB"), c = dir.filePath("C.PCB");
        const auto saved = dir.filePath("SAVED.PCB");
        QVERIFY(create(a, board)); QVERIFY(create(b, other)); QVERIFY(create(c, board));
        pt::MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.inspectFile(a));
        const auto& session = window.editSession();
        const auto revision = session.revision();
        QSignalSpy boards(&window, &pt::MainWindow::boardLoadFinished);
        bool entered = false, selected = false;
        QString acceptedPath;
        QTimer timer;
        connect(&timer, &QTimer::timeout, &window, [&] {
            auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
            if (!dialog || selected) return;
            if (!entered) {
                entered = true;
                QCOMPARE(dialog->parentWidget(), &window);
                QCOMPARE(dialog->acceptMode(), QFileDialog::AcceptOpen);
                connect(dialog, &QFileDialog::fileSelected, &timer, [&](const QString& file) { acceptedPath = file; });
                dialog->setDirectory(dir.path());
                if (operation == "inspect") QVERIFY(window.inspectFile(c));
                if (operation == "async") window.requestOpenFile(c);
                if (operation == "close") action(window, "file.close")->trigger();
                if (operation == "checkpoint") {
                    QVERIFY(window.saveAsFile(saved));
                    QCOMPARE(session.revision(), revision);
                }
                if (operation == "revision") {
                    QVERIFY(move(window, {12, 0}));
                    action(window, "edit.undo")->trigger();
                    QVERIFY(!session.dirty() && session.canRedo());
                }
                return;
            }
            if (operation == "async" && boards.isEmpty()) return;
            auto* name = dialog->findChild<QLineEdit*>("fileNameEdit");
            auto* buttons = dialog->findChild<QDialogButtonBox*>();
            QVERIFY(name && buttons && buttons->button(QDialogButtonBox::Open));
            name->setText(QStringLiteral("B.PCB"));
            QCOMPARE(dialog->selectedFiles(), QStringList{b});
            if (!buttons->button(QDialogButtonBox::Open)->isEnabled()) return;
            selected = true;
            capture(*dialog, "open");
            buttons->button(QDialogButtonBox::Open)->click();
        });
        boundModal(timer, window);
        action(window, "file.open")->trigger();
        timer.stop();
        QVERIFY(entered && selected);
        QCOMPARE(acceptedPath, b);
#ifdef Q_OS_WIN
        QVERIFY2(m_environment.hasFileDialogSettings(), "打开框设置没有写入私有注册表");
#endif
        QTRY_VERIFY(window.findChildren<QFutureWatcherBase*>().isEmpty());
        const bool ordinary = operation == "ordinary", replaced = operation == "inspect" || operation == "async";
        const bool closed = operation == "close";
        if (closed) QVERIFY(!session.document() && !session.original());
        else {
            QVERIFY(session.original());
            QCOMPARE(session.original()->filePath, ordinary ? b : replaced ? c : a);
        }
        QCOMPARE(boards.size(), (ordinary || operation == "async") ? 1 : 0);
        if (!boards.isEmpty()) QVERIFY(boards.first().first().toBool());
        QCOMPARE(session.canRedo(), operation == "revision");
        QVERIFY(!session.dirty() && !session.canUndo());
        QVERIFY(action(window, "file.open")->isEnabled());
        QCOMPARE(action(window, "file.save_as")->isEnabled(), !closed);
        if (operation == "checkpoint") {
            QCOMPARE(bytesOf(saved), board);
            auto* info = window.findChild<QPlainTextEdit*>("fileInfoText");
            QVERIFY(info && info->toPlainText().contains(saved));
        }
        QCOMPARE(bytesOf(a), board); QCOMPARE(bytesOf(b), other); QCOMPARE(bytesOf(c), board);
        capture(window, "after-open");
        QVERIFY(window.close());
    }

    void publicationCannotRetitleOrClearSuccessor_data() {
        QTest::addColumn<QString>("edge");
        for (const auto* name : {"close-command", "clear-info", "load-info", "save-info", "canvas"})
            QTest::newRow(name) << QString::fromLatin1(name);
    }

    void publicationCannotRetitleOrClearSuccessor() {
        QFETCH(QString, edge);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto a = dir.filePath("A.PCB"), b = dir.filePath("B.PCB"), c = dir.filePath("C.PCB");
        const auto saved = dir.filePath("SAVED.PCB");
        QVERIFY(create(a, board)); QVERIFY(create(b, other)); QVERIFY(create(c, board));
        pt::MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.inspectFile(a));
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        auto* info = window.findChild<QPlainTextEdit*>("fileInfoText");
        QVERIFY(canvas && info);
        const auto& session = window.editSession();
        // 固定旧来源寿命，使旧实现上的失败可由标题或状态断言稳定观测。
        std::shared_ptr<const pt::BoardDocument> previous;
        auto replace = [&] {
            previous = session.original();
            QVERIFY(window.inspectFile(c));
        };
        if (edge == "close-command")
            connect(&window, &pt::MainWindow::commandInvoked, &window, replace, Qt::SingleShotConnection);
        else if (edge == "canvas")
            connect(canvas, &pt::BoardCanvas::interactionCancelRequested, &window, replace, Qt::SingleShotConnection);
        else
            connect(info, &QPlainTextEdit::textChanged, &window, replace, Qt::SingleShotConnection);
        bool loaded = false;
        if (edge == "close-command" || edge == "clear-info") action(window, "file.close")->trigger();
        else if (edge == "save-info") {
            QVERIFY(window.saveAsFile(saved));
            QCOMPARE(bytesOf(saved), board);
        } else loaded = window.inspectFile(b);
        QVERIFY(session.original());
        QCOMPARE(session.original()->filePath, c);
        QCOMPARE(canvas->document(), session.document().get());
        QVERIFY(window.windowTitle().startsWith("C.PCB"));
        QVERIFY(info->toPlainText().contains(c) && !info->toPlainText().contains(saved));
        QVERIFY(action(window, "file.close")->isEnabled() && action(window, "file.save_as")->isEnabled());
        QVERIFY(window.statusBar()->currentMessage().contains("C.PCB"));
        QVERIFY(!loaded);
        QVERIFY(!session.dirty() && !session.canUndo() && !session.canRedo());
        capture(window, "retained");
        QVERIFY(window.close());
    }

    void loadMessageSurvivesMenu_data() {
        QTest::addColumn<QByteArray>("operation");
        for (const auto* name : {"escape", "redraw", "failed-in-menu", "failed-in-about", "status-tip"})
            QTest::newRow(name) << QByteArray(name);
    }

    void loadMessageSurvivesMenu() {
        QFETCH(QByteArray, operation);
        QTemporaryDir dir;
        const auto path = dir.filePath("A.PCB");
        QVERIFY(create(path, board));
        pt::MainWindow window;
        QVERIFY(window.inspectFile(path));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        auto* menu = window.findChild<QMenu*>("menu.Z");
        QVERIFY(canvas && menu);
        const auto previous = window.editSession().document();
        auto* bar = window.statusBar();
        auto* accessible = QAccessible::queryAccessibleInterface(bar);
        QVERIFY(accessible);
        ReadGate gate;
        QVERIFY(gate.enter());
        QSignalSpy boards(&window, &pt::MainWindow::boardLoadFinished);
        QSignalSpy commands(&window, &pt::MainWindow::commandInvoked);
        window.requestOpenFile(dir.filePath("MISSING.PCB"));
        const auto loading = bar->currentMessage();
        QVERIFY(loading.startsWith(QStringLiteral("正在后台读取板图")));
        if (operation == "failed-in-about") {
            QTimer timer;
            bool released = false;
            connect(&timer, &QTimer::timeout, &window, [&] {
                auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
                if (!box || box->windowTitle() != QStringLiteral("关于当前阶段")) return;
                if (!released) {
                    released = true;
                    gate.release();
                } else if (!boards.isEmpty()) {
                    timer.stop();
                    box->accept();
                }
            });
            boundModal(timer, window);
            action(window, "app.about")->trigger();
            QVERIFY(released);
            QCOMPARE(boards.size(), 1);
        } else if (operation == "status-tip") {
            QStatusTipEvent tip(QStringLiteral("菜单提示"));
            QApplication::sendEvent(&window, &tip);
        } else {
            QTest::keyClick(canvas, Qt::Key_Z);
            QTRY_VERIFY(menu->isVisible());
            QTest::keyClick(menu->windowHandle(), Qt::Key_Down);
            QVERIFY(menu->activeAction());
            if (operation == "failed-in-menu") {
                gate.release();
                QTRY_COMPARE(boards.size(), 1);
                QVERIFY(menu->isVisible());
                QVERIFY(bar->currentMessage().startsWith(QStringLiteral("读取失败")));
            }
            QTest::keyClick(menu->windowHandle(), operation == "redraw" ? Qt::Key_R : Qt::Key_Escape);
            QTRY_VERIFY(!menu->isVisible());
            QCOMPARE(commands.size(), operation == "redraw" ? 1 : 0);
            if (!commands.isEmpty()) QCOMPARE(commands.first().first().toString(), QStringLiteral("view.redraw"));
        }
        if (boards.isEmpty()) {
            QCOMPARE(bar->currentMessage(), loading);
            QCOMPARE(accessible->text(QAccessible::Name), loading);
            QVERIFY(!action(window, "file.open")->isEnabled());
            gate.release();
        }
        QTRY_COMPARE(boards.size(), 1);
        QTRY_VERIFY(window.findChildren<QFutureWatcherBase*>().isEmpty());
        QVERIFY(!boards.first().first().toBool());
        QCOMPARE(previous, window.editSession().document());
        QVERIFY(action(window, "file.open")->isEnabled());
        QVERIFY2(bar->currentMessage().startsWith(QStringLiteral("读取失败")), qPrintable(bar->currentMessage()));
        QVERIFY(!bar->currentMessage().contains(QStringLiteral("。；")));
        QVERIFY(!bar->currentMessage().contains(QStringLiteral(".；")));
        QCOMPARE(accessible->text(QAccessible::Name), bar->currentMessage());
        bar->clearMessage();
        QStatusTipEvent tip(QStringLiteral("菜单提示")), clear(QString{});
        QApplication::sendEvent(&window, &tip);
        QCOMPARE(bar->currentMessage(), tip.tip());
        QApplication::sendEvent(&window, &clear);
        QVERIFY(bar->currentMessage().isEmpty());
    }

    void publicationCannotHidePendingRead_data() {
        QTest::addColumn<bool>("success");
        QTest::newRow("published") << true;
        QTest::newRow("failed") << false;
    }

    void publicationCannotHidePendingRead() {
        QFETCH(bool, success);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto a = dir.filePath("A.PCB"), b = dir.filePath("B.PCB");
        if (success) QVERIFY(create(a, board));
        QVERIFY(create(b, other));
        pt::MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        ReadGate gate;
        QVERIFY(gate.enter());
        QSignalSpy boards(&window, &pt::MainWindow::boardLoadFinished);
        auto* info = window.findChild<QPlainTextEdit*>("fileInfoText");
        QVERIFY(info);
        connect(info, &QPlainTextEdit::textChanged, &window, [&] { window.requestOpenFile(b); }, Qt::SingleShotConnection);
        const bool loaded = window.inspectFile(a);
        QVERIFY(!action(window, "file.open")->isEnabled() && !action(window, "file.save_as")->isEnabled());
        QVERIFY(action(window, "file.close")->isEnabled());
        QVERIFY(window.statusBar()->currentMessage().contains(QStringLiteral("正在后台读取")));
        QVERIFY(!loaded);
        QCOMPARE(boards.size(), 0);
        capture(window, "pending");
        gate.release();
        QTRY_COMPARE(boards.size(), 1);
        QVERIFY(boards.first().first().toBool());
        QVERIFY(window.editSession().original());
        QCOMPARE(window.editSession().original()->filePath, b);
        QVERIFY(window.close());
    }

    void ownedSaveLosesAuthority_data() {
        QTest::addColumn<QString>("outcome");
        for (const char* name : {"replace", "cancel", "superseded", "failed", "pending"})
            QTest::newRow(name) << QString::fromLatin1(name);
    }

    void ownedSaveLosesAuthority() {
        QFETCH(QString, outcome);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto a = dir.filePath("A.pcb"), b = dir.filePath("B.pcb"), c = dir.filePath("C.pcb");
        const auto saved = dir.filePath("copy.pcb");
        QVERIFY(create(a, board) && create(c, other));
        pt::MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.inspectFile(a) && move(window, {1, 0}) && window.saveAsFile(saved));
        const auto checkpoint = bytesOf(saved);
        QVERIFY(checkpoint.contains("601 100 901 100 12 6 42") && create(b, checkpoint));
        QVERIFY(move(window, {20, 15}));
        const auto& session = window.editSession();
        const auto current = session.document();
        const auto revision = session.revision();
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        auto* save = action(window, "file.save");
        QVERIFY(canvas && save && save->isEnabled() && session.dirty());
        ReadGate gate;
        QSignalSpy completed(&window, &pt::MainWindow::boardLoadFinished);
        const bool pending = outcome == "pending";
        const bool failed = pending || outcome == "failed";
        const bool replaced = outcome == "replace";
        const bool superseded = outcome == "superseded";
        bool clicked = false;
        const auto inspect = [&](QDialog* dialog) {
            auto* prompt = qobject_cast<QMessageBox*>(dialog);
            QVERIFY(prompt && prompt->text().contains(saved));
            QCOMPARE(prompt->defaultButton(), prompt->button(QMessageBox::Cancel));
            QVERIFY(gate.enter());
            window.requestOpenFile(failed ? dir.filePath("missing.pcb") : b);
            QVERIFY(!save->isEnabled() && completed.isEmpty());
            QCOMPARE(session.document(), current);
            auto* watcher = window.findChild<QFutureWatcherBase*>(QString(), Qt::FindDirectChildrenOnly);
            QVERIFY(watcher);
            QSignalSpy destroyed(watcher, &QObject::destroyed);
            if (!failed) {
                // 放弃框属于换板请求，不是仍在等待回答的旧保存确认。
                QVERIFY(pt::test::withDialog(window, "discardChangesDialog", [&] { gate.release(); }, [&](QDialog* inner) {
                    auto* discard = qobject_cast<QMessageBox*>(inner);
                    QVERIFY(discard && discard != prompt && prompt->isVisible());
                    QCOMPARE(discard->buttonRole(discard->defaultButton()), QMessageBox::RejectRole);
                    if (outcome == "cancel") {
                        QTest::keyClick(discard, Qt::Key_Return);
                        return;
                    }
                    if (superseded) {
                        QVERIFY(!window.inspectFile(c));
                        QCOMPARE(QApplication::activeModalWidget(), discard);
                    }
                    for (auto* button : discard->buttons()) {
                        if (discard->buttonRole(button) == QMessageBox::DestructiveRole) {
                            button->click();
                            return;
                        }
                    }
                    QFAIL("换板未提供放弃操作");
                }));
            } else if (!pending) gate.release();
            if (!pending) {
                QTRY_COMPARE(destroyed.count(), 1);
                QCOMPARE(completed.count(), superseded ? 0 : 1);
                QCOMPARE(session.original()->filePath, replaced ? b : a);
            }
            QCOMPARE(QApplication::activeModalWidget(), prompt);
            QCOMPARE(save->isEnabled(), !pending && !replaced);
            QVERIFY(prompt->button(QMessageBox::Yes)->isEnabled());
            prompt->button(QMessageBox::Yes)->click();
            clicked = prompt->clickedButton() == prompt->button(QMessageBox::Yes);
        };
        QVERIFY(pt::test::focusCanvas(canvas));
        QVERIFY(pt::test::withDialog(window, "confirmBoardSave", [&] {
            QTest::keyClick(canvas, Qt::Key_S, Qt::ControlModifier);
        }, inspect));
        QVERIFY(clicked);
        if (pending) {
            QVERIFY(completed.isEmpty() && !save->isEnabled());
            gate.release();
        }
        QTRY_VERIFY(window.findChildren<QFutureWatcherBase*>().isEmpty());
        QCOMPARE(completed.count(), superseded ? 0 : 1);
        if (!superseded) QCOMPARE(completed.first().first().toBool(), replaced);
        QCOMPARE(bytesOf(a), board);
        QCOMPARE(bytesOf(b), checkpoint);
        QCOMPARE(bytesOf(c), other);
        QCOMPARE(bytesOf(saved), checkpoint);
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden).size(), 4);
        QVERIFY(action(window, "file.open")->isEnabled());
        if (replaced) {
            QCOMPARE(session.original()->filePath, b);
            QVERIFY(!session.dirty() && !session.canUndo() && !save->isEnabled());
        } else {
            QCOMPARE(session.document(), current);
            QCOMPARE(session.revision(), revision);
            QVERIFY(session.dirty() && session.canUndo());
            QVERIFY(!QApplication::activeModalWidget());
            QVERIFY(save->isEnabled());
            const auto cancelFresh = [&](QDialog* box) {
                auto* fresh = qobject_cast<QMessageBox*>(box);
                QVERIFY(fresh && fresh->text().contains(saved));
                QCOMPARE(fresh->defaultButton(), fresh->button(QMessageBox::Cancel));
                QTest::keyClick(fresh, Qt::Key_Return);
            };
            // 离屏平台关闭模态框后不保证活动窗口；先验证动作本身无需焦点事件即可再次使用。
            QVERIFY(pt::test::withDialog(window, "confirmBoardSave", [&] { save->trigger(); }, cancelFresh));
            QVERIFY(pt::test::focusCanvas(canvas));
            QVERIFY(pt::test::withDialog(window, "confirmBoardSave", [&] {
                QTest::keyClick(canvas, Qt::Key_S, Qt::ControlModifier);
            }, cancelFresh));
            QCOMPARE(bytesOf(saved), checkpoint);
            QCOMPARE(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden).size(), 4);
            action(window, "edit.undo")->trigger();
            QVERIFY(!session.dirty() && session.canRedo() && !save->isEnabled());
        }
        QVERIFY(window.close());
    }

    void staleSaveCannotWriteReplacement_data() {
        QTest::addColumn<QString>("operation");
        for (const auto* name : {"synchronous", "asynchronous", "new-checkpoint"})
            QTest::newRow(name) << QString::fromLatin1(name);
    }

    void staleSaveCannotWriteReplacement() {
        QFETCH(QString, operation);
        const bool replace = operation != "new-checkpoint";
        const bool async = operation == "asynchronous";
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString a = dir.filePath("A.PCB"), b = dir.filePath("B.PCB");
        const QString saved = dir.filePath("SAVED.PCB"), stale = dir.filePath("STALE.PCB");
        const QString newer = dir.filePath("NEWER.PCB");
        QVERIFY(create(a, board)); QVERIFY(create(b, other));
        pt::MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.inspectFile(a));
        QVERIFY(move(window, {20, 15}));
        QVERIFY(window.saveAsFile(saved));
        const auto checkpoint = bytesOf(saved);
        QVERIFY(checkpoint.contains("620 115 920 115 12 6 42"));
        const auto& session = window.editSession();
        const auto revision = session.revision();
        QSignalSpy boards(&window, &pt::MainWindow::boardLoadFinished);
        bool requested = false, selected = false, warned = false;
        QTimer timer;
        connect(&timer, &QTimer::timeout, &window, [&] {
            if (auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) {
                if (!requested) {
                    requested = true;
                    QCOMPARE(dialog->parentWidget(), &window);
                    QCOMPARE(session.original()->filePath, a);
                    capture(*dialog, "chooser");
                    if (async) window.requestOpenFile(b);
                    else if (replace) QVERIFY(window.inspectFile(b));
                    else QVERIFY(window.saveAsFile(newer));
                    return;
                }
                if (selected || (async && boards.isEmpty())) return;
                QVERIFY(session.original());
                QCOMPARE(session.original()->filePath, replace ? b : a);
                if (replace) QVERIFY(session.revision() > revision);
                else QCOMPARE(session.revision(), revision);
                // 已显示且具有输入焦点时 selectFile 可能保留建议名，核实实际选中的完整路径。
                auto* name = dialog->findChild<QLineEdit*>("fileNameEdit");
                QVERIFY(name);
                name->setText(QStringLiteral("STALE.PCB"));
                QCOMPARE(dialog->selectedFiles(), QStringList{stale});
                auto* buttons = dialog->findChild<QDialogButtonBox*>();
                QVERIFY(buttons && buttons->button(QDialogButtonBox::Save));
                selected = true;
                buttons->button(QDialogButtonBox::Save)->click();
            } else if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                auto close = qScopeGuard([box] { box->reject(); });
                QCOMPARE(box->windowTitle(), QStringLiteral("尚未另存为"));
                QVERIFY(box->text().contains(QStringLiteral("重新另存为")));
                warned = true;
                capture(*box, "warning");
            }
        });
        boundModal(timer, window);
        action(window, "file.save_as")->trigger();
        timer.stop();
        QVERIFY(requested && selected);
#ifdef Q_OS_WIN
        QVERIFY2(m_environment.hasFileDialogSettings(), "文件框设置没有写入私有注册表");
#endif
        QVERIFY(!QFile::exists(stale));
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files).size(), replace ? 3 : 4);
        QVERIFY(warned);
        QTRY_VERIFY(window.findChildren<QFutureWatcherBase*>().isEmpty());
        QCOMPARE(boards.size(), async ? 1 : 0);
        if (async) QVERIFY(boards.first().first().toBool());
        QCOMPARE(session.original()->filePath, replace ? b : a);
        QCOMPARE(session.document()->tracks.at(0).start, replace ? QPointF(10, 10) : QPointF(100, 100));
        QVERIFY(!session.dirty() && !session.canRedo());
        QCOMPARE(session.canUndo(), !replace);
        QVERIFY(action(window, "file.save_as")->isEnabled());
        auto* info = window.findChild<QPlainTextEdit*>("fileInfoText");
        QVERIFY(info && !info->toPlainText().contains(saved));
        if (!replace) {
            QVERIFY(info->toPlainText().contains(newer));
            QCOMPARE(bytesOf(newer), checkpoint);
        }
        QCOMPARE(bytesOf(saved), checkpoint); QCOMPARE(bytesOf(a), board); QCOMPARE(bytesOf(b), other);
        capture(window, "replacement");
        QVERIFY(window.close());
    }
};

int main(int argc, char** argv) {
    pt::test::FileDialogTestEnvironment environment;
    if (!environment.initialize(argc, argv)) return 2;
    MainWindowReentryTests tests(environment);
    return QTest::qExec(&tests, argc, argv);
}

#include "MainWindowReentryTests.moc"

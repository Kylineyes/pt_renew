#include "FileDialogTestEnvironment.h"
#include "NativeFlow.h"
#include "application/CommandCatalog.h"
#include "ui/BoardCanvas.h"
#include "ui/MainWindow.h"
#include "ui/NetlistBrowser.h"

#include <QAccessible>
#include <QAction>
#include <QStatusTipEvent>
#include <QApplication>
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

// 只截本测试进程自己的控件。文件名带数据行，重复执行不能覆盖旧图。
void capture(QWidget& widget, const QString& stage) {
    const QString dir = qEnvironmentVariable("PT_TEST_SCREENSHOT_DIR");
    if (dir.isEmpty()) return;
    const QString name = QString::fromLatin1(QTest::currentDataTag()) + '-' + stage + ".png";
    QFile file(QDir(dir).filePath(name));
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::NewOnly));
    QVERIFY(widget.grab().save(&file, "PNG"));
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
            QVERIFY(!box->isVisible() && accepted.isEmpty() && !rejected.isEmpty());
            QCOMPARE(finished.count(), rejected.count());
            for (const auto& result : finished) QCOMPARE(result.first().toInt(), int(QDialog::Rejected));
            // 关闭引起的焦点刷新可能再次拒绝同一个框，不能产生第二次实际读取。
            QVERIFY(rejected.count() <= 2);
            if (rejected.count() != 1) qWarning() << "焦点切换期间重复发出拒绝信号" << rejected.count();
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
            if (!save->isEnabled()) {
                QVERIFY(outcome == "cancel" || superseded);
                QVERIFY(!QApplication::activeModalWidget());
                QVERIFY(!canvas->hasFocus());
                qWarning() << "放弃框返回后保存动作仍禁用，检查重新聚焦画布后的状态";
            }
            QVERIFY(pt::test::focusCanvas(canvas));
            QVERIFY(save->isEnabled());
            QVERIFY(pt::test::withDialog(window, "confirmBoardSave", [&] {
                QTest::keyClick(canvas, Qt::Key_S, Qt::ControlModifier);
            }, [&](QDialog* box) {
                auto* fresh = qobject_cast<QMessageBox*>(box);
                QVERIFY(fresh && fresh->text().contains(saved));
                QCOMPARE(fresh->defaultButton(), fresh->button(QMessageBox::Cancel));
                QTest::keyClick(fresh, Qt::Key_Return);
            }));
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

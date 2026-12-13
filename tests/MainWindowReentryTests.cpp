#include "ui/BoardCanvas.h"
#include "ui/MainWindow.h"
#include "ui/NetlistBrowser.h"

#include <QAction>
#include <QApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScopeGuard>
#include <QSemaphore>
#include <QSignalSpy>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QThreadPool>
#include <QTimer>
#include <QtTest/QTest>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {
#ifdef Q_OS_WIN
// Qt 的文件框显式使用 NativeFormat。只在本测试进程内把 HKCU 映射到新建的私有文件，
// 不能依赖 TEMP 或 QSettings::setDefaultFormat 隔离 Windows 注册表。
class TestRegistry final {
public:
    bool initialize() {
        if (!directory.isValid()) return false;
        const auto path = QDir::toNativeSeparators(directory.filePath("settings.hiv")).toStdWString();
        if (RegLoadAppKeyW(path.c_str(), &hive, KEY_ALL_ACCESS, REG_PROCESS_APPKEY, 0) != ERROR_SUCCESS)
            return false;
        // 先在私有句柄下创建唯一空子键，再从进程映射读取；验证失败时不创建 QApplication。
        const auto marker = QFileInfo(directory.path()).fileName().toStdWString();
        HKEY key = nullptr;
        if (RegCreateKeyExW(hive, marker.c_str(), 0, nullptr, 0, KEY_READ, nullptr, &key, nullptr) != ERROR_SUCCESS)
            return false;
        RegCloseKey(key);
        redirected = RegOverridePredefKey(HKEY_CURRENT_USER, hive) == ERROR_SUCCESS;
        if (!redirected || RegOpenKeyExW(HKEY_CURRENT_USER, marker.c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS)
            return false;
        RegCloseKey(key);
        return true;
    }
    bool hasFileDialogSettings() const {
        DWORD bytes = 0;
        return RegGetValueW(hive, LR"(Software\QtProject\OrganizationDefaults\FileDialog)", L"lastVisited",
                            RRF_RT_REG_SZ, nullptr, nullptr, &bytes) == ERROR_SUCCESS && bytes > 0;
    }
    ~TestRegistry() {
        if (redirected) RegOverridePredefKey(HKEY_CURRENT_USER, nullptr);
        if (hive) RegCloseKey(hive);
    }
private:
    QTemporaryDir directory;
    HKEY hive = nullptr;
    bool redirected = false;
};
#endif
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
#ifdef Q_OS_WIN
public:
    explicit MainWindowReentryTests(const TestRegistry& registry) : m_registry(registry) {}
private:
    const TestRegistry& m_registry;
#endif
private slots:
    void staleDiscardPreservesCheckpoint_data() {
        QTest::addColumn<QString>("operation");
        for (const auto* name : {"inspect", "revision", "successor", "checkpoint"})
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
        bool handled = false, choseDiscard = false;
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
        QVERIFY2(m_registry.hasFileDialogSettings(), "文件框设置没有写入私有注册表");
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
#ifdef Q_OS_WIN
    TestRegistry registry;
    if (!registry.initialize()) {
        qCritical("无法隔离测试进程的用户设置，停止测试");
        return 2;
    }
#endif
    // 此测试特意使用 Qt 文件框，不能作为平台原生文件框事件分派证据。
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc, argv);
#ifdef Q_OS_WIN
    MainWindowReentryTests tests(registry);
#else
    MainWindowReentryTests tests;
#endif
    return QTest::qExec(&tests, argc, argv);
}

#include "MainWindowReentryTests.moc"

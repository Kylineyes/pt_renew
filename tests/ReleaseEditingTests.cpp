#include "application/CommandCatalog.h"
#include "application/TrackCreationPolicy.h"
#include "ui/BoardCanvas.h"
#include "ui/MainWindow.h"
#include <QAction>
#include <QApplication>
#include <QFile>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest/QTest>

class ReleaseEditingTests final : public QObject {
    Q_OBJECT
private slots:
    void closedOnSupportedInput_data() {
        QTest::addColumn<QByteArray>("body");
        QTest::newRow("empty") << QByteArray();
        QTest::newRow("top") << QByteArray("FT\r\n1000 1000 1000 1025 12 1 1\r\n");
    }
    void closedOnSupportedInput() {
        QFETCH(QByteArray, body);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile input(dir.filePath(QStringLiteral("input.pcb")));
        const auto raw = "PCB FILE 4\r\n" + body + "ENDPCB\r\n";
        QVERIFY(input.open(QIODevice::WriteOnly | QIODevice::NewOnly));
        QCOMPARE(input.write(raw), raw.size());
        input.close();
        pt::MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto* info = window.findChild<QPlainTextEdit*>(QStringLiteral("fileInfoText"));
        QVERIFY(info && info->toPlainText().contains(QStringLiteral("本版不能新增走线")));
        QVERIFY(window.inspectFile(input.fileName()));
        QVERIFY(pt::TrackCreationPolicy::sourceRejection(*window.editSession().original()).isEmpty());
        QVERIFY(!pt::trackPlacementUserEntryAvailable());
        for (auto id : {"file.new", "grid.snap", "grid.endpoint", "edit.track", "block.define", "block.move", "block.copy", "block.join", "block.delete"})
            QVERIFY(!window.findChild<QAction*>(QString::fromLatin1(id))->isEnabled());
        QVERIFY(info->toPlainText().contains(QStringLiteral("本版不能新增走线")));
        auto* place = window.findChild<QAction*>(QStringLiteral("place.track"));
        QVERIFY(place && !place->isEnabled());
        QVERIFY(place->toolTip().contains(QStringLiteral("未开放")));
        QVERIFY(!window.findChild<QAction*>(QStringLiteral("file.save"))->isEnabled());
        QVERIFY(window.findChild<QAction*>(QStringLiteral("file.save_as"))->isEnabled());
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        if (!body.isEmpty()) {
            QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track, 0}));
            QVERIFY(window.findChild<QAction*>(QStringLiteral("move.track"))->isEnabled());
            QVERIFY(!window.findChild<QAction*>(QStringLiteral("move.break"))->isEnabled());
            QVERIFY(!window.findChild<QAction*>(QStringLiteral("edit.track"))->isEnabled());
            QSignalSpy drops(canvas, &pt::BoardCanvas::endpointDropped);
            QTest::mousePress(canvas, Qt::LeftButton, Qt::ShiftModifier, canvas->boardToScreen({1000,1000}).toPoint());
            QTest::mouseRelease(canvas, Qt::LeftButton, Qt::ShiftModifier, canvas->rect().center());
            QCOMPARE(drops.size(), 0);
        }
        auto* menu = window.findChild<QMenu*>(QStringLiteral("menu.P"));
        const auto revision = window.editSession().revision();
        QSignalSpy commands(&window, &pt::MainWindow::commandInvoked);
        canvas->setFocus();
        QTest::keyClick(canvas, Qt::Key_F3);
        QTest::keyClick(canvas, Qt::Key_P);
        QTRY_VERIFY(menu->isVisible());
        QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(place).center());
        if (!menu->isVisible()) QTest::keyClick(canvas, Qt::Key_P);
        QTRY_VERIFY(menu->isVisible());
        QTest::keyClick(menu, Qt::Key_T);
        QTest::keyClick(menu, Qt::Key_Escape);
        QCOMPARE(commands.size(), 0);
        QVERIFY(QMetaObject::invokeMethod(place, "triggered", Qt::DirectConnection, Q_ARG(bool, false)));
        QCOMPARE(window.trackPlacement().state(), pt::TrackPlacementState::Idle);
        QCOMPARE(window.editSession().revision(), revision);
        QVERIFY(!window.editSession().canUndo());
        QVERIFY(!window.editSession().dirty());
        QString about;
        QTimer::singleShot(0, &window, [&] {
            if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                about = box->text();
                box->accept();
            }
        });
        window.findChild<QAction*>(QStringLiteral("app.about"))->trigger();
        QVERIFY(about.contains(QStringLiteral("本版不能新增走线")));
        QVERIFY(!window.trackPlacement().isPolyline());
        QVERIFY(!window.findChild<QPushButton*>(QStringLiteral("trackPolylineBack"))->isVisible());
        QVERIFY(window.beginTrackPlacement(12, 6));
        QVERIFY(window.pickTrackPlacementPoint({100, 200}));
        QVERIFY(window.pickTrackPlacementPoint({200, 200}));
        QVERIFY(pt::TrackCreationPolicy::saveRejection(*window.editSession().original(), *window.editSession().document()).isEmpty());
        const auto target = dir.filePath(QStringLiteral("output.pcb"));
        QString error;
        QVERIFY(!window.saveAsFile(target, &error));
        QVERIFY(error.contains(QStringLiteral("新增走线")));
        QVERIFY(!QFile::exists(target));
        QVERIFY(window.editSession().dirty() && window.editSession().canUndo());
        QVERIFY(window.saveAsFileWithCreated(target, pt::TrackCreationPolicy::encoding()));
        QVERIFY(input.open(QIODevice::ReadOnly));
        QCOMPARE(input.readAll(), raw);
    }
};

QTEST_MAIN(ReleaseEditingTests)
#include "ReleaseEditingTests.moc"

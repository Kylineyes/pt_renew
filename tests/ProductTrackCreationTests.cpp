#include "FileDialogTestEnvironment.h"
#include "application/CommandCatalog.h"
#include "application/TrackCreationPolicy.h"
#include "io/LegacyPcbReader.h"
#include "io/LegacyPcbWriter.h"
#include "ui/BoardCanvas.h"
#include "ui/LibraryBrowser.h"
#include "ui/MainWindow.h"
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QInputMethodEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalSpy>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest/QTest>
#include <functional>

namespace {
const QByteArray header = "PCB FILE 4\r\n";
const QByteArray endTag = "ENDPCB\r\n";
const QByteArray nativeTrack = "FT\r\n1000 1000 1000 1025 12 1 1\r\n";
const QByteArray topTrack = "FT\r\n1100 1000 1100 1025 12 1 1\r\n";
const QByteArray bottomTrack = "FT\r\n1200 1000 1250 1000 12 6 1\r\n";

QAction* action(pt::MainWindow& w, const char* id) { return w.findChild<QAction*>(QString::fromLatin1(id)); }
pt::BoardCanvas* canvas(pt::MainWindow& w) { return w.findChild<pt::BoardCanvas*>(); }
QMenu* placeMenu(pt::MainWindow& w) { return w.findChild<QMenu*>(QStringLiteral("menu.P")); }
QLabel* availability(pt::MainWindow& w) { return w.findChild<QLabel*>(QStringLiteral("trackPlacementAvailability")); }

void checkUnavailable(pt::MainWindow& w, const QString& reasonFragment) {
    auto* label = availability(w);
    QVERIFY(label);
    auto* place = action(w,"place.track");
    QVERIFY(!place->isEnabled());
    QVERIFY(place->toolTip().contains(reasonFragment));
    QCOMPARE(place->statusTip(),place->toolTip());
    QCOMPARE(label->text(),QStringLiteral("新增自由走线：不可用 — ") + place->toolTip());
}

bool writeFile(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::NewOnly) && file.write(bytes) == bytes.size();
}
QByteArray readFile(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}
void expose(pt::MainWindow& w) {
    w.show(); w.activateWindow();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY(QTest::qWaitForWindowActive(&w));
    canvas(w)->setFocus();
}
void checkIdle(pt::MainWindow& w) {
    QCOMPARE(w.trackPlacement().state(), pt::TrackPlacementState::Idle);
    QVERIFY(!canvas(w)->trackPlacementMode());
}
void acceptLayer(QDialog& dialog, int layer) {
    dialog.findChild<QLineEdit*>(QStringLiteral("trackLayer"))->setText(QString::number(layer));
    dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
}

// 若回调内断言失败，关闭仍打开的参数框，保留真实失败而不是让用例超时。
void useParameters(pt::MainWindow& w, const std::function<void()>& trigger,
                   const std::function<void(QDialog&)>& use) {
    int seen = 0;
    QTimer::singleShot(0, &w, [&] {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!dialog || dialog->objectName() != QStringLiteral("trackPlacementDialog")) return;
        ++seen;
        use(*dialog);
        if (dialog->isVisible()) dialog->reject();
    });
    trigger();
    QApplication::processEvents();
    QCOMPARE(seen, 1);
}
void setPanelPoint(pt::MainWindow& w, int x, int y) {
    w.findChild<QLineEdit*>(QStringLiteral("trackPointX"))->setText(QString::number(x));
    w.findChild<QLineEdit*>(QStringLiteral("trackPointY"))->setText(QString::number(y));
    w.findChild<QPushButton*>(QStringLiteral("trackPointPick"))->click();
}
}

class ProductTrackCreationTests final : public QObject {
    Q_OBJECT
private slots:
    void polylineCancellationAndLayerGuard() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto path = dir.filePath("start.pcb");
        const auto raw = header + nativeTrack + endTag;
        QVERIFY(writeFile(path,raw));
        pt::MainWindow w; QVERIFY(w.inspectFile(path)); expose(w);
        auto* c = canvas(w);
        auto* commit = w.findChild<QPushButton*>("trackPlacementCommit");
        for (int step = 0; step < 5; ++step) {
            useParameters(w, [&]{action(w,"place.track")->trigger();}, [](QDialog& d){
                d.findChild<QCheckBox*>("trackPolyline")->setChecked(true);
                acceptLayer(d,1);
            });
            setPanelPoint(w,1000,1000);
            setPanelPoint(w,1010,1010);
            QVERIFY(commit->isEnabled());
            auto* x = w.findChild<QLineEdit*>("trackPointX");
            x->setFocus();
            QTest::keyClick(x, Qt::Key_Backspace);
            QCOMPARE(w.trackPlacement().vertices().size(),2);
            QVERIFY(!commit->isEnabled());
            QVERIFY(!w.commitTrackPlacement());
            setPanelPoint(w,1020,1010);
            QVERIFY(commit->isEnabled());
            switch (step) {
            case 0: QTest::keyClick(c,Qt::Key_Escape); break;
            case 1: c->setLayerVisible(1,false); c->setLayerVisible(1,true); break;
            case 2: {
                const auto out = dir.filePath("cancel.pcb");
                QVERIFY(w.saveAsFile(out));
                QCOMPARE(readFile(out),raw);
                break;
            }
            case 3: QVERIFY(w.inspectFile(path)); break;
            case 4: w.findChild<QPushButton*>("trackPlacementCancel")->click(); break;
            }
            checkIdle(w);
            QVERIFY(w.trackPlacement().vertices().isEmpty());
            QVERIFY(!w.editSession().dirty() && !w.editSession().canUndo());
            QCOMPARE(w.editSession().document()->tracks.size(),1);
            QVERIFY(!commit->isEnabled());
        }
        QCOMPARE(readFile(path),raw);
    }

    void polylineRejectsOffDirectionEndpointInsteadOfUsingGrid() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto path = dir.filePath("snap.pcb");
        QVERIFY(writeFile(path, header + "FT\r\n49 3 500 3 12 1 1\r\n" + endTag));
        pt::MainWindow w; QVERIFY(w.inspectFile(path)); expose(w);
        useParameters(w, [&]{action(w,"place.track")->trigger();}, [](QDialog& d){
            d.findChild<QCheckBox*>("trackPolyline")->setChecked(true);
            d.findChild<QCheckBox*>("trackGridSnap")->setChecked(true);
            d.findChild<QCheckBox*>("trackEndpointSnap")->setChecked(true);
            acceptLayer(d,1);
        });
        setPanelPoint(w,0,0);
        auto* c = canvas(w);
        QTest::mouseClick(c, Qt::LeftButton, {}, c->boardToScreen({49,3}).toPoint());
        QCOMPARE(w.trackPlacement().vertices().size(), 1);
        QVERIFY(w.findChild<QLabel*>("trackPlacementStatus")->text().startsWith(QStringLiteral("下一段须为")));
        QTest::mouseClick(c, Qt::LeftButton, {}, c->boardToScreen({100,3}).toPoint());
        QCOMPARE(w.trackPlacement().vertices(), QList<QPointF>({{0,0},{100,0}}));
        QVERIFY(!w.editSession().dirty());
    }

    void polylinePreviewBackAndCommit() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        pt::MainWindow w; expose(w);
        action(w,"file.new")->trigger();
        auto* c = canvas(w);
        const auto original = w.editSession().document();
        useParameters(w, [&] { action(w,"place.track")->trigger(); }, [&](QDialog& d) {
            auto* mode = d.findChild<QCheckBox*>("trackPolyline");
            QVERIFY(mode && !mode->isChecked());
            mode->setChecked(true);
            d.findChild<QCheckBox*>("trackGridSnap")->setChecked(true);
            acceptLayer(d,6);
        });
        const auto& placement = w.trackPlacement();
        QVERIFY(placement.isPolyline());
        auto* commit = w.findChild<QPushButton*>("trackPlacementCommit");
        auto* back = w.findChild<QPushButton*>("trackPolylineBack");
        QVERIFY(back->isVisible() && !back->isEnabled() && !commit->isEnabled());
        auto click = [&](QPointF point) { QTest::mouseClick(c, Qt::LeftButton, {}, c->boardToScreen(point).toPoint()); };
        click({-201,3});
        QCOMPARE(placement.vertices(), QList<QPointF>({{-200,0}}));
        click({-104,3});
        QCOMPARE(placement.vertices().size(), 2);
        QCOMPARE(w.findChild<QLineEdit*>("trackPointX")->text(), QStringLiteral("-100"));
        QCOMPARE(w.findChild<QLineEdit*>("trackPointY")->text(), QStringLiteral("0"));
        QVERIFY(commit->isEnabled());
        click({-49,24});
        QCOMPARE(placement.vertices().size(), 2);
        QVERIFY(!commit->isEnabled() && !w.commitTrackPlacement());
        click({-49,49});
        QCOMPARE(placement.vertices().constLast(), QPointF(-50,50));
        QTest::keyClick(c, Qt::Key_Backspace);
        QCOMPARE(placement.vertices().size(), 2);
        setPanelPoint(w,-55,45);
        setPanelPoint(w,-55,120);
        const QList<QPointF> fixed{{-200,0},{-100,0},{-55,45},{-55,120}};
        QCOMPARE(placement.vertices(), fixed);
        setPanelPoint(w,-55,30);
        QVERIFY(!commit->isEnabled());
        QCOMPARE(placement.vertices(), fixed);
        back->click();
        QCOMPARE(placement.vertices().size(), 3);
        setPanelPoint(w,-55,120);
        QVERIFY(w.previewTrackPlacementEnd({40,120}));
        QCOMPARE(placement.vertices(), fixed);
        QEvent leave(QEvent::Leave);
        QApplication::sendEvent(c, &leave);
        QVERIFY(!placement.previewEndPoint());
        QCOMPARE(placement.vertices(), fixed);
        QVERIFY(w.previewTrackPlacementEnd({40,120}));
        QVERIFY(commit->isEnabled());
        QCOMPARE(w.editSession().document(), original);
        QVERIFY(!w.editSession().dirty() && !w.editSession().canUndo());
        commit->click(); checkIdle(w);
        QVERIFY(!placement.isPolyline() && placement.vertices().isEmpty());
        QCOMPARE(w.editSession().revision(), original->workingRevision+1);
        const auto output = dir.filePath("chain.pcb");
        QVERIFY(w.saveAsFile(output));
        QCOMPARE(readFile(output), header + "FT\r\n-200 0 -100 0 12 6 1\r\nFT\r\n-100 0 -55 45 12 6 1\r\nFT\r\n-55 45 -55 120 12 6 1\r\n" + endTag);
        action(w,"edit.undo")->trigger();
        QVERIFY(w.editSession().document()->tracks.isEmpty());
        QVERIFY(!w.editSession().canUndo() && w.editSession().dirty());
        action(w,"edit.redo")->trigger();
        QVERIFY(!w.editSession().dirty());
        QCOMPARE(w.editSession().document()->tracks.size(), 3);
    }

    void readWriteSimpleTrackBlocks() {
        const auto bytes = header + nativeTrack + bottomTrack + endTag;
        pt::BoardEditSession s;
        s.reset(pt::TrackCreationPolicy::newBoard().read.document);
        QString error;
        const auto initial = s.revision();
        QVERIFY(!s.insertTrackBlock(header+endTag,{},initial));
        QVERIFY(!s.insertTrackBlock(bytes,{1000000,0},initial));
        QVERIFY(!s.insertTrackBlock(QByteArray(bytes).replace("12 1 1", "12 1 0"),{},initial));
        QVERIFY(!s.insertTrackBlock(QByteArray(bytes).replace("12 6 1", "20 6 1"),{},initial));
        QCOMPARE(s.revision(),initial);
        QVERIFY(s.insertTrackBlock(bytes,{10,-20},initial,&error));
        const auto identity = s.document()->tracks.last().identity;
        const auto expected = header + "FT\r\n1010 980 1010 1005 12 1 1\r\nFT\r\n1210 980 1260 980 12 6 1\r\n" + endTag;
        QCOMPARE(s.trackBlock({0,1},s.revision()),expected);
        QCOMPARE(pt::LegacyPcbWriter::prepareWithCreated(*s.original(),*s.document(),pt::TrackCreationPolicy::encoding(),s.trackEdits()).bytes,expected);
        QVERIFY(s.trackBlock({1,1},s.revision()).isEmpty());
        QVERIFY(s.trackBlock({0,1},initial).isEmpty());
        QVERIFY(s.dirty());
        QVERIFY(s.undo());
        QVERIFY(!s.dirty());
        QVERIFY(!s.insertTrackBlock(bytes,{},initial));
        QVERIFY(s.redo());
        QCOMPARE(s.document()->tracks.last().identity,identity);
        QVERIFY(s.undo());
        QVERIFY(s.insertTrackBlock(bytes,{},s.revision()));
        QVERIFY(s.document()->tracks.first().identity.value > identity.value);
        QVERIFY(!s.canRedo());
    }

    void joinRequiresTwoTracksAndCurrentConfirmation() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto input = dir.filePath("pair.pcb");
        const auto raw = header + "FT\r\n0 0 200 100 12 1 1\r\nFT\r\n0 0 -200 -100 12 1 1\r\n" + endTag;
        QVERIFY(writeFile(input,raw));
        pt::MainWindow w; QVERIFY(w.inspectFile(input)); expose(w);
        auto* c = canvas(w);
        auto* join = action(w,"block.join");
        QVERIFY(join && !join->isEnabled());
        QCOMPARE(join->shortcutContext(), Qt::WidgetShortcut);
        const auto select = [&] {
            action(w,"block.define")->trigger();
            QApplication::processEvents();
            QTest::mousePress(c,Qt::LeftButton,{},QPoint(4,4));
            QTest::mouseRelease(c,Qt::LeftButton,{},c->rect().bottomRight() - QPoint(4,4));
        };
        const auto original = w.editSession().document();
        for (int i = 0; i < 5; ++i) {
            c->setLayerVisible(1,true);
            select();
            QVERIFY(join->isEnabled());
            bool seen = false;
            QTimer::singleShot(0, &w, [&] {
                auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
                if (!box || box->objectName() != "joinBlockDialog") return;
                QTimer::singleShot(1000,box,&QDialog::reject);
                QCOMPARE(box->buttonRole(box->defaultButton()), QMessageBox::RejectRole);
                QCOMPARE(box->escapeButton(),box->defaultButton());
                QVERIFY(box->text().contains(QStringLiteral("(-200, -100) → (200, 100)")));
                QVERIFY(box->text().contains(QStringLiteral("公共端点：(0, 0)")));
                QVERIFY(box->text().contains(QStringLiteral("保留走线 #1，移除 #2")));
                seen = true;
                if (i == 0) { QTest::keyClick(box,Qt::Key_Return); return; }
                if (i == 1) c->clearSelection();
                if (i == 2) c->setLayerVisible(1,false);
                if (i == 3) QVERIFY(w.saveAsFile(dir.filePath("before.pcb")));
                for (auto* button : box->buttons())
                    if (box->buttonRole(button) == QMessageBox::AcceptRole) { button->click(); return; }
                QFAIL("缺少合并按钮");
            });
            join->trigger();
            QVERIFY(seen);
            if (i < 4) QCOMPARE(w.editSession().document(),original);
        }
        QVERIFY(!join->isEnabled());
        QCOMPARE(w.editSession().revision(),original->workingRevision + 1);
        QCOMPARE(w.editSession().document()->tracks.size(),1);
        select();
        QVERIFY(!join->isEnabled());
        action(w,"edit.undo")->trigger();
        QVERIFY(!w.editSession().dirty() && !w.editSession().canUndo());
        QCOMPARE(readFile(dir.filePath("before.pcb")),raw);
        const auto angled = dir.filePath("angle.pcb");
        QVERIFY(writeFile(angled,header + nativeTrack + "FT\r\n1000 1025 1100 1025 12 1 1\r\n" + endTag));
        QVERIFY(w.inspectFile(angled));
        select();
        QVERIFY(join->isEnabled());
        join->trigger();
        QVERIFY(w.statusBar()->currentMessage().contains(QStringLiteral("共线")));
        QCOMPARE(c->selectedTracks().size(),2);
        QVERIFY(!w.editSession().canUndo());
    }

    void blockCopyAndDeleteBindConfirmation() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto input = dir.filePath("copy.pcb");
        const auto raw = header + nativeTrack + bottomTrack + endTag;
        QVERIFY(writeFile(input, raw));
        pt::MainWindow w; QVERIFY(w.inspectFile(input)); expose(w);
        auto* c = canvas(w);
        auto* copy = action(w,"block.copy");
        auto* remove = action(w,"block.delete");
        QVERIFY(!copy->isEnabled() && !remove->isEnabled());
        QCOMPARE(copy->shortcutContext(), Qt::WidgetShortcut);
        QCOMPARE(remove->shortcutContext(), Qt::WidgetShortcut);
        auto select = [&] {
            action(w,"block.define")->trigger();
            QApplication::processEvents();
            QTest::mousePress(c, Qt::LeftButton, {}, {4,4});
            QTest::mouseRelease(c, Qt::LeftButton, {}, c->rect().bottomRight() - QPoint(4,4));
            QVERIFY(copy->isEnabled() && remove->isEnabled());
            QVERIFY(!action(w,"delete.track")->isEnabled());
        };
        const auto original = w.editSession().document();
        select();
        const auto clear = connect(&w, &pt::MainWindow::commandInvoked, &w, [&](const QString& id) {
            if (id.startsWith("block.")) c->clearSelection();
        });
        copy->trigger();
        disconnect(clear);
        QVERIFY(!copy->isEnabled());
        for (int i = 0; i < 3; ++i) {
            select();
            bool seen = false;
            QTimer::singleShot(0, &w, [&] {
                auto* d = qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!d || d->objectName() != "copyTrackDialog") return;
                QTimer::singleShot(1000, d, &QDialog::reject);
                auto* dx = d->findChild<QLineEdit*>("moveDeltaX");
                auto* ok = d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
                for (const auto* bad : {"0", "0.1", "998800"}) {
                    dx->setText(bad); ok->click();
                    QVERIFY(d->isVisible());
                    QCOMPARE(w.editSession().document(), original);
                }
                dx->setText("-25");
                if (i == 0) c->clearSelection();
                if (i == 1) QVERIFY(w.saveAsFile(dir.filePath("before.pcb")));
                ok->click();
                seen = true;
            });
            copy->trigger();
            QVERIFY(seen);
            if (i < 2) QCOMPARE(w.editSession().document(), original);
        }
        const auto copied = w.editSession().document();
        QCOMPARE(copied->workingRevision, original->workingRevision + 1);
        QCOMPARE(copied->tracks.size(), 4);
        QVERIFY(!copy->isEnabled() && !remove->isEnabled());
        QVERIFY(w.statusBar()->currentMessage().contains(QStringLiteral("Ctrl+0")));
        action(w,"view.reset")->trigger();
        for (int i = 0; i < 4; ++i) {
            c->setLayerVisible(6, true);
            select();
            QCOMPARE(c->selectedTracks(), QList<qsizetype>({0,1,2,3}));
            bool seen = false;
            QTimer::singleShot(0, &w, [&] {
                auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
                if (!box || box->objectName() != "deleteBlockDialog") return;
                QTimer::singleShot(1000, box, &QDialog::reject);
                QCOMPARE(box->buttonRole(box->defaultButton()), QMessageBox::RejectRole);
                QCOMPARE(box->escapeButton(), box->defaultButton());
                QVERIFY(box->text().contains(QStringLiteral("顶层 2 条，底层 2 条")));
                seen = true;
                if (i == 0) { QTest::keyClick(box, Qt::Key_Return); return; }
                if (i == 1) c->setLayerVisible(6, false);
                if (i == 2) QVERIFY(w.saveAsFile(dir.filePath("copied.pcb")));
                for (auto* button : box->buttons()) {
                    if (box->buttonRole(button) == QMessageBox::DestructiveRole) { button->click(); return; }
                }
                QFAIL("缺少删除按钮");
            });
            remove->trigger();
            QVERIFY(seen);
            if (i < 3) QCOMPARE(w.editSession().document(), copied);
            if (i == 0) QVERIFY(remove->isEnabled());
        }
        QCOMPARE(w.editSession().revision(), copied->workingRevision + 1);
        QVERIFY(w.editSession().document()->tracks.isEmpty());
        QVERIFY(!action(w,"block.define")->isEnabled());
        QVERIFY(w.saveAsFile(dir.filePath("empty.pcb")));
        QCOMPARE(readFile(dir.filePath("empty.pcb")), header + endTag);
        action(w,"edit.undo")->trigger();
        QCOMPARE(w.editSession().document()->tracks.size(), 4);
        action(w,"edit.redo")->trigger();
        QVERIFY(!w.editSession().dirty());
        QCOMPARE(readFile(input), raw);
    }

    void blockDragCancellation() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto input = dir.filePath("cancel.pcb");
        QVERIFY(writeFile(input, header + nativeTrack + topTrack + endTag));
        pt::MainWindow w; QVERIFY(w.inspectFile(input)); expose(w);
        auto* c = canvas(w);
        auto* define = action(w,"block.define");
        auto* move = action(w,"block.move");
        const auto revision = w.editSession().revision();
        for (int step = 0; step < 6; ++step) {
            define->trigger();
            QApplication::processEvents();
            QVERIFY(c->definingBlock());
            QTest::mousePress(c, Qt::LeftButton, {}, {5,5});
            switch (step) {
            case 0: QTest::keyClick(c, Qt::Key_Escape); break;
            case 1: c->zoomOut(); break;
            case 2: c->setLayerVisible(6, false); break;
            case 3: action(w,"measure.toggle")->trigger(); QVERIFY(!define->isEnabled()); break;
            case 4: QVERIFY(w.inspectFile(input)); break;
            case 5: break;
            }
            QTest::mouseRelease(c, Qt::LeftButton, {}, step == 5 ? QPoint(-5, -5) : c->rect().bottomRight());
            QVERIFY(!move->isEnabled() && c->selectedTracks().isEmpty());
            if (step == 3) action(w,"measure.toggle")->trigger();
            c->clearSelection();
            if (step < 4) QCOMPARE(w.editSession().revision(), revision);
        }
        QVERIFY(!w.editSession().dirty() && !w.editSession().canUndo());
    }

    void blockSelectionAndMove() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto input = dir.filePath("block.pcb");
        const auto raw = header + "FT\r\n-50 30 50 30 12 1 1\r\nFT\r\n-200 0 200 0 12 1 1\r\nFT\r\n50 -30 -50 -30 12 6 1\r\n" + endTag;
        QVERIFY(writeFile(input, raw));
        pt::MainWindow w; QVERIFY(w.inspectFile(input)); expose(w);
        auto* c = canvas(w);
        auto* define = action(w,"block.define");
        auto* move = action(w,"block.move");
        QVERIFY(define->isEnabled() && !move->isEnabled());
        QCOMPARE(define->shortcutContext(), Qt::WidgetShortcut);
        QCOMPARE(move->shortcutContext(), Qt::WidgetShortcut);
        const auto original = w.editSession().document();
        auto drag = [&] {
            define->trigger();
            QVERIFY(c->definingBlock());
            QApplication::processEvents();
            QTest::mousePress(c, Qt::LeftButton, {}, c->boardToScreen({80,-40}).toPoint());
            QTest::mouseRelease(c, Qt::LeftButton, {}, c->boardToScreen({-80,40}).toPoint());
            QVERIFY(!c->definingBlock());
        };
        c->setLayerVisible(6, false);
        drag();
        QCOMPARE(c->selectedTracks(), QList<qsizetype>{0});
        QVERIFY(move->isEnabled() && !action(w,"delete.track")->isEnabled());
        c->setLayerVisible(6, true);
        QVERIFY(!move->isEnabled() && c->selectedTracks().isEmpty());
        drag();
        QCOMPARE(c->selectedTracks(), QList<qsizetype>({0,2}));
        const auto change = connect(&w, &pt::MainWindow::commandInvoked, &w, [&](const QString& id) {
            if (id == "block.move") c->clearSelection();
        });
        move->trigger();
        disconnect(change);
        QVERIFY(!move->isEnabled());
        for (int round = 0; round < 4; ++round) {
            drag();
            QCOMPARE(w.editSession().document(), original);
            bool seen = false;
            QTimer::singleShot(0, &w, [&] {
                auto* d = qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!d || d->objectName() != "moveTrackDialog") return;
                QTimer::singleShot(1000, d, &QDialog::reject);
                seen = true;
                auto* dx = d->findChild<QLineEdit*>("moveDeltaX");
                auto* ok = d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
                for (const auto* bad : {"0", "1.5", "1000000"}) {
                    dx->setText(bad); ok->click();
                    QVERIFY(d->isVisible());
                    QCOMPARE(w.editSession().document(), original);
                }
                dx->setText("-25");
                if (round == 0) { d->reject(); return; }
                if (round == 1) c->clearSelection();
                if (round == 2) QVERIFY(w.saveAsFile(dir.filePath("interleaved.pcb")));
                ok->click();
            });
            move->trigger();
            QVERIFY(seen);
        }
        QCOMPARE(w.editSession().revision(), original->workingRevision + 1);
        QVERIFY(!move->isEnabled() && c->selectedTracks().isEmpty());
        const auto output = dir.filePath("result.pcb");
        QVERIFY(w.saveAsFile(output));
        QCOMPARE(readFile(output), header + "FT\r\n-75 30 25 30 12 1 1\r\nFT\r\n-200 0 200 0 12 1 1\r\nFT\r\n25 -30 -75 -30 12 6 1\r\n" + endTag);
        QCOMPARE(readFile(input), raw);
        action(w,"edit.undo")->trigger();
        QVERIFY(!w.editSession().canUndo() && w.editSession().dirty());
        action(w,"edit.redo")->trigger();
        QVERIFY(!w.editSession().dirty());
    }

    void endpointDialogGuardsTargetAndSave() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto input = dir.filePath(QStringLiteral("two.pcb"));
        const auto raw = header + nativeTrack + topTrack + endTag;
        QVERIFY(writeFile(input, raw));
        pt::MainWindow w; QVERIFY(w.inspectFile(input)); expose(w);
        auto* c = canvas(w); auto* edit = action(w, "edit.track");
        QVERIFY(!edit->isEnabled());
        QCOMPARE(edit->shortcutContext(), Qt::WidgetShortcut);
        QVERIFY(c->actions().contains(edit));
        const pt::PrimitiveId first{pt::PrimitiveKind::Track,0}, second{pt::PrimitiveKind::Track,1};
        QVERIFY(c->focusPrimitive(first)); QVERIFY(edit->isEnabled());
        const auto initial = w.editSession().revision();
        const auto connection = connect(&w,&pt::MainWindow::commandInvoked,&w,[&](const QString& id){
            if (id == QStringLiteral("edit.track")) c->focusPrimitive(second);
        });
        QTimer guard;
        connect(&guard,&QTimer::timeout,&w,[]{ if (auto* d = qobject_cast<QDialog*>(QApplication::activeModalWidget())) d->reject(); });
        guard.start(1500);
        edit->trigger(); disconnect(connection);
        QCOMPARE(c->selection(), std::optional<pt::PrimitiveId>(second));
        QCOMPARE(w.editSession().revision(), initial);
        for (int pass : {0, 1, 2, 3}) {
            QVERIFY(c->focusPrimitive(first)); c->setFocus();
            QVERIFY(edit->isEnabled());
            if (pass == 0) QTRY_VERIFY(c->hasFocus());
            bool seen = false;
            QTimer::singleShot(0,&w,[&]{
                auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!dialog || dialog->objectName() != QStringLiteral("trackEndpointDialog")) return;
                seen = true;
                auto* x = dialog->findChild<QLineEdit*>(QStringLiteral("endpointX"));
                auto* y = dialog->findChild<QLineEdit*>(QStringLiteral("endpointY"));
                auto* ok = dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
                QCOMPARE(y->text(), QStringLiteral("1000"));
                dialog->findChild<QComboBox*>()->setCurrentIndex(1);
                QCOMPARE(y->text(), QStringLiteral("1025"));
                for (const auto& invalid : {"1.5", "1000001", "1000", "1025"}) {
                    y->setText(QString::fromLatin1(invalid)); ok->click();
                    QVERIFY(dialog->isVisible()); QCOMPARE(w.editSession().revision(), initial);
                }
                x->setText(QStringLiteral("-41")); y->setText(QStringLiteral("20"));
                QVERIFY(dialog->findChild<QLabel*>(QStringLiteral("endpointMessage"))->text()
                    .contains(QStringLiteral("(1000, 1000) → (-41, 20)")));
                if (pass == 0) { dialog->reject(); return; }
                if (pass == 1) QVERIFY(c->focusPrimitive(second));
                if (pass == 2) c->setLayerVisible(1,false);
                ok->click();
            });
            if (pass == 0) QTest::keyClick(c,Qt::Key_E,Qt::ControlModifier);
            else edit->trigger();
            QApplication::processEvents(); QVERIFY2(seen, qPrintable(QString::number(pass)));
            if (pass == 2) c->setLayerVisible(1,true);
            if (pass < 3) { QCOMPARE(w.editSession().revision(), initial); QVERIFY(!w.editSession().dirty()); }
        }
        guard.stop();
        QVERIFY(!c->selection()); QVERIFY(w.editSession().dirty());
        QVERIFY(!w.saveAsFile(input)); QVERIFY(w.editSession().dirty());
        const auto output = dir.filePath(QStringLiteral("edited.pcb"));
        QVERIFY(w.saveAsFile(output)); QVERIFY(!w.editSession().dirty());
        QCOMPARE(readFile(output), header + "FT\r\n1000 1000 -41 20 12 1 1\r\n" + topTrack + endTag);
        action(w,"edit.undo")->trigger(); QVERIFY(w.editSession().dirty());
        action(w,"edit.redo")->trigger(); QVERIFY(!w.editSession().dirty());
        QVERIFY(w.inspectFile(output)); QCOMPARE(w.editSession().document()->tracks.front().end, QPointF(-41,20));
        QCOMPARE(readFile(input),raw);
        const auto bad = dir.filePath(QStringLiteral("other.pcb"));
        QVERIFY(writeFile(bad, header + "FT\r\n1 1 100 100 12 1 42\r\n" + endTag));
        QVERIFY(w.inspectFile(bad)); QVERIFY(c->focusPrimitive(first));
        QVERIFY(!edit->isEnabled()); QVERIFY(action(w,"move.track")->isEnabled());
    }

    void layerDialogRequiresVisibleTarget() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto path = dir.filePath(QStringLiteral("layer.pcb"));
        QVERIFY(writeFile(path, header + nativeTrack + endTag));
        pt::MainWindow w; QVERIFY(w.inspectFile(path)); expose(w);
        auto* c = canvas(w);
        const auto initial = w.editSession().revision();
        for (int pass : {0,1,2}) {
            QVERIFY(c->focusPrimitive({pt::PrimitiveKind::Track, 0}));
            bool seen = false;
            QTimer::singleShot(0, &w, [&] {
                auto* d = qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!d) return;
                seen = true;
                auto* choice = d->findChild<QComboBox*>();
                auto* x = d->findChild<QLineEdit*>(QStringLiteral("endpointX"));
                x->setText(QStringLiteral("-33"));
                choice->setCurrentIndex(2);
                QVERIFY(!x->isVisible());
                auto* ok = d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
                if (pass == 0) {
                    c->setLayerVisible(6, false);
                    ok->click(); QVERIFY(d->isVisible());
                    QVERIFY(d->findChild<QLabel*>(QStringLiteral("endpointMessage"))->text().contains(QStringLiteral("隐藏")));
                    d->reject(); return;
                }
                if (pass == 1) c->clearSelection();
                ok->click();
            });
            QTimer guard;
            connect(&guard,&QTimer::timeout,&w,[]{ if (auto* d = qobject_cast<QDialog*>(QApplication::activeModalWidget())) d->reject(); });
            guard.start(1500);
            action(w,"edit.track")->trigger();
            QVERIFY(seen);
            if (pass == 0) c->setLayerVisible(6,true);
            if (pass != 2) QCOMPARE(w.editSession().revision(),initial);
        }
        QCOMPARE(w.editSession().document()->tracks[0].layer,6);
        QCOMPARE(w.editSession().document()->tracks[0].start,QPointF(1000,1000));
        const auto out = dir.filePath(QStringLiteral("bottom.pcb"));
        QVERIFY(w.saveAsFile(out));
        QCOMPARE(readFile(out), header + "FT\r\n1000 1000 1000 1025 12 6 1\r\n" + endTag);
    }

    void dragEndpointSnapsAndConfirms() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto path = dir.filePath(QStringLiteral("drag.pcb"));
        const QByteArray neighbors = "FT\r\n61 41 96 41 12 6 1\r\nFT\r\n83 54 93 55 12 1 1\r\n";
        const QByteArray raw = header + "FT\r\n-100 0 100 0 12 6 1\r\n" + neighbors + endTag;
        QVERIFY(writeFile(path,raw));
        pt::MainWindow w; QVERIFY(w.inspectFile(path)); expose(w);
        auto* c = canvas(w);
        action(w,"grid.snap")->setChecked(true); action(w,"grid.endpoint")->setChecked(true);
        const auto initial = w.editSession().revision();
        for (int pass : {0,1,2}) {
            QVERIFY(c->focusPrimitive({pt::PrimitiveKind::Track,0}));
            c->setFocus(); QApplication::processEvents();
            const bool start = pass == 2;
            const auto from = c->boardToScreen(start ? QPointF(-100,0) : QPointF(100,0)).toPoint();
            const auto to = c->boardToScreen(start ? QPointF(83,54) : QPointF(61,41)).toPoint() + QPoint(1,0);
            QVERIFY(c->rect().contains(from) && c->rect().contains(to));
            QTest::mousePress(c, Qt::LeftButton, Qt::ShiftModifier,from);
            QTest::mouseMove(c,to);
            QCOMPARE(w.editSession().revision(),initial + (start ? 1 : 0));
            bool seen = false;
            QTimer guard;
            connect(&guard,&QTimer::timeout,&w,[]{ if (auto* d = qobject_cast<QDialog*>(QApplication::activeModalWidget())) d->reject(); });
            guard.start(1500);
            QTimer::singleShot(0,&w,[&]{
                auto* d = qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!d) return;
                seen = true;
                auto* choice = d->findChild<QComboBox*>();
                QVERIFY(!choice->isEnabled()); QCOMPARE(choice->currentIndex(),start ? 0 : 1);
                QCOMPARE(d->findChild<QLineEdit*>(QStringLiteral("endpointX"))->text().toInt(),start ? 75 : 61);
                QCOMPARE(d->findChild<QLineEdit*>(QStringLiteral("endpointY"))->text().toInt(),start ? 50 : 41);
                if (!pass) d->reject();
                else d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
            });
            QTest::mouseRelease(c,Qt::LeftButton,Qt::ShiftModifier,to);
            QApplication::processEvents(); QVERIFY(seen);
            QCOMPARE(w.editSession().revision(),initial + pass);
        }
        const auto out = dir.filePath(QStringLiteral("dragged.pcb"));
        QVERIFY(w.saveAsFile(out));
        QCOMPARE(readFile(out),header + "FT\r\n75 50 61 41 12 6 1\r\n" + neighbors + endTag);
        QCOMPARE(readFile(path),raw);
        action(w,"edit.undo")->trigger(); QCOMPARE(w.editSession().document()->tracks[0].start,QPointF(-100,0));
        action(w,"edit.redo")->trigger(); QVERIFY(!w.editSession().dirty());
    }

    void dragInvalidationLeavesNoPendingDrop() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto path = dir.filePath(QStringLiteral("cancel.pcb"));
        QVERIFY(writeFile(path,header + nativeTrack + topTrack + endTag));
        pt::MainWindow w; QVERIFY(w.inspectFile(path)); expose(w);
        auto* c = canvas(w);
        QSignalSpy drops(c,&pt::BoardCanvas::endpointDropped);
        QTimer guard;
        connect(&guard,&QTimer::timeout,&w,[]{ if (auto* d = qobject_cast<QDialog*>(QApplication::activeModalWidget())) d->reject(); });
        guard.start(1000);
        for (int pass : {0,1,2,3,4,5,6,7,8,9}) {
            QVERIFY(c->focusPrimitive({pt::PrimitiveKind::Track,0}));
            const auto from = c->boardToScreen({1000,1000}).toPoint();
            QTest::mousePress(c,Qt::LeftButton,Qt::ShiftModifier,from);
            auto to = from + QPoint(50,0);
            switch (pass) {
            case 0: action(w,"grid.snap")->trigger(); break;
            case 1: action(w,"grid.endpoint")->trigger(); break;
            case 2: c->zoomOut(); break;
            case 3: QVERIFY(c->focusPrimitive({pt::PrimitiveKind::Track,1})); break;
            case 4: c->setLayerVisible(1,false); c->setLayerVisible(1,true); break;
            case 5: action(w,"selection.clear")->trigger(); break;
            case 6: to = from; break;
            case 7: QVERIFY(w.inspectFile(path)); break;
            case 8: QVERIFY(w.saveAsFile(dir.filePath(QStringLiteral("during.pcb")))); break;
            case 9: to = QPoint(-10,-10); break;
            }
            QTest::mouseRelease(c,Qt::LeftButton,Qt::ShiftModifier,to);
            QCOMPARE(drops.size(),0); QVERIFY(!w.editSession().dirty());
        }
    }

    void splitDialogBindsSelectionAndRevision() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto path = dir.filePath(QStringLiteral("split.pcb"));
        const QByteArray other = "FT\r\n0 0 4 3 12 1 1\r\n";
        const auto raw = header + "FT\r\n15 10 0 0 12 6 1\r\n" + other + endTag;
        QVERIFY(writeFile(path,raw));
        pt::MainWindow w; QVERIFY(w.inspectFile(path)); expose(w);
        auto* c = canvas(w);
        auto* split = action(w,"move.break");
        QCOMPARE(split->shortcutContext(),Qt::WidgetShortcut);
        QVERIFY(c->actions().contains(split)); QVERIFY(!split->isEnabled());
        const pt::PrimitiveId first{pt::PrimitiveKind::Track,0}, second{pt::PrimitiveKind::Track,1};
        QVERIFY(c->focusPrimitive(second)); QVERIFY(!split->isEnabled());
        QVERIFY(c->focusPrimitive(first)); QVERIFY(split->isEnabled());
        const auto initial = w.editSession().revision();
        QTimer guard;
        connect(&guard,&QTimer::timeout,&w,[]{ if (auto* d = qobject_cast<QDialog*>(QApplication::activeModalWidget())) d->reject(); });
        guard.start(1500);
        const auto reenter = connect(&w, &pt::MainWindow::commandInvoked, &w, [&](const QString& id) {
            if (id == QStringLiteral("move.break")) c->focusPrimitive(second);
        });
        split->trigger(); disconnect(reenter);
        QCOMPARE(c->selection(),std::optional<pt::PrimitiveId>(second));
        for (int pass : {0,1,2,3,4}) {
            QVERIFY(c->focusPrimitive(first)); QVERIFY(split->isEnabled());
            bool seen = false;
            QTimer::singleShot(0,&w,[&] {
                auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!dialog || dialog->objectName() != QStringLiteral("splitTrackDialog")) return;
                seen = true;
                auto* x = dialog->findChild<QLineEdit*>(QStringLiteral("splitX"));
                auto* y = dialog->findChild<QLineEdit*>(QStringLiteral("splitY"));
                auto* ok = dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
                QCOMPARE(x->text(),QStringLiteral("9")); QCOMPARE(y->text(),QStringLiteral("6"));
                QVERIFY(ok->isEnabled());
                x->setText(QStringLiteral("6.25")); QVERIFY(!ok->isEnabled());
                x->setText(QStringLiteral("6")); QVERIFY(!ok->isEnabled());
                y->setText(QStringLiteral("4")); QVERIFY(ok->isEnabled());
                const auto message = dialog->findChild<QLabel*>(QStringLiteral("splitMessage"))->text();
                QVERIFY(message.contains(QStringLiteral("(15, 10) → (6, 4)")));
                QVERIFY(message.contains(QStringLiteral("(6, 4) → (0, 0)")));
                if (pass == 0) { dialog->reject(); return; }
                if (pass == 1) QVERIFY(c->focusPrimitive(second));
                if (pass == 2) c->setLayerVisible(6,false);
                if (pass == 3) QVERIFY(w.saveAsFile(dir.filePath(QStringLiteral("during.pcb"))));
                ok->click();
            });
            if (pass == 0) QTest::keyClick(c,Qt::Key_B,Qt::ControlModifier);
            else split->trigger();
            QApplication::processEvents(); QVERIFY(seen);
            if (pass == 2) c->setLayerVisible(6,true);
            if (pass != 4) { QCOMPARE(w.editSession().revision(),initial); QVERIFY(!w.editSession().dirty()); }
        }
        QCOMPARE(w.editSession().revision(),initial+1);
        QCOMPARE(w.editSession().document()->tracks.size(),3);
        QVERIFY(!c->selection()); QVERIFY(!split->isEnabled());
        QVERIFY(!w.saveAsFile(path)); QVERIFY(w.editSession().dirty());
        const auto output = dir.filePath(QStringLiteral("out.pcb"));
        QVERIFY(w.saveAsFile(output));
        QCOMPARE(readFile(output),header + "FT\r\n15 10 6 4 12 6 1\r\n" + other + "FT\r\n6 4 0 0 12 6 1\r\n" + endTag);
        QCOMPARE(readFile(path),raw);
        action(w,"edit.undo")->trigger(); QCOMPARE(w.editSession().document()->tracks.size(),2);
        QVERIFY(!w.editSession().canUndo()); QVERIFY(w.editSession().dirty());
        action(w,"edit.redo")->trigger(); QVERIFY(!w.editSession().dirty());
        QVERIFY(w.inspectFile(output)); QVERIFY(c->focusPrimitive(first)); QVERIFY(split->isEnabled());
    }

    void newDrawSaveReopen() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        pt::MainWindow w; expose(w);
        auto* c = canvas(w);
        QTest::keyClick(c, Qt::Key_N, Qt::ControlModifier);
        const auto original = w.editSession().original();
        QVERIFY(original && original->filePath.isEmpty());
        QCOMPARE(original->sourceBytes, header + endTag);
        QVERIFY(w.windowTitle().contains(QStringLiteral("未命名")));
        QVERIFY(!w.editSession().dirty()); QVERIFY(!w.editSession().canUndo());
        QVERIFY(action(w,"place.track")->isEnabled());
        QVERIFY(!action(w,"file.save")->isEnabled());
        const auto empty = dir.filePath(QStringLiteral("空板.pcb"));
        QVERIFY(w.saveAsFile(empty)); QCOMPARE(readFile(empty), header + endTag);
        useParameters(w, [&]{ QTest::keyClick(c, Qt::Key_F3); }, [&](QDialog& dialog){
            auto* grid = dialog.findChild<QCheckBox*>(QStringLiteral("trackGridSnap"));
            QVERIFY(grid && !grid->isChecked()); grid->click();
            dialog.findChild<QCheckBox*>(QStringLiteral("trackEndpointSnap"))->click();
            acceptLayer(dialog, 1);
        });
        QVERIFY(action(w,"grid.snap")->isChecked());
        const auto click = [c](QPointF p) {
            QTest::mouseClick(c, Qt::LeftButton, Qt::NoModifier, c->boardToScreen(p).toPoint());
        };
        auto* confirm = w.findChild<QPushButton*>(QStringLiteral("trackPlacementCommit"));
        click({-97, 3}); click({101, -1});
        QCOMPARE(w.trackPlacement().startPoint(), std::optional<QPointF>({-100, 0}));
        QCOMPARE(w.trackPlacement().previewEndPoint(), std::optional<QPointF>({100, 0}));
        QVERIFY(confirm->isEnabled()); QVERIFY(!w.editSession().dirty());
        QTest::mouseMove(c, c->boardToScreen({220, 52}).toPoint());
        QCOMPARE(w.trackPlacement().previewEndPoint(), std::optional<QPointF>({100, 0}));
        action(w,"grid.endpoint")->trigger();
        QVERIFY(!confirm->isEnabled()); QVERIFY(!w.trackPlacement().previewEndPoint());
        click({101, 1}); click({-101, 0});
        QVERIFY(!confirm->isEnabled()); QVERIFY(!w.editSession().dirty());
        click({101, 1}); confirm->click(); checkIdle(w);
        QVERIFY(w.editSession().dirty()); QVERIFY(!w.saveAsFile(empty));
        const auto output = dir.filePath(QStringLiteral("新板 1.pcb"));
        QVERIFY(w.saveAsFile(output)); QVERIFY(!w.editSession().dirty());
        QVERIFY(w.windowTitle().contains(QStringLiteral("新板 1.pcb")));
        QCOMPARE(readFile(output), header + "FT\r\n-100 0 100 0 12 1 1\r\n" + endTag);
        QCOMPARE(readFile(empty), header + endTag);
        action(w,"edit.undo")->trigger(); QVERIFY(w.editSession().dirty());
        action(w,"edit.redo")->trigger(); QVERIFY(!w.editSession().dirty());
        QVERIFY(w.inspectFile(output)); QVERIFY(!w.editSession().canUndo());
        QVERIFY(action(w,"place.track")->isEnabled());
        QCOMPARE(w.editSession().document()->tracks.size(), 1);
    }

    void newBoardRespectsDiscardAndReentry() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto input = dir.filePath(QStringLiteral("input.pcb"));
        QVERIFY(writeFile(input, header + nativeTrack + endTag));
        pt::MainWindow w; expose(w);
        QTest::keyClick(canvas(w), Qt::Key_F);
        auto* file = w.findChild<QMenu*>(QStringLiteral("menu.F"));
        QTRY_VERIFY(file->isVisible()); QTest::keyClick(file, Qt::Key_N);
        QTRY_VERIFY(w.editSession().original());
        QVERIFY(w.beginTrackPlacement(12,6));
        QVERIFY(w.pickTrackPlacementPoint({0,0})); QVERIFY(w.pickTrackPlacementPoint({0,10}));
        const auto board = w.editSession().document();
        bool canceled = false;
        QTimer::singleShot(0, &w, [&]{
            if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                action(w,"file.new")->trigger(); box->reject(); canceled = true;
            }
        });
        action(w,"file.new")->trigger(); QVERIFY(canceled);
        QCOMPARE(w.editSession().document(), board); QVERIFY(w.editSession().dirty());
        QVERIFY(w.saveAsFile(dir.filePath(QStringLiteral("output.pcb"))));
        connect(&w, &pt::MainWindow::commandInvoked, &w, [&](const QString& id) {
            if (id == QStringLiteral("file.new")) w.requestOpenFile(input);
        });
        action(w,"file.new")->trigger(); QVERIFY(!action(w,"file.new")->isEnabled());
        QCOMPARE(w.editSession().document(), board);
        QTRY_VERIFY(action(w,"file.new")->isEnabled());
        QCOMPARE(w.editSession().original()->sourceBytes, header + nativeTrack + endTag);
    }

    void officialEntryAndSave_data() {
        QTest::addColumn<int>("entry"); QTest::addColumn<QByteArray>("body");
        QTest::addColumn<QByteArray>("added"); QTest::addColumn<int>("layer");
        QTest::newRow("EMPTY-菜单鼠标") << 0 << QByteArray() << nativeTrack << 1;
        QTest::newRow("N-F3") << 1 << nativeTrack << topTrack << 1;
        QTest::newRow("MIXED-P-T") << 2 << (nativeTrack + topTrack + bottomTrack) << bottomTrack << 6;
    }
    void officialEntryAndSave() {
        QFETCH(int, entry); QFETCH(int, layer); QFETCH(QByteArray, body); QFETCH(QByteArray, added);
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto input = dir.filePath(QStringLiteral("INPUT.PCB"));
        const auto output = dir.filePath(QStringLiteral("OUTPUT.PCB"));
        const auto raw = header + body + endTag;
        if (!entry) QCOMPARE(raw.size(), 20);
        QVERIFY(writeFile(input, raw));
        pt::MainWindow w; QVERIFY(w.inspectFile(input)); expose(w);
        const auto original = w.editSession().original();
        auto* place = action(w, "place.track");
        QVERIFY(pt::trackPlacementUserEntryAvailable());
        QVERIFY(place->isEnabled()); QVERIFY(place->text().contains(QStringLiteral("12 mil")));
        QCOMPARE(place->shortcutContext(), Qt::WidgetShortcut);
        QVERIFY(canvas(w)->actions().contains(place)); QVERIFY(placeMenu(w)->actions().contains(place));
        QSignalSpy invoked(&w, &pt::MainWindow::commandInvoked);
        useParameters(w, [&] {
            if (entry == 1) QTest::keyClick(canvas(w), Qt::Key_F3);
            else if (entry == 0) {
                auto* bar = w.menuBar();
                QTest::mouseClick(bar, Qt::LeftButton, Qt::NoModifier,
                                  bar->actionGeometry(placeMenu(w)->menuAction()).center());
                QVERIFY(placeMenu(w)->isVisible());
                QTest::mouseClick(placeMenu(w), Qt::LeftButton, Qt::NoModifier, placeMenu(w)->actionGeometry(place).center());
            } else {
                QTest::keyClick(canvas(w), Qt::Key_P); QVERIFY(placeMenu(w)->isVisible());
                QTest::keyClick(placeMenu(w), Qt::Key_T);
            }
        }, [&](QDialog& dialog) {
            auto* width = dialog.findChild<QLineEdit*>(QStringLiteral("trackWidth"));
            QCOMPARE(width->text(), QStringLiteral("12")); QVERIFY(width->isReadOnly());
            QVERIFY(dialog.findChild<QLineEdit*>(QStringLiteral("trackLayer"))->text().isEmpty());
            acceptLayer(dialog, layer);
        });
        QCOMPARE(invoked.size(), 1); QCOMPARE(invoked.first().first().toString(), QStringLiteral("place.track"));
        QCOMPARE(w.trackPlacement().state(), pt::TrackPlacementState::WaitingForStart);
        if (entry == 2) { setPanelPoint(w,1200,1000); setPanelPoint(w,1250,1000); }
        else { const auto x = entry ? 1100 : 1000; setPanelPoint(w,x,1000); setPanelPoint(w,x,1025); }
        QVERIFY(!w.editSession().dirty());
        w.findChild<QPushButton*>(QStringLiteral("trackPlacementCommit"))->click(); checkIdle(w);
        const auto document = w.editSession().document();
        const auto created = document->tracks.last();
        QCOMPARE(created.identity, pt::TrackIdentity::created(1)); QCOMPARE(created.width,12); QCOMPARE(created.layer,layer);
        QVERIFY(!created.extra); QVERIFY(w.editSession().dirty()); QVERIFY(place->isEnabled());
        QVERIFY(!pt::LegacyPcbWriter::prepare(*original, *document).succeeded());
        QString error;
        QVERIFY(!w.saveAsFile(input, &error)); QVERIFY(!error.isEmpty()); QVERIFY(w.editSession().dirty());
        if (entry == 0) {
            bool selected = false;
            QTimer::singleShot(0, &w, [&] {
                auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
                if (!dialog) return;
                dialog->selectFile(output);
                selected = QMetaObject::invokeMethod(dialog, "accept", Qt::DirectConnection);
                if (dialog->isVisible()) dialog->reject();
            });
            action(w, "file.save_as")->trigger(); QVERIFY(selected);
        } else {
            QVERIFY2(w.saveAsFile(output, &error), qPrintable(error));
        }
        QVERIFY(!w.editSession().dirty()); QCOMPARE(w.editSession().document(), document);
        QCOMPARE(readFile(output), header + body + added + endTag); QCOMPARE(readFile(input), raw);
        QVERIFY(!document->tracks.last().extra);
        action(w,"edit.undo")->trigger(); QVERIFY(w.editSession().dirty()); QVERIFY(place->isEnabled());
        QVERIFY(!w.saveAsFile(output, &error)); QVERIFY(w.editSession().dirty());
        action(w,"edit.redo")->trigger(); QVERIFY(!w.editSession().dirty());
        QCOMPARE(w.editSession().document()->tracks.last().identity, created.identity);
        QVERIFY(!w.saveAsFile(output, &error)); QVERIFY(!w.editSession().dirty());
        QCOMPARE(readFile(output), header + body + added + endTag);
        const auto index = document->tracks.size() - 1;
        QVERIFY(canvas(w)->focusPrimitive({pt::PrimitiveKind::Track,index}));
        QVERIFY(w.moveSelectedTrack({1,-1})); QCOMPARE(w.editSession().document()->tracks.last().identity,created.identity);
        QCOMPARE(w.editSession().document()->tracks.last().start,created.start + QPointF(1,-1));
        QVERIFY(canvas(w)->focusPrimitive({pt::PrimitiveKind::Track,index}));
        QVERIFY(w.deleteSelectedTrack()); QCOMPARE(w.editSession().document()->tracks.size(), index);
        action(w,"edit.undo")->trigger(); QCOMPARE(w.editSession().document()->tracks.last().identity,created.identity);
        action(w,"edit.redo")->trigger(); QCOMPARE(w.editSession().document()->tracks.size(), index);
        action(w,"edit.undo")->trigger(); action(w,"edit.undo")->trigger(); QVERIFY(!w.editSession().dirty());
        pt::MainWindow reopened; QVERIFY(reopened.inspectFile(output)); QVERIFY(action(reopened,"place.track")->isEnabled());
        const auto loaded = reopened.editSession().document()->tracks.last();
        QCOMPARE(loaded.start,created.start); QCOMPARE(loaded.end,created.end);
        QCOMPARE(loaded.width,created.width); QCOMPARE(loaded.layer,created.layer);
        QCOMPARE(loaded.identity,pt::TrackIdentity::loaded(2 + 2*index)); QCOMPARE(loaded.extra,std::optional<int>(1));
    }

    void panelEndpointSurvivesCanvasMotion_data() {
        QTest::addColumn<int>("layer"); QTest::addColumn<int>("operation");
        for (int layer : {1,6}) for (int operation : {0,1,2,3})
            QTest::newRow(qPrintable(QStringLiteral("layer-%1-case-%2").arg(layer).arg(operation))) << layer << operation;
    }
    void panelEndpointSurvivesCanvasMotion() {
        QFETCH(int,layer); QFETCH(int,operation);
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto input=dir.filePath(QStringLiteral("INPUT.PCB"));
        const auto raw=header+nativeTrack+topTrack+endTag;
        QVERIFY(writeFile(input,raw));
        pt::MainWindow w; QVERIFY(w.inspectFile(input)); expose(w);
        auto* c=canvas(w);
        auto* commit=w.findChild<QPushButton*>(QStringLiteral("trackPlacementCommit"));
        auto* status=w.findChild<QLabel*>(QStringLiteral("trackPlacementStatus"));
        const auto revision=w.editSession().revision();
        useParameters(w,[&]{QTest::keyClick(c,Qt::Key_F3);},[&](QDialog& dialog){acceptLayer(dialog,layer);});
        setPanelPoint(w,1000,1000); setPanelPoint(w,1030,1010);
        c->centerOn({1050,1015});
        const auto send=[&](QEvent::Type type,QPointF target) {
            const auto screen=c->boardToScreen(target);
            const auto button=type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
            QMouseEvent event(type,screen,c->mapToGlobal(screen),button,button,Qt::NoModifier);
            QApplication::sendEvent(c,&event);
        };
        if (operation==1) send(QEvent::MouseButtonPress,{1050,1012.5});
        else send(QEvent::MouseMove,{1050,1015});
        QCOMPARE(w.trackPlacement().previewEndPoint(),std::optional<QPointF>({1030,1010}));
        QVERIFY(status->text().contains(QStringLiteral("预览终点：(1030, 1010)")));
        QVERIFY(commit->isEnabled()); QCOMPARE(w.editSession().revision(),revision);
        if (operation==2) send(QEvent::MouseButtonPress,{1050,1015});
        else if (operation==3) {
            c->setLayerVisible(layer,false); checkIdle(w); c->setLayerVisible(layer,true);
            QVERIFY(!w.editSession().canUndo()); QVERIFY(!commit->isEnabled());
            QVERIFY(w.beginTrackPlacement(12,layer)); QVERIFY(w.setTrackPlacementStart({1000,1000}));
            send(QEvent::MouseMove,{1050,1015}); QVERIFY(commit->isEnabled()); commit->click();
        } else commit->click();
        checkIdle(w); QCOMPARE(w.editSession().revision(),revision+1);
        const auto& added=w.editSession().document()->tracks.last();
        QCOMPARE(added.end,operation>=2 ? QPointF(1050,1015) : QPointF(1030,1010));
        QCOMPARE(added.layer,layer); QCOMPARE(added.identity,pt::TrackIdentity::created(1));
        action(w,"edit.undo")->trigger(); QVERIFY(!w.editSession().dirty());
        QCOMPARE(readFile(input),raw);
    }

    void editingPanelInvalidatesPreviewUntilExplicitPick() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto input = dir.filePath(QStringLiteral("INPUT.PCB"));
        QVERIFY(writeFile(input, header + nativeTrack + endTag));
        pt::MainWindow w; QVERIFY(w.inspectFile(input)); expose(w);
        useParameters(w, [&] { QTest::keyClick(canvas(w), Qt::Key_F3); },
                      [](QDialog& dialog) { acceptLayer(dialog, 1); });
        const auto revision = w.editSession().revision();
        auto* commit = w.findChild<QPushButton*>(QStringLiteral("trackPlacementCommit"));
        auto* pick = w.findChild<QPushButton*>(QStringLiteral("trackPointPick"));
        auto* y = w.findChild<QLineEdit*>(QStringLiteral("trackPointY"));
        setPanelPoint(w, 1000, 1000);
        setPanelPoint(w, 1000, 1010);
        QVERIFY(commit->isEnabled());
        y->setText(QStringLiteral("1010.5"));
        pick->click();
        QVERIFY(!commit->isEnabled());
        for (const QPointF p : {QPointF(1000, 1012.5), QPointF(1000, 1025)}) {
            auto* c = canvas(w);
            const auto screen = c->boardToScreen(p);
            QMouseEvent move(QEvent::MouseMove, screen, c->mapToGlobal(screen),
                             Qt::NoButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(c, &move);
            QVERIFY(!commit->isEnabled());
            QVERIFY(!w.trackPlacement().previewEndPoint());
            QVERIFY(!w.commitTrackPlacement());
        }
        QCOMPARE(w.editSession().revision(), revision);
        QVERIFY(!w.editSession().dirty()); QVERIFY(!w.editSession().canUndo());
        QCOMPARE(w.trackPlacement().startPoint(), std::optional<QPointF>({1000,1000}));
        y->setText(QStringLiteral("1020"));
        QVERIFY(!commit->isEnabled());
        pick->click(); QVERIFY(commit->isEnabled());
        w.findChild<QLineEdit*>(QStringLiteral("trackPointX"))->setText(QStringLiteral("1001"));
        QVERIFY(!commit->isEnabled()); QVERIFY(!w.commitTrackPlacement());
        pick->click(); commit->click(); checkIdle(w);
        const auto created = w.editSession().document()->tracks.last();
        QCOMPARE(created.identity, pt::TrackIdentity::created(1));
        QCOMPARE(created.end, QPointF(1001,1020));
        action(w, "edit.undo")->trigger(); QVERIFY(!w.editSession().dirty());
        QCOMPARE(readFile(input), header + nativeTrack + endTag);

        QVERIFY(w.beginTrackPlacement(12, 1));
        setPanelPoint(w, 1000, 1000);
        y->setText(QStringLiteral("1002.5"));
        QVERIFY(!w.pickTrackPlacementPoint({1000, 1002.5}));
        QVERIFY(!commit->isEnabled());
        QVERIFY(w.pickTrackPlacementPoint({1000, 1003})); checkIdle(w);
        QCOMPARE(w.editSession().document()->tracks.last().end, QPointF(1000,1003));
    }

    void textImeParametersAndPreviewCancellation() {
        QTemporaryDir dir; const auto input = dir.filePath(QStringLiteral("EMPTY.PCB"));
        QVERIFY(writeFile(input,header+endTag)); pt::MainWindow w; QVERIFY(w.inspectFile(input)); expose(w);
        auto* place = action(w,"place.track");
        auto* text = new QLineEdit(&w);
        text->move(12,80); text->show(); text->setFocus(); QCOMPARE(QApplication::focusWidget(), text);
        QSignalSpy invoked(&w,&pt::MainWindow::commandInvoked);
        QInputMethodEvent preedit(QStringLiteral("拼音"), {}); QApplication::sendEvent(text,&preedit);
        QTest::keyClick(text, Qt::Key_F3); QTest::keyClick(text, Qt::Key_P); QTest::keyClick(text, Qt::Key_T);
        QInputMethodEvent commit; commit.setCommitString(QStringLiteral("测试")); QApplication::sendEvent(text,&commit);
        QVERIFY(text->text().contains(QStringLiteral("测试"))); QVERIFY(text->text().contains(QStringLiteral("pt")));
        QVERIFY(!placeMenu(w)->isVisible()); QCOMPARE(invoked.size(),0); text->hide();
        const auto doc = w.editSession().document(); const auto revision = w.editSession().revision();
        useParameters(w, [&] { place->trigger(); }, [&](QDialog& dialog) {
            auto* buttons = dialog.findChild<QDialogButtonBox*>();
            auto* message = dialog.findChild<QLabel*>(QStringLiteral("trackPlacementParametersMessage"));
            buttons->button(QDialogButtonBox::Ok)->click(); QVERIFY(dialog.isVisible());
            QVERIFY(message->text().contains(QStringLiteral("明确选择")));
            acceptLayer(dialog,2); QVERIFY(dialog.isVisible());
            canvas(w)->setLayerVisible(6,false); acceptLayer(dialog,6); QVERIFY(dialog.isVisible());
            buttons->button(QDialogButtonBox::Cancel)->click();
        });
        QVERIFY(place->isEnabled()); checkIdle(w);
        useParameters(w, [&] { place->trigger(); }, [&](QDialog& dialog) { acceptLayer(dialog,1); });
        QVERIFY(!w.setTrackPlacementStart({0.5,1})); QVERIFY(!w.setTrackPlacementStart({1000001,0}));
        QVERIFY(w.setTrackPlacementStart({1000000,-1000000}));
        QVERIFY(!w.previewTrackPlacementEnd({1000000,-1000000}));
        QVERIFY(w.previewTrackPlacementEnd({999999,-1000000}));
        QTest::keyClick(canvas(w),Qt::Key_Escape); checkIdle(w);
        QCOMPARE(w.editSession().document(),doc); QCOMPARE(w.editSession().revision(),revision);
        QVERIFY(!w.editSession().dirty()); QVERIFY(!w.editSession().canUndo());
    }

    void visibleAvailabilityAndBoardLoad() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto compatible = dir.filePath(QStringLiteral("N.PCB"));
        const auto missing = dir.filePath(QStringLiteral("MISSING.PCB"));
        QVERIFY(writeFile(compatible,header+nativeTrack+endTag));
        pt::MainWindow w; expose(w);
        auto* label = availability(w);
        QVERIFY(label);
        QVERIFY(label->isVisible());
        QCOMPARE(label->accessibleName(),QStringLiteral("新增自由走线状态"));
        QCOMPARE(label->textFormat(),Qt::PlainText);
        QVERIFY(label->wordWrap());
        QCOMPARE(label->focusPolicy(),Qt::NoFocus);
        auto* info = w.findChild<QPlainTextEdit*>(QStringLiteral("fileInfoText"));
        QVERIFY(info && info->isReadOnly());
        QCOMPARE(label->parentWidget(),info->parentWidget());
        QVERIFY(label->geometry().bottom() < info->geometry().top());
        QVERIFY(info->toPlainText().contains(QStringLiteral("尚未打开文件")));
        checkUnavailable(w,QStringLiteral("先载入"));
        QVERIFY(!w.inspectFile(missing));
        QVERIFY(info->toPlainText().contains(QStringLiteral("探测失败")));
        QVERIFY(w.statusBar()->currentMessage().contains(QStringLiteral("读取失败")));
        checkUnavailable(w,QStringLiteral("先载入"));

        QSignalSpy loaded(&w,&pt::MainWindow::boardLoadFinished);
        w.requestOpenFile(compatible);
        checkUnavailable(w,QStringLiteral("正在读取"));
        QVERIFY(w.statusBar()->currentMessage().contains(QStringLiteral("正在后台读取板图")));
        QTRY_COMPARE(loaded.size(),1);
        QVERIFY(loaded.last().first().toBool());
        QVERIFY(action(w,"place.track")->isEnabled());
        const auto available = label->text();
        QCOMPARE(available,QStringLiteral("新增自由走线：可用（12 mil；须明确选择可见顶层或底层）"));
        const auto original = w.editSession().original();
        const auto summary = info->toPlainText();
        QVERIFY(summary.contains(QStringLiteral("当前工作副本")));
        QVERIFY(summary.contains(original->sha256));
        QVERIFY(summary.contains(QStringLiteral("N.PCB")));

        // 焦点更新及读取失败都应保留原信息的内容、选区和滚动位置。
        auto cursor = info->textCursor();
        cursor.setPosition(2);
        cursor.setPosition(6,QTextCursor::KeepAnchor);
        info->setTextCursor(cursor);
        auto* scroll = info->verticalScrollBar();
        scroll->setValue(scroll->maximum());
        const int scrollValue = scroll->value();
        QSignalSpy changed(info,&QPlainTextEdit::textChanged);
        info->setFocus(); canvas(w)->setFocus();
        w.requestOpenFile(missing);
        checkUnavailable(w,QStringLiteral("正在读取"));
        QTRY_COMPARE(loaded.size(),2);
        QVERIFY(!loaded.last().first().toBool());
        QCOMPARE(w.editSession().original(),original);
        QCOMPARE(label->text(),available);
        QVERIFY(action(w,"place.track")->isEnabled());
        QVERIFY(w.statusBar()->currentMessage().contains(QStringLiteral("读取失败")));
        QCOMPARE(changed.size(),0);
        QCOMPARE(info->toPlainText(),summary);
        QCOMPARE(info->textCursor().position(),cursor.position());
        QCOMPARE(info->textCursor().anchor(),cursor.anchor());
        QCOMPARE(scroll->value(),scrollValue);
        QVERIFY(label->isVisible());

        action(w,"file.close")->trigger();
        QVERIFY(!w.editSession().original());
        QVERIFY(info->toPlainText().contains(QStringLiteral("尚未打开文件")));
        checkUnavailable(w,QStringLiteral("先载入"));
    }

    void loadingOwnsStatusWhenPlacementParametersExpire() {
        QTemporaryDir dir;
        const auto source=dir.filePath(QStringLiteral("N.PCB"));
        QVERIFY(writeFile(source,header+nativeTrack+endTag));
        pt::MainWindow w; expose(w);
        QVERIFY(w.inspectFile(source));
        auto* place=action(w,"place.track");
        QSignalSpy messages(w.statusBar(),&QStatusBar::messageChanged);
        QSignalSpy loaded(&w,&pt::MainWindow::boardLoadFinished);
        QString busy;
        useParameters(w,[&]{place->trigger();},[&](QDialog& dialog){
            // 在参数确认的同步回调里接管；检验消息顺序，不靠磁盘速度控制结果。
            connect(&dialog,&QDialog::accepted,&w,[&]{
                w.requestOpenFile(source);
                busy=w.statusBar()->currentMessage();
            });
            acceptLayer(dialog,1);
        });
        QVERIFY(busy.startsWith(QStringLiteral("正在后台读取板图")));
        checkIdle(w);
        QTRY_COMPARE(loaded.size(),1);
        QVERIFY(loaded.first().first().toBool());
        const auto index=messages.indexOf({busy});
        QVERIFY(index>=0 && index+1<messages.size());
        QCOMPARE(messages.at(index+1).first().toString(),QString());
        QVERIFY(place->isEnabled());
        QVERIFY(!w.editSession().dirty());
        QVERIFY(!w.editSession().canUndo());
    }

    void cachedSourceAndStaleParameters() {
        QTemporaryDir dir; const auto source = dir.filePath(QStringLiteral("EMPTY.PCB"));
        const auto compatible = dir.filePath(QStringLiteral("N.PCB"));
        const auto unsupported = dir.filePath(QStringLiteral("LF.PCB"));
        const auto missing = dir.filePath(QStringLiteral("MISSING.PCB"));
        QVERIFY(writeFile(source,header+endTag)); QVERIFY(writeFile(compatible,header+nativeTrack+endTag));
        QVERIFY(writeFile(unsupported,QByteArray(header+nativeTrack+endTag).replace("\r\n","\n")));
        pt::MainWindow w; expose(w); auto* place = action(w,"place.track");
        QVERIFY(!place->isEnabled()); QVERIFY(place->toolTip().contains(QStringLiteral("先载入")));
        // 直接发动作信号，验证执行路径并不依赖灰置动作拦截调用。
        QVERIFY(QMetaObject::invokeMethod(place,"triggered",Qt::DirectConnection,Q_ARG(bool,false)));
        QVERIFY(w.statusBar()->currentMessage().contains(QStringLiteral("先载入")));
        QVERIFY(w.inspectFile(source)); QVERIFY(place->isEnabled());
        const auto original = w.editSession().original(); const auto revision = w.editSession().revision();
        QSignalSpy loaded(&w,&pt::MainWindow::boardLoadFinished);
        useParameters(w,[&] { place->trigger(); },[&](QDialog& dialog) {
            w.requestOpenFile(missing); QVERIFY(!place->isEnabled());
            QVERIFY(place->toolTip().contains(QStringLiteral("正在读取")));
            QTRY_COMPARE(loaded.size(),1); QCOMPARE(loaded.first().first().toBool(),false);
            // 原文档和修订未变，仍必须由读取代次拒绝过期的参数结果。
            QCOMPARE(w.editSession().original(),original); QCOMPARE(w.editSession().revision(),revision);
            acceptLayer(dialog,1);
        });
        checkIdle(w); QVERIFY(place->isEnabled());
        QVERIFY(w.statusBar()->currentMessage().contains(QStringLiteral("读取状态已变化")));
        useParameters(w,[&] { place->trigger(); },[&](QDialog& dialog) {
            QVERIFY(w.inspectFile(compatible)); acceptLayer(dialog,1);
        });
        checkIdle(w); QVERIFY(place->isEnabled()); QVERIFY(w.editSession().original() != original);
        const auto compatibleOriginal = w.editSession().original(); const auto beforeEdit = w.editSession().revision();
        useParameters(w,[&] { place->trigger(); },[&](QDialog& dialog) {
            QVERIFY(canvas(w)->focusPrimitive({pt::PrimitiveKind::Track,0}));
            QVERIFY(w.moveSelectedTrack({1,2})); action(w,"edit.undo")->trigger();
            QCOMPARE(w.editSession().original(),compatibleOriginal); QVERIFY(w.editSession().revision() != beforeEdit);
            QVERIFY(!w.editSession().dirty()); acceptLayer(dialog,1);
        });
        checkIdle(w); QVERIFY(w.statusBar()->currentMessage().contains(QStringLiteral("板图或读取状态已变化")));
        useParameters(w,[&] { place->trigger(); },[&](QDialog& dialog) {
            connect(&dialog,&QDialog::accepted,&w,[&] { canvas(w)->setLayerVisible(1,false); });
            acceptLayer(dialog,1);
        });
        checkIdle(w); QVERIFY(w.statusBar()->currentMessage().contains(QStringLiteral("可见")));
        canvas(w)->setLayerVisible(1,true);
        useParameters(w,[&] { place->trigger(); },[&](QDialog& dialog) {
            action(w,"file.close")->trigger(); QVERIFY(!w.editSession().original()); acceptLayer(dialog,1);
        });
        checkIdle(w); QVERIFY(!place->isEnabled());
        QVERIFY(w.inspectFile(unsupported)); QVERIFY(!place->isEnabled());
        QVERIFY(place->toolTip().contains(QStringLiteral("规范 CRLF")));
        QVERIFY(!w.inspectFile(missing)); QVERIFY(!place->isEnabled());
        QVERIFY(w.inspectFile(compatible)); QVERIFY(place->isEnabled());
        useParameters(w,[&] { place->trigger(); },[&](QDialog& dialog) { acceptLayer(dialog,1); });
        QVERIFY(w.setTrackPlacementStart({1,2})); QVERIFY(w.previewTrackPlacementEnd({3,4}));
        w.requestOpenFile(unsupported); checkIdle(w); QVERIFY(!place->isEnabled());
        QTRY_COMPARE(loaded.size(),2); QCOMPARE(loaded.last().first().toBool(),true);
        QVERIFY(!place->isEnabled()); QVERIFY(!w.editSession().dirty());
    }

    void checkedLoadBindsEligibilityToBytesNotPath() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto path = dir.filePath(QStringLiteral("SAME.PCB"));
        const auto canonical = header + QByteArray("FT\r\n-1000000 0 -1000000 0 12 6 1\r\n") + endTag;
        QVERIFY(writeFile(path, canonical));
        pt::MainWindow w;
        QVERIFY(w.inspectFile(path));
        auto* place = action(w, "place.track");
        QVERIFY(place->isEnabled());
        const auto first = w.editSession().original();
        QCOMPARE(first->sourceBytes, canonical);
        QVERIFY(QFile::rename(path, dir.filePath(QStringLiteral("ORIGINAL.PCB"))));
        const auto lf = QByteArray(canonical).replace("\r\n", "\n");
        QVERIFY(writeFile(path, lf));
        QSignalSpy loaded(&w, &pt::MainWindow::boardLoadFinished);
        w.requestOpenFile(path);
        QTRY_COMPARE(loaded.size(), 1);
        QVERIFY(loaded.first().first().toBool());
        const auto second = w.editSession().original();
        QCOMPARE(second->sourceBytes, lf);
        QCOMPARE(second->filePath, first->filePath);
        QCOMPARE(place->toolTip(), pt::TrackCreationPolicy::sourceRejection(*second));
        checkUnavailable(w, QStringLiteral("规范 CRLF"));
        QVERIFY(pt::TrackCreationPolicy::sourceRejection(*first).isEmpty());
        QVERIFY(QFile::rename(path, dir.filePath(QStringLiteral("LF.PCB"))));
        w.requestOpenFile(path);
        QTRY_COMPARE(loaded.size(), 2);
        QVERIFY(!loaded.last().first().toBool());
        QCOMPARE(w.editSession().original(), second);
        checkUnavailable(w, QStringLiteral("规范 CRLF"));
        QVERIFY(writeFile(path, header + endTag));
        w.requestOpenFile(path);
        QTRY_COMPARE(loaded.size(), 3);
        QVERIFY(loaded.last().first().toBool() && place->isEnabled());
        QVERIFY(w.editSession().document()->tracks.isEmpty());
    }

    void checkedLoadDoesNotReplaceSaveValidation() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto path = dir.filePath(QStringLiteral("INPUT.PCB"));
        QVERIFY(writeFile(path, header + nativeTrack + endTag));
        const auto checked = pt::TrackCreationPolicy::readForEditing(path);
        QVERIFY(checked.read.succeeded() && checked.rejection.isEmpty());
        const auto& original = *checked.read.document;
        auto forged = original;
        ++forged.byteSize;
        QVERIFY(!pt::TrackCreationPolicy::saveRejection(forged, original).isEmpty());
        forged = original;
        forged.sha256.clear();
        QVERIFY(!pt::TrackCreationPolicy::saveRejection(forged, original).isEmpty());
        forged = original;
        ++forged.tracks[0].width;
        QVERIFY(pt::TrackCreationPolicy::sourceRejection(forged).isEmpty());
        QVERIFY(!pt::LegacyPcbWriter::prepare(forged, forged).succeeded());
    }

    void fullSimpleBoardDoesNotOfferUnwritableTrack() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto path = dir.filePath(QStringLiteral("FULL.PCB"));
        QVERIFY(writeFile(path, header + nativeTrack.repeated(199999) + endTag));
        pt::MainWindow w; QVERIFY(w.inspectFile(path));
        checkUnavailable(w, QStringLiteral("200000"));
        QVERIFY(canvas(w)->focusPrimitive({pt::PrimitiveKind::Track, 0}));
        auto* split = action(w, "move.break");
        QVERIFY(!split->isEnabled());
        pt::BoardEditSession session;
        session.reset(w.editSession().original());
        const auto full = session.document();
        QVERIFY(!session.splitTrack({pt::PrimitiveKind::Track,0},session.revision(),{1000,1010}));
        QCOMPARE(session.document(),full); QVERIFY(!session.canUndo());
        QVERIFY(action(w, "block.define")->isEnabled());
        QVERIFY(session.moveTracks({0}, session.revision(), {-1000,-1000}));
        QVERIFY(session.moveTracks({199998}, session.revision(), {-1000,-975}));
        QVERIFY(session.joinTracks({0,199998}, session.revision()));
        QCOMPARE(session.document()->tracks.size(),199998);
        QCOMPARE(session.document()->tracks[0].end,QPointF(0,50));
        QVERIFY(session.undo() && session.undo() && session.undo());
        QCOMPARE(session.document()->tracks.last().identity,full->tracks.last().identity);
        QList<qsizetype> all;
        all.reserve(full->tracks.size());
        for (qsizetype i = 0; i < full->tracks.size(); ++i) all.append(i);
        QVERIFY(session.moveTracks(all, session.revision(), {1,2}));
        QCOMPARE(session.document()->tracks.size(), 199999);
        for (const auto& track : session.document()->tracks) {
            QCOMPARE(track.start, QPointF(1001,1002));
            QCOMPARE(track.end, QPointF(1001,1027));
        }
        QVERIFY(session.undo());
        QVERIFY(!session.dirty() && !session.canUndo());
        const auto restored = session.document();
        QVERIFY(!session.copyTracks({0}, session.revision(), {1,2}));
        QCOMPARE(session.document(), restored);
        QVERIFY(session.canRedo());
        QVERIFY(session.deleteTracks({0}, session.revision()));
        const auto oneFree = session.document();
        QString reason;
        QVERIFY(!session.addPolyline({{0,0},{10,0},{20,10}}, 1, session.revision(), &reason));
        QVERIFY(reason.contains(QStringLiteral("只能再新增 1 条")));
        QCOMPARE(session.document(), oneFree);
        QVERIFY(!session.copyTracks({0,1}, session.revision(), {1,2}, &reason));
        QVERIFY(reason.contains(QStringLiteral("只能再新增 1 条")));
        QCOMPARE(session.document(), oneFree);
        QVERIFY(session.copyTracks({0}, session.revision(), {1,2}));
        QCOMPARE(session.document()->tracks.size(), 199999);
        QCOMPARE(session.document()->tracks.constLast().identity, pt::TrackIdentity::created(1));
        QVERIFY(session.deleteTracks(all, session.revision()));
        QVERIFY(session.document()->tracks.isEmpty());
        QVERIFY(session.undo());
        QCOMPARE(session.document()->tracks.size(), 199999);
        for (qsizetype i = 0; i < 199998; ++i)
            QCOMPARE(session.document()->tracks[i].identity, full->tracks[i+1].identity);
        QVERIFY(session.undo());
        QCOMPARE(session.document()->tracks.size(), 199998);
        QVERIFY(w.deleteSelectedTrack());
        auto* c = canvas(w);
        action(w,"block.define")->trigger();
        QTest::mousePress(c, Qt::LeftButton, {}, {4,4});
        QTest::mouseRelease(c, Qt::LeftButton, {}, c->rect().bottomRight() - QPoint(4,4));
        QCOMPARE(c->selectedTracks().size(), 199998);
        QVERIFY(!action(w,"block.copy")->isEnabled());
        QVERIFY(action(w,"block.copy")->statusTip().contains(QStringLiteral("只能再新增 1 条")));
        QVERIFY(action(w,"block.delete")->isEnabled());
        QVERIFY(canvas(w)->focusPrimitive({pt::PrimitiveKind::Track, 0}));
        QVERIFY(split->isEnabled());
        auto* place = action(w, "place.track");
        QVERIFY(place->isEnabled());
        action(w, "edit.undo")->trigger();
        checkUnavailable(w, QStringLiteral("200000"));
        action(w, "edit.redo")->trigger();
        QVERIFY(place->isEnabled());
        useParameters(w, [&]{place->trigger();}, [](QDialog& d){
            d.findChild<QCheckBox*>("trackPolyline")->setChecked(true);
            acceptLayer(d,1);
        });
        QVERIFY(w.pickTrackPlacementPoint({1,1}));
        QVERIFY(w.pickTrackPlacementPoint({2,2}));
        QVERIFY(w.trackPlacement().polylineFull());
        auto* x = w.findChild<QLineEdit*>("trackPointX");
        QVERIFY(x->isReadOnly() && !w.findChild<QPushButton*>("trackPointPick")->isEnabled());
        QVERIFY(!w.pickTrackPlacementPoint({3,3}));
        QVERIFY(w.findChild<QPushButton*>("trackPlacementCommit")->isEnabled());
        w.findChild<QPushButton*>("trackPolylineBack")->click();
        QVERIFY(!x->isReadOnly() && x->text() == "1");
        QVERIFY(w.pickTrackPlacementPoint({2,2}));
        QVERIFY(w.commitTrackPlacement());
        checkUnavailable(w, QStringLiteral("200000"));
        action(w, "edit.undo")->trigger();
        QVERIFY(w.beginTrackPlacement(12, 1));
        QVERIFY(w.pickTrackPlacementPoint({1, 1}));
        QVERIFY(w.pickTrackPlacementPoint({2, 2}));
        checkUnavailable(w, QStringLiteral("200000"));
        action(w, "edit.undo")->trigger();
        QVERIFY(place->isEnabled());
    }

    void unsupportedSourceStillSupportsLegacySave_data() {
        QTest::addColumn<QByteArray>("bytes");
        const auto simple = header + nativeTrack + endTag;
        // NETDEF 严格读取器只接受 ASCII 标识和元数据。
        const QByteArray net = "NETDEF\r\nGND\r\n[\r\nopaque\r\n]\r\n(\r\nU1-1\r\n)\r\n";
        const QByteArray comp = "COMP\r\nU1\r\nDIP\r\nV\r\n0 0 10 0 1 7\r\n0 0 10 0 1 7\r\n0 0 2 2 0\r\nENDCOMP\r\n";
        QTest::newRow("LF") << QByteArray(simple).replace("\r\n","\n");
        QTest::newRow("混合") << QByteArray(simple).replace("FT\r\n","FT\n");
        QTest::newRow("DOS-EOF") << (simple + '\x1a');
        QTest::newRow("末尾无换行") << simple.chopped(2);
        QTest::newRow("尾空白") << (simple + " \t\r\n");
        QTest::newRow("空行") << (header + "\r\n" + nativeTrack + endTag);
        QTest::newRow("头空白") << (" " + simple);
        QTest::newRow("标签空白") << QByteArray(simple).replace("FT\r\n","FT \r\n");
        QTest::newRow("字段空白") << QByteArray(simple).replace("1000 1000","1000\t1000");
        QTest::newRow("非规范数字") << QByteArray(simple).replace("FT\r\n1000","FT\r\n+01000");
        QTest::newRow("六字段") << QByteArray(simple).replace("12 1 1\r\n","12 1\r\n");
        QTest::newRow("extra0") << QByteArray(simple).replace("12 1 1","12 1 0");
        QTest::newRow("extra42") << QByteArray(simple).replace("12 1 1","12 1 42");
        QTest::newRow("宽度14") << QByteArray(simple).replace("12 1 1","14 1 1");
        QTest::newRow("宽度15") << QByteArray(simple).replace("12 1 1","15 1 1");
        QTest::newRow("宽度20") << QByteArray(simple).replace("12 1 1","20 1 1");
        QTest::newRow("其它层") << QByteArray(simple).replace("12 1 1","12 2 1");
        QTest::newRow("COMP") << (header + nativeTrack + comp + endTag);
        QTest::newRow("FS") << (header + nativeTrack + "FS\r\n0 0 10 0 1 7\r\nENDPCB\r\n" + endTag);
        QTest::newRow("尾部NETDEF") << (header + nativeTrack + net + endTag);
        QTest::newRow("交错NETDEF") << (header + net + nativeTrack + endTag);
    }
    void unsupportedSourceStillSupportsLegacySave() {
        QFETCH(QByteArray,bytes); QTemporaryDir dir;
        const auto input = dir.filePath(QStringLiteral("INPUT.PCB"));
        QVERIFY(writeFile(input,bytes)); pt::MainWindow w; QVERIFY(w.inspectFile(input));
        QVERIFY(!action(w,"place.track")->isEnabled());
        QVERIFY(action(w,"place.track")->toolTip().contains(QStringLiteral("规范 CRLF")));
        QVERIFY(availability(w));
        checkUnavailable(w,QStringLiteral("规范 CRLF"));
        QVERIFY(!action(w,"block.define")->isEnabled());
        QVERIFY(!action(w,"block.move")->isEnabled());
        QVERIFY(!action(w,"block.copy")->isEnabled());
        QVERIFY(!action(w,"block.delete")->isEnabled());
        QVERIFY(!action(w,"block.join")->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(action(w,"place.track"),"triggered",Qt::DirectConnection,Q_ARG(bool,false)));
        QVERIFY(w.statusBar()->currentMessage().contains(QStringLiteral("规范 CRLF")));
        const auto output = dir.filePath(QStringLiteral("OUTPUT.PCB")); QString error;
        QVERIFY(w.beginTrackPlacement(12,1)); QVERIFY(w.setTrackPlacementStart({1,2}));
        QVERIFY(w.previewTrackPlacementEnd({3,4})); QVERIFY(w.commitTrackPlacement());
        QVERIFY(!w.saveAsFile(output,&error)); QVERIFY(error.contains(QStringLiteral("规范 CRLF")));
        QVERIFY(w.editSession().dirty()); QVERIFY(!QFile::exists(output));
        action(w,"edit.undo")->trigger(); QVERIFY(!w.editSession().dirty());
        QVERIFY(canvas(w)->focusPrimitive({pt::PrimitiveKind::Track,0})); QVERIFY(w.moveSelectedTrack({1,2}));
        const auto& edits = w.editSession(); const auto moved = dir.filePath(QStringLiteral("MOVED.PCB"));
        const auto legacyMove = pt::LegacyPcbWriter::prepare(*edits.original(),*edits.document());
        QVERIFY2(w.saveAsFile(moved,&error),qPrintable(error)); QCOMPARE(readFile(moved),legacyMove.bytes);
        QVERIFY(canvas(w)->focusPrimitive({pt::PrimitiveKind::Track,0})); QVERIFY(w.deleteSelectedTrack());
        const auto legacyDelete = pt::LegacyPcbWriter::prepare(*edits.original(),*edits.document());
        QVERIFY2(w.saveAsFile(output,&error),qPrintable(error)); QCOMPARE(readFile(output),legacyDelete.bytes);
        QCOMPARE(readFile(input),bytes);
    }

    void libraryInternalPlacementAndWriterProtections() {
        QTemporaryDir dir; const auto input = dir.filePath(QStringLiteral("N.PCB"));
        const auto output = dir.filePath(QStringLiteral("REFUSED.PCB"));
        QVERIFY(writeFile(input,header+nativeTrack+endTag)); pt::MainWindow w; QVERIFY(w.inspectFile(input)); expose(w);
        auto* place = action(w,"place.track"); auto* lib = w.findChild<pt::LibraryBrowser*>();
        auto* label = availability(w); QVERIFY(label);
        const auto available = label->text();
        lib->showBrowser(); lib->activateWindow(); QTRY_VERIFY(lib->isActiveWindow());
        QVERIFY(!place->isEnabled()); QVERIFY(place->toolTip().contains(QStringLiteral("库预览")));
        checkUnavailable(w,QStringLiteral("库预览"));
        lib->hide(); w.activateWindow(); canvas(w)->setFocus(); QTRY_VERIFY(place->isEnabled());
        QCOMPARE(label->text(),available);
        QVERIFY(label->text().startsWith(QStringLiteral("新增自由走线：可用")));
        auto libSource = *w.editSession().original(); libSource.sourceContext = QStringLiteral("LIB 预览");
        QVERIFY(pt::TrackCreationPolicy::sourceRejection(libSource).contains(QStringLiteral("库预览")));
        QVERIFY(w.beginTrackPlacement(15,6)); QVERIFY(w.setTrackPlacementStart({10,20}));
        QVERIFY(w.previewTrackPlacementEnd({30,40})); QVERIFY(w.commitTrackPlacement());
        QString error;
        QVERIFY(!w.saveAsFile(output,&error)); QVERIFY(error.contains(QStringLiteral("12 mil")));
        QVERIFY(w.editSession().dirty()); QVERIFY(!QFile::exists(output));
        const auto& original = *w.editSession().original(); auto forged = *w.editSession().document();
        forged.tracks.last().width = 12; forged.tracks.last().extra = 1;
        QVERIFY(!pt::TrackCreationPolicy::saveRejection(original,forged).isEmpty());
        forged.tracks.last().extra.reset();
        // 策略不替代 writer：合法线形也不能使伪造的工作副本摘要或 Loaded 身份通过。
        forged.sha256 = QStringLiteral("伪造");
        QVERIFY(pt::TrackCreationPolicy::saveRejection(original,forged).isEmpty());
        QVERIFY(!pt::LegacyPcbWriter::saveAsWithCreated(output,original,forged,pt::TrackCreationPolicy::encoding()).succeeded());
        forged.sha256 = original.sha256; forged.tracks.first().identity = pt::TrackIdentity::loaded(999);
        QVERIFY(!pt::LegacyPcbWriter::saveAsWithCreated(output,original,forged,pt::TrackCreationPolicy::encoding()).succeeded());
        QVERIFY(!QFile::exists(output));
        const auto internal = dir.filePath(QStringLiteral("INTERNAL.PCB"));
        const pt::LegacyFreeTrackCodec::Options options{pt::LegacyFreeTrackCodec::FieldLayout::SixFields,
                                                       pt::LegacyFreeTrackCodec::LineEnding::CrLf, {}};
        QVERIFY2(w.saveAsFileWithCreated(internal,options,&error),qPrintable(error));
        const auto reopened = pt::LegacyPcbReader::readFile(internal); QVERIFY(reopened.succeeded());
        QCOMPARE(reopened.document->tracks.last().width,15); QVERIFY(!reopened.document->tracks.last().extra);
    }
};

int main(int argc, char** argv) {
    pt::test::FileDialogTestEnvironment environment;
    if (!environment.initialize(argc, argv)) return 2;
    ProductTrackCreationTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "ProductTrackCreationTests.moc"

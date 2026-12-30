#include "NativeFlow.h"
#include "ui/StudioPrint.h"
#include "application/StudioBoard.h"
#include "application/CommandCatalog.h"
#include "io/LegacyPcbInspector.h"
#include "ui/BoardCanvas.h"
#include "ui/MainWindow.h"
#include "ui/NetlistBrowser.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QScopeGuard>
#include <QTimer>
#include <QCryptographicHash>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QSet>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QtTest/QTest>

class ShellTests final : public QObject {
    Q_OBJECT
private:
    static void expose(pt::MainWindow& window) {
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(QTest::qWaitForWindowActive(&window));
    }

    static void addKey(QDialog* dialog,const QString& trigger,const QString& body) {
        QTimer::singleShot(0,dialog,[dialog,trigger,body] {
            auto* edit=dialog->findChild<QDialog*>("keyEditor");
            QVERIFY(edit);
            auto cancel=qScopeGuard([&] { if (edit->isVisible()) edit->reject(); });
            edit->findChild<QLineEdit*>("legacyName")->setText(trigger);
            edit->findChild<QLineEdit*>("legacyTrigger")->setText(trigger);
            edit->findChild<QPlainTextEdit*>("legacyInput")->setPlainText(body);
            edit->findChild<QPushButton*>("commitLegacy")->click();
        });
        dialog->findChild<QPushButton*>("boardKeyNew")->click();
    }

    static QByteArray artworkFrame() {
        // ENDPCB 是丝印正文，不是结束记录；混合换行、正号和前导零都须原样保留。
        return "PCB FILE 4\nFT\r\n+0000 0 2000 0 8 11\r\nFT\n2000 0 2000 1400 8 11\n"
               "FT\n2000 1400 0 1400 8 11\nFT\n0 1400 0 0 8 11\nFT\r\n100 100 1000 100 012 1 0\r\n"
               "FS\n80 1100 60 0 6 7\nENDPCB\n";
    }

    static QByteArray jumpStrings() {
        return "PCB FILE 4\nFT\n0 0 300 100 12 1\n"
               "FS\n110 310 60 0 6 7\nRef:A\nFS\n-240 170 60 17 6 8\nREF:A\n"
               "FS\n10 40 60 0 6 7\nRef:AB\nFS\n0 0 60 0 6 7\n   \n"
               "COMP\nU1\nDIP\nRef:A\n60 130 60 0 6 7\n80 160 60 0 6 7\n50 100 2 1 1\n"
               "CS\n360 280 60 0 6 7\n<b>R1</b>\nENDCOMP\nENDPCB\n";
    }

    static QByteArray jumpPads() {
        return "PCB FILE 4\nFT\n0 0 300 100 12 1\nFV\n50 50 60 20\n"
               "FP\n-240 170 60 50 2 0 0 6\nR-1-A:2\nFP\n250 80 60 50 2 0 0 1\n\n"
               "COMP\nR-1\nDIP\nTEST\n0 0 60 0 6 7\n0 0 60 0 6 7\n100 200 2 2 1\n"
               "CP\n360 280 80 80 1 30 0 13\nA:2\nCP\n480 280 80 80 1 30 0 13\nA:20\n"
               "CP\n600 280 80 80 1 30 0 13\n\nENDCOMP\nENDPCB\n";
    }

private slots:
    void jumpPad() {
        QTemporaryDir dir;
        QFile input(dir.filePath("pins.pcb"));
        QVERIFY(input.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        input.write(jumpPads());input.close();
        pt::MainWindow window;
        expose(window);
        auto* jump=window.findChild<QAction*>("jump.pad");
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        QVERIFY(jump && !jump->isEnabled());
        QVERIFY(window.inspectFile(input.fileName()));
        QVERIFY(jump->isEnabled());
        QVERIFY(!window.findChild<QAction*>("jump.string")->isEnabled());
        canvas->beginBlockSelection();
        QVERIFY(!jump->isEnabled());
        canvas->clearSelection();
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0}));
        canvas->zoomIn();
        const auto zoom=canvas->zoom();
        const auto selection=canvas->selection();
        const auto& session=window.editSession();
        const auto revision=session.revision();
        for (int i=0;i<6;++i) {
            canvas->centerOn({150,50});
            bool seen=false;
            QTimer::singleShot(0,&window,[&] {
                auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
                QCOMPARE(dialog->objectName(),QStringLiteral("jumpPadDialog"));
                auto* filter=dialog->findChild<QLineEdit*>("jumpPadSearch");
                auto* body=dialog->findChild<QLineEdit*>("jumpPadBody");
                auto* list=dialog->findChild<QListView*>("jumpPadList");
                auto* buttons=dialog->findChild<QDialogButtonBox*>();
                auto* ok=buttons->button(QDialogButtonBox::Ok);
                QSignalSpy rejected(dialog,&QDialog::rejected);
                QVERIFY(buttons->button(QDialogButtonBox::Cancel)->isDefault());
                QCOMPARE(list->model()->rowCount(),5);
                QVERIFY(!ok->isEnabled());
                filter->setText("A:20");
                QCOMPARE(body->text(),"R-1-A:20");
                QVERIFY(ok->isEnabled());
                filter->setText("1-a:2");
                QCOMPARE(list->model()->rowCount(),3);
                QVERIFY(!ok->isEnabled() && body->text().isEmpty());
                QVERIFY(list->model()->index(0,0).data().toString().contains("自由焊盘"));
                list->setCurrentIndex(list->model()->index(1,0));
                QVERIFY(list->currentIndex().data().toString().contains("元件引脚"));
                QCOMPARE(body->text(),"R-1-A:2");
                if (i==2 || i==3) {
                    filter->clear();
                    list->setCurrentIndex(list->model()->index(i==2 ? 1 : 4,0));
                    QVERIFY(body->text().contains(i==2 ? "无名焊盘" : "无名引脚"));
                }
                if (i==0) QTest::keyClick(filter,Qt::Key_Return);
                if (i>=1 && i<=3) ok->click();
                if (i==4) QVERIFY(window.saveAsFile(dir.filePath("copy.pcb")));
                if (i==5) canvas->setLayerVisible(13,false);
                QVERIFY(!dialog->isVisible());
                QCOMPARE(rejected.count(),i>=1 && i<=3 ? 0 : 1);
                seen=true;
            });
            jump->trigger();
            QVERIFY(seen);
            const auto expected=i==1 ? QPointF(360,280) : i==2 ? QPointF(250,80) : i==3 ? QPointF(600,280) : QPointF(150,50);
            QVERIFY(QLineF(canvas->screenToBoard(canvas->rect().center()),expected).length()<0.001);
            QCOMPARE(canvas->zoom(),zoom);
            QVERIFY(selection && selection==canvas->selection());
            QCOMPARE(session.revision(),revision);
            QVERIFY(!session.dirty() && !session.canUndo());
        }
        QFile copy(dir.filePath("copy.pcb"));
        QVERIFY(copy.open(QIODevice::ReadOnly));
        QCOMPARE(copy.readAll(),jumpPads());
    }

    void jumpPadLongReference() {
        QTemporaryDir dir;
        QFile input(dir.filePath("long-ref.pcb"));
        QVERIFY(input.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        const QByteArray ref=QByteArray(65530,'A')+"ABABAB";
        input.write("PCB FILE 4\nCOMP\n"+ref+"\nDIP\nTEST\n0 0 60 0 6 7\n0 0 60 0 6 7\n100 200 2 2 1\n");
        for (int i=0;i<512;++i) input.write("CP\n100 200 80 80 1 30 0 13\n"+QByteArray::number(i)+"\n");
        input.write("ENDCOMP\nENDPCB\n");input.close();
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(input.fileName()));
        bool seen=false;
        QTimer::singleShot(0,&window,[&] {
            auto* dialog=window.findChild<QDialog*>("jumpPadDialog");
            QVERIFY(dialog);
            auto close=qScopeGuard([&] { dialog->reject(); });
            auto* filter=dialog->findChild<QLineEdit*>("jumpPadSearch");
            auto* list=dialog->findChild<QListView*>("jumpPadList");
            filter->setText("ABABA");
            QCOMPARE(list->model()->rowCount(),512);
            filter->setText("abab-51");
            QCOMPARE(list->model()->rowCount(),3);
            filter->setText("ababa-51");
            QCOMPARE(list->model()->rowCount(),0);
            const auto query=QString::fromLatin1(ref+"-511");
            filter->setText(query);
            QCOMPARE(list->model()->rowCount(),1);
            QCOMPARE(dialog->findChild<QLineEdit*>("jumpPadBody")->text(),query);
            seen=true;
        });
        window.findChild<QAction*>("jump.pad")->trigger();
        QVERIFY(seen);
    }

    void jumpString() {
        QTemporaryDir dir;
        QFile input(dir.filePath("strings.pcb"));
        QVERIFY(input.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        input.write(jumpStrings());input.close();
        pt::MainWindow window;
        expose(window);
        auto* jump=window.findChild<QAction*>("jump.string");
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        QVERIFY(jump && !jump->isEnabled());
        QVERIFY(window.inspectFile(input.fileName()));
        QVERIFY(jump->isEnabled());
        canvas->setMeasurementMode(true);
        QVERIFY(!jump->isEnabled());
        canvas->setMeasurementMode(false);
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0}));
        const auto selected=canvas->selection();
        canvas->zoomIn();
        const auto zoom=canvas->zoom();
        const auto& session=window.editSession();
        const auto revision=session.revision();
        for (int i=0;i<5;++i) {
            bool seen=false;
            QTimer::singleShot(0,&window,[&] {
                auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
                QCOMPARE(dialog->objectName(),QStringLiteral("jumpStringDialog"));
                auto* filter=dialog->findChild<QLineEdit*>("jumpStringSearch");
                auto* body=dialog->findChild<QLineEdit*>("jumpStringBody");
                auto* list=dialog->findChild<QListView*>("jumpStringList");
                auto* buttons=dialog->findChild<QDialogButtonBox*>();
                auto* ok=buttons->button(QDialogButtonBox::Ok);
                QSignalSpy rejected(dialog,&QDialog::rejected);
                QVERIFY(buttons->button(QDialogButtonBox::Cancel)->isDefault());
                QCOMPARE(list->model()->rowCount(),i<3 ? 5 : 4);
                QVERIFY(!ok->isEnabled() && body->text().isEmpty());
                filter->setText("<B>");
                QVERIFY(ok->isEnabled());
                QCOMPARE(body->text(),"<b>R1</b>");
                QVERIFY(list->currentIndex().data().toString().contains("元件 U1"));
                filter->setText("U1");
                QVERIFY(!ok->isEnabled());
                QCOMPARE(list->model()->rowCount(),0);
                filter->setText("ref:a");
                QCOMPARE(list->model()->rowCount(),i<3 ? 4 : 3);
                QVERIFY(!ok->isEnabled() && body->text().isEmpty());
                list->setCurrentIndex(list->model()->index(i<3 ? 1 : 2,0));
                QVERIFY(ok->isEnabled());
                QCOMPARE(body->text(),i<3 ? "REF:A" : "Ref:A");
                if (i==0) QTest::keyClick(filter,Qt::Key_Return);
                if (i==1) ok->click();
                if (i==2) canvas->setLayerVisible(8,false);
                if (i==3) QVERIFY(window.saveAsFile(dir.filePath("copy.pcb")));
                if (i==4) QVERIFY(window.inspectFile(input.fileName()));
                QVERIFY(!dialog->isVisible());
                QCOMPARE(rejected.count(),i==1 ? 0 : 1);
                seen=true;
            });
            jump->trigger();
            QVERIFY(seen);
            if (i==4) break;
            const auto expected=i ? QPointF(-240,170) : QPointF(150,50);
            QVERIFY(QLineF(canvas->screenToBoard(canvas->rect().center()),expected).length()<0.001);
            QCOMPARE(canvas->zoom(),zoom);
            QVERIFY(canvas->selection()==selected && selected.has_value());
            QCOMPARE(session.revision(),revision);
            QVERIFY(!session.canUndo() && !session.dirty());
        }
        QFile copy(dir.filePath("copy.pcb"));
        QVERIFY(copy.open(QIODevice::ReadOnly));
        QCOMPARE(copy.readAll(),jumpStrings());
    }

    void jumpStringMenuAndExactKey() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto sample = artworkFrame() +
            "FS\n380 700 72 0 6 7\nRef:A\nFS\n1450 900 72 17 6 8\nREF:A\nFS\n280 380 60 0 6 7\nRef:AB\n"
            "FS\n0 0 60 0 6 7\n   \nCOMP\nU1\nDIP\nRef:A\n1150 400 60 0 6 7\n80 160 60 0 6 7\n"
            "50 100 2 1 1\nCS\n650 1200 60 0 6 7\n<b>R1</b>\nENDCOMP\nENDPCB\r\n\x1a";
        const auto input = dir.filePath("strings.pcb");
        QCOMPARE(pt::test::boardDigest(sample), "0b4fba603ceea76fbd620d9800cb7ba4c3a53d93f510cde3d392a96d03fc1859");
        QVERIFY(pt::test::writeNew(input, sample));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(input));
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        auto* jump = window.findChild<QAction*>("jump.string");
        auto* menu = window.findChild<QMenu*>("menu.J");
        auto* keys = window.findChild<QAction*>("setup.keys");
        QVERIFY(canvas && jump && jump->isEnabled() && menu && keys);
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track, 0}));
        const auto selection = canvas->selection();
        canvas->setFocus();
        QTRY_VERIFY(canvas->hasFocus());
        const auto initialZoom = canvas->zoom();
        QTest::keyClick(canvas, Qt::Key_PageUp);
        const auto zoom = canvas->zoom();
        QVERIFY(zoom > initialZoom);
        const auto center = [&] { return canvas->screenToBoard(canvas->rect().center()); };
        const auto& session = window.editSession();
        const auto revision = session.revision();
        auto expected = center();
        QVERIFY(pt::test::withDialog(window, "boardKeyDialog", [&] { keys->trigger(); }, [&](QDialog* box) {
            addKey(box, "<F7>", "<ESC>\n<ESC>\nJ\nS\nr\ne\nf\n:\na\n<ENTER>");
            box->accept();
        }));
        enum Step { Cancel, Comment, Keyword, Mirror, Visible, Hidden };
        for (const auto step : {Cancel, Comment, Keyword, Mirror, Visible, Hidden}) {
            if (step == Visible) canvas->setLayerVisible(8, false);
            if (step == Hidden) canvas->setLayerVisible(7, false);
            const bool exact = step >= Mirror;
            if (exact) {
                window.activateWindow();
                canvas->setFocus();
                QTRY_VERIFY(canvas->hasFocus());
            } else {
                QVERIFY(pt::test::openMenu(canvas, menu, Qt::Key_J));
                QVERIFY(menu->actions().contains(jump));
            }
            const auto trigger = [&] {
                if (exact) QTest::keyClick(canvas, Qt::Key_F7);
                else if (step == Comment) QTest::mouseClick(menu, Qt::LeftButton, Qt::NoModifier, menu->actionGeometry(jump).center());
                else QTest::keyClick(menu, Qt::Key_S);
            };
            QVERIFY(pt::test::withDialog(window, "jumpStringDialog", trigger, [&](QDialog* box) {
                auto* search = box->findChild<QLineEdit*>("jumpStringSearch");
                auto* body = box->findChild<QLineEdit*>("jumpStringBody");
                auto* list = box->findChild<QListView*>("jumpStringList");
                auto* buttons = box->findChild<QDialogButtonBox*>();
                QVERIFY(search && body && list && buttons);
                auto* ok = buttons->button(QDialogButtonBox::Ok);
                QVERIFY(ok && buttons->button(QDialogButtonBox::Cancel)->isDefault());
                QCOMPARE(search->isReadOnly(), exact);
                if (!exact) {
                    QCOMPARE(list->model()->rowCount(), 6);
                    QVERIFY(!ok->isEnabled());
                    if (step == Cancel) {
                        QTest::keyClicks(search, "u1");
                        QCOMPARE(list->model()->rowCount(), 0);
                        search->setText("<B>");
                        QCOMPARE(body->text(), "<b>R1</b>");
                        QVERIFY(ok->isEnabled());
                        QTest::keyClick(search, Qt::Key_Return);
                        return;
                    }
                    QTest::keyClicks(search, step == Keyword ? "endpcb" : "ref:a");
                } else QCOMPARE(search->text(), "ref:a");
                if (step == Hidden) {
                    QCOMPARE(list->model()->rowCount(), 0);
                    QVERIFY(!ok->isEnabled() && body->text().isEmpty());
                    box->reject();
                    return;
                }
                if (step == Comment || step == Mirror) {
                    const int count = step == Comment ? 4 : 2;
                    QCOMPARE(list->model()->rowCount(), count);
                    QVERIFY(!ok->isEnabled());
                    const auto index = list->model()->index(count - 1, 0);
                    QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, list->visualRect(index).center());
                    QCOMPARE(list->currentIndex(), index);
                    QVERIFY(index.data().toString().contains(step == Comment ? "元件 U1" : "自由文字"));
                } else QCOMPARE(list->model()->rowCount(), 1);
                QCOMPARE(body->text(), step == Keyword ? "ENDPCB" : step == Mirror ? "REF:A" : "Ref:A");
                QVERIFY(ok->isEnabled());
                ok->click();
            }));
            if (step == Comment) expected = {1150, 400};
            if (step == Keyword) expected = {80, 1100};
            if (step == Mirror) expected = {1450, 900};
            if (step == Visible) expected = {380, 700};
            QVERIFY(QLineF(center(), expected).length() < 0.001);
            QCOMPARE(canvas->zoom(), zoom);
            QVERIFY(selection && canvas->selection() == selection);
            QCOMPARE(session.revision(), revision);
            QVERIFY(!session.dirty() && !session.canUndo() && !session.canRedo());
        }
        const auto copy = dir.filePath("project.pcb");
        QVERIFY(window.saveAsFile(copy));
        QCOMPARE(pt::test::readBytes(copy), sample);
        QCOMPARE(pt::test::readBytes(input), sample);
    }

    void jumpLongString() {
        QTemporaryDir dir;
        QFile input(dir.filePath("long.pcb"));
        QVERIFY(input.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        const QByteArray prefix(65535,'a');
        input.write("PCB FILE 4\nFS\n0 0 1 0 1 7\n"+prefix+"X\nFS\n10 40 1 0 1 7\n"+prefix+"Y\nENDPCB\n");
        input.close();
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(input.fileName()));
        bool seen=false;
        QTimer::singleShot(0,&window,[&] {
            auto* dialog=window.findChild<QDialog*>("jumpStringDialog");
            QVERIFY(dialog);
            auto close=qScopeGuard([&] { dialog->reject(); });
            auto* filter=dialog->findChild<QLineEdit*>("jumpStringSearch");
            auto* list=dialog->findChild<QListView*>("jumpStringList");
            QCOMPARE(list->model()->rowCount(),2);
            const auto query=QString::fromLatin1(prefix+"Y");
            filter->setText(query);
            QCOMPARE(filter->text(),query);
            QCOMPARE(list->model()->rowCount(),1);
            QCOMPARE(dialog->findChild<QLineEdit*>("jumpStringBody")->text(),query);
            seen=true;
        });
        window.findChild<QAction*>("jump.string")->trigger();
        QVERIFY(seen);
    }

    void jumpStringKey() { checkNamedKey(false); }
    void jumpPadKey() { checkNamedKey(true); }

private:
    static void checkNamedKey(bool pads) {
        QTemporaryDir dir;
        QFile input(dir.filePath("targets.pcb"));
        QVERIFY(input.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        input.write(pads ? jumpPads() : jumpStrings());input.close();
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(input.fileName()));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        QTimer::singleShot(0,&window,[&] {
            auto* dialog=window.findChild<QDialog*>("boardKeyDialog");
            QVERIFY(dialog);
            auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
            const QString menu=pads ? "<ESC>\n<ESC>\nJ\nP" : "<ESC>\n<ESC>\nJ\nS";
            const auto full=menu+(pads ? "\nr\n-\n1\n-\na\n:\n2\n<ENTER>" : "\nr\ne\nf\n:\na\n<ENTER>");
            addKey(dialog,"<F7>",full);
            addKey(dialog,"<F8>",menu+(pads ? "\nr\n-\n1\n-\n<ENTER>" : "\nr\ne\nf\n<ENTER>"));
            addKey(dialog,"<F2>",menu);
            addKey(dialog,"<F4>","<PGUP>\n"+full);
            auto* list=dialog->findChild<QListWidget*>("boardKeyList");
            QCOMPARE(list->count(),4);
            for (int i=0;i<4;++i) QVERIFY(list->item(i)->text().contains(i<3 ? "可绑定" : "仅保留"));
            dialog->accept();
        });
        window.findChild<QAction*>("setup.keys")->trigger();
        canvas->centerOn({25,-35});
        const auto zoom=canvas->zoom();
        QSignalSpy invoked(&window,&pt::MainWindow::commandInvoked);
        for (int i=0;i<4;++i) {
            if (i==3) canvas->setLayerVisible(pads ? 13 : 7,false);
            window.activateWindow();canvas->setFocus();
            QTRY_VERIFY(canvas->hasFocus());
            QTimer watch;
            bool seen=false;
            connect(&watch,&QTimer::timeout,&window,[&] {
                auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!dialog) return;
                watch.stop();
                auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
                const QString prefix=pads ? "jumpPad" : "jumpString";
                QCOMPARE(dialog->objectName(),prefix+"Dialog");
                auto* filter=dialog->findChild<QLineEdit*>(prefix+"Search");
                auto* list=dialog->findChild<QListView*>(prefix+"List");
                auto* ok=dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
                QCOMPARE(filter->isReadOnly(),i!=2);
                const QString query=pads ? (i==1 ? "r-1-" : "r-1-a:2") : (i==1 ? "ref" : "ref:a");
                QCOMPARE(filter->text(),i==2 ? QString() : query);
                QCOMPARE(list->model()->rowCount(),i==0 ? 2 : i==1 ? 0 : i==2 ? 5 : 1);
                QCOMPARE(ok->isEnabled(),i==3);
                if (i==3) ok->click();
                seen=true;
            });
            watch.start(5);
            QTest::keyClick(canvas,Qt::Key_F4);
            QTest::keyClick(canvas,i==1 ? Qt::Key_F8 : i==2 ? Qt::Key_F2 : Qt::Key_F7);
            QTRY_VERIFY(seen);
            QCOMPARE(invoked.count(),i+1);
            const auto expected=i==3 ? QPointF(-240,170) : QPointF(25,-35);
            QVERIFY(QLineF(canvas->screenToBoard(canvas->rect().center()),expected).length()<0.001);
            QCOMPARE(canvas->zoom(),zoom);
            QVERIFY(!window.editSession().dirty() && !window.editSession().canUndo());
        }
    }

private slots:
    void jumpLocation() {
        QTemporaryDir dir;
        QFile input(dir.filePath("jump.pcb"));
        QVERIFY(input.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        input.write("PCB FILE 4\nFT\n-200 300 600 300 12 1\nENDPCB\n");input.close();
        pt::MainWindow window;
        expose(window);
        auto* action=window.findChild<QAction*>("jump.location");
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        QVERIFY(action && !action->isEnabled());
        QVERIFY(window.inspectFile(input.fileName()));
        QVERIFY(action->isEnabled());
        canvas->setMeasurementMode(true);
        QVERIFY(!action->isEnabled());
        canvas->setMeasurementMode(false);
        canvas->beginBlockSelection();
        QVERIFY(!action->isEnabled());
        canvas->clearSelection();
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0}));
        canvas->zoomOut();
        canvas->centerOn({125,-90});
        const auto selection=canvas->selection();
        const auto zoom=canvas->zoom();
        const auto& session=window.editSession();
        const auto revision=session.revision();
        const auto centered=[&](QPointF p) { return QLineF(canvas->boardToScreen(p),canvas->rect().center()).length()<0.001; };
        for (int i=0;i<4;++i) {
            bool seen=false;
            QTimer::singleShot(0,&window,[&] {
                auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
                QCOMPARE(dialog->objectName(),QStringLiteral("jumpLocationDialog"));
                auto* x=dialog->findChild<QLineEdit*>("jumpX");
                auto* y=dialog->findChild<QLineEdit*>("jumpY");
                auto* buttons=dialog->findChild<QDialogButtonBox*>();
                auto* ok=buttons->button(QDialogButtonBox::Ok);
                QVERIFY(buttons->button(QDialogButtonBox::Cancel)->isDefault());
                QCOMPARE(x->text(),i<2 ? "125" : "-200");
                QCOMPARE(y->text(),i<2 ? "-90" : "300");
                for (const auto* invalid : {"","-","1.5","1a","-1000001","2147483648"}) {
                    x->setText(invalid);
                    QVERIFY(!ok->isEnabled());
                }
                x->setText("-1000000");y->setText("1000001");
                QVERIFY(!ok->isEnabled());
                y->setText("+1000000");
                QVERIFY(ok->isEnabled());
                x->setText("-200");y->setText("+300");
                QSignalSpy rejected(dialog,&QDialog::rejected);
                if (i==0) QTest::keyClick(x,Qt::Key_Return);
                if (i==1) ok->click();
                if (i==2) QVERIFY(window.saveAsFile(dir.filePath("saved.pcb")));
                if (i==3) QVERIFY(window.inspectFile(input.fileName()));
                QVERIFY(!dialog->isVisible());
                QCOMPARE(rejected.count(),i==1 ? 0 : 1);
                seen=true;
            });
            action->trigger();
            QVERIFY(seen);
            if (i==3) break;
            QVERIFY(centered(i==0 ? QPointF(125,-90) : QPointF(-200,300)));
            QCOMPARE(canvas->zoom(),zoom);
            QVERIFY(canvas->selection()==selection && selection.has_value());
            QCOMPARE(session.revision(),revision);
            QVERIFY(!session.canUndo() && !session.dirty());
        }
        QVERIFY(!centered({-200,300}));
        bool interrupted=false;
        QTimer::singleShot(0,&window,[&] {
            auto* dialog=window.findChild<QDialog*>("jumpLocationDialog");
            QVERIFY(dialog);
            auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
            QSignalSpy accepted(dialog,&QDialog::accepted),rejected(dialog,&QDialog::rejected);
            connect(canvas,&pt::BoardCanvas::viewChanged,dialog,[&] { canvas->clearSelection(); });
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
            QCOMPARE(rejected.count(),1);
            QVERIFY(accepted.isEmpty());
            interrupted=true;
        });
        action->trigger();
        QVERIFY(interrupted);
    }

    void jumpKeyTargets() {
        QTemporaryDir dir;
        QFile input(dir.filePath("key-targets.pcb"));
        QVERIFY(input.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        input.write("PCB FILE 4\nFT\n0 0 300 100 12 1\nCOMP\nU1\nDIP\nTEST\n0 0 60 0 6 7\n0 0 60 0 6 7\n-100 200 2 2 1\n"
                    "CP\n200 300 80 80 1 30 0 13\n1\nCP\n400 300 80 50 2 0 0 6\n2\nCP\n600 300 80 50 2 0 0 1\n3\nENDCOMP\n"
                    "COMP\nU10\nU1\nU1\n0 0 60 0 6 7\n0 0 60 0 6 7\n500 600 2 2 1\nENDCOMP\nENDPCB\n");
        input.close();
        QFile nets(dir.filePath("target.net"));
        QVERIFY(nets.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        nets.write("(\nU1\nU1-1\nU1-2\nU1-3\n)\n(\nU10\nU1-3\n)\n");nets.close();
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(input.fileName()));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        auto* browser=window.findChild<pt::NetlistBrowser*>();
        QTimer::singleShot(0,&window,[&] {
            auto* dialog=window.findChild<QDialog*>("boardKeyDialog");
            QVERIFY(dialog);
            auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
            const QString j="<ESC>\n<ESC>\nJ\n";
            addKey(dialog,"<F7>",j+"C\nu\n1\n<ENTER>");
            addKey(dialog,"<F8>",j+"N\nu\n1\n<ENTER>");
            addKey(dialog,"<F2>",j+"N\nU\n1\n-\n1\n<ENTER>");
            addKey(dialog,"<F4>",j+"C\nU\n<ENTER>");
            auto* list=dialog->findChild<QListWidget*>("boardKeyList");
            QCOMPARE(list->count(),4);
            for (int i=0;i<4;++i) QVERIFY(list->item(i)->text().contains("可绑定"));
            dialog->accept();
        });
        window.findChild<QAction*>("setup.keys")->trigger();
        window.activateWindow();canvas->setFocus();
        QTRY_VERIFY(canvas->hasFocus());
        QSignalSpy invoked(&window,&pt::MainWindow::commandInvoked);
        QTimer stale;
        connect(&stale,&QTimer::timeout,&window,[] {
            if (auto* d=qobject_cast<QDialog*>(QApplication::activeModalWidget())) d->reject();
        });
        stale.start(5);
        QTest::keyClick(canvas,Qt::Key_F8);
        QTest::qWait(25);
        QVERIFY(invoked.isEmpty());
        QVERIFY(browser->loadFile(nets.fileName()));
        QTest::keyClick(canvas,Qt::Key_F8);
        QVERIFY(browser->loadFile(nets.fileName()));
        QTest::qWait(25);
        stale.stop();
        QVERIFY(invoked.isEmpty());
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0}));
        const auto selection=canvas->selection();
        const auto zoom=canvas->zoom();
        const auto revision=window.editSession().revision();
        for (int i=0;i<7;++i) {
            if (i==5) canvas->setLayerVisible(6,false);
            const auto highlight=canvas->netPads();
            canvas->centerOn({14,25});
            window.activateWindow();canvas->setFocus();
            QTRY_VERIFY(canvas->hasFocus());
            QTimer watch;
            bool seen=false;
            connect(&watch,&QTimer::timeout,&window,[&] {
                auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!dialog) return;
                watch.stop();
                auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
                QCOMPARE(dialog->objectName(),QStringLiteral("jumpKeyTargetDialog"));
                auto* list=dialog->findChild<QListView*>("jumpKeyTargets");
                auto* buttons=dialog->findChild<QDialogButtonBox*>();
                auto* ok=buttons->button(QDialogButtonBox::Ok);
                QVERIFY(buttons->button(QDialogButtonBox::Cancel)->isDefault());
                const int count=i<2 ? 0 : i==3 || i==4 ? 2 : 1;
                QCOMPARE(list->model()->rowCount(),count);
                QCOMPARE(ok->isEnabled(),count==1);
                if (i==2 || i==5) ok->click();
                if (i==3) {
                    list->setCurrentIndex(list->model()->index(1,0));
                    QVERIFY(list->currentIndex().data().toString().contains("U1-2"));
                    ok->click();
                }
                if (i==4) {
                    QSignalSpy rejected(dialog,&QDialog::rejected);
                    QVERIFY(browser->loadFile(nets.fileName()));
                    QCOMPARE(rejected.count(),1);
                }
                if (i==6) {
                    browser->clearExternal();
                    QVERIFY(!dialog->isVisible());
                }
                seen=true;
            });
            watch.start(5);
            QTest::keyClick(canvas,i==0 ? Qt::Key_F4 : i==1 ? Qt::Key_F2 : i==2 ? Qt::Key_F7 : Qt::Key_F8);
            QTRY_VERIFY(seen);
            QCOMPARE(invoked.count(),i+1);
            const auto expected=i==2 ? QPointF(-100,200) : i==3 ? QPointF(400,300) : i==5 ? QPointF(200,300) : QPointF(14,25);
            QVERIFY(QLineF(canvas->screenToBoard(canvas->rect().center()),expected).length()<0.001);
            QCOMPARE(canvas->zoom(),zoom);
            QVERIFY(canvas->selection()==selection);
            if (i!=4 && i!=6) QCOMPARE(canvas->netPads(),highlight);
            QCOMPARE(window.editSession().revision(),revision);
            QVERIFY(!window.editSession().dirty() && !window.editSession().canUndo());
        }
        QVERIFY(!window.editSession().dirty());
        QFile variants(dir.filePath("variants.net"));
        QVERIFY(variants.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        variants.write("(\nGND\nU1-2\n)\n(\ngnd\nU1-1\n)\n");variants.close();
        QFile embedded(dir.filePath("embedded.pcb"));
        QVERIFY(input.open(QIODevice::ReadOnly));
        QVERIFY(embedded.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        embedded.write(input.readAll().replace("ENDPCB\n","NETDEF\nU1\n(\nU1-1\n)\nENDPCB\n"));
        embedded.close();input.close();
        QVERIFY(window.inspectFile(embedded.fileName()));
        QVERIFY(browser->loadFile(variants.fileName()));
        canvas->setLayerVisible(6,false);
        auto* source=browser->findChild<QComboBox*>("netlistSource");
        QVERIFY(source && source->count()==2);
        QTimer::singleShot(0,&window,[&] {
            auto* dialog=window.findChild<QDialog*>("boardKeyDialog");
            QVERIFY(dialog);
            auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
            const QString j="<ESC>\n<ESC>\nJ\nN\n";
            addKey(dialog,"<SHIFT-F7>",j+"G\nN\nD\n<ENTER>");
            addKey(dialog,"<SHIFT-F8>",j+"G\nn\nd\n<ENTER>");
            dialog->accept();
        });
        window.findChild<QAction*>("setup.keys")->trigger();
        for (auto key : {Qt::Key_F7,Qt::Key_F8}) {
            window.activateWindow();canvas->setFocus();
            QTRY_VERIFY(canvas->hasFocus());
            QTimer watch;
            bool seen=false;
            connect(&watch,&QTimer::timeout,&window,[&] {
                auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!dialog) return;
                watch.stop();
                auto close=qScopeGuard([&] { dialog->reject(); });
                QCOMPARE(dialog->objectName(),QStringLiteral("jumpKeyTargetDialog"));
                QCOMPARE(dialog->findChild<QListView*>("jumpKeyTargets")->model()->rowCount(),0);
                QVERIFY(!dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->isEnabled());
                seen=true;
            });
            watch.start(5);
            QTest::keyClick(canvas,key,Qt::ShiftModifier);
            QTRY_VERIFY(seen);
        }
        window.activateWindow();canvas->setFocus();
        QTRY_VERIFY(canvas->hasFocus());
        invoked.clear();
        const auto active=browser->netlist();
        QSignalSpy switched(browser,&pt::NetlistBrowser::activeNetlistChanged);
        connect(&window,&pt::MainWindow::commandInvoked,&window,[&](const QString& id) {
            if (id=="jump.net") { source->setCurrentIndex(0); source->setCurrentIndex(1); }
        });
        bool opened=false;
        stale.disconnect();
        connect(&stale,&QTimer::timeout,&window,[&] {
            if (auto* d=qobject_cast<QDialog*>(QApplication::activeModalWidget())) { opened=true; d->reject(); }
        });
        stale.start(5);
        QTest::keyClick(canvas,Qt::Key_F8);
        QTRY_COMPARE(invoked.count(),1);
        stale.stop();
        QCOMPARE(switched.count(),2);
        QCOMPARE(browser->netlist(),active);
        QVERIFY(!opened);
    }

    void jumpKeyParameters() {
        QTemporaryDir dir;
        QFile input(dir.filePath("keys.pcb"));
        QVERIFY(input.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        input.write("PCB FILE 4\nFT\n0 0 300 100 12 1\nENDPCB\n");input.close();
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(input.fileName()));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        QTimer::singleShot(0,&window,[&] {
            auto* dialog=window.findChild<QDialog*>("boardKeyDialog");
            QVERIFY(dialog);
            auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
            const QString jump="<ESC>\n<ESC>\nJ\nL";
            const auto full=jump+"\n-\n5\n0\n0\n0\n0\n<ENTER>\n+\n2\n5\n<ENTER>";
            addKey(dialog,"<F7>",full);
            addKey(dialog,"<F8>",jump);
            addKey(dialog,"<SHIFT-F8>","<ESC>\n<ESC>\nJ\nC\nR");
            addKey(dialog,"<F4>","<PGUP>\n"+full);
            addKey(dialog,"<F2>","<ESC>\n<ESC>\nR\nC\n6\n<ENTER>");
            auto* list=dialog->findChild<QListWidget*>("boardKeyList");
            QCOMPARE(list->count(),5);
            for (int i=0;i<4;++i) QVERIFY(list->item(i)->text().contains(i<2 ? "可绑定" : "仅保留"));
            dialog->accept();
        });
        window.findChild<QAction*>("setup.keys")->trigger();
        canvas->beginBlockSelection();
        QTest::mousePress(canvas,Qt::LeftButton,Qt::NoModifier,{2,2});
        QTest::mouseRelease(canvas,Qt::LeftButton,Qt::NoModifier,canvas->rect().bottomRight()-QPoint(2,2));
        QCOMPARE(canvas->selectedTracks().size(),1);
        QVERIFY(!canvas->selection());
        window.activateWindow();canvas->setFocus();
        QTRY_VERIFY(canvas->hasFocus());
        QSignalSpy invoked(&window,&pt::MainWindow::commandInvoked);
        QTimer stale;
        connect(&stale,&QTimer::timeout,&window,[] {
            if (auto* d=qobject_cast<QDialog*>(QApplication::activeModalWidget())) d->reject();
        });
        stale.start(5);
        QTest::keyClick(canvas,Qt::Key_F7);
        canvas->clearSelection();
        QTest::qWait(30);
        stale.stop();
        QVERIFY(invoked.isEmpty());
        canvas->centerOn({14,-55});
        const auto zoom=canvas->zoom();
        const bool repeat=pt::trackPlacementUserEntryAvailable();
        for (int i=0;i<(repeat ? 4 : 3);++i) {
            window.activateWindow();canvas->setFocus();
            QTRY_VERIFY(canvas->hasFocus());
            QTimer watch;
            bool seen=false;
            connect(&watch,&QTimer::timeout,&window,[&] {
                auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!dialog) return;
                watch.stop();
                auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
                if (i==3) {
                    QCOMPARE(dialog->objectName(),QStringLiteral("repeatDefaultsDialog"));
                    QCOMPARE(dialog->findChild<QSpinBox*>("repeatCount")->value(),6);
                    seen=true;
                    return;
                }
                QCOMPARE(dialog->objectName(),QStringLiteral("jumpLocationDialog"));
                QCOMPARE(dialog->findChild<QLineEdit*>("jumpX")->text(),i==1 ? "14" : "-50000");
                QCOMPARE(dialog->findChild<QLineEdit*>("jumpY")->text(),i==1 ? "-55" : "25");
                seen=true;
                dialog->findChild<QDialogButtonBox*>()->button(i==2 ? QDialogButtonBox::Ok : QDialogButtonBox::Cancel)->click();
            });
            watch.start(5);
            QTest::keyClick(canvas,Qt::Key_F4);
            QTest::keyClick(canvas,i==1 ? Qt::Key_F8 : i==3 ? Qt::Key_F2 : Qt::Key_F7);
            if (repeat && i>=2) QTest::keyClick(canvas,i==2 ? Qt::Key_F2 : Qt::Key_F7);
            QTRY_VERIFY(seen);
            QCOMPARE(invoked.count(),i+1);
            QCOMPARE(invoked.last().first().toString(),i==3 ? "repeat.count" : "jump.location");
            const QPointF expected=i>=2 ? QPointF(-50000,25) : QPointF(14,-55);
            QVERIFY(QLineF(canvas->screenToBoard(canvas->rect().center()),expected).length()<0.001);
            QCOMPARE(canvas->zoom(),zoom);
            QVERIFY(!window.editSession().dirty() && !window.editSession().canUndo());
        }
    }

    void restoreTrackKey() {
        QTemporaryDir dir;
        QFile input(dir.filePath("restore.pcb"));
        QVERIFY(input.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        const QByteArray head="PCB FILE 4\r\n",tail="ENDPCB\r\n";
        const QByteArray a="FT\r\n0 0 500 0 12 1 1\r\n", b="FT\r\n0 100 500 100 12 6 1\r\n";
        input.write(head+a+b+a+tail);input.close();
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(input.fileName()));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        auto* restore=window.findChild<QAction*>("edit.undelete");
        QVERIFY(restore && !restore->isEnabled());
        QTimer::singleShot(0,&window,[&] {
            auto* dialog=window.findChild<QDialog*>("boardKeyDialog");
            QVERIFY(dialog);
            auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
            const QString u="<ESC>\n<ESC>\nU";
            addKey(dialog,"<F7>",u+"\n2\n<ENTER>");
            addKey(dialog,"<F8>",u+"\n5\n0\n0\n0\n<ENTER>");
            addKey(dialog,"<F2>",u+"\nE");
            addKey(dialog,"<F4>","<PGUP>\n"+u+"\n2\n<ENTER>");
            addKey(dialog,"<SHIFT-F7>",u+"\n0\n<ENTER>");
            addKey(dialog,"<SHIFT-F8>",u+"\n5\n0\n0\n1\n<ENTER>");
            auto* list=dialog->findChild<QListWidget*>("boardKeyList");
            QCOMPARE(list->count(),6);
            for (int i=0;i<6;++i) QVERIFY(list->item(i)->text().contains(i<3 ? "可绑定" : "仅保留"));
            dialog->accept();
        });
        window.findChild<QAction*>("setup.keys")->trigger();
        const auto& session=window.editSession();
        const auto third=session.document()->tracks.last().identity;
        for (int i=0;i<3;++i) {
            QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0}));
            QVERIFY(window.deleteSelectedTrack());
        }
        QVERIFY(restore->isEnabled());
        const auto revision=session.revision();
        const auto zoom=canvas->zoom();
        QSignalSpy invoked(&window,&pt::MainWindow::commandInvoked);
        window.activateWindow();canvas->setFocus();
        QTRY_VERIFY(canvas->hasFocus());
        QTimer stale;
        bool opened=false;
        connect(&stale,&QTimer::timeout,&window,[&] {
            if (auto* d=qobject_cast<QDialog*>(QApplication::activeModalWidget())) { opened=true; d->reject(); }
        });
        stale.start(5);
        const auto change=connect(&window,&pt::MainWindow::commandInvoked,&window,[&](const QString& id) {
            if (id=="edit.undelete") canvas->setLayerVisible(7,false);
        });
        QTest::keyClick(canvas,Qt::Key_F7);
        QTRY_COMPARE(invoked.count(),1);
        disconnect(change);
        stale.stop();
        QVERIFY(!opened && !canvas->layerVisible(7));
        canvas->setLayerVisible(7,true);
        for (int i=0;i<2;++i) {
            bool closed=false;
            QTimer::singleShot(0,&window,[&] {
                auto* dialog=window.findChild<QDialog*>("restoreTracksDialog");
                QVERIFY(dialog);
                auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
                QSignalSpy rejected(dialog,&QDialog::rejected);
                if (i==0) canvas->setLayerVisible(1,false); else canvas->clearSelection();
                QVERIFY(!dialog->isVisible());
                QCOMPARE(rejected.count(),1);
                closed=true;
            });
            restore->trigger();
            QVERIFY(closed);
            canvas->setLayerVisible(1,true);
            QCOMPARE(session.deletedTrackCount(),3);
            QCOMPARE(session.revision(),revision);
        }
        invoked.clear();
        for (int i=0;i<6;++i) {
            if (i==2) canvas->setLayerVisible(6,false);
            if (i==3) canvas->setLayerVisible(6,true);
            window.activateWindow();canvas->setFocus();
            QTRY_VERIFY(canvas->hasFocus());
            QTimer watch;
            bool seen=false;
            connect(&watch,&QTimer::timeout,&window,[&] {
                auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!dialog) return;
                watch.stop();
                auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
                QCOMPARE(dialog->objectName(),QStringLiteral("restoreTracksDialog"));
                auto* count=dialog->findChild<QSpinBox*>("restoreTrackCount");
                auto* rows=dialog->findChild<QListWidget*>("restoreTrackRows");
                auto* hint=dialog->findChild<QLabel*>("restoreKeyHint");
                auto* buttons=dialog->findChild<QDialogButtonBox*>();
                auto* ok=buttons->button(QDialogButtonBox::Ok);
                QVERIFY(buttons->button(QDialogButtonBox::Cancel)->isDefault());
                QCOMPARE(count->value(),i==1 ? 3 : i==4 ? 1 : 2);
                QCOMPARE(rows->count(),count->value());
                QVERIFY(rows->item(0)->text().contains("原第 6 行"));
                if (i!=4) QVERIFY(rows->item(1)->text().contains("原第 4 行"));
                QCOMPARE(hint!=nullptr,i!=4);
                if (i==1) QVERIFY(hint->text().contains("5000") && hint->text().contains("3 条"));
                QCOMPARE(ok->isEnabled(),i!=2);
                if (i==2) {
                    count->setValue(1);
                    QVERIFY(ok->isEnabled());
                    QCOMPARE(rows->count(),1);
                }
                if (i==3) QVERIFY(window.saveAsFile(dir.filePath("empty.pcb")));
                else if (i==5) ok->click();
                else QTest::keyClick(dialog,Qt::Key_Return);
                QVERIFY(!dialog->isVisible());
                seen=true;
            });
            watch.start(5);
            QTest::keyClick(canvas,Qt::Key_F4);
            QTest::keyClick(canvas,i==1 ? Qt::Key_F8 : i==4 ? Qt::Key_F2 : Qt::Key_F7);
            if (i==5) QTest::keyClick(canvas,Qt::Key_F8);
            QTRY_VERIFY(seen);
            QCOMPARE(invoked.count(),i+1);
            QCOMPARE(canvas->zoom(),zoom);
            QCOMPARE(session.revision(),revision+(i==5 ? 1 : 0));
            QCOMPARE(session.deletedTrackCount(),i==5 ? 1 : 3);
        }
        QCOMPARE(session.document()->tracks.size(),2);
        QVERIFY(session.document()->tracks.last().identity==third);
        QVERIFY(window.saveAsFile(dir.filePath("two.pcb")));
        QFile two(dir.filePath("two.pcb"));
        QVERIFY(two.open(QIODevice::ReadOnly));
        QCOMPARE(two.readAll(),head+b+a+tail);
        window.findChild<QAction*>("edit.undo")->trigger();
        QCOMPARE(session.deletedTrackCount(),3);
        QVERIFY(session.document()->tracks.isEmpty());
        window.findChild<QAction*>("edit.redo")->trigger();
        QCOMPARE(session.deletedTrackCount(),1);
        QVERIFY(!session.dirty());
    }

    void currentTrackKey() {
        QTemporaryDir dir;
        QFile input(dir.filePath("current.pcb"));
        QVERIFY(input.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        input.write("PCB FILE 4\nENDPCB\n");input.close();
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(input.fileName()));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        QTimer::singleShot(0,&window,[&] {
            auto* dialog=window.findChild<QDialog*>("boardKeyDialog");
            QVERIFY(dialog);
            auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
            const QString c="<ESC>\n<ESC>\nC\n";
            const auto layer=c+"L\n3\n<ENTER>";
            const auto width=c+"T\n2\n0\n0\n<ENTER>";
            addKey(dialog,"<F7>",layer+'\n'+width);
            addKey(dialog,"<F8>",c+"T\n1\n<ENTER>\n"+c+"L\nB");
            addKey(dialog,"<SHIFT-F7>",c+"L\nT");
            addKey(dialog,"<SHIFT-F8>",c+"T");
            addKey(dialog,"<F2>",layer+'\n'+c+"L\nB");
            addKey(dialog,"<F4>","<PGUP>\n"+width);
            addKey(dialog,"<SHIFT-F2>",c+"T\n2\n0\n1\n<ENTER>");
            addKey(dialog,"<SHIFT-F4>",width+"\n<ESC>\n<ESC>\nP\nT");
            auto* list=dialog->findChild<QListWidget*>("boardKeyList");
            QCOMPARE(list->count(),8);
            for (int i=0;i<8;++i) QVERIFY(list->item(i)->text().contains(i<4 ? "可绑定" : "仅保留"));
            dialog->accept();
        });
        window.findChild<QAction*>("setup.keys")->trigger();
        const auto zoom=canvas->zoom();
        const auto revision=window.editSession().revision();
        QSignalSpy invoked(&window,&pt::MainWindow::commandInvoked);
        window.activateWindow();canvas->setFocus();
        QTRY_VERIFY(canvas->hasFocus());
        bool opened=false;
        QTimer stale;
        connect(&stale,&QTimer::timeout,&window,[&] {
            if (auto* d=qobject_cast<QDialog*>(QApplication::activeModalWidget())) { opened=true; d->reject(); }
        });
        stale.start(5);
        QTest::keyClick(canvas,Qt::Key_F7);
        canvas->setLayerVisible(7,false);
        QTest::qWait(25);
        QVERIFY(invoked.isEmpty());
        const auto change=connect(&window,&pt::MainWindow::commandInvoked,&window,[&](const QString& id) {
            if (id=="current.layer" || id=="current.track_width") canvas->setLayerVisible(7,!canvas->layerVisible(7));
        });
        QTest::keyClick(canvas,Qt::Key_F7);
        QTRY_COMPARE(invoked.count(),1);
        QTest::keyClick(canvas,Qt::Key_F8,Qt::ShiftModifier);
        QTRY_COMPARE(invoked.count(),2);
        disconnect(change);
        stale.stop();
        QVERIFY(!opened && !canvas->layerVisible(7));
        canvas->setLayerVisible(7,true);
        invoked.clear();
        for (int i=0;i<9;++i) {
            if (i==2) canvas->setLayerVisible(3,false);
            if (i==3) canvas->setLayerVisible(3,true);
            window.activateWindow();canvas->setFocus();
            QTRY_VERIFY(canvas->hasFocus());
            QTimer watch;
            bool seen=false;
            const bool bare=i==1 || i==4 || i==6 || i==8;
            connect(&watch,&QTimer::timeout,&window,[&] {
                auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!dialog) return;
                watch.stop();
                auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
                QCOMPARE(dialog->objectName(),QStringLiteral("boardTrackDialog"));
                auto* side=dialog->findChild<QComboBox*>("boardTrackLayer");
                auto* width=dialog->findChild<QSpinBox*>("boardTrackWidth");
                auto* buttons=dialog->findChild<QDialogButtonBox*>();
                QVERIFY(buttons->button(QDialogButtonBox::Cancel)->isDefault());
                QVERIFY(!dialog->findChild<QSpinBox*>("boardStartX"));
                QCOMPARE(side->currentData().toInt(),i==1 || i==7 ? 1 : i>=5 ? 6 : 3);
                QCOMPARE(width->value(),i==1 ? 12 : i>=5 ? 1 : 200);
                QVERIFY(dialog->focusWidget()==(bare || i==5 ? static_cast<QWidget*>(width) : side));
                if (i==0) QTest::keyClick(dialog,Qt::Key_Return);
                else if (i==7) QVERIFY(window.saveAsFile(dir.filePath("saved.pcb")));
                else if (bare) dialog->reject();
                else buttons->button(QDialogButtonBox::Ok)->click();
                if (i==2) {
                    QVERIFY(dialog->isVisible());
                    QVERIFY(dialog->findChild<QLabel*>("boardTrackNotice")->text().contains("显示目标图层"));
                    canvas->setLayerVisible(3,true);
                }
                QVERIFY(!dialog->isVisible());
                seen=true;
            });
            watch.start(5);
            QTest::keyClick(canvas,Qt::Key_F4);
            QTest::keyClick(canvas,bare || i==5 ? Qt::Key_F8 : Qt::Key_F7,bare || i==7 ? Qt::ShiftModifier : Qt::NoModifier);
            if (i==3 || i==5) QTest::keyClick(canvas,i==3 ? Qt::Key_F8 : Qt::Key_F7);
            QTRY_VERIFY(seen);
            QCOMPARE(invoked.count(),i+1);
            QCOMPARE(canvas->zoom(),zoom);
            QCOMPARE(window.editSession().revision(),revision);
            QVERIFY(!window.editSession().dirty() && !window.editSession().canUndo());
        }
    }

    void repeatKeyParameters() {
        if (!pt::trackPlacementUserEntryAvailable()) return;
        QTemporaryDir dir;
        QFile input(dir.filePath("keys.pcb"));
        QVERIFY(input.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        input.write("PCB FILE 4\nENDPCB\n");input.close();
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(input.fileName()));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        QTimer::singleShot(0,&window,[&] {
            auto* dialog=window.findChild<QDialog*>("boardKeyDialog");
            QVERIFY(dialog);
            auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
            const auto add=[&](QString trigger,QString body) { addKey(dialog,trigger,body); };
            const QString set="<ESC>\n<ESC>\nR\nC\n4\n<ENTER>";
            add("<F7>",set+"\n<ESC>\n<ESC>\nR\nX\n-\n2\n0\n0\n<ENTER>");
            add("<F8>",set+"\n<ESC>\n<ESC>\nR\nE\n2\n<ENTER>");
            add("<F2>",set+"\n"+set);
            add("<F4>","<PGUP>\n"+set);
            auto* list=dialog->findChild<QListWidget*>("boardKeyList");
            QCOMPARE(list->count(),4);
            for (int i=0;i<4;++i) QVERIFY(list->item(i)->text().contains(i<2 ? "可绑定" : "仅保留"));
            dialog->accept();
        });
        window.findChild<QAction*>("setup.keys")->trigger();
        window.activateWindow();canvas->setFocus();
        QTRY_VERIFY(canvas->hasFocus());
        const auto zoom=canvas->zoom();
        QSignalSpy invoked(&window,&pt::MainWindow::commandInvoked);
        QTimer stale;
        connect(&stale,&QTimer::timeout,&window,[] {
            if (auto* d=qobject_cast<QDialog*>(QApplication::activeModalWidget())) d->reject();
        });
        stale.start(5);
        QTest::keyClick(canvas,Qt::Key_F7);
        QVERIFY(window.saveAsFile(dir.filePath("after-key.pcb")));
        QTest::qWait(30);
        stale.stop();
        QVERIFY(invoked.isEmpty());
        QTest::keyClick(canvas,Qt::Key_F4);
        QTest::keyClick(canvas,Qt::Key_F8);
        const auto& s=window.editSession();
        bool seen=false;
        QTimer watch;
        connect(&watch,&QTimer::timeout,&window,[&] {
            auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dialog) return;
            watch.stop();
            auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
            QCOMPARE(dialog->objectName(),QStringLiteral("repeatDefaultsDialog"));
            QCOMPARE(dialog->findChild<QSpinBox*>("repeatCount")->value(),4);
            QCOMPARE(dialog->findChild<QSpinBox*>("repeatX")->value(),-200);
            seen=true;
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        watch.start(5);
        QTest::keyClick(canvas,Qt::Key_F7);
        QTRY_VERIFY(seen);
        QCOMPARE(canvas->zoom(),zoom);
        QVERIFY(!s.dirty() && !s.canUndo());
        QTimer::singleShot(0,&window,[&] {
            auto* dialog=window.findChild<QDialog*>("boardLandDialog");
            QVERIFY(dialog);
            auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
            dialog->findChild<QPushButton*>("landConfirm")->click();
        });
        window.findChild<QAction*>("place.via")->trigger();
        QCOMPARE(s.document()->vias.size(),1);
        window.activateWindow();canvas->setFocus();
        QTRY_VERIFY(canvas->hasFocus());
        watch.disconnect();
        connect(&watch,&QTimer::timeout,&window,[&] {
            auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dialog) return;
            watch.stop();
            auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
            QCOMPARE(dialog->objectName(),QStringLiteral("repeatLandDialog"));
            QCOMPARE(dialog->findChild<QSpinBox*>("repeatCount")->value(),2);
            QCOMPARE(dialog->findChild<QSpinBox*>("repeatX")->value(),-200);
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        watch.start(5);
        QTest::keyClick(canvas,Qt::Key_F8);
        QTRY_COMPARE(s.document()->vias.size(),3);
        QCOMPARE(s.document()->vias.last().center,QPointF(-400,0));
    }
    void repeatDefaults() {
        if (!pt::trackPlacementUserEntryAvailable()) return;
        pt::MainWindow window;
        expose(window);
        const auto& s=window.editSession();
        const auto rev=s.revision();
        QVERIFY(!window.findChild<QAction*>("edit.repeat")->isEnabled());
        for (const auto& id : {QStringLiteral("repeat.x"),QStringLiteral("repeat.y"),QStringLiteral("repeat.count")}) {
            auto* action=window.findChild<QAction*>(id);
            QVERIFY(action && action->isEnabled());
            bool opened=false;
            QTimer::singleShot(0,&window,[&] {
                auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
                QCOMPARE(dialog->objectName(),QStringLiteral("repeatDefaultsDialog"));
                auto* count=dialog->findChild<QSpinBox*>("repeatCount");
                auto* dx=dialog->findChild<QSpinBox*>("repeatX");
                auto* dy=dialog->findChild<QSpinBox*>("repeatY");
                auto* buttons=dialog->findChild<QDialogButtonBox*>();
                QVERIFY(buttons && count && dx && dy && buttons->button(QDialogButtonBox::Cancel)->isDefault());
                QCOMPARE(dialog->focusWidget(),id=="repeat.x" ? dx : id=="repeat.y" ? dy : count);
                opened=true;
                if (id=="repeat.x") {
                    dx->setValue(0);
                    QVERIFY(!buttons->button(QDialogButtonBox::Ok)->isEnabled());
                    dx->setValue(-10000);dy->setValue(10000);count->setValue(1000);
                    buttons->button(QDialogButtonBox::Ok)->click();
                } else {
                    QCOMPARE(count->value(),1000);QCOMPARE(dx->value(),-10000);QCOMPARE(dy->value(),10000);
                    dy->setValue(3);
                    QTest::keyClick(dialog,Qt::Key_Return);
                    QVERIFY(!dialog->isVisible());
                }
            });
            action->trigger();
            QVERIFY(opened && !s.canUndo() && !s.dirty() && s.revision()==rev);
        }
    }
    void repeatLandCapacity() {
        if (!pt::trackPlacementUserEntryAvailable()) return;
        QTemporaryDir dir;
        QFile input(dir.filePath("limit.pcb"));
        QVERIFY(input.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        input.write("PCB FILE 4\n"+QByteArray("FF\n10 10 20 20 7\n").repeated(2046)+"ENDPCB\n");
        input.close();
        pt::MainWindow window;
        expose(window);
        auto* repeat=window.findChild<QAction*>("edit.repeat");
        auto* place=window.findChild<QAction*>("place.via");
        QVERIFY(repeat && place && window.inspectFile(input.fileName()));
        for (auto* action : {place,repeat}) {
            QVERIFY(action->isEnabled());
            QTimer::singleShot(0,&window,[&] {
                auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
                if (action==repeat) {
                    QCOMPARE(dialog->objectName(),QStringLiteral("repeatLandDialog"));
                    QCOMPARE(dialog->findChild<QSpinBox*>("repeatCount")->maximum(),1);
                }
                dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
            });
            action->trigger();
        }
        QCOMPARE(window.editSession().document()->vias.size(),2);
        QVERIFY(!repeat->isEnabled() && !place->isEnabled());
        window.findChild<QAction*>("edit.undo")->trigger();
        QVERIFY(repeat->isEnabled() && place->isEnabled());
    }
    void repeatLandDialog() {
        if (!pt::trackPlacementUserEntryAvailable()) return;
        QTemporaryDir dir;
        QFile input(dir.filePath("land.pcb"));
        QVERIFY(input.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        input.write("PCB FILE 4\nFV\n300 0 60 20\nENDPCB\n");
        input.close();
        pt::MainWindow window;
        expose(window);
        auto* repeat=window.findChild<QAction*>("edit.repeat");
        auto* place=window.findChild<QAction*>("place.pad");
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        QVERIFY(repeat && place && canvas && window.inspectFile(input.fileName()) && !repeat->isEnabled());
        QTimer::singleShot(0,&window,[&] {
            auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
            QCOMPARE(dialog->objectName(),QStringLiteral("boardLandDialog"));
            dialog->findChild<QPushButton*>("landConfirm")->click();
        });
        place->trigger();
        QVERIFY(repeat->isEnabled());
        canvas->setLayerVisible(13,false);
        QVERIFY(!repeat->isEnabled());
        canvas->setLayerVisible(13,true);
        const auto& s=window.editSession();
        const auto rev=s.revision();
        QTimer::singleShot(0,&window,[&] {
            auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
            QCOMPARE(dialog->objectName(),QStringLiteral("repeatLandDialog"));
            auto* buttons=dialog->findChild<QDialogButtonBox*>();
            QVERIFY(buttons->button(QDialogButtonBox::Cancel)->isDefault());
            dialog->findChild<QSpinBox*>("repeatCount")->setValue(3);
            buttons->button(QDialogButtonBox::Ok)->click();
            QVERIFY(dialog->isVisible() && s.revision()==rev && s.document()->pads.size()==1);
            dialog->findChild<QSpinBox*>("repeatX")->setValue(-90);
            buttons->button(QDialogButtonBox::Ok)->click();
        });
        repeat->trigger();
        QCOMPARE(s.revision(),rev+1);
        QCOMPARE(s.document()->pads.size(),4);
        QCOMPARE(s.document()->pads.last().center,QPointF(-270,0));
        window.findChild<QAction*>("edit.undo")->trigger();
        QCOMPARE(s.document()->pads.size(),1);
        window.findChild<QAction*>("edit.redo")->trigger();
        QCOMPARE(s.document()->pads.size(),4);
    }
    void keySilkGuards() {
        QTemporaryDir dir;
        QFile input(dir.filePath("guard.pcb"));
        QVERIFY(input.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        input.write("PCB FILE 4\nFS\n100 200 80 0 6 8\nREF\nFA\n300 400 90 9 8 7\nENDPCB\n");
        input.close();
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(input.fileName()));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        QTimer::singleShot(0,&window,[&] {
            auto* dialog=window.findChild<QDialog*>("boardKeyDialog");
            QVERIFY(dialog);
            auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
            const QString ps="<ESC>\n<ESC>\np\ns\n";
            const QString es="<ESC>\n<ESC>\ne\ns\n<ENTER>\nt\n";
            addKey(dialog,"<F7>",ps+"+\n<ENTER>");
            addKey(dialog,"<F8>",es+"+\n<ENTER>");
            auto* list=dialog->findChild<QListWidget*>("boardKeyList");
            QCOMPARE(list->count(),2);
            for (int i=0;i<2;++i) QVERIFY(list->item(i)->text().contains("可绑定"));
            addKey(dialog,"+","x");
            QCOMPARE(list->count(),3);
            for (int i=0;i<2;++i) QVERIFY(list->item(i)->text().contains("嵌套宏"));
            addKey(dialog,"<F2>",es+"z\n<ENTER>");
            addKey(dialog,"<F4>",ps+"y\n<ENTER>");
            QCOMPARE(list->count(),5);
            for (int i=3;i<5;++i) QVERIFY(list->item(i)->text().contains("可绑定"));
            dialog->accept();
        });
        window.findChild<QAction*>("setup.keys")->trigger();
        window.activateWindow();canvas->setFocus();
        QTRY_VERIFY(canvas->hasFocus());
        const pt::PrimitiveId text{pt::PrimitiveKind::Text,0},arc{pt::PrimitiveKind::Arc,0};
        QSignalSpy invoked(&window,&pt::MainWindow::commandInvoked);
        bool opened=false;
        QTimer guard;
        connect(&guard,&QTimer::timeout,&window,[&] {
            if (auto* d=qobject_cast<QDialog*>(QApplication::activeModalWidget())) { opened=true; d->reject(); }
        });
        guard.start(5);
        QVERIFY(canvas->focusPrimitive(text));
        QTest::keyClick(canvas,Qt::Key_F7);
        QTest::keyClick(canvas,Qt::Key_F8);
        QTest::qWait(25);
        QVERIFY(canvas->focusPrimitive(arc));
        QTest::keyClick(canvas,Qt::Key_F2);
        QTest::qWait(25);
        QVERIFY(canvas->focusPrimitive(text));
        QVERIFY(window.findChild<QAction*>("edit.string")->isEnabled());
        QTest::keyClick(canvas,Qt::Key_F2);
        QVERIFY(canvas->focusPrimitive(arc));
        QVERIFY(canvas->focusPrimitive(text));
        QTest::qWait(25);
        QTest::keyClick(canvas,Qt::Key_F2);
        canvas->setLayerVisible(7,false);
        canvas->setLayerVisible(7,true);
        QTest::qWait(25);
        QVERIFY(canvas->hasFocus());
        QTest::keyClick(canvas,Qt::Key_F4);
        const auto copy=dir.filePath("copy.pcb");
        QVERIFY(window.saveAsFile(copy));
        QTest::qWait(25);
        canvas->setFocus();
        QTRY_VERIFY(canvas->hasFocus());
        QTest::keyClick(canvas,Qt::Key_F4);
        QVERIFY(window.inspectFile(copy));
        QTest::qWait(25);
        QVERIFY(!opened && invoked.isEmpty());
        QVERIFY(!window.editSession().dirty() && !window.editSession().canUndo());
    }

    void keySilkFields() {
        QTemporaryDir dir;
        QFile input(dir.filePath("silk-key.pcb"));
        QVERIFY(input.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        const QByteArray sample="PCB FILE 4\nFS\n0100  200 080 17 6 8\r\nREF\nFA\r\n300  +0400 090 9 08 7\nENDPCB\r\n\x1a";
        input.write(sample);input.close();
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(input.fileName()));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        QTimer::singleShot(0,&window,[&] {
            auto* dialog=window.findChild<QDialog*>("boardKeyDialog");
            QVERIFY(dialog);
            auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
            const QString start="<ESC>\n<ESC>\n";
            const auto ps=start+"P\nS";
            const auto es=start+"E\nS\n<ENTER>\n";
            const auto ea=start+"E\nA\n<ENTER>\n";
            QTimer::singleShot(0,dialog,[dialog] {
                auto* edit=dialog->findChild<QDialog*>("keyEditor");
                QVERIFY(edit);
                auto cancel=qScopeGuard([&] { if (edit->isVisible()) edit->reject(); });
                edit->findChild<QLineEdit*>("legacyName")->setText("record");
                edit->findChild<QLineEdit*>("legacyTrigger")->setText("<F7>");
                auto* keys=edit->findChild<QPlainTextEdit*>("legacyInput");
                edit->findChild<QPushButton*>("recordLegacy")->click();
                QTest::keyClick(keys,Qt::Key_Escape);
                QTest::keyClick(keys,Qt::Key_Escape);
                QTest::keyClicks(keys,"psa+ <F1>|:");
                QTest::keyClick(keys,Qt::Key_Return);
                QTest::keyClick(keys,Qt::Key_End,Qt::ControlModifier);
                QCOMPARE(keys->toPlainText(),QStringLiteral("<ESC>\n<ESC>\np\ns\na\n+\n \n<\nF\n1\n>\n|\n:\n<ENTER>"));
                edit->findChild<QPushButton*>("commitLegacy")->click();
            });
            dialog->findChild<QPushButton*>("boardKeyNew")->click();
            addKey(dialog,"<F8>",es+"T\nA\n:\n \nB\n<ENTER>");
            addKey(dialog,"<F2>",es+"S\n6\n0\n<ENTER>");
            addKey(dialog,"<F4>",es+"L\n9\n0\n<ENTER>");
            addKey(dialog,"<SHIFT-F7>",ea+"R\n1\n2\n0\n<ENTER>");
            addKey(dialog,"<SHIFT-F8>",ea+"W\n1\n2\n<ENTER>");
            addKey(dialog,"<SHIFT-F2>",ea+"W");
            addKey(dialog,"<SHIFT-F4>",ps);
            addKey(dialog,"<ALT-F2>","<PGUP>\n"+ps+"\nA\n<ENTER>");
            addKey(dialog,"<ALT-F7>",ps+"\n \n<ENTER>");
            addKey(dialog,"<ALT-F8>",ea+"R\n5\n0\n0\n0\n1\n<ENTER>");
            auto* list=dialog->findChild<QListWidget*>("boardKeyList");
            QCOMPARE(list->count(),11);
            for (int i=0;i<11;++i) QVERIFY(list->item(i)->text().contains(i<8 ? "可绑定" : "仅保留"));
            dialog->accept();
        });
        window.findChild<QAction*>("setup.keys")->trigger();
        const auto& s=window.editSession();
        const auto revision=s.revision();
        const auto zoom=canvas->zoom();
        QSignalSpy invoked(&window,&pt::MainWindow::commandInvoked);
        const auto run=[&](Qt::Key key,bool shift,const char* id,QString value,bool apply,bool invalid=false) {
            window.activateWindow();canvas->setFocus();
            QTRY_VERIFY(canvas->hasFocus());
            const auto before=s.revision();
            const auto calls=invoked.count();
            QTimer watch;
            bool seen=false;
            connect(&watch,&QTimer::timeout,&window,[&] {
                auto* d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!d) return;
                watch.stop();
                auto close=qScopeGuard([&] { if (d->isVisible()) d->reject(); });
                QCOMPARE(d->objectName(),QStringLiteral("silkDialog"));
                QVERIFY(d->findChild<QLabel*>("silkKeyHint"));
                QCOMPARE(d->focusWidget()->objectName(),QString::fromLatin1(id));
                if (auto* box=d->findChild<QSpinBox*>(id)) QCOMPARE(box->value(),value.toInt());
                else QCOMPARE(d->findChild<QLineEdit*>(id)->text(),value);
                if (apply || invalid) d->findChild<QPushButton*>("silkApply")->click();
                if (invalid) {
                    QVERIFY(d->isVisible());
                    QVERIFY(!d->findChild<QLabel*>("silkNotice")->text().isEmpty());
                }
                if (!apply) QTest::keyClick(d->focusWidget(),Qt::Key_Return);
                QVERIFY(!d->isVisible());
                seen=true;
            });
            watch.start(5);
            for (auto invalidKey : {Qt::Key_F2,Qt::Key_F7,Qt::Key_F8})
                QTest::keyClick(canvas,invalidKey,Qt::AltModifier);
            QTest::keyClick(canvas,key,shift ? Qt::ShiftModifier : Qt::NoModifier);
            QTRY_VERIFY(seen);
            QCOMPARE(invoked.count(),calls+1);
            QCOMPARE(s.revision(),before+(apply ? 1 : 0));
            QCOMPARE(canvas->zoom(),zoom);
        };
        run(Qt::Key_F7,false,"silkValue","a+ <F1>|:",false);
        run(Qt::Key_F4,true,"silkValue","",false);
        QVERIFY(!s.dirty() && !s.canUndo());
        const pt::PrimitiveId text{pt::PrimitiveKind::Text,0},arc{pt::PrimitiveKind::Arc,0};
        QVERIFY(canvas->focusPrimitive(text));
        run(Qt::Key_F4,false,"silkStroke","90",false,true);
        run(Qt::Key_F8,false,"silkValue","A: B",true);
        QVERIFY(canvas->focusPrimitive(text));
        run(Qt::Key_F2,false,"silkHeight","60",true);
        QVERIFY(canvas->focusPrimitive(arc));
        run(Qt::Key_F2,true,"silkStroke","8",false);
        run(Qt::Key_F7,true,"silkHeight","120",true);
        QVERIFY(canvas->focusPrimitive(arc));
        run(Qt::Key_F8,true,"silkStroke","12",true);
        QCOMPARE(s.revision(),revision+4);
        QVERIFY(window.saveAsFile(dir.filePath("edited.pcb")));
        auto expected=sample;
        expected.replace("080 17 6 8\r\nREF","60 17 6 8\r\nA: B").replace("090 9 08","120 9 12");
        QFile copy(dir.filePath("edited.pcb"));
        QVERIFY(copy.open(QIODevice::ReadOnly));
        QCOMPARE(copy.readAll(),expected);
        run(Qt::Key_F7,false,"silkValue","a+ <F1>|:",true);
        QCOMPARE(s.document()->texts.last().value,"a+ <F1>|:");
        window.findChild<QAction*>("edit.undo")->trigger();
        QVERIFY(!s.dirty() && s.canRedo());
    }

    void moveSilkOnly() {
        QTemporaryDir dir;
        QFile input(dir.filePath("move-silk.pcb"));
        const QByteArray sample="PCB FILE 4\r\nFS\n+0100  200 080 17 6 8\r\nENDPCB\nFA\r\n300  +0400 090 9 08 7\n"
            "FA\n50 50 60 15 8 1\nFS\n60 60 50 0 8 6\nCU\nCOMP\nU1\nDIP\nTEST\n0 0 60 0 6 7\n0 0 60 0 6 7\n0 0 2 2 1\n"
            "CS\n0 0 60 0 6 7\nLABEL\nCA\n0 0 100 15 10 7\nENDCOMP\nENDPCB\r\n\x1a";
        QVERIFY(input.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        input.write(sample);input.close();
        pt::MainWindow window;
        expose(window);
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        auto* text=window.findChild<QAction*>("move.string");
        auto* arc=window.findChild<QAction*>("move.arc");
        QVERIFY(text && arc && !text->isEnabled() && !arc->isEnabled());
        QVERIFY(window.inspectFile(input.fileName()));
        const auto& s=window.editSession();
        const auto rev=s.revision();
        QCOMPARE(s.document()->texts.size(),3);
        QCOMPARE(s.document()->texts.at(1).value,"CU");
        QCOMPARE(s.document()->components.size(),1);
        for (auto kind : {pt::PrimitiveKind::Arc,pt::PrimitiveKind::Text}) {
            for (int index : {1,2}) {
                QVERIFY(canvas->focusPrimitive({kind,index}));
                QVERIFY(!arc->isEnabled() && !text->isEnabled());
            }
        }
        for (int i=0;i<5;++i) {
            const bool circle=i==1 || i==4;
            window.activateWindow();canvas->setFocus();
            QTRY_VERIFY(canvas->hasFocus());
            QVERIFY(canvas->focusPrimitive({circle ? pt::PrimitiveKind::Arc : pt::PrimitiveKind::Text,0}));
            QCOMPARE(arc->isEnabled(),circle);
            QCOMPARE(text->isEnabled(),!circle);
            bool seen=false;
            QTimer::singleShot(0,&window,[&] {
                auto* d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                QVERIFY(d);
                auto close=qScopeGuard([&] { if (d->isVisible()) d->reject(); });
                QCOMPARE(d->objectName(),QStringLiteral("silkDialog"));
                auto* x=d->findChild<QSpinBox*>("silkX");
                auto* y=d->findChild<QSpinBox*>("silkY");
                auto* apply=d->findChild<QPushButton*>("silkApply");
                QVERIFY(x && y && apply);
                QCOMPARE(d->focusWidget(),static_cast<QWidget*>(x));
                QTRY_VERIFY_WITH_TIMEOUT(x->hasFocus(),1000);
                QVERIFY(d->findChild<QLineEdit*>("silkValue")->isReadOnly());
                QVERIFY(!d->findChild<QComboBox*>("silkDirection")->isEnabled());
                QVERIFY(!d->findChild<QSpinBox*>("silkQuadrants")->isEnabled());
                QVERIFY(!d->findChild<QSpinBox*>("silkHeight")->isEnabled());
                QVERIFY(!d->findChild<QSpinBox*>("silkStroke")->isEnabled());
                d->findChild<QLineEdit*>("silkValue")->setText("CHANGED");
                d->findChild<QComboBox*>("silkDirection")->setCurrentIndex(3);
                d->findChild<QSpinBox*>("silkQuadrants")->setValue(3);
                d->findChild<QSpinBox*>("silkHeight")->setValue(42);
                d->findChild<QSpinBox*>("silkStroke")->setValue(4);
                apply->click();
                QVERIFY(d->isVisible());
                QVERIFY(d->findChild<QLabel*>("silkNotice")->text().contains("没有变化"));
                if (circle) x->setValue(-150); else y->setValue(-650);
                if (i==0) QTest::keyClick(x,Qt::Key_Return);
                else if (i==1) canvas->setLayerVisible(7,false);
                else if (i==2) QVERIFY(window.saveAsFile(dir.filePath("cancel.pcb")));
                else apply->click();
                QVERIFY(!d->isVisible());
                seen=true;
            });
            (circle ? arc : text)->trigger();
            QVERIFY(seen);
            if (i==1) canvas->setLayerVisible(7,true);
            QCOMPARE(s.revision(),rev+qMax(0,i-2));
        }
        const auto& moved=s.document()->texts.first();
        QCOMPARE(moved.position,QPointF(100,-650));
        QCOMPARE(moved.value,"ENDPCB");
        QVERIFY(moved.mirrored && moved.direction==1 && moved.layer==8 && moved.height==80 && moved.stroke==6);
        const auto& ring=s.document()->arcs.first();
        QCOMPARE(ring.center,QPointF(-150,400));
        QVERIFY(ring.quadrants==9 && ring.radius==90 && ring.width==8 && ring.layer==7);
        QVERIFY(window.saveAsFile(dir.filePath("moved.pcb")));
        QFile copy(dir.filePath("moved.pcb"));
        QVERIFY(copy.open(QIODevice::ReadOnly));
        auto expected=sample;
        expected.replace("+0100  200","+0100  -650").replace("300  +0400","-150  +0400");
        QCOMPARE(copy.readAll(),expected);
        window.findChild<QAction*>("edit.undo")->trigger();
        QCOMPARE(s.document()->arcs.first().center,QPointF(300,400));
        QCOMPARE(s.document()->texts.first().position,QPointF(100,-650));
        window.findChild<QAction*>("edit.redo")->trigger();
        QVERIFY(!s.dirty());
        QFile more(dir.filePath("fill.pcb"));
        QVERIFY(more.open(QIODevice::WriteOnly|QIODevice::NewOnly));
        more.write("PCB FILE 4\nFF\n30 40 5 10 7\nFA\n50 50 25 3 6 8\nFS\n100 200 60 1 5 7\nTEST\nENDPCB\n");
        more.close();
        QVERIFY(window.inspectFile(more.fileName()));
        for (auto kind : {pt::PrimitiveKind::Fill,pt::PrimitiveKind::Text,pt::PrimitiveKind::Arc}) {
            QVERIFY(canvas->focusPrimitive({kind,0}));
            const auto fill=kind==pt::PrimitiveKind::Fill;
            const auto action=fill ? "move.fill" : kind==pt::PrimitiveKind::Text ? "edit.string" : "edit.arc";
            bool seen=false;
            QTimer::singleShot(0,&window,[&] {
                auto* d=window.findChild<QDialog*>("silkDialog");
                QVERIFY(d);
                auto close=qScopeGuard([&] { if (d->isVisible()) d->reject(); });
                QCOMPARE(d->findChild<QSpinBox*>("silkHeight")->isEnabled(),!fill);
                QCOMPARE(d->findChild<QSpinBox*>("silkStroke")->isEnabled(),!fill);
                if (fill) d->findChild<QSpinBox*>("silkX")->setValue(125);
                else if (kind==pt::PrimitiveKind::Text) d->findChild<QLineEdit*>("silkValue")->setText("NEW");
                else d->findChild<QSpinBox*>("silkQuadrants")->setValue(15);
                d->findChild<QPushButton*>("silkApply")->click();
                QVERIFY(!d->isVisible());
                seen=true;
            });
            window.findChild<QAction*>(action)->trigger();
            QVERIFY(seen);
        }
        QCOMPARE(s.document()->fills.first().rectangle,QRectF(125,10,25,30));
        QCOMPARE(s.document()->arcs.first().quadrants,15);
        QCOMPARE(s.document()->texts.first().value,"NEW");
    }

    void repeatMixedArtworkFromMenu() {
        if (!pt::trackPlacementUserEntryAvailable()) return;
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto head = artworkFrame();
        const QByteArray tail = "ENDPCB\r\n\x1a";
        const auto input = dir.filePath("input.pcb");
        QVERIFY(pt::test::writeNew(input, head + tail));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(input));
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        auto* menu = window.findChild<QMenu*>("menu.R");
        auto* repeat = window.findChild<QAction*>("edit.repeat");
        auto* undo = window.findChild<QAction*>("edit.undo");
        auto* redo = window.findChild<QAction*>("edit.redo");
        QVERIFY(canvas && menu && repeat && undo && redo && !repeat->isEnabled());
        const auto& session = window.editSession();
        const auto save = [&](const QString& name, const QByteArray& records) {
            const auto path = dir.filePath(name + ".pcb");
            QVERIFY(window.saveAsFile(path));
            QCOMPARE(pt::test::readBytes(path), head + records + tail);
            QVERIFY(!session.dirty());
        };
        const auto place = [&](const char* command, QPoint anchor, int height, int width) {
            auto* action = window.findChild<QAction*>(command);
            QVERIFY(action && action->isEnabled());
            const auto before = session.revision();
            QVERIFY(pt::test::withDialog(window, "silkDialog", [&] { action->trigger(); }, [&](QDialog* box) {
                auto* x = box->findChild<QSpinBox*>("silkX");
                auto* y = box->findChild<QSpinBox*>("silkY");
                auto* size = box->findChild<QSpinBox*>("silkHeight");
                auto* stroke = box->findChild<QSpinBox*>("silkStroke");
                auto* apply = box->findChild<QPushButton*>("silkApply");
                QVERIFY(x && y && size && stroke && apply);
                x->setValue(anchor.x()); y->setValue(anchor.y());
                size->setValue(height); stroke->setValue(width);
                if (action->objectName() == "place.arc") {
                    auto* mask = box->findChild<QSpinBox*>("silkQuadrants");
                    QVERIFY(mask);
                    mask->setValue(9);
                } else if (action->objectName() == "place.string") {
                    auto* layer = box->findChild<QComboBox*>("silkLayer");
                    auto* text = box->findChild<QLineEdit*>("silkValue");
                    auto* direction = box->findChild<QComboBox*>("silkDirection");
                    auto* mirror = box->findChild<QCheckBox*>("silkMirror");
                    QVERIFY(layer && text && direction && mirror);
                    layer->setCurrentIndex(layer->findData(8));
                    text->setText("FA");
                    direction->setCurrentIndex(1);
                    mirror->click();
                }
                apply->click();
            }));
            QCOMPARE(session.revision(), before + 1);
            QVERIFY(repeat->isEnabled());
        };
        const auto batch = [&](int count, QPoint offset, bool checkLimit = false) {
            const auto before = session.revision();
            QVERIFY(pt::test::openMenu(canvas, menu, Qt::Key_R));
            QVERIFY(repeat->isEnabled() && menu->actions().contains(repeat));
            const auto trigger = [&] { QTest::keyClick(menu, Qt::Key_R); };
            QVERIFY(pt::test::withDialog(window, "repeatArtworkDialog", trigger, [&](QDialog* box) {
                auto* buttons = box->findChild<QDialogButtonBox*>();
                auto* copies = box->findChild<QSpinBox*>("repeatCount");
                auto* dx = box->findChild<QSpinBox*>("repeatX");
                auto* dy = box->findChild<QSpinBox*>("repeatY");
                auto* notice = box->findChild<QLabel*>("repeatTrackNotice");
                QVERIFY(buttons && copies && dx && dy && notice);
                auto* ok = buttons->button(QDialogButtonBox::Ok);
                QVERIFY(ok && buttons->button(QDialogButtonBox::Cancel)->isDefault());
                if (!count) {
                    QTest::keyClick(box, Qt::Key_Return);
                    return;
                }
                if (checkLimit) {
                    dx->setValue(0); dy->setValue(0);
                    QVERIFY(!ok->isEnabled());
                    copies->setValue(101); dx->setValue(10000);
                    ok->click();
                    QVERIFY(box->isVisible() && notice->text().contains("第 100 份"));
                    QCOMPARE(session.revision(), before);
                    QCOMPARE(session.document()->arcs.size(), 1);
                }
                if (count == 1) {
                    QCOMPARE(copies->value(), 2);
                    QCOMPARE(QPoint(dx->value(), dy->value()), offset);
                }
                copies->setValue(count); dx->setValue(offset.x()); dy->setValue(offset.y());
                if (count == 1) QVERIFY(notice->text().contains("(320, 360)"));
                QVERIFY(ok->isEnabled());
                ok->click();
            }));
            QCOMPARE(session.revision(), before + (count ? 1 : 0));
        };
        place("place.arc", {300, 900}, 90, 10);
        const QByteArray arc = "FA\r\n300 900 90 9 10 7\r\n";
        batch(0, {});
        save("original-arc", arc);
        canvas->setLayerVisible(7, false);
        QVERIFY(!repeat->isEnabled());
        canvas->setLayerVisible(7, true);
        batch(2, {300, 0}, true);
        const auto arcs = arc + "FA\r\n600 900 90 9 10 7\r\nFA\r\n900 900 90 9 10 7\r\n";
        save("arcs", arcs);
        place("place.fill", {1450, 900}, 60, 180);
        batch(3, {0, -140});
        const auto fills = arcs + "FF\r\n1450 900 1630 960 7\r\nFF\r\n1450 760 1630 820 7\r\n"
                                 "FF\r\n1450 620 1630 680 7\r\nFF\r\n1450 480 1630 540 7\r\n";
        save("fills", fills);
        place("place.string", {1100, 300}, 80, 6);
        batch(2, {-260, 20});
        const auto first = fills + "FS\r\n1100 300 80 17 6 8\r\nFA\r\n";
        const auto texts = first + "FS\r\n840 320 80 17 6 8\r\nFA\r\nFS\r\n580 340 80 17 6 8\r\nFA\r\n";
        save("text", texts);
        undo->trigger();
        QVERIFY(session.canRedo() && session.dirty());
        save("undo", first);
        redo->trigger();
        save("redo", texts);
        batch(1, {-260, 20});
        save("project", texts + "FS\r\n320 360 80 17 6 8\r\nFA\r\n");
        QCOMPARE(pt::test::readBytes(input), head + tail);
        QCOMPARE(pt::test::boardDigest(head + tail), "df1cdc62751d03d8c769bf132a84be2ff294f5e817f219f9330bb06ac62d66f9");
        QCOMPARE(pt::test::boardDigest(pt::test::readBytes(dir.filePath("project.pcb"))),
                 "c8cab6dd241f794437edc8d4733d616e07a7b61bf25b0685f4bee5de2d8d5da0");
        QVERIFY(window.inspectFile(dir.filePath("project.pcb")));
        QVERIFY(!repeat->isEnabled() && !session.canUndo() && !session.canRedo());
        QCOMPARE(session.document()->texts.last().value, "FA");
        QCOMPARE(session.document()->texts.last().position, QPointF(320, 360));
    }

    void repeatSilkDialog() {
        if (!pt::trackPlacementUserEntryAvailable()) return;
        QTemporaryDir dir;
        QFile input(dir.filePath("original.pcb"));
        QVERIFY(input.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        input.write("PCB FILE 4\nENDPCB\n");
        input.close();
        pt::MainWindow window;
        expose(window);
        auto* repeat=window.findChild<QAction*>("edit.repeat");
        auto* place=window.findChild<QAction*>("place.string");
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        QVERIFY(repeat && place && canvas && window.inspectFile(input.fileName()));
        QVERIFY(place->isEnabled() && !repeat->isEnabled());
        QTimer::singleShot(0,&window,[&] {
            auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
            QCOMPARE(dialog->objectName(),QStringLiteral("silkDialog"));
            dialog->findChild<QLineEdit*>("silkValue")->setText("<b>REF</b>");
            dialog->findChild<QSpinBox*>("silkX")->setValue(100);
            dialog->findChild<QPushButton*>("silkApply")->click();
        });
        place->trigger();
        QVERIFY(repeat->isEnabled());
        canvas->setLayerVisible(7,false);
        QVERIFY(!repeat->isEnabled());
        canvas->setLayerVisible(7,true);
        const auto rev=window.editSession().revision();
        for (int step=0;step<4;++step) {
            QVERIFY(repeat->isEnabled());
            bool opened=false;
            QTimer::singleShot(0,&window,[&] {
                auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
                QCOMPARE(dialog->objectName(),QStringLiteral("repeatArtworkDialog"));
                opened=true;
                auto* buttons=dialog->findChild<QDialogButtonBox*>();
                QVERIFY(buttons && buttons->button(QDialogButtonBox::Cancel)->isDefault());
                if (!step) {
                    QSignalSpy rejected(dialog,&QDialog::rejected);
                    QTest::keyClick(dialog,Qt::Key_Return);
                    QVERIFY(!dialog->isVisible() && rejected.size()==1);
                    return;
                }
                if (step==1) { canvas->setLayerVisible(7,false); QVERIFY(!dialog->isVisible()); return; }
                if (step==2) {
                    QVERIFY(window.saveAsFile(dir.filePath("saved.pcb")));
                    QVERIFY(!dialog->isVisible());
                    return;
                }
                auto* ok=buttons->button(QDialogButtonBox::Ok);
                auto* dx=dialog->findChild<QSpinBox*>("repeatX");
                dx->setValue(0);
                QVERIFY(!ok->isEnabled());
                dx->setValue(-50);
                dialog->findChild<QSpinBox*>("repeatCount")->setValue(3);
                ok->click();
            });
            repeat->trigger();
            QVERIFY(opened);
            canvas->setLayerVisible(7,true);
            QCOMPARE(window.editSession().revision(),rev+(step==3));
        }
        const auto& s=window.editSession();
        QCOMPARE(s.document()->texts.size(),4);
        QCOMPARE(s.document()->texts.last().position,QPointF(-50,0));
        QCOMPARE(s.document()->texts.last().value,QStringLiteral("<b>REF</b>"));
        window.findChild<QAction*>("edit.undo")->trigger();
        QCOMPARE(s.document()->texts.size(),1);
        window.findChild<QAction*>("edit.undo")->trigger();
        QVERIFY(!repeat->isEnabled() && s.dirty());
        window.findChild<QAction*>("edit.redo")->trigger();
        QVERIFY(repeat->isEnabled() && !s.dirty());
        bool replaced=false;
        QTimer::singleShot(0,&window,[&] {
            auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
            QVERIFY(window.inspectFile(input.fileName()));
            replaced=!dialog->isVisible();
        });
        repeat->trigger();
        QVERIFY(replaced && !repeat->isEnabled() && !s.dirty() && s.document()->texts.isEmpty());
    }
    void mainLibraryCommands() {
        pt::MainWindow window;
        expose(window);
        const auto revision=window.editSession().revision();
        for (const auto id : {"library.add","library.merge"}) {
            auto* command=window.findChild<QAction*>(id);
            QVERIFY(command && command->isEnabled());
            bool shown=false;
            QTimer::singleShot(0,&window,[&] {
                auto* manager=window.findChild<QDialog*>("catalogManager");
                QVERIFY(manager);
                shown=manager->isVisible() && manager->findChild<QPushButton*>("catalogNew")->isEnabled()
                    && !manager->findChild<QPushButton*>("catalogSave")->isEnabled();
                manager->reject();
            });
            command->trigger();
            QVERIFY(shown);
            QCOMPARE(window.editSession().revision(),revision);
        }
    }

    void boardColorScope() {
        pt::MainWindow window;
        expose(window);
        auto* board=window.findChild<pt::BoardCanvas*>();
        auto* action=window.findChild<QAction*>("setup.palette");
        QVERIFY(action && board);
        const auto original=board->boardColors();
        QCOMPARE(original.size(),17);
        board->setLayerVisible(2,false);
        for (int n=0;n<3;++n) {
            QTimer::singleShot(0,&window,[&] {
                auto* dlg=window.findChild<QDialog*>("boardPaletteDialog"); QVERIFY(dlg);
                auto guard=qScopeGuard([dlg]{ if (dlg->isVisible()) dlg->reject(); });
                auto* top=dlg->findChild<QLineEdit*>("boardColor1");
                auto* ok=dlg->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
                QVERIFY(ok->isEnabled());
                if (n==2) { dlg->findChild<QPushButton*>("resetBoardColors")->click(); ok->click(); return; }
                top->setText("red"); QVERIFY(!ok->isEnabled());
                top->setText(original.value(0).name()); QVERIFY(!ok->isEnabled());
                top->setText("#55ffff"); QVERIFY(ok->isEnabled());
                if (n) ok->click(); else dlg->reject();
            });
            action->trigger();
            QCOMPARE(board->boardColors().value(1),n==1 ? QColor("#55ffff") : original.value(1));
            QVERIFY(!board->layerVisible(2));
            QVERIFY(!window.editSession().dirty());
        }
        QCOMPARE(board->boardColors(),original);
    }

    void menuColorScope() {
        pt::MainWindow window;
        expose(window);
        auto* action=window.findChild<QAction*>("setup.menu_colors");
        QVERIFY(action && action->isEnabled());
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        const auto prior=canvas->styleSheet();
        for (int step=0;step<3;++step) {
            QTimer::singleShot(0,&window,[&] {
                auto* dlg=window.findChild<QDialog*>("menuColorsDialog"); QVERIFY(dlg);
                auto guard=qScopeGuard([dlg]{ if (dlg->isVisible()) dlg->reject(); });
                auto* custom=dlg->findChild<QCheckBox*>("customMenuColors");
                auto* bg=dlg->findChild<QLineEdit*>("menuColor0");
                auto* fg=dlg->findChild<QLineEdit*>("menuColor1");
                auto* ok=dlg->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
                QCOMPARE(custom->isChecked(),step==2);
                if (step==2) { custom->setChecked(false); ok->click(); return; }
                custom->setChecked(true);
                bg->setText("#000000;}"); QVERIFY(!ok->isEnabled());
                bg->setText("#101010"); fg->setText("#111111"); QVERIFY(!ok->isEnabled());
                fg->setText("#FFFFFF"); QVERIFY(ok->isEnabled());
                if (step) ok->click(); else dlg->reject();
            });
            action->trigger();
            QCOMPARE(window.menuBar()->styleSheet().contains("#101010"),step==1);
            for (const auto& menu : pt::commandCatalog())
                QCOMPARE(window.findChild<QMenu*>("menu."+menu.key)->styleSheet(),window.menuBar()->styleSheet());
            QCOMPARE(canvas->styleSheet(),prior);
        }
    }

    void catalogHasSeventeenUniqueEntries() {
        const auto& menus = pt::commandCatalog();
        QCOMPARE(menus.size(), 17);
        QSet<QString> menuKeys;
        QSet<QString> commandIds;
        QSet<QString> shortcuts;
        for (const auto& menu : menus) {
            QVERIFY(!menuKeys.contains(menu.key));
            QVERIFY(menu.title.contains(QStringLiteral("&") + menu.key));
            menuKeys.insert(menu.key);
            QVERIFY(!menu.commands.isEmpty());
            for (const auto& command : menu.commands) {
                QVERIFY(!commandIds.contains(command.id));
                commandIds.insert(command.id);
                for (const auto& key : command.shortcuts) {
                    QVERIFY(!shortcuts.contains(key));
                    shortcuts.insert(key);
                }
            }
        }
    }

    void inspectionDoesNotChangeInput() {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const QString path = temporary.filePath(QStringLiteral("样例.PCB"));
        const QByteArray original("PCB FILE 4\r\nFT\r\n10 20 30 40 12 1\r\nFV\r\n10 20 24 12\r\nENDPCB\r\n");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(original), original.size());
        file.close();
        const auto result = pt::LegacyPcbInspector::inspect(path);
        QVERIFY2(result.succeeded(), qPrintable(result.error));
        QCOMPARE(result.info.byteSize, original.size());
        QCOMPARE(result.info.markerCounts.value(QStringLiteral("FT")), 1);
        QCOMPARE(result.info.markerCounts.value(QStringLiteral("FV")), 1);
        QCOMPARE(result.info.sha256, QString::fromLatin1(QCryptographicHash::hash(original, QCryptographicHash::Sha256).toHex()));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), original);
    }

    void invalidFileBoundariesAreRejected_data() {
        QTest::addColumn<QByteArray>("bytes");
        QTest::newRow("unsupported-header") << QByteArray("PCB FILE 5\nENDPCB\n");
        QTest::newRow("truncated") << QByteArray("PCB FILE 4\nFT\n1 2 3\n");
        QTest::newRow("trailing-record") << QByteArray("PCB FILE 4\nENDPCB\nFT\n");
        QTest::newRow("empty") << QByteArray();
        QTest::newRow("binary") << (QByteArray("PCB FILE 4\n") + QByteArray(1, '\0') + QByteArray("\nENDPCB\n"));
    }

    void invalidFileBoundariesAreRejected() {
        QFETCH(QByteArray, bytes);
        QTemporaryDir temporary;
        QFile file(temporary.filePath(QStringLiteral("invalid.pcb")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(bytes), bytes.size());
        file.close();
        const auto result = pt::LegacyPcbInspector::inspect(file.fileName());
        QVERIFY(!result.succeeded());
        QVERIFY(!result.error.isEmpty());
    }

    void nonexistentFileIsRejected() {
        QTemporaryDir temporary;
        QVERIFY(!pt::LegacyPcbInspector::inspect(temporary.filePath(QStringLiteral("missing.pcb"))).succeeded());
    }

    void oversizedFilesAreRejectedBeforeReading() {
        QTemporaryDir temporary;
        QFile file(temporary.filePath(QStringLiteral("oversized.pcb")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QVERIFY(file.resize(64 * 1024 * 1024 + 1));
        file.close();
        const auto result = pt::LegacyPcbInspector::inspect(file.fileName());
        QVERIFY(!result.succeeded());
        QVERIFY(result.error.contains(QStringLiteral("64 MiB")));
    }

    void sheetScaleAndOrientation() {
        pt::StudioSession s;
        QVERIFY(s.addTrack({500,1000},{1500,1000},60,1));
        const auto b=s.snapshot();
        const auto page=pt::printSheet(*b,1,false,false,false);
        QVERIFY2(page.output.bytes.startsWith("%PDF-"),qPrintable(page.output.error));
        QVERIFY(page.output.bytes.trimmed().endsWith("%%EOF"));
        QCOMPARE(page.page.size(),QSize(840,1188));
        QCOMPARE(page.scale,1.0);
        QVERIFY(page.page.pixelColor(370,590).lightness()<100);
        QVERIFY(page.page.pixelColor(470,590).lightness()>200);
        const auto reflected=pt::printSheet(*b,1,false,false,true);
        QVERIFY(reflected.page.pixelColor(470,590).lightness()<100);
        QVERIFY(reflected.page.pixelColor(370,590).lightness()>200);
        QVERIFY(s.resizeBoard(20000,20000));
        QVERIFY(!pt::printSheet(*s.snapshot(),1,true,false,false).output.error.isEmpty());
        auto scaled=pt::printSheet(*s.snapshot(),1,true,true,false);
        QCOMPARE(scaled.page.size(),QSize(1188,840));
        QVERIFY(scaled.scale<1 && scaled.scale>0);
    }

    void independentStudioCommandIsAvailableWithoutOpeningBoard() {
        pt::MainWindow window;
        auto* action = window.findChild<QAction*>(QStringLiteral("file.studio"));
        QVERIFY(action);
        QVERIFY(action->isEnabled());
        QCOMPARE(action->text(), QStringLiteral("新建独立画板项目(&I)…"));
        QCOMPARE(action->shortcuts(), QList<QKeySequence>{QKeySequence(QStringLiteral("Ctrl+Alt+B"))});
        QVERIFY(action->toolTip().contains(QStringLiteral("隔离")));
        QCOMPARE(action->statusTip(), action->toolTip());
        QVERIFY(!window.findChild<QAction*>(QStringLiteral("file.save"))->isEnabled());
    }

    void boardDimensionsDistinguishOutlineAndExtent() {
        pt::BoardDocument b;
        QVERIFY(b.dimensionsText().contains(QStringLiteral("没有可量取")));
        QVERIFY(!b.dimensionsText().contains("1000.00 mil"));
        b.tracks.append({{-50,-100},{950,-100},8,11});
        b.tracks.append({{950,-100},{950,400},8,11});
        b.tracks.append({{-300,-200},{1200,800},15,6});
        const auto text = b.dimensionsText();
        QVERIFY(text.contains(QStringLiteral("最小 X：-50.00 mil / -1.2700 mm")));
        QVERIFY(text.contains(QStringLiteral("X 尺寸：1000.00 mil / 25.4000 mm")));
        QVERIFY(text.contains(QStringLiteral("Y 尺寸：500.00 mil / 12.7000 mm")));
        QVERIFY(text.contains(QStringLiteral("X 尺寸：1515.00 mil")));
        pt::MainWindow window;
        QVERIFY(!window.findChild<QAction*>(QStringLiteral("info.board"))->isEnabled());
    }

    void unimplementedEditingCannotExecute() {
        pt::MainWindow window;
        for (const auto& menu : pt::commandCatalog()) {
            for (const auto& spec : menu.commands) {
                auto* action = window.findChild<QAction*>(spec.id);
                QVERIFY(action);
                if (!spec.implemented) {
                    QVERIFY(!action->isEnabled());
                    QVERIFY(action->text().contains(QStringLiteral("未实现")));
                }
            }
        }
        QVERIFY(!window.findChild<QAction*>(QStringLiteral("file.close"))->isEnabled());
    }

    void allLegacyMenuKeysWork() {
        pt::MainWindow window;
        expose(window);
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        QVERIFY(canvas);
        for (const auto& spec : pt::commandCatalog()) {
            canvas->setFocus();
            QTest::keyClick(canvas, static_cast<Qt::Key>(spec.key.front().unicode()));
            auto* menu = window.findChild<QMenu*>(QStringLiteral("menu.") + spec.key);
            QVERIFY(menu);
            QTRY_VERIFY(menu->isVisible());
            if (spec.key=="C" || spec.key=="J" || spec.key=="U" || (spec.key=="R" && pt::trackPlacementUserEntryAvailable())) {
                auto* entry=window.findChild<QAction*>(spec.key=="U" ? "edit.undelete" : spec.key=="C" ? "current.via"
                                                       : spec.key=="J" ? "jump.pad" : "edit.repeat");
                QVERIFY(entry && menu->actions().contains(entry));
                const auto metrics=menu->fontMetrics();
                const auto shortcut=spec.key=="J" ? window.findChild<QAction*>("jump.origin")->shortcut().toString(QKeySequence::NativeText) : QString();
                QVERIFY(menu->actionGeometry(entry).width()>=metrics.horizontalAdvance(entry->text())
                        +metrics.horizontalAdvance(shortcut)+3*metrics.height());
            }
            QTest::keyClick(menu, Qt::Key_Escape);
            QTRY_VERIFY(!menu->isVisible());
        }
    }

    void altMenuAccessWorks() {
        pt::MainWindow window;
        expose(window);
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        canvas->setFocus();
        QTest::keyClick(canvas, Qt::Key_F, Qt::AltModifier);
        auto* menu = window.findChild<QMenu*>(QStringLiteral("menu.F"));
        QTRY_VERIFY(menu->isVisible());
        QTest::keyClick(menu, Qt::Key_Escape);
    }

    void textFieldsKeepTheirLetters() {
        pt::MainWindow window;
        expose(window);
        QLineEdit edit(&window);
        edit.setGeometry(50, 160, 240, 36);
        edit.show();
        edit.raise();
        edit.setFocus();
        QTest::keyClicks(&edit, "file");
        QCOMPARE(edit.text(), QStringLiteral("file"));
        QVERIFY(QApplication::activePopupWidget() == nullptr);
    }

    void menuAndShortcutUseTheSameCommand() {
        pt::MainWindow window;
        expose(window);
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        auto* action = window.findChild<QAction*>(QStringLiteral("view.grid"));
        auto* menu = window.findChild<QMenu*>(QStringLiteral("menu.G"));
        QSignalSpy spy(&window, &pt::MainWindow::commandInvoked);
        canvas->setFocus();
        QTest::keyClick(canvas, Qt::Key_G);
        QTRY_VERIFY(menu->isVisible());
        QTest::mouseClick(menu, Qt::LeftButton, Qt::NoModifier, menu->actionGeometry(action).center());
        QTRY_COMPARE(spy.size(), 1);
        QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("view.grid"));
        QVERIFY(!canvas->gridVisible());
        QVERIFY(!action->isChecked());
        canvas->setFocus();
        QTest::keyClick(canvas, Qt::Key_G, Qt::ControlModifier);
        QTRY_COMPARE(spy.size(), 2);
        QCOMPARE(spy.at(1).at(0).toString(), QStringLiteral("view.grid"));
        QVERIFY(canvas->gridVisible());
        QVERIFY(action->isChecked());
    }

    void legacyZoomKeysWork() {
        pt::MainWindow window;
        expose(window);
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        canvas->setFocus();
        QCOMPARE(canvas->zoom(), 1.0);
        QTest::keyClick(canvas, Qt::Key_F6);
        QTRY_VERIFY(canvas->zoom() > 1.0);
        QTest::keyClick(canvas, Qt::Key_F5);
        QTRY_VERIFY(qAbs(canvas->zoom() - 1.0) < 0.0001);
        for (int i = 0; i < 100; ++i) canvas->zoomOut();
        QCOMPARE(canvas->zoom(), 0.125);
        for (int i = 0; i < 100; ++i) canvas->zoomIn();
        QCOMPARE(canvas->zoom(), 16.0);
    }

    void sourceReadOnlyAndFailedOpenKeepsCurrentBoard() {
        QTemporaryDir temporary;
        const QString path = temporary.filePath(QStringLiteral("sample.pcb"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("PCB FILE 4\nENDPCB\n");
        file.close();
        pt::MainWindow window;
        QVERIFY(window.inspectFile(path));
        auto* text = window.findChild<QPlainTextEdit*>(QStringLiteral("fileInfoText"));
        QVERIFY(text->toPlainText().contains(QStringLiteral("原输入（始终只读")));
        QVERIFY(text->toPlainText().contains(QStringLiteral("不覆盖任何已有文件")));
        QVERIFY(window.findChild<QAction*>(QStringLiteral("file.save_as"))->isEnabled());
        QVERIFY(window.findChild<QAction*>(QStringLiteral("file.close"))->isEnabled());
        QVERIFY(!window.findChild<QAction*>(QStringLiteral("file.save"))->isEnabled());
        window.findChild<QAction*>(QStringLiteral("file.close"))->trigger();
        QVERIFY(text->toPlainText().contains(QStringLiteral("尚未打开文件")));
        QVERIFY(window.inspectFile(path));
        QVERIFY(!window.inspectFile(temporary.filePath(QStringLiteral("missing.pcb"))));
        QVERIFY(window.windowTitle().contains(QStringLiteral("sample.pcb")));
        QVERIFY(window.findChild<QAction*>(QStringLiteral("file.close"))->isEnabled());
        QVERIFY(text->toPlainText().contains(QStringLiteral("未修改")));
    }
};

QTEST_MAIN(ShellTests)
#include "ShellTests.moc"

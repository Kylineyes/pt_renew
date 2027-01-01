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
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QSet>
#include <QSignalBlocker>
#include <QSignalSpy>
#include <QSpinBox>
#include <QWheelEvent>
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

    static bool bindKeys(pt::MainWindow& window, const QList<QPair<QString, QString>>& entries) {
        auto* setup = window.findChild<QAction*>("setup.keys");
        return setup && setup->isEnabled() && pt::test::withDialog(window, "boardKeyDialog", [&] {
            setup->trigger();
        }, [&](QDialog* box) {
            for (const auto& entry : entries) addKey(box, entry.first, entry.second);
            auto* list = box->findChild<QListWidget*>("boardKeyList");
            auto* buttons = box->findChild<QDialogButtonBox*>();
            QVERIFY(list && buttons);
            QCOMPARE(list->count(), entries.size());
            for (int i = 0; i < list->count(); ++i) QVERIFY(list->item(i)->text().contains("可绑定"));
            buttons->button(QDialogButtonBox::Ok)->click();
        });
    }

    static bool saveMatches(pt::MainWindow& window, const QString& path, const QByteArray& expected) {
        return window.saveAsFile(path) && !window.editSession().dirty() && pt::test::readBytes(path) == expected;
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

    void jumpPinMenuAndExactKey() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto bytes = artworkFrame() + "FV\n900 1100 60 20\nFP\n400 500 100 60 2 0 0 6\nU-1-A:2\n"
            "FP\n1450 950 80 80 1 0 0 1\nTP:3\nFP\n1400 350 70 70 1 30 0 13\n\n"
            "COMP\nU-1\nDIP\nTEST\n80 100 60 0 6 7\n160 160 60 0 6 7\n1000 800 2 2 1\n"
            "CP\n1000 800 100 100 1 30 0 13\nA:2\nCP\n1200 800 100 100 1 30 0 13\nA:20\nENDCOMP\nENDPCB\r\n\x1a";
        QCOMPARE(pt::test::boardDigest(bytes), "27c31187045c0e9d58a52b13f0eb30979ebc52ab36813fff9ea349b33e9be8de");
        const auto path = dir.filePath("pins.pcb");
        QVERIFY(pt::test::writeNew(path, bytes));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(path));
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        QVERIFY(canvas && canvas->focusPrimitive({pt::PrimitiveKind::Track, 0}));
        const auto selection = canvas->selection();
        const auto revision = window.editSession().revision();
        canvas->zoomIn();
        const auto zoom = canvas->zoom();
        const QString jp = "<ESC>\n<ESC>\nJ\nP\n";
        QVERIFY(bindKeys(window, {{"<F7>", jp + "u\n-\n1\n-\na\n:\n2\n<ENTER>"}, {"<F8>", jp + "u\n-\n1\n<ENTER>"}}));
        enum Step { Fragment, Unnamed, Prefix, Duplicate, FreeOnly, Hidden };
        for (const auto step : {Fragment, Unnamed, Prefix, Duplicate, FreeOnly, Hidden}) {
            if (step == FreeOnly) canvas->setLayerVisible(13, false);
            if (step == Hidden) canvas->setLayerVisible(6, false);
            const auto inspect = [&](QDialog* box) {
                auto* filter = box->findChild<QLineEdit*>("jumpPadSearch");
                auto* list = box->findChild<QListView*>("jumpPadList");
                auto* body = box->findChild<QLineEdit*>("jumpPadBody");
                auto* buttons = box->findChild<QDialogButtonBox*>();
                QVERIFY(filter && list && body && buttons);
                auto* ok = buttons->button(QDialogButtonBox::Ok);
                QCOMPARE(filter->isReadOnly(), step >= Prefix);
                if (step == Fragment) QTest::keyClicks(filter, "1-a:2");
                const int count = list->model()->rowCount();
                if (step == Prefix || step == Hidden) {
                    QVERIFY(count == 0 && !ok->isEnabled() && body->text().isEmpty());
                    box->reject();
                    return;
                }
                if (step == FreeOnly) QCOMPARE(count, 1);
                else {
                    QCOMPARE(count, step == Fragment ? 3 : step == Unnamed ? 5 : 2);
                    QVERIFY(!ok->isEnabled());
                    const auto index = list->model()->index(step == Duplicate ? 1 : 2, 0);
                    QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, list->visualRect(index).center());
                    QCOMPARE(list->currentIndex(), index);
                }
                QVERIFY(ok->isEnabled());
                if (step == Unnamed) QVERIFY(body->text().contains("无名焊盘"));
                else QCOMPARE(body->text(), step == Fragment ? "U-1-A:20" : "U-1-A:2");
                ok->click();
            };
            if (step < Prefix) QVERIFY(pt::test::menuDialog(canvas, Qt::Key_J, Qt::Key_P, "jumpPadDialog", inspect));
            else QVERIFY(pt::test::keyDialog(canvas, step == Prefix ? Qt::Key_F8 : Qt::Key_F7, "jumpPadDialog", inspect));
            const QPointF expected = step == Fragment ? QPointF(1200, 800) : step <= Prefix ? QPointF(1400, 350)
                : step == Duplicate ? QPointF(1000, 800) : QPointF(400, 500);
            QVERIFY(QLineF(canvas->screenToBoard(canvas->rect().center()), expected).length() < 0.001);
            QCOMPARE(canvas->zoom(), zoom);
            QVERIFY(canvas->selection() == selection && !window.editSession().dirty());
            QCOMPARE(window.editSession().revision(), revision);
        }
        QVERIFY(saveMatches(window, dir.filePath("project.pcb"), bytes));
        QCOMPARE(pt::test::readBytes(path), bytes);
    }

    void jumpNetworkSourceRoundTrip() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto bytes = artworkFrame() + "COMP\nU1\nDIP\nTEST\n900 900 60 0 6 7\n980 900 60 0 6 7\n900 800 2 1 1\n"
            "CP\n1000 800 100 100 1 30 0 13\n1\nCP\n1200 800 100 70 2 0 0 6\n2\nCP\n1400 800 100 70 2 0 0 1\n3\nENDCOMP\n"
            "COMP\nU10\nU1\nU1\n100 400 60 0 6 7\n180 400 60 0 6 7\n300 350 2 2 1\nENDCOMP\nENDPCB\r\n\x1a";
        const QByteArray nets = "(\nU1\nU1-1\nU1-2\nU1-3\n)\n(\nU10\nU1-3\n)\n";
        const QByteArray variants = "(\nU1\nU1-2\n)\n(\nu1\nU1-1\n)\n";
        const auto input = dir.filePath("targets.pcb"), external = dir.filePath("targets.net"), other = dir.filePath("other.net");
        QCOMPARE(pt::test::boardDigest(bytes), "5b30278b87208688fa605bff57016cd29837d33cefb4b2f39ab6977d86573b42");
        QCOMPARE(pt::test::boardDigest(nets), "1c9f79d8e632aeec3a4ace2dcaf1604a30b0ff8fdfde21ed4be5c28c1af945da");
        QVERIFY(pt::test::writeNew(input, bytes) && pt::test::writeNew(external, nets) && pt::test::writeNew(other, variants));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(input));
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        auto* browser = window.findChild<pt::NetlistBrowser*>();
        auto* jump = window.findChild<QAction*>("jump.net");
        QVERIFY(canvas && browser && jump && !jump->isEnabled());
        const QString j = "<ESC>\n<ESC>\nJ\n";
        QVERIFY(bindKeys(window, {{"<F7>", j + "C\nu\n1\n<ENTER>"}, {"<F8>", j + "N\nu\n1\n<ENTER>"},
                                  {"<F2>", j + "N\nU\n1\n<ENTER>"}, {"<F4>", j + "N\nU\n1\n-\n1\n<ENTER>"}}));
        const auto revision = window.editSession().revision();
        const auto center = [&] { return canvas->screenToBoard(canvas->rect().center()); };
        const auto locate = [&](Qt::Key key, int count, QPointF point, bool change = false) {
            const auto before = center();
            const auto zoom = canvas->zoom();
            const auto pins = canvas->netPads();
            QVERIFY(pt::test::keyDialog(canvas, key, "jumpKeyTargetDialog", [&](QDialog* box) {
                auto* list = box->findChild<QListView*>("jumpKeyTargets");
                auto* buttons = box->findChild<QDialogButtonBox*>();
                QVERIFY(list && buttons && buttons->button(QDialogButtonBox::Cancel)->isDefault());
                auto* ok = buttons->button(QDialogButtonBox::Ok);
                QCOMPARE(list->model()->rowCount(), count);
                QCOMPARE(ok->isEnabled(), count == 1);
                if (count == 2) {
                    const auto index = list->model()->index(1, 0);
                    QVERIFY(index.data().toString().contains("U1-2"));
                    QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, list->visualRect(index).center());
                    QVERIFY(ok->isEnabled());
                }
                if (change) {
                    QSignalSpy accepted(box, &QDialog::accepted);
                    QVERIFY(browser->loadFile(other));
                    QVERIFY(!box->isVisible() && accepted.isEmpty());
                } else if (count) ok->click();
                else box->reject();
            }));
            QVERIFY(QLineF(center(), change || !count ? before : point).length() < 0.001);
            QCOMPARE(canvas->zoom(), zoom);
            if (!change) QCOMPARE(canvas->netPads(), pins);
            QCOMPARE(window.editSession().revision(), revision);
            QVERIFY(!window.editSession().dirty() && !window.editSession().canUndo());
        };
        locate(Qt::Key_F7, 1, {900, 800});
        QVERIFY(browser->loadFile(external) && jump->isEnabled());
        locate(Qt::Key_F4, 0, {});
        locate(Qt::Key_F8, 2, {1200, 800});
        canvas->setLayerVisible(6, false);
        locate(Qt::Key_F8, 1, {1000, 800});
        canvas->setLayerVisible(13, false);
        locate(Qt::Key_F8, 0, {});
        canvas->setLayerVisible(6, true);
        canvas->setLayerVisible(13, true);
        canvas->centerOn({20, 30});
        locate(Qt::Key_F8, 2, {}, true);
        locate(Qt::Key_F8, 1, {1000, 800});
        locate(Qt::Key_F2, 1, {1200, 800});
        canvas->setLayerVisible(6, false);
        locate(Qt::Key_F2, 0, {});
        QVERIFY(browser->loadFile(external));
        locate(Qt::Key_F8, 1, {1000, 800});
        window.findChild<QAction*>("netlist.clear")->trigger();
        QVERIFY(!jump->isEnabled() && !browser->netlist());
        QVERIFY(saveMatches(window, dir.filePath("project.pcb"), bytes));
        QCOMPARE(pt::test::readBytes(input), bytes);
        QCOMPARE(pt::test::readBytes(external), nets);
        QCOMPARE(pt::test::readBytes(other), variants);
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

    void restoreDeletedTracksInBatches() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QByteArray head = "PCB FILE 4\r\n", tail = "FT\r\n0 700 800 700 12 1 1\r\nENDPCB\r\n";
        const QByteArray first = "FT\r\n0 100 800 100 12 1 1\r\n";
        const QByteArray pair = "FT\r\n0 300 800 300 12 6 1\r\nFT\r\n0 500 800 500 12 1 1\r\n";
        const auto original = head + first + pair + tail;
        const auto input = dir.filePath("tracks.pcb");
        QCOMPARE(pt::test::boardDigest(original), "006c5023cd0c13b23622b79da1245a39ea9a60aeea17e9182ff4d00da96caf26");
        QVERIFY(pt::test::writeNew(input, original));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(input));
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        auto* restore = window.findChild<QAction*>("edit.undelete");
        auto* remove = window.findChild<QAction*>("delete.track");
        QVERIFY(canvas && restore && remove && !restore->isEnabled());
        const QString u = "<ESC>\n<ESC>\nU\n";
        QVERIFY(bindKeys(window, {{"<F7>", u + "2\n<ENTER>"}, {"<F8>", u + "5\n0\n0\n0\n<ENTER>"}}));
        const auto& session = window.editSession();
        const auto initial = session.original();
        for (int i = 0; i < 3; ++i) {
            QVERIFY(pt::test::focusCanvas(canvas));
            canvas->centerOn({400, qreal(100 + 200 * i)});
            QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, canvas->rect().center());
            QVERIFY(remove->isEnabled() && canvas->selection());
            QVERIFY(session.document()->tracks.at(canvas->selection()->index).identity == initial->tracks.at(i).identity);
            QTest::keyClick(canvas, Qt::Key_Delete);
            QTRY_COMPARE(session.deletedTrackCount(), i + 1);
            QVERIFY(restore->isEnabled());
        }
        QVERIFY(saveMatches(window, dir.filePath("deleted.pcb"), head + tail));
        const auto deleted = session.revision();
        enum Step { Manual, Limit, Hidden, Two, Last };
        const auto recover = [&](Step step) {
            const auto inspect = [&](QDialog* box) {
                auto* count = box->findChild<QSpinBox*>("restoreTrackCount");
                auto* rows = box->findChild<QListWidget*>("restoreTrackRows");
                auto* hint = box->findChild<QLabel*>("restoreKeyHint");
                auto* buttons = box->findChild<QDialogButtonBox*>();
                QVERIFY(count && rows && buttons && buttons->button(QDialogButtonBox::Cancel)->isDefault());
                auto* ok = buttons->button(QDialogButtonBox::Ok);
                QCOMPARE(count->maximum(), step == Last ? 1 : 3);
                QCOMPARE(count->value(), step == Limit ? 3 : step == Manual || step == Last ? 1 : 2);
                QCOMPARE(rows->count(), count->value());
                for (int i = 0; i < rows->count(); ++i)
                    QVERIFY(rows->item(i)->text().contains(QStringLiteral("原第 %1 行").arg(step == Last ? 2 : 6 - 2 * i)));
                QCOMPARE(hint != nullptr, step != Manual);
                if (step == Limit || step == Last) QVERIFY(hint->text().contains("5000"));
                QCOMPARE(ok->isEnabled(), step != Hidden);
                if (step == Hidden) {
                    count->setValue(1);
                    QVERIFY(ok->isEnabled() && rows->count() == 1);
                }
                if (step == Two || step == Last) ok->click();
                else QTest::keyClick(box, Qt::Key_Return);
            };
            if (step == Manual) QVERIFY(pt::test::menuDialog(canvas, Qt::Key_U, Qt::Key_U, "restoreTracksDialog", inspect));
            else QVERIFY(pt::test::keyDialog(canvas, step == Limit || step == Last ? Qt::Key_F8 : Qt::Key_F7,
                                            "restoreTracksDialog", inspect));
        };
        recover(Manual);
        recover(Limit);
        canvas->setLayerVisible(6, false);
        recover(Hidden);
        canvas->setLayerVisible(6, true);
        QCOMPARE(session.revision(), deleted);
        QVERIFY(!session.dirty() && session.deletedTrackCount() == 3);
        QVERIFY(saveMatches(window, dir.filePath("cancel.pcb"), head + tail));
        recover(Two);
        QCOMPARE(session.revision(), deleted + 1);
        QCOMPARE(session.deletedTrackCount(), 1);
        QCOMPARE(session.document()->tracks.size(), 3);
        for (int i = 0; i < 3; ++i) QVERIFY(session.document()->tracks.at(i).identity == initial->tracks.at(i + 1).identity);
        QVERIFY(saveMatches(window, dir.filePath("two.pcb"), head + pair + tail));
        window.findChild<QAction*>("edit.undo")->trigger();
        QVERIFY(session.dirty() && session.canRedo() && session.deletedTrackCount() == 3);
        QVERIFY(saveMatches(window, dir.filePath("undo.pcb"), head + tail));
        window.findChild<QAction*>("edit.redo")->trigger();
        QVERIFY(session.dirty() && session.deletedTrackCount() == 1);
        QVERIFY(saveMatches(window, dir.filePath("redo.pcb"), head + pair + tail));
        recover(Last);
        QVERIFY(!restore->isEnabled() && !session.deletedTrackCount());
        QCOMPARE(session.document()->tracks.size(), 4);
        for (int i = 0; i < 4; ++i) QVERIFY(session.document()->tracks.at(i).identity == initial->tracks.at(i).identity);
        const auto project = dir.filePath("project.pcb");
        QVERIFY(saveMatches(window, project, original));
        QCOMPARE(pt::test::readBytes(input), original);
        QVERIFY(window.inspectFile(project) && !restore->isEnabled() && !session.canUndo());
    }

    void mixedRestoreTrackBatch() {
        QTemporaryDir dir;
        const auto path=dir.filePath("batch.pcb");
        const QByteArray b="FT\n100 400 1000 400 12 1 0\n",silk="FT\n200 800 900 800 8 8\n",tail="ENDPCB\r\n\x1a";
        const auto input=artworkFrame()+b+silk+tail;
        QVERIFY(pt::test::writeNew(path,input));
        pt::MainWindow w;
        expose(w);
        QVERIFY(w.inspectFile(path));
        auto* canvas=w.findChild<pt::BoardCanvas*>();
        const auto& s=w.editSession();
        const auto focus=[&](int index) { return canvas->focusPrimitive({pt::PrimitiveKind::Track,index}); };
        QVERIFY(focus(6) && w.deleteSelectedTrack()); // 底丝印 FT
        QVERIFY(focus(4) && w.deleteSelectedTrack()); // 自由信号线 A
        QVERIFY(focus(4) && w.moveSelectedTrack({0,-300})); // B 占用 A 原位
        QVERIFY(w.saveAsFile(dir.filePath("moved.pcb")));
        const auto before=s.document();
        QCOMPARE(s.deletedItemCount(),2);
        QVERIFY(pt::test::menuDialog(canvas,Qt::Key_U,Qt::Key_U,"restoreTracksDialog",[&](QDialog* box) {
            auto* count=box->findChild<QSpinBox*>("restoreTrackCount");
            auto* ok=box->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
            auto* notice=box->findChild<QLabel*>("restoreTrackNotice");
            QCOMPARE(count->maximum(),2);
            for (int n : {1,2}) {
                count->setValue(n);
                QVERIFY(ok->isEnabled());
                QTest::mouseClick(ok,Qt::LeftButton);
                qInfo() << "恢复数量、窗口仍开、剩余删除数、提示：" << n << box->isVisible() << s.deletedItemCount() << notice->text();
                QVERIFY(box->isVisible() && notice->text().contains("10 mil"));
                QVERIFY(s.document()==before && s.deletedItemCount()==2 && s.deletedTrackCount()==2 && !s.dirty());
            }
            box->reject();
        }));
        QVERIFY(focus(4) && w.moveSelectedTrack({0,300}));
        const auto revision=s.revision();
        QVERIFY(pt::test::menuDialog(canvas,Qt::Key_U,Qt::Key_U,"restoreTracksDialog",[&](QDialog* box) {
            box->findChild<QSpinBox*>("restoreTrackCount")->setValue(2);
            QTest::mouseClick(box->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok),Qt::LeftButton);
        }));
        QCOMPARE(s.revision(),revision+1);
        QVERIFY(!s.deletedItemCount() && !s.canEditRecords(s.revision()));
        QVERIFY(saveMatches(w,dir.filePath("restored.pcb"),input));
        w.findChild<QAction*>("edit.undo")->trigger();
        QVERIFY(s.deletedItemCount()==2 && s.canRedo() && s.dirty());
        w.findChild<QAction*>("edit.redo")->trigger();
        QVERIFY(!s.dirty() && !s.deletedItemCount());
        QCOMPARE(pt::test::readBytes(path),input);
    }

    void mixedRestoreKeys() {
        QTemporaryDir dir;
        const auto path=dir.filePath("board.pcb"),net=dir.filePath("external.net");
        const QByteArray pad="FP\n450 500 100 60 2 0 0 6\nP\n",tail="ENDPCB\r\n\x1a";
        const auto original=artworkFrame()+pad+tail;
        QVERIFY(pt::test::writeNew(path,original) && pt::test::writeNew(net,"(\nGND\nU1-1\n)\n"));
        pt::MainWindow w;
        expose(w);
        QVERIFY(w.inspectFile(path));
        auto* canvas=w.findChild<pt::BoardCanvas*>();
        auto* restore=w.findChild<QAction*>("edit.undelete");
        auto* browser=w.findChild<pt::NetlistBrowser*>();
        const auto& s=w.editSession();
        const QString u="<ESC>\n<ESC>\nU\n";
        QVERIFY(bindKeys(w,{{"<F7>",u+"2\n<ENTER>"},{"<F8>",u+"E\n9\n<ENTER>"},{"<F2>",u+"E"}}));
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,4}) && w.deleteSelectedTrack());
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Pad,0}));
        QVERIFY(pt::test::menuDialog(canvas,Qt::Key_D,Qt::Key_P,"deleteLandPrompt",[](QDialog* box) {
            qobject_cast<QMessageBox*>(box)->button(QMessageBox::Yes)->click();
        }));
        QCOMPARE(s.deletedItemCount(),2);
        const auto revision=s.revision();
        const auto inspect=[&](Qt::Key key,int step) {
            QVERIFY(pt::test::keyDialog(canvas,key,"restoreTracksDialog",[&](QDialog* box) {
                auto* rows=box->findChild<QListWidget*>("restoreTrackRows");
                auto* count=box->findChild<QSpinBox*>("restoreTrackCount");
                auto* hint=box->findChild<QLabel*>("restoreKeyHint");
                auto* buttons=box->findChild<QDialogButtonBox*>();
                auto* ok=buttons->button(QDialogButtonBox::Ok);
                QVERIFY(buttons->button(QDialogButtonBox::Cancel)->isDefault());
                QCOMPARE(count->value(),key==Qt::Key_F2 ? 1 : 2);
                QCOMPARE(rows->count(),count->value());
                QVERIFY(rows->item(0)->text().contains("焊盘 P"));
                if (key==Qt::Key_F8) QVERIFY(hint && hint->text().contains("9") && hint->text().contains("2 条"));
                if (step==0) QTest::keyClick(box,Qt::Key_Return);
                if (step==1) {
                    QVERIFY(!ok->isEnabled());
                    count->setValue(1);
                    QVERIFY(ok->isEnabled());
                    box->reject();
                }
                if (step==2) QVERIFY(browser->loadFile(net));
                if (step==3) QVERIFY(w.saveAsFile(dir.filePath("checkpoint.pcb")));
                if (step==4) canvas->setLayerVisible(6,false);
                if (step==6) {
                    browser->requestFile(net);
                    QVERIFY(browser->readingNetlist());
                    ok->click();
                    QVERIFY(!box->isVisible());
                    browser->clearExternal();
                }
                if (step==5) {
                    count->setValue(2);
                    QVERIFY(rows->item(1)->text().contains("走线") && ok->isEnabled());
                    QTest::mouseClick(ok,Qt::LeftButton);
                }
            }));
        };
        inspect(Qt::Key_F8,0);
        canvas->setLayerVisible(1,false);
        inspect(Qt::Key_F7,1);
        canvas->setLayerVisible(1,true);
        inspect(Qt::Key_F7,2);
        QVERIFY(!restore->isEnabled());
        browser->clearExternal();
        inspect(Qt::Key_F7,3);
        inspect(Qt::Key_F7,4);
        canvas->setLayerVisible(6,true);
        inspect(Qt::Key_F7,6);
        QCOMPARE(s.revision(),revision);
        QVERIFY(!s.dirty() && s.deletedItemCount()==2);
        inspect(Qt::Key_F2,5);
        QCOMPARE(s.revision(),revision+1);
        QVERIFY(!restore->isEnabled() && !s.deletedItemCount());
        QVERIFY(saveMatches(w,dir.filePath("restored.pcb"),original));
        w.findChild<QAction*>("edit.undo")->trigger();
        auto* redo=w.findChild<QAction*>("edit.redo");
        QVERIFY(s.canRedo() && browser->loadFile(net));
        QVERIFY(!restore->isEnabled() && !redo->isEnabled() && s.deletedItemCount()==2);
        browser->clearExternal();
        QVERIFY(redo->isEnabled());
        redo->trigger();
        QVERIFY(!s.dirty() && !s.deletedItemCount());
        QCOMPARE(pt::test::readBytes(path),original);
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

    void currentTrackAcrossBoards() {
        if (!pt::trackPlacementUserEntryAvailable()) return;
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto head = artworkFrame();
        const QByteArray tail = "ENDPCB\r\n\x1a";
        const auto path = dir.filePath("board.pcb");
        QVERIFY(pt::test::writeNew(path, head + tail));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(path));
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        auto* undo = window.findChild<QAction*>("edit.undo");
        auto* redo = window.findChild<QAction*>("edit.redo");
        QVERIFY(canvas && undo && redo);
        const auto& session = window.editSession();
        const QString c = "<ESC>\n<ESC>\nC\n";
        QVERIFY(bindKeys(window, {{"<F7>", c + "L\n3\n<ENTER>\n" + c + "T\n2\n4\n<ENTER>"},
                                  {"<F8>", c + "T\n4\n0\n<ENTER>\n" + c + "L\nB"}}));
        const auto current = [&](Qt::Key key, int layer, int width, bool apply) {
            const auto revision = session.revision();
            const auto inspect = [&](QDialog* box) {
                auto* side = box->findChild<QComboBox*>("boardTrackLayer");
                auto* size = box->findChild<QSpinBox*>("boardTrackWidth");
                auto* buttons = box->findChild<QDialogButtonBox*>();
                QVERIFY(side && size && buttons && !box->findChild<QSpinBox*>("boardStartX"));
                QCOMPARE(side->currentData().toInt(), layer);
                QCOMPARE(size->value(), width);
                QVERIFY(buttons->button(QDialogButtonBox::Cancel)->isDefault());
                if (apply || !canvas->layerVisible(layer)) buttons->button(QDialogButtonBox::Ok)->click();
                if (!canvas->layerVisible(layer)) {
                    auto* notice = box->findChild<QLabel*>("boardTrackNotice");
                    QVERIFY(box->isVisible() && notice && notice->text().contains("显示目标图层"));
                }
                if (!apply) QTest::keyClick(box, Qt::Key_Return);
            };
            if (key == Qt::Key_T) QVERIFY(pt::test::menuDialog(canvas, Qt::Key_C, key, "boardTrackDialog", inspect));
            else QVERIFY(pt::test::keyDialog(canvas, key, "boardTrackDialog", inspect));
            QCOMPARE(session.revision(), revision);
        };
        const auto line = [&](int layer, int width, int y, bool refuseFirst) {
            const auto revision = session.revision();
            QVERIFY(pt::test::menuDialog(canvas, Qt::Key_P, Qt::Key_W, "boardTrackDialog", [&](QDialog* box) {
                auto* side = box->findChild<QComboBox*>("boardTrackLayer");
                auto* size = box->findChild<QSpinBox*>("boardTrackWidth");
                auto* buttons = box->findChild<QDialogButtonBox*>();
                auto* x = box->findChild<QSpinBox*>("boardStartX");
                auto* sy = box->findChild<QSpinBox*>("boardStartY");
                auto* ex = box->findChild<QSpinBox*>("boardEndX");
                auto* ey = box->findChild<QSpinBox*>("boardEndY");
                QVERIFY(side && size && buttons && x && sy && ex && ey);
                QCOMPARE(side->currentData().toInt(), layer);
                QCOMPARE(size->value(), width);
                auto* ok = buttons->button(QDialogButtonBox::Ok);
                x->setValue(300); ex->setValue(1500);
                if (refuseFirst) {
                    sy->setValue(700); ey->setValue(700);
                    ok->click();
                    auto* notice = box->findChild<QLabel*>("boardTrackNotice");
                    QVERIFY(box->isVisible() && notice && notice->text().contains("走线外框间距"));
                    QCOMPARE(session.revision(), revision);
                }
                sy->setValue(y); ey->setValue(y);
                ok->click();
            }));
            QCOMPARE(session.revision(), revision + 1);
            QCOMPARE(session.document()->tracks.last().layer, layer);
            QCOMPARE(session.document()->tracks.last().width, width);
        };
        current(Qt::Key_F7, 3, 24, false);
        canvas->setLayerVisible(3, false);
        current(Qt::Key_F7, 3, 24, false);
        canvas->setLayerVisible(3, true);
        current(Qt::Key_T, 1, 12, false);
        QVERIFY(!session.dirty() && !session.canUndo());
        current(Qt::Key_F7, 3, 24, true);
        line(3, 24, 700, false);
        const auto inner = head + "FT\r\n300 700 1500 700 24 3\r\n";
        QCOMPARE(pt::test::boardDigest(inner + tail), "214c9a288b40a570a751e7647b6686f7ca9439886905ed36672626ed9d1a4243");
        QVERIFY(saveMatches(window, dir.filePath("inner.pcb"), inner + tail));
        current(Qt::Key_F8, 6, 40, true);
        current(Qt::Key_T, 6, 40, false);
        line(6, 40, 950, true);
        undo->trigger();
        QVERIFY(!session.dirty() && session.canRedo());
        current(Qt::Key_T, 6, 40, false);
        redo->trigger();
        QVERIFY(saveMatches(window, dir.filePath("both.pcb"), inner + "FT\r\n300 950 1500 950 40 6\r\n" + tail));
        QCOMPARE(pt::test::readBytes(path), head + tail);
        window.findChild<QAction*>("file.new")->trigger();
        QVERIFY(session.document() && session.document()->tracks.isEmpty() && !session.canUndo());
        QVERIFY(pt::test::keyDialog(canvas, Qt::Key_F3, "trackPlacementDialog", [](QDialog* box) {
            auto* width = box->findChild<QLineEdit*>("trackWidth");
            auto* layer = box->findChild<QLineEdit*>("trackLayer");
            auto* chain = box->findChild<QCheckBox*>("trackPolyline");
            auto* buttons = box->findChild<QDialogButtonBox*>();
            QVERIFY(width && layer && chain && buttons);
            QVERIFY(width->isReadOnly() && width->text() == "12" && layer->text().isEmpty());
            chain->setChecked(true);
            layer->setText("3");
            buttons->button(QDialogButtonBox::Ok)->click();
            QVERIFY(box->isVisible());
            layer->setText("1");
            buttons->button(QDialogButtonBox::Ok)->click();
        }));
        const auto rev = session.revision();
        auto* x = window.findChild<QLineEdit*>("trackPointX");
        auto* y = window.findChild<QLineEdit*>("trackPointY");
        auto* pick = window.findChild<QPushButton*>("trackPointPick");
        auto* commit = window.findChild<QPushButton*>("trackPlacementCommit");
        QVERIFY(x && y && pick && commit && window.trackPlacement().isPolyline());
        for (const auto point : {QPoint(100, 100), QPoint(300, 100), QPoint(400, 200)}) {
            x->setText(QString::number(point.x())); y->setText(QString::number(point.y()));
            pick->click();
        }
        QVERIFY(commit->isEnabled() && !session.canUndo() && !session.dirty());
        commit->click();
        QCOMPARE(session.revision(), rev + 1);
        QCOMPARE(session.document()->tracks.size(), 2);
        QVERIFY(saveMatches(window, dir.filePath("chain.pcb"),
            "PCB FILE 4\r\nFT\r\n100 100 300 100 12 1 1\r\nFT\r\n300 100 400 200 12 1 1\r\nENDPCB\r\n"));
        undo->trigger();
        QVERIFY(session.document()->tracks.isEmpty() && !session.canUndo() && session.dirty());
        redo->trigger();
        QVERIFY(session.document()->tracks.size() == 2 && !session.dirty());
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
    void mixedBlockRetry_data() {
        QTest::addColumn<QByteArray>("gesture");
        for (auto name : {"click","short","flat","outside","blank","simple-ft"})
            QTest::newRow(name) << QByteArray(name);
    }

    void mixedBlockRetry() {
        QFETCH(QByteArray,gesture);
        const bool simple=gesture=="simple-ft";
        const auto bytes=simple ? QByteArray("PCB FILE 4\r\nFT\r\n100 100 1000 100 12 1 1\r\nENDPCB\r\n")
                                : artworkFrame()+"FV\n450 500 60 20\nFF\n600 550 700 650 7\nENDPCB\n";
        QTemporaryDir dir;
        const auto path=dir.filePath("retry.pcb");
        QVERIFY(pt::test::writeNew(path,bytes));
        pt::MainWindow w;
        expose(w);
        QVERIFY(w.inspectFile(path));
        auto* c=w.findChild<pt::BoardCanvas*>();
        auto* move=w.findChild<QAction*>("block.move");
        auto* info=w.findChild<QPlainTextEdit*>("selectionText");
        const auto& session=w.editSession();
        const auto original=session.document();
        const auto revision=session.revision();
        const auto drag=[&](QPoint a,QPoint b) {
            QTest::mousePress(c,Qt::LeftButton,Qt::NoModifier,a);
            QTest::mouseMove(c,b);
            QTest::mouseRelease(c,Qt::LeftButton,Qt::NoModifier,b);
        };
        QVERIFY(pt::test::focusCanvas(c));
        QTest::keyClick(c,Qt::Key_D,Qt::ControlModifier);
        QVERIFY(c->definingBlock() && c->mixedBlock().has_value()!=simple);
        const auto p=c->rect().center();
        if (gesture=="short") { QVERIFY(QApplication::startDragDistance()>2); drag(p,p+QPoint(1,1)); }
        else if (gesture=="flat") drag(p,p+QPoint(60,0));
        else if (gesture=="outside") drag(p,{-10,10});
        else if (gesture=="blank") drag(c->boardToScreen({1200,300}).toPoint(),c->boardToScreen({1800,900}).toPoint());
        else QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,p);
        QVERIFY(!move->isEnabled() && !c->selection() && c->selectedTracks().isEmpty());
        const bool retry=!simple && gesture!="blank";
        QCOMPARE(info->toPlainText().contains("按住左键拖框"),retry);
        QCOMPARE(c->definingBlock(),retry);
        QCOMPARE(c->cursor().shape(),retry ? Qt::CrossCursor : Qt::ArrowCursor);
        if (simple) {
            QVERIFY(!c->mixedBlock());
            QTest::keyClick(c,Qt::Key_D,Qt::ControlModifier);
            drag({4,4},c->rect().bottomRight()-QPoint(4,4));
            QCOMPARE(c->selectedTracks(),QList<qsizetype>{0});
            QVERIFY(!c->mixedBlock() && move->isEnabled());
        } else if (retry) {
            QVERIFY(c->mixedBlock() && c->mixedBlock()->records.isEmpty() && c->mixedBlock()->outline.isEmpty());
            // 不重新下达框选命令，下一次有效拖框必须直接选中这两项。
            drag(c->boardToScreen({300,350}).toPoint(),c->boardToScreen({850,850}).toPoint());
            QVERIFY(!c->definingBlock() && c->mixedBlock() && move->isEnabled());
            QCOMPARE(c->mixedBlock()->records.free.size(),2);
            QVERIFY(info->toPlainText().contains("已框选 2 项"));
            QTest::keyClick(c,Qt::Key_D,Qt::ControlModifier);
            QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,p);
            QVERIFY(c->definingBlock() && !move->isEnabled());
        } else {
            QVERIFY(info->toPlainText().contains("已框选 0 项"));
            QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->boardToScreen({450,500}).toPoint());
            QVERIFY(!c->mixedBlock() && c->selection() && c->selection()->kind==pt::PrimitiveKind::Via);
        }
        QTest::keyClick(c,Qt::Key_Escape);
        QVERIFY(!c->definingBlock() && !c->mixedBlock() && !c->selection() && c->selectedTracks().isEmpty());
        QVERIFY(!move->isEnabled() && !info->toPlainText().contains("按住左键拖框"));
        QCOMPARE(c->cursor().shape(),Qt::ArrowCursor);
        QCOMPARE(session.document(),original);
        QCOMPARE(session.revision(),revision);
        QVERIFY(!session.dirty() && !session.canUndo() && !session.canRedo() && !session.deletedItemCount());
        QCOMPARE(pt::test::readBytes(path),bytes);
    }

    void mixedBlockVisibility() {
        QTemporaryDir dir;
        const auto path=dir.filePath("block.pcb"),net=dir.filePath("external.net");
        const QByteArray pad="FP\n450 500 100 60 2 0 0 6\nP\n";
        const QByteArray rest="FV\n820 500 60 20\nFA\n700 700 100 1 12 8\nFF\n500 780 350 650 7\n"
            "COMP\nU1\nPAIR\nX\n500 300 60 0 5 7\n500 300 60 0 5 7\n500 300 2 2 2\n"
            "CP\n500 300 80 80 1 30 0 13\n1\nCP\n1500 300 80 80 1 30 0 13\n2\nENDCOMP\nENDPCB\n";
        QVERIFY(pt::test::writeNew(path,artworkFrame()+pad+rest) && pt::test::writeNew(net,"(\nGND\nU1-1\n)\n"));
        pt::MainWindow w;
        expose(w);
        QVERIFY(w.inspectFile(path));
        auto* c=w.findChild<pt::BoardCanvas*>();
        auto* browser=w.findChild<pt::NetlistBrowser*>();
        const auto& s=w.editSession();
        const auto select=[&](int right) {
            QVERIFY(pt::test::focusCanvas(c));
            QTest::keyClick(c,Qt::Key_D,Qt::ControlModifier);
            QVERIFY(c->definingBlock());
            QTest::mousePress(c,Qt::LeftButton,Qt::NoModifier,c->boardToScreen({200,180}).toPoint());
            QTest::mouseRelease(c,Qt::LeftButton,Qt::NoModifier,c->boardToScreen({qreal(right),900}).toPoint());
            QVERIFY(c->mixedBlock() && !c->definingBlock());
        };
        select(830); // 孔的中心在框内，但外缘跨界。元件只有一个脚入框。
        QVERIFY(c->mixedBlock() && c->mixedBlock()->records.components.isEmpty());
        QCOMPARE(c->mixedBlock()->records.free.size(),3);
        QVERIFY(c->mixedBlock()->summary.contains("未选 1"));
        QVERIFY(c->mixedBlock()->records.partialComponent && !w.findChild<QAction*>("block.copy")->isEnabled());
        c->setLayerVisible(13,false);
        QVERIFY(!c->mixedBlock() && !w.findChild<QAction*>("block.move")->isEnabled());
        select(1800);
        QVERIFY(c->mixedBlock() && c->mixedBlock()->records.components.isEmpty());
        QCOMPARE(c->mixedBlock()->records.free.size(),3);
        c->setLayerVisible(13,true);
        c->setLayerVisible(6,false);
        select(1050);
        QVERIFY(c->mixedBlock());
        QCOMPARE(c->mixedBlock()->records.free.size(),3);
        const auto rev=s.revision();
        QVERIFY(pt::test::withDialog(w,"mixedBlockDialog",[&]{ QTest::keyClick(c,Qt::Key_B,Qt::ControlModifier|Qt::ShiftModifier); },[&](QDialog* box){
            auto* x=box->findChild<QLineEdit*>("moveDeltaX");
            auto* ok=box->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
            x->setText("-370"); ok->click(); // 隐藏盘仍阻挡孔。
            QVERIFY(box->isVisible() && box->findChild<QLabel*>("moveError")->text().contains("焊盘"));
            x->setText("100"); ok->click();
        }));
        QCOMPARE(s.revision(),rev+1);
        auto changed=rest;
        changed.replace("820 500","920 500").replace("700 700","800 700").replace("500 780 350 650","600 780 450 650");
        QVERIFY(saveMatches(w,dir.filePath("selected.pcb"),artworkFrame()+pad+changed));
        w.findChild<QAction*>("edit.undo")->trigger();
        QVERIFY(browser->loadFile(net));
        QVERIFY(s.canRedo() && !w.findChild<QAction*>("edit.redo")->isEnabled() && !w.findChild<QAction*>("block.define")->isEnabled());
        browser->clearExternal();
        QVERIFY(w.findChild<QAction*>("edit.redo")->isEnabled());
        w.findChild<QAction*>("edit.redo")->trigger();
        QVERIFY(!s.dirty());
    }

    void mixedCopyRepeat() {
        QTemporaryDir dir;
        const auto path=dir.filePath("pair.pcb"),net=dir.filePath("pins.net");
        const auto prefix=artworkFrame()+"FV\n300 500 60 20\nFF\n400 550 500 650 7\nFP\n600 500 60 60 1 0 0 6\nP\n";
        const auto first=prefix+"FV\n800 500 60 20\nFF\n900 550 1000 650 7\n";
        const auto tail=QByteArray("ENDPCB\n");
        QVERIFY(pt::test::writeNew(path,prefix+tail) && pt::test::writeNew(net,"(\nGND\nU1-1\n)\n"));
        pt::MainWindow w;
        expose(w);
        QVERIFY(w.inspectFile(path));
        auto* c=w.findChild<pt::BoardCanvas*>();
        auto* browser=w.findChild<pt::NetlistBrowser*>();
        auto* repeat=w.findChild<QAction*>("edit.repeat");
        const auto& s=w.editSession();
        QVERIFY(bindKeys(w,{{"<F8>","<ESC>\n<ESC>\nR\nE\n2\n<ENTER>"}}));
        c->setLayerVisible(6,false);
        QVERIFY(pt::test::focusCanvas(c));
        QTest::keyClick(c,Qt::Key_D,Qt::ControlModifier);
        QTest::mousePress(c,Qt::LeftButton,Qt::NoModifier,c->boardToScreen({180,350}).toPoint());
        QTest::mouseRelease(c,Qt::LeftButton,Qt::NoModifier,c->boardToScreen({700,700}).toPoint());
        QVERIFY(c->mixedBlock() && c->mixedBlock()->records.free.size()==2);
        QVERIFY(pt::test::withDialog(w,"mixedCopyDialog",[&]{ QTest::keyClick(c,Qt::Key_C,Qt::ControlModifier|Qt::ShiftModifier); },[&](QDialog* box){
            auto* x=box->findChild<QLineEdit*>("moveDeltaX");
            auto* ok=box->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
            x->setText("300"); ok->click();
            QVERIFY(box->isVisible() && box->findChild<QLabel*>("moveError")->text().contains("焊盘"));
            x->setText("500"); ok->click();
        }));
        QVERIFY(repeat->isEnabled() && saveMatches(w,dir.filePath("first.pcb"),first+tail));
        const auto original=s.document();
        c->setLayerVisible(7,false); QVERIFY(!repeat->isEnabled());
        c->setLayerVisible(7,true); QVERIFY(repeat->isEnabled());
        QVERIFY(browser->loadFile(net) && !repeat->isEnabled());
        browser->clearExternal();
        QVERIFY(pt::test::focusCanvas(c));
        QVERIFY(pt::test::withDialog(w,"mixedCopyDialog",[&]{ QTest::keyClick(c,Qt::Key_F8); },[&](QDialog* box){
            QCOMPARE(box->findChild<QLineEdit*>("copyCount")->text(),QStringLiteral("2"));
            QTest::keyClick(box,Qt::Key_Return);
        }));
        QVERIFY(s.document()==original && repeat->isEnabled());
        const auto pointer=[&]{
            QVERIFY(pt::test::menuDialog(c,Qt::Key_R,Qt::Key_R,"mixedCopyDialog",[&](QDialog* box){
                box->findChild<QPushButton*>("movePointer")->click();
            }));
            QVERIFY(pt::test::focusCanvas(c) && c->pointerMode());
            // 两轮都要真正移动鼠标，离屏平台不会为停在同一像素的光标再发移动事件。
            QTest::mouseMove(c,c->boardToScreen({1250,550}).toPoint());
            QTest::mouseMove(c,c->boardToScreen({1300,500}).toPoint());
            QVERIFY(c->pointerPreview());
            QCOMPARE(c->pointerPreview()->point,QPointF(1300,500));
            QVERIFY2(c->pointerPreview()->rejection.isEmpty(),qPrintable(c->pointerNotice()));
        };
        pointer();
        c->setLayerVisible(7,false); c->setLayerVisible(7,true);
        QVERIFY(!c->pointerMode() && s.document()==original);
        pointer();
        QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->boardToScreen({1300,500}).toPoint());
        QVERIFY(saveMatches(w,dir.filePath("next.pcb"),first+"FV\n1300 500 60 20\nFF\n1400 550 1500 650 7\n"+tail));
        w.findChild<QAction*>("edit.undo")->trigger();
        QVERIFY(browser->loadFile(net) && s.canRedo() && !w.findChild<QAction*>("edit.redo")->isEnabled());
        browser->clearExternal(); w.findChild<QAction*>("edit.redo")->trigger();
        QVERIFY(!s.dirty() && w.inspectFile(path) && !repeat->isEnabled() && !s.canUndo());
    }

    void mixedBlockInvalidation_data() {
        QTest::addColumn<QByteArray>("edge");
        for (auto edge : {"focus","layer","selection","network","reload","dialog-save","dialog-reselect","escape","publish-undo",
                          "command-focus","dialog-focus","network-failed","command-layer"})
            QTest::newRow(edge) << QByteArray(edge);
    }

    void mixedBlockInvalidation() { blockInvalidation(false); }
    void mixedCopyInvalidation_data() {
        mixedBlockInvalidation_data();
        for (auto edge : {"dialog-count","dialog-step"}) QTest::newRow(edge) << QByteArray(edge);
    }
    void mixedCopyInvalidation() { blockInvalidation(true); }

private:
    void blockInvalidation(bool copying) {
        QFETCH(QByteArray,edge);
        QTemporaryDir dir;
        const auto path=dir.filePath("block.pcb"),net=dir.filePath("pins.net");
        const auto bytes=artworkFrame()+"FV\n450 500 60 20\nFF\n600 550 700 650 7\nENDPCB\n";
        QVERIFY(pt::test::writeNew(path,bytes) && pt::test::writeNew(net,"(\nGND\nU1-1\n)\n"));
        pt::MainWindow w;
        expose(w);
        QVERIFY(w.inspectFile(path));
        auto* c=w.findChild<pt::BoardCanvas*>();
        const auto& s=w.editSession();
        const auto original=s.document();
        const auto select=[&] {
            w.findChild<QAction*>("block.define")->trigger();
            QTest::mousePress(c,Qt::LeftButton,Qt::NoModifier,c->boardToScreen({300,350}).toPoint());
            QTest::mouseRelease(c,Qt::LeftButton,Qt::NoModifier,c->boardToScreen({850,850}).toPoint());
            QVERIFY(c->mixedBlock() && c->mixedBlock()->records.free.size()==2);
        };
        select();
        auto* move=w.findChild<QAction*>(copying ? "block.copy" : "block.move");
        QVERIFY(move->isEnabled());
        QSignalSpy calls(&w,&pt::MainWindow::commandInvoked);
        auto* panel=w.findChild<QPlainTextEdit*>("fileInfoText");
        connect(&w,&pt::MainWindow::commandInvoked,&w,[&](const QString& name) {
            if (name!=move->objectName() || calls.size()!=1) return;
            move->trigger();
            if (edge=="command-focus") { panel->setFocus(); c->setFocus(); }
            if (edge=="command-layer") { c->setLayerVisible(13,false); c->setLayerVisible(13,true); select(); }
        });
        if (edge.startsWith("command-")) {
            QVERIFY(pt::test::focusCanvas(c));
            bool opened=false;
            QTimer::singleShot(0,&w,[&]{
                if (auto* box=qobject_cast<QDialog*>(QApplication::activeModalWidget())) { opened=true; box->reject(); }
            });
            move->trigger();
            QCoreApplication::processEvents();
            QVERIFY(!opened && !c->pointerMode() && s.document()==original && !s.canUndo());
            return;
        }
        QVERIFY(pt::test::withDialog(w,copying ? "mixedCopyDialog" : "mixedBlockDialog",[&]{ move->trigger(); },[&](QDialog* box){
            if (edge=="dialog-count" || edge=="dialog-step") {
                auto* field=box->findChild<QLineEdit*>(edge=="dialog-count" ? "copyCount" : "moveDeltaX");
                connect(box,&QDialog::finished,&w,[field]{
                    const QSignalBlocker muted(field);
                    field->setText("2");
                });
                if (edge=="dialog-step") {
                    field->setText("500");
                    box->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
                } else box->findChild<QPushButton*>("movePointer")->click();
                return;
            }
            if (edge.startsWith("dialog-")) connect(box,&QDialog::finished,&w,[&]{
                if (edge=="dialog-save") QVERIFY(saveMatches(w,dir.filePath("saved.pcb"),bytes));
                else if (edge=="dialog-focus") panel->setFocus();
                else { c->clearSelection(); select(); }
            });
            QTest::mouseClick(box->findChild<QPushButton*>("movePointer"),Qt::LeftButton);
        }));
        QVERIFY(pt::test::focusCanvas(c));
        const auto target=c->boardToScreen({1100,600}).toPoint();
        if (!edge.startsWith("dialog-")) {
            QCOMPARE(calls.size(),1);
            QVERIFY(c->pointerMode());
            QTest::mouseMove(c,target+QPoint(25,25)); QTest::mouseMove(c,target);
            QVERIFY(c->pointerPreview() && c->pointerPreview()->rejection.isEmpty());
        }
        if (edge=="focus") w.findChild<QPlainTextEdit*>("fileInfoText")->setFocus();
        else if (edge=="layer") {
            connect(c,&pt::BoardCanvas::trackPlacementContextChanged,&w,[&]{ QVERIFY(!c->mixedBlock()); });
            c->setLayerVisible(7,false); c->setLayerVisible(7,true);
        }
        else if (edge=="selection") c->clearSelection();
        else if (edge=="network-failed") QVERIFY(!w.findChild<pt::NetlistBrowser*>()->loadFile(dir.filePath("missing.net")));
        else if (edge=="network") QVERIFY(w.findChild<pt::NetlistBrowser*>()->loadFile(net));
        else if (edge=="reload") QVERIFY(w.inspectFile(path));
        else if (edge=="escape") QTest::keyClick(c,Qt::Key_Escape);
        else if (edge=="publish-undo") {
            connect(c,&pt::BoardCanvas::selectionChanged,&w,[&]{ w.findChild<QAction*>("edit.undo")->trigger(); },Qt::SingleShotConnection);
            QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,target);
        }
        QVERIFY(!c->pointerMode() && !c->pointerPreview() && !c->pointerOrigin());
        QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,target);
        QVERIFY(!s.canUndo() && !s.dirty());
        QCOMPARE(s.canRedo(),edge=="publish-undo");
        QVERIFY(!s.lastPlacedBlock());
        if (edge!="publish-undo" && edge!="reload") QCOMPARE(s.document(),original);
        QCOMPARE(s.document()->vias.first().center,QPointF(450,500));
        QCOMPARE(pt::test::readBytes(path),bytes);
    }

private slots:
    void movePointerInvalidation_data() {
        QTest::addColumn<QByteArray>("edge");
        for (const auto* edge : {"focus","layer","selection","dialog-reselect","dialog-reload","reload","failed-read",
                                 "dialog-save","save","measure","publish-click","publish-undo","modal"})
            QTest::newRow(edge) << QByteArray(edge);
    }

    void movePointerInvalidation() {
        QFETCH(QByteArray,edge);
        QTemporaryDir dir;
        const auto path=dir.filePath("input.pcb"),saved=dir.filePath("saved.pcb");
        const auto input=artworkFrame()+"ENDPCB\n";
        QVERIFY(pt::test::writeNew(path,input));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(path));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        const auto& session=window.editSession();
        const auto original=session.document();
        const auto rev=session.revision();
        const pt::PrimitiveId id{pt::PrimitiveKind::Track,4};
        QVERIFY(canvas->focusPrimitive(id));
        auto* command=window.findChild<QAction*>("move.track");
        QVERIFY(command->isEnabled());
        bool nested=false;
        connect(&window,&pt::MainWindow::commandInvoked,&window,[&](const QString& name) {
            if (name!="move.track") return;
            QVERIFY(!nested);
            nested=true;
            command->trigger();
        });
        QVERIFY(pt::test::withDialog(window,"moveTrackDialog",[&] { command->trigger(); },[&](QDialog* box) {
            if (edge.startsWith("dialog-")) connect(box,&QDialog::finished,&window,[&] {
                if (edge=="dialog-save") QVERIFY(saveMatches(window,saved,input));
                else {
                    if (edge=="dialog-reload") QVERIFY(window.inspectFile(path));
                    QVERIFY(canvas->focusPrimitive(id));
                }
            });
            QTest::mouseClick(box->findChild<QPushButton*>("movePointer"),Qt::LeftButton);
        }));
        QVERIFY(nested && pt::test::focusCanvas(canvas));
        const auto pos=canvas->rect().center();
        const auto click=[&] { QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,pos); };
        if (!edge.startsWith("dialog-")) {
            QVERIFY(canvas->pointerMode() && !command->isEnabled());
            QTest::mouseMove(canvas,pos+QPoint(30,10));
            QTest::mouseMove(canvas,pos);
            QVERIFY(canvas->pointerPreview() && canvas->pointerPreview()->rejection.isEmpty());
        }
        if (edge=="focus") window.findChild<QPlainTextEdit*>("fileInfoText")->setFocus();
        else if (edge=="layer") { canvas->setLayerVisible(1,false); canvas->setLayerVisible(1,true); }
        else if (edge=="selection") { canvas->clearSelection(); QVERIFY(canvas->focusPrimitive(id)); }
        else if (edge=="reload") { QVERIFY(window.inspectFile(path)); QVERIFY(canvas->focusPrimitive(id)); }
        else if (edge=="failed-read") QVERIFY(!window.inspectFile(dir.filePath("missing.pcb")));
        else if (edge=="save") QVERIFY(saveMatches(window,saved,input));
        else if (edge=="measure") canvas->setMeasurementMode(true);
        else if (edge=="modal") {
            QDialog modal(&window);
            modal.setModal(true); modal.show();
            QVERIFY(!canvas->pointerMode());
            modal.reject();
        } else if (edge.startsWith("publish-")) {
            bool fired=false;
            connect(canvas,&pt::BoardCanvas::selectionChanged,&window,[&] {
                fired=true;
                if (edge=="publish-click") click();
                else window.findChild<QAction*>("edit.undo")->trigger();
            },Qt::SingleShotConnection);
            click();
            QVERIFY(fired);
        }
        QVERIFY(!canvas->pointerMode() && !canvas->pointerPreview() && !canvas->pointerOrigin());
        click();
        if (edge=="publish-click") {
            QCOMPARE(session.revision(),rev+1);
            QVERIFY(session.dirty() && session.canUndo());
        } else {
            QVERIFY(!session.canUndo() && !session.dirty());
            QCOMPARE(session.canRedo(),edge=="publish-undo");
            if (!edge.endsWith("reload") && edge!="publish-undo") QCOMPARE(session.document(),original);
            QCOMPARE(session.document()->tracks.last().start,QPointF(100,100));
        }
        QCOMPARE(pt::test::readBytes(path),input);
    }

    void movePointerSnap() {
        QTemporaryDir dir;
        const auto path=dir.filePath("snap.pcb");
        const QByteArray input="PCB FILE 4\nFT\n-113 0 30 0 20 1\nFT\n213 100 500 100 12 1\nFT\n211 100 400 100 12 6\n"
            "FP\n-310 200 60 60 1 20 0 13\nA\nFA\n-413 -200 100 9 10 8\nENDPCB\n";
        QVERIFY(pt::test::writeNew(path,input));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(path));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        auto* endpoints=window.findChild<QAction*>("grid.endpoint");
        QVERIFY(endpoints->isEnabled() && !endpoints->isChecked());
        endpoints->trigger();
        const auto& session=window.editSession();
        const auto start=session.document();
        const auto begin=[&](bool arc) {
            QVERIFY(canvas->focusPrimitive({arc ? pt::PrimitiveKind::Arc : pt::PrimitiveKind::Track,0}));
            canvas->resetView();
            QVERIFY(pt::test::menuDialog(canvas,Qt::Key_M,arc ? Qt::Key_A : Qt::Key_T,arc ? "silkDialog" : "moveTrackDialog",[](QDialog* box) {
                QTest::mouseClick(box->findChild<QPushButton*>("movePointer"),Qt::LeftButton);
            }));
            QVERIFY(pt::test::focusCanvas(canvas) && canvas->pointerMode());
        };
        begin(false);
        const auto pos=[&](QPointF p) { return canvas->boardToScreen(p).toPoint(); };
        // 把非网格端点放到整数屏幕中心，避免像素取整跨过 -112.5 的分界。
        canvas->centerOn({-113,0});
        QTest::mouseMove(canvas,pos({50,0}));
        QTest::mouseMove(canvas,canvas->rect().center());
        QVERIFY(canvas->pointerPreview());
        QCOMPARE(canvas->pointerPreview()->point,QPointF(-125,0)); // 排除本段。
        const auto anchor=pos({211,100});
        const auto zoom=canvas->zoom();
        QWheelEvent wheel(anchor,canvas->mapToGlobal(anchor),{},{0,120},Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
        QApplication::sendEvent(canvas,&wheel);
        QCOMPARE(canvas->zoom(),zoom*1.25);
        QCOMPARE(canvas->pointerPreview()->point,QPointF(213,100)); // 更近的底层端点不抢选。
        QVERIFY(canvas->pointerNotice().contains("已吸附对象 #2"));
        QTest::mouseClick(canvas,Qt::RightButton,Qt::NoModifier,anchor);
        QTest::mouseClick(canvas,Qt::LeftButton,Qt::ShiftModifier,anchor);
        QVERIFY(session.document()==start && !session.canUndo());
        QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,anchor);
        QCOMPARE(session.document()->tracks.first().start,QPointF(213,100));
        QCOMPARE(session.document()->tracks.first().end,QPointF(356,100));
        QTest::keyClick(canvas,Qt::Key_Z,Qt::ControlModifier);
        QVERIFY(!session.dirty() && session.canRedo());
        begin(true);
        QTest::mouseMove(canvas,pos({-310,200}));
        QVERIFY(canvas->pointerPreview() && canvas->pointerPreview()->point==QPointF(-310,200));
        QVERIFY(canvas->pointerNotice().contains("已吸附对象"));
        QTest::keyClick(canvas,Qt::Key_Escape);
        QVERIFY(!canvas->pointerMode() && session.canRedo());
        canvas->setLayerVisible(13,false);
        begin(true);
        canvas->centerOn({-310,200});
        const auto center=canvas->rect().center();
        QTest::mouseMove(canvas,center+QPoint(10,10));
        QTest::mouseMove(canvas,center);
        QVERIFY(canvas->pointerPreview() && canvas->pointerPreview()->point==QPointF(-300,200));
        for (const auto x : {-1000000.25,1000000.25}) {
            canvas->centerOn({x,0});
            QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,center);
            QVERIFY(canvas->pointerPreview() && canvas->pointerPreview()->rejection.contains("1000000"));
        }
        QVERIFY(!session.dirty() && session.canRedo());
        canvas->centerOn({-363,-138});
        QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,center);
        QCOMPARE(session.document()->arcs.first().center,QPointF(-375,-150));
        QVERIFY(!session.canRedo() && session.canUndo());
        QCOMPARE(pt::test::readBytes(path),input);
    }

    void movePointerMixedTrack() {
        QTemporaryDir dir;
        const auto path=dir.filePath("mixed.pcb");
        const auto input=artworkFrame()+"ENDPCB\r\n";
        QVERIFY(pt::test::writeNew(path,input));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(path));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        QVERIFY(pt::test::menuDialog(canvas,Qt::Key_P,Qt::Key_V,"boardLandDialog",[](QDialog* box) {
            box->findChild<QSpinBox*>("landX")->setValue(700);
            box->findChild<QSpinBox*>("landY")->setValue(500);
            box->findChild<QPushButton*>("landConfirm")->click();
        }));
        const auto& session=window.editSession();
        QVERIFY(session.lastPlacedLand() && session.hasRecordEdits());
        const auto start=session.document();
        canvas->setLayerVisible(13,false);
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,4}));
        canvas->resetView();
        QVERIFY(pt::test::menuDialog(canvas,Qt::Key_M,Qt::Key_T,"moveTrackDialog",[](QDialog* box) {
            QTest::mouseClick(box->findChild<QPushButton*>("movePointer"),Qt::LeftButton);
        }));
        QVERIFY(pt::test::focusCanvas(canvas));
        const auto click=[&](QPointF point) { QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,canvas->boardToScreen(point).toPoint()); };
        click({300,500});
        QVERIFY(canvas->pointerPreview() && canvas->pointerPreview()->rejection.contains("过孔"));
        click({1200,800});
        QVERIFY(canvas->pointerPreview()->rejection.contains("板"));
        QVERIFY(session.document()==start && canvas->pointerMode());
        click({300,800});
        QVERIFY(!canvas->pointerMode() && session.lastPlacedLand());
        QCOMPARE(session.document()->tracks.last().end,QPointF(1200,800));
        window.findChild<QAction*>("edit.undo")->trigger();
        QVERIFY(session.canUndo() && session.canRedo() && session.lastPlacedLand());
        QCOMPARE(session.document()->tracks.last().start,QPointF(100,100));
    }

    void landPointerInput() {
        QTemporaryDir dir;
        const auto path=dir.filePath("input.pcb");
        const auto bytes=artworkFrame()+"ENDPCB\r\n";
        QVERIFY(pt::test::writeNew(path,bytes));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(path));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        const auto& session=window.editSession();
        const auto rev=session.revision();
        QVERIFY(bindKeys(window,{{"<F7>","<PGUP>"}}));
        QSignalSpy commands(&window,&pt::MainWindow::commandInvoked);
        QVERIFY(pt::test::keyDialog(canvas,Qt::Key_F1,"boardLandDialog",[](QDialog* box) {
            auto* name=box->findChild<QLineEdit*>("landName");
            name->selectAll();
            QTest::keyClicks(name,"ppv");
            QTest::keyClick(name,Qt::Key_F1);
            QCOMPARE(name->text(),QStringLiteral("ppv"));
            QTest::keyClick(name,Qt::Key_Return);
        }));
        QVERIFY(!canvas->pointerMode());
        QCOMPARE(commands.size(),1);
        QCOMPARE(commands.first().first().toString(),QStringLiteral("place.pad"));
        QVERIFY(pt::test::keyDialog(canvas,Qt::Key_F1,"boardLandDialog",[](QDialog* box) {
            QCOMPARE(box->findChild<QLineEdit*>("landName")->text(),QStringLiteral("P"));
            box->findChild<QPushButton*>("landPointer")->click();
        }));
        QVERIFY(pt::test::focusCanvas(canvas));
        QVERIFY(canvas->pointerMode());
        const auto zoom=canvas->zoom();
        QTest::keyClick(canvas,Qt::Key_F7);
        QTest::qWait(45);
        QCOMPARE(canvas->zoom(),zoom);
        QVERIFY(!window.beginTrackPlacement(12,1));
        canvas->beginBlockSelection();
        QVERIFY(canvas->pointerMode() && !canvas->definingBlock() && !canvas->trackPlacementMode());
        const auto pos=canvas->boardToScreen({808,595}).toPoint();
        QTest::mouseMove(canvas,pos+QPoint(40,20));
        QTest::mouseMove(canvas,pos);
        QVERIFY(canvas->pointerPreview() && canvas->pointerPreview()->rejection.isEmpty());
        QCOMPARE(canvas->pointerPreview()->point,QPointF(800,600));
        const auto anchor=canvas->boardToScreen({1195,405}).toPoint();
        QWheelEvent wheel(anchor,canvas->mapToGlobal(anchor),{},{0,120},Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
        QApplication::sendEvent(canvas,&wheel);
        QCOMPARE(canvas->zoom(),zoom*1.25);
        QCOMPARE(canvas->pointerPreview()->point,QPointF(1200,400));
        QTest::mouseClick(canvas,Qt::RightButton,Qt::NoModifier,anchor);
        QTest::mouseClick(canvas,Qt::LeftButton,Qt::ShiftModifier,anchor);
        QTest::mousePress(canvas,Qt::MiddleButton,Qt::NoModifier,anchor);
        QVERIFY(!canvas->pointerPreview());
        QTest::mouseMove(canvas,anchor+QPoint(20,10));
        QTest::mouseRelease(canvas,Qt::MiddleButton,Qt::NoModifier,anchor+QPoint(20,10));
        QVERIFY(canvas->pointerPreview());
        QEvent leave(QEvent::Leave);
        QApplication::sendEvent(canvas,&leave);
        QVERIFY(canvas->pointerMode() && !canvas->pointerPreview());
        QTest::mouseMove(canvas,pos+QPoint(40,20));
        QTest::mouseMove(canvas,pos);
        QVERIFY(canvas->pointerPreview());
        QCOMPARE(session.revision(),rev);
        QVERIFY(saveMatches(window,dir.filePath("preview.pcb"),bytes));
        QVERIFY(!canvas->pointerMode() && !canvas->pointerPreview() && !session.lastPlacedLand() && !session.canUndo());
        QVERIFY(pt::test::keyDialog(canvas,Qt::Key_F1,"boardLandDialog",[](QDialog* box) {
            box->findChild<QSpinBox*>("landX")->setValue(827);
            box->findChild<QSpinBox*>("landY")->setValue(373);
            box->findChild<QPushButton*>("landConfirm")->click();
        }));
        QCOMPARE(session.document()->pads.last().center,QPointF(827,373));
        QVERIFY(!canvas->pointerMode());
        window.findChild<QAction*>("edit.undo")->trigger();
        QVERIFY(session.canRedo() && !session.dirty());
        QVERIFY(pt::test::keyDialog(canvas,Qt::Key_F1,"boardLandDialog",[](QDialog* box) {
            box->findChild<QPushButton*>("landPointer")->click();
        }));
        QVERIFY(pt::test::focusCanvas(canvas));
        QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,canvas->boardToScreen({500,100}).toPoint());
        QVERIFY(canvas->pointerPreview() && canvas->pointerPreview()->rejection.contains("走线"));
        QTest::keyClick(canvas,Qt::Key_Escape);
        QVERIFY(!canvas->pointerMode() && session.canRedo() && !session.dirty() && !session.lastPlacedLand());
        window.findChild<QAction*>("edit.redo")->trigger();
        QCOMPARE(session.document()->pads.last().center,QPointF(827,373));
    }

    void landPointerLimits() {
        QTemporaryDir dir;
        const auto path=dir.filePath("limits.pcb");
        const QByteArray input="PCB FILE 4\nFV\n0 0 50 20\nENDPCB\n";
        QVERIFY(pt::test::writeNew(path,input));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(path));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        canvas->setLayerVisible(13,false);
        QVERIFY(!window.findChild<QAction*>("place.via")->isEnabled());
        QVERIFY(pt::test::keyDialog(canvas,Qt::Key_F1,"boardLandDialog",[](QDialog* box) {
            auto* pointer=box->findChild<QPushButton*>("landPointer");
            pointer->click();
            QVERIFY(box->isVisible() && box->findChild<QLabel*>("landNotice")->text().contains("图层已隐藏"));
            auto* side=box->findChild<QComboBox*>("landLayer");
            side->setCurrentIndex(side->findData(1));
            pointer->click();
        }));
        QVERIFY(pt::test::focusCanvas(canvas));
        const auto& session=window.editSession();
        const auto rev=session.revision();
        const auto center=canvas->rect().center();
        const auto click=[&] { QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,center); };
        // 不得把略微越界的原点位吸回合法范围；隐藏多层孔也参与间距检查。
        canvas->centerOn({1000001,0});
        click();
        QVERIFY(canvas->pointerPreview() && !canvas->pointerPreview()->rejection.isEmpty());
        canvas->centerOn({-51,0});
        click();
        QVERIFY(canvas->pointerPreview()->rejection.contains("过孔"));
        QCOMPARE(session.revision(),rev);
        QVERIFY(!window.findChild<QAction*>("edit.undo")->isEnabled());
        QVERIFY(!window.findChild<QAction*>("edit.redo")->isEnabled());
        canvas->centerOn({-74,0});
        QCOMPARE(canvas->pointerPreview()->point,QPointF(-75,0));
        QVERIFY(canvas->pointerPreview()->rejection.isEmpty());
        click();
        QCOMPARE(session.revision(),rev+1);
        QVERIFY(canvas->pointerMode() && session.lastPlacedLand());
        QCOMPARE(session.lastPlacedLand()->pad.center,QPointF(-75,0));
        QCOMPARE(session.lastPlacedLand()->pad.layer,1);
        QTest::keyClick(canvas,Qt::Key_Z,Qt::ControlModifier);
        QVERIFY(!canvas->pointerMode() && !session.dirty() && session.canRedo());
        QVERIFY(saveMatches(window,dir.filePath("undo.pcb"),input));
    }

    void landPointerInvalidation_data() {
        QTest::addColumn<QByteArray>("edge");
        for (const auto* edge : {"layer","focus","measure","modal","read","failed-read","dialog-save","dialog-layer",
                                 "publish-layer","publish-focus","publish-save","publish-undo","publish-click"})
            QTest::newRow(edge) << QByteArray(edge);
    }

    void landPointerInvalidation() { pointerInvalidation(false); }
    void silkPointerInvalidation_data() { landPointerInvalidation_data(); }
    void silkPointerInvalidation() { pointerInvalidation(true); }

private:
    void pointerInvalidation(bool silk) {
        QFETCH(QByteArray,edge);
        QTemporaryDir dir;
        const auto path=dir.filePath("input.pcb"),saved=dir.filePath("copy.pcb");
        const auto head=artworkFrame();
        const QByteArray tail="ENDPCB\r\n";
        QVERIFY(pt::test::writeNew(path,head+tail));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(path));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        const auto& session=window.editSession();
        const auto original=session.document();
        const auto layer=[&] { canvas->setLayerVisible(silk ? 7 : 13,false); canvas->setLayerVisible(silk ? 7 : 13,true); };
        QVERIFY(pt::test::menuDialog(canvas,Qt::Key_P,silk ? Qt::Key_A : Qt::Key_V,silk ? "silkDialog" : "boardLandDialog",[&](QDialog* box) {
            if (edge.startsWith("dialog-")) connect(box,&QDialog::accepted,&window,[&] {
                if (edge=="dialog-save") QVERIFY(saveMatches(window,saved,head+tail));
                else layer();
            });
            box->findChild<QPushButton*>(silk ? "silkPointer" : "landPointer")->click();
        }));
        QVERIFY(pt::test::focusCanvas(canvas));
        const auto pos=canvas->boardToScreen({800,600}).toPoint();
        if (!edge.startsWith("dialog-")) {
            QVERIFY(canvas->pointerMode());
            QTest::mouseMove(canvas,pos+QPoint(40,20));
            QTest::mouseMove(canvas,pos);
            QVERIFY(canvas->pointerPreview() && canvas->pointerPreview()->rejection.isEmpty());
        }
        if (edge=="layer") layer();
        else if (edge=="focus") {
            window.findChild<QPlainTextEdit*>("fileInfoText")->setFocus();
            QTRY_VERIFY(!canvas->hasFocus());
        } else if (edge=="measure") {
            canvas->setMeasurementMode(true);
            QVERIFY(canvas->measurementMode());
            QVERIFY(!window.findChild<QAction*>("place.pad")->isEnabled());
        } else if (edge=="modal") {
            QDialog dialog(&window);
            dialog.setModal(true); dialog.show(); dialog.hide();
        } else if (edge=="read" || edge=="failed-read") {
            QSignalSpy loaded(&window,&pt::MainWindow::boardLoadFinished);
            window.requestOpenFile(edge=="read" ? path : dir.filePath("missing.pcb"));
            QVERIFY(!canvas->pointerMode());
            QTRY_COMPARE(loaded.size(),1);
            QCOMPARE(loaded.first().first().toBool(),edge=="read");
            QCOMPARE(session.document()!=original,edge=="read");
        } else if (edge.startsWith("publish-")) {
            bool nested=false;
            connect(canvas,&pt::BoardCanvas::selectionChanged,&window,[&] {
                nested=true;
                if (edge=="publish-layer") layer();
                else if (edge=="publish-focus") QVERIFY(canvas->focusPrimitive({silk ? pt::PrimitiveKind::Arc : pt::PrimitiveKind::Via,0}));
                else if (edge=="publish-save") QVERIFY(saveMatches(window,saved,head+(silk ? "FA\r\n800 600 100 15 8 7\r\n" : "FV\r\n800 600 50 20\r\n")+tail));
                else if (edge=="publish-undo") window.findChild<QAction*>("edit.undo")->trigger();
                else QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,canvas->boardToScreen({1400,600}).toPoint());
            },Qt::SingleShotConnection);
            QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,pos);
            QVERIFY(nested);
            if (edge=="publish-click") {
                QVERIFY(canvas->pointerMode() && !canvas->selection());
                QTest::keyClick(canvas,Qt::Key_Escape);
            }
            QCOMPARE(silk ? session.document()->arcs.size() : session.document()->vias.size(),edge=="publish-undo" ? 0 : 1);
            QCOMPARE(session.canRedo(),edge=="publish-undo");
        }
        QVERIFY(!canvas->pointerMode() && !canvas->pointerPreview());
        const auto after=session.revision();
        QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,canvas->boardToScreen({1200,300}).toPoint());
        QCOMPARE(session.revision(),after);
        if (!edge.startsWith("publish-"))
            QVERIFY(!session.canUndo() && !session.dirty() && !session.lastPlacedLand() && !session.lastPlacedArtwork());
        QCOMPARE(pt::test::readBytes(path),head+tail);
    }

private slots:
    void silkPointerKey() {
        QTemporaryDir dir;
        const auto path=dir.filePath("input.pcb");
        const auto head=artworkFrame();
        const QByteArray tail="ENDPCB\r\n\x1a";
        QVERIFY(pt::test::writeNew(path,head+tail));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(path));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        const auto& session=window.editSession();
        const auto rev=session.revision();
        const QString p="<ESC>\n<ESC>\nP\nA\n";
        QVERIFY(bindKeys(window,{{"<F7>",p+"R\n9\n0\n<ENTER>\n"+p+"Q\n1\n<ENTER>"},{"<F8>","<PGUP>"}}));
        QVERIFY(pt::test::menuDialog(canvas,Qt::Key_C,Qt::Key_A,"silkDefaultDialog",[](QDialog* box) {
            box->findChild<QSpinBox*>("arcWidth")->setValue(18);
            box->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        }));
        QVERIFY(pt::test::keyDialog(canvas,Qt::Key_F7,"silkDialog",[](QDialog* box) {
            QVERIFY(box->findChild<QLabel*>("silkKeyHint")->isVisible());
            QCOMPARE(box->findChild<QSpinBox*>("silkHeight")->value(),90);
            QCOMPARE(box->findChild<QSpinBox*>("silkQuadrants")->value(),1);
            QCOMPARE(box->findChild<QSpinBox*>("silkStroke")->value(),18);
            box->findChild<QSpinBox*>("silkStroke")->setValue(16);
            box->findChild<QPushButton*>("silkPointer")->click();
        }));
        QVERIFY(pt::test::focusCanvas(canvas) && canvas->pointerMode());
        const auto zoom=canvas->zoom();
        QTest::keyClick(canvas,Qt::Key_F8);
        QTest::qWait(40);
        QCOMPARE(canvas->zoom(),zoom);
        const auto pos=canvas->boardToScreen({805,595}).toPoint();
        const auto anchor=canvas->boardToScreen({1204,398}).toPoint();
        QTest::mouseMove(canvas,anchor);
        QTest::mouseMove(canvas,pos);
        QVERIFY(canvas->pointerPreview() && canvas->pointerPreview()->point==QPointF(800,600));
        QWheelEvent wheel(anchor,canvas->mapToGlobal(anchor),{},{0,120},Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
        QApplication::sendEvent(canvas,&wheel);
        QCOMPARE(canvas->zoom(),zoom*1.25);
        QCOMPARE(canvas->pointerPreview()->point,QPointF(1200,400));
        QTest::mouseClick(canvas,Qt::RightButton,Qt::NoModifier,anchor);
        QTest::mouseClick(canvas,Qt::LeftButton,Qt::ControlModifier,anchor);
        QTest::mousePress(canvas,Qt::MiddleButton,Qt::NoModifier,anchor);
        QVERIFY(!canvas->pointerPreview());
        QTest::mouseMove(canvas,anchor+QPoint(40,30));
        QTest::mouseRelease(canvas,Qt::MiddleButton,Qt::NoModifier,anchor+QPoint(40,30));
        QVERIFY(canvas->pointerPreview() && canvas->pointerPreview()->point==QPointF(1200,400));
        QEvent leave(QEvent::Leave);
        QApplication::sendEvent(canvas,&leave);
        QVERIFY(!canvas->pointerPreview() && canvas->pointerMode());
        canvas->resetView();
        const auto click=[&](QPointF target) { QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,canvas->boardToScreen(target).toPoint()); };
        click({1900,600}); // 右端 1998，允许；左边靠近边框也不能按整圆误拒。
        QCOMPARE(session.revision(),rev+1);
        click({1925,600});
        QVERIFY(canvas->pointerPreview() && canvas->pointerPreview()->rejection.contains("板边"));
        QCOMPARE(session.revision(),rev+1);
        QVERIFY(session.lastPlacedArtwork());
        QCOMPARE(std::get<pt::Arc>(*session.lastPlacedArtwork()).center,QPointF(1900,600));
        click({25,600});
        QCOMPARE(session.revision(),rev+2);
        QTest::keyClick(canvas,Qt::Key_Escape);
        QVERIFY(pt::test::menuDialog(canvas,Qt::Key_P,Qt::Key_A,"silkDialog",[](QDialog* box) {
            QCOMPARE(box->findChild<QSpinBox*>("silkStroke")->value(),18);
            QCOMPARE(box->findChild<QSpinBox*>("silkQuadrants")->value(),15);
            QTest::keyClick(box,Qt::Key_Return);
        }));
        QVERIFY(!canvas->pointerMode());
        const auto records=head+"FA\r\n1900 600 90 1 16 7\r\nFA\r\n25 600 90 1 16 7\r\n";
        if (pt::trackPlacementUserEntryAvailable()) {
            QVERIFY(pt::test::menuDialog(canvas,Qt::Key_R,Qt::Key_R,"repeatArtworkDialog",[](QDialog* box) {
                box->findChild<QSpinBox*>("repeatCount")->setValue(1);
                box->findChild<QSpinBox*>("repeatX")->setValue(200);
                box->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
            }));
            QVERIFY(saveMatches(window,dir.filePath("repeat.pcb"),records+"FA\r\n225 600 90 1 16 7\r\n"+tail));
            window.findChild<QAction*>("edit.undo")->trigger();
        }
        window.findChild<QAction*>("edit.undo")->trigger();
        QVERIFY(session.canRedo());
        QVERIFY(pt::test::menuDialog(canvas,Qt::Key_P,Qt::Key_F,"silkDialog",[](QDialog* box) {
            box->findChild<QPushButton*>("silkPointer")->click();
        }));
        QVERIFY(pt::test::focusCanvas(canvas));
        click({1900,600});
        QVERIFY(canvas->pointerPreview() && canvas->pointerPreview()->rejection.contains("板边"));
        QVERIFY(saveMatches(window,dir.filePath("preview.pcb"),head+"FA\r\n1900 600 90 1 16 7\r\n"+tail));
        QVERIFY(!canvas->pointerMode() && session.canRedo());
        QCOMPARE(std::get<pt::Arc>(*session.lastPlacedArtwork()).center,QPointF(1900,600));
        window.findChild<QAction*>("edit.redo")->trigger();
        QVERIFY(saveMatches(window,dir.filePath("redo.pcb"),records+tail));
        QCOMPARE(pt::test::readBytes(path),head+tail);
    }

    void silkPointerLimits() {
        QTemporaryDir dir;
        const auto path=dir.filePath("limits.pcb");
        const QByteArray head="PCB FILE 4\nFT\n0 0 500 0 8 11\n",tail="ENDPCB\n";
        QVERIFY(pt::test::writeNew(path,head+tail));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(path));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        const auto& session=window.editSession();
        canvas->setLayerVisible(7,false); canvas->setLayerVisible(8,false);
        for (const auto* id : {"place.arc","place.fill","place.string"}) QVERIFY(!window.findChild<QAction*>(id)->isEnabled());
        canvas->setLayerVisible(8,true);
        for (bool forge : {true,false}) {
            QVERIFY(pt::test::menuDialog(canvas,Qt::Key_P,Qt::Key_F,"silkDialog",[&](QDialog* box) {
                auto* layer=box->findChild<QComboBox*>("silkLayer");
                QCOMPARE(layer->count(),1);
                QCOMPARE(layer->currentData().toInt(),8);
                if (forge) layer->setItemData(0,1);
                box->findChild<QPushButton*>("silkPointer")->click();
            }));
            QCOMPARE(canvas->pointerMode(),!forge);
        }
        const auto click=[&](QPointF target) {
            canvas->centerOn(target);
            QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,canvas->rect().center());
        };
        QVERIFY(pt::test::focusCanvas(canvas));
        click({100,100});
        QVERIFY(canvas->pointerPreview() && canvas->pointerPreview()->rejection.contains("板框"));
        QTest::keyClick(canvas,Qt::Key_Escape);
        QVERIFY(!session.canUndo() && !session.lastPlacedArtwork());
        // 文字仅检查基准点坐标，不借用弧和填充的板框条件。
        QVERIFY(pt::test::menuDialog(canvas,Qt::Key_P,Qt::Key_S,"silkDialog",[](QDialog* box) {
            box->findChild<QLineEdit*>("silkValue")->setText("X");
            box->findChild<QComboBox*>("silkDirection")->setCurrentIndex(3);
            box->findChild<QPushButton*>("silkPointer")->click();
        }));
        QVERIFY(pt::test::focusCanvas(canvas));
        click({-1000001,0});
        QVERIFY(canvas->pointerPreview() && canvas->pointerPreview()->rejection.contains("1000000"));
        click({-999999,-76});
        QVERIFY(saveMatches(window,dir.filePath("text.pcb"),head+"FS\r\n-1000000 -75 100 3 6 8\r\nX\r\n"+tail));
        const auto bare=dir.filePath("bare.pcb");
        const QByteArray data="PCB FILE 4\nFV\n0 0 50 20\n";
        QVERIFY(pt::test::writeNew(bare,data+tail) && window.inspectFile(bare));
        canvas->setLayerVisible(7,true);
        QVERIFY(pt::test::menuDialog(canvas,Qt::Key_P,Qt::Key_F,"silkDialog",[](QDialog* box) {
            box->findChild<QSpinBox*>("silkStroke")->setValue(2000000);
            box->findChild<QPushButton*>("silkPointer")->click();
        }));
        QVERIFY(pt::test::focusCanvas(canvas));
        click({-999975,0});
        QVERIFY(canvas->pointerPreview() && canvas->pointerPreview()->rejection.contains("1000000"));
        click({-1000000,0});
        QVERIFY(saveMatches(window,dir.filePath("fill.pcb"),data+"FF\r\n-1000000 0 1000000 100 7\r\n"+tail));
        QCOMPARE(pt::test::readBytes(path),head+tail);
    }

    void repeatLandSequence() {
        if (!pt::trackPlacementUserEntryAvailable()) return;
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto input = dir.filePath("input.pcb");
        const auto head = artworkFrame();
        const QByteArray tail = "ENDPCB\r\n\x1a";
        QVERIFY(pt::test::writeNew(input, head + tail));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(input));
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        auto* repeat = window.findChild<QAction*>("edit.repeat");
        QVERIFY(canvas && repeat && !repeat->isEnabled());
        const auto& session = window.editSession();
        enum Kind { Through, Via, Bottom };
        const auto place = [&](Kind kind, QPoint point) {
            const auto before = session.revision();
            QVERIFY(pt::test::menuDialog(canvas, Qt::Key_P, kind == Via ? Qt::Key_V : Qt::Key_P,
                                         "boardLandDialog", [&](QDialog* box) {
                auto* x = box->findChild<QSpinBox*>("landX");
                auto* y = box->findChild<QSpinBox*>("landY");
                auto* confirm = box->findChild<QPushButton*>("landConfirm");
                QVERIFY(x && y && confirm);
                x->setValue(point.x()); y->setValue(point.y());
                if (kind != Via) {
                    auto* name = box->findChild<QLineEdit*>("landName");
                    QVERIFY(name);
                    name->setText(kind == Bottom ? "S1" : "ENDPCB");
                }
                if (kind == Bottom) {
                    auto* layer = box->findChild<QComboBox*>("landLayer");
                    auto* shape = box->findChild<QComboBox*>("landShape");
                    auto* height = box->findChild<QSpinBox*>("landHeight");
                    auto* drill = box->findChild<QSpinBox*>("landDrill");
                    QVERIFY(layer && shape && height && drill);
                    layer->setCurrentIndex(layer->findData(6));
                    shape->setCurrentIndex(1);
                    height->setValue(50);
                    QVERIFY(!drill->isEnabled() && drill->value() == 0);
                }
                confirm->click();
            }));
            QCOMPARE(session.revision(), before + 1);
            const int layer = kind == Bottom ? 6 : 13;
            canvas->setLayerVisible(layer, false);
            QVERIFY(!repeat->isEnabled());
            canvas->setLayerVisible(layer, true);
            QVERIFY(repeat->isEnabled());
        };
        const auto batch = [&](int count, QPoint step) {
            const auto before = session.document();
            const auto revision = session.revision();
            const auto placed = session.lastPlacedLand();
            QVERIFY(placed);
            QVERIFY(pt::test::menuDialog(canvas, Qt::Key_R, Qt::Key_R, "repeatLandDialog", [&](QDialog* box) {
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
                const auto refuse = [&](QPoint delta, int index, const QString& reason) {
                    dx->setValue(delta.x()); dy->setValue(delta.y());
                    QVERIFY(ok->isEnabled());
                    ok->click();
                    QVERIFY(box->isVisible());
                    QVERIFY2(notice->text().startsWith(QStringLiteral("第 %1 份").arg(index))
                        && notice->text().contains(reason) && notice->text().contains("整批未新增"), qPrintable(notice->text()));
                    QCOMPARE(session.document(), before);
                    QCOMPARE(session.revision(), revision);
                    QVERIFY(session.lastPlacedLand() && session.lastPlacedLand()->pad.center == placed->pad.center);
                };
                if (count == 1) {
                    QCOMPARE(copies->value(), 3);
                    QCOMPARE(QPoint(dx->value(), dy->value()), QPoint(200, 0));
                }
                copies->setValue(count);
                if (placed->via && count == 3) refuse({0, -200}, 3, "走线");
                if (!placed->via && placed->pad.layer == 13) {
                    dx->setValue(0); dy->setValue(0);
                    QVERIFY(!ok->isEnabled());
                    refuse({89, 0}, 1, "焊盘");
                    refuse({570, 0}, 3, "板框");
                    copies->setValue(1000);
                    refuse({10000, 0}, 1, "板框");
                    copies->setValue(count);
                }
                dx->setValue(step.x()); dy->setValue(step.y());
                QVERIFY(ok->isEnabled());
                ok->click();
            }));
            QCOMPARE(session.revision(), revision + (count ? 1 : 0));
            QVERIFY(session.lastPlacedLand());
            QCOMPARE(session.lastPlacedLand()->pad.center, placed->pad.center + step * count);
        };
        place(Through, {300, 1000});
        batch(0, {});
        QByteArray records = "FP\r\n300 1000 80 80 1 30 0 13\r\nENDPCB\r\n";
        QVERIFY(saveMatches(window, dir.filePath("single.pcb"), head + records + tail));
        batch(3, {90, 0});
        for (int x : {390, 480, 570}) records += "FP\r\n" + QByteArray::number(x) + " 1000 80 80 1 30 0 13\r\nENDPCB\r\n";
        QVERIFY(saveMatches(window, dir.filePath("pads.pcb"), head + records + tail));
        place(Via, {500, 700});
        const auto initial = head + records + "FV\r\n500 700 50 20\r\n";
        batch(3, {200, 0});
        const auto vias = initial + "FV\r\n700 700 50 20\r\nFV\r\n900 700 50 20\r\nFV\r\n1100 700 50 20\r\n";
        QVERIFY(saveMatches(window, dir.filePath("vias.pcb"), vias + tail));
        window.findChild<QAction*>("edit.undo")->trigger();
        QVERIFY(saveMatches(window, dir.filePath("undo.pcb"), initial + tail));
        window.findChild<QAction*>("edit.redo")->trigger();
        QVERIFY(saveMatches(window, dir.filePath("redo.pcb"), vias + tail));
        batch(1, {0, -150});
        auto result = vias + "FV\r\n1100 550 50 20\r\n";
        QVERIFY(saveMatches(window, dir.filePath("next.pcb"), result + tail));
        place(Bottom, {1500, 400});
        batch(2, {0, 150});
        for (int y : {400, 550, 700}) result += "FP\r\n1500 " + QByteArray::number(y) + " 80 50 2 0 0 6\r\nS1\r\n";
        const auto project = dir.filePath("project.pcb");
        QVERIFY(saveMatches(window, project, result + tail));
        QCOMPARE(pt::test::boardDigest(result + tail), "597f32dc4440f4e8edaf48d300d7008a78bdd882b9731d3df3a848eadfb2d7aa");
        QVERIFY(window.inspectFile(project) && !repeat->isEnabled());
        QCOMPARE(session.document()->pads.size(), 7);
        QCOMPARE(session.document()->vias.size(), 5);
        QCOMPARE(pt::test::readBytes(input), head + tail);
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
    void widthKeyRecording() {
        pt::MainWindow window;
        expose(window);
        QVERIFY(pt::test::withDialog(window, "boardKeyDialog", [&] { window.findChild<QAction*>("setup.keys")->trigger(); }, [](QDialog* box) {
            QVERIFY(pt::test::withDialog(*box, "keyEditor", [&] { box->findChild<QPushButton*>("boardKeyNew")->click(); }, [](QDialog* editor) {
                editor->findChild<QLineEdit*>("legacyName")->setText("width");
                editor->findChild<QLineEdit*>("legacyTrigger")->setText("<F7>");
                auto* body = editor->findChild<QPlainTextEdit*>("legacyInput");
                auto* commit = editor->findChild<QPushButton*>("commitLegacy");
                for (int i = 0; i < 3; ++i) {
                    editor->findChild<QPushButton*>("recordLegacy")->click();
                    QTest::keyClick(body, Qt::Key_Escape);
                    QTest::keyClick(body, Qt::Key_Escape);
                    QTest::keyClicks(body, "et");
                    QTest::keyClick(body, Qt::Key_Enter, Qt::KeypadModifier);
                    QTest::keyClicks(body, "w2");
                    if (i == 0) QTest::keyClick(body, Qt::Key_Period, Qt::KeypadModifier);
                    QTest::keyClick(body, Qt::Key_0, Qt::KeypadModifier);
                    if (i == 1) QTest::keyClicks(body, QString(94, '0'));
                    QTest::keyClick(body, Qt::Key_Return);
                    QTest::keyClick(body, Qt::Key_End, Qt::ControlModifier);
                    commit->click();
                    if (i < 2) {
                        QVERIFY(editor->isVisible());
                        QVERIFY(editor->findChild<QLabel*>("legacyRecordStatus")->text().contains("遗漏"));
                    }
                }
            }));
            auto* list = box->findChild<QListWidget*>("boardKeyList");
            QCOMPARE(list->count(), 1);
            QVERIFY(list->item(0)->text().contains("参数须核对"));
            box->reject();
        }));
    }

    void widthKeyConflicts() {
        QTemporaryDir dir;
        const auto path = dir.filePath("conflict.pcb");
        QVERIFY(pt::test::writeNew(path, "PCB FILE 4\nFT\n0 0 800 0 12 2\nENDPCB\n"));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(path));
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        const QString prefix = "<ESC>\n<ESC>\nE\nT\n<ENTER>\n";
        const auto field = prefix + "W";
        const auto valid = field + "\n4\n5\n<ENTER>";
        QVERIFY(pt::test::menuDialog(canvas, Qt::Key_S, Qt::Key_K, "boardKeyDialog", [&](QDialog* box) {
            addKey(box, "<F2>", field + "\n2\n0\n1\n<ENTER>");
            addKey(box, "<F4>", prefix + "L\n1\n<ENTER>");
            addKey(box, "<SHIFT-F2>", "<F2>");
            addKey(box, "<SHIFT-F4>", field + "\n0\n<ENTER>");
            addKey(box, "<SHIFT-F7>", valid + "\n<ENTER>");
            addKey(box, "<SHIFT-F8>", "<PGUP>\n" + valid);
            addKey(box, "<ALT-F2>", field + "\n4\n5");
            addKey(box, "<ALT-F7>", valid + "\n<ESC>\n<ESC>\nC\nT");
            auto* list = box->findChild<QListWidget*>("boardKeyList");
            QCOMPARE(list->count(), 8);
            for (int i = 0; i < 8; ++i) QVERIFY(list->item(i)->text().contains("仅保留"));
            addKey(box, "2", "1"); // 201 不能被改写为 101，L 也不能偷换为 W。
            addKey(box, "L", "W");
            addKey(box, "<ALT-F8>", "2");
            addKey(box, "<ALT-F4>", "4\n5");
            addKey(box, "<F7>", field + "\n<ALT-F4>\n<ENTER>");
            addKey(box, "<F8>", "<F7>");
            addKey(box, "<SHIFT-F10>", field + "\n<ALT-F8>\n0\n1\n<ENTER>");
            QCOMPARE(list->count(), 15);
            for (int i : {0, 1, 2, 14}) QVERIFY(list->item(i)->text().contains("单字符嵌套宏"));
            for (int i : {12, 13}) QVERIFY(list->item(i)->text().contains("可绑定"));
            // 若只检查最终序列，别名会在 T 被覆盖后悄悄改发 E A W。
            addKey(box, "t", "a");
            for (int i : {12, 13}) QVERIFY(list->item(i)->text().contains("单字符嵌套宏"));
            list->setCurrentRow(15);
            box->findChild<QPushButton*>("boardKeyRemove")->click();
            QCOMPARE(list->count(), 15);
            for (int i : {12, 13}) QVERIFY(list->item(i)->text().contains("可绑定"));
            box->accept();
        }));
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track, 0}) && pt::test::focusCanvas(canvas));
        const auto zoom = canvas->zoom();
        QSignalSpy invoked(&window, &pt::MainWindow::commandInvoked);
        QTimer reject;
        connect(&reject, &QTimer::timeout, &window, [] {
            if (auto* box = qobject_cast<QDialog*>(QApplication::activeModalWidget())) box->reject();
        });
        reject.start(5);
        for (auto k : {Qt::Key_F2, Qt::Key_F4}) QTest::keyClick(canvas, k);
        for (auto k : {Qt::Key_F2, Qt::Key_F4, Qt::Key_F7, Qt::Key_F8, Qt::Key_F10}) QTest::keyClick(canvas, k, Qt::ShiftModifier);
        for (auto k : {Qt::Key_F2, Qt::Key_F7}) QTest::keyClick(canvas, k, Qt::AltModifier);
        QTest::qWait(30);
        reject.stop();
        QVERIFY(invoked.isEmpty());
        QCOMPARE(canvas->zoom(), zoom);
        QVERIFY(pt::test::keyDialog(canvas, Qt::Key_F8, "freeWidthDialog", [](QDialog* box) {
            QCOMPARE(box->findChild<QSpinBox*>("freeWidthValue")->value(), 45);
            box->reject();
        }));
        QCOMPARE(invoked.size(), 1);
        QVERIFY(!window.editSession().dirty());
    }

    void silkDefaults_data() {
        QTest::addColumn<bool>("arc");
        QTest::newRow("arc") << true;
        QTest::newRow("text") << false;
    }

    void silkDefaults() {
        QFETCH(bool,arc);
        QTemporaryDir dir;
        const auto path=dir.filePath("silk.pcb");
        const QByteArray source="PCB FILE 4\nFA\n50 60 30 1 8 8\nFS\n110 120 60 0 6 7\nOLD\nENDPCB\r\n\x1a";
        QVERIFY(pt::test::writeNew(path,source));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(path));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        const auto& session=window.editSession();
        const auto initial=session.document();
        const auto revision=session.revision();
        const QString esc="<ESC>\n<ESC>\n", bare=esc+"C\n"+(arc ? "A" : "S");
        const auto field=arc ? "arcWidth" : "textHeight";
        const auto kind=arc ? Qt::Key_A : Qt::Key_S;
        const auto entry=arc ? "silkStroke" : "silkHeight";
        const int first=arc ? 8 : 100;
        QVERIFY(bindKeys(window,{{"<F7>",bare+"\n7\n0\n<ENTER>"},{"<F8>",bare},
            {"<F2>",bare+(arc ? "\n0" : "\n1")+"\n<ENTER>"},
            {"<F4>",esc+(arc ? "P\nA\nD\n2\n<ENTER>" : "P\nS\nT\n<ENTER>")}}));
        const auto settings=[&](Qt::Key key,int expected,int value) {
            QSignalSpy invoked(&window,&pt::MainWindow::commandInvoked);
            const auto check=[&](QDialog* box) {
                auto* input=box->findChild<QSpinBox*>(field);
                auto* hint=box->findChild<QLabel*>("silkKeyHint");
                auto* buttons=box->findChild<QDialogButtonBox*>();
                QVERIFY(input && input->value()==expected && buttons->button(QDialogButtonBox::Cancel)->isDefault());
                QTRY_VERIFY_WITH_TIMEOUT(input->hasFocus(),2000);
                if (key==kind) QVERIFY(!hint);
                else QVERIFY(hint && hint->text().contains(key==Qt::Key_F8 ? "定位" : "建议"));
                if (value<0) { QTest::keyClick(input,Qt::Key_Return); return; }
                if (value!=expected) { input->selectAll(); QTest::keyClicks(input,QString::number(value)); }
                buttons->button(QDialogButtonBox::Ok)->click();
            };
            if (key==kind) QVERIFY(pt::test::menuDialog(canvas,Qt::Key_C,kind,"silkDefaultDialog",check));
            else QVERIFY(pt::test::keyDialog(canvas,key,"silkDefaultDialog",check));
            QCOMPARE(invoked.size(),1);
            QCOMPARE(invoked.first().first().toString(),arc ? "current.arc_width" : "current.text_height");
        };
        settings(kind,first,-1);
        settings(Qt::Key_F7,70,-1);
        settings(Qt::Key_F8,first,-1);
        settings(Qt::Key_F7,70,72);
        settings(kind,72,-1);
        QVERIFY(session.document()==initial && session.revision()==revision && !session.dirty() && !session.canUndo());
        QVERIFY(pt::test::keyDialog(canvas,Qt::Key_F4,"silkDialog",[&](QDialog* box) {
            auto* size=box->findChild<QSpinBox*>(entry);
            QCOMPARE(size->value(),72);
            if (arc) QCOMPARE(box->findChild<QSpinBox*>("silkQuadrants")->value(),4);
            size->setValue(74);
            box->findChild<QPushButton*>("silkApply")->click();
        }));
        QVERIFY(session.lastPlacedArtwork() && session.canUndo());
        const auto before=session.document();
        settings(Qt::Key_F2,arc ? 0 : 1,arc ? 0 : 1);
        QCOMPARE(session.document(),before);
        if (arc) {
            QCOMPARE(std::get<pt::Arc>(*session.lastPlacedArtwork()).width,74);
            QVERIFY(pt::test::menuDialog(canvas,Qt::Key_C,Qt::Key_T,"boardTrackDialog",[](QDialog* box) {
                box->findChild<QSpinBox*>("boardTrackWidth")->setValue(27);
                box->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
            }));
        } else QCOMPARE(std::get<pt::BoardText>(*session.lastPlacedArtwork()).height,74);
        window.findChild<QAction*>("edit.undo")->trigger();
        QVERIFY(session.canRedo() && !session.dirty() && !session.lastPlacedArtwork());
        settings(Qt::Key_F8,arc ? 0 : 1,-1);
        QVERIFY(pt::test::menuDialog(canvas,Qt::Key_P,kind,"silkDialog",[&](QDialog* box) {
            QCOMPARE(box->findChild<QSpinBox*>(entry)->value(),arc ? 27 : 1);
            if (!arc) {
                box->findChild<QLineEdit*>("silkValue")->setText("N");
                box->findChild<QPushButton*>("silkApply")->click();
                QVERIFY(box->isVisible() && box->findChild<QLabel*>("silkNotice")->text().contains("笔画"));
            }
            box->reject();
        }));
        settings(kind,arc ? 0 : 1,30);
        QVERIFY(session.canRedo() && !session.canUndo() && !session.dirty());
        window.findChild<QAction*>("edit.redo")->trigger();
        QVERIFY(session.lastPlacedArtwork() && !session.canRedo());
        const auto bytes=QByteArray(source).replace("ENDPCB",arc ? "FA\r\n0 0 100 4 74 7\r\nENDPCB" : "FS\r\n0 0 74 0 6 7\r\nT\r\nENDPCB");
        QVERIFY(saveMatches(window,dir.filePath("out.pcb"),bytes));
        QVERIFY(window.inspectFile(path));
        settings(Qt::Key_F8,30,-1);
        QCOMPARE(pt::test::readBytes(path),source);
    }

    void silkPlacementBounds() {
        QTemporaryDir dir;
        pt::MainWindow window;
        expose(window);
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        const QString p="<ESC>\n<ESC>\nP\n";
        QVERIFY(bindKeys(window,{{"<F7>",p+"F"},{"<F8>",p+"A\nQ\n1\n<ENTER>"}}));
        const auto& session=window.editSession();
        const auto head=artworkFrame();
        const auto path=dir.filePath("frame.pcb");
        QVERIFY(pt::test::writeNew(path,head+"ENDPCB\n") && window.inspectFile(path));
        canvas->setLayerVisible(7,false);
        const auto revision=session.revision();
        for (auto key : {Qt::Key_F7,Qt::Key_F8}) {
            QVERIFY(pt::test::keyDialog(canvas,key,"silkDialog",[&](QDialog* box) {
                auto* side=box->findChild<QComboBox*>("silkLayer");
                QCOMPARE(side->count(),1);
                QCOMPARE(side->currentData().toInt(),8);
                auto* x=box->findChild<QSpinBox*>("silkX");
                auto* y=box->findChild<QSpinBox*>("silkY");
                auto* apply=box->findChild<QPushButton*>("silkApply");
                const auto check=[&](int pos,const QString& reason) {
                    x->setValue(pos); y->setValue(300);
                    apply->click();
                    QVERIFY(box->isVisible() && box->findChild<QLabel*>("silkNotice")->text().contains(reason));
                    QCOMPARE(session.revision(),revision);
                    QVERIFY(!session.dirty() && !session.canUndo());
                };
                check(999999,"1000000");
                check(key==Qt::Key_F8 ? 1896 : 1900,"板边");
                if (key==Qt::Key_F7) { side->setItemData(0,1); apply->click(); }
                else { x->setValue(6); apply->click(); } // 只选右上象限，含笔画最小 X 为 2，并非整圆越界。
            }));
        }
        QVERIFY(saveMatches(window,dir.filePath("quarter.pcb"),head+"FA\r\n6 300 100 1 8 8\r\nENDPCB\n"));
        const auto incomplete=dir.filePath("incomplete.pcb");
        QVERIFY(pt::test::writeNew(incomplete,"PCB FILE 4\nFT\n0 0 400 0 8 11\nENDPCB\n") && window.inspectFile(incomplete));
        QVERIFY(pt::test::keyDialog(canvas,Qt::Key_F7,"silkDialog",[](QDialog* box) {
            box->findChild<QPushButton*>("silkApply")->click();
            QVERIFY(box->isVisible() && box->findChild<QLabel*>("silkNotice")->text().contains("板框"));
            box->reject();
        }));
        const auto net=dir.filePath("net.pcb");
        QVERIFY(pt::test::writeNew(net,"PCB FILE 4\nFT\n100 50 900 50 12 5\nNETDEF\nGND\n(\nU1-1\n)\nENDPCB\n") && window.inspectFile(net));
        for (const auto* id : {"place.arc","place.fill"}) QVERIFY(!window.findChild<QAction*>(id)->isEnabled());
        QVERIFY(!session.canUndo() && !session.dirty());
        QCOMPARE(pt::test::readBytes(path),head+"ENDPCB\n");
    }

    void silkPlacementGuards_data() {
        QTest::addColumn<QString>("id");
        QTest::addColumn<QString>("body");
        QTest::newRow("fill") << QString("place.fill") << QString("P\nF\nY");
        QTest::newRow("arc") << QString("place.arc") << QString("P\nA\nR");
        QTest::newRow("default") << QString("current.arc_width") << QString("C\nA");
    }

    void silkPlacementGuards() {
        QFETCH(QString,id);
        QFETCH(QString,body);
        QTemporaryDir dir;
        const auto path=dir.filePath("input.pcb"), replacement=dir.filePath("new.pcb");
        const QByteArray source="PCB FILE 4\nFT\n100 0 200 0 12 1\nENDPCB\n";
        QVERIFY(pt::test::writeNew(path,source) && pt::test::writeNew(replacement,source));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(path));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        const auto& session=window.editSession();
        const auto original=session.document();
        const auto revision=session.revision();
        const bool defaults=id.startsWith("current.");
        auto* action=window.findChild<QAction*>(id);
        const auto dialog=defaults ? "silkDefaultDialog" : "silkDialog";
        const QString start="<ESC>\n<ESC>\n";
        QVERIFY(bindKeys(window,{{"<F7>",start+body+"\n4\n5\n<ENTER>"},{"<F8>",start+body},{"<F2>","<PGUP>"}}));
        QSignalSpy invoked(&window,&pt::MainWindow::commandInvoked);
        QTimer guard;
        bool opened=false;
        connect(&guard,&QTimer::timeout,&window,[&] {
            if (auto* box=qobject_cast<QDialog*>(QApplication::activeModalWidget())) { opened=true; box->reject(); }
        });
        guard.start(5);
        QVERIFY(pt::test::focusCanvas(canvas));
        QTest::keyClick(canvas,Qt::Key_F7);
        canvas->clearFocus(); canvas->setFocus();
        QTest::qWait(20);
        QTest::keyClick(canvas,Qt::Key_F8);
        canvas->setLayerVisible(7,false); canvas->setLayerVisible(8,false);
        if (!defaults) { QVERIFY(!action->isEnabled()); QTest::keyClick(canvas,Qt::Key_F7); }
        canvas->setLayerVisible(7,true); canvas->setLayerVisible(8,true);
        canvas->setMeasurementMode(true);
        QTest::keyClick(canvas,Qt::Key_F7);
        canvas->setMeasurementMode(false);
        canvas->beginBlockSelection();
        QTest::keyClick(canvas,Qt::Key_F7);
        canvas->clearSelection();
        QTest::qWait(25);
        QVERIFY(invoked.isEmpty() && !opened);
        for (int i=0;i<3;++i) {
            QVERIFY(pt::test::focusCanvas(canvas));
            connect(&window,&pt::MainWindow::commandInvoked,&window,[&] {
                if (i==0) { canvas->clearFocus(); canvas->setFocus(); }
                if (i==1) action->trigger();
                if (i==2) { QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0})); canvas->clearSelection(); }
            },Qt::SingleShotConnection);
            QTest::keyClick(canvas,i==0 ? Qt::Key_F8 : Qt::Key_F7);
            QTRY_COMPARE(invoked.size(),1);
            QCOMPARE(invoked.takeFirst().first().toString(),id);
            QVERIFY(!opened);
        }
        guard.stop();
        const auto zoom=canvas->zoom();
        QVERIFY(pt::test::focusCanvas(canvas));
        QVERIFY(pt::test::withDialog(window,dialog,[&] {
            QTest::keyClick(canvas,Qt::Key_F7);
            QTest::keyClick(canvas,Qt::Key_F2);
        },[](QDialog* box) {
            auto* spin=qobject_cast<QSpinBox*>(box->focusWidget());
            QVERIFY(spin && spin->value()==45);
            QTest::keyClick(spin,Qt::Key_Escape);
        }));
        QCOMPARE(canvas->zoom(),zoom);
        QCOMPARE(invoked.size(),1);
        QSignalSpy loads(&window,&pt::MainWindow::boardLoadFinished);
        for (int i=0;i<=5;++i) {
            QVERIFY(pt::test::keyDialog(canvas,Qt::Key_F7,dialog,[&](QDialog* box) {
                auto* ok=box->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
                QSignalSpy finished(box,&QDialog::finished);
                connect(box,&QDialog::rejected,box,[ok] { ok->click(); });
                if (i==0) { QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0})); canvas->clearSelection(); }
                if (i==1) { canvas->setLayerVisible(7,false); canvas->setLayerVisible(7,true); }
                if (i==2) QVERIFY(saveMatches(window,dir.filePath("save.pcb"),source));
                if (i==3) {
                    QDialog nested(box);
                    nested.open();
                    QVERIFY(QApplication::activeModalWidget()==&nested);
                    ok->click(); nested.reject();
                }
                if (i==4) { window.requestOpenFile(dir.filePath("absent.pcb")); QVERIFY(loads.isEmpty()); }
                if (i==5) QVERIFY(window.inspectFile(replacement));
                QVERIFY(!box->isVisible());
                ok->click();
                QCOMPARE(finished.size(),1);
                QCOMPARE(finished.first().first().toInt(),int(QDialog::Rejected));
            }));
            if (i==4) { QTRY_COMPARE(loads.size(),1); QVERIFY(!loads.first().first().toBool()); }
            if (i<5) { QCOMPARE(session.revision(),revision); QCOMPARE(session.document(),original); }
            QVERIFY(!session.dirty() && !session.canUndo() && !session.canRedo());
        }
        if (defaults) {
            QVERIFY(pt::test::keyDialog(canvas,Qt::Key_F7,dialog,[&](QDialog* box) {
                connect(box,&QDialog::accepted,box,[&] { QVERIFY(saveMatches(window,dir.filePath("closing.pcb"),source)); });
                box->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
            }));
        }
        QVERIFY(pt::test::keyDialog(canvas,Qt::Key_F8,dialog,[&](QDialog* box) {
            QCOMPARE(box->findChild<QSpinBox*>(defaults ? "arcWidth" : "silkHeight")->value(),defaults ? 8 : 100);
            box->reject();
        }));
        QCOMPARE(pt::test::readBytes(path),source);
        QCOMPARE(session.document()->filePath,replacement);
    }

    void currentLandBindings() {
        QTemporaryDir dir;
        const auto path=dir.filePath("defaults.pcb");
        QVERIFY(pt::test::writeNew(path,"PCB FILE 4\nENDPCB\n"));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(path));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        const QString c="<ESC>\n<ESC>\nC\n", pad=c+"P\nX\n9\n0\n<ENTER>", via=c+"V\n6\n0\n<ENTER>";
        QVERIFY(pt::test::menuDialog(canvas,Qt::Key_S,Qt::Key_K,"boardKeyDialog",[&](QDialog* box) {
            addKey(box,"<F2>","<ESC>\n<ESC>\nS\nP"); // 独立画板也将 S P 映射为 pads，主窗不能据此设置焊盘。
            addKey(box,"<F4>",c+"A\n<ENTER>"); // C A 已有独立入口，空参数仍不得当作盘孔或弧宽设置。
            addKey(box,"<SHIFT-F2>","<PGUP>\n"+pad);
            addKey(box,"<SHIFT-F4>",via+"\n<ENTER>");
            addKey(box,"<SHIFT-F7>",pad+'\n'+via);
            addKey(box,"<SHIFT-F8>",pad+'\n'+c+"P\nY\n4\n0\n1\n<ENTER>");
            addKey(box,"<ALT-F2>",via+'\n'+via);
            addKey(box,"<ALT-F7>",via+"\n<ESC>\n<ESC>\nP\nV");
            addKey(box,"<F1>",pad);
            addKey(box,"<ALT-F4>","0\n0\n9\n0");
            addKey(box,"<F7>",c+"P\nY\n<ALT-F4>\n<ENTER>");
            addKey(box,"K","<F7>");
            addKey(box,"<F8>","K");
            auto* list=box->findChild<QListWidget*>("boardKeyList");
            QCOMPARE(list->count(),13);
            for (int i=0;i<10;++i) QVERIFY2(list->item(i)->text().contains("仅保留"),qPrintable(list->item(i)->text()));
            QVERIFY(list->item(8)->text().contains("占用"));
            for (int i : {10,12}) QVERIFY(list->item(i)->text().contains("可绑定"));
            addKey(box,"9","8");
            for (int i : {10,12}) QVERIFY(list->item(i)->text().contains("单字符嵌套宏"));
            list->setCurrentRow(13);
            box->findChild<QPushButton*>("boardKeyRemove")->click();
            for (int i : {10,12}) QVERIFY(list->item(i)->text().contains("参数须核对"));
            box->accept();
        }));
        const auto zoom=canvas->zoom();
        QSignalSpy invoked(&window,&pt::MainWindow::commandInvoked);
        QTimer guard;
        connect(&guard,&QTimer::timeout,&window,[] {
            if (auto* d=qobject_cast<QDialog*>(QApplication::activeModalWidget())) d->reject();
        });
        guard.start(5);
        QVERIFY(pt::test::focusCanvas(canvas));
        for (auto k : {Qt::Key_F2,Qt::Key_F4}) QTest::keyClick(canvas,k);
        for (auto k : {Qt::Key_F2,Qt::Key_F4,Qt::Key_F7,Qt::Key_F8}) QTest::keyClick(canvas,k,Qt::ShiftModifier);
        for (auto k : {Qt::Key_F2,Qt::Key_F7}) QTest::keyClick(canvas,k,Qt::AltModifier);
        QTest::qWait(35);
        guard.stop();
        QVERIFY(invoked.isEmpty());
        QCOMPARE(canvas->zoom(),zoom);
        QVERIFY(pt::test::keyDialog(canvas,Qt::Key_F8,"boardLandDialog",[](QDialog* box) {
            auto* height=box->findChild<QSpinBox*>("landHeight");
            QCOMPARE(height->value(),90);
            QCOMPARE(box->focusWidget(),height);
            QCOMPARE(box->findChild<QSpinBox*>("landWidth")->value(),80);
            box->reject();
        }));
        QCOMPARE(invoked.size(),1);
        QCOMPARE(invoked.first().first().toString(),"current.pad");
        QVERIFY(!window.editSession().dirty());
    }

    void currentLandShapes() {
        QTemporaryDir dir;
        const auto path=dir.filePath("shape.pcb");
        const QByteArray original="PCB FILE 4\nENDPCB\r\n\x1a";
        QVERIFY(pt::test::writeNew(path,original));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(path));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        const auto& session=window.editSession();
        const auto revision=session.revision();
        const QString p="<ESC>\n<ESC>\nC\nP\n";
        QVERIFY(bindKeys(window,{{"<F7>",p+"X\n4\n0\n0\n<ENTER>\n"+p+"Y\n2\n<ENTER>"},
                                 {"<F8>",p+"Y\n6\n0\n<ENTER>"}}));
        QVERIFY(pt::test::menuDialog(canvas,Qt::Key_C,Qt::Key_P,"boardLandDialog",[](QDialog* box) {
            box->findChild<QLineEdit*>("landName")->setText("S1");
            box->findChild<QComboBox*>("landShape")->setCurrentIndex(1);
            auto* layer=box->findChild<QComboBox*>("landLayer");
            layer->setCurrentIndex(layer->findData(6));
            box->findChild<QPushButton*>("landConfirm")->click();
        }));
        QVERIFY(pt::test::keyDialog(canvas,Qt::Key_F7,"boardLandDialog",[](QDialog* box) {
            auto* layer=box->findChild<QComboBox*>("landLayer");
            auto* drill=box->findChild<QSpinBox*>("landDrill");
            auto* ok=box->findChild<QPushButton*>("landConfirm");
            QCOMPARE(layer->currentData().toInt(),6);
            QCOMPARE(box->findChild<QComboBox*>("landShape")->currentIndex(),1);
            QCOMPARE(box->findChild<QLineEdit*>("landName")->text(),"S1");
            QVERIFY(!drill->isEnabled() && drill->value()==0);
            QCOMPARE(box->findChild<QSpinBox*>("landWidth")->value(),400);
            QCOMPARE(box->findChild<QSpinBox*>("landHeight")->value(),2);
            layer->setCurrentIndex(layer->findData(13));
            QVERIFY(drill->isEnabled() && drill->value()==30);
            ok->click();
            QVERIFY(box->isVisible() && box->findChild<QLabel*>("landNotice")->text().contains("5 mil"));
            layer->setCurrentIndex(layer->findData(6));
            QVERIFY(!drill->isEnabled() && drill->value()==0);
            ok->click();
        }));
        QVERIFY(pt::test::keyDialog(canvas,Qt::Key_F8,"boardLandDialog",[](QDialog* box) {
            QCOMPARE(box->findChild<QSpinBox*>("landWidth")->value(),400);
            QCOMPARE(box->findChild<QSpinBox*>("landHeight")->value(),60);
            box->reject();
        }));
        QCOMPARE(session.revision(),revision);
        QVERIFY(!session.dirty() && !session.canUndo());
        QVERIFY(pt::test::menuDialog(canvas,Qt::Key_P,Qt::Key_P,"boardLandDialog",[](QDialog* box) {
            QCOMPARE(box->findChild<QSpinBox*>("landHeight")->value(),2);
            box->findChild<QPushButton*>("landConfirm")->click();
        }));
        QVERIFY(saveMatches(window,dir.filePath("placed.pcb"),"PCB FILE 4\nFP\r\n0 0 400 2 2 0 0 6\r\nS1\r\nENDPCB\r\n\x1a"));
        QCOMPARE(pt::test::readBytes(path),original);
    }

    void currentLandGuards_data() {
        QTest::addColumn<bool>("via");
        QTest::newRow("pad") << false;
        QTest::newRow("via") << true;
    }

    void currentLandGuards() {
        QFETCH(bool,via);
        QTemporaryDir dir;
        const auto path=dir.filePath("guard.pcb"), other=dir.filePath("other.pcb");
        const QByteArray source="PCB FILE 4\nFT\n0 0 900 0 10 1\nENDPCB\r\n\x1a";
        QVERIFY(pt::test::writeNew(path,source) && pt::test::writeNew(other,source));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(path));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        const auto& session=window.editSession();
        const auto original=session.document();
        const auto revision=session.revision();
        const auto id=via ? "current.via" : "current.pad";
        const QString bare=QStringLiteral("<ESC>\n<ESC>\nC\n")+(via ? "V" : "P");
        const auto suggestion=bare+(via ? "" : "\nX")+"\n9\n0\n<ENTER>";
        QVERIFY(bindKeys(window,{{"<F7>",suggestion},{"<F8>",bare},{"<F2>","<PGUP>"}}));
        QSignalSpy invoked(&window,&pt::MainWindow::commandInvoked);
        bool opened=false;
        QTimer guard;
        connect(&guard,&QTimer::timeout,&window,[&] {
            if (auto* box=qobject_cast<QDialog*>(QApplication::activeModalWidget())) { opened=true; box->reject(); }
        });
        guard.start(5);
        QVERIFY(pt::test::focusCanvas(canvas));
        QTest::keyClick(canvas,Qt::Key_F7);
        canvas->clearFocus(); canvas->setFocus();
        QTest::qWait(20);
        QTest::keyClick(canvas,Qt::Key_F8);
        canvas->setLayerVisible(7,false); canvas->setLayerVisible(7,true);
        QTest::keyClick(canvas,Qt::Key_F7);
        canvas->setMeasurementMode(true);
        QTest::keyClick(canvas,Qt::Key_F7);
        canvas->setMeasurementMode(false);
        canvas->beginBlockSelection();
        QTest::keyClick(canvas,Qt::Key_F7);
        canvas->clearSelection();
        QTest::qWait(25);
        QVERIFY(invoked.isEmpty() && !opened);
        for (int i=0;i<3;++i) {
            QVERIFY(pt::test::focusCanvas(canvas));
            connect(&window,&pt::MainWindow::commandInvoked,&window,[&] {
                if (i==0) { canvas->clearFocus(); canvas->setFocus(); }
                if (i==1) window.findChild<QAction*>(id)->trigger();
                if (i==2) { QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0})); canvas->clearSelection(); }
            },Qt::SingleShotConnection);
            QTest::keyClick(canvas,i==0 ? Qt::Key_F8 : Qt::Key_F7);
            QTRY_COMPARE(invoked.size(),1);
            QCOMPARE(invoked.takeFirst().first().toString(),QString::fromLatin1(id));
            QVERIFY(!opened);
        }
        guard.stop();
        const auto zoom=canvas->zoom();
        QVERIFY(pt::test::focusCanvas(canvas));
        QVERIFY(pt::test::withDialog(window,"boardLandDialog",[&] {
            QTest::keyClick(canvas,Qt::Key_F7);
            QTest::keyClick(canvas,Qt::Key_F2);
        },[](QDialog* box) {
            auto* w=box->findChild<QSpinBox*>("landWidth");
            QTRY_VERIFY_WITH_TIMEOUT(w->hasFocus(),2000);
            QCOMPARE(w->value(),90);
            QTest::keyClick(w,Qt::Key_Escape);
        }));
        QCOMPARE(canvas->zoom(),zoom);
        QCOMPARE(invoked.size(),1);
        QSignalSpy loads(&window,&pt::MainWindow::boardLoadFinished);
        for (int i=0;i<7;++i) {
            QVERIFY(pt::test::keyDialog(canvas,Qt::Key_F7,"boardLandDialog",[&](QDialog* box) {
                auto* ok=box->findChild<QPushButton*>("landConfirm");
                QSignalSpy finished(box,&QDialog::finished);
                connect(box,&QDialog::rejected,box,[ok] { ok->click(); });
                if (i==0) { QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0})); canvas->clearSelection(); }
                if (i==1) { canvas->setLayerVisible(7,false); canvas->setLayerVisible(7,true); }
                if (i==2) { QVERIFY(saveMatches(window,dir.filePath("save.pcb"),source)); }
                if (i==3) {
                    QDialog nested(box);
                    nested.open();
                    QVERIFY(QApplication::activeModalWidget()==&nested);
                    ok->click();
                    nested.reject();
                }
                if (i==4) { window.requestOpenFile(dir.filePath("absent.pcb")); QVERIFY(loads.isEmpty()); }
                if (i==5) {
                    connect(box,&QDialog::accepted,box,[&] { QVERIFY(saveMatches(window,dir.filePath("on-close.pcb"),source)); });
                    ok->click(); // 关闭时才出现的新保存点也不能落下旧参数。
                }
                if (i==6) QVERIFY(window.inspectFile(other));
                QVERIFY(!box->isVisible());
                ok->click();
                QCOMPARE(finished.size(),1);
                QCOMPARE(finished.first().first().toInt(),int(i==5 ? QDialog::Accepted : QDialog::Rejected));
            }));
            if (i==4) { QTRY_COMPARE(loads.size(),1); QVERIFY(!loads.first().first().toBool()); }
            if (i<6) { QCOMPARE(session.revision(),revision); QCOMPARE(session.document(),original); }
            QVERIFY(!session.dirty() && !session.canUndo() && !session.canRedo());
            QVERIFY(pt::test::keyDialog(canvas,Qt::Key_F8,"boardLandDialog",[&](QDialog* box) {
                QCOMPARE(box->findChild<QSpinBox*>("landWidth")->value(),via ? 50 : 80);
                box->reject();
            }));
        }
        QVERIFY(session.document()!=original && session.document()->filePath==other);
        QCOMPARE(pt::test::readBytes(path),source);
    }

    void nestedFieldGuards_data() {
        QTest::addColumn<QStringList>("definitions");
        const QString edit = "<ESC>\n<ESC>\nE\n", value = "\n4\n5\n<ENTER>";
        // 每行最后一对都是待测的 F8。即使最终展开完全合法，也不能把中间出现的敏感字段改发到别的窗口。
        QTest::newRow("track-alias") << QStringList{"<F7>", edit + "T\n<ENTER>\nW", "K", "<F7>", "T", "A", "<F8>", "K" + value};
        QTest::newRow("track-depth") << QStringList{"T", "A", "<F7>", edit + "t\n<ENTER>\nw", "K", "<F7>", "J", "K",
            "I", "J", "G", "I", "D", "G", "B", "D", "<F2>", "B" + value, "<F8>", "<F2>"};
        // 五段分别给出菜单、对象、回车、字段和参数。没有任何单个定义包含完整的原式前缀。
        for (const auto& kind : QStringList{"T", "P", "V"}) {
            const QString field = kind == "T" ? "L" : kind == "P" ? "H" : "S";
            QTest::newRow(qPrintable("split-" + kind)) << QStringList{"<F7>", "<ESC>\n<ESC>\ne", "K", "<F7>",
                "J", "<F2>", "<F2>", kind.toLower(), kind, "A", "B", "<ENTER>", "D", "<F4>", "<F4>", field,
                field, "W", "<F8>", "K\nJ\nB\nD" + value};
        }
        // 原式焊盘、过孔也可被改作文字高度；不以最终是否为圆弧来判定冲突。
        QTest::newRow("pad-height") << QStringList{"K", edit + "P\n<ENTER>", "P", "S", "Y", "S", "<F8>", "K\nY" + value};
        QTest::newRow("via-drill") << QStringList{"K", edit + "V", "V", "S", "H", "S", "<F8>", "K\n<ENTER>\nH" + value};
        QTest::newRow("text-body") << QStringList{"K", edit + "S\n<ENTER>", "S", "A", "T", "W", "<F8>", "K\nT" + value};
        QTest::newRow("place-body") << QStringList{"K", "<ESC>\n<ESC>\nP", "P", "C", "S", "T", "<F8>", "K\nS" + value};
        const QString current="<ESC>\n<ESC>\nC\n";
        const QString place="<ESC>\n<ESC>\nP\n";
        QTest::newRow("fill-bare") << QStringList{"F","A","<F7>",place+"f","K","<F7>","<F8>","K"};
        QTest::newRow("fill-axis") << QStringList{"<F7>",place+"F","K","<F7>","X","Y","<F8>","K\nX"+value};
        QTest::newRow("arc-field") << QStringList{"<F7>","<ESC>\n<ESC>\np","J","A","R","W","<F8>","<F7>\nJ\nR"+value};
        QTest::newRow("arc-tail") << QStringList{"K",place+"A\nQ","0","1","<F8>",place+"A\nR"+value+"\nK\n0\n<ENTER>"};
        QTest::newRow("default-arc") << QStringList{"A","V","<F8>",current+"a"+value};
        QTest::newRow("default-text") << QStringList{"S","T","<F7>",current+"s","<F8>","<F7>"+value};
        QTest::newRow("current-bare") << QStringList{"P","V","<F7>",current+"p","K","<F7>","<F8>","K"};
        QTest::newRow("current-axis") << QStringList{"<F7>",current+"p","K","<F7>","X","Y","<F8>","K\nX"+value};
        QTest::newRow("current-via") << QStringList{"<F7>","<ESC>\n<ESC>\nc","K","<F7>","J","v","V","T","<F8>","K\nJ"+value};
        QTest::newRow("current-drill") << QStringList{"K",current+"V","4","3","<F8>","K\nH\n4\n0\n0\n<ENTER>"};
        QTest::newRow("current-tail") << QStringList{"<F7>",current+"V","K","<F7>","V","L","<F8>",current+"T"+value+"\nK\n2\n<ENTER>"};
    }

    void nestedFieldGuards() {
        QFETCH(QStringList, definitions);
        QTemporaryDir dir;
        const auto path = dir.filePath("nested.pcb");
        const QByteArray sample = "PCB FILE 4\nFA\n300 400 90 9 8 7\nFS\n100 200 80 0 6 8\nREF\nENDPCB\n";
        QVERIFY(pt::test::writeNew(path, sample));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(path));
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        QString row;
        QVERIFY(pt::test::menuDialog(canvas, Qt::Key_S, Qt::Key_K, "boardKeyDialog", [&](QDialog* box) {
            auto* list = box->findChild<QListWidget*>("boardKeyList");
            for (int i = 0; i < definitions.size(); i += 2) addKey(box, definitions[i], definitions[i+1]);
            QCOMPARE(list->count(), definitions.size() / 2);
            if (qstrcmp(QTest::currentDataTag(), "track-alias") == 0) QVERIFY(list->item(0)->text().contains("单字符嵌套宏"));
            row = list->item(list->count()-1)->text();
            QVERIFY(row.startsWith("<F8>"));
            box->accept();
        }));
        QSignalSpy invoked(&window, &pt::MainWindow::commandInvoked);
        const auto revision = window.editSession().revision();
        QString opened;
        QTimer guard;
        connect(&guard, &QTimer::timeout, &window, [&] {
            if (auto* box = qobject_cast<QDialog*>(QApplication::activeModalWidget())) {
                opened = box->objectName();
                if (auto* width = box->findChild<QSpinBox*>("silkStroke")) opened += ':' + QString::number(width->value());
                box->reject();
            }
        });
        guard.start(5);
        for (const auto kind : {pt::PrimitiveKind::Arc, pt::PrimitiveKind::Text}) {
            QVERIFY(canvas->focusPrimitive({kind, 0}) && pt::test::focusCanvas(canvas));
            QVERIFY(window.findChild<QAction*>(kind == pt::PrimitiveKind::Arc ? "edit.arc" : "edit.string")->isEnabled());
            QTest::keyClick(canvas, Qt::Key_F8);
            QTest::qWait(35);
            if (!invoked.isEmpty()) break;
        }
        guard.stop();
        QStringList commands;
        for (const auto& call : invoked) commands.append(call.first().toString());
        const auto diagnostic = row + " / " + commands.join(',') + " / " + opened;
        QVERIFY2(commands.isEmpty() && opened.isEmpty(), qPrintable(diagnostic));
        QVERIFY2(row.contains("仅保留") && row.contains("单字符嵌套宏") && row.contains("核对依赖"), qPrintable(row));
        if (qstrcmp(QTest::currentDataTag(), "track-alias") == 0) {
            QVERIFY(row.contains("E T <ENTER>") && row.contains("“K”"));
        }
        QCOMPARE(window.editSession().revision(), revision);
        QVERIFY(!window.editSession().dirty() && !window.editSession().canUndo());
        QCOMPARE(pt::test::readBytes(path), sample);
    }

    void nestedFieldAllowed() {
        QTemporaryDir dir;
        const auto path = dir.filePath("allowed.pcb");
        QVERIFY(pt::test::writeNew(path, "PCB FILE 4\nFT\n0 0 900 0 12 3\nFA\n300 400 90 9 8 7\nENDPCB\n"));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(path));
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        QVERIFY(pt::test::menuDialog(canvas, Qt::Key_S, Qt::Key_K, "boardKeyDialog", [&](QDialog* box) {
            addKey(box, "<ALT-F2>", "<ESC>\n<ESC>\nE");
            addKey(box, "<ALT-F7>", "T\n<ENTER>");
            addKey(box, "<ALT-F8>", "4\n5");
            addKey(box, "<F7>", "<ALT-F2>\n<ALT-F7>\nW\n<ALT-F8>\n<ENTER>");
            addKey(box, "K", "<F7>");
            addKey(box, "J", "K");
            addKey(box, "<F8>", "J"); // 完整单字别名和显式片段可组合。
            addKey(box, "Z", "<PGUP>");
            addKey(box, "<F2>", "Z\n<PGDN>");
            addKey(box, "<F4>", "<ALT-F2>\nA\n<ENTER>\nW\n<ALT-F8>\n<ENTER>");
            auto* list = box->findChild<QListWidget*>("boardKeyList");
            QCOMPARE(list->count(), 10);
            for (int i : {3, 6, 8, 9}) QVERIFY2(list->item(i)->text().contains("可绑定"), qPrintable(list->item(i)->text()));
            box->accept();
        }));
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track, 0}));
        QVERIFY(pt::test::keyDialog(canvas, Qt::Key_F8, "freeWidthDialog", [](QDialog* box) {
            QCOMPARE(box->findChild<QSpinBox*>("freeWidthValue")->value(), 45);
            box->reject();
        }));
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Arc, 0}));
        QVERIFY(pt::test::keyDialog(canvas, Qt::Key_F4, "silkDialog", [](QDialog* box) {
            QCOMPARE(box->findChild<QSpinBox*>("silkStroke")->value(), 45);
            box->reject();
        }));
        QVERIFY(pt::test::focusCanvas(canvas));
        QSignalSpy invoked(&window, &pt::MainWindow::commandInvoked);
        QTest::keyClick(canvas, Qt::Key_F2);
        QTRY_COMPARE(invoked.size(), 2);
        QCOMPARE(invoked.first().first().toString(), "view.zoom_in");
        QCOMPARE(invoked.last().first().toString(), "view.zoom_out");
        QVERIFY(!window.editSession().dirty());
    }

    void widthKeyGuards() {
        QTemporaryDir dir;
        const auto input = dir.filePath("tracks.pcb"), other = dir.filePath("same.pcb");
        const QByteArray source = "PCB FILE 4\nFT\n0 0 800 0 12 2\nFT\n0 600 800 600 20 5 1\nFP\n100 300 60 60 1 0 0 1\nP\nENDPCB\n";
        QVERIFY(pt::test::writeNew(input, source) && pt::test::writeNew(other, source));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(input));
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        auto* edit = window.findChild<QAction*>("edit.width");
        const auto& session = window.editSession();
        const auto original = session.document();
        const auto revision = session.revision();
        const pt::PrimitiveId id{pt::PrimitiveKind::Track, 0}, next{id.kind, 1};
        const QString field = "<ESC>\n<ESC>\nE\nT\n<ENTER>\nW";
        QVERIFY(bindKeys(window, {{"<F7>", field + "\n4\n5\n<ENTER>"}, {"<F8>", field}, {"<F2>", "<PGUP>"}}));
        QSignalSpy invoked(&window, &pt::MainWindow::commandInvoked);
        bool opened = false;
        QTimer guard;
        connect(&guard, &QTimer::timeout, &window, [&] {
            if (auto* box = qobject_cast<QDialog*>(QApplication::activeModalWidget())) { opened = true; box->reject(); }
        });
        guard.start(5);
        QVERIFY(pt::test::focusCanvas(canvas));
        QTest::keyClick(canvas, Qt::Key_F7);
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Pad, 0}) && !edit->isEnabled());
        QTest::keyClick(canvas, Qt::Key_F7);
        canvas->setLayerVisible(2, false);
        QVERIFY(canvas->focusPrimitive(id) && !edit->isEnabled());
        QTest::keyClick(canvas, Qt::Key_F7);
        canvas->setLayerVisible(2, true);
        QVERIFY(canvas->focusPrimitive(id) && edit->isEnabled());
        QTest::keyClick(canvas, Qt::Key_F7);
        QVERIFY(canvas->focusPrimitive(next) && canvas->focusPrimitive(id));
        QTest::qWait(25);
        QTest::keyClick(canvas, Qt::Key_F8);
        canvas->clearFocus();
        canvas->setFocus();
        QTest::qWait(25);
        QTest::keyClick(canvas, Qt::Key_F7);
        canvas->setMeasurementMode(true);
        QTest::keyClick(canvas, Qt::Key_F7);
        canvas->setMeasurementMode(false);
        canvas->beginBlockSelection();
        QVERIFY(canvas->definingBlock());
        QTest::keyClick(canvas, Qt::Key_F7);
        canvas->clearSelection();
        QTest::qWait(25);
        QVERIFY(invoked.isEmpty() && !opened);
        // 出队通知中的暂时失焦、换选再回选及同名动作重入都必须作废，定位宏同样受保护。
        for (int i = 0; i < 3; ++i) {
            QVERIFY(canvas->focusPrimitive(id) && pt::test::focusCanvas(canvas));
            connect(&window, &pt::MainWindow::commandInvoked, &window, [&](const QString&) {
                if (i == 0) { canvas->clearFocus(); canvas->setFocus(); }
                if (i == 1) { QVERIFY(canvas->focusPrimitive(next) && canvas->focusPrimitive(id)); }
                if (i == 2) edit->trigger();
            }, Qt::SingleShotConnection);
            QTest::keyClick(canvas, i == 1 ? Qt::Key_F8 : Qt::Key_F7);
            QTRY_COMPARE(invoked.size(), 1);
            QCOMPARE(invoked.takeFirst().first().toString(), "edit.width");
            QVERIFY(!opened && canvas->selection() == id);
        }
        guard.stop();
        const auto zoom = canvas->zoom();
        QVERIFY(pt::test::withDialog(window, "freeWidthDialog", [&] {
            QTest::keyClick(canvas, Qt::Key_F7);
            QTest::keyClick(canvas, Qt::Key_F2); // 独占：不能以后一宏覆盖建议。
        }, [&](QDialog* box) {
            QVERIFY(QTest::qWaitForWindowActive(box));
            auto* value = box->findChild<QSpinBox*>("freeWidthValue");
            QTRY_VERIFY_WITH_TIMEOUT(value->hasFocus(), 2000);
            QCOMPARE(value->value(), 45);
            QTest::keyClick(value, Qt::Key_Escape);
        }));
        QCOMPARE(invoked.size(), 1);
        QCOMPARE(invoked.first().first().toString(), "edit.width");
        QVERIFY(canvas->selection() == id);
        QCOMPARE(canvas->zoom(), zoom);
        QSignalSpy loads(&window, &pt::MainWindow::boardLoadFinished);
        for (int i = 0; i < 6; ++i) {
            QVERIFY(canvas->focusPrimitive(id));
            QVERIFY(pt::test::keyDialog(canvas, Qt::Key_F7, "freeWidthDialog", [&](QDialog* box) {
                auto* ok = box->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
                QSignalSpy ended(box, &QDialog::finished);
                connect(box, &QDialog::rejected, box, [ok] { ok->click(); });
                if (i == 0) { QVERIFY(canvas->focusPrimitive(next) && canvas->focusPrimitive(id)); }
                if (i == 1) { canvas->setLayerVisible(2, false); canvas->setLayerVisible(2, true); }
                if (i == 2) { QVERIFY(saveMatches(window, dir.filePath("saved.pcb"), source)); }
                if (i == 3) {
                    QDialog nested(box);
                    nested.open();
                    QVERIFY(QApplication::activeModalWidget() == &nested);
                    ok->click();
                    nested.reject();
                }
                if (i == 4) { window.requestOpenFile(dir.filePath("missing.pcb")); QVERIFY(loads.isEmpty()); }
                if (i == 5) { QVERIFY(window.inspectFile(other) && canvas->focusPrimitive(id)); }
                QVERIFY(!box->isVisible());
                ok->click();
                QCOMPARE(ended.size(), 1);
                QCOMPARE(ended.first().first().toInt(), int(QDialog::Rejected));
            }));
            if (i == 4) { QTRY_COMPARE(loads.size(), 1); QVERIFY(!loads.first().first().toBool()); }
            if (i < 5) { QCOMPARE(session.document(), original); QCOMPARE(session.revision(), revision); }
            QVERIFY(!session.dirty() && !session.canUndo() && !session.canRedo());
        }
        QVERIFY(session.document() != original && session.document()->filePath == other);
        QCOMPARE(session.document()->sourceBytes, source);
        QCOMPARE(pt::test::readBytes(input), source);
    }

    void widthKeyClearance_data() {
        QTest::addColumn<QByteArray>("obstacle");
        QTest::addColumn<int>("layer");
        QTest::addColumn<QString>("reason");
        QTest::newRow("track") << QByteArray("FT\n100 114 900 114 12 6\n") << 6 << QString("其它走线");
        QTest::newRow("pad") << QByteArray("FP\n500 128 40 40 2 0 0 1\nA\n") << 1 << QString("焊盘");
        QTest::newRow("border") << QByteArray("FT\n0 0 1000 0 8 11\nFT\n1000 0 1000 800 8 11\n"
                                               "FT\n1000 800 0 800 8 11\nFT\n0 800 0 0 8 11\n") << 11 << QString("板边");
    }

    void widthKeyClearance() {
        QFETCH(QByteArray, obstacle);
        QFETCH(int, layer);
        QFETCH(QString, reason);
        QTemporaryDir dir;
        const auto path = dir.filePath("clearance.pcb");
        const auto sample = "PCB FILE 4\nFT\n100 54 900 54 012 04 00\n" + obstacle + "ENDPCB\n";
        QVERIFY(pt::test::writeNew(path, sample));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(path));
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        const auto& s = window.editSession();
        const auto rev = s.revision();
        const pt::PrimitiveId id{pt::PrimitiveKind::Track, 0};
        QVERIFY(bindKeys(window, {{"<F7>", "<ESC>\n<ESC>\nE\nT\n<ENTER>\nW\n9\n0\n<ENTER>"}}));
        canvas->setLayerVisible(layer, false);
        for (bool apply : {true, false}) {
            QVERIFY(canvas->focusPrimitive(id));
            QVERIFY(pt::test::keyDialog(canvas, Qt::Key_F7, "freeWidthDialog", [&](QDialog* box) {
                auto* spin = box->findChild<QSpinBox*>("freeWidthValue");
                auto* ok = box->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
                auto* notice = box->findChild<QLabel*>("freeWidthNotice");
                QCOMPARE(spin->value(), 90);
                ok->click();
                QVERIFY2(box->isVisible() && notice->text().contains(reason) && notice->text().contains("10 mil"), qPrintable(notice->text()));
                spin->setValue(12);
                ok->click();
                QVERIFY(box->isVisible() && notice->text().contains("不同"));
                QVERIFY(!s.dirty() && !s.canUndo() && s.canRedo() == !apply);
                QCOMPARE(s.revision(), apply ? rev : rev + 2);
                spin->setValue(88);
                if (apply) ok->click();
                else QTest::keyClick(spin, Qt::Key_Enter, Qt::KeypadModifier);
            }));
            if (apply) {
                QCOMPARE(s.document()->tracks.first().width, 88);
                window.findChild<QAction*>("edit.undo")->trigger();
            }
            QVERIFY(!s.dirty() && s.canRedo());
        }
        window.findChild<QAction*>("edit.redo")->trigger();
        QVERIFY(saveMatches(window, dir.filePath("redo.pcb"), QByteArray(sample).replace("012 04 00", "88 04 00")));
        QCOMPARE(pt::test::readBytes(path), sample);
    }

    void widthKeyProtections() {
        QTemporaryDir dir;
        pt::MainWindow window;
        expose(window);
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        auto* edit = window.findChild<QAction*>("edit.width");
        const auto& s = window.editSession();
        const pt::PrimitiveId id{pt::PrimitiveKind::Track, 0};
        QVERIFY(bindKeys(window, {{"<F7>", "<ESC>\n<ESC>\nE\nT\n<ENTER>\nW\n1\n<ENTER>"}}));
        int n = 0;
        const auto load = [&](const QByteArray& body) {
            const auto path = dir.filePath(QString::number(++n) + ".pcb");
            QVERIFY(pt::test::writeNew(path, "PCB FILE 4\n" + body + "ENDPCB\n"));
            QVERIFY(window.inspectFile(path));
            QVERIFY(canvas->focusPrimitive(id));
        };
        const QByteArray track = "FT\n100 50 900 50 12 5\n";
        for (const auto& body : QList<QByteArray>{"FT\n100 50 900 50 12 7\n", "FT\n100 50 900 50 12 3 42\n",
                 "FT\n100 50 100 50 12 2\n", "FT\n100 50 900 50 201 6\n", track.repeated(513),
                 track + "NETDEF\nGND\n(\nU1-1\n)\n", "COMP\nU1\nDIP\nA\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 1 2 2\nCT\n0 0 10 0 12 1\nENDCOMP\n"}) {
            load(body);
            QVERIFY(!edit->isEnabled() && pt::test::focusCanvas(canvas));
            QSignalSpy invoked(&window, &pt::MainWindow::commandInvoked);
            QTest::keyClick(canvas, Qt::Key_F7);
            QTest::qWait(15);
            QVERIFY(invoked.isEmpty() && !s.dirty());
        }
        for (const auto& obstacle : QList<QByteArray>{"FT\n100 71 900 71 12 1\n", "FV\n500 900 60 20\n",
                                                     "FF\n100 800 200 900 7\n", "FT\n0 0 1000 0 8 11\n"}) {
            load(track + obstacle);
            const auto rev = s.revision();
            QVERIFY(pt::test::keyDialog(canvas, Qt::Key_F7, "freeWidthDialog", [&](QDialog* box) {
                QCOMPARE(box->findChild<QSpinBox*>("freeWidthValue")->value(), 1);
                box->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
                QVERIFY(box->isVisible() && box->findChild<QLabel*>("freeWidthNotice")->text().startsWith("原板"));
                box->reject();
            }));
            QCOMPARE(s.revision(), rev);
            QVERIFY(!s.dirty() && !s.canUndo());
        }
    }

    void landKeyRecording() {
        pt::MainWindow window;
        expose(window);
        QVERIFY(pt::test::withDialog(window, "boardKeyDialog", [&] { window.findChild<QAction*>("setup.keys")->trigger(); }, [&](QDialog* box) {
            QVERIFY(pt::test::withDialog(*box, "keyEditor", [&] { box->findChild<QPushButton*>("boardKeyNew")->click(); }, [&](QDialog* editor) {
                auto* body = editor->findChild<QPlainTextEdit*>("legacyInput");
                editor->findChild<QPushButton*>("recordLegacy")->click();
                QVERIFY(body && body->isReadOnly());
                const auto keypad = [&](int key, const QString& text) {
                    QKeyEvent press(QEvent::KeyPress, key, Qt::KeypadModifier, text);
                    QApplication::sendEvent(body, &press);
                    QVERIFY(press.isAccepted());
                };
                // 不依赖平台是否给小键盘填 text；主键区及小键盘混录。
                QTest::keyClicks(body, "ev");
                keypad(Qt::Key_Enter, "\r");
                QTest::keyClicks(body, "h9");
                keypad(Qt::Key_1, {});
                keypad(Qt::Key_Return, {});
                QCOMPARE(body->toPlainText(), "e\nv\n<ENTER>\nh\n9\n1\n<ENTER>");
                for (auto modifier : {Qt::ControlModifier, Qt::AltModifier, Qt::MetaModifier}) {
                    QKeyEvent shortcut(QEvent::ShortcutOverride, Qt::Key_1, modifier | Qt::KeypadModifier, "1");
                    QApplication::sendEvent(body, &shortcut);
                    QVERIFY(!shortcut.isAccepted());
                }
                for (int k = 0; k <= 9; ++k) keypad(Qt::Key_0 + k, QString::number(k));
                // 与实际窗口快捷键共存；录制区不得把 Ctrl+小键盘 1 当作普通 1。
                auto* shortcut = new QAction(editor);
                shortcut->setShortcut(QKeySequence(QKeyCombination(Qt::ControlModifier | Qt::KeypadModifier, Qt::Key_1)));
                editor->addAction(shortcut);
                QSignalSpy activated(shortcut, &QAction::triggered);
                QTest::keyClick(body, Qt::Key_1, Qt::ControlModifier | Qt::KeypadModifier);
                QCOMPARE(activated.size(), 1);
                QTest::keyClick(body, Qt::Key_End, Qt::ControlModifier);
                QVERIFY(!body->isReadOnly());
                QCOMPARE(body->toPlainText(), "e\nv\n<ENTER>\nh\n9\n1\n<ENTER>\n0\n1\n2\n3\n4\n5\n6\n7\n8\n9");
                editor->reject();
            }));
            box->reject();
        }));
    }

    void landKeyConflicts() {
        QTemporaryDir dir;
        const auto input = dir.filePath("conflict.pcb");
        QVERIFY(pt::test::writeNew(input, "PCB FILE 4\nFP\n0 0 80 60 2 0 0 1\nA\nENDPCB\n"));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(input));
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        const QString pad = "<ESC>\n<ESC>\ne\np\n<ENTER>\n";
        QVERIFY(pt::test::withDialog(window, "boardKeyDialog", [&] { window.findChild<QAction*>("setup.keys")->trigger(); }, [&](QDialog* box) {
            addKey(box, "<F2>", pad + "X\n4\n0\n1\n<ENTER>");
            addKey(box, "<F4>", pad + "h\n3\n0\n<ENTER>");
            addKey(box, "<SHIFT-F2>", pad + "H");
            addKey(box, "<SHIFT-F4>", "<F2>");
            addKey(box, "<ALT-F2>", pad + "Y\n4\n0\n<ENTER>");
            auto* list = box->findChild<QListWidget*>("boardKeyList");
            QCOMPARE(list->count(), 5);
            QVERIFY(list->item(0)->text().contains("仅保留"));
            QVERIFY(list->item(1)->text().contains("焊盘名称或钻孔"));
            QVERIFY(list->item(4)->text().contains("可绑定"));
            addKey(box, "4", "3");
            addKey(box, "H", "X");
            for (int i = 0; i < 5; ++i) {
                const auto text = list->item(i)->text();
                QVERIFY2(text.contains("仅保留") && text.contains("单字符嵌套宏"), qPrintable(text));
            }
            // 显式功能键参数、整条转调和其它正常嵌套仍允许。
            addKey(box, "<ALT-F7>", "9\n5");
            addKey(box, "<F7>", pad + "X\n<ALT-F7>\n<ENTER>");
            addKey(box, "<F8>", "<F7>");
            addKey(box, "Z", "<PGUP>");
            addKey(box, "<SHIFT-F7>", "Z\n<PGDN>");
            QCOMPARE(list->count(), 12);
            for (int i : {8, 9, 11}) QVERIFY(list->item(i)->text().contains("可绑定"));
            addKey(box, "<ALT-F8>", "4");
            addKey(box, "<SHIFT-F8>", pad + "X\n<ALT-F8>\n0\n1\n<ENTER>");
            addKey(box, "J", "<F7>");
            addKey(box, "<SHIFT-F10>", "J");
            QCOMPARE(list->count(), 16);
            QVERIFY(list->item(13)->text().contains("单字符嵌套宏"));
            QVERIFY(list->item(15)->text().contains("可绑定"));
            box->accept();
        }));
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Pad, 0}) && pt::test::focusCanvas(canvas));
        QSignalSpy invoked(&window, &pt::MainWindow::commandInvoked);
        bool opened = false;
        QTimer guard;
        connect(&guard, &QTimer::timeout, &window, [&] {
            if (auto* box = qobject_cast<QDialog*>(QApplication::activeModalWidget())) { opened = true; box->reject(); }
        });
        guard.start(5);
        for (auto key : {Qt::Key_F2, Qt::Key_F4}) {
            QTest::keyClick(canvas, key);
            QTest::keyClick(canvas, key, Qt::ShiftModifier);
        }
        QTest::keyClick(canvas, Qt::Key_F2, Qt::AltModifier);
        QTest::keyClick(canvas, Qt::Key_F8, Qt::ShiftModifier);
        QTest::qWait(30);
        guard.stop();
        QVERIFY(!opened && invoked.isEmpty());
        QVERIFY(pt::test::keyDialog(canvas, Qt::Key_F8, "freePadDialog", [](QDialog* box) {
            QCOMPARE(box->findChild<QSpinBox*>("freePadWidth")->value(), 95);
            box->reject();
        }));
        QCOMPARE(invoked.size(), 1);
        QVERIFY(!window.editSession().dirty());
    }

    void landKeyCheckpoint_data() {
        QTest::addColumn<bool>("via");
        QTest::newRow("pad") << false;
        QTest::newRow("via") << true;
    }

    void landKeyCheckpoint() {
        QFETCH(bool, via);
        QTemporaryDir dir;
        const auto input = dir.filePath("large.pcb"), next = dir.filePath("same.pcb");
        const QByteArray source = via ? "PCB FILE 4\nFV\n0 0 0900 0450\nENDPCB\n"
            : "PCB FILE 4\nFP\n0 0 0900 0450 2 030 1 13\nA\nENDPCB\n";
        QVERIFY(pt::test::writeNew(input, source) && pt::test::writeNew(next, source));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(input));
        const auto& s = window.editSession();
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        const auto name = via ? "freeViaDialog" : "freePadDialog";
        const pt::PrimitiveId id{via ? pt::PrimitiveKind::Via : pt::PrimitiveKind::Pad, 0};
        const QString prefix = via ? "<ESC>\n<ESC>\nE\nV\n<ENTER>\n" : "<ESC>\n<ESC>\nE\nP\n<ENTER>\n";
        const auto field = prefix + (via ? "S" : "X");
        QVERIFY(bindKeys(window, {{"<F2>", field}, {"<F4>", prefix + (via ? "H" : "Y")},
                                  {"<F7>", field + "\n3\n0\n<ENTER>"}}));
        QVERIFY(canvas->focusPrimitive(id));
        for (auto key : {Qt::Key_F2, Qt::Key_F4}) {
            QVERIFY(pt::test::keyDialog(canvas, key, name, [&](QDialog* box) {
                auto* width = box->findChild<QSpinBox*>("freePadWidth");
                auto* second = box->findChild<QSpinBox*>("freePadHeight");
                QCOMPARE(width->value(), 900);
                QCOMPARE(second->value(), 450);
                QVERIFY(box->focusWidget() == (key == Qt::Key_F2 ? width : second));
                if (key == Qt::Key_F2) QTest::keyClick(width, Qt::Key_Return);
                else {
                    second->setValue(470);
                    box->findChild<QPushButton*>("freePadApply")->click();
                }
            }));
        }
        QVERIFY(s.dirty() && s.canUndo());
        window.findChild<QAction*>("edit.undo")->trigger();
        QVERIFY(!s.dirty() && s.canRedo() && canvas->focusPrimitive(id));
        const auto revision = s.revision();
        const auto doc = s.document();
        QVERIFY(pt::test::keyDialog(canvas, Qt::Key_F7, name, [&](QDialog* box) {
            auto* apply = box->findChild<QPushButton*>("freePadApply");
            apply->click(); // 原孔径不变，建议尺寸不足，不能清掉重做分支。
            QVERIFY(box->isVisible() && box->findChild<QLabel*>("freePadNotice")->text().contains("5 mil"));
            QVERIFY(s.canRedo() && !s.dirty());
            box->findChild<QSpinBox*>("freePadWidth")->setValue(850);
            QSignalSpy finished(box, &QDialog::finished);
            connect(box, &QDialog::rejected, box, [apply] { apply->click(); });
            QVERIFY(saveMatches(window, dir.filePath("checkpoint.pcb"), source));
            QCOMPARE(finished.size(), 1);
            QCOMPARE(finished.first().first().toInt(), int(QDialog::Rejected));
        }));
        QCOMPARE(s.document(), doc);
        QCOMPARE(s.revision(), revision);
        QVERIFY(!s.dirty() && s.canRedo());
        window.findChild<QAction*>("edit.redo")->trigger();
        auto expected = source;
        expected.replace("0450", "470");
        QVERIFY(saveMatches(window, dir.filePath("redo.pcb"), expected));
        QVERIFY(canvas->focusPrimitive(id));
        QVERIFY(pt::test::keyDialog(canvas, Qt::Key_F2, name, [&](QDialog* box) {
            box->findChild<QSpinBox*>("freePadWidth")->setValue(880);
            QSignalSpy finished(box, &QDialog::finished);
            QVERIFY(window.inspectFile(next));
            QVERIFY(canvas->focusPrimitive(id));
            box->findChild<QPushButton*>("freePadApply")->click();
            QCOMPARE(finished.size(), 1);
            QCOMPARE(finished.first().first().toInt(), int(QDialog::Rejected));
        }));
        QVERIFY(!s.canUndo() && !s.canRedo() && !s.dirty());
        QVERIFY(s.document() != doc && s.document()->filePath == next);
        QCOMPARE(s.document()->sourceBytes, source);
        QCOMPARE(pt::test::readBytes(input), source);
    }

    void landKeyGuards_data() {
        QTest::addColumn<bool>("via");
        QTest::newRow("pad") << false;
        QTest::newRow("via") << true;
    }

    void landKeyGuards() {
        QFETCH(bool, via);
        QTemporaryDir dir;
        const auto input = dir.filePath("land.pcb");
        const QByteArray sample = via ? "PCB FILE 4\nFV\n0 0 80 30\nFV\n100 0 80 30\nENDPCB\n"
            : "PCB FILE 4\nFP\n0 0 80 80 1 30 0 13\nA\nFP\n100 0 80 80 2 0 0 6\nB\nENDPCB\n";
        QVERIFY(pt::test::writeNew(input, sample));
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(input));
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        const auto& s = window.editSession();
        const auto original = s.document();
        const auto revision = s.revision();
        const pt::PrimitiveId id{via ? pt::PrimitiveKind::Via : pt::PrimitiveKind::Pad, 0}, other{id.kind, 1};
        const QString pad = "<ESC>\n<ESC>\nE\nP\n<ENTER>\n", hole = "<ESC>\n<ESC>\nE\nV\n<ENTER>\n";
        const auto field = via ? hole + "S" : pad + "X";
        const auto key = field + "\n1\n0\n2\n<ENTER>";
        QVERIFY(pt::test::withDialog(window, "boardKeyDialog", [&] { window.findChild<QAction*>("setup.keys")->trigger(); }, [&](QDialog* box) {
            addKey(box, "<F7>", key);
            addKey(box, "<F8>", via ? pad + "Y" : hole + "H");
            addKey(box, "<F2>", pad + "D\nB\n<ENTER>");
            addKey(box, "<F4>", pad + "H\n2\n0\n<ENTER>");
            addKey(box, "<SHIFT-F2>", pad + "D");
            addKey(box, "<SHIFT-F4>", pad + "H");
            addKey(box, "<SHIFT-F7>", "<PGUP>\n" + key);
            addKey(box, "<SHIFT-F8>", key + "\n<ENTER>");
            addKey(box, "<ALT-F2>", field + "\n4\n0\n1\n<ENTER>");
            auto* list = box->findChild<QListWidget*>("boardKeyList");
            QCOMPARE(list->count(), 9);
            for (int i = 0; i < 9; ++i) QVERIFY(list->item(i)->text().contains(i < 2 ? "可绑定" : "仅保留"));
            box->accept();
        }));
        QSignalSpy invoked(&window, &pt::MainWindow::commandInvoked);
        bool opened = false;
        QTimer guard;
        connect(&guard, &QTimer::timeout, &window, [&] {
            if (auto* box = qobject_cast<QDialog*>(QApplication::activeModalWidget())) { opened = true; box->reject(); }
        });
        guard.start(5);
        const auto zoom = canvas->zoom();
        QVERIFY(pt::test::focusCanvas(canvas));
        QTest::keyClick(canvas, Qt::Key_F7); // 未选中
        QVERIFY(canvas->focusPrimitive(id));
        QTest::keyClick(canvas, Qt::Key_F8); // 类型不符
        for (auto k : {Qt::Key_F2, Qt::Key_F4}) QTest::keyClick(canvas, k);
        for (auto k : {Qt::Key_F2, Qt::Key_F4, Qt::Key_F7, Qt::Key_F8}) QTest::keyClick(canvas, k, Qt::ShiftModifier);
        QTest::keyClick(canvas, Qt::Key_F2, Qt::AltModifier);
        QTest::qWait(25);
        QTest::keyClick(canvas, Qt::Key_F7);
        QVERIFY(canvas->focusPrimitive(other));
        QVERIFY(canvas->focusPrimitive(id));
        QTest::qWait(25);
        QTest::keyClick(canvas, Qt::Key_F7);
        canvas->setLayerVisible(13, false);
        canvas->setLayerVisible(13, true);
        QVERIFY(canvas->focusPrimitive(id));
        QTest::qWait(25);
        QVERIFY(!opened && invoked.isEmpty());
        QTest::keyClick(canvas, Qt::Key_F7);
        QTest::keyClick(canvas, Qt::Key_Escape);
        QTest::qWait(25);
        // 只执行内置 Esc 命令，不吞按键，也不再调度排队的属性框。
        QVERIFY(!opened && !canvas->selection());
        QCOMPARE(invoked.count(), 1);
        QCOMPARE(invoked.takeFirst().first().toString(), "selection.clear");
        QCOMPARE(canvas->zoom(), zoom);
        // 动作已经出队，通知槽内切走再切回；不能凭最终焦点或选择相同继续打开。
        for (bool focus : {true, false}) {
            QVERIFY(canvas->focusPrimitive(id) && pt::test::focusCanvas(canvas));
            const auto hook = connect(&window, &pt::MainWindow::commandInvoked, &window, [&](const QString&) {
                if (focus) { canvas->clearFocus(); canvas->setFocus(); }
                else { QVERIFY(canvas->focusPrimitive(other)); QVERIFY(canvas->focusPrimitive(id)); }
            });
            QTest::keyClick(canvas, Qt::Key_F7);
            QTRY_COMPARE(invoked.count(), 1);
            disconnect(hook);
            invoked.clear();
            QVERIFY(!opened && canvas->hasFocus() && canvas->selection() == id);
        }
        const auto edit = window.findChild<QAction*>(via ? "edit.via" : "edit.pad");
        QVERIFY(edit && edit->isEnabled());
        connect(&window, &pt::MainWindow::commandInvoked, &window, [&](const QString&) {
            edit->trigger(); // 通知槽重入同一菜单，不能打开第二个无参数窗口。
        }, Qt::SingleShotConnection);
        QTest::keyClick(canvas, Qt::Key_F7);
        QTRY_COMPARE(invoked.count(), 1);
        QVERIFY(!opened);
        guard.stop();
        const auto name = via ? "freeViaDialog" : "freePadDialog";
        QVERIFY(pt::test::keyDialog(canvas, Qt::Key_F7, name, [&](QDialog* box) {
            auto* width = box->findChild<QSpinBox*>("freePadWidth");
            auto* height = box->findChild<QSpinBox*>("freePadHeight");
            auto* apply = box->findChild<QPushButton*>("freePadApply");
            auto* notice = box->findChild<QLabel*>("freePadNotice");
            QCOMPARE(width->value(), 102);
            QCOMPARE(height->value(), via ? 30 : 102);
            apply->click(); // 目标外框间距 9 mil，另一面同样拒绝。
            QVERIFY(box->isVisible() && notice->text().contains("10 mil"));
            width->setValue(39);
            apply->click();
            QVERIFY(box->isVisible() && notice->text().contains("5 mil"));
            width->setValue(80);
            apply->click();
            QVERIFY(box->isVisible() && notice->text().contains("没有变化"));
            width->setValue(100);
            QSignalSpy finished(box, &QDialog::finished);
            canvas->setLayerVisible(13, false);
            canvas->setLayerVisible(13, true);
            QVERIFY(canvas->focusPrimitive(id));
            apply->click();
            QCOMPARE(finished.size(), 1);
            QCOMPARE(finished.first().first().toInt(), int(QDialog::Rejected));
        }));
        QVERIFY(pt::test::keyDialog(canvas, Qt::Key_F7, name, [&](QDialog* box) {
            box->findChild<QSpinBox*>("freePadWidth")->setValue(100);
            QSignalSpy finished(box, &QDialog::finished);
            QDialog nested(box);
            nested.open();
            QVERIFY(QApplication::activeModalWidget() == &nested);
            box->findChild<QPushButton*>("freePadApply")->click();
            nested.reject();
            QCOMPARE(finished.size(), 1);
            QCOMPARE(finished.first().first().toInt(), int(QDialog::Rejected));
        }));
        QSignalSpy loads(&window, &pt::MainWindow::boardLoadFinished);
        QVERIFY(pt::test::keyDialog(canvas, Qt::Key_F7, name, [&](QDialog* box) {
            box->findChild<QSpinBox*>("freePadWidth")->setValue(100);
            QSignalSpy finished(box, &QDialog::finished);
            window.requestOpenFile(dir.filePath("missing.pcb"));
            QVERIFY(!box->isVisible() && loads.isEmpty());
            QCOMPARE(finished.size(), 1);
            QCOMPARE(finished.first().first().toInt(), int(QDialog::Rejected));
        }));
        QTRY_COMPARE(loads.size(), 1);
        QVERIFY(!loads.first().first().toBool());
        QCOMPARE(s.document(), original);
        QCOMPARE(s.revision(), revision);
        QVERIFY(!s.dirty() && !s.canUndo() && !s.canRedo());
        QCOMPARE(pt::test::readBytes(input), sample);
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

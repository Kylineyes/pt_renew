#include "application/CommandCatalog.h"
#include "application/ComponentTableModel.h"
#include "domain/Measurement.h"
#include "geometry/BoardGeometry.h"
#include "ui/BoardCanvas.h"
#include "ui/ComponentBrowser.h"
#include "ui/ComponentPreviewDialog.h"
#include "io/LegacyPcbReader.h"
#include "io/LegacyNetlistReader.h"
#include "ui/MainWindow.h"
#include "ui/NetlistBrowser.h"
#include <QAccessible>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QFile>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QScopeGuard>
#include <QSignalBlocker>
#include <QSignalSpy>
#include <QTableView>
#include <QTemporaryDir>
#include <QThreadPool>
#include <QTimer>
#include <QtTest/QTest>

class NavigationTests final : public QObject {
    Q_OBJECT
private:
    static std::shared_ptr<pt::BoardDocument> board() {
        auto result=std::make_shared<pt::BoardDocument>();
        result->components.append({QStringLiteral("U1"),QStringLiteral("DIP8"),QStringLiteral("控制器"),{100,100},2});
        result->components.append({QStringLiteral("R7"),QStringLiteral("AXIAL0.4"),QStringLiteral("4k7"),{900,400},2});
        result->pads.append({{100,100},60,60,1,20,1,13,QStringLiteral("1"),{9,0}});
        result->pads.append({{900,400},60,60,1,20,1,13,QStringLiteral("1"),{20,1}});
        return result;
    }
    static QByteArray fileBytes() {
        return "PCB FILE 4\nCOMP\nR7\nAXIAL\n4k7\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2\n"
               "CP\n0 0 60 60 1 20 1 13\n1\nENDCOMP\nFT\n0 0 300 400 10 1\nENDPCB\n";
    }
    static auto previewBoardWithTrack() {
        return pt::LegacyPcbReader::parse(
            "PCB FILE 4\nCOMP\nU2\nDIP\nV\n0 0 10 0 1 7\n10 5 10 0 1 7\n0 0 2 2 2\nCP\n0 0 60 20 2 0 1 1\n1\nENDCOMP\n"
            "COMP\nU1\nDIP\nV\n200 0 10 0 1 7\n210 5 10 0 1 7\n200 0 2 2 2\nCP\n200 0 60 20 2 0 1 1\n1\nENDCOMP\n"
            "FT\n500 0 600 0 10 1\nENDPCB\n");
    }
    static void expose(pt::MainWindow& window) {
        window.show(); window.activateWindow();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(QTest::qWaitForWindowActive(&window));
    }
    static void click(pt::BoardCanvas* canvas,const QPointF& p) {
        QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,canvas->boardToScreen(p).toPoint());
    }
private slots:
    void emptyHelpFits_data() {
        QTest::addColumn<int>("width");
        QTest::addColumn<int>("height");
        QTest::addColumn<int>("pixels");
        for (int width : {360,402,742}) {
            for (int pixels : {13,16,20}) QTest::addRow("%d-%d",width,pixels) << width << 420 << pixels;
        }
        QTest::newRow("minimum") << 360 << 280 << 20;
        QTest::newRow("large-font") << 360 << 280 << 32;
    }
    void emptyHelpFits() {
        QFETCH(int,width);
        QFETCH(int,height);
        QFETCH(int,pixels);
        pt::BoardCanvas canvas;
        canvas.resize(width,height);
        canvas.setGridVisible(false);
        auto font=canvas.font();font.setPixelSize(pixels);canvas.setFont(font);
        canvas.show();
        QVERIFY(QTest::qWaitForWindowExposed(&canvas));
        // 和同一字体、同一宽度下不裁剪的完整帮助比较，不能只验证文本字符串。
        const auto help = (pt::trackPlacementUserEntryAvailable()
            ? QStringLiteral("Ctrl+N 新建空白板图，F3 放置走线，可选网格吸附。\n") : QString())
            + QStringLiteral("自由走线移动、删除与撤销重做；另存为新 PCB，保留原件\n"
                                       "Ctrl+O 板图；网络菜单载入 NET，再运行几何分析。不是完整 DRC 或制造验收。\n"
                                       "画布内按 F/P/N 等唤出菜单；滚轮缩放，中键拖动，Esc 返回工作区。");
        const auto empty=canvas.grab();
        QPixmap reference(empty.size());
        reference.setDevicePixelRatio(empty.devicePixelRatio());
        reference.fill(QColor(26,30,35));
        QPainter painter(&reference);
        painter.setFont(canvas.font());
        painter.setPen(QColor(214,220,229));
        auto box=canvas.rect().adjusted(32,30,-32,-30);
        auto fits=[&] {return box.contains(painter.boundingRect(box,Qt::TextWordWrap,help));};
        if (height==280 && !fits()) {
            box=canvas.rect().adjusted(16,14,-16,-14);
            // 独立逐号测量，核对小画布没有不必要地缩小字体。
            for (int size=pixels-1;size>0 && !fits();--size) {
                font.setPixelSize(size);
                painter.setFont(font);
            }
        }
        QVERIFY(fits());
        QCOMPARE(canvas.font().pixelSize(),pixels);
        painter.drawText(box,Qt::TextWordWrap | Qt::TextDontClip,help);
        painter.end();
        const auto expected=reference.toImage(),actual=empty.toImage();
        int ink=0,missing=0;
        for (int y=0;y<expected.height();++y) {
            for (int x=0;x<expected.width();++x) {
                if (qGray(expected.pixel(x,y))<170) continue;
                ++ink;
                if (qGray(actual.pixel(x,y))<140) ++missing;
            }
        }
        QVERIFY(ink>0);
        QCOMPARE(missing,0);
        auto doc=board();
        canvas.setDocument(doc);
        const auto point=canvas.boardToScreen({100,100}).toPoint();
        canvas.setDocument(board());
        QCOMPARE(canvas.boardToScreen({100,100}).toPoint(),point);
        QTest::mouseClick(&canvas,Qt::LeftButton,Qt::NoModifier,point);
        QVERIFY(canvas.selection() && canvas.selection()->kind==pt::PrimitiveKind::Pad && canvas.selection()->index==0);
        canvas.setDocument(nullptr);
        QVERIFY(canvas.accessibleDescription().isEmpty());
        QCOMPARE(canvas.grab().toImage(),actual);
    }
    void documentNoticeFits_data() {
        QTest::addColumn<bool>("library");
        QTest::addColumn<int>("width");
        for (bool library : {false,true}) {
            for (int width : {360,402,742}) QTest::addRow("%s-%d",library?"lib":"pcb",width) << library << width;
        }
    }
    void documentNoticeFits() {
        QFETCH(bool,library);
        QFETCH(int,width);
        pt::BoardCanvas canvas;
        canvas.resize(width,420);
        auto doc=board();
        if (library) doc->sourceContext=QStringLiteral("LIB 封装 TEST");
        canvas.setDocument(doc);
        canvas.show();
        QVERIFY(QTest::qWaitForWindowExposed(&canvas));
        const auto size=canvas.size();
        const auto point=canvas.boardToScreen({100,100}).toPoint();
        const auto expected=library
            ? QStringLiteral("LIB 只读预览 · 2 个图元 · 未放置到板图，不支持编辑或保存")
            : QStringLiteral("当前工作副本 · 2 个图元 · 可另存为新 PCB · 轮廓近似，不可用于生产输出");
        for (int pixels : {13,16}) {
            auto font=canvas.font();font.setPixelSize(pixels);canvas.setFont(font);
            const auto notice=canvas.documentNotice();
            auto* node=QAccessible::queryAccessibleInterface(&canvas);
            QVERIFY(node && node->isValid());
            QCOMPARE(node->text(QAccessible::Name),QStringLiteral("板图工作区"));
            QCOMPARE(node->role(),QAccessible::Client);
            QCOMPARE(node->text(QAccessible::Description),expected);
            QCOMPARE(QString(notice).replace(QLatin1Char('\n'),QStringLiteral(" · ")),expected);
            const int available=width-32;
            const auto fm=canvas.fontMetrics();
            QCOMPARE(notice.contains(QLatin1Char('\n')),fm.horizontalAdvance(expected)>available);
            const auto bounds=fm.boundingRect(QRect(0,0,available,canvas.height()),Qt::TextWordWrap,notice);
            QVERIFY(bounds.width()<=available && bounds.height()+6<canvas.height());
            QVERIFY(!canvas.grab().isNull());
            QCOMPARE(canvas.size(),size);
            QCOMPARE(canvas.boardToScreen({100,100}).toPoint(),point);
        }
        QTest::mouseClick(&canvas,Qt::LeftButton,Qt::NoModifier,point);
        QVERIFY(canvas.selection() && canvas.selection()->kind==pt::PrimitiveKind::Pad && canvas.selection()->index==0);
        canvas.setDocument(nullptr);
        QVERIFY(canvas.documentNotice().isEmpty());
        QVERIFY(canvas.accessibleDescription().isEmpty());
    }
    void accessibleNoticeFollowsDocument() {
        pt::BoardCanvas canvas;
        auto* node=QAccessible::queryAccessibleInterface(&canvas);
        QVERIFY(node && node->isValid());
        auto description=[&]{return node->text(QAccessible::Description);};
        QVERIFY(description().isEmpty());
        canvas.setDocument(board());
        auto edited=board();
        edited->pads.removeLast();
        canvas.setDocument(edited,true);
        QCOMPARE(description(),QStringLiteral("当前工作副本 · 1 个图元 · 可另存为新 PCB · 轮廓近似，不可用于生产输出"));
        auto preview=board();
        preview->sourceContext=QStringLiteral("LIB 封装 TEST");
        connect(&canvas,&pt::BoardCanvas::selectionChanged,&canvas,[&]{
            if (canvas.document()!=preview.get()) return;
            QCOMPARE(description(),QStringLiteral("LIB 只读预览 · 2 个图元 · 未放置到板图，不支持编辑或保存"));
            canvas.setDocument(nullptr);
        });
        canvas.setDocument(preview);
        QVERIFY(!canvas.document());
        QVERIFY(description().isEmpty());
        canvas.setDocument(board());
        QCOMPARE(description(),QStringLiteral("当前工作副本 · 2 个图元 · 可另存为新 PCB · 轮廓近似，不可用于生产输出"));
    }
    void componentModelAndSourceIndexes() {
        pt::ComponentTableModel model; QCOMPARE(model.rowCount(),0);
        model.setDocument(board()); QCOMPARE(model.rowCount(),2); QCOMPARE(model.columnCount(),3);
        QCOMPARE(model.data(model.index(1,0)).toString(),QStringLiteral("R7"));
        QCOMPARE(model.data(model.index(1,1)).toString(),QStringLiteral("AXIAL0.4"));
        QVERIFY(!model.data(model.index(10,0)).isValid());
        QCOMPARE(model.rowCount(model.index(0,0)),0);
        model.setDocument(nullptr); QCOMPARE(model.rowCount(),0);
    }
    void browserFiltersLiteralTextAndActivatesSourceRow() {
        pt::ComponentBrowser browser; browser.setDocument(board()); browser.show();
        QVERIFY(QTest::qWaitForWindowExposed(&browser));
        auto* search=browser.findChild<QLineEdit*>(QStringLiteral("componentSearch"));
        auto* table=browser.findChild<QTableView*>(QStringLiteral("componentTable"));
        auto* go=browser.findChild<QPushButton*>(QStringLiteral("componentGo"));
        QSignalSpy spy(&browser,&pt::ComponentBrowser::componentActivated);
        search->setText(QStringLiteral("axial0.4")); QCOMPARE(table->model()->rowCount(),1);
        QTest::keyClick(search,Qt::Key_Return); QCOMPARE(spy.size(),1); QCOMPARE(spy.last().at(0).toLongLong(),1);
        search->setText(QStringLiteral("[")); QCOMPARE(table->model()->rowCount(),0); QVERIFY(!go->isEnabled());
        QTest::keyClick(search,Qt::Key_Return); QCOMPARE(spy.size(),1);
        search->setText(QStringLiteral("控制")); QCOMPARE(table->model()->rowCount(),1);
        QTest::mouseClick(go,Qt::LeftButton); QCOMPARE(spy.last().at(0).toLongLong(),0);
        search->clear(); table->sortByColumn(0,Qt::DescendingOrder); table->setCurrentIndex(table->model()->index(1,0));
        QTest::mouseClick(go,Qt::LeftButton); QCOMPARE(spy.last().at(0).toLongLong(),1);
        browser.setDocument(nullptr); QCOMPARE(table->model()->rowCount(),0); QVERIFY(!go->isEnabled());
    }
    void componentBoundsUseAbsoluteOwnershipAndFallbackOrigin() {
        const auto document=board();
        const auto bounds=pt::componentBounds(*document,1);
        QCOMPARE(bounds,QRectF(870,370,60,60));
        QVERIFY(pt::componentBounds(*document,99).isEmpty());
        document->components.append({QStringLiteral("EMPTY"),{},{},{3000,4000},2});
        QCOMPARE(pt::componentBounds(*document,2).center(),QPointF(3000,4000));
        pt::BoardCanvas canvas; canvas.resize(800,600); canvas.setDocument(document);
        canvas.setLayerVisible(13,false);
        QVERIFY(canvas.focusComponent(1)); QCOMPARE(*canvas.focusedComponent(),1);
        QVERIFY(!canvas.layerVisible(13));
        QVERIFY((canvas.boardToScreen({900,400})-QPointF(canvas.rect().center())).manhattanLength()<1e-6);
        QVERIFY(!canvas.focusComponent(-1));
        canvas.clearSelection(); QVERIFY(!canvas.focusedComponent());
    }
    void measurementMath() {
        const pt::Measurement measurement{{10,20},{310,420}};
        QCOMPARE(measurement.deltaX(),300); QCOMPARE(measurement.deltaY(),400); QCOMPARE(measurement.distance(),500);
        QVERIFY(qAbs(measurement.angleDegrees()-53.130102)<0.00001);
        QCOMPARE((pt::Measurement{{1,1},{1,1}}).distance(),0);
        QCOMPARE((pt::Measurement{{0,0},{-1,0}}).angleDegrees(),180);
    }
    void measurementTwoPointsPanZoomAndLifecycle() {
        pt::BoardCanvas canvas; canvas.resize(900,650); canvas.setDocument(board()); canvas.show();
        QVERIFY(QTest::qWaitForWindowExposed(&canvas));
        canvas.setMeasurementMode(true); QVERIFY(canvas.measurementMode());
        const auto screenA=canvas.boardToScreen({100,100}).toPoint();
        const auto screenB=canvas.boardToScreen({400,500}).toPoint();
        const auto expectedA=canvas.screenToBoard(screenA),expectedB=canvas.screenToBoard(screenB);
        QTest::mouseClick(&canvas,Qt::LeftButton,Qt::NoModifier,screenA);
        QVERIFY(canvas.measurementStart()); QVERIFY(!canvas.selection());
        QTest::mouseClick(&canvas,Qt::LeftButton,Qt::NoModifier,screenB);
        QVERIFY(canvas.measurement()); QVERIFY(!canvas.measurementStart());
        QCOMPARE(canvas.measurement()->start,expectedA); QCOMPARE(canvas.measurement()->end,expectedB);
        const qreal distance=canvas.measurement()->distance();
        canvas.zoomIn(); canvas.centerOn({400,500}); QCOMPARE(canvas.measurement()->distance(),distance);
        canvas.setMeasurementMode(false); QVERIFY(canvas.measurement());
        canvas.setMeasurementMode(true); click(&canvas,{100,100}); QVERIFY(canvas.measurementStart()); QVERIFY(!canvas.measurement());
        canvas.setMeasurementMode(false); QVERIFY(!canvas.measurementStart());
        canvas.setMeasurementMode(true); click(&canvas,{100,100}); click(&canvas,{100,100});
        QCOMPARE(canvas.measurement()->distance(),0);
        canvas.clearMeasurement(); QVERIFY(!canvas.measurement()); QVERIFY(canvas.measurementMode());
        canvas.setDocument(nullptr); QVERIFY(!canvas.measurementMode()); QVERIFY(!canvas.measurement());
    }
    void commandsSearchMeasurementAndEscape() {
        QTemporaryDir directory; const auto path=directory.filePath(QStringLiteral("board.pcb"));
        QFile file(path); QVERIFY(file.open(QIODevice::WriteOnly)); file.write(fileBytes()); file.close();
        pt::MainWindow window; expose(window); QVERIFY(window.inspectFile(path));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        auto* search=window.findChild<QLineEdit*>(QStringLiteral("componentSearch"));
        QSignalSpy commands(&window,&pt::MainWindow::commandInvoked);
        canvas->setFocus(); QTest::keyClick(canvas,Qt::Key_J);
        auto* jumpMenu=window.findChild<QMenu*>(QStringLiteral("menu.J")); QTRY_VERIFY(jumpMenu->isVisible());
        QTest::keyClick(jumpMenu,Qt::Key_C); QTRY_VERIFY(search->hasFocus());
        QVERIFY(!commands.isEmpty()); QCOMPARE(commands.last().at(0).toString(),QStringLiteral("jump.component"));
        canvas->setFocus(); QTest::keyClick(canvas,Qt::Key_F,Qt::ControlModifier);
        QTRY_VERIFY(search->hasFocus()); QTest::keyClicks(search,"r7"); QTest::keyClick(search,Qt::Key_Return);
        QVERIFY(canvas->focusedComponent()); QCOMPARE(*canvas->focusedComponent(),0);
        QVERIFY(window.findChild<QPlainTextEdit*>(QStringLiteral("selectionText"))->toPlainText().contains(QStringLiteral("R7")));
        QVERIFY(canvas->hasFocus());
        QTest::keyClick(canvas,Qt::Key_M,Qt::ControlModifier); QVERIFY(canvas->measurementMode());
        QVERIFY(window.findChild<QAction*>(QStringLiteral("measure.toggle"))->isChecked());
        click(canvas,{0,0}); click(canvas,{100,100}); QVERIFY(canvas->measurement());
        auto* output=window.findChild<QPlainTextEdit*>(QStringLiteral("measureText")); QVERIFY(output->isReadOnly());
        QVERIFY(output->toPlainText().contains(QStringLiteral("距离：")));
        QTest::keyClick(canvas,Qt::Key_I);
        auto* menu=window.findChild<QMenu*>(QStringLiteral("menu.I")); QTRY_VERIFY(menu->isVisible());
        QTest::keyClick(menu,Qt::Key_Escape); QVERIFY(canvas->measurementMode());
        canvas->setFocus(); QTest::keyClick(canvas,Qt::Key_Escape); QVERIFY(!canvas->measurementMode()); QVERIFY(canvas->measurement());
        QVERIFY(!window.findChild<QAction*>(QStringLiteral("measure.toggle"))->isChecked());
        window.findChild<QAction*>(QStringLiteral("measure.clear"))->trigger(); QVERIFY(!canvas->measurement());
        canvas->setFocus(); QTest::keyClick(canvas,Qt::Key_Home,Qt::ControlModifier);
        QVERIFY((canvas->boardToScreen({0,0})-QPointF(canvas->rect().center())).manhattanLength()<1e-6);
        QVERIFY(!window.findChild<QAction*>(QStringLiteral("file.save"))->isEnabled());
        QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(),fileBytes()); file.close();
        window.findChild<QAction*>(QStringLiteral("file.close"))->trigger();
        QVERIFY(!canvas->measurement()); QVERIFY(!canvas->focusedComponent());
        QVERIFY(!window.findChild<QAction*>(QStringLiteral("jump.component"))->isEnabled());
        QVERIFY(!window.findChild<QAction*>(QStringLiteral("measure.toggle"))->isEnabled());
    }
    void componentMovePreviewIsReadOnly() {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto path = directory.filePath(QStringLiteral("board.pcb"));
        auto bytes = fileBytes();
        // 使用非零原点，避免把位移误当成目标原点也能通过。
        bytes.replace("0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2\n",
                      "999985 7 10 17 1 7\n-1 -999950 10 3 1 7\n10 20 2 2 2\n");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(bytes), qint64(bytes.size()));
        file.close();

        pt::MainWindow window;
        expose(window);
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        const auto command = QStringLiteral("move.preview");
        auto* preview = window.findChild<QAction*>(command);
        QVERIFY(canvas && preview);
        QVERIFY(!preview->isEnabled());
        QVERIFY(canvas->actions().contains(preview));
        QCOMPARE(preview->shortcutContext(), Qt::WidgetShortcut);
        QVERIFY(preview->shortcuts().contains(QKeySequence(QStringLiteral("Ctrl+Alt+M"))));
        QVERIFY(window.inspectFile(path));
        QVERIFY(!preview->isEnabled());

        auto* search = window.findChild<QLineEdit*>(QStringLiteral("componentSearch"));
        QVERIFY(search);
        canvas->setFocus();
        QTest::keyClick(canvas, Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(search->hasFocus());
        QTest::keyClicks(search, "r7");
        QTest::keyClick(search, Qt::Key_Return);
        const auto component = canvas->focusedComponent();
        QVERIFY(component && *component == 0);
        QVERIFY(canvas->hasFocus());
        // 无论构建是否开放走线放置，定位元件后都应启用预览。
        QVERIFY(preview->isEnabled());

        const auto& session = window.editSession();
        const auto snapshot = session.document();
        QVERIFY(snapshot);
        const auto origin = snapshot->components.at(*component).origin;
        const auto revision = session.revision();
        const auto selection = canvas->selection();
        const auto dialogName = QStringLiteral("componentPreviewDialog");
        QPointer<QDialog> opened;
        int dialogCount = 0;
        int cleared = 0;
        QTimer modal;
        connect(&modal, &QTimer::timeout, &window, [&] {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dialog) return;
            const QPointer<QDialog> live(dialog);
            // 断言提前返回或重入时误弹对话框，也必须退出模态事件循环。
            const auto rejectOnExit = qScopeGuard([live] { if (live && live->isVisible()) live->reject(); });
            ++dialogCount;
            QCOMPARE(dialogCount, 1);
            opened = dialog;
            QCOMPARE(dialog->objectName(), dialogName);
            if (QApplication::platformName() == QStringLiteral("offscreen")) {
                const QSignalBlocker blockTimer(&modal);
                if (!dialog->isActiveWindow()) qInfo() << "等待元件预览自然激活";
                QTRY_VERIFY_WITH_TIMEOUT(live && live->isActiveWindow(), 1500);
                QCOMPARE(QApplication::activeModalWidget(), dialog);
            }
            auto* dx = dialog->findChild<QLineEdit*>(QStringLiteral("componentDx"));
            auto* dy = dialog->findChild<QLineEdit*>(QStringLiteral("componentDy"));
            auto* target = dialog->findChild<QLabel*>(QStringLiteral("componentTarget"));
            auto* view = dialog->findChild<QWidget*>(QStringLiteral("componentOffsetView"));
            QVERIFY(dx && dy && target && view);
            const auto originalView = view->grab().toImage();
            const auto expected = QStringLiteral("(25, -30)");
            const auto enter = [](QLineEdit* field, const char* text) {
                field->setFocus();
                field->selectAll();
                QTest::keyClicks(field, text);
            };
            enter(dx, "15");
            enter(dy, "-50");
            QVERIFY(target->text().contains(expected));
            QVERIFY(view->grab().toImage() != originalView);
            auto* anchors = dialog->findChild<QLabel*>(QStringLiteral("componentAnchors"));
            auto* limits = dialog->findChild<QLabel*>(QStringLiteral("componentLimits"));
            QVERIFY(anchors && limits);
            QVERIFY(anchors->text().contains(QStringLiteral("标号 (-1, -999950) 隐藏")));
            QVERIFY(anchors->text().contains(QStringLiteral("备注 (999985, 7) 隐藏")));
            QVERIFY(limits->text().contains(QStringLiteral("X [-999999, 15]，Y [-50, 999980]")));
            auto* labels = dialog->findChild<QLabel*>(QStringLiteral("componentTargetLabels"));
            auto* rotation = dialog->findChild<QComboBox*>(QStringLiteral("componentRotation"));
            QVERIFY(labels && rotation);
            QVERIFY(labels->text().contains(QStringLiteral("标号 (14, -1000000) 3→3")));
            QVERIFY(labels->text().contains(QStringLiteral("备注 (1000000, -43) 镜像 17→17")));
            rotation->setCurrentIndex(1);
            QVERIFY(labels->text().contains(QStringLiteral("标号 (999995, -41) 3→0")));
            QVERIFY(labels->text().contains(QStringLiteral("备注 (38, 999945) 镜像 17→16")));
            rotation->setCurrentIndex(0);
            enter(dx, "16");
            QVERIFY(!labels->text().contains(QStringLiteral("→")));
            QVERIFY(target->text().contains(QStringLiteral("超出")));
            QVERIFY(!target->text().contains(expected));
            QCOMPARE(view->grab().toImage(), originalView);
            enter(dx, "15");
            enter(dy, "-51");
            QVERIFY(target->text().contains(QStringLiteral("超出")));
            QCOMPARE(view->grab().toImage(), originalView);
            enter(dy, "-50");
            QVERIFY(target->text().contains(expected));
            dx->setFocus();
            dx->selectAll();
            QTest::keyClick(dx, Qt::Key_Backspace);
            QVERIFY(dx->text().isEmpty());
            QVERIFY(!target->text().contains(expected));

            QTest::keyClick(dx, Qt::Key_Escape);
            QVERIFY(!live || !live->isVisible());
        });
        modal.start(10);
        QTest::keyClick(canvas, Qt::Key_M, Qt::ControlModifier | Qt::AltModifier);
        QCOMPARE(dialogCount, 1);
        QVERIFY(opened.isNull());
        QCOMPARE(session.document(), snapshot);
        QCOMPARE(canvas->document(), snapshot.get());
        QCOMPARE(snapshot->components.at(*component).origin, origin);
        QCOMPARE(session.revision(), revision);
        QVERIFY(!session.dirty() && !session.canUndo() && !session.canRedo());
        QCOMPARE(canvas->focusedComponent(), component);
        QCOMPARE(canvas->selection(), selection);

        canvas->clearSelection();
        QVERIFY(!preview->isEnabled());
        QVERIFY(canvas->focusComponent(*component));
        QVERIFY(preview->isEnabled());
        connect(&window, &pt::MainWindow::commandInvoked, &modal, [&](const QString& id) {
            if (id != command) return;
            ++cleared;
            canvas->clearSelection();
        }, Qt::DirectConnection);
        preview->trigger();
        QApplication::processEvents();
        QCOMPARE(cleared, 1);
        QVERIFY(!canvas->focusedComponent() && !preview->isEnabled());
        QCOMPARE(dialogCount, 1);
        QVERIFY(!window.findChild<QDialog*>(dialogName));
    }
    void componentPreviewPreservesHistoryAndClosesOnReload() {
        QTemporaryDir directory;
        QFile file(directory.filePath(QStringLiteral("board.pcb")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(fileBytes()), fileBytes().size());
        file.close();
        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(file.fileName()));
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        auto* preview = window.findChild<QAction*>(QStringLiteral("move.preview"));
        const auto& session = window.editSession();
        for (int i = 0; i < 2; ++i) {
            QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track, 0}));
            QVERIFY(window.moveSelectedTrack({20, 10}));
        }
        auto* undo = window.findChild<QAction*>(QStringLiteral("edit.undo"));
        undo->trigger();
        QVERIFY(session.dirty() && session.canUndo() && session.canRedo());
        const auto snapshot = session.document();
        QVERIFY(canvas->focusComponent(0));
        QSignalSpy loads(&window, &pt::MainWindow::boardLoadFinished);
        for (bool reload : {false, true}) {
            bool closed = false;
            QTimer timer;
            timer.setSingleShot(true);
            connect(&timer, &QTimer::timeout, &window, [&] {
                auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!dialog) return;
                if (reload) window.requestOpenFile(file.fileName());
                else canvas->clearSelection();
                closed = !dialog->isVisible();
                if (!closed) dialog->reject();
            });
            timer.start(0);
            preview->trigger();
            QVERIFY(closed);
            QVERIFY(!preview->isEnabled());
            if (!reload) {
                QCOMPARE(session.document(), snapshot);
                QVERIFY(session.dirty() && session.canUndo() && session.canRedo());
                undo->trigger();
                QVERIFY(!session.dirty() && session.canRedo());
                QVERIFY(canvas->focusComponent(0));
            }
        }
        QTRY_COMPARE(loads.size(), 1);
        QVERIFY(loads.front().front().toBool());
        QVERIFY(!canvas->focusedComponent() && !preview->isEnabled() && !session.canRedo());
    }
    void componentCopperPreviewUsesActiveSourceAndPreservesHistory_data() {
        QTest::addColumn<bool>("embedded");
        QTest::newRow("外部NET") << false;
        QTest::newRow("板内NETDEF") << true;
    }
    void componentCopperPreviewUsesActiveSourceAndPreservesHistory() {
        QFETCH(bool, embedded);
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QByteArray bytes = "PCB FILE 4\nCOMP\nU1\nDIP\nV\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2\n"
                           "CP\n0 0 40 40 2 0 1 1\n1\nENDCOMP\n"
                           "COMP\nU2\nDIP\nV\n200 0 10 0 1 7\n200 0 10 0 1 7\n200 0 2 2 2\n"
                           "CP\n200 0 40 40 2 0 1 1\n1\nENDCOMP\n"
                           "FT\n0 0 200 0 10 1\nFT\n500 500 600 500 10 1\n";
        if (embedded) bytes += "NETDEF\nA\n(\nU1-1\nU2-1\n)\n";
        bytes += "ENDPCB\n";
        QFile pcb(directory.filePath(QStringLiteral("board.pcb")));
        QVERIFY(pcb.open(QIODevice::WriteOnly));
        QCOMPARE(pcb.write(bytes), bytes.size());
        pcb.close();
        QFile net(directory.filePath(QStringLiteral("fixture.net")));
        const QByteArray network = embedded ? "(\nB\nU2-1\n)\n" : "(\nA\nU1-1\nU2-1\n)\n";
        QVERIFY(net.open(QIODevice::WriteOnly));
        QCOMPARE(net.write(network), network.size());
        net.close();

        pt::MainWindow window;
        expose(window);
        QVERIFY(window.inspectFile(pcb.fileName()));
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        auto* browser = window.findChild<pt::NetlistBrowser*>();
        auto* preview = window.findChild<QAction*>(QStringLiteral("move.preview"));
        auto* source = window.findChild<QComboBox*>(QStringLiteral("netlistSource"));
        auto* undo = window.findChild<QAction*>(QStringLiteral("edit.undo"));
        QVERIFY(canvas && browser && preview && source && undo);
        // 只编辑远处的第二条自由线，预留撤销和重做，不影响两盘间的铜。
        for (int i = 0; i < 2; ++i) {
            QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track, 1}));
            QVERIFY(window.moveSelectedTrack({20, 10}));
        }
        undo->trigger();
        const auto& session = window.editSession();
        QVERIFY(session.dirty() && session.canUndo() && session.canRedo());
        const auto snapshot = session.document();
        const auto revision = session.revision();

        auto verifyPreview = [&](bool hasNetwork) {
            QVERIFY(canvas->focusComponent(0));
            QVERIFY(preview->isEnabled());
            bool opened = false;
            QTimer timer;
            timer.setSingleShot(true);
            connect(&timer, &QTimer::timeout, &window, [&] {
                const QPointer<QDialog> live(qobject_cast<QDialog*>(QApplication::activeModalWidget()));
                QVERIFY(live);
                const auto rejectOnExit = qScopeGuard([live] { if (live && live->isVisible()) live->reject(); });
                opened = true;
                QCOMPARE(live->objectName(), QStringLiteral("componentPreviewDialog"));
                auto* dx = live->findChild<QLineEdit*>(QStringLiteral("componentDx"));
                auto* dy = live->findChild<QLineEdit*>(QStringLiteral("componentDy"));
                auto* check = live->findChild<QPushButton*>(QStringLiteral("componentCopperCheck"));
                const QPointer<QLabel> result(live->findChild<QLabel*>(QStringLiteral("componentCopperResult")));
                QVERIFY(dx && dy && check && result);
                QVERIFY(!check->isEnabled());
                dy->setText(QStringLiteral("-100"));
                QCOMPARE(check->isEnabled(), hasNetwork);
                if (!hasNetwork) return;
                dx->clear();
                QVERIFY(!check->isEnabled());
                dx->setText(QStringLiteral("0"));
                QVERIFY(check->isEnabled());

                const auto summary = QStringLiteral("同网断开 1");
                auto* policy = live->findChild<QLabel*>(QStringLiteral("componentMoveConditions"));
                QVERIFY(policy && !policy->text().contains(QStringLiteral("符合")));
                check->click();
                QVERIFY(!check->isEnabled());
                dy->setText(QStringLiteral("-120"));
                dy->setText(QStringLiteral("-100"));
                QTRY_VERIFY(check->isEnabled());
                QVERIFY(result->text().contains(QStringLiteral("尚未比较")));
                QVERIFY(result->toolTip().isEmpty());
                QTest::mouseClick(check, Qt::LeftButton);
                QTRY_VERIFY(live && live->isVisible() && result && result->text().contains(summary));
                QVERIFY(policy->text().contains(QStringLiteral("预检未通过")));
                QVERIFY(policy->text().contains(embedded ? QStringLiteral("NETDEF") : QStringLiteral("改变")));
                dy->setText(QStringLiteral("-120"));
                QVERIFY(!policy->text().contains(QStringLiteral("未通过")));
                QVERIFY(live && live->isVisible() && result && !result->text().contains(summary));
                auto* angle = live->findChild<QComboBox*>(QStringLiteral("componentRotation"));
                QVERIFY(angle && angle->count() == 4);
                dy->setText(QStringLiteral("0"));
                QVERIFY(!check->isEnabled());
                angle->setCurrentIndex(1);
                QVERIFY(check->isEnabled());
                check->click();
                angle->setCurrentIndex(3);
                angle->setCurrentIndex(1);
                QTRY_VERIFY(check->isEnabled());
                QVERIFY(result->text().contains(QStringLiteral("尚未比较")) && result->toolTip().isEmpty());
                check->click();
                QTRY_VERIFY(result->text().contains(QStringLiteral("同网断开 0")));
                QVERIFY(policy->text().contains(QStringLiteral("旋转预检未通过")));
                QVERIFY(policy->text().contains(embedded ? QStringLiteral("NETDEF") : QStringLiteral("原位：")));
                dx->clear();
                QVERIFY(!check->isEnabled() && result->text().contains(QStringLiteral("目标无效")));
                QVERIFY(!policy->text().contains(QStringLiteral("未通过")) && policy->text().contains(QStringLiteral("只读")));
                dx->setText(QStringLiteral("0"));
                dy->setText(QStringLiteral("-100"));
                check->click();
                QTRY_VERIFY(result->text().contains(summary));
                QVERIFY(policy->text().contains(QStringLiteral("旋转预检未通过")));
                QVERIFY(policy->text().contains(embedded ? QStringLiteral("NETDEF") : QStringLiteral("改变")));
                angle->setCurrentIndex(0);
                QVERIFY(!policy->text().contains(QStringLiteral("旋转")) && result->toolTip().isEmpty());
                if (embedded) source->setCurrentIndex(source->findData(1));
                else browser->clearExternal();
                QTRY_VERIFY(!live || !live->isVisible());
            });
            timer.start(0);
            preview->trigger();
            QVERIFY(opened);
        };
        if (!embedded) verifyPreview(false);
        QVERIFY(browser->loadFile(net.fileName()));
        if (embedded) {
            QCOMPARE(source->currentData().toInt(), 1);
            const auto internal = source->findData(0);
            QVERIFY(internal >= 0);
            source->setCurrentIndex(internal);
        }
        verifyPreview(true);
        QCOMPARE(session.document(), snapshot);
        QCOMPARE(canvas->document(), snapshot.get());
        QCOMPARE(session.revision(), revision);
        QVERIFY(session.dirty() && session.canUndo() && session.canRedo());
    }
    void rotationPreflightClearsPositiveReportOnPoseChange() {
        const auto pcb = pt::LegacyPcbReader::parse(
            "PCB FILE 4\nCOMP\nU1\nDIP\nV\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2\nCP\n0 0 60 20 2 0 1 1\n1\nENDCOMP\n"
            "COMP\nU2\nDIP\nV\n200 0 10 0 1 7\n200 0 10 0 1 7\n200 0 2 2 2\nCP\n200 0 20 20 2 0 1 1\n1\nENDCOMP\n"
            "FT\n-50 35 50 35 10 1\nENDPCB\n");
        const auto net = pt::LegacyNetlistReader::parse("(\nA\nU1-1\nU2-1\n)\n");
        QVERIFY(pcb.succeeded() && net.succeeded());
        pt::BoardEditSession session;
        session.reset(pcb.document);
        pt::ComponentPreviewDialog dialog(session.original(), session.document(), 0, net.netlist, nullptr);
        auto* angle = dialog.findChild<QComboBox*>(QStringLiteral("componentRotation"));
        auto* check = dialog.findChild<QPushButton*>(QStringLiteral("componentCopperCheck"));
        auto* policy = dialog.findChild<QLabel*>(QStringLiteral("componentMoveConditions"));
        auto* result = dialog.findChild<QLabel*>(QStringLiteral("componentCopperResult"));
        QVERIFY(angle && check && policy && result);
        angle->setCurrentIndex(2);
        check->click();
        QTRY_VERIFY(policy->text().contains(QStringLiteral("符合受限旋转模型")));
        QVERIFY(policy->text().contains(QStringLiteral("不能提交或保存")));
        const auto counts = result->text();
        check->click();
        angle->setCurrentIndex(1);
        angle->setCurrentIndex(2);
        QTRY_VERIFY(check->isEnabled());
        QVERIFY(result->text().contains(QStringLiteral("尚未比较")) && !policy->text().contains(QStringLiteral("符合")));
        angle->setCurrentIndex(1);
        check->click();
        QTRY_VERIFY(policy->text().contains(QStringLiteral("目标：")));
        QCOMPARE(result->text(), counts);
        QVERIFY(!session.dirty() && !session.canUndo());
    }
    void sequentialPreviewChangesOnlyItsOwnBase() {
        const auto pcb = pt::LegacyPcbReader::parse(
            "PCB FILE 4\nCOMP\nU1\nDIP\nV\n0 0 10 0 1 7\n10 5 10 0 1 7\n0 0 2 2 2\nCP\n0 0 60 20 2 0 1 1\n1\nENDCOMP\n"
            "COMP\nU2\nDIP\nV\n200 0 10 0 1 7\n200 0 10 0 1 7\n200 0 2 2 2\nCP\n200 0 20 20 2 0 1 1\n1\nENDCOMP\n"
            "FT\n-50 35 50 35 10 1\nFT\n500 0 600 0 10 1\nENDPCB\n");
        const auto net = pt::LegacyNetlistReader::parse("(\nA\nU1-1\nU2-1\n)\n");
        QVERIFY(pcb.succeeded() && net.succeeded());
        pt::BoardEditSession session;
        session.reset(pcb.document);
        const pt::PrimitiveId line{pt::PrimitiveKind::Track, 1};
        QVERIFY(session.moveTrack(line, session.revision(), {10, 0}));
        QVERIFY(session.deleteTrack(line, session.revision()) && session.undo());
        const auto before = session.document();
        pt::ComponentPreviewDialog dialog(session.original(), before, 0, net.netlist, nullptr);
        auto* angle = dialog.findChild<QComboBox*>(QStringLiteral("componentRotation"));
        auto* dy = dialog.findChild<QLineEdit*>(QStringLiteral("componentDy"));
        auto* check = dialog.findChild<QPushButton*>(QStringLiteral("componentCopperCheck"));
        auto* advance = dialog.findChild<QPushButton*>(QStringLiteral("componentAdvance"));
        auto* reset = dialog.findChild<QPushButton*>(QStringLiteral("componentReset"));
        auto* base = dialog.findChild<QLabel*>(QStringLiteral("componentBase"));
        auto* labels = dialog.findChild<QLabel*>(QStringLiteral("componentTargetLabels"));
        auto* policy = dialog.findChild<QLabel*>(QStringLiteral("componentMoveConditions"));
        auto* limits = dialog.findChild<QLabel*>(QStringLiteral("componentLimits"));
        QVERIFY(angle && dy && check && advance && reset && base && labels && policy && limits);
        const auto initial = base->text(), range = limits->text();
        QVERIFY(!advance->isEnabled());
        angle->setCurrentIndex(1);
        dy->setText(QStringLiteral("-1"));
        check->click();
        QTRY_VERIFY(advance->isEnabled());
        dy->clear();
        dy->setText(QStringLiteral("-1"));
        QVERIFY(!advance->isEnabled());
        check->click();
        QTRY_VERIFY(advance->isEnabled());
        advance->click();
        QVERIFY(!advance->isEnabled() && !check->isEnabled());
        QCOMPARE(angle->currentIndex(), 0);
        QCOMPARE(dy->text(), QStringLiteral("0"));
        QVERIFY(base->text().contains(QStringLiteral("已试摆 1 步")) && base->text().contains(QStringLiteral("(0, -1)")));
        QVERIFY(base->text().contains(QStringLiteral("累计位移 (0, -1) mil，逆时针 90°")));
        QVERIFY(labels->text().contains(QStringLiteral("(-5, 9) 1→1")));
        QVERIFY(limits->text() != range);
        dy->setText(QStringLiteral("1"));
        check->click();
        QTRY_VERIFY(policy->text().contains(QStringLiteral("目标：")));
        QVERIFY(!advance->isEnabled());
        angle->setCurrentIndex(1);
        check->click();
        QTRY_VERIFY(advance->isEnabled());
        advance->click();
        QVERIFY(base->text().contains(QStringLiteral("已试摆 2 步")));
        QVERIFY(base->text().contains(QStringLiteral("累计位移 (0, 0) mil，逆时针 180°")));
        QVERIFY(labels->text().contains(QStringLiteral("(-10, -5) 2→2")));
        angle->setCurrentIndex(2);
        check->click();
        reset->click();
        QCOMPARE(base->text(), initial);
        QCOMPARE(limits->text(), range);
        angle->setCurrentIndex(2);
        QTRY_VERIFY(check->isEnabled());
        QVERIFY(!advance->isEnabled() && !policy->text().contains(QStringLiteral("符合")));
        QVERIFY(labels->text().contains(QStringLiteral("(-10, -5) 0→2")));
        QCOMPARE(session.document(), before);
        QCOMPARE(session.revision(), before->workingRevision);
        QVERIFY(session.dirty() && session.canUndo() && session.canRedo());
    }
    void multiComponentPreviewKeepsIndependentPoses() {
        const auto pcb = previewBoardWithTrack();
        const auto net = pt::LegacyNetlistReader::parse("(\nA\nU1-1\nU2-1\n)\n");
        QVERIFY(pcb.succeeded() && net.succeeded());
        pt::BoardEditSession session;
        session.reset(pcb.document);
        const pt::PrimitiveId line{pt::PrimitiveKind::Track, 0};
        QVERIFY(session.moveTrack(line, session.revision(), {10, 0}));
        QVERIFY(session.deleteTrack(line, session.revision()) && session.undo());
        const auto snapshot = session.document();
        const auto revision = session.revision();
        pt::ComponentPreviewDialog dialog(session.original(), snapshot, 1, net.netlist, nullptr);
        auto* instances = dialog.findChild<QComboBox*>(QStringLiteral("componentInstance"));
        auto* angle = dialog.findChild<QComboBox*>(QStringLiteral("componentRotation"));
        auto* dx = dialog.findChild<QLineEdit*>(QStringLiteral("componentDx"));
        auto* dy = dialog.findChild<QLineEdit*>(QStringLiteral("componentDy"));
        auto* check = dialog.findChild<QPushButton*>(QStringLiteral("componentCopperCheck"));
        auto* advance = dialog.findChild<QPushButton*>(QStringLiteral("componentAdvance"));
        auto* reset = dialog.findChild<QPushButton*>(QStringLiteral("componentReset"));
        auto* base = dialog.findChild<QLabel*>(QStringLiteral("componentBase"));
        auto* labels = dialog.findChild<QLabel*>(QStringLiteral("componentTargetLabels"));
        auto* result = dialog.findChild<QLabel*>(QStringLiteral("componentCopperResult"));
        QVERIFY(instances && angle && dx && dy && check && advance && reset && base && labels && result);
        const auto incrementsCleared = [&] {
            return dx->text() == QStringLiteral("0") && dy->text() == QStringLiteral("0") && angle->currentIndex() == 0;
        };
        QCOMPARE(instances->count(), 2);
        QCOMPARE(instances->currentIndex(), 1);
        const auto openingBase = base->text(), openingLabels = labels->text();
        QVERIFY(openingLabels.contains(QStringLiteral("(210, 5) 0→0")));
        dy->setText(QStringLiteral("-1"));
        angle->setCurrentIndex(1);
        check->click();
        QTRY_VERIFY(advance->isEnabled());
        advance->click();

        // 已算完但未继续的候选不能随切换带到另一元件。
        dx->setText(QStringLiteral("11"));
        dy->setText(QStringLiteral("3"));
        angle->setCurrentIndex(2);
        check->click();
        QTRY_VERIFY(advance->isEnabled());
        instances->setCurrentIndex(0);
        QVERIFY(incrementsCleared() && !check->isEnabled() && !advance->isEnabled());
        QVERIFY(base->text().contains(QStringLiteral("已试摆 1 步")));
        QVERIFY(base->text().contains(QStringLiteral("累计位移 (0, 0) mil，逆时针 0°")));
        QVERIFY(labels->text().contains(QStringLiteral("(10, 5) 0→0")));

        dx->setText(QStringLiteral("7"));
        angle->setCurrentIndex(2);
        check->click();
        QTRY_VERIFY(advance->isEnabled());
        advance->click();
        QVERIFY(base->text().contains(QStringLiteral("已试摆 2 步")));
        QVERIFY(base->text().contains(QStringLiteral("累计位移 (7, 0) mil，逆时针 180°")));
        QVERIFY(labels->text().contains(QStringLiteral("(-3, -5) 2→2")));

        // 在事件循环交付比较结果前换件，再等待后台任务和回调结束。
        dx->setText(QStringLiteral("9"));
        check->click();
        QVERIFY(result->text().contains(QStringLiteral("正在比较")));
        instances->setCurrentIndex(1);
        QVERIFY(QThreadPool::globalInstance()->waitForDone(5000));
        QApplication::processEvents();
        QVERIFY(incrementsCleared() && !check->isEnabled() && !advance->isEnabled());
        QVERIFY(!result->text().contains(QStringLiteral("按对计")));
        QVERIFY(base->text().contains(QStringLiteral("已试摆 2 步")));
        QVERIFY(base->text().contains(QStringLiteral("累计位移 (0, -1) mil，逆时针 90°")));
        QVERIFY(labels->text().contains(QStringLiteral("(195, 9) 1→1")));

        instances->setCurrentIndex(0);
        reset->click();
        QCOMPARE(instances->currentIndex(), 1);
        QCOMPARE(base->text(), openingBase);
        QCOMPARE(labels->text(), openingLabels);
        instances->setCurrentIndex(0);
        QVERIFY(!base->text().contains(QStringLiteral("已试摆")));
        QVERIFY(labels->text().contains(QStringLiteral("(10, 5) 0→0")));
        QCOMPARE(session.document(), snapshot);
        QCOMPARE(session.revision(), revision);
        QVERIFY(session.dirty() && session.canUndo() && session.canRedo());
    }
    void multiComponentPreviewReplaysLocalHistory() {
        const auto pcb = previewBoardWithTrack();
        const auto net = pt::LegacyNetlistReader::parse("(\nA\nU1-1\nU2-1\n)\n");
        QVERIFY(pcb.succeeded() && net.succeeded());
        pt::BoardEditSession session;
        session.reset(pcb.document);
        const pt::PrimitiveId line{pt::PrimitiveKind::Track, 0};
        QVERIFY(session.moveTrack(line, session.revision(), {10, 0}));
        QVERIFY(session.deleteTrack(line, session.revision()) && session.undo());
        QVERIFY(session.dirty() && session.canUndo() && session.canRedo());
        const auto snapshot = session.document();
        const auto revision = session.revision();
        pt::ComponentPreviewDialog dialog(session.original(), snapshot, 1, net.netlist, nullptr);
        auto* instances = dialog.findChild<QComboBox*>(QStringLiteral("componentInstance"));
        auto* angle = dialog.findChild<QComboBox*>(QStringLiteral("componentRotation"));
        auto* dx = dialog.findChild<QLineEdit*>(QStringLiteral("componentDx"));
        auto* dy = dialog.findChild<QLineEdit*>(QStringLiteral("componentDy"));
        auto* check = dialog.findChild<QPushButton*>(QStringLiteral("componentCopperCheck"));
        auto* advance = dialog.findChild<QPushButton*>(QStringLiteral("componentAdvance"));
        auto* undo = dialog.findChild<QPushButton*>(QStringLiteral("componentUndo"));
        auto* redo = dialog.findChild<QPushButton*>(QStringLiteral("componentRedo"));
        auto* reset = dialog.findChild<QPushButton*>(QStringLiteral("componentReset"));
        auto* base = dialog.findChild<QLabel*>(QStringLiteral("componentBase"));
        auto* result = dialog.findChild<QLabel*>(QStringLiteral("componentCopperResult"));
        QVERIFY(instances && angle && dx && dy && check && advance && undo && redo && reset && base && result);
        const auto openingBase = base->text();
        const auto marked = [&](int row) { return instances->itemText(row).contains(QStringLiteral("已调整")); };
        QVERIFY(!undo->isEnabled() && !redo->isEnabled());

        dy->setText(QStringLiteral("-1"));
        angle->setCurrentIndex(1);
        check->click();
        QTRY_VERIFY(advance->isEnabled());
        advance->click();
        instances->setCurrentIndex(0);
        dx->setText(QStringLiteral("7"));
        angle->setCurrentIndex(2);
        check->click();
        QTRY_VERIFY(advance->isEnabled());
        advance->click();
        QVERIFY(undo->isEnabled() && !redo->isEnabled() && marked(0) && marked(1));
        QVERIFY(base->text().contains(QStringLiteral("已试摆 2 步")));

        // 不换件直接撤销，确认回放本身会丢弃已比较但未接受的候选。
        dx->setText(QStringLiteral("9"));
        dy->setText(QStringLiteral("3"));
        angle->setCurrentIndex(1);
        check->click();
        QTRY_VERIFY(advance->isEnabled());
        undo->click();
        QCOMPARE(instances->currentIndex(), 0);
        QVERIFY(undo->isEnabled() && redo->isEnabled() && !marked(0) && marked(1));
        QCOMPARE(dx->text(), QStringLiteral("0"));
        QCOMPARE(dy->text(), QStringLiteral("0"));
        QCOMPARE(angle->currentIndex(), 0);
        QVERIFY(!check->isEnabled() && !advance->isEnabled());
        QVERIFY(!result->text().contains(QStringLiteral("按对计")));
        QVERIFY(base->text().contains(QStringLiteral("已试摆 1 步 · 本件累计位移 (0, 0) mil，逆时针 0°")));

        undo->click();
        QCOMPARE(instances->currentIndex(), 1);
        QCOMPARE(base->text(), openingBase);
        QVERIFY(!undo->isEnabled() && redo->isEnabled() && !marked(0) && !marked(1));
        instances->setCurrentIndex(0);
        QVERIFY(!undo->isEnabled() && redo->isEnabled());
        redo->click();
        QCOMPARE(instances->currentIndex(), 1);
        QVERIFY(undo->isEnabled() && redo->isEnabled() && !marked(0) && marked(1));
        QVERIFY(base->text().contains(QStringLiteral("已试摆 1 步 · 本件累计位移 (0, -1) mil，逆时针 90°")));
        redo->click();
        QCOMPARE(instances->currentIndex(), 0);
        QVERIFY(undo->isEnabled() && !redo->isEnabled() && marked(0) && marked(1));
        QVERIFY(base->text().contains(QStringLiteral("已试摆 2 步 · 本件累计位移 (7, 0) mil，逆时针 180°")));

        undo->click();
        reset->click();
        QCOMPARE(instances->currentIndex(), 1);
        QCOMPARE(base->text(), openingBase);
        QVERIFY(!undo->isEnabled() && !redo->isEnabled() && !marked(0) && !marked(1));
        QCOMPARE(session.document(), snapshot);
        QCOMPARE(session.revision(), revision);
        QVERIFY(session.dirty() && session.canUndo() && session.canRedo());
    }
    void multiComponentPreviewSummarizesAcceptedChanges() {
        const auto pcb = previewBoardWithTrack();
        const auto net = pt::LegacyNetlistReader::parse("(\nA\nU1-1\nU2-1\n)\n");
        QVERIFY(pcb.succeeded() && net.succeeded());
        pt::BoardEditSession session;
        session.reset(pcb.document);
        pt::ComponentPreviewDialog dialog(session.original(), session.document(), 1, net.netlist, nullptr);
        auto* instances = dialog.findChild<QComboBox*>(QStringLiteral("componentInstance"));
        auto* angle = dialog.findChild<QComboBox*>(QStringLiteral("componentRotation"));
        auto* dx = dialog.findChild<QLineEdit*>(QStringLiteral("componentDx"));
        auto* dy = dialog.findChild<QLineEdit*>(QStringLiteral("componentDy"));
        auto* check = dialog.findChild<QPushButton*>(QStringLiteral("componentCopperCheck"));
        auto* advance = dialog.findChild<QPushButton*>(QStringLiteral("componentAdvance"));
        auto* undo = dialog.findChild<QPushButton*>(QStringLiteral("componentUndo"));
        auto* redo = dialog.findChild<QPushButton*>(QStringLiteral("componentRedo"));
        auto* reset = dialog.findChild<QPushButton*>(QStringLiteral("componentReset"));
        auto* base = dialog.findChild<QLabel*>(QStringLiteral("componentBase"));
        auto* canvas = dialog.findChild<QWidget*>(QStringLiteral("componentOffsetView"));
        auto* summary = dialog.findChild<QPushButton*>(QStringLiteral("componentSummary"));
        auto* changes = dialog.findChild<QTableView*>(QStringLiteral("componentChanges"));
        auto* locate = dialog.findChild<QPushButton*>(QStringLiteral("componentLocateChange"));
        QVERIFY(instances && angle && dx && dy && check && advance && undo && redo && reset && base);
        QVERIFY(canvas && summary && changes && locate && changes->model());
        const auto countShown = [&](int count) {
            auto text = summary->text();
            text.remove(u' ').remove(u'件');
            return text.contains(QStringLiteral("(%1)").arg(count)) || text.contains(QStringLiteral("（%1）").arg(count));
        };
        const auto rows = [&] { return changes->model()->rowCount(); };
        const auto rowText = [&](int row) {
            QStringList cells;
            for (int column = 0; column < changes->model()->columnCount(); ++column)
                cells.append(changes->model()->index(row, column).data().toString());
            return cells;
        };
        const auto u2Line = pcb.document->components.at(0).sourceLine;
        const auto u1Line = pcb.document->components.at(1).sourceLine;
        const QStringList u2{QStringLiteral("U2"), QString::number(u2Line), QStringLiteral("(0, 0)"),
                             QStringLiteral("(7, 0)"), QStringLiteral("(7, 0)"), QStringLiteral("180°")};
        const QStringList u1{QStringLiteral("U1"), QString::number(u1Line), QStringLiteral("(200, 0)"),
                             QStringLiteral("(200, -1)"), QStringLiteral("(0, -1)"), QStringLiteral("90°")};

        QVERIFY(summary->isCheckable() && summary->isEnabled() && countShown(0));
        QCOMPARE(rows(), 0);
        summary->click();
        QVERIFY(summary->isChecked() && changes->isVisibleTo(&dialog) && !canvas->isVisibleTo(&dialog));
        summary->click();
        QVERIFY(!summary->isChecked() && !changes->isVisibleTo(&dialog) && canvas->isVisibleTo(&dialog));

        // 先接受 U1，汇总仍须按原板的 U2、U1 顺序排列。
        dy->setText(QStringLiteral("-1"));
        angle->setCurrentIndex(1);
        check->click();
        QTRY_VERIFY(advance->isEnabled());
        QCOMPARE(rows(), 0);
        advance->click();
        instances->setCurrentIndex(0);
        dx->setText(QStringLiteral("7"));
        angle->setCurrentIndex(2);
        check->click();
        QTRY_VERIFY(advance->isEnabled());
        QCOMPARE(rows(), 1);
        QCOMPARE(rowText(0), u1);
        advance->click();
        QCOMPARE(rows(), 2);
        QCOMPARE(rowText(0), u2);
        QCOMPARE(rowText(1), u1);
        QCOMPARE(changes->model()->index(0, 0).data(Qt::UserRole).toLongLong(), u2Line);
        QCOMPARE(changes->model()->index(1, 0).data(Qt::UserRole).toLongLong(), u1Line);

        dx->setText(QStringLiteral("9"));
        dy->setText(QStringLiteral("3"));
        angle->setCurrentIndex(1);
        const auto twoSteps = QStringLiteral("已试摆 2 步");
        QVERIFY(base->text().contains(twoSteps) && countShown(2));
        summary->click();
        changes->selectRow(1);
        QVERIFY(locate->isEnabled());
        locate->click();
        QCOMPARE(instances->currentIndex(), 1);
        QVERIFY(!summary->isChecked() && !changes->isVisibleTo(&dialog) && canvas->isVisibleTo(&dialog));
        QVERIFY(base->text().contains(twoSteps));
        QCOMPARE(dx->text(), QStringLiteral("0"));
        QCOMPARE(dy->text(), QStringLiteral("0"));
        QCOMPARE(angle->currentIndex(), 0);
        QCOMPARE(rows(), 2);

        undo->click();
        QCOMPARE(rows(), 1);
        QCOMPARE(rowText(0), u1);
        redo->click();
        QCOMPARE(rows(), 2);
        QCOMPARE(rowText(0), u2);
        QCOMPARE(rowText(1), u1);
        reset->click();
        QCOMPARE(rows(), 0);
        QVERIFY(summary->isEnabled() && countShown(0));
    }
    void layoutReviewOnlyFollowsAcceptedSteps() {
        const auto pcb = previewBoardWithTrack();
        const auto net = pt::LegacyNetlistReader::parse("(\nA\nU1-1\nU2-1\n)\n");
        QVERIFY(pcb.succeeded() && net.succeeded());
        pt::BoardEditSession session;
        session.reset(pcb.document);
        pt::ComponentPreviewDialog dialog(session.original(), session.document(), 1, net.netlist, nullptr);
        auto* summary = dialog.findChild<QPushButton*>(QStringLiteral("componentSummary"));
        auto* verify = dialog.findChild<QPushButton*>(QStringLiteral("componentVerifyLayout"));
        auto* result = dialog.findChild<QLabel*>(QStringLiteral("componentLayoutResult"));
        auto* dx = dialog.findChild<QLineEdit*>(QStringLiteral("componentDx"));
        auto* check = dialog.findChild<QPushButton*>(QStringLiteral("componentCopperCheck"));
        auto* advance = dialog.findChild<QPushButton*>(QStringLiteral("componentAdvance"));
        auto* undo = dialog.findChild<QPushButton*>(QStringLiteral("componentUndo"));
        auto* redo = dialog.findChild<QPushButton*>(QStringLiteral("componentRedo"));
        auto* reset = dialog.findChild<QPushButton*>(QStringLiteral("componentReset"));
        QVERIFY(summary && verify && result && dx && check && advance && undo && redo && reset);
        dialog.resize(510, 500);
        dialog.show();
        QVERIFY(!verify->isEnabled());
        dx->setText(QStringLiteral("25"));
        check->click();
        QTRY_VERIFY(advance->isEnabled());
        QVERIFY(!verify->isEnabled());
        advance->click();
        summary->click();
        QVERIFY(verify->isVisible() && verify->isEnabled());
        verify->click();
        QTRY_VERIFY(result->text().contains(QStringLiteral("受限复核通过")));
        const auto digest = result->toolTip();
        QVERIFY(digest.contains(QStringLiteral("SHA-256")));
        auto* table = dialog.findChild<QTableView*>(QStringLiteral("componentChanges"));
        QVERIFY(table);
        QTRY_VERIFY(table->mapTo(&dialog, table->rect().bottomLeft()).y() < result->mapTo(&dialog, QPoint()).y());
        QTRY_VERIFY(result->mapTo(&dialog, result->rect().bottomLeft()).y() < check->mapTo(&dialog, QPoint()).y());
        QVERIFY(!advance->isEnabled());
        dx->setText(QStringLiteral("30"));
        check->click();
        QTRY_VERIFY(advance->isEnabled());
        QCOMPARE(result->toolTip(), digest);
        verify->click();
        QTRY_VERIFY(verify->isEnabled());
        QCOMPARE(result->toolTip(), digest);
        QVERIFY(advance->isEnabled());
        QApplication::processEvents();
        QVERIFY2(dialog.height() - table->height() < 640, qPrintable(QString::number(dialog.height())));
        QVERIFY(table->height() <= table->minimumHeight() + 150);
        QVERIFY(result->height() >= result->heightForWidth(result->width()));
        advance->click();
        QVERIFY(result->toolTip().isEmpty() && result->text().contains(QStringLiteral("尚未复核")));
        verify->click();
        undo->click();
        redo->click();
        QTRY_VERIFY(verify->isEnabled());
        QVERIFY(result->toolTip().isEmpty() && result->text().contains(QStringLiteral("尚未复核")));
        verify->click();
        reset->click();
        QVERIFY(QThreadPool::globalInstance()->waitForDone(5000));
        QApplication::processEvents();
        QVERIFY(!verify->isEnabled() && result->toolTip().isEmpty());
        QVERIFY(!session.dirty() && !session.canUndo());
    }
    void previewSummaryEnterStaysInDialogAndOnlySwitchingDiscardsCandidate() {
        const auto pcb = previewBoardWithTrack();
        const auto net = pt::LegacyNetlistReader::parse("(\nA\nU1-1\nU2-1\n)\n");
        QVERIFY(pcb.succeeded() && net.succeeded());
        pt::BoardEditSession session;
        session.reset(pcb.document);
        pt::ComponentPreviewDialog dialog(session.original(), session.document(), 1, net.netlist, nullptr);
        auto* summary = dialog.findChild<QPushButton*>(QStringLiteral("componentSummary"));
        auto* changes = dialog.findChild<QTableView*>(QStringLiteral("componentChanges"));
        auto* locate = dialog.findChild<QPushButton*>(QStringLiteral("componentLocateChange"));
        auto* instance = dialog.findChild<QComboBox*>(QStringLiteral("componentInstance"));
        auto* dx = dialog.findChild<QLineEdit*>(QStringLiteral("componentDx"));
        auto* check = dialog.findChild<QPushButton*>(QStringLiteral("componentCopperCheck"));
        auto* advance = dialog.findChild<QPushButton*>(QStringLiteral("componentAdvance"));
        QVERIFY(summary && changes && locate && instance && dx && check && advance);
        dialog.resize(510, 500);
        dialog.show();
        summary->click();
        QVERIFY(!locate->isEnabled());
        QTest::keyClick(changes, Qt::Key_Return);
        QVERIFY(dialog.isVisible() && changes->isVisible());
        summary->click();
        dx->setText(QStringLiteral("25"));
        check->click();
        QTRY_VERIFY(advance->isEnabled());
        advance->click();
        dx->setText(QStringLiteral("10"));
        check->click();
        QTRY_VERIFY(advance->isEnabled());
        summary->click();
        QCOMPARE(changes->model()->index(0, 3).data().toString(), QStringLiteral("(225, 0)"));
        changes->clearSelection();
        QVERIFY(!locate->isEnabled());
        QTest::keyClick(changes, Qt::Key_Return);
        QVERIFY(dialog.isVisible() && summary->isChecked());
        changes->selectRow(0);
        QVERIFY(locate->isEnabled());
        QTest::keyClick(changes, Qt::Key_Enter);
        QVERIFY(dialog.isVisible() && !summary->isChecked() && advance->isEnabled());
        QCOMPARE(dx->text(), QStringLiteral("10"));
        instance->setCurrentIndex(0);
        dx->setText(QStringLiteral("-30"));
        check->click();
        QTRY_VERIFY(advance->isEnabled());
        summary->click();
        QTest::keyClick(changes, Qt::Key_Return);
        QVERIFY(dialog.isVisible() && !summary->isChecked() && !advance->isEnabled());
        QCOMPARE(instance->currentIndex(), 1);
        QCOMPARE(dx->text(), QStringLiteral("0"));
        QVERIFY(!session.dirty());
    }
    void previewSwitchesDuplicateNamesByFrozenLineWithoutNetwork() {
        const auto pcb = pt::LegacyPcbReader::parse(
            "PCB FILE 4\nFT\n50 500 60 500 10 1\n"
            "COMP\nU1\nDIP\nA\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2\nCP\n0 0 20 20 2 0 1 1\n1\nENDCOMP\n"
            "COMP\nU1\nDIP\nB\n999999 1 10 0 1 7\n5 0 10 0 1 7\n500 20 2 2 2\nENDCOMP\nENDPCB\n");
        QVERIFY2(pcb.succeeded(), qPrintable(pcb.error));
        pt::BoardEditSession session;
        session.reset(pcb.document);
        QVERIFY(session.deleteTrack({pt::PrimitiveKind::Track, 0}, session.revision()));
        pt::ComponentPreviewDialog dialog(session.original(), session.document(), 0, {}, nullptr);
        auto* choice = dialog.findChild<QComboBox*>(QStringLiteral("componentInstance"));
        auto* dx = dialog.findChild<QLineEdit*>(QStringLiteral("componentDx"));
        auto* target = dialog.findChild<QLabel*>(QStringLiteral("componentTarget"));
        auto* base = dialog.findChild<QLabel*>(QStringLiteral("componentBase"));
        auto* check = dialog.findChild<QPushButton*>(QStringLiteral("componentCopperCheck"));
        auto* next = dialog.findChild<QPushButton*>(QStringLiteral("componentAdvance"));
        QVERIFY(choice && dx && target && base && check && next);
        QCOMPARE(choice->currentData().toLongLong(), 4);
        QVERIFY(choice->itemText(0) != choice->itemText(1));
        dx->setText(QStringLiteral("2"));
        QVERIFY(target->text().contains(QStringLiteral("(2, 0)")));
        choice->setCurrentIndex(1);
        QCOMPARE(choice->currentData().toLongLong(), 15);
        QCOMPARE(dx->text(), QStringLiteral("0"));
        QVERIFY(base->text().contains(QStringLiteral("0 个模型图元")));
        dx->setText(QStringLiteral("2"));
        QVERIFY(target->text().contains(QStringLiteral("超出")));
        choice->setCurrentIndex(0);
        QVERIFY(base->text().contains(QStringLiteral("1 个模型图元")));
        QVERIFY(target->text().contains(QStringLiteral("(0, 0)")));
        QVERIFY(!check->isEnabled() && !next->isEnabled());
    }
    void multiPreviewKeepsWrappedResultBelowCanvas() {
        const auto pcb = pt::LegacyPcbReader::parse(
            "PCB FILE 4\nCOMP\nU1\nDIP\nV\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2\nCP\n0 0 60 20 2 0 1 1\n1\nENDCOMP\n"
            "COMP\nU2\nDIP\nV\n200 0 10 0 1 7\n210 5 10 0 1 7\n200 0 2 2 2\nCP\n200 0 60 20 2 0 1 1\n1\nENDCOMP\nENDPCB\n");
        const auto net = pt::LegacyNetlistReader::parse("(\nA\nU1-1\nU2-1\n)\n");
        QVERIFY(pcb.succeeded() && net.succeeded());
        pt::BoardEditSession session;
        session.reset(pcb.document);
        pt::ComponentPreviewDialog dialog(session.original(), session.document(), 1, net.netlist, nullptr);
        auto* instance = dialog.findChild<QComboBox*>(QStringLiteral("componentInstance"));
        auto* angle = dialog.findChild<QComboBox*>(QStringLiteral("componentRotation"));
        auto* dx = dialog.findChild<QLineEdit*>(QStringLiteral("componentDx"));
        auto* check = dialog.findChild<QPushButton*>(QStringLiteral("componentCopperCheck"));
        auto* advance = dialog.findChild<QPushButton*>(QStringLiteral("componentAdvance"));
        auto* result = dialog.findChild<QLabel*>(QStringLiteral("componentCopperResult"));
        auto* view = dialog.findChild<QWidget*>(QStringLiteral("componentOffsetView"));
        QVERIFY(instance && angle && dx && check && advance && result && view);
        dialog.resize(510, 500);
        dialog.show();
        dx->setText(QStringLiteral("-100"));
        angle->setCurrentIndex(1);
        check->click();
        QTRY_VERIFY(advance->isEnabled());
        advance->click();
        QVERIFY(instance->currentText().contains(QStringLiteral("已调整")));
        dx->setText(QStringLiteral("-100"));
        check->click();
        QTRY_VERIFY(result->text().contains(QStringLiteral("接通 1")));
        QTRY_VERIFY(view->mapTo(&dialog, view->rect().bottomLeft()).y() < result->mapTo(&dialog, QPoint()).y());
        QVERIFY(!advance->isEnabled());
        dx->setText(QStringLiteral("100"));
        angle->setCurrentIndex(3);
        check->click();
        QTRY_VERIFY(advance->isEnabled());
        advance->click();
        QVERIFY(!instance->currentText().contains(QStringLiteral("已调整")));
        QVERIFY(!session.dirty());
    }
    void previewReplayInvalidatesPendingComparisonAndForksOnlyOnAdvance() {
        const auto pcb = previewBoardWithTrack();
        const auto net = pt::LegacyNetlistReader::parse("(\nA\nU1-1\nU2-1\n)\n");
        QVERIFY(pcb.succeeded() && net.succeeded());
        pt::BoardEditSession session;
        session.reset(pcb.document);
        pt::ComponentPreviewDialog dialog(session.original(), session.document(), 1, net.netlist, nullptr);
        auto* dx = dialog.findChild<QLineEdit*>(QStringLiteral("componentDx"));
        auto* check = dialog.findChild<QPushButton*>(QStringLiteral("componentCopperCheck"));
        auto* advance = dialog.findChild<QPushButton*>(QStringLiteral("componentAdvance"));
        auto* undo = dialog.findChild<QPushButton*>(QStringLiteral("componentUndo"));
        auto* redo = dialog.findChild<QPushButton*>(QStringLiteral("componentRedo"));
        auto* result = dialog.findChild<QLabel*>(QStringLiteral("componentCopperResult"));
        auto* base = dialog.findChild<QLabel*>(QStringLiteral("componentBase"));
        QVERIFY(dx && check && advance && undo && redo && result && base);
        dx->setText(QStringLiteral("-100"));
        check->click();
        QTRY_VERIFY(advance->isEnabled());
        advance->click();
        undo->click();
        dx->setText(QStringLiteral("-200"));
        check->click();
        QTRY_VERIFY(result->text().contains(QStringLiteral("接通 1")));
        QVERIFY(!advance->isEnabled() && redo->isEnabled());
        dx->setText(QStringLiteral("40"));
        check->click();
        redo->click();
        undo->click();
        dx->setText(QStringLiteral("40"));
        QTRY_VERIFY(check->isEnabled());
        QVERIFY(!advance->isEnabled() && redo->isEnabled());
        QVERIFY(result->text().contains(QStringLiteral("尚未比较")));
        check->click();
        QTRY_VERIFY(advance->isEnabled());
        QVERIFY(redo->isEnabled());
        auto* policy = dialog.findChild<QLabel*>(QStringLiteral("componentMoveConditions"));
        QVERIFY(policy && policy->text().contains(QStringLiteral("继续将清除可重做的 1 步")));
        QVERIFY(redo->text().contains(QStringLiteral("(1)")));
        advance->click();
        QVERIFY(!redo->isEnabled() && redo->text().contains(QStringLiteral("(0)")));
        undo->click();
        redo->click();
        QVERIFY(base->text().contains(QStringLiteral("原点：(240, 0)")));
        QVERIFY(!session.canUndo() && !session.dirty());
    }
    void emptyBoardAndTextFocus() {
        pt::MainWindow window; expose(window);
        auto* canvas=window.findChild<pt::BoardCanvas*>(); canvas->setDocument(board());
        canvas->setFocus(); QTest::keyClick(canvas,Qt::Key_M,Qt::ControlModifier); QVERIFY(canvas->measurementMode());
        QLineEdit text(&window); text.setGeometry(100,180,220,32); text.show(); text.setFocus();
        QTest::keyClick(&text,Qt::Key_Escape); QVERIFY(canvas->measurementMode());
        QTest::keyClicks(&text,"jump"); QCOMPARE(text.text(),QStringLiteral("jump"));
        canvas->setFocus(); QTest::keyClick(canvas,Qt::Key_Escape); QVERIFY(!canvas->measurementMode());
        QVERIFY(!canvas->focusComponent(99));
    }
};
QTEST_MAIN(NavigationTests)
#include "NavigationTests.moc"

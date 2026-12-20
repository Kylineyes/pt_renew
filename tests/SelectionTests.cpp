#include "geometry/BoardGeometry.h"
#include "io/LegacyPcbReader.h"
#include "ui/BoardCanvas.h"
#include "ui/MainWindow.h"
#include <QAction>
#include <QDockWidget>
#include <QFile>
#include <QFontMetricsF>
#include <QPainter>
#include <QLineEdit>
#include <QMenu>
#include <QPlainTextEdit>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest/QTest>
#include <cmath>
#include <limits>

class SelectionTests final : public QObject {
    Q_OBJECT
private:
    static std::shared_ptr<pt::BoardDocument> overlapBoard() {
        auto board=std::make_shared<pt::BoardDocument>();
        board->pads.append({{0,0},60,60,1,20,1,13,QStringLiteral("1")});
        board->tracks.append({{-100,0},{100,0},10,1});
        return board;
    }
    static void expose(pt::MainWindow& window) {
        window.show(); window.activateWindow();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(QTest::qWaitForWindowActive(&window));
    }
    static pt::BoardCanvas* canvas(pt::MainWindow& window) { return window.findChild<pt::BoardCanvas*>(); }
    static void clickOrigin(pt::BoardCanvas* view) {
        QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,view->boardToScreen({0,0}).toPoint());
    }
private slots:
    void trackUsesStrokeAndRoundCapsNotBoundingBox() {
        auto board=std::make_shared<pt::BoardDocument>();
        board->tracks.append({{0,0},{100,100},10,1});
        pt::BoardHitTester tester; tester.setDocument(board);
        QCOMPARE(tester.hitTest({50,50},0,{1}).size(),1);
        QVERIFY(tester.hitTest({0,100},0,{1}).isEmpty());
        QVERIFY(!tester.hitTest({-3,-3},0,{1}).isEmpty());
        QVERIFY(tester.hitTest({-6,-6},0,{1}).isEmpty());
        QCOMPARE(tester.hitTest({-6,-6},5,{1}).size(),1);
    }
    void shortTrackWithinLargePickTolerance() {
        // 大幅移动后适配全板：六个逻辑像素的容差可能远大于整条走线。
        auto board=std::make_shared<pt::BoardDocument>();
        board->tracks.append({{900100,900100},{900400,900500},10,1});
        board->tracks.append({{-900000,-900000},{-900000,-900000},11,6});
        pt::BoardHitTester tester; tester.setDocument(board);
        for (int x=-5;x<=5;++x) for (int y=-5;y<=5;++y) {
            if (x*x+y*y>25) continue;
            const auto hits=tester.hitTest({900250.0+x*1300,900300.0+y*1300},7800,{1});
            QCOMPARE(hits.size(),1);
            QCOMPARE(hits.first().kind,pt::PrimitiveKind::Track);
            QCOMPARE(hits.first().index,0);
        }
        // 不按膨胀包围盒直接选中；端帽、线宽一半、零长度及隐藏层分别判断。
        QVERIFY(tester.hitTest({907800,908000},7800,{1}).isEmpty());
        QCOMPARE(tester.hitTest({900400,908305},7800,{1}).size(),1);
        QVERIFY(tester.hitTest({900400,908305.1},7800,{1}).isEmpty());
        QVERIFY(tester.hitTest({900250,900300},7800,{6}).isEmpty());
        QCOMPARE(tester.hitTest({-900005.5,-900000},0,{6}).size(),1);
        QVERIFY(tester.hitTest({-900005.6,-900000},0,{6}).isEmpty());
    }
    void padsUseActualOutlinesAndIncludeLogicalDrill() {
        auto board=std::make_shared<pt::BoardDocument>();
        board->pads.append({{0,0},40,40,1,20,1,13,{}});
        pt::BoardHitTester tester; tester.setDocument(board);
        QCOMPARE(tester.hitTest({0,0},0,{13}).size(),1);
        QVERIFY(tester.hitTest({19,19},0,{13}).isEmpty());
        QVERIFY(!tester.hitTest({20,0},2,{13}).isEmpty());
        for (int shape : {1,2,3,4}) {
            board=std::make_shared<pt::BoardDocument>();
            board->pads.append({{0,0},40,60,shape,0,1,13,{}});
            tester.setDocument(board);
            QCOMPARE(tester.hitTest({0,0},0,{13}).size(),1);
        }
    }
    void padAndViaPickDistance_data() {
        QTest::addColumn<int>("shape"); QTest::addColumn<int>("width"); QTest::addColumn<int>("height");
        for (int shape=0;shape<=4;++shape) {
            for (int width:{41,81}) for (int height:{41,81}) {
                if (!shape && width!=height) continue;
                QTest::newRow(qPrintable(QStringLiteral("%1-%2x%3").arg(shape).arg(width).arg(height))) << shape << width << height;
            }
        }
    }
    void padAndViaPickDistance() {
        QFETCH(int,shape); QFETCH(int,width); QFETCH(int,height);
        const QByteArray row="900000 -900000 "+QByteArray::number(width)+" ";
        const QByteArray record=shape ? "FP\n"+row+QByteArray::number(height)+" "+QByteArray::number(shape)+" 17 1 13\n1\n" : "FV\n"+row+"17\n";
        const auto doc=pt::LegacyPcbReader::parse("PCB FILE 4\n"+record+"ENDPCB\n").document;
        QVERIFY(doc);
        const QPointF center(900000,-900000);
        const pt::PrimitiveId id{shape?pt::PrimitiveKind::Pad:pt::PrimitiveKind::Via,0};
        QCOMPARE(pt::primitiveBounds(*doc,id),QRectF(center-QPointF(width/2.0,height/2.0),QSizeF(width,height)));
        pt::BoardHitTester tester; tester.setDocument(doc);
        QCOMPARE(tester.hitTest(center,0,{13}).size(),1);
        QVERIFY(tester.hitTest(center,7800,{6}).isEmpty());
        for (qreal tolerance:{0.0,2.0,7800.0}) for (int sign:{-1,1}) {
            for (const QPointF axis:{QPointF(sign,0),QPointF(0,sign)}) {
                const auto edge=center+axis*((axis.x()?width:height)/2.0+tolerance);
                QCOMPARE(tester.hitTest(edge,tolerance,{13}).size(),1);
                QVERIFY(tester.hitTest(edge+axis*0.01,tolerance,{13}).isEmpty());
            }
            QCOMPARE(!tester.hitTest(center+QPointF(sign*(width/2.0+tolerance),height/2.0+tolerance),tolerance,{13}).isEmpty(),
                     shape==2 && tolerance==0);
        }
        for (int x=-5;x<=5;++x) for (int y=-5;y<=5;++y) {
            if (x*x+y*y>25) continue;
            QCOMPARE(tester.hitTest(center+QPointF(x*1300,y*1300),7800,{13}).size(),1);
        }
    }
    void obliquePadPick_data() {
        QTest::addColumn<int>("shape"); QTest::addColumn<double>("margin");
        for (int shape=1;shape<=4;++shape) for (double margin:{0.,6.,7800.})
            QTest::newRow(qPrintable(QStringLiteral("%1-%2").arg(shape).arg(margin))) << shape << margin;
    }
    void obliquePadPick() {
        QFETCH(int,shape); QFETCH(double,margin);
        auto board=std::make_shared<pt::BoardDocument>();
        board->pads.append({{0,0},80,60,shape,20,1,13,{}});
        pt::BoardHitTester tester; tester.setDocument(board);
        // 3:4 是此八角形斜边的外法向；其余三种取同方向支撑点。
        const QPointF edges[]={{28,24},{40,30},{40/std::sqrt(2.),30/std::sqrt(2.)},{34,27}};
        for (int sx:{-1,1}) for (int sy:{-1,1}) {
            const auto at=[&](double d) {
                const auto p=edges[shape-1]+QPointF(0.6,0.8)*(margin+d);
                return tester.hitTest({sx*p.x(),sy*p.y()},margin,{13}).size();
            };
            QCOMPARE(at(-0.05),1); QCOMPARE(at(0.05),0);
        }
    }
    void padRasterAndLogicalHole() {
        for (int shape:{1,2,3,4}) {
            auto board=std::make_shared<pt::BoardDocument>();
            board->pads.append({{0,0},40,40,shape,10,1,13,{}});
            pt::BoardHitTester tester; tester.setDocument(board);
            QImage image(500,500,QImage::Format_ARGB32_Premultiplied); image.fill(Qt::transparent);
            QPainter painter(&image); painter.translate(250,250); painter.scale(10,-10);
            pt::drawBoard(painter,*board,{13}); painter.end();
            QCOMPARE(image.pixelColor(250,250),QColor(26,30,35));
            QCOMPARE(tester.hitTest({0,0},0,{13}).size(),1);
            const bool inside=shape==2 || shape==4;
            QCOMPARE(image.pixelColor(410,80).alpha(),inside ? 255 : 0);
            QCOMPARE(tester.hitTest({16,17},0,{13}).size(),inside ? 1 : 0);
        }
    }
    void arcQuadrantsAndCenterVoid_data() {
        QTest::addColumn<int>("mask"); QTest::addColumn<QPointF>("hit");
        QTest::newRow("upper-right") << 1 << QPointF(70.71,70.71);
        QTest::newRow("upper-left") << 2 << QPointF(-70.71,70.71);
        QTest::newRow("lower-left") << 4 << QPointF(-70.71,-70.71);
        QTest::newRow("lower-right") << 8 << QPointF(70.71,-70.71);
    }
    void arcQuadrantsAndCenterVoid() {
        QFETCH(int,mask); QFETCH(QPointF,hit);
        auto board=std::make_shared<pt::BoardDocument>();
        board->arcs.append({{0,0},100,mask,10,7});
        pt::BoardHitTester tester; tester.setDocument(board);
        QCOMPARE(tester.hitTest(hit,1,{7}).size(),1);
        QVERIFY(tester.hitTest(-hit,1,{7}).isEmpty());
        QVERIFY(tester.hitTest({0,0},5,{7}).isEmpty());
    }
    void arcDistanceAcrossQuadrants_data() {
        QTest::addColumn<int>("mask"); QTest::addColumn<int>("width");
        for (int mask=1;mask<=15;++mask) for (int width:{9,200,241})
            QTest::newRow(qPrintable(QStringLiteral("mask-%1-width-%2").arg(mask).arg(width))) << mask << width;
    }
    void arcDistanceAcrossQuadrants() {
        QFETCH(int,mask); QFETCH(int,width);
        const QPointF center(-900000,900000);
        auto board=std::make_shared<pt::BoardDocument>();
        board->arcs.append({center,100,mask,width,7});
        pt::BoardHitTester tester; tester.setDocument(board);
        QVERIFY(tester.hitTest(center,7800,{6}).isEmpty());
        const auto hit=[&](QPointF p,qreal t) {return tester.hitTest(center+p,t,{7}).size();};
        QCOMPARE(hit({},0),width>=200 ? 1 : 0);
        const auto turn=[](QPointF p) {return QPointF(-p.y(),p.x());};
        for (int q=0;q<4;++q) {
            const bool present=mask&(1<<q), previous=mask&(1<<((q+3)%4));
            const auto local=[&](QPointF p,qreal t) {
                for (int i=0;i<q;++i) p=turn(p);
                return hit(p,t);
            };
            if (width==9) {
                QCOMPARE(local({60,80},0),present?1:0);
                QCOMPARE(local({100,0},0),present || previous?1:0);
                if (present && !previous) {
                    QCOMPARE(local({103,-4},0.5),1);
                    QCOMPARE(local({103,-4},0.49),0);
                }
            }
            if (!present) continue;
            for (qreal t:{0.,6.,7800.}) {
                const auto outer=100+width/2.0+t;
                QCOMPARE(local({outer,0},t),1);
                QCOMPARE(local({outer+0.01,0},t),0);
                QCOMPARE(local(QPointF(0.6,0.8)*(outer-0.05),t),1);
                QCOMPARE(local(QPointF(0.6,0.8)*(outer+0.05),t),0);
                const auto inner=200-outer;
                if (inner>0) {
                    QCOMPARE(local({inner,0},t),1);
                    QCOMPARE(local({inner-0.01,0},t),0);
                }
            }
        }
    }
    void largeThinArcPreview_data() {
        QTest::addColumn<int>("mask");
        for (int mask:{1,2,4,8,5,10,15}) QTest::newRow(QByteArray::number(mask).constData()) << mask;
    }
    void largeThinArcPreview() {
        QFETCH(int,mask);
        auto board=std::make_shared<pt::BoardDocument>();
        board->arcs.append({{0,0},1000000,mask,1,7});
        const auto path=pt::arcCenterline(board->arcs.first());
        pt::BoardHitTester tester; tester.setDocument(board);
        QPointF p(960000,280000);
        for (int q=0;q<4;++q,p={-p.y(),p.x()}) {
            const bool present=mask&(1<<q);
            QCOMPARE(tester.hitTest(p,0,{7}).size(),present?1:0);
            QVERIFY(tester.hitTest(p*1.00001,6,{7}).isEmpty());
        }
        for (int i=0;i<=257;++i) {
            const auto point=path.pointAtPercent(i/257.0);
            QVERIFY(std::abs(std::hypot(point.x(),point.y())-1000000)<0.01);
        }
    }
    void arcPreviewSubdivisionBoundaries_data() {
        QTest::addColumn<int>("radius");
        for (int radius:{1,32,33,2000,2001,100000,100001,1000000})
            QTest::newRow(QByteArray::number(radius).constData()) << radius;
    }
    void arcPreviewSubdivisionBoundaries() {
        QFETCH(int,radius);
        const QPointF center(1000000,-1000000);
        const auto path=pt::arcCenterline({center,radius,9,1,1});
        QCOMPARE(path.pointAtPercent(0),center-QPointF(0,radius));
        QCOMPARE(path.pointAtPercent(1),center+QPointF(0,radius));
        for (int i=0;i<=127;++i) {
            const auto p=path.pointAtPercent(i/127.0)-center;
            QVERIFY(std::abs(std::hypot(p.x(),p.y())-radius)<0.01);
        }
    }
    void arcPreviewSeamsAndRaster_data() {
        QTest::addColumn<int>("mask");
        for (int mask=1;mask<=15;++mask) QTest::newRow(QByteArray::number(mask).constData()) << mask;
    }
    void arcPreviewSeamsAndRaster() {
        QFETCH(int,mask);
        const auto raw="PCB FILE 4\nFA\n0 0 100 "+QByteArray::number(mask)+" 9 7\nENDPCB\n";
        const auto doc=pt::LegacyPcbReader::parse(raw).document; QVERIFY(doc);
        const auto path=pt::arcCenterline(doc->arcs.first());
        int starts=0;
        for (int i=0;i<path.elementCount();++i) starts+=path.elementAt(i).isMoveTo();
        QCOMPARE(starts,mask==5 || mask==10 ? 2 : 1);
        QImage image(500,500,QImage::Format_ARGB32_Premultiplied); image.fill(Qt::transparent);
        QPainter painter(&image); painter.translate(250,250); painter.scale(2,-2);
        pt::drawBoard(painter,*doc,{7}); painter.end();
        QPoint u(1,0);
        for (int q=0;q<4;++q,u={-u.y(),u.x()}) {
            const QPoint v(-u.y(),u.x());
            const auto opaque=[&](QPoint p) {return image.pixelColor(250+p.x()*2,250-p.y()*2).alpha()==255;};
            const bool present=mask&(1<<q), previous=mask&(1<<((q+3)%4));
            QCOMPARE(opaque(60*u+80*v),present);
            QCOMPARE(opaque(100*u),present || previous);
            if (present && !previous) {
                QVERIFY(opaque(100*u-3*v)); QVERIFY(!opaque(100*u-7*v));
            }
        }
    }
    void arcWideCapDoesNotFillOppositeQuadrant() {
        auto board=std::make_shared<pt::BoardDocument>();
        board->arcs.append({{0,0},10,1,30,1});
        pt::BoardHitTester tester; tester.setDocument(board);
        QCOMPARE(tester.hitTest({},0,{1}).size(),1);
        QVERIFY(tester.hitTest({-6,-8},0,{1}).isEmpty());
        QCOMPARE(tester.hitTest({-6,-8},3,{1}).size(),1);
    }
    void viaFillTextAndInvalidIdentifiers() {
        auto board=std::make_shared<pt::BoardDocument>();
        board->vias.append({{0,0},40,20});
        board->fills.append({QRectF(100,100,50,50),6});
        board->texts.append({{300,300},40,1,3,7,true,QStringLiteral("R1")});
        pt::BoardHitTester tester; tester.setDocument(board);
        QCOMPARE(tester.hitTest({0,0},0,{13}).first().kind,pt::PrimitiveKind::Via);
        QCOMPARE(tester.hitTest({120,120},0,{6}).first().kind,pt::PrimitiveKind::Fill);
        const pt::PrimitiveId text{pt::PrimitiveKind::Text,0};
        const auto bounds=pt::primitiveBounds(*board,text);
        QVERIFY(!bounds.isEmpty());
        QCOMPARE(tester.hitTest(bounds.center(),0,{7}).first().kind,pt::PrimitiveKind::Text);
        QVERIFY(pt::primitiveOutline(*board,{pt::PrimitiveKind::Pad,99}).isEmpty());
        QCOMPARE(pt::primitiveLayer(*board,{pt::PrimitiveKind::Via,-1}),0);
    }
    void emptyTextDoesNotDistortFit() {
        const auto doc=pt::LegacyPcbReader::parse("PCB FILE 4\nFT\n0 0 200 0 10 1\nFS\n1000000 1000000 1000000 18 5 1\n\nENDPCB\n").document;
        QVERIFY(doc); QCOMPARE(doc->texts.size(),1); QVERIFY(doc->texts.first().value.isEmpty());
        const pt::PrimitiveId id{pt::PrimitiveKind::Text,0};
        QVERIFY(pt::primitiveBounds(*doc,id).isEmpty());
        pt::BoardCanvas view; view.resize(800,600); view.setDocument(doc);
        QVERIFY(!view.focusPrimitive(id));
        QCOMPARE(doc->bounds(),QRectF(-5,-5,210,10));
        QVERIFY(view.boardToScreen({200,0}).x()-view.boardToScreen({0,0}).x()>600);
    }
    void literalPercentTokensInTextProperties() {
        const auto doc=pt::LegacyPcbReader::parse("PCB FILE 4\nFS\n100 200 60 17 5 1\nF%1 %2 %3\nENDPCB\n").document;
        QVERIFY(doc);
        const auto info=pt::primitiveDescription(*doc,{pt::PrimitiveKind::Text,0});
        QVERIFY2(info.contains(QStringLiteral("内容：F%1 %2 %3\n")),qPrintable(info));
        QVERIFY(info.contains(QStringLiteral("方向：90°\n镜像：是\n原始笔画宽：5 mil")));
        QCOMPARE(info.contains(QStringLiteral("仅显示虚框")),!pt::boardTextFontAvailable());
    }
    void textPreviewHitAndRotation_data() {
        QTest::addColumn<int>("direction");
        for (int code:{0,1,2,3,16,17,18,19}) QTest::newRow(QByteArray::number(code).constData()) << code;
    }
    void textPreviewHitAndRotation() {
        QFETCH(int,direction);
        const auto pcb="PCB FILE 4\nFS\n37 -29 50 "+QByteArray::number(direction)+" 7 7\nF A\nENDPCB\n";
        const auto doc=pt::LegacyPcbReader::parse(pcb).document; QVERIFY(doc);
        const auto& text=doc->texts.first();
        const QFontMetricsF metrics(pt::boardTextFont());
        const QRectF local(0,-metrics.ascent(),metrics.horizontalAdvance(text.value),metrics.height());
        const auto place=[&](QPointF p) {
            p={p.x()/2,-p.y()/2};
            for (int i=0;i<(direction&3);++i) p={-p.y(),p.x()};
            if (direction&16) p.rx()=-p.x();
            return QPointF(37,-29)+p;
        };
        const auto expected=QRectF(place(local.topLeft()),place(local.bottomRight())).normalized();
        const auto bounds=pt::primitiveBounds(*doc,{pt::PrimitiveKind::Text,0});
        QVERIFY(bounds.contains(expected));
        QVERIFY(doc->bounds().contains(bounds));
        pt::BoardHitTester tester; tester.setDocument(doc);
        QCOMPARE(tester.hitTest(expected.center(),0,{7}).size(),1);
        QVERIFY(tester.hitTest(expected.center(),0,{1}).isEmpty());
        QVERIFY(tester.hitTest(bounds.bottomRight()+QPointF(4,4),0,{7}).isEmpty());
        QImage image(640,640,QImage::Format_ARGB32_Premultiplied); image.fill(Qt::transparent);
        QPainter painter(&image); painter.translate(300,280); painter.scale(1.5,-1.5);
        const auto screen=painter.worldTransform().mapRect(bounds).adjusted(-3,-3,3,3);
        pt::drawBoard(painter,*doc,{1});
        const auto hidden=image.copy();
        pt::drawBoard(painter,*doc,{7}); painter.end();
        QRect raster;
        for (int y=0;y<image.height();++y) for (int x=0;x<image.width();++x) {
            if (qAlpha(hidden.pixel(x,y))) QFAIL("隐藏层仍绘制文字");
            if (qAlpha(image.pixel(x,y))) raster=raster.united(QRect(x,y,1,1));
        }
        QVERIFY(!raster.isEmpty());
        QVERIFY2(screen.contains(raster),qPrintable(QStringLiteral("像素区域偏离命中框，方向 %1").arg(direction)));
    }
    void literalComponentAndPadLabels() {
        const auto doc=pt::LegacyPcbReader::parse("PCB FILE 4\nCOMP\nU%1\nDIP\nV%2\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 77\nCP\n0 0 40 40 2 0 1 1\nP%1\nENDCOMP\nENDPCB\n").document;
        QVERIFY(doc);
        const auto info=pt::componentDescription(*doc,0);
        QVERIFY(info.contains(QStringLiteral("标号：U%1\n")) && info.contains(QStringLiteral("注释：V%2\n")));
        QVERIFY(info.contains(QStringLiteral("放置属性：77")));
        const auto pad=pt::primitiveDescription(*doc,{pt::PrimitiveKind::Pad,0});
        QVERIFY(pad.contains(QStringLiteral("名称：P%1\n")) && pad.contains(QStringLiteral("形状编号：2\n平面标志：1")));
    }
    void layeringAndInputValidation() {
        const auto board=overlapBoard();
        pt::BoardHitTester tester; tester.setDocument(board);
        const auto hits=tester.hitTest({0,0},1,{1,13});
        QCOMPARE(hits.size(),2); QCOMPARE(hits[0].kind,pt::PrimitiveKind::Pad);
        QCOMPARE(hits[1].kind,pt::PrimitiveKind::Track);
        QCOMPARE(tester.hitTest({0,0},1,{1}).size(),1);
        QVERIFY(tester.hitTest({0,0},1,{}).isEmpty());
        QVERIFY(tester.hitTest({0,0},-1,{1}).isEmpty());
        QVERIFY(tester.hitTest({0,0},std::numeric_limits<qreal>::quiet_NaN(),{1}).isEmpty());
        QVERIFY(tester.hitTest({std::numeric_limits<qreal>::infinity(),0},1,{1}).isEmpty());
        tester.setDocument(nullptr); QVERIFY(tester.hitTest({0,0},1,{1}).isEmpty());
    }
    void layerBucketsPreserveReverseDrawOrder() {
        using Kind=pt::PrimitiveKind;
        auto board=std::make_shared<pt::BoardDocument>();
        board->fills.append({QRectF(-20,-20,40,40),1});
        for (const int layer : {1,6,1,13,7,0,14})
            board->tracks.append({{-20,0},{20,0},10,layer});
        board->pads.append({{0,0},30,30,2,10,0,1});
        board->pads.append({{0,0},30,30,2,10,0,13});
        board->vias.append({{0,0},20,10});
        pt::BoardHitTester tester;
        tester.setDocument(board);
        const QList<pt::PrimitiveId> expected{{Kind::Track,4},{Kind::Via,0},{Kind::Pad,1},{Kind::Track,3},
            {Kind::Pad,0},{Kind::Track,2},{Kind::Track,0},{Kind::Fill,0},{Kind::Track,1}};
        QCOMPARE(tester.hitTest({0,0},0,{0,1,6,7,13,14}),expected);
        QCOMPARE(tester.hitTest({0,0},0,{1}),expected.mid(4,4));
        tester.setDocument(std::make_shared<pt::BoardDocument>());
        QVERIFY(tester.hitTest({0,0},0,{1,6,7,13}).isEmpty());
    }
    void sourceRowsAndOwnershipSurviveParsing() {
        const QByteArray bytes(
            "PCB FILE 4\nCOMP\nU9\nDIP\nComment\n10 20 60 0 10 7\n20 30 60 0 10 7\n100 200 1 1 2\n"
            "CP\n10 10 60 60 2 20 1 13\n1\nENDCOMP\nFT\n0 0 100 0 10 1 42\nENDPCB\n");
        const auto result=pt::LegacyPcbReader::parse(bytes);
        QVERIFY2(result.succeeded(),qPrintable(result.error));
        const auto& board=*result.document;
        const auto source=pt::primitiveSource(board,{pt::PrimitiveKind::Pad,0});
        QCOMPARE(source.line,9); QCOMPARE(source.component,0);
        QCOMPARE(pt::primitiveSource(board,{pt::PrimitiveKind::Text,0}).line,7);
        QCOMPARE(pt::primitiveSource(board,{pt::PrimitiveKind::Track,0}).component,-1);
        const auto description=pt::primitiveDescription(board,{pt::PrimitiveKind::Pad,0});
        QVERIFY(description.contains(QStringLiteral("U9")));
        QVERIFY(description.contains(QStringLiteral("DIP")));
        QVERIFY(description.contains(QStringLiteral("0.5080 mm")));
        QVERIFY(pt::primitiveDescription(board,{pt::PrimitiveKind::Track,0}).contains(QStringLiteral("42（语义未确认）")));
    }
    void repeatedClickCyclesAndBlankClears() {
        pt::MainWindow window; expose(window);
        auto* view=canvas(window); view->setDocument(overlapBoard());
        clickOrigin(view);
        QVERIFY(view->selection()); QCOMPARE(view->selection()->kind,pt::PrimitiveKind::Pad);
        QCOMPARE(view->overlapCount(),2);
        clickOrigin(view); QCOMPARE(view->selection()->kind,pt::PrimitiveKind::Track);
        clickOrigin(view); QCOMPARE(view->selection()->kind,pt::PrimitiveKind::Pad);
        auto* properties=window.findChild<QPlainTextEdit*>(QStringLiteral("selectionText"));
        QVERIFY(properties->isReadOnly()); QVERIFY(properties->toPlainText().contains(QStringLiteral("类型：焊盘")));
        QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,QPoint(30,view->height()-30));
        QVERIFY(!view->selection());
        QVERIFY(!window.findChild<QAction*>(QStringLiteral("selection.next"))->isEnabled());
    }
    void keyboardAndMenuShareSelectionCommands() {
        pt::MainWindow window; expose(window);
        auto* view=canvas(window); view->setDocument(overlapBoard()); clickOrigin(view);
        QSignalSpy spy(&window,&pt::MainWindow::commandInvoked);
        QTest::keyClick(view,Qt::Key_Tab,Qt::ControlModifier);
        QTRY_COMPARE(spy.size(),1);
        QVERIFY(view->selection()); QCOMPARE(view->selection()->kind,pt::PrimitiveKind::Track);
        QCOMPARE(spy.last().at(0).toString(),QStringLiteral("selection.next"));
        auto* edit=window.findChild<QMenu*>(QStringLiteral("menu.E"));
        QTest::keyClick(view,Qt::Key_E);
        QTRY_VERIFY(edit->isVisible());
        auto* next=window.findChild<QAction*>(QStringLiteral("selection.next"));
        QTest::mouseClick(edit,Qt::LeftButton,Qt::NoModifier,edit->actionGeometry(next).center());
        QCOMPARE(view->selection()->kind,pt::PrimitiveKind::Pad);
        view->setFocus(); QTest::keyClick(view,Qt::Key_Escape);
        QVERIFY(!view->selection());
        QCOMPARE(spy.last().at(0).toString(),QStringLiteral("selection.clear"));
    }
    void textFocusAndMenuEscapeDoNotStealSelection() {
        pt::MainWindow window; expose(window);
        auto* view=canvas(window); view->setDocument(overlapBoard()); clickOrigin(view);
        QLineEdit edit(&window); edit.setGeometry(80,180,180,32); edit.show(); edit.setFocus();
        QTest::keyClicks(&edit,"file"); QTest::keyClick(&edit,Qt::Key_Escape);
        QCOMPARE(edit.text(),QStringLiteral("file")); QVERIFY(view->selection());
        view->setFocus(); QTest::keyClick(view,Qt::Key_F);
        auto* menu=window.findChild<QMenu*>(QStringLiteral("menu.F"));
        QTRY_VERIFY(menu->isVisible()); QTest::keyClick(menu,Qt::Key_Escape);
        QVERIFY(view->selection());
    }
    void hiddenLayerAndNewDocumentInvalidateSelection() {
        pt::MainWindow window; expose(window);
        auto* view=canvas(window); view->setDocument(overlapBoard()); clickOrigin(view);
        view->setLayerVisible(13,false); QVERIFY(!view->selection());
        clickOrigin(view); QVERIFY(view->selection()); QCOMPARE(view->selection()->kind,pt::PrimitiveKind::Track);
        view->setLayerVisible(13,true); QCOMPARE(view->overlapCount(),0);
        view->setDocument(overlapBoard()); QVERIFY(!view->selection());
        clickOrigin(view); view->setDocument(nullptr); QVERIFY(!view->selection());
        QVERIFY(window.findChild<QPlainTextEdit*>(QStringLiteral("selectionText"))->toPlainText().contains(QStringLiteral("尚未选择")));
    }
    void coordinateRoundtripAndSelectionSurviveZoomPan() {
        pt::MainWindow window; expose(window);
        auto* view=canvas(window); view->setDocument(overlapBoard());
        for (int i=0;i<5;++i) view->zoomIn();
        const QPointF original(30,-12);
        QVERIFY((view->screenToBoard(view->boardToScreen(original))-original).manhattanLength()<1e-7);
        clickOrigin(view); QVERIFY(view->selection());
        const auto selected=*view->selection();
        const QPoint middle=view->rect().center();
        QTest::mousePress(view,Qt::MiddleButton,Qt::NoModifier,middle);
        QTest::mouseMove(view,middle+QPoint(50,30));
        QTest::mouseRelease(view,Qt::MiddleButton,Qt::NoModifier,middle+QPoint(50,30));
        QVERIFY(view->selection()); QVERIFY(*view->selection()==selected);
        view->clearSelection(); clickOrigin(view); QVERIFY(view->selection());
    }
    void screenToleranceIsStableAcrossZoomLevels() {
        pt::MainWindow window; expose(window);
        auto* view=canvas(window);
        for (int zoomSteps : {-2,0,2}) {
            view->setDocument(overlapBoard());
            for (int step=0;step<qAbs(zoomSteps);++step) {
                if (zoomSteps<0) view->zoomOut(); else view->zoomIn();
            }
            const QPointF edge=view->boardToScreen({0,30});
            QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,(edge-QPointF(0,3)).toPoint());
            QVERIFY(view->selection()); QCOMPARE(view->selection()->kind,pt::PrimitiveKind::Pad);
            QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,(edge-QPointF(0,10)).toPoint());
            QVERIFY(!view->selection());
        }
    }

    void selectingNeverModifiesSourceOrEnablesSave() {
        QTemporaryDir directory;
        const auto path=directory.filePath(QStringLiteral("board.pcb"));
        const QByteArray bytes("PCB FILE 4\nFP\n0 0 60 60 1 20 1 13\n1\nENDPCB\n");
        QFile file(path); QVERIFY(file.open(QIODevice::WriteOnly)); file.write(bytes); file.close();
        pt::MainWindow window; expose(window); QVERIFY(window.inspectFile(path));
        auto* view=canvas(window); clickOrigin(view); QVERIFY(view->selection());
        const auto text=window.findChild<QPlainTextEdit*>(QStringLiteral("selectionText"))->toPlainText();
        QVERIFY(text.contains(QStringLiteral("源文件行：2")));
        QVERIFY(!window.findChild<QAction*>(QStringLiteral("file.save"))->isEnabled());
        QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(),bytes);
        window.findChild<QAction*>(QStringLiteral("file.close"))->trigger(); QVERIFY(!view->selection());
    }
};
QTEST_MAIN(SelectionTests)
#include "SelectionTests.moc"

#include "domain/BoardDocument.h"
#include "geometry/BoardGeometry.h"
#include "io/LegacyPcbReader.h"
#include "ui/BoardCanvas.h"
#include "ui/BoardRenderer.h"
#include "ui/MainWindow.h"
#include <QAction>
#include <QDockWidget>
#include <QFile>
#include <QFutureWatcher>
#include <QImage>
#include <QListWidget>
#include <QPainter>
#include <QSignalSpy>
#include <QStyle>
#include <QStyleOptionViewItem>
#include <QTemporaryDir>
#include <QtTest/QTest>

class PcbTests final : public QObject {
    Q_OBJECT
private:
    static QByteArray wrap(const QByteArray& records) { return "PCB FILE 4\n" + records + "ENDPCB\n"; }
    static QImage render(const pt::BoardDocument& board, const QSet<int>& layers) {
        QImage image(240,240,QImage::Format_ARGB32_Premultiplied);
        image.fill(QColor(26,30,35));
        QPainter painter(&image);
        painter.translate(120,120); painter.scale(1,-1);
        pt::drawBoard(painter, board, layers);
        return image;
    }
private slots:
    void individualDraftModes() {
        using K=pt::PrimitiveKind;
        const QList<QPair<K,QByteArray>> cases{
            {K::Track,"FT\n-60 0 60 0 30 1\n"}, {K::Fill,"FF\n-60 -40 60 40 1\n"},
            {K::Arc,"FA\n0 0 55 15 20 1\n"}, {K::Pad,"FP\n0 0 80 80 2 30 1 13\nP\n"},
            {K::Via,"FV\n0 0 80 30\n"}, {K::Text,"FS\n-40 -20 40 0 6 7\nAB\n"}
        };
        for (const auto& example : cases) {
            const auto result=pt::LegacyPcbReader::parse(wrap(example.second));
            QVERIFY2(result.succeeded(),qPrintable(result.error));
            const auto& board=*result.document;
            const auto draw=[&](QSet<K> draft) {
                QImage image(240,240,QImage::Format_ARGB32_Premultiplied);
                image.fill(QColor(26,30,35));
                QPainter painter(&image);
                painter.translate(120,120); painter.scale(1,-1);
                pt::drawBoard(painter,board,{1,7,13},{},draft);
                painter.end();
                return image;
            };
            const auto full=render(board,{1,7,13});
            auto others=QSet<K>{K::Track,K::Fill,K::Arc,K::Pad,K::Via,K::Text};
            others.remove(example.first);
            QCOMPARE(draw(others),full);
            const auto draft=draw({example.first});
            QVERIFY2(draft!=full,example.second.constData());
            QImage background(draft.size(),draft.format()); background.fill(QColor(26,30,35));
            QVERIFY(draft!=background);
            QCOMPARE(draw({}),full);
        }
    }

    void parsesAllFreePrimitiveTypes() {
        const auto result = pt::LegacyPcbReader::parse(wrap(
            "FT\n-10 20 30 40 12 1\nFP\n100 200 60 80 1 20 1 13\nP1\n"
            "FV\n300 400 40 20\nFA\n100 100 50 5 10 7\n"
            "FF\n30 40 10 20 6\nFS\n100 200 60 17 10 7\nPCB FILE 4\n"));
        QVERIFY2(result.succeeded(), qPrintable(result.error));
        const auto& b = *result.document;
        QCOMPARE(b.tracks.size(),1); QCOMPARE(b.pads.size(),1); QCOMPARE(b.vias.size(),1);
        QCOMPARE(b.arcs.size(),1); QCOMPARE(b.fills.size(),1); QCOMPARE(b.texts.size(),1);
        QCOMPARE(b.tracks[0].start,QPointF(-10,20));
        QCOMPARE(b.tracks[0].width,12); QCOMPARE(b.tracks[0].layer,1);
        QCOMPARE(b.pads[0].name,QStringLiteral("P1")); QCOMPARE(b.pads[0].drill,20);
        QCOMPARE(b.fills[0].rectangle,QRectF(10,20,20,20));
        QCOMPARE(b.arcs[0].quadrants,5);
        QVERIFY(b.texts[0].mirrored); QCOMPARE(b.texts[0].direction,1);
        QCOMPARE(b.texts[0].value,QStringLiteral("PCB FILE 4"));
        QCOMPARE(b.primitiveCount(),6);
    }

    void extendedTrackAttributeIsPreservedAndWarned() {
        const auto result = pt::LegacyPcbReader::parse(wrap("FT\n0 0 100 100 12 6 42\n"));
        QVERIFY(result.succeeded());
        QVERIFY(result.document->tracks[0].extra.has_value());
        QCOMPARE(*result.document->tracks[0].extra,42);
        QVERIFY(result.document->warnings.join('\n').contains(QStringLiteral("第七")));
    }

    void componentCoordinatesAreAlreadyAbsolute() {
        const auto result = pt::LegacyPcbReader::parse(wrap(
            "COMP\nR1\nAXIAL\n\n200 300 60 0 10 7\n250 350 60 1 10 7\n100 100 1 2 2\n"
            "CT\n150 160 170 180 12 7\nCP\n300 400 60 60 2 20 1 13\nENDPCB\nENDCOMP\n"));
        QVERIFY2(result.succeeded(), qPrintable(result.error));
        const auto& b = *result.document;
        QCOMPARE(b.components.size(),1); QCOMPARE(b.components[0].origin,QPointF(100,100));
        QCOMPARE(b.components[0].comment,QString());
        QCOMPARE(b.tracks[0].start,QPointF(150,160));
        QCOMPARE(b.pads[0].name,QStringLiteral("ENDPCB"));
        QCOMPARE(b.texts.size(),1); QCOMPARE(b.texts[0].value,QStringLiteral("R1"));
        QCOMPARE(b.texts[0].position,QPointF(250,350));
    }

    void componentProjectionLimitsHiddenAndEmptyLabelsWithoutExpandingBounds() {
        const auto result = pt::LegacyPcbReader::parse(wrap(
            "COMP\nU1\nDIP\n\n-999999 999999 60 0 10 7\n999999 -999999 60 0 10 7\n10 20 2 1 2\n"
            "CF\n12 22 18 28 7\nENDCOMP\n\n"
            "COMP\nU1\nDIP\nV\n40 1000000 60 0 10 7\n45 55 60 0 10 7\n30 40 1 2 2\nENDCOMP\n"));
        QVERIFY2(result.succeeded(),qPrintable(result.error));
        const auto& board = *result.document;
        QCOMPARE(board.components.size(),2);
        const auto& first = board.components[0];
        const auto& second = board.components[1];
        QCOMPARE(first.sourceLine,qsizetype(2));
        QCOMPARE(second.sourceLine,qsizetype(13));
        QCOMPARE(first.designator,second.designator);
        QVERIFY(first.comment.isEmpty());
        QCOMPARE(first.commentLabel.position,QPointF(-999999,999999));
        QCOMPARE(first.designatorLabel.position,QPointF(999999,-999999));
        QVERIFY(first.commentLabel.visible && !first.designatorLabel.visible);
        QCOMPARE(second.commentLabel.position,QPointF(40,1000000));
        QCOMPARE(second.designatorLabel.position,QPointF(45,55));
        QVERIFY(!second.commentLabel.visible && second.designatorLabel.visible);
        QCOMPARE(board.texts.size(),1);
        QCOMPARE(board.texts[0].value,QStringLiteral("U1"));
        QCOMPARE(board.texts[0].position,QPointF(45,55));
        QCOMPARE(board.texts[0].source.component,qsizetype(1));
        QCOMPARE(pt::componentBounds(board,0),QRectF(12,22,6,6));
        QCOMPARE(pt::componentBounds(board,1),pt::primitiveBounds(board,{pt::PrimitiveKind::Text,0}));

        const auto a = pt::componentProjection(board,0), b = pt::componentProjection(board,1);
        QVERIFY(a && b);
        // 空备注和隐藏位号各自到达两条边界，再移一格即拒绝。
        for (const auto delta : {QPoint(-1,1),QPoint(1,-1)}) {
            const auto target = a->targetOrigin(delta);
            QVERIFY(target.has_value());
            QCOMPARE(*target,QPointF(10,20)+delta);
        }
        for (const auto delta : {QPoint(-2,0),QPoint(0,2),QPoint(2,0),QPoint(0,-2)})
            QVERIFY(!a->targetOrigin(delta));
        // 同名实例只受自身隐藏备注约束，不继承首个实例的限位。
        const auto otherTarget = b->targetOrigin({2,0});
        QVERIFY(otherTarget.has_value());
        QCOMPARE(*otherTarget,QPointF(32,40));
        QVERIFY(!b->targetOrigin({0,1}));
    }

    void componentProjectionUsesInstanceMembersWithoutMovingBoard() {
        using Kind = pt::PrimitiveKind;
        pt::BoardDocument board;
        board.components.append({QStringLiteral("U1"), QStringLiteral("DIP"), {}, {100,200}});
        board.components.append({QStringLiteral("U1"), QStringLiteral("DIP"), {}, {300,400}});
        const pt::PrimitiveSource member{0,0}, other{0,1};
        board.tracks.append({{0,-1000000},{10,-1000000},10,1});
        board.tracks.append({{101,200},{120,220},10,1,{},member});
        board.tracks.append({{1000000,0},{1000000,10},10,1,{},other});
        board.tracks.append({{160,210},{180,230},10,1,{},member});
        board.pads.append({{110,210},40,30,1,10,0,13,QStringLiteral("1"),member});
        board.vias.append({{120,210},30,10,member});
        board.arcs.append({{130,210},40,15,8,7,member});
        board.fills.append({QRectF(140,210,10,20),1,member});
        board.texts.append({{150,210},30,0,3,7,false,QStringLiteral("U1"),member});

        const auto first = pt::componentProjection(board,0);
        const auto second = pt::componentProjection(board,1);
        QVERIFY(first && second);
        const QList<pt::PrimitiveId> expected{{Kind::Track,1},{Kind::Track,3},{Kind::Pad,0},
                                             {Kind::Via,0},{Kind::Arc,0},{Kind::Fill,0},{Kind::Text,0}};
        QCOMPARE(first->members.size(),expected.size());
        for (const auto id : expected) QVERIFY(first->members.contains(id));
        QCOMPARE(second->members.size(),1);
        QVERIFY(second->members.contains({Kind::Track,2}));

        // 自由走线和同名实例的走线若误入预览，都会导致本次位移越界。
        const auto target = first->targetOrigin({20,-30});
        QVERIFY(target.has_value());
        QCOMPARE(*target,QPointF(120,170));
        // 所有成员仍在界内时，原点越界也必须拒绝。
        QVERIFY(!first->targetOrigin({-1000101,0}));
        QCOMPARE(board.components[0].origin,QPointF(100,200));
        QCOMPARE(board.tracks[1].start,QPointF(101,200));
        QCOMPARE(board.tracks[1].end,QPointF(120,220));
        QCOMPARE(board.tracks[3].start,QPointF(160,210));
        QCOMPARE(board.tracks[3].end,QPointF(180,230));
        QCOMPARE(board.pads[0].center,QPointF(110,210));
        QCOMPARE(board.vias[0].center,QPointF(120,210));
        QCOMPARE(board.arcs[0].center,QPointF(130,210));
        QCOMPARE(board.fills[0].rectangle,QRectF(140,210,10,20));
        QCOMPARE(board.texts[0].position,QPointF(150,210));
    }

    void componentProjectionChecksRecordCoordinates_data() {
        using Kind = pt::PrimitiveKind;
        QTest::addColumn<int>("kind");
        QTest::newRow("走线两端") << int(Kind::Track);
        QTest::newRow("焊盘中心") << int(Kind::Pad);
        QTest::newRow("过孔中心") << int(Kind::Via);
        QTest::newRow("圆弧中心") << int(Kind::Arc);
        QTest::newRow("矩形两角") << int(Kind::Fill);
        QTest::newRow("文字位置") << int(Kind::Text);
    }

    void componentProjectionChecksRecordCoordinates() {
        QFETCH(int,kind);
        using Kind = pt::PrimitiveKind;
        const QPointF low(-999999,-999999), high(999999,999999), origin(3,5);
        const pt::PrimitiveSource member{0,0};
        pt::BoardDocument board;
        board.components.append({{}, {}, {}, origin});
        switch (Kind(kind)) {
        case Kind::Track: board.tracks.append({low,high,10,1,{},member}); break;
        case Kind::Fill: board.fills.append({QRectF(low,high),1,member}); break;
        case Kind::Pad:
            for (const auto p : {low,high}) board.pads.append({p,40,30,1,10,0,13,{},member});
            break;
        case Kind::Via:
            for (const auto p : {low,high}) board.vias.append({p,30,10,member});
            break;
        case Kind::Arc:
            for (const auto p : {low,high}) board.arcs.append({p,40,15,8,7,member});
            break;
        case Kind::Text:
            for (const auto p : {low,high}) board.texts.append({p,30,0,3,7,false,QStringLiteral("U1"),member});
            break;
        }

        const auto projection = pt::componentProjection(board,0);
        QVERIFY(projection.has_value());
        // 记录坐标可到达四条边界；线宽、半径等外轮廓不参与限位。
        for (const auto delta : {QPoint(0,0),QPoint(1,-1),QPoint(-1,1)}) {
            const auto target = projection->targetOrigin(delta);
            QVERIFY(target.has_value());
            QCOMPARE(*target,origin+QPointF(delta));
        }
        for (const auto delta : {QPoint(2,0),QPoint(-2,0),QPoint(0,2),QPoint(0,-2)})
            QVERIFY(!projection->targetOrigin(delta));
    }

    void componentProjectionChecksEmptyComponentOriginAndIndex() {
        pt::BoardDocument board;
        board.components.append({{}, {}, {}, {-999999,999999}});
        QVERIFY(!pt::componentProjection(board,-1));
        QVERIFY(!pt::componentProjection(board,board.components.size()));
        const auto projection = pt::componentProjection(board,0);
        QVERIFY(projection.has_value());
        QVERIFY(projection->members.isEmpty());
        const auto zero = projection->targetOrigin({0,0});
        const auto edge = projection->targetOrigin({-1,1});
        QVERIFY(zero && edge);
        QCOMPARE(*zero,QPointF(-999999,999999));
        QCOMPARE(*edge,QPointF(-1000000,1000000));
        QVERIFY(!projection->targetOrigin({-2,0}));
        QVERIFY(!projection->targetOrigin({0,2}));
    }

    void quarterTurnsAgreeWithProjectedBoundsAndTextAxes() {
        pt::BoardDocument board;
        board.components.append({{}, {}, {}, {100,200}, 77, 2, {{-999950,200},false}, {{100,-999700},false}});
        board.arcs.append({{107,209},25,1,4,1,{9,0}});
        board.texts.append({{111,185},30,0,2,7,false,QStringLiteral("A"),{11,0}});
        int checks = 0;
        for (int mask = 1; mask <= 15; ++mask) for (int code = 0; code < 8; ++code) {
            board.arcs[0].quadrants = mask;
            board.texts[0].direction = code % 4;
            board.texts[0].mirrored = code >= 4;
            const auto projection = pt::componentProjection(board, 0);
            QVERIFY(projection);
            for (int k = 0; k < 4; ++k) {
                const auto rotated = projection->rotated(k);
                const auto delta = rotated.minimumDelta().toPoint();
                auto candidate = board;
                QVERIFY(pt::transformComponentGeometry(candidate, 0, delta, k));
                const auto target = pt::componentProjection(candidate, 0);
                QVERIFY(target);
                QCOMPARE(target->minimum, QPointF(-1000000,-1000000));
                QCOMPARE(target->maximum, rotated.maximum + delta);
                QCOMPARE(target->bounds, rotated.bounds.translated(delta));
                QCOMPARE(candidate.components[0].placement, 77);
                for (int q = 0; q < 4; ++q)
                    QCOMPARE((candidate.arcs[0].quadrants >> ((q+k)%4)) & 1, (mask >> q) & 1);
                for (const auto point : {QPointF(), QPointF(20,0), QPointF(0,30)}) {
                    const auto before = pt::boardTextTransform(board.texts[0]).map(point);
                    const auto after = pt::boardTextTransform(candidate.texts[0]).map(point);
                    QCOMPARE(after, projection->rotation(k).map(before) + delta);
                }
                ++checks;
            }
        }
        QCOMPARE(checks, 480);
    }

    void componentGeometryRotatesOnlySelectedInstance() {
        pt::BoardDocument board;
        board.workingRevision = 42;
        board.sourceBytes = QByteArray("PCB FILE 4\n");
        board.components.append({QStringLiteral("U1"), {}, {}, {100,200}, 2, 3,
                                 {{102,205},false}, {{103,207},true}});
        board.components.append({QStringLiteral("U1"), {}, {}, {300,400}, 1, 30,
                                 {{302,405},false}, {{303,407},true}});
        board.tracks.append({{0,0},{10,0},10,1});
        board.tracks.append({{110,202},{120,206},12,7,42,{10,0,64},pt::TrackIdentity::loaded(10)});
        board.tracks.append({{310,402},{320,406},12,7,{},{37,1,256}});
        board.pads.append({{115,203},40,30,1,10,0,13,QStringLiteral("1"),{12,0}});
        board.vias.append({{118,204},30,10,{15,0}});
        board.arcs.append({{125,205},40,9,8,7,{17,0}});
        board.fills.append({QRectF(130,206,10,20),1,{19,0}});
        board.texts.append({{103,207},30,3,3,7,false,QStringLiteral("U1"),{8,0}});
        board.texts.append({{160,209},30,0,3,7,true,QStringLiteral("标记"),{21,0}});
        const auto original = board;

        QVERIFY(pt::transformComponentGeometry(board,0,{7,-9},1));
        QCOMPARE(board.components[0].origin,QPointF(107,191));
        QCOMPARE(board.components[0].commentLabel.position,QPointF(102,193));
        QVERIFY(!board.components[0].commentLabel.visible);
        QCOMPARE(board.components[0].designatorLabel.position,QPointF(100,194));
        QVERIFY(board.components[0].designatorLabel.visible);
        QCOMPARE(board.tracks[1].start,QPointF(105,201)); QCOMPARE(board.tracks[1].end,QPointF(101,211));
        QCOMPARE(board.pads[0].center,QPointF(104,206));
        QCOMPARE(board.pads[0].width,30); QCOMPARE(board.pads[0].height,40);
        QCOMPARE(board.vias[0].center,QPointF(103,209));
        QCOMPARE(board.arcs[0].center,QPointF(102,216)); QCOMPARE(board.arcs[0].quadrants,3);
        QCOMPARE(board.fills[0].rectangle,QRectF(81,221,20,10));
        QCOMPARE(board.texts[0].position,QPointF(100,194)); QCOMPARE(board.texts[0].direction,0);
        QCOMPARE(board.texts[1].position,QPointF(98,251)); QCOMPARE(board.texts[1].direction,3);
        QVERIFY(!board.texts[0].mirrored && board.texts[1].mirrored);

        QCOMPARE(board.primitiveCount(),original.primitiveCount());
        QCOMPARE(board.components[0].sourceLine,qsizetype(3));
        QCOMPARE(board.components[1].origin,QPointF(300,400));
        QCOMPARE(board.components[1].designatorLabel.position,QPointF(303,407));
        for (const int i : {0,2}) {
            QCOMPARE(board.tracks[i].start,original.tracks[i].start);
            QCOMPARE(board.tracks[i].end,original.tracks[i].end);
        }
        QCOMPARE(board.tracks[1].identity,pt::TrackIdentity::loaded(10));
        QCOMPARE(board.tracks[1].source.component,qsizetype(0));
        QCOMPARE(board.tracks[1].source.line,qsizetype(10));
        QCOMPARE(board.tracks[1].source.byteOffset,qint64(64));
        QCOMPARE(board.workingRevision,original.workingRevision);
        QCOMPARE(board.sourceBytes,original.sourceBytes);

        // 先撤销独立位移，再原地转三次，合计四次四分之一转。
        QVERIFY(pt::transformComponentGeometry(board,0,{-7,9},0));
        for (int i = 0; i < 3; ++i) QVERIFY(pt::transformComponentGeometry(board,0,{},1));
        QCOMPARE(board.components[0].origin,original.components[0].origin);
        QCOMPARE(board.components[0].commentLabel.position,original.components[0].commentLabel.position);
        QCOMPARE(board.components[0].designatorLabel.position,original.components[0].designatorLabel.position);
        QCOMPARE(board.tracks[1].start,original.tracks[1].start); QCOMPARE(board.tracks[1].end,original.tracks[1].end);
        QCOMPARE(board.pads[0].center,original.pads[0].center);
        QCOMPARE(board.pads[0].width,40); QCOMPARE(board.pads[0].height,30);
        QCOMPARE(board.vias[0].center,original.vias[0].center);
        QCOMPARE(board.arcs[0].center,original.arcs[0].center); QCOMPARE(board.arcs[0].quadrants,9);
        QCOMPARE(board.fills[0].rectangle,original.fills[0].rectangle);
        for (const int i : {0,1}) {
            QCOMPARE(board.texts[i].position,original.texts[i].position);
            QCOMPARE(board.texts[i].direction,original.texts[i].direction);
        }
        QVERIFY(pt::transformComponentGeometry(board,0,{},2));
        QCOMPARE(board.tracks[1].start,QPointF(90,198));
        QCOMPARE(board.pads[0].width,40); QCOMPARE(board.pads[0].height,30);
        QCOMPARE(board.arcs[0].quadrants,6);
        QVERIFY(pt::transformComponentGeometry(board,0,{},3));
        QCOMPARE(board.tracks[1].start,QPointF(98,210));
        QCOMPARE(board.arcs[0].quadrants,3);
    }

    void componentGeometryRejectsInvalidTargetsAtomically() {
        pt::BoardDocument board;
        board.components.append({{}, {}, {}, {100,200}, 0, 3, {{100,200},false}, {{103,207},true}});
        board.tracks.append({{110,202},{120,206},10,1,{},{10,0}});
        board.pads.append({{115,203},40,30,1,10,0,13,{},{12,0}});
        board.texts.append({{100,-999701},30,0,3,7,false,QStringLiteral("标记"),{15,0}});
        auto reject = [&](qsizetype index, QPoint delta, int k) {
            const auto before = board;
            QVERIFY(!pt::transformComponentGeometry(board,index,delta,k));
            QCOMPARE(board.components[0].origin,before.components[0].origin);
            QCOMPARE(board.components[0].commentLabel.position,before.components[0].commentLabel.position);
            QCOMPARE(board.components[0].designatorLabel.position,before.components[0].designatorLabel.position);
            QCOMPARE(board.tracks[0].start,before.tracks[0].start); QCOMPARE(board.tracks[0].end,before.tracks[0].end);
            QCOMPARE(board.pads[0].center,before.pads[0].center);
            QCOMPARE(board.pads[0].width,40); QCOMPARE(board.pads[0].height,30);
            QCOMPARE(board.texts[0].position,before.texts[0].position); QCOMPARE(board.texts[0].direction,0);
        };
        // 先让最后一个成员越界，再让仅存于元件头的隐藏标签越界。
        reject(0,{},1);
        board.texts[0].position.setY(-999700);
        board.components[0].commentLabel.position = {-999950,200};
        reject(0,{0,-151},1);
        reject(-1,{},1);
        reject(board.components.size(),{},1);
        reject(0,{},0);
        reject(0,{-1,0},-1);
        reject(0,{-1,0},4);
        QVERIFY(pt::transformComponentGeometry(board,0,{0,-150},1));
        QCOMPARE(board.texts[0].position.x(),qreal(1000000));
        QCOMPARE(board.components[0].commentLabel.position.y(),qreal(-1000000));
    }

    void emptyAndKeywordTextAreNotControlRecords() {
        const auto result = pt::LegacyPcbReader::parse(wrap(
            "FS\n0 0 10 0 1 7\n\nFS\n0 0 10 0 1 7\nFT\n"));
        QVERIFY2(result.succeeded(),qPrintable(result.error));
        QCOMPARE(result.document->texts.size(),2);
        QCOMPARE(result.document->recordCounts.value(QStringLiteral("FT")),0);
        QCOMPARE(result.document->texts[1].value,QStringLiteral("FT"));
    }

    void rejectsMalformedRecords_data() {
        QTest::addColumn<QByteArray>("records");
        QTest::newRow("unknown") << QByteArray("UNKNOWN\nGND\n");
        QTest::newRow("bad-number") << QByteArray("FT\n0 0 bad 10 1 1\n");
        QTest::newRow("bad-count") << QByteArray("FT\n0 0 10 10 1 1 9 10\n");
        QTest::newRow("integer-overflow") << QByteArray("FT\n99999999999999 0 10 10 1 1\n");
        QTest::newRow("coordinate-limit") << QByteArray("FT\n1000001 0 10 10 1 1\n");
        QTest::newRow("negative-width") << QByteArray("FT\n0 0 10 10 -1 1\n");
        QTest::newRow("bad-layer") << QByteArray("FT\n0 0 10 10 1 14\n");
        QTest::newRow("bad-quadrant") << QByteArray("FA\n0 0 10 16 1 7\n");
        QTest::newRow("pad-shape") << QByteArray("FP\n0 0 10 10 5 0 1 1\n1\n");
        QTest::newRow("drill-too-big") << QByteArray("FP\n0 0 10 10 1 12 1 13\n1\n");
        QTest::newRow("missing-text") << QByteArray("FS\n0 0 10 0 1 7\n");
        QTest::newRow("invalid-rotation") << QByteArray("FS\n0 0 10 5 1 7\nText\n");
        QTest::newRow("unmatched-component") << QByteArray("ENDCOMP\n");
        QTest::newRow("wrong-scope") << QByteArray("CT\n0 0 10 10 1 7\n");
        QTest::newRow("degenerate-fill") << QByteArray("FF\n0 0 0 20 1\n");
    }
    void rejectsMalformedRecords() {
        QFETCH(QByteArray,records);
        const auto result = pt::LegacyPcbReader::parse(wrap(records));
        QVERIFY(!result.succeeded()); QVERIFY(!result.document); QVERIFY(!result.error.isEmpty());
    }

    void preservesLineNumbersAndRejectsUnclosedComponents() {
        const auto result = pt::LegacyPcbReader::parse(wrap("FT\n0 0 1 1 abc 7\n"));
        QVERIFY(result.error.contains(QStringLiteral("第 3 行")));
        const auto unclosed = pt::LegacyPcbReader::parse(wrap(
            "COMP\nU1\nDIP\nV\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 1 1 2\n"));
        QVERIFY(!unclosed.succeeded());
    }

    void readOnlyInputAndUnsupportedEncodingAreExplicit() {
        QTemporaryDir directory;
        const auto path=directory.filePath(QStringLiteral("只读板图.PCB"));
        const auto bytes=wrap(QByteArray("FS\n0 0 10 0 1 7\n") + QByteArray::fromHex("82") + '\n');
        QFile file(path); QVERIFY(file.open(QIODevice::WriteOnly)); file.write(bytes); file.close();
        const auto result=pt::LegacyPcbReader::readFile(path);
        QVERIFY2(result.succeeded(),qPrintable(result.error));
        QVERIFY(result.document->warnings.join('\n').contains(QStringLiteral("非 ASCII")));
        QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(),bytes);
    }

    void rendererRespectsLayersAndDrillHoles() {
        pt::BoardDocument board;
        board.pads.append({{0,0},60,60,1,20,1,13,QStringLiteral("1")});
        board.tracks.append({{-80,60},{80,60},10,1});
        const QColor background(26,30,35);
        const auto image=render(board,{1,13});
        QCOMPARE(image.pixelColor(120,120),background);
        QCOMPARE(image.pixelColor(140,120),pt::layerColor(13));
        QCOMPARE(image.pixelColor(120,60),pt::layerColor(1));
        const auto hidden=render(board,{});
        QCOMPARE(hidden.pixelColor(140,120),background);
        QCOMPARE(hidden.pixelColor(120,60),background);
    }

    void arcQuadrantUsesYUpCoordinates() {
        pt::BoardDocument board;
        board.arcs.append({{0,0},60,1,8,7});
        const auto image=render(board,{7});
        QCOMPARE(image.pixelColor(162,78),pt::layerColor(7));
        QCOMPARE(image.pixelColor(162,162),QColor(26,30,35));
        QCOMPARE(image.pixelColor(78,78),QColor(26,30,35));
    }

    void canvasFitsCoordinatesAndClearsOnClose() {
        auto board=std::make_shared<pt::BoardDocument>();
        board->tracks.append({{0,0},{1000,500},10,1});
        pt::BoardCanvas canvas; canvas.resize(800,600); canvas.setDocument(board);
        const auto center=canvas.boardToScreen(QPointF(500,250));
        QVERIFY((center-QPointF(canvas.rect().center())).manhattanLength()<1);
        QVERIFY(canvas.boardToScreen({0,500}).y()<canvas.boardToScreen({0,0}).y());
        canvas.setLayerVisible(1,false); QVERIFY(!canvas.layerVisible(1));
        canvas.setDocument(nullptr); QVERIFY(!canvas.document());
    }

    void navigationDropsStaleDocumentAfterSynchronousSelection_data() {
        QTest::addColumn<bool>("component");
        QTest::addColumn<int>("stage");
        QTest::newRow("primitive-selection") << false << 0;
        QTest::newRow("component-selection") << true << 0;
        QTest::newRow("primitive-center") << false << 1;
        QTest::newRow("component-center") << true << 1;
        QTest::newRow("primitive-publish") << false << 2;
        QTest::newRow("component-publish") << true << 2;
    }

    void navigationDropsStaleDocumentAfterSynchronousSelection() {
        QFETCH(bool,component);
        QFETCH(int,stage);
        auto original=std::make_shared<pt::BoardDocument>();
        original->tracks.append({{100,100},{200,200},10,1});
        original->tracks.append({{300,300},{400,400},10,1});
        original->components.append({QStringLiteral("U1"),{}, {},{100,100},0});
        original->tracks.last().source.component=0;
        original->tracks.append({{500,500},{600,600},10,1});
        original->tracks.last().source.component=0;
        auto replacement=std::make_shared<pt::BoardDocument>();
        replacement->tracks.append({{-500,-500},{-400,-400},10,1});
        replacement->components.append({QStringLiteral("U2"),{}, {},{-500,-500},0});
        replacement->tracks.last().source.component=0;
        pt::BoardCanvas canvas;
        canvas.resize(700,500);
        canvas.setDocument(original);
        auto replace=[&]{canvas.setDocument(replacement);};
        QMetaObject::Connection reentry;
        if(stage==1)reentry=connect(&canvas,&pt::BoardCanvas::viewChanged,&canvas,replace,Qt::SingleShotConnection);
        else if(stage==0)reentry=connect(&canvas,&pt::BoardCanvas::selectionChanged,&canvas,replace,Qt::SingleShotConnection);
        else {int notifications=0;reentry=connect(&canvas,&pt::BoardCanvas::selectionChanged,&canvas,[&]{if(++notifications==2)replace();});}
        const bool focused=component?canvas.focusComponent(0):canvas.focusPrimitive({pt::PrimitiveKind::Track,1});
        QVERIFY(!focused);
        QCOMPARE(canvas.document(),replacement.get());
        QVERIFY(!canvas.selection() && !canvas.focusedComponent());
        QVERIFY((canvas.boardToScreen(replacement->bounds().center()-QPointF(0,0))-QPointF(canvas.rect().center())).manhattanLength()<1);
        QObject::disconnect(reentry);
        QVERIFY(canvas.focusPrimitive({pt::PrimitiveKind::Track,0}));
        QCOMPARE(canvas.selection()->index,0);
    }

    void renderBlocksPreserveLayersDrillsAndOrder() {
        auto b=std::make_shared<pt::BoardDocument>();
        for (int i=0;i<5027;++i) {
            const QPointF center((i%96)*23-950,(i/96)*25-625);
            b->pads.append({center,17+i%5,19,1+i%4,9,0,i%3?13:6});
            b->tracks.append({center,center+QPointF(30,25),3+i%4,i%2?1:6});
        }
        b->texts.append({{20,10},30,1,3,7,true,QStringLiteral("R54")});
        b->fills.append({QRectF(-100,-90,240,160),6});
        b->vias.append({{5,7},30,16});
        b->arcs.append({{-20,0},90,7,7,1});
        // 末块只有远端图元，最后一条线穿过视口；孔也可能大于外形。
        for (int i=5027;i<5055;++i) b->pads.append({{2000,2000},12,12,1,4,0,1});
        b->pads.append({{160,0},10,10,1,140,0,1});
        b->tracks.append({{-2000,1},{2000,1},3,1});
        pt::BoardRenderIndex index;
        auto compare=[&](const QSet<int>& layers,qreal ratio,QPointF offset) {
            auto paint=[&](bool indexed) {
                QImage image(320,240,QImage::Format_ARGB32_Premultiplied);
                image.setDevicePixelRatio(ratio);
                image.fill(QColor(26,30,35));
                QPainter painter(&image);
                painter.setWindow(0,0,320/ratio,240/ratio);
                painter.setViewport(painter.window());
                painter.translate(offset);
                painter.scale(1.25,-1.25);
                if (indexed) index.draw(painter,layers);
                else pt::drawBoard(painter,*b,layers);
                painter.end();
                return image;
            };
            QCOMPARE(paint(true),paint(false));
        };
        index.setDocument(b);
        compare({1,6,7,13},1,{160.25,120.75});
        compare({6,7},1.25,{50.5,80.25});
        compare({1,13},2,{-420.25,505.5});
        auto next=std::make_shared<pt::BoardDocument>(*b);
        next->tracks[0]={{-120,-12},{40,-60},11,13};
        next->pads[0].center={25,45};
        b=next;
        index.setDocument(b);
        compare({6,13},1.25,{120.25,105.5});
        index.setDocument({});
        b=std::make_shared<pt::BoardDocument>();
        compare({1,6,7,13},1,{160,120});
    }

    void largeCanvasMatchesDirectPainting() {
        auto board=std::make_shared<pt::BoardDocument>();
        for (int i=0;i<5000;++i)
            board->pads.append({{qreal((i%100)*40),qreal((i/100)*40)},32,28,1+i%4,12,0,13});
        board->tracks.append({{0,1000},{3960,1000},24,1});
        board->vias.append({{2000,1000},40,10});
        board->fills.append({QRectF(0,0,120,120),6});
        auto directBoard=std::make_shared<pt::BoardDocument>(*board);
        // 层 6 全程隐藏；改用不绘制的文字走直绘路径，保持图元数和板框不变。
        directBoard->fills.clear();
        directBoard->texts.append({{100,100},10,0,1,6,false,QStringLiteral("X")});
        QCOMPARE(directBoard->bounds(),board->bounds());
        pt::BoardCanvas cached, direct;
        auto both=[&](auto apply) {
            apply(cached); apply(direct);
            const auto expected=direct.grab().toImage();
            QVERIFY(!expected.isNull());
            QCOMPARE(cached.grab().toImage(),expected);
        };
        cached.setDocument(board);
        direct.setDocument(directBoard);
        both([](auto& c){ c.resize(777,581); c.setLayerVisible(6,false); });
        both([](auto& c){ c.setNetPads({50,2540,3542}); });
        both([](auto& c){ c.setNetPads({}); c.setGridVisible(false); });
        both([](auto& c){ c.zoomIn(); });
        both([](auto& c){ c.centerOn({1133.25,858.75}); });
        both([](auto& c){ c.setLayerVisible(13,false); });
        both([](auto& c){ c.setLayerVisible(13,true); c.resize(853,601); });
        both([](auto& c){ c.resetView(); });
        auto edit=[](const auto& original) {
            auto next=std::make_shared<pt::BoardDocument>(*original);
            next->tracks[0].start.setY(1700);
            return next;
        };
        cached.setDocument(edit(board),true);
        direct.setDocument(edit(directBoard),true);
        both([](auto& c){ c.setTrackPlacementPreview(true,12,1,QPointF(100,100),QPointF(3500,1600)); });
        both([](auto& c){ c.setTrackPlacementPreview(false); });
        both([](auto& c){ c.setDocument({}); });
    }

    void layerCheckboxFollowsMouseAndPanelCanBeRestored() {
        pt::MainWindow window; window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        auto* layers=window.findChild<QListWidget*>(QStringLiteral("layerList"));
        auto* dock=window.findChild<QDockWidget*>(QStringLiteral("layerDock"));
        const auto rect=layers->visualItemRect(layers->item(0));
        QVERIFY(canvas->layerVisible(1));
        QStyleOptionViewItem option;
        option.initFrom(layers->viewport());
        option.rect=rect;
        option.features=QStyleOptionViewItem::HasCheckIndicator;
        option.checkState=Qt::Checked;
        const QRect indicator=layers->style()->subElementRect(QStyle::SE_ItemViewItemCheckIndicator,&option,layers);
        QVERIFY(indicator.isValid());
        QTest::mouseClick(layers->viewport(),Qt::LeftButton,Qt::NoModifier,indicator.center());
        QVERIFY(!canvas->layerVisible(1));
        dock->hide(); QVERIFY(dock->isHidden());
        window.findChild<QAction*>(QStringLiteral("setup.layers"))->trigger();
        QVERIFY(!dock->isHidden());
    }

    void asynchronousOpenAndCloseCannotRestoreStaleBoard() {
        QTemporaryDir directory;
        const auto path=directory.filePath(QStringLiteral("async.pcb"));
        QFile file(path); QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(wrap("FT\n0 0 100 100 10 1 1\n")); file.close();
        pt::MainWindow window;
        QSignalSpy finished(&window,&pt::MainWindow::boardLoadFinished);
        window.requestOpenFile(path);
        QTRY_COMPARE(finished.size(),1);
        QVERIFY(finished.at(0).at(0).toBool());
        auto* canvas=window.findChild<pt::BoardCanvas*>(); QVERIFY(canvas->document());
        QTRY_VERIFY(window.findChildren<QFutureWatcherBase*>().isEmpty());
        window.requestOpenFile(path);
        auto* pending = window.findChild<QFutureWatcherBase*>(QString(), Qt::FindDirectChildrenOnly);
        QVERIFY(pending);
        QSignalSpy delivered(pending, &QFutureWatcherBase::finished);
        QSignalSpy destroyed(pending, &QObject::destroyed);
        window.findChild<QAction*>(QStringLiteral("file.close"))->trigger();
        QVERIFY(window.findChild<QAction*>(QStringLiteral("file.open"))->isEnabled());
        QVERIFY(!canvas->document());
        // 打开动作恢复并不表示原后台读取已结束，临时输入须保留到原 watcher 回收。
        QTRY_COMPARE(destroyed.size(), 1);
        QCOMPARE(delivered.size(), 1);
        QVERIFY(!canvas->document());
        QCOMPARE(finished.size(),1);
    }

    void windowSharesLayersAndRejectsPartialBoards() {
        QTemporaryDir directory;
        const auto path=directory.filePath(QStringLiteral("board.pcb"));
        QFile file(path); QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(wrap("FT\n0 0 100 100 10 1\n")); file.close();
        pt::MainWindow window;
        QVERIFY(window.inspectFile(path));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        QVERIFY(canvas->document()); QCOMPARE(canvas->document()->tracks.size(),1);
        auto* layers=window.findChild<QListWidget*>(QStringLiteral("layerList"));
        layers->item(0)->setCheckState(Qt::Unchecked); QVERIFY(!canvas->layerVisible(1));
        QVERIFY(file.open(QIODevice::WriteOnly)); file.write(wrap("NETDEF\nGND\n")); file.close();
        QVERIFY(!window.inspectFile(path)); QVERIFY(canvas->document());
        QCOMPARE(canvas->document()->tracks.size(),1);
        QVERIFY(!window.findChild<QAction*>(QStringLiteral("file.save"))->isEnabled());
    }
};
QTEST_MAIN(PcbTests)
#include "PcbTests.moc"

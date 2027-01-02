#include "application/BoardAutomation.h"
#include "PadPairFixture.h"
#include "application/RoutePreviewController.h"
#include "application/PadPairController.h"
#include "geometry/CopperConnectivity.h"
#include "geometry/StudioClearance.h"
#include "geometry/StudioDrc.h"
#include "geometry/StudioPlane.h"
#include "geometry/StudioGerberView.h"
#include "geometry/StudioStack.h"
#include "geometry/StudioRouter.h"
#include "application/StudioBoard.h"
#include "io/NewFile.h"
#include "application/BoardEditSession.h"
#include "application/ComponentMovePreflight.h"
#include "io/LegacyPcbWriter.h"
#include "io/LegacyPcbReader.h"
#include "io/LegacyNetlistReader.h"
#include "ui/MainWindow.h"
#include "ui/NetlistBrowser.h"
#include "ui/BoardCanvas.h"
#include <QAction>
#include <QFile>
#include <QFutureWatcher>
#include <QMenu>
#include <QListWidget>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QLineEdit>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QProcess>
#include <QStandardPaths>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QtTest/QTest>
#include <algorithm>
#include <array>
#include <cmath>

namespace {
pt::BoardDocument board(int layer=1,int shape=2,int drill=0) {
    pt::BoardDocument result;
    result.components.append({QStringLiteral("U1"),{},{},{},0});
    result.components.append({QStringLiteral("U2"),{},{},{},0});
    result.pads.append({{0,0},40,40,shape,drill,1,layer,QStringLiteral("1"),{0,0}});
    result.pads.append({{200,0},40,40,shape,drill,1,layer,QStringLiteral("1"),{0,1}});
    return result;
}
pt::Netlist netlist() {
    pt::Netlist result;result.nets.append({QStringLiteral("A"),{{QStringLiteral("U1-1"),1},{QStringLiteral("U2-1"),2}},1,{}});return result;
}
QByteArray pcbBytes() {
    return "PCB FILE 4\nCOMP\nU1\nDIP\nV\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2\nCP\n0 0 40 40 2 0 1 1\n1\nENDCOMP\n"
           "COMP\nU2\nDIP\nV\n200 0 10 0 1 7\n200 0 10 0 1 7\n200 0 2 2 2\nCP\n200 0 40 40 2 0 1 1\n1\nENDCOMP\nFT\n0 0 200 0 10 1\nENDPCB\n";
}
QByteArray netBytes() { return "(\nA\nU1-1\nU2-1\n)\n"; }
QByteArray rotationPreflightPcb(int fixedY = 109) {
    QByteArray bytes = "PCB FILE 4\nCOMP\nU1\nDIP\nV\n200 @Y@ 10 0 1 7\n200 @Y@ 10 0 1 7\n200 @Y@ 2 2 2\n"
                       "CP\n200 @Y@ 20 20 2 0 1 1\n1\nENDCOMP\n"
                       "COMP\nU2\nDIP\nV\n200 0 10 0 1 7\n200 0 10 0 1 7\n200 0 2 2 2\n"
                       "CP\n260 0 80 20 2 0 1 1\n1\nENDCOMP\nENDPCB\n";
    return bytes.replace("@Y@", QByteArray::number(fixedY));
}
QByteArray crossNetBoard(int dx,int dy,int secondLayer=1) {
    QByteArray data="PCB FILE 4\n";
    const auto addPad=[&](int id,int x,int y,int layer) {
        data+="COMP\nU"+QByteArray::number(id)+"\nDIP\nV\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2\nCP\n";
        data+=QByteArray::number(x)+' '+QByteArray::number(y)+" 2000 2000 1 0 1 "+QByteArray::number(layer)+"\n1\nENDCOMP\n";
    };
    addPad(1,-100,0,1); addPad(2,dx,dy,secondLayer);
    addPad(3,0,0,1); addPad(4,dx+100,dy,secondLayer);
    return data+"NETDEF\nZ\n(\nU1-1\nU3-1\n)\nNETDEF\nA\n(\nU2-1\nU4-1\n)\nENDPCB\n";
}
void verifyComponentPlanNotApplied(pt::BoardEditSession& session, const std::shared_ptr<const pt::Netlist>& network,
                                   const pt::ComponentMovePreflight& plan) {
    const auto before = session.document();
    const auto revision = session.revision();
    const bool canUndo = session.canUndo(), canRedo = session.canRedo(), dirty = session.dirty();
    QString error;
    QVERIFY(!plan.apply(session, network, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(session.document() == before);
    QCOMPARE(session.revision(), revision);
    QCOMPARE(session.canUndo(), canUndo);
    QCOMPARE(session.canRedo(), canRedo);
    QCOMPARE(session.dirty(), dirty);
}
}
class CopperTests final:public QObject {
    Q_OBJECT
private slots:
    void trackContinue_data() {
        QTest::addColumn<QByteArray>("scenario");
        for (const auto* row:{"forward","reverse","turn","reverse-turn","bottom","middle","branch","cross","overlap","unowned","outside","incompatible",
            "same-group","third","back-source","end-overlap","other-segment","forged-line","forged-pin","stale","switch-net","rules","history"})
            QTest::newRow(row)<<QByteArray(row);
    }
    void trackContinue() {
        QFETCH(QByteArray,scenario);const int layer=scenario=="bottom" ? 6 : 1;
        auto bytes=pt::test::trackContinueBoard(layer);
        if (scenario=="branch") bytes.replace("ENDPCB","FT\n600 500 600 700 12 1\nENDPCB");
        if (scenario=="cross") bytes.replace("ENDPCB","FT\n600 300 600 700 12 1\nENDPCB");
        if (scenario=="overlap") bytes.replace("ENDPCB","FT\n500 500 600 500 12 1\nENDPCB");
        if (scenario=="unowned") bytes.replace("300 500 600 500 12 1","450 500 600 500 12 1");
        if (scenario=="outside") bytes.replace("300 500 600 500 12 1","300 500 2100 500 12 1");
        if (scenario=="incompatible") bytes.replace("900 500 100 100 2 0 0 1","900 500 100 100 2 0 0 6");
        if (scenario=="third") bytes.replace("1500 500","750 500");
        if (scenario=="other-segment") bytes.replace("ENDPCB","FT\n300 500 700 450 12 1\nENDPCB");
        const auto input=pt::LegacyPcbReader::parse(bytes);QVERIFY(input.succeeded());
        const auto network=pt::LegacyNetlistReader::parse(pt::test::padPairNet()).netlist;
        pt::BoardEditSession session;session.reset(input.document);const auto original=session.document();const auto revision=session.revision();
        auto pair=pt::BoardAutomation(session,network).manualPair();QVERIFY2(pair.error().isEmpty(),qPrintable(pair.error()));
        const QSet<int> visible{1,6,13};const bool reverse=scenario.startsWith("reverse") || scenario=="end-overlap";
        QString why;
        if (reverse) { QVERIFY(pair.select(1,visible).isEmpty());why=pair.pick({600,500},visible,true); }
        else why=pair.pick(scenario=="middle" ? QPointF(450,500) : scenario=="outside" ? QPointF(2100,500) : QPointF(600,500),visible,true);
        const bool selectionReject=QList<QByteArray>{"middle","branch","cross","overlap","unowned","outside"}.contains(scenario);
        if (selectionReject) { QVERIFY(!why.isEmpty());QCOMPARE(session.document(),original);QCOMPARE(session.revision(),revision);return; }
        QVERIFY2(why.isEmpty(),qPrintable(why));
        QVERIFY(pair.description().contains(QStringLiteral("自由线端")) && pair.description().contains(QStringLiteral("铜组")));
        if (!reverse) why=pair.select(scenario=="same-group" ? 0 : 1,visible);
        if (scenario=="same-group" || scenario=="incompatible") { QVERIFY(!why.isEmpty());QVERIFY(!session.dirty());return; }
        QVERIFY2(why.isEmpty(),qPrintable(why));
        auto preview=pt::RoutePreviewController::prepare(pair);QVERIFY2(preview.active(),qPrintable(preview.error()));
        const auto target=reverse ? QPointF(600,500) : QPointF(900,500);
        QCOMPARE(preview.snapped(target+QPointF(1,1),10),target);
        if (scenario.contains("turn")) {
            QVERIFY(preview.append(reverse ? QPointF(900,250) : QPointF(600,250)).isEmpty());
            QVERIFY(preview.append(reverse ? QPointF(600,250) : QPointF(900,250)).isEmpty());
            QVERIFY(preview.back());QVERIFY(preview.append(reverse ? QPointF(600,250) : QPointF(900,250)).isEmpty());
        }
        if (scenario=="back-source") QVERIFY(preview.append({450,500}).isEmpty());
        if (scenario=="end-overlap") { QVERIFY(preview.append({900,250}).isEmpty());QVERIFY(preview.append({450,250}).isEmpty());QVERIFY(preview.append({450,500}).isEmpty()); }
        if (scenario=="other-segment") { QVERIFY(preview.append({700,400}).isEmpty());QVERIFY(preview.append({900,400}).isEmpty()); }
        const auto endWhy=preview.append(target);
        auto candidate=preview.candidate();
        if (scenario=="forged-line") candidate.firstEndpoint->width=20;
        if (scenario=="forged-pin") candidate.first=2;
        pt::DrcRules rules;if (scenario=="rules") rules.width=13;
        const auto plan=pt::BoardAutomation(session,network).manualRoute(candidate,rules);
        const bool reject=QList<QByteArray>{"third","back-source","end-overlap","other-segment","forged-line","forged-pin","rules"}.contains(scenario);
        if (reject) { QVERIFY(!plan.preview());QCOMPARE(session.document(),original);QCOMPARE(session.revision(),revision);QVERIFY(!session.canUndo());return; }
        QVERIFY2(endWhy.isEmpty(),qPrintable(endWhy));QVERIFY2(plan.preview(),qPrintable(plan.report()));
        QString error;
        if (scenario=="switch-net") {
            const auto other=pt::LegacyNetlistReader::parse(pt::test::padPairNet().replace("\nA\n","\nOTHER\n")).netlist;
            QVERIFY(!plan.apply(session,other,&error));QCOMPARE(session.document(),original);return;
        }
        if (scenario=="stale") { session.reset(input.document);const auto current=session.document();const auto rev=session.revision();QVERIFY(!plan.apply(session,network,&error));QCOMPARE(session.document(),current);QCOMPARE(session.revision(),rev);return; }
        QVERIFY2(plan.apply(session,network,&error),qPrintable(error));QCOMPARE(session.revision(),revision+1);
        QTemporaryDir dir;QVERIFY(dir.isValid());
        const auto output=[&](const QString& name) { return pt::LegacyPcbWriter::saveRecordCopy(dir.filePath(name),session,session.revision(),network.get()); };
        auto expected=bytes;QByteArray addition;
        for (qsizetype i=1;i<candidate.vertices.size();++i) {
            const auto a=candidate.vertices[i-1],b=candidate.vertices[i];
            addition+="FT\r\n"+QByteArray::number(qint64(a.x()))+' '+QByteArray::number(qint64(a.y()))+' '+QByteArray::number(qint64(b.x()))+' '+QByteArray::number(qint64(b.y()))+" 12 "+QByteArray::number(layer)+"\r\n";
        }
        expected.insert(expected.indexOf("ENDPCB"),addition);
        const auto saved=output("first.pcb");QVERIFY2(saved.succeeded(),qPrintable(saved.error));QCOMPARE(saved.bytes,expected);
        const auto once=session.document();
        pt::ManualRouteCandidate second{once,network,3,4,1,layer,{{900,1000},{1500,1000}},true};
        const auto secondPlan=pt::BoardAutomation(session,network).manualRoute(second);QVERIFY2(secondPlan.preview(),qPrintable(secondPlan.report()));
        QVERIFY(secondPlan.apply(session,network,&error));
        auto both=expected;both.insert(both.indexOf("ENDPCB"),"FT\r\n900 1000 1500 1000 12 "+QByteArray::number(layer)+"\r\n");
        QCOMPARE(output("both.pcb").bytes,both);
        QVERIFY(session.undo());QCOMPARE(output("undo-second.pcb").bytes,expected);QVERIFY(session.canRedo());
        QVERIFY(!plan.apply(session,network,&error));QVERIFY(session.canRedo());QCOMPARE(output("failed.pcb").bytes,expected);
        QVERIFY(session.undo());QCOMPARE(pt::LegacyPcbWriter::prepare(*session.original(),*session.document()).bytes,bytes);
        QVERIFY(session.redo());QCOMPARE(output("redo-first.pcb").bytes,expected);
        QVERIFY(session.redo());QCOMPARE(output("redo-both.pcb").bytes,both);
        const auto reopen=pt::LegacyPcbReader::readFile(dir.filePath("both.pcb"));QVERIFY(reopen.succeeded());
        const auto reload=pt::LegacyNetlistReader::parse(network->sourceBytes).netlist;
        const auto own=pt::copperOwnership(*reopen.document,*reload);QVERIFY(own.error.isEmpty());
        QCOMPARE(own.padGroups.value(0),own.padGroups.value(1));QVERIFY(own.padGroups.value(0)!=own.padGroups.value(2));
        QCOMPARE(own.padGroups.value(3),own.padGroups.value(4));QCOMPARE(input.document->sourceBytes,bytes);
    }
    void manualRouteSequence_data() {
        QTest::addColumn<QByteArray>("scenario");
        for (const auto* row:{"top","bottom","same-net"}) QTest::newRow(row)<<QByteArray(row);
    }
    void manualRouteSequence() {
        QFETCH(QByteArray,scenario);
        auto bytes=pt::test::padPairBoard();const int layer=scenario=="bottom" ? 6 : 1;
        if (layer==6) bytes.replace("100 100 2 0 0 1","100 100 2 0 0 6");
        const auto input=pt::LegacyPcbReader::parse(bytes);QVERIFY(input.succeeded());
        const auto network=pt::LegacyNetlistReader::parse(pt::test::manualSequenceNet(scenario=="same-net")).netlist;
        pt::BoardEditSession session;session.reset(input.document);const auto revision=session.revision();
        const auto original=session.document();QString error;
        const auto output=[&](const QString& name) {
            return pt::LegacyPcbWriter::saveRecordCopy(name,session,session.revision(),network.get());
        };
        QTemporaryDir dir;QVERIFY(dir.isValid());
        pt::ManualRouteCandidate first{session.document(),network,0,1,0,layer,{{300,500},{900,500}},true};
        const auto plan1=pt::BoardAutomation(session,network).manualRoute(first);QVERIFY2(plan1.preview(),qPrintable(plan1.report()));
        QVERIFY2(plan1.apply(session,network,&error),qPrintable(error));QCOMPARE(session.revision(),revision+1);
        const auto once=session.document();QCOMPARE(once->sourceBytes,bytes);
        auto firstBytes=bytes;firstBytes.insert(firstBytes.indexOf("ENDPCB"),"FT\r\n300 500 900 500 12 "+QByteArray::number(layer)+"\r\n");
        const auto saved1=output(dir.filePath("first.pcb"));QVERIFY2(saved1.succeeded(),qPrintable(saved1.error));QCOMPARE(saved1.bytes,firstBytes);
        // 快照保留冻结来源字节；第二次必须以受核对的当前记录重建，而不是把它误当原件字节。
        pt::ManualRouteCandidate second{once,network,3,4,scenario=="same-net" ? 0 : 1,layer,{{900,1000},{1500,1000}},true};
        const auto plan2=pt::BoardAutomation(session,network).manualRoute(second);
        QVERIFY2(plan2.preview(),qPrintable(plan2.report()));
        QVERIFY(!plan1.apply(session,network,&error));QCOMPARE(session.document(),once);QCOMPARE(session.revision(),revision+1);
        const auto wrong=pt::LegacyNetlistReader::parse(pt::test::padPairNet().replace("\nA\n","\nOTHER\n")).netlist;
        auto wrongCandidate=second;wrongCandidate.network=wrong;
        const auto wrongPlan=pt::BoardAutomation(session,wrong).manualRoute(wrongCandidate);
        QVERIFY(!wrongPlan.preview() && !wrongPlan.apply(session,wrong,&error));QVERIFY(!plan2.apply(session,wrong,&error));
        QCOMPARE(session.document(),once);QCOMPARE(session.revision(),revision+1);
        auto stale=second;stale.board=original;QVERIFY(!pt::BoardAutomation(session,network).manualRoute(stale).preview());
        // 伪造当前几何而保留来源／修订不能绕过既有记录对照。
        auto* mutableBoard=const_cast<pt::BoardDocument*>(once.get());const auto oldEnd=mutableBoard->tracks.last().end;
        mutableBoard->tracks.last().end+=QPointF(25,0);
        const auto forged=pt::BoardAutomation(session,network).manualRoute(second);
        mutableBoard->tracks.last().end=oldEnd;QVERIFY(!forged.preview());
        QVERIFY2(plan2.apply(session,network,&error),qPrintable(error));QCOMPARE(session.revision(),revision+2);
        auto bothBytes=firstBytes;bothBytes.insert(bothBytes.indexOf("ENDPCB"),"FT\r\n900 1000 1500 1000 12 "+QByteArray::number(layer)+"\r\n");
        const auto saved2=output(dir.filePath("both.pcb"));QVERIFY2(saved2.succeeded(),qPrintable(saved2.error));QCOMPARE(saved2.bytes,bothBytes);
        const auto air=pt::planAirwires(*session.document(),*network);QVERIFY(air.error.isEmpty());
        QCOMPARE(air.edges.size(),pt::planAirwires(*original,*network).edges.size()-2);
        session.markSaved();QVERIFY(!session.dirty());
        QVERIFY(session.undo());QCOMPARE(output(dir.filePath("undo-second.pcb")).bytes,firstBytes);QVERIFY(session.dirty() && session.canRedo());
        const auto undoRevision=session.revision();const auto undoDocument=session.document();
        QVERIFY(!plan1.apply(session,network,&error) && !plan2.apply(session,network,&error));
        QCOMPARE(session.document(),undoDocument);QCOMPARE(session.revision(),undoRevision);QVERIFY(session.canRedo());
        QVERIFY(session.undo());QCOMPARE(session.document()->tracks.size(),original->tracks.size());QVERIFY(!session.canUndo() && session.canRedo());
        QCOMPARE(pt::LegacyPcbWriter::prepare(*session.original(),*session.document()).bytes,bytes);
        QVERIFY(session.redo());QCOMPARE(output(dir.filePath("redo-first.pcb")).bytes,firstBytes);QVERIFY(session.dirty());
        QVERIFY(session.redo());QCOMPARE(output(dir.filePath("redo-both.pcb")).bytes,bothBytes);QVERIFY(!session.dirty());
        QCOMPARE(session.revision(),revision+6);QVERIFY(!session.canRedo());
        const auto reopened=pt::LegacyPcbReader::readFile(dir.filePath("both.pcb"));QVERIFY(reopened.succeeded());
        QCOMPARE(reopened.document->sourceBytes,bothBytes);
        const auto reloaded=pt::LegacyNetlistReader::parse(network->sourceBytes).netlist;
        const auto ownership=pt::copperOwnership(*reopened.document,*reloaded);QVERIFY(ownership.error.isEmpty());
        QCOMPARE(ownership.padGroups.value(0),ownership.padGroups.value(1));QCOMPARE(ownership.padGroups.value(3),ownership.padGroups.value(4));
        QVERIFY(ownership.padGroups.value(0)!=ownership.padGroups.value(3));QCOMPARE(input.document->sourceBytes,bytes);
    }
    void manualRouteCommit_data() {
        QTest::addColumn<QByteArray>("scenario");
        for (const auto* row:{"legal","bottom","third-bypass","third-touch","last-conflict","unowned","hidden-unknown",
            "fractional","angle","self-cross","zero","unfinished","forged-complete","forged-start","forged-net","forged-layer",
            "forged-board","forged-network","changed-net-bytes","width","rules","edge","keepout","size-exact","size-one-short",
            "capacity-exact","capacity-one-short","stale-revision","switch-net","double-apply","redo-branch","checkpoint","other-net-preserved","forged-preview"})
            QTest::newRow(row)<<QByteArray(row);
    }
    void manualRouteCommit() {
        QFETCH(QByteArray,scenario);
        auto bytes=pt::test::routeRuleBoard(scenario=="third-bypass" || scenario=="third-touch" ? QByteArray("third") : QByteArray("legal"));
        if (scenario=="other-net-preserved") bytes.replace("ENDPCB","FT\n900 1000 1500 1000 12 1\nENDPCB");
        if (scenario=="bottom") bytes.replace("100 100 2 0 0 1","100 100 2 0 0 6");
        if (scenario=="last-conflict") bytes.replace("ENDPCB","FT\n900 350 1500 1000 20 1\nENDPCB");
        if (scenario=="unowned") bytes.replace("ENDPCB","FT\n600 500 700 500 20 1\nENDPCB");
        if (scenario=="hidden-unknown") bytes.replace("ENDPCB","FA\n600 1000 50 9 10 6\nENDPCB");
        if (scenario=="keepout") bytes.replace("ENDPCB","FF\n550 490 650 510 12\nENDPCB");
        if (scenario.startsWith("capacity-")) {
            QByteArray silk;for (int i=0;i<2038;++i) silk+="FT\n100 1200 200 1200 8 7\n";
            bytes.replace("ENDPCB",silk+"ENDPCB");
        }
        const QByteArray single="FT\r\n300 500 900 500 12 1\r\n";
        if (scenario.startsWith("size-")) bytes+=QByteArray(2*1024*1024-bytes.size()-single.size()+(scenario=="size-one-short" ? 1 : 0),' ');
        const auto input=pt::LegacyPcbReader::parse(bytes);QVERIFY2(input.succeeded(),qPrintable(input.error));
        const auto net=pt::LegacyNetlistReader::parse(pt::test::padPairNet());QVERIFY(net.succeeded());
        pt::BoardEditSession session;session.reset(input.document);
        pt::ManualRouteCandidate c{session.document(),net.netlist,0,1,0,scenario=="bottom" ? 6 : 1,{{300,500},{900,500}},true};
        if (scenario=="last-conflict") c.vertices={{300,500},{300,250},{900,250},{900,500}};
        if (scenario=="third-bypass") c.vertices={{300,500},{300,250},{900,250},{900,500}};
        if (scenario=="capacity-one-short") c.vertices={{300,500},{600,500},{900,500}};
        if (scenario=="fractional") c.vertices={{300,500},{600.5,500},{900,500}};
        if (scenario=="angle") c.vertices={{300,500},{600,625},{900,500}};
        if (scenario=="self-cross") c.vertices={{300,500},{700,500},{700,900},{500,900},{500,300},{900,500}};
        if (scenario=="zero") c.vertices={{300,500},{300,500},{900,500}};
        if (scenario=="unfinished") c.completed=false;
        if (scenario=="forged-complete") c.vertices.last()={600,500};
        if (scenario=="forged-start") c.vertices.first()={400,500};
        if (scenario=="forged-net") c.net=1;
        if (scenario=="forged-layer") c.layer=6;
        if (scenario=="forged-board") c.board=std::make_shared<pt::BoardDocument>(*c.board);
        if (scenario=="forged-network") c.network=std::make_shared<pt::Netlist>(*c.network);
        if (scenario=="changed-net-bytes") {
            auto copy=std::make_shared<pt::Netlist>(*net.netlist);copy->sourceBytes+="\n";c.network=copy;
        }
        if (scenario=="width") c.width=13;
        if (scenario=="edge") c.vertices={{300,500},{300,10},{900,10},{900,500}};
        pt::DrcRules rules;if (scenario=="rules") rules.width=13;
        const auto before=session.document();const auto rev=session.revision();
        const auto plan=pt::BoardAutomation(session,net.netlist).manualRoute(c,rules);
        const bool success=QList<QByteArray>{"legal","bottom","third-bypass","size-exact","capacity-exact","stale-revision",
            "switch-net","double-apply","redo-branch","checkpoint","other-net-preserved","forged-preview"}.contains(scenario);
        QCOMPARE(bool(plan.preview()),success);
        if (!success) { QVERIFY(!plan.report().isEmpty());QString error;QVERIFY(!plan.apply(session,net.netlist,&error));
            QCOMPARE(session.document(),before);QCOMPARE(session.revision(),rev);QVERIFY(!session.dirty() && !session.canUndo() && !session.canRedo());return; }
        if (scenario=="forged-preview") {
            const_cast<pt::BoardDocument*>(plan.preview().get())->sourceBytes+="\n";
            QString error;QVERIFY(!plan.apply(session,net.netlist,&error));QCOMPARE(session.document(),before);QCOMPARE(session.revision(),rev);return;
        }
        if (scenario=="stale-revision") {
            session.reset(input.document);QString error;QVERIFY(!plan.apply(session,net.netlist,&error));QVERIFY(!session.dirty());return;
        }
        if (scenario=="switch-net") {
            QString error;QVERIFY(!plan.apply(session,std::make_shared<pt::Netlist>(*net.netlist),&error));
            QCOMPARE(session.document(),before);QCOMPARE(session.revision(),rev);return;
        }
        auto expected=bytes;QByteArray addition;
        for (qsizetype i=1;i<c.vertices.size();++i) addition+="FT\r\n"+QByteArray::number(int(c.vertices[i-1].x()))+' '+QByteArray::number(int(c.vertices[i-1].y()))+' '
            +QByteArray::number(int(c.vertices[i].x()))+' '+QByteArray::number(int(c.vertices[i].y()))+" 12 "+QByteArray::number(c.layer)+"\r\n";
        expected.insert(expected.indexOf("ENDPCB"),addition);QCOMPARE(plan.preview()->sourceBytes,expected);
        QString error;QVERIFY2(plan.apply(session,net.netlist,&error),qPrintable(error));QCOMPARE(session.revision(),rev+1);
        QTemporaryDir outputDir;int outputIndex=0;
        const auto output=[&] {
            if (!session.hasRecordEdits()) return pt::LegacyPcbWriter::prepare(*session.original(),*session.document()).bytes;
            const auto saved=pt::LegacyPcbWriter::saveRecordCopy(outputDir.filePath(QString::number(++outputIndex)+".pcb"),session,session.revision(),net.netlist.get());
            QFile file(saved.filePath);return saved.succeeded() && file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
        };
        QCOMPARE(output(),expected);QVERIFY(session.dirty() && session.canUndo() && !session.canRedo());
        const auto air=pt::planAirwires(*session.document(),*net.netlist);QVERIFY(air.error.isEmpty());QCOMPARE(air.edges.size(),pt::planAirwires(*before,*net.netlist).edges.size()-1);
        if (scenario=="double-apply") { const auto doc=session.document();QVERIFY(!plan.apply(session,net.netlist,&error));QCOMPARE(session.document(),doc);QCOMPARE(session.revision(),rev+1); }
        session.markSaved();QVERIFY(!session.dirty());QVERIFY(session.undo());QCOMPARE(output(),bytes);QVERIFY(session.dirty() && session.canRedo());
        const auto undoDoc=session.document();const auto undoRev=session.revision();
        if (scenario=="redo-branch" || scenario=="checkpoint") {
            QVERIFY(!plan.apply(session,net.netlist,&error));QCOMPARE(session.document(),undoDoc);QCOMPARE(session.revision(),undoRev);
            auto rejected=c;rejected.board=undoDoc;rejected.vertices.last()={600,500};
            const auto fresh=pt::BoardAutomation(session,net.netlist).manualRoute(rejected);
            QVERIFY(!fresh.preview() && !fresh.apply(session,net.netlist,&error));
            QCOMPARE(session.document(),undoDoc);QCOMPARE(session.revision(),undoRev);QCOMPARE(output(),bytes);
            QVERIFY(session.canRedo() && session.dirty());
        }
        QVERIFY(session.redo());QCOMPARE(output(),expected);QVERIFY(!session.dirty());
        const auto reloaded=pt::LegacyPcbReader::parse(expected);QVERIFY(reloaded.succeeded());
        const auto pair=pt::PadPairController::prepare(reloaded.document,pt::LegacyNetlistReader::parse(pt::test::padPairNet()).netlist);
        QVERIFY2(pair.error().isEmpty(),qPrintable(pair.error()));QCOMPARE(input.document->sourceBytes,bytes);
    }
    void routeRules_data() {
        QTest::addColumn<QString>("scenario");
        for (const auto* tag:{"legal","bottom","through-endpoints","track-less","track-equal","track-greater",
            "pad-less","pad-equal","pad-greater","via-less","via-equal","via-greater","middle","end-cap","corner",
            "third","same-group-nonendpoint","hidden-via","opposite-layer","unowned","tangent","keepout","keepout-tangent",
            "edge-less","edge-equal","edge-greater","budget","elements","time","coverage","endpoint-proof","identity","width","no-segment","confirmed-and-hover","back-corrected"})
            QTest::newRow(tag)<<QString::fromLatin1(tag);
    }
    void routeRules() {
        QFETCH(QString,scenario);
        auto bytes=pt::test::routeRuleBoard(scenario.toLatin1());
        const auto parsed=pt::LegacyPcbReader::parse(bytes);QVERIFY(parsed.succeeded());
        auto b=std::make_shared<pt::BoardDocument>(*parsed.document);
        const auto net=pt::LegacyNetlistReader::parse(pt::test::padPairNet());QVERIFY(net.succeeded());
        const auto n=net.netlist;
        const int delta=scenario.endsWith("less") ? -1 : scenario.endsWith("greater") ? 1 : 0;
        if (scenario.startsWith("track-")) b->tracks.append({{550,526.0+delta},{700,526.0+delta},20,1});
        if (scenario.startsWith("pad-")) b->pads[3].center={600,566.0+delta};
        if (scenario.startsWith("via-")) b->vias.append({{600,536.0+delta},40,20,{}});
        if (scenario=="tangent") b->pads[2].center={600,556};
        if (scenario=="same-group-nonendpoint") b->tracks.append({{300,500},{600,500},20,1});
        if (scenario=="opposite-layer") b->tracks.append({{600,500},{900,1000},20,6});
        if (scenario=="end-cap") b->tracks.append({{620,500},{900,1000},20,1});
        if (scenario=="corner") b->tracks.append({{600,815},{900,1000},20,1});
        if (scenario=="keepout-tangent") b->fills.append({QRectF(550,506,100,40),12,{}});
        if (scenario=="bottom") for (auto& p:b->pads) p.layer=6;
        if (scenario=="through-endpoints") for (auto& p:b->pads) { p.layer=13;p.drill=20; }
        if (scenario=="coverage") b->tracks.append({{600,500},{700,500},20,1,42});
        pt::ManualRouteCandidate candidate{b,n,0,1,0,scenario=="bottom" ? 6 : 1,{{300,500},{900,500}},true};
        if (scenario=="end-cap") { candidate.vertices.last()={600,500};candidate.completed=false; }
        if (scenario=="corner") { candidate.vertices={{300,500},{600,800},{900,800},{900,500}}; }
        if (scenario.startsWith("edge-")) candidate.vertices={{300,500},{300,16.0+delta},{900,16.0+delta},{900,500}};
        if (scenario=="no-segment") { candidate.vertices.removeLast();candidate.completed=false; }
        if (scenario=="endpoint-proof") candidate.layer=6;
        const auto owners=pt::copperOwnership(*b,*n);
        pt::DrcRules rules;
        const auto checker=pt::RouteRuleCheck::prepare(candidate,owners,rules);
        if (scenario=="identity") candidate.network=std::make_shared<pt::Netlist>(*n);
        if (scenario=="width") candidate.width=13;
        pt::CopperAnalysisLimits limits;
        if (scenario=="budget") limits.maximumPairChecks=1;
        if (scenario=="elements") limits.maximumElements=1;
        if (scenario=="time") limits.maximumMilliseconds=0;
        if (scenario=="back-corrected" || scenario=="confirmed-and-hover") {
            b->tracks.append({{600,500},{900,1000},20,1});
            auto pair=pt::PadPairController::prepare(b,n);QVERIFY2(pair.error().isEmpty(),qPrintable(pair.error()));
            QVERIFY(pair.select(0,{1,6,13}).isEmpty() && pair.select(1,{1,6,13}).isEmpty());
            auto route=pt::RoutePreviewController::prepare(pair);
            if (scenario=="confirmed-and-hover") {
                QVERIFY(route.append({600,500}).isEmpty());
                const auto prefix=route.feedback();QVERIFY(prefix.violations>0);
                const auto report=route.feedback(QPointF(600,250));QVERIFY(report.violations>=prefix.violations);
                QVERIFY(!report.passed());QCOMPARE(route.candidate().vertices.size(),2);
            } else {
                QVERIFY(route.append({900,500}).isEmpty());QVERIFY(route.candidate().completed && !route.feedback().passed());
                QVERIFY(route.back());QVERIFY(route.append({300,250}).isEmpty());QVERIFY(route.append({900,250}).isEmpty());
                QVERIFY(route.append({900,500}).isEmpty());QVERIFY(route.candidate().completed);
                QVERIFY2(route.feedback().passed(),qPrintable(route.feedback().text()));
            }
            QCOMPARE(b->sourceBytes,bytes);return;
        }
        const auto report=checker.evaluate(candidate,limits);
        const bool valid=QStringList{"legal","bottom","through-endpoints","track-equal","track-greater","pad-equal","pad-greater",
            "via-equal","via-greater","opposite-layer","edge-equal","edge-greater"}.contains(scenario);
        QCOMPARE(report.passed(),valid);
        const bool unknown=QStringList{"track-less","via-less","unowned","tangent","keepout-tangent","budget","elements","time",
            "coverage","endpoint-proof","identity","width","no-segment"}.contains(scenario);
        if (unknown) QVERIFY2(report.unknown>0,qPrintable(report.text()));
        else if (!valid) QVERIFY2(report.violations>0,qPrintable(report.text()));
        if (scenario=="third") QVERIFY(report.text().contains("第三铜组"));
        if (scenario=="hidden-via") QVERIFY(report.text().contains("过孔") && report.text().contains("层 13"));
        if (scenario=="tangent") QVERIFY(report.text().contains("相切"));
        QCOMPARE(b->sourceBytes,bytes);QCOMPARE(n->sourceBytes,pt::test::padPairNet());
    }
    void routePreviewGeometry_data() {
        QTest::addColumn<QString>("scenario");
        for (const auto* tag:{"straight","corners","diagonal","non-grid","non-grid-start","zero","reverse","self-cross",
            "old-touch","old-overlap","angle","outside","nan","no-pair","one-pad","bottom","back-completed","limit","target-angle","target-pass"})
            QTest::newRow(tag)<<QString::fromLatin1(tag);
    }
    void routePreviewGeometry() {
        QFETCH(QString,scenario);
        auto bytes=pt::test::routePreviewBoard(scenario=="non-grid" || scenario=="target-angle");
        if (scenario=="non-grid-start") bytes.replace("300 500","313 537");
        if (scenario=="bottom") bytes.replace("100 100 2 0 0 1","100 100 2 0 0 6");
        const auto parsed=pt::LegacyPcbReader::parse(bytes);QVERIFY(parsed.succeeded());
        const auto net=pt::LegacyNetlistReader::parse(pt::test::padPairNet());QVERIFY(net.succeeded());
        auto pair=pt::PadPairController::prepare(parsed.document,net.netlist);
        QVERIFY(pair.error().isEmpty());
        if (scenario!="no-pair") QVERIFY(pair.select(0,{1,6,13}).isEmpty());
        if (scenario!="no-pair" && scenario!="one-pad") QVERIFY(pair.select(1,{1,6,13}).isEmpty());
        auto route=pt::RoutePreviewController::prepare(pair);
        if (scenario=="no-pair" || scenario=="one-pad") { QVERIFY(!route.active());QVERIFY(!route.append({900,500}).isEmpty());return; }
        QVERIFY2(route.active(),qPrintable(route.error()));
        QCOMPARE(route.candidate().board,parsed.document);QCOMPARE(route.candidate().network,net.netlist);
        QCOMPARE(route.candidate().first,0);QCOMPARE(route.candidate().second,1);QCOMPARE(route.candidate().net,0);
        QCOMPARE(route.candidate().layer,scenario=="bottom" ? 6 : 1);
        QCOMPARE(route.candidate().vertices,QList<QPointF>({parsed.document->pads[0].center}));
        QVERIFY(!route.back());
        if (scenario=="zero") QVERIFY(route.append({300,500}).contains("零长"));
        else if (scenario=="angle") QVERIFY(route.append({600,625}).contains("45"));
        else if (scenario=="outside") QVERIFY(route.append({-25,500}).contains("板框"));
        else if (scenario=="nan") QVERIFY(!route.append({qQNaN(),500}).isEmpty());
        else if (scenario=="reverse") {
            QVERIFY(route.append({600,500}).isEmpty());const auto before=route.candidate().vertices;
            QVERIFY(route.append({450,500}).contains("折返"));QCOMPARE(route.candidate().vertices,before);
        } else if (scenario=="self-cross" || scenario=="old-touch" || scenario=="old-overlap") {
            QVERIFY(route.append({700,500}).isEmpty());QVERIFY(route.append({700,900}).isEmpty());QVERIFY(route.append({500,900}).isEmpty());
            if (scenario=="self-cross") QVERIFY(route.append({500,300}).contains("自交"));
            else if (scenario=="old-touch") QVERIFY(route.append({500,500}).contains("自交"));
            else {
                QVERIFY(route.append({200,600}).isEmpty());QVERIFY(route.append({200,500}).isEmpty());
                QVERIFY(route.append({600,500}).contains("重叠"));
            }
        } else if (scenario=="limit") {
            for (int i=1;i<256;++i) QVERIFY(route.append({300.0+i,500}).isEmpty());
            QVERIFY(route.append({556,500}).contains("256"));QCOMPARE(route.candidate().vertices.size(),256);
        } else if (scenario=="target-angle") {
            QCOMPARE(route.snapped({914,538},10),QPointF(913,537));
            QVERIFY(route.append(route.snapped({914,538},10)).contains("45"));QVERIFY(!route.candidate().completed);
        } else if (scenario=="target-pass") QVERIFY(route.append({1100,500}).contains("目标中心"));
        else {
            QList<QPointF> points;
            if (scenario=="corners") points={{300,750},{650,750},{900,500}};
            else if (scenario=="diagonal") points={{600,800},{900,500}};
            else if (scenario=="non-grid") points={{600,500},{600,537},{913,537}};
            else if (scenario=="non-grid-start") points={{600,537},{600,500},{900,500}};
            else points={{900,500}};
            double expected=0;QPointF prior=route.candidate().vertices.first();
            for (auto p:points) { QVERIFY2(route.append(p).isEmpty(),qPrintable(scenario));expected+=QLineF(prior,p).length();prior=p; }
            QVERIFY(route.candidate().completed);QCOMPARE(route.candidate().vertices.last(),route.target());
            QVERIFY(qAbs(route.length()-expected)<1e-7);QVERIFY(!route.append({1000,500}).isEmpty());
            if (scenario=="back-completed") {
                QVERIFY(route.back());QVERIFY(!route.candidate().completed);QCOMPARE(route.candidate().vertices.size(),1);
                QCOMPARE(route.length(),0.0);QVERIFY(route.append(route.target()).isEmpty());QVERIFY(route.candidate().completed);
            }
        }
        QCOMPARE(parsed.document->sourceBytes,bytes);QCOMPARE(pair.remaining(),2);
    }
    void padPairSelection_data() {
        QTest::addColumn<QString>("scenario");
        for (const auto* tag:{"pair","bottom","through","same-group","other-net","overlap","hidden-pad","hidden-access","incompatible",
                             "non-access","hole","missing","duplicate","conflict","uncertain","unsupported","embedded",
                             "no-source","mutated-source","no-frame","oversize","metadata","reenter","inspection-not-authority"})
            QTest::newRow(tag)<<QString::fromLatin1(tag);
    }
    void padPairSelection() {
        QFETCH(QString,scenario);
        const auto parsed=pt::LegacyPcbReader::parse(pt::test::padPairBoard()); QVERIFY(parsed.succeeded());
        auto b=std::make_shared<pt::BoardDocument>(*parsed.document);
        auto raw=pt::test::padPairNet();
        if (scenario=="missing") raw.replace("U3-1\n", "MISSING-1\n");
        if (scenario=="duplicate") raw.replace("U3-1\n", "U2-1\nU3-1\n");
        const auto nr=pt::LegacyNetlistReader::parse(raw); QVERIFY(nr.succeeded());
        auto n=std::make_shared<pt::Netlist>(*nr.netlist);
        if (scenario=="metadata") n->nets[0].metadata.append("UNKNOWN=1");
        if (scenario=="mutated-source") n->nets[0].name="CHANGED";
        if (scenario=="embedded") b->embeddedNetlist=n;
        if (scenario=="no-frame") b->tracks.removeLast();
        if (scenario=="oversize") for (int i=0;i<2050;++i) b->tracks.append({{0,0},{1,1},1,7});
        if (scenario=="through" || scenario=="hole" || scenario=="hidden-access")
            for (auto& p:b->pads) { p.layer=13;p.drill=20; }
        if (scenario=="bottom") for (auto& p:b->pads) p.layer=6;
        if (scenario=="incompatible") b->pads[1].layer=6;
        if (scenario=="overlap") b->pads[1].center=b->pads[0].center;
        if (scenario=="same-group") b->tracks.append({{300,500},{900,500},20,1});
        if (scenario=="uncertain") b->tracks.append({{360,500},{840,500},20,1});
        if (scenario=="conflict" || scenario=="inspection-not-authority") b->tracks.append({{300,500},{900,1000},20,1});
        if (scenario=="unsupported") b->tracks.append({{300,500},{900,500},20,1,42});
        auto controller=pt::PadPairController::prepare(b,scenario=="no-source" ? nullptr : n);
        const bool rejected=QStringList{"missing","duplicate","conflict","uncertain","unsupported","embedded","no-source",
            "mutated-source","no-frame","oversize","metadata","inspection-not-authority"}.contains(scenario);
        if (rejected) { QVERIFY2(!controller.error().isEmpty(),qPrintable(scenario));QCOMPARE(controller.first(),-1);return; }
        QVERIFY2(controller.error().isEmpty(),qPrintable(controller.error()));
        const auto original=b->sourceBytes;
        QSet<int> visible{1,6,11,13};
        if (scenario=="hidden-pad") visible.remove(1);
        if (scenario=="hidden-access") { visible.remove(1);visible.remove(6); }
        if (scenario=="overlap") {
            QVERIFY(!controller.select(0,visible).isEmpty());
            QVERIFY(controller.select(2,visible).isEmpty());
            QVERIFY(!controller.targets(visible).contains(0) && !controller.targets(visible).contains(1));return;
        }
        if (scenario=="hidden-pad" || scenario=="hidden-access" || scenario=="non-access" || scenario=="hole") {
            const auto point=scenario=="non-access" ? QPointF(600,500) : QPointF(300,500);
            QVERIFY(!controller.pick(point,visible,true).isEmpty()); QCOMPARE(controller.first(),-1);return;
        }
        const auto start=b->pads[0].center+(scenario=="through" ? QPointF(35,0) : QPointF());
        QVERIFY(controller.pick(start,visible,false).isEmpty()); QCOMPARE(controller.first(),-1);
        QVERIFY(controller.pick(start,visible,true).isEmpty()); QCOMPARE(controller.first(),0);
        QCOMPARE(controller.net(),0);QCOMPARE(controller.remaining(),scenario=="same-group" ? 1 : 2);
        if (scenario=="same-group" || scenario=="other-net" || scenario=="incompatible") {
            const auto target=scenario=="other-net" ? 3 : 1;
            QVERIFY(!controller.select(target,visible).isEmpty());QCOMPARE(controller.second(),-1);
            QVERIFY(!controller.targets(visible).contains(target));
        } else {
            QCOMPARE(controller.targets(visible),QList<qsizetype>({1,2}));
            QVERIFY(controller.select(1,visible,false).isEmpty());QCOMPARE(controller.second(),-1);
            QVERIFY(controller.select(1,visible).isEmpty());QCOMPARE(controller.second(),1);
            QCOMPARE(controller.accessLayer(),scenario=="bottom" ? 6 : 1);QCOMPARE(controller.remaining(),2);
            QVERIFY(controller.description().contains("不是物理走线"));
            if (scenario=="reenter") { QVERIFY(!controller.select(2,visible).isEmpty());QCOMPARE(controller.second(),1); }
        }
        QCOMPARE(b->sourceBytes,original);
    }

    void identifySelectedCopper_data() {
        QTest::addColumn<QString>("scenario");
        QTest::addColumn<QString>("expected");
        QTest::addColumn<int>("expectedNet");
        const auto row=[](const char* tag,const char* text,int net) { QTest::newRow(tag)<<QString::fromLatin1(tag)<<QString::fromUtf8(text)<<net; };
        row("track","支持模型内实际接触归属：A",0);
        row("pad","引脚声明：A：U1-1",0);
        row("via","支持模型内实际接触归属：A",0);
        row("unowned","无归属",-1);
        row("no-source","尚无网络来源",-1);
        row("conflict","冲突：当前铜组",-1);
        row("other-conflict","支持模型内实际接触归属：A",0);
        row("tangent","相切、数值边界",-1);
        row("missing","所属声明有缺失",-1);
        row("ambiguous","未知：所属声明有缺失、歧义",-1);
        row("ambiguous-name","未知：所属声明有缺失、歧义",-1);
        row("duplicate-pin","重复",-1);
        row("conflict-pin","冲突：当前铜组",-1);
        row("other-missing","支持模型内实际接触归属：A",0);
        row("metadata","未解释的网络元数据",-1);
        row("seven-field","第七附加字段",-1);
        row("unsupported","铜模型覆盖不完整",-1);
        row("non-copper","未纳入支持的铜模型",-1);
        row("limited","资源限制",-1);
        row("not-ready","等待后台",-1);
    }
    void identifySelectedCopper() {
        QFETCH(QString,scenario);QFETCH(QString,expected);QFETCH(int,expectedNet);
        auto b=board();auto n=netlist();
        b.tracks.append({{0,0},{200,0},10,1});
        pt::PrimitiveId id{pt::PrimitiveKind::Track,0};
        pt::CopperAnalysisLimits limits;
        if (scenario=="pad") id={pt::PrimitiveKind::Pad,0};
        if (scenario=="via") { b.vias.append({{100,0},40,10,{}});id={pt::PrimitiveKind::Via,0}; }
        if (scenario=="unowned") { b.tracks.append({{500,0},{600,0},10,1});id.index=1; }
        if (scenario=="no-source") n={};
        if (scenario=="conflict") {
            n.nets[0].nodes.removeLast();
            n.nets.append({QStringLiteral("B"),{{QStringLiteral("U2-1"),3}},3,{}});
        }
        if (scenario=="other-conflict") {
            for (int i=0;i<2;++i) {
                b.components.append({QStringLiteral("U%1").arg(i+3),{},{},{},0});
                b.pads.append({{qreal(1000+i*200),0},40,40,2,0,1,1,QStringLiteral("1"),{0,i+2}});
                n.nets.append({QStringLiteral("%1").arg(QChar('B'+i)),{{QStringLiteral("U%1-1").arg(i+3),i+3}},i+3,{}});
            }
            b.tracks.append({{1000,0},{1200,0},10,1});
        }
        if (scenario=="tangent") { b.tracks[0].start={25,0};b.tracks[0].end={175,0}; }
        if (scenario=="ambiguous") {
            b.components.append({QStringLiteral("U2"),{},{},{},0});
            b.pads.append({{1000,0},40,40,2,0,1,1,QStringLiteral("1"),{0,2}});
            n.nets[0].nodes.removeLast();
            n.nets.append({QStringLiteral("B"),{{QStringLiteral("U2-1"),3}},3,{}});
        }
        if (scenario=="ambiguous-name") {
            n.nets[0].nodes.removeLast();
            n.nets.append({QStringLiteral("A"),{{QStringLiteral("U2-1"),3}},3,{}});
        }
        if (scenario=="duplicate-pin") n.nets[0].nodes.append({QStringLiteral("U1-1"),9});
        if (scenario=="conflict-pin") n.nets.append({QStringLiteral("B"),{{QStringLiteral("U1-1"),9}},9,{}});
        if (scenario=="missing") n.nets[0].nodes.append({QStringLiteral("U9-1"),9});
        if (scenario=="other-missing") n.nets.append({QStringLiteral("Z"),{{QStringLiteral("U9-1"),9}},9,{}});
        if (scenario=="metadata") n.nets[0].metadata="X";
        if (scenario=="seven-field") b.tracks[0].extra=42;
        if (scenario=="unsupported") b.tracks[0].width=0;
        if (scenario=="non-copper") b.tracks[0].layer=7;
        if (scenario=="limited") limits.maximumElements=0;
        const auto ownership=pt::copperOwnership(b,n,limits);
        const auto identified=pt::identifyCopper(b,scenario=="no-source" ? nullptr : &n,pt::mapNetlist(n,&b),scenario=="not-ready" ? nullptr : &ownership,id);
        QVERIFY2(identified.text.contains(expected),qPrintable(identified.text));
        QCOMPARE(identified.net,expectedNet);
        if (scenario=="other-conflict") {
            QVERIFY(!ownership.error.isEmpty());
            QVERIFY(ownership.owners.isEmpty()); // 诊断不能放宽既有编辑门禁。
        }
        QCOMPARE(pt::identifyCopper(b,&n,pt::mapNetlist(n,&b),&ownership,{pt::PrimitiveKind::Track,999}).net,-1);
    }
    void lineAndAirwireLengths() {
        auto b = board();
        const auto nets = netlist();
        auto plan = pt::planAirwires(b,nets);
        QCOMPARE(plan.lengths.size(),1);
        QCOMPARE(plan.lengths.first().airwireMil.value_or(-1),200.0);
        QCOMPARE(plan.lengths.first().copperMil.value_or(-1),0.0);
        b.tracks.append({{0,0},{30,40},10,1});
        b.tracks.append({{0,0},{200,0},10,6});
        b.tracks.append({{500,500},{600,500},10,1});
        plan = pt::planAirwires(b,nets);
        QCOMPARE(plan.lengths.first().copperMil.value_or(-1),50.0);
        QCOMPARE(plan.lengths.first().airwireMil.value_or(-1),200.0);
        b.tracks.append({{0,0},{200,0},10,1});
        b.arcs.append({{100,0},100,1,10,1});
        plan = pt::planAirwires(b,nets);
        QVERIFY(std::abs(plan.lengths.first().copperMil.value_or(-1) - (250 + 50*std::acos(-1.0))) < 1e-8);
        QCOMPARE(plan.lengths.first().airwireMil.value_or(-1),0.0);
        QVERIFY(pt::networkLengthsText(nets,plan).contains("407.08 mil"));
        b.tracks.append({{225,0},{300,0},10,1});
        plan = pt::planAirwires(b,nets);
        QVERIFY(!plan.lengths.first().copperMil);
        QCOMPARE(plan.lengths.first().airwireMil.value_or(-1),0.0);
        b.pads[0].name = "missing";
        plan = pt::planAirwires(b,nets);
        QVERIFY(!plan.lengths.first().airwireMil);
        QVERIFY(!plan.lengths.first().copperMil);
        QVERIFY(pt::networkLengthsText(nets,plan).contains(QStringLiteral("未判定（0/1 网）")));
    }

    void reverseCopperNetlist() {
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500}));
        QVERIFY(s.addPart({500,1400}));
        QVERIFY(pt::deriveCopperNetlist(*s.snapshot()).bytes.isEmpty());
        QVERIFY(s.addTrack({500,500},{500,950},12,1));
        QVERIFY(s.addTrack({500,950},{500,1400},12,6));
        QVERIFY(pt::deriveCopperNetlist(*s.snapshot()).bytes.isEmpty());
        QVERIFY(s.addHole({500,950},80,30,true));
        const auto one = pt::deriveCopperNetlist(*s.snapshot());
        QVERIFY2(one.error.isEmpty(),qPrintable(one.error));
        QCOMPARE(one.nets,1);
        QCOMPARE(one.isolatedPins,2);
        QCOMPARE(one.connectedPins,2);
        QVERIFY(one.bytes.endsWith("(\r\nCOPPER_1\r\nR1-1\r\nR2-1\r\n)\r\n"));
        QVERIFY(s.addTrack({800,500},{800,1400},12,2));
        const auto snapshot = s.snapshot();
        const auto two = pt::deriveCopperNetlist(*snapshot);
        QCOMPARE(two.nets,2);
        QCOMPARE(two.isolatedPins,0);
        QCOMPARE(two.bytes,pt::deriveCopperNetlist(*snapshot).bytes);
        const auto read = pt::LegacyNetlistReader::parse(two.bytes);
        QVERIFY(read.succeeded());
        QCOMPARE(read.netlist->components.size(),2);
        QCOMPARE(pt::mapNetlist(*read.netlist,snapshot.get()).resolved,4);
        QVERIFY(pt::deriveCopperNetlist(*snapshot,{1,1,1000}).bytes.isEmpty());
        auto bad = *snapshot;
        bad.pads[0].name = bad.pads[1].name;
        QVERIFY(pt::deriveCopperNetlist(bad).bytes.isEmpty());
        bad = *snapshot;
        bad.components[0].comment = "bad\ntext";
        QVERIFY(pt::deriveCopperNetlist(bad).bytes.isEmpty());
        bad = *snapshot;
        bad.pads[0].shape = 3;
        QVERIFY(pt::deriveCopperNetlist(bad).bytes.isEmpty());
        bad = *snapshot;
        bad.pads.append({{880,1400},80,80,1,30,0,13,"3",{0,1}});
        const auto uncertain = pt::deriveCopperNetlist(bad);
        QVERIFY(uncertain.bytes.isEmpty());
        QVERIFY2(uncertain.error.contains(QStringLiteral("不确定")),qPrintable(uncertain.error));
    }

    void checkPlanesInDrc() {
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500}));
        QVERIFY(s.addPart({500,1500}));
        const auto board = s.snapshot();
        const auto net = pt::LegacyNetlistReader::parse("(\nGND\nR1-1\nR2-1\n)\n(\nPWR\nR1-2\nR2-2\n)\n").netlist;
        QVERIFY(net);
        QCOMPARE(pt::checkDesign(*board,net.get()).violations,2);
        pt::DrcRules rules;
        pt::PlaneConfig planes{"GND",{},25,20,12,0};
        rules.planeProfile=planes.encode(*board,*net);
        QCOMPARE(pt::checkDesign(*board,net.get(),rules).violations,1);
        planes.power="PWR";
        rules.planeProfile=planes.encode(*board,*net);
        const auto both = pt::checkDesign(*board,net.get(),rules);
        QVERIFY2(!both.violations && !both.unresolved,qPrintable(both.text()));
        QCOMPARE(pt::planAirwires(*board,*net).edges.size(),2);
        rules.width=14;
        QCOMPARE(pt::checkDesign(*board,net.get(),rules).violations,2);
        rules.width=8;
        rules.clearance.gaps[3]=22;
        QVERIFY(pt::checkDesign(*board,net.get(),rules).text().contains(QStringLiteral("平面避空")));
        QVERIFY(s.addTrack({1400,400},{1500,600},20,1));
        const auto stale = pt::checkDesign(*s.snapshot(),net.get(),rules);
        QVERIFY(stale.unresolved);
        QVERIFY(stale.text().contains(QStringLiteral("定义失效")));
        QVERIFY(stale.text().contains(QStringLiteral("网络分离")));
    }

    void boardDrcRuleFamilies() {
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500}));
        QVERIFY(s.addPart({500,1500}));
        QVERIFY(s.addTrack({500,500},{500,1500},12,1));
        QVERIFY(s.addTrack({800,500},{800,1500},12,1));
        pt::Netlist net;
        net.nets.append({"A",{{"R1-1"},{"R2-1"}}});
        net.nets.append({"B",{{"R1-2"},{"R2-2"}}});
        const auto board = s.snapshot();
        const auto clean = pt::checkDesign(*board,&net);
        QVERIFY2(!clean.violations && !clean.unresolved,qPrintable(clean.text()));
        QVERIFY(clean.text().contains(QStringLiteral("工作修订 %1 · 原输入 SHA-256：%2").arg(board->workingRevision).arg(board->sha256)));
        auto broken = *board;
        broken.tracks.removeLast();
        QVERIFY(pt::checkDesign(broken,&net).text().contains(QStringLiteral("网络分离")));
        broken = *board;
        broken.tracks.append({{500,500},{800,500},12,1});
        const auto shorted = pt::checkDesign(broken,&net);
        QVERIFY(shorted.violations && shorted.unresolved);
        QVERIFY(shorted.text().contains(QStringLiteral("跨网铜接触")));
        broken = *board;
        broken.tracks.append({{500,900},{780,900},12,1});
        QVERIFY(pt::checkDesign(broken,&net).text().contains(QStringLiteral("异网净距")));
        broken.tracks.append({{200,5},{400,5},4,1});
        broken.vias.append({{200,300},16,10});
        broken.vias.append({{215,300},20,10});
        broken.fills.append({QRectF(450,700,100,200),12});
        const auto faults = pt::checkDesign(broken,&net).text();
        for (const auto& label : {"最小线宽","最小孔径","单边孔环","孔壁间距","板边距","禁布区接触"})
            QVERIFY2(faults.contains(QString::fromUtf8(label)),qPrintable(faults));
        QVERIFY(pt::checkDesign(*board,nullptr).unresolved);
        QVERIFY(pt::checkDesign(*board,&net,{}, {0,0,0}).unresolved);
        net.nets.last().nodes.last().token="MISSING-9";
        QVERIFY(pt::checkDesign(*board,&net).text().contains(QStringLiteral("引脚映射")));
        auto unsupported = *board;
        unsupported.pads.first().shape=3;
        QVERIFY(pt::checkDesign(unsupported,&net).unresolved);
        std::reverse(unsupported.tracks.begin(),unsupported.tracks.end());
        QVERIFY(!pt::checkDesign(unsupported,&net).text().contains(QStringLiteral("未取得单一闭合")));
    }

    void declaredNetRules() {
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500}));
        QVERIFY(s.addPart({500,1500}));
        QVERIFY(s.addPart({1500,500}));
        QVERIFY(s.addTrack({500,500},{500,1500},12,1));
        QVERIFY(s.addTrack({800,500},{800,1200},12,1));
        QVERIFY(s.addTrack({500,1000},{780,1000},12,1));
        QVERIFY(s.addHole({500,1200},60,20,false));
        pt::Netlist net;
        net.nets.append({"A",{{"R1-1"},{"R2-1"}}});
        net.nets.append({"B",{{"R1-2"},{"R2-2"}}});
        const auto report = pt::designReportText(s.document(),*s.snapshot(),&net,{});
        QVERIFY2(report.contains(QStringLiteral("异网净距不足 1 对")),qPrintable(report));
        QVERIFY(report.contains("8.000 < 10 mil"));
        QVERIFY(report.contains(QStringLiteral("网络 B · 子网 1/2：R1-2")));
        QVERIFY(report.contains(QStringLiteral("网络 B · 子网 2/2：R2-2")));
        QVERIFY(report.contains(QStringLiteral("未声明接入焊盘 1 个")));
        QVERIFY(s.addTrack({800,500},{1500,500},12,1));
        const auto extra = pt::designReportText(s.document(),*s.snapshot(),&net,{});
        QVERIFY(extra.contains(QStringLiteral("额外焊盘：R3-1 接入网络 B")));
        QVERIFY(s.addTrack({500,500},{800,500},12,1));
        const auto conflict = pt::designReportText(s.document(),*s.snapshot(),&net,{});
        QVERIFY(conflict.contains(QStringLiteral("无法可靠划分子网")));
        QVERIFY(!conflict.contains(QStringLiteral("异网净距不足 0 对")));
    }

    void pickInlineViaByRecord() {
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500}));
        QVERIFY(s.addPart({500,1500}));
        QVERIFY(s.addHole({2000,1200},80,30,false));
        QVERIFY(s.addHole({500,1200},60,20,true));
        QVERIFY(s.addHole({500,800},50,20,true));
        QVERIFY(s.addTrack({500,500},{500,800},12,1));
        QVERIFY(s.addTrack({500,1200},{500,800},12,1));
        QVERIFY(s.addTrack({500,1200},{500,1500},12,1));
        pt::Netlist net;
        net.nets.append({"A",{{"R1-1"},{"R2-1"}}});
        const auto before=s.document().encode();
        const auto scan=pt::reviewInlineVias(s,net,0);
        QVERIFY2(scan.error.isEmpty(),qPrintable(scan.error));
        QVERIFY(!scan.preview && scan.rows.isEmpty());
        QCOMPARE(scan.inlineVias.size(),2);
        QCOMPARE(scan.inlineVias.first().index,0);
        QCOMPARE(scan.inlineVias.last().index,1);
        const auto second=pt::reviewInlineVias(s,net,0,1);
        QVERIFY2(second.preview,qPrintable(second.error));
        QCOMPARE(second.rows,QList<qsizetype>{5});
        QCOMPARE(second.preview->vias.size(),1);
        QCOMPARE(second.preview->vias.first().center,QPointF(500,1200));
        QCOMPARE(s.document().encode(),before);
        for (int invalid : {-1,2}) {
            const auto rejected=pt::reviewInlineVias(s,net,0,invalid);
            QVERIFY(!rejected.preview && rejected.rows.isEmpty() && !rejected.error.isEmpty());
        }
        QVERIFY(s.addTrack({500,800},{200,800},12,3));
        const auto now=pt::reviewInlineVias(s,net,0);
        QCOMPARE(now.inlineVias.size(),1);
        QCOMPARE(now.inlineVias.first().index,0);
        const auto denied=pt::reviewInlineVias(s,net,0,1);
        QVERIFY(!denied.preview && denied.rows.isEmpty() && denied.inlineVias.isEmpty());
    }

    void pickViaPairByBridge() {
        pt::Netlist net;
        net.nets.append({"A",{{"R1-1"},{"R2-1"}}});
        for (int layer : {3,6}) {
            pt::StudioSession s;
            QVERIFY(s.addPart({500,500}));
            QVERIFY(s.addPart({500,1500}));
            QVERIFY(s.addHole({2000,1200},80,30,false));
            for (int y : {1150,850,1350,650}) QVERIFY(s.addHole({500,y},60,20,true));
            QVERIFY(s.addTrack({500,500},{500,650},12,1));
            QVERIFY(s.addTrack({500,650},{500,850},12,6));
            QVERIFY(s.addTrack({500,850},{500,1150},12,1));
            QVERIFY(s.addTrack({500,1350},{500,1150},12,layer));
            QVERIFY(s.addTrack({500,1350},{500,1500},12,1));
            const auto before=s.document().encode();
            const auto scan=pt::reviewViaPairs(s,net,0,{});
            QVERIFY(!scan.preview && scan.rows.isEmpty() && scan.replacements.isEmpty());
            const auto automatic=pt::removeViaPair(s,net,0,{});
            QVERIFY2(automatic.preview,qPrintable(automatic.error));
            QCOMPARE(automatic.rows.first(),1);
            if (layer==6) {
                QVERIFY(scan.viaPairs.isEmpty() && scan.error.contains("共用"));
                for (int row : {1,2,3}) QVERIFY(!pt::reviewViaPairs(s,net,0,{},row).preview);
                continue;
            }
            QCOMPARE(scan.viaPairs.size(),2);
            QCOMPARE(scan.viaPairs.first().bridges,QList<qsizetype>{1});
            QCOMPARE(scan.viaPairs.last().bridges,QList<qsizetype>{3});
            const auto picked=pt::reviewViaPairs(s,net,0,{},3);
            QVERIFY2(picked.preview,qPrintable(picked.error));
            QCOMPARE(picked.rows,QList<qsizetype>({3,8,6}));
            QCOMPARE(picked.replacements.size(),1);
            QCOMPARE(picked.replacements.first().layer,1);
            QCOMPARE(picked.preview->vias.size(),2);
            for (int row : {-1,0,2,4,5}) QVERIFY(!pt::reviewViaPairs(s,net,0,{},row).preview);
            QCOMPARE(s.document().encode(),before);
            QVERIFY(s.addTrack({500,1150},{250,1150},12,4));
            QCOMPARE(pt::reviewViaPairs(s,net,0,{}).viaPairs.size(),1);
            const auto denied=pt::reviewViaPairs(s,net,0,{},3);
            QVERIFY(!denied.preview && denied.rows.isEmpty() && denied.viaPairs.isEmpty());
        }
    }

    void splitViaBridge() {
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500}));
        QVERIFY(s.addPart({500,1500}));
        QVERIFY(s.addHole({500,700},60,20,true));
        QVERIFY(s.addHole({500,1300},60,20,true));
        QVERIFY(s.addTrack({500,500},{500,700},12,1));
        QVERIFY(s.addTrack({500,1300},{500,1500},12,1));
        pt::Netlist net;
        net.nets.append({"A",{{"R1-1"},{"R2-1"}}});
        const auto review=[&](const pt::StudioSession& board) { return pt::reviewViaPairs(board,net,0,{}); };
        auto good=s;
        QVERIFY(good.addTrack({500,1100},{500,900},12,3));
        QVERIFY(good.addTrack({500,900},{500,700},12,3));
        QVERIFY(good.addTrack({500,1100},{500,1300},12,3));
        const auto before=good.document().encode();
        const auto scan=review(good);
        QVERIFY2(scan.viaPairs.size()==1 && scan.rows.isEmpty() && !scan.preview,qPrintable(scan.error));
        QCOMPARE(scan.viaPairs.first().bridges,QList<qsizetype>({2,3,4}));
        QVERIFY(!pt::removeViaPair(good,net,0,{}).preview);
        const auto picked=pt::reviewViaPairs(good,net,0,{},2);
        QVERIFY2(picked.preview,qPrintable(picked.error));
        QCOMPARE(picked.rows,QList<qsizetype>({2,3,4,6,5}));
        QCOMPARE(picked.viaPairs.size(),1);
        const auto& pair=picked.viaPairs.first();
        QCOMPARE(good.document().holes.at(pair.startVia).center,QPoint(500,1300));
        QCOMPARE(good.document().holes.at(pair.endVia).center,QPoint(500,700));
        QCOMPARE(picked.replacements.size(),3);
        for (int i=0;i<3;++i) {
            const auto& changed=picked.replacements.at(i);
            const auto& old=good.document().tracks.at(i+2);
            QCOMPARE(changed.start,old.start);
            QCOMPARE(changed.end,old.end);
            QCOMPARE(changed.layer,1);
        }
        QVERIFY(!pt::reviewViaPairs(good,net,0,{},3).preview);
        QCOMPARE(good.document().encode(),before);
        for (int layer : {1,3}) {
            auto blocked=good;
            QVERIFY(blocked.addTrack({420,1020},{650,1020},12,layer));
            QVERIFY(review(blocked).viaPairs.isEmpty());
        }
        QVERIFY(good.addTrack({500,900},{300,900},12,3));
        QVERIFY(review(good).viaPairs.isEmpty());
        for (int n : {16,17}) {
            auto split=s;
            int start=700;
            for (int i=1;i<=n;++i) {
                const int end=i==n ? 1300 : 750+(i-1)*33;
                QVERIFY(split.addTrack({500,start},{500,end},12,3));
                start=end;
            }
            const auto list=review(split);
            QCOMPARE(list.viaPairs.size(),n==16 ? 1 : 0);
            QCOMPARE(bool(pt::reviewViaPairs(split,net,0,{},2).preview),n==16);
        }
        for (int i=0;i<6;++i) {
            auto bad=s;
            const QPoint joint{i==0 ? 450 : 500,i==1 ? 736 : 1000};
            QVERIFY(bad.addTrack({500,700},joint,12,3));
            if (i==2) {
                QVERIFY(bad.addTrack(joint,{500,950},12,3));
                QVERIFY(bad.addTrack({500,950},{500,1300},12,3));
            } else QVERIFY(bad.addTrack(joint,{500,1300},i==3 ? 14 : 12,i==4 ? 6 : 3));
            if (i==5) QVERIFY(bad.addHole(joint,60,20,true));
            QVERIFY2(review(bad).viaPairs.isEmpty(),qPrintable(QString::number(i)));
            QVERIFY(!pt::reviewViaPairs(bad,net,0,{},2).preview);
        }
    }

    void removeTwoVias() {
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500}));
        QVERIFY(s.addPart({500,1500}));
        QVERIFY(s.addHole({2000,1200},80,30,false));
        QVERIFY(s.addHole({500,800},80,30,true));
        QVERIFY(s.addHole({500,1200},80,30,true));
        QVERIFY(s.addTrack({500,500},{500,800},12,1));
        QVERIFY(s.addTrack({500,1200},{500,800},12,6));
        QVERIFY(s.addTrack({500,1200},{500,1500},12,1));
        const auto before = s.document().encode();
        pt::Netlist net;
        net.nets.append({"A",{{"R1-1"},{"R2-1"}}});
        const auto result = pt::removeViaPair(s,net,0,{});
        QVERIFY2(result.preview,qPrintable(result.error));
        QCOMPARE(result.rows.size(),3);
        QCOMPARE(result.replacements.size(),1);
        QCOMPARE(result.replacements.first().layer,1);
        QVERIFY(s.replaceRouting(s.revision(),result.rows,result.replacements,{},result.preview->sourceBytes));
        QCOMPARE(s.document().holes.size(),1);
        QVERIFY(!s.document().holes.first().via);
        QVERIFY(s.undo());
        QCOMPARE(s.document().encode(),before);
        QVERIFY(s.addTrack({450,1000},{650,1000},12,1));
        QVERIFY(!pt::removeViaPair(s,net,0,{}).preview);
        QVERIFY(s.undo());
        QVERIFY(s.addTrack({500,800},{200,800},12,3));
        QVERIFY(!pt::removeViaPair(s,net,0,{}).preview);
        QVERIFY(s.undo());
        QVERIFY(s.addTrack({515,1000},{615,1000},12,1));
        QVERIFY(!pt::removeViaPair(s,net,0,{}).preview);
    }

    void pruneEndpointStubs() {
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500}));
        QVERIFY(s.addPart({500,1500}));
        pt::Netlist net;
        net.nets.append({"SIG",{{"R1-1"},{"R2-1"}}});
        QVERIFY(s.addTrack({500,500},{500,1000},12,1));
        QVERIFY(s.addTrack({500,1000},{500,1500},12,1));
        QVERIFY(s.addTrack({500,1000},{900,1000},12,1));
        QVERIFY(s.addTrack({900,1000},{900,1200},12,1));
        QVERIFY(s.addTrack({500,1000},{200,1000},12,1));
        const auto bytes = s.document().encode();
        const auto plan = pt::pruneSimpleRoutes(s,net,0,pt::RoutePruneMode::Stubs);
        QVERIFY2(plan.preview,qPrintable(plan.error));
        QCOMPARE(plan.rows,QList<qsizetype>({2,3,4}));
        QCOMPARE(plan.removedMil,900.0);
        QVERIFY(s.editBlock(plan.rows,s.revision(),pt::BlockAction::Remove,{},1));
        QCOMPARE(s.document().tracks.size(),2);
        QVERIFY(!pt::pruneSimpleRoutes(s,net,0,pt::RoutePruneMode::Stubs).preview);
        QVERIFY(s.undo());
        QCOMPARE(s.document().encode(),bytes);
        QVERIFY(s.addTrack({500,700},{300,700},12,1));
        QVERIFY(!pt::pruneSimpleRoutes(s,net,0,pt::RoutePruneMode::Stubs).preview);
    }

    void reviewSingleStub() {
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500}));
        QVERIFY(s.addPart({500,1500}));
        pt::Netlist net;
        net.nets.append({"SIG",{{"R1-1"},{"R2-1"}}});
        QVERIFY(s.addTrack({500,500},{500,1000},12,1));
        QVERIFY(s.addTrack({500,1000},{500,1500},12,1));
        QVERIFY(s.addTrack({500,1000},{1100,1000},12,1));
        QVERIFY(s.addTrack({1100,1000},{1100,1200},12,1));
        QVERIFY(s.addTrack({1300,1000},{1100,1000},12,1));
        QVERIFY(s.addTrack({1300,1000},{1300,700},12,1));
        QVERIFY(s.addTrack({200,500},{500,500},12,1));
        const auto before=s.document().encode();
        constexpr auto mode=pt::RoutePruneMode::SingleStub;
        const auto list=pt::pruneSimpleRoutes(s,net,0,mode);
        QVERIFY2(list.error.isEmpty(),qPrintable(list.error));
        QVERIFY(!list.preview && list.rows.isEmpty());
        QCOMPARE(list.stubs.size(),3);
        QCOMPARE(list.stubs.at(0).path,QPolygonF({{200,500},{500,500}}));
        QCOMPARE(list.stubs.at(1).path,QPolygonF({{1100,1200},{1100,1000}}));
        QCOMPARE(list.stubs.at(2).path,QPolygonF({{1300,700},{1300,1000},{1100,1000}}));
        QCOMPARE(list.stubs.at(2).length,500.0);
        for (auto p : {QPoint(500,500),QPoint(1100,1000),QPoint(1300,1000),QPoint(1300,701)})
            QVERIFY(!pt::pruneSimpleRoutes(s,net,0,mode,pt::RouteStubEnd{p,1,12}).preview);
        const auto one=pt::pruneSimpleRoutes(s,net,0,mode,list.stubs.last().tip());
        QVERIFY2(one.preview,qPrintable(one.error));
        QCOMPARE(one.rows,QList<qsizetype>({4,5}));
        QCOMPARE(one.removedMil,500.0);
        QCOMPARE(one.stubs.size(),1);
        QCOMPARE(s.document().encode(),before);
        QVERIFY(s.editBlock(one.rows,s.revision(),pt::BlockAction::Remove,{},1));
        QCOMPARE(s.document().encode(),one.preview->sourceBytes);
        const auto next=pt::pruneSimpleRoutes(s,net,0,mode);
        QCOMPARE(next.stubs.size(),2);
        QCOMPARE(next.stubs.last().path,QPolygonF({{1100,1200},{1100,1000},{500,1000}}));
        QVERIFY(s.undo());
        QCOMPARE(s.document().encode(),before);
    }

    void mixedWidthStubGuards() {
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500}));
        QVERIFY(s.addPart({500,1500}));
        pt::Netlist net;
        net.nets.append({"SIG",{{"R1-1"},{"R2-1"}}});
        constexpr auto mode=pt::RoutePruneMode::SingleStub;
        QVERIFY(s.addTrack({500,500},{500,1000},24,1));
        QVERIFY(s.addTrack({500,1000},{500,1500},16,1));
        QVERIFY(s.addTrack({500,1000},{200,1000},20,1));
        QVERIFY(s.addTrack({500,1000},{1000,1000},10,1));
        QVERIFY(s.addTrack({1000,1200},{1000,1000},10,1));
        const auto list=pt::pruneSimpleRoutes(s,net,0,mode);
        QVERIFY2(list.stubs.size()==1,qPrintable(list.error));
        const auto tip=list.stubs.first().tip();
        QCOMPARE(tip.point,QPoint(1000,1200));
        QCOMPARE(tip.width,10);
        QCOMPARE(list.stubs.first().length,700.0);
        const auto one=pt::pruneSimpleRoutes(s,net,0,mode,tip);
        QVERIFY2(one.preview,qPrintable(one.error));
        QCOMPARE(one.rows,QList<qsizetype>({3,4}));
        QCOMPARE(list.protectedStubs.size(),1);
        const auto& wide=list.protectedStubs.first();
        QVERIFY2(wide.readOnly() && wide.description().contains("10 mil"),qPrintable(wide.description()));
        QCOMPARE(wide.tip().point,QPoint(200,1000));
        const auto denied=pt::pruneSimpleRoutes(s,net,0,mode,wide.tip());
        QVERIFY(!denied.preview && denied.rows.isEmpty() && denied.error.contains("同层"));
        auto after=s;
        QVERIFY(after.editBlock(one.rows,after.revision(),pt::BlockAction::Remove,{},1));
        const auto retained=pt::pruneSimpleRoutes(after,net,0,mode);
        QVERIFY(retained.stubs.isEmpty() && retained.protectedStubs.size()==1);
        const auto& recomputed=retained.protectedStubs.first();
        QCOMPARE(recomputed.tip().point,wide.tip().point);
        QVERIFY2(recomputed.readOnly() && recomputed.description().contains("16 mil"),qPrintable(recomputed.description()));
        QVERIFY(!pt::pruneSimpleRoutes(s,net,0,mode,pt::RouteStubEnd{tip.point,1,12}).preview);
        for (const auto old : {pt::RoutePruneMode::Loops,pt::RoutePruneMode::Stubs})
            QVERIFY(pt::pruneSimpleRoutes(s,net,0,old).error.contains("同层且等宽"));
        QVERIFY(s.undo());
        for (int w : {8,12}) {
            QVERIFY(s.addTrack({1000,1200},{1000,1000},w,1));
            const auto mixed=pt::pruneSimpleRoutes(s,net,0,mode);
            QVERIFY(mixed.stubs.isEmpty() && mixed.rows.isEmpty() && !mixed.preview);
            QCOMPARE(mixed.protectedStubs.size(),2);
            const auto& blocked=mixed.protectedStubs.last();
            QVERIFY(blocked.readOnly() && blocked.protection.join(' ').contains(QStringLiteral("%1 变为 10 mil").arg(w)));
            QCOMPARE(blocked.path,QPolygonF({{1000,1200},{1000,1000},{500,1000}}));
            QVERIFY(!pt::pruneSimpleRoutes(s,net,0,mode,pt::RouteStubEnd{tip.point,1,w}).preview);
            QVERIFY(s.undo());
        }
    }

    void mixedWidthStubCap() {
        pt::Netlist net;
        net.nets.append({"SIG",{{"R1-1"},{"R2-1"}}});
        for (int length : {17,18,19}) {
            pt::StudioSession s;
            QVERIFY(s.addPart({500,500}));
            QVERIFY(s.addPart({500,1500}));
            QVERIFY(s.addTrack({500,1000},{500-length,1000},12,1));
            QVERIFY(s.addTrack({500,500},{500,1000},24,1));
            QVERIFY(s.addTrack({500,1000},{500,1500},14,1));
            const auto list=pt::pruneSimpleRoutes(s,net,0,pt::RoutePruneMode::SingleStub);
            QCOMPARE(list.stubs.size(),length>18 ? 1 : 0);
            QCOMPARE(list.protectedStubs.size(),length<=18 ? 1 : 0);
            if (length<=18) {
                const auto& covered=list.protectedStubs.first();
                QVERIFY(covered.description().contains("外缘"));
                const auto blocked=pt::pruneSimpleRoutes(s,net,0,pt::RoutePruneMode::SingleStub,covered.tip());
                QVERIFY(!blocked.preview && blocked.rows.isEmpty() && blocked.error.contains("外缘"));
            }
        }
    }

    void layerSpecificStub() {
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500}));
        QVERIFY(s.addPart({500,1500}));
        QVERIFY(s.addHole({500,1000},60,20,true));
        QVERIFY(s.addTrack({500,500},{500,1000},12,1));
        QVERIFY(s.addTrack({500,1000},{500,1500},12,6));
        QVERIFY(s.addTrack({500,1000},{200,1000},12,1));
        QVERIFY(s.addTrack({200,1000},{500,1000},12,6));
        QVERIFY(s.addTrack({500,1000},{200,1000},12,3));
        pt::Netlist net;
        net.nets.append({"SIG",{{"R1-1"},{"R2-1"}}});
        constexpr auto mode=pt::RoutePruneMode::SingleStub;
        const auto list=pt::pruneSimpleRoutes(s,net,0,mode);
        QVERIFY2(list.stubs.size()==2,qPrintable(list.error));
        QCOMPARE(list.stubs.first().layer,1);
        QCOMPARE(list.stubs.last().layer,6);
        QCOMPARE(list.stubs.first().path,list.stubs.last().path);
        QVERIFY(list.stubs.first().endsAtVia && list.stubs.last().endsAtVia);
        for (const auto layer : {0,2,3,7,13})
            QVERIFY(!pt::pruneSimpleRoutes(s,net,0,mode,pt::RouteStubEnd{{200,1000},layer,12}).preview);
        for (const auto& stub : list.stubs) {
            const auto plan=pt::pruneSimpleRoutes(s,net,0,mode,stub.tip());
            QVERIFY2(plan.preview,qPrintable(plan.error));
            QCOMPARE(plan.rows,QList<qsizetype>{stub.layer==1 ? 2 : 3});
            QCOMPARE(plan.preview->vias.size(),1);
            QCOMPARE(pt::analyzeCopper(*plan.preview,net).nets.first().state,pt::CopperNetState::Connected);
        }
        for (const auto other : {pt::RoutePruneMode::Loops,pt::RoutePruneMode::Stubs})
            QVERIFY(!pt::pruneSimpleRoutes(s,net,0,other).preview);
        QVERIFY(s.addTrack({300,1010},{700,1010},12,4));
        const auto offCenter=pt::pruneSimpleRoutes(s,net,0,mode);
        QVERIFY(offCenter.stubs.isEmpty() && offCenter.protectedStubs.isEmpty() && offCenter.error.contains("非端点"));
    }

    void selectIndependentLoop() {
        constexpr auto mode=pt::RoutePruneMode::SingleLoop;
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500})); QVERIFY(s.addPart({500,1500}));
        pt::Netlist net;
        net.nets.append({"A",{{"R1-1"},{"R2-1"}}});
        QVERIFY(s.addTrack({500,500},{500,900},12,1));
        QVERIFY(s.addTrack({500,900},{500,1100},12,1));
        QVERIFY(s.addTrack({500,1100},{500,1500},12,1));
        QVERIFY(s.addTrack({500,500},{100,500},12,1));
        QVERIFY(s.addTrack({200,1100},{200,1500},12,1));
        QVERIFY(s.addTrack({200,1500},{500,1500},12,1));
        QVERIFY(s.addTrack({100,900},{500,900},12,1));
        QVERIFY(s.addTrack({100,900},{100,500},12,1));
        QVERIFY(s.addTrack({500,1100},{200,1100},12,1));
        const auto orig=s.document().encode();
        const auto list=pt::pruneSimpleRoutes(s,net,0,mode);
        QVERIFY2(list.error.isEmpty(),qPrintable(list.error));
        QVERIFY(!list.preview && list.rows.isEmpty());
        QCOMPARE(list.loops.size(),2);
        QCOMPARE(list.loops.first().cut,4);
        QCOMPARE(list.loops.first().rows,QList<qsizetype>({4,5,8}));
        QCOMPARE(list.loops.last().cut,7);
        QCOMPARE(list.loops.last().rows,QList<qsizetype>({3,6,7}));
        const auto one=pt::pruneSimpleRoutes(s,net,0,mode,{},4);
        QVERIFY2(one.preview,qPrintable(one.error));
        QCOMPARE(one.rows,list.loops.first().rows);
        QCOMPARE(one.removedMil,1000.0);
        QCOMPARE(one.loopBreaks,QSet<qsizetype>{4});
        for (auto row : list.loops.first().rows) {
            const auto keep=pt::pruneSimpleRoutes(s,net,0,mode,{},4,{row});
            QVERIFY2(keep.preview,qPrintable(keep.error));
            QCOMPARE(keep.loopBreaks,QSet<qsizetype>{2});
            QCOMPARE(keep.rows,QList<qsizetype>{2});
            QCOMPARE(keep.removedMil,400.0);
        }
        const auto other=pt::pruneSimpleRoutes(s,net,0,mode,{},7,{6});
        QVERIFY(other.preview);
        QCOMPARE(other.rows,QList<qsizetype>{0});
        for (int bad : {-1,0,1,2,3,6,7,9}) {
            const auto denied=pt::pruneSimpleRoutes(s,net,0,mode,{},4,{bad});
            QVERIFY(!denied.preview && denied.rows.isEmpty() && !denied.error.isEmpty());
        }
        QVERIFY(!pt::pruneSimpleRoutes(s,net,0,mode,{},{},{4}).error.isEmpty());
        QVERIFY(!pt::pruneSimpleRoutes(s,net,0,pt::RoutePruneMode::Loops,{},{},{4}).preview);
        const auto all=pt::pruneSimpleRoutes(s,net,0,pt::RoutePruneMode::Loops);
        QCOMPARE(all.removedMil,2200.0);
        QVERIFY(!pt::pruneSimpleRoutes(s,net,0,pt::RoutePruneMode::Loops,{},4).preview);
        for (int bad : {-1,0,3,5,8,9}) {
            const auto denied=pt::pruneSimpleRoutes(s,net,0,mode,{},bad);
            QVERIFY(!denied.preview && denied.rows.isEmpty() && !denied.error.isEmpty());
        }
        QVERIFY(s.editBlock(one.rows,s.revision(),pt::BlockAction::Remove,{},1));
        const auto next=pt::pruneSimpleRoutes(s,net,0,mode);
        QCOMPARE(next.loops.size(),1);
        const auto two=pt::pruneSimpleRoutes(s,net,0,mode,{},next.loops.first().cut);
        QVERIFY(two.preview && all.preview);
        QCOMPARE(two.preview->sourceBytes,all.preview->sourceBytes);
        QVERIFY(s.undo());
        QCOMPARE(s.document().encode(),orig);
        QVERIFY(s.addTrack({500,900},{350,900},12,1));
        QVERIFY(!pt::pruneSimpleRoutes(s,net,0,mode).error.isEmpty());
    }
    void keepLoopPathAtJunction() {
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500})); QVERIFY(s.addPart({500,1500})); QVERIFY(s.addPart({1200,1000}));
        pt::Netlist net;
        net.nets.append({"A",{{"R1-1"},{"R2-1"},{"R3-1"}}});
        QVERIFY(s.addTrack({500,500},{500,900},12,1));
        QVERIFY(s.addTrack({500,1000},{500,900},12,1));
        QVERIFY(s.addTrack({500,1000},{500,1200},12,1));
        QVERIFY(s.addTrack({500,1200},{500,1500},12,1));
        QVERIFY(s.addTrack({500,1000},{1200,1000},12,1));
        QVERIFY(s.addTrack({500,500},{100,500},12,1));
        QVERIFY(s.addTrack({100,500},{100,1500},12,1));
        QVERIFY(s.addTrack({100,1500},{500,1500},12,1));
        constexpr auto mode=pt::RoutePruneMode::SingleLoop;
        const auto normal=pt::pruneSimpleRoutes(s,net,0,mode,{},6);
        QVERIFY2(normal.preview,qPrintable(normal.error));
        QCOMPARE(normal.rows,QList<qsizetype>({5,6,7}));
        const auto scan=pt::pruneSimpleRoutes(s,net,0,mode);
        QCOMPARE(scan.loops.size(),1);
        const auto& paths=scan.loops.first().alternatives;
        QCOMPARE(paths.size(),2);
        QCOMPARE(paths.first().cut,0);
        QCOMPARE(paths.first().rows,QList<qsizetype>({0,1}));
        QCOMPARE(paths.last().cut,3);
        QCOMPARE(paths.last().rows,QList<qsizetype>({2,3}));
        for (auto invalid : {-1,1,2,4,5,6,7,8}) {
            const auto bad=pt::pruneSimpleRoutes(s,net,0,mode,{},6,{5},invalid);
            QVERIFY(!bad.error.isEmpty() && !bad.preview && bad.rows.isEmpty());
        }
        QVERIFY(!pt::pruneSimpleRoutes(s,net,0,mode,{},{},{},3).error.isEmpty());
        QVERIFY(!pt::pruneSimpleRoutes(s,net,0,pt::RoutePruneMode::Loops,{},{},{},3).preview);
        for (const auto& path : paths) {
            const auto chosen=pt::pruneSimpleRoutes(s,net,0,mode,{},6,{},path.cut);
            QVERIFY2(chosen.preview,qPrintable(chosen.error));
            QCOMPARE(chosen.rows,path.rows);
            QCOMPARE(chosen.loopBreaks,QSet<qsizetype>{path.cut});
            const auto kept=pt::pruneSimpleRoutes(s,net,0,mode,{},6,{7},path.cut);
            QVERIFY2(kept.preview,qPrintable(kept.error));
            QCOMPARE(kept.preview->sourceBytes,chosen.preview->sourceBytes);
        }
        const auto protectThird=pt::pruneSimpleRoutes(s,net,0,mode,{},6,{2},0);
        QVERIFY(protectThird.preview);
        QCOMPARE(protectThird.rows,paths.first().rows);
        QVERIFY(!pt::pruneSimpleRoutes(s,net,0,mode,{},6,{2},3).preview);
        QCOMPARE(pt::pruneSimpleRoutes(s,net,0,mode,{},6,{2}).rows,normal.rows);
        for (auto row : normal.rows) {
            const auto kept=pt::pruneSimpleRoutes(s,net,0,mode,{},6,{row});
            QVERIFY2(kept.preview,qPrintable(kept.error));
            QCOMPARE(kept.rows,QList<qsizetype>({0,1}));
            QCOMPARE(kept.loopBreaks,QSet<qsizetype>{0});
            QCOMPARE(kept.removedMil,500.0);
        }
    }
    void compareFourLoopPaths() {
        pt::StudioSession s;
        pt::Netlist net;
        net.nets.append({"A",{{"R1-1"},{"R2-1"},{"R3-1"},{"R4-1"}}});
        for (const auto p : {QPoint(500,500),QPoint(500,1500),QPoint(1200,800),QPoint(1200,1200)})
            QVERIFY(s.addPart(p));
        QVERIFY(s.addTrack({500,500},{500,800},12,1));
        QVERIFY(s.addTrack({500,1200},{500,800},12,1));
        QVERIFY(s.addTrack({500,1200},{500,1500},12,1));
        QVERIFY(s.addTrack({500,800},{1200,800},12,1));
        QVERIFY(s.addTrack({500,1200},{1200,1200},12,1));
        QVERIFY(s.addTrack({500,500},{100,500},12,1));
        QVERIFY(s.addTrack({100,500},{100,1500},12,1));
        QVERIFY(s.addTrack({100,1500},{500,1500},12,1));
        constexpr auto mode=pt::RoutePruneMode::SingleLoop;
        const auto scan=pt::pruneSimpleRoutes(s,net,0,mode);
        QVERIFY2(scan.loops.size()==1,qPrintable(scan.error));
        const auto& group=scan.loops.first();
        QCOMPARE(group.rows,QList<qsizetype>({5,6,7}));
        QCOMPARE(group.alternatives.size(),3);
        QCOMPARE(group.alternatives.at(0).cut,1);
        QCOMPARE(group.alternatives.at(1).cut,2);
        QCOMPARE(group.alternatives.at(2).cut,0);
        for (const auto& path : group.alternatives) {
            QCOMPARE(path.rows,QList<qsizetype>{path.cut});
            const auto plan=pt::pruneSimpleRoutes(s,net,0,mode,{},group.cut,{7},path.cut);
            QVERIFY2(plan.preview,qPrintable(plan.error));
            QCOMPARE(plan.rows,path.rows);
            QVERIFY(!pt::pruneSimpleRoutes(s,net,0,mode,{},group.cut,{path.cut},path.cut).preview);
        }
        QVERIFY(!pt::pruneSimpleRoutes(s,net,0,mode,{},group.cut,{3},1).preview);
        const auto choose=[&](const QSet<qsizetype>& keep,std::optional<qsizetype> cut={}) {
            return pt::pruneSimpleRoutes(s,net,0,mode,{},group.cut,keep,cut);
        };
        QCOMPARE(choose({1,2,0}).rows,group.rows);
        QCOMPARE(choose({5,7,1}).rows,QList<qsizetype>{2});
        QCOMPARE(choose({5,7,1},0).rows,QList<qsizetype>{0});
        QCOMPARE(choose({5,1,2}).rows,QList<qsizetype>{0});
        const auto allKept=choose({5,1,2,0});
        QCOMPARE(choose({5,1,2,0},0).error,allKept.error);
        QVERIFY(allKept.error.contains("全部路径均受保护"));
        for (const auto& rejected : {allKept,choose({5,1,2,0},0),choose({5,1},1),choose({5,1,3}),choose({0,2,-1})})
            QVERIFY(!rejected.preview && rejected.rows.isEmpty() && rejected.loopBreaks.isEmpty() && !rejected.error.isEmpty());
    }
    void rejectSharedLoops() {
        constexpr auto mode=pt::RoutePruneMode::SingleLoop;
        pt::Netlist net;
        net.nets.append({"A",{{"R1-1"},{"R2-1"}}});
        for (bool shareEdge : {false,true}) {
            pt::StudioSession s;
            QVERIFY(s.addPart({500,500})); QVERIFY(s.addPart({500,1500}));
            QVERIFY(s.addTrack({500,500},{500,1000},12,1));
            QVERIFY(s.addTrack({500,1000},{500,1500},12,1));
            QVERIFY(s.addTrack({500,500},{200,500},12,1));
            QVERIFY(s.addTrack({200,500},{200,1000},12,1));
            QVERIFY(s.addTrack({200,1000},{500,1000},12,1));
            const int y=shareEdge ? 500 : 1000;
            QVERIFY(s.addTrack({500,y},{650,y},12,1));
            QVERIFY(s.addTrack({650,y},{650,1500},12,1));
            QVERIFY(s.addTrack({650,1500},{500,1500},12,1));
            const auto all=pt::pruneSimpleRoutes(s,net,0,pt::RoutePruneMode::Loops);
            QVERIFY2(all.preview && all.loopBreaks.size()==2,qPrintable(all.error));
            const auto scan=pt::pruneSimpleRoutes(s,net,0,mode);
            QVERIFY(!scan.preview && scan.loops.isEmpty() && scan.error.contains("独立"));
            for (auto row : all.loopBreaks) QVERIFY(!pt::pruneSimpleRoutes(s,net,0,mode,{},row).preview);
        }
    }

    void rejectSingleAccessLoop() {
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500})); QVERIFY(s.addPart({500,1500}));
        pt::Netlist net;
        net.nets.append({"A",{{"R1-1"},{"R2-1"}}});
        QVERIFY(s.addTrack({500,500},{500,1500},12,1));
        QVERIFY(s.addTrack({500,500},{200,500},12,1));
        QVERIFY(s.addTrack({200,500},{200,200},12,1));
        QVERIFY(s.addTrack({200,200},{500,200},12,1));
        QVERIFY(s.addTrack({500,200},{500,500},12,1));
        const auto all=pt::pruneSimpleRoutes(s,net,0,pt::RoutePruneMode::Loops);
        QVERIFY2(all.preview && all.loopBreaks.size()==1,qPrintable(all.error));
        QCOMPARE(all.rows,QList<qsizetype>({1,2,3,4}));
        constexpr auto mode=pt::RoutePruneMode::SingleLoop;
        const auto scan=pt::pruneSimpleRoutes(s,net,0,mode);
        QVERIFY(!scan.preview && scan.loops.isEmpty() && scan.error.contains("接入点"));
        QVERIFY(!pt::pruneSimpleRoutes(s,net,0,mode,{},*all.loopBreaks.cbegin()).preview);
    }

    void pruneEndpointLoop() {
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500}));
        QVERIFY(s.addPart({500,1500}));
        QVERIFY(s.addTrack({500,500},{500,1500},12,1));
        pt::Netlist net;
        net.nets.append({"A",{{"R1-1"},{"R2-1"}}});
        QVERIFY(!pt::pruneSimpleRoutes(s,net,0,pt::RoutePruneMode::Loops).preview);
        QVERIFY(s.addTrack({500,500},{200,500},12,1));
        QVERIFY(s.addTrack({200,500},{200,1500},12,1));
        QVERIFY(s.addTrack({200,1500},{500,1500},12,1));
        const auto bytes = s.document().encode();
        const auto result = pt::pruneSimpleRoutes(s,net,0,pt::RoutePruneMode::Loops);
        QVERIFY2(result.preview,qPrintable(result.error));
        QCOMPARE(result.removedMil,1600.0);
        QCOMPARE(result.rows,QList<qsizetype>({1,2,3}));
        QCOMPARE(result.loopBreaks,QSet<qsizetype>{2});
        QVERIFY(s.editBlock(result.rows,s.revision(),pt::BlockAction::Remove,{},1));
        QCOMPARE(s.document().encode(),result.preview->sourceBytes);
        QVERIFY(s.undo());
        QCOMPARE(s.document().encode(),bytes);
        QVERIFY(s.addTrack({200,500},{100,500},12,1));
        QVERIFY(!pt::pruneSimpleRoutes(s,net,0,pt::RoutePruneMode::Loops).preview);
        QVERIFY(s.undo());
        QVERIFY(s.addHole({200,1000},80,30,true));
        QVERIFY(!pt::pruneSimpleRoutes(s,net,0,pt::RoutePruneMode::Loops).preview);
    }

    void jointPlacementAndRouting() {
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500})); QVERIFY(s.addPart({500,1500}));
        QVERIFY(s.addTrack({500,500},{500,1500},12,1));
        QVERIFY(s.addTrack({800,500},{800,1500},12,1));
        QVERIFY(s.setPartLocked(1,true));
        pt::Netlist nets;
        nets.nets.append({"A",{{"R1-1"},{"R2-1"}}});
        nets.nets.append({"B",{{"R1-2"},{"R2-2"}}});
        const auto original=s.document().encode();
        const auto rev=s.revision();
        using Plan=pt::RouteOptimization;
        const auto plan=Plan::relayout(s,nets,50,100,{});
        QVERIFY2(plan.preview(),qPrintable(plan.error()));
        QCOMPARE(s.revision(),rev);
        QCOMPARE(s.document().encode(),original);
        QVERIFY(plan.report().first().contains("2000.00 → 400.00"));
        QString reason;
        auto changed=nets; changed.nets[1].name="C";
        QVERIFY(!plan.apply(s,changed,&reason));
        QVERIFY(s.setPartLocked(2,true));
        QVERIFY(!plan.apply(s,nets,&reason));
        QVERIFY(!Plan::relayout(s,nets,50,100,{}).preview());
        QVERIFY(s.setPartLocked(2,false));
        QVERIFY2(plan.apply(s,nets,&reason),qPrintable(reason));
        QCOMPARE(s.document().encode(),plan.preview()->sourceBytes);
        QCOMPARE(s.document().parts[0].origin,QPoint(500,500));
        QCOMPARE(s.document().parts[1].origin,QPoint(500,300));
        QCOMPARE(s.deletedCount(),0);
        QCOMPARE(s.document().tracks.size(),2);
        const auto report=pt::checkDesign(*s.snapshot(),&nets);
        QVERIFY(!report.violations && !report.unresolved);
        QVERIFY(!Plan::relayout(s,nets,50,100,{}).preview());
        QVERIFY(s.undo()); QCOMPARE(s.document().encode(),original);
        QVERIFY(!plan.apply(s,nets,&reason));
        QVERIFY(s.redo()); QCOMPARE(s.document().encode(),plan.preview()->sourceBytes);
        QVERIFY(s.undo());
        QVERIFY(!Plan::relayout(s,nets,50,10,{}).preview());
        QVERIFY(s.removeItem(1,s.revision()));
        QVERIFY(!Plan::relayout(s,nets,50,100,{}).preview());
        QVERIFY(s.addTrack({800,500},{800,1500},20,1));
        QVERIFY(!Plan::relayout(s,nets,50,100,{}).preview());
    }

    void ripupRouteTransaction() {
        pt::StudioSession s;
        QVERIFY(s.addPart({400,500}));
        QVERIFY(s.addPart({400,1500}));
        QVERIFY(s.addTrack({400,500},{200,500},12,1));
        QVERIFY(s.addTrack({200,500},{200,1500},12,1));
        QVERIFY(s.addTrack({200,1500},{400,1500},12,1));
        QVERIFY(s.addTrack({700,500},{700,1500},20,1));
        QVERIFY(s.addTrack({1200,900},{1900,900},12,1));
        pt::Netlist net;
        net.nets.append({"A",{{"R1-1"},{"R2-1"}}});
        net.nets.append({"B",{{"R1-2"},{"R2-2"}}});
        pt::RouterOptions options;
        options.net = 0;
        options.layers = {6};
        const auto old = s.document().encode();
        const auto rev = s.revision();
        const auto removal = pt::previewNetRemoval(s,net,0);
        QVERIFY2(removal.preview,qPrintable(removal.error));
        QCOMPARE(removal.removedRows.size(),3);
        QCOMPARE(removal.preview->tracks.size(),6);
        const auto prior = s.snapshot();
        QCOMPARE(prior->pads.size(),4);
        QCOMPARE(removal.preview->pads.size(),prior->pads.size());
        for (qsizetype i = 0; i < prior->pads.size(); ++i) {
            const auto& a = prior->pads.at(i);
            const auto& b = removal.preview->pads.at(i);
            QCOMPARE(b.name,a.name);
            QCOMPARE(b.source.component,a.source.component);
            QCOMPARE(b.center,a.center);
            QCOMPARE(b.drill,a.drill);
        }
        const auto remaining = pt::planAirwires(*removal.preview,net);
        QCOMPARE(remaining.edges.size(),1);
        QCOMPARE(remaining.edges.first().net,0);
        QVERIFY(!pt::previewNetRemoval(s,net,-1).preview);
        QCOMPARE(s.document().encode(),old);
        const auto result = pt::rerouteStudio(s,net,options);
        QVERIFY2(result.preview,qPrintable(result.error));
        QCOMPARE(result.removedRows.size(),3);
        QCOMPARE(result.tracks.size(),1);
        QCOMPARE(result.tracks.first().layer,6);
        QVERIFY(!s.replaceRouting(rev,result.removedRows,result.tracks,result.vias,"wrong"));
        QVERIFY(!s.replaceRouting(rev,{5},result.tracks,result.vias,result.preview->sourceBytes));
        QCOMPARE(s.revision(),rev);
        QCOMPARE(s.document().encode(),old);
        QVERIFY(s.replaceRouting(rev,result.removedRows,result.tracks,result.vias,result.preview->sourceBytes));
        QCOMPARE(s.deletedCount(),0);
        QCOMPARE(s.document().tracks.size(),3);
        QCOMPARE(s.document().tracks.first().width,20);
        QCOMPARE(s.document().tracks.at(1).start,QPoint(1200,900));
        QCOMPARE(s.document().encode(),result.preview->sourceBytes);
        QVERIFY(s.undo());
        QCOMPARE(s.document().encode(),old);
        QVERIFY(!s.replaceRouting(rev,result.removedRows,result.tracks,result.vias,result.preview->sourceBytes));
        QVERIFY(s.canRedo());
        options.net = -1;
        const auto all = pt::rerouteStudio(s,net,options);
        QVERIFY2(all.preview,qPrintable(all.error));
        QCOMPARE(all.removedRows.size(),4);
        QCOMPARE(all.replacedNets.size(),2);
        QVERIFY(s.addTrack({400,500},{400,200},12,1));
        QVERIFY(!pt::rerouteStudio(s,net,options).preview);
        QVERIFY(s.undo());
        QVERIFY(s.addHole({200,900},80,30,false));
        QVERIFY(!pt::rerouteStudio(s,net,options).preview);
    }

    void gerberCoordinateFormatsAndDistances() {
        const QByteArray header="%MOMM*%\n%ADD12C,0.500*%\n%LPD*%\nG54D12*\n";
        const QByteArray absolute="%FSLAX24Y24*%\n"+header+
            "X-10000Y20000D03*\nX20000Y60000D02*\nX50000Y60000D01*\nX50000Y20000D03*\nM02*\n";
        const QByteArray delta="%FSTIX24Y24*%\n"+header+
            "X-01Y02D03*\nX03Y04D02*\nX03Y0D01*\nX0Y-04D03*\nM02*\n";
        const auto a=pt::GerberPlot::parse(absolute), b=pt::GerberPlot::parse(delta);
        QVERIFY2(a.error.isEmpty(),qPrintable(a.error));
        QVERIFY2(b.error.isEmpty(),qPrintable(b.error));
        QVERIFY(!a.trailing && !a.incremental && b.trailing && b.incremental);
        QCOMPARE(a.bounds,b.bounds);
        QCOMPARE(a.marks.size(),3);
        for (int i=0; i<3; ++i) QVERIFY(a.marks[i].area==b.marks[i].area);
        QCOMPARE(b.lightOn,3.0); QCOMPARE(b.lightOff,9.0);
        const auto arc=pt::GerberPlot::parse("%FSLIX25Y25*%\n"+QByteArray(header).replace("MOMM","MOIN")+
            "G75*\nX100000Y0D02*\nG03*\nX-100000Y100000I-100000J0D01*\nM02*\n");
        QVERIFY2(arc.error.isEmpty(),qPrintable(arc.error));
        QCOMPARE(arc.lightOn,25.4*std::acos(-1.0)/2);
        QCOMPARE(arc.lightOff,0.0);
        const auto fixed=pt::GerberPlot::parse("%FSTAX24Y24*%\n"+header+"X-010000Y020000D03*\nM02*\n");
        QCOMPARE(fixed.bounds.center(),QPointF(-1,2));
        const QList<QByteArray> invalid={QByteArray(delta).replace("Y24","Y25"),QByteArray(delta).replace("X03","X0300000"),
            QByteArray(delta).replace("G54D12","G54D23"),QByteArray(delta).replace("FSTI","FSNI"),
            "%FSLIX41Y41*%\n"+header+"X99999Y0D03*\nX1Y0D03*\nM02*\n"};
        for (const auto& bytes : invalid) {
            const auto rejected=pt::GerberPlot::parse(bytes);
            QVERIFY(!rejected.error.isEmpty() && rejected.marks.isEmpty());
        }
    }
    void rebuildGerberCopy() {
        const QByteArray input="%FSTIX24Y24*%\n%MOIN*%\n%ADD10C,0.001*%\n%ADD11R,0.040X0.025*%\n"
            "%LPD*%\nG54D11*\nX01Y02D03*\nD10*\nX01Y0D02*\nX01Y01D01*\n%LPC*%\n"
            "G75*\nG03*\nX-01Y01I-01J0D01*\nM02*\n";
        const auto plot=pt::GerberPlot::parse(input);
        QVERIFY2(plot.error.isEmpty(),qPrintable(plot.error));
        auto edits=plot.operations;
        QCOMPARE(edits.size(),3);
        QCOMPARE(edits[0].x,1000000);
        QCOMPARE(edits[1].x,2000000);
        QCOMPARE(edits[1].endX,3000000);
        QCOMPARE(edits[2].i,-1000000);
        QVERIFY(!edits[2].dark);
        QByteArray bytes;
        const auto copy=plot.rebuild(edits,&bytes);
        QVERIFY2(copy.error.isEmpty(),qPrintable(copy.error));
        QVERIFY(bytes.contains("%FSLAX46Y46*%\r\n%MOIN*%"));
        QCOMPARE(copy.bounds,plot.bounds);
        for (int i=0; i<3; ++i) QVERIFY(copy.marks[i].area==plot.marks[i].area);
        edits.removeFirst();
        edits[0].x=-250001;
        edits[1].x+=500000; edits[1].endX+=500000;
        edits.append({11,true,pt::PlotKind::Flash,1500000,1700000,1500000,1700000});
        const auto moved=plot.rebuild(edits,&bytes);
        QVERIFY2(moved.error.isEmpty(),qPrintable(moved.error));
        QVERIFY(bytes.contains("X-250001Y2000000D02*"));
        QVERIFY(bytes.contains("X3500000Y3000000D02*"));
        QVERIFY(bytes.contains("%LPD*%\r\nD11*\r\nX1500000Y1700000D03*"));
        QCOMPARE(plot.operations.first().aperture,11);
        const auto reject=[&](QList<pt::PlotOperation> bad) {
            bytes="old";
            QVERIFY(!plot.rebuild(bad,&bytes).error.isEmpty());
            QVERIFY(bytes.isEmpty());
        };
        reject({});
        auto bad=edits; bad[0].aperture=11; reject(bad);
        bad=edits; bad[1].i=0; reject(bad);
        bad=edits; bad[0].x=10000000000LL; reject(bad);
        bad=edits; bad[2].x++; reject(bad);
        bad=edits; bad[2].aperture=999; reject(bad);
    }
    void gerberBlockActions() {
        using Action=pt::PlotBlockAction;
        const QByteArray data="%FSLAX24Y24*%\n%MOMM*%\n%ADD12C,1*%\n%LPD*%\nD12*\n"
            "X20000Y20000D03*\nX50000Y20000D02*\nX90000Y20000D01*\n%LPC*%\nX140000Y20000D03*\nM02*\n";
        const auto plot=pt::GerberPlot::parse(data);
        QVERIFY(plot.error.isEmpty());
        const QRectF box(1.5,1.5,5,1);
        const auto block=[&](Action action, qint64 dx=0, const pt::GerberPlot* imported=nullptr) {
            return pt::preparePlotBlock(plot,plot,action,box,dx,0,imported);
        };
        const auto moved=block(Action::Move,-4000000);
        QCOMPARE(moved.affected,1); QCOMPARE(moved.crossing,1); QCOMPARE(moved.operations[0].x,-2000000);
        QVERIFY(moved.operations[1]==plot.operations[1]);
        const auto duplicate=block(Action::Copy,1000000);
        QCOMPARE(duplicate.operations.size(),4); QCOMPARE(duplicate.operations.last().x,3000000);
        const auto trim=block(Action::OutsideDelete);
        QCOMPARE(trim.clears,1); QCOMPARE(trim.operations.size(),2); QVERIFY(trim.operations[1]==plot.operations[1]);
        const auto hole=block(Action::InsideDelete);
        QCOMPARE(hole.operations.size(),2); QVERIFY(hole.operations[0]==plot.operations[1]);
        QByteArray bytes;
        const auto selected=plot.rebuild(block(Action::Write).operations,&bytes);
        QCOMPARE(selected.operations.size(),1);
        const auto merged=block(Action::Read,1000000,&selected);
        QVERIFY(merged.operations==duplicate.operations);
        QVERIFY(!block(Action::Copy).error.isEmpty());
        QVERIFY(!block(Action::Move,9999000000LL).error.isEmpty());
        QVERIFY(!block(Action::Read).error.isEmpty());
        const auto conflict=pt::GerberPlot::parse(QByteArray(data).replace("C,1","C,2"));
        const auto inch=pt::GerberPlot::parse(QByteArray(data).replace("MOMM","MOIN"));
        QVERIFY(!block(Action::Read,0,&conflict).error.isEmpty());
        QVERIFY(!block(Action::Read,0,&inch).error.isEmpty());
        QCOMPARE(plot.operations.first().x,2000000);
    }
    void gerberSaveFormat() {
        const QByteArray data="%FSLAX46Y46*%\n%MOMM*%\n%ADD10C,1.27*%\n%ADD12R,1.27X2.54*%\n%LPD*%\nD10*\n"
            "X25400000Y50800000D03*\nX31750000Y50800000D01*\nG75*\nG03*\nX25400000Y57150000I-6350000J0D01*\nM02*\n";
        const auto source=pt::GerberPlot::parse(data);
        QVERIFY2(source.error.isEmpty(),qPrintable(source.error));
        QByteArray output;
        for (auto zeros : {pt::PlotZeros::Leading,pt::PlotZeros::Trailing,pt::PlotZeros::Fixed}) {
            for (bool incremental : {true,false}) {
                const pt::PlotFormat spec{2,4,zeros,incremental,true,true,true,false};
                const auto plot=source.rebuild(source.operations,&output,spec);
                QVERIFY2(plot.error.isEmpty(),qPrintable(plot.error));
                QCOMPARE(plot.metric,false); QCOMPARE(plot.incremental,incremental);
                QCOMPARE(plot.operations[2].i,-250000);
                QCOMPARE(plot.tools.value(12).height,2.54);
                QVERIFY(!output.contains('\r') && output.contains("G54D10*") && !output.contains("D02*"));
                if (zeros==pt::PlotZeros::Fixed) QVERIFY(output.contains("X010000Y020000D03*"));
                if (incremental && zeros==pt::PlotZeros::Trailing) QVERIFY(output.contains("X-0025Y0025I-0025J0D01*"));
                pt::PlotFormat back;
                back.changeUnit=true;
                QByteArray restored;
                const auto roundtrip=plot.rebuild(plot.operations,&restored,back);
                QVERIFY2(roundtrip.error.isEmpty(),qPrintable(roundtrip.error));
                QVERIFY(roundtrip.operations==source.operations);
                QCOMPARE(roundtrip.tools.value(10).width,1.27);
            }
        }
        pt::PlotFormat spec;
        spec.changeUnit=true;
        const auto inexact=pt::GerberPlot::parse(QByteArray(data).replace("C,1.27","C,1.26"));
        QVERIFY(!inexact.rebuild(inexact.operations,&output,spec).error.isEmpty() && output.isEmpty());
        auto marks=source.operations; marks.first().x+=1; marks.first().endX+=1;
        QVERIFY(!source.rebuild(marks,&output,spec).error.isEmpty() && output.isEmpty());
        spec.changeUnit=false; spec.integers=1;
        QVERIFY(!source.rebuild(source.operations,&output,spec).error.isEmpty() && output.isEmpty());
        spec.integers=4; spec.decimals=1;
        QVERIFY(!source.rebuild(source.operations,&output,spec).error.isEmpty() && output.isEmpty());
    }
    void gerberMatchingCodes() {
        const QByteArray input="%FSLAX24Y24*%\n%MOMM*%\n%ADD10C,1*%\n%ADD11R,1X2*%\n%ADD12C,2*%\n%LPD*%\nD10*\n"
            "X10000Y10000D03*\nX20000Y20000D03*\nX30000Y20000D01*\nG75*\nG03*\nX20000Y30000I-10000J0D01*\n"
            "D12*\nX90000Y20000D03*\n%LPC*%\nD10*\nX20000Y20000D03*\nG01*\nX30000Y20000D01*\nM02*\n";
        const auto plot=pt::GerberPlot::parse(input);
        QVERIFY2(plot.error.isEmpty(),qPrintable(plot.error));
        QVERIFY(plot.matchingOperations(-1).isEmpty() && plot.matchingOperations(7).isEmpty());
        QCOMPARE(plot.matchingOperations(0),QList<int>({0,1}));
        QCOMPARE(plot.matchingOperations(3),QList<int>({2,3}));
        QCOMPARE(plot.matchingOperations(4),QList<int>({4}));
        QCOMPARE(plot.matchingOperations(5),QList<int>({5}));
        QCOMPARE(plot.matchingOperations(6),QList<int>({6}));
        auto edits=plot.operations;
        for (auto i : plot.matchingOperations(0)) edits[i].aperture=11;
        for (auto i : plot.matchingOperations(3)) edits[i].aperture=12;
        QByteArray file;
        const auto result=plot.rebuild(edits,&file);
        QVERIFY2(result.error.isEmpty(),qPrintable(result.error));
        QCOMPARE(result.tools.value(11).flashes,2);
        QCOMPARE(result.tools.value(12).lines,1);
        QCOMPARE(result.tools.value(12).arcs,1);
        QCOMPARE(result.tools.value(10).lines,1);
        QVERIFY(result.operations.sliced(4)==plot.operations.sliced(4));
    }
    void gerberGridAndOrigin() {
        using Plot=pt::GerberPlot;
        QCOMPARE(Plot::snap(-25,10),-30);
        QCOMPARE(Plot::snap(25,10),30);
        QCOMPARE(Plot::snap(-24,10),-20);
        QCOMPARE(Plot::snap(8,3),9);
        QCOMPARE(Plot::snap(-1001,0),-1001);
        const auto p=Plot::parse("%FSLAX24Y24*%\n%MOIN*%\n%ADD10C,0.5*%\n%LPD*%\nD10*\nX20000Y30000D03*\n"
            "X40000Y-20000D02*\nX30000Y-30000D01*\nG75*\nG03*\nX-10000Y10000I-40000J0D01*\nM02*\n");
        QVERIFY2(p.error.isEmpty(),qPrintable(p.error));
        auto next=p.atOrigin();
        QCOMPARE(next[0].x,3000000); QCOMPARE(next[0].y,6000000);
        QCOMPARE(next[1].endY,0); QCOMPARE(next[2].endX,0); QCOMPARE(next[2].i,-4000000);
        QByteArray bytes;
        const auto moved=p.rebuild(next,&bytes);
        QVERIFY2(moved.error.isEmpty(),qPrintable(moved.error));
        QVERIFY(moved.atOrigin()==next);
        QCOMPARE(moved.lightOn,p.lightOn);
        QCOMPARE(moved.lightOff,p.lightOff);
        const auto wide=Plot::parse("%FSLAX41Y41*%\n%MOMM*%\n%ADD10C,1*%\n%LPD*%\nD10*\nX-60000Y0D03*\nX60000Y0D03*\nM02*\n");
        QVERIFY(wide.error.isEmpty());
        QVERIFY(!wide.rebuild(wide.atOrigin(),&bytes).error.isEmpty() && bytes.isEmpty());
    }
    void vectorReviewPostScript() {
        const QByteArray input="G04 private label*\n%FSLAX24Y24*%\n%MOMM*%\n%ADD10R,20X10*%\n%ADD11C,2*%\n"
            "%LPD*%\nD10*\nX0Y0D03*\n%LPC*%\nD11*\nX0Y0D03*\n%LPD*%\nX-50000Y10000D02*\nX50000Y10000D01*\n"
            "G75*\nG03*\nX40000Y20000I-10000J0D01*\nM02*\n";
        const auto plot=pt::GerberPlot::parse(input);
        QVERIFY2(plot.error.isEmpty(),qPrintable(plot.error));
        QString error;
        const auto eps=plot.postScript(true,25.4,25.4,&error);
        QVERIFY2(error.isEmpty(),qPrintable(error));
        QVERIFY(eps.startsWith("%!PS-Adobe-3.0 EPSF-3.0\n"));
        QVERIFY(eps.contains("%%BoundingBox: 0 0 72 72\n"));
        QVERIFY(eps.contains("0.000000 18.000000 moveto"));
        QVERIFY(eps.contains(" curveto\n"));
        QCOMPARE(eps.count("newpath\n"),4);
        QVERIFY(!eps.contains("private label") && !eps.contains("showpage") && !eps.contains("setpagedevice"));
        const auto ps=plot.postScript(false,25.4,25.4,&error);
        QVERIFY(ps.startsWith("%!PS-Adobe-3.0\n"));
        QVERIFY(ps.contains("/PageSize [72.000000 72.000000]"));
        QVERIFY(ps.endsWith("grestore\nshowpage\n%%EOF\n"));
        QVERIFY(plot.postScript(false,0,29,&error).isEmpty() && !error.isEmpty());
        QVERIFY(plot.postScript(true,2001,1,&error).isEmpty());
        QVERIFY(plot.postScript(true,qQNaN(),1,&error).isEmpty());
        QVERIFY(pt::GerberPlot().postScript(true,1,1,&error).isEmpty());
    }
    void readGerberArtwork() {
        pt::StudioSession s;
        QVERIFY(s.addTrack({300,600},{1200,600},24,1));
        QVERIFY(s.addArc({{800,800},200,15,20,1}));
        QVERIFY(s.addHole({1500,500},80,30,true));
        QVERIFY(s.addZone({1700,500},{1800,600},1));
        for (const bool mm : {true,false}) {
            const auto bytes = pt::gerberOutput(*s.snapshot(),1,mm).bytes;
            const auto plot = pt::GerberPlot::parse(bytes);
            QVERIFY2(plot.error.isEmpty(),qPrintable(plot.error));
            QCOMPARE(plot.metric,mm);
            QCOMPARE(plot.marks.size(),7);
            QCOMPARE(plot.tools.size(),4);
            QVERIFY(plot.marks.at(3).area.contains(QPointF(941.42,941.42)*0.0254));
            QVERIFY(!plot.marks.at(3).area.contains(QPointF(941.42,658.58)*0.0254));
            QVERIFY(!pt::GerberPlot::parse(bytes+"G01*\n").error.isEmpty());
            QVERIFY(!pt::GerberPlot::parse(QByteArray(bytes).replace("M02*", "")).error.isEmpty());
            QVERIFY(!pt::GerberPlot::parse(QByteArray(bytes).replace("G03*", "G37*")).error.isEmpty());
            QVERIFY(!pt::GerberPlot::parse(QByteArray(bytes).replace("D10*", "D999*")).error.isEmpty());
            QVERIFY(!pt::GerberPlot::parse(QByteArray(bytes).replace("X46Y46", "X24Y24")).error.isEmpty());
        }
    }

    void independentPowerPlanes() {
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500}));
        QVERIFY(s.addPart({500,1500}));
        QVERIFY(s.addHole({1500,500},60,20,true));
        QVERIFY(s.addTrack({800,500},{1500,500},12,6));
        const auto board = s.snapshot();
        const auto parsed = pt::LegacyNetlistReader::parse("(\nGND\nR1-1\nR2-1\n)\n(\nVCC\nR1-2\nR2-2\n)\n");
        QVERIFY(parsed.succeeded());
        const auto& net = *parsed.netlist;
        pt::PlaneConfig config{"GND","VCC",25,20};
        const auto bytes = config.encode(*board,net);
        QVERIFY(!bytes.isEmpty());
        QVERIFY(pt::PlaneConfig::decode(bytes,*board,net));
        QVERIFY(!pt::PlaneConfig::decode(bytes+"x",*board,net));
        auto mismatch = net;
        mismatch.sha256.fill('f',64);
        QVERIFY(!pt::PlaneConfig::decode(bytes,*board,mismatch));
        const auto result = pt::buildPlaneStack(s.document(),*board,net,config);
        QVERIFY2(result.error.isEmpty(),qPrintable(result.error));
        QCOMPARE(result.layers.size(),2);
        QCOMPARE(result.layers.first().area,QRectF(25,25,2950,1950));
        QCOMPARE(result.layers.first().connections,2);
        QCOMPARE(result.layers.last().connections,3);
        QCOMPARE(result.layers.first().holes.last().diameter,100);
        QVERIFY(result.layers.last().holes.last().direct);
        QCOMPARE(pt::PlaneConfig::decode(bytes,*board,net)->groundSpoke,0);
        config.groundSpoke = 12;
        config.powerSpoke = 16;
        const auto profile = config.encode(*board,net);
        pt::DrcRules drc;
        drc.planeProfile = profile;
        const auto checked = pt::checkDesign(*board,&net,drc);
        QVERIFY2(checked.violations == 0 && checked.unresolved == 0,qPrintable(checked.text()));
        QVERIFY(profile.contains("PT Renew Planes 2"));
        const auto decoded = pt::PlaneConfig::decode(profile,*board,net);
        QVERIFY(decoded);
        QCOMPARE(decoded->powerSpoke,16);
        const auto thermal = pt::buildPlaneStack(s.document(),*board,net,*decoded);
        QVERIFY2(thermal.error.isEmpty(),qPrintable(thermal.error));
        const auto& relief = thermal.layers.first().holes.first();
        QCOMPARE(relief.spoke,12);
        QVERIFY(!relief.direct);
        QCOMPARE(relief.land,80);
        QCOMPARE(relief.diameter,120);
        QCOMPARE(relief.horizontalBridge(),QRectF(439,494,122,12));
        QCOMPARE(relief.verticalBridge(),QRectF(494,439,12,122));
        const auto plot = pt::planeArtwork(thermal.layers.first(),true);
        QVERIFY2(!plot.bytes.isEmpty(),qPrintable(plot.error));
        QCOMPARE(plot.bytes.count("%LPD*%"),2);
        QCOMPARE(plot.bytes.count("%LPC*%"),1);
        QCOMPARE(plot.bytes.count("D03*"),12);
        const auto parsedPlot = pt::GerberPlot::parse(plot.bytes);
        QVERIFY2(parsedPlot.error.isEmpty(),qPrintable(parsedPlot.error));
        const auto plotted = [&](QPointF mil) {
            bool copper = false;
            for (const auto& mark : parsedPlot.marks) if (mark.area.contains(mil*0.0254)) copper = mark.dark;
            return copper;
        };
        QVERIFY(plotted({550,500}));
        QVERIFY(!plotted({535,535}));
        QVERIFY(!plotted({800,500}));
        QVERIFY(plotted({610,500}));
        QVERIFY(plot.bytes.contains("R,3.098800X0.304800"));
        const auto imperial = pt::planeArtwork(thermal.layers.last(),false);
        QVERIFY(imperial.bytes.contains("%MOIN*%"));
        QCOMPARE(imperial.bytes.count("D03*"),11);
        QVERIFY(!imperial.bytes.contains("X1500000Y500000D03*"));
        QVERIFY(pt::planeArtwork({},true).bytes.isEmpty());
        QVERIFY(thermal.layers.last().holes.last().direct);
        QCOMPARE(thermal.layers.last().holes.last().spoke,0);
        config.groundSpoke = 41;
        QVERIFY(pt::buildPlaneStack(s.document(),*board,net,config).layers.isEmpty());
        config.groundSpoke = config.powerSpoke = 0;
        config.power="GND";
        QVERIFY(pt::buildPlaneStack(s.document(),*board,net,config).layers.isEmpty());
        config.power="VCC";
        config.gap=300;
        QVERIFY(pt::buildPlaneStack(s.document(),*board,net,config).layers.isEmpty());
        config.gap=20;
        QVERIFY(s.addZone({2000,500},{2200,900},12));
        QVERIFY(!pt::PlaneConfig::decode(bytes,*s.snapshot(),net));
        QVERIFY(pt::buildPlaneStack(s.document(),*s.snapshot(),net,config).layers.isEmpty());
    }

    void signalPlaneMesh() {
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500}));
        QVERIFY(s.addPart({500,1500}));
        QVERIFY(s.addZone({1300,100},{1500,1900},12));
        pt::Netlist net;
        net.nets.append({"GND",{{"R1-1"},{"R2-1"}}});
        net.nets.append({"SIG",{{"R1-2"},{"R2-2"}}});
        pt::PlaneOptions opt;
        opt.area = QRectF(200,200,2200,1600);
        const auto bytes = s.document().encode();
        for (int layer = 1; layer <= 6; ++layer) {
            opt.layer = layer;
            const auto isolated = pt::externalPlanePlan(s,nullptr,opt);
            QVERIFY2(isolated.preview,qPrintable(isolated.error));
            const auto check = pt::analyzeCopper(*isolated.preview,net);
            QCOMPARE(check.nets.first().state,pt::CopperNetState::Separated);
            QCOMPARE(check.nets.last().state,pt::CopperNetState::Separated);
            for (const auto& t : isolated.tracks) QCOMPARE(t.layer,layer);
        }
        opt.layer = 2;
        opt.net = 0;
        const auto result = pt::externalPlanePlan(s,&net,opt);
        QVERIFY2(result.preview,qPrintable(result.error));
        QCOMPARE(result.anchors,2);
        QVERIFY(result.removed > 0);
        QCOMPARE(s.document().encode(),bytes);
        for (const auto& t : result.tracks) {
            QVERIFY(t.start.x() < 1300 && t.end.x() < 1300);
            QVERIFY(opt.area.contains(t.start) && opt.area.contains(t.end));
        }
        const auto check = pt::analyzeCopper(*result.preview,net);
        QCOMPARE(check.nets.first().state,pt::CopperNetState::Connected);
        QCOMPARE(check.nets.last().state,pt::CopperNetState::Separated);
        QVERIFY(check.crossNetContacts.isEmpty() && check.uncertainCrossNetContacts.isEmpty());
        QVERIFY(s.appendRouting(s.revision(),result.tracks,{}));
        QVERIFY(pt::StudioDocument::decode(s.document().encode()));
        QVERIFY(s.undo());
        QCOMPARE(s.document().encode(),bytes);
        opt.layer = 9;
        QVERIFY(!pt::externalPlanePlan(s,&net,opt).preview);
        opt.layer = 1;
        opt.area = QRectF(1700,300,600,1200);
        QVERIFY(!pt::externalPlanePlan(s,&net,opt).preview);
        opt.area = QRectF(0,0,3000,2000);
        opt.grid = 10;
        QVERIFY(!pt::externalPlanePlan(s,&net,opt).preview);
        opt.grid = 100;
        net.nets[1].nodes[0].token = "R1-1";
        QVERIFY(!pt::externalPlanePlan(s,&net,opt).preview);
    }

    void smdToPowerGround() {
        auto pcb=pt::StudioDocument{}.encode();
        QByteArray parts;
        for (int i=0; i<4; ++i) {
            const auto p=QByteArray::number(i%2 ? 2400 : 500)+' '+QByteArray::number(i/2 ? 1500 : 500);
            parts+="COMP\r\nU"+QByteArray::number(i+1)+"\r\nSMD\r\nC\r\n"+(p+" 11 0 1 7\r\n").repeated(2)
                +p+" 2 2 2\r\nCP\r\n"+p+" 80 80 2 0 0 "+(i%2 ? "6" : "1")+"\r\n1\r\nENDCOMP\r\n";
        }
        pcb.replace("ENDPCB",parts+"ENDPCB");
        const auto net=pt::LegacyNetlistReader::parse("(\nGND\nU1-1\nU2-1\n)\n(\nVCC\nU3-1\nU4-1\n)\n").netlist;
        pt::StudioSession s;
        QVERIFY(s.load(pcb));
        pt::PlaneConfig config{"GND","VCC"};
        const auto plan=pt::planStringers(s,*net,config,{},50,12,80,30);
        QVERIFY2(plan.preview,qPrintable(plan.error));
        QCOMPARE(plan.tracks.size(),4); QCOMPARE(plan.vias.size(),4);
        QCOMPARE(plan.tracks.at(1).layer,6);
        QCOMPARE(plan.vias.at(0).center,QPoint(600,500));
        QVERIFY(pt::PlaneConfig::decode(plan.profile,*plan.preview,*net));
        QVERIFY(!pt::PlaneConfig::decode(plan.profile,*s.snapshot(),*net));
        QVERIFY(!pt::planStringers(s,*net,config,{},50,12,38,30).preview);
        config.gap=8;
        QVERIFY(!pt::planStringers(s,*net,config,{},50,12,80,30).preview);
        config.gap=20;
        QCOMPARE(s.document().encode(),pcb);
        QVERIFY(s.appendRouting(s.revision(),plan.tracks,plan.vias));
        QCOMPARE(s.document().encode(),plan.preview->sourceBytes);
        const auto built=pt::buildPlaneStack(s.document(),*s.snapshot(),*net,config);
        QVERIFY2(built.error.isEmpty(),qPrintable(built.error));
        QCOMPARE(built.layers[0].connections,2); QCOMPARE(built.layers[1].connections,2);
        pt::DrcRules rules; rules.planeProfile=plan.profile;
        const auto checked=pt::checkDesign(*s.snapshot(),net.get(),rules);
        QVERIFY2(!checked.violations && !checked.unresolved,qPrintable(checked.text()));
        QVERIFY(!pt::planStringers(s,*net,config,{},50,12,80,30).preview);
        QVERIFY(s.undo()); QCOMPARE(s.document().encode(),pcb);
        QVERIFY(s.addZone({1000,500},{1200,700},12));
        QVERIFY(!pt::planStringers(s,*net,config,{},50,12,80,30).preview);
    }
    void finishPassTransaction() {
        using F=pt::FinishPass;
        using Plan=pt::RouteOptimization;
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500})); QVERIFY(s.addPart({1500,1500}));
        QVERIFY(s.addTrack({800,500},{1500,500},12,1));
        QVERIFY(s.addTrack({1500,500},{1500,1500},12,1));
        QVERIFY(s.addTrack({1500,500},{1800,500},12,1));
        pt::Netlist nets;
        nets.nets.append({"A",{{"R1-2"},{"R2-1"}}});
        const auto before=s.document().encode();
        pt::FinishOptions opt;
        const auto plan=Plan::calculate(s,nets,opt);
        QVERIFY2(plan.preview(),qPrintable(plan.error()));
        QCOMPARE(plan.report().size(),6);
        QVERIFY(plan.report()[3].contains("1 次")); QVERIFY(plan.report()[5].contains("1 次"));
        QCOMPARE(s.document().encode(),before);
        QString why;
        auto other=nets; other.nets[0].nodes[0].token="R1-1";
        QVERIFY(!plan.apply(s,other,&why));
        QVERIFY2(plan.apply(s,nets,&why),qPrintable(why));
        QCOMPARE(s.document().arcs.size(),1);
        QCOMPARE(s.document().arcs.first().center,QPoint(1450,550));
        QCOMPARE(s.document().tracks.size(),2);
        QCOMPARE(s.document().encode(),plan.preview()->sourceBytes);
        QCOMPARE(s.deletedCount(),0);
        QVERIFY(s.undo()); QCOMPARE(s.document().encode(),before);
        QVERIFY(!plan.apply(s,nets,&why)); QVERIFY(s.redo());
        QCOMPARE(s.document().encode(),plan.preview()->sourceBytes);
        opt.passes={F::Corners}; QVERIFY(!Plan::calculate(s,nets,opt).preview());
        opt.passes={F::Loops,F::Loops}; QVERIFY(!Plan::calculate(s,nets,opt).preview());
    }
    void finishReductionPasses() {
        using F=pt::FinishPass;
        using Plan=pt::RouteOptimization;
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500})); QVERIFY(s.addPart({500,1500}));
        pt::Netlist nets; nets.nets.append({"A",{{"R1-1"},{"R2-1"}}});
        pt::FinishOptions opt;
        auto via=s;
        QVERIFY(via.addTrack({500,500},{500,1000},12,1));
        QVERIFY(via.addTrack({500,1000},{500,1500},12,6));
        QVERIFY(via.addHole({500,1000},60,30,true));
        opt.passes={F::MinimizeVias};
        const auto single=Plan::calculate(via,nets,opt);
        QVERIFY2(single.preview(),qPrintable(single.error()));
        QVERIFY(single.preview()->vias.isEmpty()); QCOMPARE(via.document().holes.size(),1);
        auto two=s;
        QVERIFY(two.addHole({500,800},80,30,true)); QVERIFY(two.addHole({500,1200},80,30,true));
        QVERIFY(two.addTrack({500,500},{500,800},12,1));
        QVERIFY(two.addTrack({500,1200},{500,800},12,6));
        QVERIFY(two.addTrack({500,1200},{500,1500},12,1));
        opt.passes={F::TwoVias};
        const auto pair=Plan::calculate(two,nets,opt);
        QVERIFY2(pair.preview(),qPrintable(pair.error())); QVERIFY(pair.preview()->vias.isEmpty());
        QVERIFY(s.addTrack({500,500},{200,500},12,1));
        QVERIFY(s.addTrack({200,500},{200,1500},12,1));
        QVERIFY(s.addTrack({200,1500},{500,1500},12,1));
        opt.passes={F::DoubleBack};
        const auto direct=Plan::calculate(s,nets,opt);
        QVERIFY2(direct.preview(),qPrintable(direct.error()));
        QCOMPARE(direct.preview()->tracks.size(),5);
        auto blocked=s; QVERIFY(blocked.addZone({450,800},{550,1200},12));
        QVERIFY(!Plan::calculate(blocked,nets,opt).preview());
        QVERIFY(s.addTrack({500,500},{500,1500},12,1));
        opt.passes={F::Loops};
        const auto loop=Plan::calculate(s,nets,opt);
        QVERIFY2(loop.preview(),qPrintable(loop.error())); QCOMPARE(loop.preview()->tracks.size(),5);
        QCOMPARE(loop.preview()->tracks.last().start,QPointF(500,500));
        QCOMPARE(loop.preview()->tracks.last().end,QPointF(500,1500));
    }
    void orderedRoutePasses() {
        using P=pt::RoutePass;
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500})); QVERIFY(s.addPart({1800,500})); QVERIFY(s.addPart({500,1500}));
        pt::Netlist net;
        net.nets.append({"H",{{"R1-2"},{"R2-1"}}});
        net.nets.append({"V",{{"R1-1"},{"R3-1"}}});
        pt::RouterOptions options;
        options.passes={P::Horizontal}; options.processPreRoutes=true;
        const auto before=s.document().encode();
        const auto partial=pt::routeStudio(s,net,options);
        QVERIFY(!partial.preview && partial.tracks.isEmpty() && partial.vias.isEmpty());
        QVERIFY(partial.passReport.last().contains("剩余 1"));
        options.passes.append(P::Vertical);
        const auto full=pt::routeStudio(s,net,options);
        QVERIFY2(full.preview,qPrintable(full.error));
        QCOMPARE(full.tracks.size(),2); QCOMPARE(full.connections,2);
        QCOMPARE(full.passReport.size(),3); QVERIFY(full.passReport.last().contains("剩余 0"));
        QCOMPARE(s.document().encode(),before);
        QVERIFY(s.appendRouting(s.revision(),full.tracks,full.vias));
        QVERIFY(pt::planAirwires(*s.snapshot(),net).edges.isEmpty());
        QVERIFY(s.undo()); QCOMPARE(s.document().encode(),before);
        options.passes.append(P::Horizontal);
        QVERIFY(!pt::routeStudio(s,net,options).preview);
        net.nets={{"D",{{"R2-1"},{"R3-2"}}}};
        for (auto pass : {P::L,P::Z,P::C,P::AnyTwo,P::Maze,P::AnyThree}) {
            options.passes={pass};
            const auto path=pt::routeStudio(s,net,options);
            QVERIFY2(path.preview,qPrintable(pt::routePassName(pass)+path.error));
            if (pass==P::L) QCOMPARE(path.tracks.size(),2);
            if (pass==P::Z || pass==P::C) QCOMPARE(path.tracks.size(),3);
            QVERIFY(path.vias.isEmpty());
        }
        pt::StudioSession memory;
        QVERIFY(memory.addPart({500,500})); QVERIFY(memory.addPart({1800,500}));
        QVERIFY(memory.addPart({500,1500})); QVERIFY(memory.addPart({1800,1500}));
        QVERIFY(memory.addTrack({800,500},{1800,500},12,1));
        net.nets={{"A",{{"R1-2"},{"R2-1"}}},{"B",{{"R3-2"},{"R4-1"}}}};
        options.passes={P::Memory};
        const auto repeated=pt::routeStudio(memory,net,options);
        QVERIFY2(repeated.preview,qPrintable(repeated.error));
        QCOMPARE(repeated.tracks.first().start,QPoint(800,1500));
        QVERIFY(memory.addZone({1200,1400},{1400,1600},12));
        QVERIFY(!pt::routeStudio(memory,net,options).preview);
        options.passes=pt::routingPasses();
        const auto around=pt::routeStudio(memory,net,options);
        QVERIFY2(around.preview,qPrintable(around.error));
        QVERIFY(around.passReport.last().contains("C 形"));
    }
    void customLayerRouting() {
        pt::StudioSession s;
        QVERIFY(s.addPart({400,500}));
        QVERIFY(s.addPart({1700,500}));
        QVERIFY(s.addPart({400,1500}));
        pt::Netlist net;
        net.nets.append({"H",{{"R1-2"},{"R2-1"}}});
        net.nets.append({"V",{{"R1-1"},{"R3-1"}}});
        pt::RouterOptions options;
        options.layers = {2,5};
        options.layerBias = {{2,pt::WireBias::Vertical},{5,pt::WireBias::Horizontal}};
        const auto first = pt::routeStudio(s,net,options);
        QVERIFY2(first.preview,qPrintable(first.error));
        QCOMPARE(first.tracks.size(),2);
        QCOMPARE(first.tracks.first().layer,5);
        QCOMPARE(first.tracks.last().layer,2);
        options.net = 1;
        options.layers = {5};
        QVERIFY(!pt::routeStudio(s,net,options).preview);
        options.layerBias.remove(2);
        const auto one = pt::routeStudio(s,net,options);
        QVERIFY2(one.preview,qPrintable(one.error));
        for (const auto& t : one.tracks) QCOMPARE(t.layer,5);
        options.layers = {5,5};
        QVERIFY(!pt::routeStudio(s,net,options).preview);
    }

    void routePrefersFewerVias() {
        auto pcb = pt::StudioDocument{}.encode();
        QByteArray parts;
        for (int i=0; i<2; ++i) {
            const auto p = QByteArray::number(i ? 2500 : 500) + " 1000";
            parts += "COMP\r\nU" + QByteArray::number(i+1) + "\r\nSMD\r\nC\r\n" + (p+" 11 0 1 7\r\n").repeated(2)
                + p + " 2 2 2\r\nCP\r\n" + p + " 80 80 2 0 0 1\r\n1\r\nENDCOMP\r\n";
        }
        pcb.replace("ENDPCB",parts + "FF\r\n1400 100 1600 1900 1\r\nENDPCB");
        pt::StudioSession s;
        QVERIFY(s.load(pcb));
        pt::RouterOptions options;
        options.layers = {1,6};
        const auto normal = pt::routeStudio(s,netlist(),options);
        QVERIFY2(normal.preview,qPrintable(normal.error));
        QCOMPARE(normal.vias.size(),2);
        options.preferFewerVias = true;
        const auto longer = pt::routeStudio(s,netlist(),options);
        QVERIFY2(longer.preview,qPrintable(longer.error));
        QCOMPARE(longer.vias.size(),0);
        for (const auto& line : longer.tracks) QCOMPARE(line.layer,1);
        QCOMPARE(s.document().encode(),pcb);
        QVERIFY(s.load(pcb.replace("1400 100 1600 1900", "1400 0 1600 2000")));
        const auto required = pt::routeStudio(s,netlist(),options);
        QVERIFY2(required.preview,qPrintable(required.error));
        QCOMPARE(required.vias.size(),2);
        QVERIFY(s.appendRouting(s.revision(),required.tracks,required.vias));
        const auto before = s.document().encode();
        const auto rev = s.revision();
        options.layers = {1};
        const auto blocked = pt::rerouteStudio(s,netlist(),options);
        QVERIFY(!blocked.preview && blocked.removedRows.isEmpty());
        QCOMPARE(s.document().encode(),before);
        QCOMPARE(s.revision(),rev);
        options.layers = {1,6};
        options.width = 16;
        const auto rerouted = pt::rerouteStudio(s,netlist(),options);
        QVERIFY2(rerouted.preview,qPrintable(rerouted.error));
        QCOMPARE(rerouted.removedVias,2);
        QVERIFY(s.replaceRouting(rev,rerouted.removedRows,rerouted.tracks,rerouted.vias,rerouted.preview->sourceBytes));
        QCOMPARE(s.document().holes.size(),2);
        QVERIFY(s.undo());
        QCOMPARE(s.document().encode(),before);
    }

    void twoLayerMaze() {
        auto pcb=pt::StudioDocument{}.encode();
        QByteArray parts;
        for (int i=0;i<4;++i) {
            const auto p=QByteArray::number(i%2?2400:500)+' '+QByteArray::number(i/2?1500:500);
            parts+="COMP\r\nU"+QByteArray::number(i+1)+"\r\nSMD\r\nC\r\n"+(p+" 11 0 1 7\r\n").repeated(2)+p+" 2 2 2\r\nCP\r\n"+p+" 80 80 2 0 0 1\r\n1\r\nENDCOMP\r\n";
        }
        pcb.replace("ENDPCB",parts+"FF\r\n1400 0 1600 2000 1\r\nENDPCB");
        pt::StudioSession session;
        QVERIFY(session.load(pcb));
        auto net = pt::LegacyNetlistReader::parse("(\nA\nU1-1\nU2-1\n)\n(\nB\nU3-1\nU4-1\n)\n");
        QVERIFY(net.succeeded());
        pt::RouterOptions options;
        QVERIFY(!pt::routeStudio(session,*net.netlist,options).preview);
        options.layers={1,6};
        const auto result=pt::routeStudio(session,*net.netlist,options);
        QVERIFY2(result.preview,qPrintable(result.error));
        QCOMPARE(result.connections,2);
        QCOMPARE(result.vias.size(),4);
        QVERIFY(session.appendRouting(session.revision(),result.tracks,result.vias));
        QVERIFY(pt::planAirwires(*session.snapshot(),*net.netlist).edges.isEmpty());
        QVERIFY(session.undo());
        QCOMPARE(session.document().encode(),pcb);
    }

    void routeAroundBox() {
        pt::StudioSession s;
        QVERIFY(s.addPart({300,1000}));
        QVERIFY(s.addPart({2400,1000}));
        QVERIFY(s.addZone({1200,650},{1800,1350},12));
        const auto net=pt::LegacyNetlistReader::parse("(\nSIG\nR1-2\nR2-1\n)\n");
        QVERIFY(net.succeeded());
        pt::RouterOptions options;
        const auto before=s.document().encode();
        const auto plan=pt::routeStudio(s,*net.netlist,options);
        QVERIFY2(plan.preview,qPrintable(plan.error));
        QVERIFY(plan.tracks.size()>=3);
        QCOMPARE(plan.connections,1);
        QCOMPARE(s.document().encode(),before);
        QVERIFY(s.appendRouting(s.revision(),plan.tracks,plan.vias));
        QCOMPARE(pt::analyzeCopper(*s.snapshot(),*net.netlist).nets.first().state,pt::CopperNetState::Connected);
        QVERIFY(s.undo());
        QCOMPARE(s.document().encode(),before);
        QVERIFY(s.addZone({1400,0},{1500,2000},12));
        QVERIFY(!pt::routeStudio(s,*net.netlist,options).preview);
        QVERIFY(s.undo());
        options.layers={1,6}; options.wire=0;
        QVERIFY(pt::routeStudio(s,*net.netlist,options).preview);
        options.net=1;
        QVERIFY(!pt::routeStudio(s,*net.netlist,options).preview);
    }

    void projectReport() {
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500}));
        QVERIFY(s.addPart({1500,500}));
        auto net=pt::LegacyNetlistReader::parse("(\nA\nR1-1\nR2-1\n)\n(\nB\nR1-2\nR2-2\n)\n");
        QVERIFY(net.succeeded());
        QVERIFY(pt::designReportText(s.document(),*s.snapshot(),nullptr,{}).contains(QStringLiteral("未载入网表")));
        QVERIFY(pt::designReportText(s.document(),*s.snapshot(),net.netlist.get(),{}).contains(QStringLiteral("仍分离 2")));
        QVERIFY(s.addTrack({500,500},{800,500},12,1));
        const auto text = pt::designReportText(s.document(),*s.snapshot(),net.netlist.get(),{});
        QVERIFY(text.contains(QStringLiteral("明确跨网接触候选 1 组")));
        QVERIFY(text.contains(net.netlist->sha256));
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto file=dir.filePath("report.txt");
        QVERIFY(pt::writeNewFile(file,"txt",text.toUtf8()).isEmpty());
        QVERIFY(!pt::writeNewFile(file,"txt","replacement").isEmpty());
        QVERIFY(!pt::writeNewFile(dir.filePath("CON.txt"),"txt","blocked").isEmpty());
        QFile saved(file); QVERIFY(saved.open(QIODevice::ReadOnly));
        QCOMPARE(saved.readAll(),text.toUtf8());
    }

    void spacingChecks() {
        pt::SpacingRules rules;
        rules.gaps = {10,11,12,13,14,15};
        QCOMPARE(rules.minimum(pt::CopperKind::Pad,pt::CopperKind::Via),14);
        QCOMPARE(rules.minimum(pt::CopperKind::Track,pt::CopperKind::Pad),13);
        pt::BoardDocument b;
        b.tracks.append({{100,100},{500,100},10,1,{}});
        b.tracks.append({{100,120},{500,120},10,1,{}});
        QCOMPARE(pt::inspectSpacing(b,rules).violations,0);
        b.tracks[1].start.setY(119);
        QCOMPARE(pt::inspectSpacing(b,rules).violations,1);
        b.tracks[1].layer=6;
        QCOMPARE(pt::inspectSpacing(b,rules).violations,0);
        b.vias.append({{200,76},20,10,{}});
        QCOMPARE(pt::inspectSpacing(b,rules).violations,1);
        b.pads.append({{230,76},20,20,2,0,0,1,"1",{}});
        const auto report=pt::inspectSpacing(b,rules);
        QCOMPARE(report.violations,3);
        QVERIFY(!pt::inspectSpacing(b,rules,0).complete);
        b.vias.clear(); b.pads.clear(); b.tracks[1].layer=1;
        b.tracks[1].start={300,80};
        QCOMPARE(pt::inspectSpacing(b,rules).contacts,1);
        b.arcs.append({{300,100},50,15,10,1,{}});
        QVERIFY(pt::inspectSpacing(b,rules).uncertain > 0);
    }

    void dynamicAirwires() {
        auto b = board();
        auto nets = netlist();
        auto plan = pt::planAirwires(b,nets);
        QCOMPARE(plan.edges.size(),1);
        QCOMPARE(plan.edges.first().a,0);
        QCOMPARE(plan.edges.first().b,1);
        b.tracks.append({{0,0},{200,0},12,1,{}});
        QVERIFY(pt::planAirwires(b,nets).edges.isEmpty());
        b.components.append({QStringLiteral("U3"),{},{},{},0});
        b.pads.append({{300,0},40,40,2,0,1,1,QStringLiteral("1"),{0,2}});
        nets.nets[0].nodes.append({QStringLiteral("U3-1"),3});
        plan = pt::planAirwires(b,nets);
        QCOMPARE(plan.edges.size(),1);
        QCOMPARE(plan.edges.first().a,1);
        QCOMPARE(plan.edges.first().b,2);
        nets.nets[0].nodes.append({QStringLiteral("MISSING"),4});
        plan = pt::planAirwires(b,nets);
        QVERIFY(plan.edges.isEmpty());
        QCOMPARE(plan.skipped,1);
        nets.nets[0].nodes.removeLast();
        b.pads[1].shape=4;
        QVERIFY(!pt::planAirwires(b,nets).error.isEmpty());
    }
    void layoutCopperComparesCombinedChangesAfterTrackDeletion() {
        const auto parseLayout = [](const std::array<int, 4>& centers, bool withTrack) {
            QByteArray bytes = "PCB FILE 4\n";
            if (withTrack) bytes += "FT\n600 100 650 100 10 1\n";
            for (int i = 0; i < 4; ++i) {
                const auto x = QByteArray::number(centers[i]);
                bytes += "COMP\nU" + QByteArray::number(i + 1) + "\nDIP\nV\n0 0 10 0 1 7\n0 0 10 0 1 7\n"
                         + x + " 0 2 2 2\nCP\n" + x + " 0 40 40 2 0 1 1\n1\nENDCOMP\n";
            }
            return pt::LegacyPcbReader::parse(bytes + "ENDPCB\n");
        };
        const auto source = parseLayout({0, 30, 200, 300}, true);
        const auto target = parseLayout({90, 255, 280, 310}, false);
        QVERIFY2(source.succeeded(), qPrintable(source.error));
        QVERIFY2(target.succeeded(), qPrintable(target.error));
        QVERIFY(source.document->components[0].sourceLine != target.document->components[0].sourceLine);
        QVERIFY(source.document->pads[0].source.line != target.document->pads[0].source.line);
        auto nets = netlist();
        nets.nets.append({QStringLiteral("B"), {{QStringLiteral("U3-1"), 3}, {QStringLiteral("U4-1"), 4}}, 2, {}});

        // 删除的是远处的自由线。试摆后 A 网断开、B 网接通，U2 经 U3 也连到 U4。
        const auto impact = pt::compareLayoutCopper(*source.document, *target.document, nets);
        QVERIFY2(impact.error.isEmpty(), qPrintable(impact.error));
        QCOMPARE(impact.declaredPads, 4);
        QCOMPARE(impact.lostSameNet, 1);
        QCOMPARE(impact.gainedSameNet, 1);
        QCOMPARE(impact.addedCrossNet, 2);
        QCOMPARE(impact.removedCrossNet, 0);
        QCOMPARE(impact.uncertainPairs, 0);

        const auto reverse = pt::compareLayoutCopper(*target.document, *source.document, nets);
        QVERIFY2(reverse.error.isEmpty(), qPrintable(reverse.error));
        QCOMPARE(reverse.addedCrossNet, 0);
        QCOMPARE(reverse.removedCrossNet, 2);
        QCOMPARE(reverse.existingCrossNet, 2);
    }
    void layoutCopperDistinguishesTangencyFromTargetBudgetFailure() {
        const auto source = board();
        auto target = source;
        target.components[0].origin = target.pads[0].center = QPointF(80, 0);
        target.components[1].origin = target.pads[1].center = QPointF(120, 0);
        const auto nets = netlist();
        // 两个 40 mil 方盘恰好相切，只能构成可能连接。
        const auto impact = pt::compareLayoutCopper(source, target, nets);
        QVERIFY2(impact.error.isEmpty(), qPrintable(impact.error));
        QCOMPARE(impact.declaredPads, 2);
        QCOMPARE(impact.lostSameNet, 0);
        QCOMPARE(impact.gainedSameNet, 0);
        QCOMPARE(impact.uncertainPairs, 1);

        pt::CopperAnalysisLimits limits;
        limits.maximumPairChecks = 0;
        const auto exhausted = pt::compareLayoutCopper(source, target, nets, limits);
        QVERIFY(!exhausted.error.isEmpty());
        QCOMPARE(exhausted.declaredPads, 0);
        QCOMPARE(exhausted.uncertainPairs, 0);
        // 目标增加 1 mil 间隙后，两侧均无需候选对检查。
        target.components[1].origin = target.pads[1].center = QPointF(121, 0);
        const auto separated = pt::compareLayoutCopper(source, target, nets, limits);
        QVERIFY2(separated.error.isEmpty(), qPrintable(separated.error));
        QCOMPARE(separated.uncertainPairs, 0);
    }
    void layoutCopperRejectsSwappedDeclarations() {
        auto source = board();
        source.pads.append({{250, 0}, 40, 40, 2, 0, 1, 1, QStringLiteral("2"), {0, 1}});
        auto nets = netlist();
        nets.nets[0].nodes.append({QStringLiteral("U2-2"), 3});
        auto moved = source;
        moved.components[0].origin = moved.pads[0].center = QPointF(0, 100);
        const auto valid = pt::compareLayoutCopper(source, moved, nets);
        QVERIFY2(valid.error.isEmpty(), qPrintable(valid.error));

        auto target = moved;
        // 完整引脚标识仍映射到原焊盘下标，但元件顺序和焊盘归属已换。
        std::swap(target.components[0].designator, target.components[1].designator);
        for (auto& pad : target.pads) pad.source.component = 1 - pad.source.component;
        const auto swappedOwners = pt::compareLayoutCopper(source, target, nets);
        QVERIFY(!swappedOwners.error.isEmpty());
        QCOMPARE(swappedOwners.declaredPads, 0);

        target = moved;
        std::swap(target.pads[1].name, target.pads[2].name);
        const auto swappedPins = pt::compareLayoutCopper(source, target, nets);
        QVERIFY(!swappedPins.error.isEmpty());
        QCOMPARE(swappedPins.declaredPads, 0);
    }
    void componentCopperImpactCountsDeclaredPairs_data() {
        QTest::addColumn<int>("startX");
        QTest::addColumn<QPoint>("delta");
        QTest::addColumn<int>("lost");
        QTest::addColumn<int>("gained");
        QTest::addColumn<int>("added");
        QTest::addColumn<int>("removed");
        QTest::addColumn<int>("uncertain");
        QTest::newRow("disconnect-and-short") << 200 << QPoint(185,0) << 1 << 0 << 2 << 0 << 0;
        QTest::newRow("reconnect-and-clear-short") << 385 << QPoint(-185,0) << 0 << 1 << 0 << 2 << 0;
        QTest::newRow("cross-net-tangent-after") << 200 << QPoint(160,0) << 1 << 0 << 0 << 0 << 2;
        QTest::newRow("cross-net-tangent-before") << 360 << QPoint(-160,0) << 0 << 1 << 0 << 0 << 2;
        QTest::newRow("cross-net-tangent-both") << 360 << QPoint(0,10) << 0 << 0 << 0 << 0 << 2;
        QTest::newRow("same-net-tangent-after") << 200 << QPoint(25,0) << 0 << 0 << 0 << 0 << 1;
        QTest::newRow("same-net-tangent-before") << 225 << QPoint(15,0) << 0 << 0 << 0 << 0 << 1;
    }
    void componentCopperImpactCountsDeclaredPairs() {
        QFETCH(int,startX); QFETCH(QPoint,delta);
        QFETCH(int,lost); QFETCH(int,gained); QFETCH(int,added); QFETCH(int,removed); QFETCH(int,uncertain);
        // U2 离开固定走线后可碰到 B 网；U3-1 与 U3-2 重叠，未声明的 U3-3 不计对。
        QByteArray bytes = "PCB FILE 4\nCOMP\nU1\nDIP\nV\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2\n"
                           "CP\n0 0 40 40 2 0 1 1\n1\nENDCOMP\n"
                           "COMP\nU2\nDIP\nV\n@X@ 0 10 0 1 7\n@X@ 0 10 0 1 7\n@X@ 0 2 2 2\n"
                           "CP\n@X@ 0 40 40 2 0 1 1\n1\nENDCOMP\n"
                           "COMP\nU3\nDIP\nV\n400 0 10 0 1 7\n400 0 10 0 1 7\n400 0 2 2 2\n"
                           "CP\n400 0 40 40 2 0 1 1\n1\nCP\n430 0 40 40 2 0 1 1\n2\n"
                           "CP\n430 0 40 40 2 0 1 1\n3\nENDCOMP\nFT\n0 0 200 0 10 1\nENDPCB\n";
        const auto parsed = pt::LegacyPcbReader::parse(bytes.replace("@X@", QByteArray::number(startX)));
        QVERIFY2(parsed.succeeded(), qPrintable(parsed.error));
        auto nets = netlist();
        nets.nets.append({QStringLiteral("B"), {{QStringLiteral("U3-1"),3},{QStringLiteral("U3-2"),4}}, 2, {}});
        const auto impact = pt::compareComponentCopper(*parsed.document, 1, delta, nets);
        QVERIFY2(impact.error.isEmpty(), qPrintable(impact.error));
        QCOMPARE(impact.lostSameNet, lost);
        QCOMPARE(impact.gainedSameNet, gained);
        QCOMPARE(impact.addedCrossNet, added);
        QCOMPARE(impact.removedCrossNet, removed);
        QCOMPARE(impact.uncertainPairs, uncertain);
        QCOMPARE(parsed.document->components[1].origin, QPointF(startX,0));
        QCOMPARE(parsed.document->pads[1].center, QPointF(startX,0));
        QCOMPARE(parsed.document->tracks[0].end, QPointF(200,0));
    }
    void componentCopperImpactRejectsIncompleteComparisons_data() {
        QTest::addColumn<int>("variant");
        QTest::newRow("no-netlist-nets") << 0;
        QTest::newRow("missing-node") << 1;
        QTest::newRow("ambiguous-pad") << 2;
        QTest::newRow("conflicting-node") << 3;
        QTest::newRow("incomplete-copper-coverage") << 4;
        QTest::newRow("element-budget") << 5;
        QTest::newRow("pair-budget") << 6;
        QTest::newRow("time-budget") << 7;
        QTest::newRow("negative-index") << 8;
        QTest::newRow("index-past-end") << 9;
        QTest::newRow("zero-delta") << 10;
        QTest::newRow("destination-out-of-range") << 11;
    }
    void componentCopperImpactRejectsIncompleteComparisons() {
        QFETCH(int,variant);
        auto bytes = pcbBytes();
        if (variant == 2) bytes.replace("ENDCOMP\nFT\n", "CP\n230 0 40 40 2 0 1 1\n1\nENDCOMP\nFT\n");
        if (variant == 4) bytes.replace("0 0 200 0 10 1\n", "0 0 200 0 10 9\n");
        const auto parsed = pt::LegacyPcbReader::parse(bytes);
        QVERIFY2(parsed.succeeded(), qPrintable(parsed.error));
        auto nets = netlist();
        pt::CopperAnalysisLimits limits;
        qsizetype index = 1;
        QPoint delta(0,100);
        switch (variant) {
        case 0: nets = {}; break;
        case 1: nets.nets[0].nodes[1].token = QStringLiteral("U2-2"); break;
        case 3: nets.nets.append({QStringLiteral("B"), {{QStringLiteral("U1-1"),3}}, 2, {}}); break;
        case 5: limits.maximumElements = 1; break;
        case 6: limits.maximumPairChecks = 0; break;
        case 7: limits.maximumMilliseconds = 0; break;
        case 8: index = -1; break;
        case 9: index = parsed.document->components.size(); break;
        case 10: delta = {}; break;
        case 11: delta = QPoint(999900,0); break;
        }
        const auto impact = pt::compareComponentCopper(*parsed.document, index, delta, nets, limits);
        QVERIFY(!impact.error.isEmpty());
        QCOMPARE(impact.lostSameNet, 0);
        QCOMPARE(impact.gainedSameNet, 0);
        QCOMPARE(impact.addedCrossNet, 0);
        QCOMPARE(impact.removedCrossNet, 0);
        QCOMPARE(impact.uncertainPairs, 0);
    }
    void componentImpactMatchesIntervalReachability() {
        // 同层 40 mil 方盘共用一条水平中线。沿相邻中心间距求可达性，不依赖轮廓或铜分析器。
        using Centers = std::array<int, 4>;
        const Centers start{0, 30, 120, 150};
        auto relation = [](const Centers& x, int a, int b) {
            auto ordered = x;
            std::sort(ordered.begin(), ordered.end());
            const auto low = std::min(x[a], x[b]);
            const auto high = std::max(x[a], x[b]);
            int gap = 0;
            for (int i = 1; i < 4; ++i)
                if (ordered[i-1] >= low && ordered[i] <= high)
                    gap = std::max(gap, ordered[i] - ordered[i-1]);
            return gap < 40 ? 1 : gap > 40 ? -1 : 0;
        };
        pt::BoardDocument source;
        for (int i = 0; i < 4; ++i) {
            source.components.append({QStringLiteral("U%1").arg(i), {}, {}, QPoint(start[i], 0)});
            source.pads.append({QPoint(start[i], 0), 40, 40, 2, 0, 1, 1, QStringLiteral("1"), {0, i}});
        }
        int checked = 0, layouts = 0;
        for (int mask = 0; mask < 16; mask += 2) {
            pt::Netlist nets;
            nets.nets.append({QStringLiteral("A")});
            if (mask) nets.nets.append({QStringLiteral("B")});
            auto net = [mask](int i) { return (mask >> i) & 1; };
            for (int i = 0; i < 4; ++i)
                nets.nets[net(i)].nodes.append({QStringLiteral("U%1-1").arg(i)});
            auto verify = [&](const Centers& target, const pt::ComponentCopperImpact& impact) {
                int lost = 0, gained = 0, added = 0, removed = 0, uncertain = 0, existing = 0;
                for (int i = 0; i < 4; ++i) for (int j = i + 1; j < 4; ++j) {
                    const auto a = relation(start, i, j), b = relation(target, i, j);
                    if (a > 0 && net(i) != net(j)) ++existing;
                    if (!a || !b) ++uncertain;
                    else if (a != b && net(i) == net(j)) a > b ? ++lost : ++gained;
                    else if (a != b) a > b ? ++removed : ++added;
                }
                QVERIFY2(impact.error.isEmpty(), qPrintable(impact.error));
                QCOMPARE(impact.existingCrossNet, existing);
                QCOMPARE(impact.declaredPads, 4);
                QCOMPARE(impact.lostSameNet, lost);
                QCOMPARE(impact.gainedSameNet, gained);
                QCOMPARE(impact.addedCrossNet, added);
                QCOMPARE(impact.removedCrossNet, removed);
                QCOMPARE(impact.uncertainPairs, uncertain);
            };
            for (int x = -60; x <= 210; x += 10) {
                if (x == start[1]) continue;
                auto target = start;
                target[1] = x;
                verify(target, pt::compareComponentCopper(source, 1, QPoint(x - start[1], 0), nets));
                ++checked;
            }
            for (int x : {-41, -40, -39, 39, 40, 41, 110, 150}) {
                for (int y : {0, 39, 40, 41, 109, 110, 111, 191}) {
                    auto board = source;
                    board.components[1].origin = board.pads[1].center = QPoint(x, 0);
                    board.components[2].origin = board.pads[2].center = QPoint(y, 0);
                    verify({0, x, y, 150}, pt::compareLayoutCopper(source, board, nets));
                    ++layouts;
                }
            }
        }
        QCOMPARE(checked, 216);
        QCOMPARE(layouts, 512);
    }
    void componentImpactIncludesBridgeWithoutDeclaredPins() {
        auto source = board();
        source.components.append({QStringLiteral("J")});
        source.tracks.append({{0,0}, {200,0}, 10, 1, {}, {0,2}});
        const auto impact = pt::compareComponentCopper(source, 2, {0,100}, netlist());
        QVERIFY2(impact.error.isEmpty(), qPrintable(impact.error));
        QCOMPARE(impact.lostSameNet, 1);
        QVERIFY(impact.example.contains(QStringLiteral("U1-1")) && impact.example.contains(QStringLiteral("U2-1")));
        QCOMPARE(source.tracks.first().start, QPointF());
        auto nets = netlist();
        nets.nets[0].metadata = "?";
        QVERIFY(!pt::compareComponentCopper(source, 2, {0,100}, nets).error.isEmpty());
        nets = netlist();
        nets.nets[0].nodes.append({QStringLiteral("U1-1"), 3});
        QVERIFY(!pt::compareComponentCopper(source, 2, {0,100}, nets).error.isEmpty());
    }
    void componentImpactRejectsTargetOnlyBudgetFailure() {
        auto source = board();
        pt::CopperAnalysisLimits limits;
        limits.maximumPairChecks = 0;
        const auto result = pt::compareComponentCopper(source, 1, {-180,0}, netlist(), limits);
        QVERIFY(result.error.startsWith(QStringLiteral("目标")));
        QCOMPARE(result.declaredPads, 0);
        QCOMPARE(result.gainedSameNet, 0);
        QVERIFY(result.example.isEmpty());
    }
    void componentRotationChangesCopperAgainstFixedTrack_data() {
        QTest::addColumn<int>("k");
        QTest::addColumn<QPoint>("delta");
        QTest::addColumn<int>("lost");
        QTest::addColumn<int>("added");
        QTest::newRow("counterclockwise") << 1 << QPoint() << 1 << 1;
        QTest::newRow("half-turn-then-translate") << 2 << QPoint(60, 60) << 1 << 1;
        QTest::newRow("three-quarter-turn") << 3 << QPoint() << 1 << 0;
        QTest::newRow("returns-to-fixed-track") << 1 << QPoint(60, -60) << 0 << 0;
    }
    void componentRotationChangesCopperAgainstFixedTrack() {
        QFETCH(int, k); QFETCH(QPoint, delta); QFETCH(int, lost); QFETCH(int, added);
        auto source = board();
        source.components[0].origin = source.pads[0].center = QPointF(240, 200);
        source.components[1].origin = QPointF(100, 200);
        source.pads[1].center = QPointF(160, 200);
        source.components.append({QStringLiteral("U3"), {}, {}, QPointF(100, 260)});
        source.pads.append({{100,260}, 40, 40, 2, 0, 1, 1, QStringLiteral("1"), {0,2}});
        source.tracks.append({{160,200}, {240,200}, 10, 1, {}, {0,-1}});
        auto nets = netlist();
        nets.nets.append({QStringLiteral("B"), {{QStringLiteral("U3-1"), 3}}, 2, {}});

        // U2-1 原靠自由线接 U1-1；前三行目标分别为 (100,260)、(100,260)、(100,140)。
        // 末行回到原盘中心；若自由线也转成竖线，U1-1 与 U2-1 就会断开。
        const auto impact = pt::compareComponentCopper(source, 1, delta, nets, {}, k);
        QVERIFY2(impact.error.isEmpty(), qPrintable(impact.error));
        QCOMPARE(impact.declaredPads, 3);
        QCOMPARE(impact.lostSameNet, lost);
        QCOMPARE(impact.gainedSameNet, 0);
        QCOMPARE(impact.addedCrossNet, added);
        QCOMPARE(impact.removedCrossNet, 0);
        QCOMPARE(impact.uncertainPairs, 0);
        QCOMPARE(source.components[1].origin, QPointF(100, 200));
        QCOMPARE(source.pads[1].center, QPointF(160, 200));
        QCOMPARE(source.pads[2].center, QPointF(100, 260));
        QCOMPARE(source.tracks[0].start, QPointF(160, 200));
        QCOMPARE(source.tracks[0].end, QPointF(240, 200));
    }
    void componentRotationSwapsCenteredPadExtents_data() {
        QTest::addColumn<int>("k");
        QTest::addColumn<int>("distance");
        QTest::addColumn<int>("gained");
        QTest::addColumn<int>("uncertain");
        QTest::newRow("overlap") << 1 << 49 << 1 << 0;
        QTest::newRow("tangent") << 3 << 50 << 0 << 1;
        QTest::newRow("gap") << 1 << 51 << 0 << 0;
        QTest::newRow("half-turn-keeps-extents") << 2 << 49 << 0 << 0;
    }
    void componentRotationSwapsCenteredPadExtents() {
        QFETCH(int, k); QFETCH(int, distance); QFETCH(int, gained); QFETCH(int, uncertain);
        auto source = board();
        source.components[1].origin = source.pads[1].center;
        source.pads[1].width = 80;
        source.pads[1].height = 20;
        source.pads[0].center = QPointF(200, distance);
        source.pads[0].width = source.pads[0].height = 20;
        // 两盘中心不动，奇数转令竖向半高之和从 20 变为 50。
        const auto impact = pt::compareComponentCopper(source, 1, {}, netlist(), {}, k);
        QVERIFY2(impact.error.isEmpty(), qPrintable(impact.error));
        QCOMPARE(impact.gainedSameNet, gained);
        QCOMPARE(impact.uncertainPairs, uncertain);
        QCOMPARE(impact.lostSameNet, 0);
        QCOMPARE(source.pads[1].center, QPointF(200, 0));
        QCOMPARE(source.pads[1].width, 80);
        QCOMPARE(source.pads[1].height, 20);
    }
    void componentRotationConnectsThroughArcOrFill() {
        auto source = board();
        source.pads[0].center = QPointF(30, 30);
        source.pads[1].center = QPointF(55, 55);
        for (auto& pad : source.pads) pad.width = pad.height = 24;
        source.components.append({QStringLiteral("J")});
        const auto nets = netlist();
        // 两个固定盘相隔 1 mil；第四象限的弧转入第一象限后跨过间隙。
        source.arcs.append({{0,0}, 60, 8, 12, 1, {0,2}});
        const auto arc = pt::compareComponentCopper(source, 2, {}, nets, {}, 1);
        QVERIFY2(arc.error.isEmpty(), qPrintable(arc.error));
        QCOMPARE(arc.gainedSameNet, 1);
        QCOMPARE(arc.uncertainPairs, 0);
        QCOMPARE(source.arcs[0].quadrants, 8);
        source.arcs.clear();
        // 填充的原对角点转到 (58,32) 与 (29,56)，需归一化才能连接两盘。
        const QRectF fill(32, -58, 24, 29);
        source.fills.append({fill, 1, {0,2}});
        const auto result = pt::compareComponentCopper(source, 2, {}, nets, {}, 1);
        QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
        QCOMPARE(result.gainedSameNet, 1);
        QCOMPARE(result.uncertainPairs, 0);
        QCOMPARE(source.fills[0].rectangle, fill);
    }
    void componentRotationRejectsInvalidTransform() {
        auto source = board();
        source.components[1].origin = source.pads[1].center;
        const auto nets = netlist();
        const auto rejects = [&](QPoint delta, int k) {
            const auto impact = pt::compareComponentCopper(source, 1, delta, nets, {}, k);
            QVERIFY(!impact.error.isEmpty());
            QCOMPARE(impact.declaredPads, 0);
            QVERIFY(impact.example.isEmpty());
        };
        rejects({1, 0}, -1);
        rejects({1, 0}, 4);
        rejects({}, 0);
        // 原点与盘中心仍合法，仅隐藏标签在旋转后越界。
        source.components[1].commentLabel.position = QPointF(200, -1000000);
        rejects({}, 1);
        QCOMPARE(source.components[1].commentLabel.position, QPointF(200, -1000000));
        QCOMPARE(source.components[1].origin, QPointF(200, 0));
        QCOMPARE(source.pads[1].center, QPointF(200, 0));
    }
    void componentMoveKeepsExternalMappingButChangesCopper() {
        const auto original = pt::LegacyPcbReader::parse(pcbBytes());
        QVERIFY(original.succeeded());
        const auto nets = netlist();
        pt::BoardEditSession session;
        session.reset(original.document);
        auto verify = [&](pt::CopperNetState expected) {
            const auto result = pt::LegacyPcbWriter::prepareComponentEdits(session, session.revision());
            QVERIFY2(result.succeeded(), qPrintable(result.error));
            const auto reopened = pt::LegacyPcbReader::parse(result.bytes);
            QVERIFY(reopened.succeeded());
            for (auto* doc : {session.document().get(), reopened.document.get()}) {
                QVERIFY(!doc->embeddedNetlist);
                QCOMPARE(doc->tracks[0].start, QPointF(0, 0));
                const auto mapping = pt::mapNetlist(nets, doc);
                QCOMPARE(mapping.resolved, 2);
                QCOMPARE(mapping.nets[0].nodes[0].pads, QList<qsizetype>{0});
                QCOMPARE(mapping.nets[0].nodes[1].pads, QList<qsizetype>{1});
                const auto copper = pt::analyzeCopper(*doc, nets);
                QVERIFY(copper.coverageComplete);
                QCOMPARE(copper.nets[0].state, expected);
            }
        };
        verify(pt::CopperNetState::Connected);
        QVERIFY(session.moveComponent(2, session.revision(), {0, 100}));
        verify(pt::CopperNetState::Separated);
        QVERIFY(session.undo());
        verify(pt::CopperNetState::Connected);
        QVERIFY(session.redo());
        verify(pt::CopperNetState::Separated);
        QCOMPARE(original.document->pads[0].center, QPointF());
    }
    void componentRotationReopenedCopperMatchesPreview() {
        auto bytes = pcbBytes();
        bytes.replace("200 0 2 2 2", "140 0 2 2 2");
        const auto input = pt::LegacyPcbReader::parse(bytes);
        QVERIFY(input.succeeded());
        const auto nets = netlist();
        pt::BoardEditSession session;
        session.reset(input.document);
        for (int k = 1; k <= 3; ++k) {
            const auto preview = pt::compareComponentCopper(*session.document(), 1, {}, nets, {}, k);
            QVERIFY(preview.error.isEmpty());
            QCOMPARE(preview.lostSameNet, k == 2 ? 0 : 1);
            QVERIFY(session.rotateComponent(input.document->components[1].sourceLine, session.revision(), {}, k));
            const auto output = pt::LegacyPcbWriter::prepareComponentEdits(session, session.revision());
            QVERIFY2(output.succeeded(), qPrintable(output.error));
            const auto reopened = pt::LegacyPcbReader::parse(output.bytes);
            QVERIFY(reopened.succeeded());
            QCOMPARE(pt::mapNetlist(nets, reopened.document.get()).resolved, 2);
            const auto copper = pt::analyzeCopper(*reopened.document, nets);
            QVERIFY(copper.coverageComplete);
            QCOMPARE(copper.nets.first().state, preview.lostSameNet ? pt::CopperNetState::Separated : pt::CopperNetState::Connected);
            QVERIFY(session.undo());
            QCOMPARE(pt::LegacyPcbWriter::prepareComponentEdits(session, session.revision()).bytes, bytes);
        }
    }
    void componentMovePreflight_data() {
        QTest::addColumn<QByteArray>("pcb");
        QTest::addColumn<QByteArray>("net");
        QTest::addColumn<bool>("ready");
        auto base = pcbBytes();
        base.replace("FT\n0 0 200 0 10 1\n", "");
        const auto network = netBytes();
        const auto with = [&base](const char* before, const char* after) {
            auto bytes = base;
            return bytes.replace(before, after);
        };
        const auto add = [&network](const char* name, const QByteArray& pcb, bool ready = false) {
            QTest::newRow(name) << pcb << network << ready;
        };
        add("separated-same-net", base, true);
        add("rectangular-pad", with("200 0 40 40 2", "200 0 50 30 2"), true);
        // U2 移至 (200,100) 后盘顶边为 y=120；宽 10 的线分别留 1 mil 间隙或恰好贴边。
        add("clear-track", with("ENDPCB", "FT\n160 126 240 126 10 1\nENDPCB"), true);
        add("track-at-source", with("ENDPCB", "FT\n160 0 240 0 10 1\nENDPCB"));
        add("track-at-target", with("ENDPCB", "FT\n160 100 240 100 10 1\nENDPCB"));
        add("track-tangent-at-target", with("ENDPCB", "FT\n160 125 240 125 10 1\nENDPCB"));
        const auto overlappingPads = with("200 0 ", "0 -130 ");
        add("same-net-pad-overlap", overlappingPads);
        add("pad-edge-touch", with("200 0 ", "0 -140 "));
        QTest::newRow("cross-net-pad-overlap") << overlappingPads
            << QByteArray("(\nA\nU1-1\n)\n(\nB\nU2-1\n)\n") << false;
        QTest::newRow("undeclared-pad") << base << QByteArray("(\nA\nU1-1\n)\n") << false;
        add("embedded-net", with("ENDPCB", "NETDEF\nA\n(\nU1-1\nU2-1\n)\nENDPCB"));
        add("hidden-label-direction", with("200 0 10 0 1 7\n200 0 2 2 2\n",
                                            "200 0 10 1 1 7\n200 0 2 2 2\n"));
        add("other-component-placement", with("\n0 0 2 2 2\n", "\n0 0 2 2 1\n"));
        add("round-pad", with("200 0 40 40 2", "200 0 40 40 1"));
        add("drilled-pad", with("200 0 40 40 2 0", "200 0 40 40 2 10"));
        add("pad-plane-flag", with("200 0 40 40 2 0 1 1", "200 0 40 40 2 0 2 1"));
        add("pad-layer", with("200 0 40 40 2 0 1 1", "200 0 40 40 2 0 1 6"));
        add("non-pad-member", with("\n1\nENDCOMP\nENDPCB", "\n1\nCT\n300 0 400 0 10 1\nENDCOMP\nENDPCB"));
        add("extended-track", with("ENDPCB", "FT\n160 200 240 200 10 1 0\nENDPCB"));
    }
    void componentMovePreflight() {
        QFETCH(QByteArray, pcb);
        QFETCH(QByteArray, net);
        QFETCH(bool, ready);
        const auto parsed = pt::LegacyPcbReader::parse(pcb);
        QVERIFY2(parsed.succeeded(), qPrintable(parsed.error));
        const auto external = pt::LegacyNetlistReader::parse(net);
        QVERIFY2(external.succeeded(), qPrintable(external.error));
        pt::BoardEditSession session;
        session.reset(parsed.document);
        const auto document = session.document();
        const auto revision = session.revision();
        const auto line = parsed.document->components[1].sourceLine;
        const auto p = pt::ComponentMovePreflight::check(session.original(), document, external.netlist, line, QPoint(0, 100));
        if (ready) {
            QVERIFY2(p.ready(), qPrintable(p.error()));
        } else {
            QVERIFY(!p.ready());
            QVERIFY(!p.error().isEmpty());
        }
        QCOMPARE(session.revision(), revision);
        QVERIFY(session.document() == document);
    }
    void componentMovePreflightUsesClosedHalfMilBounds_data() {
        QTest::addColumn<int>("turns");
        QTest::newRow("translation") << 0;
        QTest::newRow("90") << 1;
        QTest::newRow("180") << 2;
        QTest::newRow("270") << 3;
    }
    void componentMovePreflightUsesClosedHalfMilBounds() {
        QFETCH(int, turns);
        const auto net = pt::LegacyNetlistReader::parse(netBytes());
        QVERIFY(net.succeeded());
        int checks = 0;
        for (int size : {39, 40, 41}) for (int width : {9, 10, 11}) {
            const int w = turns ? size + 20 : size;
            const int h = turns ? size - 20 : size;
            for (bool vertical : {false, true}) for (int side : {-1, 1}) {
                auto bytes = pcbBytes();
                bytes.replace("200 0 40 40 2", "200 0 " + QByteArray::number(w) + ' ' + QByteArray::number(h) + " 2");
                const int center = (vertical ? 200 : 0) + 100 * side;
                const auto value = QByteArray::number(center);
                const auto axis = vertical ? value + " 50 " + value + " -50 " : "250 " + value + " 150 " + value + ' ';
                bytes.replace("0 0 200 0 10 1", axis + QByteArray::number(width) + " 1");
                const auto input = pt::LegacyPcbReader::parse(bytes);
                QVERIFY2(input.succeeded(), qPrintable(input.error));
                pt::BoardEditSession session;
                session.reset(input.document);
                const int span = (turns % 2) ? (vertical ? h : w) : (vertical ? w : h);
                const int middle = turns ? (span + width) / 2 : 25;
                for (int distance = middle - 3; distance <= middle + 3; ++distance) {
                    const auto shift = side * (100 - distance);
                    const auto delta = vertical ? QPoint(shift, 0) : QPoint(0, shift);
                    const auto result = pt::ComponentMovePreflight::check(session.original(), session.document(),
                        net.netlist, input.document->components[1].sourceLine, delta, turns);
                    QVERIFY(result.impact().error.isEmpty());
                    QCOMPARE(result.impact().uncertainPairs, 0);
                    QCOMPARE(result.impact().gainedSameNet, 0);
                    QCOMPARE(result.ready(), 2 * distance > span + width);
                    if (!result.ready()) QVERIFY(result.error().startsWith(QStringLiteral("目标：")));
                    ++checks;
                }
            }
        }
        QCOMPARE(checks, 252);
    }
    void componentMovePreflightDetectsUnchangedCrossNet() {
        auto bytes = pcbBytes();
        bytes.replace("FT\n0 0 200 0 10 1\n", "COMP\nU3\nDIP\nV\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2\n"
                      "CP\n10 0 40 40 2 0 1 1\n1\nENDCOMP\n");
        const auto input = pt::LegacyPcbReader::parse(bytes);
        const auto split = pt::LegacyNetlistReader::parse(netBytes() + "(\nB\nU3-1\n)\n");
        const auto partial = pt::LegacyNetlistReader::parse(netBytes());
        QVERIFY(input.succeeded() && split.succeeded() && partial.succeeded());
        pt::BoardEditSession session;
        session.reset(input.document);
        const auto line = input.document->components[1].sourceLine;
        for (auto network : {partial.netlist, split.netlist}) {
            const auto plan = pt::ComponentMovePreflight::check(session.original(), session.document(), network, line, {0, 100});
            QVERIFY(!plan.ready() && plan.impact().error.isEmpty());
            QCOMPARE(plan.impact().addedCrossNet, 0);
            QCOMPARE(plan.impact().removedCrossNet, 0);
            QCOMPARE(plan.impact().existingCrossNet, network == split.netlist ? 1 : 0);
            QVERIFY(plan.error().contains(network == split.netlist ? QStringLiteral("存在跨网连接") : QStringLiteral("覆盖")));
        }
    }
    void componentRotationPreflightPadContact_data() {
        QTest::addColumn<int>("fixedY");
        QTest::addColumn<int>("turns");
        QTest::addColumn<QPoint>("delta");
        QTest::addColumn<QPointF>("target");
        QTest::addColumn<int>("gained");
        QTest::addColumn<int>("uncertain");
        // U2 盘相对原点偏右 60 mil；旋转后盘外框与 U1 分别重叠、相切或相隔 1 mil。
        QTest::newRow("overlap") << 109 << 1 << QPoint() << QPointF(200, 60) << 1 << 0;
        QTest::newRow("tangent-after-translation") << 109 << 3 << QPoint(0, 119) << QPointF(200, 59) << 0 << 1;
        QTest::newRow("clear-after-translation") << 109 << 2 << QPoint(60, 88) << QPointF(200, 88) << 0 << 0;
        QTest::newRow("clear-without-translation") << 111 << 1 << QPoint() << QPointF(200, 60) << 0 << 0;
    }
    void componentRotationPreflightPadContact() {
        QFETCH(int, fixedY); QFETCH(int, turns); QFETCH(QPoint, delta); QFETCH(QPointF, target);
        QFETCH(int, gained); QFETCH(int, uncertain);
        const auto input = pt::LegacyPcbReader::parse(rotationPreflightPcb(fixedY));
        const auto net = pt::LegacyNetlistReader::parse(netBytes());
        QVERIFY2(input.succeeded(), qPrintable(input.error));
        QVERIFY2(net.succeeded(), qPrintable(net.error));
        pt::BoardEditSession session;
        session.reset(input.document);
        const auto before = session.document();
        const auto revision = session.revision();
        const auto line = before->components[1].sourceLine;
        const auto plan = pt::ComponentMovePreflight::check(session.original(), before, net.netlist, line, delta, turns);
        const auto& impact = plan.impact();
        QVERIFY2(impact.error.isEmpty(), qPrintable(impact.error));
        QCOMPARE(impact.declaredPads, 2);
        QCOMPARE(impact.gainedSameNet, gained);
        QCOMPARE(impact.lostSameNet, 0);
        QCOMPARE(impact.uncertainPairs, uncertain);
        QCOMPARE(session.revision(), revision);
        QVERIFY(session.document() == before);
        QString error;
        if (gained || uncertain) {
            QVERIFY(!plan.ready());
            QVERIFY(!plan.apply(session, net.netlist, &error));
            QVERIFY(!error.isEmpty());
            QCOMPARE(session.revision(), revision);
            QVERIFY(session.document() == before);
        } else {
            QVERIFY2(plan.ready(), qPrintable(plan.error()));
            QVERIFY2(plan.apply(session, net.netlist, &error), qPrintable(error));
            QCOMPARE(session.revision(), revision + 1);
            const auto& pad = session.document()->pads[1];
            QCOMPARE(pad.center, target);
            QCOMPARE(pad.width, turns % 2 ? 20 : 80);
            QCOMPARE(pad.height, turns % 2 ? 80 : 20);
            QCOMPARE(session.document()->components[1].origin, QPointF(200, 0) + QPointF(delta));
            const auto next = pt::ComponentMovePreflight::check(session.original(), session.document(),
                                                               net.netlist, line, QPoint(0, 500), 1);
            QVERIFY(!next.ready());
        }
    }
    void componentRotationPreflightRejectsUnsafeBoard_data() {
        QTest::addColumn<QByteArray>("pcb");
        QTest::addColumn<QByteArray>("network");
        QTest::addColumn<int>("existingCrossNet");
        QTest::addColumn<QString>("reason");
        auto extraPad = rotationPreflightPcb();
        extraPad.replace("ENDPCB", "COMP\nU3\nDIP\nV\n200 119 10 0 1 7\n200 119 10 0 1 7\n200 119 2 2 2\n"
                                    "CP\n200 119 20 20 2 0 1 1\n1\nENDCOMP\nENDPCB");
        QTest::newRow("unchanged-cross-net") << extraPad << (netBytes() + "(\nB\nU3-1\n)\n")
            << 1 << QStringLiteral("跨网");
        QTest::newRow("uncovered-pad") << extraPad << netBytes() << 0 << QStringLiteral("覆盖");
        auto trackAtSource = rotationPreflightPcb();
        trackAtSource.replace("ENDPCB", "FT\n250 0 270 0 10 1\nENDPCB");
        QTest::newRow("source-not-isolated") << trackAtSource << netBytes() << 0 << QStringLiteral("原位");
        auto noncanonicalLabel = rotationPreflightPcb();
        noncanonicalLabel.replace("200 0 10 0 1 7\n200 0 2", "200 0 10 00 1 7\n200 0 2");
        QTest::newRow("noncanonical-label") << noncanonicalLabel << netBytes() << 0 << QStringLiteral("标签");
    }
    void componentRotationPreflightRejectsUnsafeBoard() {
        QFETCH(QByteArray, pcb); QFETCH(QByteArray, network);
        QFETCH(int, existingCrossNet); QFETCH(QString, reason);
        const auto input = pt::LegacyPcbReader::parse(pcb);
        const auto net = pt::LegacyNetlistReader::parse(network);
        QVERIFY2(input.succeeded(), qPrintable(input.error));
        QVERIFY2(net.succeeded(), qPrintable(net.error));
        pt::BoardEditSession session;
        session.reset(input.document);
        const auto plan = pt::ComponentMovePreflight::check(session.original(), session.document(), net.netlist,
            input.document->components[1].sourceLine, QPoint(60, 88), 2);
        QVERIFY(!plan.ready());
        QVERIFY2(plan.error().contains(reason), qPrintable(plan.error()));
        const auto& impact = plan.impact();
        QVERIFY2(impact.error.isEmpty(), qPrintable(impact.error));
        QCOMPARE(impact.existingCrossNet, existingCrossNet);
        QCOMPARE(impact.addedCrossNet, 0);
        QCOMPARE(impact.removedCrossNet, 0);
        QCOMPARE(impact.lostSameNet, 0);
        QCOMPARE(impact.gainedSameNet, 0);
        QCOMPARE(impact.uncertainPairs, 0);
    }
    void componentSequenceUsesCurrentPoseForIsolation() {
        auto bytes = rotationPreflightPcb(500);
        bytes.replace("ENDPCB", "FT\n405 225 405 235 10 1\nENDPCB");
        const auto input = pt::LegacyPcbReader::parse(bytes);
        const auto net = pt::LegacyNetlistReader::parse(netBytes());
        QVERIFY(input.succeeded() && net.succeeded());
        pt::BoardEditSession session;
        session.reset(input.document);
        const auto line = input.document->components[1].sourceLine;
        const auto check = [&](QPoint delta, int turns) {
            return pt::ComponentMovePreflight::check(session, net.netlist, line, delta, turns);
        };
        QString error;
        const auto first = check({300, 200}, 1);
        QVERIFY2(first.ready(), qPrintable(first.error()));
        QVERIFY2(first.apply(session, net.netlist, &error), qPrintable(error));
        QCOMPARE(session.document()->components[1].origin, QPointF(500, 200));
        QCOMPARE(session.document()->pads[1].center, QPointF(500, 260));
        QCOMPARE(session.document()->pads[1].width, 20);

        // 再转 90° 并平移后，横盘左缘恰好碰到 FT 外框；横移多 1 mil 即隔离。
        const auto blocked = check({10, 30}, 1);
        QVERIFY(!blocked.ready());
        QVERIFY2(blocked.error().startsWith(QStringLiteral("目标：")), qPrintable(blocked.error()));
        QVERIFY(blocked.impact().error.isEmpty());
        QCOMPARE(blocked.impact().gainedSameNet, 0);
        verifyComponentPlanNotApplied(session, net.netlist, blocked);
        const auto second = check({11, 30}, 1);
        QVERIFY2(second.ready(), qPrintable(second.error()));
        QVERIFY2(second.apply(session, net.netlist, &error), qPrintable(error));
        QCOMPARE(session.document()->components[1].origin, QPointF(511, 230));
        QCOMPARE(session.document()->pads[1].center, QPointF(451, 230));
        QCOMPARE(session.document()->pads[1].width, 80);
        QCOMPARE(session.document()->pads[1].height, 20);

        const auto back = check({-311, -230}, 2);
        QVERIFY2(back.ready(), qPrintable(back.error()));
        QVERIFY2(back.apply(session, net.netlist, &error), qPrintable(error));
        QCOMPARE(session.document()->components[1].origin, QPointF(200, 0));
        QCOMPARE(session.document()->pads[1].center, QPointF(260, 0));
        QVERIFY(check({300, 200}, 1).ready());
    }
    void componentSequenceUsesOtherMovedComponentForCopper() {
        const auto input = pt::LegacyPcbReader::parse(rotationPreflightPcb());
        const auto net = pt::LegacyNetlistReader::parse(netBytes());
        QVERIFY(input.succeeded() && net.succeeded());
        pt::BoardEditSession session;
        session.reset(input.document);
        const auto u1 = input.document->components[0].sourceLine;
        const auto u2 = input.document->components[1].sourceLine;
        QString error;
        const auto first = pt::ComponentMovePreflight::check(session, net.netlist, u1, {0, 200});
        QVERIFY2(first.ready(), qPrintable(first.error()));
        QVERIFY2(first.apply(session, net.netlist, &error), qPrintable(error));
        QCOMPARE(session.document()->pads[0].center, QPointF(200, 309));

        // U2 转后盘心在 (200,260)，只与 U1 的新位置重叠；不平移则与 U1 的旧位置重叠。
        const auto blocked = pt::ComponentMovePreflight::check(session, net.netlist, u2, {0, 200}, 1);
        QVERIFY(!blocked.ready());
        QVERIFY2(blocked.impact().error.isEmpty(), qPrintable(blocked.impact().error));
        QCOMPARE(blocked.impact().gainedSameNet, 1);
        QCOMPARE(blocked.impact().lostSameNet, 0);
        verifyComponentPlanNotApplied(session, net.netlist, blocked);
        const auto old = pt::ComponentMovePreflight::check(session.original(), session.document(), net.netlist, u2, {}, 1);
        QVERIFY(!old.ready());
        const auto second = pt::ComponentMovePreflight::check(session, net.netlist, u2, {}, 1);
        QVERIFY2(second.ready(), qPrintable(second.error()));
        QCOMPARE(second.impact().gainedSameNet, 0);
        QVERIFY2(second.apply(session, net.netlist, &error), qPrintable(error));
        QCOMPARE(session.document()->pads[1].center, QPointF(200, 60));
        QCOMPARE(session.document()->pads[0].center, QPointF(200, 309));
    }
    void componentPreviewSwitchesBetweenMovedInstances() {
        auto bytes = rotationPreflightPcb();
        bytes.replace("200 109 20 20 2", "200 109 30 20 2");
        const auto input = pt::LegacyPcbReader::parse(bytes);
        const auto net = pt::LegacyNetlistReader::parse(netBytes());
        QVERIFY(input.succeeded() && net.succeeded());
        pt::BoardEditSession session;
        session.reset(input.document);
        const auto live = session.document();
        const auto revision = session.revision();
        const auto u1 = input.document->components[0].sourceLine;
        const auto u2 = input.document->components[1].sourceLine;
        const pt::ComponentMovePreflight::Preview initial(session.original(), live, net.netlist, u1);

        // U2 转后盘心为 (200,60)，另加 200 mil 纵移则只碰到 U1 试摆后的新位置。
        const auto originalU2 = initial.selectComponent(u2);
        QVERIFY(originalU2);
        const auto oldContact = originalU2->compare({}, 1);
        QVERIFY(oldContact.impact.error.isEmpty());
        QCOMPARE(oldContact.impact.gainedSameNet, 1);
        QVERIFY(!oldContact.next);

        const auto first = initial.compare({0, 200}, 3);
        QVERIFY2(first.next, qPrintable(first.restriction));
        const auto selectU2 = first.next->selectComponent(u2);
        QVERIFY(selectU2);
        QCOMPARE(selectU2->steps(), quint64(1));
        QVERIFY(!selectU2->selectComponent(-1));
        QVERIFY(!selectU2->selectComponent(0));
        QVERIFY(!selectU2->selectComponent(u2 + 1)); // 位号行不是 COMP 行。
        const auto newContact = selectU2->compare({0, 200}, 1);
        QVERIFY(newContact.impact.error.isEmpty());
        QCOMPARE(newContact.impact.gainedSameNet, 1);
        QVERIFY(!newContact.next);
        QCOMPARE(selectU2->steps(), quint64(1));
        QCOMPARE(selectU2->netQuarterTurns(1), 0);
        QCOMPARE(selectU2->document()->pads[1].center, QPointF(260, 0));

        const auto second = selectU2->compare({}, 1);
        QVERIFY2(second.next, qPrintable(second.restriction));
        QCOMPARE(second.impact.gainedSameNet, 0);
        const auto selectU1 = second.next->selectComponent(u1);
        QVERIFY(selectU1);
        QCOMPARE(selectU1->steps(), quint64(2));
        QCOMPARE(selectU1->netQuarterTurns(0), 3);
        QCOMPARE(selectU1->netQuarterTurns(1), 1);
        const auto third = selectU1->compare({}, 1);
        QVERIFY2(third.next, qPrintable(third.restriction));
        const auto finalU2 = third.next->selectComponent(u2);
        QVERIFY(finalU2);
        QCOMPARE(finalU2->steps(), quint64(3));
        QCOMPARE(finalU2->netQuarterTurns(0), 0);
        QCOMPARE(finalU2->netQuarterTurns(1), 1);
        QCOMPARE(finalU2->document()->pads[0].center, QPointF(200, 309));
        QCOMPARE(finalU2->document()->pads[0].width, 30);
        QCOMPARE(finalU2->document()->pads[1].center, QPointF(200, 60));
        QCOMPARE(finalU2->document()->pads[1].width, 20);
        QCOMPARE(selectU1->netQuarterTurns(0), 3);
        QCOMPARE(selectU1->document()->pads[0].width, 20);
        QCOMPARE(initial.steps(), quint64(0));
        QCOMPARE(live->pads[0].center, QPointF(200, 109));
        QCOMPARE(live->pads[1].center, QPointF(260, 0));
        QVERIFY(session.document() == live);
        QCOMPARE(session.revision(), revision);
    }
    void componentPreviewReplaysAcrossInstancesAndKeepsBranches() {
        auto bytes = rotationPreflightPcb();
        bytes.replace("ENDPCB", "FT\n190 409 210 409 10 1\nENDPCB");
        const auto input = pt::LegacyPcbReader::parse(bytes);
        const auto net = pt::LegacyNetlistReader::parse(netBytes());
        QVERIFY(input.succeeded() && net.succeeded());
        pt::BoardEditSession session;
        session.reset(input.document);
        const auto live = session.document();
        const auto u1 = live->components[0].sourceLine;
        const auto u2 = live->components[1].sourceLine;
        const pt::ComponentMovePreflight::Preview initial(session.original(), live, net.netlist, u1);
        QVERIFY(!initial.canUndo() && !initial.canRedo() && !initial.undo() && !initial.redo());

        const auto first = initial.compare({0, 200}, 0);
        QVERIFY2(first.next, qPrintable(first.restriction));
        const auto selected = first.next->selectComponent(u2);
        QVERIFY(selected);
        QCOMPARE(selected->componentLine(), u2);
        QCOMPARE(selected->steps(), quint64(1));
        const auto second = selected->compare({}, 1);
        QVERIFY2(second.next, qPrintable(second.restriction));
        const auto other = second.next->selectComponent(u1);
        QVERIFY(other && other->canUndo() && !other->canRedo() && !other->redo());
        QCOMPARE(other->steps(), quint64(2));

        const auto rewind = other->undo();
        QVERIFY(rewind && rewind->canUndo() && rewind->canRedo());
        QCOMPARE(rewind->componentLine(), u2);
        QCOMPARE(rewind->steps(), quint64(1));
        QCOMPARE(rewind->document()->pads[0].center, QPointF(200, 309));
        QCOMPARE(rewind->document()->pads[1].center, QPointF(260, 0));
        QCOMPARE(rewind->netQuarterTurns(1), 0);
        // U2 从撤销后的姿态旋转再平移，盘心到 (200,260)，接通已移动的 U1。
        const auto contact = rewind->compare({0, 200}, 1);
        QVERIFY(!contact.next && contact.impact.error.isEmpty());
        QCOMPARE(contact.impact.gainedSameNet, 1);
        QVERIFY(rewind->canRedo());
        const auto fork = rewind->compare({100, 0}, 1);
        QVERIFY2(fork.next, qPrintable(fork.restriction));
        QCOMPARE(fork.next->steps(), quint64(2));
        QCOMPARE(fork.next->document()->pads[1].center, QPointF(300, 60));
        QVERIFY(fork.next->canUndo() && !fork.next->canRedo() && !fork.next->redo());

        const auto root = rewind->undo();
        QVERIFY(root && !root->canUndo() && !root->undo() && root->canRedo());
        QCOMPARE(root->componentLine(), u1);
        QCOMPARE(root->steps(), quint64(0));
        QVERIFY(root->compare({0, 100}, 0).next);
        const auto rootU2 = root->selectComponent(u2);
        QVERIFY(rootU2 && rootU2->canRedo());
        QCOMPARE(rootU2->steps(), quint64(0));
        const auto replayU1 = rootU2->redo();
        QVERIFY(replayU1 && replayU1->canRedo());
        QCOMPARE(replayU1->componentLine(), u1);
        QCOMPARE(replayU1->steps(), quint64(1));
        // 同一增量在初始位置可用，重做 U1 后落到孤立走线处，因碰撞被拒绝。
        const auto collision = replayU1->compare({0, 100}, 0);
        QVERIFY(!collision.next && collision.impact.error.isEmpty());
        QCOMPARE(collision.impact.gainedSameNet, 0);
        QVERIFY2(collision.restriction.startsWith(QStringLiteral("目标：")), qPrintable(collision.restriction));
        const auto replayU2 = replayU1->redo();
        QVERIFY(replayU2 && !replayU2->canRedo());
        QCOMPARE(replayU2->componentLine(), u2);
        QCOMPARE(replayU2->steps(), quint64(2));
        QCOMPARE(replayU2->netQuarterTurns(1), 1);
        QCOMPARE(replayU2->document()->pads[1].center, QPointF(200, 60));
        const auto repeatedContact = replayU2->compare({0, 200}, 0);
        QVERIFY(!repeatedContact.next && repeatedContact.impact.error.isEmpty());
        QCOMPARE(repeatedContact.impact.gainedSameNet, 1);

        QVERIFY(rewind->canRedo() && !initial.canRedo());
        QCOMPARE(other->componentLine(), u1);
        QCOMPARE(other->document()->pads[1].center, QPointF(200, 60));
        QCOMPARE(live->pads[0].center, QPointF(200, 109));
        QCOMPARE(live->pads[1].center, QPointF(260, 0));
        QVERIFY(session.document() == live);
    }
    void componentSequenceUsesOnlySurvivingTracks() {
        auto bytes = pcbBytes();
        bytes.replace("ENDPCB", "FT\n190 200 210 200 10 1\nENDPCB");
        const auto input = pt::LegacyPcbReader::parse(bytes);
        const auto net = pt::LegacyNetlistReader::parse(netBytes());
        QVERIFY(input.succeeded() && net.succeeded());
        pt::BoardEditSession session;
        session.reset(input.document);
        const auto line = input.document->components[1].sourceLine;
        const pt::PrimitiveId track{pt::PrimitiveKind::Track, 0};
        QVERIFY(session.moveTrack(track, session.revision(), {0, 600}));
        QVERIFY(session.deleteTrack({pt::PrimitiveKind::Track, 1}, session.revision()));
        const auto check = [&](int dy) {
            return pt::ComponentMovePreflight::check(session, net.netlist, line, {0, dy});
        };
        const auto first = check(200);
        QVERIFY2(first.ready(), qPrintable(first.error()));
        QVERIFY(first.apply(session, net.netlist));
        const auto blocked = check(400);
        QVERIFY(blocked.error().startsWith(QStringLiteral("目标：")));
        verifyComponentPlanNotApplied(session, net.netlist, blocked);
        const auto back = check(-200);
        QVERIFY2(back.ready(), qPrintable(back.error()));
        QVERIFY(back.apply(session, net.netlist));
        QCOMPARE(session.document()->tracks.first().start, QPointF(0, 600));
    }
    void separatedPadsDoNotBecomeConnectedFromMappingAlone() {
        const auto result=pt::analyzeCopper(board(),netlist());
        QVERIFY(result.coverageComplete);QCOMPARE(result.nets[0].state,pt::CopperNetState::Separated);
        QCOMPARE(result.nets[0].definiteGroups,2);QCOMPARE(result.nets[0].possibleGroups,2);
    }
    void straightTrackAndTransitiveSegmentsConnect() {
        auto b=board();b.tracks.append({{0,0},{100,0},10,1});b.tracks.append({{100,0},{200,0},10,1});
        const auto result=pt::analyzeCopper(b,netlist());
        QCOMPARE(result.nets[0].state,pt::CopperNetState::Connected);QCOMPARE(result.nets[0].definiteGroups,1);
        QCOMPARE(b.tracks.size(),2);
    }
    void copperCrossingsAndRoundCapsConnect() {
        auto b=board();b.pads[1].center={0,200};
        b.tracks.append({{-100,100},{100,100},20,1});b.tracks.append({{0,0},{0,200},10,1});
        QCOMPARE(pt::analyzeCopper(b,netlist()).nets[0].state,pt::CopperNetState::Connected);
        b=board();b.tracks.append({{15,0},{185,0},20,1});
        QCOMPARE(pt::analyzeCopper(b,netlist()).nets[0].state,pt::CopperNetState::Connected);
    }
    void twoBendsDoNotEstablishRoutingClearance_data() {
        QTest::addColumn<int>("layer"); QTest::addColumn<int>("separation");
        QTest::addColumn<bool>("assigned");
        for (int layer:{1,6}) for (int separation:{11,12,13}) for (bool assigned:{false,true})
            QTest::newRow(qPrintable(QStringLiteral("layer-%1-spacing-%2-assigned-%3").arg(layer).arg(separation).arg(assigned)))
                << layer << separation << assigned;
    }
    void twoBendsDoNotEstablishRoutingClearance() {
        QFETCH(int,layer); QFETCH(int,separation); QFETCH(bool,assigned);
        auto b=board(layer);
        b.pads[1].center={100,100};
        b.tracks.append({{0,0},{100,0},12,layer});
        b.tracks.append({{100,0},{100,100},12,layer});
        b.components.append({QStringLiteral("U3"),{},{},{},0});
        b.components.append({QStringLiteral("U4"),{},{},{},0});
        b.pads.append({{30,-70},20,20,2,0,1,layer,QStringLiteral("1"),{0,2}});
        b.pads.append({{70,-70},20,20,2,0,1,layer,QStringLiteral("1"),{0,3}});
        const qreal y=-separation;
        b.tracks.append({{30,-70},{30,y},12,layer});
        b.tracks.append({{30,y},{70,y},12,layer});
        b.tracks.append({{70,y},{70,-70},12,layer});
        auto n=netlist();
        if (assigned) n.nets.append({QStringLiteral("B"),{{QStringLiteral("U3-1"),3},{QStringLiteral("U4-1"),4}},2,{}});
        const auto result=pt::analyzeCopper(b,n);
        QVERIFY(result.coverageComplete); QCOMPARE(result.copperElements,9);
        QCOMPARE(result.nets.size(),assigned?2:1);
        for (const auto& net:result.nets) QCOMPARE(net.state,pt::CopperNetState::Connected);
        QCOMPARE(result.crossNetContacts.size(),assigned && separation==11 ? 1 : 0);
        QCOMPARE(result.uncertainCrossNetContacts.size(),assigned && separation==12 ? 1 : 0);
    }
    void differentLayersDoNotJoinAtCrossings() {
        auto b=board();b.pads[1].layer=6;
        b.tracks.append({{0,0},{100,0},20,1});b.tracks.append({{100,0},{200,0},20,6});
        QCOMPARE(pt::analyzeCopper(b,netlist()).nets[0].state,pt::CopperNetState::Separated);
        b.vias.append({{100,0},60,20});
        const auto result=pt::analyzeCopper(b,netlist());QCOMPARE(result.nets[0].state,pt::CopperNetState::Connected);
        QVERIFY(result.limitations.join('\n').contains(QStringLiteral("理想镀通孔")));
    }
    void multilayerPlatedPadBridgesButUnplatedIsUnknown() {
        auto b=board();b.pads[1].layer=6;
        b.components.append({QStringLiteral("BRIDGE"),{},{},{},0});
        b.pads.append({{100,0},60,60,1,20,1,13,QStringLiteral("1"),{0,2}});
        b.tracks.append({{0,0},{100,0},12,1});b.tracks.append({{100,0},{200,0},12,6});
        QCOMPARE(pt::analyzeCopper(b,netlist()).nets[0].state,pt::CopperNetState::Connected);
        b.pads.last().drill=0;const auto result=pt::analyzeCopper(b,netlist());
        QVERIFY(!result.coverageComplete);QCOMPARE(result.nets[0].state,pt::CopperNetState::Indeterminate);
    }
    void rectangularCopperFillConnectsButSilkscreenCannot() {
        auto b=board();b.fills.append({QRectF(-10,-10,220,20),1});
        QCOMPARE(pt::analyzeCopper(b,netlist()).nets[0].state,pt::CopperNetState::Connected);
        b.fills[0].layer=7;const auto result=pt::analyzeCopper(b,netlist());
        QVERIFY(result.coverageComplete);QCOMPARE(result.nets[0].state,pt::CopperNetState::Separated);
    }
    void drilledHoleIsNotSolidCopper() {
        auto b=board();b.pads[0].width=100;b.pads[0].height=100;b.pads[0].drill=80;b.pads[0].shape=1;
        b.pads[1].center={0,0};b.pads[1].width=10;b.pads[1].height=10;b.pads[1].shape=1;
        const auto result=pt::analyzeCopper(b,netlist());
        QVERIFY(result.coverageComplete);QCOMPARE(result.nets[0].state,pt::CopperNetState::Separated);
    }
    void thinAnnulusCannotBridgeDisconnectedInnerContours_data() {
        QTest::addColumn<QString>("kind");
        QTest::addColumn<int>("diameter");
        QTest::addColumn<int>("drill");
        QTest::addColumn<bool>("supported");
        for (const auto* kind:{"round","rectangle","horizontal","vertical","via"}) {
            const auto row=[&](int size,int hole,bool supported) {
                const auto name=QByteArray(kind)+"-"+QByteArray::number(size)+"-"+QByteArray::number(hole);
                QTest::newRow(name.constData()) << QString::fromLatin1(kind) << size << hole << supported;
            };
            row(830,829,true);
            row(831,830,false);
            row(2000,1999,false);
            row(4981,4975,false);
            row(4981,4974,true);
        }
    }
    void thinAnnulusCannotBridgeDisconnectedInnerContours() {
        QFETCH(QString,kind); QFETCH(int,diameter); QFETCH(int,drill); QFETCH(bool,supported);
        auto b=board();
        const bool via=kind=="via";
        const bool vertical=kind=="vertical";
        const bool elongated=vertical || kind=="horizontal" || kind=="rectangle";
        const int major=elongated?2*diameter:diameter;
        const qreal offset=elongated?diameter*0.75:diameter/2.0;
        b.pads[0].center=vertical?QPointF(0,offset):QPointF(offset,0);
        b.pads[1].center=-b.pads[0].center;
        b.pads[1].layer=6;
        if (via) b.vias.append({{0,0},diameter,drill,{31,-1}});
        else b.pads.append({{0,0},vertical?diameter:major,vertical?major:diameter,
                            kind=="rectangle"?2:1,drill,1,13,QStringLiteral("B"),{31,-1}});
        const auto result=pt::analyzeCopper(b,netlist());
        QVERIFY(!result.limitReached);
        QCOMPARE(result.coverageComplete,supported);
        QCOMPARE(result.copperElements,supported?3:2);
        QCOMPARE(result.nets.first().state,supported?pt::CopperNetState::Connected:pt::CopperNetState::Indeterminate);
        if (!supported) {
            QCOMPARE(result.coverageIssueCount,1);
            const auto& issue=result.coverageIssues.first();
            QCOMPARE(issue.primitive.kind,via?pt::PrimitiveKind::Via:pt::PrimitiveKind::Pad);
            QCOMPARE(issue.source.line,31);
            QVERIFY(issue.reason.contains(QStringLiteral("孔环")));
            auto split=netlist(); split.nets.first().nodes.removeLast();
            split.nets.append({QStringLiteral("B"),{{QStringLiteral("U2-1"),2}},2,{}});
            QVERIFY(pt::analyzeCopper(b,split).crossNetContacts.isEmpty());
        }
    }
    void innerRimContactAcrossLayers_data() {
        QTest::addColumn<int>("bridgeLayer");
        QTest::addColumn<int>("probeX");
        for (int layer:{0,2,5,9,10,13}) for (int x:{17,18,19}) {
            const auto name=QStringLiteral("layer%1-probe%2").arg(layer).arg(x);
            QTest::newRow(qPrintable(name)) << layer << x;
        }
    }
    void innerRimContactAcrossLayers() {
        QFETCH(int,bridgeLayer); QFETCH(int,probeX);
        auto b=board(2,1);
        for (auto& pad:b.pads) pad.width=pad.height=4;
        b.pads[0].center={-25,0}; b.pads[1].center={qreal(probeX),0}; b.pads[1].layer=5;
        if (!bridgeLayer) b.vias.append({{0,0},60,40});
        else b.pads.append({{0,0},60,60,1,40,1,bridgeLayer,QStringLiteral("B"),{31,-1}});
        const bool plane=bridgeLayer==9 || bridgeLayer==10;
        const bool spans=bridgeLayer==0 || bridgeLayer==13;
        // 探针最远点距孔心为 x+2，孔半径 20；相切不是明确接触。
        const bool contact=spans && probeX>18;
        const auto result=pt::analyzeCopper(b,netlist());
        QCOMPARE(result.coverageComplete,!plane);
        QCOMPARE(result.nets.first().state,plane || (spans && probeX==18)?pt::CopperNetState::Indeterminate:
                 contact?pt::CopperNetState::Connected:pt::CopperNetState::Separated);
        auto split=netlist(); split.nets.first().nodes.removeLast();
        split.nets.append({QStringLiteral("B"),{{QStringLiteral("U2-1"),2}},2,{}});
        QCOMPARE(pt::analyzeCopper(b,split).crossNetContacts.size(),contact?1:0);
    }
    void tangentAndNearEnvelopeAreIndeterminate() {
        auto b=board(1,1);b.pads[1].center={40,0};
        QCOMPARE(pt::analyzeCopper(b,netlist()).nets[0].state,pt::CopperNetState::Indeterminate);
        b.pads[1].center={40.02,0};QCOMPARE(pt::analyzeCopper(b,netlist()).nets[0].state,pt::CopperNetState::Indeterminate);
        b.pads[1].center={40.2,0};QCOMPARE(pt::analyzeCopper(b,netlist()).nets[0].state,pt::CopperNetState::Separated);
        b.pads[1].center={39,0};QCOMPARE(pt::analyzeCopper(b,netlist()).nets[0].state,pt::CopperNetState::Connected);
    }
    void arcMasksKeepDisconnectedQuadrantsSeparate_data() {
        QTest::addColumn<int>("mask");
        QTest::addColumn<int>("targetQuadrant");
        for (int mask=1;mask<=15;++mask) for (int quadrant=0;quadrant<4;++quadrant) {
            const auto name=QByteArray::number(mask)+"-"+QByteArray::number(quadrant);
            QTest::newRow(name.constData()) << mask << quadrant;
        }
    }
    void arcMasksKeepDisconnectedQuadrantsSeparate() {
        QFETCH(int,mask);
        QFETCH(int,targetQuadrant);
        int first=0;while (!(mask&(1<<first))) ++first;
        int reachable=1<<first;
        for (int step=0;step<4;++step) {
            const int neighbors=((reachable<<1)|(reachable>>3)|(reachable>>1)|(reachable<<3))&15;
            reachable|=neighbors&mask;
        }
        const qreal diagonal=100/std::sqrt(2.0);
        const QPointF midpoints[]{{diagonal,diagonal},{-diagonal,diagonal},
                                 {-diagonal,-diagonal},{diagonal,-diagonal}};
        const QPointF center(100000,-200000);
        auto b=board();
        for (auto& pad:b.pads) { pad.width=4;pad.height=4; }
        b.pads[0].center=center+midpoints[first];b.pads[1].center=center+midpoints[targetQuadrant];
        b.arcs.append({center,100,mask,10,1});
        const auto result=pt::analyzeCopper(b,netlist());
        QVERIFY(result.coverageComplete);
        const auto expected=(reachable&(1<<targetQuadrant))?pt::CopperNetState::Connected:pt::CopperNetState::Separated;
        QCOMPARE(result.nets[0].state,expected);
    }
    void arcObliqueContact_data() {
        QTest::addColumn<int>("quadrant");
        QTest::addColumn<QPointF>("probe");
        for (int quadrant=0;quadrant<4;++quadrant) {
            for (int dx : {-1,0,1}) {
                // 相切时焊盘中心距弧心 155 或 125，或距端点 15；用 3:4:5 三角形避免取整。
                const QPointF probes[]{{93.0+dx,124},{75.0+dx,100},{149.0+dx,-12},{-9.0+dx,152}};
                for (int i=0;i<4;++i) {
                    const auto name=QStringLiteral("q%1-probe%2-dx%3").arg(quadrant).arg(i).arg(dx);
                    QTest::newRow(qPrintable(name)) << quadrant << probes[i];
                }
            }
        }
    }
    void arcObliqueContact() {
        QFETCH(int,quadrant); QFETCH(QPointF,probe);
        const auto place=[quadrant](QPointF point) {
            for (int i=0;i<quadrant;++i) point={-point.y(),point.x()};
            return QPointF(123456,-234567)+point;
        };
        const QPointF start(140,0),end(0,140);
        const auto distance=probe.x()>=0 && probe.y()>=0
            ? std::abs(std::hypot(probe.x(),probe.y())-140)
            : qMin(std::hypot(probe.x()-140,probe.y()),std::hypot(probe.x(),probe.y()-140));
        const auto gap=distance-15;
        const bool tangent=std::abs(gap)<1e-9;
        QVERIFY(tangent || std::abs(gap)>0.5);
        auto b=board(1,1);
        for (auto& pad:b.pads) pad.width=pad.height=10;
        b.pads[0].center=place(probe.y()<0?end:start);
        b.pads[1].center=place(probe);
        b.arcs.append({place({}),140,1<<quadrant,20,1});
        const auto result=pt::analyzeCopper(b,netlist());
        QVERIFY(result.coverageComplete);
        const auto& net=result.nets.first();
        QCOMPARE(net.state,tangent?pt::CopperNetState::Indeterminate:
                 gap<0?pt::CopperNetState::Connected:pt::CopperNetState::Separated);
        QCOMPARE(net.definiteGroups,!tangent && gap<0?1:2);
        QCOMPARE(net.possibleGroups,!tangent && gap>0?2:1);
    }
    void arcEnvelopePhase_data() {
        QTest::addColumn<QPointF>("probe");
        QTest::addColumn<bool>("overlap");
        QTest::addColumn<bool>("uncertain");
        QTest::newRow("outer-vertex-overlap") << QPointF(2128,2128) << true << false;
        QTest::newRow("outer-chord-overlap") << QPointF(2018,2232) << true << true;
        QTest::newRow("outer-vertex-gap") << QPointF(2129,2129) << false << true;
        QTest::newRow("outer-chord-gap") << QPointF(2022,2231) << false << false;
        QTest::newRow("inner-vertex-overlap") << QPointF(2115,2115) << true << true;
        QTest::newRow("inner-chord-overlap") << QPointF(2009,2216) << true << false;
        QTest::newRow("inner-vertex-gap") << QPointF(2114,2114) << false << false;
        QTest::newRow("inner-chord-gap") << QPointF(2007,2215) << false << true;
    }
    void arcEnvelopePhase() {
        QFETCH(QPointF,probe); QFETCH(bool,overlap); QFETCH(bool,uncertain);
        const auto gap=std::abs(std::hypot(probe.x(),probe.y())-3000)-10;
        QCOMPARE(gap<0,overlap);
        QVERIFY(std::abs(gap)>0.3 && std::abs(gap)<1.2);
        auto b=board(1,1);
        for (auto& pad:b.pads) pad.width=pad.height=10;
        b.pads[0].center={3000,0}; b.pads[1].center=probe;
        b.arcs.append({{0,0},3000,1,10,1});
        const auto result=pt::analyzeCopper(b,netlist());
        QVERIFY(result.coverageComplete);
        const auto& net=result.nets.first();
        QCOMPARE(net.state,uncertain?pt::CopperNetState::Indeterminate:
                 overlap?pt::CopperNetState::Connected:pt::CopperNetState::Separated);
        QCOMPARE(net.definiteGroups,overlap && !uncertain?1:2);
        QCOMPARE(net.possibleGroups,overlap || uncertain?1:2);
    }
    void arcContinuityNearNumericalBand_data() {
        QTest::addColumn<int>("radius");
        QTest::addColumn<int>("quadrant");
        for (int radius : {18000,18667,18668,18669}) for (int quadrant=0;quadrant<4;++quadrant) {
            const auto name=QStringLiteral("r%1-q%2").arg(radius).arg(quadrant);
            QTest::newRow(qPrintable(name)) << radius << quadrant;
        }
    }
    void arcContinuityNearNumericalBand() {
        QFETCH(int,radius); QFETCH(int,quadrant);
        auto b=board(1,1);
        const qreal r=radius;
        const QPointF endpoints[]{{r,0},{0,r},{-r,0},{0,-r}};
        b.pads[0].center=endpoints[quadrant]; b.pads[1].center=endpoints[(quadrant+1)%4];
        b.arcs.append({{0,0},radius,1<<quadrant,45,1,{17,-1}});
        const auto result=pt::analyzeCopper(b,netlist());
        const bool accepted=radius<=18667;
        QVERIFY(!result.limitReached);
        QCOMPARE(result.coverageComplete,accepted);
        QCOMPARE(result.copperElements,accepted?3:2);
        QCOMPARE(result.coverageIssueCount,accepted?0:1);
        QCOMPARE(result.nets.first().state,accepted?pt::CopperNetState::Connected:pt::CopperNetState::Indeterminate);
        if (!accepted) {
            const auto& issue=result.coverageIssues.first();
            QCOMPARE(issue.primitive.kind,pt::PrimitiveKind::Arc);
            QCOMPARE(issue.source.line,17);
            QVERIFY(issue.reason.contains(QStringLiteral("连续")));
        }
    }
    void arcEndpointsAndLayerIsolation() {
        auto b=board();b.pads[0].center={100,-8};b.pads[1].center={-8,100};
        for (auto& pad:b.pads) { pad.width=2;pad.height=2; }
        b.arcs.append({{0,0},100,1,20,1});
        QCOMPARE(pt::analyzeCopper(b,netlist()).nets[0].state,pt::CopperNetState::Connected);
        b.arcs[0].layer=6;
        QCOMPARE(pt::analyzeCopper(b,netlist()).nets[0].state,pt::CopperNetState::Separated);
        b.arcs[0].layer=7;
        const auto silk=pt::analyzeCopper(b,netlist());
        QVERIFY(silk.coverageComplete);QCOMPARE(silk.copperElements,2);
        QCOMPARE(silk.nets[0].state,pt::CopperNetState::Separated);
    }
    void arcInteriorStaysEmptyAndTouchingIsIndeterminate() {
        auto b=board();b.pads[0].center={100,0};b.pads[1].center={0,0};
        for (auto& pad:b.pads) { pad.width=2;pad.height=2; }
        b.arcs.append({{0,0},100,15,20,1});
        QCOMPARE(pt::analyzeCopper(b,netlist()).nets[0].state,pt::CopperNetState::Separated);
        b.pads[1].center={111,0};
        QCOMPARE(pt::analyzeCopper(b,netlist()).nets[0].state,pt::CopperNetState::Indeterminate);
        b.pads[1].center={112,0};
        QCOMPARE(pt::analyzeCopper(b,netlist()).nets[0].state,pt::CopperNetState::Separated);
        b.pads[1].center={110,0};
        QCOMPARE(pt::analyzeCopper(b,netlist()).nets[0].state,pt::CopperNetState::Connected);
    }
    void arcTrackViaAndContactCandidates() {
        auto b=board();b.pads[0].center={100,-100};b.pads[1].center={-100,100};b.pads[1].layer=6;
        b.arcs.append({{0,0},100,1,20,1});
        b.tracks.append({{100,-100},{100,0},10,1});
        b.tracks.append({{0,100},{-100,100},10,6});
        QCOMPARE(pt::analyzeCopper(b,netlist()).nets[0].state,pt::CopperNetState::Separated);
        b.vias.append({{0,100},40,10});
        QCOMPARE(pt::analyzeCopper(b,netlist()).nets[0].state,pt::CopperNetState::Connected);
        auto n=netlist();n.nets[0].nodes.removeLast();n.nets.append({QStringLiteral("B"),{{QStringLiteral("U2-1"),1}},1,{}});
        const auto result=pt::analyzeCopper(b,n);
        QCOMPARE(result.crossNetContacts.size(),1);
        QCOMPARE(result.crossNetContacts[0].identities,QStringList({QStringLiteral("U1-1"),QStringLiteral("U2-1")}));
    }
    void unsupportedArcsKeepAllNetsIndeterminate_data() {
        QTest::addColumn<int>("variant");
        QTest::newRow("zero-radius") << 0;QTest::newRow("zero-width") << 1;
        QTest::newRow("empty-mask") << 2;QTest::newRow("invalid-mask") << 3;
        QTest::newRow("thin-envelope") << 4;QTest::newRow("plane") << 5;
        QTest::newRow("multilayer") << 6;
    }
    void unsupportedArcsKeepAllNetsIndeterminate() {
        QFETCH(int,variant);
        auto b=board();b.tracks.append({{0,0},{200,0},10,1});
        pt::Arc arc{{500,500},100,1,10,1};
        if (variant==0) arc.radius=0;
        if (variant==1) arc.width=0;
        if (variant==2) arc.quadrants=0;
        if (variant==3) arc.quadrants=16;
        if (variant==4) { arc.radius=1000000;arc.width=1; }
        if (variant==5) arc.layer=9;
        if (variant==6) arc.layer=13;
        b.arcs.append(arc);
        const auto result=pt::analyzeCopper(b,netlist());
        QVERIFY(!result.coverageComplete);QCOMPARE(result.nets[0].state,pt::CopperNetState::Indeterminate);
    }
    void wideArcsAndInnerTangencyStayConservative() {
        auto b=board();b.pads[0].center={100,0};b.pads[1].center={88,0};
        for (auto& pad:b.pads) { pad.width=2;pad.height=2; }
        b.arcs.append({{0,0},100,1,20,1});
        QCOMPARE(pt::analyzeCopper(b,netlist()).nets[0].state,pt::CopperNetState::Separated);
        b.pads[1].center={89,0};
        QCOMPARE(pt::analyzeCopper(b,netlist()).nets[0].state,pt::CopperNetState::Indeterminate);
        b.pads[1].center={90,0};
        QCOMPARE(pt::analyzeCopper(b,netlist()).nets[0].state,pt::CopperNetState::Connected);
        b.pads[1].center={0,0};b.arcs[0].width=220;
        const auto wide=pt::analyzeCopper(b,netlist());
        QVERIFY(wide.coverageComplete);QCOMPARE(wide.nets[0].state,pt::CopperNetState::Connected);
    }
    void arcQuadrantsRespectElementBudget() {
        auto b=board();b.pads[0].center={100,0};b.pads[1].center={-100,0};
        b.arcs.append({{0,0},100,15,10,1});
        pt::CopperAnalysisLimits limits;limits.maximumElements=5;
        const auto result=pt::analyzeCopper(b,netlist(),limits);
        QVERIFY(result.limitReached);QVERIFY(!result.coverageComplete);
        QCOMPARE(result.copperElements,5);QCOMPARE(result.nets[0].state,pt::CopperNetState::Indeterminate);
    }
    void unsupportedCopperCannotProduceFalseSeparatedResult_data() {
        QTest::addColumn<int>("variant");QTest::newRow("text")<<1;
        QTest::newRow("plane")<<2;QTest::newRow("octagon")<<3;QTest::newRow("plane-flags")<<4;
    }
    void unsupportedCopperCannotProduceFalseSeparatedResult() {
        QFETCH(int,variant);auto b=board();
        if (variant==1) b.texts.append({{0,0},100,0,10,1,false,QStringLiteral("铜字")});
        if (variant==2) b.fills.append({QRectF(-20,-20,240,40),9});
        if (variant==3) b.pads[0].shape=3;
        if (variant==4) b.pads[0].planeFlags=2;
        const auto result=pt::analyzeCopper(b,netlist());QVERIFY(!result.coverageComplete);
        QCOMPARE(result.nets[0].state,pt::CopperNetState::Indeterminate);
    }
    void unsupportedExtraCannotReportAnyNetAsConnectedOrSeparated() {
        auto b=board();b.tracks.append({{0,0},{200,0},10,1});b.texts.append({{400,400},100,0,10,6,false,QStringLiteral("未知铜字")});
        const auto result=pt::analyzeCopper(b,netlist());QVERIFY(!result.coverageComplete);
        QCOMPARE(result.nets[0].state,pt::CopperNetState::Indeterminate);
        QVERIFY(result.nets[0].reason.contains(QStringLiteral("全板铜几何覆盖不完整")));
        QVERIFY(pt::copperAnalysisText(result).contains(QStringLiteral("存在未覆盖内容")));
    }
    void unexplainedTrackFieldsKeepCopperIndeterminate_data() {
        QTest::addColumn<int>("layer");
        QTest::addColumn<int>("extra");
        QTest::newRow("copper-zero") << 1 << 0;
        QTest::newRow("copper-nonzero") << 1 << 17;
        QTest::newRow("silkscreen-zero") << 7 << 0;
        QTest::newRow("silkscreen-nonzero") << 7 << 17;
    }
    void unexplainedTrackFieldsKeepCopperIndeterminate() {
        QFETCH(int,layer);
        QFETCH(int,extra);
        auto b=board();
        b.tracks.append({{0,0},{200,0},10,1});
        b.tracks.append({{0,100},{200,100},10,layer,extra});
        const auto result=pt::analyzeCopper(b,netlist());
        QCOMPARE(result.nets[0].definiteGroups,1);
        if (layer==1) {
            QVERIFY(!result.coverageComplete);
            QCOMPARE(result.nets[0].state,pt::CopperNetState::Indeterminate);
            QVERIFY(result.limitations.join('\n').contains(QStringLiteral("第七附加字段")));
        } else {
            QVERIFY(result.coverageComplete);
            QCOMPARE(result.nets[0].state,pt::CopperNetState::Connected);
        }
        QCOMPARE(b.tracks.last().extra.value(),extra);
    }
    void sameCopperAcrossNetworksProducesContactCandidate() {
        auto b=board();b.tracks.append({{0,0},{200,0},10,1});
        auto n=netlist();n.nets[0].nodes.removeLast();n.nets.append({QStringLiteral("B"),{{QStringLiteral("U2-1"),1}},1,{}});
        const auto result=pt::analyzeCopper(b,n);QCOMPARE(result.crossNetContacts.size(),1);
        QCOMPARE(result.crossNetContacts[0].nets,QStringList({QStringLiteral("A"),QStringLiteral("B")}));
        QCOMPARE(result.crossNetContacts[0].identities.size(),2);
        QVERIFY(pt::copperAnalysisText(result).contains(QStringLiteral("U1-1")));
    }
    void ambiguousMissingOrUnknownMetadataNeverPass() {
        auto b=board();b.tracks.append({{0,0},{200,0},10,1});auto n=netlist();
        n.nets[0].nodes.append({QStringLiteral("MISSING-1"),3});
        QCOMPARE(pt::analyzeCopper(b,n).nets[0].state,pt::CopperNetState::Indeterminate);
        n=netlist();n.nets[0].metadata="uninterpreted";
        QCOMPARE(pt::analyzeCopper(b,n).nets[0].state,pt::CopperNetState::Indeterminate);
        n=netlist();b.pads.append(b.pads.first());
        QCOMPARE(pt::analyzeCopper(b,n).nets[0].state,pt::CopperNetState::Indeterminate);
    }
    void elementPairAndTimeBudgetsCannotReportPass_data() {
        QTest::addColumn<int>("variant");QTest::newRow("elements")<<0;QTest::newRow("pairs")<<1;QTest::newRow("time")<<2;
    }
    void elementPairAndTimeBudgetsCannotReportPass() {
        QFETCH(int,variant);auto b=board();b.tracks.append({{0,0},{200,0},10,1});pt::CopperAnalysisLimits limits;
        if (variant==0) limits.maximumElements=0;
        if (variant==1) limits.maximumPairChecks=0;
        if (variant==2) limits.maximumMilliseconds=0;
        const auto result=pt::analyzeCopper(b,netlist(),limits);QVERIFY(result.limitReached);QVERIFY(!result.coverageComplete);
        QCOMPARE(result.nets[0].state,pt::CopperNetState::Indeterminate);
    }
    void pairBudgetCountsOnlyAdmittedCandidates_data() {
        QTest::addColumn<int>("count");
        QTest::addColumn<int>("budget");
        QTest::newRow("negative") << 2 << -1;
        QTest::newRow("zero") << 2 << 0;
        QTest::newRow("exact") << 3 << 3;
        QTest::newRow("last-refused") << 3 << 2;
        QTest::newRow("default-within") << 707 << 250000;
        QTest::newRow("default-limit") << 708 << 250000;
    }
    void pairBudgetCountsOnlyAdmittedCandidates() {
        QFETCH(int,count); QFETCH(int,budget);
        auto b=board();
        for (int i=0;i<count;++i) b.fills.append({QRectF(500,i*30,10,10),1});
        pt::CopperAnalysisLimits limits;
        limits.maximumPairChecks=budget;
        const auto result=pt::analyzeCopper(b,netlist(),limits);
        const int pairs=count*(count-1)/2;
        const int admitted=qMin(pairs,qMax(0,budget));
        QCOMPARE(result.pairChecks,admitted);
        QCOMPARE(result.limitReached,admitted<pairs);
        QCOMPARE(result.coverageComplete,admitted==pairs);
        QCOMPARE(result.nets.first().state,admitted<pairs ? pt::CopperNetState::Indeterminate : pt::CopperNetState::Separated);
        QVERIFY(pt::copperAnalysisText(result).contains(QStringLiteral("候选比较：%1\n").arg(admitted)));
    }

    void overlappingCopperStillConsumesCandidateBudget() {
        auto b=board();
        for (int i=0;i<100;++i) b.fills.append({QRectF(-25,-5,250,10),1});
        pt::CopperAnalysisLimits limits;
        limits.maximumPairChecks=100*99/2+200;
        const auto complete=pt::analyzeCopper(b,netlist(),limits);
        QCOMPARE(complete.pairChecks,limits.maximumPairChecks);
        QVERIFY(complete.coverageComplete && !complete.limitReached);
        QCOMPARE(complete.nets.first().state,pt::CopperNetState::Connected);
        QCOMPARE(complete.nets.first().definiteGroups,1);
        QCOMPARE(complete.nets.first().possibleGroups,1);
        --limits.maximumPairChecks;
        const auto limited=pt::analyzeCopper(b,netlist(),limits);
        QCOMPARE(limited.pairChecks,limits.maximumPairChecks);
        QVERIFY(!limited.coverageComplete && limited.limitReached);
        QCOMPARE(limited.nets.first().state,pt::CopperNetState::Indeterminate);
    }

    void possibleGroupCanStillGainDefiniteContacts() {
        auto b=board();
        b.pads[0].center={1,40};
        b.pads[1].center={2,40};
        // 左端最小的填充先与两个焊盘相切，两个焊盘彼此仍须检出正面积重叠。
        b.fills.append({QRectF(-20,-20,40,40),1});
        auto n=netlist();
        const auto result=pt::analyzeCopper(b,n);
        QCOMPARE(result.pairChecks,3);
        QCOMPARE(result.nets.first().state,pt::CopperNetState::Connected);
        n.nets[0].nodes.removeLast();
        n.nets.append({QStringLiteral("B"),{{QStringLiteral("U2-1"),2}},2,{}});
        const auto split=pt::analyzeCopper(b,n);
        QCOMPARE(split.crossNetContacts.size(),1);
        QCOMPARE(split.crossNetContacts.first().pads,QList<qsizetype>({0,1}));
    }

    void tangentStacksKeepSeparateDefiniteGroups() {
        auto b=board(1,1,16);
        b.pads[1].center={0,40};
        for (int i=0;i<78;++i) {
            auto pad=b.pads.at(i%2);
            pad.name=QString::number(i+2);
            b.pads.append(pad);
        }
        pt::CopperAnalysisLimits limits;
        limits.maximumPairChecks=3160;
        const auto result=pt::analyzeCopper(b,netlist(),limits);
        QVERIFY(result.coverageComplete && !result.limitReached);
        QCOMPARE(result.pairChecks,3160);
        QCOMPARE(result.nets.first().definiteGroups,2);
        QCOMPARE(result.nets.first().possibleGroups,1);
        QCOMPARE(result.nets.first().state,pt::CopperNetState::Indeterminate);
        --limits.maximumPairChecks;
        const auto limited=pt::analyzeCopper(b,netlist(),limits);
        QVERIFY(!limited.coverageComplete && limited.limitReached);
        QCOMPARE(limited.pairChecks,3159);
        QCOMPARE(limited.nets.first().state,pt::CopperNetState::Indeterminate);
    }

    void numericalBandIsAppliedOncePerElement() {
        auto b=board();
        b.pads[1].center={40.00015,0};
        b.pads.append(b.pads.last());
        b.pads.last().center={-40.00015,0};
        b.pads.last().name=QStringLiteral("2");
        auto n=netlist();
        n.nets[0].nodes.append({QStringLiteral("U2-2"),3});
        const auto result=pt::analyzeCopper(b,n);
        QCOMPARE(result.pairChecks,2);
        QCOMPARE(result.nets.first().definiteGroups,3);
        QCOMPARE(result.nets.first().possibleGroups,1);
        QCOMPARE(result.nets.first().state,pt::CopperNetState::Indeterminate);
        b.pads[1].center={40.00025,0};
        const auto gap=pt::analyzeCopper(b,n);
        QCOMPARE(gap.pairChecks,1);
        QCOMPARE(gap.nets.first().possibleGroups,2);
        QCOMPARE(gap.nets.first().state,pt::CopperNetState::Separated);
    }

    void switchingNetworksPreservesReportBlocks() {
        auto b=std::make_shared<pt::BoardDocument>(board());
        auto n=std::make_shared<pt::Netlist>(netlist());
        for (int i=1;i<=500;++i) n->nets.append({QStringLiteral("OTHER-%1").arg(i),{},i+3,{}});
        b->embeddedNetlist=n;
        pt::NetlistBrowser browser;
        browser.setBoard(b);
        auto* view=browser.findChild<QPlainTextEdit*>(QStringLiteral("netlistDetails"));
        auto* list=browser.findChild<QListWidget*>(QStringLiteral("netlistNets"));
        auto* search=browser.findChild<QLineEdit*>(QStringLiteral("netlistSearch"));
        QVERIFY(view && list && search);
        QSignalSpy finished(&browser,&pt::NetlistBrowser::copperAnalysisFinished);
        browser.runCopperAnalysis();
        QTRY_COMPARE(finished.size(),1);
        const auto original=view->toPlainText();
        const auto start=original.indexOf(QStringLiteral("网络：A\n源行：1\n"));
        QVERIFY(start>20000);
        const auto prefix=original.left(start);
        const auto suffix=original.mid(original.indexOf(QStringLiteral("只读引脚归属映射")));
        view->moveCursor(QTextCursor::End);
        view->selectAll();
        QSignalSpy changes(view->document(),&QTextDocument::contentsChange);
        list->setCurrentRow(500);
        QVERIFY(view->toPlainText().startsWith(prefix+QStringLiteral("网络：OTHER-500\n源行：503\n")));
        QVERIFY(view->toPlainText().endsWith(suffix));
        QCOMPARE(view->textCursor().position(),0);
        QVERIFY(!view->textCursor().hasSelection());
        QCOMPARE(view->verticalScrollBar()->value(),0);
        search->setText(QStringLiteral("absent"));
        QCOMPARE(view->toPlainText(),prefix+suffix);
        search->clear();
        QCOMPARE(view->toPlainText(),original);
        QCOMPARE(finished.size(),1);
        QVERIFY(!changes.isEmpty());
        for (const auto& change:changes) {
            QVERIFY(change[0].toInt()>=start);
            QVERIFY(change[1].toInt()<256 && change[2].toInt()<256);
        }
        connect(view,&QPlainTextEdit::textChanged,&browser,[&]{browser.setBoard({});},Qt::SingleShotConnection);
        list->setCurrentRow(1);
        QVERIFY(!browser.netlist());
        QVERIFY(!view->toPlainText().contains(QStringLiteral("OTHER")));
        QVERIFY(!view->toPlainText().contains(QStringLiteral("当前工作文档修订")));
    }

    void nestedAnalysisFinishesOnlyAfterDetails_data() {
        QTest::addColumn<bool>("clear");
        QTest::newRow("keep") << false;
        QTest::newRow("clear") << true;
    }
    void nestedAnalysisFinishesOnlyAfterDetails() {
        QFETCH(bool,clear);
        auto b=std::make_shared<pt::BoardDocument>(board());
        auto n=std::make_shared<pt::Netlist>(netlist());
        n->nets.append({QStringLiteral("B"),{},3,{}});
        b->embeddedNetlist=n;
        pt::NetlistBrowser browser;
        browser.setBoard(b);
        auto* view=browser.findChild<QPlainTextEdit*>(QStringLiteral("netlistDetails"));
        auto* list=browser.findChild<QListWidget*>(QStringLiteral("netlistNets"));
        QVERIFY(view && list);
        QStringList published;
        connect(&browser,&pt::NetlistBrowser::copperAnalysisFinished,&browser,[&]{published.append(view->toPlainText());});
        bool drained=false;
        connect(view,&QPlainTextEdit::textChanged,&browser,[&]{
            browser.runCopperAnalysis();
            drained=QTest::qWaitFor([&]{return browser.findChildren<QFutureWatcherBase*>().isEmpty();});
            if (clear) browser.setBoard({});
        },Qt::SingleShotConnection);
        list->setCurrentRow(1);
        QVERIFY(drained);
        if (clear) {
            QVERIFY(published.isEmpty());
            QVERIFY(!view->toPlainText().contains(QStringLiteral("当前工作文档修订")));
        } else {
            QCOMPARE(published.size(),1);
            QVERIFY(published.first().contains(QStringLiteral("当前工作文档修订")));
            QCOMPARE(published.first(),view->toPlainText());
        }
    }

    void analysisKeepsOriginalOwner_data() {
        QTest::addColumn<QString>("stage");
        for (auto stage : {"start", "close", "finish", "details", "insert", "before-insert"})
            QTest::newRow(stage) << QString::fromLatin1(stage);
    }
    void analysisKeepsOriginalOwner() {
        QFETCH(QString,stage);
        auto first=std::make_shared<pt::BoardDocument>(board());
        first->workingRevision=10;
        first->embeddedNetlist=std::make_shared<pt::Netlist>(netlist());
        first->texts.append({{0,0},10,0,1,1,false,QStringLiteral("OLD")});
        auto next=std::make_shared<pt::BoardDocument>(board());
        next->workingRevision=11;
        next->embeddedNetlist=std::make_shared<pt::Netlist>(netlist());
        pt::NetlistBrowser browser;
        browser.setBoard(first);
        auto* button=browser.findChild<QPushButton*>(QStringLiteral("copperAnalyze"));
        auto* details=browser.findChild<QPlainTextEdit*>(QStringLiteral("netlistDetails"));
        auto* issues=browser.findChild<QListWidget*>(QStringLiteral("copperCoverageIssues"));
        auto* box=browser.findChild<QWidget*>(QStringLiteral("copperCoverageBox"));
        QVERIFY(button && details && issues && box);
        QSignalSpy finished(&browser,&pt::NetlistBrowser::copperAnalysisFinished);
        bool switched=false;
        const bool starting=stage=="start" || stage=="close";
        auto replace=[&] {
            if (switched) return;
            switched=true;
            if (stage=="close") browser.setBoard({});
            else browser.setBoard(next);
            if (!starting) browser.runCopperAnalysis();
        };
        if (!starting) browser.runCopperAnalysis();
        if (stage=="details") connect(details,&QPlainTextEdit::textChanged,&browser,replace,Qt::SingleShotConnection);
        else if (stage=="before-insert") connect(issues->model(),&QAbstractItemModel::rowsAboutToBeInserted,&browser,replace,Qt::SingleShotConnection);
        else if (stage=="insert") connect(issues->model(),&QAbstractItemModel::rowsInserted,&browser,replace,Qt::SingleShotConnection);
        else connect(&browser,&pt::NetlistBrowser::padsHighlighted,&browser,replace,Qt::SingleShotConnection);
        if (starting) {
            browser.runCopperAnalysis();
            QVERIFY(switched);
            QVERIFY(!browser.copperAnalysisRunning());
            QVERIFY(browser.findChildren<QFutureWatcherBase*>().isEmpty());
            if (stage=="close") {
                QVERIFY(!button->isEnabled());
                QVERIFY(!browser.netlist());
                browser.setBoard(next);
            }
            QVERIFY(button->isEnabled());
            QVERIFY(!details->toPlainText().contains(QStringLiteral("正在后台执行")));
            browser.runCopperAnalysis();
        }
        QTRY_VERIFY(switched);
        QTRY_VERIFY(browser.findChildren<QFutureWatcherBase*>().isEmpty());
        QCOMPARE(finished.size(),1);
        QVERIFY(!browser.copperAnalysisRunning() && button->isEnabled());
        QCOMPARE(browser.netlist(),next->embeddedNetlist.get());
        QCOMPARE(issues->count(),0);
        QVERIFY(box->isHidden());
        QVERIFY(details->toPlainText().contains(QStringLiteral("当前工作文档修订：11")));
        QVERIFY(!details->toPlainText().contains(QStringLiteral("OLD")));
    }

    void pendingAnalysisDoesNotMoveToAnotherBoard() {
        auto first=std::make_shared<pt::BoardDocument>(board());
        first->embeddedNetlist=std::make_shared<pt::Netlist>(netlist());
        for (int i=0;i<3;++i) first->texts.append({{0,0},10,0,1,1,false,QStringLiteral("OLD")});
        auto next=std::make_shared<pt::BoardDocument>(board());
        next->embeddedNetlist=first->embeddedNetlist;
        auto last=std::make_shared<pt::BoardDocument>(*next);
        last->workingRevision=92;
        pt::NetlistBrowser browser;
        browser.setBoard(first);
        auto* issues=browser.findChild<QListWidget*>(QStringLiteral("copperCoverageIssues"));
        auto* button=browser.findChild<QPushButton*>(QStringLiteral("copperAnalyze"));
        auto* details=browser.findChild<QPlainTextEdit*>(QStringLiteral("netlistDetails"));
        QVERIFY(issues && button && details);
        bool switched=false;
        QSignalSpy finished(&browser,&pt::NetlistBrowser::copperAnalysisFinished);
        connect(issues->model(),&QAbstractItemModel::rowsAboutToBeInserted,&browser,[&](const QModelIndex&,int row,int) {
            if (row!=1 || switched) return;
            switched=true;
            browser.setBoard(next);
            browser.runCopperAnalysis();
            browser.setBoard(last);
        });
        browser.runCopperAnalysis();
        QTRY_VERIFY(switched);
        QTRY_VERIFY(browser.findChildren<QFutureWatcherBase*>().isEmpty());
        QVERIFY(!browser.copperAnalysisRunning() && button->isEnabled());
        QCOMPARE(finished.size(),0);
        QCOMPARE(issues->count(),0);
        QVERIFY(!details->toPlainText().contains(QStringLiteral("当前工作文档修订")));
        browser.runCopperAnalysis();
        QTRY_COMPARE(finished.size(),1);
        QVERIFY(details->toPlainText().contains(QStringLiteral("当前工作文档修订：92")));
    }

    void literalNetNameDoesNotReplaceCopperCounts() {
        auto n=netlist(); n.nets.first().name=QStringLiteral("A%1%2");
        const auto text=pt::copperAnalysisText(pt::analyzeCopper(board(),n));
        QVERIFY(text.contains(QStringLiteral("A%1%2：")));
        QVERIFY(text.contains(QStringLiteral("有效焊盘 2；明确铜组 2 / 可能铜组 2")));
        auto b=std::make_shared<pt::BoardDocument>(board());
        n.filePath=QStringLiteral("board%1.pcb"); n.embedded=true;
        b->embeddedNetlist=std::make_shared<pt::Netlist>(n);
        pt::NetlistBrowser browser; browser.setBoard(b);
        auto* details=browser.findChild<QPlainTextEdit*>(QStringLiteral("netlistDetails"));
        auto* status=browser.findChild<QLabel*>(QStringLiteral("netlistStatus"));
        QVERIFY(details && status);
        QVERIFY(details->toPlainText().contains(QStringLiteral("网络：A%1%2\n源行：1")));
        QVERIFY(status->text().contains(QStringLiteral("board%1.pcb\n网络匹配 1 / 1")));
    }
    void textScopeAndLiteralDiagnostics_data() {
        QTest::addColumn<int>("layer"); QTest::addColumn<QString>("value"); QTest::addColumn<bool>("unknown");
        for (int layer=1;layer<=13;++layer) {
            const auto name=QByteArray::number(layer);
            QTest::newRow(name.constData()) << layer << QStringLiteral("F%1 %2 %3") << (layer<=6 || layer==9 || layer==10 || layer==13);
        }
        QTest::newRow("empty") << 1 << QString() << false;
        QTest::newRow("spaces") << 1 << QStringLiteral("  ") << true;
        QTest::newRow("unknown-byte") << 1 << QString(1,QChar::ReplacementCharacter) << true;
    }
    void textScopeAndLiteralDiagnostics() {
        QFETCH(int,layer); QFETCH(QString,value); QFETCH(bool,unknown);
        auto b=board(); b.texts.append({{0,0},100,1,5,layer,true,value,{31,0}});
        const auto result=pt::analyzeCopper(b,netlist());
        QCOMPARE(result.coverageComplete,!unknown); QCOMPARE(result.copperElements,2);
        QCOMPARE(result.nets[0].state,unknown?pt::CopperNetState::Indeterminate:pt::CopperNetState::Separated);
        QCOMPARE(result.coverageIssues.size(),unknown?1:0);
        if (unknown) {
            const auto& issue=result.coverageIssues.first();
            QCOMPARE(issue.source.line,31); QCOMPARE(issue.source.component,0);
            const auto report=pt::copperCoverageIssueText(issue);
            QVERIFY2(report.contains(QStringLiteral("「")+value+QStringLiteral("」")),qPrintable(report));
            QVERIFY(report.contains(QStringLiteral("层 %1；源行 31").arg(layer)));
        }
    }
    void coverageIssuesKeepPrimitiveAndSourceIdentity() {
        auto b=board();
        b.tracks.append({{0,0},{200,0},10,1,0,{21,0}});
        b.pads[1].shape=3;b.pads[1].source.line=32;
        b.vias.append({{0,100},40,0,{43,-1}});
        b.fills.append({QRectF(0,0,20,20),9,{54,-1}});
        b.arcs.append({{0,0},1000000,15,1,1,{65,0}});
        b.texts.append({{100,100},100,0,10,6,false,QStringLiteral("COPPER"),{76,1}});
        b.texts.append({{100,200},100,0,10,7,false,QStringLiteral("SILK"),{87,-1}});
        const auto result=pt::analyzeCopper(b,netlist());
        QVERIFY(!result.coverageComplete);QCOMPARE(result.coverageIssueCount,6);QCOMPARE(result.coverageIssues.size(),6);
        const pt::PrimitiveKind kinds[]{pt::PrimitiveKind::Track,pt::PrimitiveKind::Pad,pt::PrimitiveKind::Via,
                                       pt::PrimitiveKind::Fill,pt::PrimitiveKind::Arc,pt::PrimitiveKind::Text};
        const int layers[]{1,1,13,9,1,6};
        for (qsizetype i=0;i<result.coverageIssues.size();++i) {
            const auto& issue=result.coverageIssues[i];
            QCOMPARE(issue.primitive.kind,kinds[i]);QCOMPARE(issue.layer,layers[i]);
            QCOMPARE(issue.source.line,21+11*i);
            QCOMPARE(issue.primitive.index,i==1?1:0);
            QVERIFY(!issue.reason.isEmpty());
        }
        const auto& textIssue=result.coverageIssues.last();
        QCOMPARE(textIssue.source.component,1);QVERIFY(textIssue.object.contains(QStringLiteral("COPPER")));
        QVERIFY(pt::copperCoverageIssueText(textIssue).contains(QStringLiteral("源行 76")));
        QVERIFY(pt::copperAnalysisText(result).contains(QStringLiteral("覆盖诊断：6 条")));
    }
    void coverageIssueListIsBoundedWithoutDiscardingCount() {
        auto b=board();
        for (int i=0;i<205;++i) b.texts.append({{qreal(i),0},100,0,10,1,false,QString(500,QLatin1Char('X')),{100+i,-1}});
        const auto result=pt::analyzeCopper(b,netlist());
        QCOMPARE(result.coverageIssueCount,205);QCOMPARE(result.coverageIssues.size(),pt::maximumCopperCoverageIssues);
        QVERIFY(result.coverageIssues.first().object.size()<120);
        QVERIFY(pt::copperAnalysisText(result).contains(QStringLiteral("省略 5 条")));
        QCOMPARE(result.nets[0].state,pt::CopperNetState::Indeterminate);
    }
    void resourceDiagnosticsDoNotInventPrimitiveIdentity() {
        auto b=board();b.tracks.append({{0,0},{200,0},10,1,{}, {23,-1}});
        pt::CopperAnalysisLimits limits;limits.maximumElements=0;
        const auto elementLimit=pt::analyzeCopper(b,netlist(),limits);
        QCOMPARE(elementLimit.coverageIssues.size(),1);
        QCOMPARE(elementLimit.coverageIssues[0].primitive.kind,pt::PrimitiveKind::Track);
        QCOMPARE(elementLimit.coverageIssues[0].source.line,23);
        limits={};limits.maximumPairChecks=0;
        const auto pairLimit=pt::analyzeCopper(b,netlist(),limits);
        QCOMPARE(pairLimit.coverageIssues.size(),1);QCOMPARE(pairLimit.coverageIssues[0].primitive.index,-1);
        QCOMPARE(pairLimit.coverageIssues[0].source.line,0);
    }
    void coverageUiLocatesTextAndClearsStaleEntries() {
        QTemporaryDir dir;
        auto input=pcbBytes();input.replace("ENDPCB\n","FS\n100 100 100 0 10 6\nCOPPER\nENDPCB\n");
        const auto parsed=pt::LegacyPcbReader::parse(input);QVERIFY(parsed.succeeded());
        QFile pcb(dir.filePath(QStringLiteral("board.pcb")));QVERIFY(pcb.open(QIODevice::WriteOnly));pcb.write(input);pcb.close();
        QFile net(dir.filePath(QStringLiteral("fixture.net")));QVERIFY(net.open(QIODevice::WriteOnly));net.write(netBytes());net.close();
        pt::MainWindow window;window.show();window.activateWindow();QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.inspectFile(pcb.fileName()));
        auto* browser=window.findChild<pt::NetlistBrowser*>();QVERIFY(browser->loadFile(net.fileName()));
        auto* issues=browser->findChild<QListWidget*>(QStringLiteral("copperCoverageIssues"));QVERIFY(issues);
        auto* box=browser->findChild<QWidget*>(QStringLiteral("copperCoverageBox"));QVERIFY(box->isHidden());
        QSignalSpy finished(browser,&pt::NetlistBrowser::copperAnalysisFinished);
        browser->runCopperAnalysis();QTRY_COMPARE(finished.size(),1);
        QCOMPARE(issues->count(),1);QVERIFY(box->isVisible());
        QVERIFY(issues->item(0)->text().contains(QStringLiteral("COPPER")));
        const auto textSource=parsed.document->texts[0].source;
        QVERIFY(issues->item(0)->text().contains(QStringLiteral("源行 %1").arg(textSource.line)));
        auto* canvas=window.findChild<pt::BoardCanvas*>();canvas->setLayerVisible(6,false);canvas->setMeasurementMode(true);
        QVERIFY(QTest::qWaitForWindowActive(&window));issues->setCurrentRow(0);issues->setFocus();QTest::keyClick(issues,Qt::Key_Return);
        QTRY_VERIFY(canvas->selection().has_value());QCOMPARE(canvas->selection()->kind,pt::PrimitiveKind::Text);
        QCOMPARE(canvas->selection()->index,0);QVERIFY(!canvas->layerVisible(6));QVERIFY(!canvas->measurementMode());
        const auto selectedBounds=pt::primitiveBounds(*parsed.document,{pt::PrimitiveKind::Text,0});
        QVERIFY((canvas->boardToScreen(selectedBounds.center())-QPointF(canvas->rect().center())).manhattanLength()<1);
        auto* properties=window.findChild<QPlainTextEdit*>(QStringLiteral("selectionText"));
        QVERIFY(properties->toPlainText().contains(QStringLiteral("COPPER")));
        QVERIFY(!canvas->focusPrimitive({pt::PrimitiveKind::Text,999}));
        browser->runCopperAnalysis();QCOMPARE(issues->count(),0);QVERIFY(box->isHidden());
        browser->clearExternal();QTRY_VERIFY(!browser->copperAnalysisRunning());
        QCOMPARE(finished.size(),1);QCOMPARE(issues->count(),0);QVERIFY(box->isHidden());
        QVERIFY(browser->loadFile(net.fileName()));browser->runCopperAnalysis();QTRY_COMPARE(finished.size(),2);
        QCOMPARE(issues->count(),1);browser->setBoard(nullptr);QCOMPARE(issues->count(),0);QVERIFY(box->isHidden());
        QVERIFY(pcb.open(QIODevice::ReadOnly));QCOMPARE(pcb.readAll(),input);
    }
    void backgroundUiAndStaleResultProtection_data() {
        QTest::addColumn<bool>("useArc");
        QTest::newRow("straight") << false;QTest::newRow("arc") << true;
    }
    void backgroundUiAndStaleResultProtection() {
        QFETCH(bool,useArc);
        auto input=pcbBytes();
        if (useArc) input.replace("FT\n0 0 200 0 10 1\n","FA\n100 0 100 3 10 1\n");
        QTemporaryDir dir;QFile pcb(dir.filePath(QStringLiteral("board.pcb")));QVERIFY(pcb.open(QIODevice::WriteOnly));pcb.write(input);pcb.close();
        QFile net(dir.filePath(QStringLiteral("fixture.net")));QVERIFY(net.open(QIODevice::WriteOnly));net.write(netBytes());net.close();
        pt::MainWindow window;window.show();window.activateWindow();QVERIFY(QTest::qWaitForWindowExposed(&window));QVERIFY(window.inspectFile(pcb.fileName()));
        auto* browser=window.findChild<pt::NetlistBrowser*>();QVERIFY(browser->loadFile(net.fileName()));
        auto* button=browser->findChild<QPushButton*>(QStringLiteral("copperAnalyze"));QVERIFY(button->isEnabled());
        QSignalSpy finished(browser,&pt::NetlistBrowser::copperAnalysisFinished);
        QTest::mouseClick(button,Qt::LeftButton);QTRY_COMPARE(finished.size(),1);QVERIFY(!browser->copperAnalysisRunning());
        auto* text=browser->findChild<QPlainTextEdit*>(QStringLiteral("netlistDetails"));QVERIFY(text->isReadOnly());
        QVERIFY(text->toPlainText().contains(QStringLiteral("支持模型内已连接")));
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto* canvas=window.findChild<pt::BoardCanvas*>();canvas->setFocus();
        QTest::keyClick(canvas,Qt::Key_C,Qt::ControlModifier|Qt::AltModifier);QTRY_COMPARE(finished.size(),2);
        canvas->setFocus();QTest::keyClick(canvas,Qt::Key_N);
        auto* menu=window.findChild<QMenu*>(QStringLiteral("menu.N"));QTRY_VERIFY(menu->isVisible());
        QTest::keyClick(menu,Qt::Key_A);QTRY_COMPARE(finished.size(),3);
        auto* drc = window.findChild<QAction*>(QStringLiteral("netlist.drc"));
        QVERIFY(drc && drc->isEnabled());
        QVERIFY(!window.findChild<QAction*>(QStringLiteral("file.save"))->isEnabled());
        const auto report = pt::checkDesign(*window.editSession().document(),browser->netlist());
        QVERIFY(report.unresolved > 0);
        QVERIFY(report.text().contains(QStringLiteral("未取得单一闭合")));
        QVERIFY(!window.editSession().dirty());
        browser->runCopperAnalysis();browser->setBoard(nullptr);QTRY_VERIFY(!browser->copperAnalysisRunning());
        QCOMPARE(finished.size(),3);QVERIFY(!text->toPlainText().contains(QStringLiteral("支持模型内已连接")));
        QVERIFY(pcb.open(QIODevice::ReadOnly));QCOMPARE(pcb.readAll(),input);
    }
    void longPadsBridgeWithoutNetAssignment_data() {
        QTest::addColumn<int>("height"); QTest::addColumn<int>("middle"); QTest::addColumn<bool>("text");
        for (int height:{99,100,101,120}) for (int middle:{0,1,2}) for (bool text:{false,true})
            QTest::newRow(qPrintable(QStringLiteral("h%1-mid%2-text%3").arg(height).arg(middle).arg(text))) << height << middle << text;
    }
    void longPadsBridgeWithoutNetAssignment() {
        QFETCH(int,height); QFETCH(int,middle); QFETCH(bool,text);
        QByteArray pcb="PCB FILE 4\nCOMP\nU1\nTEST\nV\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2\n";
        for (int pin:{1,2,3}) {
            if (pin==2 && middle==0) continue;
            pcb+="CP\n0 "+QByteArray::number((pin-2)*100)+" 62 "+QByteArray::number(height)+" 1 30 1 13\n"+QByteArray::number(pin)+'\n';
        }
        pcb+="ENDCOMP\n";
        if (text) pcb+="FS\n900 900 10 0 1 1\nX\n";
        const QByteArray shared=middle==2 ? "U1-2\n" : "";
        pcb+="NETDEF\nA\n(\nU1-1\n"+shared+")\nNETDEF\nB\n(\nU1-3\n"+shared+")\nENDPCB\n";
        const auto parsed=pt::LegacyPcbReader::parse(pcb); QVERIFY2(parsed.succeeded(),qPrintable(parsed.error));
        const auto analysis=pt::analyzeCopper(*parsed.document,*parsed.document->embeddedNetlist);
        QCOMPARE(analysis.coverageComplete,!text); QVERIFY(!analysis.limitReached);
        QCOMPARE(analysis.copperElements,middle ? 3 : 2);
        for (const auto& net:analysis.nets) {
            QCOMPARE(net.padCount,1); QCOMPARE(net.state,pt::CopperNetState::Indeterminate);
        }
        // 两端中心相距 200，明确或可能的跨网路径都只能经过中间盘。
        QCOMPARE(analysis.crossNetContacts.size(),middle && height>100 ? 1 : 0);
        QCOMPARE(analysis.uncertainCrossNetContacts.size(),middle && height==100 ? 1 : 0);
        if (middle && height>=100) {
            const auto& group=height==100 ? analysis.uncertainCrossNetContacts.first() : analysis.crossNetContacts.first();
            QCOMPARE(group.pads,QList<qsizetype>({0,2})); QCOMPARE(group.padNets,QStringList({"A","B"}));
            QCOMPARE(group.identities,QStringList({"U1-1","U1-3"}));
        }
    }
    void mixedCrossNetGroupsKeepIndependentEvidence() {
        const auto parsed=pt::LegacyPcbReader::parse(crossNetBoard(1997,98));
        QVERIFY(parsed.document && parsed.document->embeddedNetlist);
        const auto& b=*parsed.document;
        auto n=*b.embeddedNetlist;
        // 两个明确组各含一对跨网焊盘，组间仅存在可能路径。
        n.nets[0].nodes.swapItemsAt(0,1);
        std::swap(n.nets[0].nodes[0],n.nets[1].nodes[0]);
        const auto mixed=pt::analyzeCopper(b,n);
        QCOMPARE(mixed.crossNetContacts.size(),2);
        QCOMPARE(mixed.crossNetContacts[0].pads,QList<qsizetype>({0,2}));
        QCOMPARE(mixed.crossNetContacts[1].pads,QList<qsizetype>({1,3}));
        QCOMPARE(mixed.uncertainCrossNetContacts.size(),1);
        QCOMPARE(mixed.uncertainCrossNetContacts.first().padNets,QStringList({"Z","Z","A","A"}));
        n.nets[0].nodes.append(n.nets[0].nodes.first());
        const auto repeated=pt::analyzeCopper(b,n);
        QCOMPARE(repeated.uncertainCrossNetContacts.first().pads,QList<qsizetype>({0,1,2,3}));
        n.nets[1].nodes.append(n.nets[0].nodes.first());
        const auto conflict=pt::analyzeCopper(b,n);
        QCOMPARE(conflict.crossNetContacts.size(),1);
        QCOMPARE(conflict.uncertainCrossNetContacts.size(),1);
        QCOMPARE(conflict.uncertainCrossNetContacts.first().pads,QList<qsizetype>({0,2,3}));
        n.nets[1].name=n.nets[0].name;
        const auto ambiguous=pt::analyzeCopper(b,n);
        QVERIFY(ambiguous.crossNetContacts.isEmpty()); QVERIFY(ambiguous.uncertainCrossNetContacts.isEmpty());
        QCOMPARE(ambiguous.nets.first().state,pt::CopperNetState::Indeterminate);
    }
    void uncertainCrossNetReportInWindow() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        QFile file(dir.filePath(QStringLiteral("oblique.pcb")));
        const auto input=crossNetBoard(1997,98);
        QVERIFY(file.open(QIODevice::WriteOnly)); QCOMPARE(file.write(input),input.size()); file.close();
        pt::MainWindow window; window.show(); QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.inspectFile(file.fileName()));
        auto* browser=window.findChild<pt::NetlistBrowser*>(); QVERIFY(browser);
        auto* button=browser->findChild<QPushButton*>(QStringLiteral("copperAnalyze")); QVERIFY(button && button->isEnabled());
        auto* details=browser->findChild<QPlainTextEdit*>(QStringLiteral("netlistDetails")); QVERIFY(details);
        QSignalSpy done(browser,&pt::NetlistBrowser::copperAnalysisFinished);
        QTest::mouseClick(button,Qt::LeftButton); QTRY_COMPARE(done.size(),1);
        const auto text=details->toPlainText();
        QVERIFY(text.contains(QStringLiteral("明确跨网接触候选 0 组，跨网接触无法确定 1 组")));
        QVERIFY(text.contains(QStringLiteral("A、Z；焊盘 [网络]：U1-1 [Z], U2-1 [A], U3-1 [Z], U4-1 [A]")));
        browser->setBoard(nullptr);
        QVERIFY(!details->toPlainText().contains(QStringLiteral("跨网接触无法确定")));
    }
    void padStackStopsAtElementLimit() {
        const auto parsed=pt::LegacyPcbReader::parse("PCB FILE 4\nFP\n0 0 60 60 1 20 2 9\nX\n"
            "FP\n0 0 60 60 1 20 2 13\nY\nFV\n80 0 60 20\nFV\n160 0 60 20\nENDPCB\n");
        QVERIFY(parsed.succeeded());
        pt::CopperAnalysisLimits limits; limits.maximumElements=2;
        const auto result=pt::analyzeCopper(*parsed.document,pt::Netlist{},limits);
        QVERIFY(result.limitReached); QVERIFY(!result.coverageComplete);
        QCOMPARE(result.modeledPadsAndVias.size(),2);
        QVERIFY((result.modeledPadsAndVias[0]==pt::PrimitiveId{pt::PrimitiveKind::Pad,1}));
        QVERIFY((result.modeledPadsAndVias[1]==pt::PrimitiveId{pt::PrimitiveKind::Via,0}));
    }
    void padStackCli_data() {
        QTest::addColumn<int>("layer"); QTest::addColumn<int>("flags"); QTest::addColumn<int>("drill");
        QTest::addColumn<int>("modeled"); QTest::addColumn<int>("code");
        QTest::newRow("single") << 1 << 0 << 20 << 1 << 2;
        QTest::newRow("other-signal") << 6 << 1 << 20 << 1 << 2;
        QTest::newRow("bridge") << 13 << 1 << 20 << 1 << 0;
        QTest::newRow("flagged-bridge") << 13 << 2 << 20 << 1 << 3;
        QTest::newRow("flagged-single") << 1 << 255 << 20 << 1 << 3;
        QTest::newRow("plane-nine") << 9 << 2 << 20 << 0 << 3;
        QTest::newRow("plane-ten") << 10 << 255 << 20 << 0 << 3;
        QTest::newRow("overlay") << 7 << 2 << 20 << 0 << 2;
        QTest::newRow("no-hole") << 13 << 2 << 0 << 0 << 3;
        QTest::newRow("no-ring") << 13 << 2 << 60 << 0 << 3;
        QTest::newRow("via") << 0 << 0 << 20 << 1 << 0;
        QTest::newRow("solid-via") << 0 << 0 << 0 << 0 << 3;
        QTest::newRow("via-no-ring") << 0 << 0 << 60 << 0 << 3;
    }
    void padStackCli() {
        QFETCH(int,layer); QFETCH(int,flags); QFETCH(int,drill); QFETCH(int,modeled); QFETCH(int,code);
        const QByteArray bridge=layer ? "FP\n0 0 60 60 1 "+QByteArray::number(drill)+" "+QByteArray::number(flags)+" "+QByteArray::number(layer)+"\nX\n"
                                      : "FV\n0 0 60 "+QByteArray::number(drill)+"\n";
        const QByteArray bytes="PCB FILE 4\nCOMP\nU1\nDIP\nV\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2\n"
            "CP\n-20 0 6 6 1 0 1 1\n1\nCP\n20 0 6 6 1 0 1 6\n2\nENDCOMP\n"+bridge+"NETDEF\nA\n(\nU1-1\nU1-2\n)\nENDPCB\n";
        QTemporaryDir dir; QVERIFY(dir.isValid()); QFile file(dir.filePath("stack.pcb"));
        QVERIFY(file.open(QIODevice::WriteOnly)); QCOMPARE(file.write(bytes),bytes.size()); file.close();
        const auto exe=QStandardPaths::findExecutable("pt-copper-check",{QCoreApplication::applicationDirPath()});
        QVERIFY(!exe.isEmpty()); QProcess process; process.start(exe,{file.fileName()});
        QVERIFY(process.waitForFinished(15000)); QCOMPARE(process.exitCode(),code);
        const auto report=QJsonDocument::fromJson(process.readAllStandardOutput()).object();
        QCOMPARE(report["modeled_copper_elements"].toInt(),2+modeled);
        const auto nets=report["nets"].toArray(); QCOMPARE(nets.size(),1);
        const int groups=modeled && (!layer || layer==13) ? 1 : 2;
        QCOMPARE(nets.first().toObject()["definite_groups"].toInt(),groups);
        QCOMPARE(nets.first().toObject()["possible_groups"].toInt(),groups);
        const auto stacks=report["pad_stacks"].toArray(); QCOMPARE(stacks.size(),3);
        const QJsonObject expected{{"layer",layer ? QJsonValue(layer) : QJsonValue(QJsonValue::Null)},
            {"plane_flags",layer ? QJsonValue(flags) : QJsonValue(QJsonValue::Null)},
            {"kind",layer ? "pad" : "via"},{"drilled",drill>0},{"input_count",1},{"modeled_count",modeled}};
        QVERIFY(stacks.contains(expected));
    }

    void crossNetEnvelopeCli_data() {
        QTest::addColumn<int>("dx"); QTest::addColumn<int>("dy"); QTest::addColumn<int>("layer");
        QTest::addColumn<int>("code"); QTest::addColumn<int>("definite"); QTest::addColumn<int>("uncertain");
        QTest::newRow("overlap") << 1977 << 98 << 1 << 2 << 1 << 0;
        QTest::newRow("oblique") << 1997 << 98 << 1 << 3 << 0 << 1;
        QTest::newRow("tangent") << 2000 << 0 << 1 << 3 << 0 << 1;
        QTest::newRow("envelope-gap") << 2001 << 0 << 1 << 3 << 0 << 1;
        QTest::newRow("clear") << 2005 << 98 << 1 << 0 << 0 << 0;
        QTest::newRow("other-layer") << 1977 << 98 << 6 << 0 << 0 << 0;
    }
    void crossNetEnvelopeCli() {
        QFETCH(int,dx); QFETCH(int,dy); QFETCH(int,layer);
        QFETCH(int,code); QFETCH(int,definite); QFETCH(int,uncertain);
        QTemporaryDir dir; QVERIFY(dir.isValid());
        QFile file(dir.filePath(QStringLiteral("contact.pcb")));
        const auto bytes=crossNetBoard(dx,dy,layer);
        QVERIFY(file.open(QIODevice::WriteOnly)); QCOMPARE(file.write(bytes),bytes.size()); file.close();
        const auto executable=QStandardPaths::findExecutable(QStringLiteral("pt-copper-check"),{QCoreApplication::applicationDirPath()});
        QVERIFY(!executable.isEmpty());
        QProcess process; process.start(executable,{file.fileName()}); QVERIFY(process.waitForFinished(15000));
        QCOMPARE(process.exitCode(),code);
        const auto report=QJsonDocument::fromJson(process.readAllStandardOutput()).object();
        QCOMPARE(report["connected"].toInt(),2); QCOMPARE(report["indeterminate"].toInt(-1),0);
        const auto nets=report["nets"].toArray(); QCOMPARE(nets.size(),2);
        QCOMPARE(nets[0].toObject()["source_line"].toInt(),47);
        QCOMPARE(nets[1].toObject()["source_line"].toInt(),53);
        QVERIFY(report["coverage_complete"].toBool());
        QCOMPARE(report["cross_net_contact_groups"].toInt(-1),definite);
        QCOMPARE(report["uncertain_cross_net_groups"].toInt(-1),uncertain);
        QCOMPARE(report["cross_net_contacts"].toArray().size(),definite);
        QCOMPARE(report["uncertain_cross_net_contacts"].toArray().size(),uncertain);
        if (definite || uncertain) {
            const auto group=report[definite?"cross_net_contacts":"uncertain_cross_net_contacts"].toArray().first().toObject();
            QCOMPARE(group["nets"].toArray(),QJsonArray({"A","Z"}));
            QCOMPARE(group["pad_numbers_1_based"].toArray(),QJsonArray({1,2,3,4}));
            QCOMPARE(group["pad_identities"].toArray(),QJsonArray({"U1-1","U2-1","U3-1","U4-1"}));
            QCOMPARE(group["pad_nets"].toArray(),QJsonArray({"Z","A","Z","A"}));
        }
        QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(),bytes);
    }
    void cliReportsModelStateAndInvalidInputs() {
        QTemporaryDir dir;QFile pcb(dir.filePath(QStringLiteral("board.pcb")));QVERIFY(pcb.open(QIODevice::WriteOnly));pcb.write(pcbBytes());pcb.close();
        QFile net(dir.filePath(QStringLiteral("fixture.net")));QVERIFY(net.open(QIODevice::WriteOnly));net.write(netBytes());net.close();
        const auto executable=QStandardPaths::findExecutable(QStringLiteral("pt-copper-check"),{QCoreApplication::applicationDirPath()});QVERIFY(!executable.isEmpty());
        QProcess process;process.start(executable,{pcb.fileName(),net.fileName()});QVERIFY(process.waitForFinished(15000));QCOMPARE(process.exitCode(),0);
        const auto report=QJsonDocument::fromJson(process.readAllStandardOutput());QVERIFY(report.isObject());QCOMPARE(report.object().value(QStringLiteral("connected")).toInt(),1);
        QCOMPARE(report.object().value(QStringLiteral("nets")).toArray().size(),1);
        QVERIFY(report.object().contains(QStringLiteral("modeled_copper_elements")));
        QVERIFY(report.object().value(QStringLiteral("limitations")).isArray());
        QVERIFY(report.object().value(QStringLiteral("cross_net_contacts")).isArray());
        QVERIFY(pcb.open(QIODevice::WriteOnly));
        auto extendedBytes=pcbBytes();extendedBytes.replace("0 0 200 0 10 1\n","0 0 200 0 10 1 0\n");
        QCOMPARE(pcb.write(extendedBytes),extendedBytes.size());pcb.close();
        process.start(executable,{pcb.fileName(),net.fileName()});QVERIFY(process.waitForFinished(15000));QCOMPARE(process.exitCode(),3);
        const auto extendedReport=QJsonDocument::fromJson(process.readAllStandardOutput()).object();
        QVERIFY(!extendedReport.value(QStringLiteral("coverage_complete")).toBool());
        QCOMPARE(extendedReport.value(QStringLiteral("connected")).toInt(),0);
        QCOMPARE(extendedReport.value(QStringLiteral("indeterminate")).toInt(),1);
        QCOMPARE(extendedReport.value(QStringLiteral("coverage_issue_count")).toInt(),1);
        QCOMPARE(extendedReport.value(QStringLiteral("coverage_issues_omitted")).toInt(),0);
        const auto trackIssue=extendedReport.value(QStringLiteral("coverage_issues")).toArray().first().toObject();
        QCOMPARE(trackIssue.value(QStringLiteral("kind")).toString(),QStringLiteral("track"));
        QCOMPARE(trackIssue.value(QStringLiteral("primitive_number_1_based")).toInt(),1);
        QCOMPARE(trackIssue.value(QStringLiteral("source_line")).toInt(),24);
        QCOMPARE(trackIssue.value(QStringLiteral("layer")).toInt(),1);
        QVERIFY(pcb.open(QIODevice::WriteOnly));auto bytes=pcbBytes();bytes.replace("FT\n0 0 200 0 10 1\n","");pcb.write(bytes);pcb.close();
        process.start(executable,{pcb.fileName(),net.fileName()});QVERIFY(process.waitForFinished(15000));QCOMPARE(process.exitCode(),2);
        QVERIFY(pcb.open(QIODevice::WriteOnly));bytes.replace("ENDPCB\n","FA\n100 0 100 15 10 1\nENDPCB\n");pcb.write(bytes);pcb.close();
        process.start(executable,{pcb.fileName(),net.fileName()});QVERIFY(process.waitForFinished(15000));QCOMPARE(process.exitCode(),0);
        const auto arcReport=QJsonDocument::fromJson(process.readAllStandardOutput()).object();
        QVERIFY(arcReport.value(QStringLiteral("coverage_complete")).toBool());
        QCOMPARE(arcReport.value(QStringLiteral("connected")).toInt(),1);
        QVERIFY(pcb.open(QIODevice::WriteOnly));bytes.replace("ENDPCB\n","FS\n0 0 100 0 10 1\nUNKNOWN\nENDPCB\n");pcb.write(bytes);pcb.close();
        process.start(executable,{pcb.fileName(),net.fileName()});QVERIFY(process.waitForFinished(15000));QCOMPARE(process.exitCode(),3);
        const auto textReport=QJsonDocument::fromJson(process.readAllStandardOutput()).object();
        const auto textIssue=textReport.value(QStringLiteral("coverage_issues")).toArray().first().toObject();
        QCOMPARE(textIssue.value(QStringLiteral("kind")).toString(),QStringLiteral("text"));
        QVERIFY(textIssue.value(QStringLiteral("object")).toString().contains(QStringLiteral("UNKNOWN")));
        QVERIFY(textIssue.value(QStringLiteral("source_line")).toInt()>0);
        process.start(executable,{pcb.fileName()});QVERIFY(process.waitForFinished(15000));QCOMPARE(process.exitCode(),1);
    }
};
QTEST_MAIN(CopperTests)
#include "CopperTests.moc"

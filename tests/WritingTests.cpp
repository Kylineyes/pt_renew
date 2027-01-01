#include "FileDialogTestEnvironment.h"
#include "application/BoardEditSession.h"
#include "application/BoardAutomation.h"
#include "application/StudioBoard.h"
#include "application/ComponentMovePreflight.h"
#include "io/LegacyNetlistReader.h"
#include "application/TrackCreationPolicy.h"
#include "io/LegacyPcbReader.h"
#include "io/LegacyPcbWriter.h"
#include "ui/BoardCanvas.h"
#include "ui/MainWindow.h"
#include <QAction>
#include <QApplication>
#include <QCryptographicHash>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QLineEdit>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest/QTest>
#include <limits>
#include <algorithm>
#include <array>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace {
QByteArray fixture() {
    return "PCB FILE 4\r\n\r\n FT \r\n\t+00100  100\t400 500  10\t1  +0042 \r\n"
        "FT\n600 100 900 100 12 6\n"
        "FP\r\n100 100 60 80 1 20 1 13\r\nPin\r\n"
        "FV\n300 400 40 20\nFA\n100 100 50 5 10 7\nFF\n30 40 10 20 6\n"
        "FS\n100 200 60 17 10 7\nOpaque \x82\n"
        "COMP\nU1\nDIP\nValue\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2\n"
        "CT\n0 0 100 0 10 1\nCP\n100 100 60 60 1 20 1 13\n1\nENDCOMP\n"
        "NETDEF\nGND\n[\nmetadata untouched\n]\n(\nU1-1\n)\nENDPCB\r\n\x1a \t\r\n";
}
bool write(const QString& path, const QByteArray& bytes) { QFile file(path); return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size(); }
QByteArray read(const QString& path) { QFile file(path); if (!file.open(QIODevice::ReadOnly)) return {}; return file.readAll(); }
QAction* action(pt::MainWindow& window, const char* id) { return window.findChild<QAction*>(QString::fromLatin1(id)); }
void screenshot(QWidget& widget, const QString& name) {
    const auto directory = qEnvironmentVariable("PT_TEST_SCREENSHOT_DIR");
    if (directory.isEmpty()) return;
    QVERIFY(QDir().mkpath(directory));
    QVERIFY(widget.grab().save(QDir(directory).filePath(name)));
}
}

class WritingTests final : public QObject {
    Q_OBJECT
private slots:
    void mixedCopyHistory() {
        using K=pt::PrimitiveKind;
        const QByteArray frame="PCB FILE 4\r\nFT\n0 0 4000 0 8 11\nFT\n4000 0 4000 1200 8 11\n"
            "FT\n4000 1200 0 1200 8 11\nFT\n0 1200 0 0 8 11\n";
        const QByteArray removed="FT\n100 1000 400 1000 12 6\n";
        const auto part=[](int x,const QByteArray& name) {
            const auto n=QByteArray::number(x);
            return " COMP \n"+name+"\r\nDIP\nU01\n"+n+" +0350 50 17 6 8\r\n"+n+" 600 50 0 6 7\n"+n+" 450 1 2 2\n"
                "CP\r\n"+n+" 450 80 80 1 30 0 13\n1\r\nCT\n"+n+" 550 "+QByteArray::number(x+75)+" 550 10 7 0\n"
                "CS\n"+n+" 700 40 0 5 7\nU01\nENDCOMP\r\n";
        };
        const auto group=[&](int x,const QByteArray& name) {
            const auto n=[&](int dx){ return QByteArray::number(x+dx); };
            return " FT \n"+n(100)+"  +0300 "+n(400)+" 300 012 1 01\r\n"+part(x+700,name)
                +"FF\r\n"+n(400)+" 800 "+n(200)+" 700 8\nFT\n"+n(200)+" 550 "+n(350)+" 550 8 6\n";
        };
        const QByteArray tail="ENDPCB\r\n\x1a \t\r\n";
        const auto source=group(0,"U01"),other=part(3700,"u02"),pending=part(3300,"u03");
        const auto original=frame+removed+source+other+pending+tail;
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(original).document);
        QVERIFY(s.document() && s.deleteTrack({K::Track,4},s.revision()));
        QVERIFY(s.removeIsolatedComponent(s.revision(),2));
        const auto prefix=s.document();
        const pt::MixedBlock selection{{{K::Track,6},{K::Fill,0},{K::Track,4}},{0}};
        QString error;
        const auto rev=s.revision();
        QVERIFY2(s.copyMixedBlock(selection,rev,2,{1000,0},nullptr,&error,pt::BoardEditSession::Intent::Preview),qPrintable(error));
        QVERIFY(!s.lastPlacedBlock() && s.document()==prefix && s.deletedItemCount()==2);
        QVERIFY2(s.copyMixedBlock(selection,rev,2,{1000,0},nullptr,&error),qPrintable(error));
        QCOMPARE(s.revision(),rev+1);
        QCOMPARE(s.document()->sourceBytes,original);
        QCOMPARE(s.document()->components.last().designator,QStringLiteral("U05"));
        QCOMPARE(s.document()->components.last().commentLabel.position,QPointF(2700,350));
        const auto batch=group(1000,"U04")+group(2000,"U05");
        const auto candidate=frame+source+other+batch+tail;
        QTemporaryDir dir;
        const auto save=[&](const QString& name){return pt::LegacyPcbWriter::saveRecordCopy(dir.filePath(name),s,s.revision()).bytes;};
        QCOMPARE(save("batch.pcb"),candidate);
        QList<pt::TrackIdentity> created;
        for (const auto& t : s.document()->tracks) if (t.identity.kind==pt::TrackIdentity::Kind::Created) {
            if (!created.isEmpty()) QVERIFY(created.last().value<t.identity.value);
            created.append(t.identity);
        }
        QCOMPARE(created.size(),6);
        QVERIFY(s.lastPlacedBlock() && s.lastPlacedBlock()->count==2);
        QVERIFY(s.restoreDeleted(s.revision(),2));
        QCOMPARE(save("restored.pcb"),frame+removed+source+other+pending+batch+tail);
        QCOMPARE(s.document()->tracks.last().identity,created.last());
        const auto last=s.lastMixedGroup();
        QCOMPARE(last.components,QList<qsizetype>{4});
        QCOMPARE(last.free.size(),3);
        QVERIFY(s.removeIsolatedComponent(s.revision(),4) && !s.lastPlacedBlock());
        QVERIFY(s.restoreDeleted(s.revision(),1) && s.lastMixedGroup()==last);
        QVERIFY(s.undo() && s.undo() && s.undo() && s.undo());
        QVERIFY(!s.lastPlacedBlock() && s.deletedItemCount()==2);
        s.markSaved();
        pt::Netlist net;
        QVERIFY(!s.componentNetworkMatches(&net,true));
        QVERIFY(!s.copyMixedBlock(selection,s.revision(),1,{1000,0},&net));
        QVERIFY(!s.copyMixedBlock(selection,s.revision(),3,{1000,0},nullptr)); // 第三份被底板元件挡住。
        QVERIFY(!s.dirty() && s.canRedo() && s.deletedItemCount()==2 && !s.lastPlacedBlock());
        QVERIFY(s.redo());
        QCOMPARE(save("redo.pcb"),candidate);
        QCOMPARE(s.document()->tracks.last().identity,created.last());
        QVERIFY(s.undo() && s.copyMixedBlock(selection,s.revision(),1,{1000,0},nullptr));
        QVERIFY(!s.canRedo() && s.lastPlacedBlock()->count==1 && s.document()->tracks.last().identity.value>created.last().value);
        QVERIFY(s.copyMixedBlock(s.lastMixedGroup(),s.revision(),1,{1000,0},nullptr));
        QCOMPARE(save("branch.pcb"),candidate);
        const auto prior=s.lastMixedGroup();
        QVERIFY(s.addLand(s.revision(),{{900,900},60,60,1,20},true) && s.lastPlacedLand() && !s.lastPlacedBlock());
        QVERIFY(s.undo() && s.lastMixedGroup()==prior && !s.lastPlacedLand());
        s.reset(pt::LegacyPcbReader::parse(candidate).document);
        QVERIFY(!s.lastPlacedBlock() && s.lastMixedGroup().isEmpty() && !s.deletedItemCount());
    }

    void mixedCopyComponents() {
        const QByteArray frame="PCB FILE 4\nFT\n0 0 2400 0 8 11\nFT\n2400 0 2400 1200 8 11\n"
            "FT\n2400 1200 0 1200 8 11\nFT\n0 1200 0 0 8 11\n";
        const auto part=[](const QByteArray& name,int x) {
            const auto n=QByteArray::number(x);
            return "COMP\n"+name+"\nP\nX\n"+n+" 400 60 0 6 7\n"+n+" 600 100 0 8 7\n"+n+" 400 1 2 2\n"
                "CP\n"+n+" 400 80 80 1 30 0 13\n1\nENDCOMP\n";
        };
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(frame+part("u1",200)+part("U2",550)+"ENDPCB\n").document);
        QString why;
        const pt::MixedBlock reverse{{},{1,0}};
        QVERIFY2(s.copyMixedBlock(reverse,s.revision(),2,{750,0},nullptr,&why),qPrintable(why));
        const QStringList names{"u1","U2","u3","U4","u5","U6"};
        for (int i=0;i<names.size();++i) {
            QCOMPARE(s.document()->components.at(i).designator,names.at(i));
            QCOMPARE(s.document()->texts.at(i).value,names.at(i));
            QCOMPARE(s.document()->pads.at(i).source.component,i);
            QCOMPARE(s.document()->pads.at(i).center,QPointF(200+(i%2)*350+(i/2)*750,400));
        }
        // 位号进位后字框变长；若仍用源位号预检，距右边 180 mil 的副本会被错误放行。
        s.reset(pt::LegacyPcbReader::parse(frame+part("R9",200)+"ENDPCB\n").document);
        const auto rev=s.revision();
        QVERIFY(!s.copyMixedBlock({{},{0}},rev,1,{2020,0},nullptr,&why));
        QVERIFY(!s.canUndo() && why.contains("板边"));
        QVERIFY2(s.copyMixedBlock({{},{0}},rev,1,{1980,0},nullptr,&why),qPrintable(why));
        QCOMPARE(s.document()->texts.last().value,QStringLiteral("R10"));
    }

    void mixedCopyLimits() {
        using K=pt::PrimitiveKind;
        const QByteArray frame="PCB FILE 4\nFT\n0 0 4000 0 8 11\nFT\n4000 0 4000 1200 8 11\n"
            "FT\n4000 1200 0 1200 8 11\nFT\n0 1200 0 0 8 11\n";
        const QByteArray part="COMP\nR1\nP\nX\n300 300 50 0 5 7\n300 400 50 0 5 7\n300 300 2 2 2\n"
            "CP\n300 300 80 80 1 30 0 13\n1\nENDCOMP\n";
        const QByteArray pair="FV\n300 700 60 20\nFP\n700 700 60 60 1 0 0 6\nA\n";
        const pt::MixedBlock both{{{K::Via,0},{K::Pad,1}},{0}};
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(frame+part+pair+"ENDPCB\n").document);
        const auto rev=s.revision();
        QVERIFY(s.document() && s.canSelectMixedBlock(rev,nullptr));
        const auto original=s.document();
        for (int n : {-1,0,1001,std::numeric_limits<int>::max(),512}) QVERIFY(!s.copyMixedBlock(both,rev,n,{1000,0},nullptr));
        for (double x : {0.,0.5,400.,200.,1000001.,2147483647.,-2147483648.,std::numeric_limits<double>::infinity(),
                         std::numeric_limits<double>::quiet_NaN()}) QVERIFY(!s.copyMixedBlock(both,rev,2,{x,0},nullptr));
        QVERIFY(!s.copyMixedBlock(both,rev-1,1,{1000,0},nullptr));
        for (const auto id : {pt::PrimitiveId{K::Pad,0},{K::Via,0},{K::Via,-1},{K::Track,0},{K::Arc,0}}) {
            auto bad=both; bad.free.append(id);
            QVERIFY(!s.copyMixedBlock(bad,rev,1,{1000,0},nullptr));
        }
        auto bad=both; bad.partialComponent=true;
        QVERIFY(!s.copyMixedBlock(bad,rev,1,{1000,0},nullptr));
        bad=both; bad.components.append(0);
        QVERIFY(!s.copyMixedBlock(bad,rev,1,{1000,0},nullptr));
        QVERIFY(!s.canUndo() && !s.dirty() && s.document()==original && !s.lastPlacedBlock());
        QString why;
        QVERIFY2(s.copyMixedBlock(both,rev,2,{1000,0},nullptr,&why),qPrintable(why));
        for (auto name : {"R-1","12","R 1","ABCDEFGHIJKLMNOP","R999999999999999","R999999999999998"}) {
            s.reset(pt::LegacyPcbReader::parse(frame+QByteArray(part).replace("R1",name)+"ENDPCB\n").document);
            QVERIFY(s.document() && !s.copyMixedBlock({{},{0}},s.revision(),2,{1000,0},nullptr,&why));
            QVERIFY(why.contains("位号") && !s.canUndo());
        }
        const auto hidden=QByteArray(part).replace("300 300 50","999500 300 50");
        s.reset(pt::LegacyPcbReader::parse(frame+hidden+"ENDPCB\n").document);
        QVERIFY(!s.copyMixedBlock({{},{0}},s.revision(),2,{300,0},nullptr,&why) && why.contains("隐藏"));
        const QByteArray fills="FF\n100 100 200 200 7\n";
        s.reset(pt::LegacyPcbReader::parse(frame+fills.repeated(2042)+"ENDPCB\n").document);
        const pt::MixedBlock fill{{{K::Fill,0}},{}};
        QVERIFY(!s.copyMixedBlock(fill,s.revision(),3,{300,0},nullptr,&why) && why.contains("2048"));
        QVERIFY(s.copyMixedBlock(fill,s.revision(),2,{300,0},nullptr));
        QByteArray full=frame+fills+"ENDPCB\n\x1a";
        full.append(QByteArray(2*1024*1024-full.size(),' '));
        s.reset(pt::LegacyPcbReader::parse(full).document);
        QVERIFY(s.document() && !s.copyMixedBlock(fill,s.revision(),1,{300,0},nullptr,&why));
        QVERIFY(why.contains("2 MiB") && !s.canUndo());
    }

    void mixedBlockHistory() {
        using K=pt::PrimitiveKind;
        const QByteArray frame="PCB FILE 4\nFT\n0 0 2000 0 8 11\nFT\n2000 0 2000 1200 8 11\n"
            "FT\n2000 1200 0 1200 8 11\nFT\n0 1200 0 0 8 11\n";
        const QByteArray deleted="FT\n300 1000 1200 1000 8 6\n";
        const QByteArray source=" FT \n+0200  +0300 400 300 012 1 01\r\nFT\n600 300 800 300 12 6\n"
            "FS\r\n250  500 60 17 6 7\nENDPCB\nFF\n450 850 150 700 8\nFF\n450 850 150 700 8\n";
        const QByteArray moved=" FT \n600  +0300 800 300 012 1 01\r\nFT\n1000 300 1200 300 12 6\n"
            "FS\r\n650  500 60 17 6 7\nENDPCB\nFF\n450 850 150 700 8\nFF\n850 850 550 700 8\n";
        const QByteArray tail="ENDPCB\r\n\x1a \t";
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(frame+deleted+source+tail).document);
        QVERIFY(s.document());
        const auto identity=s.document()->tracks.last().identity;
        QVERIFY(s.deleteTrack({K::Track,4},s.revision()));
        const auto prefix=s.document();
        const pt::MixedBlock group{{{K::Track,5},{K::Fill,1},{K::Text,0},{K::Track,4}},{}};
        QString error;
        const auto move=[&](QPointF delta,pt::BoardEditSession::Intent intent=pt::BoardEditSession::Intent::Commit) {
            return s.moveMixedBlock(group,s.revision(),delta,nullptr,&error,intent);
        };
        // A 整段移到同批 B 的原位。先移 A 会误报跨层冲突；两个完整快照都合法。
        QVERIFY2(move({400,0},pt::BoardEditSession::Intent::Preview),qPrintable(error));
        QCOMPARE(s.document(),prefix);
        QVERIFY2(move({400,0}),qPrintable(error));
        QTemporaryDir dir;
        const auto save=[&](const QString& name){ return pt::LegacyPcbWriter::saveRecordCopy(dir.filePath(name),s,s.revision()).bytes; };
        QCOMPARE(save("shifted.pcb"),frame+moved+tail);
        QCOMPARE(s.document()->tracks.last().identity,identity);
        QCOMPARE(s.deletedItemCount(),1);
        QVERIFY(s.undo() && !s.hasRecordEdits() && s.canRedo());
        QCOMPARE(s.document()->tracks.at(4).source.line,prefix->tracks.at(4).source.line);
        s.markSaved();
        const auto rev=s.revision();
        pt::Netlist external;
        QVERIFY(!s.canSelectMixedBlock(rev,&external) && !s.componentNetworkMatches(&external,true));
        QVERIFY(!s.moveMixedBlock(group,rev,{400,0},&external) && !s.moveMixedBlock(group,rev-1,{400,0},nullptr));
        for (const auto x : {0.0,0.5,2000001.0,-2000001.0,std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity()})
            QVERIFY(!move({x,0}));
        for (const pt::PrimitiveId id : {pt::PrimitiveId{K::Track,0},{K::Track,4},{K::Via,-1},{K::Arc,30}}) {
            auto bad=group;
            bad.free.append(id);
            QVERIFY(!s.moveMixedBlock(bad,rev,{400,0},nullptr));
        }
        QVERIFY(!s.moveMixedBlock({},rev,{400,0},nullptr));
        QVERIFY(!s.dirty() && s.canRedo() && s.revision()==rev && s.deletedItemCount()==1);
        QVERIFY(s.redo() && s.restoreDeleted(s.revision(),1));
        QCOMPARE(save("restored.pcb"),frame+deleted+moved+tail);
        QVERIFY(s.undo() && s.undo() && !s.dirty());
        QVERIFY(move({200,0}) && !s.canRedo() && s.dirty() && s.deletedItemCount()==1);
        QVERIFY(s.restoreDeleted(s.revision(),1) && s.addBoardTrack(s.revision(),{100,150},{350,150},3,10));
        const auto created=s.document()->tracks.last().identity;
        const pt::MixedBlock added{{{K::Track,7},{K::Text,0}},{}};
        QVERIFY(s.moveMixedBlock(added,s.revision(),{300,0},nullptr));
        QCOMPARE(s.document()->tracks.last().identity,created);
        QVERIFY(s.deleteTrack({K::Track,7},s.revision()) && s.restoreDeleted(s.revision(),1));
        QCOMPARE(s.document()->tracks.last().identity,created);
        QCOMPARE(s.document()->tracks.last().start,QPointF(400,150));
        const auto final=save("final.pcb");
        QVERIFY(!final.isEmpty());
        while (s.canUndo()) QVERIFY(s.undo());
        while (s.canRedo()) QVERIFY(s.redo());
        QCOMPARE(save("replayed.pcb"),final);
    }

    void mixedBlockClearance_data() {
        QTest::addColumn<QByteArray>("obstacle");
        QTest::addColumn<int>("dy");
        QTest::addColumn<bool>("allowed");
        QTest::newRow("cross-source") << QByteArray("FT\n500 100 500 300 8 6\n") << 400 << false;
        QTest::newRow("cross-target") << QByteArray("FT\n500 500 500 700 8 6\n") << 400 << false;
        QTest::newRow("other-layer-9") << QByteArray("FT\n500 619 900 619 8 3\n") << 400 << false;
        QTest::newRow("other-layer-10") << QByteArray("FT\n500 620 900 620 8 3\n") << 400 << true;
        QTest::newRow("via") << QByteArray("FV\n450 600 60 30\n") << 400 << false;
        QTest::newRow("pad") << QByteArray("FP\n500 600 50 80 1 0 0 6\nP\n") << 400 << false;
        QTest::newRow("arc") << QByteArray("FA\n600 700 100 15 6 2\n") << 400 << false;
        QTest::newRow("copper") << QByteArray("FF\n580 500 600 700 6\n") << 400 << false;
        QTest::newRow("keepout") << QByteArray("FF\n580 500 600 700 12\n") << 400 << false;
        QTest::newRow("edge-9") << QByteArray() << -185 << false;
        QTest::newRow("edge-10") << QByteArray() << -184 << true;
        QTest::newRow("silk-edge") << QByteArray() << 500 << false;
        QTest::newRow("silk-inside") << QByteArray() << 499 << true;
        QTest::newRow("netdef") << QByteArray("NETDEF\nGND\n(\nU1-1\n)\n") << 400 << false;
    }

    void mixedBlockClearance() {
        QFETCH(QByteArray,obstacle);
        QFETCH(int,dy);
        QFETCH(bool,allowed);
        const QByteArray frame="PCB FILE 4\nFT\n0 0 2000 0 8 11\nFT\n2000 0 2000 1000 8 11\n"
            "FT\n2000 1000 0 1000 8 11\nFT\n0 1000 0 0 8 11\n";
        const auto bytes=frame+"FT\n200 200 1000 200 12 1\nFF\n500 350 700 500 8\n"+obstacle+"ENDPCB\n";
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(bytes).document);
        QVERIFY(s.document());
        using K=pt::PrimitiveKind;
        const pt::MixedBlock group{{{K::Fill,0},{K::Track,4}},{}};
        QVERIFY(s.moveTrack({K::Track,4},s.revision(),{0,10}) && s.undo());
        const auto original=s.document();
        const auto rev=s.revision();
        QString error;
        for (const auto intent : {pt::BoardEditSession::Intent::Preview,pt::BoardEditSession::Intent::Commit}) {
            QCOMPARE(s.moveMixedBlock(group,rev,{0,qreal(dy)},nullptr,&error,intent),allowed);
            QCOMPARE(error.isEmpty(),allowed);
            if (!allowed || intent==pt::BoardEditSession::Intent::Preview) {
                QCOMPARE(s.document(),original);
                QVERIFY(s.canRedo() && !s.dirty() && !s.canUndo() && s.revision()==rev);
            } else {
                QCOMPARE(s.document()->tracks.at(4).start,QPointF(200,200+dy));
                QCOMPARE(s.document()->fills.first().rectangle.bottom(),500+dy);
                QVERIFY(!s.canRedo() && s.undo() && !s.dirty());
            }
        }
    }

    void mixedCopyClearance_data() { mixedBlockClearance_data(); }
    void mixedCopyClearance() {
        QFETCH(QByteArray,obstacle);
        QFETCH(int,dy);
        QFETCH(bool,allowed);
        const QByteArray frame="PCB FILE 4\nFT\n0 0 2000 0 8 11\nFT\n2000 0 2000 1000 8 11\n"
            "FT\n2000 1000 0 1000 8 11\nFT\n0 1000 0 0 8 11\n";
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(frame+"FT\n200 200 1000 200 12 1\nFF\n500 350 700 500 8\n"+obstacle+"ENDPCB\n").document);
        const auto before=s.document();
        QVERIFY(before);
        const auto rev=s.revision();
        using K=pt::PrimitiveKind;
        const pt::MixedBlock group{{{K::Track,4},{K::Fill,0}},{}};
        QString why;
        for (const auto intent : {pt::BoardEditSession::Intent::Preview,pt::BoardEditSession::Intent::Commit}) {
            QCOMPARE(s.copyMixedBlock(group,rev,1,{0,qreal(dy)},nullptr,&why,intent),allowed);
            QCOMPARE(why.isEmpty(),allowed);
            if (!allowed || intent==pt::BoardEditSession::Intent::Preview)
                QVERIFY(s.document()==before && s.revision()==rev && !s.canUndo() && !s.lastPlacedBlock());
            else {
                QCOMPARE(s.document()->tracks.at(4).start,QPointF(200,200));
                QCOMPARE(s.document()->tracks.last().start,QPointF(200,200+dy));
                QVERIFY(s.lastPlacedBlock() && s.undo() && !s.dirty());
            }
        }
    }

    void mixedBlockConcave() {
        const QByteArray frame="PCB FILE 4\nFT\n0 0 2000 0 8 11\nFT\n2000 0 2000 1000 8 11\n"
            "FT\n2000 1000 1200 1000 8 11\nFT\n1200 1000 1200 500 8 11\nFT\n1200 500 800 500 8 11\n"
            "FT\n800 500 800 1000 8 11\nFT\n800 1000 0 1000 8 11\nFT\n0 1000 0 0 8 11\n";
        const QByteArray records="FT\n400 200 1600 200 20 2\nFA\n40 300 100 1 10 8\nENDPCB\n";
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(frame+records).document);
        using K=pt::PrimitiveKind;
        const pt::MixedBlock block{{{K::Arc,0},{K::Track,8}},{}};
        QString why;
        for (const auto dy : {400,281}) { // 两端仍在板内，中间穿过凹口或只剩 9 mil。
            QVERIFY(!s.moveMixedBlock(block,s.revision(),{0,qreal(dy)},nullptr,&why));
            QVERIFY2(why.contains("板边"),qPrintable(why));
            QVERIFY(!s.canUndo());
        }
        // 丝印只画第一象限，左侧空的半圆不应造成误拒。
        QVERIFY2(s.moveMixedBlock(block,s.revision(),{0,280},nullptr,&why),qPrintable(why));
        QVERIFY(s.undo());
        QVERIFY(s.deleteTrack({K::Track,1},s.revision()));
        const auto broken=s.document();
        QVERIFY(!s.moveMixedBlock({{{K::Arc,0}},{}},s.revision(),{0,10},nullptr,&why));
        QCOMPARE(s.document(),broken);
        QVERIFY(s.canRedo()==false && s.deletedItemCount()==1);
    }

    void mixedBlockRestrictions() {
        const QByteArray frame="PCB FILE 4\nFT\n0 0 2000 0 8 11\nFT\n2000 0 2000 1000 8 11\n"
            "FT\n2000 1000 0 1000 8 11\nFT\n0 1000 0 0 8 11\n";
        using K=pt::PrimitiveKind;
        const QByteArray prefix=frame+"FF\n150 100 250 170 7\n";
        const QByteArray part="COMP\nU7\nPAIR\nFA\n999999 180 60 0 6 7\n1010 300 60 0 6 7\n1100 200 2 2 2\n"
            "CP\n1100 200 80 80 1 30 0 13\n1\n";
        const auto reject=[&](QByteArray records,pt::MixedBlock bad) {
            pt::BoardEditSession s;
            s.reset(pt::LegacyPcbReader::parse(prefix+records+"ENDPCB\n").document);
            const auto original=s.document();
            QVERIFY(original);
            bad.free.append({K::Fill,0});
            QString error;
            QVERIFY(!s.moveMixedBlock(bad,s.revision(),{100,0},nullptr,&error));
            QVERIFY(!error.isEmpty() && !s.dirty() && !s.canUndo() && s.document()==original);
        };
        reject("FT\n200 400 500 400 12 1 42\n",{{{K::Track,4}},{}});
        reject("FV\n500 300 50 41\n",{{{K::Via,0}},{}});
        reject("FP\n500 300 60 60 1 20 1 13\nP\n",{{{K::Pad,0}},{}});
        reject("FA\n200 200 50 1 6 1\n",{{{K::Arc,0}},{}});
        reject("FF\n700 700 800 800 12\n",{{{K::Fill,1}},{}});
        reject("FT\n200 400 500 400 12 1\nFV\n400 400 60 20\n",{{{K::Track,4},{K::Via,0}},{}});
        reject(part+"ENDCOMP\n",{{{K::Pad,0}},{}});
        reject(part+"ENDCOMP\n",{{},{0}}); // 隐藏标注也不能溢出。
        auto normal=part;
        normal.replace("999999","1000");
        reject(normal+"CT\n1100 200 1250 200 12 1\nENDCOMP\n",{{},{0}});
        reject(normal+"ENDCOMP\nFT\n1100 200 1400 200 12 1\n",{{},{0}});
        reject(normal+"ENDCOMP\n",{{},{0,0}});
        reject(normal+"ENDCOMP\n",{{},{-1}});
    }

    void mixedRestoreBytes() {
        const QByteArray frame="PCB FILE 4\nFT\n0 0 2000 0 8 11\nFT\n2000 0 2000 1000 8 11\n"
            "FT\n2000 1000 0 1000 8 11\nFT\n0 1000 0 0 8 11\n";
        const QByteArray a=" FT \r\n+0300  500 1400 500 012 1 01\n",b="FT\n300 700 1400 700 12 1\n";
        const QByteArray pad="FP\n300 200 080 60 2 0 0 6\nP\n",via="FV\r\n700 200 60 20\n";
        const QByteArray arc="FA\n500  +0800 090 9 08 7\n",fill="FF\n900 800 700 650 8\n";
        const QByteArray text="FS\n900 400 60 17 6 7\nENDPCB\n",gap=" \r\n\n",tail="ENDPCB\r\n\x1a \t";
        const QByteArray part="COMP\nU7\r\nPAIR\nFA\n1000 180 60 0 6 7\n1010 300 60 0 6 7\n1100 200 1 1 2\n"
            "CT\r\n1000 140 1550 140 8 8\nCP\n+01100 200 80 80 1 30 0 13\n1\nCP\n1400 200 80 80 1 30 0 13\n2\nENDCOMP\r\n";
        const auto original=frame+a+gap+text+pad+arc+via+part+gap+b+fill+text+gap+tail;
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(original).document);
        QVERIFY(s.document());
        using K=pt::PrimitiveKind;
        const pt::PrimitiveId line{K::Track,4};
        const auto id=s.document()->tracks.last().identity;
        QVERIFY(s.moveTrack(line,s.revision(),{0,-50}));
        QVERIFY(s.deleteTrack(line,s.revision()));
        QVERIFY(s.moveTrack({K::Track,5},s.revision(),{100,50}));
        QVERIFY(s.removeArtwork(s.revision(),{K::Text,0}));
        QCOMPARE(s.document()->tracks.last().identity,id);
        QVERIFY(s.removeLand(s.revision(),{K::Pad,0}));
        QVERIFY(s.removeIsolatedComponent(s.revision(),0));
        QVERIFY(s.removeArtwork(s.revision(),{K::Arc,0}));
        QVERIFY(s.removeLand(s.revision(),{K::Via,0}));
        QVERIFY(s.removeArtwork(s.revision(),{K::Fill,0}));
        QVERIFY(s.changeTrackWidth(line,s.revision(),9));
        QVERIFY(s.addBoardTrack(s.revision(),{1550,500},{1800,500},6,14));
        const auto fresh=s.document()->tracks.last().identity;
        QVERIFY(fresh.kind==pt::TrackIdentity::Kind::Created);
        QVERIFY(s.deleteTrack({K::Track,5},s.revision()));
        QVERIFY(s.addArtwork(s.revision(),pt::Fill{{50,50,40,40},7}));
        const QByteArray added="FT\r\n1550 500 1800 500 14 6\r\n",extra="FF\r\n50 50 90 90 7\r\n";
        QCOMPARE(s.deletedItemCount(),8);
        QCOMPARE(s.deletedTrackCount(),2);
        const auto rows=s.recentDeletedItems(8);
        QCOMPARE(rows.size(),8);
        QCOMPARE(rows.first().identity,fresh);
        QVERIFY(rows.at(4).description.contains("U7") && rows.at(4).layers.contains(8) && rows.at(4).layers.contains(13));
        QTemporaryDir dir;
        const auto save=[&](const QString& name) {
            return pt::LegacyPcbWriter::saveRecordCopy(dir.filePath(name),s,s.revision()).bytes;
        };
        const QByteArray moved="FT\n400 750 1500 750 9 1\n";
        const auto stripped=frame+gap+gap+moved+text+gap+extra+tail;
        QCOMPARE(save("before.pcb"),stripped);
        s.markSaved();
        const auto revision=s.revision();
        QVERIFY(!s.restoreDeleted(revision-1,8) && !s.restoreDeleted(revision,0) && !s.restoreDeleted(revision,9));
        QVERIFY(!s.restoreTracks(revision,2));
        QVERIFY(s.restoreDeleted(revision,3));
        QCOMPARE(save("three.pcb"),frame+gap+via+gap+moved+fill+text+gap+added+extra+tail);
        QCOMPARE(s.deletedItemCount(),5);
        QVERIFY(s.undo() && !s.dirty() && s.redo());
        QVERIFY(s.restoreDeleted(s.revision(),5));
        const auto expected=frame+" FT \r\n+0300  450 1400 450 012 1 01\n"+gap+text+pad+arc+via+part+gap+moved+fill+text+gap+added+extra+tail;
        QCOMPARE(save("all.pcb"),expected);
        QCOMPARE(s.document()->tracks.at(6).identity,id);
        QCOMPARE(s.document()->tracks.last().identity,fresh);
        QCOMPARE(s.document()->tracks.at(5).identity,s.original()->tracks.at(5).identity);
        QVERIFY(!s.deletedItemCount() && !s.deletedTrackCount());
        QVERIFY(s.undo() && s.undo() && !s.dirty());
        QCOMPARE(save("undo.pcb"),stripped);
        QVERIFY(s.restoreDeleted(s.revision(),8) && !s.canRedo());
        QCOMPARE(save("branch.pcb"),expected);
        QVERIFY(s.lastPlacedArtwork() && std::holds_alternative<pt::Fill>(*s.lastPlacedArtwork()));
        QVERIFY(s.deleteTrack({K::Track,7},s.revision()));
        QVERIFY(s.restoreDeleted(s.revision(),1));
        QCOMPARE(s.document()->tracks.last().identity,fresh);
        QCOMPARE(save("again.pcb"),expected);
        while (s.canUndo()) QVERIFY(s.undo());
        QCOMPARE(s.deletedItemCount(),0);
        while (s.canRedo()) QVERIFY(s.redo());
        QCOMPARE(save("redo.pcb"),expected);
        s.reset(pt::LegacyPcbReader::parse(read(dir.filePath("redo.pcb"))).document);
        QVERIFY(s.document() && s.document()->components.size()==1 && !s.deletedItemCount() && !s.canUndo());
    }

    void mixedRestoreIdentity() {
        const QByteArray head="PCB FILE 4\n",tail="ENDPCB\n",a="FS\r\n100 200 60 0 6 7\nDUP\n";
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(head+a+a+tail).document);
        const auto same=s.document()->texts.first();
        const auto drop=[&](qsizetype i) { return s.removeArtwork(s.revision(),{pt::PrimitiveKind::Text,i}); };
        QVERIFY(drop(1) && drop(0));
        QVERIFY(s.addArtwork(s.revision(),same) && s.addArtwork(s.revision(),same));
        QVERIFY(drop(0) && drop(0));
        const auto keys=s.recentDeletedItems(4);
        QCOMPARE(keys.size(),4);
        QVERIFY(keys[0].identity.value>keys[1].identity.value);
        QCOMPARE(keys[2].identity,pt::TrackIdentity::loaded(2));
        QCOMPARE(keys[3].identity,pt::TrackIdentity::loaded(5));
        QVERIFY(s.restoreDeleted(s.revision(),3));
        QVERIFY(drop(1));
        QCOMPARE(s.recentDeletedItems(1).first().identity,keys[1].identity);
        QVERIFY(s.undo() && s.undo() && s.undo() && s.undo() && s.undo());
        QVERIFY(s.addArtwork(s.revision(),same) && drop(1));
        QVERIFY(!s.canRedo() && s.recentDeletedItems(1).first().identity.value>keys[0].identity.value);
        QVERIFY(s.restoreDeleted(s.revision(),3));
        QCOMPARE(s.document()->texts.size(),4);
        QVERIFY(s.repeatArtwork(s.revision(),1,{10,0}));
        QCOMPARE(s.document()->texts.last().position,QPointF(110,200));
    }

    void restoreTrackClearance_data() {
        QTest::addColumn<QByteArray>("companion");
        QTest::addColumn<bool>("signalFirst");
        QTest::addColumn<int>("gap");
        QTest::addColumn<bool>("allowed");
        const QByteArray top="FT\n200 700 900 700 8 7\n",bottom="FT\n200 700 900 700 8 8\n";
        const QByteArray text="FS\r\n400 700 50 0 6 8\nMARK\n";
        QTest::newRow("silk-9") << top << true << 9 << false;
        QTest::newRow("silk-10") << bottom << false << 10 << true;
        QTest::newRow("silk-edge") << QByteArray("FT\n200 4 900 4 8 7\n") << false << 10 << false;
        QTest::newRow("signal-pair") << QByteArray("FT\n200 200 900 200 8 6\n") << false << 10 << false;
        QTest::newRow("prefix-9") << text << true << 9 << false;
        QTest::newRow("prefix-10") << text << true << 10 << true;
        QTest::newRow("record-9") << text << false << 9 << false;
        QTest::newRow("record-10") << text << false << 10 << true;
        QTest::newRow("record-pad") << text << false << 100 << false;
    }

    void restoreTrackClearance() {
        QFETCH(QByteArray,companion);
        QFETCH(bool,signalFirst);
        QFETCH(int,gap);
        QFETCH(bool,allowed);
        using K=pt::PrimitiveKind;
        const QByteArray frame="PCB FILE 4\nFT\n0 0 2000 0 8 11\nFT\n2000 0 2000 1000 8 11\n"
            "FT\n2000 1000 0 1000 8 11\nFT\n0 1000 0 0 8 11\n";
        const QByteArray a="FT\r\n+0016  200 1000 200 012 1 0\r\n",b="FT\n100 400 1100 400 12 1\n",tail="ENDPCB\r\n\x1a";
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(frame+a+b+companion+tail).document);
        QVERIFY(s.document());
        const bool records=companion.startsWith("FS");
        const pt::PrimitiveId line{K::Track,4};
        if (signalFirst) QVERIFY(s.deleteTrack(line,s.revision()));
        if (records) QVERIFY(s.removeArtwork(s.revision(),{K::Text,0}));
        else QVERIFY(s.deleteTrack({K::Track,signalFirst ? 5 : 6},s.revision()));
        if (!signalFirst) QVERIFY(s.deleteTrack(line,s.revision()));
        QCOMPARE(s.hasRecordEdits(),records);
        // A、B 均宽 12，中心线差 12 + gap；9 mil 拒绝，正好 10 mil 放行。
        const int y=212+gap;
        QVERIFY(s.moveTrack(line,s.revision(),{0,qreal(y-400)}));
        if (gap==100) QVERIFY(s.addLand(s.revision(),pt::Pad{{300,200},60,60,1,20,0,13,"P"},false));
        s.markSaved();
        QVERIFY(s.moveTrack(line,s.revision(),{0,25}) && s.undo());
        const auto before=s.document();
        const auto rev=s.revision();
        const auto removed=s.recentDeletedItems(2);
        QCOMPARE(removed.size(),2);
        QString reason;
        QCOMPARE(s.restoreDeleted(rev,2,&reason),allowed);
        if (!allowed) {
            QVERIFY(!reason.isEmpty() && s.document()==before && s.revision()==rev && s.canRedo() && !s.dirty());
            QCOMPARE(s.deletedItemCount(),2);
            const auto retained=s.recentDeletedItems(2);
            QCOMPARE(retained.size(),2);
            for (int i=0;i<2;++i) QCOMPARE(retained[i].identity,removed[i].identity);
            if (gap==100) QVERIFY(s.lastPlacedLand() && s.lastPlacedLand()->pad.name=="P");
            QVERIFY(s.redo() && s.undo() && !s.dirty());
            return;
        }
        QVERIFY(s.revision()==rev+1 && !s.deletedItemCount() && !s.canRedo() && s.dirty());
        QCOMPARE(s.document()->tracks.at(4).identity,s.original()->tracks.at(4).identity);
        QCOMPARE(s.document()->tracks.at(5).identity,s.original()->tracks.at(5).identity);
        QVERIFY(s.undo() && !s.dirty() && s.deletedItemCount()==2 && s.redo());
        QTemporaryDir dir;
        const auto path=dir.filePath("copy.pcb");
        const auto saved=records ? pt::LegacyPcbWriter::saveRecordCopy(path,s,s.revision())
                                 : pt::LegacyPcbWriter::saveAs(path,*s.original(),*s.document(),s.trackEdits());
        QVERIFY2(saved.succeeded(),qPrintable(saved.error));
        QCOMPARE(read(path),frame+a+QByteArray(b).replace("400",QByteArray::number(y))+companion+tail);
    }

    void restoreBorderCandidates() {
        using K=pt::PrimitiveKind;
        const QByteArray frame="PCB FILE 4\nFT\n0 0 2000 0 8 11\nFT\n2000 0 2000 1000 8 11\n"
            "FT\n2000 1000 0 1000 8 11\nFT\n0 1000 0 0 8 11\n";
        const auto bytes=frame+"FT\n16 200 1000 200 12 1\nFT\n200 700 900 700 8 7\nENDPCB\n";
        pt::BoardEditSession s;
        const auto reject=[&](int count) {
            const auto board=s.document();
            const auto pending=s.deletedItemCount();
            QString reason;
            QVERIFY(!s.restoreTracks(s.revision(),count,&reason));
            QVERIFY(reason.contains("板") && board==s.document() && s.deletedItemCount()==pending);
        };
        s.reset(pt::LegacyPcbReader::parse(bytes).document);
        for (int n=0;n<4;++n) QVERIFY(s.deleteTrack({K::Track,0},s.revision()));
        QVERIFY(s.deleteTrack({K::Track,0},s.revision()));
        reject(1); // 板框全删不能降级成无框简单板。
        reject(4); // 只还三条边，仍不成环。
        QVERIFY(s.restoreTracks(s.revision(),5));
        QCOMPARE(pt::LegacyPcbWriter::prepare(*s.original(),*s.document()).bytes,bytes);
        QVERIFY(s.undo() && s.deletedItemCount()==5 && s.redo() && !s.deletedItemCount());

        s.reset(pt::LegacyPcbReader::parse(bytes).document);
        QVERIFY(s.deleteTrack({K::Track,5},s.revision()) && s.deleteTrack({K::Track,4},s.revision()));
        QVERIFY(s.moveTrack({K::Track,0},s.revision(),{1,0}));
        reject(2); // 原始板框虽完整，候选已断开。
        for (int i=1;i<4;++i) QVERIFY(s.moveTrack({K::Track,i},s.revision(),{1,0}));
        reject(2); // 整框右移 1，A 外框改距板边 9 mil。
        for (int i=0;i<4;++i) QVERIFY(s.moveTrack({K::Track,i},s.revision(),{-1,0}));
        QVERIFY(s.restoreTracks(s.revision(),2));
        QCOMPARE(pt::LegacyPcbWriter::prepare(*s.original(),*s.document()).bytes,bytes);

        s.reset(pt::LegacyPcbReader::parse(bytes).document);
        QVERIFY(s.deleteTrack({K::Track,3},s.revision()));
        QVERIFY(s.moveTrack({K::Track,3},s.revision(),{-1,0}));
        reject(1); // 仅补边也须复核期间移到边缘的存活信号线。
        QVERIFY(s.undo() && s.restoreTracks(s.revision(),1));
        QCOMPARE(pt::LegacyPcbWriter::prepare(*s.original(),*s.document()).bytes,bytes);
    }

    void mixedRestoreGuards() {
        const QByteArray frame="PCB FILE 4\nFT\n0 0 2000 0 8 11\nFT\n2000 0 2000 1000 8 11\n"
            "FT\n2000 1000 0 1000 8 11\nFT\n0 1000 0 0 8 11\n";
        const QByteArray tail="ENDPCB\n";
        pt::BoardEditSession s;
        using K=pt::PrimitiveKind;
        s.reset(pt::LegacyPcbReader::parse(frame+"FV\n300 300 60 20\nFS\n500 200 60 0 6 7\nY\n"+tail).document);
        QVERIFY(s.removeLand(s.revision(),{K::Via,0}) && s.removeArtwork(s.revision(),{K::Text,0}));
        QVERIFY(s.addLand(s.revision(),pt::Pad{{369,300},60,60,1,20,0,13,"P"},false));
        s.markSaved();
        QVERIFY(s.repeatLand(s.revision(),1,{200,0}) && s.undo());
        const auto snapshot=s.document();
        QString error;
        QVERIFY(!s.restoreDeleted(s.revision(),2,&error));
        QVERIFY(error.contains("10 mil") && !s.dirty() && s.canRedo() && s.deletedItemCount()==2);
        QCOMPARE(s.document(),snapshot);
        QVERIFY(s.restoreDeleted(s.revision(),1) && !s.canRedo());
        QVERIFY(!s.restoreDeleted(s.revision(),1) && s.lastPlacedLand());
        QVERIFY(s.undo() && s.undo() && s.restoreDeleted(s.revision(),2));
        for (const auto& bytes : {"FF\n0 20 150 50 7\n","FA\n1000000 400 100 15 10 8\n","FS\n-10 200 60 0 6 7\nX\n"}) {
            s.reset(pt::LegacyPcbReader::parse(frame+bytes+tail).document);
            const auto k=bytes[1]=='F' ? K::Fill : bytes[1]=='A' ? K::Arc : K::Text;
            QVERIFY(s.removeArtwork(s.revision(),{k,0}));
            QVERIFY(!s.restoreDeleted(s.revision(),1) && s.deletedItemCount()==1 && s.undo());
        }
        s.reset(pt::LegacyPcbReader::parse("PCB FILE 4\nFV\n1000000 0 60 20\nENDPCB\n").document);
        QVERIFY(s.removeLand(s.revision(),{K::Via,0}));
        QVERIFY(!s.restoreDeleted(s.revision(),1) && s.deletedItemCount()==1);
        s.reset(pt::LegacyPcbReader::parse(frame+"FT\n10 400 1000 400 12 1\n"+tail).document);
        QVERIFY(s.deleteTrack({K::Track,4},s.revision()));
        QVERIFY(!s.restoreDeleted(s.revision(),1) && s.deletedItemCount()==1);
        QVERIFY(s.addArtwork(s.revision(),pt::Fill{{100,100,20,20},7}));
        QVERIFY(!s.restoreDeleted(s.revision(),1) && s.deletedItemCount()==1);
    }

    void trackAndRecordTransitions() {
        const QByteArray frame="PCB FILE 4\nFT\n0 0 2000 0 8 11\nFT\n2000 0 2000 1000 8 11\n"
            "FT\n2000 1000 0 1000 8 11\nFT\n0 1000 0 0 8 11\n";
        const QByteArray a="FT\n+0300  500 1400 500 012 1 01\n",b="FT\n300 700 1400 700 12 1\n";
        const QByteArray via1="FV\n300 200 60 20\n",via2="FV\n600 200 60 20\n",tail="ENDPCB\r\n\x1a";
        const pt::PrimitiveId id{pt::PrimitiveKind::Track,4};
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(frame+a+b+via1+via2+tail).document);
        const auto second=s.document()->tracks.last().identity;
        QVERIFY(s.deleteTrack(id,s.revision()));
        QVERIFY(s.moveTrack(id,s.revision(),{0,50}));
        s.markSaved();
        QVERIFY(s.removeLand(s.revision(),{pt::PrimitiveKind::Via,0}));
        QCOMPARE(s.document()->vias.first().center,QPointF(600,200));
        QVERIFY(s.undo() && !s.dirty());
        QCOMPARE(s.document()->tracks.last().identity,second);
        QVERIFY(s.undo() && s.undo());
        QCOMPARE(pt::LegacyPcbWriter::prepare(*s.original(),*s.document()).bytes,frame+a+b+via1+via2+tail);
        QVERIFY(s.redo() && s.redo() && s.redo());
        QVERIFY(s.deleteTrack(id,s.revision()));
        QTemporaryDir dir;
        QCOMPARE(pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("via.pcb"),s,s.revision()).bytes,frame+via2+tail);
        QVERIFY(s.undo() && s.undo());
        QVERIFY(s.restoreTracks(s.revision(),1));
        QVERIFY(!s.canRedo());
        QVERIFY(s.removeLand(s.revision(),{pt::PrimitiveKind::Via,1}));
        QVERIFY(s.restoreDeleted(s.revision(),1));
        QCOMPARE(s.document()->tracks.last().identity,second);
        QVERIFY(s.undo() && s.undo() && s.undo() && s.deletedItemCount()==1);
        s.reset(pt::LegacyPcbReader::parse(frame+a+b+tail).document);
        QVERIFY(s.moveTrack(id,s.revision(),{0,-100}));
        QVERIFY(s.changeTrackWidth(id,s.revision(),24));
        QVERIFY(!s.moveTrack(id,s.revision(),{-285,0}));
        QVERIFY(!s.moveTrack(id,s.revision(),{0,300}));
        QVERIFY(!s.deleteTrack({pt::PrimitiveKind::Track,0},s.revision()));
        QVERIFY(s.moveTrack(id,s.revision(),{100,0}));
        QVERIFY(s.deleteTrack(id,s.revision()));
        QVERIFY(s.undo() && s.undo() && s.undo() && s.undo() && !s.dirty());
        QVERIFY(s.addBoardTrack(s.revision(),{500,250},{700,250},1,12));
        QVERIFY(s.addBoardTrack(s.revision(),{700,250},{850,250},1,12));
        QVERIFY(!s.deleteTrack({pt::PrimitiveKind::Track,6},s.revision()));
    }
    void mixedPropertyAndRecordHistory() {
        const QByteArray head="PCB FILE 4\nFT\n0 0 2000 0 8 11\nFT\n2000 0 2000 1000 8 11\n"
            "FT\n2000 1000 0 1000 8 11\nFT\n0 1000 0 0 8 11\n";
        const QByteArray tail="ENDPCB\r\n\x1a",first="FS\n100 300 80 0 6 7\nA\n";
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(head+first+tail).document);
        const pt::PrimitiveId textId{pt::PrimitiveKind::Text,0},line{pt::PrimitiveKind::Track,4};
        auto text=s.document()->texts.first(); text.value="LONG";
        QVERIFY(s.changeSilkText(textId,s.revision(),text));
        s.markSaved();
        QVERIFY(s.addBoardTrack(s.revision(),{300,500},{1400,500},1,12));
        QVERIFY(s.changeTrackWidth(line,s.revision(),20));
        text=s.document()->texts.first(); text.value="B";
        QVERIFY(s.changeSilkText(textId,s.revision(),text));
        QVERIFY(s.removeArtwork(s.revision(),textId));
        QVERIFY(s.changeTrackWidth(line,s.revision(),18));
        QTemporaryDir dir;
        QCOMPARE(pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("edited.pcb"),s,s.revision()).bytes,
                 head+"FT\r\n300 500 1400 500 18 1\r\n"+tail);
        QVERIFY(s.addLand(s.revision(),pt::Pad{{600,800},50,50,1,20,0,13,{}},true));
        QVERIFY(s.changeFreeVia({pt::PrimitiveKind::Via,0},s.revision(),{700,800},60,20));
        for (int i=0;i<7;++i) QVERIFY(s.undo());
        QVERIFY(!s.dirty() && s.hasSilkEdits() && !s.hasRecordEdits());
        QCOMPARE(s.document()->texts.first().value,QStringLiteral("LONG"));
        QVERIFY(s.undo() && !s.canUndo());
        for (int i=0;i<8;++i) QVERIFY(s.redo());
        QCOMPARE(s.document()->vias.first().center,QPointF(700,800));
        QVERIFY(s.undo());
        QVERIFY(!s.changeFreeVia({pt::PrimitiveKind::Via,0},s.revision(),{700,500},60,20));
        QVERIFY(s.canRedo());
        QVERIFY(s.removeLand(s.revision(),{pt::PrimitiveKind::Via,0}));
        QVERIFY(!s.canRedo());
    }
    void guardedMainCopy() {
        QTemporaryDir dir;
        const auto source=dir.filePath("source.pcb"),out=dir.filePath("out.pcb");
        const QByteArray original="PCB FILE 4\nFT\n100 100 500 100 12 1\nENDPCB\n";
        QVERIFY(write(source,original));
        pt::MainWindow w;
        auto* canvas=w.findChild<pt::BoardCanvas*>();
        auto* save=action(w,"file.save");
        QVERIFY(w.inspectFile(source));
        const auto move=[&] {
            return canvas->focusPrimitive({pt::PrimitiveKind::Track,0}) && w.moveSelectedTrack({0,100});
        };
        QVERIFY(move() && !save->isEnabled());
        QVERIFY(w.saveAsFile(out) && !save->isEnabled());
        const auto first=read(out);
        QVERIFY(move() && save->isEnabled());
        const auto confirm=[&](bool undo) {
            bool seen=false;
            QTimer::singleShot(0,&w,[&] {
                auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
                QVERIFY(box && box->objectName()=="confirmBoardSave");
                seen=true;
                if (undo) action(w,"edit.undo")->trigger();
                box->button(QMessageBox::Yes)->click();
            });
            save->trigger();
            QVERIFY(seen);
        };
        const auto backups=[&] { return QDir(dir.path()).entryList({"pt-backup-*.pcb"}); };
        confirm(true);
        QVERIFY(backups().isEmpty() && read(out)==first && !w.editSession().dirty());
        action(w,"edit.redo")->trigger();
        const auto lock=out+".pt-renew.lock";
        QVERIFY(write(lock,"busy"));
        confirm(false);
        QVERIFY(backups().isEmpty() && w.editSession().dirty() && read(out)==first);
        QVERIFY(QFile::remove(lock));
        confirm(false);
        QVERIFY(!save->isEnabled() && !w.editSession().dirty());
        QCOMPARE(backups().size(),1);
        QCOMPARE(read(dir.filePath(backups().first())),first);
        QCOMPARE(read(source),original);
        const auto second=read(out);
        QVERIFY(second.contains("100 300 500 300"));
        action(w,"edit.undo")->trigger();
        QVERIFY(QFile::rename(out,dir.filePath("moved.pcb")) && write(out,second));
        save->trigger();
        QVERIFY(w.editSession().dirty() && backups().size()==1 && read(out)==second);
        action(w,"edit.redo")->trigger();
        QVERIFY(w.inspectFile(out) && move() && !save->isEnabled());
    }
    void automaticViaOnOffsetBoard() {
        const QByteArray original="PCB FILE 4\nFT\n-1000 -1000 2000 -1000 8 11\nFT\n2000 -1000 2000 1000 8 11\n"
            "FT\n2000 1000 -1000 1000 8 11\nFT\n-1000 1000 -1000 -1000 8 11\n"
            "COMP\nU1\nSMD\nC\n-500 -500 11 0 1 7\n-500 -500 11 0 1 7\n-500 -500 2 2 2\nCP\n-500 -500 80 80 2 0 0 1\n1\nENDCOMP\n"
            "COMP\nU2\nSMD\nC\n1200 500 11 0 1 7\n1200 500 11 0 1 7\n1200 500 2 2 2\nCP\n1200 500 80 80 2 0 0 6\n1\nENDCOMP\n";
        const auto net=pt::LegacyNetlistReader::parse("(\nSIG\nU1-1\nU2-1\n)\n").netlist;
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(original+"ENDPCB\n\x1a").document);
        const pt::BoardAutomation source(s,net);
        QVERIFY(!source.route({1},50,12).preview());
        QVERIFY(!s.canUndo());
        pt::BoardRoutingRules sizes;
        sizes.diameter=80; sizes.drill=32;
        const auto custom=source.route({1,6},50,12,-1,{},sizes);
        QVERIFY2(custom.preview(),qPrintable(custom.report()));
        QCOMPARE(custom.preview()->vias.first().diameter,80);
        QCOMPARE(custom.preview()->vias.first().drill,32);
        sizes.drill=75;
        QVERIFY(!source.route({1,6},50,12,-1,{},sizes).preview());
        const auto turn=source.movePart(1,{900,500},1);
        QVERIFY2(turn.preview(),qPrintable(turn.report()));
        QVERIFY(!source.movePart(1,{-500,-500},1).preview());
        QVERIFY(!source.movePart(1,{2000,0},0).preview());
        QVERIFY(!source.movePart(1,{900,500},4).preview());
        QVERIFY(!source.movePart(2,{900,500},0).preview());
        QVERIFY(turn.apply(s,net));
        QVERIFY(!s.componentNetworkMatches(nullptr));
        const auto turned=pt::BoardAutomation(s,net).movePart(1,{1200,500},3);
        QVERIFY2(turned.preview(),qPrintable(turned.report()));
        QCOMPARE(turned.preview()->sourceBytes,original+"ENDPCB\n\x1a");
        QVERIFY(turned.apply(s,net));
        QVERIFY(s.undo() && s.undo());
        QVERIFY(!turn.apply(s,net));
        s.reset(pt::LegacyPcbReader::parse(original+"ENDPCB\n\x1a").document);
        const auto plan=pt::BoardAutomation(s,net).route({1,6},50,12);
        QVERIFY2(plan.preview(),qPrintable(plan.report()));
        QVERIFY(plan.preview()->sourceBytes.startsWith(original));
        QVERIFY(plan.apply(s,net));
        QVERIFY(!pt::BoardAutomation(s,net).movePart(1,{900,500},1).preview());
        QCOMPARE(s.document()->vias.size(),1);
        QCOMPARE(s.document()->tracks.size(),6);
        QCOMPARE(s.document()->tracks.at(4).start,QPointF(-500,-500));
        QCOMPARE(s.document()->tracks.at(4).end,s.document()->vias.first().center);
        QCOMPARE(s.document()->tracks.at(5).start,s.document()->vias.first().center);
        QCOMPARE(s.document()->tracks.at(5).end,QPointF(1200,500));
        QVERIFY(s.undo() && !s.dirty() && s.document()->vias.isEmpty());
        const QByteArray pre=original+"FT\n-500 -500 +01200 -500 012 1\nFV\r\n1200  -500 050 20\r\n";
        const QByteArray tail="ENDPCB\n\x1a";
        s.reset(pt::LegacyPcbReader::parse(pre+tail).document);
        const pt::BoardAutomation resume(s,net);
        QVERIFY(!resume.route({1},50,12).preview());
        const auto bottom=resume.route({6},50,12);
        QVERIFY2(bottom.preview(),qPrintable(bottom.report()));
        QCOMPARE(bottom.preview()->sourceBytes,pre+"FT\r\n1200 -500 1200 500 12 6\r\n"+tail);
        QVERIFY(bottom.apply(s,net));
        QCOMPARE(s.document()->vias.size(),1);
        QVERIFY(s.undo() && !s.dirty() && s.redo());
        QVERIFY(!pt::BoardAutomation(s,net).route({6},50,12).preview());
        for (const auto& invalid : {QByteArray("FV\n0 300 50 20\n"),QByteArray("FV\n1200 -500 50 20\n"),
                                    QByteArray("FV\n0 300 50 5\n")}) {
            s.reset(pt::LegacyPcbReader::parse(pre+invalid+tail).document);
            QVERIFY(!pt::BoardAutomation(s,net).route({6},50,12).preview());
            QVERIFY(!s.dirty());
        }
    }
    void boardRoutingKeepout() {
        const QByteArray edge="PCB FILE 4\nFT\n-1000 -1000 2000 -1000 8 11\nFT\n2000 -1000 2000 1000 8 11\n"
            "FT\n2000 1000 -1000 1000 8 11\nFT\n-1000 1000 -1000 -1000 8 11\n";
        const QByteArray parts="COMP\nU1\nSMD\nC\n-500 0 11 0 1 7\n-500 0 11 0 1 7\n-500 0 2 2 2\nCP\n-500 0 80 80 2 0 0 1\n1\nENDCOMP\n"
            "COMP\nU2\nSMD\nC\n1200 0 11 0 1 7\n1200 0 11 0 1 7\n1200 0 2 2 2\nCP\n1200 0 80 80 2 0 0 1\n1\nENDCOMP\n";
        const auto net=pt::LegacyNetlistReader::parse("(\nSIG\nU1-1\nU2-1\n)\n").netlist;
        const QByteArray tail="ENDPCB\r\n\x1a",zone="FF\n+0700  200 100 -200 12\n";
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(edge+zone+parts+tail).document);
        const pt::BoardAutomation source(s,net);
        QVERIFY(!source.movePart(1,{200,0},0).preview());
        const auto plan=source.route({1},50,12);
        QVERIFY2(plan.preview(),qPrintable(plan.report()));
        QVERIFY(plan.preview()->sourceBytes.startsWith(edge+zone+parts));
        QVERIFY(plan.apply(s,net));
        const auto& tracks=s.document()->tracks;
        QCOMPARE(tracks.size(),7);
        QVERIFY(qAbs(tracks.at(5).start.y())>=216);
        QVERIFY(s.undo() && !s.dirty());
        for (const auto& ff : {"100 -995 700 995 12","100 -1200 700 995 12","-520 -100 -300 200 12","100 -200 700 200 1"}) {
            s.reset(pt::LegacyPcbReader::parse(edge+"FF\n"+ff+"\n"+parts+tail).document);
            QVERIFY(s.document());
            QVERIFY(!pt::BoardAutomation(s,net).route({1,6},50,12).preview());
            QVERIFY(!s.canUndo());
        }
    }
    void automationPreservesSilk() {
        pt::StudioDocument board;
        board.parts={{1,{500,500},0},{2,{2200,1500},0}};
        const QByteArray overlay="FT\n100 1800 400 1800 8 7\nFA\n700 1700 60 15 8 8\n"
            "FF\r\n1600 1700 1400 1600 7\r\nFS\n+01000  1600 080 0 6 7\nENDPCB\n";
        auto bytes=board.encode();
        bytes.insert(bytes.indexOf("COMP"),overlay);
        const auto net=pt::LegacyNetlistReader::parse("(\nA\nR1-1\nR2-1\n)\n(\nB\nR1-2\nR2-2\n)\n").netlist;
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(bytes).document);
        const pt::BoardAutomation source(s,net);
        QVERIFY(!source.movePart(1,{1100,1650},0).preview());
        const auto placed=source.place({"R1"},50,50);
        QVERIFY2(placed.preview(),qPrintable(placed.report()));
        QVERIFY(placed.preview()->sourceBytes.contains(overlay));
        QVERIFY(placed.apply(s,net));
        QVERIFY(s.addArtwork(s.revision(),pt::Arc{{40,50},20,3,8,7}));
        QVERIFY(s.repeatArtwork(s.revision(),2,{0,90}));
        const auto other=pt::LegacyNetlistReader::parse("(\nX\nR1-1\nR2-1\n)\n(\nB\nR1-2\nR2-2\n)\n").netlist;
        QTemporaryDir copies;
        QVERIFY(copies.isValid() && other);
        const auto path=copies.filePath("bound.pcb");
        QVERIFY(!pt::LegacyPcbWriter::saveRecordCopy(path,s,s.revision()).succeeded());
        QVERIFY(!pt::LegacyPcbWriter::saveRecordCopy(path,s,s.revision(),other.get()).succeeded());
        QVERIFY(pt::LegacyPcbWriter::saveRecordCopy(path,s,s.revision(),net.get()).succeeded());
        QVERIFY(s.undo() && !s.componentNetworkMatches(nullptr,true) && !s.componentNetworkMatches(other.get(),true));
        QVERIFY(s.componentNetworkMatches(net.get(),true) && s.redo());
        QVERIFY(s.undo() && s.undo() && !s.lastPlacedArtwork());
        const auto route=pt::BoardAutomation(s,net).route({1},50,12);
        QVERIFY2(route.preview(),qPrintable(route.report()));
        QVERIFY(route.preview()->sourceBytes.contains(overlay));
        QVERIFY(route.apply(s,net) && s.undo() && s.undo() && !s.dirty());
        for (const auto& change : {QByteArray("6 1\n"),QByteArray("6 12\n")}) {
            auto invalid=bytes;
            invalid.replace("6 7\nENDPCB",change+"ENDPCB");
            s.reset(pt::LegacyPcbReader::parse(invalid).document);
            QVERIFY(s.document());
            QVERIFY(!pt::BoardAutomation(s,net).place({},50,50).preview());
        }
    }
    void cleanupBoardRoutes() {
        using Pass=pt::FinishPass;
        pt::StudioDocument board;
        board.parts={{1,{500,500},0},{2,{500,1500},0}};
        auto raw=board.encode();
        const auto start=raw.left(raw.indexOf("COMP"));
        const auto parts=raw.mid(start.size(),raw.indexOf("ENDPCB")-start.size());
        const QByteArray silk="FT\n100 1800 400 1800 8 7\n",direct="FT\n+0500  500 500 1500 012 1\n";
        const QByteArray loop="FT\n500 500 200 500 12 1\nFT\n200 500 200 1500 12 1\nFT\n200 1500 500 1500 12 1\n";
        const QByteArray first="FV\n800 800 60 20\n",last="FV\r\n+0800  1200 050 20\r\n";
        const QByteArray leg="FT\n800 500 800 800 12 1\nFT\n800 1200 800 1500 12 1\n";
        const QByteArray mid=" FT \r\n+0800  1200\t800 800 012\t+06  \r\n",moved=" FT \r\n+0800  1200\t800 800 012\t1  \r\n";
        const QByteArray tail="ENDPCB\n\x1a",added="FS\r\n1000 1700 80 0 6 7\r\nFV\r\n";
        const QByteArray input=start+last+silk+mid+loop+parts+leg+first+direct+tail;
        const auto net=pt::LegacyNetlistReader::parse("(\nA\nR1-1\nR2-1\n)\n(\nB\nR1-2\nR2-2\n)\n").netlist;
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(input).document);
        QVERIFY(s.addArtwork(s.revision(),pt::BoardText{{1000,1700},80,0,6,7,false,"FV"}));
        s.markSaved();
        const pt::BoardAutomation source(s,net);
        QVERIFY(!source.cleanup(-1,Pass::Loops).preview());
        QVERIFY(!source.cleanup(2,Pass::Loops).preview());
        QVERIFY(!source.cleanup(0,Pass::Stubs).preview());
        QVERIFY(!source.cleanup(1,Pass::Loops).preview());
        QVERIFY(source.cleanup(0,Pass::TwoVias).viaChoices().isEmpty());
        const auto scan=source.cleanup(1,Pass::TwoVias);
        QVERIFY2(!scan.preview() && scan.viaChoices().size()==1,qPrintable(scan.report()));
        const auto stale=scan.cleanup(1,Pass::TwoVias,{}, {},scan.viaChoices().first());
        QVERIFY2(stale.preview(),qPrintable(stale.report()));
        const auto prune=source.cleanup(0,Pass::Loops);
        QVERIFY2(prune.preview(),qPrintable(prune.report()));
        const auto kept=start+last+silk+mid+parts+leg+first+direct+added+tail;
        QCOMPARE(prune.preview()->sourceBytes,kept);
        const auto& lines=prune.loopLines();
        QCOMPARE(lines.size(),3);
        const auto firstRow=input.left(input.indexOf(loop)).count('\n')+1;
        const QList<QLineF> expected{{500,500,200,500},{200,500,200,1500},{200,1500,500,1500}};
        for (int i=0;i<3;++i) {
            const auto& item=lines.at(i);
            QCOMPARE(item.line,firstRow+2*i);
            QCOMPARE(item.segment,expected.at(i));
            QCOMPARE(item.layer,1);
            QCOMPARE(item.width,12);
            QCOMPARE(item.breaksLoop,i==1);
            QVERIFY(prune.report().contains(item.description()));
        }
        QVERIFY(prune.report().contains("断环 1 段") && prune.report().contains("断环后悬空 2 段"));
        pt::SpacingRules strict;
        strict.gaps[5]=221;
        const auto blocked=prune.cleanup(0,Pass::Loops,strict);
        QVERIFY(!blocked.preview() && blocked.loopLines().isEmpty() && !blocked.apply(s,net));
        QVERIFY(prune.cleanup(1,Pass::TwoVias).loopLines().isEmpty());
        QVERIFY(!s.dirty() && !prune.apply(s,{}) && prune.apply(s,net) && !stale.apply(s,net));
        QVERIFY(!pt::BoardAutomation(s,net).cleanup(0,Pass::Loops).preview());
        const auto current=pt::BoardAutomation(s,net).cleanup(1,Pass::TwoVias);
        QCOMPARE(current.viaChoices().size(),1);
        QVERIFY(!current.cleanup(1,Pass::TwoVias,{}, {},scan.viaChoices().first()).preview());
        const auto selected=current.viaChoices().first();
        pt::SpacingRules spacing;
        for (int gap : {9,221,501}) {
            spacing.gaps[5]=gap;
            const auto denied=current.cleanup(1,Pass::TwoVias,spacing,{},selected);
            QVERIFY(!denied.preview() && !denied.apply(s,net));
            if (gap==221) QVERIFY(denied.report().contains("异网净距"));
        }
        spacing.gaps[5]=220;
        const auto pair=current.cleanup(1,Pass::TwoVias,spacing,{},selected);
        QVERIFY2(pair.preview(),qPrintable(pair.report()));
        const auto finalBytes=start+silk+moved+parts+leg+direct+added+tail;
        QCOMPARE(pair.preview()->sourceBytes,finalBytes);
        QVERIFY(pair.apply(s,net) && s.document()->vias.isEmpty());
        const auto copper=pt::analyzeCopper(*s.document(),*net);
        for (const auto& n : copper.nets) QCOMPARE(n.state,pt::CopperNetState::Connected);
        QTemporaryDir dir;
        QVERIFY(!pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("no-net.pcb"),s,s.revision()).succeeded());
        QVERIFY(s.undo() && !pair.apply(s,net));
        QCOMPARE(pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("one.pcb"),s,s.revision(),net.get()).bytes,kept);
        QVERIFY(s.undo() && !s.dirty());
        QCOMPARE(pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("before.pcb"),s,s.revision(),net.get()).bytes,
                 start+last+silk+mid+loop+parts+leg+first+direct+added+tail);
        QVERIFY(s.undo() && !s.canUndo() && s.redo() && s.redo() && s.redo());
        QCOMPARE(pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("final.pcb"),s,s.revision(),net.get()).bytes,finalBytes);
        QCOMPARE(s.original()->sourceBytes,input);
    }
    void reviewIndependentBoardLoops() {
        pt::StudioDocument board;
        board.parts={{1,{500,500},0},{2,{500,1500},0}};
        const auto base=board.encode();
        const auto parts=base.mid(base.indexOf("COMP"),base.indexOf("ENDPCB")-base.indexOf("COMP"));
        const QByteArray frame="PCB FILE 4\nFT\n-100 -100 2900 -100 8 11\nFT\n2900 -100 2900 1900 8 11\n"
            "FT\n2900 1900 -100 1900 8 11\nFT\n-100 1900 -100 -100 8 11\n";
        const QByteArray other="FT\n+0800  500 800 1500 012 6\nFT\n100 1700 300 1700 8 7\n";
        const QByteArray trunk="FT\n500 500 500 900 12 1\nFT\n500 900 500 1100 12 1\nFT\n500 1100 500 1500 12 1\n";
        const QByteArray a="FT\n500 500 100 500 12 1\n",b=" FT \r\n+0100\t0900 100 500 012 +01\r\n",c="FT\n100 900 500 900 12 1\n";
        const QByteArray u="FT\n500 1100 200 1100 12 1\n",v="FT\n200 1100 200 1500 12 1\n",w="FT\n200 1500 500 1500 12 1\n";
        const QByteArray tail="ENDPCB\n\x1a",silk="FS\r\n1000 1700 80 0 6 7\r\nFT\r\n";
        const auto prefix=frame+other+trunk;
        const auto input=prefix+a+v+parts+w+c+b+u+tail;
        const auto net=pt::LegacyNetlistReader::parse("(\nA\nR1-1\nR2-1\n)\n(\nB\nR1-2\nR2-2\n)\n").netlist;
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(input).document);
        QVERIFY(s.addArtwork(s.revision(),pt::BoardText{{1000,1700},80,0,6,7,false,"FT"}));
        s.markSaved();
        const auto scan=pt::BoardAutomation(s,net).reviewLoop(0);
        QVERIFY2(scan.loopChoices().size()==2 && !scan.preview(),qPrintable(scan.report()));
        QVERIFY(scan.loopLines().isEmpty() && !scan.apply(s,net));
        const auto first=scan.loopChoices().first(),second=scan.loopChoices().last();
        QCOMPARE(first.lines.size(),3);
        QCOMPARE(first.lines.first().segment,QLineF(200,1100,200,1500));
        QVERIFY(first.lines.first().breaksLoop && first.description().contains("1000.0 mil"));
        QVERIFY(second.description().contains("1200.0 mil"));
        const auto alternate=scan.reviewLoop(0,{},second);
        QVERIFY2(alternate.preview(),qPrintable(alternate.report()));
        QCOMPARE(alternate.preview()->sourceBytes,prefix+v+parts+w+u+silk+tail);
        auto preserve=first;
        const QByteArray direct="FT\n500 1100 500 1500 12 1\n";
        auto keptBytes=prefix+a+v+parts+w+c+b+u+silk+tail;
        keptBytes.remove(keptBytes.indexOf(direct),direct.size());
        for (const auto& line : first.lines) {
            preserve.keepLines={line.line};
            const auto protectedPlan=scan.reviewLoop(0,{},preserve);
            QVERIFY2(protectedPlan.preview(),qPrintable(protectedPlan.report()));
            QVERIFY(protectedPlan.reviewedLoop() && protectedPlan.reviewedLoop()->keepLines==preserve.keepLines);
            QCOMPARE(protectedPlan.loopLines().size(),1);
            const auto& cut=protectedPlan.loopLines().first();
            QVERIFY(cut.breaksLoop && cut.segment==QLineF(500,1100,500,1500));
            QVERIFY(protectedPlan.report().contains(QStringLiteral("保留第 %1 行及所在路径，改在第 %2 行断环").arg(line.line).arg(cut.line)));
            QCOMPARE(protectedPlan.preview()->sourceBytes,keptBytes);
            QVERIFY(!protectedPlan.reviewLoop(0).reviewedLoop());
        }
        for (auto line : QList<qsizetype>{-1,0,2,12,18,second.lines.first().line,999}) {
            auto wrong=first;
            wrong.keepLines={line};
            const auto denied=scan.reviewLoop(0,{},wrong);
            QVERIFY(!denied.preview() && !denied.reviewedLoop() && !denied.apply(s,net));
        }
        for (int i=0;i<11;++i) {
            auto wrong=first;
            switch(i) {
            case 0: wrong.cut=second.cut; break;
            case 1: ++wrong.lines[1].line; break;
            case 2: wrong.lines[1].segment.translate(0,1); break;
            case 3: ++wrong.lines[1].layer; break;
            case 4: ++wrong.lines[1].width; break;
            case 5: wrong.lines[1].breaksLoop=true; break;
            case 6: wrong.lines.removeLast(); break;
            case 7: wrong.lines.swapItemsAt(0,1); break;
            case 8: ++wrong.revision; break;
            case 9: wrong.boardDigest.clear(); break;
            case 10: wrong.networkDigest.clear(); break;
            }
            const auto bad=alternate.reviewLoop(0,{},wrong);
            QVERIFY(!bad.preview() && bad.loopLines().isEmpty() && bad.loopChoices().isEmpty() && !bad.apply(s,net));
            wrong.keepLines={first.lines.first().line};
            const auto denied=alternate.reviewLoop(0,{},wrong);
            QVERIFY(!denied.preview() && !denied.reviewedLoop() && !denied.apply(s,net));
        }
        QVERIFY(!scan.reviewLoop(1,{},first).preview());
        pt::SpacingRules spacing;
        spacing.gaps[5]=221;
        const auto unsafe=scan.reviewLoop(0,spacing,preserve);
        QVERIFY(!unsafe.preview() && !unsafe.reviewedLoop() && unsafe.report().contains(QStringLiteral("异网净距")));
        const auto blocked=scan.reviewLoop(0,spacing,first);
        QVERIFY(!blocked.preview() && !blocked.report().contains(QStringLiteral("原输入 SHA-256")));
        spacing.gaps[5]=220;
        const auto picked=scan.reviewLoop(0,spacing,first);
        QVERIFY2(picked.preview(),qPrintable(picked.report()));
        QVERIFY(blocked.report().contains(QStringLiteral("基于工作修订 %1 · 候选板 SHA-256：%2")
            .arg(s.revision()).arg(picked.preview()->sha256)));
        QVERIFY(picked.loopLines()==first.lines && picked.loopChoices().isEmpty());
        const auto expected=prefix+a+parts+c+b+silk+tail;
        QCOMPARE(picked.preview()->sourceBytes,expected);
        QVERIFY(!s.dirty() && picked.apply(s,net) && !alternate.apply(s,net));
        const auto next=pt::BoardAutomation(s,net).reviewLoop(0);
        QCOMPARE(next.loopChoices().size(),1);
        QVERIFY(!next.reviewLoop(0,{},second).preview());
        const auto remaining=next.reviewLoop(0,{},next.loopChoices().first());
        QVERIFY(remaining.preview());
        QCOMPARE(remaining.preview()->sourceBytes,prefix+parts+silk+tail);
        QTemporaryDir dir;
        QVERIFY(s.undo() && !s.dirty() && !picked.apply(s,net));
        QCOMPARE(pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("undo.pcb"),s,s.revision(),net.get()).bytes,
                 prefix+a+v+parts+w+c+b+u+silk+tail);
        QVERIFY(s.redo());
        QCOMPARE(pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("after.pcb"),s,s.revision(),net.get()).bytes,expected);
        QVERIFY(s.undo() && !s.dirty() && !pt::BoardAutomation(s,net).reviewLoop(0,{},preserve).preview());
        const auto fresh=pt::BoardAutomation(s,net).reviewLoop(0);
        auto sameLoop=fresh.loopChoices().value(0);
        sameLoop.keepLines=preserve.keepLines;
        const auto protectedPlan=fresh.reviewLoop(0,spacing,sameLoop);
        QVERIFY2(protectedPlan.apply(s,net),qPrintable(protectedPlan.report()));
        QCOMPARE(pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("kept.pcb"),s,s.revision(),net.get()).bytes,keptBytes);
        QVERIFY(s.undo() && !s.dirty() && !protectedPlan.apply(s,net));
        QVERIFY(s.redo());
        QCOMPARE(pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("redo.pcb"),s,s.revision(),net.get()).bytes,keptBytes);
        QCOMPARE(s.original()->sourceBytes,input);
    }
    void chooseLoopPath() {
        pt::StudioDocument board;
        board.parts={{1,{500,500},0},{2,{500,1500},0},{3,{1200,1000},0}};
        auto base=board.encode();
        const QByteArray first="FT\n500 500 500 900 12 1\nFT\n500 1000 500 900 12 1\n";
        const QByteArray middle=" FT \r\n+0500 1200 500 1000 012 +1\r\n";
        const QByteArray last="FT\n500 1200 500 1500 12 1\n";
        const QByteArray branch="FT\n500 1000 1200 1000 12 1\n";
        const QByteArray outer="FT\n500 500 100 500 12 1\nFT\n100 500 100 1500 12 1\nFT\n100 1500 500 1500 12 1\n";
        const QByteArray bottom="FT\n800 500 800 1500 12 6\nFT\n800 1500 1500 1000 12 6\n"
            "FT\n1500 1000 1500 700 12 1\nFT\n1500 700 550 700 12 1\n";
        const auto build=[&](const QByteArray& tracks) {
            auto bytes=base;
            bytes.insert(bytes.indexOf("ENDPCB"),tracks+bottom);
            return bytes;
        };
        const auto input=build(middle+first+branch+outer+last);
        const auto net=pt::LegacyNetlistReader::parse("(\nA\nR1-1\nR2-1\nR3-1\n)\n(\nB\nR1-2\nR2-2\nR3-2\n)\n").netlist;
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(input).document);
        const auto scan=pt::BoardAutomation(s,net).reviewLoop(0);
        QVERIFY2(scan.loopChoices().size()==1,qPrintable(scan.report()));
        auto group=scan.loopChoices().first();
        QCOMPARE(group.alternatives.size(),2);
        const auto primary=scan.reviewLoop(0,{},group);
        QVERIFY(primary.preview());
        QCOMPARE(primary.preview()->sourceBytes,build(middle+first+branch+last));
        const auto second=group.alternatives.last();
        group.alternativeCut=second.cut;
        const auto alternate=scan.reviewLoop(0,{},group);
        QVERIFY2(alternate.preview(),qPrintable(alternate.report()));
        QCOMPARE(alternate.preview()->sourceBytes,build(first+branch+outer));
        QCOMPARE(alternate.loopLines(),second.lines);
        QVERIFY(alternate.report().contains(QStringLiteral("按所选方案")));
        group.keepLines={group.lines.at(1).line};
        const auto chosen=scan.reviewLoop(0,{},group);
        QVERIFY(chosen.preview() && chosen.reviewedLoop() && *chosen.reviewedLoop()==group);
        QCOMPARE(chosen.preview()->sourceBytes,alternate.preview()->sourceBytes);
        QCOMPARE(chosen.loopLines().size(),2);
        QVERIFY(!chosen.loopLines().first().breaksLoop && chosen.loopLines().last().breaksLoop);
        auto other=group;
        other.alternativeCut=group.alternatives.first().cut;
        const auto firstPath=scan.reviewLoop(0,{},other);
        QVERIFY(firstPath.preview());
        QCOMPARE(firstPath.preview()->sourceBytes,build(middle+branch+outer+last));
        pt::SpacingRules strict;
        strict.gaps[0]=39;
        QVERIFY(scan.reviewLoop(0,strict,other).preview());
        const auto blocked=firstPath.reviewLoop(0,strict,group);
        QVERIFY2(blocked.report().contains(chosen.preview()->sha256),qPrintable(blocked.report()));
        QVERIFY(!blocked.preview() && !blocked.reviewedLoop() && !blocked.apply(s,net));
        auto keepOther=other;
        keepOther.keepLines={second.lines.first().line};
        const auto protectedPath=scan.reviewLoop(0,strict,keepOther);
        QVERIFY2(protectedPath.preview(),qPrintable(protectedPath.report()));
        QCOMPARE(protectedPath.preview()->sourceBytes,firstPath.preview()->sourceBytes);
        keepOther.alternativeCut.reset();
        const auto preserveDefault=scan.reviewLoop(0,{},keepOther);
        QVERIFY(preserveDefault.preview());
        QCOMPARE(preserveDefault.preview()->sourceBytes,primary.preview()->sourceBytes);
        for (int i=0;i<8;++i) {
            auto bad=group;
            switch (i) {
            case 0: bad.alternativeCut=group.cut; break;
            case 1: bad.alternativeCut=-1; break;
            case 2: bad.alternatives.removeLast(); break;
            case 3: bad.alternatives.last().lines.removeFirst(); break;
            case 4: bad.alternatives.last().lines[0].breaksLoop=true; break;
            case 5: bad.alternatives.last().lines[1].segment.translate(1,0); break;
            case 6: bad.alternatives.swapItemsAt(0,1); break;
            case 7: bad.keepLines.insert(second.lines.first().line); break;
            }
            const auto denied=chosen.reviewLoop(0,{},bad);
            QVERIFY(!denied.preview() && !denied.reviewedLoop() && denied.loopLines().isEmpty() && !denied.apply(s,net));
        }
        auto multi=group;
        multi.keepLines.insert(group.alternatives.first().lines.first().line);
        const auto only=scan.reviewLoop(0,{},multi);
        QVERIFY2(only.preview() && only.reviewedLoop() && *only.reviewedLoop()==multi,qPrintable(only.report()));
        QVERIFY(!(*only.reviewedLoop()==group));
        QCOMPARE(only.preview()->sourceBytes,chosen.preview()->sourceBytes);
        QCOMPARE(only.loopLines(),second.lines);
        QVERIFY(only.report().contains(multi.protectionText()));
        multi.alternativeCut.reset();
        const auto automatic=scan.reviewLoop(0,{},multi);
        QVERIFY(automatic.preview());
        QCOMPARE(automatic.preview()->sourceBytes,only.preview()->sourceBytes);
        const auto strictMulti=only.reviewLoop(0,strict,multi);
        QVERIFY(!strictMulti.preview() && strictMulti.report().contains(only.preview()->sha256) && !strictMulti.apply(s,net));
        for (auto row : {qsizetype(-1),second.lines.last().line}) {
            auto invalid=multi;
            invalid.keepLines.insert(row);
            QVERIFY(!invalid.selectedPath());
            const auto denied=only.reviewLoop(0,{},invalid);
            QVERIFY(!denied.preview() && !denied.reviewedLoop() && denied.loopLines().isEmpty() && !denied.apply(s,net));
            if (row>0) QVERIFY(denied.report().contains("全部路径均受保护"));
        }
        QVERIFY(only.apply(s,net) && !firstPath.apply(s,net));
        QTemporaryDir dir;
        QCOMPARE(pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("path.pcb"),s,s.revision(),net.get()).bytes,build(first+branch+outer));
        QVERIFY(s.undo() && !pt::BoardAutomation(s,net).reviewLoop(0,{},multi).preview());
        QCOMPARE(s.original()->sourceBytes,input);
    }
    void keepManyLoopSegments() {
        pt::StudioDocument board;
        board.parts={{1,{500,500},0},{2,{500,1500},0},{3,{1200,1000},0}};
        auto bytes=board.encode();
        QByteArray outer="FT\n500 500 100 500 12 1\nFT\n100 500 100 1500 12 1\n";
        for (int x=100;x<500;x+=50)
            outer+="FT\n"+QByteArray::number(x)+" 1500 "+QByteArray::number(x+50)+" 1500 12 1\n";
        bytes.insert(bytes.indexOf("ENDPCB"),outer+"FT\n500 500 500 1000 12 1\nFT\n500 1000 500 1500 12 1\n"
            "FT\n500 1000 1200 1000 12 1\nFT\n800 500 800 1500 12 6\nFT\n800 1500 1500 1000 12 6\n");
        const auto net=pt::LegacyNetlistReader::parse("(\nA\nR1-1\nR2-1\nR3-1\n)\n(\nB\nR1-2\nR2-2\nR3-2\n)\n").netlist;
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(bytes).document);
        const auto scan=pt::BoardAutomation(s,net).reviewLoop(0);
        QVERIFY2(scan.loopChoices().size()==1,qPrintable(scan.report()));
        auto group=scan.loopChoices().first();
        QCOMPARE(group.lines.size(),10);
        QCOMPARE(group.alternatives.size(),2);
        for (const auto& line : std::as_const(group.lines)) group.keepLines.insert(line.line);
        group.keepLines.insert(group.alternatives.last().lines.first().line);
        const auto plan=scan.reviewLoop(0,{},group);
        QVERIFY2(plan.preview(),qPrintable(plan.report()));
        QCOMPARE(plan.loopLines(),group.alternatives.first().lines);
        QVERIFY(plan.preview()->sourceBytes.contains(outer));
        QVERIFY(plan.report().section('\n',0,0).contains("保留指定的 11 段"));
        QCOMPARE(plan.report().section('\n',-1),group.protectionText());
        QVERIFY(!s.canUndo());
    }
    void keepLoopDoesNotFallBack() {
        pt::StudioDocument board;
        board.parts={{1,{500,500},0},{2,{500,1500},0}};
        auto bytes=board.encode();
        bytes.insert(bytes.indexOf("ENDPCB"),"FT\n500 500 500 1500 12 1\nFT\n500 500 200 500 12 1\n"
            "FT\n200 500 200 1500 12 1\nFT\n200 1500 500 1500 12 1\nFT\n800 500 800 1500 12 6\n"
            "FT\n800 1500 800 1800 12 1\nFT\n800 1800 200 1800 12 1\nFT\n200 1800 200 1550 12 1\n");
        const auto net=pt::LegacyNetlistReader::parse("(\nA\nR1-1\nR2-1\n)\n(\nB\nR1-2\nR2-2\n)\n").netlist;
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(bytes).document);
        const auto scan=pt::BoardAutomation(s,net).reviewLoop(0);
        QVERIFY2(scan.loopChoices().size()==1,qPrintable(scan.report()));
        auto choice=scan.loopChoices().first();
        QCOMPARE(choice.lines.size(),3);
        pt::SpacingRules spacing;
        spacing.gaps[0]=39;
        const auto normal=scan.reviewLoop(0,spacing,choice);
        QVERIFY2(normal.preview(),qPrintable(normal.report()));
        choice.keepLines={choice.lines.last().line};
        const auto blocked=normal.reviewLoop(0,spacing,choice);
        QVERIFY2(blocked.report().contains(QStringLiteral("异网净距")),qPrintable(blocked.report()));
        QVERIFY(!blocked.preview() && !blocked.reviewedLoop() && blocked.loopLines().isEmpty() && !blocked.apply(s,net));
        QVERIFY(!s.canUndo() && s.original()->sourceBytes==bytes);
        spacing.gaps[0]=38;
        const auto passed=blocked.reviewLoop(0,spacing,choice);
        QVERIFY2(passed.preview(),qPrintable(passed.report()));
        QCOMPARE(passed.loopLines().size(),1);
        QVERIFY(blocked.report().contains(passed.preview()->sha256));
        QVERIFY(passed.preview()->sha256!=normal.preview()->sha256);
    }
    void cleanupBoardBoundaries() {
        using Pass=pt::FinishPass;
        pt::StudioDocument board;
        board.parts={{1,{500,500},0},{2,{500,1500},0}};
        const auto net=pt::LegacyNetlistReader::parse("(\nA\nR1-1\nR2-1\n)\n(\nB\nR1-2\nR2-2\n)\n").netlist;
        const auto base=board.encode();
        pt::BoardEditSession s;
        const auto plan=[&](const QByteArray& lines,Pass pass) {
            auto bytes=base;
            bytes.insert(bytes.indexOf("ENDPCB"),lines);
            s.reset(pt::LegacyPcbReader::parse(bytes).document);
            return pt::BoardAutomation(s,net).cleanup(0,pass);
        };
        const QByteArray ring="FT\n500 500 500 1500 12 1\nFT\n500 500 200 500 12 1\n"
            "FT\n200 500 200 1500 12 1\nFT\n200 1500 500 1500 12 1\n";
        const auto loop=plan(ring,Pass::Loops);
        QVERIFY2(loop.preview(),qPrintable(loop.report()));
        QVERIFY(loop.report().contains("仍分离 1 网"));
        QVERIFY(!plan(ring+"FT\n200 500 100 500 12 1\n",Pass::Loops).preview());
        QVERIFY(!plan(ring+"FT\n500 500 200 1500 16 1\n",Pass::Loops).preview());
        QVERIFY(!plan(ring+"FT\n500 500 200 1500 12 1 0\n",Pass::Loops).preview());
        const auto overlap=plan(ring+"FT\n500 500 500 1000 12 1\nFT\n500 1000 500 1500 12 1\n",Pass::Loops);
        QVERIFY(!overlap.preview() && overlap.report().contains("重叠"));
        const QByteArray crossed="FT\n200 500 500 1500 12 1\nFT\n200 1500 500 500 12 1\n";
        const auto middle=plan(ring+crossed,Pass::Loops);
        QVERIFY(!middle.preview() && middle.report().contains("非端点"));
        const QByteArray pair="FT\n500 500 500 800 12 1\nFV\n500 800 50 20\nFT\n500 800 500 1200 12 6\n"
            "FV\n500 1200 50 20\nFT\n500 1200 500 1500 12 1\n";
        const auto scan=plan(pair,Pass::TwoVias);
        QCOMPARE(scan.viaChoices().size(),1);
        QVERIFY(scan.cleanup(0,Pass::TwoVias,{}, {},scan.viaChoices().first()).preview());
        for (const auto& extra : QList<QByteArray>{"FT\n500 800 300 800 12 3\n",
                 "FT\n800 500 800 1000 12 1\nFT\n800 1000 200 1000 12 1\n",
                 "FF\n450 900 550 1100 12\n","FV\n1400 1500 50 20\n"}) {
            const auto denied=plan(pair+extra,Pass::TwoVias);
            QVERIFY2(!denied.preview() && denied.viaChoices().isEmpty(),qPrintable(denied.report()));
        }
        QVERIFY(!plan("FT\n500 500 500 1000 12 1\n",Pass::Loops).preview());
        QVERIFY(!s.dirty() && !s.canUndo());
    }
    void reviewBoardStubs() {
        constexpr auto pass=pt::FinishPass::Stubs;
        pt::StudioDocument board;
        board.parts={{1,{500,500},0},{2,{500,1500},0}};
        const auto base=board.encode();
        const auto parts=base.mid(base.indexOf("COMP"),base.indexOf("ENDPCB")-base.indexOf("COMP"));
        const QByteArray edge="PCB FILE 4\nFT\n-100 -100 3000 -100 8 11 0\nFT\n3000 -100 3000 2000 8 11 0\n"
            "FT\n3000 2000 -100 2000 8 11 0\nFT\n-100 2000 -100 -100 8 11 0\n";
        const QByteArray main="FT\n500 500 500 1000 12 1\nFT\n500 1000 500 1500 12 1\n";
        const QByteArray test=" FT \r\n+0200\t1000  500 1000 012 1\r\n",other="FT\n800 500 800 1500 12 6\n";
        const QByteArray first="FT\n500 1000 1100 1000 12 1\n",end="FT\r\n1100 1200 1100 1000 12 1\r\n";
        const QByteArray silk="FT\n100 1800 400 1800 8 7\n",tail="ENDPCB\n\x1a",added="FS\r\n200 1600 80 0 6 7\r\nTP1\r\n";
        const auto input=edge+silk+end+parts+test+main+other+first+tail;
        const auto net=pt::LegacyNetlistReader::parse("(\nA\nR1-1\nR2-1\n)\n(\nB\nR1-2\nR2-2\n)\n").netlist;
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(input).document);
        QVERIFY(s.addArtwork(s.revision(),pt::BoardText{{200,1600},80,0,6,7,false,"TP1"}));
        s.markSaved();
        const pt::BoardAutomation source(s,net);
        const auto list=source.cleanup(0,pass);
        QVERIFY2(list.stubChoices().size()==2,qPrintable(list.report()));
        QVERIFY(!list.preview() && !list.apply(s,net));
        QCOMPARE(list.stubChoices().at(0).path,QPolygonF({{200,1000},{500,1000}}));
        QCOMPARE(list.stubChoices().at(1).path,QPolygonF({{1100,1200},{1100,1000},{500,1000}}));
        const pt::RouteStubEnd tip{{1100,1200},1,12};
        for (const auto p : {QPoint(500,500),QPoint(500,1000),QPoint(1100,1000),QPoint(1101,1200),QPoint(1000001,0)})
            QVERIFY(!source.cleanup(0,pass,{},pt::RouteStubEnd{p,1,12}).preview());
        QVERIFY(!source.cleanup(1,pass,{},tip).preview());
        QVERIFY(!source.cleanup(-1,pass,{},tip).preview());
        QVERIFY(!source.cleanup(0,pt::FinishPass::Loops,{},tip).preview());
        pt::SpacingRules strict;
        strict.gaps[5]=221;
        const auto denied=list.cleanup(0,pass,strict,tip);
        QVERIFY(!denied.preview() && denied.stubChoices().isEmpty() && denied.report().contains("异网净距"));
        const auto plan=list.cleanup(0,pass,{},tip);
        QVERIFY2(plan.preview(),qPrintable(plan.report()));
        QCOMPARE(plan.preview()->sourceBytes,edge+silk+parts+test+main+other+added+tail);
        QVERIFY(plan.report().contains("800.0 mil") && plan.report().contains("(1100, 1200)"));
        QVERIFY(!s.dirty() && !plan.apply(s,{}) && plan.apply(s,net));
        const auto next=pt::BoardAutomation(s,net).cleanup(0,pass);
        QCOMPARE(next.stubChoices().size(),1);
        QCOMPARE(next.stubChoices().first().path,list.stubChoices().first().path);
        QVERIFY(!next.cleanup(0,pass,{},tip).preview());
        QVERIFY(s.undo() && !s.dirty() && !plan.apply(s,net));
        QTemporaryDir dir;
        const auto kept=edge+silk+end+parts+test+main+other+first+added+tail;
        QCOMPARE(pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("undo.pcb"),s,s.revision(),net.get()).bytes,kept);
        QVERIFY(s.redo());
        QCOMPARE(pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("cut.pcb"),s,s.revision(),net.get()).bytes,plan.preview()->sourceBytes);
        QCOMPARE(s.original()->sourceBytes,input);
    }
    void protectedStubEndpoints() {
        pt::StudioDocument board;
        board.parts={{1,{500,500},0},{2,{500,1500},0}};
        const auto net=pt::LegacyNetlistReader::parse("(\nA\nR1-1\nR2-1\n)\n(\nB\nR1-2\nR2-2\n)\n").netlist;
        const auto base=board.encode();
        const QByteArray trunk="FT\n500 500 500 1000 12 1\nFT\n500 1000 500 1500 12 1\n";
        const QByteArray branch="FT\n500 1000 200 1000 12 1\n";
        const QList<QByteArray> lines={trunk, trunk+"FT\n500 900 200 900 12 1\n",trunk+"FT\n500 1000 500 800 12 1\n",
            trunk+branch+"FV\n200 1000 60 20\n",trunk+"FT\n500 1000 200 1000 12 1 0\n",trunk+"FT\n500 1000 200 1000 14 1\n",
            trunk+"FT\n500 1000 489 1000 12 1\n",trunk+"FT\n500 500 470 500 12 1\n",branch+"FT\n500 500 500 1000 12 1\n"};
        for (const auto& tracks : lines) {
            auto data=base;
            data.insert(data.indexOf("ENDPCB"),tracks);
            pt::BoardEditSession s;
            s.reset(pt::LegacyPcbReader::parse(data).document);
            QVERIFY(s.document());
            const pt::BoardAutomation source(s,net);
            const auto choices=source.cleanup(0,pt::FinishPass::Stubs);
            QVERIFY2(choices.stubChoices().isEmpty() && !choices.preview(),tracks.constData());
            QVERIFY(!source.cleanup(0,pt::FinishPass::Stubs,{},pt::RouteStubEnd{{200,1000},1,12}).apply(s,net));
            QVERIFY(!s.dirty() && !s.canUndo());
        }
    }
    void mixedWidthBoardStub() {
        constexpr auto pass=pt::FinishPass::Stubs;
        pt::StudioDocument board;
        board.parts={{1,{500,500},0},{2,{500,1500},0}};
        const auto base=board.encode();
        const auto parts=base.mid(base.indexOf("COMP"),base.indexOf("ENDPCB")-base.indexOf("COMP"));
        const QByteArray frame="PCB FILE 4\nFT\n-500 -100 2500 -100 8 11 0\nFT\n2500 -100 2500 1900 8 11 0\n"
            "FT\n2500 1900 -500 1900 8 11 0\nFT\n-500 1900 -500 -100 8 11 0\n";
        const QByteArray via=" FV \r\n +0500\t1000 060 020 \r\n",tail="ENDPCB\n\x1a";
        const QByteArray trunk="FT\n500 500 500 750 24 1\nFT\n500 750 500 1000 024 1\nFT\n500 1000 500 1500 16 6\n";
        const QByteArray wide="FT\n500 1000 -200 1000 020 6\n",stepped="FT\n500 750 100 750 14 1\nFT\n100 750 -200 750 12 1\n";
        const QByteArray inner="FT\n500 1000 -200 1000 8 3\n",other="FT\n800 500 800 1500 12 6\n";
        const QByteArray first="FT\n-200 1000 100 1000 10 1\n",last=" FT \r\n500 1000 100 1000 010 1\r\n";
        const QByteArray silk="FS\r\n100 1700 80 0 6 7\r\nTP1\r\n";
        const auto net=pt::LegacyNetlistReader::parse("(\nA\nR1-1\nR2-1\n)\n(\nB\nR1-2\nR2-2\n)\n").netlist;
        const auto input=frame+last+wide+via+inner+parts+stepped+first+other+trunk+tail;
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(input).document);
        QVERIFY(s.addArtwork(s.revision(),pt::BoardText{{100,1700},80,0,6,7,false,"TP1"}));
        s.markSaved();
        const pt::BoardAutomation source(s,net);
        const auto scan=source.cleanup(0,pass);
        QVERIFY2(scan.stubChoices().size()==1,qPrintable(scan.report()));
        QCOMPARE(scan.protectedStubs().size(),3);
        QVERIFY(scan.report().contains("可预览剪除 1 条，受保护 3 条"));
        for (const auto& item : scan.protectedStubs()) {
            QVERIFY(item.readOnly());
            const auto denied=scan.cleanup(0,pass,{},item.tip());
            QVERIFY(!denied.preview() && !denied.apply(s,net));
            QVERIFY(denied.stubChoices().isEmpty() && denied.protectedStubs().isEmpty());
            QVERIFY(denied.report().contains("保护原因"));
            if (item.layer==1) {
                QCOMPARE(item.path,QPolygonF({{-200,750},{100,750},{500,750}}));
                QVERIFY(item.description().contains("12 变为 14 mil"));
            } else if (item.layer==3) {
                QCOMPARE(item.path.first(),QPointF(-200,1000));
                QVERIFY(item.endsAtVia && item.description().contains("唯一"));
            } else {
                QCOMPARE(item.layer,6);
                QVERIFY(item.endsAtVia && item.description().contains("16 mil"));
            }
        }
        const auto& branch=scan.stubChoices().first();
        QVERIFY(!branch.readOnly());
        QCOMPARE(branch.path,QPolygonF({{-200,1000},{100,1000},{500,1000}}));
        QCOMPARE(branch.width,10);
        QVERIFY(branch.endsAtVia && !scan.apply(s,net));
        for (const auto& tip : QList<pt::RouteStubEnd>{{{-200,1000},6,20},{{-200,750},1,12},{{-200,1000},3,8},
                                                      {{-200,1000},1,12},{{-200,1000},1,0}})
            QVERIFY(!source.cleanup(0,pass,{},tip).preview());
        pt::SpacingRules strict;
        strict.gaps[5]=221;
        QVERIFY(!source.cleanup(0,pass,strict,branch.tip()).preview());
        const auto plan=source.cleanup(0,pass,{},branch.tip());
        QVERIFY2(plan.preview(),qPrintable(plan.report()));
        QVERIFY(plan.report().contains("线宽 10 mil") && plan.report().contains("700.0 mil"));
        QVERIFY(plan.stubChoices().isEmpty() && plan.protectedStubs().isEmpty());
        const auto blockedAfterPreview=plan.cleanup(0,pass,{},scan.protectedStubs().first().tip());
        QVERIFY(!blockedAfterPreview.preview() && !blockedAfterPreview.apply(s,net) && !s.dirty());
        const auto expected=frame+wide+via+inner+parts+stepped+other+trunk+silk+tail;
        QCOMPARE(plan.preview()->sourceBytes,expected);
        QVERIFY(!s.dirty() && plan.apply(s,net));
        const auto protectedOnly=pt::BoardAutomation(s,net).cleanup(0,pass);
        QVERIFY(protectedOnly.stubChoices().isEmpty() && protectedOnly.protectedStubs().size()==3);
        QVERIFY(!protectedOnly.preview() && !protectedOnly.apply(s,net));
        QVERIFY(protectedOnly.report().contains("可预览剪除 0 条，受保护 3 条"));
        QVERIFY(s.undo() && !s.dirty() && !plan.apply(s,net));
        QTemporaryDir dir;
        QCOMPARE(pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("undo.pcb"),s,s.revision(),net.get()).bytes,
                 frame+last+wide+via+inner+parts+stepped+first+other+trunk+silk+tail);
        QVERIFY(s.redo());
        QCOMPARE(pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("cut.pcb"),s,s.revision(),net.get()).bytes,expected);
        QCOMPARE(s.original()->sourceBytes,input);
    }
    void boardStubsAtLayerChange() {
        constexpr auto pass=pt::FinishPass::Stubs;
        pt::StudioDocument board;
        board.parts={{1,{500,500},0},{2,{500,1500},0}};
        const auto base=board.encode();
        const auto parts=base.mid(base.indexOf("COMP"),base.indexOf("ENDPCB")-base.indexOf("COMP"));
        const QByteArray start="PCB FILE 4\nFT\n-500 -100 2500 -100 8 11 0\nFT\n2500 -100 2500 1900 8 11 0\n"
            "FT\n2500 1900 -500 1900 8 11 0\nFT\n-500 1900 -500 -100 8 11 0\n";
        const QByteArray via=" FV \r\n +0500\t1000 060 020 \r\n",tail="ENDPCB\n\x1a";
        const QByteArray trunk="FT\n500 500 500 1000 12 1\nFT\n500 1000 500 1500 12 6\n";
        const QByteArray top="FT\n-200 1000 500 1000 012 1\n",bottom="FT\n500 1000 -200 1000 012 6\n";
        const QByteArray inner="FT\n500 1000 -200 1000 12 3\n",other="FT\n800 500 800 1500 12 6\n";
        const auto net=pt::LegacyNetlistReader::parse("(\nA\nR1-1\nR2-1\n)\n(\nB\nR1-2\nR2-2\n)\n").netlist;
        const auto input=start+bottom+via+inner+parts+top+other+trunk+tail;
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(input).document);
        const pt::BoardAutomation source(s,net);
        const auto list=source.cleanup(0,pass);
        QVERIFY2(list.stubChoices().size()==2,qPrintable(list.report()));
        const auto a=list.stubChoices().first().tip(),b=list.stubChoices().last().tip();
        QCOMPARE(a.point,QPoint(-200,1000));
        QCOMPARE(a.point,b.point);
        QCOMPARE(a.layer,1);
        QCOMPARE(b.layer,6);
        for (int layer : {0,2,3,7,13}) QVERIFY(!source.cleanup(0,pass,{},pt::RouteStubEnd{a.point,layer,12}).preview());
        const auto cutTop=source.cleanup(0,pass,{},a);
        const auto cutBottom=source.cleanup(0,pass,{},b);
        QVERIFY2(cutTop.preview(),qPrintable(cutTop.report()));
        QVERIFY2(cutBottom.preview(),qPrintable(cutBottom.report()));
        QVERIFY(cutBottom.report().contains("第 6 层悬空端") && cutBottom.report().contains("保留终点过孔"));
        QCOMPARE(cutTop.preview()->sourceBytes,start+bottom+via+inner+parts+other+trunk+tail);
        QCOMPARE(cutBottom.preview()->sourceBytes,start+via+inner+parts+top+other+trunk+tail);
        QVERIFY(cutBottom.apply(s,net) && !cutTop.apply(s,net));
        const auto next=pt::BoardAutomation(s,net).cleanup(0,pass);
        QCOMPARE(next.stubChoices().size(),1);
        QCOMPARE(next.stubChoices().first().layer,1);
        QVERIFY(!next.cleanup(0,pass,{},b).preview());
        const auto remaining=next.cleanup(0,pass,{},a);
        QVERIFY(remaining.apply(s,net));
        QCOMPARE(remaining.preview()->sourceBytes,start+via+inner+parts+other+trunk+tail);
        QVERIFY(pt::BoardAutomation(s,net).cleanup(0,pass).stubChoices().isEmpty());
        QVERIFY(s.undo() && s.undo() && !s.dirty());
        QCOMPARE(pt::LegacyPcbWriter::prepare(*s.original(),*s.document()).bytes,input);
        auto touch=input;
        touch.insert(touch.indexOf("ENDPCB"),"FT\n300 1010 700 1010 12 4\n");
        s.reset(pt::LegacyPcbReader::parse(touch).document);
        const auto denied=pt::BoardAutomation(s,net).cleanup(0,pass,{},b);
        QVERIFY(!denied.preview() && denied.report().contains("非端点"));
        QVERIFY(!s.canUndo());
    }
    void selectSecondViaPair() {
        constexpr auto pass=pt::FinishPass::TwoVias;
        pt::StudioDocument board;
        board.parts={{1,{500,500},0},{2,{500,1500},0}};
        const auto base=board.encode();
        const auto parts=base.mid(base.indexOf("COMP"),base.indexOf("ENDPCB")-base.indexOf("COMP"));
        const QByteArray frame="PCB FILE 4\nFT\n-100 -100 2900 -100 8 11\nFT\n2900 -100 2900 1900 8 11\n"
            "FT\n2900 1900 -100 1900 8 11\nFT\n-100 1900 -100 -100 8 11\n";
        const QByteArray a="FV\n500 650 50 20\n",b="FV\n500 850 60 20\n";
        const QByteArray c=" FV \r\n+0500\t1150 060 020\r\n",d="FV\n500 1350 70 30\n";
        const QByteArray keep="FT\n+0500 650 500 850 012 +06\n",target=" FT \r\n500 1350  +0500 1150 012\t+03  \r\n";
        const QByteArray moved=" FT \r\n500 1350  +0500 1150 012\t1  \r\n";
        const QByteArray outer="FT\n500 500 500 650 12 1\nFT\n500 850 500 1150 12 1\nFT\n500 1350 500 1500 12 1\n";
        const QByteArray other="FT\n800 500 800 1500 12 6\nFT\n100 1700 300 1700 8 7\n";
        const QByteArray tail="ENDPCB\n\x1a",silk="FS\r\n1000 1700 80 0 6 7\r\nFV\r\n";
        const auto input=frame+c+other+keep+a+parts+target+d+outer+b+tail;
        const auto net=pt::LegacyNetlistReader::parse("(\nA\nR1-1\nR2-1\n)\n(\nB\nR1-2\nR2-2\n)\n").netlist;
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(input).document);
        QVERIFY(s.addArtwork(s.revision(),pt::BoardText{{1000,1700},80,0,6,7,false,"FV"}));
        s.markSaved();
        const auto scan=pt::BoardAutomation(s,net).cleanup(0,pass);
        QVERIFY2(!scan.preview() && scan.viaChoices().size()==2,qPrintable(scan.report()));
        QVERIFY(!scan.apply(s,net));
        const auto first=scan.viaChoices().first(),second=scan.viaChoices().last();
        QVERIFY(first.bridge && second.bridge && first.bridge->lines.first()<second.bridge->lines.first());
        QCOMPARE(first.start.center,QPoint(500,650));
        QCOMPARE(second.start.center,QPoint(500,1350));
        QCOMPARE(second.bridge->end.center,QPoint(500,1150));
        QCOMPARE(second.bridge->lines,QList<qsizetype>{input.left(input.indexOf(target)).count('\n')+1});
        QCOMPARE(second.layer,3);
        QCOMPARE(second.bridge->targetLayer,1);
        QCOMPARE(second.start.diameter,70);
        QCOMPARE(second.bridge->end.drill,20);
        const auto plan=scan.cleanup(0,pass,{}, {},second);
        QVERIFY2(plan.preview() && plan.viaChoices().isEmpty(),qPrintable(plan.report()));
        QVERIFY(plan.report().contains(second.description()));
        const auto expected=frame+other+keep+a+parts+moved+outer+b+silk+tail;
        QCOMPARE(plan.preview()->sourceBytes,expected);
        for (int field=0;field<13;++field) {
            auto wrong=second;
            switch (field) {
            case 0: wrong.bridge->rows=first.bridge->rows; break;
            case 1: ++wrong.bridge->lines.first(); break;
            case 2: ++wrong.bridge->targetLayer; break;
            case 3: ++wrong.bridge->end.index; break;
            case 4: ++wrong.bridge->end.line; break;
            case 5: ++wrong.bridge->end.center.rx(); break;
            case 6: ++wrong.bridge->end.diameter; break;
            case 7: ++wrong.bridge->end.drill; break;
            case 8: wrong.start=first.start; break;
            case 9: wrong.bridge.reset(); break;
            case 10: ++wrong.layer; break;
            case 11: ++wrong.width; break;
            case 12: std::swap(wrong.start,wrong.bridge->end); break;
            }
            const auto denied=plan.cleanup(0,pass,{}, {},wrong);
            QVERIFY(!denied.preview() && denied.viaChoices().isEmpty() && !denied.apply(s,net));
        }
        QVERIFY(!plan.cleanup(0,pt::FinishPass::MinimizeVias,{}, {},second).preview());
        QVERIFY(!plan.cleanup(1,pass,{}, {},second).preview());
        QVERIFY(!s.dirty() && plan.apply(s,net));
        const auto now=pt::BoardAutomation(s,net).cleanup(0,pass);
        QCOMPARE(now.viaChoices().size(),1);
        QVERIFY(!now.cleanup(0,pass,{}, {},first).preview());
        QVERIFY(now.cleanup(0,pass,{}, {},now.viaChoices().first()).preview());
        QTemporaryDir dir;
        QVERIFY(s.undo() && !s.dirty() && !plan.apply(s,net));
        QCOMPARE(pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("before.pcb"),s,s.revision(),net.get()).bytes,
                 frame+c+other+keep+a+parts+target+d+outer+b+silk+tail);
        QVERIFY(s.redo());
        QCOMPARE(pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("after.pcb"),s,s.revision(),net.get()).bytes,expected);
        QCOMPARE(s.original()->sourceBytes,input);
    }
    void splitViaPairRecords() {
        constexpr auto pass=pt::FinishPass::TwoVias;
        pt::StudioDocument board;
        board.parts={{1,{500,500},0},{2,{500,1500},0}};
        const auto base=board.encode();
        const auto edge=base.left(base.indexOf("COMP"));
        const auto parts=base.mid(edge.size(),base.indexOf("ENDPCB")-edge.size());
        const QByteArray first="FV\n500 750 50 20\n",last=" FV \r\n+0500\t1250 060 020\r\n";
        const QByteArray outer="FT\n500 500 500 750 12 1\nFT\n500 1250 500 1500 12 1\n";
        const QByteArray keep="FT\n+0800 500 800 1500 012 +06\nFT\n100 1700 300 1700 8 7\n";
        const QByteArray mid=" FT \r\n500 1050  +0500 950 012\t+03  \r\n",mid1=" FT \r\n500 1050  +0500 950 012\t1  \r\n";
        const QByteArray lo="FT\n500 750 500 950 12 003\n",lo1="FT\n500 750 500 950 12 1\n";
        const QByteArray hi="FT\n500 1050 500 1250 12 3\r\n",hi1="FT\n500 1050 500 1250 12 1\r\n";
        const QByteArray tail="ENDPCB\n\x1a",silk="FS\r\n1000 1700 80 0 6 7\r\nFT\r\n";
        const auto input=edge+mid+first+parts+hi+last+keep+lo+outer+tail;
        const auto net=pt::LegacyNetlistReader::parse("(\nA\nR1-1\nR2-1\n)\n(\nB\nR1-2\nR2-2\n)\n").netlist;
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(input).document);
        QVERIFY(s.addArtwork(s.revision(),pt::BoardText{{1000,1700},80,0,6,7,false,"FT"}));
        s.markSaved();
        const auto scan=pt::BoardAutomation(s,net).cleanup(0,pass);
        QVERIFY2(!scan.preview() && scan.viaChoices().size()==1,qPrintable(scan.report()));
        const auto pair=scan.viaChoices().first();
        QVERIFY(pair.bridge);
        QCOMPARE(pair.start.center,QPoint(500,1250));
        QCOMPARE(pair.bridge->end.center,QPoint(500,750));
        QList<qsizetype> rows;
        for (const auto& record : {mid,hi,lo}) rows.append(input.left(input.indexOf(record)).count('\n')+1);
        QCOMPARE(pair.bridge->lines,rows);
        QVERIFY(pair.description().contains("3 段"));
        for (int i=0;i<6;++i) {
            auto altered=pair;
            auto& bridge=*altered.bridge;
            switch (i) {
            case 0: bridge.rows.removeLast(); break;
            case 1: bridge.lines.removeAt(1); break;
            case 2: bridge.rows.swapItemsAt(1,2); break;
            case 3: bridge.rows[2]=bridge.rows[1]; break;
            case 4: bridge.rows.clear(); break;
            case 5: ++bridge.lines.last(); break;
            }
            const auto bad=scan.cleanup(0,pass,{}, {},altered);
            QVERIFY(!bad.preview() && !bad.apply(s,net));
        }
        pt::SpacingRules rules;
        rules.gaps[5]=221;
        QVERIFY(!scan.cleanup(0,pass,rules,{},pair).preview());
        rules.gaps[5]=220;
        const auto plan=scan.cleanup(0,pass,rules,{},pair);
        QVERIFY2(plan.preview(),qPrintable(plan.report()));
        const auto expected=edge+mid1+parts+hi1+keep+lo1+outer+silk+tail;
        QCOMPARE(plan.preview()->sourceBytes,expected);
        QVERIFY(!s.dirty() && plan.apply(s,net));
        QVERIFY(s.document()->vias.isEmpty());
        QCOMPARE(s.document()->tracks.size(),s.original()->tracks.size());
        QTemporaryDir dir;
        QVERIFY(s.undo() && !s.dirty() && !plan.apply(s,net));
        QCOMPARE(pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("before.pcb"),s,s.revision(),net.get()).bytes,
                 edge+mid+first+parts+hi+last+keep+lo+outer+silk+tail);
        QVERIFY(s.redo());
        QCOMPARE(pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("after.pcb"),s,s.revision(),net.get()).bytes,expected);
        QCOMPARE(s.original()->sourceBytes,input);
        for (const auto& replacement : QList<QByteArray>{"FT\n500 1050 500 1250 12 3 0\n",
                "FT\n500 1050 500 1250 12 3 1\n","FT\n500 1051 500 1250 12 3\n",
                "FT\n500 1050 500 1250 10 3\n",hi+"FT\n500 1050 700 1050 12 3\n"}) {
            auto modified=input;
            modified.replace(hi,replacement);
            s.reset(pt::LegacyPcbReader::parse(modified).document);
            QVERIFY(s.document());
            const auto rejected=pt::BoardAutomation(s,net).cleanup(0,pass);
            QVERIFY(!rejected.preview() && rejected.viaChoices().isEmpty() && !s.canUndo());
        }
    }
    void cleanupOneInlineVia() {
        constexpr auto pass=pt::FinishPass::MinimizeVias;
        pt::StudioDocument board;
        board.parts={{1,{500,500},0},{2,{500,1500},0}};
        const auto bytes=board.encode();
        const auto edge=bytes.left(bytes.indexOf("COMP"));
        const auto parts=bytes.mid(edge.size(),bytes.indexOf("ENDPCB")-edge.size());
        const QByteArray wire="FT\n+0500  800 500 500 012 1\nFT\n500 1200 500 800 12 1\nFT\n500 1200 500 1500 12 1\n";
        const QByteArray other="FV\n800 1000 60 20\nFT\n800 500 800 1000 12 1\nFT\n800 1000 800 1500 12 6\n";
        const QByteArray top="FV\n500 800 50 20\n",bottom=" FV \r\n+0500\t1200  060 020\r\n";
        const QByteArray tail="ENDPCB\n\x1a",input=edge+other+bottom+parts+wire+top+tail;
        const QByteArray pins="(\nA\nR1-1\nR2-1\n)\n(\nB\nR1-2\nR2-2\n)\n";
        const auto net=pt::LegacyNetlistReader::parse(pins).netlist;
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(input).document);
        const pt::BoardAutomation source(s,net);
        QVERIFY(!source.cleanup(1,pass).preview());
        const auto scan=source.cleanup(0,pass);
        QVERIFY2(!scan.preview() && scan.viaChoices().size()==2,qPrintable(scan.report()));
        QVERIFY(!scan.apply(s,net));
        const auto keep=scan.viaChoices().first(),remove=scan.viaChoices().last();
        const auto& firstHole=keep.start;
        const auto& secondHole=remove.start;
        QCOMPARE(firstHole.center,QPoint(500,1200));
        QCOMPARE(secondHole.center,QPoint(500,800));
        QCOMPARE(secondHole.line,input.left(input.indexOf(top)).count('\n')+1);
        QCOMPARE(remove.layer,1);
        QCOMPARE(remove.width,12);
        QCOMPARE(secondHole.diameter,50);
        QCOMPARE(secondHole.drill,20);
        pt::SpacingRules strict;
        strict.gaps[5]=221;
        QVERIFY(!source.cleanup(0,pass,strict,{},remove).preview());
        strict.gaps[5]=220;
        const auto picked=scan.cleanup(0,pass,strict,{},remove);
        QVERIFY2(picked.preview(),qPrintable(picked.report()));
        QVERIFY(picked.viaChoices().isEmpty() && picked.report().contains(remove.description()));
        QCOMPARE(picked.preview()->sourceBytes,edge+other+bottom+parts+wire+tail);
        for (int field=0;field<11;++field) {
            auto wrong=remove;
            switch (field) {
            case 0: wrong.start.index=firstHole.index; break;
            case 1: wrong.start.line=firstHole.line; break;
            case 2: wrong.start.center=firstHole.center; break;
            case 3: ++wrong.start.diameter; break;
            case 4: ++wrong.start.drill; break;
            case 5: ++wrong.layer; break;
            case 6: ++wrong.width; break;
            case 7: ++wrong.revision; break;
            case 8: wrong.boardDigest.clear(); break;
            case 9: wrong.networkDigest.clear(); break;
            case 10: wrong.start.index=0; break;
            }
            const auto denied=picked.cleanup(0,pass,{}, {},wrong);
            QVERIFY(!denied.preview() && denied.viaChoices().isEmpty() && !denied.apply(s,net));
        }
        QVERIFY(!source.cleanup(1,pass,{}, {},remove).preview());
        QVERIFY(!source.cleanup(0,pt::FinishPass::Loops,{}, {},remove).preview());
        QVERIFY(!source.cleanup(0,pass,{},pt::RouteStubEnd{{500,800},1,12},remove).preview());
        const auto first=source.cleanup(0,pass,{}, {},keep);
        QVERIFY2(first.preview(),qPrintable(first.report()));
        QVERIFY(first.report().contains("(500, 1200)"));
        QCOMPARE(first.preview()->sourceBytes,edge+other+parts+wire+top+tail);
        QVERIFY(!first.apply(s,pt::LegacyNetlistReader::parse(pins).netlist));
        QVERIFY(!s.canUndo() && first.apply(s,net));
        s.markSaved();
        QVERIFY(!picked.apply(s,net));
        const auto next=pt::BoardAutomation(s,net).cleanup(0,pass);
        QVERIFY(!next.preview() && next.viaChoices().size()==1);
        QCOMPARE(next.viaChoices().first().start.center,secondHole.center);
        QVERIFY(!next.cleanup(0,pass,{}, {},remove).preview());
        const auto second=next.cleanup(0,pass,{}, {},next.viaChoices().first());
        QVERIFY2(second.preview(),qPrintable(second.report()));
        QCOMPARE(second.preview()->sourceBytes,edge+other+parts+wire+tail);
        QVERIFY(second.apply(s,net));
        QCOMPARE(s.document()->vias.size(),1);
        QCOMPARE(s.document()->vias.first().center,QPointF(800,1000));
        QVERIFY(!pt::BoardAutomation(s,net).cleanup(0,pass).preview());
        QVERIFY(s.undo() && !s.dirty() && !second.apply(s,net));
        QVERIFY(s.undo() && !s.canUndo());
        QCOMPARE(pt::LegacyPcbWriter::prepare(*s.original(),*s.document()).bytes,input);
        QVERIFY(s.redo() && s.redo());
        QTemporaryDir dir;
        QCOMPARE(pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("out.pcb"),s,s.revision(),net.get()).bytes,
                 edge+other+parts+wire+tail);

        s.reset(pt::LegacyPcbReader::parse(input).document);
        QVERIFY(s.addArtwork(s.revision(),pt::BoardText{{100,1700},80,0,6,7,false,"TP1"}));
        s.markSaved();
        const auto manual=pt::BoardAutomation(s,net).cleanup(0,pass);
        QCOMPARE(manual.viaChoices().size(),2);
        QVERIFY(!manual.cleanup(0,pass,{}, {},remove).preview());
        const auto target=manual.cleanup(0,pass,{}, {},manual.viaChoices().last());
        QVERIFY2(target.apply(s,net),qPrintable(target.report()));
        const QByteArray silk="FS\r\n100 1700 80 0 6 7\r\nTP1\r\n";
        const auto kept=edge+other+bottom+parts+wire;
        QCOMPARE(pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("second.pcb"),s,s.revision(),net.get()).bytes,kept+silk+tail);
        QVERIFY(s.undo() && !s.dirty() && !target.apply(s,net));
        QCOMPARE(pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("before.pcb"),s,s.revision(),net.get()).bytes,kept+top+silk+tail);
        QVERIFY(s.redo());
        QCOMPARE(s.original()->sourceBytes,input);
    }
    void rejectNonInlineVia() {
        pt::StudioDocument board;
        board.parts={{1,{500,500},0},{2,{500,1500},0}};
        const auto net=pt::LegacyNetlistReader::parse("(\nA\nR1-1\nR2-1\n)\n(\nB\nR1-2\nR2-2\n)\n").netlist;
        const QByteArray lead="FT\n500 500 500 1000 12 1\n",out="FT\n500 1000 500 1500 12 1\n";
        const QList<QByteArray> cases={
            lead+"FT\n500 1000 500 1500 12 6\n",lead+"FT\n500 1000 500 1500 18 1\n",
            lead+out+"FT\n500 1000 100 1000 12 1\n",lead+out+"FT\n450 1010 550 1010 12 6\n",
            "FT\n500 500 500 1500 12 1\n","FT\n500 500 500 980 12 1\nFT\n500 1020 500 1500 12 1\n",
            lead+"FT\n500 1000 200 1000 12 1\nFT\n200 1000 200 1500 12 1\nFT\n200 1500 500 1500 12 1\n"};
        for (const auto& lines : cases) {
            auto bytes=board.encode();
            bytes.insert(bytes.indexOf("ENDPCB"),"FV\n500 1000 60 20\n"+lines);
            pt::BoardEditSession s;
            s.reset(pt::LegacyPcbReader::parse(bytes).document);
            QVERIFY(s.document());
            QCOMPARE(pt::analyzeCopper(*s.document(),*net).nets.first().state,pt::CopperNetState::Connected);
            const auto result=pt::BoardAutomation(s,net).cleanup(0,pt::FinishPass::MinimizeVias);
            QVERIFY2(!result.preview() && result.viaChoices().isEmpty() && result.report().contains("未找到"),qPrintable(result.report()));
            const auto& v=s.document()->vias.first();
            const pt::BoardViaChoice forged{{0,v.source.line,v.center.toPoint(),v.diameter,v.drill},1,12,
                                             s.revision(),s.document()->sha256,net->sha256,{}};
            const auto denied=result.cleanup(0,pt::FinishPass::MinimizeVias,{}, {},forged);
            QVERIFY(!denied.preview() && !denied.apply(s,net));
            QVERIFY(!result.apply(s,net) && !s.canUndo() && !s.dirty());
        }
    }
    void rebuildOneBoardNet() {
        pt::StudioDocument board;
        board.parts={{1,{500,500},0},{2,{500,1500},0}};
        auto base=board.encode();
        const auto net=pt::LegacyNetlistReader::parse("(\nA\nR1-1\nR2-1\n)\n(\nB\nR1-2\nR2-2\n)\n").netlist;
        const QByteArray first="FT\n500 500 500 1000 12 1\n",last="FT\n500 1000 500 1500 12 6\n";
        const QByteArray via="FV\n500 1000 60 20\n",other="FT\n+0800  500 800 1500 012 1\n";
        base.insert(base.indexOf("COMP"),other);
        auto bytes=base;
        bytes.insert(bytes.indexOf(other),via+last);
        bytes.insert(bytes.indexOf("ENDPCB"),first);
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(bytes).document);
        const pt::BoardAutomation source(s,net);
        QVERIFY(!source.reroute({6},50,18,-1).preview());
        QVERIFY(!source.reroute({},50,18,0).preview());
        QVERIFY(!s.dirty());
        const auto plan=source.reroute({6},50,18,0);
        QVERIFY2(plan.preview(),qPrintable(plan.report()));
        base.insert(base.indexOf("ENDPCB"),"FT\r\n500 500 500 1500 18 6\r\n");
        QCOMPARE(plan.preview()->sourceBytes,base);
        QVERIFY(plan.apply(s,net));
        QVERIFY(!s.document()->vias.size());
        QVERIFY(!pt::BoardAutomation(s,net).reroute({6},50,18,0).preview());
        QVERIFY(s.undo() && !s.dirty() && !plan.apply(s,net));
        QCOMPARE(pt::LegacyPcbWriter::prepare(*s.original(),*s.document()).bytes,bytes);
        bytes.insert(bytes.indexOf("ENDPCB"),"FT\n500 1500 300 1500 12 6\n");
        s.reset(pt::LegacyPcbReader::parse(bytes).document);
        QVERIFY(!pt::BoardAutomation(s,net).reroute({6},50,18,0).preview());
        QVERIFY(!s.canUndo());
    }
    void oneAirwireAtATime() {
        pt::StudioDocument board;
        board.parts={{1,{500,500},0},{2,{1500,500},0}};
        const auto net=pt::LegacyNetlistReader::parse("(\nSIG\nR1-1\nR1-2\nR2-1\nR2-2\n)\n").netlist;
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(board.encode()).document);
        const pt::BoardAutomation source(s,net);
        for (const auto& bad : QList<QList<qsizetype>>{{0},{0,0},{-1,2},{0,3},{1,4},{1,2,3}})
            QVERIFY(!source.route({1},50,12,-1,bad).preview());
        QVERIFY(!source.route({1},50,12,0,{1,2}).preview());
        const auto wire=source.route({1},50,12,-1,{2,1});
        QVERIFY2(wire.preview(),qPrintable(wire.report()));
        QVERIFY(wire.report().contains("本网络剩余 2 条"));
        QVERIFY(wire.apply(s,net));
        QCOMPARE(s.document()->tracks.size(),5);
        QCOMPARE(s.document()->tracks.last().start,QPointF(800,500));
        QCOMPARE(s.document()->tracks.last().end,QPointF(1500,500));
        const pt::BoardAutomation rest(s,net);
        QVERIFY(!rest.route({1},50,12,-1,{1,2}).preview());
        const auto all=rest.route({6},50,16,0);
        QVERIFY2(all.preview(),qPrintable(all.report()));
        QVERIFY(all.apply(s,net));
        QCOMPARE(s.document()->tracks.size(),7);
        QVERIFY(s.undo() && s.undo() && !s.dirty());
    }
    void automaticRouting() {
        pt::StudioDocument board;
        board.parts={{1,{500,500},0},{2,{2200,1500},0}};
        auto bytes=board.encode();
        bytes.replace("\r\n","\n");
        bytes+='\x1a';
        auto net=pt::LegacyNetlistReader::parse("(\nA\nR1-1\nR2-1\n)\n(\nB\nR1-2\nR2-2\n)\n").netlist;
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(bytes).document);
        const auto placement=pt::BoardAutomation(s,net).place({"R1"},50,50);
        QVERIFY(placement.apply(s,net));
        const auto placed=s.document();
        const pt::BoardAutomation source(s,net);
        QVERIFY(!source.route({},50,12).preview());
        QVERIFY(!source.route({1,1},50,12).preview());
        QVERIFY(!source.route({1},50,7).preview());
        QVERIFY(!source.route({1},24,12).preview());
        QVERIFY(!source.route({1},50,12,-2).preview());
        QVERIFY(!source.route({1},50,12,2).preview());
        pt::BoardRoutingRules rules;
        rules.passes={pt::RoutePass::Horizontal};
        QVERIFY(!source.route({1},50,12,-1,{},rules).preview());
        rules.passes={pt::RoutePass::Vertical};
        rules.directions={{1,pt::WireBias::Horizontal},{6,pt::WireBias::Vertical}};
        const auto preferred=source.route({1,6},50,12,-1,{},rules);
        QVERIFY2(preferred.preview(),qPrintable(preferred.report()));
        QCOMPARE(preferred.preview()->tracks.last().layer,6);
        rules.spacing.gaps[5]=300;
        QVERIFY(!source.route({1,6},50,12,-1,{},rules).preview());
        rules.spacing.gaps[5]=9;
        QVERIFY(!source.route({1,6},50,12,-1,{},rules).preview());
        rules.spacing.gaps[5]=10;
        rules.passes.clear();
        QVERIFY(!source.route({1,6},50,12,-1,{},rules).preview());
        const auto first=source.route({1},50,12,0);
        const auto second=source.route({6},50,16,1);
        QVERIFY2(first.preview(),qPrintable(first.report()));
        QVERIFY2(second.preview(),qPrintable(second.report()));
        QVERIFY(first.report().contains("剩余 1 网"));
        QVERIFY(first.apply(s,net));
        QCOMPARE(s.document()->tracks.size(),5);
        QCOMPARE(s.document()->tracks.last().start.x(),500.0);
        QVERIFY(!second.apply(s,net));
        const pt::BoardAutomation rest(s,net);
        QVERIFY(!rest.route({1},50,12,0).preview());
        const auto finish=rest.route({6},50,16,1);
        QVERIFY2(finish.preview(),qPrintable(finish.report()));
        QVERIFY(finish.apply(s,net));
        QCOMPARE(s.document()->tracks.size(),6);
        QCOMPARE(s.document()->tracks.last().start.x(),800.0);
        QCOMPARE(s.document()->tracks.last().layer,6);
        QVERIFY(s.undo() && s.undo());
        const auto plan=pt::BoardAutomation(s,net).route({3},50,20);
        QVERIFY2(plan.preview(),qPrintable(plan.report()));
        QCOMPARE(s.document()->components.last().origin,placed->components.last().origin);
        QVERIFY(!plan.apply(s,{}));
        QVERIFY(plan.apply(s,net));
        QCOMPARE(s.document()->tracks.size(),6);
        for (int i=4;i<6;++i) {
            const auto& t=s.document()->tracks.at(i);
            QCOMPARE(t.width,20); QCOMPARE(t.layer,3);
            QCOMPARE(t.start.x(),t.end.x());
        }
        auto expected=placement.preview()->sourceBytes;
        QVERIFY(plan.preview()->sourceBytes.startsWith(expected.left(expected.indexOf("ENDPCB"))));
        QVERIFY(plan.preview()->sourceBytes.endsWith("ENDPCB\n\x1a"));
        QVERIFY(!pt::BoardAutomation(s,net).route({3},50,20).preview());
        QVERIFY(s.undo());
        QCOMPARE(s.document()->tracks.size(),4);
        QCOMPARE(s.document()->components.last().origin,placed->components.last().origin);
        QVERIFY(!plan.apply(s,net));
        QVERIFY(s.redo() && s.undo() && s.undo() && !s.dirty());
    }
    void automaticLayout() {
        pt::StudioDocument board;
        board.parts={{1,{500,500},0},{2,{2200,1500},0}};
        auto bytes=board.encode();
        bytes.replace("FT\r\n0 0 3000 0 8 11 0\r\n","FT\n  0 0 3000 0  8 11\n");
        bytes+='\x1a';
        const auto net=pt::LegacyNetlistReader::parse("(\nA\nR1-1\nR2-1\n)\n(\nB\nR1-2\nR2-2\n)\n").netlist;
        const auto partial=pt::LegacyNetlistReader::parse("(\nA\nR1-1\nR2-1\n)\n").netlist;
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(bytes).document);
        QVERIFY(net && partial && s.document());
        const auto start=s.document();
        const pt::BoardAutomation source(s,net);
        QVERIFY(!pt::BoardAutomation(s,partial).place({},50,50).preview());
        QVERIFY(!source.place({"R1","R2"},50,50).preview());
        QVERIFY(!source.place({"R3"},50,50).preview());
        const auto plan=source.place({"R1"},50,50);
        QVERIFY2(plan.preview(),qPrintable(plan.report()));
        QCOMPARE(start,s.document());
        QVERIFY(!plan.apply(s,partial));
        QVERIFY(plan.apply(s,net));
        QCOMPARE(s.document()->components.first().origin,QPointF(500,500));
        QVERIFY(s.document()->components.last().origin!=QPointF(2200,1500));
        QVERIFY(!s.componentNetworkMatches(partial.get()));
        QTemporaryDir dir;
        const auto path=dir.filePath("placed.pcb");
        QVERIFY(!pt::LegacyPcbWriter::saveRecordCopy(path,s,s.revision()).succeeded());
        QVERIFY(pt::LegacyPcbWriter::saveRecordCopy(path,s,s.revision(),net.get()).succeeded());
        QCOMPARE(read(path),plan.preview()->sourceBytes);
        QVERIFY(read(path).startsWith(bytes.left(bytes.indexOf("COMP\r\nR2"))) && read(path).endsWith("ENDPCB\r\n\x1a"));
        QVERIFY(s.undo() && !s.dirty() && !s.canUndo() && !s.componentNetworkMatches(partial.get(),true));
        QVERIFY(!plan.apply(s,net));
        QVERIFY(s.redo() && s.dirty());
        bytes.replace("0 2000 0 0 8 11 0","0 2000 0 1 8 11 0");
        s.reset(pt::LegacyPcbReader::parse(bytes).document);
        QVERIFY(!pt::BoardAutomation(s,net).place({},50,50).preview());
    }
    void framedSignalTrack() {
        const QByteArray head="PCB FILE 4\r\nFT\n0 0 2000 0 8 11 0\nFT\n2000 0 2000 1500 8 11 0\n"
            "FT\n2000 1500 0 1500 8 11 0\nFT\n0 1500 0 0 8 11 0\nFP\n500 500 80 80 1 30 0 13\n1\nFV\n1500 500 60 20\n";
        const QByteArray tail="ENDPCB\r\n\x1a";
        pt::BoardEditSession s; s.reset(pt::LegacyPcbReader::parse(head+tail).document);
        const auto rev=s.revision();
        QVERIFY(!s.addBoardTrack(rev,{500,500},{1500,500},7,20));
        QVERIFY(!s.addBoardTrack(rev,{500,500},{1500,500},3,61));
        QVERIFY(!s.addBoardTrack(rev,{500,500},{1500,500},3,0));
        QVERIFY(!s.addBoardTrack(rev,{100,500},{1800,500},3,20));
        QVERIFY(!s.addBoardTrack(rev,{500,19},{1500,19},3,20));
        QVERIFY(s.addBoardTrack(rev,{500,500},{1500,500},3,20));
        QVERIFY(!s.addBoardTrack(rev,{1500,500},{1500,1200},3,20));
        QVERIFY(!s.addBoardTrack(s.revision(),{500,500},{500,500},3,20));
        QVERIFY(!s.addBoardTrack(s.revision(),{500,500},{700,500},3,20));
        QVERIFY(!s.addBoardTrack(s.revision(),{1500,500},{500,500},3,20));
        QVERIFY(!s.addBoardTrack(s.revision(),{1500,500},{1500,1200},6,20));
        QVERIFY(s.addBoardTrack(s.revision(),{1500,500},{1500,1200},3,20));
        QTemporaryDir dir; QVERIFY(dir.isValid());
        QCOMPARE(pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("out.pcb"),s,s.revision()).bytes,
            head+"FT\r\n500 500 1500 500 20 3\r\nFT\r\n1500 500 1500 1200 20 3\r\n"+tail);
        QVERIFY(s.undo()); QVERIFY(s.undo());
        QCOMPARE(s.document()->tracks.size(),4);
        QVERIFY(s.redo());
        QVERIFY(!s.removeLand(s.revision(),{pt::PrimitiveKind::Via,0}));
        QVERIFY(!s.removeLand(s.revision(),{pt::PrimitiveKind::Pad,0}));
        s.reset(pt::LegacyPcbReader::parse(head+"FV\n500 500 60 20\n"+tail).document);
        QVERIFY(!s.addBoardTrack(s.revision(),{500,500},{1500,500},3,20));
        s.reset(pt::LegacyPcbReader::parse(head+"FF\n750 450 850 550 12\n"+tail).document);
        QVERIFY(!s.addBoardTrack(s.revision(),{500,500},{1500,500},3,20));
        s.reset(pt::LegacyPcbReader::parse(head+tail).document);
        QVERIFY(s.addBoardTrack(s.revision(),{500,20},{1500,20},6,20));
        s.reset(pt::TrackCreationPolicy::newBoard().read.document);
        QVERIFY(!s.addBoardTrack(s.revision(),{100,100},{500,100},1,8));
    }

    void landRecordSplice() {
        const QByteArray head="PCB FILE 4\r\nFT\n0 -100 500 -100 12 1 1\n", tail="ENDPCB\r\n\x1a";
        pt::BoardEditSession s; s.reset(pt::LegacyPcbReader::parse(head+tail).document);
        pt::Pad pad{{0,0},80,80,1,30,0,13,"ENDPCB"};
        const auto rev=s.revision();
        QVERIFY(s.addLand(rev,pad,false));
        QVERIFY(!s.addLand(rev,pad,true));
        QVERIFY(!s.addLand(s.revision(),pad,true));
        pad.center={90,0};
        QVERIFY(s.addLand(s.revision(),pad,true));
        pad.center={500,-45}; pad.layer=6; pad.drill=0;
        QVERIFY(!s.addLand(s.revision(),pad,false));
        pad.center={500,-44};
        QVERIFY(s.addLand(s.revision(),pad,false));
        pad.name="X\nY";
        QVERIFY(!s.addLand(s.revision(),pad,false));
        QVERIFY(s.removeLand(s.revision(),{pt::PrimitiveKind::Pad,0}));
        QVERIFY(s.removeLand(s.revision(),{pt::PrimitiveKind::Via,0}));
        QTemporaryDir dir; QVERIFY(dir.isValid());
        QCOMPARE(pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("out.pcb"),s,s.revision()).bytes,
            head+"FP\r\n500 -44 80 80 1 0 0 6\r\nENDPCB\r\n"+tail);
        QVERIFY(s.undo()); QVERIFY(s.undo());
        QCOMPARE(s.document()->vias.size(),1);
        QCOMPARE(s.document()->pads.size(),2);
        for (auto row : {"FV\n100 -100 80 30\n","FP\n100 -100 80 80 1 30 0 13\nA\n","FP\n100 100 80 80 1 30 1 13\nA\n"}) {
            s.reset(pt::LegacyPcbReader::parse(head+row+tail).document);
            QVERIFY(s.document());
            QVERIFY(!s.removeLand(s.revision(),{s.document()->vias.isEmpty()?pt::PrimitiveKind::Pad:pt::PrimitiveKind::Via,0}));
            QVERIFY(!s.dirty());
        }
    }

    void artworkRecordSplice() {
        const QByteArray head="PCB FILE 4\r\n", label="FS\n+0000 0 100 0 6 7\nENDPCB\n",
            body="FT\r\n-100  0 100 0 0012 1 01\r\n",tail="ENDPCB\r\n\x1a";
        const auto source=pt::LegacyPcbReader::parse(head+label+body+tail);
        QVERIFY(source.succeeded());
        pt::BoardEditSession s; s.reset(source.document);
        const auto rev=s.revision();
        QVERIFY(!s.addArtwork(rev,pt::Arc{{10,10},50,15,10,1}));
        QVERIFY(!s.addArtwork(rev,pt::Arc{{10,10},50,15,100,7}));
        QVERIFY(!s.addArtwork(rev,pt::BoardText{{},80,0,6,7,false,"A\nFF"}));
        QVERIFY(!s.addArtwork(rev,pt::Fill{QRectF(1e6,0,10,10),7}));
        QVERIFY(s.removeArtwork(rev,{pt::PrimitiveKind::Text,0}));
        QVERIFY(!s.addArtwork(rev,pt::Arc{{10,10},50,15,8,7}));
        QVERIFY(s.addArtwork(s.revision(),pt::Arc{{10,10},50,15,8,7}));
        QVERIFY(s.addArtwork(s.revision(),pt::BoardText{{-200,60},80,1,6,8,true,"FA"}));
        QVERIFY(s.addArtwork(s.revision(),pt::Fill{QRectF(30,50,100,200),8}));
        QVERIFY(!s.deleteTrack({pt::PrimitiveKind::Track,0},s.revision()));
        QVERIFY(!pt::LegacyPcbWriter::prepare(*s.original(),*s.document()).succeeded());
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto path=dir.filePath("out.pcb");
        QVERIFY(!pt::LegacyPcbWriter::saveRecordCopy(path,s,rev).succeeded());
        const auto result=pt::LegacyPcbWriter::saveRecordCopy(path,s,s.revision());
        QVERIFY2(result.succeeded(),qPrintable(result.error));
        QCOMPARE(result.bytes,head+body+"FA\r\n10 10 50 15 8 7\r\nFS\r\n-200 60 80 17 6 8\r\nFA\r\nFF\r\n30 50 130 250 8\r\n"+tail);
        QVERIFY(!pt::LegacyPcbWriter::saveRecordCopy(path,s,s.revision()).succeeded());
        s.markSaved();
        for (int i=0;i<4;++i) QVERIFY(s.undo());
        QVERIFY(!s.hasRecordEdits());
        QCOMPARE(pt::LegacyPcbWriter::prepare(*s.original(),*s.document()).bytes,head+label+body+tail);
        for (int i=0;i<4;++i) QVERIFY(s.redo());
        QVERIFY(!s.dirty());
        QVERIFY(s.removeArtwork(s.revision(),{pt::PrimitiveKind::Arc,0}));
        QVERIFY(s.undo()); QVERIFY(!s.dirty());
        s.reset(pt::LegacyPcbReader::parse(fixture()).document);
        QVERIFY(!s.canEditRecords(s.revision()));
    }

    void restoreDeletedTrackIdentities() {
        const QByteArray head="PCB FILE 4\r\n", tail="ENDPCB\r\n", a="FT\r\n0 0 500 0 12 1 1\r\n",
            b="FT\r\n0 100 500 100 12 6 1\r\n";
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(head+a+b+a+tail).document);
        const auto first=s.document()->tracks.first().identity;
        const auto third=s.document()->tracks.last().identity;
        QVERIFY(!s.restoreTracks(s.revision(),1));
        QVERIFY(s.deleteTracks({0,2},s.revision()));
        QCOMPARE(s.deletedTrackCount(),2);
        QCOMPARE(s.recentDeletedTracks(1).first().identity,third);
        QVERIFY(s.addTrack({0,200},{500,200},12,1,s.revision()));
        const auto created=s.document()->tracks.last().identity;
        QVERIFY(s.deleteTrack({pt::PrimitiveKind::Track,1},s.revision()));
        QVERIFY(s.addTrack({0,300},{500,300},12,1,s.revision()));
        QVERIFY(s.setTrackLayer({pt::PrimitiveKind::Track,0},s.revision(),1));
        const auto rev=s.revision();
        QVERIFY(!s.restoreTracks(rev-1,2)); QVERIFY(!s.restoreTracks(rev,4));
        QCOMPARE(s.deletedTrackCount(),3);
        QVERIFY(s.restoreTracks(rev,2));
        QCOMPARE(s.deletedTrackCount(),1);
        QCOMPARE(s.document()->tracks[1].identity,third);
        QCOMPARE(s.document()->tracks[2].identity,created);
        QCOMPARE(s.recentDeletedTracks(1).first().identity,first);
        QVERIFY(s.deleteTrack({pt::PrimitiveKind::Track,1},s.revision()));
        QVERIFY(s.restoreTracks(s.revision(),2));
        QCOMPARE(s.document()->tracks[0].identity,first);
        QCOMPARE(s.document()->tracks[2].identity,third);
        QCOMPARE(s.document()->tracks[3].identity,created);
        QCOMPARE(s.deletedTrackCount(),0);
        const auto result=pt::LegacyPcbWriter::prepareWithCreated(*s.original(),*s.document(),pt::TrackCreationPolicy::encoding(),s.trackEdits());
        QVERIFY2(result.succeeded(),qPrintable(result.error));
        QCOMPARE(result.bytes,head+a+"FT\r\n0 100 500 100 12 1 1\r\n"+a+"FT\r\n0 200 500 200 12 1 1\r\nFT\r\n0 300 500 300 12 1 1\r\n"+tail);
        QVERIFY(s.undo()); QCOMPARE(s.deletedTrackCount(),2);
        QVERIFY(s.redo()); QCOMPARE(s.deletedTrackCount(),0);
        QVERIFY(s.undo()); QVERIFY(s.undo()); QVERIFY(s.undo());
        QCOMPARE(s.deletedTrackCount(),3);
        QVERIFY(s.restoreTracks(s.revision(),1));
        QVERIFY(!s.canRedo());
        QCOMPARE(s.deletedTrackCount(),2);
        QCOMPARE(s.recentDeletedTracks(1).first().identity,third);
        s.reset(pt::LegacyPcbReader::parse(result.bytes).document);
        QCOMPARE(s.deletedTrackCount(),0);
    }

    void repeatLandHistory() {
        const QByteArray head="PCB FILE 4\nFS\n+010 0 80 0 6 7\nFP\nFT\r\n0 0 1000 0 012 1 0\r\n",tail="ENDPCB\r\n\x1a";
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(head+tail).document);
        QVERIFY(!s.repeatLand(s.revision(),1,{100,0}));
        QVERIFY(s.addLand(s.revision(),pt::Pad{{500,500},80,50,2,0,0,6,"ENDPCB"},false));
        QVERIFY(s.repeatLand(s.revision(),2,{-90,0}));
        QCOMPARE(s.document()->pads.size(),3);
        QCOMPARE(s.lastPlacedLand()->pad.center,QPointF(320,500));
        QVERIFY(!s.lastPlacedLand()->via && !s.lastPlacedArtwork() && !s.lastPlacedTrack());
        QVERIFY(s.addLand(s.revision(),pt::Pad{{300,300},50,50,1,20,0,13,{}},true));
        s.markSaved();
        QVERIFY(s.repeatLand(s.revision(),2,{60,0}));
        QCOMPARE(s.document()->vias.size(),3);
        QVERIFY(s.undo() && !s.dirty() && s.document()->vias.size()==1);
        QVERIFY(s.lastPlacedLand()->via && s.lastPlacedLand()->pad.center==QPointF(300,300));
        QVERIFY(s.redo() && s.repeatLand(s.revision(),1,{0,60}));
        QCOMPARE(s.document()->vias.last().center,QPointF(420,360));
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto saved=pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("land.pcb"),s,s.revision());
        QCOMPARE(saved.bytes,head+"FP\r\n500 500 80 50 2 0 0 6\r\nENDPCB\r\nFP\r\n410 500 80 50 2 0 0 6\r\nENDPCB\r\n"
            "FP\r\n320 500 80 50 2 0 0 6\r\nENDPCB\r\nFV\r\n300 300 50 20\r\nFV\r\n360 300 50 20\r\nFV\r\n420 300 50 20\r\nFV\r\n420 360 50 20\r\n"+tail);
        QVERIFY(s.undo() && s.undo() && s.undo() && !s.lastPlacedLand()->via);
        QVERIFY(s.repeatLand(s.revision(),1,{0,60}) && !s.canRedo());
        QCOMPARE(s.document()->pads.last().center,QPointF(320,560));
        QVERIFY(s.addArtwork(s.revision(),pt::Arc{{20,20},15,5,5,7}) && !s.lastPlacedLand());
        QVERIFY(s.undo() && s.lastPlacedLand());
        QCOMPARE(s.original()->sourceBytes,head+tail);
        s.reset(pt::LegacyPcbReader::parse(saved.bytes).document);
        QVERIFY(!s.lastPlacedLand() && !s.canUndo());
    }

    void repeatLandLimits() {
        const QByteArray head="PCB FILE 4\n",tail="ENDPCB\n";
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(head+"FV\n300 500 50 20\n"+tail).document);
        const pt::Pad pad{{0,500},80,80,1,30,0,13,"P"};
        QVERIFY(s.addLand(s.revision(),pad,false));
        QVERIFY(s.repeatLand(s.revision(),1,{100,0}) && s.undo());
        const auto rev=s.revision();
        const auto board=s.document();
        QString error;
        s.markSaved();
        QVERIFY(!s.repeatLand(rev,3,{100,0},&error) && error.contains("第 3 份"));
        QVERIFY(!s.repeatLand(rev,1,{89,0}) && !s.repeatLand(rev,1,{}));
        QVERIFY(!s.repeatLand(rev,0,{90,0}) && !s.repeatLand(rev,1001,{90,0}));
        QVERIFY(!s.repeatLand(rev-1,1,{100,0}) && !s.repeatLand(rev,1,{-10001,0}));
        QVERIFY(!s.repeatLand(rev,101,{0,10000}));
        QVERIFY(s.document()==board && !s.dirty() && s.revision()==rev && s.canRedo());
        QVERIFY(s.removeLand(rev,{pt::PrimitiveKind::Pad,0}));
        QVERIFY(!s.repeatLand(s.revision(),2,{0,89},&error) && error.contains("第 2 份"));
        QVERIFY(s.document()->pads.isEmpty() && s.repeatLand(s.revision(),2,{0,90}));
        const QByteArray silk="FF\n10 10 40 30 7\n";
        s.reset(pt::LegacyPcbReader::parse(head+silk.repeated(1047)+tail).document);
        QVERIFY(s.addLand(s.revision(),pad,false) && s.repeatLand(s.revision(),1000,{100,0}));
        QCOMPARE(s.document()->primitiveCount(),2048);
        QVERIFY(!s.repeatLand(s.revision(),1,{100,0},&error) && error.contains("2048"));
        QVERIFY(s.undo() && s.document()->pads.size()==1);
        s.reset(pt::LegacyPcbReader::parse(head+"FT\n0 0 1000 0 8 11\nFT\n1000 0 1000 1000 8 11\n"
            "FT\n1000 1000 0 1000 8 11\nFT\n0 1000 0 0 8 11\n"+tail).document);
        auto through=pad;
        through.center={150,500};
        QVERIFY(s.addLand(s.revision(),through,false));
        QVERIFY(!s.repeatLand(s.revision(),3,{270,0},&error) && error.contains("第 3 份"));
        QVERIFY(!s.repeatLand(s.revision(),1,{801,0},&error) && error.contains("板边"));
        QVERIFY(s.document()->pads.size()==1 && s.repeatLand(s.revision(),2,{400,0}));
        const auto outline=head+"FT\n-500 -500 500 -500 8 11\nFT\n500 -500 500 0 8 11\n"
            "FT\n500 0 0 0 8 11\nFT\n0 0 0 500 8 11\nFT\n0 500 -500 500 8 11\n";
        s.reset(pt::LegacyPcbReader::parse(outline+"FT\n-500 500 -500 -500 8 11\n"+tail).document);
        through.center={-350,200};
        QVERIFY(s.addLand(s.revision(),through,false));
        QVERIFY(!s.repeatLand(s.revision(),3,{110,0},&error) && error.contains("第 3 份"));
        QVERIFY(s.repeatLand(s.revision(),3,{100,0}));
        QCOMPARE(s.document()->pads.last().center,QPointF(-50,200));
        s.reset(pt::LegacyPcbReader::parse(outline+tail).document);
        QVERIFY(!s.addLand(s.revision(),through,false) && !s.lastPlacedLand());
    }

    void repeatArtworkHistory() {
        const QByteArray head="PCB FILE 4\nFT\r\n+0010 30 100 30 0012 1 0\r\nFS\n0 0 90 2 6 7\nENDPCB\n";
        const QByteArray tail="ENDPCB\r\n\x1a";
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(head+tail).document);
        QVERIFY(!s.lastPlacedArtwork() && !s.repeatArtwork(s.revision(),1,{10,0}));
        QVERIFY(s.addArtwork(s.revision(),pt::Arc{{20,30},65,9,8,7}));
        QVERIFY(!s.lastPlacedTrack() && !s.repeatTrack(s.revision(),1,{10,0}));
        QVERIFY(s.repeatArtwork(s.revision(),2,{-30,25}));
        QCOMPARE(s.document()->arcs.size(),3);
        QCOMPARE(s.document()->arcs.last().center,QPointF(-40,80));
        QVERIFY(s.addArtwork(s.revision(),pt::Fill{QRectF(10,20,30,40),8}));
        QVERIFY(s.repeatArtwork(s.revision(),2,{50,-100}));
        QCOMPARE(s.document()->fills.last().rectangle,QRectF(110,-180,30,40));
        QVERIFY(s.addArtwork(s.revision(),pt::BoardText{{100,40},80,3,6,8,true,"ENDPCB"}));
        s.markSaved();
        QVERIFY(s.repeatArtwork(s.revision(),2,{-100,-20}));
        const auto bytes=head+"FA\r\n20 30 65 9 8 7\r\nFA\r\n-10 55 65 9 8 7\r\nFA\r\n-40 80 65 9 8 7\r\n"
            "FF\r\n10 20 40 60 8\r\nFF\r\n60 -80 90 -40 8\r\nFF\r\n110 -180 140 -140 8\r\n"
            "FS\r\n100 40 80 19 6 8\r\nENDPCB\r\nFS\r\n0 20 80 19 6 8\r\nENDPCB\r\nFS\r\n-100 0 80 19 6 8\r\nENDPCB\r\n"+tail;
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QCOMPARE(pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("silk.pcb"),s,s.revision()).bytes,bytes);
        QCOMPARE(s.original()->sourceBytes,head+tail);
        QVERIFY(s.undo() && !s.dirty() && s.document()->texts.size()==2);
        QCOMPARE(std::get<pt::BoardText>(*s.lastPlacedArtwork()).position,QPointF(100,40));
        QVERIFY(s.redo() && s.dirty());
        auto text=s.document()->texts.last();
        text.value="CHANGED";
        QVERIFY(s.changeSilkText({pt::PrimitiveKind::Text,3},s.revision(),text));
        QVERIFY(s.removeArtwork(s.revision(),{pt::PrimitiveKind::Text,3}));
        QVERIFY(s.repeatArtwork(s.revision(),1,{0,100}));
        QCOMPARE(s.document()->texts.last().value,QStringLiteral("ENDPCB"));
        QCOMPARE(s.document()->texts.last().position,QPointF(-100,100));
        for (int i=0;i<5;++i) QVERIFY(s.undo());
        QVERIFY(s.canRedo() && std::holds_alternative<pt::Fill>(*s.lastPlacedArtwork()));
        QVERIFY(s.repeatArtwork(s.revision(),1,{0,20}) && !s.canRedo());
        QCOMPARE(s.document()->fills.last().rectangle,QRectF(110,-160,30,40));
        s.reset(pt::LegacyPcbReader::parse(bytes).document);
        QVERIFY(!s.lastPlacedArtwork() && !s.canUndo());
    }

    void repeatArtworkLimits() {
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse("PCB FILE 4\nENDPCB\n").document);
        QVERIFY(s.addArtwork(s.revision(),pt::Fill{QRectF(999980,0,10,80),7}));
        QVERIFY(s.repeatArtwork(s.revision(),1,{10,0}));
        QVERIFY(s.undo());
        s.markSaved();
        const auto rev=s.revision();
        const auto doc=s.document();
        QString error;
        QVERIFY(!s.repeatArtwork(rev,2,{10,0},&error) && error.contains("第 2 份"));
        QVERIFY(!s.repeatArtwork(rev-1,1,{1,0}));
        QVERIFY(!s.repeatArtwork(rev,1,{0,0}));
        QVERIFY(!s.repeatArtwork(rev,0,{1,0}));
        QVERIFY(!s.repeatArtwork(rev,1001,{-1,0}));
        QVERIFY(!s.repeatArtwork(rev,1,{-10001,0}));
        QVERIFY(!s.repeatArtwork(rev,1,{0,10001}));
        QVERIFY(s.canRedo() && !s.dirty() && s.revision()==rev && s.document()==doc);
        QVERIFY(s.repeatArtwork(rev,1000,{-1,0}));
        QCOMPARE(s.document()->fills.size(),1001);
        QVERIFY(s.undo() && !s.dirty());
        QVERIFY(s.addLand(s.revision(),pt::Pad{{0,0},80,80,1,30,0,13,"1"},false));
        QVERIFY(!s.lastPlacedArtwork() && !s.repeatArtwork(s.revision(),1,{1,0}));
        QVERIFY(s.undo() && s.lastPlacedArtwork());
        QVERIFY(s.undo() && !s.lastPlacedArtwork());
    }

    void repeatArtworkCapacity() {
        QByteArray large="PCB FILE 4\n";
        const QByteArray padding="FS\n0 0 90 0 6 7\n"+QByteArray(60000,'A')+"\n";
        while (large.size()+padding.size()<2*1024*1024-200) large+=padding;
        large+="FS\n0 0 90 0 6 7\n";
        large+=QByteArray(2*1024*1024-200-large.size(),'B')+"\nENDPCB\n";
        pt::BoardEditSession s;
        s.reset(pt::LegacyPcbReader::parse(large).document);
        QVERIFY(s.addArtwork(s.revision(),pt::Arc{{20,50},20,3,8,7}));
        QVERIFY(s.repeatArtwork(s.revision(),1,{100,0}) && s.undo());
        s.markSaved();
        const auto before=s.document();
        QString error;
        QVERIFY(!s.repeatArtwork(s.revision(),10,{100,0},&error));
        QVERIFY2(error.contains("2 MiB"),qPrintable(error));
        QVERIFY(s.canRedo() && !s.dirty() && s.document()==before && s.redo());
        QCOMPARE(s.document()->arcs.size(),2);
    }

    void repeatNewTrackHistory() {
        pt::BoardEditSession s;
        s.reset(pt::TrackCreationPolicy::newBoard().read.document);
        QVERIFY(!s.lastPlacedTrack());
        QVERIFY(!s.repeatTrack(s.revision(),1,{10,0}));
        QVERIFY(s.addTrack({0,0},{100,0},12,6,s.revision()));
        const auto rev=s.revision();
        QVERIFY(!s.repeatTrack(rev-1,1,{10,0}));
        QVERIFY(!s.repeatTrack(rev,1,{}));
        QVERIFY(!s.repeatTrack(rev,101,{10000,0}));
        QVERIFY(!s.repeatTrack(rev,1001,{0,1}));
        QVERIFY(!s.repeatTrack(rev,1,{0,10001}));
        QCOMPARE(s.revision(),rev);
        QVERIFY(s.repeatTrack(rev,3,{-100,100}));
        const auto id=s.lastPlacedTrack()->identity;
        QCOMPARE(s.document()->tracks.size(),4);
        QCOMPARE(s.lastPlacedTrack()->start,QPointF(-300,300));
        QVERIFY(s.undo()); QCOMPARE(s.document()->tracks.size(),1);
        QVERIFY(s.redo()); QCOMPARE(s.lastPlacedTrack()->identity,id);
        QVERIFY(s.deleteTrack({pt::PrimitiveKind::Track,3},s.revision()));
        QVERIFY(s.repeatTrack(s.revision(),1,{-100,100}));
        QCOMPARE(s.document()->tracks.last().start,QPointF(-400,400));
        const auto written=pt::LegacyPcbWriter::prepareWithCreated(*s.original(),*s.document(),pt::TrackCreationPolicy::encoding(),s.trackEdits());
        QVERIFY2(written.succeeded(),qPrintable(written.error));
        QVERIFY(written.bytes.contains("FT\r\n-400 400 -300 400 12 6 1\r\n"));
        QVERIFY(s.undo()); QVERIFY(s.undo()); QVERIFY(s.undo());
        QVERIFY(s.repeatTrack(s.revision(),1,{0,50}));
        QVERIFY(!s.canRedo());
        QVERIFY(s.lastPlacedTrack()->identity.value>id.value);
        QCOMPARE(s.lastPlacedTrack()->start,QPointF(0,50));
        s.reset(pt::LegacyPcbReader::parse(written.bytes).document);
        QVERIFY(!s.lastPlacedTrack());
        QVERIFY(s.addTrack({0,0},{100,0},13,1,s.revision()));
        QVERIFY(!s.repeatTrack(s.revision(),1,{0,20}));
    }

    void silkFillKeepsCornerPairing() {
        const QList<QPair<QByteArray,QByteArray>> cases{
            {"-50 -10 +0100 20","-60 -30 +0100 40"}, {"+0100 -10 -50 20","+0100 -30 -60 40"},
            {"-50 20 +0100 -10","-60 40 +0100 -30"}, {"+0100 20 -50 -10","+0100 40 -60 -30"}
        };
        const pt::PrimitiveId id{pt::PrimitiveKind::Fill,0};
        for (const auto& pair : cases) {
            const auto head=QByteArray("PCB FILE 4\r\nFF\n");
            const auto tail=QByteArray("  08\r\nFF\n-10 -10 10 10 1\nFS\n20 20 40 0 2 7\nA\nENDPCB\r\n\x1a");
            const auto input=pt::LegacyPcbReader::parse(head+pair.first+tail);
            QVERIFY2(input.succeeded(),qPrintable(input.error));
            pt::BoardEditSession s; s.reset(input.document);
            const auto revision=s.revision();
            QVERIFY(!s.silkEditable({pt::PrimitiveKind::Fill,1},revision));
            for (auto invalid : {QRectF(0,0,0,50),QRectF(0,0,-1,90),QRectF(0.125,0,20,30),QRectF(999999,0,2,1)})
                QVERIFY(!s.changeSilkFill(id,revision,invalid));
            QVERIFY(s.changeSilkFill(id,revision,{-60,-30,160,70}));
            QVERIFY(!s.changeSilkFill(id,revision,{1,2,3,4}));
            auto text=s.document()->texts.first(); text.value="B";
            QVERIFY(s.changeSilkText({pt::PrimitiveKind::Text,0},s.revision(),text));
            QVERIFY(s.undo());
            QTemporaryDir dir; QVERIFY(dir.isValid());
            const auto out=pt::LegacyPcbWriter::saveSilkCopy(dir.filePath("fill.pcb"),s,s.revision());
            QVERIFY2(out.succeeded(),qPrintable(out.error));
            QCOMPARE(out.bytes,head+pair.second+tail);
            QVERIFY(s.undo()); QCOMPARE(s.document()->fills.first().rectangle,QRectF(-50,-10,150,30));
            QVERIFY(s.redo()); QVERIFY(s.redo());
            QCOMPARE(s.document()->texts.first().value,QStringLiteral("B"));
        }
    }

    void isolatedViaPatch() {
        const QByteArray bytes="PCB FILE 4\r\nFV\n+0000  000\t080 030\r\nFV\r\n500 0 80 30\nENDPCB\r\n\x1a";
        const auto input=pt::LegacyPcbReader::parse(bytes);
        QVERIFY2(input.succeeded(),qPrintable(input.error));
        pt::BoardEditSession s;
        s.reset(input.document);
        const pt::PrimitiveId a{pt::PrimitiveKind::Via,0}, b{pt::PrimitiveKind::Via,1};
        const auto rev=s.revision();
        QVERIFY(!s.changeFreeVia(a,rev,{0,0},80,30));
        QVERIFY(!s.changeFreeVia(a,rev,{401,0},100,30));
        QVERIFY(!s.changeFreeVia(a,rev,{400,0},100,91));
        QVERIFY(!s.changeFreeVia(a,rev,{400,0},100,0));
        QVERIFY(!s.changeFreeVia(a,rev,{1000001,0},80,30));
        QVERIFY(!s.changeFreeVia(a,rev,{0,0},1001,20));
        QCOMPARE(s.revision(),rev);
        QVERIFY(s.changeFreeVia(a,rev,{400,0},100,90));
        QVERIFY(!s.changeFreeVia(b,rev,{600,0},80,30));
        QVERIFY(!pt::LegacyPcbWriter::prepare(*s.original(),*s.document()).succeeded());
        QVERIFY(!s.addTrack({0,100},{100,100},12,1,s.revision()));
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto path=dir.filePath("via.pcb");
        QVERIFY(!pt::LegacyPcbWriter::saveViaCopy(path,s,rev).succeeded());
        auto expected=bytes; expected.replace("+0000  000\t080 030","400  000\t100 90");
        QCOMPARE(pt::LegacyPcbWriter::saveViaCopy(path,s,s.revision()).bytes,expected);
        s.markSaved();
        QVERIFY(s.changeFreeVia(b,s.revision(),{600,-300},60,30));
        QVERIFY(s.undo()); QVERIFY(!s.dirty());
        QVERIFY(!s.changeFreeVia(b,s.revision(),{400,0},60,30));
        QVERIFY(s.redo());
        QVERIFY(s.undo()); QVERIFY(s.undo());
        QVERIFY(!s.hasViaEdits());
        for (const auto& body : QList<QByteArray>{"FT\n0 0 200 0 12 6\n","FT\n0 100 200 100 12 1 7\n",
                 "FP\n0 0 80 80 2 30 1 13\nP\n","FF\n500 500 600 600 1\n"}) {
            const auto read=pt::LegacyPcbReader::parse("PCB FILE 4\nFV\n0 0 80 30\n"+body+"ENDPCB\n");
            QVERIFY(read.succeeded()); s.reset(read.document);
            QVERIFY(!s.changeFreeVia(a,s.revision(),{800,0},100,30));
            QVERIFY(!s.dirty());
        }
    }

    void isolatedWidthPatch() {
        const QByteArray bytes="PCB FILE 4\r\nFT\n+0000  0\t1000 0 0012 1 01\r\nFT\r\n0 60 1000 60 12 1\nENDPCB\r\n\x1a";
        const auto source=pt::LegacyPcbReader::parse(bytes);
        QVERIFY2(source.succeeded(),qPrintable(source.error));
        pt::BoardEditSession s;
        s.reset(source.document);
        const pt::PrimitiveId first{pt::PrimitiveKind::Track,0}, second{pt::PrimitiveKind::Track,1};
        const auto rev=s.revision();
        QString error;
        for (int invalid : {-1,0,12,89,201}) QVERIFY(!s.changeTrackWidth(first,rev,invalid,&error));
        QVERIFY(!s.dirty());
        QCOMPARE(s.revision(),rev);
        QVERIFY2(s.changeTrackWidth(first,rev,88,&error),qPrintable(error));
        QVERIFY(!s.changeTrackWidth(first,rev,20));
        QVERIFY(!s.moveTrack(first,s.revision(),{5,0}));
        QVERIFY(!s.deleteTrack(second,s.revision()));
        QVERIFY(!s.addTrack({0,200},{10,200},12,6,s.revision()));
        QVERIFY(!pt::LegacyPcbWriter::prepare(*source.document,*s.document(),s.trackEdits()).succeeded());
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto path=dir.filePath("width.pcb");
        QVERIFY(!pt::LegacyPcbWriter::saveWidthCopy(path,s,rev).succeeded());
        auto expected=bytes; expected.replace("0012","88");
        const auto result=pt::LegacyPcbWriter::saveWidthCopy(path,s,s.revision());
        QVERIFY2(result.succeeded(),qPrintable(result.error));
        QCOMPARE(result.bytes,expected);
        QVERIFY(!pt::LegacyPcbWriter::saveWidthCopy(path,s,s.revision()).succeeded());
        s.markSaved();
        QVERIFY(s.undo());
        QVERIFY(!s.changeTrackWidth(first,s.revision(),90));
        QVERIFY(s.redo());
        QVERIFY(!s.dirty());
        QVERIFY(!s.changeTrackWidth(second,s.revision(),14));
        QVERIFY(s.changeTrackWidth(first,s.revision(),12));
        QCOMPARE(pt::LegacyPcbWriter::saveWidthCopy(dir.filePath("restored.pcb"),s,s.revision()).bytes,bytes);
        QVERIFY(s.undo()); QVERIFY(s.undo());
        QVERIFY(s.moveTrack(first,s.revision(),{10,0}));
        QVERIFY(!s.widthEditable(first,s.revision()));
        for (const auto& record : QList<QByteArray>{"FT\n0 0 100 0 12 1 42\n","FT\n0 0 100 0 12 11 0\n",
                "FT\n0 0 0 0 12 1\n","FT\n0 0 100 0 12 6\nFV\n500 500 60 20\n",
                "FT\n0 0 100 0 12 1\nFT\n100 0 200 0 12 1\n"}) {
            const auto read=pt::LegacyPcbReader::parse("PCB FILE 4\n"+record+"ENDPCB\n");
            QVERIFY(read.succeeded());
            s.reset(read.document);
            QVERIFY(!s.changeTrackWidth(first,s.revision(),20));
            QVERIFY(!s.dirty());
        }
    }

    void endpointEditsAreBoundToSnapshotAndPhysicalLine() {
        const QByteArray head = "PCB FILE 4\r\n", ft = "FT\r\n0 0 100 0 12 1 1\r\n", tail = "ENDPCB\r\n";
        const auto source = pt::LegacyPcbReader::parse(head + ft + ft + tail);
        QVERIFY(source.succeeded());
        pt::BoardEditSession session; session.reset(source.document);
        const pt::PrimitiveId first{pt::PrimitiveKind::Track, 0}, second{pt::PrimitiveKind::Track, 1};
        QVERIFY(session.setTrackEndpoint(second, session.revision(), pt::TrackEndpoint::End, {100, 25}));
        const auto edits = session.trackEdits();
        using Writer = pt::LegacyPcbWriter;
        const auto& original = *source.document;
        QVERIFY(!Writer::prepare(original, *session.document()).succeeded());
        QCOMPARE(Writer::prepare(original, *session.document(), edits).bytes,
                 head + ft + "FT\r\n0 0 100 25 12 1 1\r\n" + tail);
        auto forged = *session.document();
        forged.tracks[0].end.setY(25);
        QVERIFY(!Writer::prepare(original, forged, edits).succeeded());
        forged = *session.document(); forged.tracks[1].end.setY(26);
        QVERIFY(!Writer::prepare(original, forged, edits).succeeded());
        forged = *session.document(); forged.tracks[1].width = 13;
        QVERIFY(!Writer::prepare(original, forged, edits).succeeded());
        const auto other = pt::LegacyPcbReader::parse(original.sourceBytes);
        QVERIFY(other.succeeded());
        QVERIFY(!Writer::prepare(*other.document, *session.document(), edits).succeeded());
        QVERIFY(session.deleteTrack(first, session.revision()));
        QVERIFY(!Writer::prepare(original, *session.document(), edits).succeeded());
        QVERIFY(session.moveTrack(first, session.revision(), {10, -10}));
        QVERIFY(session.setTrackEndpoint(first, session.revision(), pt::TrackEndpoint::Start, {-1000000, 12}));
        QVERIFY(session.addTrack({1,2}, {3,4}, 12,6, session.revision()));
        QVERIFY(session.setTrackEndpoint(second, session.revision(), pt::TrackEndpoint::End, {3, 1000000}));
        const auto options = pt::TrackCreationPolicy::encoding();
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto path = dir.filePath(QStringLiteral("另存.pcb"));
        QVERIFY(!Writer::saveAsWithCreated(path, original, *session.document(), options, edits).succeeded());
        QVERIFY(!QFile::exists(path));
        const auto result = Writer::saveAsWithCreated(path, original, *session.document(), options, session.trackEdits());
        QVERIFY2(result.succeeded(), qPrintable(result.error));
        QCOMPARE(read(path), head + "FT\r\n-1000000 12 110 15 12 1 1\r\nFT\r\n1 2 3 1000000 12 6 1\r\n" + tail);
        const auto reopened = pt::LegacyPcbReader::readFile(path); QVERIFY(reopened.succeeded());
        QCOMPARE(reopened.document->tracks[0].identity, pt::TrackIdentity::loaded(2));
        QCOMPARE(reopened.document->tracks[1].identity, pt::TrackIdentity::loaded(4));
        QCOMPARE(original.sourceBytes, head + ft + ft + tail);
    }

    void endpointRejectsUnsupportedSource() {
        const QByteArray noncanonical = "PCB FILE 4\r\nFT\r\n0 0 100 0 12 1 42\r\nENDPCB\r\n";
        for (const auto& raw : {fixture(), noncanonical}) {
            const auto source = pt::LegacyPcbReader::parse(raw); QVERIFY(source.succeeded());
            pt::BoardEditSession session; session.reset(source.document);
            const auto rev = session.revision();
            QVERIFY(!session.setTrackEndpoint({pt::PrimitiveKind::Track, 0}, rev, pt::TrackEndpoint::End, {100, 20}));
            QCOMPARE(session.revision(), rev); QVERIFY(!session.dirty());
            QCOMPARE(pt::LegacyPcbWriter::prepare(*source.document, *session.document(), session.trackEdits()).bytes, raw);
        }
    }

    void editedTracksMatchLegacyReadSamples_data() {
        QTest::addColumn<QByteArray>("body");
        QTest::addColumn<int>("layer");
        QTest::addColumn<QPointF>("end");
        QTest::addColumn<QString>("digest");
        const QByteArray first = "FT\r\n1000 1000 1000 1025 12 1 1\r\n";
        const QByteArray middle = "FT\r\n1100 1000 1100 1025 12 1 1\r\n";
        const QByteArray last = "FT\r\n1200 1000 1250 1000 12 1 1\r\n";
        // 固定摘要仅对应原版已重开的合成样例，不代表原版执行了相同的编辑。
        QTest::newRow("SINGLE") << QByteArray("FT\r\n1000 1000 1000 1050 12 6 1\r\n") << 1 << QPointF(1000,1025)
            << QStringLiteral("2ee6741f131ac22042c32b9806d3c74d464c0091cd115591ba9c624f76b1bb85");
        QTest::newRow("UIBOTH") << (first + last) << 6 << QPointF(1250,1000)
            << QStringLiteral("02a94fcdbb37802734fa54e1b639590fa808219482770048e90a42a2d5f8cabc");
        QTest::newRow("MIXED") << (first + middle + last) << 6 << QPointF(1250,1000)
            << QStringLiteral("a8752c9ae844904d05dd2fdcd909365b59d76daba2686a2bf287e8314f315840");
    }
    void editedTracksMatchLegacyReadSamples() {
        QFETCH(QByteArray, body);
        QFETCH(int, layer);
        QFETCH(QPointF, end);
        QFETCH(QString, digest);
        const auto source = pt::LegacyPcbReader::parse("PCB FILE 4\r\n" + body + "ENDPCB\r\n");
        QVERIFY(source.succeeded());
        pt::BoardEditSession session; session.reset(source.document);
        const pt::PrimitiveId id{pt::PrimitiveKind::Track, source.document->tracks.size() - 1};
        QVERIFY(session.setTrackLayer(id, session.revision(), layer));
        if (session.document()->tracks.last().end != end)
            QVERIFY(session.setTrackEndpoint(id, session.revision(), pt::TrackEndpoint::End, end));
        const auto result = pt::LegacyPcbWriter::prepare(*source.document, *session.document(), session.trackEdits());
        QVERIFY2(result.succeeded(), qPrintable(result.error));
        QCOMPARE(QString::fromLatin1(QCryptographicHash::hash(result.bytes, QCryptographicHash::Sha256).toHex()), digest);
    }

    void loadedLayerChangesOnlySixthWord_data() {
        QTest::addColumn<int>("fromLayer");
        QTest::addColumn<int>("toLayer");
        QTest::newRow("1-6") << 1 << 6;
        QTest::newRow("6-1") << 6 << 1;
    }
    void loadedLayerChangesOnlySixthWord() {
        QFETCH(int, fromLayer);
        QFETCH(int, toLayer);
        const QByteArray prefix = "PCB FILE 4\r\nFT\r\n-12 1 106 6 12 ", suffix = " 1\r\nENDPCB\r\n";
        const QByteArray raw = prefix + QByteArray::number(fromLayer) + suffix;
        const QByteArray expected = prefix + QByteArray::number(toLayer) + suffix;
        const auto source = pt::LegacyPcbReader::parse(raw);
        QVERIFY2(source.succeeded(), qPrintable(source.error));
        const auto& original = *source.document;
        using Writer = pt::LegacyPcbWriter;
        pt::BoardEditSession session;
        session.reset(source.document);
        const pt::PrimitiveId id{pt::PrimitiveKind::Track, 0};
        QString error;
        QVERIFY2(session.setTrackLayer(id, session.revision(), toLayer, &error), qPrintable(error));
        const auto snapshot = session.document();
        const auto proof = session.trackEdits();
        QCOMPARE(snapshot->tracks[0].identity, original.tracks[0].identity);
        QVERIFY(!Writer::prepare(original, *snapshot).succeeded());
        const auto result = Writer::prepare(original, *snapshot, proof);
        QVERIFY2(result.succeeded(), qPrintable(result.error));
        QCOMPARE(result.bytes, expected);

        // 整线平移本可独立写出，但不能叠加到不匹配坐标快照的换层证明上。
        auto forged = *snapshot;
        forged.tracks[0].start += QPointF(1, 2);
        forged.tracks[0].end += QPointF(1, 2);
        QVERIFY(!Writer::prepare(original, forged, proof).succeeded());

        // 保留旧快照，使拒绝只取决于修订失效，而不是快照已销毁。
        QVERIFY(session.undo());
        QCOMPARE(Writer::prepare(original, *session.document()).bytes, raw);
        QVERIFY(session.redo());
        QCOMPARE(session.document()->tracks[0].layer, snapshot->tracks[0].layer);
        QVERIFY(session.document()->workingRevision != snapshot->workingRevision);
        QVERIFY(!Writer::prepare(original, *session.document(), proof).succeeded());
        QCOMPARE(Writer::prepare(original, *session.document(), session.trackEdits()).bytes, expected);
        QCOMPARE(original.sourceBytes, raw);
    }

    void loadedLayerAndEndpointFollowPhysicalIdentity() {
        const QByteArray head = "PCB FILE 4\r\n", ft = "FT\r\n0 0 100 0 12 1 1\r\n", tail = "ENDPCB\r\n";
        const auto source = pt::LegacyPcbReader::parse(head + ft + ft + tail);
        QVERIFY2(source.succeeded(), qPrintable(source.error));
        const auto& original = *source.document;
        using Writer = pt::LegacyPcbWriter;
        pt::BoardEditSession session;
        session.reset(source.document);
        const pt::PrimitiveId first{pt::PrimitiveKind::Track, 0}, second{pt::PrimitiveKind::Track, 1};
        QVERIFY(session.setTrackLayer(second, session.revision(), 6));
        const QByteArray changedLayer = "FT\r\n0 0 100 0 12 6 1\r\n";
        QCOMPARE(Writer::prepare(original, *session.document(), session.trackEdits()).bytes,
                 head + ft + changedLayer + tail);
        QVERIFY(session.deleteTrack(first, session.revision()));
        QCOMPARE(session.document()->tracks.size(), 1);
        QCOMPARE(session.document()->tracks[0].identity, pt::TrackIdentity::loaded(4));
        QCOMPARE(Writer::prepare(original, *session.document(), session.trackEdits()).bytes,
                 head + changedLayer + tail);
        QVERIFY(session.setTrackEndpoint(first, session.revision(), pt::TrackEndpoint::End, {100, -25}));
        const auto proof = session.trackEdits();
        auto forged = *session.document();
        // 保留真实的单端变化，仅将层改回原值；即使层合法也不是证明绑定的快照。
        forged.tracks[0].layer = 1;
        QVERIFY(!Writer::prepare(original, forged, proof).succeeded());
        const auto result = Writer::prepare(original, *session.document(), proof);
        QVERIFY2(result.succeeded(), qPrintable(result.error));
        QCOMPARE(result.bytes, head + "FT\r\n0 0 100 -25 12 6 1\r\n" + tail);
        const auto reopened = pt::LegacyPcbReader::parse(result.bytes);
        QVERIFY2(reopened.succeeded(), qPrintable(reopened.error));
        QCOMPARE(reopened.document->tracks.size(), 1);
        QCOMPARE(reopened.document->tracks[0].identity, pt::TrackIdentity::loaded(2));
    }

    void createdLayerChangeReopensWithLoadedIdentity() {
        const auto source = pt::LegacyPcbReader::parse("PCB FILE 4\r\nFT\r\n0 0 100 0 12 6 1\r\nENDPCB\r\n");
        QVERIFY2(source.succeeded(), qPrintable(source.error));
        pt::BoardEditSession session;
        session.reset(source.document);
        QVERIFY(session.addTrack({-10, 20}, {30, -40}, 12, 1, session.revision()));
        const auto created = session.document()->tracks[1].identity;
        QCOMPARE(created, pt::TrackIdentity::created(1));
        QVERIFY(session.setTrackLayer({pt::PrimitiveKind::Track, 1}, session.revision(), 6));
        QCOMPARE(session.document()->tracks[1].identity, created);
        QCOMPARE(session.document()->tracks[1].layer, 6);
        QVERIFY(!session.document()->tracks[1].extra.has_value());
        QVERIFY(session.setTrackLayer({pt::PrimitiveKind::Track, 0}, session.revision(), 1));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = dir.filePath(QStringLiteral("换层另存.pcb"));
        const auto result = pt::LegacyPcbWriter::saveAsWithCreated(path, *source.document, *session.document(),
            pt::TrackCreationPolicy::encoding(), session.trackEdits());
        QVERIFY2(result.succeeded(), qPrintable(result.error));
        QCOMPARE(read(path), QByteArray("PCB FILE 4\r\nFT\r\n0 0 100 0 12 1 1\r\nFT\r\n-10 20 30 -40 12 6 1\r\nENDPCB\r\n"));
        const auto reopened = pt::LegacyPcbReader::readFile(path);
        QVERIFY2(reopened.succeeded(), qPrintable(reopened.error));
        QCOMPARE(reopened.document->tracks.size(), 2);
        const auto& track = reopened.document->tracks[1];
        QCOMPARE(track.identity, pt::TrackIdentity::loaded(4));
        QCOMPARE(track.start, QPointF(-10, 20));
        QCOMPARE(track.end, QPointF(30, -40));
        QCOMPARE(track.width, 12);
        QCOMPARE(track.layer, 6);
        QCOMPARE(track.extra, std::optional<int>(1));
        QCOMPARE(session.document()->tracks[1].identity, created);
    }

    void splitTrackRequiresInteriorIntegerPointAndKeepsPhysicalIdentity() {
        const QByteArray head = "PCB FILE 4\r\n", ft = "FT\r\n100 -50 0 50 12 1 1\r\n", tail = "ENDPCB\r\n";
        const auto source = pt::LegacyPcbReader::parse(head + ft + ft + tail);
        QVERIFY2(source.succeeded(), qPrintable(source.error));
        pt::BoardEditSession session;
        session.reset(source.document);
        const pt::PrimitiveId second{pt::PrimitiveKind::Track, 1};
        const auto revision = session.revision();
        const auto before = session.document();
        for (const auto& point : {QPointF(100, -50), QPointF(0, 50), QPointF(101, -51), QPointF(-1, 51),
                                 QPointF(69.5, -19.5), QPointF(70, -19)}) {
            QVERIFY(!session.splitTrack(second, revision, point));
            QCOMPARE(session.revision(), revision);
            QCOMPARE(session.document(), before);
            QVERIFY(!session.dirty());
            QVERIFY(!session.canUndo());
        }

        QString error;
        QVERIFY2(session.splitTrack(second, revision, {70, -20}, &error), qPrintable(error));
        QCOMPARE(session.revision(), revision + 1);
        const auto& tracks = session.document()->tracks;
        QCOMPARE(tracks.size(), 3);
        QCOMPARE(tracks[0].identity, pt::TrackIdentity::loaded(2));
        QCOMPARE(tracks[1].identity, pt::TrackIdentity::loaded(4));
        QCOMPARE(tracks[2].identity, pt::TrackIdentity::created(1));
        QVERIFY(!tracks[2].extra.has_value());
        const auto result = pt::LegacyPcbWriter::prepareWithCreated(*source.document, *session.document(),
            pt::TrackCreationPolicy::encoding(), session.trackEdits());
        QVERIFY2(result.succeeded(), qPrintable(result.error));
        QCOMPARE(result.bytes, head + ft + "FT\r\n100 -50 70 -20 12 1 1\r\nFT\r\n70 -20 0 50 12 1 1\r\n" + tail);
    }

    void splitTrackHistoryAndSaveAsPreserveAppendOrderAndInputs() {
        const QByteArray head = "PCB FILE 4\r\n", ft = "FT\r\n0 0 100 0 12 1 1\r\n", tail = "ENDPCB\r\n";
        const auto raw = head + ft + ft + tail;
        const QByteArray front = "FT\r\n0 0 30 0 12 6 1\r\n", existing = "FT\r\n5 10 15 10 12 1 1\r\n";
        const auto beforeBytes = head + "FT\r\n0 0 100 0 12 6 1\r\n" + existing + tail;
        const auto onceBytes = head + front + existing + "FT\r\n30 0 100 0 12 6 1\r\n" + tail;
        const auto twiceBytes = head + front + existing + "FT\r\n30 0 75 0 12 6 1\r\nFT\r\n75 0 100 0 12 6 1\r\n" + tail;
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto input = dir.filePath("input.pcb"), output = dir.filePath("split.pcb"), occupied = dir.filePath("existing.pcb");
        const QByteArray sentinel = "keep-me";
        QVERIFY(write(input, raw));
        QVERIFY(write(occupied, sentinel));
        const auto source = pt::LegacyPcbReader::readFile(input);
        QVERIFY2(source.succeeded(), qPrintable(source.error));
        const auto& original = *source.document;
        pt::BoardEditSession session;
        session.reset(source.document);
        const pt::PrimitiveId first{pt::PrimitiveKind::Track, 0}, second{pt::PrimitiveKind::Track, 1}, rear{pt::PrimitiveKind::Track, 2};
        QVERIFY(session.setTrackLayer(second, session.revision(), 6));
        QVERIFY(session.deleteTrack(first, session.revision()));
        QVERIFY(session.addTrack({5, 10}, {15, 10}, 12, 1, session.revision()));
        const auto revision = session.revision();
        using Writer = pt::LegacyPcbWriter;
        const auto options = pt::TrackCreationPolicy::encoding();
        const auto prepared = [&] {
            return Writer::prepareWithCreated(original, *session.document(), options, session.trackEdits()).bytes;
        };
        QCOMPARE(prepared(), beforeBytes);
        QVERIFY(session.splitTrack(first, revision, {30, 0}));
        QCOMPARE(session.revision(), revision + 1);
        QCOMPARE(prepared(), onceBytes);
        QVERIFY(session.splitTrack(rear, session.revision(), {75, 0}));
        QCOMPARE(session.revision(), revision + 2);
        QCOMPARE(prepared(), twiceBytes);

        // 每次撤销同时恢复前段与后段；重做复用原身份，不重新分配。
        QVERIFY(session.undo());
        QCOMPARE(session.revision(), revision + 3);
        QCOMPARE(prepared(), onceBytes);
        QVERIFY(session.undo());
        QCOMPARE(session.revision(), revision + 4);
        QCOMPARE(prepared(), beforeBytes);
        QVERIFY(session.redo());
        QCOMPARE(session.revision(), revision + 5);
        QCOMPARE(prepared(), onceBytes);
        QVERIFY(session.redo());
        QCOMPARE(session.revision(), revision + 6);
        const auto& tracks = session.document()->tracks;
        QCOMPARE(tracks.size(), 4);
        QCOMPARE(tracks[0].identity, pt::TrackIdentity::loaded(4));
        QCOMPARE(tracks[0].extra, std::optional<int>(1));
        for (qsizetype i = 1; i < tracks.size(); ++i) {
            QCOMPARE(tracks[i].identity, pt::TrackIdentity::created(i));
            QVERIFY(!tracks[i].extra.has_value());
        }

        const auto proof = session.trackEdits();
        QVERIFY(!Writer::saveAsWithCreated(output, original, *session.document(), options).succeeded());
        QVERIFY(!QFile::exists(output));
        const auto result = Writer::saveAsWithCreated(output, original, *session.document(), options, proof);
        QVERIFY2(result.succeeded(), qPrintable(result.error));
        QCOMPARE(read(output), twiceBytes);
        const auto reopened = pt::LegacyPcbReader::readFile(output);
        QVERIFY2(reopened.succeeded(), qPrintable(reopened.error));
        QCOMPARE(reopened.document->tracks.size(), tracks.size());
        for (qsizetype i = 0; i < tracks.size(); ++i) {
            const auto& track = reopened.document->tracks[i];
            QCOMPARE(track.identity, pt::TrackIdentity::loaded(2 + 2 * i));
            QCOMPARE(track.start, tracks[i].start);
            QCOMPARE(track.end, tracks[i].end);
            QCOMPARE(track.width, tracks[i].width);
            QCOMPARE(track.layer, tracks[i].layer);
            QCOMPARE(track.extra, std::optional<int>(1));
        }
        QVERIFY(!Writer::saveAsWithCreated(input, original, *session.document(), options, proof).succeeded());
        QVERIFY(!Writer::saveAsWithCreated(occupied, original, *session.document(), options, proof).succeeded());
        QCOMPARE(read(input), raw);
        QCOMPARE(read(occupied), sentinel);
        QCOMPARE(original.sourceBytes, raw);
    }

    void joinTracksHistoryAndSaveAs_data() {
        QTest::addColumn<bool>("splitFirst");
        QTest::newRow("loaded-loaded") << false;
        QTest::newRow("loaded-created-after-split") << true;
    }
    void joinTracksHistoryAndSaveAs() {
        QFETCH(bool, splitFirst);
        using Id = pt::TrackIdentity;
        using Writer = pt::LegacyPcbWriter;
        const QByteArray head = "PCB FILE 4\r\n", tail = "ENDPCB\r\n";
        const QByteArray crossing = splitFirst ? "FT\r\n30 5 30 15 12 1 1\r\n" : "FT\r\n30 5 30 15 12 6 1\r\n";
        const QByteArray extra = splitFirst ? "FT\r\n0 50 20 50 12 1 1\r\n" : "";
        const QByteArray front = splitFirst ? "FT\r\n90 30 -90 -30 12 6 1\r\n" : "FT\r\n30 10 90 30 12 1 1\r\n";
        const QByteArray rear = splitFirst ? "FT\r\n30 10 -60 -20 12 6 1\r\n" : "FT\r\n-60 -20 30 10 12 1 1\r\n";
        const auto raw = splitFirst ? head + crossing + front + tail : head + front + crossing + rear + tail;
        const auto beforeBytes = splitFirst ? head + crossing + "FT\r\n90 30 30 10 12 6 1\r\n" + extra + rear + tail : raw;
        const auto expected = splitFirst ? head + crossing + "FT\r\n90 30 -60 -20 12 6 1\r\n" + extra + tail
                                         : head + "FT\r\n-60 -20 90 30 12 1 1\r\n" + crossing + tail;

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto input = dir.filePath("input.pcb"), output = dir.filePath("joined.pcb"), occupied = dir.filePath("existing.pcb");
        const QByteArray sentinel = "keep-me";
        QVERIFY(write(input, raw));
        QVERIFY(write(occupied, sentinel));
        const auto source = pt::LegacyPcbReader::readFile(input);
        QVERIFY2(source.succeeded(), qPrintable(source.error));
        const auto& original = *source.document;
        pt::BoardEditSession session;
        session.reset(source.document);
        const qsizetype kept = splitFirst ? 1 : 0;
        if (splitFirst) {
            const pt::PrimitiveId first{pt::PrimitiveKind::Track, kept};
            QVERIFY(session.setTrackEndpoint(first, session.revision(), pt::TrackEndpoint::End, {-60, -20}));
            QVERIFY(session.addTrack({0, 50}, {20, 50}, 12, 1, session.revision()));
            QVERIFY(session.splitTrack(first, session.revision(), {30, 10}));
        }
        session.markSaved();
        const auto rev = session.revision();
        const auto last = session.document()->tracks.size() - 1;
        const auto removed = splitFirst ? Id::created(2) : Id::loaded(6);
        const auto options = pt::TrackCreationPolicy::encoding();
        const auto prepared = [&] {
            return Writer::prepareWithCreated(original, *session.document(), options, session.trackEdits()).bytes;
        };
        QCOMPARE(session.document()->tracks[last].identity, removed);
        QCOMPARE(prepared(), beforeBytes);

        // 非八方向共线；两组分别替换首段的起点、终点，异层交叉线原样保留。
        QString error;
        QVERIFY2(session.joinTracks({kept, last}, rev, &error), qPrintable(error));
        QCOMPARE(session.revision(), rev + 1);
        QVERIFY(session.dirty());
        const auto joined = session.document();
        QCOMPARE(joined->tracks.size(), last);
        QCOMPARE(joined->tracks[kept].identity, Id::loaded(2 + 2 * kept));
        QCOMPARE(joined->tracks[kept].start, splitFirst ? QPointF(90, 30) : QPointF(-60, -20));
        QCOMPARE(joined->tracks[kept].end, splitFirst ? QPointF(-60, -20) : QPointF(90, 30));
        QCOMPARE(joined->tracks[1 - kept].identity, Id::loaded(4 - 2 * kept));
        if (splitFirst) QCOMPARE(joined->tracks[2].identity, Id::created(1));
        const auto proof = session.trackEdits();
        auto forged = *joined;
        forged.tracks[kept].end += QPointF(3, 1);
        QVERIFY(!Writer::prepareWithCreated(original, forged, options, proof).succeeded());
        QCOMPARE(prepared(), expected);

        QVERIFY(session.undo());
        QVERIFY(!session.dirty());
        QCOMPARE(session.document()->tracks[last].identity, removed);
        QCOMPARE(prepared(), beforeBytes);
        QVERIFY(session.redo());
        QVERIFY(session.dirty());
        QCOMPARE(session.revision(), rev + 3);
        QVERIFY(!Writer::prepareWithCreated(original, *session.document(), options, proof).succeeded());

        QVERIFY(!Writer::saveAsWithCreated(output, original, *session.document(), options).succeeded());
        QVERIFY(!QFile::exists(output));
        const auto currentProof = session.trackEdits();
        const auto save = [&](const QString& path) {
            return Writer::saveAsWithCreated(path, original, *session.document(), options, currentProof);
        };
        const auto result = save(output);
        QVERIFY2(result.succeeded(), qPrintable(result.error));
        QCOMPARE(read(output), expected);
        const auto reopened = pt::LegacyPcbReader::readFile(output);
        QVERIFY2(reopened.succeeded(), qPrintable(reopened.error));
        QCOMPARE(reopened.document->tracks.size(), last);
        for (qsizetype i = 0; i < last; ++i) {
            const auto& track = reopened.document->tracks[i];
            const auto& current = session.document()->tracks[i];
            QCOMPARE(track.identity, Id::loaded(2 + 2 * i));
            QCOMPARE(track.start, current.start);
            QCOMPARE(track.end, current.end);
            QCOMPARE(track.width, current.width);
            QCOMPARE(track.layer, current.layer);
            QCOMPARE(track.extra, std::optional<int>(1));
        }
        QVERIFY(!save(input).succeeded());
        QVERIFY(!save(occupied).succeeded());
        QCOMPARE(read(input), raw);
        QCOMPARE(read(occupied), sentinel);
        QCOMPARE(original.sourceBytes, raw);
        QVERIFY(session.addTrack({0, 60}, {20, 60}, 12, 1, session.revision()));
        QCOMPARE(session.document()->tracks.last().identity, Id::created(splitFirst ? 3 : 1));
    }

    void joinCreatedSegmentsAndUndoPolyline() {
        const auto input = pt::LegacyPcbReader::parse("PCB FILE 4\r\nENDPCB\r\n");
        QVERIFY(input.succeeded());
        pt::BoardEditSession session;
        session.reset(input.document);
        const auto bytes = [&] {
            return pt::LegacyPcbWriter::prepareWithCreated(*input.document, *session.document(),
                pt::TrackCreationPolicy::encoding(), session.trackEdits()).bytes;
        };
        QVERIFY(session.addPolyline({{20,0},{0,0},{-20,0},{-20,50}},6,session.revision()));
        const auto before = bytes();
        QVERIFY(session.joinTracks({0,1},session.revision()));
        QCOMPARE(session.document()->tracks[0].identity, pt::TrackIdentity::created(1));
        QCOMPARE(session.document()->tracks[1].identity, pt::TrackIdentity::created(3));
        QCOMPARE(bytes(), QByteArray("PCB FILE 4\r\nFT\r\n20 0 -20 0 12 6 1\r\nFT\r\n-20 0 -20 50 12 6 1\r\nENDPCB\r\n"));
        QVERIFY(session.undo());
        QCOMPARE(bytes(), before);
        QVERIFY(session.undo());
        QCOMPARE(bytes(), input.document->sourceBytes);
    }

    void polylineSaveAsPreservesOrderAndHistory_data() {
        QTest::addColumn<bool>("existing");
        QTest::newRow("new-board") << false;
        QTest::newRow("edited-board") << true;
    }
    void polylineSaveAsPreservesOrderAndHistory() {
        QFETCH(bool, existing);
        using Writer = pt::LegacyPcbWriter;
        using Id = pt::TrackIdentity;
        const QByteArray head = "PCB FILE 4\r\n", tail = "ENDPCB\r\n", sentinel = "keep-me";
        const auto raw = head + (existing ? QByteArray("FT\r\n0 0 15 0 12 1 1\r\n") : QByteArray{}) + tail;
        const QByteArray prefix = existing ? "FT\r\n0 0 20 0 12 6 1\r\nFT\r\n5 10 15 10 12 1 1\r\n" : "";
        const auto expected = head + prefix + "FT\r\n0 0 20 0 12 6 1\r\nFT\r\n20 0 25 5 12 6 1\r\n"
            "FT\r\n25 5 25 15 12 6 1\r\n" + tail;
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto input = dir.filePath("input.pcb"), output = dir.filePath("polyline.pcb"), occupied = dir.filePath("existing.pcb");
        if (existing) QVERIFY(write(input, raw));
        QVERIFY(write(occupied, sentinel));
        const auto source = existing ? pt::LegacyPcbReader::readFile(input) : pt::TrackCreationPolicy::newBoard().read;
        QVERIFY2(source.succeeded(), qPrintable(source.error));
        const auto& original = *source.document;
        pt::BoardEditSession session;
        session.reset(source.document);
        if (existing) {
            const pt::PrimitiveId first{pt::PrimitiveKind::Track, 0};
            QVERIFY(session.setTrackEndpoint(first, session.revision(), pt::TrackEndpoint::End, {20, 0}));
            QVERIFY(session.setTrackLayer(first, session.revision(), 6));
            QVERIFY(session.addTrack({5, 10}, {15, 10}, 12, 1, session.revision()));
        }
        session.markSaved();
        const auto rev = session.revision();
        const auto offset = session.document()->tracks.size();
        const auto options = pt::TrackCreationPolicy::encoding();
        const auto prepared = [&] {
            return Writer::prepareWithCreated(original, *session.document(), options, session.trackEdits()).bytes;
        };
        const QList<QPointF> points{{0, 0}, {20, 0}, {25, 5}, {25, 15}};
        // 首段与已载入底层线重合，折线不检查板上旧线。
        QString error;
        QVERIFY2(session.addPolyline(points, 6, rev, &error), qPrintable(error));
        QCOMPARE(session.revision(), rev + 1);
        QVERIFY(session.dirty());
        QCOMPARE(prepared(), expected);
        const auto appended = session.document();
        QVERIFY(session.undo());
        QCOMPARE(session.revision(), rev + 2);
        QCOMPARE(session.document()->tracks.size(), offset);
        QVERIFY(!session.dirty());
        QCOMPARE(prepared(), head + prefix + tail);
        QVERIFY(session.redo());
        QCOMPARE(session.revision(), rev + 3);
        QCOMPARE(prepared(), expected);

        const auto& tracks = session.document()->tracks;
        QCOMPARE(tracks.size(), offset + 3);
        if (existing) {
            QCOMPARE(tracks[0].identity, Id::loaded(2));
            QCOMPARE(tracks[1].identity, Id::created(1));
        }
        for (qsizetype i = 0; i < 3; ++i) {
            const auto& track = tracks[offset + i];
            QCOMPARE(track.identity, Id::created(i + (existing ? 2 : 1)));
            QCOMPARE(track.identity, appended->tracks[offset + i].identity);
            QCOMPARE(track.start, points[i]);
            QCOMPARE(track.end, points[i + 1]);
            QCOMPARE(track.width, 12);
            QCOMPARE(track.layer, 6);
            QVERIFY(!track.extra.has_value());
            QCOMPARE(track.source.line, pt::PrimitiveSource{}.line);
            QCOMPARE(track.source.component, pt::PrimitiveSource{}.component);
            QCOMPARE(track.source.byteOffset, pt::PrimitiveSource{}.byteOffset);
        }
        const auto save = [&](const QString& path) {
            return Writer::saveAsWithCreated(path, original, *session.document(), options, session.trackEdits());
        };
        const auto result = save(output);
        QVERIFY2(result.succeeded(), qPrintable(result.error));
        QCOMPARE(read(output), expected);
        const auto reopened = pt::LegacyPcbReader::readFile(output);
        QVERIFY2(reopened.succeeded(), qPrintable(reopened.error));
        QCOMPARE(reopened.document->tracks.size(), tracks.size());
        for (qsizetype i = 0; i < tracks.size(); ++i) {
            QCOMPARE(reopened.document->tracks[i].identity, Id::loaded(2 + 2 * i));
            QCOMPARE(reopened.document->tracks[i].extra, std::optional<int>(1));
        }
        if (existing) {
            QVERIFY(!save(input).succeeded());
            QCOMPARE(read(input), raw);
        }
        QVERIFY(!save(occupied).succeeded());
        QCOMPARE(read(occupied), sentinel);
        QCOMPARE(original.sourceBytes, raw);
    }

    void moveTracksHistoryAndSaveAsPreservePhysicalIdentity() {
        const QByteArray head = "PCB FILE 4\r\n", same = "FT\r\n0 0 100 0 12 1 1\r\n", tail = "ENDPCB\r\n";
        const auto raw = head + same + same + same + "FT\r\n200 10 300 10 12 1 1\r\n" + tail;
        const auto beforeBytes = head + same + same + "FT\r\n200 10 240 10 12 6 1\r\nFT\r\n240 10 300 10 12 6 1\r\n" + tail;
        const auto movedBytes = head + "FT\r\n25 -30 125 -30 12 1 1\r\n" + same
            + "FT\r\n225 -20 265 -20 12 6 1\r\nFT\r\n265 -20 325 -20 12 6 1\r\n" + tail;
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto input = dir.filePath("input.pcb"), output = dir.filePath("moved.pcb"), occupied = dir.filePath("existing.pcb");
        const QByteArray sentinel = "keep-me";
        QVERIFY(write(input, raw));
        QVERIFY(write(occupied, sentinel));
        const auto source = pt::LegacyPcbReader::readFile(input);
        QVERIFY2(source.succeeded(), qPrintable(source.error));
        const auto& original = *source.document;
        pt::BoardEditSession session;
        session.reset(source.document);
        QVERIFY(session.deleteTrack({pt::PrimitiveKind::Track, 0}, session.revision()));
        const pt::PrimitiveId split{pt::PrimitiveKind::Track, 2};
        QVERIFY(session.setTrackLayer(split, session.revision(), 6));
        QVERIFY(session.splitTrack(split, session.revision(), {240, 10}));
        session.markSaved();
        const auto revision = session.revision();
        using Writer = pt::LegacyPcbWriter;
        const auto options = pt::TrackCreationPolicy::encoding();
        const auto prepared = [&] {
            return Writer::prepareWithCreated(original, *session.document(), options, session.trackEdits()).bytes;
        };
        QCOMPARE(prepared(), beforeBytes);

        // 删除后按当前下标选中一条同形线和分段的两段，另一条同形线不动。
        QString error;
        QVERIFY2(session.moveTracks({0, 2, 3}, revision, {25, -30}, &error), qPrintable(error));
        QCOMPARE(session.revision(), revision + 1);
        QVERIFY(session.dirty());
        QCOMPARE(prepared(), movedBytes);
        QVERIFY(session.undo());
        QCOMPARE(session.revision(), revision + 2);
        QVERIFY(!session.dirty());
        QCOMPARE(prepared(), beforeBytes);
        QVERIFY(session.redo());
        QCOMPARE(session.revision(), revision + 3);
        QVERIFY(session.dirty());
        QCOMPARE(prepared(), movedBytes);

        const auto& tracks = session.document()->tracks;
        QCOMPARE(tracks.size(), 4);
        QCOMPARE(tracks[0].identity, pt::TrackIdentity::loaded(4));
        QCOMPARE(tracks[1].identity, pt::TrackIdentity::loaded(6));
        QCOMPARE(tracks[2].identity, pt::TrackIdentity::loaded(8));
        QCOMPARE(tracks[3].identity, pt::TrackIdentity::created(1));
        QVERIFY(!tracks[3].extra.has_value());
        const auto save = [&](const QString& path) {
            return Writer::saveAsWithCreated(path, original, *session.document(), options, session.trackEdits());
        };
        const auto result = save(output);
        QVERIFY2(result.succeeded(), qPrintable(result.error));
        QCOMPARE(read(output), movedBytes);
        const auto reopened = pt::LegacyPcbReader::readFile(output);
        QVERIFY2(reopened.succeeded(), qPrintable(reopened.error));
        QCOMPARE(reopened.document->tracks.size(), tracks.size());
        for (qsizetype i = 0; i < tracks.size(); ++i) {
            const auto& track = reopened.document->tracks[i];
            QCOMPARE(track.identity, pt::TrackIdentity::loaded(2 + 2 * i));
            QCOMPARE(track.start, tracks[i].start);
            QCOMPARE(track.end, tracks[i].end);
            QCOMPARE(track.width, tracks[i].width);
            QCOMPARE(track.layer, tracks[i].layer);
            QCOMPARE(track.extra, std::optional<int>(1));
        }
        QVERIFY(!save(input).succeeded());
        QVERIFY(!save(occupied).succeeded());
        QCOMPARE(read(input), raw);
        QCOMPARE(read(occupied), sentinel);
        QCOMPARE(original.sourceBytes, raw);
    }

    void moveTracksRejectsInvalidGroupsWithoutPartialChanges() {
        const QByteArray raw = "PCB FILE 4\r\nFT\r\n0 0 100 0 12 1 1\r\n"
                               "FT\r\n999900 1000000 1000000 1000000 12 6 1\r\nENDPCB\r\n";
        const auto source = pt::LegacyPcbReader::parse(raw);
        QVERIFY(source.succeeded());
        pt::BoardEditSession session;
        session.reset(source.document);
        QVERIFY(session.addTrack({0, 10}, {100, 10}, 14, 1, session.revision()));
        session.markSaved();
        const auto revision = session.revision();
        const auto before = session.document();
        // 末项下标无效、宽度不支持或坐标越界时，首项也不得移动。
        const struct { QList<qsizetype> indices; QPointF delta; } invalid[] = {
            {{}, {1, 0}}, {{-1, 0}, {1, 0}}, {{0, 0}, {1, 0}}, {{1, 0}, {-1, 0}},
            {{0, 3}, {1, 0}}, {{0, 2}, {1, 0}}, {{0, 1}, {1, 0}}, {{0, 1}, {0, 1}},
            {{0}, {0, 0}}, {{0}, {1, 0.5}}, {{0}, {-2000001, 0}},
            {{0}, {0, std::numeric_limits<qreal>::quiet_NaN()}},
        };
        QVERIFY(!session.moveTracks({0}, revision - 1, {1, 0}));
        for (const auto& request : invalid) {
            QVERIFY(!session.moveTracks(request.indices, revision, request.delta));
            QCOMPARE(session.revision(), revision);
            QCOMPARE(session.document(), before);
            QVERIFY(!session.dirty());
            QVERIFY(session.canUndo());
            QVERIFY(!session.canRedo());
        }

        auto unsupported = raw;
        unsupported.replace("12 6 1\r\n", "12 6 2\r\n");
        const auto other = pt::LegacyPcbReader::parse(unsupported);
        QVERIFY(other.succeeded());
        session.reset(other.document);
        const auto otherRevision = session.revision();
        QVERIFY(!session.moveTracks({0}, otherRevision, {1, 0}));
        QCOMPARE(session.revision(), otherRevision);
        QVERIFY(!session.dirty());
        QVERIFY(!session.canUndo());
    }

    void blockCopyAndDeleteKeepOrderThroughHistoryAndSaveAs() {
        using Id = pt::TrackIdentity;
        using Writer = pt::LegacyPcbWriter;
        const QByteArray head = "PCB FILE 4\r\n", same = "FT\r\n0 0 100 0 12 1 1\r\n", tail = "ENDPCB\r\n";
        const auto raw = head + same + same + "FT\r\n200 10 300 10 12 1 1\r\n" + tail;
        const QByteArray front = "FT\r\n200 10 240 10 12 6 1\r\n", rear = "FT\r\n240 10 300 10 12 6 1\r\n";
        const QByteArray copySame = "FT\r\n25 -30 125 -30 12 1 1\r\n", copyRear = "FT\r\n265 -20 325 -20 12 6 1\r\n";
        const auto beforeBytes = head + same + same + front + rear + tail;
        const auto copiedBytes = head + same + same + front + rear + copySame
            + "FT\r\n225 -20 265 -20 12 6 1\r\n" + copyRear + tail;
        const auto remainingBytes = head + same + front + copySame + copyRear + tail;
        const QList<Id> beforeIds{Id::loaded(2), Id::loaded(4), Id::loaded(6), Id::created(1)};
        const auto copiedIds = beforeIds + QList<Id>{Id::created(2), Id::created(3), Id::created(4)};
        const QList<Id> remainingIds{Id::loaded(4), Id::loaded(6), Id::created(2), Id::created(4)};

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto input = dir.filePath("input.pcb"), output = dir.filePath("block.pcb");
        const auto occupied = dir.filePath("existing.pcb"), empty = dir.filePath("empty.pcb");
        const QByteArray sentinel = "keep-me";
        QVERIFY(write(input, raw));
        QVERIFY(write(occupied, sentinel));
        const auto source = pt::LegacyPcbReader::readFile(input);
        QVERIFY2(source.succeeded(), qPrintable(source.error));
        const auto& original = *source.document;
        pt::BoardEditSession session;
        session.reset(source.document);
        const pt::PrimitiveId split{pt::PrimitiveKind::Track, 2};
        QVERIFY(session.setTrackLayer(split, session.revision(), 6));
        QVERIFY(session.splitTrack(split, session.revision(), {240, 10}));
        session.markSaved();
        const auto options = pt::TrackCreationPolicy::encoding();
        const auto prepared = [&] {
            return Writer::prepareWithCreated(original, *session.document(), options, session.trackEdits()).bytes;
        };
        const auto ids = [&] {
            QList<Id> result;
            for (const auto& track : session.document()->tracks) result.append(track.identity);
            return result;
        };
        const auto save = [&](const QString& path) {
            return Writer::saveAsWithCreated(path, original, *session.document(), options, session.trackEdits());
        };
        QCOMPARE(prepared(), beforeBytes);
        const auto revision = session.revision();
        QString error;
        // 复制第二条同形线及换层后的两段；新副本不得继承来源或附加字段。
        QVERIFY2(session.copyTracks({1, 2, 3}, revision, {25, -30}, &error), qPrintable(error));
        QCOMPARE(session.revision(), revision + 1);
        QCOMPARE(ids(), copiedIds);
        QCOMPARE(prepared(), copiedBytes);
        for (qsizetype i = beforeIds.size(); i < copiedIds.size(); ++i) {
            const auto& copy = session.document()->tracks[i];
            QCOMPARE(copy.source.line, qsizetype(0));
            QCOMPARE(copy.source.component, qsizetype(-1));
            QCOMPARE(copy.source.byteOffset, qint64(-1));
            QVERIFY(!copy.extra.has_value());
        }
        QVERIFY2(session.deleteTracks({0, 3, 5}, session.revision(), &error), qPrintable(error));
        QCOMPARE(session.revision(), revision + 2);
        QCOMPARE(ids(), remainingIds);
        QCOMPARE(prepared(), remainingBytes);

        QVERIFY(session.undo());
        QCOMPARE(ids(), copiedIds);
        QCOMPARE(prepared(), copiedBytes);
        QVERIFY(session.undo());
        QCOMPARE(ids(), beforeIds);
        QCOMPARE(prepared(), beforeBytes);
        QVERIFY(!session.dirty());
        QVERIFY(session.redo());
        QCOMPARE(ids(), copiedIds);
        QCOMPARE(prepared(), copiedBytes);
        QVERIFY(session.redo());
        QCOMPARE(ids(), remainingIds);
        QVERIFY(session.dirty());
        const auto saved = save(output);
        QVERIFY2(saved.succeeded(), qPrintable(saved.error));
        QCOMPARE(read(output), remainingBytes);
        const auto reopened = pt::LegacyPcbReader::readFile(output);
        QVERIFY2(reopened.succeeded(), qPrintable(reopened.error));
        QCOMPARE(reopened.document->tracks.size(), remainingIds.size());
        for (qsizetype i = 0; i < remainingIds.size(); ++i) {
            const auto& track = reopened.document->tracks[i];
            QCOMPARE(track.identity, Id::loaded(2 + 2 * i));
            QCOMPARE(track.extra, std::optional<int>(1));
        }
        QVERIFY(!save(input).succeeded());
        QVERIFY(!save(occupied).succeeded());
        QCOMPARE(read(input), raw);
        QCOMPARE(read(occupied), sentinel);
        QCOMPARE(original.sourceBytes, raw);

        const auto beforeEmpty = session.revision();
        QVERIFY2(session.deleteTracks({0, 1, 2, 3}, beforeEmpty, &error), qPrintable(error));
        QCOMPARE(session.revision(), beforeEmpty + 1);
        QVERIFY(session.document()->tracks.isEmpty());
        QVERIFY(session.undo());
        QCOMPARE(ids(), remainingIds);
        QCOMPARE(prepared(), remainingBytes);
        QVERIFY(session.redo());
        QVERIFY(session.document()->tracks.isEmpty());
        const auto savedEmpty = save(empty);
        QVERIFY2(savedEmpty.succeeded(), qPrintable(savedEmpty.error));
        QCOMPARE(read(empty), head + tail);
        const auto reopenedEmpty = pt::LegacyPcbReader::readFile(empty);
        QVERIFY2(reopenedEmpty.succeeded(), qPrintable(reopenedEmpty.error));
        QVERIFY(reopenedEmpty.document->tracks.isEmpty());
    }

    void blockCopyRejectsZeroLengthWithoutCopyingEarlierTrack() {
        const auto source = pt::LegacyPcbReader::parse("PCB FILE 4\r\nFT\r\n0 0 100 0 12 1 1\r\n"
                                                      "FT\r\n50 50 50 50 12 6 1\r\nENDPCB\r\n");
        QVERIFY2(source.succeeded(), qPrintable(source.error));
        pt::BoardEditSession session;
        session.reset(source.document);
        const auto revision = session.revision();
        const auto before = session.document();
        QVERIFY(!session.copyTracks({0, 1}, revision, {25, -30}));
        QCOMPARE(session.revision(), revision);
        QCOMPARE(session.document(), before);
        QVERIFY(!session.dirty());
        QVERIFY(!session.canUndo());
    }

    void combinedTrackEditsSaveAsAndReplay() {
        using Writer = pt::LegacyPcbWriter;
        const QByteArray raw = "PCB FILE 4\r\nFT\r\n100 200 140 200 12 1 1\r\n"
            "FT\r\n100 100 160 100 12 1 1\r\nENDPCB\r\n";
        const QByteArray expected = "PCB FILE 4\r\n"
            "FT\r\n120 100 150 100 12 6 1\r\n"
            "FT\r\n150 100 200 100 12 6 1\r\n"
            "FT\r\n120 300 160 300 12 1 1\r\n"
            "FT\r\n130 150 180 150 12 6 1\r\n"
            "FT\r\n100 350 140 350 12 1 1\r\n"
            "FT\r\n200 200 240 200 12 1 1\r\n"
            "FT\r\n240 200 240 230 12 1 1\r\nENDPCB\r\n";
        const auto source = pt::LegacyPcbReader::parse(raw);
        QVERIFY2(source.succeeded(), qPrintable(source.error));
        const auto& original = *source.document;
        pt::BoardEditSession session;
        session.reset(source.document);
        const pt::PrimitiveId edited{pt::PrimitiveKind::Track, 1};
        QVERIFY(session.setTrackEndpoint(edited, session.revision(), pt::TrackEndpoint::End, {180, 100}));
        QVERIFY(session.setTrackLayer(edited, session.revision(), 6));
        QVERIFY(session.splitTrack(edited, session.revision(), {130, 100}));
        QVERIFY(session.addTrack({100, 300}, {140, 300}, 12, 1, session.revision()));
        const QList<qsizetype> group{1, 2, 3};
        QVERIFY(session.copyTracks(group, session.revision(), {0, 50}));
        QVERIFY(session.moveTracks(group, session.revision(), {20, 0}));
        // 混合删除修改线之前的载入记录与组复制的首段，再合并折线的两段共线线段。
        QVERIFY(session.deleteTracks({0, 4}, session.revision()));
        QVERIFY(session.addPolyline({{200, 200}, {220, 200}, {240, 200}, {240, 230}}, 1, session.revision()));
        QVERIFY(session.joinTracks({5, 6}, session.revision()));
        QVERIFY(session.dirty());

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = dir.filePath(QStringLiteral("综合编辑.pcb"));
        const auto options = pt::TrackCreationPolicy::encoding();
        const auto saved = Writer::saveAsWithCreated(path, original, *session.document(), options, session.trackEdits());
        QVERIFY2(saved.succeeded(), qPrintable(saved.error));
        session.markSaved();
        QCOMPARE(read(path), expected);
        const auto reopened = pt::LegacyPcbReader::readFile(path);
        QVERIFY2(reopened.succeeded(), qPrintable(reopened.error));
        QCOMPARE(reopened.document->sourceBytes, expected);
        QCOMPARE(reopened.document->tracks.size(), 7);

        const auto prepare = [&] {
            return Writer::prepareWithCreated(original, *session.document(), options, session.trackEdits());
        };
        while (session.canUndo()) QVERIFY(session.undo());
        QVERIFY(session.dirty());
        const auto undone = prepare();
        QVERIFY2(undone.succeeded(), qPrintable(undone.error));
        QCOMPARE(undone.bytes, raw);
        while (session.canRedo()) QVERIFY(session.redo());
        QVERIFY(!session.dirty());
        const auto redone = prepare();
        QVERIFY2(redone.succeeded(), qPrintable(redone.error));
        QCOMPARE(redone.bytes, expected);
    }

    void untouchedBytesRoundTripExactly_data() {
        QTest::addColumn<QByteArray>("bytes");
        QTest::newRow("mixed-encoding-and-netdef") << fixture();
        QTest::newRow("empty-no-final-newline") << QByteArray("PCB FILE 4\nENDPCB");
        QTest::newRow("all-crlf") << QByteArray("PCB FILE 4\r\nFT\r\n0 0 10 10 1 1\r\nENDPCB\r\n");
    }
    void untouchedBytesRoundTripExactly() {
        QFETCH(QByteArray, bytes);
        const auto loaded = pt::LegacyPcbReader::parse(bytes); QVERIFY2(loaded.succeeded(), qPrintable(loaded.error));
        const auto result = pt::LegacyPcbWriter::prepare(*loaded.document, *loaded.document);
        QVERIFY2(result.succeeded(), qPrintable(result.error)); QCOMPARE(result.bytes, bytes);
    }
    void freeTextRebasesWithoutTruncation_data() {
        QTest::addColumn<int>("direction");
        for (int code:{0,1,2,3,16,17,18,19}) QTest::newRow(QByteArray::number(code).constData()) << code;
    }
    void freeTextRebasesWithoutTruncation() {
        QFETCH(int,direction);
        const QByteArray prefix="PCB FILE 4\n", line="FT\n-1 0 9 0 10 1\n";
        const QByteArray header=" FS\r\n-000 +01 10 "+QByteArray::number(direction)+" 2 7\n";
        const auto first=header+QByteArray(80,' ')+"Z\r\n";
        const auto rest=header+QByteArray(31,'A')+" \x82\n"+header+"ENDPCB\nENDPCB\x1a";
        const auto input=prefix+line+first+line+rest;
        const auto original=pt::LegacyPcbReader::parse(input); QVERIFY(original.succeeded());
        pt::BoardEditSession session; session.reset(original.document);
        QVERIFY(session.deleteTrack({pt::PrimitiveKind::Track,0},session.revision()));
        QVERIFY(session.moveTrack({pt::PrimitiveKind::Track,0},session.revision(),{1000,0}));
        const auto result=pt::LegacyPcbWriter::prepare(*original.document,*session.document());
        QVERIFY2(result.succeeded(),qPrintable(result.error));
        QCOMPARE(result.bytes,prefix+first+"FT\n999 0 1009 0 10 1\n"+rest);
        const auto reopened=pt::LegacyPcbReader::parse(result.bytes); QVERIFY(reopened.succeeded());
        const auto& texts=reopened.document->texts; QCOMPARE(texts.size(),3);
        QCOMPARE(texts[0].value,QString(80,' ')+"Z"); QCOMPARE(texts[1].value,QString(31,'A')+" "+QChar(QChar::ReplacementCharacter));
        QCOMPARE(texts[2].value,QString("ENDPCB"));
        for (const auto& text:texts) { QCOMPARE(text.direction,direction&3); QCOMPARE(text.mirrored,direction>=16); }
        QCOMPARE(original.document->sourceBytes,input);
    }
    void movementAndDeletionPreserveAllUnmodifiedBytes() {
        const auto original = pt::LegacyPcbReader::parse(fixture()).document; QVERIFY(original);
        pt::BoardEditSession session; session.reset(original);
        QVERIFY(session.moveTrack({pt::PrimitiveKind::Track, 0}, session.revision(), {50,-25}));
        QVERIFY(session.deleteTrack({pt::PrimitiveKind::Track, 1}, session.revision()));
        const auto result = pt::LegacyPcbWriter::prepare(*original, *session.document());
        QVERIFY2(result.succeeded(), qPrintable(result.error));
        auto expected = fixture();
        expected.replace("\t+00100  100\t400 500  10\t1  +0042 \r\n", "\t150  75\t450 475  10\t1  +0042 \r\n");
        expected.replace("FT\n600 100 900 100 12 6\n", "");
        QCOMPARE(result.bytes, expected);
        const auto reopened = pt::LegacyPcbReader::parse(result.bytes); QVERIFY(reopened.succeeded());
        QCOMPARE(reopened.document->tracks.size(), 2);
        QCOMPARE(reopened.document->tracks[0].start, QPointF(150,75));
        QCOMPARE(reopened.document->tracks[0].extra, std::optional<int>(42));
        QCOMPARE(reopened.document->tracks[1].source.component, 0);
        QCOMPARE(reopened.document->embeddedNetlist->nets[0].metadata, original->embeddedNetlist->nets[0].metadata);
        QCOMPARE(original->sourceBytes, fixture());
        QVERIFY(session.undo()); QVERIFY(session.undo());
        QCOMPARE(pt::LegacyPcbWriter::prepare(*original,*session.document()).bytes, fixture());
    }
    void physicalBlankLinesPreserveBytesAndLoadedIdentity() {
        const QByteArray header = "PCB FILE 4\r\n";
        const QByteArray blanks(100000, '\n');
        const QByteArray firstFree = " FT \r\n10 20 30 40 5 1\r\n";
        const QByteArray component = "COMP\nU1\nDIP\nFT\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2\n"
            "CT\n0 0 100 0 10 1\nENDCOMP\n";
        const QByteArray secondFree = "FT\n70 80 90 100 6 6\n";
        const QByteArray thirdTag = "\tFT  \r\n";
        const QByteArray thirdValues = "\t00100  200\t300 400  10 6  +0042 \r\n";
        const QByteArray movedValues = "\t105  193\t305 393  10 6  +0042 \r\n";
        const QByteArray fourthFree = "FT\n500 600 700 800 9 1\n";
        const QByteArray netdef = "NETDEF\r\nGND\r\n[\r\nmetadata untouched\r\n]\r\n(\r\nU1-1\r\n)\r\n";
        const QByteArray beforeComponent = header + blanks;
        const QByteArray betweenRecords = "\r\n \t\r\n" + blanks;
        // DOS EOF 前后的空白都必须随原记录逐字保留。
        const QByteArray trailer = netdef + "\r\nENDPCB\r\n" + blanks + "\x1a \t\r\n\n";
        const QByteArray raw = beforeComponent + firstFree + betweenRecords + component + secondFree
            + betweenRecords + thirdTag + thirdValues + fourthFree + trailer;
        const auto loaded = pt::LegacyPcbReader::parse(raw);
        QVERIFY2(loaded.succeeded(), qPrintable(loaded.error));
        const auto& original = *loaded.document;
        QCOMPARE(original.tracks.size(), 5);
        const auto unchanged = pt::LegacyPcbWriter::prepare(original, original);
        QVERIFY2(unchanged.succeeded(), qPrintable(unchanged.error));
        QCOMPARE(unchanged.bytes, raw);

        pt::BoardEditSession session;
        session.reset(loaded.document);
        QVERIFY(session.moveTrack({pt::PrimitiveKind::Track, 3}, session.revision(), {5, -7}));
        QVERIFY(session.deleteTrack({pt::PrimitiveKind::Track, 2}, session.revision()));
        QVERIFY(session.deleteTrack({pt::PrimitiveKind::Track, 0}, session.revision()));
        const auto result = pt::LegacyPcbWriter::prepare(original, *session.document());
        QVERIFY2(result.succeeded(), qPrintable(result.error));
        QCOMPARE(result.bytes, beforeComponent + betweenRecords + component + betweenRecords
            + thirdTag + movedValues + fourthFree + trailer);
        const auto reopened = pt::LegacyPcbReader::parse(result.bytes);
        QVERIFY2(reopened.succeeded(), qPrintable(reopened.error));
        QCOMPARE(reopened.document->tracks.size(), 3);
        QCOMPARE(reopened.document->tracks[0].source.component, 0);
        QCOMPARE(reopened.document->tracks[1].start, QPointF(105, 193));
        QCOMPARE(reopened.document->tracks[1].extra, std::optional<int>(42));
        const qsizetype lines[] = {original.tracks[1].source.line - 2,
            original.tracks[3].source.line - 4, original.tracks[4].source.line - 4};
        for (qsizetype i = 0; i < reopened.document->tracks.size(); ++i) {
            QCOMPARE(reopened.document->tracks[i].source.line, lines[i]);
            QCOMPARE(reopened.document->tracks[i].identity, pt::TrackIdentity::loaded(lines[i]));
        }
        QCOMPARE(reopened.document->embeddedNetlist->nets.first().metadata,
            original.embeddedNetlist->nets.first().metadata);
        QCOMPARE(original.sourceBytes, raw);
    }
    void componentBlocksStayExactAcrossRebase_data() {
        QTest::addColumn<QByteArray>("change");
        for (const auto* key:{"control","pin-byte","hidden-style","corner-order","owner","member-line","mirror","placement",
                              "component-line","hidden-position","hidden-flag"})
            QTest::newRow(key) << QByteArray(key);
    }
    void componentBlocksStayExactAcrossRebase() {
        QFETCH(QByteArray,change);
        const QByteArray first="COMP\r\nU1\nDIP\n\x82\n+000 2 10 17 1 7\n0 3 10 0 1 7\n0 0 2 2 2\n"
            "CP\n0 0 62 120 1 30 1 13\n\x83\nCF\n4 6 2 1 1\nCS\n0 0 10 17 1 7\nCT\n\t\nENDCOMP\n";
        const auto second=QByteArray(first).replace("+000","-000").replace('\x83','\x84');
        const QByteArray prefix="PCB FILE 4\n", trailer="ENDPCB\x1a";
        const auto bytes=prefix+"FT\n0 0 9 0 12 1\n"+first+"FT\n0 0 99 0 12 1\n"+second+trailer;
        const auto original=pt::LegacyPcbReader::parse(bytes).document; QVERIFY(original);
        auto current=*original; current.tracks.removeFirst();
        current.tracks[0].start.rx()+=100; current.tracks[0].end.rx()+=100;
        if (change=="pin-byte") current.sourceBytes.replace('\x83','\x84');
        if (change=="hidden-style") current.sourceBytes.replace("+000","-000");
        if (change=="corner-order") current.sourceBytes.replace("4 6 2 1 1","2 1 4 6 1");
        if (change=="owner") current.pads[0].source.component=1;
        if (change=="member-line") current.pads[0].source.line=current.pads[1].source.line;
        if (change=="mirror") current.texts[0].mirrored=false;
        if (change=="placement") ++current.components[1].placement;
        if (change=="component-line") current.components[1].sourceLine=current.components[0].sourceLine;
        if (change=="hidden-position") current.components[1].commentLabel.position.ry()+=1e-13;
        if (change=="hidden-flag") current.components[0].designatorLabel.visible=true;
        QTemporaryDir dir; QVERIFY(dir.isValid()); const auto target=dir.filePath("test.pcb");
        const auto result=pt::LegacyPcbWriter::saveAs(target,*original,current);
        if (change=="control") {
            QVERIFY2(result.succeeded(),qPrintable(result.error));
            QCOMPARE(read(target),prefix+first+"FT\n100 0 199 0 12 1\n"+second+trailer);
            const auto parsed=pt::LegacyPcbReader::readFileWithLayout(target); QVERIFY(parsed.succeeded());
            QCOMPARE(parsed.layout.components.size(),2); QCOMPARE(parsed.layout.components[1].topLevelIndex,2);
            QCOMPARE(parsed.document->pads[0].name,parsed.document->pads[1].name);
            for (qsizetype i = 0; i < 2; ++i) {
                QCOMPARE(current.components[i].sourceLine, original->components[i].sourceLine);
                QCOMPARE(parsed.document->components[i].sourceLine, original->components[i].sourceLine - 2);
            }
        } else {
            QVERIFY(!result.succeeded()); QVERIFY(result.bytes.isEmpty()); QVERIFY(result.sha256.isEmpty());
            QVERIFY(!QFile::exists(target));
        }
        QCOMPARE(original->sourceBytes,bytes);
    }
    void componentTranslationPatchesOnlySelectedPhysicalBlock() {
        const QByteArray head = "PCB FILE 4\r\n\r\nFT\n-010 +002 020 -000 12 1 1\r\n";
        const QByteArray block = " COMP \r\nU1\nDIP\r\n\n"
            "\t+0005  +0008\t10 17 01 7 \r\n-0020 -0004 10 0 1 7\n+000 -000 +02 01 2\r\n"
            "CT\n\t+000   0002\t0020 +0002 010 1\r\nCP\r\n-000 +0003 60 80 1 20 1 13\n\x83\r\n"
            "CV\n0001 -000 40 20\r\nCA\n-0002 +009 50 5 10 7\r\n"
            "CF\n+0012  +0020  -0008 0004 06\r\nCS\n0003 +001 60 17 10 7\nCT\r\nENDCOMP\r\n";
        const QByteArray moved = " COMP \r\nU1\nDIP\r\n\n"
            "\t20  +0008\t10 17 01 7 \r\n-5 -0004 10 0 1 7\n15 -000 +02 01 2\r\n"
            "CT\n\t15   0002\t35 +0002 010 1\r\nCP\r\n15 +0003 60 80 1 20 1 13\n\x83\r\n"
            "CV\n16 -000 40 20\r\nCA\n13 +009 50 5 10 7\r\n"
            "CF\n27  +0020  7 0004 06\r\nCS\n18 +001 60 17 10 7\nCT\r\nENDCOMP\r\n";
        const QByteArray gap = "\t\r\n", tail = "ENDPCB\r\n\x1a \t\r\n";
        const auto raw = head + block + gap + block + tail;
        const auto source = pt::LegacyPcbReader::parse(raw);
        QVERIFY2(source.succeeded(), qPrintable(source.error));
        const auto& original = *source.document;
        QCOMPARE(original.components.size(), 2);
        QCOMPARE(original.components[0].sourceLine, qsizetype(5));
        constexpr qsizetype line = 28;
        const auto& target = original.components[1];
        QCOMPARE(target.sourceLine, line);
        QCOMPARE(target.designator, original.components[0].designator);
        QCOMPARE(target.origin, QPointF(0, 0));
        QCOMPARE(target.designatorLabel.position, QPointF(-20, -4));
        QVERIFY(!target.designatorLabel.visible);
        QCOMPARE(target.commentLabel.position, QPointF(5, 8));
        QVERIFY(target.comment.isEmpty());
        QVERIFY(target.commentLabel.visible);

        using Writer = pt::LegacyPcbWriter;
        const QPoint delta(15, 0);
        const auto result = Writer::prepareComponentTranslation(original, line, delta);
        QVERIFY2(result.succeeded(), qPrintable(result.error));
        QCOMPARE(result.bytes, head + block + gap + moved + tail);

        const auto emptyFailure = [](const pt::BoardWriteResult& value) {
            return !value.succeeded() && value.bytes.isEmpty() && value.sha256.isEmpty() && value.filePath.isEmpty();
        };
        const auto rejected = [&](const pt::BoardDocument& input, qsizetype physicalLine, QPoint offset) {
            return emptyFailure(Writer::prepareComponentTranslation(input, physicalLine, offset));
        };
        QVERIFY(rejected(original, line, {}));
        QVERIFY(rejected(original, line + 7, delta));
        // 原点恰好触及下界，但隐藏编号标签已越界。
        QVERIFY(rejected(original, line, {0, -1000000}));
        auto forged = original;
        forged.workingRevision = 1;
        QVERIFY(rejected(forged, line, delta));
        forged = original;
        forged.components[1].designatorLabel.position += QPointF(1, 0);
        QVERIFY(rejected(forged, line, delta));
        QVERIFY(emptyFailure(Writer::prepare(original, forged)));
        forged = original;
        forged.sourceBytes.replace('\x83', '\x84');
        QVERIFY(rejected(forged, line, delta));

        const auto networked = pt::LegacyPcbReader::parse(head + block + "NETDEF\nGND\n(\nU1-1\n)\n" + tail);
        QVERIFY2(networked.succeeded(), qPrintable(networked.error));
        QVERIFY(rejected(*networked.document, 5, delta));
        QCOMPARE(original.sourceBytes, raw);
    }

    void componentMoveTransactionPreservesOriginalLinesAndBytes() {
        const QByteArray head = "PCB FILE 4\r\n", tail = "ENDPCB\r\n\x1a \t\r\n";
        const QByteArray removed = "FT\r\n0 0 10 0 12 1 1\r\n";
        const QByteArray free = " FT \n+0010 -000 0020 +0003 12 6 1\r\n", movedFree = " FT \n8 3 18 6 12 6 1\r\n";
        const QByteArray first = " COMP \r\nU1\nDIP\n\n"
            "\t+0005  +0008\t10 17 01 7 \r\n-0020 -0004 10 0 1 7\n+000 -000 +02 01 2\r\n"
            "CT\n\t+000   0002\t0020 +0002 010 1\r\nCP\r\n-000 +0003 60 80 1 20 1 13\n1\r\n"
            "CV\n0001 -000 40 20\r\nCA\n-0002 +009 50 5 10 7\r\n"
            "CF\n+0012  +0020  -0008 0004 06\r\nCS\n0003 +001 60 17 10 7\nMark\nENDCOMP\r\n";
        const QByteArray movedFirst = " COMP \r\nU1\nDIP\n\n"
            "\t20  +0008\t10 17 01 7 \r\n-5 -0004 10 0 1 7\n15 -000 +02 01 2\r\n"
            "CT\n\t15   0002\t35 +0002 010 1\r\nCP\r\n15 +0003 60 80 1 20 1 13\n1\r\n"
            "CV\n16 -000 40 20\r\nCA\n13 +009 50 5 10 7\r\n"
            "CF\n27  +0020  7 0004 06\r\nCS\n18 +001 60 17 10 7\nMark\nENDCOMP\r\n";
        const QByteArray second = "COMP\nU1\nDIP\nB\n20 25 10 0 1 7\n30 35 10 0 1 7\n40 45 1 1 2\n"
            "CT\n40 45 60 45 10 1\nENDCOMP\n";
        const QByteArray movedSecond = "COMP\nU1\nDIP\nB\n16 31 10 0 1 7\n26 41 10 0 1 7\n36 51 1 1 2\n"
            "CT\n36 51 56 51 10 1\nENDCOMP\n";
        const auto raw = head + removed + free + first + second + tail;
        const auto expected = head + movedFree + movedFirst + movedSecond + tail;
        const auto source = pt::LegacyPcbReader::parse(raw);
        QVERIFY2(source.succeeded(), qPrintable(source.error));
        const auto& original = *source.document;
        constexpr qsizetype firstLine = 6, secondLine = 28;
        QCOMPARE(original.components.size(), 2);
        QCOMPARE(original.components[0].sourceLine, firstLine);
        QCOMPARE(original.components[1].sourceLine, secondLine);
        QCOMPARE(original.components[0].designator, original.components[1].designator);

        using Writer = pt::LegacyPcbWriter;
        pt::BoardEditSession session;
        session.reset(source.document);
        const auto initial = session.revision();
        const pt::PrimitiveId front{pt::PrimitiveKind::Track, 0};
        QVERIFY(!session.moveComponent(1, initial, {1, 0}));
        QVERIFY(session.moveComponent(firstLine, initial, {10, 7}));
        QVERIFY(session.deleteTrack(front, session.revision()));
        QVERIFY(session.moveComponent(secondLine, session.revision(), {-4, 6}));
        QVERIFY(session.moveTrack(front, session.revision(), {-2, 3}));
        const auto beforeLast = session.revision();
        // 第一块第二次移动后，纵轴净归零，保留冻结输入的坐标拼写。
        QVERIFY(session.moveComponent(firstLine, beforeLast, {5, -7}));
        const auto finalRevision = session.revision();
        QCOMPARE(finalRevision, initial + 5);
        const auto current = session.document();
        const auto output = Writer::prepareComponentEdits(session, finalRevision);
        QVERIFY2(output.succeeded(), qPrintable(output.error));
        QCOMPARE(output.bytes, expected);
        QVERIFY(output.filePath.isEmpty());

        const auto reopened = pt::LegacyPcbReader::parse(output.bytes);
        QVERIFY2(reopened.succeeded(), qPrintable(reopened.error));
        const auto& board = *reopened.document;
        QCOMPARE(board.components.size(), 2);
        for (qsizetype i = 0; i < 2; ++i) {
            const auto& working = current->components[i];
            QCOMPARE(working.sourceLine, original.components[i].sourceLine);
            QCOMPARE(board.components[i].sourceLine, working.sourceLine - 2);
            QCOMPARE(board.components[i].origin, working.origin);
            QCOMPARE(board.components[i].commentLabel.position, working.commentLabel.position);
            QCOMPARE(board.components[i].designatorLabel.position, working.designatorLabel.position);
        }
        QCOMPARE(current->tracks.size(), 3);
        QCOMPARE(board.tracks.size(), 3);
        for (qsizetype i = 0; i < 3; ++i) {
            const auto& working = current->tracks[i];
            QCOMPARE(working.identity, original.tracks[i + 1].identity);
            QCOMPARE(working.source.line, original.tracks[i + 1].source.line);
            QCOMPARE(board.tracks[i].source.line, working.source.line - 2);
            QCOMPARE(board.tracks[i].identity, pt::TrackIdentity::loaded(working.source.line - 2));
            QCOMPARE(board.tracks[i].source.component, working.source.component);
            QCOMPARE(board.tracks[i].start, working.start);
            QCOMPARE(board.tracks[i].end, working.end);
        }
        QCOMPARE(current->pads[0].center, board.pads[0].center);
        QCOMPARE(current->vias[0].center, board.vias[0].center);
        QCOMPARE(current->arcs[0].center, board.arcs[0].center);
        QCOMPARE(current->fills[0].rectangle, board.fills[0].rectangle);
        QCOMPARE(current->texts[0].position, board.texts[0].position);
        QCOMPARE(current->texts[1].position, board.texts[1].position);

        QVERIFY(!Writer::prepare(original, *current, session.trackEdits()).succeeded());
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = dir.filePath(QStringLiteral("元件事务禁止另存.pcb"));
        QVERIFY(!Writer::saveAs(path, original, *current, session.trackEdits()).succeeded());
        QVERIFY(!QFile::exists(path));

        QVERIFY(session.undo());
        QCOMPARE(session.document()->components[0].origin, QPointF(10, 7));
        QCOMPARE(session.document()->components[1].origin, QPointF(36, 51));
        for (int i = 0; i < 4; ++i) QVERIFY(session.undo());
        QVERIFY(!session.canUndo());
        QVERIFY(!session.dirty());
        QCOMPARE(Writer::prepare(original, *session.document()).bytes, raw);
        for (int i = 0; i < 5; ++i) QVERIFY(session.redo());
        QVERIFY(!session.canRedo());
        QCOMPARE(Writer::prepareComponentEdits(session, session.revision()).bytes, expected);
        const auto redone = session.document();
        const auto redoneRevision = session.revision();
        QVERIFY(!Writer::prepareComponentEdits(session, finalRevision).succeeded());
        QVERIFY(!session.moveComponent(secondLine, finalRevision, {1, 0}));
        QCOMPARE(session.revision(), redoneRevision);
        QCOMPARE(session.document(), redone);

        QVERIFY(session.moveComponent(firstLine, session.revision(), {-15, 0}));
        QVERIFY(session.moveComponent(secondLine, session.revision(), {4, -6}));
        const auto zero = Writer::prepareComponentEdits(session, session.revision());
        QVERIFY2(zero.succeeded(), qPrintable(zero.error));
        QCOMPARE(zero.bytes, head + movedFree + first + second + tail);
        QCOMPARE(original.sourceBytes, raw);
    }

    void layoutReviewChecksUnmovedPadsAgainstOpeningTracks() {
        const QByteArray raw = "PCB FILE 4\nFT\n-100 0 100 0 10 1\n"
            "COMP\nU1\nDIP\nA\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2\nCP\n0 0 40 20 2 0 1 1\n1\nENDCOMP\n"
            "COMP\nU2\nDIP\nB\n500 0 10 0 1 7\n500 0 10 0 1 7\n500 0 2 2 2\nCP\n500 0 40 20 2 0 1 1\n1\nENDCOMP\nENDPCB\n";
        const auto pcb = pt::LegacyPcbReader::parse(raw);
        const auto net = pt::LegacyNetlistReader::parse("(\nA\nU1-1\nU2-1\n)\n");
        QVERIFY(pcb.succeeded() && net.succeeded());
        pt::BoardEditSession session;
        session.reset(pcb.document);
        const auto proposal = [&] {
            pt::ComponentMovePreflight::Preview start(session.original(), session.document(), net.netlist, 15);
            return start.compare({10, 0}, 0).next;
        };
        const auto blocked = proposal();
        QVERIFY(blocked);
        const auto rejected = blocked->verifyLayout();
        QVERIFY(!rejected.passed() && rejected.error.startsWith(QStringLiteral("原位：")));
        QVERIFY(rejected.error.contains(QStringLiteral("U1 第 11 行焊盘与第 2 行自由走线")));
        QCOMPARE(rejected.impact.declaredPads, 2);
        QCOMPARE(rejected.impact.gainedSameNet, 0);
        QVERIFY(rejected.sha256.isEmpty() && !rejected.byteSize);
        QVERIFY(session.moveTrack({pt::PrimitiveKind::Track, 0}, session.revision(), {0, 16}));
        const auto clear = proposal();
        QVERIFY(clear);
        const auto report = clear->verifyLayout();
        QVERIFY2(report.passed(), qPrintable(report.error));
        auto expected = raw;
        expected.replace("-100 0 100 0", "-100 16 100 16").replace("500 0", "510 0");
        QCOMPARE(report.sha256, QString::fromLatin1(QCryptographicHash::hash(expected, QCryptographicHash::Sha256).toHex()));
        QVERIFY(!blocked->verifyLayout().passed());
    }

    void checkedSequenceUsesFrozenFieldsAcrossBothInstances() {
        const QByteArray head = "PCB FILE 4\r\n", ft = "FT\n900 500 950 500 12 1\n", tail = "ENDPCB\r\n\x1a";
        const QByteArray a = "COMP\nU1\nDIP\nA\n+0010 0 10 0 1 7\n0 -5 10 0 1 7\n0 0 2 2 2\n"
                             "CP\n+0020 0 +040 020 2 0 1 1\n1\nENDCOMP\n";
        const QByteArray b = "COMP\nU2\nDIP\nB\n500 0 10 0 1 7\n500 0 10 0 1 7\n500 0 2 2 2\n"
                             "CP\n500 0 40 40 2 0 1 1\n1\nENDCOMP\n";
        const QByteArray a1 = "COMP\nU1\nDIP\nA\n+0010 40 10 1 1 7\n15 30 10 1 1 7\n10 30 2 2 2\n"
                              "CP\n10 50 20 40 2 0 1 1\n1\nENDCOMP\n";
        const QByteArray a2 = "COMP\nU1\nDIP\nA\n-10 30 10 2 1 7\n0 35 10 2 1 7\n0 30 2 2 2\n"
                              "CP\n-20 30 +040 020 2 0 1 1\n1\nENDCOMP\n";
        auto b3 = b;
        b3.replace("10 0 1 7", "10 3 1 7");
        const auto pcb = pt::LegacyPcbReader::parse(head + ft + a + b + tail);
        const auto net = pt::LegacyNetlistReader::parse("(\nA\nU1-1\nU2-1\n)\n");
        QVERIFY(pcb.succeeded() && net.succeeded());
        pt::BoardEditSession session;
        session.reset(pcb.document);
        QVERIFY(session.deleteTrack({pt::PrimitiveKind::Track, 0}, session.revision()));
        auto preview = std::make_shared<const pt::ComponentMovePreflight::Preview>(
            session.original(), session.document(), net.netlist, 4);
        const auto step = [&](int index, QPoint delta, int turns, const QByteArray& expected) {
            const auto line = pcb.document->components.at(index).sourceLine;
            const auto selected = preview->selectComponent(line);
            QVERIFY(selected);
            preview = selected->compare(delta, turns).next;
            QVERIFY(preview);
            const auto report = preview->verifyLayout();
            if (expected == a + b) {
                QVERIFY(!report.passed() && !report.error.isEmpty());
                QVERIFY(report.sha256.isEmpty() && report.byteSize == 0);
            } else {
                QVERIFY2(report.passed(), qPrintable(report.error));
                const auto raw = head + expected + tail;
                QCOMPARE(report.byteSize, raw.size());
                QCOMPARE(report.sha256, QString::fromLatin1(QCryptographicHash::hash(raw, QCryptographicHash::Sha256).toHex()));
            }
            const auto plan = pt::ComponentMovePreflight::check(session, net.netlist, line, delta, turns);
            QVERIFY2(plan.ready(), qPrintable(plan.error()));
            QVERIFY(plan.apply(session, net.netlist));
            const auto out = pt::LegacyPcbWriter::prepareComponentEdits(session, session.revision());
            QVERIFY2(out.succeeded(), qPrintable(out.error));
            QCOMPARE(out.bytes, head + expected + tail);
        };
        step(0, {10, 30}, 1, a1 + b);
        step(1, {}, 3, a1 + b3);
        step(0, {-10, 0}, 1, a2 + b3);
        step(0, {0, -30}, 2, a + b3);
        QVERIFY(!pt::LegacyPcbWriter::prepare(*session.original(), *session.document()).succeeded());
        step(1, {}, 1, a + b);
        QVERIFY(session.dirty());
        QVERIFY(session.undo());
        QCOMPARE(pt::LegacyPcbWriter::prepareComponentEdits(session, session.revision()).bytes, head + a + b3 + tail);
        QVERIFY(session.redo());
        step(0, {10, 30}, 1, a1 + b);
    }

    void componentRotationPreservesBytesThroughMixedHistory() {
        const QByteArray head = "PCB FILE 4\r\n", removed = "FT\n0 0 10 0 12 1 1\r\n";
        const QByteArray gap = "\t\r\n", tail = "ENDPCB\r\n\x1a \t\r\n";
        const QByteArray block = " COMP \r\nU7\nASYM\r\n\n"
            "\t+0014  -0022\t010 03 +01 07 \r\n+0006 -0013 010 +016 01 07\n+0010 -0020 +02 01 +077\r\n"
            "CT\n\t+0010   -0020\t0022 -0027 010 01 -0042\r\n"
            "CP\r\n+0015 -0024 +060 0080 02 +020 01 013\nENDPCB\r\n"
            "CV\n0013 -0010 +040 020\r\nCA\n+0004 -0031 050 +009 010 07\r\n"
            "CF\n+0018  -0011\t+0002 -0028 06\r\n"
            "CS\n+0014 -0021 060 02 010 07\n\x82\r\nCS\r\n0008 -0023 060 17 010 07\r\nCT\nENDCOMP\r\n";
        // 旧原点 (10, -20)，位移 (3, -4)，逆时针一转后两角仍按源记录次序写出。
        const QByteArray rotated = " COMP \r\nU7\nASYM\r\n\n"
            "\t15  -20\t010 0 +01 07 \r\n+0006 -28 010 19 01 07\n13 -24 +02 01 +077\r\n"
            "CT\n\t13   -24\t20 -12 010 01 -0042\r\n"
            "CP\r\n17 -19 80 60 02 +020 01 013\nENDPCB\r\n"
            "CV\n3 -21 +040 020\r\nCA\n24 -30 050 3 010 07\r\n"
            "CF\n4  -16\t21 -32 06\r\n"
            "CS\n+0014 -20 060 3 010 07\n\x82\r\nCS\r\n16 -26 060 16 010 07\r\nCT\nENDCOMP\r\n";
        const auto raw = head + removed + block + gap + block + tail;
        const auto withoutTrack = head + block + gap + block + tail;
        const auto expected = head + block + gap + rotated + tail;
        const auto input = pt::LegacyPcbReader::parse(raw);
        QVERIFY2(input.succeeded(), qPrintable(input.error));
        const auto& original = *input.document;
        QCOMPARE(original.components.size(), 2);
        const auto& target = original.components[1];
        QCOMPARE(target.designator, original.components[0].designator);
        QVERIFY(!target.designatorLabel.visible && target.commentLabel.visible && target.comment.isEmpty());
        const auto line = target.sourceLine;

        using Writer = pt::LegacyPcbWriter;
        pt::BoardEditSession session;
        session.reset(input.document);
        const auto check = [&](const QByteArray& bytes) {
            const auto output = Writer::prepareComponentEdits(session, session.revision());
            QVERIFY2(output.succeeded(), qPrintable(output.error));
            QCOMPARE(output.bytes, bytes);
        };
        QVERIFY(session.deleteTrack({pt::PrimitiveKind::Track, 0}, session.revision()));
        QString error;
        QVERIFY2(session.rotateComponent(line, session.revision(), {3, -4}, 1, &error), qPrintable(error));
        QCOMPARE(session.document()->components[1].sourceLine, line);
        QCOMPARE(session.document()->components[1].origin, QPointF(13, -24));
        check(expected);
        QVERIFY(!Writer::prepare(original, *session.document(), session.trackEdits()).succeeded());

        QVERIFY(session.undo());
        check(withoutTrack);
        QVERIFY(session.undo());
        check(raw);
        QVERIFY(session.redo());
        QVERIFY(session.redo());
        check(expected);

        // 移回原点，再原地转三次；四转后连原数字拼写也必须复原，只留下删线。
        QVERIFY(session.moveComponent(line, session.revision(), {-3, 4}));
        for (int i = 0; i < 3; ++i)
            QVERIFY(session.rotateComponent(line, session.revision(), {}, 1));
        check(withoutTrack);
        QCOMPARE(original.sourceBytes, raw);
    }

    void componentRotationKeepsInvisibleDirectionsAndRefusesOrdinarySave() {
        const QByteArray header = "PCB FILE 4\nCOMP\nJ1\nDIP\n\n";
        const QByteArray body = "0 0 2 1 2\nCP\n0 0 40 40 2 0 1 1\n1\nENDCOMP\nENDPCB\n";
        const auto raw = header + "0 0 10 +016 1 7\n0 0 10 03 1 7\n" + body;
        const auto input = pt::LegacyPcbReader::parse(raw);
        QVERIFY(input.succeeded() && input.document->texts.isEmpty());
        pt::BoardEditSession session;
        session.reset(input.document);
        const auto revision = session.revision();
        QVERIFY(session.rotateComponent(2, revision, {}, 1));
        const auto& current = *session.document();
        QVERIFY(current.texts.isEmpty());
        const auto& c = current.components.first();
        QVERIFY(c.commentLabel.visible && c.commentLabel.mirrored && !c.designatorLabel.visible);
        QCOMPARE(c.commentLabel.direction, 3);
        QCOMPARE(c.designatorLabel.direction, 0);
        using Writer = pt::LegacyPcbWriter;
        QVERIFY(!Writer::prepareComponentEdits(session, revision).succeeded());
        QCOMPARE(Writer::prepareComponentEdits(session, session.revision()).bytes,
                 header + "0 0 10 19 1 7\n0 0 10 0 1 7\n" + body);
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto path = directory.filePath(QStringLiteral("不可写.pcb"));
        QVERIFY(!Writer::saveAs(path, *input.document, current, session.trackEdits()).succeeded());
        QVERIFY(!QFile::exists(path));
        QVERIFY(session.rotateComponent(2, session.revision(), {}, 3));
        QCOMPARE(Writer::prepareComponentEdits(session, session.revision()).bytes, raw);
        QVERIFY(session.dirty());
        auto forged = *input.document;
        forged.components[0].commentLabel.mirrored = false;
        QVERIFY(!Writer::prepare(forged, forged).succeeded());
        QVERIFY(!Writer::prepare(*input.document, forged).succeeded());
    }

    void componentRotationSeparatesNetTurnsByInstanceAndBranch() {
        const QByteArray head = "PCB FILE 4\n", end = "ENDPCB\n";
        const QByteArray line = "FT\n0 0 10 0 12 1\n";
        const QByteArray shifted = "FT\n5 1 15 1 12 1\n";
        const auto instance = [](int k) {
            const auto label = "0 0 10 " + QByteArray::number(k) + " 1 7\n";
            return "COMP\nU1\nDIP\n\n" + label + label + "0 0 2 2 2\nENDCOMP\n";
        };
        const auto input = pt::LegacyPcbReader::parse(head + instance(0) + line + instance(0) + end);
        QVERIFY(input.succeeded());
        pt::BoardEditSession session;
        session.reset(input.document);
        const auto check = [&](int a, int b, const QByteArray& ft) {
            const auto result = pt::LegacyPcbWriter::prepareComponentEdits(session, session.revision());
            QVERIFY2(result.succeeded(), qPrintable(result.error));
            QCOMPARE(result.bytes, head + instance(a) + ft + instance(b) + end);
        };
        const auto second = input.document->components[1].sourceLine;
        QVERIFY(session.rotateComponent(second, session.revision(), {}, 3));
        QVERIFY(session.moveTrack({pt::PrimitiveKind::Track, 0}, session.revision(), {5, 1}));
        QVERIFY(session.rotateComponent(2, session.revision(), {}, 2));
        check(2, 3, shifted);
        QVERIFY(session.rotateComponent(second, session.revision(), {}, 1));
        check(2, 0, shifted);
        QVERIFY(session.undo());
        check(2, 3, shifted);
        QVERIFY(session.undo());
        check(0, 3, shifted);
        QVERIFY(session.rotateComponent(2, session.revision(), {}, 1));
        QVERIFY(!session.canRedo());
        check(1, 3, shifted);
        session.reset(input.document);
        check(0, 0, line);
    }

    void componentRotationMatchesIndependentMasksAndCodes() {
        const auto fixture = [](int mask, int direction, int k) {
            const int codes[] = {0,1,2,3,16,17,18,19};
            const int normal[] = {0,1,2,3}, mirror[] = {0,3,2,1};
            const int expected = codes[(direction / 4) * 4 + (direction % 4 + (direction < 4 ? normal[k] : mirror[k])) % 4];
            for (int i = 0; i < k; ++i) mask = (mask * 2) % 16 + mask / 8;
            const auto code = QByteArray::number(expected);
            const QByteArray label = "100 200 10 " + code + " 1 7\n";
            return "PCB FILE 4\nCOMP\nU1\nDIP\nText\n" + label + label + "100 200 1 2 77\n"
                + "CA\n100 200 35 " + QByteArray::number(mask) + " 4 7\nCS\n" + label + "ENDPCB\nENDCOMP\nENDPCB\n";
        };
        int checks = 0;
        for (int mask = 1; mask <= 15; ++mask) for (int code = 0; code < 8; ++code) {
            const auto input = pt::LegacyPcbReader::parse(fixture(mask, code, 0));
            QVERIFY2(input.succeeded(), qPrintable(input.error));
            pt::BoardEditSession session;
            session.reset(input.document);
            for (int turn = 1; turn <= 4; ++turn) {
                QVERIFY(session.rotateComponent(2, session.revision(), {}, 1));
                const auto result = pt::LegacyPcbWriter::prepareComponentEdits(session, session.revision());
                QVERIFY2(result.succeeded(), qPrintable(result.error));
                QCOMPARE(result.bytes, fixture(mask, code, turn % 4));
                QVERIFY(result.filePath.isEmpty());
                ++checks;
            }
        }
        QCOMPARE(checks, 480);
    }

    void componentMoveRejectsUntrustedOriginalAndStaleOutput() {
        using Writer = pt::LegacyPcbWriter;
        const auto input = pt::LegacyPcbReader::parse("PCB FILE 4\nCOMP\nU1\nDIP\nA\n"
            "0 0 10 0 1 7\n1 0 10 0 1 7\n0 0 1 2 2\nCV\n0 0 40 20\nENDCOMP\nENDPCB\n");
        QVERIFY(input.succeeded());
        pt::BoardEditSession session;
        QVERIFY(!Writer::prepareComponentEdits(session, session.revision()).succeeded());
        const auto reject = [&](auto alter) {
            auto doc = std::make_shared<pt::BoardDocument>(*input.document);
            alter(*doc);
            session.reset(doc);
            const auto before = session.document();
            QVERIFY(!session.moveComponent(doc->components[0].sourceLine, session.revision(), {1, 0}));
            QCOMPARE(session.document(), before);
            QVERIFY(!session.canUndo() && !session.dirty());
            const auto output = Writer::prepareComponentEdits(session, session.revision());
            QVERIFY(!output.succeeded() && output.bytes.isEmpty() && output.sha256.isEmpty());
        };
        reject([](auto& doc) { doc.components[0].sourceLine = 3; });
        reject([](auto& doc) { doc.components[0].commentLabel.position.rx() += 0.5; });
        reject([](auto& doc) { doc.vias[0].source.component = -1; });
        reject([](auto& doc) { doc.sourceContext = QStringLiteral("LIB"); });
        reject([](auto& doc) { doc.workingRevision = 9; });
        reject([](auto& doc) { doc.sourceBytes.replace("DIP", "SIP"); });
        session.reset(input.document);
        QVERIFY(session.moveComponent(2, session.revision(), {1, 0}));
        const auto old = session.revision();
        const auto held = session.document();
        QVERIFY(!Writer::prepareWithCreated(*input.document, *held, {}, session.trackEdits()).succeeded());
        session.reset(input.document);
        QVERIFY(!Writer::prepareComponentEdits(session, old).succeeded());
        QCOMPARE(held->components[0].origin, QPointF(1, 0));
        QCOMPARE(Writer::prepareComponentEdits(session, session.revision()).bytes, input.document->sourceBytes);
    }

    void componentHistoryMatchesAllInterleavings() {
        const QByteArray header = "PCB FILE 4\n", end = "ENDPCB\n";
        const QByteArray free = "FT\n0 0 10 0 12 1\n";
        const QByteArray block = "COMP\nU1\nDIP\nA\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 1 2 2\nCT\n0 0 10 0 12 1\nENDCOMP\n";
        const QByteArray left = "COMP\nU1\nDIP\nA\n-4 0 10 0 1 7\n-4 0 10 0 1 7\n-4 0 1 2 2\nCT\n-4 0 6 0 12 1\nENDCOMP\n";
        const QByteArray up = "COMP\nU1\nDIP\nA\n0 7 10 0 1 7\n0 7 10 0 1 7\n0 7 1 2 2\nCT\n0 7 10 7 12 1\nENDCOMP\n";
        const auto source = pt::LegacyPcbReader::parse(header + free + block + free + block + end);
        QVERIFY(source.succeeded());
        std::array<int, 4> order{0, 1, 2, 3};
        do {
            pt::BoardEditSession session;
            session.reset(source.document);
            std::array<bool, 4> done{};
            auto check = [&] {
                const auto expected = header + (done[0] ? QByteArray() : free) + (done[1] ? left : block)
                    + (done[2] ? QByteArray() : free) + (done[3] ? up : block) + end;
                const auto output = pt::LegacyPcbWriter::prepareComponentEdits(session, session.revision());
                QVERIFY2(output.succeeded(), qPrintable(output.error));
                QCOMPARE(output.bytes, expected);
            };
            for (int step : order) {
                if (step == 1 || step == 3) {
                    QVERIFY(session.moveComponent(step == 1 ? 4 : 16, session.revision(),
                                                  step == 1 ? QPointF(-4, 0) : QPointF(0, 7)));
                } else {
                    const qsizetype index = step == 0 ? 0 : (done[0] ? 1 : 2);
                    QVERIFY(session.deleteTrack({pt::PrimitiveKind::Track, index}, session.revision()));
                }
                done[step] = true;
                check();
            }
            for (auto it = order.rbegin(); it != order.rend(); ++it) {
                QVERIFY(session.undo());
                done[*it] = false;
                check();
            }
            for (int step : order) {
                QVERIFY(session.redo());
                done[step] = true;
                check();
            }
        } while (std::next_permutation(order.begin(), order.end()));
    }

    void componentTranslationMatchesIndependentFields() {
        const auto fixtureBytes = [](int flags, QPoint offset) {
            const auto x = [&](int n) { return QByteArray::number(n + offset.x()); };
            const auto y = [&](int n) { return QByteArray::number(n + offset.y()); };
            const auto point = [&](int a, int b) { return x(a) + '\t' + y(b); };
            const QByteArray designator = flags & 1 ? "" : "ENDCOMP";
            const QByteArray comment = flags & 2 ? "" : "COMP";
            return "PCB FILE 4\nCOMP\n" + designator + "\nDIP\n" + comment + '\n'
                + point(4, -10) + " 12 17 1 7\n" + point(9, 12) + " 12 2 1 6\n"
                + point(1, 0) + (flags & 4 ? " 1" : " 2") + (flags & 8 ? " 1" : " 2") + " 77\n"
                + " CT \n" + point(1, 0) + "  " + point(-3, 6) + " +12 1 -0042\n"
                + "CF\n" + point(12, 32) + "  " + point(-4, 3) + " 6\n"
                + "CP\n" + point(7, 3) + " 20 30 2 10 255 13\nENDPCB\n"
                + "CV\n" + point(-1, 2) + " 30 10\nCA\n" + point(4, 2) + " 40 3 8 7\n"
                + "CS\n" + point(1, 8) + " 15 16 2 7\n\x82\nENDCOMP\nFT\n1 0 2 3 12 1\nENDPCB";
        };
        for (int flags = 0; flags < 16; ++flags) {
            const auto source = pt::LegacyPcbReader::parse(fixtureBytes(flags, {}));
            QVERIFY2(source.succeeded(), qPrintable(source.error));
            for (int x : {-120, 0, 93}) for (int y : {-80, 0, 5}) {
                const QPoint delta(x, y);
                if (delta.isNull()) continue;
                const auto result = pt::LegacyPcbWriter::prepareComponentTranslation(*source.document, 2, delta);
                QVERIFY2(result.succeeded(), qPrintable(result.error));
                QCOMPARE(result.bytes, fixtureBytes(flags, delta));
                QCOMPARE(result.sha256, QString::fromLatin1(QCryptographicHash::hash(result.bytes, QCryptographicHash::Sha256).toHex()));
                QVERIFY(result.filePath.isEmpty());
            }
        }
    }

    void componentTranslationRejectsLateOverflowAndExpandedLine() {
        const QByteArray head = "PCB FILE 4\nCOMP\nR1\nR\n\n0 0 20 0 1 7\n0 0 20 0 1 7\n0 0 1 1 2\n";
        const QByteArray tail = "\nENDCOMP\nENDPCB\n";
        const QByteArray line = "0 0 9 1 6";
        for (const auto& member : {QByteArray("CT\n0 0 0 1000000 10 1"), QByteArray("CF\n0 0 1000000 1 6"),
                                   QByteArray("CF\n") + line.leftJustified(65536, ' ')}) {
            const auto source = pt::LegacyPcbReader::parse(head + member + tail);
            QVERIFY2(source.succeeded(), qPrintable(source.error));
            const auto result = pt::LegacyPcbWriter::prepareComponentTranslation(*source.document, 2, {1, 1});
            QVERIFY(!result.succeeded() && !result.error.isEmpty());
            QVERIFY(result.bytes.isEmpty() && result.sha256.isEmpty() && result.filePath.isEmpty());
        }
    }

    void rejectsUnsupportedOrForgedEdits_data() {
        QTest::addColumn<QString>("mode");
        for (const auto* mode : {"shape", "width", "layer", "extra", "component-move", "component-delete", "source", "reorder", "duplicate", "new-track",
             "pad", "via", "arc", "fill", "text", "component", "netdef", "fraction", "nan", "limit", "bytes", "hash", "path", "counts", "library"})
            QTest::newRow(mode) << QString::fromLatin1(mode);
    }
    void rejectsUnsupportedOrForgedEdits() {
        QFETCH(QString, mode);
        const auto original = pt::LegacyPcbReader::parse(fixture()).document; QVERIFY(original);
        auto current = *original;
        if (mode=="shape") current.tracks[0].end += QPointF(1,0);
        if (mode=="width") ++current.tracks[0].width;
        if (mode=="layer") current.tracks[0].layer=6;
        if (mode=="extra") current.tracks[0].extra=11;
        if (mode=="component-move") { current.tracks[2].start+=QPointF(1,0); current.tracks[2].end+=QPointF(1,0); }
        if (mode=="component-delete") current.tracks.removeAt(2);
        if (mode=="source") ++current.tracks[0].source.byteOffset;
        if (mode=="reorder") current.tracks.swapItemsAt(0,1);
        if (mode=="duplicate") current.tracks.insert(0,current.tracks[0]);
        if (mode=="new-track") { auto track=current.tracks[0]; track.source.line=9999; current.tracks.append(track); }
        if (mode=="pad") ++current.pads[0].width;
        if (mode=="via") ++current.vias[0].diameter;
        if (mode=="arc") ++current.arcs[0].quadrants;
        if (mode=="fill") current.fills[0].rectangle.translate(1,0);
        if (mode=="text") current.texts[0].value=QStringLiteral("Changed");
        if (mode=="component") current.components[0].placement=9;
        if (mode=="netdef") { auto net=std::make_shared<pt::Netlist>(*current.embeddedNetlist); net->nets[0].metadata="changed"; current.embeddedNetlist=net; }
        if (mode=="fraction" || mode=="nan" || mode=="limit") {
            const auto x=mode=="fraction" ? 0.5 : mode=="nan" ? std::numeric_limits<qreal>::quiet_NaN() : 1000001.;
            current.tracks[0].start+=QPointF(x,0); current.tracks[0].end+=QPointF(x,0);
        }
        if (mode=="bytes") current.sourceBytes+=" ";
        if (mode=="hash") current.sha256="forged";
        if (mode=="path") current.filePath="foreign.pcb";
        if (mode=="counts") ++current.recordCounts["FT"];
        if (mode=="library") current.sourceContext=QStringLiteral("LIB 预览");
        const auto result=pt::LegacyPcbWriter::prepare(*original,current);
        QVERIFY2(!result.succeeded(),qPrintable(mode)); QVERIFY(!result.error.isEmpty());
    }
    void rejectsSubIntegerGeometryChanges_data() {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<bool>("forgeOriginal");
        for (const auto* mode : {"track-start", "track-end", "component-track", "pad", "via", "arc",
                "fill-position", "fill-size", "text", "component-origin"}) {
            for (const bool forgeOriginal : {false, true})
                QTest::newRow(qPrintable(QString::fromLatin1(mode) + (forgeOriginal ? "-original" : "-current")))
                    << QString::fromLatin1(mode) << forgeOriginal;
        }
    }
    void rejectsSubIntegerGeometryChanges() {
        QFETCH(QString, mode); QFETCH(bool, forgeOriginal);
        const auto loaded = pt::LegacyPcbReader::parse(fixture()).document; QVERIFY(loaded);
        auto altered = *loaded;
        const auto shift = [](QPointF point) { point.setX(point.x() + 1e-13); return point; };
        if (mode == "track-start") altered.tracks[0].start = shift(altered.tracks[0].start);
        if (mode == "track-end") altered.tracks[0].end = shift(altered.tracks[0].end);
        if (mode == "component-track") altered.tracks[2].start = shift(altered.tracks[2].start);
        if (mode == "pad") altered.pads[0].center = shift(altered.pads[0].center);
        if (mode == "via") altered.vias[0].center = shift(altered.vias[0].center);
        if (mode == "arc") altered.arcs[0].center = shift(altered.arcs[0].center);
        if (mode == "fill-position") altered.fills[0].rectangle.translate(1e-13, 0);
        if (mode == "fill-size") altered.fills[0].rectangle.setWidth(altered.fills[0].rectangle.width() + 1e-13);
        if (mode == "text") altered.texts[0].position = shift(altered.texts[0].position);
        if (mode == "component-origin") altered.components[0].origin = shift(altered.components[0].origin);
        QTemporaryDir directory; QVERIFY(directory.isValid());
        const auto target = directory.filePath("fractional.pcb");
        // 冻结原模型和工作模型都必须精确核对，不能静默丢弃小数修改再发布。
        const auto result = pt::LegacyPcbWriter::saveAs(target, forgeOriginal ? altered : *loaded, altered);
        QVERIFY2(!result.succeeded(), qPrintable(mode)); QVERIFY(!result.error.isEmpty());
        QVERIFY(!QFile::exists(target)); QCOMPARE(loaded->sourceBytes, fixture());
    }
    void originalSnapshotMustMatchBytes() {
        const auto original=pt::LegacyPcbReader::parse(fixture()).document;
        auto forged=*original; forged.tracks[0].width=123;
        QVERIFY(!pt::LegacyPcbWriter::prepare(forged,forged).succeeded());
        forged=*original; forged.sourceBytes.clear();
        QVERIFY(!pt::LegacyPcbWriter::prepare(forged,forged).succeeded());
        forged=*original; auto net=std::make_shared<pt::Netlist>(*original->embeddedNetlist); net->nets[0].nodes[0].token="U1-2"; forged.embeddedNetlist=net;
        QVERIFY(!pt::LegacyPcbWriter::prepare(forged,forged).succeeded());
    }
    void newFilePublishesAndAllExistingFilesRemainUntouched() {
        QTemporaryDir directory; QVERIFY(directory.isValid());
        const auto input=directory.filePath(QStringLiteral("原件.pcb")); QVERIFY(write(input,fixture()));
        const auto original=pt::LegacyPcbReader::readFile(input).document; QVERIFY(original);
        pt::BoardEditSession session; session.reset(original);
        QVERIFY(session.deleteTrack({pt::PrimitiveKind::Track,0},session.revision()));
        const auto destination=directory.filePath(QStringLiteral("新工作副本.PCB"));
        const auto result=pt::LegacyPcbWriter::saveAs(destination,*original,*session.document());
        QVERIFY2(result.succeeded(),qPrintable(result.error)); QCOMPARE(read(destination),result.bytes);
        QCOMPARE(read(input),fixture());
        QVERIFY(pt::LegacyPcbReader::readFile(destination).succeeded());
        QVERIFY(!pt::LegacyPcbWriter::saveAs(destination,*original,*original).succeeded());
        QCOMPARE(read(destination),result.bytes);
        QVERIFY(!pt::LegacyPcbWriter::saveAs(input,*original,*session.document()).succeeded());
        QVERIFY(!pt::LegacyPcbWriter::saveAs(directory.path()+"/./原件.pcb",*original,*session.document()).succeeded());
        QCOMPARE(read(input),fixture());
        const auto unrelated=directory.filePath("existing.pcb"); QVERIFY(write(unrelated,"keep-me"));
        QVERIFY(!pt::LegacyPcbWriter::saveAs(unrelated,*original,*session.document()).succeeded()); QCOMPARE(read(unrelated),QByteArray("keep-me"));
        QVERIFY(!pt::LegacyPcbWriter::saveAs(directory.filePath("missing/output.pcb"),*original,*session.document()).succeeded());
        QVERIFY(!pt::LegacyPcbWriter::saveAs(directory.filePath("wrong.txt"),*original,*session.document()).succeeded());
        QVERIFY(!pt::LegacyPcbWriter::saveAs(directory.filePath("input.pcb:stream.pcb"),*original,*session.document()).succeeded());
        QVERIFY(!pt::LegacyPcbWriter::saveAs(directory.filePath("NUL.pcb"),*original,*session.document()).succeeded());
        QVERIFY(!pt::LegacyPcbWriter::saveAs(directory.filePath("COM1.pcb"),*original,*session.document()).succeeded());
        QCOMPARE(read(input),fixture());
        QVERIFY(!pt::LegacyPcbWriter::saveAs({},*original,*session.document()).succeeded());
        QVERIFY(QDir(directory.path()).entryList({".pt-renew-*"},QDir::Files|QDir::Hidden).isEmpty());
    }
    void concurrentSaveAsCannotReplaceWinner() {
        QTemporaryDir directory;QVERIFY(directory.isValid());
        QByteArray raw="PCB FILE 4\r\n";
        for(int i=0;i<12000;++i)raw+="FT\r\n"+QByteArray::number(i*20)+" 100 "+QByteArray::number(i*20+10)+" 500 10 1 42\r\n";
        raw+="ENDPCB\r\n";
        const auto input=directory.filePath("input.pcb");QVERIFY(write(input,raw));
        const auto original=pt::LegacyPcbReader::readFile(input).document;QVERIFY(original);
        auto current=*original;current.tracks[0].start.rx()+=1;current.tracks[0].end.rx()+=1;
        for(int round=0;round<4;++round){
            const auto destination=directory.filePath(QStringLiteral("competing-%1.pcb").arg(round));
            std::mutex mutex;std::condition_variable readyCondition,startCondition;int ready=0;bool start=false;
            std::array<pt::BoardWriteResult,2> results;
            std::array<std::thread,2> workers;
            for(int i=0;i<2;++i)workers[i]=std::thread([&,i]{
                {std::unique_lock<std::mutex> lock(mutex);++ready;readyCondition.notify_one();startCondition.wait(lock,[&]{return start;});}
                results[i]=pt::LegacyPcbWriter::saveAs(destination,*original,current);
            });
            {std::unique_lock<std::mutex> lock(mutex);readyCondition.wait(lock,[&]{return ready==2;});start=true;}
            startCondition.notify_all();for(auto& worker:workers)worker.join();
            const int successes=int(results[0].succeeded())+int(results[1].succeeded());
            QCOMPARE(successes,1);
            const int winner=results[0].succeeded()?0:1;
            QVERIFY(results[1-winner].error.contains(QStringLiteral("已存在"))
                || results[1-winner].error.contains(QStringLiteral("无法发布")));
            QCOMPARE(read(destination),results[winner].bytes);
            const auto reopened=pt::LegacyPcbReader::readFile(destination);QVERIFY(reopened.succeeded());
            QCOMPARE(reopened.document->tracks.first().start,current.tracks.first().start);
            QVERIFY(QDir(directory.path()).entryList({".pt-renew-*"},QDir::Files|QDir::Hidden).isEmpty());
            QCOMPARE(read(input),raw);
        }
    }
    void failedPublishRemovesTemporaryAndPreservesInputs() {
        QTemporaryDir directory; const auto input=directory.filePath("input.pcb"); QVERIFY(write(input,fixture()));
        const auto original=pt::LegacyPcbReader::readFile(input).document; QVERIFY(original);
        const auto impossible=directory.filePath(QString(300,QLatin1Char('x'))+QStringLiteral(".pcb"));
        const auto result=pt::LegacyPcbWriter::saveAs(impossible,*original,*original);
        QVERIFY(!result.succeeded()); QVERIFY2(result.error.contains(QStringLiteral("无法发布新文件")),qPrintable(result.error));
        QCOMPARE(read(input),fixture());
        QCOMPARE(QDir(directory.path()).entryList(QDir::Files|QDir::Hidden|QDir::NoDotAndDotDot),QStringList{"input.pcb"});
    }
    void removedOriginalStillCannotBeWrittenThroughSaveAs() {
        QTemporaryDir directory; const auto input=directory.filePath("input.pcb"); QVERIFY(write(input,fixture()));
        const auto original=pt::LegacyPcbReader::readFile(input).document;
        QVERIFY(QFile::remove(input));
        QVERIFY(!pt::LegacyPcbWriter::saveAs(input,*original,*original).succeeded()); QVERIFY(!QFile::exists(input));
        const auto result=pt::LegacyPcbWriter::saveAs(directory.filePath("new.pcb"),*original,*original);
        QVERIFY2(result.succeeded(),qPrintable(result.error)); QCOMPARE(result.bytes,fixture());
    }
    void savedCheckpointSurvivesUndoRedoAndInvalidatesOnBranch() {
        pt::BoardEditSession session; session.reset(pt::LegacyPcbReader::parse(fixture()).document);
        QVERIFY(session.moveTrack({pt::PrimitiveKind::Track,0},session.revision(),{1,0}));
        session.markSaved(); QVERIFY(!session.dirty());
        QVERIFY(session.undo()); QVERIFY(session.dirty());
        QVERIFY(session.redo()); QVERIFY(!session.dirty());
        QVERIFY(session.undo());
        QVERIFY(session.moveTrack({pt::PrimitiveKind::Track,0},session.revision(),{2,0}));
        QVERIFY(session.dirty()); QVERIFY(!session.canRedo());
        QVERIFY(session.undo()); QVERIFY(session.dirty());
        session.markSaved(); QVERIFY(!session.dirty());
    }
    void literalPathsKeepBothSizesAndDigests_data() {
        QTest::addColumn<bool>("source");
        QTest::newRow("input") << true;
        QTest::newRow("output") << false;
    }
    void literalPathsKeepBothSizesAndDigests() {
        QFETCH(bool,source);
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto input=dir.filePath(source?"in%1%2.pcb":"in.pcb");
        const auto output=dir.filePath(source?"out.pcb":"out%1%2.pcb");
        QVERIFY(write(input,fixture()));
        pt::MainWindow window; QVERIFY(window.inspectFile(input));
        auto* canvas=window.findChild<pt::BoardCanvas*>(QStringLiteral("boardCanvas"));
        QVERIFY(canvas && canvas->focusPrimitive({pt::PrimitiveKind::Track,0}));
        QVERIFY(window.deleteSelectedTrack()); QVERIFY(window.saveAsFile(output));
        const auto bytes=read(output); QVERIFY(!bytes.isEmpty() && bytes.size()<fixture().size());
        const auto digest=[](const QByteArray& raw) { return QString::fromLatin1(QCryptographicHash::hash(raw,QCryptographicHash::Sha256).toHex()); };
        const auto* info=window.findChild<QPlainTextEdit*>(QStringLiteral("fileInfoText")); QVERIFY(info);
        const auto text=info->toPlainText();
        QVERIFY(text.contains(QStringLiteral("文件：")+input+QLatin1Char('\n')));
        QVERIFY(text.contains(QStringLiteral("原输入大小：%1 字节\n原输入 SHA-256：\n%2").arg(fixture().size()).arg(digest(fixture()))));
        QVERIFY(text.contains(QStringLiteral("最近另存为：")+output+QLatin1Char('\n')));
        QVERIFY(text.contains(QStringLiteral("已写出大小：%1 字节\n已写出 SHA-256：\n%2").arg(bytes.size()).arg(digest(bytes))));
        QCOMPARE(read(input),fixture());
    }
    void windowSaveKeepsHistoryAndFailedSaveKeepsDirty() {
        QTemporaryDir directory; const auto input=directory.filePath("input.pcb"); QVERIFY(write(input,fixture()));
        pt::MainWindow window; QVERIFY(window.inspectFile(input)); auto* canvas=window.findChild<pt::BoardCanvas*>();
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0})); QVERIFY(window.moveSelectedTrack({50,-25}));
        const auto revision=window.editSession().revision(); QString error;
        QVERIFY(!window.saveAsFile(input,&error)); QVERIFY(!error.isEmpty()); QVERIFY(window.editSession().dirty());
        QCOMPARE(window.editSession().revision(),revision); QVERIFY(window.editSession().canUndo());
        const auto output=directory.filePath("edited.pcb"); QVERIFY2(window.saveAsFile(output,&error),qPrintable(error));
        QVERIFY(!window.editSession().dirty()); QCOMPARE(window.editSession().revision(),revision);
        action(window,"edit.undo")->trigger(); QVERIFY(window.editSession().dirty());
        action(window,"edit.redo")->trigger(); QVERIFY(!window.editSession().dirty());
        QCOMPARE(pt::LegacyPcbReader::readFile(output).document->tracks[0].start,QPointF(150,75));
        QCOMPARE(window.editSession().original()->filePath,input); QCOMPARE(read(input),fixture());
        QVERIFY(window.close());
    }
    void cancelledSaveDialogPreservesWorkingDocumentAndHistory() {
        QTemporaryDir directory; const auto input=directory.filePath("input.pcb"); QVERIFY(write(input,fixture()));
        pt::MainWindow window; QVERIFY(window.inspectFile(input));
        auto* canvas=window.findChild<pt::BoardCanvas*>(); QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0}));
        QVERIFY(window.moveSelectedTrack({1,0})); const auto current=window.editSession().document();
        bool cancelled=false;
        QTimer::singleShot(0,&window,[&] {
            auto* dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget()); QVERIFY(dialog);
            cancelled=true; dialog->reject();
        });
        action(window,"file.save_as")->trigger();
        QVERIFY(cancelled); QCOMPARE(window.editSession().document(),current);
        QVERIFY(window.editSession().dirty()); QVERIFY(window.editSession().canUndo());
        QCOMPARE(QDir(directory.path()).entryList(QDir::Files),QStringList{"input.pcb"});
        action(window,"edit.undo")->trigger(); QVERIFY(!window.editSession().dirty());
    }
    void documentChangedDuringSaveDialogDoesNotWriteStaleRevision() {
        QTemporaryDir directory; const auto input=directory.filePath("input.pcb"), output=directory.filePath("stale.pcb");
        QVERIFY(write(input,fixture())); pt::MainWindow window; QVERIFY(window.inspectFile(input));
        auto* canvas=window.findChild<pt::BoardCanvas*>(); QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0}));
        bool changed=false, warned=false;
        auto* timer=new QTimer(&window); timer->setInterval(10);
        connect(timer,&QTimer::timeout,&window,[&] {
            if (auto* dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) {
                if (changed) return;
                QVERIFY(window.moveSelectedTrack({1,0})); changed=true;
                dialog->selectFile(output);
                auto* buttons=dialog->findChild<QDialogButtonBox*>(); QVERIFY(buttons);
                QTest::mouseClick(buttons->button(QDialogButtonBox::Save),Qt::LeftButton);
            } else if (auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                warned=true; timer->stop(); box->accept();
            }
        });
        QTimer::singleShot(5000,&window,[&] {
            if (!warned) { timer->stop(); if (auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget())) dialog->reject(); }
        });
        timer->start(); action(window,"file.save_as")->trigger();
        QVERIFY(changed); QVERIFY(warned); QVERIFY(!QFile::exists(output));
        QVERIFY(window.editSession().dirty()); QVERIFY(window.editSession().canUndo());
        QCOMPARE(read(input),fixture()); action(window,"edit.undo")->trigger(); QVERIFY(!window.editSession().dirty());
    }
    void menuSaveAsReopensEditedGeometry() {
        QTemporaryDir directory; const auto input=directory.filePath("source.pcb"); QVERIFY(write(input,fixture()));
        const auto output=directory.filePath("edited.pcb");
        pt::MainWindow window; window.show(); QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.inspectFile(input)); auto* canvas=window.findChild<pt::BoardCanvas*>();
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0}));
        // 使用与用户相同的移动对话框，通过可见输入框提交坐标。
        QTimer::singleShot(0,&window,[&] {
            auto* dialog=window.findChild<QDialog*>("moveTrackDialog"); QVERIFY(dialog);
            auto* dx=dialog->findChild<QLineEdit*>("moveDeltaX"); auto* dy=dialog->findChild<QLineEdit*>("moveDeltaY");
            QVERIFY(dx); QVERIFY(dy); dx->setFocus(); dx->selectAll(); QTest::keyClicks(dx,"50");
            dy->setFocus(); dy->selectAll(); QTest::keyClicks(dy,"-25");
            auto* buttons=dialog->findChild<QDialogButtonBox*>(); QVERIFY(buttons);
            QTest::mouseClick(buttons->button(QDialogButtonBox::Ok),Qt::LeftButton);
        });
        action(window,"move.track")->trigger(); QVERIFY(window.editSession().dirty());
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0})); screenshot(window,"01-moved.png");
        bool accepted=false;
        auto* timer=new QTimer(&window); timer->setInterval(10);
        connect(timer,&QTimer::timeout,&window,[&] {
            auto* dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
            if (!dialog) return;
            timer->stop(); dialog->selectFile(output); screenshot(*dialog,"02-save-dialog.png");
            auto* buttons=dialog->findChild<QDialogButtonBox*>(); QVERIFY(buttons);
            auto* button=buttons->button(QDialogButtonBox::Save); QVERIFY(button); accepted=true;
            QTest::mouseClick(button,Qt::LeftButton);
        });
        QTimer::singleShot(5000,&window,[&] { if (!accepted) { if (auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget())) dialog->reject(); } });
        timer->start();
        // 文件菜单和快捷键共用同一保存命令；等待移动框关闭后的窗口激活事件。
        window.activateWindow(); QVERIFY(QTest::qWaitForWindowActive(&window));
        canvas->setFocus(); QTRY_VERIFY(canvas->hasFocus());
        QTest::keyClick(canvas,Qt::Key_S,Qt::ControlModifier|Qt::ShiftModifier);
        QVERIFY(accepted); QVERIFY(QFile::exists(output)); QVERIFY(!window.editSession().dirty());
        screenshot(window,"03-saved.png");
        pt::MainWindow reopened; QVERIFY(reopened.inspectFile(output)); reopened.show();
        QVERIFY(QTest::qWaitForWindowExposed(&reopened));
        auto* reopenedCanvas=reopened.findChild<pt::BoardCanvas*>(); QVERIFY(reopenedCanvas->focusPrimitive({pt::PrimitiveKind::Track,0}));
        QCOMPARE(reopened.editSession().document()->tracks[0].start,QPointF(150,75));
        QCOMPARE(reopened.editSession().document()->tracks[0].end,QPointF(450,475));
        QVERIFY(!reopened.editSession().dirty()); screenshot(reopened,"04-reopened.png");
        QCOMPARE(read(input),fixture());
        const auto evidence=qEnvironmentVariable("PT_TEST_SCREENSHOT_DIR");
        if (!evidence.isEmpty()) {
            QVERIFY(write(QDir(evidence).filePath("source-before.pcb"),fixture()));
            QVERIFY(write(QDir(evidence).filePath("saved-roundtrip.pcb"),read(output)));
            const QJsonObject record{{"input_unchanged",read(input)==fixture()},
                {"saved_clean",!window.editSession().dirty()}, {"reopened_clean",!reopened.editSession().dirty()},
                {"start_x",150}, {"start_y",75}, {"end_x",450}, {"end_y",475},
                {"input_sha256",QString::fromLatin1(QCryptographicHash::hash(read(input),QCryptographicHash::Sha256).toHex())},
                {"output_sha256",QString::fromLatin1(QCryptographicHash::hash(read(output),QCryptographicHash::Sha256).toHex())}};
            QVERIFY(write(QDir(evidence).filePath("roundtrip.json"),QJsonDocument(record).toJson()));
        }
        QVERIFY(window.close()); QVERIFY(reopened.close());
    }
};

int main(int argc, char** argv) {
    pt::test::FileDialogTestEnvironment environment;
    if (!environment.initialize(argc, argv)) return 2;
    WritingTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "WritingTests.moc"

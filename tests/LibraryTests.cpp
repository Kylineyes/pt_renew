#include "application/BoardEditSession.h"
#include "application/StudioBoard.h"
#include "application/StudioPlacement.h"
#include "application/NetlistMapping.h"
#include "io/StudioCatalog.h"
#include "io/LegacyLibraryReader.h"
#include "io/LegacyPcbReader.h"
#include "io/LegacyPcbWriter.h"
#include "ui/LibraryBrowser.h"
#include "ui/MainWindow.h"
#include "ui/BoardCanvas.h"
#include "geometry/BoardGeometry.h"
#include <QAction>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QStandardPaths>
#include <QProcess>
#include <QMenu>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest/QTest>

namespace {
// 合成测试文件仅按已分析布局生成，不包含原始库数据。
void putWord(QByteArray& bytes,qsizetype offset,int value) {
    const auto word=static_cast<quint16>(value);
    bytes[offset]=char(word&255); bytes[offset+1]=char(word>>8);
}
QByteArray record(int layer,int type) {
    QByteArray bytes(16,'\0'); bytes[0]=char(layer); bytes[1]=char(type); return bytes;
}
QByteArray stringRecord(int type,const QByteArray& text) {
    auto bytes=record(0,type); bytes[2]=char(text.size()); bytes.replace(3,text.size(),text); return bytes;
}
QByteArray track() {
    auto bytes=record(7,5); putWord(bytes,2,-100); putWord(bytes,6,100); putWord(bytes,10,12); return bytes;
}
QByteArray allPrimitives() {
    auto arc=record(7,1); putWord(arc,2,-20); putWord(arc,4,30); putWord(arc,6,50); arc[8]=5; arc[9]=10;
    auto fill=record(6,2); putWord(fill,2,-20); putWord(fill,4,-30); putWord(fill,6,10); putWord(fill,8,20);
    auto pad=record(13,3); putWord(pad,2,100); putWord(pad,4,200); putWord(pad,6,60); putWord(pad,8,80); putWord(pad,10,20); pad[12]=2; pad[13]=1;
    auto text=record(7,6); putWord(text,2,10); putWord(text,4,20); putWord(text,6,40); text[8]=4; text[9]=17;
    auto via=record(0,8); putWord(via,2,-50); putWord(via,4,-60); via[6]=30; via[7]=10; via[8]=1;
    return arc+fill+pad+stringRecord(4,"P1")+track()+text+stringRecord(7,"ABC")+via;
}
struct Entry { int slot; QByteArray name; int count; QByteArray body; };
QByteArray library(const QList<Entry>& entries) {
    QByteArray bytes(6416,'\0'); bytes.replace(0,16,QByteArray("\0\0\x0d" "PCB 4 LIBRARY",16));
    for (int slot=0;slot<200;++slot) { putWord(bytes,16+slot*32+18,65535); putWord(bytes,16+slot*32+20,65535); }
    for (const auto& entry : entries) {
        const int offset=16+entry.slot*32; bytes[offset+2]=char(entry.name.size()); bytes.replace(offset+3,entry.name.size(),entry.name);
        putWord(bytes,offset+18,entry.count); putWord(bytes,offset+20,int(bytes.size()/16)); bytes+=entry.body;
    }
    return bytes;
}
}

class LibraryTests final : public QObject {
    Q_OBJECT
private slots:
    void alignUnroutedBoard() {
        pt::StudioSession s;
        QVERIFY(s.addPart({250,550}));
        QVERIFY(s.addPart({1250,649}));
        QVERIFY(s.setPartLocked(1,true));
        const auto before = s.document().encode();
        auto plan = pt::alignPlacement(s,100,20);
        QVERIFY2(plan.preview,qPrintable(plan.error));
        QCOMPARE(plan.targets.first(),QPoint(250,550));
        QCOMPARE(plan.targets.last(),QPoint(1300,600));
        QCOMPARE(s.document().encode(),before);
        QVERIFY(!pt::alignPlacement(s,0,20).preview);
        QVERIFY(!pt::alignPlacement(s,1001,20).preview);
        QVERIFY(s.repositionParts(s.revision(),plan.targets,20));
        QVERIFY(!pt::alignPlacement(s,100,20).preview);
        QVERIFY(s.undo());
        QCOMPARE(s.document().encode(),before);
        QVERIFY(s.addPart({2630,1450}));
        QVERIFY(!pt::alignPlacement(s,1000,20).preview);
        QVERIFY(s.undo());
        QVERIFY(s.addPart({1330,700}));
        QVERIFY(!pt::alignPlacement(s,100,50).preview);
    }

    void searchGridWithRotation() {
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500}));
        QVERIFY(s.addPart({2300,1500}));
        QVERIFY(s.setPartLocked(1,true));
        pt::Netlist net;
        net.nets.append({"A",{{"R1-2"},{"R2-1"}}});
        net.nets.append({"B",{{"R1-1"},{"R2-2"}}});
        const auto before=s.document().encode();
        const auto revision=s.revision();
        QVERIFY(!pt::optimizePlacement(s,net,50,0,true).preview);
        const auto fixed=pt::optimizePlacement(s,net,50,100);
        const auto trial=pt::optimizePlacement(s,net,50,100,true);
        QVERIFY2(trial.preview,qPrintable(trial.error));
        QCOMPARE(trial.beforeMil,5600);
        QCOMPARE(trial.afterMil,400);
        QVERIFY(fixed.preview && fixed.afterMil>trial.afterMil && fixed.turns.isEmpty());
        QCOMPARE(trial.turns,QList<int>({0,2}));
        QCOMPARE(trial.targets,QList<QPoint>({{500,500},{800,300}}));
        QVERIFY(!s.repositionParts(revision,trial.targets,50,nullptr,{0}));
        QVERIFY(!s.repositionParts(revision,trial.targets,50,nullptr,{0,4}));
        QVERIFY(!s.repositionParts(revision,trial.targets,50,nullptr,{2,2}));
        QCOMPARE(s.document().encode(),before);
        QVERIFY(s.repositionParts(revision,trial.targets,50,nullptr,trial.turns));
        QCOMPARE(s.document().parts.at(1).second(),QPoint(500,300));
        QCOMPARE(s.document().encode(),trial.preview->sourceBytes);
        pt::StudioSession reopened;
        QVERIFY(reopened.load(trial.preview->sourceBytes));
        QCOMPARE(reopened.document().parts.at(1).turns,2);
        QVERIFY(s.undo()); QCOMPARE(s.document().encode(),before);
        QVERIFY(s.addTrack({2300,1500},{2300,1000},12,1));
        QVERIFY(!pt::optimizePlacement(s,net,50,100,true).preview);
        QVERIFY(!s.repositionParts(s.revision(),{{500,500},{2300,1500}},50,nullptr,{0,2}));
    }

    void avoidPlacedCopperAndOutline() {
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500}));
        QVERIFY(s.addPart({2300,1500}));
        QVERIFY(s.addTrack({500,500},{200,500},12,1));
        QVERIFY(s.addZone({700,100},{1200,400},12));
        s.setDragPins(true);
        const auto before=s.document().encode();
        pt::Netlist nets;
        nets.nets.append({"A",{{"R1-2"},{"R2-1"}}});
        QVERIFY(!pt::alignPlacement(s,100,50).preview);
        QVERIFY(!pt::optimizePlacement(s,nets,50).preview);
        const auto plan=pt::optimizePlacement(s,nets,50,100);
        QVERIFY2(plan.preview,qPrintable(plan.error));
        QCOMPARE(plan.protectedParts,QStringList({"R1"}));
        QCOMPARE(plan.targets.first(),QPoint(500,500));
        QCOMPARE(plan.targets.last(),QPoint(800,700));
        QVERIFY(!s.repositionParts(s.revision(),{{1000,900},{2300,1500}},50));
        QVERIFY(!s.repositionParts(s.revision(),{{500,500},{800,300}},50));
        QCOMPARE(s.document().encode(),before);
        QVERIFY(s.repositionParts(s.revision(),plan.targets,50));
        QCOMPARE(s.document().tracks.first().start,QPoint(500,500));
        QCOMPARE(s.document().tracks.first().end,QPoint(200,500));
        QCOMPARE(s.document().encode(),plan.preview->sourceBytes);
        QVERIFY(s.undo()); QCOMPARE(s.document().encode(),before);
        QVERIFY(s.setOutline({{0,0},{3000,0},{3000,2000},{1500,2000},{1500,600},{900,600},{900,2000},{0,2000}}));
        const auto concave=pt::optimizePlacement(s,nets,50,100);
        QVERIFY2(concave.preview,qPrintable(concave.error));
        QVERIFY(concave.targets.last()!=QPoint(800,700));
        QVERIFY(!s.repositionParts(s.revision(),plan.targets,50));
        QVERIFY(s.repositionParts(s.revision(),concave.targets,50));
        QVERIFY(s.document().edgeClearance(s.document().itemBounds(2))>0);
        QVERIFY(s.undo());
        QVERIFY(s.addHole({2300,1500},50,20,true));
        QVERIFY(!pt::optimizePlacement(s,nets,50,100).preview);
    }

    void searchPlacementGrid() {
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500}));
        QVERIFY(s.addPart({2300,1500}));
        QVERIFY(s.setPartLocked(1,true));
        pt::Netlist net;
        net.nets.append({"A",{{"R1-2"},{"R2-1"}}});
        const auto before=s.document().encode();
        QVERIFY(!pt::optimizePlacement(s,net,50).preview);
        const auto plan=pt::optimizePlacement(s,net,50,100);
        QVERIFY2(plan.preview,qPrintable(plan.error));
        QCOMPARE(plan.beforeMil,2500);
        QCOMPARE(plan.afterMil,200);
        QCOMPARE(plan.relocations,1);
        QCOMPARE(plan.targets.first(),QPoint(500,500));
        QCOMPARE(plan.targets.last(),QPoint(800,300));
        QCOMPARE(s.document().encode(),before);
        QVERIFY(!pt::optimizePlacement(s,net,50,1001).preview);
        QVERIFY(!pt::optimizePlacement(s,net,50,-1).preview);
        for (int grid : {50,125,173,500}) {
            const auto search=pt::optimizePlacement(s,net,90,grid);
            QVERIFY2(search.preview,qPrintable(search.error));
            int minimum=2500;
            for (int x=grid;x<=2660;x+=grid) for (int y=grid;y<=1960;y+=grid) {
                if (qAbs(x-500)<470 && qAbs(y-500)<170) continue;
                minimum=qMin(minimum,qAbs(x-800)+qAbs(y-500));
            }
            QCOMPARE(search.afterMil,minimum);
        }
        QVERIFY(s.repositionParts(s.revision(),plan.targets,50));
        QCOMPARE(s.document().encode(),plan.preview->sourceBytes);
        QVERIFY(!pt::optimizePlacement(s,net,50,100).preview);
        QVERIFY(s.undo());
        QCOMPARE(s.document().encode(),before);
        QVERIFY(s.setPartLocked(2,true));
        QVERIFY(!pt::optimizePlacement(s,net,50,100).preview);
        QVERIFY(s.setPartLocked(2,false));
        QVERIFY(s.addPart({800,300}));
        QVERIFY(s.setPartLocked(3,true));
        const auto blocked=pt::optimizePlacement(s,net,50,100);
        QVERIFY2(blocked.preview,qPrintable(blocked.error));
        QCOMPARE(blocked.targets.at(1),QPoint(800,700));
        QCOMPARE(blocked.targets.last(),QPoint(800,300));
        net.nets[0].nodes[1].token="R7-1";
        QVERIFY(!pt::optimizePlacement(s,net,50,100).preview);
    }

    void optimizeUnroutedBoard() {
        pt::StudioSession s;
        for (int x : {300,2100,900,1500}) QVERIFY(s.addPart({x,500}));
        pt::Netlist net;
        net.nets.append({"A",{{"R1-1"},{"R2-1"}}});
        net.nets.append({"B",{{"R3-1"},{"R4-1"}}});
        QVERIFY(s.setPartLocked(1,true));
        const auto old = s.document().encode();
        const auto rev = s.revision();
        auto plan = pt::optimizePlacement(s,net,50);
        QVERIFY2(plan.preview,qPrintable(plan.error));
        QCOMPARE(plan.beforeMil,2400);
        QCOMPARE(plan.afterMil,1200);
        QCOMPARE(plan.targets.first(),QPoint(300,500));
        QCOMPARE(s.revision(),rev);
        QCOMPARE(s.document().encode(),old);
        QVERIFY(!s.repositionParts(rev,plan.targets,400));
        QVERIFY(s.setPartLocked(2,true));
        QVERIFY(!s.repositionParts(rev,plan.targets,50));
        QVERIFY(!pt::optimizePlacement(s,net,50).preview);
        QVERIFY(s.setPartLocked(2,false));
        QVERIFY(s.repositionParts(rev,plan.targets,50));
        QVERIFY(!s.repositionParts(rev,plan.targets,50));
        QCOMPARE(s.document().encode(),plan.preview->sourceBytes);
        QVERIFY(s.undo());
        QCOMPARE(s.document().encode(),old);
        net.nets[0].nodes[0].token="missing";
        QVERIFY(!pt::optimizePlacement(s,net,50).preview);
        net.nets[0].nodes[0].token="R1-1";
        QVERIFY(s.addTrack({300,500},{300,800},12,1));
        QVERIFY(!pt::optimizePlacement(s,net,50).preview);
    }

    void replaceCompatiblePattern() {
        auto p = record(13,3);
        putWord(p,6,80); putWord(p,8,80); putWord(p,10,30); p[12]=1;
        const auto first = p + stringRecord(4,"1");
        putWord(p,2,300);
        const auto second = p + stringRecord(4,"2");
        putWord(p,10,32);
        const auto lib = pt::LegacyLibraryReader::parse(library({{0,"OK",3,second+first+track()},
            {1,"DRILL",2,first+p+stringRecord(4,"2")},{2,"ONE",1,first},{3,"ALT",2,first+second}})).library;
        QVERIFY(lib);
        pt::StudioSession s;
        QVERIFY(s.addPart({900,500}));
        QVERIFY(s.editPart(1,pt::PartAction::Rotate));
        QVERIFY(s.addTrack({900,800},{1200,800},12,1));
        const auto old = s.document().encode();
        const auto rev = s.revision();
        QVERIFY(!s.replaceFootprint(1,rev-1,*lib,0,"1"));
        QVERIFY(!s.replaceFootprint(1,rev,*lib,0,"2"));
        QVERIFY(!s.replaceFootprint(1,rev,*lib,1,"1"));
        QVERIFY(!s.replaceFootprint(1,rev,*lib,2,"1"));
        QCOMPARE(s.revision(),rev);
        QCOMPARE(s.document().encode(),old);
        QString error;
        QVERIFY2(s.replaceFootprint(1,rev,*lib,0,"1",&error),qPrintable(error));
        const auto saved = s.document().encode();
        QVERIFY(saved.contains("R1\r\nOK\r\nR\r\n"));
        QVERIFY(saved.contains("900 800 1200 800 12 1"));
        QCOMPARE(s.document().parts.first().turns,1);
        QCOMPARE(s.deletedCount(),0);
        QVERIFY(s.undo());
        QCOMPARE(s.document().encode(),old);
        QVERIFY(s.redo());
        QCOMPARE(s.document().encode(),saved);
        QVERIFY(s.load(saved));
        const auto number = s.document().parts.first().number;
        QVERIFY(!s.replaceFootprint(number,s.revision(),*lib,0,"1"));
        QVERIFY(s.replaceFootprint(number,s.revision(),*lib,3,"1"));
        QCOMPARE(s.document().parts.first().reference,QStringLiteral("R1"));
    }

    void populateNetlist() {
        auto p = record(13,3);
        putWord(p,6,60); putWord(p,8,60); putWord(p,10,20); p[12]=1;
        auto body = p + stringRecord(4,"1");
        putWord(p,2,300);
        body += p + stringRecord(4,"2");
        auto lib = pt::LegacyLibraryReader::parse(library({{0,"A",2,body}})).library;
        QVERIFY(lib);
        pt::Netlist net;
        net.components.append({"U1","A","one"}); net.components.append({"U2","A","two"});
        net.nets.append({"SIG",{{"U1-2"},{"U2-1"}}});
        pt::StudioSession s;
        QVERIFY(s.addZone({0,0},{600,600},12));
        QVERIFY(s.populate(net,*lib,50,100));
        QCOMPARE(s.document().parts.size(),2);
        QVERIFY(s.document().parts.first().origin.x() > 600);
        const auto bytes = s.document().encode();
        QVERIFY(!s.populate(net,*lib,50,100));
        QVERIFY(s.undo());
        QVERIFY(s.document().parts.isEmpty());
        net.nets[0].nodes.append({"U2-3"});
        QVERIFY(!s.populate(net,*lib,50,100));
        QVERIFY(s.canRedo());
        net.nets[0].nodes.removeLast();
        auto duplicate = pt::LegacyLibraryReader::parse(library({{0,"A",2,body},{1,"A",2,body}})).library;
        QVERIFY(!s.populate(net,*duplicate,50,100));
        QVERIFY(s.redo());
        QVERIFY(s.load(bytes));
        QCOMPARE(s.document().parts.last().comment,QStringLiteral("two"));
        net.components.append({"U3","B",""});
        QVERIFY(!s.populate(net,*lib,50,100));
        QCOMPARE(s.document().encode(),bytes);
    }

    void editCatalogArtwork() {
        auto pad=record(13,3);
        putWord(pad,6,60); putWord(pad,8,60); putWord(pad,10,25); pad[12]=1;
        const auto fixed=pad+stringRecord(4,"1");
        auto fill=record(8,2); putWord(fill,2,200); putWord(fill,4,-50); putWord(fill,6,-100); putWord(fill,8,30);
        pt::CatalogItem item{"FRAME",3,fill+fixed+track()};
        const auto art=pt::catalogArtwork(item);
        QCOMPARE(art.size(),2);
        QCOMPARE(art.first().start,QPoint(200,-50));
        QCOMPARE(art.first().end,QPoint(-100,30));
        auto rect=art.first(); rect.end.setY(-50);
        QVERIFY(!pt::changeCatalogArtwork(item,0,rect).isEmpty());
        rect.end.setY(90);
        QVERIFY(pt::changeCatalogArtwork(item,0,rect).isEmpty());
        putWord(fill,8,90);
        QCOMPARE(item.body,fill+fixed+track());
        auto line=art.last(); line.layer=1;
        QVERIFY(!pt::changeCatalogArtwork(item,1,line).isEmpty());
        line.layer=7; line.end={32768,0};
        QVERIFY(!pt::changeCatalogArtwork(item,1,line).isEmpty());
        line.end=line.start;
        QVERIFY(!pt::changeCatalogArtwork(item,1,line).isEmpty());
        pt::CatalogArtwork arc; arc.kind=pt::PrimitiveKind::Arc; arc.start={-4,100}; arc.radius=70; arc.width=140;
        QVERIFY(!pt::changeCatalogArtwork(item,-1,arc).isEmpty());
        arc.width=12; arc.quadrants=9;
        QVERIFY(pt::changeCatalogArtwork(item,-1,arc).isEmpty());
        auto recordArc=record(7,1); putWord(recordArc,2,-4); putWord(recordArc,4,100); putWord(recordArc,6,70);
        recordArc[8]=9; recordArc[9]=12;
        QCOMPARE(item.body,fill+fixed+track()+recordArc);
        QCOMPARE(pt::catalogArtwork(item).last().quadrants,9);
        QVERIFY(pt::changeCatalogArtwork(item,1,std::nullopt).isEmpty());
        QCOMPARE(item.body,fill+fixed+recordArc);
        QCOMPARE(item.count,3);
        pt::CatalogItem single{"ONLY",1,track()};
        QVERIFY(!pt::changeCatalogArtwork(single,0,std::nullopt).isEmpty());
    }

    void addAndRemoveBoardComponents() {
        const QByteArray head="PCB FILE 4\nFT\n-500 -500 1500 -500 8 11 0\nFT\n1500 -500 1500 1500 8 11 0\n"
                              "FT\n1500 1500 -500 1500 8 11 0\nFT\n-500 1500 -500 -500 8 11 0\n";
        const QByteArray tail="ENDPCB\r\n\x1a";
        auto p=record(13,3);
        putWord(p,6,100); putWord(p,8,80); putWord(p,10,30); p[12]=2;
        const auto first=p+stringRecord(4,"1");
        putWord(p,2,300);
        const auto read=pt::LegacyLibraryReader::parse(library({{9,"PAIR",3,first+track()+p+stringRecord(4,"2")}}));
        QVERIFY(read.succeeded());
        pt::BoardEditSession s; s.reset(pt::LegacyPcbReader::parse(head+tail).document);
        const auto rev=s.revision();
        const auto& lib=*read.library;
        QVERIFY(!s.addLibraryComponent(rev,lib,9,"9",{0,0},0,"J1",""));
        QVERIFY(!s.addLibraryComponent(rev,lib,9,"1",{-480,0},1,"J1",""));
        QVERIFY(!s.addLibraryComponent(rev,lib,9,"2",{0,0},1,"J-1",""));
        QVERIFY(s.addLibraryComponent(rev,lib,9,"2",{0,0},1,"J1","TEST"));
        QCOMPARE(s.document()->pads.first().center,QPointF(0,-300));
        QCOMPARE(s.document()->pads.first().width,80);
        QCOMPARE(s.document()->pads.first().height,100);
        QVERIFY(!s.addLibraryComponent(s.revision(),lib,9,"1",{700,0},1,"j1",""));
        QVERIFY(!s.addLibraryComponent(s.revision(),lib,9,"1",{0,0},0,"J2",""));
        QVERIFY(s.addLibraryComponent(s.revision(),lib,9,"1",{700,0},1,"J2",""));
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto both=pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("both.pcb"),s,s.revision()).bytes;
        QVERIFY(!both.isEmpty());
        const auto firstTrack=s.document()->tracks.at(4).identity;
        QVERIFY(!s.removeIsolatedComponent(rev,0));
        QVERIFY(s.removeIsolatedComponent(s.revision(),0));
        QCOMPARE(s.document()->components.first().designator,QStringLiteral("J2"));
        QCOMPARE(s.document()->pads.first().source.component,0);
        QVERIFY(s.undo()); QCOMPARE(s.document()->components.size(),2);
        QVERIFY(s.redo());
        QVERIFY(s.removeIsolatedComponent(s.revision(),0));
        QCOMPARE(pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("again.pcb"),s,s.revision()).bytes,head+tail);
        QVERIFY(s.addLibraryComponent(s.revision(),lib,9,"1",{900,700},0,"J1",""));
        QString error;
        QVERIFY(!s.restoreDeleted(s.revision(),2,&error));
        QVERIFY(error.contains("位号") && s.deletedItemCount()==2 && s.document()->components.size()==1);
        QVERIFY(s.undo() && s.restoreDeleted(s.revision(),2));
        QCOMPARE(s.document()->tracks.at(4).identity,firstTrack);
        QCOMPARE(pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("restored.pcb"),s,s.revision()).bytes,both);
        const auto connected=head+"COMP\nJ1\nONE\nX\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2\nCP\n0 0 80 80 1 30 0 13\n1\nENDCOMP\nFT\n0 0 900 0 12 1\n"+tail;
        s.reset(pt::LegacyPcbReader::parse(connected).document);
        QVERIFY(s.document());
        QVERIFY(!s.removeIsolatedComponent(s.revision(),0));
        QVERIFY(!s.dirty());
    }

    void createCatalogFootprint() {
        QList<pt::CatalogItem> items;
        for (const auto name : {"","A B","AXIAL300","0123456789abcdef"})
            QVERIFY(!pt::addCatalogFootprint(items,name).isEmpty());
        QVERIFY(items.isEmpty());
        QVERIFY(pt::addCatalogFootprint(items,"PIN1").isEmpty());
        auto p=record(13,3);
        putWord(p,6,80); putWord(p,8,80); putWord(p,10,30); p[12]=1;
        const auto body=p+stringRecord(4,"1");
        QCOMPARE(pt::encodeCatalog(items).bytes,library({{0,"PIN1",1,body}}));
        QVERIFY(!pt::addCatalogFootprint(items,"pin1").isEmpty());
        QCOMPARE(items.size(),1);
        auto pin=pt::catalogPreview(items.first())->pads.first();
        pin.name="2"; pin.center={300,0};
        QVERIFY(pt::changeCatalogPin(items.first(),-1,pin).isEmpty());
        QVERIFY(pt::addCatalogFootprint(items,"PIN2").isEmpty());
        const auto read=pt::LegacyLibraryReader::parse(pt::encodeCatalog(items).bytes);
        QVERIFY(read.succeeded());
        QCOMPARE(read.library->entries.last().firstRecord,405u);
        QCOMPARE(read.library->entries.last().preview->pads.first().name,QStringLiteral("1"));
    }

    void catalogPinChanges() {
        auto p=record(13,3);
        putWord(p,6,80); putWord(p,8,80); putWord(p,10,30); p[12]=1;
        const auto first=p+stringRecord(4,"A");
        putWord(p,2,300);
        const auto original=first+track()+p+stringRecord(4,"B");
        pt::CatalogItem item{"PAIR",3,original};
        const auto preview=pt::catalogPreview(item);
        QVERIFY(preview);
        auto pin=preview->pads.last();
        pin.name="a"; QVERIFY(!pt::changeCatalogPin(item,1,pin).isEmpty());
        pin.name="A-2"; QVERIFY(!pt::changeCatalogPin(item,1,pin).isEmpty());
        pin.name="P2"; pin.center={0,0}; QVERIFY(!pt::changeCatalogPin(item,1,pin).isEmpty());
        pin.center={-32769,100}; QVERIFY(!pt::changeCatalogPin(item,1,pin).isEmpty());
        pin.center={-300,100}; pin.drill=71; QVERIFY(!pt::changeCatalogPin(item,1,pin).isEmpty());
        QCOMPARE(item.body,original);
        pin.drill=0; pin.layer=6; pin.width=120; pin.shape=2;
        QVERIFY(pt::changeCatalogPin(item,1,pin).isEmpty());
        p[0]=6; p[12]=2; putWord(p,2,-300); putWord(p,4,100); putWord(p,6,120); putWord(p,10,0);
        QCOMPARE(item.body,first+track()+p+stringRecord(4,"P2"));
        pin.name="C"; pin.center={32767,-32768};
        QVERIFY(pt::changeCatalogPin(item,-1,pin).isEmpty());
        QCOMPARE(item.count,4);
        QVERIFY(pt::changeCatalogPin(item,1,std::nullopt).isEmpty());
        QCOMPARE(pt::catalogPreview(item)->pads.last().name,QStringLiteral("C"));
        QVERIFY(pt::changeCatalogPin(item,1,std::nullopt).isEmpty());
        QCOMPARE(item.body,first+track());
        QVERIFY(!pt::changeCatalogPin(item,0,std::nullopt).isEmpty());
        item.body[13]=1;
        QVERIFY(!pt::changeCatalogPin(item,-1,pin).isEmpty());
    }

    void mergeNamedFootprint() {
        const auto input=library({{0,"OLD",1,track()},{77,"OTHER",1,record(7,99)},
                                  {199,"CHOSEN",6,allPrimitives()+QByteArray(16,'x')}});
        const auto source=pt::LegacyLibraryReader::parse(input);
        QVERIFY(source.succeeded());
        QList<pt::CatalogItem> items{{"OLD",1,track()}};
        const auto before=pt::encodeCatalog(items).bytes;
        QVERIFY(!pt::mergeCatalog(items,input).isEmpty());
        for (const auto name : {"old","OTHER","CHO","", "chosen "})
            QVERIFY(!pt::mergeFootprint(items,*source.library,name).isEmpty());
        QCOMPARE(pt::encodeCatalog(items).bytes,before);
        QVERIFY(pt::mergeFootprint(items,*source.library,"chosen").isEmpty());
        QCOMPARE(pt::encodeCatalog(items).bytes,library({{0,"OLD",1,track()},{1,"CHOSEN",6,allPrimitives()}}));
        QCOMPARE(source.library->sourceBytes,input);
        const auto repeated=pt::LegacyLibraryReader::parse(library({{1,"X",1,track()},{2,"x",1,track()}}));
        QVERIFY(repeated.succeeded());
        QVERIFY(!pt::mergeFootprint(items,*repeated.library,"X").isEmpty());
        QCOMPARE(items.size(),2);
    }

    void catalogManagement() {
        const auto first=library({{3,"PART",1,track()}});
        const auto second=library({{7,"OTHER",6,allPrimitives()}});
        QList<pt::CatalogItem> items;
        QVERIFY(pt::mergeCatalog(items,first).isEmpty());
        QVERIFY(!pt::mergeCatalog(items,first).isEmpty());
        QCOMPARE(items.size(),1);
        QVERIFY(!pt::mergeCatalog(items,second.left(second.size()-16)).isEmpty());
        QCOMPARE(items.size(),1);
        QVERIFY(pt::mergeCatalog(items,second).isEmpty());
        items.first().name=QStringLiteral("RENAMED");
        QCOMPARE(pt::encodeCatalog(items).bytes,library({{0,"RENAMED",1,track()},{1,"OTHER",6,allPrimitives()}}));
        items.removeLast();
        QCOMPARE(pt::encodeCatalog(items).bytes,library({{0,"RENAMED",1,track()}}));
        QCOMPARE(first,library({{3,"PART",1,track()}}));
    }

    void catalogFromSelection() {
        pt::StudioSession s;
        QVERIFY(s.addHole({200,500},80,30,false));
        QVERIFY(s.addHole({500,500},80,30,false));
        QVERIFY(s.addTrack({200,600},{500,600},10,1));
        const QRectF region(100,300,600,600);
        QVERIFY(pt::footprintFromBlock(s.document(),region,"TEST",false).bytes.isEmpty());
        auto output=pt::footprintFromBlock(s.document(),region,"TEST",true);
        QVERIFY2(!output.bytes.isEmpty(),qPrintable(output.error));
        auto pad=record(13,3); putWord(pad,2,100); putWord(pad,4,200);
        putWord(pad,6,80); putWord(pad,8,80); putWord(pad,10,30); pad[12]=1;
        auto line=record(7,5); putWord(line,2,100); putWord(line,4,300); putWord(line,6,400); putWord(line,8,300); putWord(line,10,10);
        auto evidence=line+pad+stringRecord(4,"1"); putWord(pad,2,400); evidence+=pad+stringRecord(4,"2");
        QCOMPARE(output.bytes,library({{0,"TEST",3,evidence}}));
        auto loaded=pt::LegacyLibraryReader::parse(output.bytes);
        QVERIFY(loaded.succeeded());
        QVERIFY(s.placeFootprint(*loaded.library,0,"1",{1500,500},"U1","",0));
        QCOMPARE(s.document().parts.first().placed().pads.last().center,QPointF(1800,500));
        QVERIFY(s.explodePart(s.document().parts.first().number));
        QVERIFY(s.document().parts.isEmpty());
        QCOMPARE(s.document().tracks.last().layer,7);
        QCOMPARE(s.document().holes.size(),4);
        QCOMPARE(s.document().holes.last().name,QStringLiteral("2"));
        QVERIFY(s.document().hits({1600,600},6,0).isEmpty());
        QCOMPARE(s.document().hits({1600,600},1,0).size(),1);
        const auto exploded=s.document().encode();
        QVERIFY(!exploded.contains("COMP"));
        QVERIFY(exploded.contains("FT\r\n1500 600 1800 600 10 7"));
        QVERIFY(s.undo());
        QCOMPARE(s.document().parts.size(),1);
        QVERIFY(s.load(exploded));
        QVERIFY(s.addHole({400,500},70,30,true));
        QVERIFY(pt::footprintFromBlock(s.document(),region,"TEST",true).bytes.isEmpty());
    }

    void flipPlacedPart() {
        auto p = record(1,3);
        putWord(p,2,50); putWord(p,4,50); putWord(p,6,60); putWord(p,8,80); p[12]=2;
        auto body = p + stringRecord(4,"1");
        putWord(p,2,250);
        auto arc = record(7,1); putWord(arc,6,50); arc[8]=1; arc[9]=8;
        body += p + stringRecord(4,"2") + arc;
        const auto lib = pt::LegacyLibraryReader::parse(library({{0,"SMD",3,body}})).library;
        QVERIFY(lib);
        pt::StudioSession s;
        QVERIFY(s.placeFootprint(*lib,0,"1",{1000,1000},"U1","",0));
        const auto bytes = s.document().encode();
        auto part = s.document().parts.first();
        part.flipped = true;
        QVERIFY(s.replaceItem(0,s.revision(),part));
        const auto flipped = s.document().encode();
        QVERIFY(flipped.contains("CP\r\n800 1000 60 80 2 0 0 6"));
        QVERIFY(flipped.contains("CA\r\n1050 950 50 2 8 8"));
        QVERIFY(s.document().hits({800,1000},1,0).isEmpty());
        QVERIFY(!s.document().hits({800,1000},6,0).isEmpty());
        QVERIFY(s.undo());
        QCOMPARE(s.document().encode(),bytes);
        QVERIFY(s.load(flipped));
        auto loaded = s.document().parts.first();
        QVERIFY(loaded.flipped);
        loaded.flipped = false;
        QVERIFY(s.replaceItem(0,s.revision(),loaded));
        QCOMPARE(s.document().encode(),bytes);
    }

    void placeSelectedFootprint() {
        auto p = record(13,3);
        putWord(p,2,100); putWord(p,4,200); putWord(p,6,60); putWord(p,8,80); putWord(p,10,20); p[12]=2;
        auto body = p + stringRecord(4,"P1") + track();
        putWord(p,2,300);
        body += p + stringRecord(4,"P2");
        const auto bytes = library({{5,"TEST",3,body},{0,"TEST",1,track()},{3,"OTHER",6,allPrimitives()}});
        const auto lib = pt::LegacyLibraryReader::parse(bytes).library;
        QVERIFY(lib);
        pt::StudioSession s;
        QVERIFY(s.addPart({100,100}));
        QVERIFY(!s.placeFootprint(*lib,0,"P1",{1000,1000},"U1","",1));
        QVERIFY(!s.placeFootprint(*lib,3,"P1",{1000,1000},"U1","",1));
        QVERIFY(!s.placeFootprint(*lib,5,"P1",{1000,1000},"R1","",1));
        QVERIFY(!s.placeFootprint(*lib,5,"P1",{1000,1950},"U1","",1));
        QVERIFY(s.placeFootprint(*lib,5,"P1",{1000,1000},"U1","TEST",1));
        const auto placed = s.document().encode();
        QVERIFY(placed.contains("CP\r\n1000 1200 80 60 2 20 0 13\r\nP2\r\n"));
        QVERIFY(placed.contains("CT\r\n1200 800 1200 1000 12 7\r\n"));
        QVERIFY(s.undo());
        QVERIFY(s.redo());
        QVERIFY(s.load(placed));
        QCOMPARE(s.document().encode(), placed);
        QCOMPARE(s.document().parts.last().designator(),QStringLiteral("U1"));
        QCOMPARE(s.document().snap({1001,1201},1,5), QPoint(1000,1200));
        QVERIFY(s.editPart(s.document().parts.last().number,pt::PartAction::Rotate));
        QVERIFY(s.document().encode().contains("CP\r\n800 1000 60 80 2 20 0 13\r\nP2"));
        QCOMPARE(lib->sourceBytes, bytes);
        pt::StudioSession mixed;
        QVERIFY(mixed.placeFootprint(*lib,5,"P2",{900,900},"R2","",0));
        QVERIFY(mixed.addPart({100,100}));
        QCOMPARE(mixed.document().parts.last().designator(),QStringLiteral("R3"));
        QVERIFY(mixed.load(mixed.document().encode()));
        QCOMPARE(mixed.document().parts.first().placed().pads.last().center,QPointF(900,900));
    }

    void decodesAllTypesAndSourceOffsets() {
        const auto bytes=library({{0,"OWN_TEST",6,allPrimitives()}});
        const auto result=pt::LegacyLibraryReader::parse(bytes,QStringLiteral("fixture.lib"));
        QVERIFY2(result.succeeded(),qPrintable(result.error));
        QCOMPARE(result.library->entries.size(),1); QCOMPARE(result.library->unallocatedSlots,199);
        const auto& entry=result.library->entries[0]; QVERIFY2(entry.preview!=nullptr,qPrintable(entry.error));
        const auto& b=*entry.preview;
        QCOMPARE(b.primitiveCount(),6); QCOMPARE(b.arcs[0].center,QPointF(-20,30)); QCOMPARE(b.arcs[0].quadrants,5); QCOMPARE(b.arcs[0].width,10);
        QCOMPARE(b.fills[0].rectangle,QRectF(-20,-30,30,50));
        QCOMPARE(b.pads[0].center,QPointF(100,200)); QCOMPARE(b.pads[0].drill,20); QCOMPARE(b.pads[0].name,QStringLiteral("P1"));
        QCOMPARE(b.texts[0].height,40); QCOMPARE(b.texts[0].stroke,4); QCOMPARE(b.texts[0].direction,1); QVERIFY(b.texts[0].mirrored);
        QCOMPARE(b.vias[0].diameter,30); QCOMPARE(b.vias[0].drill,10);
        QCOMPARE(b.arcs[0].source.byteOffset,6416); QCOMPARE(b.arcs[0].source.line,0);
        QCOMPARE(entry.endRecord,409);
        QVERIFY(pt::primitiveDescription(b,{pt::PrimitiveKind::Pad,0}).contains(QStringLiteral("源文件字节偏移")));
        QVERIFY(pt::primitiveDescription(b,{pt::PrimitiveKind::Pad,0}).contains(QStringLiteral("独立预览，未放置")));
        QCOMPARE(result.library->sourceBytes,bytes);
    }
    void localLibraryAndAbsoluteInstance_data() {
        QTest::addColumn<int>("turns"); QTest::addColumn<QByteArray>("records");
        QTest::newRow("zero") << 0 << QByteArray("CA\n970 2050 50 1 10 7\nCP\n1090 2220 60 80 2 20 1 13\nP1\n");
        QTest::newRow("quarter") << 1 << QByteArray("CA\n950 1970 50 2 10 7\nCP\n780 2090 80 60 2 20 1 13\nP1\n");
        QTest::newRow("half") << 2 << QByteArray("CA\n1030 1950 50 4 10 7\nCP\n910 1780 60 80 2 20 1 13\nP1\n");
        QTest::newRow("three-quarters") << 3 << QByteArray("CA\n1050 2030 50 8 10 7\nCP\n1220 1910 80 60 2 20 1 13\nP1\n");
    }
    void localLibraryAndAbsoluteInstance() {
        QFETCH(int,turns); QFETCH(QByteArray,records);
        auto body=allPrimitives().left(16)+allPrimitives().mid(32,32);
        body[8]=1;
        const auto bytes=library({{5,"ASYM",2,body},{0,"ASYM",1,track()}});
        const auto lib=pt::LegacyLibraryReader::parse(bytes).library; QVERIFY(lib);
        QCOMPARE(lib->entries.size(),2);
        const auto& entry=lib->entries[1];
        QCOMPARE(entry.name,lib->entries[0].name); QCOMPARE(entry.slot,5); QCOMPARE(entry.firstRecord,401);
        QVERIFY(entry.preview); const auto& preview=*entry.preview;
        QCOMPARE(preview.pads.size(),1); QCOMPARE(preview.arcs.size(),1);
        QCOMPARE(preview.pads.first().source.byteOffset,6432);
        const auto pcb="PCB FILE 4\nCOMP\nU1\nASYM\nTest\n1001 2002 10 0 1 7\n1010 2010 10 0 1 7\n1000 2000 1 2 77\n"
            +records+"ENDCOMP\nENDPCB\n";
        const auto doc=pt::LegacyPcbReader::parse(pcb).document; QVERIFY(doc);
        QCOMPARE(doc->components.size(),1); QCOMPARE(doc->components.first().placement,77);
        QCOMPARE(doc->texts.size(),1); QCOMPARE(doc->texts.first().position,QPointF(1010,2010));
        // 锚点与转角是显式设计输入，不能从 placement 或包围框反推。
        const auto placed=[&](QPointF local) {
            auto p=local-QPointF(10,-20);
            for (int i=0;i<turns;++i) p=QPointF(-p.y(),p.x());
            return doc->components.first().origin+p;
        };
        QCOMPARE(doc->pads.size(),1); QCOMPARE(doc->arcs.size(),1);
        const auto& pad=doc->pads.first(); const auto& local=preview.pads.first();
        QCOMPARE(pad.center,placed(local.center)); QCOMPARE(pad.name,local.name);
        QCOMPARE(pad.width,turns%2?local.height:local.width); QCOMPARE(pad.height,turns%2?local.width:local.height);
        QCOMPARE(pad.drill,local.drill); QCOMPARE(pad.layer,local.layer); QCOMPARE(pad.planeFlags,local.planeFlags);
        QCOMPARE(pad.source.component,0); QCOMPARE(pad.source.byteOffset,-1);
        QCOMPARE(doc->arcs.first().center,placed(preview.arcs.first().center));
        QCOMPARE(doc->arcs.first().quadrants,preview.arcs.first().quadrants<<turns);
        QVERIFY(!pt::LegacyPcbWriter::prepare(preview,preview).succeeded());
        QCOMPARE(pt::LegacyPcbWriter::prepare(*doc,*doc).bytes,pcb);
        QCOMPARE(lib->sourceBytes,bytes);
    }
    void instancePinsAndRejectedReplacementPreserveHistory() {
        const QByteArray pcb="PCB FILE 4\nFT\n0 0 30 0 12 1\nCOMP\nU1\nASYM\nTest\n0 1 10 0 1 7\n2 3 10 0 1 7\n1000 2000 2 2 77\n"
            "CP\n800 2000 40 40 1 0 1 1\nP2\nCP\n780 2090 82 60 2 20 1 13\nP1\nCT\n0 0 30 0 12 1\nENDCOMP\n"
            "NETDEF\nZ\n(\nU1-P1\n)\nNETDEF\nA\n(\nU1-P2\n)\nENDPCB\n";
        const auto doc=pt::LegacyPcbReader::parse(pcb).document; QVERIFY(doc && doc->embeddedNetlist);
        const auto mapping=pt::mapNetlist(*doc->embeddedNetlist,doc.get());
        QCOMPARE(mapping.nets[0].uniquePads,QList<qsizetype>({1}));
        QCOMPARE(mapping.nets[1].uniquePads,QList<qsizetype>({0}));
        pt::BoardEditSession session; session.reset(doc);
        QVERIFY(session.deleteTrack({pt::PrimitiveKind::Track,0},session.revision()));
        QVERIFY(session.undo()); QVERIFY(session.canRedo());
        const auto snapshot=session.document(); const auto revision=session.revision();
        QVERIFY(!session.moveTrack({pt::PrimitiveKind::Track,1},revision,{10,0}));
        auto candidate=*snapshot; candidate.pads[1].width=80;
        QCOMPARE(pt::mapNetlist(*doc->embeddedNetlist,&candidate).resolved,2);
        QVERIFY(!pt::LegacyPcbWriter::prepare(*doc,candidate).succeeded());
        candidate.pads[1].name=QStringLiteral("P2");
        const auto conflict=pt::mapNetlist(*doc->embeddedNetlist,&candidate);
        QCOMPARE(conflict.missing,1); QCOMPARE(conflict.ambiguous,1);
        QVERIFY(conflict.nets[0].uniquePads.isEmpty()); QVERIFY(conflict.nets[1].uniquePads.isEmpty());
        QCOMPARE(session.document(),snapshot); QCOMPARE(session.revision(),revision);
        QCOMPARE(snapshot->pads[1].width,82); QVERIFY(!session.dirty()); QVERIFY(session.redo());
        QCOMPARE(pt::LegacyPcbWriter::prepare(*doc,*session.document()).bytes,
                 QByteArray(pcb).replace("FT\n0 0 30 0 12 1\n",""));
    }
    void equalDisplayNamesKeepSeparateSlotsAndRawBytes() {
        auto first = allPrimitives();
        first.replace("P1", QByteArray::fromHex("c3a9"));
        const auto bytes = library({{5, QByteArray::fromHex("82"), 6, first},
                                    {0, QByteArray::fromHex("83"), 1, track()}});
        QTemporaryDir dir; QVERIFY(dir.isValid());
        QFile file(dir.filePath(QStringLiteral("器件库.lib")));
        QVERIFY(file.open(QIODevice::WriteOnly)); QCOMPARE(file.write(bytes), bytes.size()); file.close();
        const auto result = pt::LegacyLibraryReader::readFile(file.fileName());
        QVERIFY2(result.succeeded(), qPrintable(result.error));
        const auto& lib = *result.library;
        QCOMPARE(lib.sourceBytes, bytes);
        QVERIFY(lib.warnings.join('\n').contains(QStringLiteral("代码页")));
        QCOMPARE(lib.entries.size(), 2);
        const QString replacement(1, QChar::ReplacementCharacter);
        QCOMPARE(lib.entries[0].name, replacement); QCOMPARE(lib.entries[1].name, replacement);
        QCOMPARE(lib.entries[0].slot, 0); QCOMPARE(lib.entries[1].slot, 5);
        QCOMPARE(lib.entries[0].nameBytes,QByteArray::fromHex("83"));
        QCOMPARE(lib.entries[1].nameBytes,QByteArray::fromHex("82"));
        QVERIFY(lib.entries[0].preview); QVERIFY(lib.entries[1].preview);
        QCOMPARE(lib.entries[0].preview->primitiveCount(), 1);
        QCOMPARE(lib.entries[1].preview->primitiveCount(), 6);
        QCOMPARE(lib.entries[1].preview->pads.first().name, replacement.repeated(2));
        QVERIFY(lib.entries[1].preview->warnings.join('\n').contains(QStringLiteral("代码页")));
    }
    void directoryOrderIsNotPhysicalOrder() {
        const auto result=pt::LegacyLibraryReader::parse(library({{5,"FIRST",1,track()},{0,"SECOND",1,track()}}));
        QVERIFY(result.succeeded());
        QCOMPARE(result.library->entries[0].name,QStringLiteral("SECOND"));
        QCOMPARE(result.library->entries[0].firstRecord,402);
        QVERIFY(result.library->entries[0].preview); QVERIFY(result.library->entries[1].preview);
    }
    void unallocatedNamesAreNotUsableEntries() {
        auto bytes=library({{0,"OWN_TEST",1,track()}});
        bytes[16+32+2]=4; bytes.replace(16+32+3,4,"OLDX"); putWord(bytes,16+32+18,5);
        const auto result=pt::LegacyLibraryReader::parse(bytes);
        QVERIFY(result.succeeded()); QCOMPARE(result.library->entries.size(),1); QCOMPARE(result.library->retainedNameSlots,1);
    }
    void rejectsBrokenCatalog_data() {
        QTest::addColumn<int>("variant");
        QTest::newRow("signature")<<0; QTest::newRow("short")<<1; QTest::newRow("misaligned")<<2;
        QTest::newRow("pointer-into-directory")<<3; QTest::newRow("pointer-beyond-eof")<<4;
        QTest::newRow("oversized-name")<<5; QTest::newRow("duplicate-pointer")<<6;
    }
    void rejectsBrokenCatalog() {
        QFETCH(int,variant);
        auto bytes=library({{0,"ONE",1,track()},{1,"TWO",1,track()}});
        switch (variant) {
        case 0: bytes[3]='X'; break; case 1: bytes.resize(100); break; case 2: bytes.append('x'); break;
        case 3: putWord(bytes,36,10); break; case 4: putWord(bytes,36,60000); break;
        case 5: bytes[18]=16; break; case 6: putWord(bytes,16+32+20,401); break;
        }
        const auto result=pt::LegacyLibraryReader::parse(bytes); QVERIFY(!result.succeeded()); QVERIFY(!result.error.isEmpty());
    }
    void badEntryDoesNotReturnPartialGeometry_data() {
        QTest::addColumn<int>("variant");
        QTest::newRow("unknown-type")<<0; QTest::newRow("missing-name")<<1;
        QTest::newRow("reserved-bits")<<2; QTest::newRow("record-count-too-large")<<3;
        QTest::newRow("bad-pad-shape")<<4; QTest::newRow("bad-via-diameter")<<5;
    }
    void badEntryDoesNotReturnPartialGeometry() {
        QFETCH(int,variant);
        auto body=allPrimitives();
        if (variant==0) body[1]=99;
        if (variant==1) body[3*16+1]=5;
        if (variant==2) body[15]=1;
        if (variant==4) body[2*16+12]=5;
        if (variant==5) body[7*16+7]=31;
        const auto result=pt::LegacyLibraryReader::parse(library({{0,"BAD",variant==3?7:6,body},{1,"GOOD",1,track()}}));
        QVERIFY(result.succeeded()); QVERIFY(!result.library->entries[0].preview); QVERIFY(!result.library->entries[0].error.isEmpty());
        QVERIFY(result.library->entries[1].preview);
    }
    void entryErrorLocatesRecordNotJustStart_data() {
        QTest::addColumn<int>("offset"); QTest::addColumn<int>("value");
        QTest::newRow("via-first-byte") << 112 << 13;
        QTest::newRow("via-flag-zero") << 120 << 0;
        QTest::newRow("via-flag-high") << 120 << 255;
        QTest::newRow("via-reserved") << 121 << 1;
        QTest::newRow("text-direction") << 89 << 20;
        QTest::newRow("text-continuation") << 97 << 4;
        QTest::newRow("pad-shape") << 44 << 6;
        QTest::newRow("pad-name-length") << 50 << 14;
        QTest::newRow("pad-name-control") << 51 << 1;
        QTest::newRow("missing-via") << -1 << 0;
        QTest::newRow("missing-text-continuation") << -2 << 0;
    }
    void entryErrorLocatesRecordNotJustStart() {
        QFETCH(int,offset); QFETCH(int,value);
        auto body=allPrimitives();
        if (offset<0) body.chop(-offset*16);
        else body[offset]=char(value);
        const auto bytes=library({{5,"P%1",6,body},{0,"GOOD",1,track()}});
        const auto result=pt::LegacyLibraryReader::parse(bytes); QVERIFY(result.succeeded());
        const auto& bad=result.library->entries.last(); QVERIFY(!bad.preview);
        QCOMPARE(bad.endRecord,0u); QVERIFY(result.library->entries.first().preview);
        QCOMPARE(result.library->sourceBytes,bytes);
        const auto recordNumber=401+(offset<0 ? body.size() : offset)/16;
        const auto location=QStringLiteral("%1 %2（字节偏移 0x%3）").arg(
            offset<0 ? QStringLiteral("读取上界") : QStringLiteral("出错记录"),
            QString::number(recordNumber),QString::number(recordNumber*16,16));
        QVERIFY2(bad.error.contains(location),qPrintable(bad.error));
        if (offset<0) QVERIFY(!bad.error.contains(QStringLiteral("出错记录")));
        QVERIFY(bad.error.startsWith(QStringLiteral("封装 P%1（起始记录 401）")));
    }
    void rawPlaneAndTextVariants_data() {
        QTest::addColumn<int>("plane"); QTest::addColumn<int>("direction");
        for (int plane:{0,1,2,255}) for (int direction:{0,1,2,3,16,17,18,19})
            QTest::newRow(qPrintable(QStringLiteral("%1-%2").arg(plane).arg(direction))) << plane << direction;
    }
    void rawPlaneAndTextVariants() {
        QFETCH(int,plane); QFETCH(int,direction);
        auto body=allPrimitives(); body[45]=char(plane); body[89]=char(direction);
        const auto bytes=library({{1,"ALL",6,body}});
        const auto result=pt::LegacyLibraryReader::parse(bytes); QVERIFY(result.succeeded());
        const auto doc=result.library->entries.first().preview; QVERIFY(doc);
        QCOMPARE(doc->pads.first().planeFlags,plane); QCOMPARE(doc->pads.first().source.byteOffset,6448);
        const auto& text=doc->texts.first(); QCOMPARE(text.direction,direction%4);
        QCOMPARE(text.mirrored,direction>=16); QCOMPARE(text.source.byteOffset,6496);
        QCOMPARE(doc->vias.first().source.byteOffset,6528);
        QCOMPARE(result.library->sourceBytes,bytes);
    }
    void entryLimitIsNotAnInvalidRecord() {
        const auto oversized=pt::LegacyLibraryReader::parse(library({{0,"TOO_BIG",20001,track()}}));
        QVERIFY(oversized.succeeded());
        const auto& error=oversized.library->entries.first().error;
        QVERIFY(error.contains(QStringLiteral("20000")));
        QVERIFY(!error.contains(QStringLiteral("出错记录"))); QVERIFY(!error.contains(QStringLiteral("读取上界")));
        const auto shortLib=pt::LegacyLibraryReader::parse(library({{0,"END",2,track()}}));
        QVERIFY(shortLib.succeeded()); const auto& entry=shortLib.library->entries.first();
        QVERIFY(!entry.preview); QCOMPARE(entry.endRecord,0u);
        QVERIFY(entry.error.contains(QStringLiteral("读取上界 402（字节偏移 0x1920）")));
    }
    void directoryFlagsAndStringOverflowAreVisibleErrors() {
        auto bytes=library({{0,"OWN_TEST",6,allPrimitives()}}); bytes[38]=1;
        auto result=pt::LegacyLibraryReader::parse(bytes); QVERIFY(result.succeeded()); QVERIFY(!result.library->entries[0].preview);
        bytes=library({{0,"OWN_TEST",6,allPrimitives()}}); bytes[6416+3*16+2]=14;
        result=pt::LegacyLibraryReader::parse(bytes); QVERIFY(result.succeeded()); QVERIFY(!result.library->entries[0].preview);
    }
    void enforcesResourceLimits() {
        const auto large=pt::LegacyLibraryReader::parse(QByteArray(8*1024*1024+16,'\0')); QVERIFY(!large.succeeded());
        const auto aggregate=pt::LegacyLibraryReader::parse(library({{0,"A",65534,track()},{1,"B",65534,track()},{2,"C",65534,track()},{3,"D",65534,track()}}));
        QVERIFY(!aggregate.succeeded()); QVERIFY(aggregate.error.contains(QStringLiteral("200000")));
        const auto single=pt::LegacyLibraryReader::parse(library({{0,"A",20001,track()}}));
        QVERIFY(single.succeeded()); QVERIFY(!single.library->entries[0].preview); QVERIFY(single.library->entries[0].error.contains(QStringLiteral("20000")));
    }
    void unallocatedInvalidLengthsAreNotNames_data() {
        QTest::addColumn<int>("length"); QTest::addColumn<int>("retained");
        QTest::newRow("empty") << 0 << 0;
        QTest::newRow("last-valid") << 15 << 1;
        QTest::newRow("over-capacity") << 16 << 0;
        QTest::newRow("byte-max") << 255 << 0;
    }
    void unallocatedInvalidLengthsAreNotNames() {
        QFETCH(int,length); QFETCH(int,retained);
        auto bytes=library({});
        bytes[18]=char(length); bytes.replace(19,15,"ABCDEFGHIJKLMNO"); putWord(bytes,34,3);
        const auto lib=pt::LegacyLibraryReader::parse(bytes).library; QVERIFY(lib);
        QCOMPARE(lib->unallocatedSlots,200); QVERIFY(lib->entries.isEmpty());
        QCOMPARE(lib->retainedNameSlots,retained); QCOMPARE(lib->sourceBytes,bytes);
        QCOMPARE(lib->invalidUnallocatedNameLengths,length>15?1:0);
    }
    void cliAccountsForContinuationsAndUnclaimedRecords() {
        auto body=allPrimitives(); body[3*16+15]='\x82'; body[6*16+15]='\x83';
        const QByteArray gap(16,'\xa5');
        auto bytes=library({{5,"SAME",6,body+gap},{0,"SAME",1,track()+gap}});
        bytes.insert(6416,gap); putWord(bytes,16+5*32+20,402); putWord(bytes,16+20,411);
        bytes[16+17]='\x84';
        QTemporaryDir dir; QVERIFY(dir.isValid()); QFile file(dir.filePath(QStringLiteral("ranges.lib")));
        QVERIFY(file.open(QIODevice::WriteOnly)); QCOMPARE(file.write(bytes),bytes.size()); file.close();
        const auto executable=QStandardPaths::findExecutable(QStringLiteral("pt-library-check"),{QCoreApplication::applicationDirPath()});
        QVERIFY(!executable.isEmpty()); QProcess process; process.start(executable,{file.fileName()});
        QVERIFY(process.waitForFinished(10000)); QCOMPARE(process.exitCode(),0);
        const auto reports=QJsonDocument::fromJson(process.readAllStandardOutput()).array(); QCOMPARE(reports.size(),1);
        const auto report=reports.first().toObject(); QCOMPARE(report["primitives"].toInt(),7);
        const auto ranges=report["data_record_ranges"].toArray(); QCOMPARE(ranges.size(),5);
        const int boundaries[]={401,402,410,411,412,413}, slots1[]={0,6,0,1,0};
        for (int i=0;i<5;++i) {
            const auto range=ranges[i].toObject();
            QCOMPARE(range["first_record"].toInt(),boundaries[i]);
            QCOMPARE(range["end_record"].toInt(),boundaries[i+1]);
            QCOMPARE(range["slot"].toInt(-1),slots1[i]);
            const auto slice=bytes.mid(boundaries[i]*16,(boundaries[i+1]-boundaries[i])*16);
            QCOMPARE(range["sha256"].toString().toLatin1(),QCryptographicHash::hash(slice,QCryptographicHash::Sha256).toHex());
        }
        QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(),bytes);
    }
    void literalSlotNameAndPathAreNotFormatStrings() {
        const auto bytes=library({{5,"P%1%2",1,track()}});
        QTemporaryDir dir; QVERIFY(dir.isValid()); QFile file(dir.filePath(QStringLiteral("test%1.lib")));
        QVERIFY(file.open(QIODevice::WriteOnly)); QCOMPARE(file.write(bytes),bytes.size()); file.close();
        pt::LibraryBrowser browser; QVERIFY(browser.loadLibrary(file.fileName()));
        auto* list=browser.findChild<QListWidget*>(QStringLiteral("libraryEntries"));
        auto* details=browser.findChild<QPlainTextEdit*>(QStringLiteral("libraryDetails"));
        auto* status=browser.findChild<QLabel*>(QStringLiteral("libraryStatus"));
        QVERIFY(list && details && status); QCOMPARE(list->count(),1);
        QCOMPARE(list->item(0)->text(),QStringLiteral("P%1%2  [槽 6]"));
        QVERIFY(details->toPlainText().contains(QStringLiteral("封装：P%1%2\n目录槽：6\n起始记录：401")));
        QVERIFY(status->text().contains(QStringLiteral("test%1.lib")));
        const auto broken=pt::LegacyLibraryReader::parse(library({{5,"P%1%2",1,record(1,99)}}));
        QVERIFY(broken.succeeded());
        QVERIFY(broken.library->entries.first().error.startsWith(QStringLiteral("封装 P%1%2（起始记录 401）")));
    }
    void encodingSummary_data() {
        QTest::addColumn<QByteArray>("a"); QTest::addColumn<QByteArray>("b");
        QTest::addColumn<int>("high"); QTest::addColumn<int>("collisions");
        QTest::newRow("ascii-duplicate") << QByteArray("ABC") << QByteArray("ABC") << 0 << 0;
        QTest::newRow("same-high") << QByteArray::fromHex("82") << QByteArray::fromHex("82") << 2 << 0;
        QTest::newRow("distinct-high") << QByteArray::fromHex("82") << QByteArray::fromHex("83") << 2 << 1;
        QTest::newRow("different-length") << QByteArray::fromHex("82") << QByteArray::fromHex("c3a9") << 3 << 0;
        QTest::newRow("mixed") << QByteArray::fromHex("41c3a9") << QByteArray::fromHex("41e981") << 4 << 1;
        QTest::newRow("different-prefix") << QByteArray::fromHex("4182") << QByteArray::fromHex("6183") << 2 << 0;
        QTest::newRow("full") << QByteArray(15,'\x80') << QByteArray(15,'\xff') << 30 << 1;
    }
    void encodingSummary() {
        QFETCH(QByteArray,a); QFETCH(QByteArray,b); QFETCH(int,high); QFETCH(int,collisions);
        auto body=allPrimitives();
        body.replace(48,16,stringRecord(4,QByteArray::fromHex("c3a9")));
        body.replace(96,16,stringRecord(7,QByteArray(13,'\xff')));
        body[63]='\xff';
        auto bytes=library({{199,a,6,body},{0,b,1,track()}});
        // 无指针目录残留、Pascal 尾部和未引用的数据都不是有效字符串。
        bytes[50]=1; bytes[51]='\x80'; putWord(bytes,66,1);
        bytes+=stringRecord(7,QByteArray(13,'\xff'));
        QTemporaryDir dir; QVERIFY(dir.isValid()); QFile file(dir.filePath(QStringLiteral("混合%1.lib")));
        QVERIFY(file.open(QIODevice::WriteOnly)); QCOMPARE(file.write(bytes),bytes.size()); file.close();
        const auto exe=QStandardPaths::findExecutable(QStringLiteral("pt-library-check"),{QCoreApplication::applicationDirPath()});
        QVERIFY(!exe.isEmpty()); QProcess process; process.start(exe,{file.fileName()});
        QVERIFY(process.waitForFinished(10000)); QCOMPARE(process.exitCode(),0);
        const auto reports=QJsonDocument::fromJson(process.readAllStandardOutput()).array(); QCOMPARE(reports.size(),1);
        const auto summary=reports.first().toObject()["encoding_summary"].toObject();
        QCOMPARE(summary["directory_high_bytes"].toInt(-1),high);
        QCOMPARE(summary["display_collision_groups"].toInt(-1),collisions);
        QCOMPARE(summary["pad_name_high_bytes"].toInt(-1),2);
        QCOMPARE(summary["text_high_bytes"].toInt(-1),13);
        QCOMPARE(summary.size(),4);
        QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(),bytes);
    }
    void diagnosticToolDistinguishesPartialAndInvalidLibraries() {
        QTemporaryDir directory; const auto path=directory.filePath(QStringLiteral("fixture.lib"));
        QFile file(path); QVERIFY(file.open(QIODevice::WriteOnly)); file.write(library({{0,"BAD",1,record(1,99)},{1,"GOOD",1,track()}})); file.close();
        const auto executable=QStandardPaths::findExecutable(QStringLiteral("pt-library-check"),{QCoreApplication::applicationDirPath()}); QVERIFY(!executable.isEmpty());
        QProcess process; process.start(executable,{path});
        QVERIFY(process.waitForFinished(10000)); QCOMPARE(process.exitCode(),2);
        const auto output=QJsonDocument::fromJson(process.readAllStandardOutput()); QVERIFY(output.isArray()); QVERIFY(!output.array().isEmpty());
        const auto report=output.array().first().toObject();
        QCOMPARE(report.value(QStringLiteral("previewable")).toInt(),1); QCOMPARE(report.value(QStringLiteral("problems")).toArray().size(),1);
        QVERIFY(report["data_record_ranges"].isNull());
        const auto summary=report["encoding_summary"].toObject();
        QCOMPARE(summary["directory_high_bytes"].toInt(-1),0);
        QVERIFY(summary["pad_name_high_bytes"].isNull()); QVERIFY(summary["text_high_bytes"].isNull());
        QVERIFY(file.open(QIODevice::WriteOnly)); file.write("invalid"); file.close();
        process.start(executable,{path});
        QVERIFY(process.waitForFinished(10000)); QCOMPARE(process.exitCode(),1);
        const auto invalidOutput=QJsonDocument::fromJson(process.readAllStandardOutput()); QVERIFY(invalidOutput.isArray()); QVERIFY(!invalidOutput.array().isEmpty());
        QVERIFY(invalidOutput.array().first().toObject().contains(QStringLiteral("error")));
        QVERIFY(!invalidOutput.array().first().toObject().contains("encoding_summary"));
    }

    void browserFiltersAndClearsStalePreview() {
        QTemporaryDir directory; const auto path=directory.filePath(QStringLiteral("fixture.lib"));
        const auto bytes=library({{0,"AXIAL_TEST",6,allPrimitives()},{1,"BROKEN",1,record(1,99)}});
        QFile file(path); QVERIFY(file.open(QIODevice::WriteOnly)); file.write(bytes); file.close();
        pt::LibraryBrowser browser; browser.showBrowser(); QVERIFY(QTest::qWaitForWindowExposed(&browser));
        QVERIFY(browser.loadLibrary(path));
        auto* canvas=browser.findChild<pt::BoardCanvas*>(); QVERIFY(canvas->document());
        auto* search=browser.findChild<QLineEdit*>(QStringLiteral("librarySearch"));
        search->setText(QStringLiteral("broken")); QVERIFY(!canvas->document());
        QVERIFY(browser.findChild<QPlainTextEdit*>(QStringLiteral("libraryDetails"))->toPlainText().contains(QStringLiteral("禁止预览")));
        search->setText(QStringLiteral("[")); QVERIFY(!canvas->document());
        search->setText(QStringLiteral("axial")); QVERIFY(canvas->document());
        QVERIFY(browser.findChild<QPlainTextEdit*>(QStringLiteral("libraryDetails"))->isReadOnly());
        QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(),bytes); file.close();
        const auto* currentLibrary=browser.library(); const auto* currentDocument=canvas->document();
        QVERIFY(!browser.loadLibrary(directory.filePath(QStringLiteral("missing.lib"))));
        QCOMPARE(browser.library(),currentLibrary); QCOMPARE(canvas->document(),currentDocument);
        QCOMPARE(search->text(),QStringLiteral("axial"));
        QVERIFY(browser.findChild<QLabel*>(QStringLiteral("libraryStatus"))->text().contains(QStringLiteral("已保留")));
        browser.clearLibrary(); QVERIFY(!canvas->document()); QVERIFY(!browser.library());
    }
    void failedLibraryReplacementPreservesSelectionAndCanRecover_data() {
        QTest::addColumn<bool>("asynchronous");
        QTest::newRow("synchronous") << false;
        QTest::newRow("asynchronous") << true;
    }
    void failedLibraryReplacementPreservesSelectionAndCanRecover() {
        QFETCH(bool,asynchronous);
        QTemporaryDir directory;
        const auto valid=directory.filePath(QStringLiteral("valid.lib"));
        const auto invalid=directory.filePath(QStringLiteral("invalid.lib"));
        const auto replacement=directory.filePath(QStringLiteral("replacement.lib"));
        const auto put=[](const QString& path,const QByteArray& bytes) {
            QFile file(path); if (!file.open(QIODevice::WriteOnly)) return false;
            return file.write(bytes)==bytes.size();
        };
        QVERIFY(put(valid,library({{0,"ALL_TYPES",6,allPrimitives()},{1,"TRACK_ONLY",1,track()}})));
        QVERIFY(put(invalid,"invalid"));
        QVERIFY(put(replacement,library({{0,"REPLACEMENT",1,track()}})));
        pt::LibraryBrowser browser; QVERIFY(browser.loadLibrary(valid));
        auto* search=browser.findChild<QLineEdit*>(QStringLiteral("librarySearch"));
        auto* entries=browser.findChild<QListWidget*>(QStringLiteral("libraryEntries"));
        auto* canvas=browser.findChild<pt::BoardCanvas*>(QStringLiteral("libraryPreview"));
        auto* details=browser.findChild<QPlainTextEdit*>(QStringLiteral("libraryDetails"));
        auto* status=browser.findChild<QLabel*>(QStringLiteral("libraryStatus"));
        search->setText(QStringLiteral("ALL"));
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Pad,0}));
        const auto* oldLibrary=browser.library(); const auto* oldDocument=canvas->document();
        const auto selection=canvas->selection(); const auto oldDetails=details->toPlainText();
        const auto oldRow=entries->currentRow();
        QSignalSpy loaded(&browser,&pt::LibraryBrowser::libraryLoaded);
        const auto load=[&](const QString& path) {
            const auto before=loaded.size();
            if (asynchronous) browser.requestLibrary(path);
            else browser.loadLibrary(path);
            QTRY_COMPARE(loaded.size(),before+1);
        };
        for (const auto& path : {invalid,directory.filePath(QStringLiteral("missing.lib"))}) {
            load(path); QVERIFY(!loaded.last()[0].toBool());
            QCOMPARE(browser.library(),oldLibrary); QCOMPARE(canvas->document(),oldDocument);
            QCOMPARE(canvas->selection(),selection); QCOMPARE(details->toPlainText(),oldDetails);
            QCOMPARE(search->text(),QStringLiteral("ALL")); QCOMPARE(entries->count(),2);
            QCOMPARE(entries->currentRow(),oldRow); QVERIFY(!entries->item(0)->isHidden());
            QVERIFY(entries->item(1)->isHidden()); QVERIFY(!canvas->isHidden());
            QVERIFY(status->text().contains(QStringLiteral("库载入失败")));
            QVERIFY(status->text().contains(QStringLiteral("已保留")));
            QVERIFY(browser.findChild<QPushButton*>(QStringLiteral("libraryOpen"))->isEnabled());
            QVERIFY(browser.findChild<QPushButton*>(QStringLiteral("libraryClose"))->isEnabled());
        }
        load(replacement); QVERIFY(loaded.last()[0].toBool());
        QCOMPARE(browser.library()->filePath,replacement); QCOMPARE(entries->count(),1);
        QVERIFY(search->text().isEmpty()); QVERIFY(!canvas->selection());
        QCOMPARE(canvas->document()->tracks.size(),1);
        QCOMPARE(browser.library()->entries[0].name,QStringLiteral("REPLACEMENT"));
        browser.clearLibrary(); QVERIFY(!browser.library()); QVERIFY(!canvas->document());
    }
    void closingCurrentLibraryDuringReplacementDropsBothAndIgnoresResult() {
        QTemporaryDir directory;
        const auto path=directory.filePath(QStringLiteral("fixture.lib"));
        QFile file(path); QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(library({{0,"OWN_TEST",1,track()}})); file.close();
        pt::LibraryBrowser browser; QVERIFY(browser.loadLibrary(path));
        QSignalSpy loaded(&browser,&pt::LibraryBrowser::libraryLoaded);
        const auto* previous=browser.library();
        browser.requestLibrary(path); QCOMPARE(browser.library(),previous);
        browser.clearLibrary(); QVERIFY(!browser.library());
        QTRY_VERIFY(browser.findChild<QPushButton*>(QStringLiteral("libraryOpen"))->isEnabled());
        QCOMPARE(loaded.size(),0); QVERIFY(!browser.library());
        QVERIFY(!browser.findChild<pt::BoardCanvas*>(QStringLiteral("libraryPreview"))->document());
    }
    void asynchronousCancelCannotRestoreOldLibrary() {
        QTemporaryDir directory; const auto path=directory.filePath(QStringLiteral("fixture.lib"));
        QFile file(path); QVERIFY(file.open(QIODevice::WriteOnly)); file.write(library({{0,"OWN_TEST",1,track()}})); file.close();
        pt::LibraryBrowser browser;
        QSignalSpy loaded(&browser,&pt::LibraryBrowser::libraryLoaded);
        browser.requestLibrary(path); browser.clearLibrary();
        QTRY_VERIFY(browser.findChild<QPushButton*>(QStringLiteral("libraryOpen"))->isEnabled());
        QVERIFY(!browser.library()); QCOMPARE(loaded.size(),0);
        browser.requestLibrary(path); QTRY_COMPARE(loaded.size(),1); QVERIFY(loaded.last()[0].toBool()); QVERIFY(browser.library());
    }
    void dialogKeyboardStaysLocalAndEscapeClearsSelection() {
        QTemporaryDir directory;
        QFile pcb(directory.filePath(QStringLiteral("board.pcb"))); QVERIFY(pcb.open(QIODevice::WriteOnly));
        pcb.write("PCB FILE 4\nCOMP\nU1\nDIP\nV\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2\nCP\n0 0 60 60 1 20 1 13\n1\nENDCOMP\nENDPCB\n"); pcb.close();
        QFile lib(directory.filePath(QStringLiteral("fixture.lib"))); QVERIFY(lib.open(QIODevice::WriteOnly)); lib.write(library({{0,"OWN_TEST",6,allPrimitives()}})); lib.close();
        pt::MainWindow window; window.show(); QVERIFY(QTest::qWaitForWindowExposed(&window)); QVERIFY(window.inspectFile(pcb.fileName()));
        auto* browser=window.findChild<pt::LibraryBrowser*>(); QVERIFY(browser->loadLibrary(lib.fileName())); browser->showBrowser();
        QVERIFY(QTest::qWaitForWindowExposed(browser)); QVERIFY(QTest::qWaitForWindowActive(browser));
        auto* preview=browser->findChild<pt::BoardCanvas*>();
        QTest::mouseClick(preview,Qt::LeftButton,Qt::NoModifier,preview->boardToScreen({100,200}).toPoint());
        QVERIFY(preview->selection());
        QVERIFY(browser->findChild<QPlainTextEdit*>(QStringLiteral("libraryDetails"))->toPlainText().contains(QStringLiteral("源文件字节偏移")));
        QTest::keyClick(preview,Qt::Key_F,Qt::ControlModifier);
        auto* search=browser->findChild<QLineEdit*>(QStringLiteral("librarySearch")); QTRY_VERIFY(search->hasFocus());
        QTest::keyClicks(search,"own"); QVERIFY(preview->selection());
        preview->setFocus(); QTest::keyClick(preview,Qt::Key_Escape);
        QVERIFY(!preview->selection()); QVERIFY(browser->isVisible());
        QTest::keyClick(preview,Qt::Key_Escape); QTRY_VERIFY(!browser->isVisible());
    }

    void libraryPreviewCannotInvokeBoardEditing() {
        QTemporaryDir directory;
        QFile pcb(directory.filePath(QStringLiteral("board.pcb"))); QVERIFY(pcb.open(QIODevice::WriteOnly));
        pcb.write("PCB FILE 4\nFT\n0 0 100 100 10 1\nENDPCB\n"); pcb.close();
        QFile lib(directory.filePath(QStringLiteral("fixture.lib"))); QVERIFY(lib.open(QIODevice::WriteOnly));
        lib.write(library({{0,"OWN_TEST",1,track()}})); lib.close();
        pt::MainWindow window; window.show(); window.activateWindow(); QVERIFY(QTest::qWaitForWindowActive(&window));
        QVERIFY(window.inspectFile(pcb.fileName())); auto* main=window.findChild<pt::BoardCanvas*>(QStringLiteral("boardCanvas"));
        QVERIFY(main->focusPrimitive({pt::PrimitiveKind::Track,0})); QVERIFY(window.moveSelectedTrack({10,20}));
        QVERIFY(main->focusPrimitive({pt::PrimitiveKind::Track,0}));
        auto* browser=window.findChild<pt::LibraryBrowser*>(); QVERIFY(browser->loadLibrary(lib.fileName())); browser->showBrowser();
        QVERIFY(QTest::qWaitForWindowActive(browser)); auto* preview=browser->findChild<pt::BoardCanvas*>();
        QVERIFY(!preview->document()->sourceContext.isEmpty()); QVERIFY(preview->focusPrimitive({pt::PrimitiveKind::Track,0}));
        preview->setFocus(); QTRY_COMPARE(QApplication::focusWidget(),preview);
        const auto original=window.editSession().document(); const auto libraryStart=preview->document()->tracks[0].start;
        QVERIFY(!window.findChild<QAction*>(QStringLiteral("move.track"))->isEnabled());
        QVERIFY(!window.findChild<QAction*>(QStringLiteral("delete.track"))->isEnabled());
        QVERIFY(!window.findChild<QAction*>(QStringLiteral("edit.undo"))->isEnabled());
        QVERIFY(!window.deleteSelectedTrack()); QVERIFY(!window.moveSelectedTrack({100,100}));
        QTest::keyClick(preview,Qt::Key_Delete); QTest::keyClick(preview,Qt::Key_Z,Qt::ControlModifier);
        QTest::keyClick(preview,Qt::Key_Y,Qt::ControlModifier);
        QCOMPARE(window.editSession().document(),original); QCOMPARE(preview->document()->tracks[0].start,libraryStart);
        browser->hide(); window.activateWindow(); main->setFocus(); QTRY_COMPARE(QApplication::focusWidget(),main);
        QVERIFY(window.findChild<QAction*>(QStringLiteral("edit.undo"))->isEnabled());
        window.findChild<QAction*>(QStringLiteral("edit.undo"))->trigger(); QVERIFY(!window.editSession().dirty());
    }

    void browsingLibraryCannotReplaceMainBoard() {
        QTemporaryDir directory;
        QFile pcb(directory.filePath(QStringLiteral("board.pcb"))); QVERIFY(pcb.open(QIODevice::WriteOnly)); pcb.write("PCB FILE 4\nENDPCB\n"); pcb.close();
        QFile lib(directory.filePath(QStringLiteral("fixture.lib"))); QVERIFY(lib.open(QIODevice::WriteOnly)); lib.write(library({{0,"OWN_TEST",1,track()}})); lib.close();
        pt::MainWindow window; window.show(); QVERIFY(QTest::qWaitForWindowExposed(&window)); QVERIFY(window.inspectFile(pcb.fileName()));
        auto* board=window.findChild<pt::BoardCanvas*>(); const auto* original=board->document();
        window.activateWindow(); QVERIFY(QTest::qWaitForWindowActive(&window));
        QSignalSpy commands(&window,&pt::MainWindow::commandInvoked);
        board->setFocus(); QTest::keyClick(board,Qt::Key_L);
        auto* menu=window.findChild<QMenu*>(QStringLiteral("menu.L")); QTRY_VERIFY(menu->isVisible());
        QTest::keyClick(menu,Qt::Key_B);
        auto* browser=window.findChild<pt::LibraryBrowser*>(); QTRY_VERIFY(browser->isVisible());
        QVERIFY(!commands.isEmpty()); QCOMPARE(commands.last().at(0).toString(),QStringLiteral("library.browse"));
        browser->hide(); window.activateWindow(); QVERIFY(QTest::qWaitForWindowActive(&window));
        board->setFocus(); QTest::keyClick(board,Qt::Key_L,Qt::ControlModifier); QTRY_VERIFY(browser->isVisible());
        QCOMPARE(commands.last().at(0).toString(),QStringLiteral("library.browse"));
        QVERIFY(browser->loadLibrary(lib.fileName()));
        QCOMPARE(board->document(),original); QCOMPARE(board->document()->primitiveCount(),0);
        QVERIFY(!window.findChild<QAction*>(QStringLiteral("place.component"))->isEnabled());
        QVERIFY(!window.findChild<QAction*>(QStringLiteral("file.save"))->isEnabled());
        window.findChild<QAction*>(QStringLiteral("file.close"))->trigger(); QVERIFY(browser->library());
        browser->clearLibrary(); QVERIFY(!board->document());
    }
};
QTEST_MAIN(LibraryTests)
#include "LibraryTests.moc"

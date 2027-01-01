#include "application/StudioBoard.h"
#include "application/PadProfiles.h"
#include "application/StudioDefaults.h"
#include "application/StudioMacros.h"
#include "ui/StudioViewport.h"
#include "application/NetlistMapping.h"
#include "io/LegacyNetlistReader.h"
#include "io/StudioOutput.h"
#include "io/StudioApertures.h"
#include "io/StudioEdif.h"
#include "io/StudioV3.h"
#include "io/StudioPadsBoard.h"
#include "io/LegacyLibraryReader.h"
#include <QtEndian>

#include <QLineF>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest/QTest>

class StudioTests final : public QObject {
    Q_OBJECT
private slots:
    void oldLibraryConversion() {
        QByteArray source(207*12,'\0');
        const auto row=[&](int index,std::initializer_list<int> values) {
            int offset=index*12;
            for (int n : values) { qToLittleEndian(quint16(n),source.data()+offset); offset+=2; }
        };
        row(199,{0,0,0,0,200,7});
        source.replace(199*12,8,"PART8   ");
        row(200,{20,-20,55,21,2,13});
        row(201,{20,-35,7,278,3,13});
        row(202,{20,200,800,288,4,6});
        row(203,{20,240,600,10,7,13});
        row(204,{32,-200,700,500,-40,7});
        row(205,{50,11,12,8,1,7});
        row(206,{0,0,0,0,0,3});
        source.replace(206*12+2,3,"A B");
        const auto output=pt::convertLib3(source,true);
        QVERIFY2(output.error.isEmpty(),qPrintable(output.error));
        const auto parsed=pt::LegacyLibraryReader::parse(output.bytes);
        QVERIFY(parsed.succeeded());
        QCOMPARE(parsed.library->entries.size(),1);
        const auto& item=parsed.library->entries.first();
        QCOMPARE(item.name,QStringLiteral("PART8"));
        QCOMPARE(item.primitiveCount,6);
        QVERIFY(item.preview && item.endRecord==item.limitRecord);
        const auto& pads=item.preview->pads;
        QCOMPARE(pads.size(),4);
        QCOMPARE(pads[0].width,70); QCOMPARE(pads[0].height,120); QCOMPARE(pads[0].shape,4);
        QCOMPARE(pads[1].width,120); QCOMPARE(pads[1].height,40); QCOMPARE(pads[1].shape,2); QCOMPARE(pads[1].drill,27);
        QCOMPARE(pads[2].width,500); QCOMPARE(pads[2].height,80); QCOMPARE(pads[2].layer,6); QCOMPARE(pads[2].drill,0);
        QCOMPARE(pads[3].width,50); QCOMPARE(pads[3].shape,2); QCOMPARE(pads[3].drill,28);
        QCOMPARE(item.preview->tracks.first().start,QPointF(-200,700));
        QCOMPARE(item.preview->tracks.first().width,50);
        QCOMPARE(item.preview->texts.first().value,QStringLiteral("A B"));
        QCOMPARE(item.preview->texts.first().height,96);
        const auto valid=source;
        const auto rejects=[&](int at,std::initializer_list<int> values) {
            source=valid; row(at,values);
            if (at==199) source.replace(199*12,8,"PART8   ");
            const auto result=pt::convertLib3(source);
            QVERIFY(!result.error.isEmpty() && result.bytes.isEmpty());
        };
        rejects(199,{65,0,0,0,199,7});
        rejects(199,{65,0,0,0,200,8});
        rejects(199,{65,0,0,0,200,6});
        rejects(204,{9}); rejects(204,{11,0,0,50,16,7}); rejects(204,{15,0,0,10,10,257});
        rejects(202,{20,0,0,30,1,13}); rejects(200,{20,0,0,24,1,13});
        rejects(206,{0,0,0,0,0,9}); rejects(206,{0,65,66,0,0,1});
        QVERIFY(!pt::convertLib3(valid.chopped(1)).error.isEmpty());
        QVERIFY(!pt::convertLib3(valid+QByteArray(12,'\0')).error.isEmpty());
        QVERIFY(!pt::convertLib3(output.bytes).error.isEmpty());
    }
    void oldPcbConversion() {
        const QByteArray source="4\n20 250 276 350 1 141 0\n30 -20 110 15 70 1 0\n"
            "20 90 7 150 0 13 0\n11 150 80 300 13 7 0\n1\nNOTE\n5 25 -45 7\n2 0 0 0 0\n"
            "1\nU2\nDIP8\nAMP\n100 800 200 900 1 1 155 265\n\x1a";
        const auto result=pt::convertPcb3(source,{true,true,false});
        QVERIFY2(result.error.isEmpty(),qPrintable(result.error));
        QCOMPARE(result.bytes,QByteArray("PCB FILE 4\r\nCOMP\r\nU2\r\nDIP8\r\nAMP\r\n 100 920 60 0 10 7\r\n"
            " 100 1000 60 0 10 7\r\n155 265 2 1 2\r\nCP\r\n250 350 120 50 4 30 1 13\r\n1\r\nENDCOMP\r\n"
            "FS\r\n25 -45 60 2 10 7\r\nNOTE\r\nFT\r\n-20 15 110 70 12 1\r\nFV\r\n90 150 40 26\r\n"
            "FA\r\n150 300 80 13 10 7\r\nENDPCB\r\n"));
        QCOMPARE(pt::convertPcb3("0\r\n0\r\n0\r\n").bytes,QByteArray("PCB FILE 4\r\nENDPCB\r\n"));
        QVERIFY(pt::convertPcb3(source).bytes.contains("250 350 50 50 1 30 1 13"));
        const auto noNewline=source.left(source.size()-4);
        QVERIFY(pt::convertPcb3(noNewline).bytes.contains("155 2 1 1 2\r\n"));
        const QList<QByteArray> errors={source.left(source.lastIndexOf("265")),source+"X",result.bytes,
            QByteArray(source).replace("141 0","13 0"),QByteArray(source).replace("141 0","141 9"),
            QByteArray(source).replace("276","24"),QByteArray(source).replace("1 1 155","1 2 155"),
            QByteArray(source).replace("NOTE","BAD\rDATA"),QByteArray(source).replace("2 0 0 0 0","2 0 1 0 0"),
            "1\n9 10 20 30 40 1 0\n0\n0\n","1\n20 0 10 0 1 141 0\n0\n0\n",
            "1\n15 0 0 1 2 1 0\n0\n0\n","1\n30 0 32768 1 2 1 0\n0\n0\n","-1\n0\n0\n"};
        for (const auto& bad : errors) {
            const auto rejected=pt::convertPcb3(bad);
            QVERIFY2(!rejected.error.isEmpty() && rejected.bytes.isEmpty(),bad.constData());
        }
    }
    void newBoardTrackUndoRedoAndSavedBranch() {
        pt::StudioSession session;
        const QByteArray empty =
            "PCB FILE 4\r\n"
            "FT\r\n0 0 3000 0 8 11 0\r\n"
            "FT\r\n3000 0 3000 2000 8 11 0\r\n"
            "FT\r\n3000 2000 0 2000 8 11 0\r\n"
            "FT\r\n0 2000 0 0 8 11 0\r\n"
            "ENDPCB\r\n";
        QCOMPARE(session.document().encode(), empty);
        QVERIFY(!session.dirty());
        QVERIFY(session.addTrack({100, 200}, {500, 200}, 12, 1));
        QVERIFY(session.addTrack({600, 900}, {600, 400}, 20, 6));
        QVERIFY(session.dirty());
        const QByteArray expected =
            "PCB FILE 4\r\n"
            "FT\r\n0 0 3000 0 8 11 0\r\n"
            "FT\r\n3000 0 3000 2000 8 11 0\r\n"
            "FT\r\n3000 2000 0 2000 8 11 0\r\n"
            "FT\r\n0 2000 0 0 8 11 0\r\n"
            "FT\r\n100 200 500 200 12 1\r\n"
            "FT\r\n600 900 600 400 20 6\r\n"
            "ENDPCB\r\n";
        const auto savedBranch = session.document().encode();
        QCOMPARE(savedBranch, expected);
        QVERIFY(!pt::StudioDocument::decode(expected + "FT\r\n100 100 200 200 12 1 0\r\n").has_value());
        QVERIFY(session.undo());
        QVERIFY(session.dirty());
        QVERIFY(session.redo());
        QCOMPARE(session.document().encode(), savedBranch);
        session.markSaved();
        QVERIFY(!session.dirty());
        QVERIFY(session.undo());
        QVERIFY(session.dirty());
        QVERIFY(session.addTrack({200, 300}, {400, 300}, 8, 1));
        QVERIFY(session.dirty());
        QVERIFY(!session.canRedo());
        QVERIFY(session.document().validate().isEmpty());
    }

    void rejectsUnsafeGeometryAndNoncanonicalInput() {
        pt::StudioSession session;
        const auto revision = session.revision();
        QVERIFY(!session.addTrack({100, 100}, {100, 100}, 12, 1));
        QVERIFY(!session.addTrack({5, 100}, {300, 100}, 12, 1));
        QVERIFY(!session.addTrack({100, 100}, {300, 100}, 12, 11));
        QCOMPARE(session.revision(), revision);
        auto bytes = session.document().encode();
        bytes.replace("\r\n", "\n");
        QVERIFY(!pt::StudioDocument::decode(bytes).has_value());
        QVERIFY(!session.load(bytes));
        QCOMPARE(session.revision(), revision);
        QVERIFY(!session.dirty());
    }

    void projectNetworkSnapshot() {
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500}));
        const auto net = pt::LegacyNetlistReader::parse("(\nSIG\nR1-1\nR1-2\n)\n");
        QVERIFY(net.succeeded());
        const auto first = s.snapshot();
        QVERIFY(first);
        QCOMPARE(first->workingRevision,s.revision());
        QCOMPARE(pt::mapNetlist(*net.netlist,first.get()).resolved,2);
        QVERIFY(s.editPart(1,pt::PartAction::Move,{800,700}));
        QCOMPARE(s.snapshot()->pads.first().center,QPointF(800,700));
        QCOMPARE(first->pads.first().center,QPointF(500,500));
        QVERIFY(s.editPart(1,pt::PartAction::Remove));
        QCOMPARE(pt::mapNetlist(*net.netlist,s.snapshot().get()).missing,2);
        QVERIFY(s.undo());
        const auto bad = pt::LegacyNetlistReader::parse("(\nSIG\nR1-1\nR1-2\n)\n(\nGND\nR1-1\n)\n");
        QVERIFY(bad.succeeded());
        const auto conflict = pt::mapNetlist(*bad.netlist,s.snapshot().get());
        QCOMPARE(conflict.conflicting,2);
        QCOMPARE(conflict.nets.first().uniquePads.size(),1);
        QVERIFY(!s.document().encode().contains("NETDEF"));
    }

    void dxfDraft() {
        pt::StudioSession s;
        QVERIFY(s.addTrack({100,100},{1100,100},12,1));
        QVERIFY(s.addText({{1000,800},QStringLiteral("TEST"),60,1,8,8,true}));
        QVERIFY(s.addPad({{200,500},100,0,false,0,50,1,6}));
        const auto board=s.snapshot();
        const auto bytes=pt::dxfOutput(*board,true).bytes;
        QVERIFY(bytes.contains("$INSUNITS\r\n70\r\n4\r\n"));
        QVERIFY(bytes.contains("8\r\nT\r\n100\r\nAcDbLine\r\n10\r\n2.5400000"));
        QVERIFY(bytes.contains("8\r\nM\r\n100\r\nAcDbText"));
        QVERIFY(bytes.contains("50\r\n270\r\n71\r\n2\r\n"));
        QCOMPARE(bytes.count("\r\nARC\r\n"),4);
        QVERIFY(pt::dxfOutput(*board,false).bytes.contains("$INSUNITS\r\n70\r\n1\r\n"));
    }

    void positiveGerberLayers() {
        pt::StudioSession s;
        QVERIFY(s.addTrack({100,100},{1100,100},12,1));
        QVERIFY(s.addHole({100,600},50,20,true));
        QVERIFY(s.addPad({{1000,600},100,0,false,0,50,2,6}));
        QVERIFY(s.addZone({500,800},{601,851},1));
        QVERIFY(s.addArc({{1000,1000},100,1,12,1}));
        const auto board=s.snapshot();
        const auto top=pt::gerberOutput(*board,1,true);
        QVERIFY(top.bytes.contains("%FSLAX46Y46*%\r\n%MOMM*%"));
        QVERIFY(top.bytes.contains("R,2.565400X1.295400*%"));
        QVERIFY(top.bytes.contains("X13982700Y20967700D03*"));
        QVERIFY(top.bytes.contains("X2540000Y2540000D02*\r\nX27940000Y2540000D01*"));
        QVERIFY(top.bytes.contains("X25400000Y27940000I-2540000J0D01*"));
        QCOMPARE(top.bytes.count("D03*"),2);
        auto bottom=pt::gerberOutput(*board,6,false);
        QVERIFY(bottom.bytes.contains("R,0.100000X0.050000*%"));
        QCOMPARE(bottom.bytes.count("D03*"),2);
        QVERIFY(!bottom.bytes.contains("D01*"));
        QCOMPARE(pt::gerberOutput(*board,11,true).bytes.count("D01*"),4);
        QVERIFY(pt::gerberOutput(*board,9,true).bytes.isEmpty());
        QVERIFY(s.addText({{100,100},QStringLiteral("A"),60,0,8,1}));
        QVERIFY(pt::gerberOutput(*s.snapshot(),1,true).bytes.isEmpty());
    }

    void placementDefaultsRoundTrip() {
        pt::StudioDefaults values{37,24,90,30,18,125,8};
        const auto bytes = values.encode();
        const auto parsed = pt::StudioDefaults::decode(bytes);
        QVERIFY(parsed);
        QCOMPARE(parsed->encode(),bytes);
        QCOMPARE(parsed->textHeight,125);
        QCOMPARE(parsed->arc,18);
        QVERIFY(!pt::StudioDefaults::decode(QByteArray(bytes).replace("18", "18.5")));
        QVERIFY(!pt::StudioDefaults::decode(QByteArray(bytes).replace("arc", "unknown")));
        QVERIFY(!pt::StudioDefaults::decode(QByteArray(bytes).replace("30", "90")));
        QVERIFY(!pt::StudioDefaults::decode(bytes + QByteArray(4096, ' ')));
        values.drill = values.outer;
        QVERIFY(values.encode().isEmpty());
        QVERIFY(pt::StudioDefaults::decode(pt::StudioDefaults{}.encode()));
    }

    void originalPadsSilkscreen() {
        const QByteArray input="!PADS-POWERPCB-V3.5-MILS!\n*PCB*\nORIGIN -150 20\n*TEXT*\n100 200 90 1 100 10 M\nA  B\n"
            "-20 30 270 2 90 12 N\nENDPCB\n*END*\n";
        const QByteArray dat="1 BottomOverlay\n2 TopOverlay\n";
        const auto result=pt::convertPadsBoard(input,dat,true);
        QVERIFY2(result.error.isEmpty(),qPrintable(result.error));
        QCOMPARE(result.bytes,QByteArray("PCB FILE 4\r\nFS\r\n-50 220 100 17 10 8\r\nA  B\r\nFS\r\n-170 50 90 3 12 7\r\nENDPCB\r\nENDPCB\r\n"));
        QVERIFY(pt::convertPadsBoard(input,dat).bytes.isEmpty());
        QVERIFY(pt::convertPadsBoard(input,"1 TopLayer\n2 TopOverlay\n",true).bytes.isEmpty());
        for (const auto& replacement : {"", "*END*", "  ", "x\ty", "汉字"})
            QVERIFY(pt::convertPadsBoard(QByteArray(input).replace("A  B",replacement),dat,true).bytes.isEmpty());
        const QList<QByteArray> bad={input.chopped(6),QByteArray(input).replace("90 1 100","45 1 100"),
            QByteArray(input).replace("100 10 M","100 101 M"),QByteArray(input).replace("10 M","10 X"),
            QByteArray(input).replace("90 1 100","90 5 100"),QByteArray(input).replace("*TEXT*","*TEXT*\n*END*")};
        for (const auto& bytes : bad) QVERIFY(pt::convertPadsBoard(bytes,dat,true).bytes.isEmpty());
    }
    void padsPlacedPartsAndPins() {
        const QByteArray input="!PADS-PCB-V3.5-MILS!\n*PCB*\nREFNAMESIZE 60 10\n*LINES*\nL LINES 0 0 1 0\nOPEN 2 10 0\n0 0\n0 10\n"
            "*PARTDECAL*\nAX 0 0 0 0 0 1 2 2 0\nOPEN 2 8 0\n-20 60\n220 60\nT-50 10 0 0\nT200 35 0 0\n"
            "PAD 2 1\n0 60 R 0\nPAD 1 3\n-2 80 S 30\n-1 80 S 30\n0 80 S 30\n"
            "*PARTTYPE*\nRES AX R 0 0 0\n*PART*\nR1 RES 400 350 90 G N 0 0 0 0\n*ROUTE*\n*SIGNAL* N 12\n"
            "R1.1 R1.2 R\n390 300 T2\n365 550 T31\n*END*\n";
        const auto convert=[](const QByteArray& data) { return pt::convertPadsBoard(data,"0 TopOverlay\n1 TopLayer\n2 BottomLayer\n",true); };
        const auto result=convert(input);
        QVERIFY2(result.error.isEmpty(),qPrintable(result.error));
        QCOMPARE(result.bytes,QByteArray("PCB FILE 4\r\nFT\r\n390 300 365 550 12 6 0\r\nCOMP\r\nR1\r\nRES\r\n\r\n445 350 45 1 10 7\r\n"
            "400 350 45 1 10 7\r\n400 350 1 1 2\r\nCT\r\n340 330 340 570 8 7 1\r\nCP\r\n390 300 80 80 2 30 1 13\r\n1\r\n"
            "CP\r\n365 550 60 60 1 0 1 6\r\n2\r\nENDCOMP\r\nFT\r\n0 0 0 10 10 7 1\r\nENDPCB\r\n"));
        const auto alt=QByteArray(input).replace("*PARTTYPE*", "BX 0 0 0 0 0 0 2 2 0\nT-50 10 0 0\nT200 35 0 0\nPAD 1 1\n0 90 S 0\nPAD 2 1\n0 60 R 0\n*PARTTYPE*")
            .replace("RES AX R 0 0 0", "RES AX:BX R 1 0 0\nG 1 2\n1.0.I 2.0.O").replace("G N 0 0 0 0", "G N 0 0 0 1");
        const auto selected=convert(alt);
        QVERIFY2(selected.error.isEmpty(),qPrintable(selected.error));
        QVERIFY(selected.bytes.contains("CP\r\n390 300 90 90 2 0 1 6"));
        QVERIFY(!selected.bytes.contains("CT\r\n"));
        QVERIFY(selected.summary.contains("非首选 1"));
        for (const auto& change : QList<QPair<QByteArray,QByteArray>>{{"1.0.I","3.0.I"},{"AX:BX","AX:CX"},{"1.0.I","2.0.I"},
            {"G N 0 0 0 1","G N 0 0 0 2"},{"0 90 S 0","-2 90 S 0"},{"G 1 2","G 1 3"},{"2.0.O","2.0.X"}})
            QVERIFY2(convert(QByteArray(alt).replace(change.first,change.second)).bytes.isEmpty(),change.first.constData());
        const auto mirrored=convert(input.left(input.indexOf("*ROUTE*")).replace("90 G N","0 G M")+"*END*\n");
        QVERIFY(mirrored.summary.contains("丝印线不镜像"));
        QVERIFY(mirrored.bytes.contains("CT\r\n380 410 620 410 8 7 1\r\nCP\r\n450 360 80 80 2 30 1 13"));
        for (const auto& change : QList<QPair<QByteArray,QByteArray>>{{"R1.2","R1.3"},{"365 550","365 549"},{"T2\n","T1\n"},
            {"PAD 2 1","PAD 1 1"},{"-1 80 S","-1 70 S"},{"0 60 R 0","0 60 R 20"},{"T200 35","T-50 10"},
            {"RES AX R","RES BAD R"},{"90 G N","45 G N"},{"REFNAMESIZE 60 10","ORIGIN 0 0"},{"0 0 0 0\n*ROUTE*","0 0 0 0\nR1 RES 400 500 0 G N 0 0 0 0\n*ROUTE*"}})
            QVERIFY2(convert(QByteArray(input).replace(change.first,change.second)).bytes.isEmpty(),change.first.constData());
    }
    void originalPadsPhysicalRoutes() {
        const QByteArray asc="!PADS-POWERPCB-V3.5-MILS!\n*PCB*\nORIGIN 10 -5\n*LINES*\nL LINES 100 20 1 0\n"
            "OPEN 2 12 1\n10 10\n50 50\n*ROUTE*\n*SIGNAL* SIG 15\nU1.1 J1.A R\n0 0 T2\n100 0\n100 500 T31\n"
            "*SIGNAL* REF 18\nU1.2 J1.B P\n0 10 T1 20\n50 200 T31\n*END*\n";
        const QByteArray dat="1 TopLayer\n2 BottomLayer\n";
        const auto convert=[&](const QByteArray& data) { return pt::convertPadsBoard(data,dat,true); };
        const auto result=convert(asc);
        QVERIFY2(result.error.isEmpty(),qPrintable(result.error));
        QCOMPARE(result.bytes,QByteArray("PCB FILE 4\r\nFT\r\n10 -5 110 -5 15 6 0\r\nFT\r\n110 -5 110 495 15 6 0\r\n"
            "FT\r\n10 5 60 195 20 1 0\r\nFT\r\n120 25 160 65 12 1 1\r\nENDPCB\r\n"));
        const QList<QByteArray> bad={QByteArray(asc).replace("T2\n","T4\n"),QByteArray(asc).replace("100 0\n","100 0 T1 20\n"),
            QByteArray(asc).replace("T31","T0"),QByteArray(asc).replace("J1.B","J1.A"),QByteArray(asc).replace("J1.A R","J1.A 0"),
            QByteArray(asc).replace("REF 18","SIG 18"),QByteArray(asc).replace("100 500 T31","100 0 T31"),
            QByteArray(asc).replace("50 200 T31","1000000 200 T31"),asc+"*END*\n",asc.chopped(7)};
        for (const auto& data : bad) QVERIFY2(convert(data).bytes.isEmpty(),data.constData());
    }
    void originalPadsGeometry() {
        const QByteArray asc="!PADS-POWERPCB-V3.5-MILS!\n*PCB*\nORIGIN -20 100\n*LINES*\nL LINES 10 -32 2 0\n"
            "OPEN 2 12 2\n5 0\n20 100\nCIRCLE 2 8 2\n-20 20\n20 -20\n*END*\n";
        const QByteArray dat="2 BottomLayer\n";
        const auto out=pt::convertPadsBoard(asc,dat,true);
        QVERIFY2(out.error.isEmpty(),qPrintable(out.error));
        QCOMPARE(out.bytes,QByteArray("PCB FILE 4\r\nFT\r\n-5 68 10 168 12 6 1\r\nFA\r\n-10 68 20 15 8 6\r\nENDPCB\r\n"));
        QVERIFY(!pt::convertPadsBoard(asc,dat).error.isEmpty());
        for (const auto& row : {"-20 19","-20 18","-20 -20 45","20 -20"})
            QVERIFY(!pt::convertPadsBoard(QByteArray(asc).replace("\n-20 20\n",QByteArray("\n")+row+"\n"),dat,true).error.isEmpty());
        QVERIFY(!pt::convertPadsBoard(QByteArray(asc).replace("10 -32","10 1000000"),dat,true).error.isEmpty());
        QVERIFY(!pt::convertPadsBoard(QByteArray(asc).replace("ORIGIN","UNKNOWN"),dat,true).error.isEmpty());
    }
    void padsDrawingImport() {
        const QByteArray asc="!PADS-POWERPCB-V3.5-MILS!\n*LINES*\n*REMARK* header\nB BOARD 0 0 1 0\n"
            "CLOSED 4 8 21\n-100 0\n300 0\n300 600\n-100 600\nA LINES 0 0 1 0\nOPEN 2 15 4\n30 120\n50 240\n*END*\n";
        const QByteArray dat="21 BoardLayer\n4 midlayer2\n";
        const auto result=pt::convertPadsBoard(asc+"\x1a",dat);
        QVERIFY2(result.error.isEmpty(),qPrintable(result.error));
        QCOMPARE(result.bytes,QByteArray("PCB FILE 4\r\nFT\r\n-100 0 300 0 8 11\r\nFT\r\n300 0 300 600 8 11\r\n"
            "FT\r\n300 600 -100 600 8 11\r\nFT\r\n-100 600 -100 0 8 11\r\nFT\r\n30 120 50 240 15 3\r\nENDPCB\r\n"));
        const QList<QByteArray> invalid={asc.chopped(6),asc+"*PART*\n",asc+"\x1a?",QByteArray(asc).replace("MILS","METRIC"),
            QByteArray(asc).replace("30 120","30.5 120"),QByteArray(asc).replace("50 240","30 120"),
            QByteArray(asc).replace("30 120","30 120 0 90"),QByteArray(asc).replace("300 600","-200 200"),
            QByteArray(asc).replace("BOARD 0","BOARD 1"),QByteArray(asc).replace("CLOSED","OPEN"),
            QByteArray(asc).replace("*END*","*ROUTE*\n*END*"),QByteArray(asc).replace("OPEN 2","OPEN 3")};
        for (const auto& bad : invalid) {
            const auto denied=pt::convertPadsBoard(bad,dat);
            QVERIFY2(denied.bytes.isEmpty() && !denied.error.isEmpty(),bad.constData());
        }
        const QList<QByteArray> maps={"","4 TopLayer",dat+"4 TopLayer",dat+"31 MidLayer3",dat+"2 BadLayer",
            "21 TopLayer\n4 BottomLayer","21 BoardLayer\n4 GroundLayer"};
        for (const auto& map : maps) QVERIFY(pt::convertPadsBoard(asc,map).bytes.isEmpty());
    }
    void padsRoutedNetlist() {
        const QByteArray src="*PARTTYPE*\nR10K RES R 0 0 0\n*PART*\nR2 R10K 0 0 0 0 N 0 0 0 0\nR1 R10K 50 100 0 0 N 0 0 0 0\n"
            "*ROUTE*\n*SIGNAL* A 12\nR2.1 R1.1 R\n0 0 T1 12\n50 0\n50 100 T31\nR1.1 R2.2 P\n50 100 T2\n80 90 T31\n*END*\n";
        const auto convert=[](const QByteArray& data) { return pt::importNet(data,{},pt::NetSource::Pads2Net); };
        const auto net=convert(src);
        QVERIFY2(net.error.isEmpty(),qPrintable(net.error));
        QCOMPARE(net.bytes,QByteArray("[\r\nR1\r\nRES\r\nR10K\r\n\r\n\r\n\r\n]\r\n[\r\nR2\r\nRES\r\nR10K\r\n\r\n\r\n\r\n]\r\n(\r\nA\r\nR2-1\r\nR1-1\r\nR2-2\r\n)\r\n"));
        QVERIFY(!pt::importNet(src,{},pt::NetSource::Pads).error.isEmpty());
        const QByteArray graphics="!PADS-POWERPCB-V3.5-MILS!\n*PCB*\nREFNAMESIZE 60 10\n*TEXT*\n50 60 0 7 10 1 N\n*PARTTYPE*\n"
            "*LINES*\nL LINES 0 0 1 0\nOPEN 2 10 0\n10 20\n10 90\n*PARTDECAL*\nRES 0 0 0 0 0 0 1 1 0\nT0 0 0 0\nPAD 1 1\n-2 60 R 0\n";
        QVERIFY(!convert(graphics+src).error.isEmpty());
        const auto complete=QByteArray(graphics).replace("1 1 0\nT0", "2 2 0\nT0").replace("PAD 1 1\n-2 60 R 0", "T100 0 0 0\nPAD 1 1\n-2 60 R 0\nPAD 2 1\n-2 60 R 0");
        const auto full=convert(complete+src);
        QCOMPARE(full.bytes,net.bytes);
        QVERIFY(full.summary.contains("跳过 4 个板图段"));
        QVERIFY(!pt::importNet(graphics+src,{},pt::NetSource::Pads).error.isEmpty());
        QVERIFY(!convert(graphics+"*ROUTE*\n"+src).error.isEmpty());
        QVERIFY(!convert(graphics+"*PCB*\n"+src).error.isEmpty());
        QVERIFY(!convert(graphics+"*UNKNOWN*\n"+src).error.isEmpty());
        QVERIFY(!convert(QByteArray(graphics).replace("1 1 0\nT0","1 1 1\nT0")+src).error.isEmpty());
        const auto gates=QByteArray(src).replace("RES R 0 0 0","RES:ALT R 1 0 0\nG 0 2\n1.0.I\n2.0.O")
            .replace("R1 R10K 50 100 0 0 N 0 0 0 0", "R1 R10K 50 100 0 0 M 0 0 0 1");
        const auto selected=convert(gates);
        QVERIFY2(selected.error.isEmpty(),qPrintable(selected.error));
        QVERIFY(selected.bytes.contains("R1\r\nALT\r\nR10K"));
        QVERIFY(selected.bytes.contains("R2\r\nRES\r\nR10K"));
        QVERIFY(!convert(QByteArray(gates).replace("M 0 0 0 1", "M 0 0 0 2")).error.isEmpty());
        QVERIFY(!convert(QByteArray(gates).replace("1.0.I", "2.0.I")).error.isEmpty());
        QVERIFY(!convert(QByteArray(gates).replace("RES:ALT", "RES:res")).error.isEmpty());
        QVERIFY(!convert(QByteArray(gates).replace("G 0 2", "G 0 3")).error.isEmpty());
        QVERIFY(!convert(QByteArray(gates).replace("2.0.O", "2.0.X")).error.isEmpty());
        QVERIFY(!convert(complete+QByteArray(src).replace("RES R 0 0 0","RES R 1 0 0\nG 0 2\n1 9")).error.isEmpty());
        const auto extended=QByteArray(src).replace("0 0 T1 12\n50 0\n50 100 T31","0 0 1 12 0 T1\n50 0 1 12 0\n50 100 1 12 0 T31");
        QCOMPARE(convert(extended).bytes,net.bytes);
        const QList<QByteArray> invalid={QByteArray(src).replace("50 100 T31\n",""),QByteArray(src).replace("A 12","A 0"),
            QByteArray(src).replace("R2.2 P","R2.2 UNKNOWN"),QByteArray(src).replace("T1 12","T31"),
            QByteArray(src).replace("50 0\n","50 0 X\n"),QByteArray(src).replace("T31","T99"),
            QByteArray(src).replace("80 90 T31","*SIGNAL* B"),QByteArray(extended).replace("12 0 T1","12 1 T1")};
        for (const auto& data : invalid) QVERIFY2(convert(data).bytes.isEmpty(),data.constData());
    }
    void padsNetlistImport() {
        const QByteArray input="!PADS-POWERPCB-V3.5-MILS!\n*PARTTYPE* ITEMS\nIC QFP U 0 0 0\n*PART* ITEMS\n"
            "*REMARK* example\nU1 IC 100 300 90 0 N 0 0 0 0\nU2 IC 0 -300 0 0 M 0 0 0 0\n"
            "*ROUTE*\n*SIGNAL* A\nU1.2 U2.3\nU2.3 U1.4\n*SIGNAL* B\nU1.A U2.A\n*END*\n";
        const auto convert=[](const QByteArray& data) { return pt::dialectToNet(data,pt::NetSource::Pads,{}); };
        const auto result=convert(input+"\x1a");
        QVERIFY2(result.error.isEmpty(),qPrintable(result.error));
        QCOMPARE(result.bytes,QByteArray("[\r\nU1\r\nQFP\r\nIC\r\n]\r\n[\r\nU2\r\nQFP\r\nIC\r\n]\r\n"
            "(\r\nA\r\nU1-2\r\nU2-3\r\nU1-4\r\n)\r\n(\r\nB\r\nU1-A\r\nU2-A\r\n)\r\n"));
        const QList<QByteArray> bad={input.chopped(6),input+"*PART*\n",input+"\x1a!",result.bytes,
            QByteArray(input).replace("U1.2","U4.2"),QByteArray(input).replace("U1.A","U1.4"),
            QByteArray(input).replace("U1.2","U2.3"),QByteArray(input).replace("U1.4","U1..4"),
            QByteArray(input).replace("*SIGNAL* B","*SIGNAL* A"),QByteArray(input).replace("QFP","SOIC:QFP"),
            QByteArray(input).replace("U2 IC","U2 BAD"),QByteArray(input).replace("U2 IC","U1 IC"),
            QByteArray(input).replace("*END*","10 20 4 12 0\n*END*"),QByteArray(input).replace("*ROUTE*","*LINES*"),
            QByteArray(input).replace("U1.A U2.A\n",""),QByteArray(input).replace("QFP U 0","QFP U 2")};
        for (const auto& bytes : bad) {
            const auto rejected=convert(bytes);
            QVERIFY2(!rejected.error.isEmpty() && rejected.bytes.isEmpty(),bytes.constData());
        }
    }
    void originalSchemaStyle() {
        const QByteArray src="[\nR\nR10\nA1\n20K\nZ\nY\n]\n[\nR\nR2\n\n5K\n\n\n]\n(\nR10-1\nR2-1\n)\n(\nR2-2\n)\n";
        auto convert=[](const QByteArray& data) { return pt::importNet(data,{},pt::NetSource::Schema2Net); };
        const auto result=convert(src);
        QVERIFY2(result.error.isEmpty(),qPrintable(result.error));
        QCOMPARE(result.bytes,QByteArray("[\r\nR2\r\nR\r\n5K\r\n\r\n\r\n\r\n]\r\n[\r\nR10\r\nR\r\n20K\r\n\r\n\r\n\r\n]\r\n(\r\nN1\r\nR10-1\r\nR2-1\r\n)\r\n(\r\nN2\r\nR2-2\r\n)\r\n"));
        QVERIFY(result.summary.contains("3 行") && result.summary.contains("编号 2"));
        QVERIFY(!pt::importNet(src,{},pt::NetSource::Schema).error.isEmpty());
        QVERIFY(!convert(QByteArray(src).replace("R2-2", "N1\nR2-2")).error.isEmpty());
        QVERIFY(!convert(QByteArray(src).replace("R10-1", "N1\nR10-1")).error.isEmpty());
        QVERIFY(!convert(QByteArray(src).replace("A1", "]")).error.isEmpty());
        QVERIFY(!convert(QByteArray(src).replace("R10-1", "Q10-1")).error.isEmpty());
    }
    void schemaNetlistImport() {
        const QByteArray input="[\nCHIP\nU1\n\nGate A\n\n\n]\n[\nRES\nR1\n\n10K\n\n\n]\n(\nU1-5\n$G-1\nR1-A\n)\n";
        const auto convert=[](const QByteArray& bytes) {
            return pt::dialectToNet(bytes,pt::NetSource::Schema,{{QStringLiteral("CHIP"),QStringLiteral("DIP14")}});
        };
        const auto result=convert(input+"\x1a");
        QVERIFY2(result.error.isEmpty(),qPrintable(result.error));
        QCOMPARE(result.bytes,QByteArray("[\r\nU1\r\nDIP14\r\nGate A\r\n]\r\n[\r\nR1\r\nRES\r\n10K\r\n]\r\n(\r\n$G-1\r\nU1-5\r\nR1-A\r\n)\r\n"));
        const QList<QByteArray> bad={input.chopped(2),input+"\x1a!",input+"(\nB\nR1-A\n)\n",result.bytes,
            QByteArray(input).replace("U1-5","U3-5"),QByteArray(input).replace("R1-A","U1-5"),
            QByteArray(input).replace("$G-1","GND\nVCC"),QByteArray(input).replace("$G-1\n",""),
            QByteArray(input).replace("U1\n\nGate","U1\n???\nGate"),QByteArray(input).replace("CHIP","ABCDEFGHIJK"),
            QByteArray(input).replace("RES\nR1","RES\nU1"),QByteArray(input).replace("U1-5","U1-")};
        for (const auto& bytes : bad) {
            const auto denied=convert(bytes);
            QVERIFY2(!denied.error.isEmpty() && denied.bytes.isEmpty(),bytes.constData());
        }
    }
    void edifFootprintTranslations() {
        const QByteArray input="[\r\nC1\r\nSmall\r\nSmall\r\n]\r\n[\r\nU1\r\n\r\nIC\r\n]\r\n(\r\nGATE\r\nC1-1\r\nU1-2\r\n)\r\n";
        const auto data=pt::LegacyNetlistReader::parse(input);
        QVERIFY(data.succeeded());
        auto edif=pt::netToEdif(*data.netlist).bytes;
        edif.replace("(cell C2 ","(cell (rename C2 \"Gate\") ");
        QCOMPARE(pt::edifToNet(edif).bytes,input);
        const QByteArray table="Small,CAP\r\nEDIF\r\nGate,DIP14\r\nCAP,CAP2\r\nSCHEMA\r\nGate,X\r\nPADS\r\nGate,Y\r\n\x1a";
        const auto translated=pt::edifToNet(edif,&table);
        QVERIFY2(translated.error.isEmpty(),qPrintable(translated.error));
        QCOMPARE(translated.bytes,QByteArray(input).replace("C1\r\nSmall","C1\r\nCAP").replace("U1\r\n\r\n","U1\r\nDIP14\r\n"));
        const QByteArray lower="EDIF\nsmall,CAP\ngate,DIP\nC1,OTHER\n";
        QCOMPARE(pt::edifToNet(edif,&lower).bytes,input);
        const QList<QByteArray> invalid={"","EDIF\n","FOO\nA,B","PADS\nGate,P","A,B\nEDIF\nA,B",
            "A,B\nA,C","EDIF\nA,B\nEDIF\n","A,\n",",B","A,B,C","Gate,]","Gate,X\x1aZ","A, B",QByteArray(262145,'a')};
        for (const auto& bad : invalid) {
            const auto result=pt::edifToNet(edif,&bad);
            QVERIFY2(!result.error.isEmpty() && result.bytes.isEmpty(),bad.left(128).constData());
        }
    }
    void netThreeEmptyRowsRoundTrip() {
        const QByteArray bytes="[\r\nR1\r\nAXIAL\r\n10K\r\n\r\n\r\n\r\n]\r\n[\r\nJ2\r\nHDR\r\n\r\n]\r\n(\r\nA\r\nR1-1\r\nJ2-1\r\n)\r\n";
        const auto parsed=pt::LegacyNetlistReader::parse(bytes);
        QVERIFY(parsed.succeeded());
        auto net=*parsed.netlist;
        auto out=pt::netToEdif(net);
        QVERIFY2(out.error.isEmpty(),qPrintable(out.error));
        QCOMPARE(out.bytes.count("PT_EMPTY_ROWS"),1);
        QCOMPARE(pt::edifToNet(out.bytes).bytes,bytes);
        const QByteArray tag="(property PT_EMPTY_ROWS (string \"3\"))";
        QVERIFY(pt::edifToNet(QByteArray(out.bytes).replace(tag,tag+tag)).bytes.isEmpty());
        QVERIFY(pt::edifToNet(QByteArray(out.bytes).replace(tag,"(property PT_EMPTY_ROWS (string \"30\"))")).bytes.isEmpty());
        net.components.first().additionalFields.last()=" ";
        QVERIFY(pt::netToEdif(net).bytes.isEmpty());
        net.components.first().additionalFields.removeLast();
        QVERIFY(pt::netToEdif(net).bytes.isEmpty());
        net.components.first().additionalFields.clear();
        QVERIFY(!pt::netToEdif(net).bytes.contains("PT_EMPTY_ROWS"));
    }
    void edifExplicitNodes() {
        const auto data = pt::LegacyNetlistReader::parse("[\nR1\nAXIAL\n4K7\n]\n[\nU-2\nDIP\nIC\n]\n(\nSIG/0\nR1-2\nU-2-A-1\n)\n");
        QVERIFY(data.succeeded());
        auto net = *data.netlist;
        const auto out = pt::netToEdif(net);
        QVERIFY2(!out.bytes.isEmpty(),qPrintable(out.error));
        QVERIFY(out.bytes.contains("(rename I2 \"U-2\")"));
        QVERIFY(out.bytes.contains("(port (rename P1 \"A-1\"))"));
        QVERIFY(out.bytes.contains("(rename N1 \"SIG/0\")"));
        QVERIFY(out.bytes.contains("(portRef P1 (instanceRef I2))"));
        const auto back = pt::edifToNet(out.bytes);
        QVERIFY2(back.error.isEmpty(),qPrintable(back.error));
        QCOMPARE(back.bytes,QByteArray("[\r\nR1\r\nAXIAL\r\n4K7\r\n]\r\n[\r\nU-2\r\nDIP\r\nIC\r\n]\r\n(\r\nSIG/0\r\nR1-2\r\nU-2-A-1\r\n)\r\n"));
        QVERIFY(pt::edifToNet(out.bytes+"(extra)").bytes.isEmpty());
        QVERIFY(pt::edifToNet(QByteArray(out.bytes).replace("(instanceRef I1)","(instanceRef I3)")).bytes.isEmpty());
        QVERIFY(pt::edifToNet(QByteArray(out.bytes).replace("(portRef P1", "(portRef PX")).bytes.isEmpty());
        QVERIFY(pt::edifToNet(QByteArray(out.bytes).replace("(edifVersion 2 0 0)","(edifVersion 3 0 0)")).bytes.isEmpty());
        QVERIFY(pt::edifToNet(QByteArray(out.bytes).replace("(joined", "(unknown")).bytes.isEmpty());
        net.components.append({"U","DIP",""});
        QVERIFY(pt::netToEdif(net).bytes.isEmpty());
        net = *data.netlist;
        net.nets.first().nodes.append({"R1-2"});
        QVERIFY(pt::netToEdif(net).bytes.isEmpty());
        net = *data.netlist;
        net.components.first().comment = "x\"bad";
        QVERIFY(pt::netToEdif(net).bytes.isEmpty());
        net = *data.netlist;
        net.components.removeFirst();
        QVERIFY(pt::netToEdif(net).bytes.isEmpty());
    }

    void matchDrillTools() {
        pt::StudioSession s;
        QVERIFY(s.addHole({700,500},80,30,false));
        QVERIFY(s.addHole({400,500},50,12,true));
        pt::DrillTools table;
        QVERIFY(table.readMil("T55 30\r\n\r\nT12\t12\r\nT15 35\r\n\x1a").isEmpty());
        QVERIFY(!table.readMil("T55 30\nT56 30").isEmpty());
        QVERIFY(!table.readMil("T55 30\nT55 35").isEmpty());
        QVERIFY(!table.readMil("T59 12.0").isEmpty());
        QVERIFY(!table.readMil("T00 30").isEmpty());
        QVERIFY(!table.readMil("T15 12\x1a\nT55 30").isEmpty());
        const auto board = s.snapshot();
        const auto nc = pt::drillOutput(*board,true,false,&table);
        QVERIFY(nc.bytes.contains("T55C0.7620"));
        QVERIFY(nc.bytes.contains("T12C0.3048"));
        QVERIFY(!nc.bytes.contains("T15"));
        QVERIFY(pt::drillOutput(*board,false,true,&table).bytes.contains("T55,0.030,30,1"));
        const auto tol = pt::drillOutput(*board,false,false,&table,true).bytes;
        QCOMPARE(tol,QByteArray("T12 12\r\nT55 30\r\n"));
        QVERIFY(table.readMil(tol).isEmpty());
        QVERIFY(table.readMil("T55 31\nT12 12").isEmpty());
        QVERIFY(pt::drillOutput(*board,true,false,&table).bytes.isEmpty());
    }

    void explicitApertureMatching() {
        pt::StudioSession s;
        QVERIFY(s.addTrack({300,500},{900,500},20,1));
        QVERIFY(s.addHole({1100,500},80,30,false));
        pt::Apertures t;
        QVERIFY(t.read("D41 CIRCULAR 20 20 0 LINE\nD51 CIRCULAR 80 80 0 FLASH\nD52 CIRCULAR 80 80 10 FLASH\n",false).isEmpty());
        const auto board = s.snapshot();
        for (const bool metric : {true,false}) {
            const auto out = pt::gerberOutput(*board,1,metric,&t);
            QVERIFY2(!out.bytes.isEmpty(),qPrintable(out.error));
            QVERIFY(out.bytes.contains("%ADD41C,") && out.bytes.contains("%ADD51C,"));
            QVERIFY(!out.bytes.contains("%ADD52"));
        }
        QVERIFY(t.read("D53 CIRCULAR 80 80 0 FLASH",true).isEmpty());
        QVERIFY(pt::gerberOutput(*board,1,true,&t).bytes.isEmpty());
        t.remove(53);
        QVERIFY(t.set(41,41,{"CIRCULAR",20,20,0,"FLASH"}).isEmpty());
        QVERIFY(pt::gerberOutput(*board,1,true,&t).bytes.isEmpty());
        QVERIFY(t.set(41,41,{"CIRCULAR",20,20,0,"MULTI"}).isEmpty());
        QVERIFY(s.addZone({600,1000},{700,1100},1));
        QVERIFY(pt::gerberOutput(*s.snapshot(),1,true,&t).bytes.isEmpty());
        QVERIFY(t.set(0,65,{"RECTANGULAR",100,100,0,"FLASH"}).isEmpty());
        QVERIFY(pt::gerberOutput(*s.snapshot(),1,true,&t).bytes.contains("%ADD65R,"));
    }

    void apertureTableRoundTrip() {
        pt::Apertures table;
        QVERIFY(table.read("; demo\r\nd50 circular 55 55 0\r\nD22 SQUARE 55 55 12 FLASH\r\n\x1a",false).isEmpty());
        QCOMPARE(table.entries().size(),2);
        QCOMPARE(table.entries().value(50).use,QStringLiteral("MULTI"));
        QCOMPARE(table.entries().value(22).hole,12);
        const auto before = table.encode();
        QCOMPARE(before,QByteArray("D22 SQUARE 55 55 12 FLASH\r\nD50 CIRCULAR 55 55 0 MULTI\r\n"));
        QVERIFY(!table.read("D60 MOIRE 40 40 0\nD50 CIRCULAR 12 12 0",true).isEmpty());
        QVERIFY(!table.read("D55 ROUNDRECT 30 40 30",false).isEmpty());
        QVERIFY(!table.read("D55 SQUARE 30 40 0",false).isEmpty());
        QVERIFY(!table.read("D12 CIRCULAR 20 20 0\x1a\nD13 CIRCULAR 50 50 0",false).isEmpty());
        QVERIFY(!table.read("D10 X 1 1 0",false).isEmpty());
        QVERIFY(!table.set(22,50,{"CIRCULAR",40,40,0,"LINE"}).isEmpty());
        QCOMPARE(table.encode(),before);
        QVERIFY(table.read("D65 CROSSHAIR 25 55 0 FLASH",true).isEmpty());
        QVERIFY(table.set(65,66,{"MOIRE",25,25,0,"FLASH"}).isEmpty());
        pt::Apertures read;
        QVERIFY(read.read(table.encode(),false).isEmpty());
        QCOMPARE(read.encode(),table.encode());
    }

    void customGridAndPresetMacros() {
        pt::StudioDocument board;
        QCOMPARE(board.snap({123,456},1,-1,37),QPoint(111,444));
        QCOMPARE(board.snap({123,456},1,-1,1),QPoint(123,456));
        pt::StudioMacros macros, loaded;
        QVERIFY(macros.bind(1,{"grid",{{"studioGrid",2},{"snapGridMil",37}}}).isEmpty());
        QVERIFY(!macros.bind(2,{"zero",{{"snapGridMil",0}}}).isEmpty());
        QVERIFY(!macros.bind(2,{"tooLarge",{{"snapGridMil",1001}}}).isEmpty());
        QVERIFY(!macros.bind(2,{"index",{{"studioGrid",3}}}).isEmpty());
        QVERIFY(loaded.load(macros.encode(),false).isEmpty());
        QCOMPARE(loaded.bindings().value(1).steps.last().value,37);
    }

    void commandMacroAllowlist() {
        pt::StudioMacros m,n;
        QVERIFY(m.bind(1,{"test",{{"studioWidth",32},{"studioLayer",5}}}).isEmpty());
        QVERIFY(!m.bind(2,{"test",{{"studioWidth",1}}}).isEmpty());
        QVERIFY(!m.bind(2,{"bad",{{"file.save",1}}}).isEmpty());
        QVERIFY(!m.bind(2,{"loop",{{"macro",1}}}).isEmpty());
        QVERIFY(!m.bind(2,{"bad",{{"studioTool",500}}}).isEmpty());
        const auto saved=m.encode();
        QVERIFY(n.load(saved,false).isEmpty());
        QCOMPARE(n.bindings().value(1).steps.last().value,5);
        QVERIFY(!n.load(saved,true).isEmpty());
        QVERIFY(!n.load(QByteArray(saved).replace("studioWidth","file.open"),false).isEmpty());
        QCOMPARE(n.encode(),saved);
    }

    void legacyParameterDispatch() {
        pt::LegacyKeyTable table;
        const auto set=[&](const QStringList& tokens) {
            const auto error=table.update(table.entries().isEmpty() ? -1 : 0,{"test","<F7>",tokens});
            if (!error.isEmpty()) return QStringList{error};
            return table.expand("<F7>").commands;
        };
        const QStringList esc={"<ESC>","<ESC>"};
        auto menu=[&](QString seq,bool enter=true) {
            auto keys=esc; for (const auto ch : seq) keys.append(QString(ch));
            if (enter) keys.append("<ENTER>");
            return keys;
        };
        QCOMPARE(set(menu("ct23")+menu("gs37")+menu("GV200")+menu("CLB",false)+menu("PT")),
            QStringList({"trackWidth:23","snap:37","visible:200","copper:6","track"}));
        QCOMPARE(set(menu("CA0")+menu("CV81")+menu("CS126")+menu("CL3")),
            QStringList({"arcWidth:0","viaOuter:81","textHeight:126","copper:3"}));
        QCOMPARE(set(menu("NSA",false)+menu("NHA",false)+menu("ND",false)),QStringList({"allWires","hideWires","drc"}));
        QCOMPARE(set(menu("RC3")+menu("RX-10000")+menu("RY+10000")+menu("RE",false)),
            QStringList({"repeatCount:3","repeatX:-10000","repeatY:10000","repeat"}));
        QCOMPARE(set(menu("RY0")+menu("RE1000")),QStringList({"repeatY:0","repeat:1000"}));
        QVERIFY(table.expand("<F7>").exclusive);
        QVERIFY(set(menu("RE2")+menu("CT20")).isEmpty());
        QVERIFY(set(menu("RC0")).isEmpty());
        QVERIFY(set(menu("RE1001")).isEmpty());
        QVERIFY(set(menu("RC2")+menu("RX-10001")).isEmpty());
        QVERIFY(set(menu("RY-")).isEmpty());
        QVERIFY(set(menu("RX-+1")).isEmpty());
        QVERIFY(set(menu("CT-1")).isEmpty());
        QVERIFY(set(menu("RX10",false)).isEmpty());
        QVERIFY(set(menu("CT23")+menu("GS0")).isEmpty());
        QVERIFY(set(menu("CT10000")).isEmpty());
        QVERIFY(set(menu("CT201")).isEmpty());
        QVERIFY(set(menu("CL7")).isEmpty());
        QVERIFY(set(menu("GS100",false)).isEmpty());
        QVERIFY(set(menu("ND",false)+menu("CT8")).isEmpty());
        QVERIFY(set(menu("FQ",false)).isEmpty());
        QCOMPARE(set(menu("JCj1")),QStringList({"jump:C:j1"}));
        QCOMPARE(set(menu("JPR3-2")),QStringList({"jump:P:R3-2"}));
        QCOMPARE(set(menu("JN+5V")),QStringList({"jump:N:+5V"}));
        QCOMPARE(set(menu("JSa: B")),QStringList({"jump:S:a: B"}));
        QCOMPARE(set(menu("JL-50000")+QStringList{"+","2","5","<ENTER>"}),QStringList({"jump:L:-50000:25"}));
        QVERIFY(table.expand("<F7>").exclusive);
        QVERIFY(set(menu("JL30")).isEmpty());
        QVERIFY(set(menu("JL0")+QStringList{"5","0","0","0","1","<ENTER>"}).isEmpty());
        QVERIFY(set(menu("JN ")).isEmpty());
        QVERIFY(set(menu("JCX",false)).isEmpty());
        QVERIFY(set(menu("JCR2")+menu("CT23")).isEmpty());
        QCOMPARE(set(menu("U2")),QStringList({"restore:2"}));
        QCOMPARE(set(menu("U5000")),QStringList({"restore:5000"}));
        QCOMPARE(set(menu("UE",false)),QStringList({"restore"}));
        QCOMPARE(set(menu("U",false)),QStringList({"restore"}));
        QVERIFY(set(menu("U5001")).isEmpty());
        QVERIFY(set(menu("U0")).isEmpty());
        QVERIFY(set(menu("U2",false)).isEmpty());
        QVERIFY(set(menu("CT12")+menu("U2")).isEmpty());
        QVERIFY(set(menu("U1")+QStringList{"Y"}).isEmpty());
        const auto mainRestore=[&](const QStringList& keys) {
            set(keys);
            return table.expand("<F7>",false,pt::LegacyKeyTable::Target::MainCanvas);
        };
        QVERIFY(set(menu("UE2")).isEmpty()); // 不扩展独立画板语法。
        QCOMPARE(mainRestore(menu("ue2")).commands,QStringList({"restore:2"}));
        const auto maxRestore=mainRestore(menu("UE5000"));
        QCOMPARE(maxRestore.commands,QStringList({"restore:5000"}));
        QVERIFY(maxRestore.exclusive && maxRestore.commandKeys.first()==maxRestore.keys.size());
        for (const auto& invalid : {menu("UE0"),menu("UE5001"),menu("UE2",false),menu("UE1")+menu("U2"),menu("CT2")+menu("UE1")})
            QVERIFY(mainRestore(invalid).commands.isEmpty());
        QCOMPARE(set(menu("socl",false)+menu("SOFON")+menu("SOVOFF")+menu("SRTD",false)+menu("SSD120")),
            QStringList({"setup:SOCL;SOFON;SOVOFF;SRTD;SSD120"}));
        const auto setup=table.expand("<F7>");
        QVERIFY(setup.exclusive);
        QCOMPARE(setup.commandKeys.first(),setup.keys.size());
        QCOMPARE(set(menu("SCDH")+menu("SCCS")+menu("SCLC")),QStringList({"setup:SCDH;SCCS;SCLC"}));
        for (const auto ch : QString("AFPSTV")) {
            QCOMPARE(set(menu("SR"+QString(ch)+"F")),QStringList({"setup:SR"+QString(ch)+"F"}));
        }
        QVERIFY(set(menu("SSCX")).isEmpty());
        QVERIFY(set(menu("SSD1001")).isEmpty());
        QVERIFY(set(menu("SSD120",false)).isEmpty());
        QVERIFY(set(menu("SCDH")+menu("SSD80")).isEmpty());
        QVERIFY(set(menu("SOQOFF")+menu("SOQON")).isEmpty());
        QVERIFY(set(menu("SOAON")+menu("CT25")).isEmpty());
        QVERIFY(set(menu("SOFON")+QStringList{"Y"}).isEmpty());
        QCOMPARE(set(menu("SOF",false)),QStringList({"viewSettings"}));
        QCOMPARE(set(menu("SOC",false)),QStringList({"viewSettings"}));
        QVERIFY(set(menu("SOF",false)+menu("CT8")).isEmpty());
        QCOMPARE(set(menu("SR",false)),QStringList({"viewSettings"}));
        QVERIFY(set(menu("SR",false)+menu("CL3")).isEmpty());
        QCOMPARE(set(menu("ZE",false)+menu("ZC",false)+menu("ZA",false)),QStringList({"in","out","fit"}));
    }
    void keyTextAsData() {
        pt::LegacyKeyTable table;
        const QStringList body={"<ESC>","<ESC>","P","S","a","+"," ","<","F","1",">","|",":","<ENTER>"};
        QVERIFY(table.update(-1,{"text","<F7>",body}).isEmpty());
        QCOMPARE(table.expand("<F7>").commands,QStringList({"placeText:a+ <F1>|:"}));
        QVERIFY(table.update(-1,{"nested","<F8>",{"<ESC>","<ESC>","C","S","8","0","<ENTER>","<F7>"}}).isEmpty());
        QCOMPARE(table.expand("<F8>").commands,QStringList({"textHeight:80","placeText:a+ <F1>|:"}));
        for (const auto& invalid : QList<QStringList>{body.mid(0,6),body+QStringList{"+"},
                QStringList{"<ESC>","<ESC>","P","S"," ","<ENTER>"},
                QStringList{"<ESC>","<ESC>","P","S","<F3>","<ENTER>"},
                body.mid(0,4)+QStringList(33,QStringLiteral("x"))+QStringList{"<ENTER>"}}) {
            QVERIFY(table.update(0,{"text","<F7>",invalid}).isEmpty());
            QVERIFY(table.expand("<F8>").commands.isEmpty());
        }
    }
    void manualLegacyKeyContexts() {
        pt::LegacyKeyTable table;
        QVERIFY(table.update(-1,{"move","<ALT-F4>",{"<ESC>","<ESC>","M","S","<ENTER>"}}).isEmpty());
        QVERIFY(table.update(-1,{"defaults","<^S>",{"<ESC>","<ESC>","C","S"}}).isEmpty());
        QVERIFY(table.update(-1,{"quit","<^Q>",{"<ESC>","<ESC>","F","Q"}}).isEmpty());
        QVERIFY(table.update(-1,{"literal","<^F1>",{"a"," ","b","<","^","F","1",">"}}).isEmpty());
        for (const auto& entry : table.entries()) QVERIFY(table.expand(entry.trigger).commands.isEmpty());
        QCOMPARE(table.expand("<ALT-F4>",true).commands,QStringList({"item:moveText"}));
        QCOMPARE(table.expand("<^S>",true).commands,QStringList({"defaults"}));
        QCOMPARE(table.expand("<^Q>",true).commands,QStringList({"closeRequest"}));
        QCOMPARE(table.expand("<^F1>",true).literal,QStringLiteral("a b<^F1>"));
        QVERIFY(table.update(0,{"move","<ALT-F4>",{"<ESC>","<ESC>","m","s","<ENTER>"}}).isEmpty());
        QVERIFY(table.update(1,{"defaults","<^S>",{"<ESC>","<ESC>","c","s"}}).isEmpty());
        QVERIFY(table.update(2,{"quit","<^Q>",{"<ESC>","<ESC>","f","q"}}).isEmpty());
        QCOMPARE(table.expand("<ALT-F4>",true).commands,QStringList({"item:moveText"}));
        QCOMPARE(table.expand("<^S>",true).commands,QStringList({"defaults"}));
        QCOMPARE(table.expand("<^Q>",true).commands,QStringList({"closeRequest"}));
        QVERIFY(table.update(-1,{"compound","<F2>",{"<^Q>","<ENTER>"}}).isEmpty());
        QVERIFY(table.expand("<F2>",true).commands.isEmpty());
    }

    void legacyFieldInput() {
        pt::LegacyKeyTable table;
        const auto command=[&](QString type,QString field,QString value) {
            QStringList keys{"<ESC>","<ESC>","E",type,"<ENTER>",field};
            for (auto ch : value) keys.append(QString(ch));
            keys.append("<ENTER>");
            if (!table.update(table.entries().isEmpty() ? -1 : 0,{"edit","<F7>",keys}).isEmpty()) return QStringLiteral("定义失败");
            return table.expand("<F7>").commands.join('|');
        };
        QCOMPARE(command("T","W","45"),QStringLiteral("item:widthTrack:45"));
        QCOMPARE(command("T","L","6"),QStringLiteral("item:layerTrack:6"));
        QCOMPARE(command("S","T","a +:b"),QStringLiteral("item:valueText:a +:b"));
        QCOMPARE(command("S","S","1000"),QStringLiteral("item:heightText:1000"));
        QCOMPARE(command("A","R","50000"),QStringLiteral("item:radiusArc:50000"));
        QCOMPARE(command("V","H","25"),QStringLiteral("item:drillVia:25"));
        QCOMPARE(command("P","D","P+1"),QStringLiteral("item:namePad:P+1"));
        QCOMPARE(command("P","Y","90"),QStringLiteral("item:heightPad:90"));
        QCOMPARE(command("C","D","R2"),QStringLiteral("item:namePart:R2"));
        QCOMPARE(command("C","C","10 uF"),QStringLiteral("item:commentPart:10 uF"));
        QVERIFY(command("T","W","201").isEmpty());
        QVERIFY(command("T","W","+2").isEmpty());
        QVERIFY(command("T","L","7").isEmpty());
        QVERIFY(command("P","D","P 1").isEmpty());
        QVERIFY(command("A","R","50001").isEmpty());
        QVERIFY(command("C","D","R-3").isEmpty());
        QVERIFY(command("S","T",QString(33,'a')).isEmpty());
        QVERIFY(command("P","X","80").startsWith("item:"));
        QVERIFY(table.update(-1,{"prefix","<F8>",{"+","<F7>"}}).isEmpty());
        QVERIFY(table.update(-1,{"suffix","<F9>",{"<F7>","+"}}).isEmpty());
        QVERIFY(table.expand("<F8>").commands.isEmpty());
        QVERIFY(table.expand("<F9>").commands.isEmpty());
    }

    void silkPlaceGrammar() {
        pt::LegacyKeyTable table;
        const auto define=[&](const QStringList& body) {
            QVERIFY(table.update(table.entries().isEmpty() ? -1 : 0,{"silk","<F7>",body}).isEmpty());
        };
        const auto expand=[&] { return table.expand("<F7>",false,pt::LegacyKeyTable::Target::MainCanvas); };
        const auto keys=[](const QString& sequence) {
            QStringList result{"<ESC>","<ESC>"};
            for (const auto c : sequence) result.append(c==';' ? QStringLiteral("<ENTER>") : QString(c));
            return result;
        };
        const auto valid=[&](const QStringList& body,const QStringList& expected) {
            define(body);
            const auto plan=expand();
            QVERIFY2(plan.reason.isEmpty() && plan.exclusive,qPrintable(body.join(' ')+plan.reason));
            QCOMPARE(plan.commands,expected);
            pt::LegacyKeyQueue queue;
            QVERIFY(queue.enqueue(plan).isEmpty() && !queue.enqueue(plan).isEmpty());
            QCOMPARE(queue.remainingKeys(),body.size());
        };
        valid(keys("pF"),{"fillWidth"});
        QCOMPARE(table.expand("<F7>").commands,QStringList{"fill"});
        for (const auto& command : QStringList{"pA","Pa;"}) {
            valid(keys(command),{"arcRadius"});
            QCOMPARE(table.expand("<F7>").commands,QStringList{"arc"});
        }
        valid(keys("cA"),{"arcWidth"});
        QCOMPARE(table.expand("<F7>").commands,QStringList{"openDefaults"});
        valid(keys("cs"),{"textHeight"});
        QVERIFY(table.expand("<F7>").commands.isEmpty());
        QCOMPARE(table.expand("<F7>",true).commands,QStringList{"defaults"});
        struct Field { QString prefix,name; int low,high; };
        for (const auto& f : {Field{"pfX","fillWidth",1,2000000},Field{"PFy","fillHeight",1,2000000},
                Field{"paR","arcRadius",1,50000},Field{"PaW","arcStroke",1,200},Field{"PAq","arcQuadrants",1,15},
                Field{"ca","arcWidth",0,200},Field{"Cs","textHeight",1,1000}}) {
            valid(keys(f.prefix),{f.name});
            for (int n : {f.low,f.high}) {
                valid(keys(f.prefix+QString::number(n)+';'),{f.name+':'+QString::number(n)});
                if (f.prefix.size()==3) QVERIFY(table.expand("<F7>").commands.isEmpty());
                else QCOMPARE(table.expand("<F7>").commands,expand().commands);
            }
            for (const auto& suffix : QStringList{";","1","1;;","+2;","-1;","1.2;","1 2;","00000001;","999999999999;",
                    QString::number(f.low-1)+';',QString::number(f.high+1)+';'}) {
                define(keys(f.prefix+suffix));
                QVERIFY2(expand().commands.isEmpty() && !expand().reason.isEmpty(),qPrintable(f.prefix+suffix));
            }
        }
        for (int d=0;d<4;++d) valid(keys("pAd"+QString::number(d)+';'),{"arcQuadrants:"+QString::number(1<<d)});
        const auto x=keys("pfx120;"),y=keys("pfy0040;"),r=keys("par60;"),w=keys("paw12;"),q=keys("paq9;"),a=keys("ca0;");
        valid(y+x,{"fillHeight:40","fillWidth:120"});
        valid(q+r+w,{"arcQuadrants:9","arcRadius:60","arcStroke:12"});
        valid(w+keys("pad2;")+r,{"arcStroke:12","arcQuadrants:4","arcRadius:60"});
        for (const auto& bad : QList<QStringList>{keys("PF;"),keys("PFW1;"),keys("PA;W8;"),keys("PA2;"),keys("PAD4;"),
                x+x,y+keys("PFX"),r+keys("PA"),w+keys("PA;"),q+keys("pad1;"),q+r+w+q,r+keys("paw201;"),x+w,a+r,
                w+a,a+keys("CS30;"),a+a,keys("CT12;")+a,keys("CPX30;")+x,QStringList{"<PGUP>"}+x,r+QStringList{"<HOME>"},
                keys("PA")+QStringList{"<ESC>"},keys("PF")+keys("PF"),keys("CS5;")+keys("PSA;")}) {
            define(bad);
            const auto plan=expand();
            QVERIFY2(plan.commands.isEmpty() && !plan.reason.isEmpty(),qPrintable(bad.join(' ')));
        }
    }

    void currentLandGrammar() {
        pt::LegacyKeyTable table;
        const auto define=[&](const QStringList& body) {
            QVERIFY(table.update(table.entries().isEmpty() ? -1 : 0,{"defaults","<F7>",body}).isEmpty());
        };
        const auto expand=[&] { return table.expand("<F7>",false,pt::LegacyKeyTable::Target::MainCanvas); };
        const QStringList pad{"<ESC>","<ESC>","c","P"}, via{"<ESC>","<ESC>","C","v"};
        const auto x=pad+QStringList{"x"}, y=pad+QStringList{"Y"}, drill=via+QStringList{"h"};
        const auto number=[](QStringList keys,const QString& text) {
            for (auto digit : text) keys.append(QString(digit));
            keys.append("<ENTER>");
            return keys;
        };
        define(pad);
        QCOMPARE(table.expand("<F7>").commands,QStringList{"pads"});
        QCOMPARE(expand().commands,QStringList{"padWidth"});
        define(via);
        QCOMPARE(table.expand("<F7>").commands,QStringList{"openDefaults"});
        define(number(via,"0081"));
        QCOMPARE(table.expand("<F7>").commands,QStringList{"viaOuter:81"});
        struct Field { QStringList keys; QString name; int low,high; };
        for (const auto& f : {Field{x,"padWidth",2,400}, Field{y,"padHeight",2,400},
                              Field{via,"viaOuter",2,400}, Field{drill,"viaDrill",1,399}}) {
            for (const auto& value : {QString{}, QString::number(f.low), QString::number(f.high), QString("0023")}) {
                const auto keys=value.isEmpty() ? f.keys : number(f.keys,value);
                define(keys);
                if (f.keys!=via) QVERIFY(table.expand("<F7>").commands.isEmpty());
                const auto plan=expand();
                QVERIFY(plan.exclusive && plan.reason.isEmpty());
                QCOMPARE(plan.commands,QStringList{value.isEmpty() ? f.name : f.name+':'+QString::number(value.toInt())});
                QCOMPARE(plan.commandKeys,QList<qsizetype>{keys.size()});
            }
            for (const auto& value : QStringList{"","00002","+3","-4","3.5"," 2","3 0",QString::number(f.low-1),
                                                  QString::number(f.high+1),"999999999999999999999"}) {
                define(number(f.keys,value));
                const auto invalid=expand();
                QVERIFY2(invalid.commands.isEmpty() && !invalid.reason.isEmpty(),qPrintable(f.name+':'+value));
            }
        }
        const auto w=number(x,"140"), h=number(y,"60"), d=number(via,"40"), hole=number(drill,"30");
        for (const auto& pair : QList<QStringList>{w+h,h+w,d+hole,hole+d}) {
            define(pair);
            const auto plan=expand();
            QVERIFY(plan.exclusive && plan.reason.isEmpty());
            QCOMPARE(plan.commands.size(),2);
            pt::LegacyKeyQueue queue;
            QVERIFY(queue.enqueue(plan).isEmpty() && !queue.enqueue(plan).isEmpty());
            QCOMPARE(queue.remainingKeys(),pair.size());
        }
        for (const auto& bad : QList<QStringList>{pad+QStringList{"1","2","<ENTER>"},pad+QStringList{"H"},via+QStringList{"X"},
                 x+QStringList{"2","3"},w+QStringList{"<ENTER>"},w+x,y+w,w+w,d+d,hole+via,w+d,hole+h,w+h+w,
                 QStringList{"<PGUP>"}+w,d+QStringList{"<HOME>"},w+number(y,"401"),w+QStringList{"<ESC>","<ESC>","P","P"},
                 QStringList{"<ESC>","<ESC>","C","T","1","<ENTER>"}+d,d+QStringList{"<ESC>","<ESC>","C","L","T"}}) {
            define(bad);
            const auto plan=expand();
            QVERIFY2(plan.commands.isEmpty() && !plan.reason.isEmpty(),qPrintable(bad.join(' ')));
        }
        define(d+QStringList{"<F8>"});
        QVERIFY(table.update(-1,{"loop","<F8>",{"<F8>"}}).isEmpty());
        QVERIFY(expand().depthLimit && expand().commands.isEmpty());
        QVERIFY(table.update(-1,{"digits","<F9>",QStringList(100,"2")}).isEmpty());
        QVERIFY(table.update(1,{"many","<F8>",QStringList(20,"<F9>")}).isEmpty());
        QVERIFY(expand().queueFull && expand().commands.isEmpty());
    }

    void widthKeyGrammar() {
        pt::LegacyKeyTable table;
        const QStringList head{"<ESC>","<ESC>","e","t","<ENTER>","w"};
        const auto number = [&](const QString& text) {
            auto keys = head;
            for (const auto ch : text) keys.append(QString(ch));
            keys.append("<ENTER>");
            return keys;
        };
        for (const QString& text : {QString{}, QString("1"), QString("200"), QString("00045")}) {
            const auto keys = text.isEmpty() ? head : number(text);
            QVERIFY(table.update(table.entries().isEmpty() ? -1 : 0, {"width","<F7>",keys}).isEmpty());
            const auto plan = table.expand("<F7>");
            QCOMPARE(plan.commands, QStringList{text.isEmpty() ? "item:widthTrack" : "item:widthTrack:" + text});
            QVERIFY(plan.exclusive && plan.reason.isEmpty());
            QCOMPARE(plan.commandKeys, QList<qsizetype>{keys.size()});
            pt::LegacyKeyQueue queue;
            QVERIFY(queue.enqueue(plan).isEmpty());
            QVERIFY(!queue.enqueue(plan).isEmpty());
            QCOMPARE(queue.remainingKeys(), keys.size());
            QCOMPARE(queue.takeNext(), plan.commands.first());
        }
        for (const auto& keys : QList<QStringList>{number("0"), number("201"), number("000001"), number(""),
                 number("-1"), number("+2"), number("2.0"), number("4 5"), number("9999999999999999999"),
                 head + QStringList{"4","5"}, number("45") + QStringList{"<ENTER>"}, number("45") + number("1"),
                 QStringList{"<PGUP>"} + head, number("45") + QStringList{"<HOME>"}, head + QStringList{"<END>"}}) {
            QVERIFY(table.update(0, {"width","<F7>",keys}).isEmpty());
            const auto plan = table.expand("<F7>");
            QVERIFY2(plan.commands.isEmpty() && !plan.reason.isEmpty(), qPrintable(keys.join(' ')));
        }
        // 有效指令后接循环或过长分支，不能只执行被截出的合法前缀。
        QVERIFY(table.update(0, {"width","<F7>",number("45") + QStringList{"<F8>"}}).isEmpty());
        QVERIFY(table.update(-1, {"loop","<F8>",{"<F8>"}}).isEmpty());
        const auto loop = table.expand("<F7>");
        QVERIFY(loop.depthLimit && loop.commands.isEmpty() && loop.keys == number("45"));
        QVERIFY(table.update(-1, {"digits","<F9>",QStringList(100, "1")}).isEmpty());
        QVERIFY(table.update(1, {"repeat","<F8>",QStringList(20, "<F9>")}).isEmpty());
        const auto longPlan = table.expand("<F7>");
        QVERIFY(longPlan.queueFull && longPlan.commands.isEmpty());
        pt::LegacyKeyQueue queue;
        QVERIFY(!queue.enqueue(loop).isEmpty() && !queue.enqueue(longPlan).isEmpty());
        QCOMPARE(queue.remainingKeys(), 0);
    }

    void landKeyGrammar() {
        pt::LegacyKeyTable table;
        struct Field { const char* type; const char* key; const char* name; int low, high; };
        for (const Field& field : {Field{"p","x","widthPad",2,400}, Field{"p","y","heightPad",2,400},
                                   Field{"v","s","sizeVia",2,400}, Field{"v","h","drillVia",1,399}}) {
            const QStringList head{"<ESC>","<ESC>","e",field.type,"<ENTER>",field.key};
            const auto command = QStringLiteral("item:") + field.name;
            const auto number = [&](const QString& value) {
                auto keys = head;
                for (auto ch : value) keys.append(QString(ch));
                keys.append("<ENTER>");
                return keys;
            };
            for (const QString& value : {QString{}, QString::number(field.low), QString::number(field.high), QString("00025")}) {
                const auto keys = value.isEmpty() ? head : number(value);
                QVERIFY(table.update(table.entries().isEmpty() ? -1 : 0, {"field","<F7>",keys}).isEmpty());
                const auto plan = table.expand("<F7>");
                QCOMPARE(plan.commands, QStringList{value.isEmpty() ? command : command + ':' + value});
                QVERIFY(plan.exclusive && plan.reason.isEmpty());
                QCOMPARE(plan.commandKeys, QList<qsizetype>{keys.size()});
                pt::LegacyKeyQueue queue;
                QVERIFY(queue.enqueue(plan).isEmpty());
                QVERIFY(!queue.enqueue(plan).isEmpty());
                QCOMPARE(queue.remainingKeys(), keys.size());
                QCOMPARE(queue.takeNext(), plan.commands.first());
                QCOMPARE(queue.remainingKeys(), 0);
            }
            for (const auto& bad : QList<QStringList>{number(""), number("-2"), number("+2"), number("2.0"), number(" 2"),
                     number(QString::number(field.low-1)), number(QString::number(field.high+1)), number("000002"),
                     head + QStringList{"3","0"}, head + QStringList{"<F2>","<ENTER>"}, number("30") + QStringList{"<ENTER>"},
                     number("30") + QStringList{"<HOME>"}, QStringList{"<PGUP>"} + number("30"),
                     number("30") + number("40"), number("30") + QStringList{"|"}}) {
                QVERIFY(table.update(0, {"field","<F7>",bad}).isEmpty());
                const auto plan = table.expand("<F7>");
                QVERIFY2(plan.commands.isEmpty() && !plan.reason.isEmpty(), qPrintable(bad.join(' ')));
            }
        }
    }

    void keySelectedContext() {
        pt::LegacyKeyTable table;
        QVERIFY(table.update(-1,{"width","<F7>",{"<ESC>","<ESC>","E","T","<ENTER>","W"}}).isEmpty());
        QVERIFY(table.update(-1,{"remove","<F8>",{"<ESC>","<ESC>","D","T","<ENTER>","Y","<ESC>"}}).isEmpty());
        QVERIFY(table.update(-1,{"bad","<F9>",{"<F8>","<ENTER>"}}).isEmpty());
        QCOMPARE(table.expand("<F7>").commands,QStringList({"item:widthTrack"}));
        QCOMPARE(table.expand("<F8>").commands,QStringList({"item:deleteTrack"}));
        QVERIFY(table.expand("<F9>").commands.isEmpty());
        QVERIFY(table.update(-1,{"rebinder","<F10>",{"+","<F8>"}}).isEmpty());
        QVERIFY(table.expand("<F10>").commands.isEmpty());
    }

    void selectiveKeyMerge() {
        pt::LegacyKeyTable source,local;
        const pt::LegacyKey shared{"shared","<F4>",{"+"}};
        QVERIFY(source.update(-1,{"root","<F8>",{"<f7>","<F4>"}}).isEmpty());
        QVERIFY(source.update(-1,{"ignored","<F1>",{"<PGDN>"}}).isEmpty());
        QVERIFY(source.update(-1,{"child","<F7>",{"<F4>","<F4>"}}).isEmpty());
        QVERIFY(source.update(-1,shared).isEmpty());
        QVERIFY(local.update(-1,shared).isEmpty());
        QVERIFY(local.update(-1,{"other","<F1>",{"<HOME>"}}).isEmpty());
        const auto original=source.encode();
        QVERIFY(local.mergeDefinition(source,0).isEmpty());
        QCOMPARE(local.entries().size(),4);
        QCOMPARE(local.entries()[2].trigger,QStringLiteral("<F8>"));
        QCOMPARE(local.expand("<F8>").commands,QStringList({"layer","layer","layer"}));
        QCOMPARE(local.expand("<F1>").commands,QStringList({"fit"}));
        QCOMPARE(source.encode(),original);
        const auto merged=local.encode();
        for (int index : {-1,0,1,4}) QVERIFY(!local.mergeDefinition(source,index).isEmpty());
        QCOMPARE(local.encode(),merged);
        pt::LegacyKeyTable conflict;
        for (const auto& key : QList<pt::LegacyKey>{{"child","<F2>",{"+"}}, {"existing","<F4>",{"<END>"}},
                 {"captured","<F3>",{"<F7>"}}, {"capture","+",{"<END>"}}}) {
            conflict={};
            QVERIFY(conflict.update(-1,key).isEmpty());
            const auto bytes=conflict.encode();
            QVERIFY(!conflict.mergeDefinition(source,0).isEmpty());
            QCOMPARE(conflict.encode(),bytes);
        }
        QVERIFY(source.update(3,{"cycle","<F4>",{"<F8>"}}).isEmpty());
        pt::LegacyKeyTable empty;
        QVERIFY(!empty.mergeDefinition(source,0).isEmpty());
        QVERIFY(empty.entries().isEmpty());
    }

    void editOriginalKeys() {
        pt::LegacyKeyTable table;
        QVERIFY(table.update(-1,{"one","<F1>",{"+"}}).isEmpty());
        QVERIFY(table.update(-1,{"two","<F3>",{"<F1>","<PGUP>"}}).isEmpty());
        QCOMPARE(table.expand("<F3>").commands.size(),2);
        const auto before = table.encode();
        QVERIFY(!table.update(1,{"edit","<F1>",{"+"}}).isEmpty());
        QVERIFY(!table.update(1,{"edit","<F4>",{"<ENDDEF>"}}).isEmpty());
        QVERIFY(!table.update(1,{"edit\n<DEF>","<F4>",{"+"}}).isEmpty());
        QVERIFY(!table.update(-1,{"new","<F8>",{}}).isEmpty());
        QCOMPARE(table.encode(),before);
        QVERIFY(table.update(1,{"NEW","<F7>",{"<F1>","<F1>"}}).isEmpty());
        QCOMPARE(table.expand("<F7>").commands,QStringList({"layer","layer"}));
        table.erase(0);
        QVERIFY(table.expand("<F7>").commands.isEmpty());
        table.erase(0);
        QVERIFY(table.encode().isEmpty());
    }

    void sharedKeyQueue() {
        pt::LegacyKeyTable table;
        QVERIFY(table.update(-1,{"width","<F7>",{"<ESC>","<ESC>","C","T","4","0","<ENTER>","+"}}).isEmpty());
        QVERIFY(table.update(-1,{"nested","<F8>",{"<F7>","<PGUP>"}}).isEmpty());
        QVERIFY(table.update(-1,{"drc","<F9>",{"+","<ESC>","<ESC>","N","D"}}).isEmpty());
        QVERIFY(table.update(-1,{"delete","<F10>",{"<ESC>","<ESC>","D","A","<ENTER>"}}).isEmpty());
        QVERIFY(table.update(-1,{"text","<F5>",{"<ESC>","<ESC>","P","S","A","<ENTER>"}}).isEmpty());
        const auto nested=table.expand("<F8>");
        pt::LegacyKeyQueue queue;
        QVERIFY(queue.enqueue(nested).isEmpty());
        QCOMPARE(queue.remainingKeys(),9);
        QCOMPARE(queue.takeNext(),QStringLiteral("trackWidth:40"));
        QCOMPARE(queue.remainingKeys(),2);
        QVERIFY(queue.enqueue(table.expand("<F7>")).isEmpty());
        QCOMPARE(queue.remainingKeys(),10);
        QCOMPARE(queue.takeNext(),QStringLiteral("layer"));
        QCOMPARE(queue.takeNext(),QStringLiteral("in"));
        QCOMPARE(queue.takeNext(),QStringLiteral("trackWidth:40"));
        QCOMPARE(queue.takeNext(),QStringLiteral("layer"));
        QCOMPARE(queue.remainingKeys(),0);
        for (const auto trigger : {"<F9>","<F10>","<F5>"}) {
            const auto single=table.expand(trigger);
            QVERIFY(queue.enqueue(nested).isEmpty());
            QVERIFY(!queue.enqueue(single).isEmpty());
            QCOMPARE(queue.remainingKeys(),9);
            queue.clear();
            QVERIFY(queue.enqueue(single).isEmpty());
            QVERIFY(!queue.enqueue(nested).isEmpty());
            QCOMPARE(queue.remainingKeys(),single.keys.size());
            queue.clear();
        }
        QVERIFY(table.update(-1,{"hundred","<F1>",QStringList(100,QStringLiteral("+"))}).isEmpty());
        const auto hundred=table.expand("<F1>");
        for (int n=0; n<20; ++n) QVERIFY(queue.enqueue(hundred).isEmpty());
        QCOMPARE(queue.remainingKeys(),2000);
        QVERIFY(!queue.enqueue(nested).isEmpty());
        for (int n=0; n<9; ++n) QCOMPARE(queue.takeNext(),QStringLiteral("layer"));
        QVERIFY(queue.enqueue(nested).isEmpty());
        QCOMPARE(queue.remainingKeys(),2000);
        queue.clear();
        QVERIFY(queue.takeNext().isEmpty());
        QVERIFY(!queue.enqueue(table.expand("<undefined>")).isEmpty());
    }

    void legacyQueueLimitsAndChaining() {
        const auto def = [](QByteArray name,QByteArray trigger,QByteArray body) {
            return "<DEF>\n" + name + '\n' + trigger + '\n' + body + "<ENDDEF>\n";
        };
        const QByteArray header = "KEYMACROFILE\n";
        pt::LegacyKeyTable table;
        const auto track = def("line","<F1>","<ESC>\n<ESC>\nP\nT\n<ENTER>\n");
        const auto step = def("layer","<F2>","+\n");
        const auto combined = def("chain","<F3>","<F1>\n<F2>\n<F2>\n<PGUP>\n");
        QVERIFY(table.read(header+track+step+combined,false).isEmpty());
        const auto expanded = table.expand("<F3>");
        QCOMPARE(expanded.keys.size(),8);
        QCOMPARE(expanded.commands,QStringList({"track","layer","layer","in"}));
        QVERIFY(table.read(header+def("self","<F3>","+\n<F3>\n<PGUP>\n"),false).isEmpty());
        const auto cycle = table.expand("<F3>");
        QVERIFY(cycle.depthLimit);
        QCOMPARE(cycle.keys.count("+"),10);
        QCOMPARE(cycle.keys.count("<PGUP>"),10);
        QVERIFY(cycle.commands.isEmpty());
        const auto hundred = def("a","<F1>",QByteArray("+\n").repeated(100));
        const auto twenty = def("b","<F2>",QByteArray("<F1>\n").repeated(20));
        QVERIFY(table.read(header+hundred+twenty+def("c","<F3>","<F2>\n+\n"),false).isEmpty());
        const auto full = table.expand("<F3>");
        QVERIFY(full.queueFull);
        QCOMPARE(full.keys.size(),2000);
        QVERIFY(full.commands.isEmpty());
        QCOMPARE(table.expand("<F2>").commands.size(),2000);
        QVERIFY(table.read(header+step+def("unsafe","<F8>","<F2>\nF\nQ\n"),false).isEmpty());
        QVERIFY(table.expand("<F8>").commands.isEmpty());
        QVERIFY(table.read(header+def("entry","<F7>","<ESC>\n<ESC>\nG\nS\n+\n"),false).isEmpty());
        QVERIFY(table.expand("<F7>").commands.isEmpty());
    }

    void legacyKeyTable() {
        const QByteArray input = "KEYMACROFILE\r\n<DEF>\r\nEXAMPLE\r\n<F7>\r\n<ESC>\r\n<ESC>\r\nP\r\nT\r\n<ENTER>\r\n<ENDDEF>\r\n";
        pt::LegacyKeyTable macros;
        QVERIFY(macros.read(input+"\x1a",false).isEmpty());
        QCOMPARE(macros.encode(),input);
        QCOMPARE(macros.entries().first().action(),QStringLiteral("track"));
        QCOMPARE(macros.entries().first().shortcut(),QStringLiteral("F7"));
        QVERIFY(!macros.read(input,true).isEmpty());
        QVERIFY(!macros.read(input.left(input.size()-10),false).isEmpty());
        QVERIFY(!macros.read(QByteArray(input).replace("P\r\n",QByteArray("P\r\n").repeated(101)),false).isEmpty());
        QCOMPARE(macros.encode(),input);
        QVERIFY(macros.read("KEYMACROFILE\n<DEF>\nNEXT\n<^L>\n+\n<ENDDEF>\n<DEF>\nBAD\n<F8>\n<F8>\n<ENDDEF>\n",true).isEmpty());
        QCOMPARE(macros.entries().at(1).shortcut(),QStringLiteral("Ctrl+L"));
        QVERIFY(macros.entries().last().action().isEmpty());
        QVERIFY(macros.read("KEYMACROFILE\n<DEF>\nQ\n<ALT-F4>\n<PGUP>\n<ENDDEF>\n",false).isEmpty());
        QVERIFY(macros.entries().first().action().isEmpty());
    }

    void mergeOnePadDefinition() {
        pt::LegacyPadTable pads, incoming;
        QVERIFY(pads.add({"old",1,1,80,80,30}).isEmpty());
        QVERIFY(incoming.read("PADMACROFILE\nOLD\n2 2 100 60 0\nEDGE\n3 2 130 90 0\nMARK\n5 1 600 600 0\n",false).isEmpty());
        const auto before=pads.encode(), source=incoming.encode();
        for (const auto name : {"old","ED","edge ","", "unknown"}) QVERIFY(!pads.mergeNamed(incoming,name).isEmpty());
        QCOMPARE(pads.encode(),before);
        QVERIFY(pads.mergeNamed(incoming,"edge").isEmpty());
        QCOMPARE(pads.encode(),before+"EDGE\r\n     3     2   130    90     0\r\n");
        QVERIFY(!pads.mergeNamed(incoming,"EDGE").isEmpty());
        QVERIFY(pads.mergeNamed(incoming,"MARK").isEmpty());
        QCOMPARE(pads.entries().size(),3);
        QCOMPARE(pads.entries().last().shape,5);
        QCOMPARE(incoming.encode(),source);
    }

    void editPadDefinitions() {
        pt::LegacyPadTable pads;
        for (int i=0; i<128; ++i) QVERIFY(pads.add({QStringLiteral("P%1").arg(i),1,1,80,80,30}).isEmpty());
        const auto original=pads.encode();
        for (int row : {-1,128}) QVERIFY(!pads.replace(row,{"NEW",1,1,90,90,30}).isEmpty());
        QVERIFY(!pads.replace(0,{"p1",1,1,90,90,30}).isEmpty());
        QVERIFY(!pads.replace(0,{"P0",1,1,90,90,90}).isEmpty());
        QVERIFY(!pads.replace(0,{"P0",6,1,90,80,0}).isEmpty());
        QCOMPARE(pads.encode(),original);
        QVERIFY(pads.replace(0,{"EDGE",2,2,100,140,0}).isEmpty());
        QVERIFY(pads.replace(5,{"ALIGN",5,1,50000,50000,0}).isEmpty());
        QVERIFY(pads.replace(127,{"LAST",3,1,60,70,20}).isEmpty());
        pt::LegacyPadTable again;
        QVERIFY(again.read(pads.encode(),false).isEmpty());
        QCOMPARE(again.entries().size(),128);
        QCOMPARE(again.entries().first().name,QStringLiteral("EDGE"));
        QCOMPARE(again.entries().at(5).shape,5);
        QCOMPARE(again.entries().at(6).name,QStringLiteral("P6"));
        QCOMPARE(again.entries().last().name,QStringLiteral("LAST"));
    }

    void legacyPadTable() {
        const QByteArray sample = "PADMACROFILE\r\nTESTA\r\n     1     1    84    84    32\r\nEDGE\r\n     2     2   130  1000     0\r\nALIGN\r\n     5     1   510   510     0\r\n";
        pt::LegacyPadTable table;
        QVERIFY(table.read(sample+"\x1a",false).isEmpty());
        QCOMPARE(table.entries().size(),3);
        QCOMPARE(table.encode(),sample);
        QVERIFY(table.entries().at(0).type == 1);
        QVERIFY(!table.read(sample,true).isEmpty());
        QVERIFY(!table.read("PADMACROFILE\nX\n1 1 60 60 30\nY\n2 2 50 100 1",false).isEmpty());
        QVERIFY(!table.read("PADMACROFILE\nX\n1 1 50 50 50",false).isEmpty());
        QVERIFY(!table.read("PADMACROFILE\nX\n6 1 500 500 0\nTRUNC",false).isEmpty());
        QVERIFY(!table.read(sample+"\x1a\nNEW",false).isEmpty());
        QCOMPARE(table.encode(),sample);
        QVERIFY(table.add({"M",6,1,540,540,0}).isEmpty());
        QVERIFY(!table.add({"m",1,1,80,80,30}).isEmpty());
        pt::LegacyPadTable roundtrip;
        QVERIFY(roundtrip.read(table.encode(),false).isEmpty());
        QCOMPARE(roundtrip.encode(),table.encode());
    }

    void padProfileSet() {
        pt::PadProfiles through,smd,profiles;
        QVERIFY(through.add("A",{{500,100},80,30,false,55,60,2,13,"3"}).isEmpty());
        QVERIFY(smd.add("B",{{400,400},90,0,false,88,45,4,6,"2"}).isEmpty());
        QVERIFY(profiles.read(through.encode(),false).isEmpty());
        QVERIFY(profiles.read(smd.encode(),true).isEmpty());
        QCOMPARE(profiles.entries().size(),2);
        QCOMPARE(profiles.entries().value("A").id,0);
        QCOMPARE(profiles.entries().value("B").name,QStringLiteral("P"));
        const auto both=profiles.encode();
        QVERIFY(!profiles.read(smd.encode(),true).isEmpty());
        QVERIFY(!profiles.read("{}",false).isEmpty());
        QCOMPARE(profiles.encode(),both);
        QVERIFY(!profiles.add("C",{{},10,12,false,0}).isEmpty());
    }

    void separateBackups() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        pt::StudioSession s;
        QVERIFY(s.addTrack({100,100},{700,700},12,1));
        QString first, second;
        const auto revision = s.revision();
        QVERIFY(s.backupTo(dir.path(),&first).isEmpty());
        QVERIFY(s.backupTo(dir.path(),&second).isEmpty());
        QVERIFY(first!=second);
        QCOMPARE(s.revision(),revision);
        QVERIFY(s.path().isEmpty() && s.dirty() && !s.ownsOutput());
        pt::StudioSession copy;
        QVERIFY(copy.loadFile(first));
        QCOMPARE(copy.document().encode(),s.document().encode());
        QVERIFY(!s.backupTo(dir.filePath("no-dir"),&first).isEmpty());
        QVERIFY(s.undo());
    }

    void sharedTransactionCursor() {
        pt::StudioSession studio;
        for (int i=1;i<=257;++i) {
            QVERIFY(studio.resizeBoard(3000+i,2000));
            if (i==1) studio.markSaved();
        }
        for (int i=0;i<256;++i) QVERIFY(studio.undo());
        QVERIFY(!studio.canUndo() && !studio.dirty() && studio.canRedo());
        QCOMPARE(studio.document().width,3001);
        QVERIFY(!studio.resizeBoard(0,2000));
        QVERIFY(!studio.dirty() && studio.redo());
        studio.markSaved();
        QVERIFY(studio.undo() && studio.resizeBoard(4000,2000));
        QVERIFY(!studio.canRedo() && studio.dirty());
        QVERIFY(studio.undo() && studio.dirty());
        studio.markSaved();
        for (int i=1;i<=257;++i) QVERIFY(studio.resizeBoard(4000+i,2000));
        while (studio.canUndo()) QVERIFY(studio.undo());
        QVERIFY(studio.dirty());
        QVERIFY(studio.load(studio.document().encode()));
        QVERIFY(!studio.dirty() && !studio.canUndo() && !studio.canRedo());
    }
    void guardedSave() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = dir.filePath(QStringLiteral("owned.pcb"));
        pt::StudioSession s;
        QVERIFY(!s.ownsOutput());
        QVERIFY(s.saveAs(path).isEmpty());
        const auto initial=s.document().encode();
        QVERIFY(s.ownsOutput());
        const auto revision=s.revision();
        QVERIFY(s.addTrack({100,100},{300,300},12,1));
        QString backup;
        QVERIFY(!s.saveOwned(revision,s.path(),&backup).isEmpty());
        QVERIFY(backup.isEmpty());
        QVERIFY(s.saveOwned(s.revision(),s.path(),&backup).isEmpty());
        QVERIFY(!s.dirty());
        QFile copy(backup); QVERIFY(copy.open(QIODevice::ReadOnly)); QCOMPARE(copy.readAll(),initial);
        pt::StudioSession read;
        QVERIFY(read.loadFile(path));
        QVERIFY(!read.ownsOutput());
        QVERIFY(!read.saveOwned(read.revision(),path,nullptr).isEmpty());
        QVERIFY(s.undo()); QVERIFY(s.dirty());
        QFile changed(path); QVERIFY(changed.open(QIODevice::Append)); QCOMPARE(changed.write("other"),5); changed.close();
        QVERIFY(!s.outputConflict().isEmpty());
        QVERIFY(!s.saveOwned(s.revision(),s.path(),&backup).isEmpty());
        QVERIFY(s.dirty());
        QVERIFY(changed.open(QIODevice::ReadOnly)); QCOMPARE(changed.readAll(),read.document().encode()+"other");
    }

    void drillCoordinates() {
        pt::StudioSession s;
        QVERIFY(pt::drillOutput(*s.snapshot(),true,false).bytes.isEmpty());
        QVERIFY(s.addHole({100,100},30,12,true));
        QVERIFY(s.addHole({1100,100},60,30,false));
        QVERIFY(s.addPad({{500,500},80,0,false,0,80,2,1}));
        QVERIFY(s.addPart({100,600}));
        const auto board=s.snapshot();
        const auto metric=pt::drillOutput(*board,true,false);
        QCOMPARE(metric.bytes,QByteArray("M48\r\nMETRIC\r\nT01C0.3048\r\nT02C0.7620\r\n%\r\nG90\r\nG05\r\nT01\r\nX2.5400Y2.5400\r\nT02\r\nX27.9400Y2.5400\r\nX2.5400Y15.2400\r\nX10.1600Y15.2400\r\nM30\r\n"));
        QVERIFY(pt::drillOutput(*board,false,false).bytes.contains("T01C0.012\r\nT02C0.030"));
        QVERIFY(pt::drillOutput(*board,true,true).bytes.contains("T02,0.7620,30,3"));
        QVERIFY(s.addHole({100,100},40,20,true));
        QVERIFY(!pt::drillOutput(*s.snapshot(),true,false).error.isEmpty());
    }

    void redundantTrackIntervals() {
        pt::StudioSession s;
        QVERIFY(s.addTrack({300,800},{500,700},12,1));
        QVERIFY(s.addTrack({500,700},{300,800},12,1));
        QVERIFY(s.addTrack({1100,400},{100,900},12,1));
        QVERIFY(s.addTrack({300,800},{500,700},13,1));
        QVERIFY(s.addTrack({300,800},{500,700},12,6));
        QVERIFY(s.addTrack({900,500},{1300,300},12,1));
        QVERIFY(s.addTrack({301,800},{501,700},12,1));
        QVERIFY(s.addTrack({2000,300},{2000,1300},12,6));
        QVERIFY(s.addTrack({2000,1200},{2000,400},12,6));
        const auto before = s.document().encode();
        const auto exact = s.document().redundantTracks(0,false);
        QCOMPARE(exact.size(),1);
        QCOMPARE(exact.value(1,-1),0);
        const auto all = s.document().redundantTracks(0,true);
        QCOMPARE(all.size(),3);
        QCOMPARE(all.value(0,-1),2);
        QCOMPARE(all.value(1,-1),2);
        QCOMPARE(all.value(8,-1),7);
        QCOMPARE(s.document().redundantTracks(1,true).size(),2);
        QVERIFY(s.editBlock(all.keys(),s.revision(),pt::BlockAction::Remove,{},1));
        QVERIFY(s.document().redundantTracks(0,true).isEmpty());
        QCOMPARE(s.document().tracks.size(),6);
        QVERIFY(s.undo());
        QCOMPARE(s.document().encode(),before);
        auto silk = s.document();
        for (auto& track : silk.tracks) track.layer = 7;
        QVERIFY(silk.redundantTracks(0,true).isEmpty());
    }

    void partLocksCoverEditsAndHistory() {
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500}));
        const auto rev = s.revision();
        const auto board = s.document().encode();
        QVERIFY(!s.setPartLocked(99,true));
        QVERIFY(s.setPartLocked(1,true));
        QVERIFY(!s.canUndo() && !s.undo());
        QVERIFY(!s.editPart(1,pt::PartAction::Rotate));
        QVERIFY(!s.moveItem(0,rev,{0,100}));
        QVERIFY(!s.removeItem(0,rev));
        QVERIFY(!s.explodePart(1));
        QCOMPARE(s.revision(),rev);
        QCOMPARE(s.document().encode(),board);
        QVERIFY(s.addHole({1100,500},40,20,false));
        const auto mixed = s.document().encode();
        QVERIFY(!s.editBlock({0,1},s.revision(),pt::BlockAction::Move,{0,100},1));
        QVERIFY(!s.editBlock({0,1},s.revision(),pt::BlockAction::Remove,{},1));
        QCOMPARE(s.document().encode(),mixed);
        QCOMPARE(s.deletedCount(),0);
        QVERIFY(s.undo());
        QVERIFY(!s.canUndo());
        QVERIFY(s.redo());
        QVERIFY(s.setPartLocked(1,false));
        QVERIFY(s.editPart(1,pt::PartAction::Rotate));
        QVERIFY(s.undo());
        QVERIFY(s.setPartLocked(1,true));
        QVERIFY(!s.redo());
        QVERIFY(!s.load("invalid"));
        QVERIFY(s.partLocked(1));
        QVERIFY(s.load(board));
        QVERIFY(!s.partLocked(1));
    }

    void staleDeleteAfterRowShift() {
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500}));
        const auto before = s.revision();
        QVERIFY(s.addTrack({200,100},{700,100},12,1));
        QVERIFY(!s.removeItem(0,before));
        QCOMPARE(s.deletedCount(),0);
        QCOMPARE(s.document().tracks.size(),1);
        QVERIFY(s.removeItem(1,s.revision()));
        QVERIFY(s.document().parts.isEmpty());
        QCOMPARE(s.deletedCount(),1);
        QVERIFY(s.undo());
        QCOMPARE(s.document().parts.first().number,1);
        QCOMPARE(s.deletedCount(),0);
    }

    void deletionStackBeyondUndoHistory() {
        pt::StudioSession s;
        QVERIFY(s.resizeBoard(10000,10000));
        QVERIFY(s.addTrack({200,100},{300,100},12,1));
        for (int n=0; n<4; ++n) QVERIFY(s.repeatPlacement(1000,{0,2}));
        QVERIFY(s.addHole({1000,100},50,20,true));
        QVERIFY(s.repeatPlacement(999,{0,2}));
        QList<qsizetype> rows;
        for (qsizetype i=0;i<s.document().itemCount();++i) rows.append(i);
        QCOMPARE(rows.size(),5001);
        const auto firstRetained=s.document().tracks.at(1).id;
        QVERIFY(s.editBlock(rows,s.revision(),pt::BlockAction::Remove,{},1));
        QCOMPARE(s.deletedCount(),5000);
        QVERIFY(!s.undelete(5001));
        for (int n=0;n<260;++n) QVERIFY(s.resizeBoard(10001+n,10000));
        QCOMPARE(s.deletedCount(),5000);
        QVERIFY(s.undelete(1));
        QCOMPARE(s.document().holes.size(),1);
        QVERIFY(s.undo());
        QVERIFY(s.undelete(5000));
        QCOMPARE(s.document().tracks.first().id,firstRetained);
        QCOMPARE(s.document().tracks.size(),4000);
        QCOMPARE(s.document().holes.size(),1000);
        QCOMPARE(s.deletedCount(),0);
        QVERIFY(s.undo()); QCOMPARE(s.deletedCount(),5000);
        QVERIFY(s.redo()); QCOMPARE(s.deletedCount(),0);
    }

    void recoverDeletedObjects() {
        pt::StudioSession s;
        QVERIFY(s.addPart({500,500}));
        QVERIFY(s.addHole({900,500},40,20,true));
        const auto id=s.document().holes.first().id;
        QVERIFY(s.editPart(1,pt::PartAction::Remove));
        QVERIFY(s.removeItem(0,s.revision()));
        QCOMPARE(s.deletedCount(),2);
        QVERIFY(s.addTrack({200,100},{700,100},12,1));
        QVERIFY(s.undelete(1));
        QCOMPARE(s.document().holes.first().id,id);
        QVERIFY(s.undo());
        QCOMPARE(s.deletedCount(),2);
        QVERIFY(s.undelete(2));
        QCOMPARE(s.document().parts.first().number,1);
        QCOMPARE(s.document().tracks.size(),1);
        QCOMPARE(s.deletedCount(),0);
        QVERIFY(!s.canRedo());
        QVERIFY(s.removeItem(1,s.revision()));
        QVERIFY(s.resizeBoard(845,800));
        QVERIFY(!s.undelete(1));
        QCOMPARE(s.deletedCount(),1);
        QVERIFY(s.load(s.document().encode()));
        QCOMPARE(s.deletedCount(),0);
    }

    void repeatTemplate() {
        pt::StudioSession s;
        QVERIFY(!s.repeatPlacement(1,{100,0}));
        QVERIFY(s.addHole({200,200},40,20,false));
        QVERIFY(s.repeatPlacement(3,{100,100}));
        QCOMPARE(s.document().holes.size(),4);
        QCOMPARE(s.document().holes.last().center,QPoint(500,500));
        QVERIFY(s.repeatPlacement(1,{100,0}));
        QCOMPARE(s.document().holes.last().center,QPoint(600,500));
        QVERIFY(s.undo());
        QVERIFY(!s.repeatPlacement(1000,{10000,0}));
        QVERIFY(s.canRedo());
        QVERIFY(s.repeatPlacement(1,{0,200}));
        QCOMPARE(s.document().holes.last().center,QPoint(500,700));
        QVERIFY(!s.canRedo());
        QVERIFY(s.load(s.document().encode()));
        QVERIFY(!s.lastPlacement());
    }

    void exactTrackBreak() {
        pt::StudioSession s;
        QVERIFY(s.addTrack({101,200},{161,245},19,3));
        const auto before = s.document().encode();
        const auto rev = s.revision();
        const auto id = s.document().tracks.first().id;
        QVERIFY(!s.splitTrack(0,rev,{101,200}));
        QVERIFY(!s.splitTrack(0,rev,{105,204}));
        QVERIFY(!s.splitTrack(0,rev,{165,248}));
        QVERIFY(s.splitTrack(0,rev,{105,203}));
        QCOMPARE(s.document().tracks.first().id,id);
        QCOMPARE(s.document().tracks.first().end,QPoint(105,203));
        QCOMPARE(s.document().tracks.last().start,QPoint(105,203));
        QCOMPARE(s.document().tracks.last().width,19);
        QCOMPARE(s.document().tracks.last().layer,3);
        const auto tail = s.document().tracks.last().id;
        QVERIFY(tail != id && tail);
        QVERIFY(s.undo());
        QCOMPARE(s.document().encode(),before);
        QVERIFY(!s.splitTrack(0,rev,{105,203}));
        QVERIFY(s.redo());
        QCOMPARE(s.document().tracks.last().id,tail);
        QVERIFY(s.undo());
        QVERIFY(s.splitTrack(0,s.revision(),{109,206}));
        QVERIFY(s.document().tracks.last().id > tail);
    }

    void pcbFileBlocks() {
        pt::StudioSession source;
        QVERIFY(source.addPart({500,500}));
        QVERIFY(source.addTrack({500,500},{500,900},12,2));
        QVERIFY(source.addHole({1000,600},60,20,true));
        QVERIFY(source.addHole({1100,600},84,31,false));
        QVERIFY(source.addArc({{600,1000},120,15,12,7}));
        QVERIFY(source.addText({{1300,500},"TEST"}));
        QVERIFY(source.addZone({500,1300},{1000,1500},1));
        const auto bytes = source.document().pcbBlockBytes({200,200,1800,1500},0);
        QVERIFY(bytes.startsWith("PCB FILE 4\r\nFT\r\n300 300 300 700 12 2\r\n"));
        QVERIFY(!bytes.contains(" 8 11 0\r\n"));
        QVERIFY(bytes.endsWith("ENDPCB\r\n"));
        pt::StudioSession target;
        QVERIFY(target.addPart({200,200}));
        const auto prior = target.document().encode();
        QString error;
        QVERIFY2(target.insertPcbBlock(bytes,{700,200},&error),qPrintable(error));
        QCOMPARE(target.document().itemCount(),8);
        QCOMPARE(target.document().parts.last().number,2);
        QCOMPARE(target.document().parts.last().origin,QPoint(1000,500));
        QCOMPARE(target.document().holes.last().center,QPoint(1600,600));
        QVERIFY(target.undo());
        QVERIFY(!target.insertPcbBlock(bytes,{2700,600}));
        QVERIFY(!target.insertPcbBlock(prior,{}));
        QVERIFY(!target.insertPcbBlock("PCB FILE 4\nFT\n0 0 100 0 12 1 1\nENDPCB\n",{100,100}));
        QVERIFY(!target.insertPcbBlock("PCB FILE 4\nFP\n0 0 80 80 1 30 1 13\nA\nENDPCB\n",{100,100}));
        QVERIFY(!target.insertPcbBlock("PCB FILE 4\nFT\n0 0 100 0 12 1\nNETDEF\nN\n(\nR1-1\n)\nENDPCB\n",{100,100}));
        QCOMPARE(target.document().encode(),prior);
        QVERIFY(target.canRedo());
        QVERIFY(target.insertPcbBlock("PCB FILE 4\nFT\n -100  0 100 0 12 1 0\nENDPCB\n\x1a",{500,500}));
        QCOMPARE(target.document().tracks.last().start,QPoint(400,500));
    }

    void blockFiles() {
        pt::StudioSession s;
        QVERIFY(s.addPart({400,400}));
        QVERIFY(s.addTrack({400,400},{800,400},12,1));
        const auto before = s.document().encode();
        auto block = s.document().blockBytes({200,200,800,600},0);
        QVERIFY(block.startsWith("PT RENEW BLOCK 1\r\nPCB FILE 4\r\n"));
        QVERIFY(!s.insertBlock(before,{0,0}));
        QVERIFY(!s.insertBlock(block,{2900,0}));
        QCOMPARE(s.document().encode(),before);
        QVERIFY(s.insertBlock(block,{1200,200}));
        QCOMPARE(s.document().parts.last().number,2);
        QCOMPARE(s.document().parts.last().origin,QPoint(1400,400));
        QCOMPARE(s.document().tracks.last().start,QPoint(1400,400));
        QVERIFY(s.undo());
        QCOMPARE(s.document().encode(),before);
        QVERIFY(!s.insertBlock(block + "\r\n",{0,0}));
        QVERIFY(s.canRedo());
    }

    void matchingProperties() {
        pt::StudioSession s;
        QVERIFY(s.addTrack({100,100},{600,100},12,1));
        QVERIFY(s.addTrack({10,10},{500,10},12,5));
        QVERIFY(s.addTrack({200,200},{800,200},20,1));
        QVERIFY(s.addHole({400,400},40,20,true));
        QVERIFY(s.addHole({800,400},60,20,false));
        QCOMPARE(s.document().matchingSizes(0,false).size(),2);
        QCOMPARE(s.document().matchingSizes(0,true).size(),3);
        QCOMPARE(s.document().matchingSizes(3,true).size(),1);
        auto t=s.document().tracks.first();
        t.start={20,150}; t.width=22;
        const auto before=s.document().encode();
        QVERIFY(!s.changeSizes(0,s.revision(),t,false));
        QCOMPARE(s.document().encode(),before);
        t.width=16;
        QVERIFY(s.changeSizes(0,s.revision(),t,false));
        QCOMPARE(s.document().tracks.first().start,QPoint(100,100));
        QCOMPARE(s.document().tracks.at(1).width,16);
        QCOMPARE(s.document().tracks.at(1).layer,5);
        QCOMPARE(s.document().tracks.last().width,20);
        QVERIFY(s.undo());
        QCOMPARE(s.document().encode(),before);
    }

    void mixedBlocks() {
        pt::StudioSession s;
        QVERIFY(s.addTrack({200,200},{300,200},12,1));
        QVERIFY(s.addPart({200,400}));
        QVERIFY(s.addZone({1000,800},{1100,1000},6));
        QVERIFY(s.addHole({200,800},40,20,true));
        const QRectF box(0,0,700,1000);
        const auto rows = s.document().blockRows(box,0);
        QCOMPARE(rows.size(),3);
        QCOMPARE(s.document().blockRows(box,1).size(),1);
        QCOMPARE(s.document().blockRows(box,0,true).size(),1);
        QVERIFY(s.document().blockRows({250,150,200,200},1,true).isEmpty());
        const auto bytes = s.document().encode();
        const auto rev = s.revision();
        QVERIFY(!s.editBlock(rows,rev,pt::BlockAction::Move,{-500,0},1));
        QVERIFY(s.editBlock(rows,rev,pt::BlockAction::Copy,{650,0},2));
        QCOMPARE(s.document().parts.size(),3);
        QCOMPARE(s.document().parts.last().number,3);
        QCOMPARE(s.document().tracks.last().start,QPoint(1500,200));
        QVERIFY(!s.editBlock(rows,rev,pt::BlockAction::Remove,{},1));
        QVERIFY(s.undo());
        QCOMPARE(s.document().encode(),bytes);
        QVERIFY(s.editBlock(rows,s.revision(),pt::BlockAction::Remove,{},1));
        QCOMPARE(s.document().itemCount(),1);
        QVERIFY(s.undo());
        QVERIFY(s.editBlock(rows,s.revision(),pt::BlockAction::Move,{50,50},1));
        QCOMPARE(s.document().holes.first().center,QPoint(250,850));
        QVERIFY(s.load(s.document().encode()));
    }

    void pinDrag() {
        pt::StudioSession s;
        s.setDragPins(true);
        QVERIFY(s.addPart({500,500}));
        QVERIFY(s.addTrack({500,500},{100,500},12,1));
        QVERIFY(s.addTrack({800,500},{900,500},12,6));
        QVERIFY(s.addTrack({501,500},{501,900},12,1));
        const auto original = s.document().encode();
        QVERIFY(s.editPart(1,pt::PartAction::Rotate));
        QCOMPARE(s.document().tracks.at(1).start,QPoint(500,800));
        QCOMPARE(s.document().tracks.last().start,QPoint(501,500));
        QVERIFY(s.moveItem(3,s.revision(),{100,0}));
        QCOMPARE(s.document().tracks.at(0).start,QPoint(600,500));
        QVERIFY(s.undo());
        QVERIFY(s.undo());
        QCOMPARE(s.document().encode(),original);
        QVERIFY(!s.editPart(1,pt::PartAction::Move,{100,500}));
        QVERIFY(s.canRedo());
        QVERIFY(s.addHole({500,500},80,30,true));
        QVERIFY(!s.editPart(1,pt::PartAction::Move,{400,300}));
        s.setDragPins(false);
        QVERIFY(s.editPart(1,pt::PartAction::Move,{400,300}));
        QCOMPARE(s.document().tracks.first().start,QPoint(500,500));
    }

    void roundedRoutes() {
        int mask = 1;
        for (auto d : {QPoint(400,-400),QPoint(-400,-400),QPoint(-400,400),QPoint(400,400)}) {
            pt::StudioSession s;
            const QPoint start(1000,1000);
            QVERIFY(s.addRoundedRoute(start,start+d,100,20,2));
            QCOMPARE(s.document().tracks.size(),2);
            const auto& arc = s.document().arcs.first();
            QCOMPARE(arc.quadrants,mask);
            QCOMPARE(QLineF(s.document().tracks.at(0).end,arc.center).length(),100.0);
            QCOMPARE(QLineF(s.document().tracks.at(1).start,arc.center).length(),100.0);
            mask <<= 1;
            const auto bytes = s.document().encode();
            QVERIFY(s.undo());
            QVERIFY(!s.dirty());
            QVERIFY(!s.addRoundedRoute(start,start+d,401,20,2));
            QVERIFY(s.redo());
            QVERIFY(s.load(bytes));
        }
        pt::StudioSession s;
        QVERIFY(s.addRoundedRoute({200,200},{300,300},100,12,1));
        QVERIFY(s.document().tracks.isEmpty());
        QCOMPARE(s.document().arcs.size(),1);
    }

    void continuousExistingHolesOnly() {
        pt::StudioSession s;
        const auto reuse=pt::ViaPolicy::ExistingOnly;
        const QList<pt::StudioVertex> path{{{200,200},1},{{500,500},1},{{800,500},6},{{900,600},3}};
        QString error;
        QVERIFY(!s.addPolyline(path,12,50,20,&error,reuse));
        QVERIFY(error.contains("500, 500"));
        QVERIFY(!s.dirty());
        QVERIFY(s.addHole({500,500},50,20,true));
        const auto before=s.document().encode();
        const auto revision=s.revision();
        QVERIFY(!s.addPolyline(path,12,50,20,&error,reuse));
        QVERIFY(error.contains("800, 500"));
        QCOMPARE(s.revision(),revision);
        QCOMPARE(s.document().encode(),before);
        QVERIFY(s.addHole({800,500},60,24,false));
        QVERIFY(s.addPolyline(path,12,50,20,&error,reuse));
        QCOMPARE(s.document().tracks.size(),3);
        QCOMPARE(s.document().holes.size(),2);
        QVERIFY(s.undo());
        QVERIFY(s.document().tracks.isEmpty());
        QCOMPARE(s.document().holes.size(),2);
        pt::StudioSession component;
        QVERIFY(component.addPart({500,500}));
        QVERIFY(component.addPolyline(path,12,50,20,&error,reuse));
        QVERIFY(component.document().holes.isEmpty());
        pt::StudioSession smd;
        QVERIFY(smd.addPad({{500,500},60,0,false,0,60,2,1}));
        QVERIFY(!smd.addPolyline(path,12,50,20,&error,reuse));
        QVERIFY(smd.document().tracks.isEmpty());
        QVERIFY(smd.addPolyline(path.mid(0,2),12,50,20,&error,reuse));
    }

    void continuousRouting() {
        pt::StudioSession s;
        const QList<pt::StudioVertex> path{{{200,200},1},{{500,500},1},{{800,500},6},{{900,600},6}};
        QVERIFY(!s.addPolyline(path,12,20,20));
        QVERIFY(!s.addPolyline({{{0,0},1},{{100,110},1}},12,40,20));
        QVERIFY(!s.dirty());
        QVERIFY(s.addPolyline(path,12,40,20));
        QCOMPARE(s.document().holes.size(),1);
        QCOMPARE(s.document().holes.first().center,QPoint(500,500));
        QCOMPARE(s.document().tracks.size(),3);
        QCOMPARE(s.document().tracks.at(1).layer,6);
        const auto bytes = s.document().encode();
        QVERIFY(s.undo());
        QVERIFY(!s.dirty());
        QVERIFY(s.document().holes.isEmpty());
        QVERIFY(s.redo());
        QVERIFY(s.load(bytes));
        QVERIFY(s.addPolyline(path,12,40,20));
        QCOMPARE(s.document().holes.size(),1);
        pt::StudioSession blocked;
        QVERIFY(blocked.addPad({{500,500},60,0,false,0,60,2,1}));
        QVERIFY(!blocked.addPolyline(path,12,40,20));
        QVERIFY(blocked.document().tracks.isEmpty());
    }

    void keepout() {
        pt::StudioSession s;
        QVERIFY(s.addZone({500,500},{900,900},12));
        const auto bytes = s.document().encode();
        QVERIFY(bytes.contains("FF\r\n500 500 900 900 12\r\n"));
        QVERIFY(s.load(bytes));
        QCOMPARE(s.document().inspect().violations,0);
        for (int layer=1; layer<=6; ++layer) {
            QVERIFY(!s.addTrack({200,700},{1100,700},10,layer));
            QVERIFY(!s.addTrack({200,495},{1100,495},10,layer));
            QCOMPARE(s.document().hits({700,700},layer,0).size(),1);
        }
        QVERIFY(!s.addZone({600,600},{1200,1000},2));
        QVERIFY(!s.addHole({480,700},40,20,true));
        QVERIFY(!s.addPart({300,700}));
        QVERIFY(!s.addRoute({200,200},{700,1000},12,6));
        QCOMPARE(s.document().encode(),bytes);
        QVERIFY(s.addTrack({200,494},{1100,494},10,4));
        QVERIFY(!s.moveItem(1,s.revision(),{0,-1}));
        QVERIFY(s.removeItem(1,s.revision()));
        QVERIFY(s.undo());
        QVERIFY(s.load(s.document().encode()));
    }

    void concaveBoard() {
        pt::StudioSession s;
        const QList<QPoint> points{{0,0},{1000,0},{1000,1000},{600,1000},{600,400},{400,400},{400,1000},{0,1000}};
        QVERIFY(!s.setOutline({{0,0},{500,500},{500,0},{0,500}}));
        QVERIFY(!s.setOutline({{0,0},{500,0},{500,0},{0,500}}));
        QVERIFY(s.setOutline(points));
        const auto bytes = s.document().encode();
        QVERIFY(!s.addTrack({100,700},{900,700},10,1));
        QVERIFY(!s.addTrack({100,399},{900,399},10,1));
        QVERIFY(!s.addZone({200,200},{800,800},6));
        QVERIFY(!s.addHole({500,600},80,20,true));
        QVERIFY(s.addTrack({100,390},{900,390},10,1));
        QCOMPARE(s.document().inspect().violations,1);
        QVERIFY(s.undo());
        QCOMPARE(s.document().encode(),bytes);
        QVERIFY(s.undo());
        QVERIFY(s.document().outline.isEmpty());
        QVERIFY(s.load(bytes));
        QCOMPARE(s.document().outline,points);
        QVERIFY(!s.load(QByteArray(bytes).replace("1000 0 1000 1000", "1000 0 999 1000")));
        QVERIFY(s.resizeBoard(1000,1000));
        QVERIFY(s.document().outline.isEmpty());
    }

    void innerLayers() {
        pt::StudioSession s;
        for (int l=2; l<=5; ++l) {
            QVERIFY(s.addRoute({100,100*l},{500,100*l},12,l));
            QVERIFY(s.addZone({800,800},{900,900},l));
            QVERIFY(s.addArc({{1000,1000},100,1,10,l}));
            QVERIFY(s.addText({{1300,1100},QStringLiteral("A"),60,0,10,l}));
            QVERIFY(!s.addPad({{200,400},60,0,false,0,60,1,l}));
        }
        QVERIFY(s.load(s.document().encode()));
        QCOMPARE(s.document().hits({300,300},3,0).size(),1);
        QCOMPARE(s.document().hits({300,300},2,0).size(),0);
        QCOMPARE(s.document().hits({850,850},4,0).size(),1);
        QCOMPARE(s.document().hits({850,850},6,0).size(),0);
        QCOMPARE(s.document().snap({102,300},3,5),QPoint(100,300));
        QCOMPARE(s.document().snap({102,300},1,5),QPoint(102,300));
        QVERIFY(!s.addTrack({100,100},{200,100},10,9));
        QVERIFY(!s.addZone({100,100},{200,200},10));
    }

    void boardLabels() {
        pt::StudioSession s;
        QVERIFY(!s.addText({{100,100},QStringLiteral("中文")}));
        QVERIFY(!s.addText({{100,100},QStringLiteral("A\nB")}));
        QVERIFY(!s.addText({{100,100},QString(33, 'A')}));
        QVERIFY(!s.addText({{100,100},QStringLiteral("ENDPCB"),100,0,6,7,true}));
        for (int d=0; d<4; ++d) {
            for (bool mirror : {false,true}) {
                pt::StudioText t{{1500,1000},QStringLiteral("ENDPCB"),100,d,6,7,mirror};
                QVERIFY(s.addText(t));
                const auto bytes = s.document().encode();
                QVERIFY(bytes.endsWith("FS\r\n1500 1000 100 " + QByteArray::number(d + (mirror?16:0)) + " 6 7\r\nENDPCB\r\nENDPCB\r\n"));
                QVERIFY(s.load(bytes));
                QCOMPARE(s.document().texts.last().mirrored, mirror);
                QCOMPARE(s.document().texts.last().direction, d);
            }
        }
        QCOMPARE(s.document().hits({1500,1000},6,0).size(),0);
        QCOMPARE(s.document().hits({1500,1000},1,0).size(),8);
        QVERIFY(s.moveItem(0,s.revision(),{100,0}));
        QVERIFY(s.removeItem(0,s.revision()));
        QVERIFY(s.undo());
        QCOMPARE(s.document().texts.first().position,QPoint(1600,1000));
        QVERIFY(s.addHole({500,500},50,20,true));
        QVERIFY(s.load(s.document().encode()));
    }

    void quadrantArcs() {
        pt::StudioSession s;
        QVERIFY(!s.addArc({{100,100},200,15,12,1}));
        QVERIFY(!s.addArc({{100,100},200,0,12,1}));
        QVERIFY(s.addArc({{100,100},200,1,12,1}));
        QVERIFY(s.document().hits({100,100},1,0).isEmpty());
        QVERIFY(s.document().hits({-100,100},1,0).isEmpty());
        QCOMPARE(s.document().hits({100,300},1,0).size(),1);
        QCOMPARE(s.document().hits({100,300},6,0).size(),0);
        QVERIFY(s.moveItem(0,s.revision(),{500,500}));
        QVERIFY(s.replaceItem(0,s.revision(),pt::StudioArc{{600,600},200,10,6,13}));
        QCOMPARE(s.document().inspect().violations,1);
        const auto bytes = s.document().encode();
        QVERIFY(bytes.endsWith("FA\r\n600 600 200 10 6 13\r\nENDPCB\r\n"));
        QVERIFY(s.load(bytes));
        QCOMPARE(s.document().hits({400,600},6,0).size(),1);
        QVERIFY(s.addTrack({100,100},{300,300},10,1));
        QVERIFY(s.removeItem(1,s.revision()));
        QVERIFY(s.document().arcs.isEmpty());
        QVERIFY(s.undo());
        QCOMPARE(s.document().arcs.first().quadrants,10);
    }

    void surfacePads() {
        pt::StudioSession s;
        for (int shape = 1; shape <= 4; ++shape) {
            const QPoint center(shape * 300, 500);
            QVERIFY(s.addPad({center,120,0,false,0,60,shape,6,QString::number(shape)}));
            QCOMPARE(s.document().hits(center, 1, 0).size(), 0);
            QCOMPARE(s.document().hits(center, 6, 0).size(), 1);
            QCOMPARE(s.document().hits(center+QPoint(59,29), 6, 0).size(), shape == 2 ? 1 : 0);
        }
        QCOMPARE(s.document().inspect().violations, 0);
        QCOMPARE(s.document().snap({303,500}, 1, 9), QPoint(303,500));
        QCOMPARE(s.document().snap({303,500}, 6, 9), QPoint(300,500));
        QVERIFY(!s.addPad({{100,100},120,20,false,0,60,2,1,QStringLiteral("A")}));
        QVERIFY(!s.addPad({{100,100},120,0,false,0,60,2,13,QStringLiteral("A")}));
        QVERIFY(!s.addPad({{100,100},120,0,false,0,60,2,6,QStringLiteral("A\\n\n")}));
        QVERIFY(!s.addPad({{100,100},60,0,false,0,300,2,6,QStringLiteral("A")}));
        const auto bytes = s.document().encode();
        QVERIFY(bytes.contains("FP\r\n600 500 120 60 2 0 0 6\r\n2\r\n"));
        QVERIFY(s.load(bytes));
        QCOMPARE(s.document().holes.at(2).shape, 3);
        QCOMPARE(s.document().holes.last().sizeY(), 60);
        QCOMPARE(s.document().encode(),bytes);
    }

    void objectProperties() {
        pt::StudioSession s;
        QVERIFY(s.addTrack({100,100},{500,500},10,1));
        QVERIFY(s.addHole({200,200},50,25,true));
        QVERIFY(s.addPart({800,500}));
        QVERIFY(s.addZone({100,100},{200,200},1));
        const auto revision = s.revision();
        auto t = std::get<pt::StudioItem>(*s.document().item(0));
        QVERIFY(!s.replaceItem(0,revision,t));
        t.width = 30; t.layer = 6; t.id = 12345;
        QVERIFY(s.replaceItem(0,revision,t));
        QCOMPARE(s.document().tracks.first().id, quint64(1));
        QVERIFY(!s.replaceItem(0,revision,t));
        QVERIFY(!s.replaceItem(1,s.revision(),t));
        auto hole = s.document().holes.first();
        hole.drill = 60;
        QVERIFY(!s.replaceItem(1,s.revision(),hole));
        hole.diameter = 100;
        QVERIFY(s.replaceItem(1,s.revision(),hole));
        QVERIFY(s.replaceItem(2,s.revision(),pt::StudioPart{8,{900,800},1}));
        QVERIFY(s.replaceItem(3,s.revision(),pt::StudioZone{{150,150},{250,250},6,0}));
        QVERIFY(s.undo());
        QCOMPARE(s.document().zones.first().layer, 1);
        QVERIFY(s.redo());
        QVERIFY(s.addPart({1400,500}));
        QCOMPARE(s.document().parts.last().number, 9);
        const auto bytes = s.document().encode();
        QVERIFY(s.load(bytes));
        QCOMPARE(s.document().tracks.first().width, 30);
        QCOMPARE(s.document().holes.first().drill, 60);
        QCOMPARE(s.document().zones.first().layer, 6);
    }

    void selectAndMove() {
        pt::StudioSession s;
        QVERIFY(s.addZone({50,50},{900,900},1));
        QVERIFY(s.addHole({100,100},60,20,true));
        QVERIFY(s.addPart({500,500}));
        QVERIFY(s.addTrack({100,100},{500,500},20,1));
        QCOMPARE(s.document().hits({100,100},1,0), QList<qsizetype>({1,0,3}));
        QCOMPARE(s.document().hits({100,100},6,0), QList<qsizetype>({1}));
        QVERIFY(s.document().hits({600,500},6,0).isEmpty());
        QCOMPARE(s.document().hits({500,500},6,0), QList<qsizetype>({2}));
        QCOMPARE(s.document().hits({600,500},1,0), QList<qsizetype>({2,3}));
        QCOMPARE(s.document().hits({100,400},1,0), QList<qsizetype>({3}));
        auto before = s.document().encode();
        const auto stale = s.revision();
        for (int i=0; i<4; ++i) {
            const auto bounds = s.document().itemBounds(i);
            QVERIFY(s.moveItem(i,s.revision(),{100,200}));
            QCOMPARE(s.document().itemBounds(i), bounds.translated(100,200));
            QVERIFY(!s.moveItem(i,stale,{10,10}));
            QVERIFY(!s.moveItem(i,s.revision(),{-2000,0}));
            QVERIFY(s.undo());
            QCOMPARE(s.document().encode(),before);
        }
        QVERIFY(!s.moveItem(4,s.revision(),{100,100}));
    }

    void edgePanStopsOutsideView() {
        const QSize size(800,600);
        QCOMPARE(pt::StudioViewport::edgePan({10,40},size),QPoint(10,10));
        QCOMPARE(pt::StudioViewport::edgePan({790,590},size),QPoint(-10,-10));
        for (auto p : {QPoint(400,300),QPoint(0,25),QPoint(800,400),QPoint(-1,400)})
            QVERIFY(pt::StudioViewport::edgePan(p,size).isNull());
    }

    void relativeCoordinates() {
        pt::StudioViewport view;
        view.configure({0,0,600,400},{3000,2000});
        const auto before=view.project({1200,400});
        view.setOrigin({1300,100});
        QCOMPARE(view.coordinates({1200,400}),QPoint(-100,300));
        QCOMPARE(view.absolute({-100,300}),QPoint(1200,400));
        QCOMPARE(view.project({1200,400}),before);
        view.centerOn(view.absolute({-100,300}));
        QCOMPARE(view.unproject({300,200}),QPointF(1200,400));
        view.setRelative(false);
        QCOMPARE(view.coordinates({1200,400}),QPoint(1200,400));
    }

    void navigationKeepsBoardCoordinates() {
        pt::StudioViewport view;
        view.configure({0,0,600,400}, {3000,2000});
        QCOMPARE(view.project({0,0}), QPointF(0,400));
        QCOMPARE(view.unproject({400,100}), QPointF(2000,1500));
        view.zoomAt(2, {400,100});
        QCOMPARE(view.project({2000,1500}), QPointF(400,100));
        view.pan({40,-80});
        QCOMPARE(view.project({2000,1500}), QPointF(440,20));
        const auto center = view.unproject({300,200});
        view.configure({0,0,800,600}, {3000,2000});
        QCOMPARE(view.unproject({400,300}), center);
        view.zoomBy(1000);
        QCOMPARE(view.zoom(), 64.0);
        const auto beforeLimit = view.unproject({230,130});
        view.zoomAt(1000, {230,130});
        QCOMPARE(view.unproject({230,130}), beforeLimit);
        view.pan({1e7,1e7});
        QCOMPARE(view.unproject({400,300}), QPointF(0,2000));
        view.zoomBy(0.0001);
        QCOMPARE(view.zoom(), 0.125);
        view.fit();
        QCOMPARE(view.unproject({400,300}), QPointF(1500,1000));
        view.pan({500,0});
        view.configure({0,0,600,400}, {50000,200});
        QCOMPARE(view.unproject({300,200}), QPointF(25000,100));
    }

    void projectChecks() {
        pt::StudioSession s;
        QVERIFY(s.addTrack({14,14}, {200,14}, 8, 6));
        QVERIFY(s.addHole({500,500},22,12,true));
        QVERIFY(s.addHole({522,500},22,12,false));
        QVERIFY(s.addPart({900,500}));
        QVERIFY(s.addZone({10,10},{50,50},1));
        QCOMPARE(s.document().inspect().violations, 0);
        const auto rev = s.revision();
        QVERIFY(s.addTrack({5,5},{200,5},7,1));
        QVERIFY(s.addHole({1200,500},18,10,true));
        QVERIFY(s.addZone({0,0},{50,50},6));
        const auto report = s.document().inspect();
        QCOMPARE(report.violations, 6);
        QCOMPARE(report.items.size(), 8);
        QVERIFY(report.findings.join('\n').contains(QStringLiteral("R1-2")));
        const auto bytes = s.document().encode();
        QVERIFY(!s.removeItem(0, rev));
        QVERIFY(!s.removeItem(8, s.revision()));
        QVERIFY(s.removeItem(5, s.revision()));
        QVERIFY(s.document().parts.isEmpty());
        QVERIFY(s.undo());
        QCOMPARE(s.document().encode(), bytes);
        QVERIFY(s.load(bytes));
        QCOMPARE(s.document().inspect().findings, report.findings);
        QCOMPARE(s.document().inspect().items, report.items);
        pt::StudioSession many;
        for (int i = 0; i < 22; ++i) QVERIFY(many.addHole({100,100},40,20,true));
        QCOMPARE(many.document().inspect().violations, 231);
        QCOMPARE(many.document().inspect().findings.size(), 200);
    }

    void solidZone() {
        pt::StudioSession s;
        QVERIFY(!s.addZone({100,100}, {100,200}, 1));
        QVERIFY(!s.addZone({100,100}, {200,200}, 11));
        QVERIFY(!s.addZone({100,100}, {3001,200}, 6));
        QVERIFY(s.addZone({400,500}, {100,200}, 6));
        const auto bytes = s.document().encode();
        QVERIFY(bytes.endsWith("FF\r\n100 200 400 500 6\r\nENDPCB\r\n"));
        QVERIFY(s.undo());
        QVERIFY(s.document().zones.isEmpty());
        QVERIFY(s.redo());
        QVERIFY(!s.resizeBoard(399, 800));
        QVERIFY(s.load(bytes));
        QVERIFY(s.addHole({400, 300}, 60, 20, true));
        QVERIFY(s.addZone({400,500}, {100,200}, 1));
        QVERIFY(pt::StudioDocument::decode(s.document().encode()));
    }

    void routeAndSnap() {
        pt::StudioSession s;
        QVERIFY(s.addTrack({120,120}, {500,120}, 12, 1));
        QCOMPARE(s.document().snap({125,125}, 1, 10), QPoint(120,120));
        QCOMPARE(s.document().snap({125,125}, 6, 10), QPoint(125,125));
        QVERIFY(s.addPart({600, 600}));
        QCOMPARE(s.document().snap({905,600}, 6, 5), QPoint(900,600));
        QVERIFY(s.addRoute({120,120}, {600,600}, 12, 1));
        QCOMPARE(s.document().tracks.size(), 3);
        QCOMPARE(s.document().tracks.last().start, QPoint(600,120));
        QVERIFY(s.undo());
        QCOMPARE(s.document().tracks.size(), 1);
        QVERIFY(!s.addRoute({120,120}, {800,0}, 12, 1));
        QVERIFY(!s.addRoute({120,120}, {120,120}, 12, 1));
        QVERIFY(s.redo());
        QVERIFY(s.addRoute({600,600}, {900,600}, 12, 1));
        QCOMPARE(s.document().tracks.size(), 4);
    }

    void twoPinPart() {
        pt::StudioSession s;
        QVERIFY(!s.addPart({2800, 100}));
        QVERIFY(s.addPart({500, 500}));
        QVERIFY(s.editPart(1, pt::PartAction::Rotate));
        QCOMPARE(s.document().parts.first().second(), QPoint(500,800));
        QVERIFY(!s.editPart(1, pt::PartAction::Move, {100,1900}));
        QVERIFY(s.editPart(1, pt::PartAction::Move, {600,500}));
        auto bytes = s.document().encode();
        QVERIFY(bytes.contains("CP\r\n600 800 80 80 1 30 0 13\r\n2\r\nENDCOMP"));
        QVERIFY(!s.load(QByteArray(bytes).replace("600 800 80", "600 801 80")));
        QVERIFY(s.load(bytes));
        QVERIFY(s.editPart(1, pt::PartAction::Remove));
        QVERIFY(s.undo());
        QCOMPARE(s.document().encode(), bytes);
        QVERIFY(s.addPart({1100, 500}));
        QCOMPARE(s.document().parts.last().number, 2);
        QVERIFY(pt::StudioDocument::decode(s.document().encode()));
    }

    void platedHoles() {
        pt::StudioSession s;
        QVERIFY(s.addHole({500, 500}, 40, 20, true));
        QVERIFY(s.addHole({800, 500}, 80, 30, false));
        const auto bytes = s.document().encode();
        QVERIFY(bytes.endsWith("FV\r\n500 500 40 20\r\nFP\r\n800 500 80 80 1 30 0 13\r\nP\r\nENDPCB\r\n"));
        QVERIFY(!s.addHole({500, 500}, 40, 40, true));
        QVERIFY(!s.addHole({20, 500}, 41, 10, false));
        QVERIFY(!s.resizeBoard(820, 1000));
        QVERIFY(s.undo());
        QCOMPARE(s.document().holes.size(), 1);
        QVERIFY(s.redo());
        QVERIFY(!s.load(QByteArray(bytes).replace("30 0 13", "30 1 13")));
        QCOMPARE(s.document().encode(), bytes);
        QVERIFY(s.load(bytes));
        QVERIFY(s.addTrack({500,500}, {800,500}, 10, 6));
        QVERIFY(pt::StudioDocument::decode(s.document().encode()));
    }

    void savesNewFileAndReopensIndependently() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("synth.pcb"));
        pt::StudioSession session;
        QVERIFY(session.addTrack({100, 200}, {500, 200}, 12, 1));
        const auto expected = session.document().encode();
        QVERIFY(session.saveAs(path).isEmpty());
        QVERIFY(!session.dirty());
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), expected);
        QVERIFY(session.saveAs(path).contains(QStringLiteral("已存在")));
        pt::StudioSession reopened;
        QVERIFY(reopened.loadFile(path));
        QCOMPARE(reopened.document().encode(), expected);
        QVERIFY(!reopened.dirty());
        QVERIFY(!reopened.canUndo());
    }
};

QTEST_MAIN(StudioTests)
#include "StudioWorkflowTests.moc"

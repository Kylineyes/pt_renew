#include "NativeFlow.h"
#include "io/LegacyNetlistReader.h"
#include "io/LegacyPcbReader.h"
#include "io/LegacyPcbWriter.h"
#include "io/LegacyPcbInspector.h"
#include "application/NetlistMapping.h"
#include "application/CommandCatalog.h"
#include "application/StudioBoard.h"
#include <QCheckBox>
#include "ui/MainWindow.h"
#include "ui/NetlistBrowser.h"
#include "ui/BoardCanvas.h"
#include <QAction>
#include <QDialog>
#include <QDialogButtonBox>
#include <QComboBox>
#include <QProcess>
#include <QStandardPaths>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFile>
#include <QFutureWatcher>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QPushButton>
#include <QScopeGuard>
#include <QSemaphore>
#include <QSignalSpy>
#include <QSpinBox>
#include <QStyleOptionComboBox>
#include <QTimer>
#include <QTemporaryDir>
#include <QThreadPool>
#include <QRunnable>
#include <QtTest/QTest>

namespace {
bool highlighted(pt::BoardCanvas* view,const QImage& image,QPointF boardPoint) {
    const auto point=(view->boardToScreen(boardPoint)*image.devicePixelRatio()).toPoint();
    return image.rect().contains(point) && image.pixelColor(point)==view->boardColors().value(16);
}
QByteArray pcb(const QByteArray& suffix={}) {
    return "PCB FILE 4\nCOMP\nU1\nDIP\nValue\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2\n"
           "CP\n0 0 60 60 1 20 1 13\n1\nCP\n100 0 60 60 1 20 1 13\n2\nENDCOMP\n"+suffix+"ENDPCB\n";
}
QByteArray net() { return "[\nU1\nDIP\nValue\n\n\n\n]\n(\nGND\nU1-1\nU1-2\n)\n"; }
}
class NetlistTests final:public QObject {
    Q_OBJECT
private slots:
    void externalPreservesBytesMetadataAndDosEof() {
        const QByteArray input="[\r\nU1\r\nDIP\r\nValue\r\nextra\r\n\r\n\r\n]\r\n(\r\nGND\r\nU1-1\r\n)\r\n\x1a";
        const auto result=pt::LegacyNetlistReader::parse(input);
        QVERIFY2(result.succeeded(),qPrintable(result.error));
        QCOMPARE(result.netlist->sourceBytes,input);QCOMPARE(result.netlist->components.size(),1);QCOMPARE(result.netlist->nets.size(),1);
        QCOMPARE(result.netlist->components[0].additionalFields,QStringList({QStringLiteral("extra"),{}, {}}));
        QCOMPARE(result.netlist->nets[0].nodes[0].sourceLine,11);QCOMPARE(result.netlist->sha256.size(),64);
    }
    void invalidExternal_data() {
        QTest::addColumn<QByteArray>("input");
        QTest::newRow("unclosed-component")<<QByteArray("[\nU1\nDIP\nV\n");
        QTest::newRow("unclosed-net")<<QByteArray("(\nGND\nU1-1\n");
        QTest::newRow("nested-net")<<QByteArray("(\nGND\n(\nU1-1\n)\n");
        QTest::newRow("bad-node")<<QByteArray("(\nGND\nU1 1\n)\n");
        QTest::newRow("middle-eof")<<QByteArray("(\nGND\nU1-1\n)\n\x1a\n(\nX\nU1-2\n)\n");
        QTest::newRow("unknown-top")<<QByteArray("NETDEF\nGND\n");
        QTest::newRow("missing-comment")<<QByteArray("[\nU1\nDIP\n]\n");
        QTest::newRow("binary")<<(QByteArray("(\nGND\nU1-")+QByteArray(1,'\0')+"\n)\n");
        QTest::newRow("encoding")<<(QByteArray("(\nGND\nU1-")+QByteArray::fromHex("82")+"\n)\n");
        QTest::newRow("empty")<<QByteArray();
    }
    void invalidExternal() { QFETCH(QByteArray,input);const auto result=pt::LegacyNetlistReader::parse(input);QVERIFY(!result.succeeded());QVERIFY(!result.netlist); }
    void displayCollisionsDoNotResolveAsciiPinsOrChangeSavedBytes() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        QFile boardFile(dir.filePath(QStringLiteral("测试板.pcb")));
        auto bytes = pcb("FT\n0 0 10 10 12 1\n");
        bytes.replace("\n1\nCP", "\n\x82\nCP");
        bytes.replace("\n2\nENDCOMP", "\n\x83\nENDCOMP");
        bytes.replace("Value", QByteArray::fromHex("c3a9"));
        QVERIFY(boardFile.open(QIODevice::WriteOnly));
        QCOMPARE(boardFile.write(bytes), bytes.size()); boardFile.close();
        const auto loaded = pt::LegacyPcbReader::readFile(boardFile.fileName());
        QVERIFY2(loaded.succeeded(), qPrintable(loaded.error));
        const auto& board = *loaded.document;
        QCOMPARE(board.sourceBytes, bytes);
        QCOMPARE(board.pads.size(), 2);
        const QString replacement(1, QChar::ReplacementCharacter);
        QCOMPARE(board.pads[0].name, replacement);
        QCOMPARE(board.pads[1].name, replacement);
        QCOMPARE(board.components.first().comment, replacement.repeated(2));
        QVERIFY(board.warnings.join('\n').contains(QStringLiteral("代码页")));

        QFile netFile(dir.filePath(QStringLiteral("网络.net")));
        const QByteArray ascii = "(\nGND\nU1-?\nU1-1\n)\n";
        QVERIFY(netFile.open(QIODevice::WriteOnly));
        QCOMPARE(netFile.write(ascii), ascii.size()); netFile.close();
        const auto network = pt::LegacyNetlistReader::readFile(netFile.fileName());
        QVERIFY2(network.succeeded(), qPrintable(network.error));
        const auto mapped = pt::mapNetlist(*network.netlist, &board);
        QCOMPARE(mapped.missing, 2); QCOMPARE(mapped.resolved, 0);
        QVERIFY(mapped.nets.first().uniquePads.isEmpty());

        auto moved = board;
        moved.tracks.first().start += QPointF(2, 3);
        moved.tracks.first().end += QPointF(2, 3);
        const auto path = dir.filePath(QStringLiteral("移动后.pcb"));
        const auto saved = pt::LegacyPcbWriter::saveAs(path, board, moved);
        QVERIFY2(saved.succeeded(), qPrintable(saved.error));
        const auto reopened = pt::LegacyPcbReader::readFile(path);
        QVERIFY2(reopened.succeeded(), qPrintable(reopened.error));
        auto expected = bytes;
        expected.replace("FT\n0 0 10 10", "FT\n2 3 12 13");
        QCOMPARE(reopened.document->sourceBytes, expected);
        QVERIFY(boardFile.open(QIODevice::ReadOnly)); QCOMPARE(boardFile.readAll(), bytes);
    }
    void replacementCharacterIsNeverAnElectricalKey_data() {
        QTest::addColumn<bool>("inDesignator");
        QTest::newRow("pad") << false;
        QTest::newRow("component") << true;
    }
    void replacementCharacterIsNeverAnElectricalKey() {
        QFETCH(bool, inDesignator);
        auto bytes = pcb();
        if (inDesignator) bytes.replace("\nU1\n", "\nU\x82\n");
        else bytes.replace("\n1\nCP", "\n\x82\nCP");
        const auto board = pt::LegacyPcbReader::parse(bytes);
        QVERIFY2(board.succeeded(), qPrintable(board.error));
        const auto key = board.document->components.first().designator + QLatin1Char('-')
            + board.document->pads.first().name;
        QVERIFY(key.contains(QChar::ReplacementCharacter));
        pt::Netlist network;
        pt::Net signal;
        signal.name = QStringLiteral("GND");
        signal.nodes.append(pt::NetNode{key, 1});
        network.nets.append(signal);
        const auto mapped = pt::mapNetlist(network, board.document.get());
        QCOMPARE(mapped.resolved, 0);
        QCOMPARE(mapped.missing, 1);
        QVERIFY(mapped.nets.first().nodes.first().pads.isEmpty());
        QVERIFY(mapped.nets.first().uniquePads.isEmpty());
    }
    void nonAsciiNetFieldsFailWithoutPartialResults_data() {
        QTest::addColumn<QByteArray>("external");
        QTest::addColumn<QByteArray>("embedded");
        QTest::newRow("name") << QByteArray("(\nG\x82\nU1-1\n)\n") << QByteArray("NETDEF\nG\x82\n(\nU1-1\n)\n");
        QTest::newRow("utf8-node") << QByteArray("(\nN\nU1-\xc3\xa9\n)\n") << QByteArray("NETDEF\nN\n(\nU1-\xc3\xa9\n)\n");
        QTest::newRow("comment-metadata") << QByteArray("[\nU1\nDIP\n\x83\n]\n") << QByteArray("NETDEF\nN\n[\n\x83\n]\n(\nU1-1\n)\n");
        QTest::newRow("extra-node-metadata") << QByteArray("[\nU1\nDIP\nV\n\x82\n]\n") << QByteArray("NETDEF\nN\n(\nU1-1\n{\n\x82\n}\n)\n");
    }
    void nonAsciiNetFieldsFailWithoutPartialResults() {
        QFETCH(QByteArray, external); QFETCH(QByteArray, embedded);
        const auto network = pt::LegacyNetlistReader::parse(net() + external);
        QVERIFY(!network.netlist); QVERIFY(network.error.contains(QStringLiteral("ASCII")));
        const auto board = pt::LegacyPcbReader::parse(pcb(embedded));
        QVERIFY(!board.document); QVERIFY(board.error.contains(QStringLiteral("ASCII")));
    }
    void embeddedKeepsMetadataAndContinuesGeometry() {
        const QByteArray block="NETDEF\nGND\n[\noriginal metadata\n]\n(\nU1-1\n{\nraw node table\n}\nU1-2\n)\nFT\n0 0 100 0 12 1\n";
        const auto result=pt::LegacyPcbReader::parse(pcb(block));QVERIFY2(result.succeeded(),qPrintable(result.error));
        QVERIFY(result.document->embeddedNetlist);QCOMPARE(result.document->tracks.size(),1);
        const auto& network=*result.document->embeddedNetlist;QVERIFY(network.embedded);QCOMPARE(network.nets.size(),1);QCOMPARE(network.nets[0].nodes.size(),2);
        QCOMPARE(network.nets[0].sourceLine,17); QCOMPARE(network.nets[0].nodes[0].sourceLine,22);
        QVERIFY(network.nets[0].metadata.contains("original metadata"));QVERIFY(network.nets[0].metadata.contains("raw node table"));
        QCOMPARE(pt::mapNetlist(network,result.document.get()).resolved,2);
    }
    void failedEmbeddedSectionReturnsNoPartialNet_data() {
        QTest::addColumn<QByteArray>("tail");
        QTest::newRow("missing-close") << QByteArray();
        QTest::newRow("nested-node-list") << QByteArray("(\n)\n");
        QTest::newRow("unclosed-block") << QByteArray("{\nraw\n");
        QTest::newRow("wrong-block-end") << QByteArray("{\nraw\n]\n)\n");
        QTest::newRow("premature-netdef") << QByteArray("[\nNETDEF\n]\n)\n");
        QTest::newRow("premature-endpcb") << QByteArray("[\nENDPCB\n]\n)\n");
        QTest::newRow("spaced-node") << QByteArray("U1-A B\n)\n");
    }
    void failedEmbeddedSectionReturnsNoPartialNet() {
        QFETCH(QByteArray,tail);
        const QByteArray block="NETDEF\nA\n[\nX\n]\n(\nU1-1\n"+tail;
        const auto result=pt::LegacyNetlistReader::readEmbedded(block,7,1);
        QVERIFY(!result.error.isEmpty());
        QCOMPARE(result.nextOffset,0); QCOMPARE(result.nextLine,0);
        const auto board=pt::LegacyPcbReader::parseWithLayout(pcb(block));
        QVERIFY(!board.document); QVERIFY(board.layout.topLevelRecords.isEmpty());
        QVERIFY(!board.layout.insertion.isValid());
        QVERIFY(result.net.name.isEmpty()); QVERIFY(result.net.nodes.isEmpty());
        QVERIFY(result.net.metadata.isEmpty()); QVERIFY(result.net.metadataBlocks.isEmpty());
        QCOMPARE(result.net.sourceLine,0);
    }
    void sameMetadataAndNodeLinesStillDistinguishListPosition() {
        const auto before=pt::LegacyNetlistReader::readEmbedded("N\n[\nX\n]\n(\nU1-1\n)\n",0,0);
        const auto inside=pt::LegacyNetlistReader::readEmbedded("N\n(\n[\nX\n]\nU1-1\n)\n",0,0);
        QVERIFY(before.error.isEmpty()); QVERIFY(inside.error.isEmpty());
        QCOMPARE(before.net.metadata,inside.net.metadata);
        QCOMPARE(before.net.nodes.first().sourceLine,inside.net.nodes.first().sourceLine);
        QCOMPARE(before.net.metadataBlocks.size(),1); QCOMPARE(inside.net.metadataBlocks.size(),1);
        QCOMPARE(before.net.metadataBlocks.first().precedingNodes,-1);
        QCOMPARE(inside.net.metadataBlocks.first().precedingNodes,0);
        QCOMPARE(before.net.metadataBlocks.first().sectionOffset,2);
        QCOMPARE(inside.net.metadataBlocks.first().sectionOffset,4);
    }
    void metadataRangesSurviveEarlierTrackDeletion() {
        const QByteArray first="FT\r\n0 0 10 10 1 1\r\n";
        const QByteArray last="FT\n10 0 20 10 1 1\n";
        const QByteArray network="\t[ \r\nFT\r\n0 0 12 12 1 1\ntext ENDPCB\r\n ]\r\n";
        const QByteArray between="{\nU9-9\n}\n";
        const QByteArray tail="[\r\n]\r\n";
        const QByteArray body="N\r\n"+network+"(\nU1-1\n"+between+"U1-2\r\n"+tail+")\r\n";
        const auto bytes=pcb(first+"NETDEF\n"+body+last);
        const auto loaded=pt::LegacyPcbReader::parseWithLayout(bytes);
        QVERIFY2(loaded.succeeded(),qPrintable(loaded.error));
        const auto& board=*loaded.document;
        QVERIFY(board.embeddedNetlist); QCOMPARE(board.tracks.size(),2);
        const auto& net=board.embeddedNetlist->nets.first();
        QCOMPARE(net.metadata,network+between+tail);
        QCOMPARE(net.metadataBlocks.size(),3);
        const QByteArray blocks[]={network,between,tail};
        const int positions[]={-1,1,2};
        for (int i=0;i<3;++i) {
            const auto& block=net.metadataBlocks[i];
            QCOMPARE(block.precedingNodes,positions[i]);
            QCOMPARE(bytes.mid(bytes.indexOf(body)+block.sectionOffset,block.byteCount),blocks[i]);
        }
        QCOMPARE(net.nodes.size(),2);
        QCOMPARE(pt::mapNetlist(*board.embeddedNetlist,&board).resolved,2);
        const auto following=bytes.indexOf(last);
        QCOMPARE(loaded.layout.topLevelRecords[2].endOffset,following);
        QCOMPARE(loaded.layout.topLevelRecords[3].beginOffset,following);
        QCOMPARE(board.tracks.last().source.line,bytes.left(following).count('\n')+1);
        auto current=board;
        current.tracks.removeFirst();
        const auto output=pt::LegacyPcbWriter::prepare(board,current);
        QVERIFY2(output.succeeded(),qPrintable(output.error));
        QCOMPARE(output.bytes,pcb("NETDEF\n"+body+last));
        const auto reopened=pt::LegacyPcbReader::parse(output.bytes);
        QVERIFY(reopened.succeeded());
        const auto& reloaded=reopened.document->embeddedNetlist->nets.first();
        QCOMPARE(reloaded.sourceLine,net.sourceLine-2);
        QVERIFY(reloaded.metadataBlocks==net.metadataBlocks);
        auto forged=std::make_shared<pt::Netlist>(*current.embeddedNetlist);
        forged->nets.first().metadataBlocks[1].precedingNodes=0;
        current.embeddedNetlist=forged;
        QVERIFY(!pt::LegacyPcbWriter::prepare(board,current).succeeded());
    }
    void badEmbeddedNeverReturnsPartialBoard_data() {
        QTest::addColumn<QByteArray>("block");
        QTest::newRow("missing-list-end")<<QByteArray("NETDEF\nGND\n(\nU1-1\n");
        QTest::newRow("unclosed-metadata")<<QByteArray("NETDEF\nGND\n[\nX\n");
        QTest::newRow("nested-metadata")<<QByteArray("NETDEF\nGND\n[\n{\n}\n]\n(\nU1-1\n)\n");
        QTest::newRow("missing-list")<<QByteArray("NETDEF\nGND\nU1-1\n");
    }
    void badEmbeddedNeverReturnsPartialBoard() {
        QFETCH(QByteArray,block);const auto result=pt::LegacyPcbReader::parse(pcb(block));QVERIFY(!result.succeeded());QVERIFY(!result.document);
    }
    void mappingExactAndReportsMetadataDifferences() {
        const auto board=pt::LegacyPcbReader::parse(pcb());QVERIFY(board.succeeded());
        auto input=net();input.replace("DIP","OTHER");const auto result=pt::LegacyNetlistReader::parse(input);QVERIFY(result.succeeded());
        const auto map=pt::mapNetlist(*result.netlist,board.document.get());QCOMPARE(map.resolved,2);QCOMPARE(map.missing,0);
        QVERIFY(map.diagnostics.join('\n').contains(QStringLiteral("封装差异")));QCOMPARE(map.nets[0].uniquePads.size(),2);
        input="(\nGND\nu1-1\n)\n";const auto lower=pt::LegacyNetlistReader::parse(input);
        QCOMPARE(pt::mapNetlist(*lower.netlist,board.document.get()).missing,1);
    }
    void missingAmbiguousDuplicateAndCrossNetMembership() {
        auto board=std::make_shared<pt::BoardDocument>();board->components.append({QStringLiteral("U-1"),{},{},{},0});
        board->pads.append({{0,0},60,60,1,20,1,13,QStringLiteral("P-1"),{0,0}});
        const auto network=pt::LegacyNetlistReader::parse("(\nA\nU-1-P-1\nU-1-P-1\nMISSING-1\n)\n(\nB\nU-1-P-1\n)\n");QVERIFY(network.succeeded());
        auto result=pt::mapNetlist(*network.netlist,board.get());QCOMPARE(result.conflicting,3);QCOMPARE(result.duplicates,1);QCOMPARE(result.missing,1);
        QVERIFY(result.nets[0].uniquePads.isEmpty());QVERIFY(result.nets[1].uniquePads.isEmpty());
        board->pads.append(board->pads.first());result=pt::mapNetlist(*network.netlist,board.get());QCOMPARE(result.ambiguous,3);
        QVERIFY(result.nets[0].uniquePads.isEmpty());
    }
    void duplicateReferencesAndHyphenCollisionsNeverAutoResolve() {
        auto board=std::make_shared<pt::BoardDocument>();
        board->components.append({QStringLiteral("U1"),{},{},{},0});board->components.append(board->components.first());
        board->pads.append({{0,0},60,60,1,20,1,13,QStringLiteral("1"),{0,0}});
        auto input=pt::LegacyNetlistReader::parse("(\nA\nU1-1\n)\n");QVERIFY(input.succeeded());
        auto result=pt::mapNetlist(*input.netlist,board.get());QCOMPARE(result.ambiguous,1);QCOMPARE(result.resolved,0);QVERIFY(result.nets[0].uniquePads.isEmpty());
        board->components.removeLast();
        input=pt::LegacyNetlistReader::parse("[\nU1\nDIP\nV\n]\n[\nU1\nDIP\nV\n]\n(\nA\nU1-1\n)\n");QVERIFY(input.succeeded());
        QCOMPARE(pt::mapNetlist(*input.netlist,board.get()).ambiguous,1);
        board->components[0].designator=QStringLiteral("U-1");board->components.append({QStringLiteral("U"),{},{},{},0});
        board->pads.append({{100,0},60,60,1,20,1,13,QStringLiteral("1-1"),{0,1}});
        input=pt::LegacyNetlistReader::parse("(\nA\nU-1-1\n)\n");QVERIFY(input.succeeded());
        QCOMPARE(pt::mapNetlist(*input.netlist,board.get()).ambiguous,1);
    }

    void reviewLoopLines_data() {
        QTest::addColumn<bool>("protect");
        QTest::addColumn<bool>("forceAccept");
        QTest::newRow("default")<<false<<false;
        QTest::newRow("keep")<<true<<false;
        QTest::newRow("force-keep-view")<<false<<true;
    }
    void reviewLoopLines() {
        QFETCH(bool,protect);
        QFETCH(bool,forceAccept);
        pt::StudioDocument board;
        board.parts={{1,{500,500},0},{2,{500,1500},0}};
        auto kept=board.encode();
        kept.insert(kept.indexOf("ENDPCB"),"FT\n500 500 500 1500 12 1\nFT\n800 500 800 1500 12 6\n");
        auto bytes=kept;
        bytes.insert(bytes.indexOf("COMP"),"FT\n500 500 200 500 12 1\nFT\n200 1500 500 1500 12 1\nFT\n200 500 200 1500 12 1\n");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile input(dir.filePath("loop.pcb")),file(dir.filePath("loop.net"));
        QVERIFY(input.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        QCOMPARE(input.write(bytes),bytes.size()); input.close();
        QVERIFY(file.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        file.write("(\nA\nR1-1\nR2-1\n)\n(\nB\nR1-2\nR2-2\n)\n"); file.close();
        pt::MainWindow window;
        auto* action=window.findChild<QAction*>("netlist.route");
        auto* browser=window.findChild<pt::NetlistBrowser*>();
        auto* main=window.findChild<pt::BoardCanvas*>();
        QVERIFY(action && browser && main && window.inspectFile(input.fileName()) && browser->loadFile(file.fileName()));
        QCOMPARE(action->isEnabled(),pt::trackPlacementUserEntryAvailable());
        if (!action->isEnabled()) return;
        const auto revision=window.editSession().revision();
        QSignalSpy changed(main,&pt::BoardCanvas::trackPlacementContextChanged);
        bool seen=false;
        QTimer::singleShot(0,&window,[&] {
            auto* dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dlg);
            auto close=qScopeGuard([&] { dlg->reject(); });
            auto* view=dlg->findChild<pt::BoardCanvas*>();
            auto* scope=dlg->findChild<QComboBox*>("boardRouteScope");
            auto* clean=dlg->findChild<QComboBox*>("boardRouteCleanup");
            auto* lines=dlg->findChild<QComboBox*>("boardLoopLines");
            auto* isolate=dlg->findChild<QCheckBox*>("boardStubLayerOnly");
            auto* compare=dlg->findChild<QCheckBox*>("boardStubCompare");
            auto* compute=dlg->findChild<QPushButton*>("automationPreview");
            auto* apply=dlg->findChild<QPushButton*>("automationApply");
            QVERIFY(view && scope && clean && lines && isolate && compare && compute && apply);
            QVERIFY(!lines->isVisible());
            scope->setCurrentIndex(1);
            clean->setCurrentText(QStringLiteral("清除回路"));
            QVERIFY(lines->isVisible() && !lines->isEnabled());
            compute->click();
            QVERIFY(QTest::qWaitFor([&] { return scope->isEnabled(); }));
            QCOMPARE(lines->count(),4);
            QCOMPARE(lines->currentIndex(),0);
            QVERIFY(compare->isChecked() && !apply->isEnabled() && view->document()==main->document());
            QVERIFY(lines->itemText(1).contains("悬空") && lines->itemText(3).contains("断环"));
            isolate->click();
            QVERIFY(view->layerVisible(1) && !view->layerVisible(6) && view->layerVisible(13));
            view->zoomIn(); view->centerOn({350,1000});
            const auto tip=view->boardToScreen({200,500});
            const auto all=view->grab().toImage();
            lines->setCurrentIndex(1);
            QVERIFY(!apply->isEnabled() && all!=view->grab().toImage());
            compare->click();
            QVERIFY(apply->isEnabled() && !view->layerVisible(6));
            QCOMPARE(view->document()->sourceBytes,kept);
            lines->setCurrentIndex(3);
            QVERIFY(compare->isChecked() && !apply->isEnabled() && view->document()==main->document());
            QCOMPARE(view->boardToScreen({200,500}),tip);
            lines->setCurrentIndex(0);
            QCOMPARE(view->grab().toImage(),all);
            compare->click();
            QCOMPARE(view->document()->sourceBytes,kept);
            scope->setCurrentIndex(2);
            QVERIFY(!lines->count() && !lines->isVisible() && !compare->isChecked() && !apply->isEnabled());
            QVERIFY(view->layerVisible(6) && view->document()==main->document());
            scope->setCurrentIndex(1);
            clean->setCurrentText(QStringLiteral("逐个清除独立回路"));
            auto* groups=dlg->findChild<QComboBox*>("boardIndependentLoops");
            QVERIFY(groups && compute->isEnabled());
            compute->click();
            QVERIFY(QTest::qWaitFor([&] { return scope->isEnabled(); }));
            QCOMPARE(groups->count(),1);
            QCOMPARE(groups->currentIndex(),-1);
            QVERIFY(!compute->isEnabled() && !apply->isEnabled() && !lines->count());
            auto* keep=dlg->findChild<QComboBox*>("boardLoopKeep");
            auto* paths=dlg->findChild<QComboBox*>("boardLoopPath");
            QVERIFY(keep && keep->isVisible() && !keep->isEnabled());
            groups->setCurrentIndex(0);
            QVERIFY(paths && !paths->isVisible() && !paths->count());
            QVERIFY(keep->isEnabled() && keep->currentIndex()==0 && keep->count()==4);
            compute->click();
            QVERIFY(QTest::qWaitFor([&] { return scope->isEnabled(); }));
            QVERIFY(compare->isChecked() && !apply->isEnabled());
            QCOMPARE(lines->count(),4);
            compare->click();
            QVERIFY(apply->isEnabled());
            QCOMPARE(view->document()->sourceBytes,kept);
            keep->setCurrentIndex(1);
            QVERIFY(!apply->isEnabled() && !compare->isChecked() && !lines->count() && view->document()==main->document());
            QCOMPARE(compute->text(),QStringLiteral("重算去环"));
            auto* focus=dlg->findChild<QComboBox*>("boardLoopKeepFocus");
            QVERIFY(focus && focus->isVisible() && focus->count()==2 && focus->currentIndex()==0);
            QVERIFY(focus->itemText(1).contains("3 段"));
            const auto singleSegment=view->grab().toImage();
            focus->setCurrentIndex(1);
            QVERIFY(view->accessibleDescription().contains("亮线为保留路径") && !apply->isEnabled());
            const auto whole=view->grab().toImage();
            QVERIFY(highlighted(view,whole,{350,500}) && highlighted(view,whole,{200,1000}) && highlighted(view,whole,{350,1500}));
            QVERIFY(!highlighted(view,whole,{500,1000}) && keep->currentIndex()==1 && compute->isEnabled());
            focus->setCurrentIndex(0);
            QCOMPARE(singleSegment,view->grab().toImage());
            focus->setCurrentIndex(1);
            compute->click();
            QVERIFY(QTest::qWaitFor([&] { return scope->isEnabled(); }));
            QVERIFY(focus->currentIndex()==0 && !view->accessibleDescription().contains("保留路径"));
            QVERIFY(compare->isChecked() && !apply->isEnabled() && lines->count()==2);
            lines->setCurrentIndex(1);
            QCOMPARE(keep->currentIndex(),1);
            compare->click();
            auto rerouted=bytes;
            rerouted.replace("FT\n500 500 500 1500 12 1\n","");
            QCOMPARE(view->document()->sourceBytes,rerouted);
            if (forceAccept) {
                focus->setCurrentIndex(1);
                QVERIFY(compare->isChecked() && !apply->isEnabled() && view->document()==main->document());
                QTimer::singleShot(0,&window,[] {
                    if (auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                        box->reject();
                        QFAIL("查看保留路径时不应进入确认框");
                    }
                });
                seen=true;
                close.dismiss();
                dlg->accept();
                return;
            }
            auto* rules=dlg->findChild<QPushButton*>("boardRules");
            QVERIFY(rules && rules->isEnabled());
            QTimer::singleShot(0,dlg,[] {
                auto* settings=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                QVERIFY(settings);
                auto* buttons=settings->findChild<QDialogButtonBox*>();
                if (!buttons) settings->reject();
                QVERIFY(buttons);
                buttons->button(QDialogButtonBox::Ok)->click();
            });
            rules->click();
            QCOMPARE(keep->currentIndex(),1);
            QVERIFY(!apply->isEnabled() && !lines->count() && compute->isEnabled());
            keep->setCurrentIndex(0);
            QVERIFY(!apply->isEnabled() && !lines->count() && view->document()==main->document());
            compute->click();
            QVERIFY(QTest::qWaitFor([&] { return scope->isEnabled(); }));
            QVERIFY(compare->isChecked() && !apply->isEnabled());
            QCOMPARE(lines->count(),4);
            compare->click();
            QVERIFY(apply->isEnabled());
            QCOMPARE(view->document()->sourceBytes,kept);
            QString protectedLine;
            if (protect) {
                keep->setCurrentIndex(3);
                protectedLine=keep->currentText().section(QStringLiteral(" · "),0,0);
                compute->click();
                QVERIFY(QTest::qWaitFor([&] { return scope->isEnabled(); }));
                QVERIFY(compare->isChecked() && !apply->isEnabled() && lines->count()==2);
                compare->click();
                QVERIFY(apply->isEnabled());
                QCOMPARE(view->document()->sourceBytes,rerouted);
            }
            QStringList records;
            for (int i=1;i<lines->count();++i) records.append(lines->itemData(i,Qt::ToolTipRole).toString());
            QTimer::singleShot(0,&window,[&seen,records,protectedLine] {
                auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
                QVERIFY(box);
                auto cancel=qScopeGuard([&] { box->reject(); });
                QCOMPARE(box->detailedText(),records.join('\n'));
                if (!protectedLine.isEmpty()) {
                    QVERIFY(box->text().contains(QStringLiteral("保留")+protectedLine));
                    QVERIFY(!box->detailedText().contains(protectedLine));
                }
                auto* text=box->findChild<QTextEdit*>();
                QAbstractButton* details=nullptr;
                for (auto* b : box->buttons()) if (box->buttonRole(b)==QMessageBox::ActionRole) details=b;
                QVERIFY(details && text && box->checkBox());
                for (int clicks=0;clicks<=2;++clicks) {
                    if (clicks) details->click();
                    const bool expanded=clicks==1;
                    QCOMPARE(details->text(),expanded ? QStringLiteral("收起明细") : QStringLiteral("查看明细"));
                    QCOMPARE(text->isVisible(),expanded);
                    QVERIFY(!box->checkBox()->isChecked() && !box->button(QMessageBox::Yes)->isEnabled());
                    QCOMPARE(box->defaultButton(),box->button(QMessageBox::Cancel));
                }
                seen=true;
                if (!protectedLine.isEmpty()) {
                    box->checkBox()->click();
                    QVERIFY(box->button(QMessageBox::Yes)->isEnabled());
                    cancel.dismiss();
                    box->button(QMessageBox::Yes)->click();
                }
            });
            close.dismiss();
            apply->click();
        });
        action->trigger();
        QVERIFY(seen);
        if (protect) {
            QVERIFY(window.editSession().canUndo() && window.editSession().revision()>revision);
            auto expected=bytes;
            expected.replace("FT\n500 500 500 1500 12 1\n","");
            const auto active=browser->activeFor(main->document());
            QVERIFY(active);
            const auto saved=pt::LegacyPcbWriter::saveRecordCopy(dir.filePath("protected.pcb"),window.editSession(),
                                                                  window.editSession().revision(),active.get());
            QCOMPARE(saved.bytes,expected);
            QCOMPARE(window.editSession().original()->sourceBytes,bytes);
        } else {
            QVERIFY(changed.isEmpty() && !window.editSession().canUndo());
            QCOMPARE(window.editSession().revision(),revision);
            QCOMPARE(main->document()->sourceBytes,bytes);
        }
    }
    void protectedLoopThroughConfirmation_data() {
        QTest::addColumn<QString>("decision");
        for (const char* name : {"cancel", "layer", "apply"})
            QTest::newRow(name) << QString::fromLatin1(name);
    }
    void protectedLoopThroughConfirmation() {
        if (!pt::trackPlacementUserEntryAvailable()) return;
        QFETCH(QString, decision);
        const auto resistor = [](int id, int x, int y) {
            return QStringLiteral("COMP\nR%1\nAXIAL300\nR\n%2 %3 10 0 1 7\n%2 %3 10 0 1 7\n%2 %3 2 2 2\n"
                                  "CP\n%2 %3 80 80 1 30 0 13\n1\nCP\n%4 %3 80 80 1 30 0 13\n2\nENDCOMP\n")
                .arg(id).arg(x).arg(y).arg(x + 300).toLatin1();
        };
        // 两个独立环的记录交错，丝印正文也为 FT，不能按关键字猜测删除范围。
        const QByteArray head = "PCB FILE 4\nFT\n-100 -100 2900 -100 8 11\nFT\n2900 -100 2900 1900 8 11\n"
            "FT\n2900 1900 -100 1900 8 11\nFT\n-100 1900 -100 -100 8 11\n"
            "FT\n+0800  500 800 1500 012 6\nFT\n100 1700 300 1700 8 7\n"
            "FT\n500 500 500 900 12 1\nFT\n500 900 500 1100 12 1\nFT\n500 1100 500 1350 12 1\n";
        const QByteArray cut = "FT\n500 1450 500 1350 12 1\n FT \r\n500 1450 500 1500 012 +01\r\n";
        const auto tail = "FT\n500 500 100 500 12 1\nFT\n200 1100 200 1500 12 1\n" + resistor(1, 500, 500)
            + "FT\n200 1500 500 1500 12 1\nFT\n100 900 500 900 12 1\n" + resistor(2, 500, 1500)
            + " FT \r\n+0100\t0900 100 500 012 +01\r\nFT\n500 1100 200 1100 12 1\n" + resistor(3, 1200, 1350)
            + "FT\n500 1350 1200 1350 12 1\nFT\n800 1500 1500 1350 12 6\nFS\r\n1000 1700 80 0 6 7\r\nFT\r\nENDPCB\n\x1a";
        const auto before = head + cut + tail;
        const auto after = head + tail;
        const QByteArray nets = "(\nA\nR1-1\nR2-1\nR3-1\n)\n(\nB\nR1-2\nR2-2\nR3-2\n)\n";
        QCOMPARE(pt::test::boardDigest(before), "6c8dfbc7b4a81f04b07ed4c94d1fee6e97a94b86b6abb87e187c60bbe9a0b6a5");
        QCOMPARE(pt::test::boardDigest(after), "62e61df2d517f4d7ce56e8e9615cbf8ddb7f9d6ba8d349496331cc92856f36cd");
        QCOMPARE(pt::test::boardDigest(nets), "da8a8d40a4e21b0f7ee584be07d46230a52a98838e97e153b8f480db662b5b44");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto input = dir.filePath("input.pcb"), netPath = dir.filePath("test.net");
        QVERIFY(pt::test::writeNew(input, before) && pt::test::writeNew(netPath, nets));
        pt::MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto* browser = window.findChild<pt::NetlistBrowser*>();
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        auto* menu = window.findChild<QMenu*>("menu.N");
        QVERIFY(browser && canvas && window.inspectFile(input) && browser->loadFile(netPath));
        const auto& session = window.editSession();
        const auto revision = session.revision();
        const auto source = session.original();
        QVERIFY(pt::test::openMenu(canvas, menu, Qt::Key_N));
        bool confirmed = false;
        QObject confirmation;
        const auto review = [&](QDialog* box) {
            auto* scope = box->findChild<QComboBox*>("boardRouteScope");
            auto* cleanup = box->findChild<QComboBox*>("boardRouteCleanup");
            auto* preview = box->findChild<QPushButton*>("automationPreview");
            auto* apply = box->findChild<QPushButton*>("automationApply");
            auto* compare = box->findChild<QCheckBox*>("boardStubCompare");
            auto* view = box->findChild<pt::BoardCanvas*>();
            auto* report = box->findChild<QPlainTextEdit*>("automationReport");
            QVERIFY(scope && cleanup && preview && apply && compare && view && report);
            scope->setCurrentIndex(1);
            cleanup->setCurrentText("逐个清除独立回路");
            auto* groups = box->findChild<QComboBox*>("boardIndependentLoops");
            auto* paths = box->findChild<QComboBox*>("boardLoopPath");
            auto* lines = box->findChild<QComboBox*>("boardLoopLines");
            auto* keep = box->findChild<QListWidget*>("boardLoopKeeps");
            auto* focus = box->findChild<QComboBox*>("boardLoopKeepFocus");
            QVERIFY(groups && paths && lines && keep && focus);
            const auto calculate = [&] {
                if (!preview->isEnabled()) return false;
                QTest::mouseClick(preview, Qt::LeftButton);
                return QTest::qWaitFor([&] { return scope->isEnabled(); });
            };
            QVERIFY(calculate());
            QCOMPARE(groups->count(), 2);
            QCOMPARE(groups->currentIndex(), -1);
            QVERIFY(!apply->isEnabled() && groups->itemText(1).contains("1200.0 mil"));
            groups->setCurrentIndex(0);
            QCOMPARE(paths->count(), 3);
            QCOMPARE(keep->count(), 6);
            const auto choice = paths->itemText(2);
            for (int row : {1, 3}) {
                auto* item = keep->item(row);
                QCOMPARE(item->data(Qt::UserRole).toInt(), row == 1 ? 42 : 18);
                keep->setCurrentRow(row);
                QTest::keyClick(keep, Qt::Key_Space);
                QCOMPARE(item->checkState(), Qt::Checked);
                QVERIFY(!apply->isEnabled() && !lines->count());
            }
            QCOMPARE(paths->count(), 1);
            QCOMPARE(paths->currentText(), choice);
            QCOMPARE(focus->count(), 3);
            if (decision == "apply") {
                auto* rules = box->findChild<QPushButton*>("boardRules");
                QVERIFY(rules && rules->isEnabled());
                for (int gap : {221, 220}) {
                    focus->setCurrentIndex(2);
                    QVERIFY(pt::test::withDialog(*box, "boardRoutingRules", [&] { rules->click(); }, [&](QDialog* settings) {
                        auto* value = settings->findChild<QSpinBox*>("boardGap5");
                        auto* buttons = settings->findChild<QDialogButtonBox*>();
                        QVERIFY(value && buttons);
                        value->setValue(gap);
                        buttons->button(QDialogButtonBox::Ok)->click();
                    }));
                    QVERIFY(!apply->isEnabled() && !lines->count() && !compare->isChecked());
                    QCOMPARE(focus->currentIndex(), 0);
                    QCOMPARE(paths->currentText(), choice);
                    if (gap == 221) {
                        QVERIFY(calculate());
                        const auto rejected = report->toPlainText();
                        QVERIFY2(rejected.contains("异网净距"), qPrintable(rejected));
                        focus->setCurrentIndex(1);
                        QVERIFY(report->toPlainText().contains(rejected) && !apply->isEnabled());
                        focus->setCurrentIndex(0);
                        QCOMPARE(report->toPlainText(), rejected);
                    }
                }
            }
            QVERIFY(calculate());
            QVERIFY2(lines->count() == 3 && compare->isChecked(), qPrintable(report->toPlainText()));
            QVERIFY(lines->itemText(1).contains("第 20 行") && lines->itemText(2).contains("第 22 行"));
            lines->setCurrentIndex(2);
            compare->click();
            QVERIFY(apply->isEnabled());
            QCOMPARE(view->document()->sourceBytes, after);
            focus->setCurrentIndex(1);
            QVERIFY(!apply->isEnabled() && compare->isChecked() && lines->currentIndex() == 2);
            QVERIFY(report->toPlainText().contains("第 26、42、62 行"));
            compare->click();
            QVERIFY(apply->isEnabled() && focus->currentIndex() == 0);
            QCOMPARE(view->document()->sourceBytes, after);
            const auto details = lines->itemData(1, Qt::ToolTipRole).toString() + '\n' + lines->itemData(2, Qt::ToolTipRole).toString();
            QTimer::singleShot(0, &confirmation, [&, details] {
                auto* prompt = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
                QVERIFY(prompt);
                auto cancel = qScopeGuard([&] { if (prompt->isVisible()) prompt->reject(); });
                auto* yes = prompt->button(QMessageBox::Yes);
                auto* verified = prompt->checkBox();
                QVERIFY(yes && verified && !yes->isEnabled() && !verified->isChecked());
                QCOMPARE(prompt->defaultButton(), prompt->button(QMessageBox::Cancel));
                QVERIFY(prompt->text().contains("保留第 18、42 行及所在路径，改在第 20 行断环"));
                QCOMPARE(prompt->detailedText(), details);
                QVERIFY(details.contains("第 20 行：断环") && details.contains("第 22 行：断环后悬空"));
                if (decision == "cancel") QTest::keyClick(prompt, Qt::Key_Return);
                else {
                    verified->click();
                    QVERIFY(yes->isEnabled());
                    if (decision == "layer") canvas->setLayerVisible(6, false);
                    else yes->click();
                }
                confirmed = !prompt->isVisible();
            });
            QTest::mouseClick(apply, Qt::LeftButton);
        };
        QVERIFY(pt::test::withDialog(window, "boardAutomation", [&] { QTest::keyClick(menu, Qt::Key_R); }, review));
        QVERIFY(confirmed);
        QCOMPARE(session.original(), source);
        const bool applied = decision == "apply";
        QCOMPARE(session.revision(), revision + (applied ? 1 : 0));
        QCOMPARE(session.canUndo(), applied);
        QCOMPARE(session.dirty(), applied);
        QCOMPARE(session.document()->sourceBytes, before);
        QCOMPARE(session.document()->tracks.size(), source->tracks.size() - (applied ? 2 : 0));
        if (applied) {
            const auto one = dir.filePath("one.pcb"), original = dir.filePath("undo.pcb"), project = dir.filePath("project.pcb");
            QVERIFY(window.saveAsFile(one));
            QCOMPARE(pt::test::readBytes(one), after);
            window.findChild<QAction*>("edit.undo")->trigger();
            QVERIFY(!session.canUndo() && session.canRedo() && window.saveAsFile(original));
            QCOMPARE(pt::test::readBytes(original), before);
            window.findChild<QAction*>("edit.redo")->trigger();
            QVERIFY(window.saveAsFile(project));
            QCOMPARE(pt::test::readBytes(project), after);
            QVERIFY(window.inspectFile(project));
            QCOMPARE(session.original()->sourceBytes, after);
        }
        QCOMPARE(pt::test::readBytes(input), before);
        QCOMPARE(pt::test::readBytes(netPath), nets);
    }

    void compareLoopPaths() {
        pt::StudioDocument board;
        board.parts={{1,{500,500},0},{2,{500,1500},0},{3,{1200,1000},0}};
        auto bytes=board.encode();
        const QByteArray first="FT\n500 500 500 1000 12 1\n";
        const QByteArray second="FT\n500 1000 500 1200 12 1\nFT\n500 1200 500 1500 12 1\n";
        bytes.insert(bytes.indexOf("ENDPCB"),first+second+"FT\n500 1000 1200 1000 12 1\n"
            "FT\n500 500 100 500 12 1\nFT\n100 500 100 1500 12 1\nFT\n100 1500 500 1500 12 1\n"
            "FT\n800 500 800 1500 12 6\nFT\n800 1500 1500 1000 12 6\n");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile pcbFile(dir.filePath("paths.pcb")),netFile(dir.filePath("paths.net"));
        QVERIFY(pcbFile.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        QCOMPARE(pcbFile.write(bytes),bytes.size()); pcbFile.close();
        QVERIFY(netFile.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        netFile.write("(\nA\nR1-1\nR2-1\nR3-1\n)\n(\nB\nR1-2\nR2-2\nR3-2\n)\n"); netFile.close();
        pt::MainWindow window;
        auto* action=window.findChild<QAction*>("netlist.route");
        auto* browser=window.findChild<pt::NetlistBrowser*>();
        QVERIFY(action && browser && window.inspectFile(pcbFile.fileName()) && browser->loadFile(netFile.fileName()));
        QCOMPARE(action->isEnabled(),pt::trackPlacementUserEntryAvailable());
        if (!action->isEnabled()) return;
        bool seen=false;
        QTimer::singleShot(0,&window,[&] {
            auto* dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dlg);
            const auto close=qScopeGuard([&] { dlg->reject(); });
            auto* scope=dlg->findChild<QComboBox*>("boardRouteScope");
            auto* clean=dlg->findChild<QComboBox*>("boardRouteCleanup");
            auto* compute=dlg->findChild<QPushButton*>("automationPreview");
            auto* apply=dlg->findChild<QPushButton*>("automationApply");
            auto* compare=dlg->findChild<QCheckBox*>("boardStubCompare");
            auto* view=dlg->findChild<pt::BoardCanvas*>();
            QVERIFY(scope && clean && compute && apply && compare && view);
            scope->setCurrentIndex(1);
            clean->setCurrentText(QStringLiteral("逐个清除独立回路"));
            auto* groups=dlg->findChild<QComboBox*>("boardIndependentLoops");
            auto* keep=dlg->findChild<QListWidget*>("boardLoopKeeps");
            auto* focus=dlg->findChild<QComboBox*>("boardLoopKeepFocus");
            QVERIFY(focus && !focus->isVisible() && !focus->count());
            auto* paths=dlg->findChild<QComboBox*>("boardLoopPath");
            auto* lines=dlg->findChild<QComboBox*>("boardLoopLines");
            auto* report=dlg->findChild<QPlainTextEdit*>("automationReport");
            QVERIFY(groups && keep && paths && lines && report && !paths->isVisible() && !keep->isVisible());
            const auto calc=[&] {
                compute->click();
                return QTest::qWaitFor([&] { return scope->isEnabled(); });
            };
            QVERIFY(calc() && groups->count()==1 && !paths->isVisible());
            groups->setCurrentIndex(0);
            QVERIFY(paths->isVisible() && paths->isEnabled() && paths->count()==3 && paths->currentIndex()==0);
            QVERIFY(paths->itemText(0).contains("1800.0 mil") && paths->itemText(1).contains("移除 1 段")
                    && paths->itemText(2).contains("移除 2 段"));
            const auto fits=[](QComboBox* box) {
                QStyleOptionComboBox opt;
                opt.initFrom(box);
                const auto area=box->style()->subControlRect(QStyle::CC_ComboBox,&opt,QStyle::SC_ComboBoxEditField,box);
                for (int i=0;i<box->count();++i)
                    if (box->fontMetrics().horizontalAdvance(box->itemText(i))>area.width()) return false;
                return true;
            };
            QVERIFY(QTest::qWaitFor([&] { return fits(groups) && fits(paths); }));
            paths->setCurrentIndex(1);
            QVERIFY(calc() && lines->count()==2 && compare->isChecked());
            compare->click();
            QVERIFY(apply->isEnabled());
            QCOMPARE(view->document()->sourceBytes,QByteArray(bytes).replace(first,""));
            paths->setCurrentIndex(2);
            QVERIFY(!apply->isEnabled() && !compare->isChecked() && !lines->count());
            QCOMPARE(view->document()->sourceBytes,bytes);
            const auto choice=paths->currentText();
            QVERIFY(keep->isVisible() && keep->isEnabled() && keep->count()==6);
            QVERIFY(!dlg->findChild<QComboBox*>("boardLoopKeep")->isVisible());
            keep->item(0)->setCheckState(Qt::Checked);
            QCOMPARE(paths->count(),2);
            QCOMPARE(paths->currentText(),choice);
            QVERIFY(calc() && lines->count()==3 && compare->isChecked());
            lines->setCurrentIndex(2);
            QCOMPARE(paths->currentText(),choice);
            compare->click();
            QVERIFY(apply->isEnabled());
            QCOMPARE(view->document()->sourceBytes,QByteArray(bytes).replace(second,""));
            keep->setCurrentRow(3);
            QVERIFY(apply->isEnabled() && paths->count()==2);
            QTest::keyClick(keep,Qt::Key_Space);
            QVERIFY(!apply->isEnabled() && !lines->count() && paths->count()==1 && paths->currentText()==choice);
            QVERIFY(focus->isVisible() && focus->count()==3 && focus->currentIndex()==0);
            QVERIFY(QTest::qWaitFor([&] { return fits(focus); }));
            QVERIFY(focus->itemText(1).contains("3 段 · 1800.0 mil") && focus->itemText(2).contains("1 段 · 500.0 mil"));
            view->zoomIn();
            view->centerOn({500,1000});
            const auto anchor=view->boardToScreen({100,1000});
            const auto lit=[&](const QImage& image,QPointF boardPoint) {
                return highlighted(view,image,boardPoint);
            };
            focus->setCurrentIndex(1);
            const auto outer=view->grab().toImage();
            QVERIFY(lit(outer,{300,500}) && lit(outer,{100,1000}) && lit(outer,{300,1500}));
            QVERIFY(!lit(outer,{500,750}) && !lit(outer,{500,1100}) && !lit(outer,{800,1000}));
            focus->setCurrentIndex(2);
            const auto straight=view->grab().toImage();
            QVERIFY(lit(straight,{500,750}) && !lit(straight,{100,1000}) && !lit(straight,{500,1350}));
            QCOMPARE(view->boardToScreen({100,1000}),anchor);
            QCOMPARE(paths->currentText(),choice);
            QVERIFY(keep->item(0)->checkState()==Qt::Checked && keep->item(3)->checkState()==Qt::Checked);
            QVERIFY(calc() && lines->count()==3 && compare->isChecked());
            QCOMPARE(focus->currentIndex(),0);
            lines->setCurrentIndex(2);
            const auto segment=view->grab().toImage();
            compare->click();
            QVERIFY(apply->isEnabled());
            const auto* candidate=view->document();
            focus->setCurrentIndex(1);
            QVERIFY(!apply->isEnabled() && compare->isChecked() && lines->currentIndex()==2);
            QCOMPARE(view->document()->sourceBytes,bytes);
            QCOMPARE(view->grab().toImage(),outer);
            focus->setCurrentIndex(0);
            QCOMPARE(view->grab().toImage(),segment);
            focus->setCurrentIndex(2);
            lines->setCurrentIndex(1);
            QVERIFY(focus->currentIndex()==0 && !apply->isEnabled() && !view->documentNotice().contains("保留路径"));
            focus->setCurrentIndex(1);
            compare->click();
            QVERIFY(focus->currentIndex()==0 && apply->isEnabled() && view->document()==candidate);
            QCOMPARE(paths->currentText(),choice);
            keep->item(1)->setCheckState(Qt::Checked);
            QCOMPARE(focus->count(),3);
            QVERIFY(!apply->isEnabled() && !lines->count() && paths->currentText()==choice);
            keep->item(0)->setCheckState(Qt::Unchecked);
            QCOMPARE(paths->count(),1);
            QVERIFY(calc() && lines->count()==3 && compare->isChecked());
            compare->click();
            QVERIFY(apply->isEnabled());
            keep->item(4)->setCheckState(Qt::Checked);
            QVERIFY(!paths->count() && !paths->isEnabled() && !compute->isEnabled() && !apply->isEnabled());
            QVERIFY(!lines->count() && !compare->isChecked() && report->toPlainText().contains("全部路径均受保护"));
            QCOMPARE(view->document()->sourceBytes,bytes);
            QCOMPARE(focus->count(),4);
            focus->setCurrentIndex(3);
            const auto lower=view->grab().toImage();
            QVERIFY(lit(lower,{500,1100}) && lit(lower,{500,1350}) && !lit(lower,{500,750}));
            QVERIFY(!compute->isEnabled() && !apply->isEnabled() && report->toPlainText().contains("全部路径均受保护"));
            focus->setCurrentIndex(0);
            QVERIFY(!lit(view->grab().toImage(),{500,1100}));
            focus->setCurrentIndex(3);
            keep->item(4)->setCheckState(Qt::Unchecked);
            QVERIFY(focus->currentIndex()==0 && focus->count()==3);
            QVERIFY(paths->count()==1 && paths->currentText()==choice && compute->isEnabled() && !apply->isEnabled());
            keep->item(3)->setCheckState(Qt::Unchecked);
            keep->item(1)->setCheckState(Qt::Unchecked);
            QVERIFY(!apply->isEnabled() && paths->count()==3 && paths->currentText()==choice);
            QVERIFY(!focus->isVisible() && !focus->count());
            keep->item(5)->setCheckState(Qt::Checked);
            QVERIFY(paths->count()==2 && paths->findText(choice)==-1 && paths->currentIndex()==0);
            QCOMPARE(focus->count(),2);
            focus->setCurrentIndex(1);
            QVERIFY(report->toPlainText().contains("仅查看保留路径 3") && view->grab().toImage()==lower);
            paths->setCurrentIndex(1);
            QCOMPARE(focus->currentIndex(),0);
            QVERIFY(calc() && lines->count()==2 && compare->isChecked());
            compare->click();
            QCOMPARE(view->document()->sourceBytes,QByteArray(bytes).replace(first,""));
            keep->item(5)->setCheckState(Qt::Unchecked);
            paths->setCurrentIndex(0);
            keep->item(1)->setCheckState(Qt::Checked);
            QVERIFY(paths->count()==2 && paths->currentIndex()==0 && paths->currentText().contains("移除 1 段"));
            keep->item(4)->setCheckState(Qt::Checked);
            auto* rules=dlg->findChild<QPushButton*>("boardRules");
            QVERIFY(rules && rules->isEnabled());
            QTimer::singleShot(0,dlg,[] {
                auto* settings=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                QVERIFY(settings);
                auto* gap=settings->findChild<QSpinBox*>("boardGap5");
                auto* buttons=settings->findChild<QDialogButtonBox*>();
                if (!gap || !buttons) settings->reject();
                QVERIFY(gap && buttons);
                gap->setValue(500);
                buttons->button(QDialogButtonBox::Ok)->click();
            });
            focus->setCurrentIndex(2);
            rules->click();
            QVERIFY(focus->currentIndex()==0 && focus->count()==3 && paths->count()==1);
            QVERIFY(calc() && !apply->isEnabled() && !lines->count());
            const auto failure=report->toPlainText();
            QVERIFY2(failure.contains("异网净距"),qPrintable(failure));
            const auto refused=view->grab().toImage();
            QVERIFY(!lit(refused,{500,750}));
            focus->setCurrentIndex(2);
            QVERIFY(report->toPlainText().contains(failure) && !apply->isEnabled() && !compare->isEnabled());
            focus->setCurrentIndex(0);
            QCOMPARE(report->toPlainText(),failure);
            QCOMPARE(view->grab().toImage(),refused);
            focus->setCurrentIndex(2);
            scope->setCurrentIndex(2);
            QVERIFY(!focus->isVisible() && !focus->count() && !view->documentNotice().contains("保留路径"));
            QVERIFY(!paths->count() && !paths->isVisible() && !keep->count() && !apply->isEnabled());
            seen=true;
        });
        action->trigger();
        QVERIFY(seen && !window.editSession().canUndo());
    }
    void isolateStubPreview() {
        pt::StudioDocument board;
        board.parts={{1,{500,500},0},{2,{500,1500},0}};
        auto bytes=board.encode();
        const QByteArray branch="FT\n500 1000 200 1000 12 1\n";
        bytes.insert(bytes.indexOf("ENDPCB"),branch+"FT\n500 1000 200 1000 12 3\nFT\n500 1000 200 1000 12 6\n"
            "FV\n500 1000 60 20\nFT\n500 500 500 1000 12 1\nFT\n500 1000 500 1500 12 6\nFT\n800 500 800 1500 12 6\n");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile input(dir.filePath("layer.pcb")),file(dir.filePath("layer.net"));
        QVERIFY(input.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        QCOMPARE(input.write(bytes),bytes.size()); input.close();
        QVERIFY(file.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        file.write("(\nA\nR1-1\nR2-1\n)\n(\nB\nR1-2\nR2-2\n)\n"); file.close();
        pt::MainWindow window;
        auto* action=window.findChild<QAction*>("netlist.route");
        auto* browser=window.findChild<pt::NetlistBrowser*>();
        auto* main=window.findChild<pt::BoardCanvas*>();
        QVERIFY(action && browser && main && window.inspectFile(input.fileName()));
        QVERIFY(browser->loadFile(file.fileName()));
        QCOMPARE(action->isEnabled(),pt::trackPlacementUserEntryAvailable());
        if (!action->isEnabled()) return;
        main->setLayerVisible(2,false);
        const auto revision=window.editSession().revision();
        QSignalSpy changed(main,&pt::BoardCanvas::trackPlacementContextChanged);
        bool seen=false;
        QTimer::singleShot(0,&window,[&] {
            auto* dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dlg);
            const auto close=qScopeGuard([&] { dlg->reject(); });
            auto* view=dlg->findChild<pt::BoardCanvas*>();
            auto* scope=dlg->findChild<QComboBox*>("boardRouteScope");
            auto* clean=dlg->findChild<QComboBox*>("boardRouteCleanup");
            auto* stubs=dlg->findChild<QComboBox*>("boardRouteStubs");
            auto* isolate=dlg->findChild<QCheckBox*>("boardStubLayerOnly");
            auto* compare=dlg->findChild<QCheckBox*>("boardStubCompare");
            auto* compute=dlg->findChild<QPushButton*>("automationPreview");
            auto* apply=dlg->findChild<QPushButton*>("automationApply");
            QVERIFY(view && scope && clean && stubs && isolate && compare && compute && apply);
            QVERIFY(!isolate->isVisible());
            scope->setCurrentIndex(1);
            clean->setCurrentText(QStringLiteral("逐条检查悬空支路"));
            compute->click();
            QVERIFY(QTest::qWaitFor([&] { return scope->isEnabled(); }));
            QCOMPARE(stubs->count(),3);
            QVERIFY(isolate->isVisible() && !isolate->isEnabled() && !isolate->isChecked());
            const auto layersMatch=[&](int only) {
                for (int i=1;i<=13;++i) if (view->layerVisible(i)!=(!only || i>6 || i==only)) return false;
                return true;
            };
            stubs->setCurrentIndex(0);
            QVERIFY(isolate->isEnabled() && isolate->text().contains("第 1 层"));
            view->zoomIn();
            view->centerOn({350,1000});
            const auto tip=view->boardToScreen({200,1000});
            isolate->click();
            QVERIFY(layersMatch(1) && view->document()==main->document());
            compute->click();
            QVERIFY(QTest::qWaitFor([&] { return scope->isEnabled(); }));
            QVERIFY(apply->isEnabled() && layersMatch(1));
            QCOMPARE(view->boardToScreen({200,1000}),tip);
            QVERIFY(view->documentNotice().contains("尚未提交"));
            auto expected=bytes;
            expected.replace(branch,"");
            QCOMPARE(view->document()->sourceBytes,expected);
            compare->click();
            QVERIFY(layersMatch(1) && !apply->isEnabled() && view->documentNotice().contains("改动前"));
            isolate->click();
            QVERIFY(layersMatch(0) && !apply->isEnabled() && view->document()==main->document());
            compare->click();
            QVERIFY(apply->isEnabled() && layersMatch(0));
            isolate->click();
            QCOMPARE(view->document()->sourceBytes,expected);
            QCOMPARE(view->boardToScreen({200,1000}),tip);
            stubs->setCurrentIndex(2);
            QVERIFY(layersMatch(0) && !isolate->isChecked() && !apply->isEnabled() && !compare->isEnabled());
            isolate->click();
            QVERIFY(layersMatch(3) && !compute->isEnabled() && !apply->isEnabled());
            stubs->setCurrentIndex(1);
            QVERIFY(layersMatch(0) && !apply->isEnabled() && compute->isEnabled());
            isolate->click();
            QVERIFY(layersMatch(6));
            scope->setCurrentIndex(2);
            QVERIFY(layersMatch(0) && !isolate->isVisible() && !isolate->isChecked());
            seen=true;
        });
        action->trigger();
        QVERIFY(seen && changed.isEmpty() && !main->layerVisible(2));
        QCOMPARE(window.editSession().revision(),revision);
        QVERIFY(!window.editSession().canUndo() && !window.editSession().dirty());
        QCOMPARE(main->document()->sourceBytes,bytes);
    }
    void highlightSinglePendingConnection() {
        QTemporaryDir dir;
        QFile board(dir.filePath("pins.pcb")), file(dir.filePath("pins.net"));
        QVERIFY(board.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        board.write(pcb()); board.close();
        QVERIFY(file.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        file.write("(\nGND\nU1-1\nU1-2\n)\n(\nLOST\nU9-1\n)\n"); file.close();
        pt::MainWindow window;
        auto* action=window.findChild<QAction*>("highlight.connection");
        auto* browser=window.findChild<pt::NetlistBrowser*>();
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        QVERIFY(action && !action->isEnabled());
        QVERIFY(window.inspectFile(board.fileName()));
        QVERIFY(!action->isEnabled());
        QVERIFY(browser->loadFile(file.fileName()));
        QVERIFY(action->isEnabled());
        auto inspect=[&](int mode) {
            bool seen=false;
            QTimer::singleShot(0,&window,[&] {
                auto* dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                QVERIFY(dlg);
                QTimer::singleShot(5000,dlg,&QDialog::reject);
                auto* info=dlg->findChild<QLabel*>("connectionInfo");
                auto* list=dlg->findChild<QListWidget*>("connectionList");
                auto* search=dlg->findChild<QLineEdit*>("connectionSearch");
                auto* ok=dlg->findChild<QPushButton*>("connectionApply");
                QVERIFY(info && list && search && ok);
                QVERIFY(QTest::qWaitFor([&] { return !info->text().contains("正在分析"); },3000));
                QCOMPARE(list->count(),mode==2 ? 0 : 1);
                if (mode==2) { QVERIFY(!ok->isEnabled()); seen=true; dlg->reject(); return; }
                QVERIFY(list->item(0)->text().contains("100.00 mil"));
                search->setText("LOST"); QVERIFY(!ok->isEnabled());
                search->setText("u1-2"); QVERIFY(ok->isEnabled());
                seen=true;
                if (mode==1) browser->clearExternal(); else ok->click();
            });
            action->trigger();
            QVERIFY(seen);
        };
        inspect(0);
        QVERIFY(canvas->hasConnection());
        QCOMPARE(canvas->netPads().size(),2);
        window.findChild<QAction*>("highlight.reset")->trigger();
        QVERIFY(!canvas->hasConnection() && canvas->netPads().isEmpty());
        canvas->setLayerVisible(13,false); inspect(2); canvas->setLayerVisible(13,true);
        inspect(0); inspect(1);
        QVERIFY(!canvas->hasConnection() && !action->isEnabled() && !window.editSession().dirty());
    }
    void namedNetTargets() {
        QTemporaryDir dir;
        QFile board(dir.filePath("target.pcb"));
        QVERIFY(board.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        board.write(pcb()); board.close();
        QFile file(dir.filePath("names.net"));
        QVERIFY(file.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        file.write("(\nA\nU1-1\n)\n(\nB\nU1-2\n)\n"); file.close();
        pt::MainWindow window;
        auto* jump = window.findChild<QAction*>("jump.net");
        auto* highlight = window.findChild<QAction*>("highlight.net");
        auto* browser = window.findChild<pt::NetlistBrowser*>();
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        QVERIFY(jump && highlight && !jump->isEnabled() && !highlight->isEnabled());
        QVERIFY(window.inspectFile(board.fileName()));
        QVERIFY(browser->loadFile(file.fileName()));
        QVERIFY(jump->isEnabled() && highlight->isEnabled());
        auto choose = [&](QString term, QAction* action, bool clear) {
            bool seen = false;
            QTimer::singleShot(0,&window,[&] {
                auto* dlg = qobject_cast<QDialog*>(QApplication::activeModalWidget());
                QVERIFY(dlg);
                QTimer::singleShot(1000,dlg,&QDialog::reject);
                auto* edit = dlg->findChild<QLineEdit*>("netTargetSearch");
                auto* list = dlg->findChild<QListWidget*>("netTargetList");
                QVERIFY(edit && list);
                edit->setText(term);
                QCOMPARE(list->count(),1);
                seen = true;
                if (clear) browser->clearExternal(); else dlg->accept();
            });
            action->trigger();
            QVERIFY(seen);
        };
        choose("B",highlight,false);
        QCOMPARE(canvas->netPads(),QList<qsizetype>({1}));
        QVERIFY(!canvas->selection());
        choose("U1-1",jump,false);
        QVERIFY(canvas->selection());
        QCOMPARE(canvas->selection()->index,0);
        choose("U1-2",jump,true);
        QVERIFY(!jump->isEnabled());
        QVERIFY(canvas->netPads().isEmpty());
        QCOMPARE(canvas->selection()->index,0);
        QVERIFY(!window.editSession().dirty());
    }

    void duplicateNetNamesAreNotMerged() {
        const auto input=pt::LegacyNetlistReader::parse("(\nGND\nU1-1\n)\n(\nGND\nU1-2\n)\n");QVERIFY(input.succeeded());
        const auto result=pt::mapNetlist(*input.netlist,nullptr);QCOMPARE(result.nets.size(),2);QVERIFY(result.diagnostics.join('\n').contains(QStringLiteral("重复网络名")));QCOMPARE(result.resolved,0);
        const auto board=pt::LegacyPcbReader::parse(pcb());QVERIFY(board.succeeded());
        const auto mapped=pt::mapNetlist(*input.netlist,board.document.get());
        QCOMPARE(mapped.ambiguous,2);QCOMPARE(mapped.resolved,0);
        QVERIFY(mapped.nets[0].uniquePads.isEmpty());QVERIFY(mapped.nets[1].uniquePads.isEmpty());
    }
    void uiHighlightActivationAndBoardLifecycle() {
        QTemporaryDir dir;QFile boardFile(dir.filePath(QStringLiteral("board.pcb")));QVERIFY(boardFile.open(QIODevice::WriteOnly));boardFile.write(pcb());boardFile.close();
        QFile netFile(dir.filePath(QStringLiteral("fixture.net")));QVERIFY(netFile.open(QIODevice::WriteOnly));netFile.write(net());netFile.close();
        pt::MainWindow window;window.show();window.activateWindow();QVERIFY(QTest::qWaitForWindowExposed(&window));QVERIFY(QTest::qWaitForWindowActive(&window));QVERIFY(window.inspectFile(boardFile.fileName()));
        auto* browser=window.findChild<pt::NetlistBrowser*>();auto* canvas=window.findChild<pt::BoardCanvas*>();
        QVERIFY(browser->loadFile(netFile.fileName()));QCOMPARE(canvas->netPads().size(),2);
        auto* nodes=browser->findChild<QListView*>(QStringLiteral("netlistNodes"));QCOMPARE(nodes->model()->rowCount(),2);
        browser->show();browser->raise();nodes->setCurrentIndex(nodes->model()->index(1,0));nodes->setFocus();QTest::keyClick(nodes,Qt::Key_Return);
        QVERIFY(canvas->selection());QCOMPARE(canvas->selection()->index,1);
        QVERIFY((canvas->boardToScreen({100,0})-QPointF(canvas->rect().center())).manhattanLength()<1e-6);
        auto* search=browser->findChild<QLineEdit*>(QStringLiteral("netlistSearch"));search->setText(QStringLiteral("[") );QVERIFY(canvas->netPads().isEmpty());search->clear();QCOMPARE(canvas->netPads().size(),2);
        window.findChild<QAction*>(QStringLiteral("highlight.reset"))->trigger();QVERIFY(canvas->netPads().isEmpty());
        canvas->setFocus();QTest::keyClick(canvas,Qt::Key_N);auto* menu=window.findChild<QMenu*>(QStringLiteral("menu.N"));QTRY_VERIFY(menu->isVisible());QTest::keyClick(menu,Qt::Key_N);QTRY_VERIFY(search->hasFocus());
        search->clear();canvas->setFocus();QTest::keyClick(canvas,Qt::Key_N,Qt::ControlModifier|Qt::AltModifier);
        QTRY_VERIFY(search->hasFocus());
        auto* drc = window.findChild<QAction*>(QStringLiteral("netlist.drc"));
        QVERIFY(drc && drc->isEnabled());
        QVERIFY(!window.findChild<QAction*>(QStringLiteral("file.save"))->isEnabled());
        const auto before = window.editSession().document();
        bool checked = false;
        QTimer::singleShot(20,&window,[&] {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            const auto close = qScopeGuard([&] { dialog->reject(); });
            auto* run = dialog->findChild<QPushButton*>("runDrc");
            auto* report = dialog->findChild<QPlainTextEdit*>("drcText");
            QVERIFY(run && report && report->isReadOnly());
            run->click();
            QTRY_VERIFY(run->isEnabled());
            QVERIFY(report->toPlainText().contains(QStringLiteral("未取得单一闭合")));
            QVERIFY(report->toPlainText().contains(QStringLiteral("网络分离")));
            checked = true;
        });
        drc->trigger();
        QVERIFY(checked);
        QCOMPARE(window.editSession().document(),before);
        QVERIFY(!window.editSession().dirty());
        QVERIFY(netFile.open(QIODevice::ReadOnly));QCOMPARE(netFile.readAll(),net());netFile.close();
        window.findChild<QAction*>(QStringLiteral("file.close"))->trigger();QVERIFY(!browser->netlist());QVERIFY(canvas->netPads().isEmpty());
    }
    void hiddenLayerNavigationDoesNotRevealPadOutline() {
        const auto board=pt::LegacyPcbReader::parse(pcb());QVERIFY(board.succeeded());
        pt::BoardCanvas canvas;canvas.resize(800,600);canvas.setDocument(board.document);canvas.setGridVisible(false);canvas.setLayerVisible(13,false);canvas.show();
        QVERIFY(QTest::qWaitForWindowExposed(&canvas));canvas.centerOn({0,0});
        const auto before=canvas.grab().toImage();QVERIFY(canvas.focusPad(0));QVERIFY(!canvas.layerVisible(13));
        QCOMPARE(canvas.grab().toImage(),before);
        canvas.setDocument(nullptr);QVERIFY(canvas.netPads().isEmpty());
    }

    void missingFilePreservesNetworkAndExplicitCancelClearsIt() {
        const auto board=pt::LegacyPcbReader::parse(pcb());QVERIFY(board.succeeded());
        QTemporaryDir dir;QFile file(dir.filePath(QStringLiteral("fixture.net")));
        QVERIFY(file.open(QIODevice::WriteOnly));file.write(net());file.close();
        pt::NetlistBrowser browser;browser.setBoard(board.document);
        QVERIFY(browser.loadFile(file.fileName()));QVERIFY(browser.netlist());
        const auto* previous=browser.netlist();
        QVERIFY(!browser.loadFile(dir.filePath(QStringLiteral("missing.net"))));QCOMPARE(browser.netlist(),previous);
        QSignalSpy loaded(&browser,&pt::NetlistBrowser::netlistLoaded);
        browser.requestFile(file.fileName());browser.clearExternal();
        QTRY_VERIFY(browser.findChild<QPushButton*>(QStringLiteral("netlistOpen"))->isEnabled());
        QVERIFY(!browser.netlist());QCOMPARE(loaded.size(),0);
        browser.requestFile(file.fileName());QTRY_COMPARE(loaded.size(),1);QVERIFY(browser.netlist());
        browser.setBoard(pt::LegacyPcbReader::parse(pcb()).document);
        QVERIFY(!browser.netlist());
    }

    void discardedReadDoesNotResetCurrentNetwork_data() {
        QTest::addColumn<bool>("replaceBoard");
        QTest::newRow("换板") << true;
        QTest::newRow("移除外部网表") << false;
    }
    void discardedReadDoesNotResetCurrentNetwork() {
        QFETCH(bool, replaceBoard);
        const auto current = pt::LegacyPcbReader::parse(pcb("NETDEF\nFIRST\n(\nU1-1\n)\nNETDEF\nSECOND\n(\nU1-2\n)\n"));
        QVERIFY2(current.succeeded(), qPrintable(current.error));
        const auto initial = pt::LegacyPcbReader::parse(pcb());
        QVERIFY(initial.succeeded());
        QTemporaryDir dir;
        QFile file(dir.filePath(QStringLiteral("old.net")));
        QVERIFY(file.open(QIODevice::WriteOnly)); QCOMPARE(file.write(net()), net().size()); file.close();
        pt::NetlistBrowser browser;
        browser.setBoard(replaceBoard ? initial.document : current.document);
        QVERIFY(browser.loadFile(file.fileName()));
        auto* pool = QThreadPool::globalInstance();
        QVERIFY(pool->waitForDone(5000));
        const auto threads = pool->maxThreadCount();
        pool->setMaxThreadCount(1);
        QSemaphore entered, release;
        const auto restore = qScopeGuard([&] { release.release(); pool->waitForDone(); pool->setMaxThreadCount(threads); });
        pool->start(QRunnable::create([&] { entered.release(); release.acquire(); }));
        QVERIFY(entered.tryAcquire(1, 5000));
        QSignalSpy loaded(&browser, &pt::NetlistBrowser::netlistLoaded);
        browser.requestFile(file.fileName());
        auto* watcher = browser.findChild<QFutureWatcherBase*>(); QVERIFY(watcher);
        QSignalSpy destroyed(watcher, &QObject::destroyed);
        auto* open = browser.findChild<QPushButton*>(QStringLiteral("netlistOpen"));
        auto* clear = browser.findChild<QPushButton*>(QStringLiteral("netlistClear"));
        auto* copper = browser.findChild<QPushButton*>(QStringLiteral("copperAnalyze"));
        QVERIFY(!open->isEnabled()); QVERIFY(clear->isEnabled()); QVERIFY(!copper->isEnabled());
        if (replaceBoard) browser.setBoard(current.document); else browser.clearExternal();
        auto* search = browser.findChild<QLineEdit*>(QStringLiteral("netlistSearch"));
        auto* networks = browser.findChild<QListWidget*>(QStringLiteral("netlistNets"));
        auto* nodes = browser.findChild<QListView*>(QStringLiteral("netlistNodes"));
        auto* details = browser.findChild<QPlainTextEdit*>(QStringLiteral("netlistDetails"));
        auto* status = browser.findChild<QLabel*>(QStringLiteral("netlistStatus"));
        QSignalSpy highlighted(&browser, &pt::NetlistBrowser::padsHighlighted);
        search->setText(QStringLiteral("SECOND"));
        QCOMPARE(networks->currentRow(), 1); QCOMPARE(nodes->model()->rowCount(), 1);
        nodes->setCurrentIndex(nodes->model()->index(0,0));
        QVERIFY(!highlighted.isEmpty()); QCOMPARE(highlighted.last().first().value<QList<qsizetype>>(), QList<qsizetype>{1});
        highlighted.clear();
        const auto currentDetails = details->toPlainText();
        const auto currentStatus = status->text();
        release.release(); QTRY_COMPARE(destroyed.size(), 1);
        QCOMPARE(loaded.size(), 0); QCOMPARE(browser.netlist(), current.document->embeddedNetlist.get());
        QCOMPARE(search->text(), QStringLiteral("SECOND")); QCOMPARE(networks->currentRow(), 1);
        QCOMPARE(nodes->currentIndex().row(), 0); QCOMPARE(highlighted.size(), 0);
        QCOMPARE(details->toPlainText(), currentDetails); QCOMPARE(status->text(), currentStatus);
        QVERIFY(open->isEnabled()); QVERIFY(!clear->isEnabled()); QVERIFY(copper->isEnabled());
    }

    void netStatusKeepsCanvas_data() {
        QTest::addColumn<int>("width");
        QTest::addColumn<int>("length");
        for (int width : {1440,1100}) {
            for (int length : {1,96}) {
                QTest::addRow("%d-%d",width,length) << width << length;
            }
        }
    }
    void netStatusKeepsCanvas() {
        QFETCH(int,width);
        QFETCH(int,length);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto write=[](const QString& path,const QByteArray& bytes) {
            QFile file(path);
            return file.open(QIODevice::NewOnly|QIODevice::WriteOnly) && file.write(bytes)==bytes.size();
        };
        const auto board=dir.filePath(QStringLiteral("one.pcb"));
        const auto valid=dir.filePath(QString(length,QLatin1Char('A'))+QStringLiteral(".net"));
        const auto bad=dir.filePath(QStringLiteral("bad.net"));
        QVERIFY(write(board,pcb("FT\n0 0 100 0 10 1 42\n")));
        QVERIFY(write(valid,net()));
        QVERIFY(write(bad,"(\nBROKEN\nU1-1\n"));
        pt::MainWindow window;
        QVERIFY(window.inspectFile(board));
        auto* browser=window.findChild<pt::NetlistBrowser*>();
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        QVERIFY(browser && canvas);
        auto* status=browser->findChild<QLabel*>(QStringLiteral("netlistStatus"));
        QVERIFY(status);
        window.resize(width,width==1440?850:760);
        window.show();browser->raise();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QTest::qWait(40);
        const auto initial=canvas->geometry();
        const auto dock=browser->geometry();
        const auto point=[&] {return canvas->mapTo(&window,canvas->boardToScreen({50,0}).toPoint());};
        const auto hit=point();
        const auto verify=[&](const char* stage) {
            QTest::qWait(40);
            QVERIFY2(browser->geometry()==dock,stage);
            QVERIFY2(canvas->geometry()==initial,stage);
            QVERIFY2(point()==hit,stage);
            QVERIFY2(status->isVisible() && status->height()>=status->heightForWidth(status->width()),stage);
        };
        verify("初始");
        QVERIFY(browser->loadFile(valid));
        verify("成功");
        QSignalSpy loaded(browser,&pt::NetlistBrowser::netlistLoaded);
        browser->requestFile(bad);
        QTRY_COMPARE(loaded.size(),1);
        QVERIFY(!loaded.first().first().toBool());
        QVERIFY(status->text().contains(valid) && status->text().contains(QStringLiteral("载入失败")));
        verify("失败");
        if (length>1) {
            // 长文件名没有词间断点；仅限制横向伸展会造成实际内容被裁掉。
            const auto bounds=status->fontMetrics().boundingRect(QRect(0,0,status->width(),0),
                                                                 Qt::TextWrapAnywhere,status->text());
            QVERIFY(status->height()>=bounds.height());
        }
        QTest::mouseClick(window.windowHandle(),Qt::LeftButton,Qt::NoModifier,hit);
        QVERIFY(canvas->selection() && canvas->selection()->kind==pt::PrimitiveKind::Track && canvas->selection()->index==0);
        QVERIFY(browser->loadFile(valid));
        verify("恢复");
        browser->clearExternal();
        verify("清空");
        QVERIFY(status->text().startsWith(QStringLiteral("尚无网表。")));
    }

    void failedReplacementPreservesSourceSelectionAndCopper_data() {
        QTest::addColumn<bool>("asynchronous");QTest::addColumn<bool>("useInternal");
        QTest::newRow("sync-external") << false << false;
        QTest::newRow("async-external") << true << false;
        QTest::newRow("sync-internal") << false << true;
        QTest::newRow("async-internal") << true << true;
    }
    void failedReplacementPreservesSourceSelectionAndCopper() {
        QFETCH(bool,asynchronous);QFETCH(bool,useInternal);
        const auto board=pt::LegacyPcbReader::parse(pcb("NETDEF\nINTERNAL\n(\nU1-1\nU1-2\n)\n"));
        QVERIFY(board.succeeded());QTemporaryDir directory;
        const auto valid=directory.filePath(QStringLiteral("valid.net"));
        const auto invalid=directory.filePath(QStringLiteral("invalid.net"));
        const auto replacement=directory.filePath(QStringLiteral("replacement.net"));
        const auto put=[](const QString& path,const QByteArray& bytes) {
            QFile file(path);if (!file.open(QIODevice::WriteOnly)) return false;
            return file.write(bytes)==bytes.size();
        };
        QVERIFY(put(valid,net()));QVERIFY(put(invalid,"invalid"));
        QVERIFY(put(replacement,"(\nREPLACEMENT\nU1-1\n)\n"));
        pt::NetlistBrowser browser;browser.setBoard(board.document);QVERIFY(browser.loadFile(valid));
        auto* source=browser.findChild<QComboBox*>(QStringLiteral("netlistSource"));
        auto* search=browser.findChild<QLineEdit*>(QStringLiteral("netlistSearch"));
        auto* nets=browser.findChild<QListWidget*>(QStringLiteral("netlistNets"));
        auto* nodes=browser.findChild<QListView*>(QStringLiteral("netlistNodes"));
        auto* details=browser.findChild<QPlainTextEdit*>(QStringLiteral("netlistDetails"));
        auto* status=browser.findChild<QLabel*>(QStringLiteral("netlistStatus"));
        source->setCurrentIndex(source->findData(useInternal?0:1));
        search->setText(useInternal?QStringLiteral("INTERNAL"):QStringLiteral("GND"));
        nodes->setCurrentIndex(nodes->model()->index(1,0));
        QSignalSpy analyzed(&browser,&pt::NetlistBrowser::copperAnalysisFinished);
        browser.runCopperAnalysis();QTRY_COMPARE(analyzed.size(),1);
        const auto* previous=browser.netlist();const auto text=details->toPlainText();
        const auto query=search->text();const auto sourceIndex=source->currentIndex();
        const auto netRow=nets->currentRow();const auto nodeRow=nodes->currentIndex().row();
        const auto nodeText=nodes->model()->index(0,0).data().toString();
        QSignalSpy loaded(&browser,&pt::NetlistBrowser::netlistLoaded);
        QSignalSpy highlights(&browser,&pt::NetlistBrowser::padsHighlighted);
        const auto load=[&](const QString& path) {
            const auto before=loaded.size();
            if (asynchronous) browser.requestFile(path);else browser.loadFile(path);
            QTRY_COMPARE(loaded.size(),before+1);
        };
        for (const auto& path : {invalid,directory.filePath(QStringLiteral("missing.net"))}) {
            load(path);QVERIFY(!loaded.last()[0].toBool());
            QCOMPARE(browser.netlist(),previous);QCOMPARE(source->count(),2);
            QCOMPARE(source->currentIndex(),sourceIndex);QCOMPARE(search->text(),query);
            QCOMPARE(nets->currentRow(),netRow);QCOMPARE(nodes->currentIndex().row(),nodeRow);
            QCOMPARE(nodes->model()->rowCount(),2);QCOMPARE(nodes->model()->index(0,0).data().toString(),nodeText);
            QCOMPARE(browser.mapping().resolved,2);QCOMPARE(details->toPlainText(),text);
            QCOMPARE(highlights.size(),0);
            QVERIFY(status->text().contains(QStringLiteral("载入失败")));
            QVERIFY(status->text().contains(QStringLiteral("已保留")));
            QVERIFY(browser.findChild<QPushButton*>(QStringLiteral("netlistOpen"))->isEnabled());
            QVERIFY(browser.findChild<QPushButton*>(QStringLiteral("netlistClear"))->isEnabled());
            QVERIFY(browser.findChild<QPushButton*>(QStringLiteral("copperAnalyze"))->isEnabled());
        }
        // 失败时仍保留另一来源，可切换；明确移除才删除外部网表。
        source->setCurrentIndex(source->findData(useInternal?1:0));
        QCOMPARE(browser.netlist()->embedded,!useInternal);
        source->setCurrentIndex(source->findData(useInternal?0:1));
        load(replacement);QVERIFY(loaded.last()[0].toBool());
        QVERIFY(!browser.netlist()->embedded);QCOMPARE(browser.netlist()->filePath,replacement);
        QCOMPARE(browser.netlist()->nets[0].name,QStringLiteral("REPLACEMENT"));
        QVERIFY(search->text().isEmpty());QCOMPARE(nodes->model()->rowCount(),1);
        QVERIFY(!details->toPlainText().contains(QStringLiteral("当前工作文档修订")));
        browser.clearExternal();QVERIFY(browser.netlist()->embedded);QCOMPARE(source->count(),1);
        QVERIFY(!status->text().contains(QStringLiteral("已保留")));
    }

    void embeddedFallbackAndFailedExternalPreserveActiveData() {
        const auto board=pt::LegacyPcbReader::parse(pcb("NETDEF\nINTERNAL\n(\nU1-1\n)\n"));QVERIFY(board.succeeded());
        QTemporaryDir dir;QFile file(dir.filePath(QStringLiteral("external.net")));QVERIFY(file.open(QIODevice::WriteOnly));file.write(net());file.close();
        pt::NetlistBrowser browser;browser.setBoard(board.document);QVERIFY(browser.netlist()->embedded);
        QVERIFY(browser.loadFile(file.fileName()));QVERIFY(!browser.netlist()->embedded);
        auto* source=browser.findChild<QComboBox*>(QStringLiteral("netlistSource"));QCOMPARE(source->count(),2);
        source->setCurrentIndex(source->findData(0));QVERIFY(browser.netlist()->embedded);
        source->setCurrentIndex(source->findData(1));QVERIFY(!browser.netlist()->embedded);
        browser.clearExternal();QVERIFY(browser.netlist()->embedded);
        QVERIFY(!browser.loadFile(dir.filePath(QStringLiteral("missing.net"))));QVERIFY(browser.netlist()->embedded);QCOMPARE(browser.netlist()->nets[0].name,QStringLiteral("INTERNAL"));
        browser.setBoard(nullptr);QVERIFY(!browser.netlist());
    }
    void backgroundBoardChangeDiscardsLateResult() {
        QTemporaryDir dir;QFile file(dir.filePath(QStringLiteral("fixture.net")));QVERIFY(file.open(QIODevice::WriteOnly));file.write(net());file.close();
        pt::NetlistBrowser browser;QSignalSpy loaded(&browser,&pt::NetlistBrowser::netlistLoaded);
        browser.requestFile(file.fileName());browser.setBoard(nullptr);
        QTRY_VERIFY(browser.findChild<QPushButton*>(QStringLiteral("netlistOpen"))->isEnabled());QVERIFY(!browser.netlist());QCOMPARE(loaded.size(),0);
        browser.requestFile(file.fileName());QTRY_COMPARE(loaded.size(),1);QVERIFY(loaded.last()[0].toBool());QVERIFY(browser.netlist());
    }
    void dosEofAndMetadataArePreservedExactly() {
        const QByteArray block="NETDEF\r\nA\r\n[\r\n x  \r\n]\r\n(\r\nU1-1\r\n)\r\n";
        const auto embedded=pt::LegacyNetlistReader::readEmbedded(block,8,1);
        QVERIFY2(embedded.error.isEmpty(),qPrintable(embedded.error));QCOMPARE(embedded.net.metadata,QByteArray("[\r\n x  \r\n]\r\n"));
        const auto input=pcb("NETDEF\nA\n(\nU1-1\n)\n")+QByteArray("\x1a \t\r\n");
        const auto result=pt::LegacyPcbReader::parse(input);QVERIFY2(result.succeeded(),qPrintable(result.error));QCOMPARE(result.document->byteSize,input.size());
        QTemporaryDir directory;QFile file(directory.filePath(QStringLiteral("eof.pcb")));QVERIFY(file.open(QIODevice::WriteOnly));file.write(input);file.close();
        const auto info=pt::LegacyPcbInspector::inspect(file.fileName());QVERIFY(info.succeeded());QCOMPARE(info.info.sha256,result.document->sha256);
        QVERIFY(!pt::LegacyPcbReader::parse(input+"FT\n0 0 1 1 1 1\n").succeeded());
        QVERIFY(pt::LegacyNetlistReader::parse(net()+QByteArray("\x1a \t\r\n")).succeeded());
        auto board=std::make_shared<pt::BoardDocument>();board->components.append({QStringLiteral("U1"),{},{},{},0});
        board->pads.append({{0,0},60,60,1,20,1,13,QStringLiteral("-"),{0,0}});
        const auto negativePin=pt::LegacyNetlistReader::parse("(\nA\nU1--\n)\n");QVERIFY(negativePin.succeeded());
        QCOMPARE(pt::mapNetlist(*negativePin.netlist,board.get()).resolved,1);
    }

    void footprintSummary_data() {
        QTest::addColumn<QByteArray>("declarations"); QTest::addColumn<QByteArray>("nets");
        QTest::addColumn<int>("code"); QTest::addColumn<int>("same"); QTest::addColumn<int>("different");
        QTest::addColumn<int>("unknown"); QTest::addColumn<int>("absent");
        const QByteArray decl="[\nU1\nDIP\nOther\n]\n", changed="[\nU1\nDIP \nValue\n]\n";
        const QByteArray two="(\nA\nU1-1\nU1-2\n)\n";
        QTest::addColumn<int>("conflicts"); QTest::addColumn<QByteArray>("input");
        QTest::newRow("comment-only") << decl << two << 0 << 2 << 0 << 0 << 0 << 0 << pcb();
        QTest::newRow("space") << changed << two << 0 << 0 << 2 << 0 << 0 << 0 << pcb();
        QTest::newRow("no-declaration") << QByteArray() << two << 0 << 0 << 0 << 0 << 2 << 0 << pcb();
        QTest::newRow("empty-name") << QByteArray("[\nU1\n\nV\n]\n") << two << 0 << 0 << 0 << 2 << 0 << 0 << pcb();
        QTest::newRow("high-byte") << decl << two << 0 << 0 << 0 << 2 << 0 << 0 << pcb().replace("DIP","D\x82");
        QTest::newRow("duplicate-declaration") << decl+decl << two << 2 << 0 << 0 << 0 << 0 << 0 << pcb();
        QTest::newRow("conflict") << changed << two+"(\nB\nU1-1\n)\n" << 2 << 0 << 1 << 0 << 0 << 2 << pcb();
        QTest::newRow("duplicate-node") << decl << QByteArray("(\nA\nU1-1\nU1-1\n)\n") << 0 << 1 << 0 << 0 << 0 << 0 << pcb();
        QTest::newRow("missing-node") << QByteArray() << QByteArray("(\nA\nU1-3\n)\n") << 2 << 0 << 0 << 0 << 0 << 0 << pcb();
    }
    void footprintSummary() {
        QFETCH(QByteArray,declarations); QFETCH(QByteArray,nets); QFETCH(int,code);
        QFETCH(int,same); QFETCH(int,different); QFETCH(int,unknown); QFETCH(int,absent);
        QTemporaryDir dir; QVERIFY(dir.isValid());
        QFETCH(QByteArray,input); QFETCH(int,conflicts);
        QFile board(dir.filePath("a.pcb")), file(dir.filePath("a.net"));
        QVERIFY(board.open(QIODevice::WriteOnly)); QCOMPARE(board.write(input),input.size()); board.close();
        QVERIFY(file.open(QIODevice::WriteOnly)); QCOMPARE(file.write(declarations+nets),declarations.size()+nets.size()); file.close();
        const auto exe=QStandardPaths::findExecutable("pt-netlist-check",{QCoreApplication::applicationDirPath()});
        QVERIFY(!exe.isEmpty()); QProcess process;
        process.start(exe,{file.fileName(),board.fileName()}); QVERIFY(process.waitForFinished(10000)); QCOMPARE(process.exitCode(),code);
        const auto report=QJsonDocument::fromJson(process.readAllStandardOutput()).object();
        const auto summary=report["assigned_pad_footprints"].toObject();
        QCOMPARE(summary["same_name"].toInt(-1),same); QCOMPARE(summary["different_name"].toInt(-1),different);
        QCOMPARE(summary["unknown_name"].toInt(-1),unknown); QCOMPARE(summary["undeclared"].toInt(-1),absent);
        QCOMPARE(summary["nets_with_different_name"].toInt(-1),different ? 1 : 0);
        const auto parsed=pt::LegacyPcbReader::parse(input); QVERIFY(parsed.succeeded());
        QCOMPARE(report["board_sha256"].toString(),parsed.document->sha256);
        process.start(exe,{file.fileName()}); QVERIFY(process.waitForFinished(10000));
        QCOMPARE(process.exitCode(),conflicts ? 2 : 0);
        const auto standalone=QJsonDocument::fromJson(process.readAllStandardOutput()).object();
        QCOMPARE(standalone["conflicting"].toInt(-1),conflicts);
        QVERIFY(standalone["assigned_pad_footprints"].isNull()); QVERIFY(standalone["board_sha256"].isNull());
    }

    void diagnosticToolExitCodesAndReadOnlyInputs() {
        QTemporaryDir dir;
        QFile boardFile(dir.filePath(QStringLiteral("board.pcb")));QVERIFY(boardFile.open(QIODevice::WriteOnly));boardFile.write(pcb());boardFile.close();
        QFile netFile(dir.filePath(QStringLiteral("fixture.net")));QVERIFY(netFile.open(QIODevice::WriteOnly));netFile.write(net());netFile.close();
        const auto executable=QStandardPaths::findExecutable(QStringLiteral("pt-netlist-check"),{QCoreApplication::applicationDirPath()});QVERIFY(!executable.isEmpty());
        QProcess process;process.start(executable,{netFile.fileName(),boardFile.fileName()});QVERIFY(process.waitForFinished(10000));QCOMPARE(process.exitCode(),0);
        const auto result=QJsonDocument::fromJson(process.readAllStandardOutput());QVERIFY(result.isObject());QCOMPARE(result.object().value(QStringLiteral("resolved")).toInt(),2);
        QVERIFY(netFile.open(QIODevice::ReadOnly));QCOMPARE(netFile.readAll(),net());netFile.close();
        QVERIFY(netFile.open(QIODevice::WriteOnly));netFile.write("(\nA\nMISSING-1\n)\n");netFile.close();
        process.start(executable,{netFile.fileName(),boardFile.fileName()});QVERIFY(process.waitForFinished(10000));QCOMPARE(process.exitCode(),2);
        QVERIFY(netFile.open(QIODevice::WriteOnly));netFile.write("invalid");netFile.close();
        process.start(executable,{netFile.fileName(),boardFile.fileName()});QVERIFY(process.waitForFinished(10000));QCOMPARE(process.exitCode(),1);
    }

    void trackEditReusesOnlyUnchangedPinInputs() {
        const auto board=pt::LegacyPcbReader::parse(pcb("FT\n0 0 100 0 10 1\n"));
        QVERIFY(board.succeeded());
        QTemporaryDir dir;
        QFile file(dir.filePath("A.NET"));
        QVERIFY(file.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        QCOMPARE(file.write(net()),net().size());
        file.close();
        pt::BoardEditSession edits;
        edits.reset(board.document);
        pt::NetlistBrowser browser;
        browser.setBoard(edits.document());
        QVERIFY(browser.loadFile(file.fileName()));
        const auto previous=browser.mapping().nets;
        const auto* source=browser.netlist();
        auto* nodes=browser.findChild<QListView*>("netlistNodes");
        auto* search=browser.findChild<QLineEdit*>("netlistSearch");
        QVERIFY(nodes && search);
        const auto firstPad=[&] { return nodes->model()->index(0,0).data(Qt::UserRole).toLongLong(); };
        QCOMPARE(firstPad(),0);
        search->setText("missing");
        QVERIFY(edits.moveTrack({pt::PrimitiveKind::Track,0},edits.revision(),{10,0}));
        browser.setBoard(edits.document(),true);
        QVERIFY(browser.mapping().nets.constData()==previous.constData());
        QVERIFY(search->text().isEmpty());
        QCOMPARE(firstPad(),0);
        QVERIFY(edits.undo());
        browser.setBoard(edits.document(),true);
        QVERIFY(browser.mapping().nets.constData()==previous.constData());
        auto swapped=std::make_shared<pt::BoardDocument>(*edits.document());
        swapped->pads.swapItemsAt(0,1);
        browser.setBoard(swapped,true);
        QCOMPARE(browser.netlist(),source);
        QCOMPARE(firstPad(),1);
        auto changed=std::make_shared<pt::BoardDocument>(*swapped);
        changed->components[0].footprint="OTHER";
        browser.setBoard(changed,true);
        QVERIFY(browser.mapping().diagnostics.join('\n').contains(QStringLiteral("封装差异")));
        auto renamed=std::make_shared<pt::BoardDocument>(*changed);
        renamed->components[0].designator="U2";
        browser.setBoard(renamed,true);
        QCOMPARE(firstPad(),-1);
        QCOMPARE(browser.mapping().missing,2);
        browser.setBoard({},true);
        QCOMPARE(browser.mapping().missing,0);
        QCOMPARE(browser.mapping().resolved,0);
        browser.setBoard(edits.document(),true);
        QCOMPARE(browser.mapping().resolved,2);
        QCOMPARE(firstPad(),0);
    }

    void nodeResetCannotRestoreReplacedBoard_data() {
        QTest::addColumn<bool>("beforeReset");
        QTest::newRow("before-reset") << true;
        QTest::newRow("after-reset") << false;
    }
    void nodeResetCannotRestoreReplacedBoard() {
        QFETCH(bool,beforeReset);
        const auto board=pt::LegacyPcbReader::parse(pcb("NETDEF\nA\n(\nU1-1\n)\nNETDEF\nB\n(\nU1-2\n)\n"));
        QVERIFY(board.succeeded());
        pt::NetlistBrowser browser;
        browser.setBoard(board.document);
        auto* nodes=browser.findChild<QListView*>("netlistNodes");
        auto* nets=browser.findChild<QListWidget*>("netlistNets");
        auto* details=browser.findChild<QPlainTextEdit*>("netlistDetails");
        QVERIFY(nodes && nets && details);
        QSignalSpy highlights(&browser,&pt::NetlistBrowser::padsHighlighted);
        const auto reset=beforeReset ? &QAbstractItemModel::modelAboutToBeReset : &QAbstractItemModel::modelReset;
        connect(nodes->model(),reset,&browser,[&]{
            browser.setBoard({});
        },Qt::SingleShotConnection);
        nets->setCurrentRow(1);
        QVERIFY(!browser.netlist());
        QVERIFY(browser.mapping().nets.isEmpty());
        QCOMPARE(nodes->model()->rowCount(),0);
        QCOMPARE(nets->count(),0);
        QVERIFY(!details->toPlainText().contains(QStringLiteral("网络：")));
        QVERIFY(!highlights.isEmpty() && highlights.last().first().value<QList<qsizetype>>().isEmpty());
    }

    void changedEmbeddedSourceInvalidatesSharedPins() {
        const auto board=pt::LegacyPcbReader::parse(pcb("NETDEF\nFIRST\n(\nU1-1\n)\n"));
        const auto other=pt::LegacyPcbReader::parse(pcb("NETDEF\nSECOND\n(\nU1-2\n)\n"));
        QVERIFY(board.succeeded() && other.succeeded());
        pt::NetlistBrowser browser;
        browser.setBoard(board.document);
        auto next=std::make_shared<pt::BoardDocument>(*board.document);
        next->embeddedNetlist=other.document->embeddedNetlist;
        browser.setBoard(next,true);
        QCOMPARE(browser.mapping().nets.first().name,QStringLiteral("SECOND"));
        QCOMPARE(browser.mapping().nets.first().uniquePads,QList<qsizetype>{1});
    }

    void filterPreservesSourceOrderAndNodeIdentity() {
        const auto board=pt::LegacyPcbReader::parse(pcb(
            "NETDEF\nZA[\n(\nU1-1\n)\nNETDEF\na[\n(\nU1-2\n)\nNETDEF\nOTHER\n(\nX-1\n)\n"));
        QVERIFY(board.succeeded());
        pt::NetlistBrowser browser;
        browser.setBoard(board.document);
        auto* search=browser.findChild<QLineEdit*>("netlistSearch");
        auto* nets=browser.findChild<QListWidget*>("netlistNets");
        auto* nodes=browser.findChild<QListView*>("netlistNodes");
        auto* status=browser.findChild<QLabel*>("netlistStatus");
        auto* details=browser.findChild<QPlainTextEdit*>("netlistDetails");
        QVERIFY(search && nets && nodes && status && details);
        QSignalSpy pads(&browser,&pt::NetlistBrowser::padsHighlighted);
        nets->setCurrentRow(1);
        const QPersistentModelIndex second=nodes->model()->index(0,0);
        nodes->setCurrentIndex(second);
        QCOMPARE(second.data(Qt::UserRole).toLongLong(),1);
        QCOMPARE(second.data(Qt::ToolTipRole).toString(),QStringLiteral("源行 24：U1-2 — 唯一匹配焊盘。"));
        pads.clear();
        search->setText("A[");
        QCOMPARE(nets->currentRow(),1);
        QCOMPARE(nodes->currentIndex(),QModelIndex(second));
        QVERIFY(second.isValid() && pads.isEmpty());
        QVERIFY(status->text().contains(QStringLiteral("网络匹配 2 / 3；唯一映射 2，缺失 1")));
        search->setText("za[");
        QVERIFY(!second.isValid());
        QCOMPARE(nets->currentRow(),0);
        QCOMPARE(nodes->model()->index(0,0).data(Qt::UserRole).toLongLong(),0);
        QVERIFY(!pads.isEmpty());
        QCOMPARE(pads.last().first().value<QList<qsizetype>>(),QList<qsizetype>{0});
        search->setText(QStringLiteral("显式节点"));
        QCOMPARE(nets->currentRow(),-1);
        QCOMPARE(nodes->model()->rowCount(),0);
        QVERIFY(!details->toPlainText().contains(QStringLiteral("网络：ZA[")));
        QVERIFY(pads.last().first().value<QList<qsizetype>>().isEmpty());
        search->setText("A[");
        QCOMPARE(nets->currentRow(),0);
        browser.setBoard({});
        QCOMPARE(nodes->model()->rowCount(),0);
        QVERIFY(search->text().isEmpty());
        QVERIFY(status->text().startsWith(QStringLiteral("尚无网表")));
    }

    void nodeRolesExcludeConflictsAndAmbiguity() {
        const auto board=pt::LegacyPcbReader::parse(pcb(
            "NETDEF\nA\n(\nU1-1\nU1-1\nU1-2\nU1-2\n)\nNETDEF\nB\n(\nU1-1\n)\nNETDEF\nC\n(\nU1-1\nU1-1\n)\n"));
        QVERIFY(board.succeeded());
        pt::NetlistBrowser browser;
        browser.setBoard(board.document);
        QCOMPARE(browser.mapping().conflicting,5);
        QCOMPARE(browser.mapping().duplicates,3);
        auto* nodes=browser.findChild<QListView*>("netlistNodes");
        QVERIFY(nodes);
        auto* model=nodes->model();
        QCOMPARE(model->rowCount(),4);
        QSignalSpy activated(&browser,&pt::NetlistBrowser::padActivated);
        for (int i=0;i<4;++i) {
            const auto index=model->index(i,0);
            QCOMPARE(index.data(Qt::UserRole).toLongLong(),i<2 ? -1 : 1);
            emit nodes->activated(index);
            QCOMPARE(activated.size(),qMax(0,i-1));
        }
        const auto duplicate=pt::LegacyPcbReader::parse(pcb(
            "NETDEF\nD\n(\nU1-1\n)\nNETDEF\nD\n(\nU1-2\n)\n"));
        QVERIFY(duplicate.succeeded());
        browser.setBoard(duplicate.document);
        QCOMPARE(model->rowCount(),1);
        QCOMPARE(model->index(0,0).data(Qt::UserRole).toLongLong(),-1);
        emit nodes->activated(model->index(0,0));
        QCOMPARE(activated.size(),2);
    }

    void maximumSingleNetworkAndReaderBounds() {
        const QByteArray input="(\nLARGE\n"+QByteArray("U1-1\n").repeated(199999)+"U1-2\n)\n";
        const auto board=pt::LegacyPcbReader::parse(pcb());
        QVERIFY(board.succeeded());
        QTemporaryDir dir;
        QFile file(dir.filePath("large.net"));
        QVERIFY(file.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        QCOMPARE(file.write(input),input.size());
        file.close();
        pt::NetlistBrowser browser;
        browser.setBoard(board.document);
        QVERIFY(browser.loadFile(file.fileName()));
        auto* nodes=browser.findChild<QListView*>("netlistNodes");
        QVERIFY(nodes);
        auto* model=nodes->model();
        QCOMPARE(model->rowCount(),200000);
        const auto last=model->index(199999,0);
        QCOMPARE(last.data(Qt::UserRole).toLongLong(),1);
        QVERIFY(last.data().toString().startsWith("U1-2"));
        QVERIFY(last.data(Qt::ToolTipRole).toString().contains("200002"));
        QCOMPARE(browser.mapping().duplicates,199998);
        QCOMPARE(browser.mapping().conflicting,0);
        browser.clearExternal();
        QCOMPARE(model->rowCount(),0);
        QVERIFY(!pt::LegacyNetlistReader::parse(input.chopped(2)+"U1-3\n)\n").succeeded());
        const QByteArray one="(\nN\nU1-1\n)\n";
        QVERIFY(pt::LegacyNetlistReader::parse(one.repeated(20000)).succeeded());
        QVERIFY(!pt::LegacyNetlistReader::parse(one.repeated(20001)).succeeded());
    }

    void resourceLimitsAndEofPlacement() {
        QVERIFY(!pt::LegacyNetlistReader::parse(QByteArray(8*1024*1024+1,' ')).succeeded());
        QVERIFY(!pt::LegacyNetlistReader::parse(QByteArray(65537,'A')).succeeded());
        QVERIFY(!pt::LegacyNetlistReader::parse("(\nA\nU1-1\n)\n\x1a\x1a").succeeded());
    }
};
QTEST_MAIN(NetlistTests)
#include "NetlistTests.moc"

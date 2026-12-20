#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest/QTest>

namespace {
QByteArray fixture() {
    return "PCB FILE 4\r\n FT \r\n+001 2 3 4 5 1\n"
        "FS\n0 0 10 0 1 7\nFT\n"
        "COMP\nENDPCB\nFT\nValue\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 0\n"
        "CT\n20 30 40 50 6 1 99\nENDCOMP\n"
        "FS\r\n0 0 10 0 1 7\nENDPCB\r\n"
        "FT\n-4 -3 -2 -1 7 6 -42\r\n ENDPCB \x1a \t\r\n";
}
bool writeFile(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}
QByteArray readFile(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}
struct Run {
    bool finished = false;
    int code = -1;
    QByteArray stdoutBytes, stderrBytes;
    QJsonObject report;
};
Run run(const QStringList& arguments) {
    auto executable = qEnvironmentVariable("PT_PCB_CHECK_EXECUTABLE");
    if (executable.isEmpty()) {
#ifdef Q_OS_WIN
        const auto name = QStringLiteral("pt-pcb-check.exe");
#else
        const auto name = QStringLiteral("pt-pcb-check");
#endif
        executable = QDir(QCoreApplication::applicationDirPath()).filePath(name);
    }
    QProcess process;
    process.start(executable, arguments);
    Run result;
    if (!process.waitForStarted(5000)) { result.stderrBytes = process.errorString().toUtf8(); return result; }
    result.finished = process.waitForFinished(30000) && process.exitStatus() == QProcess::NormalExit;
    if (!result.finished) { process.kill(); process.waitForFinished(5000); }
    result.code = process.exitCode();
    result.stdoutBytes = process.readAllStandardOutput();
    result.stderrBytes = process.readAllStandardError();
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(result.stdoutBytes, &error);
    if (error.error == QJsonParseError::NoError && document.isObject()) result.report = document.object();
    return result;
}
void checkSuccess(const Run& result) {
    QVERIFY2(result.finished, result.stderrBytes.constData());
    QCOMPARE(result.code, 0); QVERIFY(result.stderrBytes.isEmpty()); QVERIFY(!result.report.isEmpty());
    QVERIFY(result.report.value("succeeded").toBool());
    QVERIFY(!result.report.value("originalSoftwareCompatibilityVerified").toBool(true));
    QVERIFY(result.report.value("notice").toString().contains(QStringLiteral("不是默认编码策略")));
}
void checkFailure(const Run& result, int code) {
    QVERIFY2(result.finished, result.stderrBytes.constData()); QCOMPARE(result.code, code);
    QVERIFY(result.stderrBytes.isEmpty()); QVERIFY(!result.report.isEmpty());
    QVERIFY(!result.report.value("succeeded").toBool(true)); QVERIFY(!result.report.value("error").toString().isEmpty());
    QVERIFY(!result.report.contains("freeTracks")); QVERIFY(!result.report.contains("recordCounts"));
    QVERIFY(!result.report.contains("layout")); QVERIFY(!result.report.contains("sha256"));
    QVERIFY(!result.report.contains("holeSummary"));
    QVERIFY(!result.report.value("originalSoftwareCompatibilityVerified").toBool(true));
}
}

class PcbCheckTests final : public QObject {
    Q_OBJECT
private slots:
    void freeTextSummary_data() {
        QTest::addColumn<QByteArray>("body"); QTest::addColumn<QString>("category");
        QTest::newRow("empty") << QByteArray() << QString("noObject");
        QTest::newRow("spaces") << QByteArray(32,' ') << QString("noObject");
        QTest::newRow("tab") << QByteArray("A\t") << QString("unchanged");
        QTest::newRow("trailing-space") << QByteArray("A \t ") << QString("shortened");
        QTest::newRow("tag") << QByteArray("ENDPCB") << QString("unchanged");
        QTest::newRow("32") << QByteArray(31,'A')+"Z" << QString("unchanged");
        QTest::newRow("33") << QByteArray(31,'A')+" Z" << QString("shortened");
        QTest::newRow("80") << QByteArray(79,' ')+"Z" << QString("shortened");
        QTest::newRow("81") << QByteArray(80,' ')+"Z" << QString("noObject");
        QTest::newRow("255") << QByteArray(255,'\x82') << QString("shortened");
        QTest::newRow("256") << QByteArray(256,'A') << QString("outsideDomain");
    }
    void freeTextSummary() {
        QFETCH(QByteArray,body); QFETCH(QString,category);
        QTemporaryDir dir; QVERIFY(dir.isValid()); const auto path=dir.filePath(QStringLiteral("文字%1.pcb"));
        const QByteArray first=" FS \r\n-0 +000 10 19 2 7\n"+body+"\r\n";
        const QByteArray last="FS\n0 0 10 1 2 7\nF\n";
        const QByteArray comp="COMP\nU1\nDIP\nFS\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 1 1 2\nCS\n1 2 10 0 1 7\nFS\nENDCOMP\n";
        const auto bytes="PCB FILE 4\n"+first+comp+last+"ENDPCB\x1a";
        QVERIFY(writeFile(path,bytes)); const auto result=run({"--track-limit","0",path}); checkSuccess(result);
        const auto summary=result.report["layout"].toObject()["freeTextSummary"].toObject();
        QCOMPARE(summary["count"].toInt(-1),2); QCOMPARE(summary["over32"].toInt(-1),int(body.size()>32));
        QCOMPARE(summary["over80"].toInt(-1),int(body.size()>80));
        QCOMPARE(summary["highByteRecords"].toInt(-1),int(body.contains('\x82')));
        const QJsonObject directions{{"1",1},{"19",1}};
        QCOMPARE(summary["directionCounts"].toObject(),directions);
        QJsonObject expected{{"noObject",0},{"shortened",0},{"unchanged",1},{"outsideDomain",0}};
        expected[category]=expected.value(category).toInt()+1;
        QCOMPARE(summary["copyModel"].toObject(),expected);
        const auto framed=QByteArray::number(first.size())+':'+first+QByteArray::number(last.size())+':'+last;
        QCOMPARE(summary["rawSha256"].toString(),QString::fromLatin1(QCryptographicHash::hash(framed,QCryptographicHash::Sha256).toHex()));
        QCOMPARE(readFile(path),bytes);
    }
    void componentSummary_data() {
        QTest::addColumn<QByteArray>("first"); QTest::addColumn<QByteArray>("second");
        QTest::addColumn<int>("members");
        const QByteArray head=" COMP \r\nU1\nDIP\r\n\x82\n+000 2 10 16 1 7\r\n0 0 10 0 1 7\n0 0 2 2 2\n";
        const QByteArray empty=head+" ENDCOMP \r\n";
        const QByteArray full=head+"\nCP\n0 0 62 120 1 30 1 13\nENDCOMP\nCS\n1 2 10 0 1 7\nCOMP\nENDCOMP\n";
        QTest::newRow("none") << QByteArray() << QByteArray() << 0;
        QTest::newRow("empty") << empty << QByteArray() << 0;
        QTest::newRow("mixed") << empty << full << 2;
        QTest::newRow("reverse") << full << empty << 2;
        QTest::newRow("duplicate") << full << full << 4;
        QTest::newRow("hidden-style") << QByteArray(empty).replace("+000","-000") << full << 2;
    }
    void componentSummary() {
        QFETCH(QByteArray,first); QFETCH(QByteArray,second); QFETCH(int,members);
        QTemporaryDir dir; QVERIFY(dir.isValid()); const auto path=dir.filePath(QStringLiteral("元件.pcb"));
        const auto bytes="PCB FILE 4\n"+first+"\t\nFT\n1 2 3 4 12 1\n"+second+"\r\nENDPCB\x1a";
        QVERIFY(writeFile(path,bytes)); const auto result=run({"--track-limit","0",path}); checkSuccess(result);
        const auto summary=result.report["layout"].toObject()["componentSummary"].toObject();
        QByteArray framed; int count=0;
        for (const auto& block:{first,second}) if (!block.isEmpty()) {
            framed+=QByteArray::number(block.size())+':'+block; ++count;
        }
        QCOMPARE(summary.value("count").toInt(-1),count);
        QCOMPARE(summary.value("memberRecords").toInt(-1),members);
        QCOMPARE(summary.value("rawSha256").toString(),QString::fromLatin1(QCryptographicHash::hash(framed,QCryptographicHash::Sha256).toHex()));
        QCOMPARE(summary.size(),3); QCOMPARE(readFile(path),bytes);
    }
    void mixedLayoutUnicodeAndReadonly() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto path = dir.filePath(QStringLiteral("板图 样例-é.PCB"));
        const auto input = fixture(); QVERIFY(writeFile(path, input));
        const auto result = run({path}); checkSuccess(result);
        const auto report = result.report;
        QCOMPARE(report.value("path").toString(), QFileInfo(path).absoluteFilePath());
        QCOMPARE(report.value("byteSize").toInteger(), input.size());
        QCOMPARE(report.value("sha256").toString(), QString::fromLatin1(QCryptographicHash::hash(input, QCryptographicHash::Sha256).toHex()));
        QCOMPARE(report.value("freeTrackCount").toInt(), 2); QCOMPARE(report.value("primitiveCount").toInt(), 5);
        QCOMPARE(report.value("syntaxRecordCount").toInt(), 8);
        QCOMPARE(report.value("recordCounts").toObject().value("CT").toInt(), 1);
        QCOMPARE(report.value("recordCounts").toObject().value("FT").toInt(), 2);
        const auto tracks = report.value("freeTracks").toArray(); QCOMPARE(tracks.size(), 2);
        const auto first = tracks[0].toObject(), second = tracks[1].toObject();
        QCOMPARE(first.value("start").toArray(), (QJsonArray{1, 2}));
        QCOMPARE(first.value("end").toArray(), (QJsonArray{3, 4}));
        QCOMPARE(first.value("width").toInt(), 5); QCOMPARE(first.value("layer").toInt(), 1);
        QVERIFY(!first.contains("extra")); QCOMPARE(second.value("extra").toInt(), -42);
        QCOMPARE(second.value("start").toArray(), (QJsonArray{-4, -3}));
        QCOMPARE(first.value("sourceLine").toInt(), 2); QCOMPARE(second.value("sourceLine").toInt(), 20);
        QCOMPARE(second.value("identity").toObject().value("kind").toString(), QStringLiteral("Loaded"));
        QCOMPARE(second.value("identity").toObject().value("value").toInt(), 20);
        QCOMPARE(second.value("sourceComponent").toInt(), -1); QCOMPARE(second.value("sourceByteOffset").toInt(), -1);
        const auto firstRecord = first.value("sourceRecord").toObject(), secondRecord = second.value("sourceRecord").toObject();
        QCOMPARE(firstRecord.value("fieldCount").toInt(), 6); QCOMPARE(secondRecord.value("fieldCount").toInt(), 7);
        QCOMPARE(firstRecord.value("tagLineEnding").toString(), QStringLiteral("\r\n"));
        QCOMPARE(firstRecord.value("valuesLineEnding").toString(), QStringLiteral("\n"));
        QCOMPARE(secondRecord.value("tagLineEnding").toString(), QStringLiteral("\n"));
        QCOMPARE(secondRecord.value("valuesLineEnding").toString(), QStringLiteral("\r\n"));
        QCOMPARE(firstRecord.value("beginOffset").toInteger(), qint64(QByteArray("PCB FILE 4\r\n").size()));
        const auto layout = report.value("layout").toObject(), newlines = layout.value("newlines").toObject();
        QCOMPARE(newlines.value("lfCount").toInt(), 16); QCOMPARE(newlines.value("crlfCount").toInt(), 5);
        QVERIFY(newlines.value("mixed").toBool()); QVERIFY(!newlines.value("textEndsWithNewline").toBool(true));
        QCOMPARE(layout.value("dosEofOffset").toInteger(), input.size() - 5);
        QCOMPARE(layout.value("textEndOffset").toInteger(), input.size() - 5);
        const auto insertion = layout.value("insertion").toObject();
        QCOMPARE(insertion.value("kind").toString(), QStringLiteral("BeforeEndPcb"));
        QCOMPARE(insertion.value("byteOffset"), layout.value("endPcbOffset"));
        QCOMPARE(insertion.value("anchorLineEnding").toString(), QString{});
        QVERIFY(!layout.value("originalSoftwareInsertionVerified").toBool(true));
        QCOMPARE(readFile(path), input);
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files), QStringList{QFileInfo(path).fileName()});
    }
    void limitsBoundDetailsWithoutLosingCounts_data() {
        QTest::addColumn<QStringList>("options"); QTest::addColumn<int>("expected");
        QTest::newRow("default") << QStringList{} << 100;
        QTest::newRow("zero") << QStringList{"--track-limit", "0"} << 0;
        QTest::newRow("one") << QStringList{"--track-limit", "1"} << 1;
        QTest::newRow("maximum") << QStringList{"--track-limit", "1000"} << 1000;
    }
    void limitsBoundDetailsWithoutLosingCounts() {
        QFETCH(QStringList, options); QFETCH(int, expected);
        QTemporaryDir dir; const auto path = dir.filePath("many.pcb");
        const QByteArray input = "PCB FILE 4\n" + QByteArray("FT\n0 0 1 1 1 1 0\n").repeated(1002) + "ENDPCB\n";
        QVERIFY(writeFile(path, input)); options.append(path);
        const auto result = run(options); checkSuccess(result);
        QCOMPARE(result.report.value("freeTrackCount").toInt(), 1002);
        QCOMPARE(result.report.value("syntaxRecordCount").toInt(), 1003);
        QCOMPARE(result.report.value("freeTracks").toArray().size(), expected);
        QCOMPARE(result.report.value("freeTracksOmitted").toInt(), 1002 - expected);
        if (expected) QCOMPARE(result.report.value("freeTracks").toArray()[0].toObject().value("extra").toInt(-1), 0);
        QVERIFY(result.stdoutBytes.size() < 1000000); QCOMPARE(readFile(path), input);
    }
    void holeSummary_data() {
        QTest::addColumn<QByteArray>("body"); QTest::addColumn<QByteArray>("expected");
        QTest::addColumn<int>("pads"); QTest::addColumn<int>("vias"); QTest::addColumn<int>("centers");
        const QByteArray a="FV\n-11 77 24 12\nFP\n10 10 50 50 1 0 1 6\nCV\n";
        const QByteArray b="COMP\nU1\nCP\nV\n0 0 10 0 1 7\n0 0 10 0 1 7\n80 -20 2 2 77\n"
            "CP\n-11 77 50 40 3 12 2 13\nFV\nCV\n9 11 60 30\nENDCOMP\n";
        const QByteArray c="FV\n1 1 40 0\nFP\n-1000000 1000000 21 81 2 21 1 1\nCV\n";
        const QByteArray sorted="-1000000 1000000 21\n-11 77 12\n-11 77 12\n9 11 30\n";
        QTest::newRow("mixed") << a+b+c << sorted << 2 << 2 << 3;
        QTest::newRow("reordered") << c+b+a << sorted << 2 << 2 << 3;
        QTest::newRow("same-center") << QByteArray("FV\n-11 77 24 16\n")+a << QByteArray("-11 77 12\n-11 77 16\n") << 0 << 2 << 1;
        QTest::newRow("zero") << QByteArray("FV\n1 1 40 0\n") << QByteArray() << 0 << 0 << 0;
        QTest::newRow("many") << a.repeated(1002) << QByteArray("-11 77 12\n").repeated(1002) << 0 << 1002 << 1;
    }
    void holeSummary() {
        QFETCH(QByteArray,body); QFETCH(QByteArray,expected);
        QFETCH(int,pads); QFETCH(int,vias); QFETCH(int,centers);
        QTemporaryDir dir; const auto path=dir.filePath(QStringLiteral("孔位.PCB"));
        const auto input="PCB FILE 4\r\n"+body+"ENDPCB\n\x1a";
        QVERIFY(writeFile(path,input));
        const auto result=run({"--track-limit","0",path}); checkSuccess(result);
        const auto summary=result.report["holeSummary"].toObject();
        QCOMPARE(summary["padRecords"].toInt(-1),pads);
        QCOMPARE(summary["viaRecords"].toInt(-1),vias);
        QCOMPARE(summary["distinctCenters"].toInt(-1),centers);
        QCOMPARE(summary["xyDrillMilSha256"].toString(),QString::fromLatin1(QCryptographicHash::hash(expected,QCryptographicHash::Sha256).toHex()));
        QCOMPARE(summary.size(),4);
        QVERIFY(result.report["notice"].toString().contains(QStringLiteral("钻孔")));
        QCOMPARE(readFile(path),input);
    }
    void helpAndArgumentErrors() {
        const auto help = run({"--help"}); QVERIFY(help.finished); QCOMPARE(help.code, 0);
        QVERIFY(help.report.value("usage").toString().contains(QStringLiteral("不读取文件")));
        QVERIFY(!help.report.contains("sha256")); QVERIFY(help.stderrBytes.isEmpty());
        for (const QStringList& arguments : QList<QStringList>{{}, {"--unknown"}, {"a.pcb", "b.pcb"},
                {"--track-limit"}, {"--track-limit", "-1", "a.pcb"}, {"--track-limit", "1001", "a.pcb"},
                {"--track-limit", "1.5", "a.pcb"}, {"--track-limit", "999999999999999999", "a.pcb"},
                {"--track-limit", "1", "--track-limit", "2", "a.pcb"}, {"--help", "absent.pcb"}})
            checkFailure(run(arguments), 2);
        QTemporaryDir dir; const auto path = dir.filePath("--file.pcb");
        QVERIFY(writeFile(path, "PCB FILE 4\nENDPCB")); checkSuccess(run({"--", path}));
        checkFailure(run({dir.filePath("absent.pcb")}), 1);
    }
    void strictFailuresNeverExportPartialGeometry_data() {
        QTest::addColumn<QByteArray>("suffix");
        QTest::newRow("unknown-tag") << QByteArray("FX\n1 2\nENDPCB\n");
        QTest::newRow("bad-eof") << QByteArray("ENDPCB\n\x1a" "BAD");
        QTest::newRow("missing-end") << QByteArray{};
        QTest::newRow("data-after-end") << QByteArray("ENDPCB\nFT\n0 0 1 1 1 1\n");
        QTest::newRow("bad-field") << QByteArray("FT\n0 0 1 1 bad 1\nENDPCB\n");
    }
    void strictFailuresNeverExportPartialGeometry() {
        QFETCH(QByteArray, suffix);
        QTemporaryDir dir; const auto path = dir.filePath("invalid.pcb");
        const QByteArray input = "PCB FILE 4\nFT\n0 0 1 1 1 1\n" + suffix;
        QVERIFY(writeFile(path, input));
        checkFailure(run({path}), 1); checkFailure(run({"--track-limit", "0", path}), 1);
        QCOMPARE(readFile(path), input);
    }
    void netdefLayoutIsReportedWithoutClaimingInsertionCompatibility() {
        QTemporaryDir dir; const auto path = dir.filePath("net.pcb");
        const QByteArray net = "NETDEF\nGND\n[\n]\n(\nU1-1\n)\n";
        QVERIFY(writeFile(path, "PCB FILE 4\n" + net + "ENDPCB\n"));
        auto result = run({path}); checkSuccess(result);
        auto layout = result.report.value("layout").toObject();
        QCOMPARE(layout.value("netdefCount").toInt(), 1);
        QCOMPARE(layout.value("insertion").toObject().value("kind").toString(), QStringLiteral("BeforeTrailingNetdefs"));
        QVERIFY(writeFile(path, "PCB FILE 4\n" + net + "FT\n0 0 1 1 1 1\nENDPCB\n"));
        result = run({path}); checkSuccess(result); layout = result.report.value("layout").toObject();
        QVERIFY(layout.value("geometryAfterNetdef").toBool());
        QVERIFY(!layout.value("insertion").toObject().value("valid").toBool(true));
        QCOMPARE(result.report.value("freeTrackCount").toInt(), 1);
    }
    void readerSizeLimitIsPreserved() {
        QTemporaryDir dir; const auto path = dir.filePath("too-large.pcb");
        QFile file(path); QVERIFY(file.open(QIODevice::WriteOnly)); QVERIFY(file.resize(64 * 1024 * 1024 + 1)); file.close();
        const auto result = run({path}); checkFailure(result, 1);
        QVERIFY(result.report.value("error").toString().contains(QStringLiteral("64 MiB")));
        QCOMPARE(QFileInfo(path).size(), qint64(64 * 1024 * 1024 + 1));
    }
};

QTEST_GUILESS_MAIN(PcbCheckTests)
#include "PcbCheckTests.moc"

#include "application/StudioBoard.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest/QTest>

namespace {
using pt::StudioDocument;
using pt::StudioSession;

// 独立字节样本：板框七词、自由走线六词，不从产品文档或编码器取值。
const QByteArray defaultFrame =
    "PCB FILE 4\r\n"
    "FT\r\n0 0 3000 0 8 11 0\r\n"
    "FT\r\n3000 0 3000 2000 8 11 0\r\n"
    "FT\r\n3000 2000 0 2000 8 11 0\r\n"
    "FT\r\n0 2000 0 0 8 11 0\r\n";
const QByteArray resizedFrame =
    "PCB FILE 4\r\n"
    "FT\r\n0 0 4000 0 8 11 0\r\n"
    "FT\r\n4000 0 4000 2500 8 11 0\r\n"
    "FT\r\n4000 2500 0 2500 8 11 0\r\n"
    "FT\r\n0 2500 0 0 8 11 0\r\n";
const QByteArray endMarker = "ENDPCB\r\n";
const QByteArray top = "FT\r\n100 200 500 200 12 1\r\n";
const QByteArray bottom = "FT\r\n600 900 600 400 20 6\r\n";
const QByteArray reversedTop = "FT\r\n500 200 100 200 12 1\r\n";
const QByteArray emptyBoard = defaultFrame + endMarker;
const QByteArray twoLayerBoard = defaultFrame + top + bottom + endMarker;

void compareBytes(const QByteArray& actual, const QByteArray& expected) {
    // 期望 SHA-256 只由独立样本计算，与产品输出各自取摘要。
    const auto sha256 = [](const QByteArray& bytes) {
        return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex();
    };
    QCOMPARE(sha256(actual), sha256(expected));
    QCOMPARE(actual, expected);
}

QList<quint64> ids(const StudioDocument& document) {
    QList<quint64> result;
    for (const auto& item : document.tracks) result.append(item.id);
    return result;
}

void checkState(const StudioSession& session, const QByteArray& bytes,
                const QList<quint64>& expectedIds, bool dirty, bool canUndo, bool canRedo) {
    const auto document = session.document();
    QCOMPARE(document.validate(), QString{});
    compareBytes(document.encode(), bytes);
    QCOMPARE(ids(document), expectedIds);
    QCOMPARE(session.dirty(), dirty);
    QCOMPARE(session.canUndo(), canUndo);
    QCOMPARE(session.canRedo(), canRedo);
}

QByteArray readBytes(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        QTest::qFail(qPrintable(file.errorString()), __FILE__, __LINE__);
        return {};
    }
    return file.readAll();
}
}

class StudioTests final : public QObject {
    Q_OBJECT
public:
    static void initMain() { qputenv("QT_QPA_PLATFORM", "offscreen"); }

private slots:
    void createResizeAndLayerHistory() {
        StudioSession session;
        QCOMPARE(session.document().width, 3000);
        QCOMPARE(session.document().height, 2000);
        checkState(session, emptyBoard, {}, false, false, false);
        const auto emptyRevision = session.revision();

        session.addTrack({100, 200}, {500, 200}, 12, 1);
        QCOMPARE(session.document().tracks.size(), qsizetype(1));
        const auto first = ids(session.document());
        QVERIFY(first.front() != 0);
        const auto topRevision = session.revision();
        QVERIFY(topRevision > emptyRevision);
        checkState(session, defaultFrame + top + endMarker, first, true, true, false);

        session.resizeBoard(4000, 2500);
        QCOMPARE(session.document().width, 4000);
        QCOMPARE(session.document().height, 2500);
        const auto resizedRevision = session.revision();
        QVERIFY(resizedRevision > topRevision);
        checkState(session, resizedFrame + top + endMarker, first, true, true, false);

        session.addTrack({600, 900}, {600, 400}, 20, 6);
        const auto both = ids(session.document());
        QCOMPARE(both.size(), qsizetype(2));
        QCOMPARE(both.front(), first.front());
        QVERIFY(both.back() != 0 && both.back() != both.front());
        const auto addedRevision = session.revision();
        QVERIFY(addedRevision > resizedRevision);
        const auto expected = resizedFrame + top + bottom + endMarker;
        checkState(session, expected, both, true, true, false);
        session.markSaved();
        checkState(session, expected, both, false, true, false);

        session.undo();
        checkState(session, resizedFrame + top + endMarker, first, true, true, true);
        const auto undoneRevision = session.revision();
        QVERIFY(undoneRevision > addedRevision);
        session.undo();
        QCOMPARE(session.document().width, 3000);
        QCOMPARE(session.document().height, 2000);
        checkState(session, defaultFrame + top + endMarker, first, true, true, true);
        session.undo();
        checkState(session, emptyBoard, {}, true, false, true);
        const auto atStart = session.revision();
        session.undo();
        QCOMPARE(session.revision(), atStart);
        checkState(session, emptyBoard, {}, true, false, true);

        session.redo();
        checkState(session, defaultFrame + top + endMarker, first, true, true, true);
        session.redo();
        checkState(session, resizedFrame + top + endMarker, first, true, true, true);
        session.redo();
        QVERIFY(session.revision() > undoneRevision);
        checkState(session, expected, both, false, true, false);
        const auto atEnd = session.revision();
        session.redo();
        QCOMPARE(session.revision(), atEnd);
    }

    void duplicateAndReversedTracksKeepDistinctHistory() {
        StudioSession session;
        session.addTrack({100, 200}, {500, 200}, 12, 1);
        session.addTrack({100, 200}, {500, 200}, 12, 1);
        session.addTrack({500, 200}, {100, 200}, 12, 1);
        const auto all = ids(session.document());
        QCOMPARE(all.size(), qsizetype(3));
        QVERIFY(all[0] && all[1] && all[2]);
        QVERIFY(all[0] != all[1] && all[1] != all[2] && all[0] != all[2]);
        const auto expected = defaultFrame + top + top + reversedTop + endMarker;
        session.markSaved();
        checkState(session, expected, all, false, true, false);

        for (int i = 0; i < 2; ++i) {
            session.undo();
            checkState(session, defaultFrame + top + top + endMarker, all.mid(0, 2), true, true, true);
            session.undo();
            checkState(session, defaultFrame + top + endMarker, all.mid(0, 1), true, true, true);
            session.redo();
            checkState(session, defaultFrame + top + top + endMarker, all.mid(0, 2), true, true, true);
            session.redo();
            checkState(session, expected, all, false, true, false);
        }

        session.undo();
        session.addTrack({500, 200}, {100, 200}, 12, 1);
        const auto branch = ids(session.document());
        QCOMPARE(branch.size(), qsizetype(3));
        QCOMPARE(branch.mid(0, 2), all.mid(0, 2));
        QVERIFY(branch.back() != 0 && !all.contains(branch.back()));
        // 同样字节与历史深度不能误命中已废弃的保存点。
        checkState(session, expected, branch, true, true, false);
    }

    void invalidEditsAndLoadPreserveHistory() {
        StudioSession session;
        const QByteArray edgeTrack = "FT\r\n6 6 2994 1994 12 1\r\n";
        session.addTrack({6, 6}, {2994, 1994}, 12, 1);
        const auto edgeIds = ids(session.document());
        QCOMPARE(edgeIds.size(), qsizetype(1));
        session.markSaved();
        session.resizeBoard(4000, 2500);
        session.undo();
        const auto expected = defaultFrame + edgeTrack + endMarker;
        checkState(session, expected, edgeIds, false, true, true);
        const auto revision = session.revision();
        const auto unchanged = [&] {
            QCOMPARE(session.revision(), revision);
            checkState(session, expected, edgeIds, false, true, true);
        };
        for (const int size : {199, 50001}) {
            session.resizeBoard(size, 2000);
            unchanged();
            session.resizeBoard(3000, size);
            unchanged();
        }
        // 缩小后中心线仍在板内，但线宽会越界。
        session.resizeBoard(2999, 2000);
        unchanged();
        session.resizeBoard(3000, 1999);
        unchanged();
        for (const QPoint endpoint : {QPoint(5, 100), QPoint(2995, 100), QPoint(100, 5),
                                     QPoint(100, 1995), QPoint(1000001, 100), QPoint(-1000001, 100)}) {
            session.addTrack({100, 100}, endpoint, 12, 1);
            unchanged();
        }
        for (const int width : {0, 201}) {
            session.addTrack({100, 100}, {300, 100}, width, 1);
            unchanged();
        }
        session.addTrack({100, 100}, {100, 100}, 12, 1);
        unchanged();
        session.addTrack({100, 100}, {300, 100}, 12, 11);
        unchanged();
        session.load(twoLayerBoard + "\r\n");
        unchanged();
        session.redo();
        checkState(session, resizedFrame + edgeTrack + endMarker, edgeIds, true, true, false);
    }

    void decodeRejectsNoncanonicalBytes_data() {
        QTest::addColumn<QByteArray>("bytes");
        const auto mutated = [](const QByteArray& from, const QByteArray& to) {
            return QByteArray(twoLayerBoard).replace(from, to);
        };
        const auto row = [](const char* name, const QByteArray& bytes) { QTest::newRow(name) << bytes; };
        row("bom", QByteArray::fromHex("efbbbf") + twoLayerBoard);
        row("lf", mutated("\r\n", "\n"));
        row("mixed-newline", mutated("PCB FILE 4\r\n", "PCB FILE 4\n"));
        row("bare-cr", mutated("PCB FILE 4\r\n", "PCB FILE 4\r"));
        row("wrong-header", mutated("PCB FILE 4", "PCB FILE 3"));
        row("no-frame", QByteArray("PCB FILE 4\r\n") + top + endMarker);
        row("broken-frame", mutated("3000 0 3000 2000", "3001 0 3000 2000"));
        row("frame-width", mutated("8 11 0", "9 11 0"));
        row("frame-extra", mutated("8 11 0", "8 11 1"));
        row("missing-frame-extra", mutated("8 11 0", "8 11"));
        row("wrong-marker", mutated("FT\r\n100 200", "CT\r\n100 200"));
        row("marker-space", mutated("FT\r\n100 200", "FT \r\n100 200"));
        row("blank-line", mutated(top, QByteArray("\r\n") + top));
        row("leading-zero", mutated("100 200", "0100 200"));
        row("plus-sign", mutated("100 200", "+100 200"));
        row("negative-zero", mutated("0 0 3000", "-0 0 3000"));
        row("fraction", mutated("100 200", "100.0 200"));
        row("double-space", mutated("100 200", "100  200"));
        row("tab", mutated("100 200", "100\t200"));
        row("nul", mutated("100 200", QByteArray("100\0 200", 8)));
        row("extra-track-zero", mutated("12 1\r\n", "12 1 0\r\n"));
        row("extra-track-value", mutated("12 1\r\n", "12 1 42\r\n"));
        row("missing-track-layer", mutated("12 1\r\n", "12\r\n"));
        row("non-signal-layer", mutated("12 1\r\n", "12 9\r\n"));
        row("zero-width", mutated("12 1\r\n", "0 1\r\n"));
        row("excess-width", mutated("12 1\r\n", "201 1\r\n"));
        row("zero-length", mutated("500 200", "100 200"));
        row("line-width-overhang", mutated("100 200", "5 200"));
        row("coordinate-out-of-range", mutated("100 200", "1000001 200"));
        row("negative-coordinate-out-of-range", mutated("100 200", "-1000001 200"));
        row("integer-overflow", mutated("100 200", "2147483648 200"));
        row("board-too-small", mutated("3000", "199"));
        row("board-too-large", mutated("2000", "50001"));
        row("missing-end", mutated(endMarker, QByteArray{}));
        row("unterminated-end", mutated(endMarker, "ENDPCB"));
        row("trailing-blank", twoLayerBoard + "\r\n");
        row("trailing-record", twoLayerBoard + top);
    }

    void decodeRejectsNoncanonicalBytes() {
        QFETCH(QByteArray, bytes);
        QVERIFY(bytes != twoLayerBoard);
        QVERIFY(!StudioDocument::decode(bytes).has_value());
    }

    void acceptsInclusiveLimitsAndRejectsTrack4097() {
        // 两个尺寸极限、两种宽度极限及恰好 4096 条均应通过。
        const QByteArray frame =
            "PCB FILE 4\r\n"
            "FT\r\n0 0 50000 0 8 11 0\r\n"
            "FT\r\n50000 0 50000 200 8 11 0\r\n"
            "FT\r\n50000 200 0 200 8 11 0\r\n"
            "FT\r\n0 200 0 0 8 11 0\r\n";
        QByteArray body = "FT\r\n100 100 49900 100 200 6\r\n";
        for (int x = 1; x <= 4095; ++x)
            body += "FT\r\n" + QByteArray::number(x) + " 1 " + QByteArray::number(x) + " 2 1 1\r\n";
        const auto expected = frame + body + endMarker;
        const QByteArray extra = "FT\r\n4096 1 4096 2 1 1\r\n";
        const auto decoded = StudioDocument::decode(expected);
        QVERIFY(decoded.has_value());
        QCOMPARE(decoded->width, 50000);
        QCOMPARE(decoded->height, 200);
        QCOMPARE(decoded->tracks.size(), qsizetype(4096));
        QCOMPARE(decoded->tracks.front().width, 200);
        QCOMPARE(decoded->tracks.back().width, 1);
        QCOMPARE(decoded->validate(), QString{});
        compareBytes(decoded->encode(), expected);
        QVERIFY(!StudioDocument::decode(frame + body + extra + endMarker).has_value());
        auto invalid = *decoded;
        invalid.tracks.append({{4096, 1}, {4096, 2}, 4097, 1, 1});
        QVERIFY(!invalid.validate().isEmpty());

        StudioSession session;
        session.load(expected);
        const auto validIds = ids(session.document());
        QCOMPARE(validIds.size(), qsizetype(4096));
        const auto revision = session.revision();
        session.addTrack({4096, 1}, {4096, 2}, 1, 1);
        QCOMPARE(session.revision(), revision);
        checkState(session, expected, validIds, false, false, false);
    }

    void savesExactBytesAndReopensClean() {
        // 仅在专用临时子目录写入合成板和哨兵，退出本测试时自动清理。
        QTemporaryDir dir(QDir::temp().filePath(QStringLiteral("pt-renew-studio-test-XXXXXX")));
        QVERIFY(dir.isValid());
        const auto path = dir.filePath(QStringLiteral("合成板.pcb"));
        StudioSession session;
        session.addTrack({100, 200}, {500, 200}, 12, 1);
        session.addTrack({600, 900}, {600, 400}, 20, 6);
        QVERIFY(session.dirty());
        auto error = session.saveAs(path);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        const auto saved = readBytes(path);
        compareBytes(saved, twoLayerBoard);
        QVERIFY(!session.dirty());
        QVERIFY(session.canUndo());
        session.undo();
        QVERIFY(session.dirty());
        session.redo();
        QVERIFY(!session.dirty());

        StudioSession reopened;
        reopened.resizeBoard(4000, 2500);
        reopened.load(saved, path);
        const auto doc = reopened.document();
        QCOMPARE(doc.width, 3000);
        QCOMPARE(doc.height, 2000);
        QCOMPARE(doc.tracks.size(), qsizetype(2));
        QCOMPARE(doc.tracks[0].start, QPoint(100, 200));
        QCOMPARE(doc.tracks[0].end, QPoint(500, 200));
        QCOMPARE(doc.tracks[0].width, 12);
        QCOMPARE(doc.tracks[0].layer, 1);
        QCOMPARE(doc.tracks[1].start, QPoint(600, 900));
        QCOMPARE(doc.tracks[1].end, QPoint(600, 400));
        QCOMPARE(doc.tracks[1].width, 20);
        QCOMPARE(doc.tracks[1].layer, 6);
        const auto loadedIds = ids(doc);
        QVERIFY(loadedIds[0] != 0 && loadedIds[1] != 0 && loadedIds[0] != loadedIds[1]);
        checkState(reopened, twoLayerBoard, loadedIds, false, false, false);
    }

    void rejectsExistingFilesAndUnsafeWindowsTargets() {
        QTemporaryDir dir(QDir::temp().filePath(QStringLiteral("pt-renew-studio-test-XXXXXX")));
        QVERIFY(dir.isValid());
        const auto sentinelPath = dir.filePath(QStringLiteral("sentinel.pcb"));
        const QByteArray sentinel = QByteArray::fromHex("6b6565702d6d6500ff0d0a");
        QFile file(sentinelPath);
        QVERIFY2(file.open(QIODevice::WriteOnly | QIODevice::NewOnly), qPrintable(file.errorString()));
        QCOMPARE(file.write(sentinel), qint64(sentinel.size()));
        file.close();

        StudioSession session;
        session.addTrack({100, 200}, {500, 200}, 12, 1);
        const auto expected = defaultFrame + top + endMarker;
        const auto trackIds = ids(session.document());
        checkState(session, expected, trackIds, true, true, false);
        const auto revision = session.revision();
        const auto entries = [&] {
            return QDir(dir.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        };
        const auto before = entries();
        QCOMPARE(before, QStringList{QStringLiteral("sentinel.pcb")});
        const auto reject = [&](const QString& path) {
            const auto error = session.saveAs(path);
            QVERIFY2(!error.isEmpty(), qPrintable(path));
            QCOMPARE(session.revision(), revision);
            checkState(session, expected, trackIds, true, true, false);
            compareBytes(readBytes(sentinelPath), sentinel);
            QCOMPARE(entries(), before);
        };
        reject(sentinelPath);
#ifdef Q_OS_WIN
        for (const auto* name : {"CON.pcb", "nul.pcb", "COM1.pcb", "lpt1.pcb", "PRN.pcb", "AUX.pcb"})
            reject(dir.filePath(QString::fromLatin1(name)));
        const auto ads = sentinelPath + QStringLiteral(":blocked.pcb");
        reject(ads);
        reject(dir.filePath(QStringLiteral("new.pcb:blocked.pcb")));
        QFile stream(ads);
        QVERIFY(!stream.open(QIODevice::ReadOnly));
#endif
    }
};

QTEST_MAIN(StudioTests)
#include "StudioTests.moc"

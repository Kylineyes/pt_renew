#include "application/StudioBoard.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest/QTest>

class StudioTests final : public QObject {
    Q_OBJECT
private slots:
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

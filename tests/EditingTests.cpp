#include "application/BoardEditSession.h"
#include "application/ComponentMovePreflight.h"
#include "application/TrackCreationPolicy.h"
#include "io/LegacyNetlistReader.h"
#include "io/LegacyPcbReader.h"
#include "io/LegacyPcbWriter.h"
#include "ui/BoardCanvas.h"
#include "ui/MainWindow.h"
#include "ui/NetlistBrowser.h"
#include <QAccessible>
#include <QAction>
#include <QApplication>
#include <QCryptographicHash>
#include <QDialog>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QEventLoop>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QScopeGuard>
#include <QSemaphore>
#include <QThreadPool>
#include <QRunnable>
#include <QFutureWatcher>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest/QTest>
#include <limits>
#include <numeric>

namespace {
QByteArray boardBytes() {
    return "PCB FILE 4\nFT\n100 100 400 500 10 1\nFT\n600 100 900 100 12 6 42\n"
        "COMP\nU1\nDIP\nValue\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2\n"
        "CT\n0 0 100 0 10 1\nCP\n100 100 60 60 1 20 1 13\n1\n"
        "CP\n400 500 60 60 1 20 1 13\n2\nENDCOMP\nENDPCB\n";
}
QByteArray endpointBoardBytes() {
    return "PCB FILE 4\r\nFT\r\n100 100 400 500 12 1 1\r\n"
        "FT\r\n100 100 400 500 12 1 1\r\nENDPCB\r\n";
}
QByteArray componentHistoryBytes() {
    return "PCB FILE 4\nFT\n100 100 200 200 12 1\nFT\n300 100 400 200 10 6\n\n"
        "COMP\nU1\nDIP\nA\n11 24 10 0 1 7\n12 25 10 0 1 7\n10 20 1 2 2\n"
        "CT\n10 20 17 24 8 7\nENDCOMP\n\n"
        "COMP\nU1\nDIP\nB\n40 51 10 17 1 7\n42 -120 12 0 2 7\n30 45 2 1 5\n"
        "CT\n35 46 54 61 12 1 42\nCP\n37 48 20 30 2 10 255 13\nP1\n"
        "CV\n44 49 30 10\nCA\n49 52 40 3 8 7\nCF\n60 66 43 50 6\n"
        "CS\n95 42 16 18 2 7\nBody\nENDCOMP\nENDPCB\n";
}
QByteArray componentRotationHistoryBytes() {
    auto bytes = componentHistoryBytes();
    bytes.replace("U1\nDIP\nB\n", "U1\nDIP\n\n");
    bytes.replace("49 52 40 3 8 7", "49 52 40 9 8 7");
    bytes.replace("CS\n95 42", "CS\n33 43 15 3 2 8\nPlain\nCS\n95 42");
    return bytes;
}
constexpr auto componentPreflightNetBytes = "(\nA\nU1-1\nU2-1\n)\n";
QByteArray componentPreflightBoardBytes(bool withTracks) {
    QByteArray bytes = "PCB FILE 4\nCOMP\nU1\nDIP\nV\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2\n"
                       "CP\n0 0 40 40 2 0 1 1\n1\nENDCOMP\n"
                       "COMP\nU2\nDIP\nV\n200 0 10 0 1 7\n200 0 10 0 1 7\n200 0 2 2 2\n"
                       "CP\n200 0 40 40 2 0 1 1\n1\nENDCOMP\n";
    if (withTracks) bytes += "FT\n500 500 600 500 10 1\nFT\n700 700 800 700 10 1\n";
    return bytes + "ENDPCB\n";
}
void rejectComponentMove(pt::BoardEditSession& session, qsizetype line, quint64 revision, QPointF delta) {
    const auto before = session.document();
    const auto currentRevision = session.revision();
    const bool dirty = session.dirty(), undo = session.canUndo(), redo = session.canRedo();
    QVERIFY(!session.moveComponent(line, revision, delta));
    QCOMPARE(session.document(), before);
    QCOMPARE(session.revision(), currentRevision);
    QCOMPARE(session.dirty(), dirty);
    QCOMPARE(session.canUndo(), undo);
    QCOMPARE(session.canRedo(), redo);
}
void compareTrack(const pt::Track& actual, const pt::Track& expected) {
    QCOMPARE(actual.start,expected.start);
    QCOMPARE(actual.end,expected.end);
    QCOMPARE(actual.width,expected.width);
    QCOMPARE(actual.layer,expected.layer);
    QCOMPARE(actual.extra,expected.extra);
    QCOMPARE(actual.source.line,expected.source.line);
    QCOMPARE(actual.source.component,expected.source.component);
    QCOMPARE(actual.source.byteOffset,expected.source.byteOffset);
    QCOMPARE(actual.identity,expected.identity);
}
QByteArray netBytes() { return "[\nU1\nDIP\nValue\n\n\n\n]\n(\nGND\nU1-1\nU1-2\n)\n"; }
bool writeInput(const QString& path, const QByteArray& bytes) {
    QFile file(path); return file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size();
}
QAction* action(pt::MainWindow& window, const char* id) { return window.findChild<QAction*>(QString::fromLatin1(id)); }
// 独占全局线程池的一条线程，用闸门固定真实读取任务与完成回调的顺序。
class ReadQueue final {
public:
    struct Gate { QSemaphore entered, release; };
    ReadQueue() : m_pool(QThreadPool::globalInstance()), m_threads(m_pool->maxThreadCount()) {
        m_pool->waitForDone();
        m_pool->setMaxThreadCount(1);
    }
    ~ReadQueue() {
        for (const auto& gate : m_gates) gate->release.release();
        m_pool->waitForDone();
        m_pool->setMaxThreadCount(m_threads);
    }
    std::shared_ptr<Gate> block() {
        auto gate = std::make_shared<Gate>(); m_gates.push_back(gate);
        m_pool->start(QRunnable::create([gate] { gate->entered.release(); gate->release.acquire(); }));
        return gate;
    }
private:
    QThreadPool* m_pool;
    int m_threads;
    QList<std::shared_ptr<Gate>> m_gates;
};
void answerDiscard(bool discard) {
    auto* timer = new QTimer(qApp); timer->setInterval(1);
    QObject::connect(timer, &QTimer::timeout, qApp, [discard,timer] {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (!box) return;
        timer->stop(); timer->deleteLater();
        auto guard=qScopeGuard([box] { if (box->isVisible()) box->reject(); });
        QCOMPARE(box->objectName(), QStringLiteral("discardChangesDialog"));
        QCOMPARE(box->buttons().size(), 2);
        for (auto* button : box->buttons()) {
            const auto role = box->buttonRole(button);
            if (role == (discard ? QMessageBox::DestructiveRole : QMessageBox::RejectRole)) { button->click(); return; }
        }
        QFAIL("没有找到放弃或取消按钮");
    });
    QTimer::singleShot(5000,timer,[timer] {
        if (timer->isActive()) { timer->stop(); timer->deleteLater(); QFAIL("等待放弃确认框超时"); }
    });
    timer->start();
}
}

class EditingTests final : public QObject {
    Q_OBJECT
private slots:
    void historyRestoresOrderPropertiesAndOriginal() {
        const auto input = pt::LegacyPcbReader::parse(boardBytes()); QVERIFY(input.succeeded());
        pt::BoardEditSession session; session.reset(input.document);
        const auto original = session.original();
        const auto third = original->tracks[2];
        QVERIFY(session.moveTrack({pt::PrimitiveKind::Track,0},session.revision(),{50,-25}));
        QCOMPARE(session.document()->tracks[0].start,QPointF(150,75));
        QVERIFY(session.deleteTrack({pt::PrimitiveKind::Track,1},session.revision()));
        QCOMPARE(session.document()->tracks.size(),2);
        QCOMPARE(session.document()->tracks[1].source.component,0);
        QVERIFY(session.dirty());
        QVERIFY(session.undo());
        QCOMPARE(session.document()->tracks[1].extra,std::optional<int>(42));
        QCOMPARE(session.document()->tracks[1].source.line,original->tracks[1].source.line);
        QCOMPARE(session.document()->tracks[2].start,third.start);
        QCOMPARE(session.document()->tracks[2].source.component,third.source.component);
        QVERIFY(session.undo()); QVERIFY(!session.dirty()); QVERIFY(!session.canUndo());
        QCOMPARE(session.document()->tracks[0].start,QPointF(100,100));
        QVERIFY(session.redo()); QVERIFY(session.redo()); QVERIFY(!session.canRedo());
        QCOMPARE(session.document()->tracks.size(),2);
        QCOMPARE(original->tracks.size(),3); QCOMPARE(original->tracks[0].start,QPointF(100,100));
        QCOMPARE(original->tracks[1].extra,std::optional<int>(42));
        QCOMPARE(session.document()->recordCounts,original->recordCounts);
        QCOMPARE(session.document()->sha256,original->sha256);
        QCOMPARE(session.document()->pads.constData(),original->pads.constData());
        QVERIFY(session.undo());
        QVERIFY(session.moveTrack({pt::PrimitiveKind::Track,1},session.revision(),{-5,15}));
        QVERIFY(!session.canRedo());
        while (session.undo()) {}
        QVERIFY(!session.dirty());
        QCOMPARE(session.document()->tracks[1].end,original->tracks[1].end);
    }

    void componentMoveIsOneHistoryEntryByPhysicalLine() {
        const auto input = pt::LegacyPcbReader::parse(componentHistoryBytes());
        QVERIFY2(input.succeeded(), qPrintable(input.error));
        constexpr qsizetype line = 18;
        QCOMPARE(input.document->components.size(), 2);
        QCOMPARE(input.document->components[1].sourceLine, line);
        QCOMPARE(input.document->components[0].designator, input.document->components[1].designator);
        const auto unchangedMember = input.document->tracks[2];
        const auto selectedMember = input.document->tracks[3];
        pt::BoardEditSession session;
        session.reset(input.document);
        const pt::PrimitiveId first{pt::PrimitiveKind::Track, 0}, second{pt::PrimitiveKind::Track, 1};
        QVERIFY(session.moveTrack(first, session.revision(), {5, -3}));
        QVERIFY(session.deleteTrack(second, session.revision()));
        auto freeTrack = input.document->tracks[0];
        freeTrack.start += QPointF(5, -3);
        freeTrack.end += QPointF(5, -3);

        const auto check = [&](QPointF offset) {
            const auto& board = *session.document();
            QCOMPARE(board.workingRevision, session.revision());
            QCOMPARE(board.components.size(), 2);
            QCOMPARE(board.components[0].origin, QPointF(10, 20));
            const auto& target = board.components[1];
            QCOMPARE(target.sourceLine, line);
            QCOMPARE(target.origin, QPointF(30, 45) + offset);
            QCOMPARE(target.placement, 5);
            QCOMPARE(target.commentLabel.position, QPointF(40, 51) + offset);
            QCOMPARE(target.designatorLabel.position, QPointF(42, -120) + offset);
            QVERIFY(target.commentLabel.visible && !target.designatorLabel.visible);
            QCOMPARE(board.tracks.size(), 3);
            compareTrack(board.tracks[0], freeTrack);
            compareTrack(board.tracks[1], unchangedMember);
            auto expected = selectedMember;
            expected.start += offset;
            expected.end += offset;
            compareTrack(board.tracks[2], expected);
            QCOMPARE(board.pads.size(), 1);
            QCOMPARE(board.pads[0].center, QPointF(37, 48) + offset);
            QCOMPARE(board.vias.size(), 1);
            QCOMPARE(board.vias[0].center, QPointF(44, 49) + offset);
            QCOMPARE(board.arcs.size(), 1);
            QCOMPARE(board.arcs[0].center, QPointF(49, 52) + offset);
            QCOMPARE(board.fills.size(), 1);
            QCOMPARE(board.fills[0].rectangle, QRectF(43, 50, 17, 16).translated(offset));
            QCOMPARE(board.texts.size(), 3);
            QCOMPARE(board.texts[0].position, QPointF(12, 25));
            QCOMPARE(board.texts[1].value, QStringLiteral("B"));
            QCOMPARE(board.texts[1].position, target.commentLabel.position);
            QCOMPARE(board.texts[2].value, QStringLiteral("Body"));
            QCOMPARE(board.texts[2].position, QPointF(95, 42) + offset);
        };
        const auto revision = session.revision();
        const QPointF a(-12, 9), b(7, -4), branch(3, 8);
        QVERIFY(session.moveComponent(line, revision, a));
        QCOMPARE(session.revision(), revision + 1);
        check(a);
        session.markSaved();
        QVERIFY(!session.dirty());
        QVERIFY(session.moveComponent(line, session.revision(), b));
        QCOMPARE(session.revision(), revision + 2);
        check(a + b);
        QVERIFY(session.dirty() && session.undo());
        QCOMPARE(session.revision(), revision + 3);
        check(a);
        QVERIFY(!session.dirty() && session.canRedo());
        QVERIFY(session.redo());
        QCOMPARE(session.revision(), revision + 4);
        check(a + b);
        session.markSaved();
        QVERIFY(session.undo() && session.dirty());
        QVERIFY(session.moveComponent(line, session.revision(), branch));
        check(a + branch);
        QVERIFY(session.dirty() && !session.canRedo());
        QVERIFY(session.undo());
        check(a);
        QVERIFY(session.undo());
        check({});
        QCOMPARE(session.original()->components[1].origin, QPointF(30, 45));
        const auto stale = session.revision();
        session.reset(input.document);
        QVERIFY(!session.dirty() && !session.canUndo() && !session.canRedo());
        QCOMPARE(session.document()->tracks.size(), 4);
        QCOMPARE(session.document()->components[1].origin, QPointF(30, 45));
        rejectComponentMove(session, line, stale, {1, 0});
    }

    void componentMoveFailuresPreserveRedoAndSavePoint() {
        const auto input = pt::LegacyPcbReader::parse(componentHistoryBytes());
        QVERIFY2(input.succeeded(), qPrintable(input.error));
        const auto line = input.document->components[1].sourceLine;
        pt::BoardEditSession session;
        session.reset(input.document);
        const auto stale = session.revision();
        QVERIFY(session.moveComponent(line, stale, {-4, 3}));
        session.markSaved();
        QVERIFY(session.undo());
        QVERIFY(session.dirty() && !session.canUndo() && session.canRedo());
        const auto revision = session.revision();
        rejectComponentMove(session, line, stale, {1, 0});
        rejectComponentMove(session, 1, revision, {1, 0}); // 元件下标不是物理行号。
        rejectComponentMove(session, line + 1, revision, {1, 0});
        rejectComponentMove(session, line, revision, {});
        rejectComponentMove(session, line, revision, {1, -0.5});
        rejectComponentMove(session, line, revision, {999906, 0}); // 仅末成员文字越界。
        rejectComponentMove(session, line, revision, {0, -999881}); // 仅隐藏位号锚点越界。
        QVERIFY(session.redo());
        QVERIFY(!session.dirty() && !session.canRedo());
        QCOMPARE(session.document()->components[1].origin, QPointF(26, 48));
    }

    void componentMoveRejectsUnsupportedBoardAndUnreadableResult() {
        const auto bytes = componentHistoryBytes();
        const auto input = pt::LegacyPcbReader::parse(bytes);
        QVERIFY2(input.succeeded(), qPrintable(input.error));
        const auto line = input.document->components[1].sourceLine;
        pt::BoardEditSession session;
        session.reset(input.document);
        QVERIFY(session.addTrack({500, 100}, {600, 100}, 12, 1, session.revision()));
        QCOMPARE(session.document()->tracks.constLast().identity.kind, pt::TrackIdentity::Kind::Created);
        rejectComponentMove(session, line, session.revision(), {1, 0});

        auto networkBytes = bytes;
        networkBytes.insert(bytes.lastIndexOf("ENDPCB"), "NETDEF\nGND\n(\nU1-1\n)\n");
        const auto network = pt::LegacyPcbReader::parse(networkBytes);
        QVERIFY2(network.succeeded(), qPrintable(network.error));
        QVERIFY(network.document->embeddedNetlist);
        session.reset(network.document);
        rejectComponentMove(session, line, session.revision(), {1, 0});

        auto longLineBytes = bytes;
        const QByteArray fields = "95 42 16 18 2 7";
        longLineBytes.replace(fields, fields.leftJustified(65536, ' '));
        const auto longLine = pt::LegacyPcbReader::parse(longLineBytes);
        QVERIFY2(longLine.succeeded(), qPrintable(longLine.error));
        session.reset(longLine.document);
        // 坐标仍合法，但多一位数字会使冻结布局超过读取单行上限。
        rejectComponentMove(session, line, session.revision(), {5, 0});
    }

    void componentRotationMixesHistoryWithTranslationAndTrackDeletion() {
        const auto input = pt::LegacyPcbReader::parse(componentRotationHistoryBytes());
        QVERIFY2(input.succeeded(), qPrintable(input.error));
        const auto line = input.document->components.at(1).sourceLine;
        pt::BoardEditSession session;
        session.reset(input.document);
        QVERIFY(session.deleteTrack({pt::PrimitiveKind::Track, 1}, session.revision()));
        const auto revision = session.revision();
        QString error;
        QVERIFY2(session.rotateComponent(line, revision, {6, -8}, 1, &error), qPrintable(error));
        QCOMPARE(session.revision(), revision + 1);
        const auto rotated = session.document();
        const auto& target = rotated->components.at(1);
        QCOMPARE(target.sourceLine, line);
        QCOMPARE(target.origin, QPointF(36, 37));
        QCOMPARE(target.placement, 5);
        QVERIFY(target.comment.isEmpty() && target.commentLabel.visible && !target.designatorLabel.visible);
        QCOMPARE(target.commentLabel.position, QPointF(30, 47));
        QCOMPARE(target.designatorLabel.position, QPointF(201, 49));
        QCOMPARE(rotated->components.at(0).origin, QPointF(10, 20));
        QCOMPARE(rotated->tracks.size(), 3);
        compareTrack(rotated->tracks.at(0), input.document->tracks.at(0));
        compareTrack(rotated->tracks.at(1), input.document->tracks.at(2));
        auto expectedTrack = input.document->tracks.at(3);
        expectedTrack.start = {35, 42};
        expectedTrack.end = {20, 61};
        compareTrack(rotated->tracks.at(2), expectedTrack);
        QCOMPARE(rotated->pads.at(0).center, QPointF(33, 44));
        QCOMPARE(QSize(rotated->pads.at(0).width, rotated->pads.at(0).height), QSize(30, 20));
        QCOMPARE(rotated->vias.at(0).center, QPointF(32, 51));
        QCOMPARE(rotated->arcs.at(0).center, QPointF(29, 56));
        QCOMPARE(rotated->arcs.at(0).quadrants, 3);
        QCOMPARE(rotated->fills.at(0).rectangle, QRectF(15, 50, 16, 17));
        QCOMPARE(rotated->fills.at(0).layer, 6);
        QCOMPARE(rotated->texts.size(), 3);
        QCOMPARE(rotated->texts.at(1).position, QPointF(38, 40));
        QCOMPARE(rotated->texts.at(1).direction, 0);
        QVERIFY(!rotated->texts.at(1).mirrored);
        QCOMPARE(rotated->texts.at(2).position, QPointF(39, 102));
        QCOMPARE(rotated->texts.at(2).direction, 1);
        QVERIFY(rotated->texts.at(2).mirrored);

        session.markSaved();
        QVERIFY(session.moveComponent(line, session.revision(), {-4, 3}));
        QCOMPARE(session.document()->texts.constLast().position, QPointF(35, 105));
        QVERIFY(session.dirty() && session.undo());
        QVERIFY(!session.dirty() && session.canRedo());
        QCOMPARE(session.document()->texts.constLast().position, QPointF(39, 102));
        QVERIFY(session.undo() && session.dirty());
        QCOMPARE(session.document()->components.at(1).origin, QPointF(30, 45));
        QCOMPARE(session.document()->pads.at(0).width, 20);
        QCOMPARE(session.document()->arcs.at(0).quadrants, 9);
        QCOMPARE(session.document()->texts.constLast().direction, 2);
        compareTrack(session.document()->tracks.at(2), input.document->tracks.at(3));
        QVERIFY(session.undo() && !session.canUndo());
        QCOMPARE(session.document()->tracks.size(), 4);
        compareTrack(session.document()->tracks.at(1), input.document->tracks.at(1));
        QVERIFY(session.redo() && session.redo());
        QVERIFY(!session.dirty() && session.canRedo());
        compareTrack(session.document()->tracks.at(2), expectedTrack);
        QVERIFY(session.redo() && !session.canRedo());
        const auto prepared = pt::LegacyPcbWriter::prepareComponentEdits(session, session.revision());
        QVERIFY2(prepared.succeeded(), qPrintable(prepared.error));
        QVERIFY(session.dirty());
        session.markSaved();
        QVERIFY(session.undo() && session.canRedo());
        QVERIFY(session.rotateComponent(line, session.revision(), {}, 2));
        QVERIFY(session.dirty() && !session.canRedo());
        QCOMPARE(session.document()->components.at(1).origin, QPointF(36, 37));
        QCOMPARE(session.document()->pads.at(0).width, 30);
        QCOMPARE(session.document()->arcs.at(0).quadrants, 12);
        QCOMPARE(session.document()->texts.constLast().position, QPointF(33, -28));
        QCOMPARE(session.document()->texts.constLast().direction, 3);
    }

    void componentRotationRejectsGrowthWithoutLosingSavedBranch() {
        // 掩码 5 转 90° 成为 10，仅方向字段增宽就会超过单行上限。
        const auto arc = QByteArray("0 0 40 5 8 7").leftJustified(65536, ' ');
        const auto bytes = "PCB FILE 4\nCOMP\nJ\nP\n\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2\nCA\n"
            + arc + "\nENDCOMP\nENDPCB\n";
        const auto source = pt::LegacyPcbReader::parse(bytes);
        QVERIFY2(source.succeeded(), qPrintable(source.error));
        pt::BoardEditSession session;
        session.reset(source.document);
        QVERIFY(session.rotateComponent(2, session.revision(), {}, 2));
        const auto saved = pt::LegacyPcbWriter::prepareComponentEdits(session, session.revision());
        QVERIFY(saved.succeeded());
        session.markSaved();
        QVERIFY(session.undo());
        const auto before = session.document();
        const auto revision = session.revision();
        QString error;
        QVERIFY(!session.rotateComponent(2, revision, {}, 1, &error));
        QVERIFY(error.contains(QStringLiteral("单行")));
        QVERIFY(!session.rotateComponent(2, revision, {0.25, 0}, 2));
        QCOMPARE(session.document(), before);
        QCOMPARE(session.revision(), revision);
        QCOMPARE(pt::LegacyPcbWriter::prepareComponentEdits(session, revision).bytes, bytes);
        QVERIFY(session.dirty() && !session.canUndo() && session.canRedo());
        QVERIFY(session.redo() && !session.dirty());
        QCOMPARE(pt::LegacyPcbWriter::prepareComponentEdits(session, session.revision()).bytes, saved.bytes);
    }

    void componentRotationFailuresDoNotChangeHistory() {
        auto bytes = componentRotationHistoryBytes();
        const auto input = pt::LegacyPcbReader::parse(bytes);
        QVERIFY2(input.succeeded(), qPrintable(input.error));
        const auto line = input.document->components.at(1).sourceLine;
        pt::BoardEditSession session;
        session.reset(input.document);
        const auto reject = [&](quint64 revision, QPointF delta, int turns) {
            const auto before = session.document();
            const auto current = session.revision();
            const bool dirty = session.dirty(), undo = session.canUndo(), redo = session.canRedo();
            QVERIFY(!session.rotateComponent(line, revision, delta, turns));
            QCOMPARE(session.document(), before);
            QCOMPARE(session.revision(), current);
            QCOMPARE(session.dirty(), dirty);
            QCOMPARE(session.canUndo(), undo);
            QCOMPARE(session.canRedo(), redo);
        };
        const auto stale = session.revision();
        QVERIFY(session.rotateComponent(line, stale, {}, 3));
        session.markSaved();
        QVERIFY(session.undo() && session.dirty() && session.canRedo());
        reject(stale, {}, 1);
        for (const int turns : {-1, 0, 4}) reject(session.revision(), {1, 0}, turns);
        reject(session.revision(), {0, 999891}, 1); // 仅末成员文字的纵坐标越界。
        QVERIFY(session.redo() && !session.dirty());
        QCOMPARE(session.document()->texts.constLast().position, QPointF(27, -20));

        session.reset(input.document);
        QVERIFY(session.addTrack({500, 100}, {600, 100}, 12, 1, session.revision()));
        QCOMPARE(session.document()->tracks.constLast().identity.kind, pt::TrackIdentity::Kind::Created);
        reject(session.revision(), {}, 1);
        QVERIFY(session.deleteTrack({pt::PrimitiveKind::Track, session.document()->tracks.size() - 1}, session.revision()));
        QVERIFY(session.rotateComponent(line, session.revision(), {}, 1));

        bytes.insert(bytes.lastIndexOf("ENDPCB"), "NETDEF\nGND\n(\nU1-1\n)\n");
        const auto network = pt::LegacyPcbReader::parse(bytes);
        QVERIFY2(network.succeeded(), qPrintable(network.error));
        QVERIFY(network.document->embeddedNetlist);
        session.reset(network.document);
        reject(session.revision(), {}, 1);
    }

    void componentMovePreflightCommitsOneHistoryEntry_data() {
        QTest::addColumn<bool>("withTrackEdits");
        QTest::newRow("pads-only") << false;
        QTest::newRow("moved-and-deleted-tracks") << true;
    }

    void componentMovePreflightCommitsOneHistoryEntry() {
        QFETCH(bool, withTrackEdits);
        const auto input = pt::LegacyPcbReader::parse(componentPreflightBoardBytes(withTrackEdits));
        const auto nets = pt::LegacyNetlistReader::parse(componentPreflightNetBytes);
        QVERIFY2(input.succeeded(), qPrintable(input.error));
        QVERIFY2(nets.succeeded(), qPrintable(nets.error));
        const auto network = nets.netlist;
        pt::BoardEditSession session;
        session.reset(input.document);
        const auto line = session.original()->components.at(1).sourceLine;
        const auto check = [&] {
            return pt::ComponentMovePreflight::check(session.original(), session.document(), network, line, QPoint(0, 100));
        };
        if (withTrackEdits) {
            QVERIFY(session.moveTrack({pt::PrimitiveKind::Track, 0}, session.revision(), {10, -10}));
            const auto moved = session.document();
            auto p = check();
            QVERIFY2(p.ready(), qPrintable(p.error()));
            QCOMPARE(session.document(), moved);
            QVERIFY(session.deleteTrack({pt::PrimitiveKind::Track, 1}, session.revision()));
        }
        session.markSaved();
        const auto before = session.document();
        const auto revision = session.revision();
        const auto ordinary = pt::LegacyPcbWriter::prepare(*session.original(), *before);
        QVERIFY2(ordinary.succeeded(), qPrintable(ordinary.error));
        auto p = check();
        QVERIFY2(p.ready(), qPrintable(p.error()));
        QCOMPARE(session.document(), before);
        QCOMPARE(session.revision(), revision);
        QVERIFY(!session.dirty() && session.canUndo() == withTrackEdits && !session.canRedo());

        QString error;
        QVERIFY2(p.apply(session, network, &error), qPrintable(error));
        const auto applied = session.document();
        QCOMPARE(session.revision(), revision + 1);
        QCOMPARE(applied->components.at(1).origin, QPointF(200, 100));
        QCOMPARE(applied->pads.at(1).center, QPointF(200, 100));
        QCOMPARE(applied->pads.at(0).center, before->pads.at(0).center);
        QCOMPARE(before->pads.at(1).center, QPointF(200, 0));
        QCOMPARE(applied->tracks.size(), withTrackEdits ? 1 : 0);
        if (withTrackEdits) compareTrack(applied->tracks.constFirst(), before->tracks.constFirst());

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto target = dir.filePath(QStringLiteral("moved.pcb"));
        const auto saved = pt::LegacyPcbWriter::saveAs(target, *session.original(), *applied, session.trackEdits());
        QVERIFY(!saved.succeeded() && !saved.error.isEmpty() && !QFile::exists(target));
        error.clear();
        QVERIFY(!p.apply(session, network, &error));
        QVERIFY(!error.isEmpty());
        QCOMPARE(session.document(), applied);
        QCOMPARE(session.revision(), revision + 1);
        QVERIFY(session.dirty() && session.canUndo() && !session.canRedo());

        QVERIFY(session.undo());
        QCOMPARE(session.document()->pads.at(1).center, QPointF(200, 0));
        QCOMPARE(session.document()->tracks.size(), before->tracks.size());
        if (withTrackEdits) compareTrack(session.document()->tracks.constFirst(), before->tracks.constFirst());
        QVERIFY(!session.dirty() && session.canUndo() == withTrackEdits && session.canRedo());
        QVERIFY(session.redo());
        QCOMPARE(session.document()->pads.at(1).center, QPointF(200, 100));
        QVERIFY(session.dirty() && !session.canRedo());
    }

    void componentMovePreflightRejectsStaleInputsWithoutChangingHistory() {
        const auto input = pt::LegacyPcbReader::parse(componentPreflightBoardBytes(true));
        const auto nets = pt::LegacyNetlistReader::parse(componentPreflightNetBytes);
        const auto reloaded = pt::LegacyNetlistReader::parse(componentPreflightNetBytes);
        QVERIFY2(input.succeeded(), qPrintable(input.error));
        QVERIFY2(nets.succeeded(), qPrintable(nets.error));
        QVERIFY2(reloaded.succeeded(), qPrintable(reloaded.error));
        const auto network = nets.netlist;
        QVERIFY(network != reloaded.netlist);
        QCOMPARE(network->sourceBytes, reloaded.netlist->sourceBytes);
        pt::BoardEditSession session, other;
        session.reset(input.document);
        other.reset(input.document);
        const auto line = session.original()->components.at(1).sourceLine;
        const auto check = [&](QPoint delta) {
            return pt::ComponentMovePreflight::check(session.original(), session.document(), network, line, delta);
        };
        const auto reject = [](auto& plan, pt::BoardEditSession& target, const auto& activeNetwork) {
            const auto before = target.document();
            const auto revision = target.revision();
            const bool dirty = target.dirty(), undo = target.canUndo(), redo = target.canRedo();
            QString error;
            QVERIFY(!plan.apply(target, activeNetwork, &error));
            QVERIFY(!error.isEmpty());
            QCOMPARE(target.document(), before);
            QCOMPARE(target.revision(), revision);
            QCOMPARE(target.dirty(), dirty);
            QCOMPARE(target.canUndo(), undo);
            QCOMPARE(target.canRedo(), redo);
        };
        const pt::PrimitiveId track{pt::PrimitiveKind::Track, 0};
        QVERIFY(session.moveTrack(track, session.revision(), {10, 0}));
        auto stale = check({0, 100});
        QVERIFY2(stale.ready(), qPrintable(stale.error()));
        session.markSaved();
        QVERIFY(session.undo());
        QVERIFY(session.dirty() && !session.canUndo() && session.canRedo());
        reject(stale, session, network);
        const auto before = session.document();
        // 即使同网，移动后的焊盘边界相接也必须拒绝。
        auto touching = check({-160, 0});
        QVERIFY(!touching.ready() && !touching.error().isEmpty());
        auto forReload = check({0, 100});
        QVERIFY2(forReload.ready(), qPrintable(forReload.error()));
        QCOMPARE(session.document(), before);
        QCOMPARE(session.revision(), before->workingRevision);
        QVERIFY(session.dirty() && !session.canUndo() && session.canRedo());
        reject(forReload, session, reloaded.netlist);

        QVERIFY(other.moveTrack(track, other.revision(), {20, 0}));
        QVERIFY(other.moveTrack(track, other.revision(), {20, 0}));
        QCOMPARE(other.original(), session.original());
        QCOMPARE(other.revision(), session.revision());
        QVERIFY(other.document()->tracks.at(0).start != before->tracks.at(0).start);
        auto forSession = check({0, 100});
        QVERIFY2(forSession.ready(), qPrintable(forSession.error()));
        reject(forSession, other, network);
        QVERIFY(session.redo());
        QVERIFY(!session.dirty() && !session.canRedo());
        QCOMPARE(session.document()->tracks.at(0).start, QPointF(510, 500));
    }

    void componentMovePreflightRejectsAlteredSourcesAndOversizeResult() {
        const auto input = pt::LegacyPcbReader::parse(componentPreflightBoardBytes(false));
        const auto nodes = pt::LegacyNetlistReader::parse(componentPreflightNetBytes);
        const auto other = pt::LegacyNetlistReader::parse("(\nB\nU1-1\nU2-1\n)\n");
        QVERIFY(input.succeeded() && nodes.succeeded() && other.succeeded());
        auto network = std::make_shared<pt::Netlist>(*nodes.netlist);
        pt::BoardEditSession session;
        session.reset(input.document);
        const auto before = session.document();
        const auto check = [&] {
            return pt::ComponentMovePreflight::check(session.original(), session.document(), network, 2, {0, 100});
        };
        const auto plan = check();
        QVERIFY2(plan.ready(), qPrintable(plan.error()));
        QString error;
        network->nets[0].nodes[0].sourceLine++;
        QVERIFY(!check().ready());
        QVERIFY(!plan.apply(session, network, &error) && !error.isEmpty());
        *network = *other.netlist;
        QVERIFY(check().ready());
        QVERIFY(!plan.apply(session, network, &error));
        QCOMPARE(session.document(), before);
        QVERIFY(!session.dirty() && !session.canUndo());
        auto forged = std::make_shared<pt::BoardDocument>(*input.document);
        forged->components[0].commentLabel.position.setX(1e-13);
        session.reset(forged);
        QVERIFY(!check().ready());
        auto bytes = componentPreflightBoardBytes(false);
        const QByteArray values = "0 0 40 40 2 0 1 1";
        const auto offset = bytes.indexOf("CP\n") + 3;
        bytes.replace(offset, values.size(), values.leftJustified(65536, ' '));
        const auto longInput = pt::LegacyPcbReader::parse(bytes);
        QVERIFY(longInput.succeeded());
        session.reset(longInput.document);
        const auto tooLong = check();
        QVERIFY(tooLong.impact().error.isEmpty() && !tooLong.ready());
        QVERIFY(tooLong.error().contains(QStringLiteral("单行")));
        QVERIFY(!tooLong.apply(session, network, &error));
        QVERIFY(!session.dirty() && !session.canUndo());
    }

    void componentRotationPreflightCommitsOneHistoryEntry_data() {
        QTest::addColumn<int>("turns");
        QTest::addColumn<QPoint>("delta");
        QTest::addColumn<QPointF>("center");
        QTest::addColumn<QSize>("size");
        QTest::newRow("90") << 1 << QPoint() << QPointF(190, 30) << QSize(20, 40);
        QTest::newRow("180-with-translation") << 2 << QPoint(13, 42) << QPointF(183, 32) << QSize(40, 20);
        QTest::newRow("270-with-translation") << 3 << QPoint(-7, 50) << QPointF(203, 20) << QSize(20, 40);
    }

    void componentRotationPreflightCommitsOneHistoryEntry() {
        QFETCH(int, turns);
        QFETCH(QPoint, delta);
        QFETCH(QPointF, center);
        QFETCH(QSize, size);
        auto bytes = componentPreflightBoardBytes(true);
        bytes.replace("200 0 40 40 2 0 1 1", "230 10 40 20 2 0 1 1");
        const auto input = pt::LegacyPcbReader::parse(bytes);
        const auto nets = pt::LegacyNetlistReader::parse(componentPreflightNetBytes);
        QVERIFY2(input.succeeded(), qPrintable(input.error));
        QVERIFY2(nets.succeeded(), qPrintable(nets.error));
        pt::BoardEditSession session;
        session.reset(input.document);
        QVERIFY(session.moveTrack({pt::PrimitiveKind::Track, 0}, session.revision(), {10, -10}));
        session.markSaved();
        const auto before = session.document();
        const auto line = before->components.at(1).sourceLine;
        const auto revision = session.revision();
        const auto check = [&] {
            return pt::ComponentMovePreflight::check(session.original(), session.document(), nets.netlist, line, delta, turns);
        };
        const auto plan = check();
        QVERIFY2(plan.ready(), qPrintable(plan.error()));
        QCOMPARE(session.document(), before);
        QCOMPARE(session.revision(), revision);
        QVERIFY(!session.dirty());

        QString error;
        QVERIFY2(plan.apply(session, nets.netlist, &error), qPrintable(error));
        QCOMPARE(session.revision(), revision + 1);
        const auto compareRotated = [&] {
            const auto board = session.document();
            QCOMPARE(board->components.at(1).sourceLine, line);
            QCOMPARE(board->components.at(1).origin, before->components.at(1).origin + delta);
            const auto& pad = board->pads.at(1);
            QCOMPARE(pad.center, center);
            QCOMPARE(QSize(pad.width, pad.height), size);
            QCOMPARE(board->pads.at(0).center, before->pads.at(0).center);
            compareTrack(board->tracks.at(0), before->tracks.at(0));
        };
        compareRotated();
        const auto repeated = check();
        QVERIFY(!repeated.ready() && !repeated.error().isEmpty());
        QVERIFY(session.dirty() && session.undo());
        const auto& restored = session.document()->pads.at(1);
        QCOMPARE(restored.center, QPointF(230, 10));
        QCOMPARE(QSize(restored.width, restored.height), QSize(40, 20));
        QVERIFY(!session.dirty() && session.canUndo() && session.canRedo());
        QVERIFY(session.redo() && session.dirty() && !session.canRedo());
        compareRotated();
    }

    void componentRotationPreflightRejectsWithoutLosingSavedRedo() {
        const auto input = pt::LegacyPcbReader::parse(componentPreflightBoardBytes(false));
        const auto nets = pt::LegacyNetlistReader::parse(componentPreflightNetBytes);
        const auto incomplete = pt::LegacyNetlistReader::parse("(\nA\nU1-1\n)\n");
        QVERIFY(input.succeeded() && nets.succeeded() && incomplete.succeeded());
        auto network = std::make_shared<pt::Netlist>(*nets.netlist);
        pt::BoardEditSession session;
        session.reset(input.document);
        const auto line = session.original()->components.at(1).sourceLine;
        const auto check = [&](int turns, const auto& activeNetwork) {
            return pt::ComponentMovePreflight::check(session.original(), session.document(), activeNetwork, line, {0, 100}, turns);
        };
        const auto stale = check(1, network);
        QVERIFY2(stale.ready(), qPrintable(stale.error()));
        QString error;
        QVERIFY2(stale.apply(session, network, &error), qPrintable(error));
        session.markSaved();
        QVERIFY(session.undo());
        const auto before = session.document();
        const auto revision = session.revision();
        const auto reject = [&](const auto& plan, const auto& activeNetwork) {
            QString reason;
            QVERIFY(!plan.apply(session, activeNetwork, &reason) && !reason.isEmpty());
            QCOMPARE(session.document(), before);
            QCOMPARE(session.revision(), revision);
            QVERIFY(session.dirty() && !session.canUndo() && session.canRedo());
        };
        for (const int turns : {-1, 4}) {
            const auto invalid = check(turns, network);
            QVERIFY(!invalid.ready());
            reject(invalid, network);
        }
        const auto wrongNetwork = check(1, incomplete.netlist);
        QVERIFY(!wrongNetwork.ready());
        reject(stale, network);
        const auto fresh = check(1, network);
        QVERIFY2(fresh.ready(), qPrintable(fresh.error()));
        reject(fresh, incomplete.netlist);
        // 保留网表身份和摘要，仅改节点来源，验证应用时重新预检。
        ++network->nets[0].nodes[0].sourceLine;
        reject(fresh, network);
        --network->nets[0].nodes[0].sourceLine;
        QVERIFY(session.redo() && !session.dirty() && !session.canRedo());
        QCOMPARE(session.document()->pads.at(1).center, QPointF(200, 100));
    }

    void componentRotationPreflightChecksFrozenPatchAfterTrackDeletion() {
        const QByteArray track = "FT\n-50 0 50 0 10 1\n";
        auto bytes = componentPreflightBoardBytes(false);
        bytes.replace("PCB FILE 4\n", "PCB FILE 4\n" + track);
        const QByteArray pad = "0 9 40 20 2 0 1 1";
        bytes.replace("0 0 40 40 2 0 1 1\n1\nENDCOMP\nCOMP", pad.leftJustified(65536, ' ') + "\n1\nENDCOMP\nCOMP");
        const auto input = pt::LegacyPcbReader::parse(bytes);
        const auto net = pt::LegacyNetlistReader::parse(componentPreflightNetBytes);
        QVERIFY(input.succeeded() && net.succeeded());
        pt::BoardEditSession session;
        session.reset(input.document);
        const auto plan = [&](int turns) {
            return pt::ComponentMovePreflight::check(session.original(), session.document(), net.netlist, 4, {}, turns);
        };
        QVERIFY(plan(3).error().startsWith(QStringLiteral("原位：")));
        QVERIFY(session.deleteTrack({pt::PrimitiveKind::Track, 0}, session.revision()));
        session.markSaved();
        const auto before = session.document();
        // 原地 90° 使 X 从 0 变成 -9，多一字节；270° 则变成 9，仍恰好满行。
        const auto tooLong = plan(1);
        QVERIFY(tooLong.impact().error.isEmpty() && tooLong.error().contains(QStringLiteral("单行")));
        QVERIFY(!tooLong.apply(session, net.netlist));
        QCOMPARE(session.document(), before);
        QVERIFY(!session.dirty());
        const auto valid = plan(3);
        QVERIFY2(valid.ready(), qPrintable(valid.error()));
        QVERIFY(valid.apply(session, net.netlist));
        auto expected = bytes;
        expected.replace(track, "");
        expected.replace("0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2", "0 0 10 3 1 7\n0 0 10 3 1 7\n0 0 2 2 2");
        expected.replace(pad, "9 0 20 40 2 0 1 1");
        const auto output = pt::LegacyPcbWriter::prepareComponentEdits(session, session.revision());
        QVERIFY2(output.succeeded(), qPrintable(output.error));
        QCOMPARE(output.bytes, expected);
        QVERIFY(!pt::LegacyPcbWriter::prepare(*session.original(), *session.document()).succeeded());
        QVERIFY(session.undo() && !session.dirty() && session.canRedo());
    }

    void checkedThroughHoleComponentCopy() {
        auto bytes=componentPreflightBoardBytes(false);
        bytes.replace("200 0 40 40 2 0 1 1\n1", "230 10 080 050 2 030 1 13\n1\nCP\n360 0 060 060 1 028 1 13\n2");
        QTemporaryDir dir;
        QFile file(dir.filePath("original.pcb"));
        QVERIFY(file.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        QCOMPARE(file.write(bytes),bytes.size()); file.close();
        const auto input=pt::LegacyPcbReader::readFile(file.fileName());
        const auto net=pt::LegacyNetlistReader::parse("(\nA\nU1-1\nU2-1\n)\n(\nB\nU2-2\n)\n").netlist;
        QVERIFY(input.succeeded() && net);
        using Check=pt::ComponentMovePreflight;
        pt::BoardEditSession session;
        session.reset(input.document);
        const auto line=input.document->components[1].sourceLine;
        QVERIFY(Check::editingRestriction(session,net).isEmpty());
        QVERIFY(!Check::check(session,net,line,{-230,-10},0).ready());
        QVERIFY(!session.dirty());
        const auto plan=Check::check(session,net,line,{10,100},1);
        QVERIFY2(plan.ready(),qPrintable(plan.error()));
        QVERIFY(plan.apply(session,net));
        const auto dest=dir.filePath("new.pcb");
        const auto result=Check::saveCheckedCopy(dest,session,session.revision(),net);
        QVERIFY2(result.succeeded(),qPrintable(result.error));
        auto expected=bytes;
        expected.replace("200 0 10 0 1 7","210 100 10 1 1 7");
        expected.replace("200 0 2 2 2","210 100 2 2 2");
        expected.replace("230 10 080 050","200 130 50 80");
        expected.replace("360 0 060 060","210 260 060 060");
        QCOMPARE(result.bytes,expected);
        QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(),bytes);
        QVERIFY(session.undo()); QCOMPARE(session.document()->pads[2].center,QPointF(360,0));
        QVERIFY(session.redo()); QCOMPARE(session.document()->pads[1].drill,30);
        const auto reopened=pt::LegacyPcbReader::readFile(dest);
        QVERIFY(reopened.succeeded()); session.reset(reopened.document);
        const auto inverse=Check::check(session,net,line,{-10,-100},3);
        QVERIFY2(inverse.ready(),qPrintable(inverse.error()));
        QVERIFY(inverse.apply(session,net));
        QCOMPARE(session.document()->pads[2].center,QPointF(360,0));
        QCOMPARE(session.document()->pads[1].width,80);
        const auto originalPad=QByteArray("060 060 1 028 1 13");
        for (const auto bad : {"060 060 1 051 1 13","060 060 1 000 1 13","060 060 1 028 2 13",
                               "060 050 1 028 1 13","060 060 3 028 1 13","060 060 2 028 1 1"}) {
            const auto read=pt::LegacyPcbReader::parse(QByteArray(bytes).replace(originalPad,bad));
            QVERIFY(read.succeeded()); session.reset(read.document);
            QVERIFY(!Check::editingRestriction(session,net).isEmpty());
            QVERIFY(!Check::check(session,net,line,{10,100},1).ready());
        }
    }
    void checkedComponentWithNetDeclarations() {
        const auto input=pt::LegacyPcbReader::parse(componentPreflightBoardBytes(false));
        const QByteArray a="[\nU1\nDIP\nV\n\n\n\n]\n", b="[\nU2\nDIP\nV\n]\n";
        const auto net=pt::LegacyNetlistReader::parse(b+a+componentPreflightNetBytes).netlist;
        QVERIFY(input.succeeded() && net);
        const auto line=input.document->components.last().sourceLine;
        using Check=pt::ComponentMovePreflight;
        pt::BoardEditSession s;
        s.reset(input.document);
        const auto plan=Check::check(s,net,line,{30,90},1);
        QVERIFY2(plan.ready(),qPrintable(plan.error()));
        const QList<QByteArray> invalid={a,a+a,b+b,QByteArray(b).replace("U2","U3")+a,
            QByteArray(b).replace("DIP","dip")+a,QByteArray(b).replace("V","X")+a,
            QByteArray(a).replace("V\n\n","V\nmetadata\n")+b};
        for (const auto& declarations : invalid) {
            const auto other=pt::LegacyNetlistReader::parse(declarations+componentPreflightNetBytes).netlist;
            QVERIFY(other);
            QVERIFY(!Check::editingRestriction(s,other).isEmpty());
            QVERIFY(!Check::check(s,other,line,{30,90},1).ready());
            QVERIFY(!plan.apply(s,other));
            QVERIFY(!s.dirty());
        }
        auto forged=std::make_shared<pt::Netlist>(*net);
        forged->components.first().sourceLine++;
        QVERIFY(!Check::check(s,forged,line,{30,90},1).ready());
        QVERIFY(plan.apply(s,net));
        QTemporaryDir dir;
        const auto path=dir.filePath("declared.pcb");
        QVERIFY(!Check::saveCheckedCopy(path,s,s.revision(),forged).succeeded());
        QVERIFY(!QFile::exists(path));
        const auto reloaded=pt::LegacyNetlistReader::parse(net->sourceBytes).netlist;
        const auto result=Check::saveCheckedCopy(path,s,s.revision(),reloaded);
        QVERIFY2(result.succeeded(),qPrintable(result.error));
        QVERIFY(!result.bytes.contains("NETDEF"));
        QVERIFY(s.undo()); QVERIFY(s.redo());
        QCOMPARE(s.document()->components.last().origin,QPointF(230,90));
    }
    void checkedComponentWithOutline() {
        const QByteArray outline="FT\n-100 -100 400 -100 8 11 0\nFT\n400 300 -100 300 8 11\n"
            "FT\n400 -100 400 300 8 11\nFT\n-100 300 -100 -100 8 11\n";
        const auto net=pt::LegacyNetlistReader::parse(componentPreflightNetBytes).netlist;
        using Check=pt::ComponentMovePreflight;
        pt::BoardEditSession session;
        const auto load=[&](const QByteArray& border) {
            const auto doc=pt::LegacyPcbReader::parse(componentPreflightBoardBytes(false).replace("ENDPCB",border+"ENDPCB"));
            QVERIFY(doc.succeeded()); session.reset(doc.document);
        };
        load(outline);
        const auto line=session.document()->components[1].sourceLine;
        QVERIFY(Check::editingRestriction(session,net).isEmpty());
        QVERIFY(!Check::check(session,net,line,{171,0}).ready());
        QVERIFY(!Check::check(session,net,line,{230,0}).ready());
        const auto exact=Check::check(session,net,line,{170,0});
        QVERIFY2(exact.ready(),qPrintable(exact.error()));
        QVERIFY(exact.apply(session,net));
        QTemporaryDir dir;
        const auto output=Check::saveCheckedCopy(dir.filePath("border.pcb"),session,session.revision(),net);
        QVERIFY2(output.succeeded(),qPrintable(output.error));
        QVERIFY(output.bytes.endsWith(outline+"ENDPCB\n"));
        const auto concave=QByteArray(outline).replace("400 300 -100 300 8 11\n",
            "400 300 230 300 8 11\nFT\n230 300 230 100 8 11\nFT\n230 100 160 100 8 11\nFT\n160 100 160 300 8 11\nFT\n160 300 -100 300 8 11\n");
        load(concave);
        QVERIFY(Check::editingRestriction(session,net).isEmpty());
        QVERIFY(!Check::check(session,net,line,{0,180}).ready());
        QVERIFY(Check::check(session,net,line,{0,70}).ready());
        const QList<QByteArray> bad={outline.mid(outline.indexOf("FT",2)),outline+outline,
            QByteArray(outline).replace("11 0","11 1"),QByteArray(outline).replace("400 -100 400 300","400 -100 400 301"),
            outline+"FT\n-80 280 360 290 10 1\n",QByteArray(outline).replace("-100 -100","-100 50")};
        for (const auto& frame : bad) {
            load(frame);
            QVERIFY2(!Check::editingRestriction(session,net).isEmpty(),frame.constData());
            QVERIFY(!Check::check(session,net,line,{0,100}).ready());
        }
    }
    void silkTextHistoryAndExactFields() {
        const QByteArray original="PCB FILE 4\r\nFS\n0100  200 080 16 8 8\r\nFT\nFT\n0 0 40 40 12 1\n"
            "FS\r\n100 200 80 0 8 7\r\nFT\r\nFS\n0 0 50 0 8 1\nNO\nFS\n10 10 80 0 5 7\n\x82\nENDPCB\r\n\x1a";
        const auto parsed=pt::LegacyPcbReader::parse(original);
        QVERIFY2(parsed.succeeded(),qPrintable(parsed.error));
        const pt::PrimitiveId a{pt::PrimitiveKind::Text,0},b{pt::PrimitiveKind::Text,1};
        pt::BoardEditSession session; session.reset(parsed.document);
        const auto rev=session.revision();
        QVERIFY(session.silkEditable(a,rev));
        QVERIFY(!session.silkEditable({pt::PrimitiveKind::Text,2},rev));
        QVERIFY(!session.silkEditable({pt::PrimitiveKind::Text,3},rev));
        auto text=session.document()->texts[0];
        text.value="ENDPCB"; text.position.setY(-350); text.direction=2;
        QVERIFY(!session.changeSilkText(b,rev,text));
        QString error;
        QVERIFY2(session.changeSilkText(a,rev,text,&error),qPrintable(error));
        QVERIFY(!session.changeSilkText(a,rev,text));
        QVERIFY(!session.deleteTrack({pt::PrimitiveKind::Track,0},session.revision()));
        QVERIFY(!pt::LegacyPcbWriter::prepare(*session.original(),*session.document()).succeeded());
        auto second=session.document()->texts[1]; second.value="LINE 2";
        QVERIFY(session.changeSilkText(b,session.revision(),second));
        QTemporaryDir dir;
        const auto path=dir.filePath("text.pcb");
        QVERIFY(!pt::LegacyPcbWriter::saveSilkCopy(path,session,rev).succeeded());
        auto saved=pt::LegacyPcbWriter::saveSilkCopy(path,session,session.revision());
        QVERIFY2(saved.succeeded(),qPrintable(saved.error));
        auto expected=original;
        expected.replace("0100  200 080 16 8 8\r\nFT","0100  -350 080 18 8 8\r\nENDPCB");
        expected.replace("7\r\nFT\r\nFS","7\r\nLINE 2\r\nFS");
        QCOMPARE(saved.bytes,expected);
        QVERIFY(!pt::LegacyPcbWriter::saveSilkCopy(path,session,session.revision()).succeeded());
        session.markSaved();
        QVERIFY(session.undo());
        const auto revision=session.revision();
        for (const auto& body : QStringList{"", "  ", "x\ny", "汉字", QString(33,'X')}) {
            second.value=body;
            QVERIFY(!session.changeSilkText(b,revision,second));
            QVERIFY(session.canRedo() && session.revision()==revision);
        }
        second.value="AB"; second.layer=1;
        QVERIFY(!session.changeSilkText(b,revision,second));
        second.layer=7; second.position.setX(0.0001);
        QVERIFY(!session.changeSilkText(b,revision,second));
        QVERIFY(session.redo() && !session.dirty());
        QVERIFY(session.undo() && session.undo() && !session.hasSilkEdits());
        QVERIFY(session.deleteTrack({pt::PrimitiveKind::Track,0},session.revision()));
        QVERIFY(!session.canRedo() && !session.silkEditable(a,session.revision()));
    }
    void silkArcAndTextMixedOrder() {
        const QByteArray input="PCB FILE 4\r\nFA\n100  0300 100 15 8 7\r\nFS\n0 0 50 0 2 7\nFA\n"
            "FA\r\n100 300 100 15 8 7\nFA\n200 200 300 1 10 1\nENDPCB\r\n\x1a";
        const auto parsed=pt::LegacyPcbReader::parse(input);
        QVERIFY2(parsed.succeeded(),qPrintable(parsed.error));
        pt::BoardEditSession session;
        session.reset(parsed.document);
        const auto first=pt::PrimitiveId{pt::PrimitiveKind::Arc,0},second=pt::PrimitiveId{pt::PrimitiveKind::Arc,1};
        auto arc=session.document()->arcs[0];
        auto text=session.document()->texts[0];
        QVERIFY(!session.silkEditable({pt::PrimitiveKind::Arc,2},session.revision()));
        QVERIFY(!session.changeSilkText(first,session.revision(),text));
        arc.center.setX(-210);
        QVERIFY(!session.changeSilkArc(second,session.revision(),arc));
        QVERIFY(session.changeSilkArc(first,session.revision(),arc));
        text.value="FA TEST";
        QVERIFY(session.changeSilkText({pt::PrimitiveKind::Text,0},session.revision(),text));
        arc=session.document()->arcs[1];
        arc.quadrants=5; arc.radius=240; arc.width=22;
        QVERIFY(session.changeSilkArc(second,session.revision(),arc));
        QVERIFY(session.undo());
        const auto rev=session.revision();
        auto bad=arc; bad.quadrants=0;
        QVERIFY(!session.changeSilkArc(second,rev,bad));
        bad=arc; bad.width=480;
        QVERIFY(!session.changeSilkArc(second,rev,bad));
        bad=arc; bad.layer=8;
        QVERIFY(!session.changeSilkArc(second,rev,bad));
        QVERIFY(session.redo());
        QTemporaryDir dir;
        const auto result=pt::LegacyPcbWriter::saveSilkCopy(dir.filePath("arcs.pcb"),session,session.revision());
        QVERIFY2(result.succeeded(),qPrintable(result.error));
        auto expected=input;
        expected.replace("100  0300","-210  0300");
        expected.replace("7\nFA\nFA\r", "7\nFA TEST\nFA\r");
        expected.replace("100 300 100 15 8", "100 300 240 5 22");
        QCOMPARE(result.bytes,expected);
    }
    void isolatedFreePadCopy() {
        const QByteArray input="PCB FILE 4\r\nFP\n0100  200 080 80 1 030 1 13\r\nA\nFP\n300 200 60 50 2 0 1 6\nB\n"
            "FT\n100 400 500 400 12 1\nFS\n0 0 50 0 4 7\nFP\nENDPCB\n\x1a";
        const auto parsed=pt::LegacyPcbReader::parse(input);
        QVERIFY2(parsed.succeeded(),qPrintable(parsed.error));
        const pt::PrimitiveId a{pt::PrimitiveKind::Pad,0},b{pt::PrimitiveKind::Pad,1};
        pt::BoardEditSession session; session.reset(parsed.document);
        const auto rev=session.revision();
        QVERIFY(session.padEditable(a,rev));
        QVERIFY(!session.changeFreePad(a,rev,{100,190},38,38));
        QVERIFY(!session.changeFreePad(a,rev,{100,190},50,51));
        QVERIFY(!session.changeFreePad(a,rev,{221,200},80,80));
        QVERIFY(!session.changeFreePad(a,rev,{100,345},80,80));
        QVERIFY(!session.changeFreePad(a,rev,{100,200},80,80));
        QVERIFY(session.changeFreePad(a,rev,{100,334},100,100));
        QVERIFY(!session.changeFreePad(b,rev,{900,400},50,60));
        QVERIFY(session.changeFreePad(b,session.revision(),{900,400},50,60));
        const pt::PrimitiveId label{pt::PrimitiveKind::Text,0};
        QVERIFY(session.silkEditable(label,session.revision()));
        auto text=session.document()->texts.first(); text.value="AFTER PAD";
        QVERIFY(session.changeSilkText(label,session.revision(),text));
        QVERIFY(session.undo() && !session.hasRecordEdits());
        QCOMPARE(session.document()->texts.first().source.byteOffset,parsed.document->texts.first().source.byteOffset);
        QVERIFY(!session.deleteTrack({pt::PrimitiveKind::Track,0},session.revision()));
        QVERIFY(!pt::LegacyPcbWriter::prepare(*session.original(),*session.document()).succeeded());
        QTemporaryDir dir;
        const auto path=dir.filePath("new.pcb");
        QVERIFY(!pt::LegacyPcbWriter::savePadCopy(path,session,rev).succeeded());
        const auto result=pt::LegacyPcbWriter::savePadCopy(path,session,session.revision());
        QVERIFY2(result.succeeded(),qPrintable(result.error));
        auto expected=input;
        expected.replace("0100  200 080 80","0100  334 100 100");
        expected.replace("300 200 60 50","900 400 50 60");
        QCOMPARE(result.bytes,expected);
        QVERIFY(!pt::LegacyPcbWriter::savePadCopy(path,session,session.revision()).succeeded());
        session.markSaved(); QVERIFY(session.undo());
        QVERIFY(!session.changeFreePad(b,session.revision(),{100,334},50,60));
        QVERIFY(session.redo() && !session.dirty());
        QVERIFY(session.undo() && session.undo() && !session.hasPadEdits());
        const QList<QByteArray> invalid={QByteArray(input).replace("030 1 13","030 2 13"),
            QByteArray(input).replace("300 200 60 50","120 200 60 50"),QByteArray(input).replace("12 1\n","12 1 1\n"),
            QByteArray(input).replace("080 80 1","080 80 4"),QByteArray(input).replace("ENDPCB","FV\n750 300 80 30\nENDPCB"),
            QByteArray(input).replace("ENDPCB","FT\n100 200 300 300 8 11\nENDPCB")};
        for (const auto& bytes : invalid) {
            const auto read=pt::LegacyPcbReader::parse(bytes);
            QVERIFY(read.succeeded()); session.reset(read.document);
            QVERIFY(!session.changeFreePad(a,session.revision(),{200,600},90,90));
            QVERIFY(!session.dirty());
        }
    }
    void publishOnlyCheckedComponentHistory() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        auto bytes = componentPreflightBoardBytes(false);
        bytes.replace("200 0 40 40 2", "230 10 40 20 2");
        const auto original = dir.filePath("original.pcb");
        QFile file(original);
        QVERIFY(file.open(QFile::NewOnly | QFile::WriteOnly));
        QCOMPARE(file.write(bytes),bytes.size());
        file.close();
        const auto input = pt::LegacyPcbReader::readFile(original);
        const auto net = pt::LegacyNetlistReader::parse(componentPreflightNetBytes).netlist;
        QVERIFY(input.succeeded() && net);
        const auto line = input.document->components.at(1).sourceLine;
        pt::BoardEditSession s;
        s.reset(input.document);
        const auto path = dir.filePath("shift.pcb");
        const auto save = [&](const QString& dest,quint64 rev, const std::shared_ptr<const pt::Netlist>& n) {
            return pt::ComponentMovePreflight::saveCheckedCopy(dest,s,rev,n);
        };
        QVERIFY(s.moveComponent(line,s.revision(),{10,100}));
        QVERIFY(!save(path,s.revision(),net).succeeded());
        QVERIFY(!QFile::exists(path));
        QVERIFY(s.undo());
        const auto rev = s.revision();
        auto plan = pt::ComponentMovePreflight::check(s,net,line,{10,100},1);
        QVERIFY2(plan.ready(),qPrintable(plan.error()));
        QVERIFY(plan.apply(s,net));
        QVERIFY(!save(path,rev,net).succeeded());
        QVERIFY(!save(original,s.revision(),net).succeeded());
        QVERIFY(!save(path,s.revision(),{}).succeeded());
        auto other = pt::LegacyNetlistReader::parse("(\nX\nU1-1\nU2-1\n)\n").netlist;
        QVERIFY(!save(path,s.revision(),other).succeeded());
        QVERIFY(!QFile::exists(path));
        QVERIFY(s.componentNetworkMatches(net.get()));
        QVERIFY(!s.componentNetworkMatches(other.get()));
        QVERIFY(!s.componentNetworkMatches(nullptr));
        const auto result = save(path,s.revision(),net);
        QVERIFY2(result.succeeded(),qPrintable(result.error));
        QVERIFY(!save(path,s.revision(),net).succeeded());
        QVERIFY(s.dirty());
        QVERIFY(file.open(QFile::ReadOnly));
        QCOMPARE(file.readAll(),bytes);
        const auto reopened = pt::LegacyPcbReader::readFile(path);
        QVERIFY(reopened.succeeded());
        QCOMPARE(reopened.document->components.last().origin,QPointF(210,100));
        QCOMPARE(reopened.document->pads.last().center,QPointF(200,130));
        QCOMPARE(reopened.document->pads.last().width,20);
        QCOMPARE(reopened.document->pads.last().height,40);
        QCOMPARE(reopened.document->components.last().commentLabel.direction,1);
        QVERIFY(s.undo());
        QCOMPARE(s.document()->components.last().origin,QPointF(200,0));
        QVERIFY(s.redo());
        s.reset(reopened.document);
        QVERIFY(pt::ComponentMovePreflight::check(s,net,line,{-10,-100},3).ready());
    }

    void componentPreflightSequenceKeepsPoseAndSavePoint() {
        auto bytes = componentPreflightBoardBytes(true);
        bytes.replace("200 0 40 40 2 0 1 1", "230 10 40 20 2 0 1 1");
        const auto input = pt::LegacyPcbReader::parse(bytes);
        const auto nets = pt::LegacyNetlistReader::parse(componentPreflightNetBytes);
        QVERIFY(input.succeeded() && nets.succeeded());
        pt::BoardEditSession session;
        session.reset(input.document);
        const auto u1 = input.document->components.at(0).sourceLine;
        const auto u2 = input.document->components.at(1).sourceLine;
        QVERIFY(session.moveTrack({pt::PrimitiveKind::Track, 0}, session.revision(), {10, -10}));
        QVERIFY(session.deleteTrack({pt::PrimitiveKind::Track, 1}, session.revision()));
        const auto comparePose = [&](QPointF origin, QPointF center, QSize size) {
            const auto& pad = session.document()->pads.at(1);
            QCOMPARE(session.document()->components.at(1).origin, origin);
            QCOMPARE(pad.center, center);
            QCOMPARE(QSize(pad.width, pad.height), size);
        };

        QString error;
        const auto first = pt::ComponentMovePreflight::check(session, nets.netlist, u2, {10, 100}, 1);
        QVERIFY2(first.ready(), qPrintable(first.error()));
        QVERIFY2(first.apply(session, nets.netlist, &error), qPrintable(error));
        comparePose({210, 100}, {200, 130}, {20, 40});
        session.markSaved();

        const auto second = pt::ComponentMovePreflight::check(session, nets.netlist, u2, {13, 42}, 1);
        QVERIFY2(second.ready(), qPrintable(second.error()));
        QVERIFY2(second.apply(session, nets.netlist, &error), qPrintable(error));
        comparePose({223, 142}, {193, 132}, {40, 20});
        QVERIFY(session.dirty() && session.undo());
        QVERIFY(!session.dirty() && session.canRedo());
        comparePose({210, 100}, {200, 130}, {20, 40});
        QVERIFY(session.redo() && session.dirty() && !session.canRedo());
        comparePose({223, 142}, {193, 132}, {40, 20});

        // 重做后继续预检另一元件，再从同一前缀建立分支，丢弃原保存点。
        const auto third = pt::ComponentMovePreflight::check(session, nets.netlist, u1, {0, 80});
        QVERIFY2(third.ready(), qPrintable(third.error()));
        QVERIFY2(third.apply(session, nets.netlist, &error), qPrintable(error));
        QCOMPARE(session.document()->pads.at(0).center, QPointF(0, 80));
        session.markSaved();
        QVERIFY(session.undo() && session.dirty() && session.canRedo());
        const auto branch = pt::ComponentMovePreflight::check(session, nets.netlist, u1, {-60, 0});
        QVERIFY2(branch.ready(), qPrintable(branch.error()));
        QVERIFY2(branch.apply(session, nets.netlist, &error), qPrintable(error));
        QVERIFY(session.dirty() && !session.canRedo());
        QCOMPARE(session.document()->pads.at(0).center, QPointF(-60, 0));
        comparePose({223, 142}, {193, 132}, {40, 20});
        QCOMPARE(session.document()->tracks.size(), 1);
        QCOMPARE(session.document()->tracks.at(0).start, QPointF(510, 490));
    }

    void componentPreflightSequenceRejectsNetworkAndHistoryChanges() {
        const auto input = pt::LegacyPcbReader::parse(componentPreflightBoardBytes(true));
        const auto nets = pt::LegacyNetlistReader::parse(componentPreflightNetBytes);
        const auto reloaded = pt::LegacyNetlistReader::parse(componentPreflightNetBytes);
        const auto renamed = pt::LegacyNetlistReader::parse("(\nB\nU1-1\nU2-1\n)\n");
        QVERIFY(input.succeeded() && nets.succeeded() && reloaded.succeeded() && renamed.succeeded());
        auto network = std::make_shared<pt::Netlist>(*nets.netlist);
        pt::BoardEditSession session;
        session.reset(input.document);
        const auto line = input.document->components.at(1).sourceLine;
        const auto check = [&](const std::shared_ptr<const pt::Netlist>& activeNetwork) {
            return pt::ComponentMovePreflight::check(session, activeNetwork, line, {0, 100});
        };
        QString error;
        const auto first = check(network);
        QVERIFY2(first.ready(), qPrintable(first.error()));
        QVERIFY2(first.apply(session, network, &error), qPrintable(error));
        session.markSaved();
        const auto before = session.document();
        const auto second = check(network);
        QVERIFY2(second.ready(), qPrintable(second.error()));
        QVERIFY(!check(reloaded.netlist).ready());
        QVERIFY(!second.apply(session, reloaded.netlist, &error) && !error.isEmpty());
        // 保持对象不变，换成另一份有效网表，单独验证摘要绑定。
        *network = *renamed.netlist;
        QVERIFY(!check(network).ready());
        *network = *nets.netlist;
        QCOMPARE(session.document(), before);
        QVERIFY(!session.dirty() && !session.canRedo());

        enum class Interruption { TrackMove, DirectMove, DirectRotation };
        for (const auto kind : {Interruption::TrackMove, Interruption::DirectMove, Interruption::DirectRotation}) {
            switch (kind) {
            case Interruption::TrackMove:
                QVERIFY(session.moveTrack({pt::PrimitiveKind::Track, 0}, session.revision(), {10, 0}));
                break;
            case Interruption::DirectMove:
                QVERIFY(session.moveComponent(line, session.revision(), {20, 0}));
                break;
            case Interruption::DirectRotation:
                QVERIFY(session.rotateComponent(line, session.revision(), {20, 0}, 1));
                break;
            }
            QVERIFY(!check(network).ready());
            QVERIFY(session.undo() && !session.dirty() && session.canRedo());
            const auto restored = check(network);
            QVERIFY2(restored.ready(), qPrintable(restored.error()));
        }
        const auto resumed = check(network);
        QVERIFY2(resumed.ready(), qPrintable(resumed.error()));
        QVERIFY2(resumed.apply(session, network, &error), qPrintable(error));
        QCOMPARE(session.document()->pads.at(1).center, QPointF(200, 200));
        QVERIFY(session.dirty() && !session.canRedo());
    }

    void sequentialPreviewMatchesSessionOnEveryTurnTriple() {
        auto bytes = componentPreflightBoardBytes(false);
        bytes.replace("200 0 40 40 2 0 1 1", "230 10 40 20 2 0 1 1");
        const auto input = pt::LegacyPcbReader::parse(bytes);
        const auto net = pt::LegacyNetlistReader::parse(componentPreflightNetBytes);
        QVERIFY(input.succeeded() && net.succeeded());
        const auto line = input.document->components.at(1).sourceLine;
        const QPoint shifts[] = {{15, 5}, {-5, 10}, {-10, -15}};
        const QPointF offsets[] = {{30, 10}, {-10, 30}, {-30, -10}, {10, -30}};
        using Preflight = pt::ComponentMovePreflight;
        for (int sequence = 0; sequence < 64; ++sequence) {
            pt::BoardEditSession session;
            session.reset(input.document);
            auto preview = std::make_shared<const Preflight::Preview>(session.original(), session.document(), net.netlist, line);
            QPointF origin(200, 0);
            int angle = 0;
            for (int i = 0; i < 3; ++i) {
                const int k = (sequence >> (2 * i)) & 3;
                origin += shifts[i];
                angle = (angle + k) % 4;
                const auto report = preview->compare(shifts[i], k);
                QVERIFY2(report.next, qPrintable(report.restriction));
                const auto plan = Preflight::check(session, net.netlist, line, shifts[i], k);
                QVERIFY2(plan.ready(), qPrintable(plan.error()));
                QVERIFY(plan.apply(session, net.netlist));
                preview = report.next;
                QCOMPARE(preview->steps(), quint64(i + 1));
                QCOMPARE(preview->netQuarterTurns(1), angle);
                for (const auto& board : {preview->document(), session.document()}) {
                    QCOMPARE(board->components.at(1).origin, origin);
                    QCOMPARE(board->components.at(1).designatorLabel.direction, angle);
                    QCOMPARE(board->pads.at(1).center, origin + offsets[angle]);
                    QCOMPARE(board->pads.at(1).width, angle % 2 ? 20 : 40);
                }
            }
        }
    }

    void previewInterleavesThreeInstancesWithoutLosingTheirPoses() {
        auto bytes = componentPreflightBoardBytes(false);
        bytes.replace("ENDPCB", "COMP\nU3\nDIP\nV\n400 0 10 0 1 7\n400 0 10 0 1 7\n400 0 2 2 2\n"
                                "CP\n400 0 40 40 2 0 1 1\n1\nENDCOMP\nENDPCB");
        bytes.replace("PCB FILE 4\n", "PCB FILE 4\nFT\n500 500 600 500 10 1\n");
        const auto pcb = pt::LegacyPcbReader::parse(bytes);
        const auto net = pt::LegacyNetlistReader::parse("(\nA\nU1-1\nU2-1\nU3-1\n)\n");
        QVERIFY(pcb.succeeded() && net.succeeded());
        pt::BoardEditSession session;
        session.reset(pcb.document);
        QVERIFY(session.deleteTrack({pt::PrimitiveKind::Track, 0}, session.revision()));
        const auto working = session.document();
        using Preview = pt::ComponentMovePreflight::Preview;
        const auto initial = std::make_shared<const Preview>(session.original(), working, net.netlist, 4);
        int checks = 0;
        for (int first = 0; first < 3; ++first) for (int direction : {-1, 1}) {
            for (int sequence = 0; sequence < 64; ++sequence) {
                auto state = initial;
                int angles[3] = {};
                QPoint shifts[3];
                for (int i = 0; i < 4; ++i) {
                    const int row = (first + 3 + direction * (i % 3)) % 3;
                    const auto selected = state->selectComponent(4 + 11 * row);
                    QVERIFY(selected && selected->document() == state->document());
                    QCOMPARE(selected->steps(), quint64(i));
                    const int turn = i == 3 ? (4 - angles[row]) % 4 : (sequence >> (2 * i)) & 3;
                    const QPoint delta = i == 3 ? -shifts[row] : QPoint(i + 1, 10 * (row + 1));
                    const auto report = selected->compare(delta, turn);
                    QVERIFY2(report.next, qPrintable(report.restriction));
                    state = report.next;
                    shifts[row] += delta;
                    angles[row] = (angles[row] + turn) % 4;
                    for (int j = 0; j < 3; ++j) {
                        const auto& c = state->document()->components.at(j);
                        QCOMPARE(c.origin, QPointF(200 * j, 0) + shifts[j]);
                        QCOMPARE(c.designatorLabel.direction, angles[j]);
                        QCOMPARE(state->netQuarterTurns(j), angles[j]);
                        QCOMPARE(state->document()->pads.at(j).center, c.origin);
                    }
                    ++checks;
                }
                for (int step = 0; step < 8; ++step) {
                    state = step < 4 ? state->undo() : state->redo();
                    QVERIFY(state);
                    const int count = step < 4 ? 3 - step : step - 3;
                    const int index = step < 4 ? count : count - 1;
                    QCOMPARE(state->steps(), quint64(count));
                    QCOMPARE(state->redoSteps(), quint64(4 - count));
                    QCOMPARE(state->componentLine(), 4 + 11 * ((first + 3 + direction * index) % 3));
                    QVERIFY(state->document()->tracks.isEmpty());
                    const auto changes = state->changes();
                    int changed = 0;
                    for (int j = 0; j < 3; ++j) {
                        const int order = (3 + direction * (j - first)) % 3;
                        const bool moved = order < count && !(order == 0 && count == 4);
                        const int angle = moved ? (sequence >> (2 * order)) & 3 : 0;
                        const auto shift = moved ? QPoint(order + 1, 10 * (j + 1)) : QPoint();
                        const auto& c = state->document()->components.at(j);
                        QCOMPARE(c.origin, QPointF(200 * j, 0) + shift);
                        QCOMPARE(c.designatorLabel.direction, angle);
                        QCOMPARE(state->netQuarterTurns(j), angle);
                        QCOMPARE(state->document()->pads.at(j).center, c.origin);
                        if (!moved) continue;
                        QVERIFY(changed < changes.size());
                        const auto& entry = changes.at(changed++);
                        QCOMPARE(entry.sourceLine, 4 + 11 * j);
                        QCOMPARE(entry.designator, QStringLiteral("U%1").arg(j + 1));
                        QCOMPARE(entry.before, QPoint(200 * j, 0));
                        QCOMPARE(entry.after, entry.before + shift);
                        QCOMPARE(entry.quarterTurns, angle);
                    }
                    QCOMPARE(changes.size(), changed);
                    ++checks;
                }
            }
        }
        QCOMPARE(checks, 4608);
        QCOMPARE(session.document(), working);
        QVERIFY(session.undo() && !session.dirty());
    }

    void previewSummarizesNetChangesByFrozenLine() {
        auto bytes = componentPreflightBoardBytes(false);
        bytes.replace("PCB FILE 4\n", "PCB FILE 4\nFT\n500 500 600 500 10 1\n");
        const auto pcb = pt::LegacyPcbReader::parse(bytes);
        const auto net = pt::LegacyNetlistReader::parse(componentPreflightNetBytes);
        QVERIFY(pcb.succeeded() && net.succeeded());
        pt::BoardEditSession session;
        session.reset(pcb.document);
        QVERIFY(session.deleteTrack({pt::PrimitiveKind::Track, 0}, session.revision()));
        const auto working = session.document();
        const auto revision = session.revision();
        constexpr qsizetype u1 = 4, u2 = 15;
        using Preview = pt::ComponentMovePreflight::Preview;
        const Preview initial(session.original(), working, net.netlist, u2);
        QVERIFY(initial.changes().isEmpty());
        const auto expect = [](const auto& change, qsizetype line, QPoint before, QPoint after, int turns) {
            QCOMPARE(change.sourceLine, line);
            QCOMPARE(change.before, before);
            QCOMPARE(change.after, after);
            QCOMPARE(change.quarterTurns, turns);
        };

        // 先转后件：对称焊盘的外形和原点不变，净转角仍须入表。
        const auto turn = initial.compare({}, 1);
        QVERIFY2(turn.next, qPrintable(turn.restriction));
        QCOMPARE(turn.next->changes().size(), 1);
        expect(turn.next->changes().at(0), u2, {200, 0}, {200, 0}, 1);
        const auto selected = turn.next->selectComponent(u1);
        QVERIFY(selected);
        const auto move = selected->compare({7, 11}, 2);
        QVERIFY2(move.next, qPrintable(move.restriction));
        const auto again = move.next->compare({-3, -5}, 1);
        QVERIFY2(again.next, qPrintable(again.restriction));
        const auto rows = again.next->changes();
        QCOMPARE(rows.size(), 2);
        expect(rows.at(0), u1, {0, 0}, {4, 6}, 3);
        expect(rows.at(1), u2, {200, 0}, {200, 0}, 1);

        const auto cancel = again.next->compare({-4, -6}, 1);
        QVERIFY2(cancel.next, qPrintable(cancel.restriction));
        QCOMPARE(cancel.next->changes().size(), 1);
        expect(cancel.next->changes().at(0), u2, {200, 0}, {200, 0}, 1);
        const auto back = cancel.next->undo();
        QVERIFY(back);
        QCOMPARE(back->changes().size(), 2);
        expect(back->changes().at(0), u1, {0, 0}, {4, 6}, 3);
        const auto replayed = back->redo();
        QVERIFY(replayed);
        QCOMPARE(replayed->changes().size(), 1);
        expect(replayed->changes().at(0), u2, {200, 0}, {200, 0}, 1);
        QCOMPARE(session.document(), working);
        QCOMPARE(session.revision(), revision);
        QVERIFY(session.dirty() && session.canUndo() && !session.canRedo());
        QCOMPARE(working->components.at(0).origin, QPointF(0, 0));
        QCOMPARE(working->components.at(1).origin, QPointF(200, 0));
    }

    void previewVerifiesOnlyTheAcceptedLayout() {
        auto bytes = componentPreflightBoardBytes(false);
        bytes.replace("PCB FILE 4\n", "PCB FILE 4\nFT\n500 500 600 500 10 1\n");
        const auto pcb = pt::LegacyPcbReader::parse(bytes);
        const auto net = pt::LegacyNetlistReader::parse(componentPreflightNetBytes);
        const auto renamed = pt::LegacyNetlistReader::parse("(\nB\nU1-1\nU2-1\n)\n");
        QVERIFY(pcb.succeeded() && net.succeeded() && renamed.succeeded());
        auto active = std::make_shared<pt::Netlist>(*net.netlist);
        pt::BoardEditSession session;
        session.reset(pcb.document);
        // 删除元件前的走线，候选重读时元件和焊盘的物理行会前移。
        QVERIFY(session.deleteTrack({pt::PrimitiveKind::Track, 0}, session.revision()));
        const auto working = session.document();
        const auto revision = session.revision();
        const auto u1 = working->components.at(0).sourceLine;
        const auto u2 = working->components.at(1).sourceLine;
        using Preview = pt::ComponentMovePreflight::Preview;
        const Preview initial(session.original(), working, active, u1);
        const auto reject = [](const Preview::LayoutReport& report) {
            QVERIFY(!report.passed());
            QVERIFY(!report.error.isEmpty());
            QCOMPARE(report.byteSize, qsizetype(0));
            QVERIFY(report.sha256.isEmpty());
        };
        reject(initial.verifyLayout());

        const auto move = initial.compare({0, 80}, 0);
        QVERIFY2(move.next, qPrintable(move.restriction));
        const auto single = move.next->verifyLayout();
        QVERIFY2(single.passed(), qPrintable(single.error));
        QCOMPARE(single.changedComponents, qsizetype(1));
        const auto selected = move.next->selectComponent(u2);
        QVERIFY(selected);
        const auto second = selected->compare({0, 90}, 1);
        QVERIFY2(second.next, qPrintable(second.restriction));
        const auto accepted = second.next->document();
        const auto both = second.next->verifyLayout();
        QVERIFY2(both.passed(), qPrintable(both.error));
        QCOMPARE(both.changedComponents, qsizetype(2));
        QCOMPARE(both.impact.declaredPads, qsizetype(2));
        QCOMPARE(both.impact.lostSameNet, qsizetype(0));
        QCOMPARE(both.impact.gainedSameNet, qsizetype(0));
        QVERIFY(both.byteSize > 0);
        QCOMPARE(both.sha256.size(), qsizetype(64));
        QVERIFY(both.sha256 != single.sha256);
        active->nets[0].nodes[0].sourceLine++;
        reject(second.next->verifyLayout());
        *active = *net.netlist;

        const auto back = second.next->undo();
        QVERIFY(back && back->canRedo());
        const auto undone = back->verifyLayout();
        QVERIFY2(undone.passed(), qPrintable(undone.error));
        QCOMPARE(undone.changedComponents, qsizetype(1));
        QCOMPARE(undone.sha256, single.sha256);
        const auto fork = back->compare({0, 60}, 1);
        QVERIFY2(fork.next, qPrintable(fork.restriction));
        const auto forked = fork.next->verifyLayout();
        QVERIFY2(forked.passed(), qPrintable(forked.error));
        QCOMPARE(forked.changedComponents, qsizetype(2));
        QVERIFY(forked.sha256 != both.sha256);
        QVERIFY(!fork.next->canRedo());
        const auto replayed = back->redo();
        QVERIFY(replayed);
        const auto replay = replayed->verifyLayout();
        QVERIFY2(replay.passed(), qPrintable(replay.error));
        QCOMPARE(replay.sha256, both.sha256);
        QCOMPARE(replay.byteSize, both.byteSize);

        const auto returnSecond = second.next->compare({0, -90}, 3);
        QVERIFY2(returnSecond.next, qPrintable(returnSecond.restriction));
        const auto firstAgain = returnSecond.next->selectComponent(u1);
        QVERIFY(firstAgain);
        const auto reset = firstAgain->compare({0, -80}, 0);
        QVERIFY2(reset.next, qPrintable(reset.restriction));
        QVERIFY(reset.next->canUndo());
        reject(reset.next->verifyLayout());

        pt::CopperAnalysisLimits limits;
        limits.maximumElements = 1;
        reject(second.next->verifyLayout(limits));
        *active = *renamed.netlist;
        reject(second.next->verifyLayout());
        *active = *net.netlist;
        const auto restored = second.next->verifyLayout();
        QVERIFY2(restored.passed(), qPrintable(restored.error));
        QCOMPARE(restored.sha256, both.sha256);
        QCOMPARE(second.next->document(), accepted);
        QCOMPARE(session.document(), working);
        QCOMPARE(session.revision(), revision);
        QVERIFY(session.dirty() && session.canUndo() && !session.canRedo());
        QCOMPARE(working->components.at(0).origin, QPointF(0, 0));
        QCOMPARE(working->components.at(1).origin, QPointF(200, 0));
    }

    void previewReplayReleasesIntermediateBoardsAndRequiresSameNetDigest() {
        auto bytes = componentPreflightBoardBytes(false);
        bytes.replace("200 0 40 40 2 0 1 1", "230 10 40 20 2 0 1 1");
        const auto pcb = pt::LegacyPcbReader::parse(bytes);
        const auto net = pt::LegacyNetlistReader::parse(componentPreflightNetBytes);
        const auto other = pt::LegacyNetlistReader::parse("(\nB2\nU1-1\nU2-1\n)\n");
        QVERIFY(pcb.succeeded() && net.succeeded() && other.succeeded());
        pt::BoardEditSession session;
        session.reset(pcb.document);
        auto active = std::make_shared<pt::Netlist>(*net.netlist);
        using Preview = pt::ComponentMovePreflight::Preview;
        const Preview initial(session.original(), session.document(), active, 13);
        auto state = initial.compare({-15, 9}, 1).next;
        QVERIFY(state);
        const std::weak_ptr<const pt::BoardDocument> middle = state->document();
        state = state->compare({3, -8}, 3).next;
        QVERIFY(state && middle.expired());
        const auto back = state->undo();
        QVERIFY(back);
        QCOMPARE(back->document()->pads.at(1).center, QPointF(175, 39));
        QCOMPARE(back->document()->pads.at(1).width, 20);
        const auto start = back->undo();
        QVERIFY(start && start->canRedo());
        QCOMPARE(start->document()->pads.at(1).center, QPointF(230, 10));
        *active = *other.netlist;
        QVERIFY(!back->undo() && !back->redo() && !start->redo());
        QVERIFY(!start->compare({3, 2}, 0).next);
        *active = *net.netlist;
        const auto restored = back->redo();
        QVERIFY(restored && !restored->canRedo());
        QCOMPARE(restored->document()->pads.at(1).center, QPointF(218, 11));
        QCOMPARE(restored->document()->pads.at(1).width, 40);
        QVERIFY(restored->compare({4, 5}, 1).next);
    }

    void uncheckedHistoryCannotResumeThroughIdenticalGeometry() {
        const auto input = pt::LegacyPcbReader::parse(componentPreflightBoardBytes(true));
        const auto nets = pt::LegacyNetlistReader::parse(componentPreflightNetBytes);
        const auto reloaded = pt::LegacyNetlistReader::parse(componentPreflightNetBytes);
        QVERIFY(input.succeeded() && nets.succeeded() && reloaded.succeeded());
        pt::BoardEditSession session;
        session.reset(input.document);
        const auto line = session.original()->components.at(1).sourceLine;
        const auto reject = [&](const auto& network) {
            const auto before = session.document();
            const auto revision = session.revision();
            QVERIFY(!pt::ComponentMovePreflight::check(session, network, line, {}, 1).ready());
            // 单步只读检查能看到原始几何，应用时仍须重新核实历史来源。
            const auto single = pt::ComponentMovePreflight::check(session.original(), before, network, line, {}, 1);
            QVERIFY2(single.ready(), qPrintable(single.error()));
            QVERIFY(!single.apply(session, network));
            QCOMPARE(session.document(), before);
            QCOMPARE(session.revision(), revision);
        };
        for (int i = 0; i < 2; ++i) {
            const auto turn = pt::ComponentMovePreflight::check(session, nets.netlist, line, {}, 2);
            QVERIFY(turn.ready() && turn.apply(session, nets.netlist));
        }
        session.markSaved();
        reject(reloaded.netlist);
        QVERIFY(session.moveComponent(line, session.revision(), {10, 0}));
        QVERIFY(session.moveComponent(line, session.revision(), {-10, 0}));
        reject(nets.netlist);
        QVERIFY(session.undo() && session.undo() && !session.dirty());
        QVERIFY(pt::ComponentMovePreflight::check(session, nets.netlist, line, {}, 1).ready());
        const pt::PrimitiveId track{pt::PrimitiveKind::Track, 0};
        QVERIFY(session.moveTrack(track, session.revision(), {5, 0}));
        QVERIFY(session.moveTrack(track, session.revision(), {-5, 0}));
        reject(nets.netlist);
        session.reset(input.document);
        QVERIFY(pt::ComponentMovePreflight::check(session, reloaded.netlist, line, {}, 1).ready());
    }

    void mixedHistoryFailureDoesNotPublishOrConsumeSequence() {
        auto bytes = componentHistoryBytes();
        const QByteArray values = "100 100 200 200 12 1";
        bytes.replace(values, values.leftJustified(65536, ' '));
        const auto input = pt::LegacyPcbReader::parse(bytes);
        QVERIFY(input.succeeded());
        pt::BoardEditSession session;
        session.reset(input.document);
        const auto line = input.document->components.first().sourceLine;
        const pt::PrimitiveId track{pt::PrimitiveKind::Track, 0};
        QVERIFY(session.moveComponent(line, session.revision(), {20, 0}));
        QVERIFY(session.deleteTrack(track, session.revision()));
        session.markSaved();
        QVERIFY(session.undo());
        const auto snapshot = session.document();
        QString reason;
        QVERIFY(!session.moveTrack(track, session.revision(), {900, 0}, &reason));
        QVERIFY(!reason.isEmpty());
        const auto add = [&] { return session.addTrack({1, 1}, {2, 1}, 12, 1, session.revision()); };
        QVERIFY(!add());
        QCOMPARE(session.document(), snapshot);
        QCOMPARE(session.revision(), snapshot->workingRevision);
        QVERIFY(session.dirty() && session.canRedo());
        QVERIFY(session.redo());
        QVERIFY(!session.dirty());
        QVERIFY(session.undo() && session.undo());
        QVERIFY(add());
        QCOMPARE(session.document()->tracks.constLast().identity, pt::TrackIdentity::created(1));
        QVERIFY(!session.canRedo() && session.dirty());
        QVERIFY(session.undo());
        QVERIFY(session.moveComponent(line, session.revision(), {30, 0}));
        session.reset(input.document);
        QVERIFY(add());
    }

    void rejectsForeignScopeAndStaleIdentifiers() {
        const auto input=pt::LegacyPcbReader::parse(boardBytes());
        pt::BoardEditSession session; session.reset(input.document);
        for (const auto id : {pt::PrimitiveId{pt::PrimitiveKind::Track,2}, {pt::PrimitiveKind::Pad,0},
                 {pt::PrimitiveKind::Track,-1}, {pt::PrimitiveKind::Track,3}}) {
            QVERIFY(!session.moveTrack(id,session.revision(),{1,1}));
            QVERIFY(!session.deleteTrack(id,session.revision()));
        }
        const auto revision=session.revision();
        QVERIFY(session.deleteTrack({pt::PrimitiveKind::Track,0},revision));
        QVERIFY(!session.deleteTrack({pt::PrimitiveKind::Track,0},revision));
        QVERIFY(!session.moveTrack({pt::PrimitiveKind::Track,0},revision,{1,1}));
        QCOMPARE(session.document()->tracks[0].extra,std::optional<int>(42));
        auto library=std::make_shared<pt::BoardDocument>(*input.document);
        library->sourceContext=QStringLiteral("LIB 独立预览"); session.reset(library);
        QVERIFY(!session.deleteTrack({pt::PrimitiveKind::Track,0},session.revision()));
        session.reset(); QVERIFY(!session.moveTrack({pt::PrimitiveKind::Track,0},session.revision(),{1,1}));
    }

    void invalidOrZeroMovementHasNoHistory_data() {
        QTest::addColumn<QPointF>("delta");
        QTest::newRow("zero")<<QPointF();
        QTest::newRow("fraction")<<QPointF(0.5,0);
        QTest::newRow("nan")<<QPointF(std::numeric_limits<qreal>::quiet_NaN(),0);
        QTest::newRow("infinity")<<QPointF(0,std::numeric_limits<qreal>::infinity());
        QTest::newRow("delta-limit")<<QPointF(2000001,0);
        QTest::newRow("endpoint-limit")<<QPointF(999601,0);
        QTest::newRow("negative-limit")<<QPointF(-1000101,0);
    }
    void invalidOrZeroMovementHasNoHistory() {
        QFETCH(QPointF,delta);
        pt::BoardEditSession session; session.reset(pt::LegacyPcbReader::parse(boardBytes()).document);
        const auto current=session.document(); const auto revision=session.revision();
        QVERIFY(!session.moveTrack({pt::PrimitiveKind::Track,0},revision,delta));
        QCOMPARE(session.document(),current); QCOMPARE(session.revision(),revision);
        QVERIFY(!session.dirty()); QVERIFY(!session.canUndo()); QVERIFY(!session.canRedo());
    }

    void singleEndpointEditPreservesIdentityAndHistory() {
        const auto input=pt::LegacyPcbReader::parse(endpointBoardBytes()); QVERIFY(input.succeeded());
        pt::BoardEditSession session; session.reset(input.document);
        QCOMPARE(session.document()->tracks.size(),2);
        const auto neighbor=session.document()->tracks[0];
        const auto loaded=session.document()->tracks[1];
        QCOMPARE(loaded.identity.kind,pt::TrackIdentity::Kind::Loaded);
        QCOMPARE(neighbor.start,loaded.start); QCOMPARE(neighbor.end,loaded.end);
        QVERIFY(neighbor.identity!=loaded.identity);
        const pt::PrimitiveId loadedId{pt::PrimitiveKind::Track,1};
        const auto initialRevision=session.revision();
        auto editedLoaded=loaded; editedLoaded.start=QPointF(125,150);
        QVERIFY(session.setTrackEndpoint(loadedId,initialRevision,pt::TrackEndpoint::Start,editedLoaded.start));
        QVERIFY(session.revision()!=initialRevision);
        QVERIFY(session.dirty() && session.canUndo() && !session.canRedo());
        QCOMPARE(session.document()->tracks.size(),2);
        compareTrack(session.document()->tracks[0],neighbor);
        compareTrack(session.document()->tracks[1],editedLoaded);
        compareTrack(session.original()->tracks[1],loaded);

        QVERIFY(session.addTrack({600,100},{900,100},12,6,session.revision()));
        QCOMPARE(session.document()->tracks.size(),3);
        const auto created=session.document()->tracks[2];
        QCOMPARE(created.identity.kind,pt::TrackIdentity::Kind::Created);
        QVERIFY(created.identity!=loaded.identity);
        session.markSaved();
        QVERIFY(!session.dirty());

        const pt::PrimitiveId createdId{pt::PrimitiveKind::Track,2};
        auto editedCreated=created; editedCreated.end=QPointF(950,140);
        QVERIFY(session.setTrackEndpoint(createdId,session.revision(),pt::TrackEndpoint::End,editedCreated.end));
        QVERIFY(session.dirty() && !session.canRedo());
        QCOMPARE(session.document()->tracks.size(),3);
        compareTrack(session.document()->tracks[0],neighbor);
        compareTrack(session.document()->tracks[1],editedLoaded);
        compareTrack(session.document()->tracks[2],editedCreated);

        QVERIFY(session.undo());
        QVERIFY(!session.dirty() && session.canRedo());
        compareTrack(session.document()->tracks[2],created);
        QVERIFY(session.undo());
        QVERIFY(session.dirty() && session.canRedo());
        QCOMPARE(session.document()->tracks.size(),2);
        QVERIFY(session.undo());
        QVERIFY(session.dirty() && !session.canUndo() && session.canRedo());
        compareTrack(session.document()->tracks[0],neighbor);
        compareTrack(session.document()->tracks[1],loaded);

        QVERIFY(session.redo());
        compareTrack(session.document()->tracks[1],editedLoaded);
        QVERIFY(session.redo());
        QVERIFY(!session.dirty() && session.canRedo());
        QCOMPARE(session.document()->tracks.size(),3);
        compareTrack(session.document()->tracks[2],created);
        QVERIFY(session.redo());
        QVERIFY(session.dirty() && !session.canRedo());
        compareTrack(session.document()->tracks[0],neighbor);
        compareTrack(session.document()->tracks[1],editedLoaded);
        compareTrack(session.document()->tracks[2],editedCreated);
    }

    void rejectedEndpointEditPreservesRedo_data() {
        QTest::addColumn<int>("endpoint");
        QTest::addColumn<QPointF>("point");
        QTest::addColumn<bool>("stale");
        const auto start=static_cast<int>(pt::TrackEndpoint::Start);
        const auto end=static_cast<int>(pt::TrackEndpoint::End);
        QTest::newRow("stale") << start << QPointF(120,150) << true;
        QTest::newRow("unchanged-start") << start << QPointF(100,100) << false;
        QTest::newRow("unchanged-end") << end << QPointF(400,500) << false;
        QTest::newRow("invalid-endpoint") << 99 << QPointF(120,150) << false;
        QTest::newRow("zero-length-start") << start << QPointF(400,500) << false;
        QTest::newRow("zero-length-end") << end << QPointF(100,100) << false;
        QTest::newRow("positive-limit") << start << QPointF(1000001,150) << false;
        QTest::newRow("negative-limit") << end << QPointF(400,-1000001) << false;
        QTest::newRow("fractional-x") << start << QPointF(120.5,150) << false;
        QTest::newRow("fractional-y") << end << QPointF(400,500.5) << false;
    }
    void rejectedEndpointEditPreservesRedo() {
        QFETCH(int,endpoint);
        QFETCH(QPointF,point);
        QFETCH(bool,stale);
        const auto input=pt::LegacyPcbReader::parse(endpointBoardBytes()); QVERIFY(input.succeeded());
        pt::BoardEditSession session; session.reset(input.document);
        const pt::PrimitiveId id{pt::PrimitiveKind::Track,1};
        QVERIFY(session.setTrackEndpoint(id,session.revision(),pt::TrackEndpoint::End,{450,550}));
        const auto savedRevision=session.revision();
        const auto saved=session.document()->tracks[1];
        session.markSaved();
        QVERIFY(session.undo());
        QVERIFY(session.dirty() && !session.canUndo() && session.canRedo());
        const auto current=session.document();
        const auto revision=session.revision();
        QVERIFY(revision!=savedRevision);
        QVERIFY(!session.setTrackEndpoint(id,stale ? savedRevision : revision,
            static_cast<pt::TrackEndpoint>(endpoint),point));
        QCOMPARE(session.document(),current);
        QCOMPARE(session.revision(),revision);
        QVERIFY(session.dirty() && !session.canUndo() && session.canRedo());
        QVERIFY(session.redo());
        QVERIFY(!session.dirty() && session.canUndo() && !session.canRedo());
        compareTrack(session.document()->tracks[0],input.document->tracks[0]);
        compareTrack(session.document()->tracks[1],saved);
    }

    void trackLayerEditPreservesIdentityAndHistory_data() {
        QTest::addColumn<int>("loadedLayer");
        QTest::newRow("loaded-1-to-6-created-6-to-1") << 1;
        QTest::newRow("loaded-6-to-1-created-1-to-6") << 6;
    }
    void trackLayerEditPreservesIdentityAndHistory() {
        QFETCH(int,loadedLayer);
        auto bytes=endpointBoardBytes();
        if (loadedLayer==6) bytes.replace("12 1 1\r\n","12 6 1\r\n");
        const auto input=pt::LegacyPcbReader::parse(bytes); QVERIFY(input.succeeded());
        pt::BoardEditSession session; session.reset(input.document);
        QCOMPARE(session.document()->tracks.size(),2);
        const auto neighbor=session.document()->tracks[0];
        const auto loaded=session.document()->tracks[1];
        QCOMPARE(loaded.identity.kind,pt::TrackIdentity::Kind::Loaded);
        QCOMPARE(neighbor.start,loaded.start); QCOMPARE(neighbor.end,loaded.end);
        QCOMPARE(neighbor.layer,loaded.layer); QCOMPARE(loaded.layer,loadedLayer);
        QVERIFY(neighbor.identity!=loaded.identity);
        const pt::PrimitiveId loadedId{pt::PrimitiveKind::Track,1};
        const pt::PrimitiveId createdId{pt::PrimitiveKind::Track,2};
        const int oppositeLayer=loadedLayer==1 ? 6 : 1;
        QVERIFY(session.addTrack({600,100},{900,100},12,oppositeLayer,session.revision()));
        QCOMPARE(session.document()->tracks.size(),3);
        const auto created=session.document()->tracks[2];
        QCOMPARE(created.identity.kind,pt::TrackIdentity::Kind::Created);
        QVERIFY(created.identity!=loaded.identity);
        const auto compareWorkingTracks=[&](const pt::Track& expectedLoaded, const pt::Track& expectedCreated) {
            QCOMPARE(session.document()->tracks.size(),3);
            compareTrack(session.document()->tracks[0],neighbor);
            compareTrack(session.document()->tracks[1],expectedLoaded);
            compareTrack(session.document()->tracks[2],expectedCreated);
        };

        auto layeredLoaded=loaded; layeredLoaded.layer=oppositeLayer;
        auto revision=session.revision();
        QVERIFY(session.setTrackLayer(loadedId,revision,oppositeLayer));
        QVERIFY(session.revision()!=revision);
        compareWorkingTracks(layeredLoaded,created);

        auto endpointCreated=created; endpointCreated.end=QPointF(950,140);
        QVERIFY(session.setTrackEndpoint(createdId,session.revision(),pt::TrackEndpoint::End,endpointCreated.end));
        auto layeredCreated=endpointCreated; layeredCreated.layer=loadedLayer;
        revision=session.revision();
        QVERIFY(session.setTrackLayer(createdId,revision,loadedLayer));
        QVERIFY(session.revision()!=revision);
        compareWorkingTracks(layeredLoaded,layeredCreated);
        session.markSaved();
        QVERIFY(!session.dirty() && session.canUndo() && !session.canRedo());

        auto endpointLoaded=layeredLoaded; endpointLoaded.start=QPointF(125,150);
        QVERIFY(session.setTrackEndpoint(loadedId,session.revision(),pt::TrackEndpoint::Start,endpointLoaded.start));
        QVERIFY(session.dirty());
        compareWorkingTracks(endpointLoaded,layeredCreated);

        QVERIFY(session.undo());
        QVERIFY(!session.dirty() && session.canRedo());
        compareWorkingTracks(layeredLoaded,layeredCreated);
        QVERIFY(session.undo());
        QVERIFY(session.dirty() && session.canRedo());
        compareWorkingTracks(layeredLoaded,endpointCreated);
        QVERIFY(session.undo());
        compareWorkingTracks(layeredLoaded,created);
        QVERIFY(session.undo());
        compareWorkingTracks(loaded,created);
        QVERIFY(session.undo());
        QVERIFY(session.dirty() && !session.canUndo() && session.canRedo());
        QCOMPARE(session.document()->tracks.size(),2);
        compareTrack(session.document()->tracks[0],neighbor);
        compareTrack(session.document()->tracks[1],loaded);

        QVERIFY(session.redo());
        compareWorkingTracks(loaded,created);
        QVERIFY(session.redo());
        compareWorkingTracks(layeredLoaded,created);
        QVERIFY(session.redo());
        compareWorkingTracks(layeredLoaded,endpointCreated);
        QVERIFY(session.redo());
        QVERIFY(!session.dirty() && session.canRedo());
        compareWorkingTracks(layeredLoaded,layeredCreated);
        QVERIFY(session.redo());
        QVERIFY(session.dirty() && session.canUndo() && !session.canRedo());
        compareWorkingTracks(endpointLoaded,layeredCreated);
        QCOMPARE(session.original()->tracks.size(),2);
        compareTrack(session.original()->tracks[0],neighbor);
        compareTrack(session.original()->tracks[1],loaded);
    }

    void rejectedTrackLayerEditPreservesRedo_data() {
        QTest::addColumn<QByteArray>("bytes");
        QTest::addColumn<int>("layer");
        QTest::addColumn<int>("index");
        QTest::addColumn<bool>("stale");
        const auto canonical=endpointBoardBytes();
        const auto withSecondRecord=[](const QByteArray& fields) {
            return QByteArrayLiteral("PCB FILE 4\r\nFT\r\n100 100 400 500 12 1 1\r\nFT\r\n")
                + fields + "\r\nENDPCB\r\n";
        };
        auto lf=canonical; lf.replace("\r\n","\n");
        QTest::newRow("unsupported-layer") << canonical << 2 << 1 << false;
        QTest::newRow("out-of-range-layer") << canonical << 0 << 1 << false;
        QTest::newRow("unchanged") << canonical << 1 << 1 << false;
        QTest::newRow("stale-revision") << canonical << 6 << 1 << true;
        QTest::newRow("invalid-index") << canonical << 6 << 2 << false;
        QTest::newRow("lf-source") << lf << 6 << 1 << false;
        QTest::newRow("six-fields") << withSecondRecord("100 100 400 500 12 1") << 6 << 1 << false;
        QTest::newRow("wrong-extra") << withSecondRecord("100 100 400 500 12 1 42") << 6 << 1 << false;
        QTest::newRow("wrong-width") << withSecondRecord("100 100 400 500 10 1 1") << 6 << 1 << false;
        QTest::newRow("wrong-source-layer") << withSecondRecord("100 100 400 500 12 2 1") << 6 << 1 << false;
        QTest::newRow("zero-length") << withSecondRecord("100 100 100 100 12 1 1") << 6 << 1 << false;
    }
    void rejectedTrackLayerEditPreservesRedo() {
        QFETCH(QByteArray,bytes);
        QFETCH(int,layer);
        QFETCH(int,index);
        QFETCH(bool,stale);
        const auto input=pt::LegacyPcbReader::parse(bytes); QVERIFY(input.succeeded());
        pt::BoardEditSession session; session.reset(input.document);
        QCOMPARE(session.document()->tracks.size(),2);
        // 先移动首条线，为不支持换层的来源也建立独立的重做分支。
        QVERIFY(session.moveTrack({pt::PrimitiveKind::Track,0},session.revision(),{20,30}));
        const auto saved=session.document()->tracks[0];
        const auto savedRevision=session.revision();
        session.markSaved();
        QVERIFY(session.undo());
        QVERIFY(session.dirty() && !session.canUndo() && session.canRedo());
        const auto current=session.document();
        const auto revision=session.revision();
        QVERIFY(revision!=savedRevision);
        QVERIFY(!session.setTrackLayer({pt::PrimitiveKind::Track,index},stale ? savedRevision : revision,layer));
        QCOMPARE(session.document(),current);
        QCOMPARE(session.revision(),revision);
        QVERIFY(session.dirty() && !session.canUndo() && session.canRedo());
        QVERIFY(session.redo());
        QVERIFY(!session.dirty() && session.canUndo() && !session.canRedo());
        QCOMPARE(session.document()->tracks.size(),2);
        compareTrack(session.document()->tracks[0],saved);
        compareTrack(session.document()->tracks[1],input.document->tracks[1]);
    }

    void trackSplitPreservesIdentityAndAtomicHistory_data() {
        QTest::addColumn<int>("layer");
        QTest::newRow("顶层") << 1;
        QTest::newRow("底层") << 6;
    }
    void trackSplitPreservesIdentityAndAtomicHistory() {
        QFETCH(int,layer);
        auto bytes=endpointBoardBytes();
        if (layer==6) bytes.replace("12 1 1\r\n","12 6 1\r\n");
        const auto input=pt::LegacyPcbReader::parse(bytes); QVERIFY(input.succeeded());
        pt::BoardEditSession session; session.reset(input.document);
        const auto original=session.original()->tracks;
        QCOMPARE(original.size(),2);
        const auto& neighbor=original[0];
        const auto& loaded=original[1];
        QCOMPARE(loaded.identity.kind,pt::TrackIdentity::Kind::Loaded);
        QCOMPARE(neighbor.start,loaded.start); QCOMPARE(neighbor.end,loaded.end);
        QVERIFY(neighbor.identity!=loaded.identity);
        const auto compareWorking=[&](const QList<pt::Track>& expected) {
            const auto& working=session.document()->tracks;
            QCOMPARE(working.size(),expected.size());
            QCOMPARE(session.document()->workingRevision,session.revision());
            for (qsizetype i=0; i<expected.size(); ++i) compareTrack(working[i],expected[i]);
        };

        const QPointF firstPoint(220,260), secondPoint(310,380);
        const auto initialRevision=session.revision();
        QVERIFY(session.splitTrack({pt::PrimitiveKind::Track,1},initialRevision,firstPoint));
        QCOMPARE(session.revision(),initialRevision+1);
        QCOMPARE(session.document()->tracks.size(),3);
        const auto firstId=session.document()->tracks[2].identity;
        QCOMPARE(firstId.kind,pt::TrackIdentity::Kind::Created);
        QVERIFY(firstId.valid());
        auto first=original;
        first[1].end=firstPoint;
        first.append(pt::Track{firstPoint,loaded.end,12,layer,{}, {},firstId});
        compareWorking(first);
        QVERIFY(session.dirty() && session.canUndo() && !session.canRedo());
        QVERIFY(session.undo());
        QCOMPARE(session.revision(),initialRevision+2);
        QVERIFY(!session.dirty() && !session.canUndo() && session.canRedo());
        compareWorking(original);
        QVERIFY(session.redo());
        QCOMPARE(session.revision(),initialRevision+3);
        compareWorking(first);
        session.markSaved();
        QVERIFY(!session.dirty());

        const pt::PrimitiveId firstTail{pt::PrimitiveKind::Track,2};
        const auto firstRevision=session.revision();
        QVERIFY(session.splitTrack(firstTail,firstRevision,secondPoint));
        QCOMPARE(session.revision(),firstRevision+1);
        QCOMPARE(session.document()->tracks.size(),4);
        const auto secondId=session.document()->tracks[3].identity;
        QCOMPARE(secondId.kind,pt::TrackIdentity::Kind::Created);
        QVERIFY(secondId.valid() && secondId!=firstId);
        auto second=first;
        second[2].end=secondPoint;
        second.append(pt::Track{secondPoint,loaded.end,12,layer,{}, {},secondId});
        compareWorking(second);
        QVERIFY(session.dirty());
        QVERIFY(session.undo());
        QCOMPARE(session.revision(),firstRevision+2);
        QVERIFY(!session.dirty() && session.canRedo());
        compareWorking(first);
        QVERIFY(session.redo());
        QCOMPARE(session.revision(),firstRevision+3);
        QVERIFY(session.dirty() && !session.canRedo());
        compareWorking(second);

        session.markSaved();
        QVERIFY(!session.dirty());
        QVERIFY(session.undo());
        QVERIFY(session.dirty() && session.canRedo());
        // 重做分支被同一几何操作替换时，旧序号与旧保存点仍不可复用。
        const auto branchRevision=session.revision();
        QVERIFY(session.splitTrack(firstTail,branchRevision,secondPoint));
        QCOMPARE(session.revision(),branchRevision+1);
        QVERIFY(session.dirty() && !session.canRedo());
        QCOMPARE(session.document()->tracks.size(),4);
        const auto branchId=session.document()->tracks[3].identity;
        QCOMPARE(branchId.kind,pt::TrackIdentity::Kind::Created);
        QVERIFY(branchId.valid() && branchId!=firstId && branchId!=secondId);
        second[3].identity=branchId;
        compareWorking(second);
        QVERIFY(session.undo());
        QVERIFY(session.dirty() && session.canRedo());
        compareWorking(first);
        QVERIFY(session.redo());
        QVERIFY(session.dirty() && !session.canRedo());
        compareWorking(second);
        QCOMPARE(session.original()->tracks.size(),2);
        for (qsizetype i=0; i<original.size(); ++i) compareTrack(session.original()->tracks[i],original[i]);
    }

    void splitPointMatchesEnumeratedLattice() {
        for (int dx = -8; dx <= 8; ++dx) for (int dy = -8; dy <= 8; ++dy) {
            pt::Track track;
            track.start = {-13,9};
            track.end = track.start + QPointF(dx,dy);
            QList<QPointF> interior;
            // 分母取非零主轴长度，逐格枚举另一轴也能整除的点。
            const auto steps = qMax(qAbs(dx),qAbs(dy));
            for (int i = 1; i < steps; ++i) {
                if ((dx*i) % steps || (dy*i) % steps) continue;
                interior.append(track.start + QPointF(dx*i / steps,dy*i / steps));
            }
            const auto suggestion = pt::BoardEditSession::suggestedSplitPoint(track);
            QCOMPARE(suggestion.has_value(),!interior.isEmpty());
            if (suggestion) QCOMPARE(*suggestion,interior[(interior.size()-1)/2]);
            for (int x = -8; x <= 8; ++x) for (int y = -8; y <= 8; ++y) {
                const auto point = track.start + QPointF(x,y);
                QCOMPARE(pt::BoardEditSession::isSplitPoint(track,point),interior.contains(point));
            }
        }
    }

    void trackSplitAcceptsLargeCoordinateDifferences() {
        const auto input=pt::LegacyPcbReader::parse(
            "PCB FILE 4\r\nFT\r\n1000000 -1000000 -1000000 999998 12 6 1\r\nENDPCB\r\n");
        QVERIFY(input.succeeded());
        pt::BoardEditSession session; session.reset(input.document);
        const QPointF point(0,-1);
        const auto revision=session.revision();
        QVERIFY(session.splitTrack({pt::PrimitiveKind::Track,0},revision,point));
        QCOMPARE(session.revision(),revision+1);
        QCOMPARE(session.document()->tracks.size(),2);
        QCOMPARE(session.document()->tracks[0].start,QPointF(1000000,-1000000));
        QCOMPARE(session.document()->tracks[0].end,point);
        QCOMPARE(session.document()->tracks[1].start,point);
        QCOMPARE(session.document()->tracks[1].end,QPointF(-1000000,999998));
    }

    void rejectedTrackSplitPreservesRedo_data() {
        QTest::addColumn<QByteArray>("bytes");
        QTest::addColumn<QPointF>("point");
        QTest::addColumn<bool>("stale");
        const auto canonical=endpointBoardBytes();
        const auto withSecondRecord=[](const QByteArray& fields) {
            return QByteArrayLiteral("PCB FILE 4\r\nFT\r\n100 100 400 500 12 1 1\r\nFT\r\n")
                + fields + "\r\nENDPCB\r\n";
        };
        const QPointF interior(250,300);
        QTest::newRow("起点") << canonical << QPointF(100,100) << false;
        QTest::newRow("终点") << canonical << QPointF(400,500) << false;
        QTest::newRow("线外") << canonical << QPointF(250,301) << false;
        QTest::newRow("共线非整数横坐标") << canonical << QPointF(250.75,301) << false;
        QTest::newRow("共线非整数纵坐标") << withSecondRecord("100 100 500 400 12 1 1") << QPointF(301,250.75) << false;
        QTest::newRow("越界") << canonical << QPointF(750100,1000100) << false;
        QTest::newRow("反向延长") << canonical << QPointF(25,0) << false;
        QTest::newRow("正向延长") << canonical << QPointF(475,600) << false;
        QTest::newRow("旧修订") << canonical << interior << true;
        // 分点在包围盒内，但与原线的整数叉积绝对值为 1。
        QTest::newRow("叉积绝对值为一") << withSecondRecord("-1000000 -1000000 999999 999998 12 6 1")
            << QPointF(999998,999997) << false;
        auto lf=canonical; lf.replace("\r\n","\n");
        QTest::newRow("非规范换行") << lf << interior << false;
        QTest::newRow("非规范空格") << withSecondRecord("100  100 400 500 12 1 1") << interior << false;
        QTest::newRow("六字段") << withSecondRecord("100 100 400 500 12 1") << interior << false;
        QTest::newRow("非规范附加值") << withSecondRecord("100 100 400 500 12 1 42") << interior << false;
        QTest::newRow("非规范线宽") << withSecondRecord("100 100 400 500 10 1 1") << interior << false;
        QTest::newRow("非规范层") << withSecondRecord("100 100 400 500 12 2 1") << interior << false;
    }
    void rejectedTrackSplitPreservesRedo() {
        QFETCH(QByteArray,bytes);
        QFETCH(QPointF,point);
        QFETCH(bool,stale);
        const auto input=pt::LegacyPcbReader::parse(bytes); QVERIFY(input.succeeded());
        pt::BoardEditSession session; session.reset(input.document);
        QCOMPARE(session.document()->tracks.size(),2);
        // 先移动另一条线，让非规范来源也有可核对的重做与保存点。
        QVERIFY(session.moveTrack({pt::PrimitiveKind::Track,0},session.revision(),{20,30}));
        const auto saved=session.document();
        const auto staleRevision=session.revision();
        session.markSaved();
        QVERIFY(session.undo());
        QVERIFY(session.dirty() && !session.canUndo() && session.canRedo());
        const auto current=session.document();
        const auto revision=session.revision();
        QVERIFY(revision!=staleRevision);
        QVERIFY(!session.splitTrack({pt::PrimitiveKind::Track,1},stale ? staleRevision : revision,point));
        QCOMPARE(session.document(),current);
        QCOMPARE(session.revision(),revision);
        QVERIFY(session.dirty() && !session.canUndo() && session.canRedo());
        QVERIFY(session.redo());
        QCOMPARE(session.revision(),revision+1);
        QVERIFY(!session.dirty() && session.canUndo() && !session.canRedo());
        QCOMPARE(session.document()->tracks.size(),2);
        for (qsizetype i=0; i<saved->tracks.size(); ++i) compareTrack(session.document()->tracks[i],saved->tracks[i]);
    }

    void joinMatchesReducedDirections() {
        QList<QPoint> vectors;
        for (int x = -3; x <= 3; ++x)
            for (int y = -3; y <= 3; ++y)
                if (x || y) vectors.append(QPoint(x,y));
        const auto reduced = [](QPoint p) {
            const int divisor = std::gcd(p.x(),p.y());
            return QPoint(p.x()/divisor,p.y()/divisor);
        };
        pt::BoardEditSession session;
        session.reset(pt::TrackCreationPolicy::newBoard().read.document);
        int checked = 0;
        for (auto a : vectors) {
            QVERIFY(session.addTrack(a,{},12,1,session.revision()));
            for (auto b : vectors) {
                QVERIFY(session.addTrack({},b,12,1,session.revision()));
                const auto before = session.document();
                const auto preview = session.previewJoin({0,1},session.revision());
                QCOMPARE(session.document(),before);
                QCOMPARE(preview.has_value(),reduced(a) == -reduced(b));
                if (preview) {
                    QCOMPARE(preview->start,QPointF(a));
                    QCOMPARE(preview->end,QPointF(b));
                }
                QVERIFY(session.undo());
                ++checked;
            }
            QVERIFY(session.undo());
        }
        QCOMPARE(checked,2304);
    }

    void trackJoinPreservesDirection_data() {
        QTest::addColumn<bool>("firstStartsAtJoint");
        QTest::addColumn<bool>("secondStartsAtJoint");
        QTest::addColumn<int>("layer");
        QTest::newRow("首首") << true << true << 1;
        QTest::newRow("首尾") << true << false << 6;
        QTest::newRow("尾首") << false << true << 1;
        QTest::newRow("尾尾") << false << false << 6;
    }
    void trackJoinPreservesDirection() {
        QFETCH(bool,firstStartsAtJoint);
        QFETCH(bool,secondStartsAtJoint);
        QFETCH(int,layer);
        const auto suffix=QByteArrayLiteral(" 12 ")+QByteArray::number(layer)+" 1\r\n";
        const auto bytes=QByteArrayLiteral("PCB FILE 4\r\nFT\r\n")
            +(firstStartsAtJoint ? "200 160 100 100" : "100 100 200 160")+suffix+"FT\r\n"
            +(secondStartsAtJoint ? "200 160 350 250" : "350 250 200 160")+suffix+"ENDPCB\r\n";
        const auto input=pt::LegacyPcbReader::parse(bytes); QVERIFY(input.succeeded());
        pt::BoardEditSession session; session.reset(input.document);
        auto expected=session.document()->tracks[0];
        (firstStartsAtJoint ? expected.start : expected.end)=QPointF(350,250);
        const auto revision=session.revision();
        QVERIFY(session.joinTracks({0,1},revision));
        QCOMPARE(session.revision(),revision+1);
        QCOMPARE(session.document()->tracks.size(),1);
        compareTrack(session.document()->tracks[0],expected);
        QVERIFY(session.undo());
        QVERIFY(!session.dirty() && !session.canUndo() && session.canRedo());
    }

    void trackJoinPreservesMixedIdentityAndAtomicHistory() {
        const auto input=pt::LegacyPcbReader::parse(
            "PCB FILE 4\r\nFT\r\n100 100 200 160 12 1 1\r\nFT\r\n200 40 200 400 12 6 1\r\nENDPCB\r\n");
        QVERIFY(input.succeeded());
        pt::BoardEditSession session; session.reset(input.document);
        // 异层线穿过接点；同层线只在接点之外相交。
        QVERIFY(session.addTrack({350,250},{200,160},12,1,session.revision()));
        QVERIFY(session.addTrack({270,180},{270,235},12,1,session.revision()));
        const auto before=session.document()->tracks;
        QCOMPARE(before.size(),4);
        QCOMPARE(before[0].identity.kind,pt::TrackIdentity::Kind::Loaded);
        QCOMPARE(before[2].identity.kind,pt::TrackIdentity::Kind::Created);
        auto joined=before;
        joined[0].end={350,250};
        joined.removeAt(2);
        const auto compareWorking=[&](const QList<pt::Track>& expected) {
            const auto& tracks=session.document()->tracks;
            QCOMPARE(tracks.size(),expected.size());
            QCOMPARE(session.document()->workingRevision,session.revision());
            for (qsizetype i=0; i<expected.size(); ++i) compareTrack(tracks[i],expected[i]);
        };

        session.markSaved();
        const auto revision=session.revision();
        QVERIFY(session.joinTracks({0,2},revision));
        QCOMPARE(session.revision(),revision+1);
        compareWorking(joined);
        QVERIFY(session.dirty() && !session.canRedo());
        QVERIFY(session.undo());
        QCOMPARE(session.revision(),revision+2);
        compareWorking(before);
        QVERIFY(!session.dirty() && session.canRedo());
        QVERIFY(session.redo());
        QCOMPARE(session.revision(),revision+3);
        compareWorking(joined);
        session.markSaved();
        QVERIFY(session.undo());
        compareWorking(before);
        QVERIFY(session.dirty() && session.canRedo());
        QVERIFY(session.redo());
        compareWorking(joined);
        QVERIFY(!session.dirty() && !session.canRedo());

        // 几何相同的新分支既不能复用已丢弃的保存点，也不应消耗新序号。
        QVERIFY(session.undo());
        QVERIFY(session.joinTracks({0,2},session.revision()));
        compareWorking(joined);
        QVERIFY(session.dirty() && !session.canRedo());
        QVERIFY(session.undo());
        compareWorking(before);
        QVERIFY(session.dirty() && session.canRedo());
        QVERIFY(session.redo());
        compareWorking(joined);
        QVERIFY(session.dirty() && !session.canRedo());
        QVERIFY(session.addTrack({600,300},{900,300},12,6,session.revision()));
        QCOMPARE(session.document()->tracks.constLast().identity,pt::TrackIdentity::created(before[3].identity.value+1));
    }

    void rejectedTrackJoinPreservesRedo_data() {
        QTest::addColumn<QByteArray>("bytes");
        QTest::addColumn<QList<qsizetype>>("indices");
        QTest::addColumn<bool>("stale");
        const auto board=[](const QByteArray& second="200 100 400 100 12 1 1",
                            const QByteArray& third="600 100 900 100 12 1 1",
                            const QByteArray& first="100 100 200 100 12 1 1") {
            return QByteArrayLiteral("PCB FILE 4\r\nFT\r\n")+first+"\r\nFT\r\n"+second+"\r\nFT\r\n"+third+"\r\nENDPCB\r\n";
        };
        const auto canonical=board();
        const QList<qsizetype> both{0,1};
        const auto selection=[&](const char* name, const QList<qsizetype>& indices, bool stale=false) {
            QTest::newRow(name) << canonical << indices << stale;
        };
        selection("空组",{});
        selection("仅一条",{0});
        selection("三条",{0,1,2});
        selection("重复下标",{0,0});
        selection("逆序下标",{1,0});
        selection("负下标",{-1,0});
        selection("下标越界",{0,3});
        selection("旧修订",both,true);
        const auto geometry=[&](const char* name, const QByteArray& bytes) {
            QTest::newRow(name) << bytes << both << false;
        };
        geometry("不相接",board("201 100 400 100 12 1 1"));
        geometry("零长",board("200 100 200 100 12 1 1"));
        geometry("不同层",board("200 100 400 100 12 6 1"));
        geometry("共端点但折角",board("200 100 400 110 12 1 1"));
        geometry("相交而非共端点",board("150 50 150 150 12 1 1"));
        geometry("共享两端",board("200 100 100 100 12 1 1"));
        geometry("共享一端但重叠",board("200 100 150 100 12 1 1"));
        // 大坐标下的两段向量叉积为 -1，仍不是严格共线。
        geometry("近似共线",board("0 -1 999999 999997 12 1 1","600 100 900 100 12 1 1",
                                  "-1000000 -1000000 0 -1 12 1 1"));
        geometry("同层第三条端点接触",board("200 100 400 100 12 1 1","220 151 200 100 12 1 1"));
        geometry("同层第三条内部穿过",board("200 100 400 100 12 1 1","160 70 260 145 12 1 1"));
        geometry("非规范线宽",board("200 100 400 100 10 1 1"));
        geometry("不支持的层",board("200 100 400 100 12 2 1","600 100 900 100 12 1 1","100 100 200 100 12 2 1"));
        auto lf=canonical; lf.replace("\r\n","\n");
        geometry("非规范换行",lf);
    }
    void rejectedTrackJoinPreservesRedo() {
        QFETCH(QByteArray,bytes);
        QFETCH(QList<qsizetype>,indices);
        QFETCH(bool,stale);
        const auto input=pt::LegacyPcbReader::parse(bytes); QVERIFY(input.succeeded());
        pt::BoardEditSession session; session.reset(input.document);
        QCOMPARE(session.document()->tracks.size(),3);
        QVERIFY(session.addTrack({600,300},{900,300},12,6,session.revision()));
        const auto saved=session.document()->tracks.constLast();
        const auto savedRevision=session.revision();
        session.markSaved();
        QVERIFY(session.undo());
        const auto current=session.document();
        const auto revision=session.revision();
        QVERIFY(!session.joinTracks(indices,stale ? savedRevision : revision));
        QCOMPARE(session.document(),current);
        QCOMPARE(session.revision(),revision);
        QVERIFY(session.dirty() && !session.canUndo() && session.canRedo());
        QVERIFY(session.redo());
        QCOMPARE(session.revision(),revision+1);
        QVERIFY(!session.dirty() && session.canUndo() && !session.canRedo());
        QCOMPARE(session.document()->tracks.size(),4);
        compareTrack(session.document()->tracks.constLast(),saved);
        QVERIFY(session.addTrack({600,350},{900,350},12,6,session.revision()));
        QCOMPARE(session.document()->tracks.constLast().identity,pt::TrackIdentity::created(saved.identity.value+1));
    }

    void blockMovePreservesIdentityAndAtomicHistory() {
        const auto input=pt::LegacyPcbReader::parse(endpointBoardBytes()); QVERIFY(input.succeeded());
        pt::BoardEditSession session; session.reset(input.document);
        const auto original=session.original()->tracks;
        QCOMPARE(original.size(),2);
        QCOMPARE(original[0].start,original[1].start);
        QCOMPARE(original[0].end,original[1].end);
        QCOMPARE(original[0].identity.kind,pt::TrackIdentity::Kind::Loaded);
        QVERIFY(original[0].identity!=original[1].identity);
        QVERIFY(session.addTrack({600,100},{900,100},12,6,session.revision()));
        const auto before=session.document()->tracks;
        QCOMPARE(before.size(),3);
        QCOMPARE(before[2].identity.kind,pt::TrackIdentity::Kind::Created);
        QVERIFY(before[2].identity.valid());

        const QList<qsizetype> indices{0,2};
        const QPointF delta(50,-25);
        auto moved=before;
        for (const auto index : indices) {
            moved[index].start+=delta;
            moved[index].end+=delta;
        }
        const auto compareWorking=[&](const QList<pt::Track>& expected) {
            QCOMPARE(session.document()->workingRevision,session.revision());
            const auto& tracks=session.document()->tracks;
            QCOMPARE(tracks.size(),expected.size());
            for (qsizetype i=0; i<tracks.size(); ++i) compareTrack(tracks[i],expected[i]);
        };

        const auto revision=session.revision();
        QVERIFY(session.moveTracks(indices,revision,delta));
        QCOMPARE(session.revision(),revision+1);
        QVERIFY(session.dirty() && session.canUndo() && !session.canRedo());
        compareWorking(moved);
        session.markSaved();
        QVERIFY(!session.dirty());
        QVERIFY(session.undo());
        QCOMPARE(session.revision(),revision+2);
        QVERIFY(session.dirty() && session.canRedo());
        compareWorking(before);
        QVERIFY(session.redo());
        QCOMPARE(session.revision(),revision+3);
        QVERIFY(!session.dirty() && !session.canRedo());
        compareWorking(moved);

        // 同一组几何重建为新分支后，不能把它误认作已丢弃的保存点。
        QVERIFY(session.undo());
        QVERIFY(session.moveTracks(indices,session.revision(),delta));
        QVERIFY(session.dirty() && !session.canRedo());
        compareWorking(moved);
        QVERIFY(session.undo());
        QVERIFY(session.dirty() && session.canRedo());
        compareWorking(before);
        QVERIFY(session.redo());
        QVERIFY(session.dirty() && !session.canRedo());
        compareWorking(moved);
        QCOMPARE(session.original()->tracks.size(),original.size());
        for (qsizetype i=0; i<original.size(); ++i) compareTrack(session.original()->tracks[i],original[i]);
    }

    void rejectedBlockMovePreservesRedo_data() {
        QTest::addColumn<QByteArray>("bytes");
        QTest::addColumn<QList<qsizetype>>("indices");
        QTest::addColumn<QPointF>("delta");
        QTest::addColumn<bool>("stale");
        const auto withSecondRecord=[](const QByteArray& fields) {
            return QByteArrayLiteral("PCB FILE 4\r\nFT\r\n100 100 400 500 12 1 1\r\nFT\r\n")
                + fields + "\r\nENDPCB\r\n";
        };
        const auto canonical=withSecondRecord("999990 100 999999 200 12 6 1");
        const QList<qsizetype> both{0,1};
        const auto reject=[&](const char* name, const QList<qsizetype>& indices, QPointF delta={1,1}, bool stale=false) {
            QTest::newRow(name) << canonical << indices << delta << stale;
        };
        reject("空组",{});
        reject("重复下标",{0,0});
        reject("逆序下标",{1,0});
        reject("负下标",{-1,0});
        reject("超出下标",{0,2});
        reject("旧修订",both,{1,1},true);
        reject("零位移",both,{0,0});
        reject("小数位移",both,{0,0.5});
        reject("非数位移",both,{std::numeric_limits<qreal>::quiet_NaN(),0});
        reject("无穷位移",both,{0,std::numeric_limits<qreal>::infinity()});
        reject("位移超限",both,{-2000001,0});
        // 第一条的两端及第二条的起点均有效，仅第二条的终点越界。
        reject("仅末条越界",both,{2,0});

        const auto rejectSource=[&](const char* name, const QByteArray& bytes) {
            QTest::newRow(name) << bytes << both << QPointF(1,1) << false;
        };
        auto lf=canonical; lf.replace("\r\n","\n");
        rejectSource("非规范换行",lf);
        rejectSource("非规范空格",withSecondRecord("100  100 400 500 12 6 1"));
        rejectSource("六字段",withSecondRecord("100 100 400 500 12 6"));
        rejectSource("非规范附加值",withSecondRecord("100 100 400 500 12 6 42"));
        rejectSource("非规范线宽",withSecondRecord("100 100 400 500 10 6 1"));
        rejectSource("非规范层",withSecondRecord("100 100 400 500 12 2 1"));
    }
    void rejectedBlockMovePreservesRedo() {
        QFETCH(QByteArray,bytes);
        QFETCH(QList<qsizetype>,indices);
        QFETCH(QPointF,delta);
        QFETCH(bool,stale);
        const auto input=pt::LegacyPcbReader::parse(bytes); QVERIFY(input.succeeded());
        pt::BoardEditSession session; session.reset(input.document);
        QCOMPARE(session.document()->tracks.size(),2);
        // 单线移动可在非规范来源上建立供核对的重做分支和保存点。
        QVERIFY(session.moveTrack({pt::PrimitiveKind::Track,0},session.revision(),{20,30}));
        const auto saved=session.document()->tracks;
        const auto staleRevision=session.revision();
        session.markSaved();
        QVERIFY(session.undo());
        QVERIFY(session.dirty() && !session.canUndo() && session.canRedo());
        const auto current=session.document();
        const auto before=current->tracks;
        const auto revision=session.revision();
        QVERIFY(revision!=staleRevision);
        QVERIFY(!session.moveTracks(indices,stale ? staleRevision : revision,delta));
        QCOMPARE(session.document(),current);
        QCOMPARE(session.revision(),revision);
        QCOMPARE(session.document()->workingRevision,revision);
        QVERIFY(session.dirty() && !session.canUndo() && session.canRedo());
        QCOMPARE(session.document()->tracks.size(),before.size());
        for (qsizetype i=0; i<before.size(); ++i) compareTrack(session.document()->tracks[i],before[i]);
        QVERIFY(session.redo());
        QCOMPARE(session.revision(),revision+1);
        QVERIFY(!session.dirty() && session.canUndo() && !session.canRedo());
        QCOMPARE(session.document()->tracks.size(),saved.size());
        for (qsizetype i=0; i<saved.size(); ++i) compareTrack(session.document()->tracks[i],saved[i]);
    }

    void blockDeleteAllSubsetsRestoreOriginalOrder() {
        const auto input = pt::LegacyPcbReader::parse(endpointBoardBytes());
        QVERIFY(input.succeeded());
        pt::BoardEditSession session;
        session.reset(input.document);
        for (int i = 0; i < 6; ++i)
            QVERIFY(session.addTrack({0,0}, {100,0}, 12, 6, session.revision()));
        const auto original = session.document()->tracks;
        QCOMPARE(original.size(), 8);
        session.markSaved();
        for (int mask = 1; mask < 256; ++mask) {
            QList<qsizetype> indices;
            auto expected = original;
            for (int i = 7; i >= 0; --i) {
                if (mask & (1 << i)) { indices.prepend(i); expected.removeAt(i); }
            }
            QVERIFY(session.deleteTracks(indices, session.revision()));
            QCOMPARE(session.document()->tracks.size(), expected.size());
            for (qsizetype i = 0; i < expected.size(); ++i) compareTrack(session.document()->tracks[i], expected[i]);
            QVERIFY(session.undo());
            QVERIFY(!session.dirty());
            QCOMPARE(session.document()->tracks.size(), original.size());
            for (qsizetype i = 0; i < original.size(); ++i) compareTrack(session.document()->tracks[i], original[i]);
        }
    }

    void blockCopyAndDeletePreserveMixedIdentityAndAtomicHistory() {
        const auto input=pt::LegacyPcbReader::parse(endpointBoardBytes()); QVERIFY(input.succeeded());
        pt::BoardEditSession session; session.reset(input.document);
        QVERIFY(session.addTrack({600,100},{900,100},12,6,session.revision()));
        const auto before=session.document()->tracks;
        QCOMPARE(before.size(),3);
        QCOMPARE(before[0].identity.kind,pt::TrackIdentity::Kind::Loaded);
        QCOMPARE(before[2].identity.kind,pt::TrackIdentity::Kind::Created);
        QVERIFY(before[0].identity!=before[1].identity);
        const QList<qsizetype> mixed{0,2};
        const QPointF delta(50,-25);
        const auto expectedCopy=[&](quint64 sequence) {
            auto tracks=before;
            for (const auto index : mixed) {
                const auto& source=before[index];
                tracks.append(pt::Track{source.start+delta,source.end+delta,source.width,source.layer,
                    {},{},pt::TrackIdentity::created(sequence++)});
            }
            return tracks;
        };
        const auto compareWorking=[&](const QList<pt::Track>& expected) {
            QCOMPARE(session.document()->workingRevision,session.revision());
            const auto& tracks=session.document()->tracks;
            QCOMPARE(tracks.size(),expected.size());
            for (qsizetype i=0; i<tracks.size(); ++i) compareTrack(tracks[i],expected[i]);
        };

        auto revision=session.revision();
        QVERIFY(session.copyTracks(mixed,revision,delta));
        QCOMPARE(session.revision(),revision+1);
        const auto copied=expectedCopy(before[2].identity.value+1);
        compareWorking(copied);
        session.markSaved();
        QVERIFY(session.undo());
        QCOMPARE(session.revision(),revision+2);
        QVERIFY(session.dirty() && session.canRedo());
        compareWorking(before);
        QVERIFY(session.redo());
        QCOMPARE(session.revision(),revision+3);
        QVERIFY(!session.dirty() && !session.canRedo());
        compareWorking(copied);

        // 相同几何的新分支不能复用已丢弃的序号或保存点。
        QVERIFY(session.undo());
        revision=session.revision();
        QVERIFY(session.copyTracks(mixed,revision,delta));
        QCOMPARE(session.revision(),revision+1);
        QVERIFY(session.dirty() && !session.canRedo());
        const auto branched=expectedCopy(copied.constLast().identity.value+1);
        compareWorking(branched);

        revision=session.revision();
        QVERIFY(session.deleteTracks({1,4},revision));
        QCOMPARE(session.revision(),revision+1);
        const QList<pt::Track> kept{branched[0],branched[2],branched[3]};
        compareWorking(kept);
        session.markSaved();
        QVERIFY(session.undo());
        QCOMPARE(session.revision(),revision+2);
        QVERIFY(session.dirty() && session.canRedo());
        compareWorking(branched);
        QVERIFY(session.redo());
        QCOMPARE(session.revision(),revision+3);
        QVERIFY(!session.dirty() && !session.canRedo());
        compareWorking(kept);

        revision=session.revision();
        QVERIFY(session.deleteTracks({0,1,2},revision));
        QCOMPARE(session.revision(),revision+1);
        QVERIFY(session.dirty());
        compareWorking({});
        QVERIFY(session.undo());
        QVERIFY(!session.dirty() && session.canRedo());
        compareWorking(kept);
        QVERIFY(session.redo());
        QVERIFY(session.dirty() && !session.canRedo());
        compareWorking({});
    }

    void rejectedBlockCopyAndDeletePreserveRedoAndSequence_data() {
        QTest::addColumn<QByteArray>("bytes");
        QTest::addColumn<QList<qsizetype>>("indices");
        QTest::addColumn<QPointF>("delta");
        QTest::addColumn<bool>("stale");
        QTest::addColumn<bool>("copyOnly");
        const auto withSecondRecord=[](const QByteArray& fields) {
            return QByteArrayLiteral("PCB FILE 4\r\nFT\r\n100 100 400 500 12 1 1\r\nFT\r\n")
                + fields + "\r\nENDPCB\r\n";
        };
        const auto canonical=withSecondRecord("999990 100 999999 200 12 6 1");
        const QList<qsizetype> both{0,1};
        const auto reject=[&](const char* name, const QList<qsizetype>& indices, bool stale=false) {
            QTest::newRow(name) << canonical << indices << QPointF(1,0) << stale << false;
        };
        reject("空组",{});
        reject("重复下标",{0,0});
        reject("逆序下标",{1,0});
        reject("负下标",{-1,0});
        reject("末项下标越界",{0,2});
        reject("旧修订",both,true);
        auto lf=canonical; lf.replace("\r\n","\n");
        QTest::newRow("非规范换行") << lf << both << QPointF(1,0) << false << false;
        QTest::newRow("非规范附加值") << withSecondRecord("999990 100 999999 200 12 6 42")
            << both << QPointF(1,0) << false << false;
        QTest::newRow("零位移") << canonical << both << QPointF() << false << true;
        QTest::newRow("小数位移") << canonical << both << QPointF(0,0.5) << false << true;
        QTest::newRow("无穷位移") << canonical << both
            << QPointF(0,std::numeric_limits<qreal>::infinity()) << false << true;
        QTest::newRow("仅末项终点越界") << canonical << both << QPointF(2,0) << false << true;
        QTest::newRow("仅末项零长") << withSecondRecord("600 100 600 100 12 6 1")
            << both << QPointF(2,0) << false << true;
    }
    void rejectedBlockCopyAndDeletePreserveRedoAndSequence() {
        QFETCH(QByteArray,bytes);
        QFETCH(QList<qsizetype>,indices);
        QFETCH(QPointF,delta);
        QFETCH(bool,stale);
        QFETCH(bool,copyOnly);
        const auto input=pt::LegacyPcbReader::parse(bytes); QVERIFY(input.succeeded());
        pt::BoardEditSession session; session.reset(input.document);
        QCOMPARE(session.document()->tracks.size(),2);
        // 单线新增允许非规范来源，且为所有失败行预留可核对的重做和序号。
        QVERIFY(session.addTrack({600,300},{900,300},12,6,session.revision()));
        const auto saved=session.document()->tracks.constLast();
        const auto savedRevision=session.revision();
        session.markSaved();
        QVERIFY(session.undo());
        const auto current=session.document();
        const auto revision=session.revision();
        const auto requested=stale ? savedRevision : revision;
        const auto verifyUnchanged=[&] {
            QCOMPARE(session.document(),current);
            QCOMPARE(session.revision(),revision);
            QVERIFY(session.dirty() && !session.canUndo() && session.canRedo());
        };
        QVERIFY(!session.copyTracks(indices,requested,delta));
        verifyUnchanged();
        if (!copyOnly) {
            QVERIFY(!session.deleteTracks(indices,requested));
            verifyUnchanged();
        }
        QVERIFY(session.redo());
        QCOMPARE(session.revision(),revision+1);
        QVERIFY(!session.dirty() && !session.canRedo());
        QCOMPARE(session.document()->tracks.size(),3);
        compareTrack(session.document()->tracks.constLast(),saved);
        QVERIFY(session.addTrack({600,350},{900,350},12,6,session.revision()));
        QCOMPARE(session.document()->tracks.constLast().identity,pt::TrackIdentity::created(saved.identity.value+1));
    }

    void polylineIntersectionMatchesHalfMilSamples() {
        // 八方向整数段的交点一定落在半 mil 格上。采样新段时跳过与上一段共用的起点。
        QList<QPointF> steps;
        for (int dx = -1; dx <= 1; ++dx) for (int dy = -1; dy <= 1; ++dy) {
            if (!dx && !dy) continue;
            for (int length = 1; length <= 3; ++length) steps.append({qreal(dx*length), qreal(dy*length)});
        }
        const auto samples = [](QPointF start, QPointF delta) {
            QList<QPointF> points;
            const int n = int(2*qMax(qAbs(delta.x()), qAbs(delta.y())));
            for (int i = 1; i <= n; ++i) points.append(start + delta*i/n);
            return points;
        };
        int checked = 0;
        for (auto first : steps) for (auto second : steps) {
            QList<QPointF> seen{QPointF()};
            seen += samples({}, first);
            const auto middle = samples(first, second);
            if (seen.contains(middle.first())) continue;
            seen += middle;
            const QList<QPointF> prefix{{0,0}, first, first+second};
            for (auto third : steps) {
                bool contact = false;
                for (auto p : samples(prefix.last(), third)) if (seen.contains(p)) contact = true;
                QCOMPARE(pt::TrackCreationPolicy::polylinePointRejection(prefix, prefix.last()+third).isEmpty(), !contact);
                ++checked;
            }
        }
        QCOMPARE(checked, 12096);
    }

    void polylineSegmentLimitAndBranch() {
        const auto input = pt::LegacyPcbReader::parse(endpointBoardBytes());
        QVERIFY(input.succeeded());
        pt::BoardEditSession session;
        session.reset(input.document);
        QList<QPointF> points;
        for (int i = 0; i <= 257; ++i) points.append({qreal(i), 0});
        const auto before = session.document();
        QVERIFY(!session.addPolyline(points, 1, session.revision()));
        QCOMPARE(session.document(), before);
        points.removeLast();
        QVERIFY(session.addPolyline(points, 1, session.revision()));
        QCOMPARE(session.document()->tracks.size(), 258);
        QCOMPARE(session.document()->tracks.constLast().identity, pt::TrackIdentity::created(256));
        QVERIFY(session.deleteTracks({1, 3, 100, 257}, session.revision()));
        QVERIFY(session.undo());
        QVERIFY(session.undo());
        QCOMPARE(session.document()->tracks.size(), 2);
        QVERIFY(session.redo());
        QVERIFY(session.copyTracks({2, 257}, session.revision(), {2, 3}));
        QCOMPARE(session.document()->tracks.constLast().identity, pt::TrackIdentity::created(258));
        QVERIFY(!session.canRedo());
    }

    void polylineAppendsWithAtomicHistory_data() {
        QTest::addColumn<QList<QPointF>>("points");
        QTest::addColumn<int>("layer");
        // 允许同向共线接续，也允许接触、穿过同层旧线。
        QTest::newRow("同向共线与同层旧线")
            << QList<QPointF>{{100,100},{110,100},{120,100},{140,120},{140,160}} << 1;
        // 首尾两段包围盒重叠，但平行且不相触。
        QTest::newRow("极限内的平行斜段")
            << QList<QPointF>{{-1000000,-1000000},{1000000,1000000},{1000000,999999},{-999999,-1000000}} << 6;
        QTest::newRow("单段") << QList<QPointF>{{0,0},{0,1}} << 1;
    }
    void polylineAppendsWithAtomicHistory() {
        QFETCH(QList<QPointF>,points);
        QFETCH(int,layer);
        const auto input=pt::LegacyPcbReader::parse(endpointBoardBytes()); QVERIFY(input.succeeded());
        pt::BoardEditSession session; session.reset(input.document);
        const auto original=session.document()->tracks;
        const auto compareWorking=[&](const QList<pt::Track>& expected) {
            QCOMPARE(session.document()->workingRevision,session.revision());
            const auto& actual=session.document()->tracks;
            QCOMPARE(actual.size(),expected.size());
            for (qsizetype i=0; i<expected.size(); ++i) compareTrack(actual[i],expected[i]);
        };
        const auto withPolyline=[&](quint64 sequence) {
            auto expected=original;
            for (qsizetype i=1; i<points.size(); ++i)
                expected.append(pt::Track{points[i-1],points[i],12,layer,{}, {},pt::TrackIdentity::created(sequence++)});
            return expected;
        };

        const auto revision=session.revision();
        QVERIFY(session.addPolyline(points,layer,revision));
        QCOMPARE(session.revision(),revision+1);
        QVERIFY(session.dirty() && session.canUndo() && !session.canRedo());
        const auto first=withPolyline(1);
        compareWorking(first);
        session.markSaved();
        QVERIFY(!session.dirty());
        QVERIFY(session.undo());
        QCOMPARE(session.revision(),revision+2);
        QVERIFY(session.dirty() && !session.canUndo() && session.canRedo());
        compareWorking(original);
        QVERIFY(session.redo());
        QCOMPARE(session.revision(),revision+3);
        QVERIFY(!session.dirty() && session.canUndo() && !session.canRedo());
        compareWorking(first);

        // 用相同几何覆写重做分支，也不能恢复旧保存点或复用旧序号。
        QVERIFY(session.undo());
        QVERIFY(session.addPolyline(points,layer,session.revision()));
        QCOMPARE(session.revision(),revision+5);
        QVERIFY(session.dirty() && session.canUndo() && !session.canRedo());
        compareWorking(withPolyline(first.constLast().identity.value+1));
    }

    void rejectedPolylinePreservesRedoAndSequence_data() {
        QTest::addColumn<QByteArray>("bytes");
        QTest::addColumn<QList<QPointF>>("points");
        QTest::addColumn<int>("layer");
        QTest::addColumn<bool>("stale");
        const auto canonical=endpointBoardBytes();
        const QList<QPointF> valid{{0,0},{4,0},{4,4}};
        const auto reject=[&](const char* name, const QList<QPointF>& points, int layer=1, bool stale=false) {
            QTest::newRow(name) << canonical << points << layer << stale;
        };
        reject("非法层",valid,2);
        reject("旧修订",valid,6,true);
        reject("单点",{{0,0}});
        reject("末段零长",{{0,0},{4,0},{4,0}});
        reject("末段方向非法",{{0,0},{4,0},{6,1}});
        reject("小数端点",{{0,0},{4,0},{5.5,0}});
        reject("共线折返",{{0,0},{4,0},{2,0}});
        reject("半整数交叉",{{0,0},{3,3},{0,3},{3,0}});
        reject("非相邻端点触及段内",{{0,0},{6,0},{6,4},{2,4},{2,0}});
        reject("回到起点",{{0,0},{6,0},{6,4},{0,4},{0,0}});
        reject("大跨度交叉",{{-1000000,-1000000},{999999,999999},{-1000000,999999},{999999,-1000000}});
        reject("末端越界",{{999998,-1000000},{1000000,-1000000},{1000001,-999999}});
        auto lf=canonical; lf.replace("\r\n","\n");
        QTest::newRow("非规范换行") << lf << valid << 1 << false;
        auto extra=canonical; extra.replace("12 1 1\r\n","12 1 42\r\n");
        QTest::newRow("非规范附加值") << extra << valid << 6 << false;
    }
    void rejectedPolylinePreservesRedoAndSequence() {
        QFETCH(QByteArray,bytes);
        QFETCH(QList<QPointF>,points);
        QFETCH(int,layer);
        QFETCH(bool,stale);
        const auto input=pt::LegacyPcbReader::parse(bytes); QVERIFY(input.succeeded());
        pt::BoardEditSession session; session.reset(input.document);
        // 用单线新增为规范和非规范来源都建立保存点与可重做操作。
        QVERIFY(session.addTrack({600,300},{900,300},12,6,session.revision()));
        const auto saved=session.document()->tracks.constLast();
        const auto savedRevision=session.revision();
        session.markSaved();
        QVERIFY(session.undo());
        const auto current=session.document();
        const auto revision=session.revision();
        QVERIFY(!session.addPolyline(points,layer,stale ? savedRevision : revision));
        QCOMPARE(session.document(),current);
        QCOMPARE(session.revision(),revision);
        QVERIFY(session.dirty() && !session.canUndo() && session.canRedo());
        QVERIFY(session.redo());
        QCOMPARE(session.revision(),revision+1);
        QVERIFY(!session.dirty() && session.canUndo() && !session.canRedo());
        QCOMPARE(session.document()->tracks.size(),current->tracks.size()+1);
        compareTrack(session.document()->tracks.constLast(),saved);
        QVERIFY(session.addTrack({600,350},{900,350},12,6,session.revision()));
        QCOMPARE(session.document()->tracks.constLast().identity,pt::TrackIdentity::created(saved.identity.value+1));
    }

    void boundaryCoordinatesAndLargeBoardHistory() {
        auto board=std::make_shared<pt::BoardDocument>();
        board->tracks.fill({{0,0},{10,10},10,1},200000);
        for (qsizetype i=0; i<board->tracks.size(); ++i) {
            board->tracks[i].source.line = 2 + 2*i;
            board->tracks[i].identity = pt::TrackIdentity::loaded(board->tracks[i].source.line);
        }
        pt::BoardEditSession session; session.reset(board);
        QVERIFY(session.moveTrack({pt::PrimitiveKind::Track,0},session.revision(),{999990,-1000000}));
        QCOMPARE(session.document()->tracks[0].end,QPointF(1000000,-999990));
        std::weak_ptr<const pt::BoardDocument> expired=session.document();
        QVERIFY(session.undo()); QVERIFY(expired.expired());
        for (int i=0;i<16;++i) {
            expired=session.document();
            QVERIFY(session.moveTrack({pt::PrimitiveKind::Track,0},session.revision(),{1,0}));
            QVERIFY(expired.expired());
        }
        for (int i=0;i<16;++i) QVERIFY(session.undo());
        QVERIFY(!session.dirty()); QCOMPARE(board->tracks[0].start,QPointF());
        session.reset(board); QVERIFY(!session.canUndo()); QVERIFY(!session.canRedo());
    }

    void deepHistoryBranchDoesNotRecoverDiscardedSavePoint() {
        const auto original=pt::LegacyPcbReader::parse(boardBytes()).document;
        QVERIFY(original);
        pt::BoardEditSession session;
        session.reset(original);
        const pt::PrimitiveId track{pt::PrimitiveKind::Track,0};
        const auto base=session.revision();
        constexpr int depth=4096;
        for (int i=1;i<=depth;++i) {
            std::weak_ptr<const pt::BoardDocument> previous=session.document();
            QVERIFY(session.moveTrack(track,session.revision(),{1,0}));
            QVERIFY(previous.expired());
            if (i==depth/2) session.markSaved();
            QCOMPARE(session.dirty(),i!=depth/2);
        }
        for (int i=depth-1;i>=0;--i) {
            QVERIFY(session.undo());
            QCOMPARE(session.dirty(),i!=depth/2);
        }
        QVERIFY(!session.canUndo());
        for (int i=1;i<=depth;++i) {
            QVERIFY(session.redo());
            QCOMPARE(session.dirty(),i!=depth/2);
        }
        QCOMPARE(session.revision(),base+3*depth);
        session.markSaved();
        const auto saved=session.document();
        QVERIFY(session.undo());
        const auto before=session.document();
        QVERIFY(!session.moveTrack(track,saved->workingRevision,{1,0}));
        QCOMPARE(session.document(),before);
        QVERIFY(session.dirty() && session.canRedo());
        QVERIFY(session.moveTrack(track,session.revision(),{1,0}));
        QCOMPARE(session.document()->tracks.first().start,saved->tracks.first().start);
        QCOMPARE(session.document()->tracks.first().identity,saved->tracks.first().identity);
        QVERIFY(session.dirty() && !session.canRedo());
        const auto revision=session.revision();
        session.reset();
        QVERIFY(!session.document() && !session.canUndo() && !session.canRedo() && !session.dirty());
        session.reset(original);
        QVERIFY(!session.moveTrack(track,revision,{1,0}));
        QCOMPARE(session.document()->tracks.first().start,QPointF(100,100));
    }

    void boardKeyBindingsRespectMenus() {
        QTemporaryDir dir;
        const auto path=dir.filePath(QStringLiteral("keys.pcb"));
        QVERIFY(writeInput(path,boardBytes()));
        pt::MainWindow window; window.show(); QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.inspectFile(path));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        auto edit=[&](const QString& trigger,const QString& body) {
            QTimer::singleShot(0,&window,[&] {
                auto* dlg=window.findChild<QDialog*>("keyEditor"); QVERIFY(dlg);
                auto guard=qScopeGuard([dlg]{ if (dlg->isVisible()) dlg->reject(); });
                dlg->findChild<QLineEdit*>("legacyName")->setText(trigger);
                dlg->findChild<QLineEdit*>("legacyTrigger")->setText(trigger);
                dlg->findChild<QPlainTextEdit*>("legacyInput")->setPlainText(body);
                dlg->findChild<QPushButton*>("commitLegacy")->click();
            });
            window.findChild<QPushButton*>("boardKeyNew")->click();
        };
        QTimer::singleShot(0,&window,[&] {
            auto* dlg=window.findChild<QDialog*>("boardKeyDialog"); QVERIFY(dlg);
            auto guard=qScopeGuard([dlg]{ if (dlg->isVisible()) dlg->reject(); });
            edit("<F7>","<PGUP>\n<PGUP>");
            edit("<F8>","<PGUP>\n+");
            edit("<F6>","<PGDN>");
            auto* list=dlg->findChild<QListWidget*>("boardKeyList");
            QCOMPARE(list->count(),3);
            QVERIFY(list->item(0)->text().contains("可绑定"));
            QVERIFY(list->item(1)->text().contains("仅保留"));
            QVERIFY(list->item(2)->text().contains("占用"));
            dlg->accept();
        });
        action(window,"setup.keys")->trigger();
        window.activateWindow(); canvas->setFocus();
        QTRY_VERIFY(canvas->hasFocus());
        const auto revision=window.editSession().revision();
        const auto zoom=canvas->zoom();
        QTest::keyClick(canvas,Qt::Key_F7);
        QTRY_COMPARE(canvas->zoom(),zoom*1.25*1.25);
        QTest::keyClick(canvas,Qt::Key_F8);
        QTest::keyClick(canvas,Qt::Key_F6);
        QTRY_COMPARE(canvas->zoom(),zoom*1.25*1.25*1.25);
        QCOMPARE(window.editSession().revision(),revision);
    }

    void mainOptionsAndDeleteConfirmation() {
        QTemporaryDir dir; const auto path=dir.filePath(QStringLiteral("options.pcb"));
        QVERIFY(writeInput(path,"PCB FILE 4\r\nFT\r\n0 0 100 0 30 1\r\nFT\r\n0 200 100 200 12 1\r\nENDPCB\r\n"));
        pt::MainWindow window; window.show(); QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.inspectFile(path));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        const auto revision=window.editSession().revision();
        for (const bool commit : {false,true}) {
            QTimer::singleShot(0,&window,[&] {
                auto* dlg=window.findChild<QDialog*>("boardOptions"); QVERIFY(dlg);
                auto guard=qScopeGuard([dlg]{ if (dlg->isVisible()) dlg->reject(); });
                auto* draft=dlg->findChild<QCheckBox*>("draftTrack");
                auto* ask=dlg->findChild<QCheckBox*>("askDeleteTrack");
                QVERIFY(draft && ask && !draft->isChecked() && !ask->isChecked());
                draft->setChecked(true); ask->setChecked(true);
                if (commit) dlg->accept(); else dlg->reject();
            });
            action(window,"setup.options")->trigger();
            QCOMPARE(canvas->draftKinds().contains(pt::PrimitiveKind::Track),commit);
            QCOMPARE(window.editSession().revision(),revision);
        }
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0}));
        QTimer::singleShot(0,&window,[&] {
            auto* box=window.findChild<QMessageBox*>("trackDeleteConfirm"); QVERIFY(box);
            auto guard=qScopeGuard([box]{ if (box->isVisible()) box->reject(); });
            QCOMPARE(box->defaultButton(),box->button(QMessageBox::Cancel));
            QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,1}));
        });
        QVERIFY(!window.deleteSelectedTrack());
        QCOMPARE(window.editSession().revision(),revision);
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0}));
        QTimer::singleShot(0,&window,[&] {
            auto* box=window.findChild<QMessageBox*>("trackDeleteConfirm"); QVERIFY(box);
            box->button(QMessageBox::Yes)->click();
        });
        QVERIFY(window.deleteSelectedTrack());
        QCOMPARE(window.editSession().document()->tracks.first().width,12);
        action(window,"edit.undo")->trigger();
        QVERIFY(!window.editSession().dirty());
    }

    void onlyVisibleSelectedFreeTracksAreEditable() {
        QTemporaryDir dir; const auto path=dir.filePath(QStringLiteral("board.pcb")); QVERIFY(writeInput(path,boardBytes()));
        pt::MainWindow window; auto* canvas=window.findChild<pt::BoardCanvas*>();
        QVERIFY(!action(window,"move.track")->isEnabled()); QVERIFY(!window.deleteSelectedTrack());
        QVERIFY(window.inspectFile(path));
        QVERIFY(!action(window,"move.track")->isEnabled());
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,2}));
        QVERIFY(!action(window,"move.track")->isEnabled()); QVERIFY(!window.moveSelectedTrack({10,0}));
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Pad,0})); QVERIFY(!window.deleteSelectedTrack());
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0})); QVERIFY(action(window,"move.track")->isEnabled());
        canvas->setLayerVisible(1,false); QVERIFY(!action(window,"delete.track")->isEnabled());
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0}));
        QVERIFY(!window.deleteSelectedTrack()); QVERIFY(!action(window,"move.track")->isEnabled());
        canvas->setLayerVisible(1,true); QVERIFY(action(window,"move.track")->isEnabled());
        QVERIFY(window.moveSelectedTrack({20,30})); QVERIFY(!canvas->selection());
        QVERIFY(!window.deleteSelectedTrack());
        QVERIFY(!action(window,"file.save")->isEnabled()); QVERIFY(action(window,"file.save_as")->isEnabled());
        QFile file(path); QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(),boardBytes());
        QCOMPARE(window.editSession().original()->sha256,QString::fromLatin1(QCryptographicHash::hash(boardBytes(),QCryptographicHash::Sha256).toHex()));
        QVERIFY(window.windowTitle().contains(QStringLiteral("已修改")));
        action(window,"edit.undo")->trigger(); QVERIFY(!window.editSession().dirty());
        QVERIFY(!window.windowTitle().contains(QStringLiteral("已修改")));
    }

    void moveDialogCancelsValidatesAndProtectsTextFocus() {
        QTemporaryDir dir; const auto path=dir.filePath(QStringLiteral("board.pcb")); QVERIFY(writeInput(path,boardBytes()));
        pt::MainWindow window; window.show(); QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.inspectFile(path)); auto* canvas=window.findChild<pt::BoardCanvas*>();
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0}));
        const auto revision=window.editSession().revision();
        QTimer::singleShot(0,&window,[&] {
            auto* dialog=window.findChild<QDialog*>(QStringLiteral("moveTrackDialog")); QVERIFY(dialog);
            dialog->activateWindow(); QVERIFY(QTest::qWaitForWindowActive(dialog));
            auto guard=qScopeGuard([dialog] { if (dialog->isVisible()) dialog->reject(); });
            auto* dx=dialog->findChild<QLineEdit*>(QStringLiteral("moveDeltaX"));
            dx->setText(QStringLiteral("50")); dx->setFocus();
            QTRY_COMPARE(QApplication::focusWidget(),dx);
            QTest::keyClick(dx,Qt::Key_Escape);
        });
        action(window,"move.track")->trigger();
        QCOMPARE(window.editSession().revision(),revision); QVERIFY(!window.editSession().dirty()); QVERIFY(canvas->selection());
        QTimer::singleShot(0,&window,[&] {
            auto* dialog=window.findChild<QDialog*>(QStringLiteral("moveTrackDialog")); QVERIFY(dialog);
            dialog->activateWindow(); QVERIFY(QTest::qWaitForWindowActive(dialog));
            auto guard=qScopeGuard([dialog] { if (dialog->isVisible()) dialog->reject(); });
            auto* dx=dialog->findChild<QLineEdit*>(QStringLiteral("moveDeltaX"));
            dx->setFocus(); QTRY_COMPARE(QApplication::focusWidget(),dx);
            auto* buttons=dialog->findChild<QDialogButtonBox*>();
            for (const auto& invalid : {QStringLiteral("1.5"),QStringLiteral("nan"),QStringLiteral("inf"),QStringLiteral("2000001"),QStringLiteral("999999")}) {
                dx->setText(invalid); buttons->button(QDialogButtonBox::Ok)->click();
                QVERIFY(dialog->isVisible()); QCOMPARE(window.editSession().revision(),revision);
            }
            dx->setText(QStringLiteral("120")); dx->setFocus(); dx->selectAll();
            QTest::keyClick(dx,Qt::Key_Delete); QCOMPARE(dx->text(),QString());
            QTest::keyClicks(dx,"25"); QTest::keyClick(dx,Qt::Key_Z,Qt::ControlModifier);
            QCOMPARE(window.editSession().revision(),revision);
            dx->setText(QStringLiteral("0")); buttons->button(QDialogButtonBox::Ok)->click();
        });
        action(window,"move.track")->trigger();
        QCOMPARE(window.editSession().revision(),revision); QVERIFY(!window.editSession().canUndo());
        QTimer::singleShot(0,&window,[&] {
            auto* dialog=window.findChild<QDialog*>(QStringLiteral("moveTrackDialog")); QVERIFY(dialog);
            auto guard=qScopeGuard([dialog] { if (dialog->isVisible()) dialog->reject(); });
            dialog->findChild<QLineEdit*>(QStringLiteral("moveDeltaX"))->setText(QStringLiteral("25"));
            dialog->findChild<QLineEdit*>(QStringLiteral("moveDeltaY"))->setText(QStringLiteral("-50"));
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        action(window,"move.track")->trigger();
        QCOMPARE(canvas->document()->tracks[0].start,QPointF(125,50));
        action(window,"edit.undo")->trigger(); QVERIFY(!window.editSession().dirty());
    }

    void canvasShortcutsAndLegacyMenusShareHistoryWithoutStealingText() {
        QTemporaryDir dir; const auto path=dir.filePath(QStringLiteral("board.pcb")); QVERIFY(writeInput(path,boardBytes()));
        pt::MainWindow window; window.show(); window.activateWindow(); QVERIFY(QTest::qWaitForWindowActive(&window));
        QVERIFY(window.inspectFile(path)); auto* canvas=window.findChild<pt::BoardCanvas*>();
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0})); canvas->setFocus();
        QTRY_COMPARE(QApplication::focusWidget(),canvas);
        QTest::keyClick(canvas,Qt::Key_Delete); QCOMPARE(canvas->document()->tracks.size(),2);
        QTest::keyClick(canvas,Qt::Key_Z,Qt::ControlModifier); QCOMPARE(canvas->document()->tracks.size(),3); QVERIFY(!window.editSession().dirty());
        QTest::keyClick(canvas,Qt::Key_Y,Qt::ControlModifier); QCOMPARE(canvas->document()->tracks.size(),2);
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0}));
        QLineEdit edit(&window); edit.setGeometry(100,180,240,30); edit.show(); edit.raise(); edit.setFocus();
        edit.setText(QStringLiteral("123")); edit.selectAll();
        QTest::keyClick(&edit,Qt::Key_Delete); QCOMPARE(edit.text(),QString());
        QTest::keyClicks(&edit,"abc"); QTest::keyClick(&edit,Qt::Key_Z,Qt::ControlModifier);
        QTest::keyClick(&edit,Qt::Key_Y,Qt::ControlModifier); QCOMPARE(edit.text(),QStringLiteral("abc"));
        QCOMPARE(canvas->document()->tracks.size(),2);
        canvas->setFocus(); QTest::keyClick(canvas,Qt::Key_D);
        auto* menu=window.findChild<QMenu*>(QStringLiteral("menu.D")); QTRY_VERIFY(menu->isVisible());
        QTest::keyClick(menu,Qt::Key_T); QTRY_COMPARE(canvas->document()->tracks.size(),1);
        action(window,"edit.undo")->trigger(); action(window,"edit.undo")->trigger();
        QVERIFY(!window.editSession().dirty());
    }

    void failedOpenAndCancelledReplacementsPreserveHistory_data() {
        QTest::addColumn<bool>("asynchronous");
        QTest::newRow("direct")<<false; QTest::newRow("background")<<true;
    }
    void failedOpenAndCancelledReplacementsPreserveHistory() {
        QFETCH(bool,asynchronous);
        QTemporaryDir dir; const auto path=dir.filePath(QStringLiteral("first.pcb")); QVERIFY(writeInput(path,boardBytes()));
        const auto other=dir.filePath(QStringLiteral("other.pcb")); QVERIFY(writeInput(other,"PCB FILE 4\nENDPCB\n"));
        pt::MainWindow window; QVERIFY(window.inspectFile(path)); auto* canvas=window.findChild<pt::BoardCanvas*>();
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0})); QVERIFY(window.moveSelectedTrack({25,30}));
        const auto edited=window.editSession().document(); const auto revision=window.editSession().revision();
        QSignalSpy loaded(&window,&pt::MainWindow::boardLoadFinished);
        if (asynchronous) {
            window.requestOpenFile(dir.filePath(QStringLiteral("missing.pcb"))); QTRY_COMPARE(loaded.size(),1);
            QVERIFY(!loaded.at(0).at(0).toBool());
        } else QVERIFY(!window.inspectFile(dir.filePath(QStringLiteral("missing.pcb"))));
        QCOMPARE(window.editSession().document(),edited); QVERIFY(window.editSession().canUndo());
        answerDiscard(false);
        if (asynchronous) { window.requestOpenFile(other); QTRY_COMPARE(loaded.size(),2); QVERIFY(!loaded.at(1).at(0).toBool()); }
        else QVERIFY(!window.inspectFile(other));
        QCOMPARE(window.editSession().document(),edited); QCOMPARE(window.editSession().revision(),revision);
        QVERIFY(window.windowTitle().contains(QStringLiteral("first.pcb")));
        answerDiscard(true);
        if (asynchronous) { window.requestOpenFile(other); QTRY_COMPARE(loaded.size(),3); QVERIFY(loaded.at(2).at(0).toBool()); }
        else QVERIFY(window.inspectFile(other));
        QCOMPARE(canvas->document()->tracks.size(),0); QVERIFY(!window.editSession().dirty());
        QVERIFY(!window.editSession().canUndo()); QVERIFY(!window.editSession().canRedo());
    }

    void closeAndSystemCloseCancellationKeepsWorkAndRedo() {
        QTemporaryDir dir; const auto path=dir.filePath(QStringLiteral("board.pcb")); QVERIFY(writeInput(path,boardBytes()));
        pt::MainWindow window; window.show(); QVERIFY(QTest::qWaitForWindowExposed(&window)); QVERIFY(window.inspectFile(path));
        auto* canvas=window.findChild<pt::BoardCanvas*>(); QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0}));
        QVERIFY(window.moveSelectedTrack({10,20})); QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,1}));
        QVERIFY(window.deleteSelectedTrack()); action(window,"edit.undo")->trigger();
        const auto edited=window.editSession().document(); QVERIFY(window.editSession().canRedo());
        answerDiscard(false); action(window,"file.close")->trigger();
        QCOMPARE(window.editSession().document(),edited); QVERIFY(window.editSession().canRedo());
        answerDiscard(false); QVERIFY(!window.close()); QVERIFY(window.isVisible());
        QCOMPARE(window.editSession().document(),edited); QVERIFY(window.editSession().canRedo());
        answerDiscard(true); action(window,"file.close")->trigger();
        QVERIFY(!canvas->document()); QVERIFY(!window.editSession().canUndo()); QVERIFY(!window.editSession().canRedo());
        QVERIFY(window.inspectFile(path)); QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0}));
        QVERIFY(window.deleteSelectedTrack()); answerDiscard(true); QVERIFY(window.close());
    }

    void editInvalidatesSelectionMeasurementSnapAndPreservesView() {
        QTemporaryDir dir; const auto path=dir.filePath(QStringLiteral("board.pcb")); QVERIFY(writeInput(path,boardBytes()));
        pt::MainWindow window; window.show(); QVERIFY(QTest::qWaitForWindowExposed(&window)); QVERIFY(window.inspectFile(path));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        canvas->zoomIn(); canvas->centerOn({200,300}); canvas->setLayerVisible(6,false);
        canvas->setMeasurementSnapEnabled(true); canvas->setMeasurementMode(true);
        QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,canvas->boardToScreen({100,100}).toPoint());
        QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,canvas->boardToScreen({400,500}).toPoint());
        QVERIFY(canvas->measurement()); QVERIFY(canvas->measurement()->startAnchor);
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0}));
        const auto screen=canvas->boardToScreen({100,100}); const auto zoom=canvas->zoom();
        QVERIFY(window.moveSelectedTrack({100,0}));
        QVERIFY(!canvas->selection()); QCOMPARE(canvas->overlapCount(),0);
        QVERIFY(!canvas->measurement()); QVERIFY(!canvas->measurementStart()); QVERIFY(!canvas->snapPreview());
        QCOMPARE(canvas->boardToScreen({100,100}),screen); QCOMPARE(canvas->zoom(),zoom); QVERIFY(!canvas->layerVisible(6));
        QVERIFY(canvas->measurementSnapEnabled()); canvas->setMeasurementMode(true);
        QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,canvas->boardToScreen({200,100}).toPoint());
        QVERIFY(canvas->measurementStart()); QCOMPARE(*canvas->measurementStart(),QPointF(200,100));
        action(window,"edit.undo")->trigger(); QVERIFY(!canvas->measurementStart());
        QCOMPARE(canvas->boardToScreen({100,100}),screen); QVERIFY(!canvas->layerVisible(6));
        canvas->setMeasurementMode(true);
        QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,canvas->boardToScreen({100,100}).toPoint());
        QCOMPARE(*canvas->measurementStart(),QPointF(100,100));
        action(window,"edit.redo")->trigger(); QVERIFY(!canvas->measurementStart());
        action(window,"edit.undo")->trigger();
    }

    void explicitResetFitsEditedGeometry() {
        QTemporaryDir dir; const auto path=dir.filePath(QStringLiteral("board.pcb")); QVERIFY(writeInput(path,boardBytes()));
        pt::MainWindow window; window.show(); QVERIFY(QTest::qWaitForWindowExposed(&window)); QVERIFY(window.inspectFile(path));
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0}));
        const auto originalScreen=canvas->boardToScreen({100,100});
        QVERIFY(window.moveSelectedTrack({10000,10000}));
        QCOMPARE(canvas->boardToScreen({100,100}),originalScreen);
        QVERIFY(!canvas->rect().contains(canvas->boardToScreen({10100,10100}).toPoint()));
        action(window,"view.reset")->trigger();
        QVERIFY(canvas->rect().contains(canvas->boardToScreen({10100,10100}).toPoint()));
        const auto center=canvas->document()->bounds().center();
        QVERIFY((canvas->boardToScreen(center)-QPointF(canvas->rect().center())).manhattanLength()<1);
        action(window,"edit.undo")->trigger(); action(window,"view.reset")->trigger();
        QVERIFY((canvas->boardToScreen(canvas->document()->bounds().center())-QPointF(canvas->rect().center())).manhattanLength()<1);
    }

    void pendingOpenProtectsEditsMadeDuringReadAndDropsClosedResults() {
        QTemporaryDir dir; const auto path=dir.filePath(QStringLiteral("board.pcb")); QVERIFY(writeInput(path,boardBytes()));
        const auto other=dir.filePath(QStringLiteral("empty.pcb")); QVERIFY(writeInput(other,"PCB FILE 4\nENDPCB\n"));
        pt::MainWindow window; QVERIFY(window.inspectFile(path)); auto* canvas=window.findChild<pt::BoardCanvas*>();
        QSignalSpy loaded(&window,&pt::MainWindow::boardLoadFinished);
        window.requestOpenFile(other);
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0})); QVERIFY(window.deleteSelectedTrack());
        const auto edited=window.editSession().document(); answerDiscard(false);
        QTRY_COMPARE(loaded.size(),1); QVERIFY(!loaded.at(0).at(0).toBool());
        QVERIFY(window.statusBar()->currentMessage().contains(QStringLiteral("已取消替换板图")));
        QCOMPARE(window.editSession().document(),edited); QVERIFY(window.editSession().canUndo());
        window.requestOpenFile(other); answerDiscard(false); action(window,"file.close")->trigger();
        QTRY_VERIFY(action(window,"file.open")->isEnabled());
        QCOMPARE(loaded.size(),1); QCOMPARE(window.editSession().document(),edited); QVERIFY(window.editSession().canUndo());
        window.requestOpenFile(other); answerDiscard(true); action(window,"file.close")->trigger();
        QTRY_VERIFY(action(window,"file.open")->isEnabled());
        QTRY_VERIFY(window.findChildren<QFutureWatcherBase*>().isEmpty());
        QCOMPARE(loaded.size(),1); QVERIFY(!canvas->document()); QVERIFY(!window.editSession().canUndo());
    }

    void loadingStatusSurvivesCommandsAndIsAccessibleAsStatusBar() {
        QTemporaryDir dir; const auto input=dir.filePath(QStringLiteral("INPUT.PCB"));
        QVERIFY(writeInput(input,boardBytes()));
        ReadQueue queue; const auto gate=queue.block(); QVERIFY(gate->entered.tryAcquire(1,5000));
        pt::MainWindow window; QVERIFY(window.inspectFile(input));
        QSignalSpy loaded(&window,&pt::MainWindow::boardLoadFinished);
        window.requestOpenFile(input);
        const auto loading=window.statusBar()->currentMessage();
        QVERIFY(loading.contains(QStringLiteral("正在后台读取")));
        auto* accessible=QAccessible::queryAccessibleInterface(window.statusBar());
        QVERIFY(accessible); QCOMPARE(accessible->role(),QAccessible::StatusBar);
        QCOMPARE(accessible->text(QAccessible::Name),loading);
        for (const auto* command : {"view.redraw","view.zoom_in","view.grid"}) {
            action(window,command)->trigger();
            QCOMPARE(window.statusBar()->currentMessage(),loading);
            QCOMPARE(accessible->text(QAccessible::Name),loading);
        }
        QVERIFY(!action(window,"file.open")->isEnabled());
        QVERIFY(action(window,"file.close")->isEnabled());
        gate->release.release(); QTRY_COMPARE(loaded.size(),1);
        QVERIFY(loaded.front().front().toBool());
        QVERIFY(window.statusBar()->currentMessage().contains(QStringLiteral("已载入")));
        action(window,"view.redraw")->trigger();
        QCOMPARE(window.statusBar()->currentMessage(),QStringLiteral("命令：view.redraw"));
    }

    void startupNetlistFollowsItsBoardRequest_data() {
        QTest::addColumn<QString>("outcome");
        for (const auto* row : {"success", "read-failure", "abandoned", "same-path", "busy"})
            QTest::newRow(row) << QString::fromLatin1(row);
    }
    void startupNetlistFollowsItsBoardRequest() {
        QFETCH(QString, outcome);
        QTemporaryDir dir;
        const auto input = dir.filePath(QStringLiteral("A.PCB"));
        const auto other = dir.filePath(QStringLiteral("B.PCB"));
        const auto netlist = dir.filePath(QStringLiteral("A.NET"));
        QVERIFY(writeInput(input, boardBytes()));
        QVERIFY(writeInput(other, "PCB FILE 4\nENDPCB\n"));
        QVERIFY(writeInput(netlist, netBytes()));
        ReadQueue queue; const auto gate = queue.block(); QVERIFY(gate->entered.tryAcquire(1, 5000));
        pt::MainWindow window;
        auto* browser = window.findChild<pt::NetlistBrowser*>(); QVERIFY(browser);
        QSignalSpy boards(&window, &pt::MainWindow::boardLoadFinished);
        QSignalSpy networks(browser, &pt::NetlistBrowser::netlistLoaded);
        if (outcome == "busy") window.requestOpenFile(other);
        window.requestOpenFileWithNetlist(outcome == "read-failure" ? dir.filePath(QStringLiteral("MISSING.PCB")) : input, netlist);
        QVERIFY(!browser->netlist());
        if (outcome == "abandoned" || outcome == "same-path") {
            action(window, "file.close")->trigger();
            QVERIFY(action(window, "file.open")->isEnabled());
            window.requestOpenFile(outcome == "same-path" ? input : other);
        }
        gate->release.release();
        QTRY_COMPARE(boards.size(), 1);
        QCOMPARE(boards.front().front().toBool(), outcome != "read-failure");
        if (outcome == "success") {
            QTRY_COMPARE(networks.size(), 1); QVERIFY(networks.front().front().toBool());
            QVERIFY(browser->netlist()); QCOMPARE(browser->netlist()->filePath, netlist);
            QCOMPARE(window.editSession().original()->filePath, input);
        }
        if (outcome == "success" || outcome == "read-failure") {
            window.requestOpenFile(other); QTRY_COMPARE(boards.size(), 2);
            QVERIFY(boards.back().front().toBool());
        }
        // 等待线程池和所有原 watcher，避免把尚未送达的 NET 误认成没有请求。
        QTRY_VERIFY(window.findChildren<QFutureWatcherBase*>().isEmpty());
        QCOMPARE(networks.size(), outcome == "success" ? 1 : 0);
        QVERIFY(!browser->netlist());
        QCOMPARE(window.editSession().original()->filePath, outcome == "same-path" ? input : other);
    }

    void synchronousInspectionSupersedesPendingRead_data() {
        QTest::addColumn<bool>("valid");
        QTest::newRow("同步成功") << true;
        QTest::newRow("同步失败保留修改") << false;
    }
    void synchronousInspectionSupersedesPendingRead() {
        QFETCH(bool, valid);
        QTemporaryDir dir; const auto input = dir.filePath(QStringLiteral("INPUT.PCB"));
        const auto other = dir.filePath(QStringLiteral("OTHER.PCB"));
        QVERIFY(writeInput(input, boardBytes())); QVERIFY(writeInput(other, "PCB FILE 4\nENDPCB\n"));
        ReadQueue queue; const auto gate = queue.block(); QVERIFY(gate->entered.tryAcquire(1, 5000));
        pt::MainWindow window; QVERIFY(window.inspectFile(input));
        if (!valid) {
            QVERIFY(window.findChild<pt::BoardCanvas*>()->focusPrimitive({pt::PrimitiveKind::Track,0}));
            QVERIFY(window.moveSelectedTrack({10,20}));
        }
        const auto previous = window.editSession().document();
        QSignalSpy loaded(&window, &pt::MainWindow::boardLoadFinished);
        window.requestOpenFile(other);
        auto* watcher = window.findChild<QFutureWatcherBase*>(); QVERIFY(watcher);
        QSignalSpy finished(watcher, &QObject::destroyed);
        QCOMPARE(window.inspectFile(valid ? other : dir.filePath(QStringLiteral("MISSING.PCB"))), valid);
        QVERIFY(action(window, "file.open")->isEnabled());
        QVERIFY(window.saveAsFile(dir.filePath(QStringLiteral("SAVED.PCB"))));
        const auto current = window.editSession().document();
        if (!valid) QCOMPARE(current, previous);
        gate->release.release(); QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(loaded.size(), 0); QCOMPARE(window.editSession().document(), current);
        QVERIFY(action(window, "file.open")->isEnabled());
    }

    void staleCompletionCannotUnlockSuccessorRead() {
        QTemporaryDir dir; const auto input = dir.filePath(QStringLiteral("INPUT.PCB"));
        const auto other = dir.filePath(QStringLiteral("OTHER.PCB"));
        QVERIFY(writeInput(input, boardBytes())); QVERIFY(writeInput(other, "PCB FILE 4\nENDPCB\n"));
        ReadQueue queue; const auto firstGate = queue.block(); QVERIFY(firstGate->entered.tryAcquire(1, 5000));
        pt::MainWindow window; QVERIFY(window.inspectFile(input));
        QSignalSpy loaded(&window, &pt::MainWindow::boardLoadFinished);
        window.requestOpenFile(input);
        auto* watcher = window.findChild<QFutureWatcherBase*>(); QVERIFY(watcher);
        QSignalSpy firstFinished(watcher, &QObject::destroyed);
        const auto secondGate = queue.block();
        action(window, "file.close")->trigger();
        QVERIFY(!window.editSession().document());
        // 关闭后立即可重开；旧读取排在第二道闸门前，新读取排在其后。
        QVERIFY(action(window, "file.open")->isEnabled());
        QVERIFY(window.inspectFile(input));
        const auto current = window.editSession().document();
        window.requestOpenFile(other); QVERIFY(!action(window, "file.open")->isEnabled());
        firstGate->release.release(); QVERIFY(secondGate->entered.tryAcquire(1, 5000));
        QTRY_COMPARE(firstFinished.size(), 1);
        QCOMPARE(loaded.size(), 0); QCOMPARE(window.editSession().document(), current);
        QVERIFY(!action(window, "file.open")->isEnabled());
        QVERIFY(!action(window, "file.save_as")->isEnabled());
        QVERIFY(!window.beginTrackPlacement(10, 1));
        QVERIFY(!window.saveAsFile(dir.filePath(QStringLiteral("STALE.PCB"))));
        secondGate->release.release(); QTRY_COMPARE(loaded.size(), 1);
        QVERIFY(loaded.front().front().toBool());
        QCOMPARE(window.editSession().original()->filePath, other);
        QVERIFY(action(window, "file.open")->isEnabled());
    }

    void identicalBoardRequestsAfterMove_data() {
        QTest::addColumn<QString>("decision");
        QTest::newRow("放弃并换板") << QStringLiteral("replace");
        QTest::newRow("默认取消") << QStringLiteral("cancel");
        QTest::newRow("框内第三次读取使放弃失效") << QStringLiteral("stale");
    }

    void identicalBoardRequestsAfterMove() {
        QFETCH(QString, decision);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto a=dir.filePath("A.PCB"), b=dir.filePath("B.PCB"), c=dir.filePath("C.PCB");
        const auto net=dir.filePath("B.NET");
        // 三个输入内容相同，不能靠文件摘要识别当前请求或工作副本。
        for (const auto& path : {a,b,c}) QVERIFY(writeInput(path,boardBytes()));
        QVERIFY(writeInput(net,netBytes()));
        pt::MainWindow window;
        window.show(); window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        QVERIFY(window.inspectFile(a));
        const auto& session=window.editSession();
        const auto original=session.original();
        const auto initial=session.revision();
        auto* canvas=window.findChild<pt::BoardCanvas*>();
        auto* browser=window.findChild<pt::NetlistBrowser*>();
        QVERIFY(canvas && browser && !canvas->selection());
        QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,canvas->boardToScreen({750,100}).toPoint());
        const pt::PrimitiveId target{pt::PrimitiveKind::Track,1};
        QVERIFY(canvas->selection()==target);
        QSignalSpy moved(action(window,"move.track"),&QAction::triggered);
        QTest::keyClick(canvas,Qt::Key_M);
        auto* menu=window.findChild<QMenu*>("menu.M");
        QVERIFY(menu);
        QTRY_COMPARE(QApplication::activePopupWidget(),menu);
        QTimer::singleShot(0,&window,[&] {
            auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            auto close=qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
            QCOMPARE(dialog->objectName(),QStringLiteral("moveTrackDialog"));
            auto* x=dialog->findChild<QLineEdit*>("moveDeltaX");
            auto* y=dialog->findChild<QLineEdit*>("moveDeltaY");
            auto* buttons=dialog->findChild<QDialogButtonBox*>();
            QVERIFY(x && y && buttons && buttons->button(QDialogButtonBox::Ok));
            QTRY_COMPARE(QApplication::focusWidget(),x);
            x->selectAll(); QTest::keyClicks(x,"20");
            QTest::keyClick(x,Qt::Key_Tab);
            QCOMPARE(QApplication::focusWidget(),y);
            y->selectAll(); QTest::keyClicks(y,"15");
            buttons->button(QDialogButtonBox::Ok)->click();
            QCOMPARE(dialog->result(),QDialog::Accepted);
        });
        QTest::keyClick(menu,Qt::Key_T);
        QCOMPARE(moved.size(),1);
        const auto edited=session.document();
        QCOMPARE(session.revision(),initial+1);
        QVERIFY(!canvas->selection() && session.dirty() && session.canUndo() && !session.canRedo());
        QCOMPARE(edited->tracks.size(),3);
        for (int i=0;i<3;++i) {
            const auto& before=original->tracks.at(i);
            const auto& after=edited->tracks.at(i);
            const auto delta=i==1 ? QPointF(20,15) : QPointF();
            QCOMPARE(after.start,before.start+delta);
            QCOMPARE(after.end,before.end+delta);
            QCOMPARE(after.identity,before.identity);
            QCOMPARE(after.extra,before.extra);
            QCOMPARE(after.layer,before.layer);
            QCOMPARE(after.width,before.width);
        }
        QSignalSpy boards(&window,&pt::MainWindow::boardLoadFinished);
        QSignalSpy networks(browser,&pt::NetlistBrowser::netlistLoaded);
        QStringList events;
        QTimer timer;
        connect(&timer,&QTimer::timeout,&window,[&] {
            auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (!box) return;
            auto close=qScopeGuard([&] { if (box->isVisible()) box->reject(); });
            QVERIFY2(events.isEmpty(),qPrintable(events.join(',')));
            events << "discard";
            QCOMPARE(box->objectName(),QStringLiteral("discardChangesDialog"));
            QCOMPARE(box->parentWidget(),&window);
            QVERIFY(box->defaultButton() && box->buttonRole(box->defaultButton())==QMessageBox::RejectRole);
            connect(box,&QObject::destroyed,&timer,[&] { events << "closed"; });
            if (decision=="stale") {
                QVERIFY(!window.inspectFile(c));
                QCOMPARE(QApplication::activeModalWidget(),box);
                QCOMPARE(window.findChildren<QMessageBox*>().size(),1);
            }
            QCOMPARE(session.original(),original);
            QCOMPARE(session.document(),edited);
            if (decision=="cancel") QTest::keyClick(box,Qt::Key_Return);
            else {
                QAbstractButton* discard=nullptr;
                for (auto* button : box->buttons())
                    if (box->buttonRole(button)==QMessageBox::DestructiveRole) discard=button;
                QVERIFY(discard && box->buttonRole(discard)==QMessageBox::DestructiveRole);
                discard->click();
                QCOMPARE(box->clickedButton(),discard);
            }
        });
        window.requestOpenFileWithNetlist(b,net);
        auto* watcher=window.findChild<QFutureWatcherBase*>(QString(),Qt::FindDirectChildrenOnly);
        QVERIFY(watcher);
        connect(watcher,&QFutureWatcherBase::finished,&timer,[&] { events << "finished"; });
        connect(watcher,&QObject::destroyed,&timer,[&] { events << "destroyed"; });
        // 实际主窗在外层事件循环中接收完成信号。仅用 processEvents 轮询时，
        // 零层投递的 deleteLater 可能在首个模态循环中直接销毁信号发送者。
        QEventLoop loop;
        connect(watcher,&QObject::destroyed,&loop,&QEventLoop::quit);
        QTimer::singleShot(5000,&loop,[&] {
            if (auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget())) dialog->reject();
            loop.exit(1);
        });
        timer.start(5);
        QCOMPARE(loop.exec(),0);
        timer.stop();
        QTRY_VERIFY(window.findChildren<QFutureWatcherBase*>().isEmpty());
        QCOMPARE(events.join(','),QStringLiteral("discard,closed,finished,destroyed"));
        QCOMPARE(canvas->document(),session.document().get());
        QVERIFY(action(window,"file.open")->isEnabled());
        if (decision=="replace") {
            QCOMPARE(boards.size(),1); QVERIFY(boards.first().first().toBool());
            QCOMPARE(networks.size(),1); QVERIFY(networks.first().first().toBool());
            QVERIFY(browser->netlist()); QCOMPARE(browser->netlist()->filePath,net);
            QVERIFY(session.original()!=original);
            QCOMPARE(session.original()->filePath,b);
            QCOMPARE(session.document()->tracks.at(1).start,QPointF(600,100));
            QVERIFY(!session.dirty() && !session.canUndo() && !session.canRedo());
        } else {
            QCOMPARE(boards.size(),decision=="stale" ? 0 : 1);
            if (!boards.isEmpty()) QVERIFY(!boards.first().first().toBool());
            QVERIFY(networks.isEmpty() && !browser->netlist());
            QCOMPARE(session.original(),original); QCOMPARE(session.original()->filePath,a);
            QCOMPARE(session.document(),edited); QCOMPARE(session.revision(),initial+1);
            QVERIFY(session.dirty() && session.canUndo() && !session.canRedo());
            answerDiscard(false);
            QVERIFY(!window.close());
            QCOMPARE(session.document(),edited);
            action(window,"edit.undo")->trigger();
            QVERIFY(!session.dirty() && !session.canUndo() && session.canRedo());
        }
        QVERIFY(window.close());
        for (const auto& path : {a,b,c,net}) {
            QFile file(path); QVERIFY(file.open(QIODevice::ReadOnly));
            QCOMPARE(file.readAll(),path==net ? netBytes() : boardBytes());
        }
    }

    void invalidationInsideDiscardDialogCannotReplaceWork_data() {
        QTest::addColumn<QString>("operation");
        for (const auto* operation : {"inspect-failure", "inspect-success", "file-close", "system-close", "edit"})
            QTest::newRow(operation) << QString::fromLatin1(operation);
    }
    void invalidationInsideDiscardDialogCannotReplaceWork() {
        QFETCH(QString, operation);
        QTemporaryDir dir; const auto input = dir.filePath(QStringLiteral("INPUT.PCB"));
        const auto other = dir.filePath(QStringLiteral("OTHER.PCB"));
        QVERIFY(writeInput(input, boardBytes())); QVERIFY(writeInput(other, "PCB FILE 4\nENDPCB\n"));
        pt::MainWindow window; QVERIFY(window.inspectFile(input));
        QVERIFY(window.findChild<pt::BoardCanvas*>()->focusPrimitive({pt::PrimitiveKind::Track,0}));
        QVERIFY(window.moveSelectedTrack({10,20}));
        auto edited = window.editSession().document(); auto revision = window.editSession().revision();
        QSignalSpy loaded(&window, &pt::MainWindow::boardLoadFinished);
        bool handled = false, nested = false;
        QTimer timer; timer.setInterval(1);
        connect(&timer, &QTimer::timeout, &window, [&] {
            auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (!box || handled) return;
            handled = true; timer.stop();
            auto guard = qScopeGuard([box] { if (box->isVisible()) box->reject(); });
            // 旧实现会递归弹框；关闭它以便稳定报告断言失败，而不是挂起测试。
            QTimer::singleShot(0, &window, [&, box] {
                auto* inner = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
                if (inner && inner != box) { nested = true; inner->reject(); }
            });
            if (operation == "inspect-failure") QVERIFY(!window.inspectFile(dir.filePath(QStringLiteral("MISSING.PCB"))));
            else if (operation == "inspect-success") QVERIFY(!window.inspectFile(input));
            else if (operation == "file-close") action(window, "file.close")->trigger();
            else if (operation == "system-close") QVERIFY(!window.close());
            else {
                QVERIFY(window.findChild<pt::BoardCanvas*>()->focusPrimitive({pt::PrimitiveKind::Track,0}));
                QVERIFY(window.moveSelectedTrack({5,6}));
                edited = window.editSession().document(); revision = window.editSession().revision();
            }
            for (auto* button : box->buttons())
                if (box->buttonRole(button) == QMessageBox::DestructiveRole) { button->click(); return; }
        });
        QTimer::singleShot(5000, &timer, [&] {
            timer.stop(); if (auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget())) dialog->reject();
        });
        timer.start(); window.requestOpenFile(other);
        auto* watcher = window.findChild<QFutureWatcherBase*>(); QVERIFY(watcher);
        QSignalSpy finished(watcher, &QObject::destroyed);
        QTRY_COMPARE(finished.size(), 1);
        QVERIFY(handled); QVERIFY(!nested);
        QCOMPARE(window.editSession().document(), edited); QCOMPARE(window.editSession().revision(), revision);
        QVERIFY(window.editSession().dirty()); QVERIFY(window.editSession().canUndo());
        QCOMPARE(loaded.size(), operation == "edit" ? 1 : 0);
        if (operation == "edit") QVERIFY(!loaded.front().front().toBool());
        QVERIFY(action(window, "file.open")->isEnabled());
    }

    void cancelledCloseReleasesPendingRead_data() {
        QTest::addColumn<bool>("systemClose");
        QTest::newRow("关闭板图取消") << false;
        QTest::newRow("关闭窗口取消") << true;
    }
    void cancelledCloseReleasesPendingRead() {
        QFETCH(bool, systemClose);
        QTemporaryDir dir; const auto input = dir.filePath(QStringLiteral("INPUT.PCB"));
        QVERIFY(writeInput(input, boardBytes()));
        ReadQueue queue; const auto gate = queue.block(); QVERIFY(gate->entered.tryAcquire(1, 5000));
        pt::MainWindow window; QVERIFY(window.inspectFile(input));
        QVERIFY(window.findChild<pt::BoardCanvas*>()->focusPrimitive({pt::PrimitiveKind::Track,0}));
        QVERIFY(window.deleteSelectedTrack()); const auto edited = window.editSession().document();
        QSignalSpy loaded(&window, &pt::MainWindow::boardLoadFinished);
        window.requestOpenFile(input);
        auto* watcher = window.findChild<QFutureWatcherBase*>(); QVERIFY(watcher);
        QSignalSpy finished(watcher, &QObject::destroyed);
        answerDiscard(false);
        if (systemClose) QVERIFY(!window.close()); else action(window, "file.close")->trigger();
        QVERIFY(!window.statusBar()->currentMessage().contains(QStringLiteral("正在后台读取")));
        auto* accessible = QAccessible::queryAccessibleInterface(window.statusBar());
        QVERIFY(accessible); QCOMPARE(accessible->text(QAccessible::Name), window.statusBar()->currentMessage());
        QCOMPARE(window.editSession().document(), edited); QVERIFY(window.editSession().dirty());
        QVERIFY(action(window, "file.open")->isEnabled());
        QVERIFY(window.saveAsFile(dir.filePath(QStringLiteral("SAVED.PCB"))));
        const auto statusAfterSave = window.statusBar()->currentMessage();
        gate->release.release(); QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(loaded.size(), 0); QCOMPARE(window.editSession().document(), edited);
        QCOMPARE(window.statusBar()->currentMessage(), statusAfterSave);
    }

    void editsAndHistoryRemainConsistentDuringBlockedRead() {
        QTemporaryDir dir; const auto input = dir.filePath(QStringLiteral("INPUT.PCB"));
        QVERIFY(writeInput(input, boardBytes()));
        ReadQueue queue; const auto gate = queue.block(); QVERIFY(gate->entered.tryAcquire(1, 5000));
        pt::MainWindow window; QVERIFY(window.inspectFile(input));
        auto* canvas = window.findChild<pt::BoardCanvas*>();
        QSignalSpy loaded(&window, &pt::MainWindow::boardLoadFinished);
        window.requestOpenFile(dir.filePath(QStringLiteral("MISSING.PCB")));
        const auto loading = window.statusBar()->currentMessage();
        QVERIFY(loading.contains(QStringLiteral("正在后台读取")));
        auto* accessible = QAccessible::queryAccessibleInterface(window.statusBar());
        QVERIFY(accessible); QCOMPARE(accessible->role(), QAccessible::StatusBar);
        const auto preservesLoading = [&] {
            return window.statusBar()->currentMessage() == loading && accessible->text(QAccessible::Name) == loading;
        };
        auto* component = window.findChild<QPushButton*>(QStringLiteral("componentGo"));
        QVERIFY(component && component->isEnabled());
        component->click();
        QVERIFY(canvas->focusedComponent());
        QVERIFY2(preservesLoading(), "定位元件覆盖了加载提示");
        auto* browser = window.findChild<pt::NetlistBrowser*>();
        QVERIFY(browser);
        emit browser->primitiveActivated({pt::PrimitiveKind::Track,1});
        QVERIFY(canvas->selection() && canvas->selection()->index == 1);
        QVERIFY2(preservesLoading(), "定位未覆盖图元覆盖了加载提示");
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0}));
        QVERIFY(action(window, "move.track")->isEnabled()); QVERIFY(window.moveSelectedTrack({10,20}));
        QVERIFY2(preservesLoading(), "移线覆盖了加载提示");
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,1}));
        QVERIFY(action(window, "delete.track")->isEnabled()); action(window, "delete.track")->trigger();
        QCOMPARE(window.editSession().document()->tracks.size(), 2); // 自由走线一条与元件内部走线一条。
        QVERIFY2(preservesLoading(), "删线覆盖了加载提示");
        QVERIFY(action(window, "edit.undo")->isEnabled()); action(window, "edit.undo")->trigger();
        QVERIFY2(preservesLoading(), "撤销覆盖了加载提示");
        QVERIFY(window.editSession().canRedo()); QVERIFY(action(window, "edit.redo")->isEnabled());
        action(window, "edit.redo")->trigger(); QVERIFY2(preservesLoading(), "重做覆盖了加载提示");
        action(window, "edit.undo")->trigger();
        const auto edited = window.editSession().document(); const auto revision = window.editSession().revision();
        QVERIFY(!action(window, "file.save_as")->isEnabled());
        QVERIFY(!window.saveAsFile(dir.filePath(QStringLiteral("PENDING.PCB"))));
        gate->release.release(); QTRY_COMPARE(loaded.size(), 1); QVERIFY(!loaded.front().front().toBool());
        QVERIFY(window.statusBar()->currentMessage().contains(QStringLiteral("读取失败")));
        QCOMPARE(accessible->text(QAccessible::Name), window.statusBar()->currentMessage());
        QCOMPARE(window.editSession().document(), edited); QCOMPARE(window.editSession().revision(), revision);
        QVERIFY(window.editSession().dirty()); QVERIFY(window.editSession().canRedo());
        QVERIFY(action(window, "file.save_as")->isEnabled());
        action(window, "edit.undo")->trigger(); QVERIFY(!window.editSession().dirty());
        action(window, "edit.redo")->trigger(); QVERIFY(window.editSession().dirty());
    }

    void newCopperConclusionFollowsDeleteAndUndo() {
        QTemporaryDir dir; const auto path=dir.filePath(QStringLiteral("supported.pcb"));
        auto bytes=boardBytes(); bytes.replace("12 6 42\n","12 6\n"); QVERIFY(writeInput(path,bytes));
        const auto netPath=dir.filePath(QStringLiteral("board.net")); QVERIFY(writeInput(netPath,netBytes()));
        pt::MainWindow window; QVERIFY(window.inspectFile(path));
        auto* canvas=window.findChild<pt::BoardCanvas*>(); auto* browser=window.findChild<pt::NetlistBrowser*>();
        QVERIFY(browser->loadFile(netPath)); auto* details=browser->findChild<QPlainTextEdit*>(QStringLiteral("netlistDetails"));
        QSignalSpy finished(browser,&pt::NetlistBrowser::copperAnalysisFinished);
        browser->runCopperAnalysis(); QTRY_COMPARE(finished.size(),1);
        QVERIFY(details->toPlainText().contains(QStringLiteral("支持模型内已连接")));
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0})); QVERIFY(window.deleteSelectedTrack());
        QVERIFY(!details->toPlainText().contains(QStringLiteral("支持模型内已连接")));
        auto* status=browser->findChild<QLabel*>(QStringLiteral("netlistStatus"));
        QVERIFY(status && status->text().contains(QStringLiteral("请重新分析")));
        browser->runCopperAnalysis();
        QVERIFY(!status->text().contains(QStringLiteral("请重新分析")));
        QTRY_COMPARE(finished.size(),2);
        QVERIFY(!status->text().contains(QStringLiteral("旧铜层结论")));
        QVERIFY(details->toPlainText().contains(QStringLiteral("支持模型内仍分离")));
        action(window,"edit.undo")->trigger();
        QVERIFY(status->text().contains(QStringLiteral("请重新分析")));
        QVERIFY(!details->toPlainText().contains(QStringLiteral("支持模型内仍分离")));
        browser->runCopperAnalysis(); QTRY_COMPARE(finished.size(),3);
        QVERIFY(!status->text().contains(QStringLiteral("旧铜层结论")));
        QVERIFY(details->toPlainText().contains(QStringLiteral("支持模型内已连接")));
    }

    void editRebuildsNetMappingAndRejectsLateCopperAndNetReads() {
        QTemporaryDir dir; const auto path=dir.filePath(QStringLiteral("board.pcb")); QVERIFY(writeInput(path,boardBytes()));
        const auto netPath=dir.filePath(QStringLiteral("board.net")); QVERIFY(writeInput(netPath,netBytes()));
        pt::MainWindow window; QVERIFY(window.inspectFile(path)); auto* canvas=window.findChild<pt::BoardCanvas*>();
        auto* browser=window.findChild<pt::NetlistBrowser*>(); QVERIFY(browser->loadFile(netPath));
        const auto net=browser->netlist(); QCOMPARE(browser->mapping().resolved,2);
        auto* details=browser->findChild<QPlainTextEdit*>(QStringLiteral("netlistDetails"));
        auto* issues=browser->findChild<QListWidget*>(QStringLiteral("copperCoverageIssues"));
        QSignalSpy finished(browser,&pt::NetlistBrowser::copperAnalysisFinished);
        browser->runCopperAnalysis(); QTRY_COMPARE(finished.size(),1);
        QVERIFY(details->toPlainText().contains(QStringLiteral("当前工作文档修订"))); QVERIFY(issues->count()>0);
        browser->runCopperAnalysis(); QVERIFY(browser->copperAnalysisRunning());
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0})); QVERIFY(window.deleteSelectedTrack());
        QCOMPARE(browser->netlist(),net); QCOMPARE(browser->mapping().resolved,2); QCOMPARE(issues->count(),0);
        QVERIFY(!details->toPlainText().contains(QStringLiteral("当前工作文档修订")));
        QTRY_VERIFY(!browser->copperAnalysisRunning()); QCOMPARE(finished.size(),1);
        QVERIFY(!details->toPlainText().contains(QStringLiteral("当前工作文档修订")));
        browser->runCopperAnalysis(); QTRY_COMPARE(finished.size(),2);
        QVERIFY(details->toPlainText().contains(QStringLiteral("当前工作文档修订：%1").arg(window.editSession().document()->workingRevision)));
        action(window,"edit.undo")->trigger(); QCOMPARE(browser->netlist(),net);
        QVERIFY(!details->toPlainText().contains(QStringLiteral("当前工作文档修订")));
        QSignalSpy read(browser,&pt::NetlistBrowser::netlistLoaded);
        browser->requestFile(netPath);
        QVERIFY(canvas->focusPrimitive({pt::PrimitiveKind::Track,0})); QVERIFY(window.deleteSelectedTrack());
        QTRY_VERIFY(browser->findChild<QPushButton*>(QStringLiteral("netlistOpen"))->isEnabled());
        QCOMPARE(read.size(),0); QCOMPARE(browser->netlist(),net);
        QVERIFY(browser->findChild<QLabel*>(QStringLiteral("netlistStatus"))->text().contains(QStringLiteral("结果已放弃")));
        action(window,"edit.undo")->trigger();
    }
};
QTEST_MAIN(EditingTests)
#include "EditingTests.moc"

// 仅离屏观察 Qt 无障碍动作与模态框销毁的相对时序。没有 Windows 输入入口。
#include "FileDialogTestEnvironment.h"
#include "ui/BoardCanvas.h"
#include "ui/MainWindow.h"

#include <QAccessible>
#include <QAction>
#include <QCryptographicHash>
#include <QDialog>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QTimer>
#include <QtTest/QTest>

namespace {
constexpr auto Sha = "92f1a18c0a7cd84b847431be564a9229b685cee9a626acb2e86c3d3ff10490dd";

bool fixture() {
    QFileInfo info("A.PCB");
    QFile file(info.absoluteFilePath());
    return info.isFile() && !info.isSymLink() && !info.isJunction() && file.open(QIODevice::ReadOnly) &&
        file.size() == 207 && QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256).toHex() == Sha;
}

bool movedOnce(const pt::BoardDocument& before, const pt::BoardDocument& after) {
    if (before.tracks.size() != 3 || after.tracks.size() != 3 || before.sha256 != after.sha256 ||
        before.filePath != after.filePath || before.sourceBytes != after.sourceBytes ||
        before.tracks[1].start != QPointF(600,100) || before.tracks[1].end != QPointF(900,100) ||
        before.tracks[1].source.line != 4 || before.tracks[1].source.component >= 0 ||
        before.tracks[1].width != 12 || before.tracks[1].layer != 6 || before.tracks[1].extra != 42) return false;
    for (int i = 0; i < 3; ++i) {
        const auto& a = before.tracks[i];
        const auto& b = after.tracks[i];
        const auto delta = i == 1 ? QPointF(20,15) : QPointF();
        if (a.start + delta != b.start || a.end + delta != b.end || a.width != b.width || a.layer != b.layer ||
            a.extra != b.extra || a.identity != b.identity || a.source.line != b.source.line ||
            a.source.component != b.source.component || a.source.byteOffset != b.source.byteOffset) return false;
    }
    return true;
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 2 || QByteArray(argv[1]) != "--self-test" || qgetenv("QT_QPA_PLATFORM") != "offscreen") return 2;
    pt::test::FileDialogTestEnvironment env;
    if (!env.initialize(argc,argv) || QApplication::platformName() != "offscreen" ||
        QByteArray(qVersion()) != "6.12.0" || !fixture()) return 3;
    QFile log("commit.jsonl");
    if (!log.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return 4;
    pt::MainWindow window;
    window.show();
    auto* canvas = window.findChild<pt::BoardCanvas*>("boardCanvas");
    auto* action = window.findChild<QAction*>("move.track");
    if (!canvas || !action || !window.inspectFile(QFileInfo("A.PCB").absoluteFilePath()) ||
        !canvas->focusPrimitive({pt::PrimitiveKind::Track, 1}) || !action->isEnabled()) return 5;
    const auto& state = window.editSession();
    const auto original = state.original(), before = state.document();
    if (!original || !before || state.revision() != 2 || state.dirty() || state.canUndo() || state.canRedo()) return 6;

    QElapsedTimer clock;
    QPointer<QDialog> dialog;
    QPointer<QPushButton> button;
    int pressed = 0, released = 0, clicked = 0, accepted = 0, destroyed = 0, commands = 0;
    bool returned = false, failed = false;
    const auto record = [&](const char* tag) {
        const QJsonObject row{{"us", clock.nsecsElapsed()/1000}, {"event", tag},
            {"visible", dialog && dialog->isVisible()}, {"modal", dialog && QApplication::activeModalWidget() == dialog},
            {"down", button && button->isDown()}, {"revision", qint64(state.revision())},
            {"selected", bool(canvas->selection())}, {"dirty", state.dirty()}, {"undo", state.canUndo()},
            {"redo", state.canRedo()}, {"platform", QApplication::platformName()}};
        const auto line = QJsonDocument(row).toJson(QJsonDocument::Compact) + '\n';
        if (log.write(line) != line.size() || !log.flush()) failed = true;
    };
    QObject::connect(&window, &pt::MainWindow::commandInvoked, &window, [&](const QString& id) {
        if (id != "move.track" || ++commands != 1) failed = true;
    });
    QTimer watchdog;
    watchdog.setSingleShot(true);
    QObject::connect(&watchdog, &QTimer::timeout, &window, [&] {
        failed = true;
        if (dialog) dialog->reject();
    });
    watchdog.start(3000);
    QTimer::singleShot(0, &window, [&] {
        dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!dialog || dialog->parentWidget() != &window || dialog->objectName() != "moveTrackDialog") {
            failed = true;
            return;
        }
        const auto reject = [&] { failed = true; dialog->reject(); };
        auto* x = dialog->findChild<QLineEdit*>("moveDeltaX");
        auto* y = dialog->findChild<QLineEdit*>("moveDeltaY");
        auto* box = dialog->findChild<QDialogButtonBox*>();
        if (!x || !y || !box || box->buttons().size() != 2 || x->text() != "0" || y->text() != "0") return reject();
        x->setFocus();
        x->setText("20");
        QTest::keyClick(x,Qt::Key_Tab);
        if (dialog->focusWidget() != y || x->text() != "20" || y->text() != "0") return reject();
        y->setText("15");
        button = box->button(QDialogButtonBox::Ok);
        auto* cancel = box->button(QDialogButtonBox::Cancel);
        if (!button || !cancel || button == cancel || button->text() != "移动" || cancel->text() != "取消" ||
            !button->isVisible() || !button->isEnabled() || dialog->focusWidget() != y || y->text() != "15") return reject();
        auto* iface = QAccessible::queryAccessibleInterface(button);
        auto* api = iface ? iface->actionInterface() : nullptr;
        const auto press = QAccessibleActionInterface::pressAction();
        if (!api || iface->role() != QAccessible::Button || iface->text(QAccessible::Name) != "移动" ||
            !api->actionNames().contains(press)) return reject();
        QObject::connect(button, &QPushButton::pressed, &window, [&] { ++pressed; record("pressed"); });
        QObject::connect(button, &QPushButton::released, &window, [&] { ++released; record("released"); });
        QObject::connect(button, &QPushButton::clicked, &window, [&] { ++clicked; record("clicked"); });
        QObject::connect(dialog, &QDialog::accepted, &window, [&] { ++accepted; record("accepted"); });
        QObject::connect(dialog, &QObject::destroyed, &window, [&] { ++destroyed; dialog.clear(); button.clear(); record("destroyed"); });
        // 不在返回和取样之间运行事件循环，不延长产品窗口寿命。
        clock.start();
        record("invoke");
        api->doAction(press);
        returned = true;
        record("return");
    });
    action->trigger();
    watchdog.stop();
    if (!returned) return 7;
    record("unwound");
    const auto after = state.document();
    if (failed || commands != 1 || pressed != 1 || released != 1 || clicked != 1 || accepted != 1 || destroyed != 1 ||
        dialog || QApplication::activeModalWidget() || !fixture() || state.original() != original || !after ||
        after == before || canvas->document() != after.get() || canvas->selection() || state.revision() != 3 ||
        !state.dirty() || !state.canUndo() || state.canRedo() || !movedOnce(*before,*after)) return 8;
    record("verified");
    return failed ? 9 : 0;
}

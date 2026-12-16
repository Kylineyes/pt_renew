// 仅在离屏副本上对照 Qt 的显式默认按钮、当前有效默认位和实际按键落点。不是 UIA 回执。
#include "FileDialogTestEnvironment.h"
#include "ui/BoardCanvas.h"
#include "ui/MainWindow.h"

#include <QAccessible>
#include <QAction>
#include <QFile>
#include <QMessageBox>
#include <QPushButton>
#include <QScopeGuard>
#include <QTimer>
#include <QtTest/QTest>
#include <cstdio>

namespace {
#define CHECK(expr) do { if (!(expr)) { qCritical() << "断言失败" << __LINE__ << #expr; return false; } } while (false)

bool observe(QMessageBox& box, QPushButton* cancel, QPushButton* discard) {
    CHECK(box.defaultButton() == cancel && box.escapeButton() == cancel);
    CHECK(box.buttonRole(cancel) == QMessageBox::RejectRole);
    CHECK(box.buttonRole(discard) == QMessageBox::DestructiveRole);
    CHECK(cancel->isDefault() != discard->isDefault());
    for (auto* button : {cancel, discard}) {
        auto* node = QAccessible::queryAccessibleInterface(button);
        CHECK(node && node->isValid() && node->object() == button && node->role() == QAccessible::Button);
        CHECK(node->text(QAccessible::Name) == button->text());
        const auto state = node->state();
        qInfo() << button->text() << "焦点" << button->hasFocus() << "默认" << button->isDefault()
                << "无障碍默认" << bool(state.defaultButton) << "无障碍焦点" << bool(state.focused);
        CHECK(!state.disabled && !state.invisible && !state.offscreen);
        CHECK(bool(state.defaultButton) == button->isDefault() && bool(state.focused) == button->hasFocus());
    }
    return true;
}

bool interact(QMessageBox& box, int tabs, Qt::Key key) {
    CHECK(box.objectName() == "discardChangesDialog" && box.buttons().size() == 2);
    auto* cancel = box.defaultButton();
    auto buttons = box.buttons();
    CHECK(cancel && buttons.removeOne(cancel) && cancel->text() == QStringLiteral("取消"));
    auto* discard = qobject_cast<QPushButton*>(buttons.first());
    CHECK(discard && discard->text() == QStringLiteral("放弃更改"));
    CHECK(cancel->hasFocus() && cancel->isDefault() && observe(box, cancel, discard));
    auto* focused = cancel;
    for (int i = 0; i < tabs; ++i) {
        QTest::keyClick(focused, Qt::Key_Tab);
        focused = focused == cancel ? discard : cancel;
        CHECK(focused->hasFocus() && focused->isDefault() && observe(box, cancel, discard));
    }
    QTest::keyClick(focused, key);
    return !box.isVisible() && box.clickedButton() == (key == Qt::Key_Return ? focused : cancel);
}

bool trial(int tabs, Qt::Key key) {
    qInfo() << "切换焦点次数" << tabs << "按键" << key;
    QTemporaryDir dir;
    CHECK(dir.isValid());
    QFile file(dir.filePath("A.PCB"));
    const QByteArray board = "PCB FILE 4\r\nFT\r\n100 100 400 500 10 1\r\nFT\r\n600 100 900 100 12 6 42\r\nENDPCB\r\n";
    CHECK(file.open(QIODevice::NewOnly | QIODevice::WriteOnly) && file.write(board) == board.size() && file.flush());
    file.close();
    pt::MainWindow window;
    window.show();
    CHECK(QTest::qWaitForWindowExposed(&window) && window.inspectFile(file.fileName()));
    auto* canvas = window.findChild<pt::BoardCanvas*>();
    auto* close = window.findChild<QAction*>("file.close");
    CHECK(close && close->isEnabled() && canvas && canvas->focusPrimitive({pt::PrimitiveKind::Track, 1}));
    CHECK(window.moveSelectedTrack({1, 0}));
    const auto& session = window.editSession();
    const auto before = session.document();
    const auto revision = session.revision();
    CHECK(before && session.dirty() && session.canUndo() && !session.canRedo());
    bool checked = false;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, &window, [&] {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (!box || box->parentWidget() != &window) return;
        poll.stop();
        auto cleanup = qScopeGuard([box] { if (box->isVisible()) box->reject(); });
        checked = interact(*box, tabs, key);
    });
    poll.start(20);
    QTimer::singleShot(5000, &window, [] { qFatal("离屏模态等待超时"); });
    close->trigger();
    CHECK(checked && !QApplication::activeModalWidget());
    if (tabs == 1 && key == Qt::Key_Return) {
        CHECK(!session.document() && !session.dirty() && !session.canUndo() && !session.canRedo());
    } else {
        CHECK(session.document() == before && session.revision() == revision && session.dirty());
        CHECK(session.canUndo() && !session.canRedo());
    }
    CHECK(file.open(QIODevice::ReadOnly) && file.readAll() == board);
    qInfo() << "工作副本保留" << bool(session.document()) << "原件一致";
    return true;
}
}

int main(int argc, char** argv) {
    if (argc != 1) return 2;
    qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString& message) {
        std::fprintf(stderr, "%s\n", message.toUtf8().constData());
    });
    qputenv("QT_QPA_PLATFORM", "offscreen");
    pt::test::FileDialogTestEnvironment environment;
    if (!environment.initialize(argc, argv) || QApplication::platformName() != "offscreen") return 2;
    qInfo() << "离屏平台" << qVersion();
    for (int tabs : {0, 1, 2})
        for (auto key : {Qt::Key_Escape, Qt::Key_Return})
            if (!trial(tabs, key)) return 1;
    return 0;
}

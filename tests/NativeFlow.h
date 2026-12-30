#pragma once

#include <QApplication>
#include <QCryptographicHash>
#include <QDialog>
#include <QFile>
#include <QMenu>
#include <QPointer>
#include <QTimer>
#include <QtTest/QTest>

namespace pt::test {
inline QByteArray boardDigest(const QByteArray& bytes) {
    return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex();
}

inline bool writeNew(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    return file.open(QIODevice::NewOnly | QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

inline QByteArray readBytes(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

inline bool focusCanvas(QWidget* canvas) {
    if (!canvas || QApplication::activePopupWidget() || QApplication::activeModalWidget()) return false;
    canvas->window()->activateWindow();
    canvas->setFocus();
    return QTest::qWaitFor([&] { return canvas->hasFocus(); });
}

inline bool openMenu(QWidget* canvas, QMenu* menu, Qt::Key key) {
    if (!menu || !focusCanvas(canvas)) return false;
    QTest::keyClick(canvas, key);
    return QTest::qWaitFor([&] { return QApplication::activePopupWidget() == menu && menu->isVisible(); });
}

// 菜单可能同步进入 exec，KEY 则可能排队。两种路径都只处理本次新弹出的框。
template<class Trigger, class Inspect>
bool withDialog(QWidget& owner, const char* name, Trigger trigger, Inspect inspect) {
    auto* previous = QApplication::activeModalWidget();
    // 带父对象的模态框也是顶层窗口；QWidget::isAncestorOf 不跨窗口。
    const auto current = [&]() -> QDialog* {
        auto* box = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!box || box == previous) return nullptr;
        for (auto* parent = box->parent(); parent; parent = parent->parent())
            if (parent == &owner) return box;
        return nullptr;
    };
    bool finished = false;
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, &timer, [&] {
        QPointer<QDialog> dialog = current();
        if (!dialog) return;
        timer.stop();
        if (dialog->objectName() == name) inspect(dialog.data());
        else QTest::qFail(qPrintable(QStringLiteral("未预期的对话框：") + dialog->objectName()), __FILE__, __LINE__);
        finished = !dialog || !dialog->isVisible();
        if (!finished) dialog->reject();
    });
    QTimer::singleShot(10000, &timer, [&] {
        if (auto* dialog = current()) {
            QTest::qFail(qPrintable(QStringLiteral("模态流程超时：") + dialog->objectName()), __FILE__, __LINE__);
            dialog->reject();
        }
    });
    timer.start(5);
    trigger();
    return QTest::qWaitFor([&] { return !timer.isActive(); }) && finished && !QTest::currentTestFailed();
}

template<class Inspect>
bool menuDialog(QWidget* canvas, Qt::Key menuKey, Qt::Key entry, const char* name, Inspect inspect) {
    if (!canvas) return false;
    auto* owner = canvas->window();
    auto* menu = owner->findChild<QMenu*>(QStringLiteral("menu.") + QChar(ushort(menuKey)));
    return openMenu(canvas, menu, menuKey)
        && withDialog(*owner, name, [&] { QTest::keyClick(menu, entry); }, inspect);
}

template<class Inspect>
bool keyDialog(QWidget* canvas, Qt::Key key, const char* name, Inspect inspect) {
    return focusCanvas(canvas)
        && withDialog(*canvas->window(), name, [&] { QTest::keyClick(canvas, key); }, inspect);
}
}

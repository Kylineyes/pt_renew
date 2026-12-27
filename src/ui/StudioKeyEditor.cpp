#include "ui/StudioKeyEditor.h"
#include "application/StudioMacros.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>

namespace pt {
namespace {
QString keyName(const QKeyEvent& e) {
    const int k = e.key();
    const auto mods = e.modifiers();
    if (k >= Qt::Key_F1 && k <= Qt::Key_F10) {
        QString prefix;
        if (mods == Qt::ControlModifier) prefix = "^";
        else if (mods == Qt::ShiftModifier) prefix = "SHIFT-";
        else if (mods == Qt::AltModifier) prefix = "ALT-";
        else if (mods) return {};
        return '<' + prefix + 'F' + QString::number(k-Qt::Key_F1+1) + '>';
    }
    if (mods == Qt::ControlModifier && k >= Qt::Key_A && k <= Qt::Key_Z) return QStringLiteral("<^") + QChar(k) + '>';
    if (mods && mods != Qt::ShiftModifier) return {};
    if (k == Qt::Key_Escape) return "<ESC>";
    if (k == Qt::Key_Enter || k == Qt::Key_Return) return "<ENTER>";
    if (k == Qt::Key_PageDown) return "<PGDN>";
    if (k == Qt::Key_PageUp) return "<PGUP>";
    if (k == Qt::Key_Home) return "<HOME>";
    if (k == Qt::Key_End) return "<END>";
    if (k >= Qt::Key_A && k <= Qt::Key_Z) return QString(QChar(k));
    if (e.text().size() == 1 && e.text().at(0).unicode() >= 32 && e.text().at(0).unicode() <= 126) return e.text();
    return {};
}
class KeyInput final : public QPlainTextEdit {
public:
    KeyInput(QLabel* message,QWidget* parent) : QPlainTextEdit(parent), info(message) {}
    void begin() {
        keys.clear();
        armed = true;
        setReadOnly(true);
        setFocus();
        info->setText(QStringLiteral("正在录制本输入区。Ctrl+End 结束；失焦停止，空录制保留原文。"));
    }
    void finish() {
        if (!armed) return;
        armed = false;
        setReadOnly(false);
        info->setText(QStringLiteral("已停止，本次录制 %1 键，确认后才更新定义。").arg(keys.size()));
    }
protected:
    bool event(QEvent* event) override {
        if (armed && event->type() == QEvent::FocusOut) finish();
        if (!armed || (event->type() != QEvent::ShortcutOverride && event->type() != QEvent::KeyPress))
            return QPlainTextEdit::event(event);
        auto* key = static_cast<QKeyEvent*>(event);
        if (key->key() == Qt::Key_F4 && key->modifiers() == Qt::AltModifier) return QPlainTextEdit::event(event);
        event->accept();
        if (event->type() == QEvent::ShortcutOverride || key->isAutoRepeat()) return true;
        if (key->key() == Qt::Key_End && key->modifiers() == Qt::ControlModifier) { finish(); return true; }
        if (key->key() == Qt::Key_Control || key->key() == Qt::Key_Shift || key->key() == Qt::Key_Alt) return true;
        const auto token = keyName(*key);
        if (token.isEmpty()) { info->setText(QStringLiteral("此键未收录；Ctrl+End 停止。")); return true; }
        if (keys.size() >= 100) { info->setText(QStringLiteral("已达 100 键上限，后续键不收录；Ctrl+End 停止。")); return true; }
        keys.append(token);
        setPlainText(keys.join('\n'));
        moveCursor(QTextCursor::End);
        info->setText(QStringLiteral("录制中 · %1 / 100 · Ctrl+End 结束").arg(keys.size()));
        return true;
    }
private:
    bool armed = false;
    QStringList keys;
    QLabel* info;
};
}

bool editLegacyKey(QWidget* parent, LegacyKeyTable& table, qsizetype index) {
    if (index < -1 || index >= table.entries().size()) return false;
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("keyEditor"));
    dialog.setWindowTitle(index < 0 ? QStringLiteral("新建原式宏") : QStringLiteral("编辑原式宏"));
    dialog.resize(530,450);
    auto* form = new QFormLayout(&dialog);
    auto* name = new QLineEdit(&dialog);
    auto* trigger = new QLineEdit(&dialog);
    name->setObjectName(QStringLiteral("legacyName"));
    trigger->setObjectName(QStringLiteral("legacyTrigger"));
    trigger->setPlaceholderText(QStringLiteral("如 <F7>、<SHIFT-F3>、<^L>"));
    form->addRow(QStringLiteral("名称"),name);
    form->addRow(QStringLiteral("触发键"),trigger);
    auto* record = new QPushButton(QStringLiteral("在下方录制区重新录入按键"),&dialog);
    record->setObjectName(QStringLiteral("recordLegacy"));
    record->setAutoDefault(false);
    form->addRow(record);
    auto* info = new QLabel(QStringLiteral("每行一个按键，可直接编辑。首个录入键替换旧内容。\n改键不改其它定义中的调用，应用前请核对展开结果。"),&dialog);
    info->setObjectName(QStringLiteral("legacyRecordStatus"));
    info->setTextFormat(Qt::PlainText);
    info->setWordWrap(true);
    auto* input = new KeyInput(info,&dialog);
    input->setObjectName(QStringLiteral("legacyInput"));
    form->addRow(input);
    form->addRow(info);
    if (index >= 0) {
        const auto& entry = table.entries().at(index);
        name->setText(entry.name);
        trigger->setText(entry.trigger);
        input->setPlainText(entry.tokens.join('\n'));
    }
    QObject::connect(record,&QPushButton::clicked,input,&KeyInput::begin);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    buttons->button(QDialogButtonBox::Ok)->setObjectName(QStringLiteral("commitLegacy"));
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确认定义"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    form->addRow(buttons);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,[&] {
        input->finish();
        const auto error = table.update(index,{name->text(),trigger->text(),input->toPlainText().split('\n')});
        if (!error.isEmpty()) info->setText(error);
        else dialog.accept();
    });
    return dialog.exec() == QDialog::Accepted;
}
}

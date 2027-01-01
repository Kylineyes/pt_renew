#include "ui/StudioKeyEditor.h"
#include "application/StudioMacros.h"
#include <QComboBox>
#include <QDialog>
#include <QListWidget>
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
    // 小键盘的位置标志不是数字或回车的组合键。只接受这两类，不能抹掉 Ctrl/Alt 等修饰。
    if (mods == Qt::KeypadModifier) {
        if (k >= Qt::Key_0 && k <= Qt::Key_9) return QString(QChar(k));
        if (k == Qt::Key_Enter || k == Qt::Key_Return) return "<ENTER>";
        return {};
    }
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
    if (e.text().size() == 1 && e.text().at(0).unicode() >= 32 && e.text().at(0).unicode() <= 126) return e.text();
    if (k >= Qt::Key_A && k <= Qt::Key_Z) return QString(QChar(k));
    return {};
}
class KeyInput final : public QPlainTextEdit {
public:
    KeyInput(QLabel* message,QWidget* parent) : QPlainTextEdit(parent), info(message) {
        connect(this,&QPlainTextEdit::textChanged,this,[this] { if (!armed) incomplete=false; });
    }
    void begin() {
        keys.clear();
        started=false;
        armed = true;
        setReadOnly(true);
        setFocus();
        info->setText(QStringLiteral("正在录制本输入区。Ctrl+End 结束；失焦停止，空录制保留原文。"));
    }
    void finish() {
        if (!armed) return;
        armed = false;
        setReadOnly(false);
        info->setText(incomplete ? QStringLiteral("录制有遗漏，请重新录制或手工修正后再确认。")
                                 : QStringLiteral("已停止，本次录制 %1 键，确认后才更新定义。").arg(keys.size()));
    }
    bool complete() const { return !incomplete; }
protected:
    bool event(QEvent* event) override {
        if (armed && event->type() == QEvent::FocusOut) finish();
        if (!armed || (event->type() != QEvent::ShortcutOverride && event->type() != QEvent::KeyPress))
            return QPlainTextEdit::event(event);
        auto* key = static_cast<QKeyEvent*>(event);
        if (key->key() == Qt::Key_F4 && key->modifiers() == Qt::AltModifier) return QPlainTextEdit::event(event);
        const auto token = keyName(*key);
        if (key->modifiers().testFlag(Qt::KeypadModifier) && key->modifiers()!=Qt::KeypadModifier && token.isEmpty()) {
            event->ignore();
            return false;
        }
        event->accept();
        if (event->type() == QEvent::ShortcutOverride || key->isAutoRepeat()) return true;
        if (key->key() == Qt::Key_End && key->modifiers() == Qt::ControlModifier) { finish(); return true; }
        if (key->key() == Qt::Key_Control || key->key() == Qt::Key_Shift || key->key() == Qt::Key_Alt) return true;
        // 不允许把漏录小键盘小数点后的 2.0 当作 20，也不接受超过上限的截断前缀。
        if (!started) { started=true; incomplete=false; }
        if (token.isEmpty() || keys.size() >= 100) {
            incomplete=true;
            info->setText(token.isEmpty() ? QStringLiteral("此键未收录，须修正定义。Ctrl+End 停止。")
                                          : QStringLiteral("超过 100 键，须修正定义。Ctrl+End 停止。"));
            return true;
        }
        keys.append(token);
        setPlainText(keys.join('\n'));
        moveCursor(QTextCursor::End);
        if (!incomplete) info->setText(QStringLiteral("录制中 · %1 / 100 · Ctrl+End 结束").arg(keys.size()));
        return true;
    }
private:
    bool armed = false, started = false, incomplete = false;
    QStringList keys;
    QLabel* info;
};
}

qsizetype selectLegacyKey(QWidget* parent, const LegacyKeyTable& source, LegacyKeyTable* destination) {
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("keySelection"));
    dialog.setWindowTitle(destination ? QStringLiteral("选取 KEY 定义和依赖") : QStringLiteral("查找 KEY 定义"));
    dialog.resize(530,320);
    auto* form=new QFormLayout(&dialog);
    auto* method=new QComboBox(&dialog);
    method->setObjectName(QStringLiteral("keyLookupMethod"));
    method->addItems({QStringLiteral("按名称"),QStringLiteral("按触发键")});
    form->addRow(QStringLiteral("查找方式"),method);
    auto* query=new QComboBox(&dialog);
    query->setObjectName(QStringLiteral("keyLookupValue"));
    query->setEditable(true);
    query->setInsertPolicy(QComboBox::NoInsert);
    query->setCompleter(nullptr);
    form->addRow(QStringLiteral("选择或输入完整值"),query);
    auto* info=new QLabel(&dialog);
    info->setTextFormat(Qt::PlainText);
    info->setObjectName(QStringLiteral("keyLookupStatus"));
    info->setWordWrap(true);
    form->addRow(info);
    auto* rows=new QListWidget(&dialog);
    rows->setObjectName(QStringLiteral("keyLookupRows"));
    form->addRow(destination ? QStringLiteral("将新增") : QStringLiteral("原始按键"),rows);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    auto* ok=buttons->button(QDialogButtonBox::Ok);
    ok->setObjectName(QStringLiteral("keyLookupAccept"));
    ok->setText(destination ? QStringLiteral("合并所列定义") : QStringLiteral("定位"));
    ok->setAutoDefault(false);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    form->addRow(buttons);
    LegacyKeyTable candidate;
    qsizetype selected=-1;
    const auto field=[&](const LegacyKey& key) { return method->currentIndex() ? key.trigger : key.name; };
    const auto preview=[&] {
        selected=-1;
        rows->clear();
        ok->setEnabled(false);
        info->setText(QStringLiteral("未找到完整匹配的定义，不区分大小写。"));
        for (qsizetype i=0; i<source.entries().size(); ++i) {
            const auto& entry=source.entries().at(i);
            if (field(entry).compare(query->currentText(),Qt::CaseInsensitive)!=0) continue;
            const auto title=entry.trigger+QStringLiteral(" · ")+entry.name;
            if (destination) {
                candidate=*destination;
                const auto error=candidate.mergeDefinition(source,i);
                if (!error.isEmpty()) { info->setText(title+QStringLiteral("：")+error); return; }
                for (auto j=destination->entries().size(); j<candidate.entries().size(); ++j) {
                    const auto& addition=candidate.entries().at(j);
                    rows->addItem(addition.trigger+QStringLiteral(" · ")+addition.name);
                    if (addition.trigger==entry.trigger) selected=j;
                }
                info->setText(title+QStringLiteral("：包含缺少的依赖，复用完全相同的定义。合并后仍需应用。"));
            } else {
                rows->addItems(entry.tokens);
                info->setText(title);
                selected=i;
            }
            ok->setEnabled(selected>=0);
            return;
        }
    };
    const auto reload=[&] {
        const QSignalBlocker blocker(query);
        query->clear();
        for (const auto& entry : source.entries()) query->addItem(field(entry));
        preview();
    };
    QObject::connect(method,&QComboBox::currentIndexChanged,&dialog,reload);
    QObject::connect(query,&QComboBox::currentTextChanged,&dialog,preview);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    reload();
    if (dialog.exec()!=QDialog::Accepted || selected<0) return -1;
    if (destination) *destination=std::move(candidate);
    return selected;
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
        if (!input->complete()) return;
        const auto error = table.update(index,{name->text(),trigger->text(),input->toPlainText().split('\n')});
        if (!error.isEmpty()) info->setText(error);
        else dialog.accept();
    });
    return dialog.exec() == QDialog::Accepted;
}
}

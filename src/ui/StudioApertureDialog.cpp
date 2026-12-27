#include "ui/StudioDialog.h"
#include "io/StudioApertures.h"
#include "io/NewFile.h"
#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>

namespace pt {
void StudioDialog::manageApertures(QWidget* parent) {
    class TableDialog final : public QDialog {
    public:
        using QDialog::QDialog;
        bool dirty = false;
        bool confirm() {
            if (!dirty) return true;
            QMessageBox question(QMessageBox::Warning,QStringLiteral("未保存的光圈表"),QStringLiteral("放弃已修改的光圈表副本？"),QMessageBox::Discard|QMessageBox::Cancel,this);
            question.button(QMessageBox::Discard)->setText(QStringLiteral("放弃"));
            question.button(QMessageBox::Cancel)->setText(QStringLiteral("取消"));
            question.setDefaultButton(QMessageBox::Cancel);
            return question.exec() == QMessageBox::Discard;
        }
        void reject() override { if (confirm()) QDialog::reject(); }
    } dialog(parent);
    dialog.setObjectName(QStringLiteral("apertureTable"));
    dialog.setWindowTitle(QStringLiteral("光圈表 · 编辑副本，单位 mil"));
    dialog.resize(660,500);
    auto* form = new QFormLayout(&dialog);
    auto* files = new QHBoxLayout;
    auto* edits = new QHBoxLayout;
    const auto command = [&](QHBoxLayout* row,const QString& id,const QString& label) {
        auto* button = new QPushButton(label,&dialog);
        button->setObjectName(id);
        button->setAutoDefault(false);
        row->addWidget(button);
        return button;
    };
    auto* open = command(files,"aptOpen",QStringLiteral("打开…"));
    auto* merge = command(files,"aptMerge",QStringLiteral("合并…"));
    auto* save = command(files,"aptSave",QStringLiteral("另存…"));
    auto* close = command(files,"aptClose",QStringLiteral("返回"));
    form->addRow(files);
    auto* list = new QListWidget(&dialog);
    list->setObjectName(QStringLiteral("aptList"));
    form->addRow(list);
    const auto field = [&](const QString& id,int low,int high) {
        auto* spin = new QSpinBox(&dialog);
        spin->setObjectName(id);
        spin->setRange(low,high);
        return spin;
    };
    auto* code = field("aptCode",10,999);
    code->setPrefix("D");
    auto* shape = new QComboBox(&dialog);
    shape->setObjectName(QStringLiteral("aptShape"));
    shape->addItems(Apertures::shapes());
    auto* x = field("aptX",1,50000);
    auto* y = field("aptY",1,50000);
    auto* hole = field("aptHole",0,49999);
    auto* use = new QComboBox(&dialog);
    use->setObjectName(QStringLiteral("aptUse"));
    use->addItems(Apertures::uses());
    form->addRow(QStringLiteral("光圈编号"),code);
    form->addRow(QStringLiteral("形状"),shape);
    form->addRow(QStringLiteral("X 尺寸"),x);
    form->addRow(QStringLiteral("Y 尺寸"),y);
    form->addRow(QStringLiteral("光圈开孔（不是机械钻孔）"),hole);
    form->addRow(QStringLiteral("用途"),use);
    auto* add = command(edits,"aptAdd",QStringLiteral("加入新项"));
    auto* replace = command(edits,"aptReplace",QStringLiteral("更新选中项"));
    auto* remove = command(edits,"aptRemove",QStringLiteral("删除选中项"));
    auto* clear = command(edits,"aptClear",QStringLiteral("清空"));
    auto* undo = command(edits,"aptUndo",QStringLiteral("撤销"));
    form->addRow(edits);
    auto* status = new QLabel(&dialog);
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    status->setObjectName(QStringLiteral("aptStatus"));
    form->addRow(status);
    form->addRow(new QLabel(QStringLiteral("填完字段后点加入或更新。仅保存表中项目，按编号规范化，不保留注释。\n不改变当前 Gerber 的嵌入光圈，特殊形状仅维护参数。"),&dialog));
    Apertures table;
    QList<Apertures> history;
    QByteArray saved;
    const auto selected = [&] { return list->currentItem() ? list->currentItem()->data(Qt::UserRole).toInt() : 0; };
    connect(list,&QListWidget::currentRowChanged,&dialog,[&] {
        if (!selected()) return;
        const auto value = table.entries().value(selected());
        code->setValue(selected()); shape->setCurrentText(value.shape);
        x->setValue(value.x); y->setValue(value.y); hole->setValue(value.hole); use->setCurrentText(value.use);
    });
    const auto redraw = [&](int focus) {
        list->clear();
        int current = 0;
        for (auto it = table.entries().cbegin(); it != table.entries().cend(); ++it) {
            if (it.key() == focus) current = list->count();
            auto* item = new QListWidgetItem(QStringLiteral("D%1 · %2 · %3 × %4 · 开孔 %5 · %6")
                .arg(it.key()).arg(it->shape).arg(it->x).arg(it->y).arg(it->hole).arg(it->use),list);
            item->setData(Qt::UserRole,it.key());
        }
        list->setCurrentRow(current);
        for (auto* button : {replace,remove,clear,save}) button->setEnabled(list->count() > 0);
        undo->setEnabled(!history.isEmpty());
        dialog.dirty = saved != table.encode();
        status->setText(QStringLiteral("光圈 %1 个 · %2").arg(list->count()).arg(dialog.dirty ? QStringLiteral("未保存") : QStringLiteral("未修改")));
    };
    const auto submit = [&](Apertures next,int focus) {
        if (history.size() == 100) history.removeFirst();
        history.append(table);
        table = std::move(next);
        redraw(focus);
    };
    for (auto* b : {add,replace}) connect(b,&QPushButton::clicked,&dialog,[&,b] {
        auto next = table;
        const auto reason = next.set(b == add ? 0 : selected(),code->value(),{shape->currentText(),x->value(),y->value(),hole->value(),use->currentText()});
        if (!reason.isEmpty()) { status->setText(reason); return; }
        submit(next,code->value());
    });
    connect(remove,&QPushButton::clicked,&dialog,[&] { auto next = table; next.remove(selected()); submit(next,0); });
    connect(clear,&QPushButton::clicked,&dialog,[&] { submit({},0); });
    connect(undo,&QPushButton::clicked,&dialog,[&] { if (!history.isEmpty()) { table = history.takeLast(); redraw(0); } });
    const auto filter = QStringLiteral("光圈表 (*.apt *.APT)");
    for (auto* b : {open,merge}) connect(b,&QPushButton::clicked,&dialog,[&,b] {
        QFile file(QFileDialog::getOpenFileName(&dialog,QStringLiteral("只读载入光圈表"),{},filter));
        if (file.fileName().isEmpty()) return;
        if (!file.open(QIODevice::ReadOnly)) { status->setText(file.errorString()); return; }
        auto next = table;
        const auto reason = next.read(file.read(Apertures::maxBytes+1),b == merge);
        if (file.error() != QFile::NoError) { status->setText(file.errorString()); return; }
        if (!reason.isEmpty()) { status->setText(reason); return; }
        if (b == merge) { submit(next,0); return; }
        if (!dialog.confirm()) return;
        table = next;
        history.clear();
        saved = table.encode();
        redraw(0);
    });
    connect(save,&QPushButton::clicked,&dialog,[&] {
        auto path = QFileDialog::getSaveFileName(&dialog,QStringLiteral("另存规范光圈表"),{},filter);
        if (path.isEmpty()) return;
        if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".apt");
        const auto bytes = table.encode();
        const auto reason = writeNewFile(path,QStringLiteral("apt"),bytes);
        if (!reason.isEmpty()) { status->setText(reason); return; }
        saved = bytes;
        dialog.dirty = false;
        status->setText(QStringLiteral("已另存光圈表：") + path);
    });
    connect(close,&QPushButton::clicked,&dialog,&QDialog::reject);
    redraw(0);
    dialog.exec();
}
}

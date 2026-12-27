#include "ui/StudioDialog.h"
#include "io/NewFile.h"
#include <QComboBox>
#include <QDialogButtonBox>
#include <QMessageBox>
#include <QSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QFile>
#include <QPushButton>

namespace pt {
namespace {
const QStringList kinds{QString(),QStringLiteral("圆形"),QStringLiteral("矩形"),QStringLiteral("八角"),
    QStringLiteral("圆角矩形"),QStringLiteral("十字定位"),QStringLiteral("莫尔定位")};

QString describePad(const LegacyPadType& p) {
    return QStringLiteral("%1 · %2 · 类别 %3 · %4 × %5 · 孔径 %6 mil")
        .arg(p.name,kinds.at(p.shape)).arg(p.type).arg(p.x).arg(p.y).arg(p.drill);
}

bool selectPadType(QWidget* parent, LegacyPadTable& table, const LegacyPadTable& incoming) {
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("padTypePicker"));
    dialog.setWindowTitle(QStringLiteral("按名称合并一个 PAD 定义"));
    auto* form=new QFormLayout(&dialog);
    auto* names=new QComboBox(&dialog);
    names->setObjectName(QStringLiteral("incomingPadName"));
    names->setEditable(true);
    names->setInsertPolicy(QComboBox::NoInsert);
    names->setCompleter(nullptr);
    for (const auto& pad : incoming.entries()) names->addItem(pad.name);
    form->addRow(QStringLiteral("源表名称"),names);
    auto* info=new QLabel(&dialog);
    info->setObjectName(QStringLiteral("incomingPadInfo"));
    info->setTextFormat(Qt::PlainText);
    info->setMinimumWidth(420);
    info->setWordWrap(true);
    form->addRow(info);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    auto* ok=buttons->button(QDialogButtonBox::Ok);
    ok->setObjectName(QStringLiteral("mergeOnePad"));
    ok->setText(QStringLiteral("追加此定义"));
    ok->setAutoDefault(false);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    form->addRow(buttons);
    LegacyPadTable candidate;
    const auto preview=[&] {
        candidate=table;
        const auto reason=candidate.mergeNamed(incoming,names->currentText());
        ok->setEnabled(reason.isEmpty());
        info->setText(reason.isEmpty() ? describePad(candidate.entries().last()) : reason);
    };
    QObject::connect(names,&QComboBox::currentTextChanged,&dialog,preview);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    preview();
    if (dialog.exec()!=QDialog::Accepted || !ok->isEnabled()) return false;
    table=std::move(candidate);
    return true;
}

bool editPadType(QWidget* parent, LegacyPadTable& table, int row) {
    if (row< -1 || row>=table.entries().size()) return false;
    const auto pad=row<0 ? LegacyPadType{{},1,1,80,80,30} : table.entries().at(row);
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("padTypeEditor"));
    dialog.setWindowTitle(row<0 ? QStringLiteral("新建 PAD 定义") : QStringLiteral("编辑 PAD 定义"));
    auto* form=new QFormLayout(&dialog);
    auto* title=new QLineEdit(pad.name,&dialog);
    title->setObjectName(QStringLiteral("padTypeName"));
    title->setPlaceholderText(QStringLiteral("1–16 个非空格 ASCII 字符"));
    form->addRow(QStringLiteral("名称"),title);
    auto* shape=new QComboBox(&dialog);
    shape->setObjectName(QStringLiteral("padTypeShape"));
    shape->addItems(kinds.mid(1));
    shape->setCurrentIndex(pad.shape-1);
    form->addRow(QStringLiteral("形状"),shape);
    auto* type=new QComboBox(&dialog);
    type->setObjectName(QStringLiteral("padTypeLayer"));
    type->addItems({QStringLiteral("通孔／定位"),QStringLiteral("贴片／边缘")});
    type->setCurrentIndex(pad.type-1);
    form->addRow(QStringLiteral("层类型"),type);
    const auto dimension=[&](const char* id,const QString& label,int min,int value) {
        auto* spin=new QSpinBox(&dialog);
        spin->setObjectName(QString::fromLatin1(id));
        spin->setRange(min,50000);
        spin->setValue(value);
        form->addRow(label,spin);
        return spin;
    };
    auto* x=dimension("padTypeX",QStringLiteral("X 尺寸 (mil)"),2,pad.x);
    auto* y=dimension("padTypeY",QStringLiteral("Y 尺寸 (mil)"),2,pad.y);
    auto* drill=dimension("padTypeDrill",QStringLiteral("孔径 (mil)"),0,pad.drill);
    auto* message=new QLabel(&dialog);
    message->setTextFormat(Qt::PlainText);
    message->setObjectName(QStringLiteral("padTypeError"));
    message->setWordWrap(true);
    form->addRow(new QLabel(QStringLiteral("通孔孔径须小于短边，贴片无孔。\n定位标记为等边无孔，仅可维护表记录。"),&dialog));
    form->addRow(message);
    const auto sync=[&] {
        const bool marker=shape->currentIndex()>=4;
        type->setEnabled(!marker);
        y->setEnabled(!marker);
        if (marker) { type->setCurrentIndex(0); y->setValue(x->value()); }
        drill->setEnabled(!marker && type->currentIndex()==0);
        if (!drill->isEnabled()) drill->setValue(0);
        message->clear();
    };
    QObject::connect(shape,&QComboBox::currentIndexChanged,&dialog,sync);
    QObject::connect(type,&QComboBox::currentIndexChanged,&dialog,sync);
    QObject::connect(x,&QSpinBox::valueChanged,&dialog,sync);
    sync();
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    buttons->button(QDialogButtonBox::Ok)->setObjectName(QStringLiteral("padTypeApply"));
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确认定义"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    form->addRow(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,[&] {
        LegacyPadType next{title->text(),shape->currentIndex()+1,type->currentIndex()+1,x->value(),y->value(),drill->value()};
        const auto error=row<0 ? table.add(next) : table.replace(row,next);
        if (error.isEmpty()) dialog.accept();
        else message->setText(error);
    });
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    return dialog.exec()==QDialog::Accepted;
}
}
bool StudioDialog::managePads(std::optional<StudioHole> selected) {
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("焊盘模板 · 当前窗口"));
    dialog.setObjectName(QStringLiteral("padProfiles"));
    auto* form = new QFormLayout(&dialog);
    auto* names = new QComboBox(&dialog);
    names->setObjectName(QStringLiteral("profiles"));
    auto* summary = new QLabel(&dialog);
    auto* message = new QLabel(&dialog);
    message->setTextFormat(Qt::PlainText);
    auto* name = new QLineEdit(&dialog);
    name->setObjectName(QStringLiteral("profileTitle"));
    auto* capture = new QPushButton(QStringLiteral("收录选中焊盘"),&dialog);
    capture->setObjectName(QStringLiteral("profileCapture"));
    capture->setEnabled(selected.has_value());
    if (!selected) name->setPlaceholderText(QStringLiteral("先在画布选中自由焊盘"));
    form->addRow(capture,name);
    auto* remove = new QPushButton(QStringLiteral("移除"),&dialog);
    remove->setObjectName(QStringLiteral("profileRemove"));
    form->addRow(remove,names);
    form->addRow(summary);
    auto* row = new QHBoxLayout;
    auto* load = new QPushButton(QStringLiteral("载入"),&dialog);
    auto* merge = new QPushButton(QStringLiteral("合并"),&dialog);
    auto* save = new QPushButton(QStringLiteral("另存模板集"),&dialog);
    load->setObjectName(QStringLiteral("profileLoad"));
    merge->setObjectName(QStringLiteral("profileMerge"));
    save->setObjectName(QStringLiteral("profileSave"));
    for (auto* b : {load,merge,save}) row->addWidget(b);
    form->addRow(row);
    form->addRow(message);
    auto* use = new QPushButton(QStringLiteral("使用模板"),&dialog);
    use->setObjectName(QStringLiteral("profileUse"));
    form->addRow(use);
    auto candidate = m_profiles;
    const auto describe = [&] {
        const auto it = candidate.entries().constFind(names->currentText());
        if (it==candidate.entries().cend()) { summary->clear(); return; }
        summary->setText(QStringLiteral("层 %1 · 形状 %2 · %3 × %4 mil · 孔径 %5 mil")
            .arg(it->layer).arg(it->shape).arg(it->diameter).arg(it->sizeY()).arg(it->drill));
    };
    const auto refreshList = [&](const QString& preferred) {
        names->clear(); names->addItems(candidate.entries().keys()); names->setCurrentText(preferred);
        for (auto* b : {remove,save,use}) b->setEnabled(names->count()>0);
        describe();
    };
    connect(names,&QComboBox::currentIndexChanged,&dialog,describe);
    connect(capture,&QPushButton::clicked,&dialog,[&] {
        if (!selected) return;
        const auto reason=candidate.add(name->text(),*selected);
        message->setText(reason);
        if (reason.isEmpty()) refreshList(name->text().trimmed());
    });
    connect(remove,&QPushButton::clicked,&dialog,[&] { candidate.remove(names->currentText()); refreshList({}); });
    const auto filter=QStringLiteral("PT Renew 焊盘模板 (*.ptpads)");
    for (auto* b : {load,merge}) connect(b,&QPushButton::clicked,&dialog,[&,b] {
        const auto path=QFileDialog::getOpenFileName(&dialog,b->text(),{},filter);
        if (path.isEmpty()) return;
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) { message->setText(file.errorString()); return; }
        const auto data=file.read(128*1024+1);
        if (file.error()!=QFile::NoError) { message->setText(file.errorString()); return; }
        const auto reason=candidate.read(data,b==merge);
        message->setText(reason);
        if (reason.isEmpty()) refreshList({});
    });
    connect(save,&QPushButton::clicked,&dialog,[&] {
        auto path=QFileDialog::getSaveFileName(&dialog,save->text(),{},filter);
        if (path.isEmpty()) return;
        if (QFileInfo(path).suffix().isEmpty()) path+=QStringLiteral(".ptpads");
        const auto error=writeNewFile(path,QStringLiteral("ptpads"),candidate.encode());
        message->setText(error.isEmpty()?QStringLiteral("已另存模板集。") : error);
    });
    auto* legacy = new QPushButton(QStringLiteral("原式 PAD 表…"),&dialog);
    legacy->setObjectName(QStringLiteral("profileLegacy"));
    form->addRow(legacy);
    connect(legacy,&QPushButton::clicked,&dialog,[&] {
        QDialog sheet(&dialog);
        sheet.setWindowTitle(QStringLiteral("PADMACROFILE · 临时副本"));
        sheet.setObjectName(QStringLiteral("legacyPadTable"));
        sheet.resize(640,440);
        auto* layout = new QFormLayout(&sheet);
        auto* actions = new QHBoxLayout;
        const auto button = [&](const QString& id, const QString& title) {
            auto* b = new QPushButton(title,&sheet);
            b->setAutoDefault(false);
            b->setObjectName(id);
            actions->addWidget(b);
            return b;
        };
        auto* read = button("legacyPadOpen",QStringLiteral("载入"));
        auto* combine = button("legacyPadMerge",QStringLiteral("合并整表"));
        auto* pick = button("legacyPadPick",QStringLiteral("按名称合并…"));
        auto* add = button("legacyPadAdd",QStringLiteral("加入当前模板"));
        auto* erase = button("legacyPadErase",QStringLiteral("移除"));
        auto* write = button("legacyPadSave",QStringLiteral("另存 PAD"));
        layout->addRow(actions);
        actions=new QHBoxLayout;
        auto* create=button("legacyPadNew",QStringLiteral("新建定义…"));
        auto* edit=button("legacyPadEdit",QStringLiteral("编辑选中…"));
        auto* clear=button("legacyPadClear",QStringLiteral("清空临时表…"));
        layout->addRow(actions);
        auto* source = new QLabel(&sheet);
        source->setTextFormat(Qt::PlainText);
        source->setWordWrap(true);
        layout->addRow(source);
        auto* list = new QListWidget(&sheet);
        list->setObjectName(QStringLiteral("legacyPadList"));
        layout->addRow(list);
        auto* side = new QComboBox(&sheet);
        side->setObjectName(QStringLiteral("legacyPadSide"));
        side->addItem(QStringLiteral("顶层贴片"),1);
        side->addItem(QStringLiteral("底层贴片"),6);
        if (m_layer->currentData().toInt() == 6) side->setCurrentIndex(1);
        layout->addRow(QStringLiteral("贴片导入面"),side);
        auto* info = new QLabel(&sheet);
        info->setTextFormat(Qt::PlainText);
        info->setWordWrap(true);
        info->setObjectName(QStringLiteral("legacyPadInfo"));
        layout->addRow(info);
        layout->addRow(new QLabel(QStringLiteral("定位标记及超过 400 mil 的尺寸只维护表记录。贴片写入 PAD 不区分面。\n关闭会丢弃临时表，请先另存。导入后需点“使用模板”应用。"),&sheet));
        auto* take = new QPushButton(QStringLiteral("导入选中项到当前模板集"),&sheet);
        take->setObjectName(QStringLiteral("legacyPadTake"));
        layout->addRow(take);
        LegacyPadTable table;
        const auto update = [&] {
            const auto index = list->currentRow();
            const bool valid = index >= 0 && index < table.entries().size();
            edit->setEnabled(valid);
            create->setEnabled(table.entries().size()<128);
            clear->setEnabled(!table.entries().isEmpty());
            erase->setEnabled(valid);
            write->setEnabled(!table.entries().isEmpty());
            take->setEnabled(false);
            side->setEnabled(false);
            if (!valid) { info->setText(QStringLiteral("载入 PAD 或加入当前选中的模板。")); return; }
            const auto& p = table.entries().at(index);
            const bool ok = p.shape <= 4 && p.x <= 400 && p.y <= 400;
            take->setEnabled(ok);
            side->setEnabled(ok && p.type == 2);
            info->setText(ok ? QStringLiteral("选中项可导入。") : QStringLiteral("选中项仅支持保留记录和另存。"));
        };
        const auto redraw = [&] {
            list->clear();
            for (const auto& p : table.entries()) list->addItem(describePad(p));
            list->setCurrentRow(0);
            update();
        };
        add->setEnabled(candidate.entries().contains(names->currentText()));
        connect(list,&QListWidget::currentRowChanged,&sheet,update);
        connect(add,&QPushButton::clicked,&sheet,[&] {
            const auto pin = candidate.entries().value(names->currentText());
            const auto reason = table.add({names->currentText(),pin.shape,pin.layer == 13 ? 1 : 2,pin.diameter,pin.sizeY(),pin.drill});
            if (!reason.isEmpty()) { info->setText(reason); return; }
            redraw();
            list->setCurrentRow(list->count()-1);
        });
        for (auto* b : {create,edit}) connect(b,&QPushButton::clicked,&sheet,[&,b] {
            const auto index=b==create ? -1 : list->currentRow();
            if (b==edit && index<0) return;
            if (!editPadType(&sheet,table,index)) return;
            redraw();
            list->setCurrentRow(index<0 ? list->count()-1 : index);
        });
        connect(clear,&QPushButton::clicked,&sheet,[&] {
            QMessageBox prompt(QMessageBox::Question,QStringLiteral("清空临时表"),
                QStringLiteral("移除临时表中的 %1 项定义？磁盘文件和当前模板集不变。").arg(list->count()),
                QMessageBox::Yes|QMessageBox::Cancel,&sheet);
            prompt.setDefaultButton(QMessageBox::Cancel);
            prompt.button(QMessageBox::Yes)->setText(QStringLiteral("清空临时表"));
            prompt.button(QMessageBox::Cancel)->setText(QStringLiteral("取消"));
            if (prompt.exec()!=QMessageBox::Yes) return;
            table={};
            source->clear();
            sheet.setWindowTitle(QStringLiteral("PADMACROFILE · 临时副本"));
            redraw();
        });
        connect(erase,&QPushButton::clicked,&sheet,[&] { table.remove(list->currentRow()); redraw(); });
        const auto mask = QStringLiteral("原式焊盘模板 (*.pad *.PAD)");
        for (auto* b : {read,combine,pick}) connect(b,&QPushButton::clicked,&sheet,[&,b] {
            QFile file(QFileDialog::getOpenFileName(&sheet,b->text(),{},mask));
            if (file.fileName().isEmpty()) return;
            if (!file.open(QIODevice::ReadOnly)) { info->setText(file.errorString()); return; }
            const auto bytes = file.read(128*1024+1);
            if (file.error() != QFile::NoError) { info->setText(file.errorString()); return; }
            LegacyPadTable incoming;
            const auto error = b==pick ? incoming.read(bytes,false) : table.read(bytes,b==combine);
            if (!error.isEmpty()) { info->setText(error); return; }
            if (b==pick && !selectPadType(&sheet,table,incoming)) return;
            redraw();
            if (b==pick) list->setCurrentRow(list->count()-1);
            sheet.setWindowTitle(QStringLiteral("PAD 临时表 · %1 %2 · %3 项")
                .arg(b->text(),QFileInfo(file).fileName()).arg(list->count()));
            source->setText(QStringLiteral("上次文件操作：") + sheet.windowTitle());
        });
        connect(write,&QPushButton::clicked,&sheet,[&] {
            auto path = QFileDialog::getSaveFileName(&sheet,write->text(),{},mask);
            if (path.isEmpty()) return;
            if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".pad");
            const auto error = writeNewFile(path,QStringLiteral("pad"),table.encode());
            info->setText(error.isEmpty() ? QStringLiteral("已另存 PAD。") : error);
        });
        connect(take,&QPushButton::clicked,&sheet,[&] {
            if (list->currentRow() < 0) return;
            const auto& p = table.entries().at(list->currentRow());
            const auto error = candidate.add(p.name,{{},p.x,p.drill,false,0,p.y,p.shape,p.type == 1 ? 13 : side->currentData().toInt()});
            if (!error.isEmpty()) { info->setText(error); return; }
            refreshList(p.name);
            sheet.accept();
        });
        redraw();
        sheet.exec();
    });
    connect(use,&QPushButton::clicked,&dialog,&QDialog::accept);
    refreshList(m_profileName);
    if (dialog.exec()!=QDialog::Accepted) return false;
    m_profiles=std::move(candidate);
    m_profileName=names->currentText();
    return true;
}
}

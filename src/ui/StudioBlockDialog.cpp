#include "ui/StudioDialog.h"
#include "io/NewFile.h"
#include "io/StudioCatalog.h"
#include "ui/BoardCanvas.h"
#include <QFile>
#include <QCheckBox>
#include <QLineEdit>
#include <QFileDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>

namespace pt {
void StudioDialog::repeatPlacement(int suggestedCount) {
    const auto object = m_session.lastPlacement();
    if (!object) { m_status->setText(QStringLiteral("请先放置一个可重复的对象。")); return; }
    const auto revision = m_session.revision();
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("repeatPlacement"));
    dialog.setWindowTitle(QStringLiteral("重复放置 · 累计偏移"));
    auto* form = new QFormLayout(&dialog);
    const QStringList labels{QStringLiteral("走线"),QStringLiteral("焊盘或过孔"),QStringLiteral("元件"),
                             QStringLiteral("矩形"),QStringLiteral("圆弧"),QStringLiteral("文字")};
    form->addRow(new QLabel(QStringLiteral("上次模板：") + labels.at(object->index()), &dialog));
    const auto input = [&](const char* name, const QString& label, int value, int low, int high) {
        auto* field = new QSpinBox(&dialog);
        field->setObjectName(QString::fromLatin1(name));
        field->setRange(low,high); field->setValue(value);
        form->addRow(label,field);
        return field;
    };
    auto* count = input("repeatCount",QStringLiteral("新增数量"),suggestedCount ? suggestedCount : m_repeatCount,1,1000);
    auto* x = input("repeatX",QStringLiteral("X 增量 (mil)"),m_repeatOffset.x(),-10000,10000);
    auto* y = input("repeatY",QStringLiteral("Y 增量 (mil)"),m_repeatOffset.y(),-10000,10000);
    auto* message = new QLabel(&dialog);
    form->addRow(message);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,&dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确认新增"));
    buttons->button(QDialogButtonBox::Ok)->setAutoDefault(false);
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    form->addRow(buttons);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&] {
        if (m_session.revision()!=revision) { dialog.reject(); return; }
        QString error;
        const QPoint delta(x->value(),y->value());
        if (!m_session.repeatPlacement(count->value(),delta,&error)) { message->setText(error); return; }
        m_repeatOffset=delta;
        m_repeatCount=count->value();
        dialog.accept();
    });
    if (dialog.exec()==QDialog::Accepted) { m_start.reset(); refresh(); }
}

void StudioDialog::insertBlockFile(QPoint anchor) {
    const auto revision = m_session.revision();
    const auto path = QFileDialog::getOpenFileName(this,QStringLiteral("插入块"),{},
        QStringLiteral("块文件 (*.ptblock *.pcb *.PCB);;独立块 (*.ptblock);;PCB FILE 4 (*.pcb *.PCB)"));
    if (path.isEmpty() || revision != m_session.revision()) return;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) { m_status->setText(file.errorString()); return; }
    const auto bytes = file.read(8*1024*1024+1);
    if (file.error() != QFile::NoError) { m_status->setText(file.errorString()); return; }
    QString error;
    if (QFileInfo(path).suffix().compare("pcb",Qt::CaseInsensitive) != 0) {
        if (m_session.insertBlock(bytes,anchor,&error)) refresh();
        else m_status->setText(error);
        return;
    }
    auto copy = m_session;
    if (!copy.insertPcbBlock(bytes,anchor,&error)) { m_status->setText(error); return; }
    const auto preview = copy.snapshot();
    if (!preview) { m_status->setText(QStringLiteral("PCB 块候选重读失败。")); return; }
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("pcbBlockPreview"));
    dialog.setWindowTitle(QStringLiteral("PCB FILE 4 块插入 · 预览整板"));
    auto* form = new QFormLayout(&dialog);
    auto* view = new BoardCanvas(&dialog);
    view->setMinimumSize(620,360);
    view->setDocument(preview);
    form->addRow(view);
    auto* notice = new QLabel(QStringLiteral("新增 %1 项 · 源坐标加 (%2, %3) mil。按独立项目规范转换，重新分配位号。\n显式零 FT 附加词转为缺省；不写回源板，不复制网络，不保证原版字节往返。")
        .arg(copy.document().itemCount()-m_session.document().itemCount()).arg(anchor.x()).arg(anchor.y()),&dialog);
    form->addRow(notice);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("整块插入"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    form->addRow(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if (dialog.exec() != QDialog::Accepted || revision != m_session.revision()) return;
    if (m_session.insertPcbBlock(bytes,anchor,&error)) refresh();
    else m_status->setText(error);
}

void StudioDialog::editBlock(QRectF area) {
    area = area.normalized();
    const auto revision = m_session.revision();
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("studioBlock"));
    dialog.setWindowTitle(QStringLiteral("块操作 · %1 × %2 mil").arg(area.width()).arg(area.height()));
    auto* form = new QFormLayout(&dialog);
    auto* action = new QComboBox(&dialog);
    action->setObjectName(QStringLiteral("blockAction"));
    action->addItems({QStringLiteral("移动框内"),QStringLiteral("复制框内"),QStringLiteral("删除框内"),QStringLiteral("删除框外")});
    form->addRow(QStringLiteral("操作"),action);
    auto* layers = new QComboBox(&dialog);
    layers->setObjectName(QStringLiteral("blockLayers"));
    layers->addItem(QStringLiteral("全部层（含元件、通孔及禁布区）"),0);
    layers->addItem(QStringLiteral("仅当前层及同侧丝印，不含元件与跨层对象"),m_layer->currentData());
    form->addRow(QStringLiteral("范围"),layers);
    const auto spin = [&](const char* name, QString label, int min, int max, int value) {
        auto* field = new QSpinBox(&dialog);
        field->setObjectName(QString::fromLatin1(name));
        field->setRange(min,max); field->setValue(value);
        form->addRow(label,field);
        return field;
    };
    auto* x = spin("blockX",QStringLiteral("X 偏移 (mil)"),-50000,50000,100);
    auto* y = spin("blockY",QStringLiteral("Y 偏移 (mil)"),-50000,50000,0);
    auto* count = spin("blockCount",QStringLiteral("新增副本数"),1,256,1);
    auto* summary = new QLabel(&dialog);
    summary->setObjectName(QStringLiteral("blockSummary"));
    form->addRow(summary);
    form->addRow(new QLabel(QStringLiteral("跨界对象不处理。整块移动不牵引框外走线。副本使用新位号，不复制网络。"), &dialog));
    auto* makeLib = new QPushButton(QStringLiteral("框内制成新 LIB…"),&dialog);
    makeLib->setObjectName(QStringLiteral("makeLibrary"));
    form->addRow(makeLib);
    connect(makeLib,&QPushButton::clicked,&dialog,[&] {
        QDialog options(&dialog);
        options.setWindowTitle(QStringLiteral("新建自定义封装库"));
        options.setObjectName(QStringLiteral("newCatalog"));
        auto* fields = new QFormLayout(&options);
        auto* name = new QLineEdit(&options);
        name->setObjectName(QStringLiteral("footprintName"));
        fields->addRow(QStringLiteral("封装名"),name);
        auto* numbering = new QCheckBox(QStringLiteral("按清单顺序从 1 自动编号"),&options);
        fields->addRow(numbering);
        auto* notice = new QLabel(QStringLiteral("提取全部层框内焊盘；线、弧及填充转为顶层丝印，不作为铜。"),&options);
        notice->setWordWrap(true);
        fields->addRow(notice);
        auto* error = new QLabel(&options);
        error->setTextFormat(Qt::PlainText);
        fields->addRow(error);
        auto* save = new QPushButton(QStringLiteral("确认转换并另存新库…"),&options);
        save->setObjectName(QStringLiteral("saveNewCatalog"));
        fields->addRow(save);
        connect(save,&QPushButton::clicked,&options,[&] {
            const auto output = footprintFromBlock(m_session.document(),area,name->text(),numbering->isChecked());
            if (!output.error.isEmpty()) { error->setText(output.error); return; }
            auto path = QFileDialog::getSaveFileName(&options,QStringLiteral("新建封装库"),{},QStringLiteral("封装库 (*.lib)"));
            if (path.isEmpty() || revision != m_session.revision()) return;
            if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".lib");
            const auto reason = writeNewFile(path,QStringLiteral("lib"),output.bytes);
            if (reason.isEmpty()) options.accept();
            else error->setText(reason);
        });
        if (options.exec()==QDialog::Accepted) dialog.accept();
    });
    auto* pcb = new QPushButton(QStringLiteral("另存框内 PCB 块…"),&dialog);
    pcb->setObjectName(QStringLiteral("exportPcbBlock"));
    form->addRow(pcb);
    connect(pcb,&QPushButton::clicked,&dialog,[&] {
        const auto bytes = m_session.document().pcbBlockBytes(area,layers->currentData().toInt());
        if (bytes.isEmpty()) { summary->setText(QStringLiteral("没有可完整导出的 PCB 块。")); return; }
        auto path = QFileDialog::getSaveFileName(&dialog,QStringLiteral("新建 PCB FILE 4 图元块（无板框）"),{},QStringLiteral("PCB 块 (*.pcb)"));
        if (path.isEmpty() || revision != m_session.revision()) return;
        if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".pcb");
        const auto error = writeNewFile(path,QStringLiteral("pcb"),bytes);
        if (error.isEmpty()) dialog.accept();
        else summary->setText(error);
    });
    auto* exportBlock = new QPushButton(QStringLiteral("另存框内块…"),&dialog);
    exportBlock->setObjectName(QStringLiteral("exportBlock"));
    form->addRow(exportBlock);
    connect(exportBlock,&QPushButton::clicked,&dialog,[&] {
        const auto bytes = m_session.document().blockBytes(area,layers->currentData().toInt());
        if (bytes.isEmpty()) { summary->setText(QStringLiteral("没有可导出的完整对象。")); return; }
        auto path = QFileDialog::getSaveFileName(&dialog,QStringLiteral("另存框内块"),{},QStringLiteral("PT Renew 块 (*.ptblock)"));
        if (path.isEmpty() || revision != m_session.revision()) return;
        if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".ptblock");
        const auto error = writeNewFile(path,QStringLiteral("ptblock"),bytes);
        if (error.isEmpty()) dialog.accept();
        else summary->setText(error);
    });
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,&dialog);
    auto* ok = buttons->button(QDialogButtonBox::Ok);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    form->addRow(buttons);
    QList<qsizetype> rows;
    const auto selection = [&] {
        const int mode = action->currentIndex();
        rows = m_session.document().blockRows(area,layers->currentData().toInt(),mode == 3);
        x->setEnabled(mode < 2); y->setEnabled(mode < 2); count->setEnabled(mode == 1);
        summary->setText(QStringLiteral("%1对象 %2 项").arg(mode == 3 ? QStringLiteral("框外") : QStringLiteral("框内")).arg(rows.size()));
        ok->setEnabled(!rows.isEmpty());
        ok->setText(mode >= 2 ? QStringLiteral("确认删除 %1 项").arg(rows.size()) : QStringLiteral("确定"));
        if (mode >= 2) buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    };
    for (auto* choice : {action,layers}) connect(choice,&QComboBox::currentIndexChanged,&dialog,selection);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&] {
        const int mode = action->currentIndex();
        const auto kind = mode == 0 ? BlockAction::Move : mode == 1 ? BlockAction::Copy : BlockAction::Remove;
        QString error;
        if (m_session.editBlock(rows,revision,kind,{x->value(),y->value()},mode == 1 ? count->value() : 1,&error)) dialog.accept();
        else summary->setText(error);
    });
    selection();
    dialog.exec();
    refresh();
}
}

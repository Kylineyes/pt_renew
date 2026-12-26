#include "ui/StudioDialog.h"
#include "io/NewFile.h"
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

namespace pt {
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
    connect(use,&QPushButton::clicked,&dialog,&QDialog::accept);
    refreshList(m_profileName);
    if (dialog.exec()!=QDialog::Accepted) return false;
    m_profiles=std::move(candidate);
    m_profileName=names->currentText();
    return true;
}
}

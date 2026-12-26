#include "ui/StudioDialog.h"
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>

namespace pt {
void StudioDialog::setupBackup() {
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("当前项目备份"));
    dialog.setObjectName(QStringLiteral("backupOptions"));
    auto* form = new QFormLayout(&dialog);
    auto* enable = new QCheckBox(QStringLiteral("定时备份有未保存修改的修订"),&dialog);
    enable->setObjectName(QStringLiteral("backupEnabled"));
    enable->setChecked(m_backupTimer->isActive());
    form->addRow(enable);
    auto* minutes = new QSpinBox(&dialog);
    minutes->setRange(1,1440);
    minutes->setValue(m_backupTimer->interval()/60000);
    form->addRow(QStringLiteral("间隔（分钟）"),minutes);
    auto* path = new QLineEdit(m_backupDirectory,&dialog);
    path->setObjectName(QStringLiteral("backupDirectory"));
    auto* choose = new QPushButton(QStringLiteral("目录…"),&dialog);
    form->addRow(choose,path);
    connect(choose,&QPushButton::clicked,&dialog,[&] {
        const auto dir=QFileDialog::getExistingDirectory(&dialog,QStringLiteral("选择备份目录"),path->text());
        if (!dir.isEmpty()) path->setText(dir);
    });
    auto* note = new QLabel(QStringLiteral("启用时立即备份当前未保存修改。每次生成新 PCB，需自行整理。\n不会覆盖旧文件或清除修改标记；新建、重开项目后自动停用。"),&dialog);
    note->setWordWrap(true);
    form->addRow(note);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("应用"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    form->addRow(buttons);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&] {
        if (enable->isChecked() && (!QDir::isAbsolutePath(path->text()) || !QDir(path->text()).exists())) {
            note->setText(QStringLiteral("请先指定已存在的绝对目录。"));
            return;
        }
        dialog.accept();
    });
    if (dialog.exec()!=QDialog::Accepted) return;
    m_backupTimer->stop();
    m_backupTimer->setInterval(minutes->value()*60000);
    const auto directory = enable->isChecked() ? QDir(path->text()).canonicalPath() : QString();
    if (m_backupDirectory != directory) m_backupRevision.reset();
    m_backupDirectory = directory;
    if (enable->isChecked() && !m_backupDirectory.isEmpty()) {
        m_backupTimer->start();
        m_status->setText(QStringLiteral("已启用定时备份，间隔 %1 分钟。").arg(minutes->value()));
        backupNow();
    } else m_status->setText(QStringLiteral("定时备份未启用。"));
}

void StudioDialog::backupNow() {
    if (!m_backupTimer->isActive() || !m_session.dirty() || m_backupRevision == m_session.revision()) return;
    QString path;
    QString error;
    if (QDir(m_backupDirectory).canonicalPath()!=m_backupDirectory) error=QStringLiteral("目录已更换或不可用。");
    else error=m_session.backupTo(m_backupDirectory,&path);
    if (!error.isEmpty()) {
        m_backupTimer->stop();
        m_status->setText(QStringLiteral("备份失败，定时器已停：")+error);
        return;
    }
    m_backupRevision=m_session.revision();
    m_status->setText(QStringLiteral("仍有未保存修改。修订 %1 已备份：").arg(*m_backupRevision)+path);
}
}

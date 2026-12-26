#include "ui/StudioDialog.h"
#include "ui/NetlistBrowser.h"
#include "io/NewFile.h"
#include <QFileDialog>
#include <QFutureWatcher>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

namespace pt {
void StudioDialog::designReport() {
    const auto board = m_session.snapshot();
    if (!board) { m_status->setText(QStringLiteral("检查快照无效。")); return; }
    const auto net = m_network->activeFor(m_netBoard.get());
    const auto rules = m_spacing;
    const auto document = m_session.document();
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("设计检查报告 · 当前修订快照"));
    dialog.setObjectName(QStringLiteral("designReport"));
    dialog.resize(860,600);
    auto* layout = new QVBoxLayout(&dialog);
    auto* text = new QPlainTextEdit(&dialog);
    text->setObjectName(QStringLiteral("reportText"));
    text->setReadOnly(true);
    text->setPlainText(QStringLiteral("正在复核几何、铜间距与网络…"));
    layout->addWidget(text);
    auto* status = new QLabel(&dialog);
    status->setTextFormat(Qt::PlainText);
    layout->addWidget(status);
    auto* save = new QPushButton(QStringLiteral("另存报告为新文件…"), &dialog);
    save->setObjectName(QStringLiteral("saveReport"));
    save->setEnabled(false);
    layout->addWidget(save);
    const auto current = [&] { return board->workingRevision == m_session.revision() && net == m_network->activeFor(m_netBoard.get()); };
    QFutureWatcher<QString> watcher;
    connect(&watcher,&QFutureWatcher<QString>::finished,&dialog,[&] {
        if (!current()) { text->setPlainText(QStringLiteral("板图或网络来源已改变，请重新检查。")); return; }
        text->setPlainText(watcher.result());
        save->setEnabled(true);
    });
    watcher.setFuture(QtConcurrent::run([board,net,rules,document] { return designReportText(document,*board,net.get(),rules); }));
    connect(save,&QPushButton::clicked,&dialog,[&] {
        auto path = QFileDialog::getSaveFileName(&dialog,QStringLiteral("另存检查报告"),{},QStringLiteral("文本报告 (*.txt)"));
        if (path.isEmpty()) return;
        if (!current()) { status->setText(QStringLiteral("快照已过期，未写入。")); save->setEnabled(false); return; }
        if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".txt");
        const auto error = writeNewFile(path,QStringLiteral("txt"),watcher.result().toUtf8());
        status->setText(error.isEmpty() ? QStringLiteral("报告已保存：") + path : error);
    });
    dialog.exec();
}
}

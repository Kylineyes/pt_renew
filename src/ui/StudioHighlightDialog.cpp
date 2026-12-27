#include "ui/StudioDialog.h"
#include "geometry/StudioRouter.h"
#include "ui/BoardCanvas.h"
#include "ui/NetlistBrowser.h"
#include "io/NewFile.h"
#include <QFileDialog>
#include <QFutureWatcher>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

namespace pt {
void StudioDialog::inspectHighlight(bool previewRemoval) {
    auto* list = m_network->findChild<QListWidget*>(QStringLiteral("netlistNets"));
    const auto index = list->currentRow();
    const auto board = m_netBoard;
    const auto net = m_network->activeFor(board.get());
    if (!board || !net || index < 0 || index >= m_network->mapping().nets.size() || list->currentItem()->isHidden()) {
        m_status->setText(QStringLiteral("请在项目网表中选中一个网络。"));
        return;
    }
    const auto target = m_network->mapping().nets.at(index);
    if (target.uniquePads.isEmpty()) { m_status->setText(QStringLiteral("该网络没有唯一映射的高亮引脚。")); return; }
    const auto current = [&] {
        return m_netBoard == board && m_network->activeFor(board.get()) == net && board->workingRevision == m_session.revision()
            && list->currentRow() == index && list->currentItem() && !list->currentItem()->isHidden();
    };
    QStringList lines{QStringLiteral("高亮网络：%1 · 修订 %2 · %3 个唯一映射引脚 / %4 个声明节点")
        .arg(target.name).arg(board->workingRevision).arg(target.uniquePads.size()).arg(target.nodes.size())};
    for (const auto i : target.uniquePads) {
        const auto& pin = board->pads.at(i);
        const auto token = board->components.at(pin.source.component).designator + '-' + pin.name;
        lines << QStringLiteral("%1 · (%2, %3) mil · %4").arg(token,QString::number(pin.center.x(),'f',0),
            QString::number(pin.center.y(),'f',0),layerName(pin.layer));
    }
    const auto report = lines.join('\n') + '\n';
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("高亮网络 · ") + target.name);
    dialog.setObjectName(QStringLiteral("highlightDialog"));
    auto* layout = new QVBoxLayout(&dialog);
    auto* pins = new QPlainTextEdit(&dialog);
    pins->setObjectName(QStringLiteral("highlightPins"));
    pins->setPlainText(report);
    pins->setReadOnly(true);
    pins->setMaximumHeight(115);
    layout->addWidget(pins);
    auto* view = new BoardCanvas(&dialog);
    view->setMinimumSize(620,320);
    view->setDocument(board);
    view->setNetPads(target.uniquePads);
    layout->addWidget(view);
    auto* note = new QLabel(QStringLiteral("清单按 NET 中的唯一映射显示。试拆只查该网明确归属的走线和换层过孔。"),&dialog);
    note->setTextFormat(Qt::PlainText);
    note->setWordWrap(true);
    note->setObjectName(QStringLiteral("highlightNotice"));
    layout->addWidget(note);
    auto* row = new QHBoxLayout;
    auto* save = new QPushButton(QStringLiteral("另存引脚清单…"),&dialog);
    auto* calculate = new QPushButton(QStringLiteral("预览拆线"),&dialog);
    auto* apply = new QPushButton(QStringLiteral("确认拆线"),&dialog);
    auto* cancel = new QPushButton(QStringLiteral("返回"),&dialog);
    save->setObjectName(QStringLiteral("highlightSave"));
    calculate->setObjectName(QStringLiteral("highlightPreview"));
    apply->setObjectName(QStringLiteral("highlightApply"));
    apply->setEnabled(false);
    apply->setAutoDefault(false);
    cancel->setDefault(true);
    for (auto* b : {save,calculate,apply,cancel}) row->addWidget(b);
    layout->addLayout(row);
    QFutureWatcher<RouterResult> watcher;
    RouterResult plan;
    connect(m_network,&NetlistBrowser::activeNetlistChanged,&dialog,&QDialog::reject);
    connect(list,&QListWidget::currentRowChanged,&dialog,&QDialog::reject);
    connect(save,&QPushButton::clicked,&dialog,[&] {
        auto path = QFileDialog::getSaveFileName(&dialog,QStringLiteral("另存高亮引脚清单"),{},QStringLiteral("文本文件 (*.txt)"));
        if (path.isEmpty() || !current()) return;
        if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".txt");
        const auto error = writeNewFile(path,QStringLiteral("txt"),report.toUtf8());
        if (!error.isEmpty()) note->setText(error);
        else if (!plan.preview) note->setText(QStringLiteral("已另存引脚清单。"));
    });
    connect(calculate,&QPushButton::clicked,&dialog,[&] {
        if (!current()) { dialog.reject(); return; }
        apply->setEnabled(false);
        calculate->setEnabled(false);
        save->setEnabled(false);
        note->setText(QStringLiteral("正在副本中试拆，主板未改变…"));
        watcher.setFuture(QtConcurrent::run([session=m_session,net,index] { return previewNetRemoval(session,*net,index); }));
    });
    connect(&watcher,&QFutureWatcher<RouterResult>::finished,&dialog,[&] {
        if (!current()) { dialog.reject(); return; }
        plan = watcher.result();
        if (!plan.preview) { save->setEnabled(true); note->setText(plan.error); return; }
        view->setDocument(plan.preview);
        view->setNetPads(target.uniquePads);
        note->setText(QStringLiteral("预览：将拆除 %1 的 %2 段走线和 %3 个过孔，不重布。保留焊盘和元件。")
            .arg(target.name).arg(plan.removedRows.size()-plan.removedVias).arg(plan.removedVias));
        apply->setEnabled(true);
        save->setEnabled(false);
    });
    connect(apply,&QPushButton::clicked,&dialog,&QDialog::accept);
    connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    if (previewRemoval) calculate->click();
    if (!current() || dialog.exec() != QDialog::Accepted || !plan.preview || !current()) return;
    QString error;
    if (m_session.editBlock(plan.removedRows,board->workingRevision,BlockAction::Remove,{},1,&error)) {
        m_start.reset(); refresh();
    } else m_status->setText(error);
}
}

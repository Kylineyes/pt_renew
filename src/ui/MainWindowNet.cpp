#include "ui/MainWindow.h"
#include "ui/BoardCanvas.h"
#include "ui/LibraryBrowser.h"
#include "ui/NetlistBrowser.h"
#include "geometry/CopperConnectivity.h"
#include <QFutureWatcher>
#include <QLineF>
#include <QtConcurrent/QtConcurrentRun>
#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QStatusBar>
#include <QVBoxLayout>

namespace pt {
void MainWindow::highlightConnection() {
    const auto before=fileState();
    const auto board=before.document;
    const auto network=m_netlistBrowser->activeFor(board.get());
    const auto current=[&] {
        return board && network && !m_loading && !m_confirmingDiscard && isCurrent(before)
            && !m_libraryBrowser->isActiveWindow() && m_canvas->document()==board.get()
            && m_netlistBrowser->activeFor(board.get())==network;
    };
    if (!current()) return;
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("connectionDialog"));
    dialog.setWindowTitle(QStringLiteral("高亮单条待布连接 · 非物理走线"));
    dialog.resize(620,410);
    auto* layout=new QVBoxLayout(&dialog);
    auto* search=new QLineEdit(&dialog);
    search->setObjectName(QStringLiteral("connectionSearch"));
    search->setPlaceholderText(QStringLiteral("筛选网络名、位号或引脚"));
    layout->addWidget(search);
    auto* edges=new QListWidget(&dialog);
    edges->setObjectName(QStringLiteral("connectionList"));
    layout->addWidget(edges);
    auto* info=new QLabel(QStringLiteral("正在分析铜连接…"),&dialog);
    info->setObjectName(QStringLiteral("connectionInfo"));
    info->setWordWrap(true);
    layout->addWidget(info);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    auto* ok=buttons->button(QDialogButtonBox::Ok);
    ok->setObjectName(QStringLiteral("connectionApply"));
    ok->setText(QStringLiteral("居中并高亮两端"));
    ok->setEnabled(false);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    layout->addWidget(buttons);
    QFutureWatcher<AirwirePlan> watcher;
    AirwirePlan plan;
    const auto visible=[&](const Airwire& edge) {
        return m_canvas->layerVisible(board->pads[edge.a].layer) && m_canvas->layerVisible(board->pads[edge.b].layer);
    };
    const auto label=[&](qsizetype index) {
        const auto& pad=board->pads[index];
        return board->components[pad.source.component].designator+'-'+pad.name;
    };
    const auto refresh=[&] {
        if (!current()) { dialog.reject(); return; }
        edges->clear(); ok->setEnabled(false);
        if (!plan.error.isEmpty()) { info->setText(plan.error); return; }
        const auto filter=search->text().trimmed();
        int count=0;
        for (qsizetype i=0; i<plan.edges.size(); ++i) {
            const auto& edge=plan.edges[i];
            if (!visible(edge)) continue;
            const auto title=network->nets[edge.net].name+QStringLiteral(" · ")+label(edge.a)+QStringLiteral(" ↔ ")+label(edge.b);
            if (!title.contains(filter,Qt::CaseInsensitive) || ++count>500) continue;
            const auto length=QLineF(board->pads[edge.a].center,board->pads[edge.b].center).length();
            auto* item=new QListWidgetItem(title+QStringLiteral(" · %1 mil").arg(length,0,'f',2),edges);
            item->setData(Qt::UserRole,i);
        }
        info->setText(QStringLiteral("待布 %1 条，可见匹配 %2 条（最多列 500 条），跳过 %3 个未判定或冲突网络。仅为端点间飞线，不是布线或 DRC 结论。")
            .arg(plan.edges.size()).arg(count).arg(plan.skipped));
        edges->setCurrentRow(0);
        ok->setEnabled(edges->currentRow()>=0);
    };
    connect(m_netlistBrowser,&NetlistBrowser::activeNetlistChanged,&dialog,&QDialog::reject);
    connect(m_canvas,&BoardCanvas::trackPlacementContextChanged,&dialog,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(edges,&QListWidget::itemActivated,&dialog,&QDialog::accept);
    connect(&watcher,&QFutureWatcher<AirwirePlan>::finished,&dialog,[&] {
        plan=watcher.result();
        refresh();
        connect(search,&QLineEdit::textChanged,&dialog,refresh);
    });
    watcher.setFuture(QtConcurrent::run([board,network] { return planAirwires(*board,*network); }));
    if (dialog.exec()!=QDialog::Accepted || !current() || !edges->currentItem()) return;
    const auto row=edges->currentItem()->data(Qt::UserRole).toLongLong();
    if (row<0 || row>=plan.edges.size()) return;
    const auto edge=plan.edges[row];
    if (!visible(edge)) return;
    m_netlistBrowser->clearHighlight();
    if (!current() || !visible(edge)) return;
    m_canvas->centerOn((board->pads[edge.a].center+board->pads[edge.b].center)/2);
    if (!current() || !visible(edge)) return;
    m_canvas->setConnection(edge.a,edge.b);
    statusBar()->showMessage(QStringLiteral("待布连接：")+edges->currentItem()->text()+QStringLiteral(" · 橙色虚线不是走线。"),15000);
    m_canvas->setFocus(Qt::ShortcutFocusReason);
}

void MainWindow::findNetTarget(bool jump) {
    const auto before = fileState();
    const auto network = m_netlistBrowser->activeFor(before.document.get());
    const auto current = [&] {
        return before.document && network && isCurrent(before) && !m_loading && !m_confirmingDiscard
            && !m_libraryBrowser->isActiveWindow() && m_canvas->document() == before.document.get()
            && network == m_netlistBrowser->activeFor(before.document.get());
    };
    if (!current()) return;
    const auto mapping = m_netlistBrowser->mapping();
    QDialog dialog(this);
    dialog.setWindowTitle(jump ? QStringLiteral("按网络引脚跳转") : QStringLiteral("高亮网络焊盘"));
    dialog.setObjectName(QStringLiteral("netTargetDialog"));
    dialog.resize(540,420);
    auto* layout = new QVBoxLayout(&dialog);
    auto* filter = new QLineEdit(&dialog);
    filter->setObjectName(QStringLiteral("netTargetSearch"));
    filter->setPlaceholderText(jump ? QStringLiteral("输入网名或完整引脚名的片段") : QStringLiteral("输入网络名称片段"));
    filter->setClearButtonEnabled(true);
    layout->addWidget(filter);
    auto* targets = new QListWidget(&dialog);
    targets->setObjectName(QStringLiteral("netTargetList"));
    layout->addWidget(targets);
    auto* note = new QLabel(&dialog);
    note->setWordWrap(true);
    layout->addWidget(note);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    auto* ok = buttons->button(QDialogButtonBox::Ok);
    ok->setText(jump ? QStringLiteral("居中并高亮") : QStringLiteral("高亮焊盘"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    layout->addWidget(buttons);
    const auto redraw = [&] {
        targets->clear();
        const auto query = filter->text().trimmed();
        int matches = 0;
        for (qsizetype index = 0; index < mapping.nets.size(); ++index) {
            const auto& n = mapping.nets.at(index);
            const bool nameMatches = n.name.contains(query,Qt::CaseInsensitive);
            if (!jump && !nameMatches) continue;
            int count = 0;
            for (const auto pad : n.uniquePads) {
                const auto& pin = before.document->pads.at(pad);
                if (!m_canvas->layerVisible(pin.layer)) continue;
                ++count;
                if (!jump) continue;
                const auto id = before.document->components.at(pin.source.component).designator + '-' + pin.name;
                if (!nameMatches && !id.contains(query,Qt::CaseInsensitive)) continue;
                if (++matches > 500) continue;
                auto* item = new QListWidgetItem(QStringLiteral("%1 · %2 · (%3, %4) mil")
                    .arg(n.name,id,QString::number(pin.center.x(),'f',0),QString::number(pin.center.y(),'f',0)),targets);
                item->setData(Qt::UserRole,index);
                item->setData(Qt::UserRole+1,pad);
            }
            if (!jump && count && ++matches <= 500) {
                auto* item = new QListWidgetItem(QStringLiteral("%1 · %2 个可见引脚").arg(n.name,QString::number(count)),targets);
                item->setData(Qt::UserRole,index);
            }
        }
        note->setText(QStringLiteral("匹配 %1 项（最多列 500 项）。仅列可见且唯一映射的引脚，不判断铜连通。").arg(matches));
        targets->setCurrentRow(0);
        ok->setEnabled(targets->currentRow() >= 0);
    };
    connect(filter,&QLineEdit::textChanged,&dialog,redraw);
    connect(m_netlistBrowser,&NetlistBrowser::activeNetlistChanged,&dialog,&QDialog::reject);
    connect(m_canvas,&BoardCanvas::trackPlacementContextChanged,&dialog,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(targets,&QListWidget::itemActivated,&dialog,&QDialog::accept);
    redraw();
    if (!current() || dialog.exec() != QDialog::Accepted || !current() || !targets->currentItem()) return;
    const auto index = targets->currentItem()->data(Qt::UserRole).toLongLong();
    const auto pin = targets->currentItem()->data(Qt::UserRole+1).toLongLong();
    if (index < 0 || index >= mapping.nets.size()) return;
    const auto& target = mapping.nets.at(index);
    if (jump && (!target.uniquePads.contains(pin) || !m_canvas->layerVisible(before.document->pads.at(pin).layer))) return;
    auto* search = m_netlistBrowser->findChild<QLineEdit*>(QStringLiteral("netlistSearch"));
    auto* list = m_netlistBrowser->findChild<QListWidget*>(QStringLiteral("netlistNets"));
    search->clear();
    if (!current() || list->count() != mapping.nets.size()) return;
    list->setCurrentRow(int(index));
    if (!current() || list->currentRow() != index) return;
    if (jump && (!m_canvas->layerVisible(before.document->pads.at(pin).layer) || !m_canvas->focusPad(pin))) return;
    if (!current() || list->currentRow() != index) return;
    m_canvas->setNetPads(target.uniquePads);
    statusBar()->showMessage(QStringLiteral("网络 %1 · 唯一映射焊盘 %2 个，隐藏层不显示。").arg(target.name,QString::number(target.uniquePads.size())),10000);
    m_canvas->setFocus(Qt::ShortcutFocusReason);
}
}

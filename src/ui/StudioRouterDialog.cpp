#include "ui/StudioDialog.h"
#include "geometry/StudioRouter.h"
#include "ui/BoardCanvas.h"
#include "ui/NetlistBrowser.h"
#include <QComboBox>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QtConcurrent/QtConcurrentRun>

namespace pt {
void StudioDialog::autoRoute() {
    const auto board = m_netBoard;
    const auto net = m_network->activeFor(board.get());
    const auto wires = m_wires;
    if (!net || !wires || wires->edges.isEmpty() || wires->skipped || !wires->error.isEmpty()) {
        m_status->setText(QStringLiteral("请先载入无冲突的项目网表并等待飞线计算。仅支持映射完整、铜模型明确的待布连接。"));
        return;
    }
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("网格自动布线 · 预览后整批提交"));
    dialog.setObjectName(QStringLiteral("routeDialog"));
    auto* form = new QFormLayout(&dialog);
    auto* scope = new QComboBox(&dialog);
    scope->setObjectName(QStringLiteral("routeScope"));
    scope->addItem(QStringLiteral("全板待布连接"));
    const int selected = m_network->findChild<QListWidget*>(QStringLiteral("netlistNets"))->currentRow();
    if (selected >= 0) scope->addItem(QStringLiteral("当前网络：") + net->nets.at(selected).name);
    const int offset = scope->count();
    const auto name = [&](qsizetype index) {
        const auto& pin = board->pads.at(index);
        return board->components.at(pin.source.component).designator + '-' + pin.name;
    };
    for (const auto& edge : wires->edges) scope->addItem(net->nets.at(edge.net).name + " : " + name(edge.a) + " — " + name(edge.b));
    form->addRow(QStringLiteral("范围"),scope);
    auto* mode = new QComboBox(&dialog);
    mode->setObjectName(QStringLiteral("routeLayers"));
    mode->addItems({QStringLiteral("仅当前层"),QStringLiteral("顶底层，允许换层"),QStringLiteral("六层，允许换层")});
    form->addRow(QStringLiteral("可用层"),mode);
    auto* grid = new QSpinBox(&dialog);
    grid->setRange(25,500); grid->setValue(50);
    form->addRow(QStringLiteral("网格 (mil)"),grid);
    auto* notice = new QLabel(QStringLiteral("采用当前线宽、过孔参数、飞线偏好和间距规则。已布铜及禁布区作为障碍。\n限 30 万网格状态和搜索预算。不会拆除既有线，不代表生产检查。"),&dialog);
    notice->setWordWrap(true); notice->setTextFormat(Qt::PlainText); notice->setObjectName(QStringLiteral("routeNotice"));
    form->addRow(notice);
    auto* preview = new BoardCanvas(&dialog);
    preview->setMinimumSize(600,320);
    preview->setDocument(board);
    form->addRow(preview);
    auto* buttons = new QHBoxLayout;
    auto* calculate = new QPushButton(QStringLiteral("计算候选"),&dialog);
    auto* apply = new QPushButton(QStringLiteral("整批提交"),&dialog);
    auto* cancel = new QPushButton(QStringLiteral("取消"),&dialog);
    calculate->setObjectName(QStringLiteral("calculateRoute"));
    apply->setObjectName(QStringLiteral("applyRoute"));
    apply->setEnabled(false);
    buttons->addWidget(calculate); buttons->addWidget(apply); buttons->addWidget(cancel);
    form->addRow(buttons);
    QFutureWatcher<RouterResult> watcher;
    RouterResult result;
    auto clear = [&] {
        apply->setEnabled(false);
        result = {};
        preview->setDocument(board);
        notice->setText(QStringLiteral("参数已变化，请重新计算。"));
    };
    const auto current = [&] { return m_netBoard == board && m_network->activeFor(board.get()) == net && m_wires == wires; };
    for (auto* combo : {scope,mode}) connect(combo,&QComboBox::currentIndexChanged,&dialog,clear);
    connect(grid,&QSpinBox::valueChanged,&dialog,clear);
    connect(calculate,&QPushButton::clicked,&dialog,[&] {
        if (!current()) { dialog.reject(); return; }
        clear();
        RouterOptions options;
        options.width = m_trackWidth->value();
        options.step = grid->value();
        options.diameter = findChild<QSpinBox*>(QStringLiteral("studioOuter"))->value();
        options.drill = findChild<QSpinBox*>(QStringLiteral("studioHole"))->value();
        options.bias = static_cast<WireBias>(m_wireBias->currentIndex());
        options.spacing = m_spacing;
        options.layers = mode->currentIndex()==0 ? QList<int>{m_layer->currentData().toInt()}
                       : mode->currentIndex()==1 ? QList<int>{1,6} : QList<int>{1,2,3,4,5,6};
        if (scope->currentIndex()>=offset) options.wire=scope->currentIndex()-offset;
        else if (scope->currentIndex()!=0) options.net=selected;
        calculate->setEnabled(false); grid->setEnabled(false); mode->setEnabled(false); scope->setEnabled(false);
        notice->setText(QStringLiteral("正在搜索并复核候选，尚未改动画板…"));
        watcher.setFuture(QtConcurrent::run([session=m_session,net,options] { return routeStudio(session,*net,options); }));
    });
    connect(&watcher,&QFutureWatcher<RouterResult>::finished,&dialog,[&] {
        if (!current()) { dialog.reject(); return; }
        result=watcher.result();
        calculate->setEnabled(true); grid->setEnabled(true); mode->setEnabled(true); scope->setEnabled(true);
        if (!result.preview) { notice->setText(result.error); return; }
        preview->setDocument(result.preview);
        notice->setText(QStringLiteral("候选 %1 个连接、%2 段走线、%3 个过孔。请确认后提交。").arg(result.connections).arg(result.tracks.size()).arg(result.vias.size()));
        apply->setEnabled(true);
    });
    connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    connect(apply,&QPushButton::clicked,&dialog,&QDialog::accept);
    if (dialog.exec()!=QDialog::Accepted || !current() || !result.preview) return;
    QString error;
    if (m_session.appendRouting(board->workingRevision,result.tracks,result.vias,&error)) { m_start.reset(); refresh(); }
    else m_status->setText(error);
}
}

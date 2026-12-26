#include "ui/StudioDialog.h"
#include "ui/BoardCanvas.h"
#include "ui/NetlistBrowser.h"
#include "geometry/StudioPlane.h"
#include <QComboBox>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QtConcurrent/QtConcurrentRun>

namespace pt {
void StudioDialog::externalPlane(QRectF area) {
    if (!area.isValid()) { m_status->setText(QStringLiteral("请指定有面积的铺铜范围。")); return; }
    const auto board = m_session.snapshot();
    if (!board) { m_status->setText(QStringLiteral("无法生成铺铜快照。")); return; }
    const auto net = m_network->activeFor(m_netBoard.get());
    const int layer = m_layer->currentData().toInt();
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("外部平面 · 信号层网格铺铜"));
    dialog.setObjectName(QStringLiteral("externalPlane"));
    auto* form = new QFormLayout(&dialog);
    form->addRow(new QLabel(QStringLiteral("%1 · (%2, %3) 至 (%4, %5) mil · 仅生成正片自由走线")
        .arg(layerName(layer)).arg(area.left()).arg(area.top()).arg(area.right()).arg(area.bottom()), &dialog));
    auto* network = new QComboBox(&dialog);
    network->setObjectName(QStringLiteral("planeNet"));
    network->addItem(QStringLiteral("隔离网格（不接任何已有铜）"));
    if (net) for (const auto& n : net->nets) network->addItem(n.name);
    form->addRow(QStringLiteral("目标网络"),network);
    auto* grid = new QSpinBox(&dialog);
    grid->setRange(10,1000);
    grid->setObjectName(QStringLiteral("planeGrid"));
    grid->setValue(m_planeGrid);
    form->addRow(QStringLiteral("网格间距 (mil)"),grid);
    auto* width = new QSpinBox(&dialog);
    width->setRange(8,200);
    width->setObjectName(QStringLiteral("planeWidth"));
    width->setValue(m_planeWidth);
    form->addRow(QStringLiteral("线宽 (mil)"),width);
    auto* view = new BoardCanvas(&dialog);
    view->setMinimumSize(620,320);
    view->setGridVisible(false);
    view->setDocument(board);
    for (int i = 1; i <= 13; ++i) view->setLayerVisible(i,i == layer || i >= 11);
    form->addRow(view);
    auto* notice = new QLabel(QStringLiteral("选择网络时会补入框内目标引脚的行列，剔除未接入该网的孤岛。按当前铜间距避让，不生成热焊盘或负片。"),&dialog);
    notice->setObjectName(QStringLiteral("planeNotice"));
    notice->setTextFormat(Qt::PlainText);
    notice->setWordWrap(true);
    form->addRow(notice);
    auto* actions = new QHBoxLayout;
    auto* calculate = new QPushButton(QStringLiteral("计算预览"),&dialog);
    auto* apply = new QPushButton(QStringLiteral("提交铺铜"),&dialog);
    auto* cancel = new QPushButton(QStringLiteral("取消"),&dialog);
    calculate->setObjectName(QStringLiteral("planeCalculate"));
    apply->setObjectName(QStringLiteral("planeApply"));
    apply->setEnabled(false);
    for (auto* button : {calculate,apply,cancel}) actions->addWidget(button);
    form->addRow(actions);
    PlaneOptions options;
    PlaneResult result;
    QFutureWatcher<PlaneResult> watcher;
    const auto current = [&] {
        return board->workingRevision == m_session.revision() && net == m_network->activeFor(m_netBoard.get())
            && layer == m_layer->currentData().toInt() && options.spacing.gaps == m_spacing.gaps
            && options.grid == grid->value() && options.width == width->value() && options.net == network->currentIndex()-1;
    };
    const auto reset = [&] {
        result = {};
        apply->setEnabled(false);
        view->setDocument(board);
        notice->setText(QStringLiteral("参数已改变，请重新计算。"));
    };
    connect(network,&QComboBox::currentIndexChanged,&dialog,reset);
    for (auto* field : {grid,width}) connect(field,&QSpinBox::valueChanged,&dialog,reset);
    const auto enable = [&](bool on) {
        calculate->setEnabled(on);
        network->setEnabled(on);
        grid->setEnabled(on);
        width->setEnabled(on);
    };
    connect(calculate,&QPushButton::clicked,&dialog,[&] {
        options = {area, layer, grid->value(), width->value(), network->currentIndex()-1, m_spacing};
        if (!current()) { dialog.reject(); return; }
        reset();
        enable(false);
        notice->setText(QStringLiteral("正在生成网格并复核铜归属，尚未修改板图…"));
        watcher.setFuture(QtConcurrent::run([session=m_session,net,options] { return externalPlanePlan(session,net.get(),options); }));
    });
    connect(&watcher,&QFutureWatcher<PlaneResult>::finished,&dialog,[&] {
        if (!current()) { dialog.reject(); return; }
        enable(true);
        result = watcher.result();
        if (!result.preview) { notice->setText(result.error); return; }
        view->setDocument(result.preview);
        notice->setText(QStringLiteral("新增 %1 条线 · 框内目标引脚 %2 个 · 剔除孤岛线 %3 条。提交后为普通走线，不随编辑自动重铺。")
            .arg(result.tracks.size()).arg(result.anchors).arg(result.removed));
        apply->setEnabled(true);
    });
    connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    connect(apply,&QPushButton::clicked,&dialog,&QDialog::accept);
    if (dialog.exec() != QDialog::Accepted || !result.preview || !current()) return;
    QString error;
    if (!m_session.appendRouting(board->workingRevision,result.tracks,{},&error)) { m_status->setText(error); return; }
    m_planeGrid = options.grid;
    m_planeWidth = options.width;
    refresh();
}
}

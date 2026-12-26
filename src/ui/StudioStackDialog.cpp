#include "ui/StudioDialog.h"
#include "ui/NetlistBrowser.h"
#include "ui/BoardRenderer.h"
#include "geometry/StudioStack.h"
#include "io/NewFile.h"
#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QSpinBox>
#include <QtConcurrent/QtConcurrentRun>

namespace pt {
namespace {
QPixmap planeImage(const StackLayer& layer) {
    QPixmap image(620,300);
    const QColor background(24,28,34);
    image.fill(background);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    const auto scale = qMin(600/layer.area.width(),280/layer.area.height());
    p.translate(image.width()/2.0,image.height()/2.0);
    p.scale(scale,-scale);
    p.translate(-layer.area.center());
    p.fillRect(layer.area,layerColor(layer.number));
    p.setPen(Qt::NoPen);
    for (const auto& hole : layer.holes) {
        const auto r = hole.diameter/2.0;
        p.setBrush(hole.direct ? QColor(245,207,108) : background);
        p.drawEllipse(QPointF(hole.center),r,r);
        p.setBrush(background);
        p.drawEllipse(QPointF(hole.center),hole.drill/2.0,hole.drill/2.0);
    }
    return image;
}
}

void StudioDialog::planeStack() {
    const auto board = m_netBoard;
    const auto net = m_network->activeFor(board.get());
    if (!net || net->nets.isEmpty()) { m_status->setText(QStringLiteral("请先载入项目网表。")); return; }
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("stackDialog"));
    dialog.setWindowTitle(QStringLiteral("电源／地内平面 · 单独保存定义"));
    auto* form = new QFormLayout(&dialog);
    auto* fields = new QHBoxLayout;
    auto* ground = new QComboBox(&dialog);
    auto* power = new QComboBox(&dialog);
    ground->setObjectName(QStringLiteral("stackGround"));
    power->setObjectName(QStringLiteral("stackPower"));
    for (auto* box : {ground,power}) {
        box->addItem(QStringLiteral("不使用"),QString());
        box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        box->setMinimumContentsLength(12);
        for (const auto& n : net->nets) box->addItem(n.name,n.name);
        fields->addWidget(new QLabel(box == ground ? QStringLiteral("地层 9") : QStringLiteral("电源层 10"),&dialog));
        fields->addWidget(box,1);
    }
    form->addRow(fields);
    auto* margins = new QHBoxLayout;
    auto* inset = new QSpinBox(&dialog);
    auto* gap = new QSpinBox(&dialog);
    inset->setObjectName(QStringLiteral("stackInset"));
    gap->setObjectName(QStringLiteral("stackGap"));
    inset->setRange(10,1000);
    gap->setRange(1,500);
    margins->addWidget(new QLabel(QStringLiteral("板边内缩 (mil)"),&dialog));
    margins->addWidget(inset);
    margins->addWidget(new QLabel(QStringLiteral("非本网络避空间距 (mil)"),&dialog));
    margins->addWidget(gap);
    form->addRow(margins);
    auto* note = new QLabel(QStringLiteral("仅用于矩形板内层复核。金色标识直连孔，黑色为避空或钻孔。\n定义独立于 PCB，不改原始平面标志，不计入六层飞线、自动布线和 DRC。"),&dialog);
    form->addRow(note);
    auto* layers = new QComboBox(&dialog);
    layers->setObjectName(QStringLiteral("stackLayer"));
    form->addRow(QStringLiteral("预览"),layers);
    auto* image = new QLabel(&dialog);
    image->setFixedSize(620,300);
    image->setObjectName(QStringLiteral("stackImage"));
    form->addRow(image);
    auto* holes = new QListWidget(&dialog);
    holes->setMaximumHeight(88);
    holes->setObjectName(QStringLiteral("stackHoles"));
    form->addRow(holes);
    auto* info = new QLabel(&dialog);
    info->setObjectName(QStringLiteral("stackStatus"));
    info->setTextFormat(Qt::PlainText);
    info->setWordWrap(true);
    form->addRow(info);
    auto* actions = new QHBoxLayout;
    const auto button = [&](const QString& id,const QString& text) {
        auto* b = new QPushButton(text,&dialog);
        b->setObjectName(id);
        actions->addWidget(b);
        return b;
    };
    auto* load = button("stackLoad",QStringLiteral("载入定义…"));
    auto* calculate = button("stackCalculate",QStringLiteral("计算平面"));
    auto* save = button("stackSave",QStringLiteral("另存定义…"));
    auto* apply = button("stackApply",QStringLiteral("记住并返回"));
    auto* cancel = button("stackCancel",QStringLiteral("取消"));
    form->addRow(actions);
    const auto current = [&] { return m_netBoard == board && m_session.revision() == board->workingRevision
        && net == m_network->activeFor(board.get()); };
    const auto read = [&] { return PlaneConfig{ground->currentData().toString(),power->currentData().toString(),inset->value(),gap->value()}; };
    PlaneStack stack;
    QByteArray approved;
    QFutureWatcher<PlaneStack> watcher;
    const auto clear = [&] {
        approved.clear();
        stack = {};
        save->setEnabled(false);
        apply->setEnabled(false);
        layers->clear();
        holes->clear();
        image->clear();
        info->setText(QStringLiteral("选择网络后请计算平面。"));
    };
    const auto fill = [&](const PlaneConfig& cfg) {
        ground->setCurrentIndex(ground->findData(cfg.ground));
        power->setCurrentIndex(power->findData(cfg.power));
        inset->setValue(cfg.inset);
        gap->setValue(cfg.gap);
        clear();
    };
    const auto cached = PlaneConfig::decode(m_stackProfile,*board,*net);
    fill(cached.value_or(PlaneConfig{}));
    if (!cached && !m_stackProfile.isEmpty()) info->setText(QStringLiteral("板图或网表已变更，上次定义未应用。"));
    for (auto* box : {ground,power}) connect(box,&QComboBox::currentIndexChanged,&dialog,clear);
    for (auto* spin : {inset,gap}) connect(spin,&QSpinBox::valueChanged,&dialog,clear);
    connect(layers,&QComboBox::currentIndexChanged,&dialog,[&](int index) {
        if (index < 0 || index >= stack.layers.size()) return;
        const auto& layer = stack.layers.at(index);
        image->setPixmap(planeImage(layer));
        holes->clear();
        for (const auto& hole : layer.holes) holes->addItem(QStringLiteral("%1 · (%2, %3) · %4")
            .arg(hole.name).arg(hole.center.x()).arg(hole.center.y())
            .arg(hole.direct ? QStringLiteral("直连") : QStringLiteral("避空直径 %1 mil").arg(hole.diameter)));
        info->setText(QStringLiteral("%1 · %2 个直连孔，%3 个避空孔。仅为新版独立平面模型。")
            .arg(layer.net).arg(layer.connections).arg(layer.holes.size()-layer.connections));
    });
    const auto enable = [&](bool on) {
        ground->setEnabled(on); power->setEnabled(on); inset->setEnabled(on); gap->setEnabled(on);
        calculate->setEnabled(on); load->setEnabled(on);
    };
    QByteArray requested;
    connect(calculate,&QPushButton::clicked,&dialog,[&] {
        if (!current()) { dialog.reject(); return; }
        clear();
        const auto config = read();
        requested = config.encode(*board,*net);
        enable(false);
        info->setText(QStringLiteral("正在检查网络、铜归属与避空边界…"));
        watcher.setFuture(QtConcurrent::run([doc=m_session.document(),board,net,config] { return buildPlaneStack(doc,*board,*net,config); }));
    });
    connect(&watcher,&QFutureWatcher<PlaneStack>::finished,&dialog,[&] {
        if (!current() || read().encode(*board,*net) != requested) { dialog.reject(); return; }
        enable(true);
        stack = watcher.result();
        if (!stack.error.isEmpty()) { info->setText(stack.error); return; }
        if (requested.isEmpty() || stack.layers.isEmpty()) return;
        for (const auto& layer : std::as_const(stack.layers)) layers->addItem(layerName(layer.number)+" · "+layer.net);
        approved = requested;
        save->setEnabled(true);
        apply->setEnabled(true);
    });
    const auto filter = QStringLiteral("PT Renew 内平面定义 (*.ptplanes)");
    connect(load,&QPushButton::clicked,&dialog,[&] {
        QFile file(QFileDialog::getOpenFileName(&dialog,QStringLiteral("载入平面定义"),{},filter));
        if (file.fileName().isEmpty()) return;
        if (!file.open(QIODevice::ReadOnly)) { info->setText(file.errorString()); return; }
        const auto values = PlaneConfig::decode(file.read(16385),*board,*net);
        if (!current()) { dialog.reject(); return; }
        if (!values || file.error() != QFile::NoError) { info->setText(QStringLiteral("文件无效或 PCB／NET 摘要不匹配，未载入。")); return; }
        fill(*values);
    });
    connect(save,&QPushButton::clicked,&dialog,[&] {
        auto path = QFileDialog::getSaveFileName(&dialog,QStringLiteral("另存平面定义"),{},filter);
        if (path.isEmpty()) return;
        if (!current() || approved.isEmpty() || approved != read().encode(*board,*net)) { dialog.reject(); return; }
        if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".ptplanes");
        const auto error = writeNewFile(path,QStringLiteral("ptplanes"),approved);
        info->setText(error.isEmpty() ? QStringLiteral("平面定义已另存。") : error);
    });
    connect(apply,&QPushButton::clicked,&dialog,&QDialog::accept);
    connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    if (dialog.exec() == QDialog::Accepted && current() && !approved.isEmpty() && approved == read().encode(*board,*net))
        m_stackProfile = approved;
}
}

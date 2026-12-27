#include "ui/StudioDialog.h"
#include "ui/NetlistBrowser.h"
#include "ui/BoardRenderer.h"
#include "ui/BoardCanvas.h"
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
void drawConnection(QPainter& p, const PlaneHole& hole, QColor background) {
    const auto r = hole.diameter/2.0;
    const QColor highlight(245,207,108);
    p.setBrush(hole.direct ? highlight : background);
    p.drawEllipse(QPointF(hole.center),r,r);
    if (hole.spoke) {
        p.setBrush(highlight);
        p.drawEllipse(QPointF(hole.center),hole.land/2.0,hole.land/2.0);
        p.drawRect(hole.horizontalBridge());
        p.drawRect(hole.verticalBridge());
    }
    p.setBrush(background);
    p.drawEllipse(QPointF(hole.center),hole.drill/2.0,hole.drill/2.0);
}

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
    for (const auto& hole : layer.holes) drawConnection(p,hole,background);
    return image;
}
QPixmap detailImage(const StackLayer& layer, const PlaneHole& hole) {
    QPixmap image(116,116);
    image.fill(layerColor(layer.number));
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(58,58);
    p.scale(48/hole.reach(),-48/hole.reach());
    p.translate(-hole.center);
    p.setPen(Qt::NoPen);
    drawConnection(p,hole,QColor(24,28,34));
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
    auto* bridges = new QHBoxLayout;
    auto* groundSpoke = new QSpinBox(&dialog);
    auto* powerSpoke = new QSpinBox(&dialog);
    groundSpoke->setObjectName(QStringLiteral("stackGroundSpoke"));
    powerSpoke->setObjectName(QStringLiteral("stackPowerSpoke"));
    for (auto* field : {groundSpoke,powerSpoke}) {
        field->setRange(0,100);
        field->setSpecialValueText(QStringLiteral("直连"));
        bridges->addWidget(new QLabel(field == groundSpoke ? QStringLiteral("地层热桥宽 (mil)") : QStringLiteral("电源层热桥宽 (mil)"),&dialog));
        bridges->addWidget(field);
    }
    form->addRow(bridges);
    auto* note = new QLabel(QStringLiteral("仅用于矩形板内层复核。金色标识连接孔及热桥，黑色为避空或钻孔。\n定义独立于 PCB，不改原始标志及六层飞线。“记住并返回”后参与全板 DRC。"),&dialog);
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
    auto* detail = new QLabel(&dialog);
    detail->setFixedSize(116,116);
    detail->setObjectName(QStringLiteral("stackDetail"));
    auto* holeRow = new QHBoxLayout;
    holeRow->addWidget(holes,1);
    holeRow->addWidget(detail);
    form->addRow(holeRow);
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
    auto* forget = button("stackForget",QStringLiteral("解除本板定义"));
    forget->setEnabled(!m_stackProfile.isEmpty());
    auto* stringers=button("stackStringers",QStringLiteral("贴片引出…"));
    stringers->setAutoDefault(false);
    auto* cancel = button("stackCancel",QStringLiteral("取消"));
    form->addRow(actions);
    auto* units = new QComboBox(&dialog);
    units->setObjectName(QStringLiteral("planeUnits"));
    units->addItems({QStringLiteral("毫米"),QStringLiteral("英寸")});
    auto* exportLayer = new QPushButton(QStringLiteral("另存当前层 Gerber（含避空，钻孔另存，仅供复核）…"),&dialog);
    exportLayer->setObjectName(QStringLiteral("stackGerber"));
    form->addRow(units,exportLayer);
    const auto current = [&] { return m_netBoard == board && m_session.revision() == board->workingRevision
        && net == m_network->activeFor(board.get()); };
    const auto read = [&] { return PlaneConfig{ground->currentData().toString(),power->currentData().toString(),inset->value(),gap->value(),
                                                 groundSpoke->value(),powerSpoke->value()}; };
    PlaneStack stack;
    QByteArray approved;
    QFutureWatcher<PlaneStack> watcher;
    const auto clear = [&] {
        approved.clear();
        stack = {};
        save->setEnabled(false);
        exportLayer->setEnabled(false);
        apply->setEnabled(false);
        layers->clear();
        holes->clear();
        image->clear();
        detail->clear();
        info->setText(QStringLiteral("选择网络后请计算平面。"));
    };
    const auto fill = [&](const PlaneConfig& cfg) {
        ground->setCurrentIndex(ground->findData(cfg.ground));
        power->setCurrentIndex(power->findData(cfg.power));
        inset->setValue(cfg.inset);
        gap->setValue(cfg.gap);
        groundSpoke->setValue(cfg.groundSpoke);
        powerSpoke->setValue(cfg.powerSpoke);
        clear();
    };
    const auto cached = PlaneConfig::decode(m_stackProfile,*board,*net);
    fill(cached.value_or(PlaneConfig{}));
    if (!cached && !m_stackProfile.isEmpty()) info->setText(QStringLiteral("板图或网表已变更，上次定义未应用。"));
    for (auto* box : {ground,power}) connect(box,&QComboBox::currentIndexChanged,&dialog,clear);
    for (auto* spin : {inset,gap,groundSpoke,powerSpoke}) connect(spin,&QSpinBox::valueChanged,&dialog,clear);
    connect(holes,&QListWidget::currentRowChanged,&dialog,[&](int row) {
        const auto index = layers->currentIndex();
        if (row < 0 || index < 0 || index >= stack.layers.size()) return;
        const auto& layer = stack.layers.at(index);
        if (row < layer.holes.size()) detail->setPixmap(detailImage(layer,layer.holes.at(row)));
    });
    connect(layers,&QComboBox::currentIndexChanged,&dialog,[&](int index) {
        if (index < 0 || index >= stack.layers.size()) return;
        const auto& layer = stack.layers.at(index);
        image->setPixmap(planeImage(layer));
        holes->clear();
        int count = 0;
        for (const auto& hole : layer.holes) {
            if (hole.spoke) ++count;
            const auto kind = hole.spoke ? QStringLiteral("四桥热焊盘 · 桥宽 %1 mil").arg(hole.spoke)
                : hole.direct ? QStringLiteral("直连") : QStringLiteral("避空直径 %1 mil").arg(hole.diameter);
            holes->addItem(QStringLiteral("%1 · (%2, %3) · %4").arg(hole.name).arg(hole.center.x()).arg(hole.center.y()).arg(kind));
        }
        holes->setCurrentRow(0);
        info->setText(QStringLiteral("%1 · %2 个直连孔，%3 个热焊盘，%4 个避空孔。仅为新版独立平面模型。")
            .arg(layer.net).arg(layer.connections-count).arg(count).arg(layer.holes.size()-layer.connections));
    });
    const auto enable = [&](bool on) {
        ground->setEnabled(on); power->setEnabled(on); inset->setEnabled(on); gap->setEnabled(on);
        calculate->setEnabled(on); load->setEnabled(on); stringers->setEnabled(on);
    };
    connect(stringers,&QPushButton::clicked,&dialog,[&] {
        const auto config=read();
        if (!current()) { dialog.reject(); return; }
        const auto binding=config.encode(*board,*net);
        if (binding.isEmpty()) { info->setText(QStringLiteral("请先选择地层或电源层网络，两层不能同名。")); return; }
        const auto spacing=m_spacing;
        const int width=m_trackWidth->value();
        const int outer=findChild<QSpinBox*>(QStringLiteral("studioOuter"))->value();
        const int drill=findChild<QSpinBox*>(QStringLiteral("studioHole"))->value();
        const int step=findChild<QComboBox*>(QStringLiteral("studioGrid"))->currentData().toInt();
        QDialog preview(&dialog);
        preview.setObjectName(QStringLiteral("stringerDialog"));
        preview.setWindowTitle(QStringLiteral("贴片引出到电源／地平面 · 一组一孔"));
        auto* layout=new QVBoxLayout(&preview);
        auto* notice=new QLabel(QStringLiteral("线宽 %1 mil · 过孔 %2/%3 mil · 步长 %4 mil。按当前参数生成直线和过孔。\n确认将整批提交并记住平面定义；定义须另存，六层飞线不计内平面。")
            .arg(width).arg(outer).arg(drill).arg(step),&preview);
        layout->addWidget(notice);
        auto* canvas=new BoardCanvas(&preview);
        canvas->setMinimumSize(600,300);
        canvas->setDocument(board); layout->addWidget(canvas);
        auto* rows=new QListWidget(&preview);
        rows->setObjectName(QStringLiteral("stringerRows")); rows->setMaximumHeight(120); layout->addWidget(rows);
        auto* message=new QLabel(QStringLiteral("正在逐组试算并重建内平面…"),&preview);
        message->setWordWrap(true); message->setTextFormat(Qt::PlainText);
        message->setObjectName(QStringLiteral("stringerStatus")); layout->addWidget(message);
        auto* buttons=new QHBoxLayout;
        auto* confirm=new QPushButton(QStringLiteral("确认引出并记住平面"),&preview);
        confirm->setObjectName(QStringLiteral("stringerApply")); confirm->setEnabled(false); confirm->setAutoDefault(false);
        auto* back=new QPushButton(QStringLiteral("取消"),&preview);
        back->setDefault(true); back->setObjectName(QStringLiteral("stringerCancel"));
        buttons->addWidget(confirm); buttons->addWidget(back); layout->addLayout(buttons);
        QFutureWatcher<StringerPlan> job;
        StringerPlan plan;
        const auto valid=[&] {
            return current() && binding==read().encode(*board,*net) && spacing.gaps==m_spacing.gaps && width==m_trackWidth->value()
                && outer==findChild<QSpinBox*>(QStringLiteral("studioOuter"))->value() && drill==findChild<QSpinBox*>(QStringLiteral("studioHole"))->value()
                && step==findChild<QComboBox*>(QStringLiteral("studioGrid"))->currentData().toInt();
        };
        connect(&job,&QFutureWatcher<StringerPlan>::finished,&preview,[&] {
            if (!valid()) { preview.reject(); return; }
            plan=job.result();
            if (!plan.preview || plan.profile.isEmpty()) { message->setText(plan.error); return; }
            rows->addItems(plan.details); canvas->setDocument(plan.preview);
            message->setText(QStringLiteral("新增 %1 段引线、%2 个直连过孔；已复核引脚铜组和内平面避空。").arg(plan.tracks.size()).arg(plan.vias.size()));
            confirm->setEnabled(true);
        });
        connect(confirm,&QPushButton::clicked,&preview,&QDialog::accept);
        connect(back,&QPushButton::clicked,&preview,&QDialog::reject);
        job.setFuture(QtConcurrent::run([session=m_session,net,config,spacing,step,width,outer,drill] {
            return planStringers(session,*net,config,spacing,step,width,outer,drill);
        }));
        if (preview.exec()!=QDialog::Accepted || !valid() || !plan.preview || plan.profile.isEmpty()) return;
        auto candidate=m_session;
        QString reason;
        if (!candidate.appendRouting(board->workingRevision,plan.tracks,plan.vias,&reason)
            || candidate.document().encode()!=plan.preview->sourceBytes || config.encode(*plan.preview,*net)!=plan.profile) {
            info->setText(QStringLiteral("引出预览已失效。")+reason);
            return;
        }
        m_session=std::move(candidate);
        m_stackProfile=plan.profile;
        m_start.reset();
        dialog.reject();
        refresh();
        m_status->setText(QStringLiteral("已引出 %1 个贴片铜组。请另存平面定义；撤销板图变更后旧定义不会参与检查。").arg(plan.vias.size()));
    });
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
        exportLayer->setEnabled(true);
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
    connect(exportLayer,&QPushButton::clicked,&dialog,[&] {
        const auto index = layers->currentIndex();
        const bool metric = units->currentIndex() == 0;
        const auto binding = approved;
        if (index < 0 || index >= stack.layers.size() || !current() || binding.isEmpty()) return;
        const auto output = planeArtwork(stack.layers.at(index),metric);
        if (!output.error.isEmpty()) { info->setText(output.error); return; }
        auto path = QFileDialog::getSaveFileName(&dialog,QStringLiteral("另存内平面复核文件"),{},QStringLiteral("Gerber (*.gbr)"));
        if (path.isEmpty()) return;
        if (!current() || approved != binding || read().encode(*board,*net) != binding
            || index != layers->currentIndex() || metric != (units->currentIndex() == 0)) {
            info->setText(QStringLiteral("平面预览已失效，未导出。"));
            return;
        }
        if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".gbr");
        const auto error = writeNewFile(path,QStringLiteral("gbr"),output.bytes);
        info->setText(error.isEmpty() ? output.summary : error);
    });
    connect(save,&QPushButton::clicked,&dialog,[&] {
        auto path = QFileDialog::getSaveFileName(&dialog,QStringLiteral("另存平面定义"),{},filter);
        if (path.isEmpty()) return;
        if (!current() || approved.isEmpty() || approved != read().encode(*board,*net)) { dialog.reject(); return; }
        if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".ptplanes");
        const auto error = writeNewFile(path,QStringLiteral("ptplanes"),approved);
        info->setText(error.isEmpty() ? QStringLiteral("平面定义已另存。") : error);
    });
    connect(forget,&QPushButton::clicked,&dialog,[&] {
        if (!current()) { dialog.reject(); return; }
        m_stackProfile.clear();
        m_status->setText(QStringLiteral("已解除本板内平面定义，磁盘文件未改变。"));
        dialog.reject();
    });
    connect(apply,&QPushButton::clicked,&dialog,&QDialog::accept);
    connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    if (dialog.exec() == QDialog::Accepted && current() && !approved.isEmpty() && approved == read().encode(*board,*net))
        m_stackProfile = approved;
}
}

#include "ui/StudioDialog.h"
#include "ui/BoardCanvas.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace pt {

void StudioDialog::reviewLayers() {
    const auto board = m_session.snapshot();
    if (!board) { m_status->setText(QStringLiteral("无法生成分层复核快照。")); return; }
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("layerReview"));
    dialog.setWindowTitle(QStringLiteral("图层复核 · 只读快照 · 修订 %1").arg(board->workingRevision));
    dialog.resize(920,680);
    auto* form = new QVBoxLayout(&dialog);
    auto* body = new QHBoxLayout;
    auto* panel = new QVBoxLayout;
    auto* view = new BoardCanvas(&dialog);
    view->setObjectName(QStringLiteral("layerReviewCanvas"));
    view->setGridVisible(false);
    view->setDocument(board);
    view->setMeasurementMode(true);
    view->setMeasurementSnapEnabled(true);
    body->addLayout(panel);
    body->addWidget(view,1);
    form->addLayout(body,1);
    auto* info = new QLabel(&dialog);
    info->setObjectName(QStringLiteral("layerDistance"));
    info->setWordWrap(true);
    form->addWidget(info);
    const auto describe = [view, info] {
        if (const auto m = view->measurement()) {
            info->setText(QStringLiteral("距离 %1 mil / %2 mm · ΔX %3 · ΔY %4 mil · %5")
                .arg(m->distance(),0,'f',2).arg(m->distance()*0.0254,0,'f',4)
                .arg(m->deltaX(),0,'f',2).arg(m->deltaY(),0,'f',2)
                .arg(m->startAnchor && m->endAnchor ? QStringLiteral("两端已捕捉") : QStringLiteral("含屏幕估算点")));
        } else {
            info->setText(view->measurementStart() ? QStringLiteral("已选起点，请单击终点。")
                : QStringLiteral("单击两点测距，滚轮缩放，中键拖移。只看已提交图元，使用标准层色；不改变编辑层和输出。"));
        }
    };
    connect(view, &BoardCanvas::measurementChanged, &dialog, describe);
    connect(view, &BoardCanvas::interactionCancelRequested, &dialog, &QDialog::reject);
    describe();
    QMap<int,QCheckBox*> boxes;
    for (int layer : {1,2,3,4,5,6,7,8,11,12,13}) {
        auto* choice = new QCheckBox(layerName(layer), &dialog);
        choice->setObjectName(QStringLiteral("reviewLayer%1").arg(layer));
        QPixmap chip(12,12);
        chip.fill(layerColor(layer));
        choice->setIcon(QIcon(chip));
        choice->setChecked(!(m_hiddenReviewLayers & (1u << layer)));
        view->setLayerVisible(layer,choice->isChecked());
        connect(choice,&QCheckBox::toggled,&dialog,[view,layer](bool show) {
            view->clearMeasurement();
            view->setLayerVisible(layer,show);
        });
        boxes.insert(layer,choice);
        panel->addWidget(choice);
    }
    const auto add = [&](const QString& id, const QString& label, auto action) {
        auto* button = new QPushButton(label,&dialog);
        button->setObjectName(id);
        connect(button,&QPushButton::clicked,&dialog,action);
        panel->addWidget(button);
    };
    add("reviewAll",QStringLiteral("全部显示"),[&] { for (auto* box : boxes) box->setChecked(true); });
    const int current = m_layer->currentData().toInt();
    add("reviewCurrent",QStringLiteral("仅当前铜层"),[&] {
        for (auto it = boxes.cbegin(); it != boxes.cend(); ++it) it.value()->setChecked(it.key() == current);
    });
    add("reviewFit",QStringLiteral("全板"),[view] { view->resetView(); });
    auto* snap = new QCheckBox(QStringLiteral("捕捉可见端点"),&dialog);
    snap->setChecked(true);
    connect(snap,&QCheckBox::toggled,view,&BoardCanvas::setMeasurementSnapEnabled);
    panel->addWidget(snap);
    panel->addStretch();
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,&dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("记住图层组合并返回"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    form->addWidget(buttons);
    if (dialog.exec() != QDialog::Accepted || board->workingRevision != m_session.revision()) return;
    m_hiddenReviewLayers = 0;
    for (auto it = boxes.cbegin(); it != boxes.cend(); ++it)
        if (!it.value()->isChecked()) m_hiddenReviewLayers |= 1u << it.key();
}

}

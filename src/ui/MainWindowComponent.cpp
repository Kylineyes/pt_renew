#include "ui/MainWindow.h"
#include "ui/BoardCanvas.h"
#include "ui/LibraryBrowser.h"
#include "ui/NetlistBrowser.h"
#include "application/ComponentMovePreflight.h"
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QStatusBar>

namespace pt {
bool MainWindow::componentPadsVisible() const {
    const auto& board=m_editSession.document();
    const auto index=m_canvas->focusedComponent();
    if (!board || !index || !m_canvas->layerVisible(1)) return false;
    if (!m_canvas->layerVisible(11)) {
        for (const auto& track : board->tracks) if (track.layer==11) return false;
    }
    if (m_canvas->layerVisible(13)) return true;
    for (const auto& pad : board->pads)
        if (pad.source.component==*index && pad.layer==13) return false;
    return true;
}
void MainWindow::editFocusedComponent() {
    const auto before = fileState();
    const auto index = m_canvas->focusedComponent();
    if (!index || !before.document || *index < 0 || *index >= before.document->components.size()) return;
    const auto net = m_netlistBrowser->activeFor(before.document.get());
    const auto current = [&] {
        return isCurrent(before) && !m_loading && !m_confirmingDiscard && m_canvas->focusedComponent() == index
            && m_canvas->document() == before.document.get() && componentPadsVisible() && !m_libraryBrowser->isActiveWindow()
            && m_netlistBrowser->activeFor(before.document.get()) == net && trackPlacement().state() == TrackPlacementState::Idle;
    };
    if (!current() || QApplication::activeModalWidget()) return;
    if (const auto reason = ComponentMovePreflight::editingRestriction(m_editSession,net); !reason.isEmpty()) {
        statusBar()->showMessage(QStringLiteral("不能直接编辑：") + reason,18000);
        return;
    }
    const auto& part = before.document->components.at(*index);
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("componentEditDialog"));
    dialog.setWindowTitle(QStringLiteral("编辑元件位置与转角 · 工作副本"));
    auto* form = new QFormLayout(&dialog);
    auto* description = new QLabel(&dialog);
    description->setTextFormat(Qt::PlainText);
    description->setText(QStringLiteral("%1 · %2 · 原点 (%3, %4) mil · 来源行 %5")
        .arg(part.designator,part.footprint).arg(part.origin.x()).arg(part.origin.y()).arg(part.sourceLine));
    form->addRow(description);
    if (net && !net->components.isEmpty()) form->addRow(new QLabel(QStringLiteral("已核对外部 NET 的 %1 个元件声明：位号、封装、备注一致。")
        .arg(net->components.size()),&dialog));
    for (const auto& track : before.document->tracks) if (track.layer==11) {
        form->addRow(new QLabel(QStringLiteral("已识别闭合板框，焊盘外框和走线须距板框中心线至少 10 mil。"),&dialog));
        break;
    }
    int holes=0;
    for (const auto& pad : before.document->pads) if (pad.source.component==*index && pad.drill>0) ++holes;
    if (holes) form->addRow(new QLabel(QStringLiteral("含 %1 个多层通孔焊盘，按理想镀通建模；移动孔心，不改变孔径。").arg(holes),&dialog));
    auto* x = new QSpinBox(&dialog);
    auto* y = new QSpinBox(&dialog);
    x->setObjectName(QStringLiteral("componentEditX"));
    y->setObjectName(QStringLiteral("componentEditY"));
    for (auto* spin : {x,y}) spin->setRange(-1000000,1000000);
    x->setValue(int(part.origin.x()));
    y->setValue(int(part.origin.y()));
    form->addRow(QStringLiteral("目标 X (mil)"),x);
    form->addRow(QStringLiteral("目标 Y (mil)"),y);
    auto* angle = new QComboBox(&dialog);
    angle->setObjectName(QStringLiteral("componentEditTurns"));
    angle->addItems({QStringLiteral("不旋转"),QStringLiteral("逆时针 90°"),QStringLiteral("逆时针 180°"),QStringLiteral("逆时针 270°")});
    form->addRow(QStringLiteral("相对当前姿态"),angle);
    auto* preview = new BoardCanvas(&dialog);
    preview->setMinimumSize(540,280);
    preview->setDocument(before.document);
    form->addRow(preview);
    auto* message = new QLabel(&dialog);
    message->setTextFormat(Qt::PlainText);
    message->setObjectName(QStringLiteral("componentEditNotice"));
    message->setWordWrap(true);
    form->addRow(message);
    form->addRow(new QLabel(QStringLiteral("不拖动走线，提交后可撤销。保留外部 NET，使用“另存为新 PCB”。\n只在新版受限模型内复核，未验证旧程序重读或生产兼容。"),&dialog));
    auto* actions = new QHBoxLayout;
    auto* verify = new QPushButton(QStringLiteral("检查并预览"),&dialog);
    auto* apply = new QPushButton(QStringLiteral("提交到工作副本"),&dialog);
    auto* cancel = new QPushButton(QStringLiteral("取消"),&dialog);
    verify->setObjectName(QStringLiteral("componentEditCheck"));
    apply->setObjectName(QStringLiteral("componentEditApply"));
    cancel->setDefault(true);
    apply->setAutoDefault(false);
    for (auto* button : {verify,apply,cancel}) actions->addWidget(button);
    form->addRow(actions);
    std::optional<ComponentMovePreflight> plan;
    const auto clear = [&] {
        plan.reset();
        apply->setEnabled(false);
        preview->setDocument(before.document);
        message->setText(QStringLiteral("输入目标位置或转角，检查通过后才可提交。"));
    };
    connect(x,&QSpinBox::valueChanged,&dialog,clear);
    connect(y,&QSpinBox::valueChanged,&dialog,clear);
    connect(angle,&QComboBox::currentIndexChanged,&dialog,clear);
    connect(m_netlistBrowser,&NetlistBrowser::activeNetlistChanged,&dialog,&QDialog::reject);
    connect(m_canvas,&BoardCanvas::selectionChanged,&dialog,&QDialog::reject);
    connect(m_canvas,&BoardCanvas::trackPlacementContextChanged,&dialog,&QDialog::reject);
    connect(verify,&QPushButton::clicked,&dialog,[&] {
        clear();
        if (!current()) { dialog.reject(); return; }
        const auto delta = QPoint(x->value(),y->value()) - part.origin.toPoint();
        const int turns = angle->currentIndex();
        plan = ComponentMovePreflight::check(m_editSession,net,part.sourceLine,delta,turns);
        if (!plan->ready()) { message->setText(plan->error()); return; }
        auto candidate = std::make_shared<BoardDocument>(*before.document);
        if (!transformComponentGeometry(*candidate,*index,delta,turns)) { plan.reset(); return; }
        preview->setDocument(candidate);
        if (!plan || !current()) return;
        message->setText(QStringLiteral("已核对 %1 个引脚，原位和目标外框隔离，预览未改变工作副本。")
            .arg(plan->impact().declaredPads));
        apply->setEnabled(true);
    });
    connect(apply,&QPushButton::clicked,&dialog,&QDialog::accept);
    connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    clear();
    if (!current() || dialog.exec() != QDialog::Accepted || !current() || !plan || !plan->ready()) return;
    QString error;
    if (!plan->apply(m_editSession,net,&error)) { statusBar()->showMessage(error,15000); return; }
    publishWorkingDocument(QStringLiteral("已更新元件。仅可将受检副本另存新板；继续编辑走线前请重开新板。"));
}
}

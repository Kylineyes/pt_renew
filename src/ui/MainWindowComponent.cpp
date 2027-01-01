#include "ui/MainWindow.h"
#include "ui/BoardCanvas.h"
#include "ui/BoardCommandDialog.h"
#include "ui/LibraryBrowser.h"
#include "ui/NetlistBrowser.h"
#include "application/BoardAutomation.h"
#include "application/ComponentMovePreflight.h"
#include "io/LegacyLibraryReader.h"
#include <QApplication>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QComboBox>
#include <QDialog>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QStatusBar>

namespace pt {
void MainWindow::changeComponentList(bool adding) {
    const auto before=fileState();
    const auto selected=m_canvas->focusedComponent();
    const auto current=[&] {
        return before.document && isCurrent(before) && !m_loading && !m_confirmingDiscard && !m_netlistBrowser->netlist()
            && m_canvas->document()==before.document.get() && !m_libraryBrowser->isActiveWindow()
            && m_editSession.canEditRecords(before.revision) && !m_canvas->definingBlock() && !m_canvas->measurementMode()
            && trackPlacement().state()==TrackPlacementState::Idle
            && (adding ? m_canvas->layerVisible(11) : selected && selected==m_canvas->focusedComponent());
    };
    if (!current() || QApplication::activeModalWidget()) return;
    QString error;
    if (!adding) {
        const auto& component=before.document->components.at(*selected);
        for (const auto& p : before.document->pads) if (p.source.component==*selected && !m_canvas->layerVisible(p.layer)) {
            statusBar()->showMessage(QStringLiteral("请先显示元件的所有焊盘层。"),10000);
            return;
        }
        QMessageBox prompt(QMessageBox::Question,QStringLiteral("删除整件"),
            QStringLiteral("从工作副本删除 %1（%2）及其全部成员？\n不修改外部网表；仅支持引脚隔离的元件。")
                .arg(component.designator,component.footprint),QMessageBox::Yes|QMessageBox::Cancel,this);
        prompt.setObjectName(QStringLiteral("deleteComponentPrompt"));
        prompt.setTextFormat(Qt::PlainText);
        prompt.setDefaultButton(QMessageBox::Cancel);
        prompt.button(QMessageBox::Yes)->setText(QStringLiteral("检查并删除"));
        prompt.button(QMessageBox::Cancel)->setText(QStringLiteral("取消"));
        connect(m_canvas,&BoardCanvas::selectionChanged,&prompt,&QDialog::reject);
        connect(m_canvas,&BoardCanvas::trackPlacementContextChanged,&prompt,&QDialog::reject);
        connect(m_netlistBrowser,&NetlistBrowser::activeNetlistChanged,&prompt,&QDialog::reject);
        if (prompt.exec()!=QMessageBox::Yes || !current()) return;
        if (m_editSession.removeIsolatedComponent(before.revision,*selected,&error)) publishWorkingDocument();
        else statusBar()->showMessage(error,12000);
        return;
    }
    const auto path=QFileDialog::getOpenFileName(this,QStringLiteral("选择只读封装库"),{},QStringLiteral("PCB 4 封装库 (*.lib *.LIB)"));
    if (path.isEmpty() || !current()) return;
    const auto read=LegacyLibraryReader::readFile(path);
    if (!read.succeeded() || read.library->entries.isEmpty()) {
        statusBar()->showMessage(read.error.isEmpty() ? QStringLiteral("库中没有可用条目。") : read.error,10000);
        return;
    }
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("旧板放置库元件 · 仅新增隔离元件"));
    dialog.setObjectName(QStringLiteral("placeBoardComponent"));
    auto* form=new QFormLayout(&dialog);
    auto* entry=new QComboBox(&dialog);
    entry->setObjectName(QStringLiteral("boardPartSlot"));
    for (const auto& e : read.library->entries) entry->addItem(QStringLiteral("槽 %1 · %2").arg(e.slot+1).arg(e.name));
    form->addRow(QStringLiteral("封装"),entry);
    auto* preview=new BoardCanvas(&dialog);
    preview->setMinimumSize(510,220);
    form->addRow(QStringLiteral("库局部预览"),preview);
    auto* anchor=new QComboBox(&dialog);
    anchor->setObjectName(QStringLiteral("boardPartAnchor"));
    form->addRow(QStringLiteral("锚点引脚"),anchor);
    auto* ref=new QLineEdit(&dialog);
    auto* comment=new QLineEdit(&dialog);
    ref->setObjectName(QStringLiteral("boardPartRef")); comment->setObjectName(QStringLiteral("boardPartComment"));
    form->addRow(QStringLiteral("位号"),ref); form->addRow(QStringLiteral("备注"),comment);
    auto* x=new QSpinBox(&dialog); auto* y=new QSpinBox(&dialog);
    x->setObjectName(QStringLiteral("boardPartX")); y->setObjectName(QStringLiteral("boardPartY"));
    for (auto* field : {x,y}) field->setRange(-1000000,1000000);
    form->addRow(QStringLiteral("锚点 X (mil)"),x); form->addRow(QStringLiteral("锚点 Y (mil)"),y);
    auto* turns=new QComboBox(&dialog);
    turns->setObjectName(QStringLiteral("boardPartAngle"));
    turns->addItems({QStringLiteral("0°"),QStringLiteral("90°"),QStringLiteral("180°"),QStringLiteral("270°")});
    form->addRow(QStringLiteral("逆时针旋转"),turns);
    form->addRow(new QLabel(QStringLiteral("外框距板边、已有盘孔和信号铜至少 10 mil。请单独复核丝印及网表。"),&dialog));
    auto* note=new QLabel(&dialog);
    note->setObjectName(QStringLiteral("boardPartStatus")); note->setTextFormat(Qt::PlainText);
    note->setWordWrap(true); note->setMinimumHeight(note->fontMetrics().lineSpacing()*2);
    form->addRow(note);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    auto* ok=buttons->button(QDialogButtonBox::Ok);
    ok->setObjectName(QStringLiteral("placeBoardPart")); ok->setText(QStringLiteral("检查并放置")); ok->setAutoDefault(false);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    form->addRow(buttons);
    const auto display=[&] {
        const auto& e=read.library->entries.at(entry->currentIndex());
        preview->setDocument(e.preview);
        anchor->clear();
        if (e.preview) for (const auto& pin : e.preview->pads) anchor->addItem(pin.name);
        note->setText(e.error);
        ok->setEnabled(anchor->count()>0);
    };
    for (auto* field : {x,y}) connect(field,&QSpinBox::valueChanged,note,&QLabel::clear);
    for (auto* field : {ref,comment}) connect(field,&QLineEdit::textChanged,note,&QLabel::clear);
    for (auto* box : {turns,anchor}) connect(box,&QComboBox::currentIndexChanged,note,&QLabel::clear);
    connect(entry,&QComboBox::currentIndexChanged,&dialog,display);
    connect(m_netlistBrowser,&NetlistBrowser::activeNetlistChanged,&dialog,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    bool committed=false;
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&] {
        if (!current() || QApplication::activeModalWidget()!=&dialog) { dialog.reject(); return; }
        const auto& e=read.library->entries.at(entry->currentIndex());
        if (!e.preview) return;
        for (const auto& p : e.preview->pads) if (!m_canvas->layerVisible(p.layer)) {
            note->setText(QStringLiteral("请先显示元件的所有焊盘层。")); return;
        }
        if (!m_editSession.addLibraryComponent(before.revision,*read.library,e.slot,anchor->currentText(),{x->value(),y->value()},
            turns->currentIndex(),ref->text(),comment->text(),&error)) { note->setText(error); return; }
        committed=true;
        dialog.accept();
    });
    display();
    dialog.exec();
    if (committed && m_editSession.original()==before.original && m_editSession.revision()==before.revision+1) publishWorkingDocument();
}

bool MainWindow::componentPadsVisible() const {
    const auto& board=m_editSession.document();
    const auto index=m_canvas->focusedComponent();
    if (!board || !index || !m_canvas->layerVisible(1)) return false;
    if (!m_canvas->layerVisible(12)) {
        for (const auto& fill : board->fills) if (fill.layer==12) return false;
    }
    if (!m_canvas->layerVisible(11)) {
        for (const auto& track : board->tracks) if (track.layer==11) return false;
    }
    for (const auto& pad : board->pads)
        if (pad.source.component==*index && !m_canvas->layerVisible(pad.layer)) return false;
    return true;
}
void MainWindow::editFocusedComponent() {
    const auto keyContext=m_keyContextGeneration;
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
    const bool mixed=m_editSession.canEditRecords(before.revision) && m_canvas->layerVisible(11)
        && !before.document->pads.isEmpty() && before.document->pads.first().planeFlags==0
        && before.document->components.size()>=2 && before.document->components.size()<=64
        && before.document->primitiveCount()<=512;
    if (!mixed) {
        const auto reason=ComponentMovePreflight::editingRestriction(m_editSession,net);
        if (!reason.isEmpty()) { statusBar()->showMessage(QStringLiteral("不能直接编辑：")+reason,18000); return; }
    } else if (m_canvas->measurementMode() || m_canvas->definingBlock() || !m_editSession.componentNetworkMatches(net.get())
               || (!before.document->vias.isEmpty() && !m_canvas->layerVisible(13))) {
        statusBar()->showMessage(QStringLiteral("请结束交互、显示过孔并恢复对应的外部 NET。"),15000); return;
    }
    const auto& part = before.document->components.at(*index);
    BoardCommandDialog dialog(this);
    dialog.setObjectName(QStringLiteral("componentEditDialog"));
    dialog.setWindowTitle(QStringLiteral("编辑元件位置与转角 · 工作副本"));
    auto* form = new QFormLayout(&dialog);
    auto* description = new QLabel(&dialog);
    description->setTextFormat(Qt::PlainText);
    description->setText(QStringLiteral("%1 · %2 · 原点 (%3, %4) mil · 来源行 %5")
        .arg(part.designator,part.footprint).arg(part.origin.x()).arg(part.origin.y()).arg(part.sourceLine));
    form->addRow(description);
    if (mixed) form->addRow(new QLabel(QStringLiteral("记录混合编辑：确认时核对完整外部 NET、封装外框及连接。"),&dialog));
    else if (net && !net->components.isEmpty()) form->addRow(new QLabel(QStringLiteral("已核对外部 NET 的 %1 个元件声明：位号、封装、备注一致。")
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
    form->addRow(QStringLiteral("沿用转角，忽略 X、Y"),movePointerButton(dialog));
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
    BoardAutomation recordPlan;
    std::optional<ComponentMovePreflight> plan;
    const auto clear = [&] {
        recordPlan={};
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
        if (mixed) {
            recordPlan=BoardAutomation(m_editSession,net).movePart(*index,{x->value(),y->value()},turns);
            message->setText(recordPlan.report());
            if (recordPlan.preview()) preview->setDocument(recordPlan.preview());
            apply->setEnabled(current() && recordPlan.preview());
            return;
        }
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
    if (!current()) return;
    const auto result=dialog.exec();
    if (!current()) return;
    if (result==PointerRequested) {
        if (angle->currentIndex()>=0 && angle->currentIndex()<4) beginPointerMove(before,keyContext,angle->currentIndex(),mixed);
        return;
    }
    if (result!=QDialog::Accepted || !apply->isEnabled()) return;
    QString error;
    if (mixed) {
        if (recordPlan.apply(m_editSession,net,&error)) publishWorkingDocument();
        else statusBar()->showMessage(error,15000);
        return;
    }
    if (!plan || !plan->ready()) return;
    if (!plan->apply(m_editSession,net,&error)) { statusBar()->showMessage(error,15000); return; }
    publishWorkingDocument(QStringLiteral("已更新元件。仅可将受检副本另存新板；继续编辑走线前请重开新板。"));
}
}

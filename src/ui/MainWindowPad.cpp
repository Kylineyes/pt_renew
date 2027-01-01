#include "ui/MainWindow.h"
#include "ui/BoardCanvas.h"
#include "ui/BoardCommandDialog.h"
#include "ui/LibraryBrowser.h"
#include <QApplication>
#include <QComboBox>
#include <QLineEdit>
#include <QMessageBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QSpinBox>
#include <QStatusBar>

namespace pt {
bool MainWindow::pointerCurrent() const {
    return m_pointer && isCurrent(m_pointer->state) && !m_loading && !m_confirmingDiscard
        && m_editSession.canEditRecords(m_pointer->state.revision) && m_canvas->document()==m_pointer->state.document.get()
        && !m_libraryBrowser->isActiveWindow() && !QApplication::activeModalWidget() && !QApplication::activePopupWidget()
        && m_canvas->layerVisible(m_pointer->layer) && !m_canvas->measurementMode() && !m_canvas->definingBlock()
        && trackPlacement().state()==TrackPlacementState::Idle && !m_canvas->trackPlacementMode();
}

void MainWindow::cancelPointer() {
    if (!m_pointer) return;
    m_pointer.reset();
    m_canvas->setPointerTool({});
    updateEditingActions();
}

void MainWindow::pointerPoint(QPointF point,bool commit) {
    if (m_pointerBusy || !m_pointer || !m_canvas->pointerMode() || (commit && m_landCommand)) return;
    if (!pointerCurrent() || !m_canvas->hasFocus()) { cancelPointer(); return; }
    QScopedValueRollback<bool> busy(m_pointerBusy,true);
    const auto before=m_pointer->state;
    auto [pad,via]=m_pointer->land;
    pad.center=point;
    QString reason;
    if (commit && m_editSession.addLand(before.revision,pad,via,&reason)) {
        // 发布会同步通知选择、网表、文件动作等槽。暂停画布取点，只有本次修订可续放。
        m_pointer->state=fileState();
        m_pointer->installing=true;
        publishWorkingDocument(via ? QStringLiteral("已放置一个过孔，可逐个撤销。") : QStringLiteral("已放置一个焊盘，可逐个撤销。"));
        if (pointerCurrent() && !m_pointer->installing && m_canvas->hasFocus()) m_canvas->setPointerTool(m_pointer->caption);
        else cancelPointer();
        return;
    }
    if (!commit) reason=m_editSession.landRejection(before.revision,pad,via);
    else if (reason.isEmpty()) reason=QStringLiteral("提交失败，请重新核对板图和位置。");
    auto outline=padOutline(pad);
    if (pad.drill) outline.addEllipse(point,pad.drill/2.0,pad.drill/2.0);
    m_canvas->showPointerPreview({point,outline,reason});
}

void MainWindow::landDialog(bool via,bool defaults,const CommandValues& values) {
    const auto state=fileState();
    const auto keyContext=m_keyContextGeneration;
    const bool fromKey=!values.isEmpty();
    const QString first=via ? "viaOuter" : "padWidth", second=via ? "viaDrill" : "padHeight";
    if (fromKey) {
        if (!defaults || !values.text.isEmpty() || (values.field!=first && values.field!=second)
            || (!values.numbers.isEmpty() && !values.numbers.contains(values.field))) return;
        // 不能让 QSpinBox 把越界的建议静默限幅；孔环等组合条件留给确认时统一核对。
        for (auto it=values.numbers.cbegin();it!=values.numbers.cend();++it) {
            if (it.key()!=first && it.key()!=second) return;
            const bool drill=via && it.key()==second;
            if (it.value()<(drill ? 1 : 2) || it.value()>(drill ? 399 : 400)) return;
        }
    }
    const auto current=[&] {
        return !m_pointer && !m_pointerBusy && isCurrent(state) && !m_loading && !m_confirmingDiscard && !m_libraryBrowser->isActiveWindow()
            && (defaults || keyContext==m_keyContextGeneration)
            && (!fromKey || (keyContext==m_keyContextGeneration && state.document && m_canvas->document()==state.document.get()))
            && trackPlacement().state()==TrackPlacementState::Idle && !m_canvas->measurementMode() && !m_canvas->definingBlock()
            && (defaults || (m_editSession.canEditRecords(state.revision) && m_canvas->document()==state.document.get()));
    };
    if (!current() || QApplication::activeModalWidget()) return;
    auto& saved=via ? m_defaultVia : m_defaultPad;
    BoardCommandDialog dialog(this);
    dialog.setObjectName(QStringLiteral("boardLandDialog"));
    dialog.setWindowTitle((defaults ? QStringLiteral("设置默认参数 · ") : QStringLiteral("放置隔离自由图元 · "))
        +(via ? QStringLiteral("过孔") : QStringLiteral("焊盘")));
    auto* form=new QFormLayout(&dialog);
    auto* name=new QLineEdit(saved.name,&dialog);
    name->setObjectName(QStringLiteral("landName"));
    form->addRow(QStringLiteral("名称"),name);
    form->setRowVisible(name,!via);
    auto* shape=new QComboBox(&dialog);
    shape->setObjectName(QStringLiteral("landShape"));
    shape->addItems({QStringLiteral("圆形／长圆"),QStringLiteral("矩形"),QStringLiteral("八角"),QStringLiteral("圆角矩形")});
    shape->setCurrentIndex(saved.shape-1);
    form->addRow(QStringLiteral("外形"),shape);
    form->setRowVisible(shape,!via);
    auto* side=new QComboBox(&dialog);
    side->setObjectName(QStringLiteral("landLayer"));
    for (int layer : {13,1,6}) if (!via || layer==13) side->addItem(layerName(layer),layer);
    side->setCurrentIndex(side->findData(saved.layer));
    form->addRow(QStringLiteral("层"),side);
    const auto spin=[&](const char* id,const QString& label,int value,int low,int high) {
        auto* box=new QSpinBox(&dialog);
        box->setObjectName(QString::fromLatin1(id)); box->setRange(low,high); box->setValue(value);
        form->addRow(label,box);
        return box;
    };
    auto* x=spin("landX",QStringLiteral("中心 X (mil)"),0,-1000000,1000000);
    auto* y=spin("landY",QStringLiteral("中心 Y (mil)"),0,-1000000,1000000);
    form->setRowVisible(x,!defaults); form->setRowVisible(y,!defaults);
    auto* w=spin("landWidth",via ? QStringLiteral("外径 (mil)") : QStringLiteral("宽 (mil)"),saved.width,2,400);
    auto* h=spin("landHeight",QStringLiteral("高 (mil)"),saved.height,2,400);
    form->setRowVisible(h,!via);
    auto* drill=spin("landDrill",QStringLiteral("孔径 (mil)"),saved.drill,0,399);
    drill->setEnabled(saved.layer==13);
    connect(side,&QComboBox::currentIndexChanged,&dialog,[&] {
        const bool through=side->currentData().toInt()==13;
        drill->setEnabled(through); drill->setValue(through ? (saved.drill ? saved.drill : 30) : 0);
    });
    if (fromKey) {
        auto* other=via ? drill : h;
        auto* selected=values.field==first ? w : other;
        const auto label=[&](const QString& field) {
            if (via) return field==first ? QStringLiteral("外径") : QStringLiteral("孔径");
            return field==first ? QStringLiteral("宽度") : QStringLiteral("高度");
        };
        QStringList suggestions;
        for (const auto& field : {first,second}) {
            const auto it=values.numbers.constFind(field);
            if (it==values.numbers.cend()) continue;
            (field==first ? w : other)->setValue(*it);
            suggestions.append(QStringLiteral("%1 %2 mil").arg(label(field)).arg(*it));
        }
        auto* hint=new QLabel(suggestions.isEmpty() ? QStringLiteral("KEY · 已定位到%1，尚未修改。").arg(label(values.field))
            : QStringLiteral("KEY · 建议%1，可修改后再应用。").arg(suggestions.join(QStringLiteral("、"))),&dialog);
        hint->setObjectName(QStringLiteral("landKeyHint"));
        form->insertRow(0,hint);
        selected->setFocus();
        selected->selectAll();
    }
    form->addRow(new QLabel(defaults ? QStringLiteral("只影响本窗口后续放置，不更改现有对象。\n通孔单侧孔环至少 5 mil，贴片无孔。")
        : QStringLiteral("绝对坐标，外框隔离至少 10 mil。未指定网络或内平面。\n不用于连接已有铜。仅修改工作副本。"),&dialog));
    auto* notice=new QLabel(&dialog);
    notice->setObjectName(QStringLiteral("landNotice")); notice->setTextFormat(Qt::PlainText);
    notice->setWordWrap(true); notice->setMinimumSize(390,notice->fontMetrics().lineSpacing()*2);
    form->addRow(notice);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    auto* ok=buttons->button(QDialogButtonBox::Ok);
    ok->setObjectName(QStringLiteral("landConfirm"));
    ok->setText(defaults ? QStringLiteral("应用参数") : QStringLiteral("按坐标检查并新增"));
    ok->setAutoDefault(false);
    QPushButton* pointer=nullptr;
    if (!defaults) {
        pointer=new QPushButton(QStringLiteral("在画布连续放置（25 mil 网格）"),&dialog);
        pointer->setObjectName(QStringLiteral("landPointer"));
        pointer->setAutoDefault(false);
        form->addRow(QStringLiteral("不使用上方 X、Y"),pointer);
    }
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    form->addRow(buttons);
    for (auto* field : {x,y,w,h,drill}) connect(field,&QSpinBox::valueChanged,notice,&QLabel::clear);
    connect(name,&QLineEdit::textChanged,notice,&QLabel::clear);
    connect(side,&QComboBox::currentIndexChanged,notice,&QLabel::clear);
    connect(shape,&QComboBox::currentIndexChanged,notice,&QLabel::clear);
    bool committed=false;
    std::optional<Pad> pending;
    QObject guard;
    const auto cancel=[&] { if (!committed && dialog.isVisible()) dialog.reject(); };
    connect(m_canvas,&BoardCanvas::selectionChanged,&guard,cancel);
    connect(m_canvas,&BoardCanvas::trackPlacementContextChanged,&guard,cancel);
    connect(this,&MainWindow::editingContextRefreshed,&guard,[&] { if (!current()) cancel(); });
    connect(buttons,&QDialogButtonBox::rejected,&guard,cancel);
    const auto confirm=[&](bool onCanvas) {
        if (committed || pending || !dialog.isVisible() || !current() || QApplication::activeModalWidget()!=&dialog) { cancel(); return; }
        Pad p{{qreal(x->value()),qreal(y->value())},w->value(),via ? w->value() : h->value(),shape->currentIndex()+1,
              drill->value(),0,side->currentData().toInt(),name->text()};
        if (onCanvas) p.center={};
        if (const auto reason=BoardEditSession::validateLand(p,via); !reason.isEmpty()) { notice->setText(reason); return; }
        if (!defaults && !m_canvas->layerVisible(p.layer)) { notice->setText(QStringLiteral("目标图层已隐藏。")); return; }
        if (defaults || onCanvas) pending=p;
        else {
            QString error;
            if (!m_editSession.addLand(state.revision,p,via,&error)) { notice->setText(error); return; }
            committed=true;
        }
        dialog.accept();
    };
    connect(buttons,&QDialogButtonBox::accepted,&guard,[&] { confirm(false); });
    if (pointer) connect(pointer,&QPushButton::clicked,&guard,[&] { confirm(true); });
    if (!current()) return;
    if (dialog.exec()==QDialog::Accepted && pending && current()) {
        if (defaults) { saved=*pending; return; }
        const auto& p=*pending;
        m_canvas->setFocus(Qt::ShortcutFocusReason);
        if (!current() || !m_canvas->isVisible() || QApplication::activeModalWidget() || !m_canvas->layerVisible(p.layer)) return;
        const auto caption=via ? QStringLiteral("过孔 · %1 · 外径 %2 / 孔径 %3 mil").arg(layerName(p.layer)).arg(p.width).arg(p.drill)
            : QStringLiteral("焊盘 · %1 · %2 · %3 × %4 · 孔径 %5 mil · ").arg(layerName(p.layer),shape->itemText(p.shape-1))
                .arg(p.width).arg(p.height).arg(p.drill)+p.name;
        stopBoardKeys();
        m_pointer=PointerSession{state,p.layer,caption,{p,via}};
        m_canvas->setPointerTool(caption);
        updateEditingActions();
    }
    if (committed && m_editSession.original()==state.original && m_editSession.revision()==state.revision+1) publishWorkingDocument();
}

void MainWindow::removeLand(PrimitiveId id) {
    const auto state=fileState();
    if (!state.document || !m_editSession.canEditRecords(state.revision) || id!=m_canvas->selection()) return;
    const bool via=id.kind==PrimitiveKind::Via;
    const auto center=via ? state.document->vias.at(id.index).center : state.document->pads.at(id.index).center;
    const auto layer=primitiveLayer(*state.document,id);
    QMessageBox prompt(QMessageBox::Question,QStringLiteral("删除隔离盘孔"),
        QStringLiteral("确认从副本移除中心 (%1, %2) mil 的%3？\n不允许删除已连接或归属元件的对象。")
            .arg(center.x()).arg(center.y()).arg(via ? QStringLiteral("过孔") : QStringLiteral("焊盘")),
        QMessageBox::Yes|QMessageBox::Cancel,this);
    prompt.setObjectName(QStringLiteral("deleteLandPrompt"));
    prompt.button(QMessageBox::Yes)->setText(QStringLiteral("检查并删除"));
    prompt.button(QMessageBox::Cancel)->setText(QStringLiteral("取消"));
    prompt.setDefaultButton(QMessageBox::Cancel);
    connect(m_canvas,&BoardCanvas::selectionChanged,&prompt,&QDialog::reject);
    if (prompt.exec()!=QMessageBox::Yes || !isCurrent(state) || m_loading || m_confirmingDiscard || m_canvas->selection()!=id
        || !m_canvas->layerVisible(layer) || m_libraryBrowser->isActiveWindow() || m_canvas->measurementMode()
        || trackPlacement().state()!=TrackPlacementState::Idle) return;
    QString error;
    if (m_editSession.removeLand(state.revision,id,&error)) publishWorkingDocument();
    else statusBar()->showMessage(error,10000);
}

void MainWindow::editFreePad(PrimitiveId id,bool moveOnly,const CommandValues& values) {
    const auto state=fileState();
    const auto keyContext=m_keyContextGeneration;
    const bool via=id.kind==PrimitiveKind::Via;
    const bool fromKey=!values.isEmpty();
    const bool secondField=values.field==(via ? "drillVia" : "heightPad");
    if (fromKey) {
        if (moveOnly || !values.text.isEmpty()) return;
        if (!secondField && values.field!=(via ? "sizeVia" : "widthPad")) return;
        if (!values.numbers.isEmpty() && (values.numbers.size()!=1 || !values.numbers.contains(values.field))) return;
    }
    const auto current=[&] {
        return isCurrent(state) && state.document && m_canvas->document()==state.document.get()
            && (!fromKey || keyContext==m_keyContextGeneration) && !m_canvas->definingBlock()
            && m_canvas->selection()==id && !m_libraryBrowser->isActiveWindow() && !m_loading && !m_confirmingDiscard
            && trackPlacement().state()==TrackPlacementState::Idle && !m_canvas->measurementMode()
            && (via ? m_editSession.viaEditable(id,state.revision) : m_editSession.padEditable(id,state.revision))
            && m_canvas->layerVisible(primitiveLayer(*state.document,id));
    };
    if (!current() || QApplication::activeModalWidget()) return;
    const auto* pad=via ? nullptr : &state.document->pads.at(id.index);
    const auto* hole=via ? &state.document->vias.at(id.index) : nullptr;
    const auto center=via ? hole->center : pad->center;
    const int originalWidth=via ? hole->diameter : pad->width;
    const int secondSize=via ? hole->drill : pad->height;
    BoardCommandDialog dialog(this);
    dialog.setObjectName(via ? QStringLiteral("freeViaDialog") : QStringLiteral("freePadDialog"));
    dialog.setWindowTitle(via ? (moveOnly ? QStringLiteral("移动隔离自由过孔") : QStringLiteral("编辑隔离自由过孔"))
                              : (moveOnly ? QStringLiteral("移动隔离自由焊盘") : QStringLiteral("编辑隔离自由焊盘")));
    auto* form=new QFormLayout(&dialog);
    auto* description=new QLabel(&dialog);
    description->setTextFormat(Qt::PlainText);
    if (via) description->setText(QStringLiteral("原第 %1 行 · 过孔 %2/%3 mil · 单侧孔环至少 5 mil。")
        .arg(hole->source.line).arg(hole->diameter).arg(hole->drill));
    else description->setText(QStringLiteral("原第 %1 行 · %2 · 层 %3 · 孔径 %4 mil\n保持原名称、层、形状、孔径和平面标志。")
        .arg(pad->source.line).arg(pad->shape==1 ? QStringLiteral("圆形") : QStringLiteral("矩形")).arg(pad->layer).arg(pad->drill));
    form->addRow(description);
    const auto field=[&](const char* name,const QString& label,int value,bool size) {
        auto* input=new QSpinBox(&dialog);
        input->setObjectName(QString::fromLatin1(name)); input->setRange(size ? 1 : -1000000,size ? 1000 : 1000000);
        input->setValue(value); input->setSuffix(QStringLiteral(" mil")); input->setEnabled(!size || !moveOnly);
        form->addRow(label,input);
        return input;
    };
    auto* x=field("freePadX",QStringLiteral("中心 X"),int(center.x()),false);
    auto* y=field("freePadY",QStringLiteral("中心 Y"),int(center.y()),false);
    auto* width=field("freePadWidth",via ? QStringLiteral("外径") : QStringLiteral("宽度"),originalWidth,true);
    auto* height=field("freePadHeight",via ? QStringLiteral("孔径") : QStringLiteral("高度"),secondSize,true);
    auto* selected=secondField ? height : width;
    if (pad && pad->shape==1) {
        // 圆盘只有一个直径，Y 宏也必须能在指定的输入框继续修改。
        auto* linked=secondField ? width : height;
        linked->setEnabled(false);
        connect(selected,&QSpinBox::valueChanged,linked,&QSpinBox::setValue);
    }
    if (fromKey) {
        const auto value=values.numbers.constFind(values.field);
        const bool suggested=value!=values.numbers.cend();
        if (suggested) {
            if (*value<selected->minimum() || *value>selected->maximum()) return;
            selected->setValue(*value);
        }
        const auto label=via ? (secondField ? QStringLiteral("H 孔径") : QStringLiteral("S 外径"))
                             : (secondField ? QStringLiteral("Y 高度") : QStringLiteral("X 宽度"));
        auto* hint=new QLabel(suggested ? QStringLiteral("KEY · %1 建议 %2 mil，可修改后再提交。").arg(label).arg(*value)
                                       : QStringLiteral("KEY · 已定位到 %1，尚未修改。").arg(label),&dialog);
        hint->setObjectName(QStringLiteral("freePadKeyHint"));
        form->insertRow(0,hint);
        selected->setFocus();
        selected->selectAll();
    }
    form->addRow(new QLabel(QStringLiteral("原位和目标均须隔离，距其他盘、孔、线外框及已有板边至少 10 mil。\n不会拖线，不代表生产检查。可接着增删图元或编辑自由丝印。")));
    auto* notice=new QLabel(&dialog);
    notice->setObjectName(QStringLiteral("freePadNotice"));
    notice->setWordWrap(true); notice->setTextFormat(Qt::PlainText);
    notice->setMinimumHeight(notice->fontMetrics().lineSpacing()*2);
    form->addRow(notice);
    for (auto* spin : {x,y,width,height}) connect(spin,&QSpinBox::valueChanged,notice,&QLabel::clear);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    auto* ok=buttons->button(QDialogButtonBox::Ok);
    ok->setObjectName(QStringLiteral("freePadApply"));
    ok->setText(QStringLiteral("检查并提交到副本")); ok->setAutoDefault(false);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    form->addRow(buttons);
    bool committed=false;
    const auto cancel=[&] { if (!committed && dialog.isVisible()) dialog.reject(); };
    QObject guard;
    connect(m_canvas,&BoardCanvas::selectionChanged,&guard,cancel);
    connect(m_canvas,&BoardCanvas::trackPlacementContextChanged,&guard,cancel);
    connect(this,&MainWindow::editingContextRefreshed,&guard,[&] {
        if (!current()) cancel();
    });
    connect(buttons,&QDialogButtonBox::rejected,&guard,cancel);
    connect(buttons,&QDialogButtonBox::accepted,&guard,[&] {
        if (committed || !dialog.isVisible() || QApplication::activeModalWidget()!=&dialog || !current()) { cancel(); return; }
        QString error;
        const QPoint target(x->value(),y->value());
        const int first=moveOnly ? originalWidth : width->value();
        const int second=moveOnly ? secondSize : height->value();
        const bool changed=via ? m_editSession.changeFreeVia(id,state.revision,target,first,second,&error)
                               : m_editSession.changeFreePad(id,state.revision,target,first,second,&error);
        if (!changed) { notice->setText(error); return; }
        committed=true;
        dialog.accept();
    });
    if (!current()) return;
    dialog.exec();
    if (committed && m_editSession.original()==state.original && m_editSession.revision()==state.revision+1)
        publishWorkingDocument(via ? QStringLiteral("自由过孔已更新。可撤销或另存为新 PCB。")
                                   : QStringLiteral("自由焊盘已更新。可撤销或另存为新 PCB。"));
}
}

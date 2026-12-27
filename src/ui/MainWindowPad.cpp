#include "ui/MainWindow.h"
#include "ui/BoardCanvas.h"
#include "ui/LibraryBrowser.h"
#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QStatusBar>

namespace pt {
void MainWindow::editFreePad(PrimitiveId id,bool moveOnly) {
    const auto state=fileState();
    const auto current=[&] {
        return isCurrent(state) && state.document && m_canvas->document()==state.document.get()
            && m_canvas->selection()==id && !m_libraryBrowser->isActiveWindow() && !m_loading && !m_confirmingDiscard
            && trackPlacement().state()==TrackPlacementState::Idle && !m_canvas->measurementMode()
            && m_editSession.padEditable(id,state.revision) && m_canvas->layerVisible(primitiveLayer(*state.document,id));
    };
    if (!current() || QApplication::activeModalWidget()) return;
    const auto& pad=state.document->pads[id.index];
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("freePadDialog"));
    dialog.setWindowTitle(moveOnly ? QStringLiteral("移动隔离自由焊盘") : QStringLiteral("编辑隔离自由焊盘"));
    auto* form=new QFormLayout(&dialog);
    auto* description=new QLabel(&dialog);
    description->setTextFormat(Qt::PlainText);
    description->setText(QStringLiteral("原第 %1 行 · %2 · 层 %3 · 孔径 %4 mil\n保持原名称、层、形状、孔径和平面标志。")
        .arg(pad.source.line).arg(pad.shape==1 ? QStringLiteral("圆形") : QStringLiteral("矩形")).arg(pad.layer).arg(pad.drill));
    form->addRow(description);
    const auto field=[&](const char* name,const QString& label,int value,bool size) {
        auto* input=new QSpinBox(&dialog);
        input->setObjectName(QString::fromLatin1(name)); input->setRange(size ? 1 : -1000000,size ? 1000 : 1000000);
        input->setValue(value); input->setSuffix(QStringLiteral(" mil")); input->setEnabled(!size || !moveOnly);
        form->addRow(label,input);
        return input;
    };
    auto* x=field("freePadX",QStringLiteral("中心 X"),int(pad.center.x()),false);
    auto* y=field("freePadY",QStringLiteral("中心 Y"),int(pad.center.y()),false);
    auto* width=field("freePadWidth",QStringLiteral("宽度"),pad.width,true);
    auto* height=field("freePadHeight",QStringLiteral("高度"),pad.height,true);
    if (pad.shape==1) {
        height->setEnabled(false);
        connect(width,&QSpinBox::valueChanged,height,&QSpinBox::setValue);
    }
    form->addRow(new QLabel(QStringLiteral("原位和目标均须隔离，距其他盘、线外框及已有板边至少 10 mil。\n不会拖线，不代表生产检查。另存重开后再编辑其他类型。")));
    auto* notice=new QLabel(&dialog);
    notice->setObjectName(QStringLiteral("freePadNotice"));
    notice->setWordWrap(true); notice->setTextFormat(Qt::PlainText);
    form->addRow(notice);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    auto* ok=buttons->button(QDialogButtonBox::Ok);
    ok->setObjectName(QStringLiteral("freePadApply"));
    ok->setText(QStringLiteral("检查并提交到副本")); ok->setAutoDefault(false);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    form->addRow(buttons);
    connect(m_canvas,&BoardCanvas::selectionChanged,&dialog,&QDialog::reject);
    connect(m_canvas,&BoardCanvas::trackPlacementContextChanged,&dialog,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    bool committed=false;
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&] {
        if (QApplication::activeModalWidget()!=&dialog || !current()) { dialog.reject(); return; }
        QString error;
        if (!m_editSession.changeFreePad(id,state.revision,{x->value(),y->value()},moveOnly ? pad.width : width->value(),
                                        moveOnly ? pad.height : height->value(),&error)) { notice->setText(error); return; }
        committed=true;
        dialog.accept();
    });
    if (!current()) return;
    dialog.exec();
    if (committed && m_editSession.original()==state.original && m_editSession.revision()==state.revision+1)
        publishWorkingDocument(QStringLiteral("自由焊盘已更新。可撤销或另存为新 PCB。"));
}
}

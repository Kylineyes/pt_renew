#include "ui/MainWindow.h"
#include "ui/BoardCanvas.h"
#include "ui/LibraryBrowser.h"
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStatusBar>

namespace pt {
void MainWindow::editSilk(PrimitiveId id) {
    const auto state=fileState();
    const auto current=[&] {
        return isCurrent(state) && state.document && m_canvas->document()==state.document.get()
            && m_canvas->selection()==id && !m_libraryBrowser->isActiveWindow() && !m_loading && !m_confirmingDiscard
            && trackPlacement().state()==TrackPlacementState::Idle && !m_canvas->measurementMode()
            && m_editSession.silkEditable(id,state.revision) && m_canvas->layerVisible(primitiveLayer(*state.document,id));
    };
    if (!current() || QApplication::activeModalWidget()) return;
    const bool arc=id.kind==PrimitiveKind::Arc;
    const auto original=arc ? BoardText{} : state.document->texts[id.index];
    const auto circle=arc ? state.document->arcs[id.index] : Arc{};
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("silkDialog"));
    dialog.setWindowTitle(arc ? QStringLiteral("编辑自由丝印圆弧 · 工作副本") : QStringLiteral("编辑自由丝印文字 · 工作副本"));
    auto* form=new QFormLayout(&dialog);
    const auto title=arc ? QStringLiteral("原第 %1 行 · 层 %2 · 保持原图层。").arg(circle.source.line).arg(circle.layer)
        : QStringLiteral("原第 %1 行 · 层 %2 · %3 · 保持原图层与镜像。")
            .arg(original.source.line).arg(original.layer).arg(original.mirrored ? QStringLiteral("镜像") : QStringLiteral("非镜像"));
    form->addRow(new QLabel(title));
    auto* text=new QLineEdit(original.value,&dialog);
    text->setObjectName(QStringLiteral("silkValue"));
    form->addRow(QStringLiteral("正文（1–32 个 ASCII 字符）"),text);
    form->setRowVisible(text,!arc);
    const auto field=[&](const char* name,const QString& title,int value,int lo,int hi) {
        auto* input=new QSpinBox(&dialog);
        input->setObjectName(QString::fromLatin1(name));
        input->setRange(lo,hi); input->setValue(value); input->setSuffix(QStringLiteral(" mil"));
        form->addRow(title,input);
        return input;
    };
    const auto point=arc ? circle.center : original.position;
    auto* x=field("silkX",arc ? QStringLiteral("圆心 X") : QStringLiteral("基准 X"),int(point.x()),-1000000,1000000);
    auto* y=field("silkY",arc ? QStringLiteral("圆心 Y") : QStringLiteral("基准 Y"),int(point.y()),-1000000,1000000);
    auto* height=field("silkHeight",arc ? QStringLiteral("半径") : QStringLiteral("字高"),arc ? circle.radius : original.height,1,arc ? 1000000 : 1000);
    auto* stroke=field("silkStroke",arc ? QStringLiteral("线宽") : QStringLiteral("笔画宽度"),arc ? circle.width : original.stroke,1,arc ? 1000000 : 1000);
    auto* direction=new QComboBox(&dialog);
    direction->setObjectName(QStringLiteral("silkDirection"));
    direction->addItems({QStringLiteral("0°"),QStringLiteral("90°"),QStringLiteral("180°"),QStringLiteral("270°")});
    direction->setCurrentIndex(original.direction);
    form->addRow(QStringLiteral("文字方向"),direction);
    form->setRowVisible(direction,!arc);
    auto* mask=new QSpinBox(&dialog);
    mask->setObjectName(QStringLiteral("silkQuadrants"));
    mask->setRange(1,15);
    mask->setValue(circle.quadrants);
    form->addRow(QStringLiteral("象限掩码"),mask);
    form->setRowVisible(mask,arc);
    form->addRow(new QLabel(arc ? QStringLiteral("右上 1、左上 2、左下 4、右下 8，相加组合，整圆 15。")
                                : QStringLiteral("字形与边界为近似显示；另存重开后再编辑走线或元件。")));
    auto* notice=new QLabel(&dialog);
    notice->setObjectName(QStringLiteral("silkNotice"));
    notice->setWordWrap(true);
    notice->setTextFormat(Qt::PlainText);
    form->addRow(notice);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    auto* ok=buttons->button(QDialogButtonBox::Ok);
    ok->setObjectName(QStringLiteral("silkApply"));
    ok->setText(QStringLiteral("检查并提交到副本"));
    ok->setAutoDefault(false);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    form->addRow(buttons);
    connect(m_canvas,&BoardCanvas::selectionChanged,&dialog,&QDialog::reject);
    connect(m_canvas,&BoardCanvas::trackPlacementContextChanged,&dialog,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    bool committed=false;
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&] {
        if (QApplication::activeModalWidget()!=&dialog || !current()) { dialog.reject(); return; }
        const QPointF target(x->value(),y->value());
        QString error;
        if (arc) {
            auto value=circle;
            value.center=target; value.radius=height->value(); value.width=stroke->value(); value.quadrants=mask->value();
            committed=m_editSession.changeSilkArc(id,state.revision,value,&error);
        } else {
            auto value=original;
            value.value=text->text(); value.position=target;
            value.height=height->value(); value.stroke=stroke->value(); value.direction=direction->currentIndex();
            committed=m_editSession.changeSilkText(id,state.revision,value,&error);
        }
        if (!committed) { notice->setText(error); return; }
        dialog.accept();
    });
    if (!current()) return;
    dialog.exec();
    if (committed && m_editSession.original()==state.original && m_editSession.revision()==state.revision+1)
        publishWorkingDocument(QStringLiteral("自由丝印已更新。可撤销或另存为新 PCB。"));
}
}

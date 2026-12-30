#include "ui/MainWindow.h"
#include "ui/BoardCanvas.h"
#include "ui/BoardRenderer.h"
#include "ui/LibraryBrowser.h"
#include <QApplication>
#include <QCheckBox>
#include <QMessageBox>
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
void MainWindow::removeSilk(PrimitiveId id) {
    const auto state=fileState();
    if (!state.document || !m_editSession.canEditRecords(state.revision) || id!=m_canvas->selection()) return;
    const auto layer=primitiveLayer(*state.document,id);
    if ((layer!=7 && layer!=8) || !m_canvas->layerVisible(layer)) return;
    const auto kind=id.kind==PrimitiveKind::Fill ? QStringLiteral("填充") : id.kind==PrimitiveKind::Arc ? QStringLiteral("圆弧") : QStringLiteral("文字");
    QMessageBox prompt(QMessageBox::Question,QStringLiteral("删除自由丝印"),
        QStringLiteral("从工作副本删除%1的第 %2 个%3？可撤销，原文件不变。")
            .arg(layerName(layer)).arg(id.index+1).arg(kind),QMessageBox::Yes|QMessageBox::Cancel,this);
    prompt.setObjectName(QStringLiteral("deleteSilkPrompt"));
    prompt.setDefaultButton(QMessageBox::Cancel);
    prompt.button(QMessageBox::Yes)->setText(QStringLiteral("删除"));
    prompt.button(QMessageBox::Cancel)->setText(QStringLiteral("取消"));
    connect(m_canvas,&BoardCanvas::selectionChanged,&prompt,&QDialog::reject);
    if (prompt.exec()!=QMessageBox::Yes || !isCurrent(state) || m_loading || m_confirmingDiscard || m_canvas->selection()!=id
        || !m_canvas->layerVisible(layer) || m_libraryBrowser->isActiveWindow() || m_canvas->measurementMode()
        || trackPlacement().state()!=TrackPlacementState::Idle) return;
    QString error;
    if (m_editSession.removeArtwork(state.revision,id,&error)) publishWorkingDocument();
    else statusBar()->showMessage(error,10000);
}

void MainWindow::editSilk(PrimitiveId id,bool moveOnly,bool placing,const CommandValues& values) {
    const auto state=fileState();
    const auto current=[&] {
        return isCurrent(state) && state.document && m_canvas->document()==state.document.get()
            && (placing || m_canvas->selection()==id) && !m_libraryBrowser->isActiveWindow() && !m_loading && !m_confirmingDiscard
            && trackPlacement().state()==TrackPlacementState::Idle && !m_canvas->measurementMode() && !m_canvas->definingBlock()
            && (placing ? m_editSession.canEditRecords(state.revision)
                        : m_editSession.silkEditable(id,state.revision) && m_canvas->layerVisible(primitiveLayer(*state.document,id)));
    };
    if (!current() || QApplication::activeModalWidget()) return;
    const bool arc=id.kind==PrimitiveKind::Arc;
    const bool fill=id.kind==PrimitiveKind::Fill;
    const auto rect=fill && !placing ? state.document->fills[id.index] : Fill{QRectF(0,0,100,100),7};
    const auto original=arc || fill || placing ? BoardText{{},100,0,6,7,false,{}} : state.document->texts[id.index];
    const auto circle=arc && !placing ? state.document->arcs[id.index] : Arc{{},100,15,8,7};
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("silkDialog"));
    if (moveOnly) dialog.setWindowTitle(arc ? QStringLiteral("移动自由丝印圆弧") : fill ? QStringLiteral("移动自由丝印填充") : QStringLiteral("移动自由丝印文字"));
    else if (fill) dialog.setWindowTitle(QStringLiteral("编辑自由丝印填充"));
    else dialog.setWindowTitle(arc ? QStringLiteral("编辑自由丝印圆弧 · 工作副本") : QStringLiteral("编辑自由丝印文字 · 工作副本"));
    auto* form=new QFormLayout(&dialog);
    const auto title=fill ? QStringLiteral("原第 %1 行 · 层 %2 · 保持图层和原角点顺序。").arg(rect.source.line).arg(rect.layer)
        : arc ? QStringLiteral("原第 %1 行 · 层 %2 · 保持原图层。").arg(circle.source.line).arg(circle.layer)
        : QStringLiteral("原第 %1 行 · 层 %2 · %3 · 保持原图层与镜像。")
            .arg(original.source.line).arg(original.layer).arg(original.mirrored ? QStringLiteral("镜像") : QStringLiteral("非镜像"));
    auto* side=new QComboBox(&dialog);
    side->setObjectName(QStringLiteral("silkLayer"));
    auto* mirror=new QCheckBox(QStringLiteral("水平镜像"),&dialog);
    mirror->setObjectName(QStringLiteral("silkMirror"));
    if (placing) {
        dialog.setWindowTitle(fill ? QStringLiteral("放置自由丝印填充") : arc ? QStringLiteral("放置自由丝印圆弧") : QStringLiteral("放置自由丝印文字"));
        for (int layer : {7,8}) if (m_canvas->layerVisible(layer)) side->addItem(layerName(layer),layer);
        if (!side->count()) return;
        form->addRow(QStringLiteral("丝印面"),side);
        if (!fill && !arc) form->addRow(mirror);
        form->addRow(new QLabel(QStringLiteral("按绝对坐标新增。只改副本，不检查板边或丝印重叠。"),&dialog));
    } else form->addRow(new QLabel(title));
    side->setVisible(placing);
    mirror->setVisible(placing && !fill && !arc);
    auto* text=new QLineEdit(original.value,&dialog);
    text->setObjectName(QStringLiteral("silkValue"));
    form->addRow(QStringLiteral("正文（1–32 个 ASCII 字符）"),text);
    form->setRowVisible(text,!arc && !fill);
    const auto field=[&](const char* name,const QString& title,int value,int lo,int hi) {
        auto* input=new QSpinBox(&dialog);
        input->setObjectName(QString::fromLatin1(name));
        input->setRange(lo,hi); input->setValue(value); input->setSuffix(QStringLiteral(" mil"));
        form->addRow(title,input);
        return input;
    };
    const auto point=fill ? rect.rectangle.topLeft() : arc ? circle.center : original.position;
    auto* x=field("silkX",fill ? QStringLiteral("最小 X") : arc ? QStringLiteral("圆心 X") : QStringLiteral("基准 X"),int(point.x()),-1000000,1000000);
    auto* y=field("silkY",fill ? QStringLiteral("最小 Y") : arc ? QStringLiteral("圆心 Y") : QStringLiteral("基准 Y"),int(point.y()),-1000000,1000000);
    auto* height=field("silkHeight",fill ? QStringLiteral("高度") : arc ? QStringLiteral("半径") : QStringLiteral("字高"),
        fill ? int(rect.rectangle.height()) : arc ? circle.radius : original.height,1,fill ? 2000000 : arc ? 1000000 : 1000);
    auto* stroke=field("silkStroke",fill ? QStringLiteral("宽度") : arc ? QStringLiteral("线宽") : QStringLiteral("笔画宽度"),
        fill ? int(rect.rectangle.width()) : arc ? circle.width : original.stroke,1,fill ? 2000000 : arc ? 1000000 : 1000);
    height->setEnabled(!moveOnly);
    stroke->setEnabled(!moveOnly);
    auto* direction=new QComboBox(&dialog);
    direction->setObjectName(QStringLiteral("silkDirection"));
    direction->addItems({QStringLiteral("0°"),QStringLiteral("90°"),QStringLiteral("180°"),QStringLiteral("270°")});
    direction->setCurrentIndex(original.direction);
    form->addRow(QStringLiteral("文字方向"),direction);
    form->setRowVisible(direction,!arc && !fill);
    auto* mask=new QSpinBox(&dialog);
    mask->setObjectName(QStringLiteral("silkQuadrants"));
    mask->setRange(1,15);
    mask->setValue(circle.quadrants);
    form->addRow(QStringLiteral("象限掩码"),mask);
    form->setRowVisible(mask,arc);
    if (moveOnly) {
        text->setReadOnly(true);
        direction->setEnabled(false);
        mask->setEnabled(false);
        form->addRow(new QLabel(QStringLiteral("仅移动到指定绝对坐标，其他属性不变。\n不检查板边或丝印重叠。"),&dialog));
    } else form->addRow(new QLabel(fill ? QStringLiteral("以左下角定位。宽高须为正，两角均须在坐标范围内。")
                                : arc ? QStringLiteral("右上 1、左上 2、左下 4、右下 8，相加组合，整圆 15。")
                                : QStringLiteral("字形与边界为近似显示；可在无内嵌网表的板上连续增删和修改。")));
    auto* notice=new QLabel(&dialog);
    notice->setObjectName(QStringLiteral("silkNotice"));
    notice->setWordWrap(true);
    notice->setTextFormat(Qt::PlainText);
    form->addRow(notice);
    for (auto* spin : {x,y,height,stroke,mask}) connect(spin,&QSpinBox::valueChanged,notice,&QLabel::clear);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    auto* ok=buttons->button(QDialogButtonBox::Ok);
    ok->setObjectName(QStringLiteral("silkApply"));
    ok->setText(QStringLiteral("检查并提交到副本"));
    ok->setAutoDefault(false);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    form->addRow(buttons);
    const auto cancel=[&dialog] { if (dialog.isVisible()) dialog.reject(); };
    connect(m_canvas,&BoardCanvas::selectionChanged,&dialog,cancel);
    connect(m_canvas,&BoardCanvas::trackPlacementContextChanged,&dialog,cancel);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,cancel);
    bool committed=false;
    connect(this,&MainWindow::editingContextRefreshed,&dialog,[&,cancel] {
        if (!committed && dialog.isVisible() && !current()) cancel();
    });
    if (moveOnly) { x->setFocus(); x->selectAll(); }
    if (!values.field.isEmpty()) {
        if (moveOnly || fill) return;
        const auto& key=values.field;
        const bool suggested=!values.text.isEmpty() || !values.numbers.isEmpty();
        auto* hint=new QLabel(suggested ? QStringLiteral("KEY 建议值，请核对后再提交。")
                                       : QStringLiteral("KEY 已定位到指定字段，尚未修改。"),&dialog);
        hint->setObjectName(QStringLiteral("silkKeyHint"));
        form->insertRow(0,hint);
        if (!arc && key=="valueText") {
            if (!values.text.isEmpty()) text->setText(values.text);
            text->setFocus();
            text->selectAll();
        } else {
            QSpinBox* input=nullptr;
            if (key==(arc ? "radiusArc" : "heightText")) input=height;
            if (key==(arc ? "widthArc" : "strokeText")) input=stroke;
            if (!input || placing) return;
            if (values.numbers.contains(key)) input->setValue(values.numbers.value(key));
            input->setFocus();
            input->selectAll();
        }
    }
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&] {
        if (QApplication::activeModalWidget()!=&dialog || !current()) { dialog.reject(); return; }
        const QPointF target(x->value(),y->value());
        QString error;
        if (placing && !m_canvas->layerVisible(side->currentData().toInt())) { dialog.reject(); return; }
        const auto submit=[&](const auto& value) {
            return m_editSession.addArtwork(state.revision,value,&error);
        };
        if (fill) {
            const auto size=moveOnly ? rect.rectangle.size() : QSizeF(stroke->value(),height->value());
            committed=placing ? submit(Fill{QRectF(target,size),side->currentData().toInt()})
                              : m_editSession.changeSilkFill(id,state.revision,QRectF(target,size),&error);
        } else if (arc) {
            auto value=circle;
            value.center=target;
            if (!moveOnly) {
                value.radius=height->value(); value.width=stroke->value(); value.quadrants=mask->value();
            }
            if (placing) value.layer=side->currentData().toInt();
            committed=placing ? submit(value) : m_editSession.changeSilkArc(id,state.revision,value,&error);
        } else {
            auto value=original;
            value.position=target;
            if (!moveOnly) {
                value.value=text->text();
                value.height=height->value(); value.stroke=stroke->value(); value.direction=direction->currentIndex();
            }
            if (placing) { value.layer=side->currentData().toInt(); value.mirrored=mirror->isChecked(); }
            committed=placing ? submit(value) : m_editSession.changeSilkText(id,state.revision,value,&error);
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

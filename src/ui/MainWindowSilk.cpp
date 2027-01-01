#include "ui/MainWindow.h"
#include "ui/BoardCanvas.h"
#include "ui/BoardCommandDialog.h"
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
#include <QScopedValueRollback>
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

void MainWindow::silkDefault(bool arc,const CommandValues& values) {
    const auto state=fileState();
    const auto keyContext=m_keyContextGeneration;
    const QString field=arc ? "arcWidth" : "textHeight";
    auto& saved=arc ? m_defaultArcWidth : m_defaultTextHeight;
    const int low=arc ? 0 : 1, high=arc ? 200 : 1000;
    const int suggestion=values.numbers.value(field,saved);
    if (!values.isEmpty() && (values.field!=field || !values.text.isEmpty() || suggestion<low || suggestion>high
        || (!values.numbers.isEmpty() && (values.numbers.size()!=1 || !values.numbers.contains(field))))) return;
    const auto current=[&] {
        return isCurrent(state) && !m_loading && !m_confirmingDiscard && keyContext==m_keyContextGeneration
            && (values.isEmpty() || (state.document && m_canvas->document()==state.document.get()))
            && !m_libraryBrowser->isActiveWindow() && !m_canvas->measurementMode() && !m_canvas->definingBlock()
            && trackPlacement().state()==TrackPlacementState::Idle;
    };
    if (!current() || QApplication::activeModalWidget() || m_silkDialogActive) return;
    QScopedValueRollback<bool> active(m_silkDialogActive,true);
    BoardCommandDialog dialog(this);
    dialog.setObjectName(QStringLiteral("silkDefaultDialog"));
    dialog.setWindowTitle(arc ? QStringLiteral("丝印默认弧宽") : QStringLiteral("丝印默认字高"));
    auto* form=new QFormLayout(&dialog);
    auto* input=new QSpinBox(&dialog);
    input->setObjectName(field);
    input->setRange(low,high);
    input->setValue(suggestion);
    if (!values.isEmpty()) {
        auto* hint=new QLabel(values.numbers.isEmpty() ? QStringLiteral("KEY · 已定位，尚未修改。")
            : QStringLiteral("KEY · 建议 %1 mil，可修改后再应用。").arg(suggestion),&dialog);
        hint->setObjectName(QStringLiteral("silkKeyHint"));
        form->addRow(hint);
    }
    form->addRow(arc ? QStringLiteral("弧宽 (mil)") : QStringLiteral("字高 (mil)"),input);
    if (arc) form->addRow(new QLabel(QStringLiteral("0 跟随放置时的当前线宽（现为 %1 mil）。").arg(m_currentWidth),&dialog));
    form->addRow(new QLabel(QStringLiteral("仅影响本窗口后续放置，不修改板图或重复模板。"),&dialog));
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("应用参数"));
    buttons->button(QDialogButtonBox::Ok)->setAutoDefault(false);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    form->addRow(buttons);
    std::optional<int> pending;
    QObject guard;
    const auto cancel=[&] { if (dialog.isVisible()) dialog.reject(); };
    connect(m_canvas,&BoardCanvas::selectionChanged,&guard,cancel);
    connect(m_canvas,&BoardCanvas::trackPlacementContextChanged,&guard,cancel);
    connect(this,&MainWindow::editingContextRefreshed,&guard,[&] { if (!current()) cancel(); });
    connect(buttons,&QDialogButtonBox::rejected,&guard,cancel);
    connect(buttons,&QDialogButtonBox::accepted,&guard,[&] {
        if (pending || !dialog.isVisible() || !current() || QApplication::activeModalWidget()!=&dialog) { cancel(); return; }
        if (!input->hasAcceptableInput() || input->value()<low || input->value()>high) return;
        pending=input->value();
        dialog.accept();
    });
    input->setFocus();
    input->selectAll();
    if (current() && dialog.exec()==QDialog::Accepted && pending && current() && !QApplication::activeModalWidget()) saved=*pending;
}

void MainWindow::editSilk(PrimitiveId id,bool moveOnly,bool placing,const CommandValues& values) {
    const auto state=fileState();
    const auto keyContext=m_keyContextGeneration;
    const auto current=[&] {
        return isCurrent(state) && state.document && m_canvas->document()==state.document.get()
            && ((!placing && values.isEmpty()) || keyContext==m_keyContextGeneration)
            && !m_pointer && !m_pointerBusy && (placing || m_canvas->selection()==id)
            && !m_libraryBrowser->isActiveWindow() && !m_loading && !m_confirmingDiscard
            && trackPlacement().state()==TrackPlacementState::Idle && !m_canvas->measurementMode() && !m_canvas->definingBlock()
            && (placing ? m_editSession.canEditRecords(state.revision)
                        : m_editSession.silkEditable(id,state.revision) && m_canvas->layerVisible(primitiveLayer(*state.document,id)));
    };
    if (!current() || QApplication::activeModalWidget() || m_silkDialogActive) return;
    QScopedValueRollback<bool> active(m_silkDialogActive,true);
    const bool arc=id.kind==PrimitiveKind::Arc;
    const bool fill=id.kind==PrimitiveKind::Fill;
    const auto rect=fill && !placing ? state.document->fills[id.index] : Fill{QRectF(0,0,100,100),7};
    const auto original=arc || fill || placing ? BoardText{{},m_defaultTextHeight,0,6,7,false,{}} : state.document->texts[id.index];
    const auto circle=arc && !placing ? state.document->arcs[id.index] : Arc{{},100,15,m_defaultArcWidth ? m_defaultArcWidth : m_currentWidth,7};
    BoardCommandDialog dialog(this);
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
        form->addRow(new QLabel(arc || fill ? QStringLiteral("只改副本。有板框时核对外框，不检查丝印重叠。")
                                             : QStringLiteral("只改副本，不检查板边或丝印重叠。"),&dialog));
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
    if (placing) notice->setMinimumHeight(2*notice->fontMetrics().lineSpacing()+4);
    form->addRow(notice);
    for (auto* spin : {x,y,height,stroke,mask}) connect(spin,&QSpinBox::valueChanged,notice,&QLabel::clear);
    connect(text,&QLineEdit::textChanged,notice,&QLabel::clear);
    connect(side,&QComboBox::currentIndexChanged,notice,&QLabel::clear);
    QPushButton* pointer=nullptr;
    if (placing) {
        pointer=new QPushButton(QStringLiteral("在画布连续放置（25 mil 网格）"),&dialog);
        pointer->setObjectName(QStringLiteral("silkPointer"));
        pointer->setAutoDefault(false);
        form->addRow(QStringLiteral("不使用上方 X、Y"),pointer);
    }
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    auto* ok=buttons->button(QDialogButtonBox::Ok);
    ok->setObjectName(QStringLiteral("silkApply"));
    ok->setText(placing ? QStringLiteral("按坐标检查并新增") : QStringLiteral("检查并提交到副本"));
    ok->setAutoDefault(false);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    form->addRow(buttons);
    bool committed=false;
    QObject guard;
    const auto cancel=[&] { if (!committed && dialog.isVisible()) dialog.reject(); };
    connect(m_canvas,&BoardCanvas::selectionChanged,&guard,cancel);
    connect(m_canvas,&BoardCanvas::trackPlacementContextChanged,&guard,cancel);
    connect(buttons,&QDialogButtonBox::rejected,&guard,cancel);
    connect(this,&MainWindow::editingContextRefreshed,&guard,[&] { if (!current()) cancel(); });
    if (moveOnly) { x->setFocus(); x->selectAll(); }
    if (placing && (arc || fill) && !values.isEmpty()) {
        struct Field { QString key,label; QSpinBox* input; };
        const QList<Field> fields=fill ? QList<Field>{{"fillWidth",QStringLiteral("宽度"),stroke},{"fillHeight",QStringLiteral("高度"),height}}
            : QList<Field>{{"arcRadius",QStringLiteral("半径"),height},{"arcStroke",QStringLiteral("弧宽"),stroke},{"arcQuadrants",QStringLiteral("象限"),mask}};
        QSpinBox* selected=nullptr;
        QString label;
        QStringList suggestions;
        for (const auto& item : fields) {
            if (item.key==values.field) { selected=item.input; label=item.label; }
            const auto it=values.numbers.constFind(item.key);
            if (it==values.numbers.cend()) continue;
            if (*it<item.input->minimum() || *it>item.input->maximum()) return;
            item.input->setValue(*it);
            suggestions.append(item.label+' '+item.input->text());
        }
        if (!selected || !values.text.isEmpty() || suggestions.size()!=values.numbers.size()
            || (!suggestions.isEmpty() && !values.numbers.contains(values.field))) return;
        auto* hint=new QLabel(suggestions.isEmpty() ? QStringLiteral("KEY · 已定位到%1，尚未新增。").arg(label)
            : QStringLiteral("KEY · 本次建议：%1。\n可修改后再提交，不改变默认值。").arg(suggestions.join(QStringLiteral("、"))),&dialog);
        hint->setObjectName(QStringLiteral("silkKeyHint"));
        form->insertRow(0,hint);
        selected->setFocus();
        selected->selectAll();
    } else if (!values.field.isEmpty()) {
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
    std::optional<BoardEditSession::Artwork> pending;
    const auto confirm=[&](bool onCanvas) {
        if (committed || pending || !dialog.isVisible() || QApplication::activeModalWidget()!=&dialog || !current()) { cancel(); return; }
        for (const auto* input : {x,y,height,stroke,mask}) {
            if (onCanvas && (input==x || input==y)) continue;
            if (input->isVisible() && input->isEnabled() && !input->hasAcceptableInput()) return;
        }
        const auto target=onCanvas ? QPointF() : QPointF(x->value(),y->value());
        QString error;
        const int layer=side->currentData().toInt();
        if (placing && ((layer!=7 && layer!=8) || !m_canvas->layerVisible(layer))) { cancel(); return; }
        const auto submit=[&](const BoardEditSession::Artwork& value) {
            if (!onCanvas) return m_editSession.addArtwork(state.revision,value,&error);
            error=BoardEditSession::validateArtworkParameters(value);
            if (error.isEmpty()) pending=value;
            return false; // 仅保存以原点为锚的参数，尚未提交。
        };
        if (fill) {
            const auto size=moveOnly ? rect.rectangle.size() : QSizeF(stroke->value(),height->value());
            committed=placing ? submit(Fill{QRectF(target,size),layer})
                              : m_editSession.changeSilkFill(id,state.revision,QRectF(target,size),&error);
        } else if (arc) {
            auto value=circle;
            value.center=target;
            if (!moveOnly) {
                value.radius=height->value(); value.width=stroke->value(); value.quadrants=mask->value();
            }
            if (placing) value.layer=layer;
            committed=placing ? submit(value) : m_editSession.changeSilkArc(id,state.revision,value,&error);
        } else {
            auto value=original;
            value.position=target;
            if (!moveOnly) {
                value.value=text->text();
                value.height=height->value(); value.stroke=stroke->value(); value.direction=direction->currentIndex();
            }
            if (placing) { value.layer=layer; value.mirrored=mirror->isChecked(); }
            committed=placing ? submit(value) : m_editSession.changeSilkText(id,state.revision,value,&error);
        }
        if (!committed && !pending) { notice->setText(error); return; }
        dialog.accept();
    };
    connect(buttons,&QDialogButtonBox::accepted,&guard,[&] { confirm(false); });
    if (pointer) connect(pointer,&QPushButton::clicked,&guard,[&] { confirm(true); });
    if (!current()) return;
    if (dialog.exec()==QDialog::Accepted && pending && current()) {
        const auto layer=std::visit([](const auto& item){ return item.layer; },*pending);
        QString caption;
        QPainterPath outline;
        bool glyphs=false;
        if (const auto* a=std::get_if<Arc>(&*pending)) {
            caption=QStringLiteral("圆弧 · %1 · 圆心 · 半径 %2 / 弧宽 %3 mil · 象限 %4")
                .arg(layerName(layer)).arg(a->radius).arg(a->width).arg(a->quadrants);
            outline=arcOutline(*a);
        } else if (const auto* f=std::get_if<Fill>(&*pending)) {
            caption=QStringLiteral("填充 · %1 · 左下角 · %2 × %3 mil")
                .arg(layerName(layer)).arg(f->rectangle.width()).arg(f->rectangle.height());
            outline.addRect(f->rectangle);
        } else {
            const auto& t=std::get<BoardText>(*pending);
            caption=QStringLiteral("文字 · %1 · 基准点 · %2° · %3 · 字高 %4 / 笔画 %5 mil · ")
                .arg(layerName(layer)).arg(t.direction*90).arg(t.mirrored ? QStringLiteral("水平镜像") : QStringLiteral("非镜像"))
                .arg(t.height).arg(t.stroke)+t.value;
            // 和板图显示共用字体、基线、旋转与镜像顺序；无字体时保留变换后的近似框。
            if (boardTextFontAvailable()) outline.addText(QPointF(),boardTextFont(),t.value);
            glyphs=!outline.isEmpty();
            if (!glyphs) outline.addRect(boardTextLocalBounds(t.value));
            outline=boardTextTransform(t).map(outline);
        }
        beginPointer({state,layer,caption,*pending,outline,glyphs},keyContext);
    }
    if (committed && m_editSession.original()==state.original && m_editSession.revision()==state.revision+1)
        publishWorkingDocument(QStringLiteral("自由丝印已更新。可撤销或另存为新 PCB。"));
}
}

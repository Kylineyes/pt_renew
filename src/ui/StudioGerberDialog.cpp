#include "ui/StudioDialog.h"
#include "geometry/StudioGerberView.h"
#include "io/NewFile.h"
#include "ui/StudioGerberBlock.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QMessageBox>
#include <QSignalBlocker>
#include <QPlainTextEdit>
#include <QSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <cmath>

namespace pt {
namespace {
class PlotCanvas final : public QWidget {
public:
    using QWidget::QWidget;
    GerberPlot plot;
    int highlight = 0;
    int selected = -1;
    double gridMm=0;
    void fit() { zoom = 1; offset = {}; update(); }
    void scaleBy(double factor, QPointF point) {
        const auto next = qBound(0.125,zoom*factor,64.0);
        const auto relative = point - QRectF(rect()).center();
        offset = relative - (relative-offset)*next/zoom;
        zoom = next;
        update();
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        const QColor background(22,28,35);
        painter.fillRect(rect(),background);
        if (plot.marks.isEmpty()) return;
        painter.setRenderHint(QPainter::Antialiasing);
        const auto scale = zoom*qMin((width()-32)/plot.bounds.width(),(height()-32)/plot.bounds.height());
        painter.translate(QRectF(rect()).center()+offset);
        painter.scale(scale,-scale);
        painter.translate(-plot.bounds.center());
        const auto visible = painter.transform().inverted().mapRect(QRectF(rect()));
        if (gridMm>0 && gridMm*scale>=8) {
            const auto x0=std::ceil(visible.left()/gridMm);
            const auto y0=std::ceil(visible.top()/gridMm);
            painter.setPen(QPen(QColor(54,71,86),0));
            for (int n=0; n<=width()/8+1; ++n) {
                const auto x=(x0+n)*gridMm;
                painter.drawLine(QLineF(x,visible.top(),x,visible.bottom()));
            }
            for (int n=0; n<=height()/8+1; ++n) {
                const auto y=(y0+n)*gridMm;
                painter.drawLine(QLineF(visible.left(),y,visible.right(),y));
            }
        }
        for (const auto& mark : plot.marks) {
            if (!visible.intersects(mark.area.boundingRect())) continue;
            const auto color = !highlight ? QColor(225,173,77) : mark.aperture == highlight ? QColor(95,255,172) : QColor(97,103,111);
            painter.fillPath(mark.area,mark.dark ? color : background);
        }
        if (selected>=0 && selected<plot.marks.size()) {
            painter.setPen(QPen(QColor(95,255,210),0,Qt::DashLine));
            painter.drawPath(plot.marks[selected].area);
        }
        if (highlight) {
            painter.setPen(QPen(QColor(95,255,172),0,Qt::DashLine));
            for (const auto& mark : plot.marks) if (!mark.dark && mark.aperture == highlight && visible.intersects(mark.area.boundingRect()))
                painter.drawPath(mark.area);
        }
    }
    void wheelEvent(QWheelEvent* event) override {
        if (event->angleDelta().y()) scaleBy(event->angleDelta().y()>0 ? 1.25 : 0.8,event->position());
        event->accept();
    }
    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton || event->button() == Qt::MiddleButton) drag = event->position();
    }
    void mouseMoveEvent(QMouseEvent* event) override {
        if (drag && event->buttons()) { offset += event->position()-*drag; drag = event->position(); update(); }
    }
    void mouseReleaseEvent(QMouseEvent*) override { drag.reset(); }
private:
    double zoom = 1;
    QPointF offset;
    std::optional<QPointF> drag;
};

void exportPlotDrawing(QWidget* parent,const GerberPlot& plot) {
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("postScriptDialog"));
    dialog.setWindowTitle(QStringLiteral("另存整幅光绘图纸 · 非生产输出"));
    dialog.resize(550,260);
    auto* form=new QGridLayout(&dialog);
    auto* format=new QComboBox(&dialog);
    format->setObjectName(QStringLiteral("postScriptType"));
    format->addItems({QStringLiteral("封装 PostScript（EPS）"),QStringLiteral("单页 PostScript（PS）")});
    form->addWidget(format,0,0,1,4);
    const auto size=[&](int col,const QString& title,const char* name,double value) {
        auto* field=new QDoubleSpinBox(&dialog);
        field->setObjectName(QString::fromLatin1(name));
        field->setRange(1,2000);
        field->setDecimals(3);
        field->setValue(value);
        field->setSuffix(QStringLiteral(" mm"));
        form->addWidget(new QLabel(title),1,col);
        form->addWidget(field,1,col+1);
        return field;
    };
    auto* width=size(0,QStringLiteral("图纸宽"),"psWidth",210);
    auto* height=size(2,QStringLiteral("图纸高"),"psHeight",297);
    form->addWidget(new QLabel(QStringLiteral("黑色绘制，白底和白色清除，等比例居中适配整幅。\n不含高亮、网格或窗口缩放，不表示原尺寸，不调用打印机。")),2,0,1,4);
    auto* status=new QLabel(&dialog);
    status->setObjectName(QStringLiteral("postScriptStatus"));
    status->setWordWrap(true);
    status->setTextFormat(Qt::PlainText);
    form->addWidget(status,3,0,1,4);
    auto* save=new QPushButton(QStringLiteral("另存新文件…"),&dialog);
    save->setObjectName(QStringLiteral("postScriptSave"));
    form->addWidget(save,4,1);
    auto* back=new QPushButton(QStringLiteral("返回"),&dialog);
    back->setObjectName(QStringLiteral("postScriptBack"));
    form->addWidget(back,4,3);
    QObject::connect(back,&QPushButton::clicked,&dialog,&QDialog::reject);
    const auto reset=[&] { status->clear(); };
    QObject::connect(format,&QComboBox::currentIndexChanged,&dialog,reset);
    for (auto* field : {width,height}) QObject::connect(field,&QDoubleSpinBox::valueChanged,&dialog,reset);
    QObject::connect(save,&QPushButton::clicked,&dialog,[&] {
        const bool eps=format->currentIndex()==0;
        QString error;
        const auto bytes=plot.postScript(eps,width->value(),height->value(),&error);
        if (!error.isEmpty()) { status->setText(error); return; }
        const auto suffix=eps ? QStringLiteral("eps") : QStringLiteral("ps");
        auto path=QFileDialog::getSaveFileName(&dialog,QStringLiteral("另存复核图纸"),{},QStringLiteral("PostScript (*.%1)").arg(suffix));
        if (path.isEmpty()) return;
        if (QFileInfo(path).suffix().isEmpty()) path+='.'+suffix;
        error=writeNewFile(path,suffix,bytes);
        status->setText(error.isEmpty() ? QStringLiteral("已另存 %1，%2 个图元，%3 字节。")
            .arg(QFileInfo(path).fileName()).arg(plot.marks.size()).arg(bytes.size()) : error);
    });
    dialog.exec();
}

QString kindName(PlotKind kind) {
    if (kind==PlotKind::Flash) return QStringLiteral("闪光");
    return kind==PlotKind::Line ? QStringLiteral("直线") : QStringLiteral("象限弧");
}

class PlotEditor final : public QDialog {
    const GerberPlot& source;
    PlotCanvas* canvas=new PlotCanvas(this);
    QListWidget* rows=new QListWidget(this);
    QLabel* status=new QLabel(this);
    QDoubleSpinBox* snapStep=new QDoubleSpinBox(this);
    QPushButton *undo, *redo, *save, *formatted, *modify, *remove, *origin;
    QList<QList<PlotOperation>> past, future;
    QByteArray bytes, saved;
    const QList<PlotOperation>& operations() const { return canvas->plot.operations; }
    void refresh(int index) {
        const QSignalBlocker block(rows);
        rows->clear();
        int n=0;
        for (const auto& op : operations()) {
            rows->addItem(QStringLiteral("%1  %2 D%3 %4  (%5, %6)").arg(++n)
                .arg(op.dark ? QStringLiteral("绘制") : QStringLiteral("清除")).arg(op.aperture).arg(kindName(op.kind))
                .arg(double(op.x)/1e6,0,'f',6).arg(double(op.y)/1e6,0,'f',6));
        }
        canvas->selected=qMin(index,n-1);
        rows->setCurrentRow(canvas->selected);
        canvas->fit();
        undo->setEnabled(!past.isEmpty());
        redo->setEnabled(!future.isEmpty());
        modify->setEnabled(n!=0);
        origin->setEnabled(n!=0);
        remove->setEnabled(n!=0);
        save->setEnabled(!bytes.isEmpty());
        formatted->setEnabled(!bytes.isEmpty());
        status->setText(QStringLiteral("副本 %1 个图元 · %2 · 青色虚线表示选中图元。")
            .arg(n).arg(bytes==saved ? QStringLiteral("无未保存修改") : QStringLiteral("尚未另存")));
    }
    bool apply(QList<PlotOperation> next, int index, int history=0) {
        if (next.size()>3000) { status->setText(QStringLiteral("编辑副本最多 3000 个图元。")); return false; }
        if (!history && next==operations()) return true;
        QByteArray encoded;
        GerberPlot checked;
        if (!next.isEmpty()) {
            checked=source.rebuild(next,&encoded);
            if (!checked.error.isEmpty()) { status->setText(checked.error); return false; }
        }
        if (history<0) {
            future.append(operations());
            past.removeLast();
        } else {
            past.append(operations());
            if (past.size()>64) past.removeFirst();
            if (history>0) future.removeLast(); else future.clear();
        }
        canvas->plot=std::move(checked);
        bytes=std::move(encoded);
        refresh(index);
        return true;
    }
    void edit(PlotKind kind, int index) {
        const bool adding=index<0;
        PlotOperation op=adding ? PlotOperation{source.tools.firstKey(),true,kind,0,0,0,0} : operations()[index];
        QDialog detail(this);
        detail.setObjectName(QStringLiteral("plotDetail"));
        detail.setWindowTitle((adding ? QStringLiteral("放置") : QStringLiteral("编辑"))+kindName(kind));
        auto* form=new QGridLayout(&detail);
        auto* tool=new QComboBox(&detail);
        tool->setObjectName(QStringLiteral("editCode"));
        for (auto it=source.tools.cbegin(); it!=source.tools.cend(); ++it) {
            if (kind!=PlotKind::Flash && it->shape!='C') continue;
            tool->addItem(QStringLiteral("D%1 · %2 · %3 × %4 mm").arg(it.key()).arg(it->shape)
                .arg(it->width,0,'f',6).arg(it->height,0,'f',6),it.key());
        }
        if (!tool->count()) { status->setText(QStringLiteral("当前没有可描线的圆光圈。")); return; }
        tool->setCurrentIndex(qMax(0,tool->findData(op.aperture)));
        form->addWidget(tool,0,0,1,3);
        auto* clear=new QCheckBox(QStringLiteral("清除极性（从此前图形扣除）"),&detail);
        clear->setObjectName(QStringLiteral("editClear"));
        clear->setChecked(!op.dark);
        form->addWidget(clear,1,0,1,3);
        const auto field=[&](const char* name,qint64 value,int row,int column) {
            auto* input=new QDoubleSpinBox(&detail);
            input->setObjectName(QString::fromLatin1(name));
            input->setDecimals(6);
            input->setRange(-9999.999999,9999.999999);
            input->setValue(double(value)/1e6);
            input->setSuffix(source.metric ? QStringLiteral(" mm") : QStringLiteral(" in"));
            form->addWidget(input,row,column);
            return input;
        };
        form->addWidget(new QLabel(kind==PlotKind::Flash ? QStringLiteral("中心 X/Y") : QStringLiteral("起点 X/Y")),2,0);
        auto* x=field("editX",op.x,2,1);
        auto* y=field("editY",op.y,2,2);
        QDoubleSpinBox *endX=nullptr,*endY=nullptr;
        if (kind==PlotKind::Line) {
            form->addWidget(new QLabel(QStringLiteral("终点 X/Y")),3,0);
            endX=field("editEndX",op.endX,3,1);
            endY=field("editEndY",op.endY,3,2);
        } else if (kind==PlotKind::Arc) {
            form->addWidget(new QLabel(QStringLiteral("修改起点会整体平移圆弧，保留半径和象限。")),3,0,1,3);
        }
        const auto matches=canvas->plot.matchingOperations(index);
        auto* batch=new QCheckBox(QStringLiteral("仅换光圈：全部 %1 个同极性 D%2 %3")
            .arg(matches.size()).arg(op.aperture).arg(kind==PlotKind::Flash ? QStringLiteral("闪光") : QStringLiteral("描线（含弧）")),&detail);
        batch->setObjectName(QStringLiteral("editMatching"));
        batch->setVisible(!adding);
        batch->setEnabled(matches.size()>1 && tool->count()>1);
        form->addWidget(batch,4,0,1,3);
        auto* error=new QLabel(&detail);
        form->addWidget(error,5,0,1,3);
        auto* ok=new QPushButton(QStringLiteral("应用到副本"),&detail);
        ok->setObjectName(QStringLiteral("editApply"));
        form->addWidget(ok,6,1);
        auto* cancel=new QPushButton(QStringLiteral("取消"),&detail);
        form->addWidget(cancel,6,2);
        const auto step=qRound64(snapStep->value()*1e6);
        auto* align=new QPushButton(QStringLiteral("坐标吸附到 %1 网格").arg(snapStep->text()),&detail);
        align->setObjectName(QStringLiteral("plotSnapNow"));
        align->setVisible(step>0);
        form->addWidget(align,6,0);
        connect(align,&QPushButton::clicked,&detail,[&] {
            for (auto* fieldBox : {x,y,endX,endY}) {
                if (!fieldBox) continue;
                const auto v=GerberPlot::snap(qRound64(fieldBox->value()*1e6),step);
                if (qAbs(v)>=10000000000LL) { error->setText(QStringLiteral("吸附结果超出范围，未修改坐标。")); return; }
            }
            for (auto* fieldBox : {x,y,endX,endY}) if (fieldBox)
                fieldBox->setValue(double(GerberPlot::snap(qRound64(fieldBox->value()*1e6),step))/1e6);
            error->setText(QStringLiteral("已吸附，请核对坐标再应用。"));
        });
        const auto updateBatch=[&] {
            const bool single=!batch->isChecked();
            align->setEnabled(single);
            for (auto* fieldBox : {x,y,endX,endY}) if (fieldBox) fieldBox->setEnabled(single);
            clear->setEnabled(single);
            ok->setEnabled(single || tool->currentData().toInt()!=op.aperture);
            error->setText(single ? QString() : QStringLiteral("整批只更换 D 码，不应用坐标或极性修改。"));
        };
        connect(batch,&QCheckBox::toggled,&detail,updateBatch);
        connect(tool,&QComboBox::currentIndexChanged,&detail,updateBatch);
        connect(cancel,&QPushButton::clicked,&detail,&QDialog::reject);
        connect(ok,&QPushButton::clicked,&detail,[&] {
            if (batch->isChecked()) {
                auto next=operations();
                for (int n : matches) next[n].aperture=tool->currentData().toInt();
                if (apply(next,index)) detail.accept();
                else error->setText(status->text());
                return;
            }
            auto draft=op;
            draft.aperture=tool->currentData().toInt();
            draft.dark=!clear->isChecked();
            draft.x=qRound64(x->value()*1e6); draft.y=qRound64(y->value()*1e6);
            draft.endX=endX ? qRound64(endX->value()*1e6) : op.endX+draft.x-op.x;
            draft.endY=endY ? qRound64(endY->value()*1e6) : op.endY+draft.y-op.y;
            auto next=operations();
            if (adding) next.append(draft); else next[index]=draft;
            if (apply(next,adding ? int(next.size()-1) : index)) detail.accept();
            else error->setText(status->text());
        });
        detail.exec();
    }
    void saveWithFormat() {
        QDialog options(this);
        options.setObjectName(QStringLiteral("plotFormatDialog"));
        options.setWindowTitle(QStringLiteral("按格式另存光绘 · 不舍入坐标或光圈"));
        options.resize(650,550);
        auto* form=new QGridLayout(&options);
        auto* integers=new QSpinBox(&options);
        auto* decimals=new QSpinBox(&options);
        integers->setObjectName(QStringLiteral("plotIntegers"));
        decimals->setObjectName(QStringLiteral("plotDecimals"));
        integers->setRange(1,4); integers->setValue(4);
        decimals->setRange(1,6); decimals->setValue(6);
        form->addWidget(new QLabel(QStringLiteral("整数位")),0,0);
        form->addWidget(integers,0,1);
        form->addWidget(new QLabel(QStringLiteral("小数位")),0,2);
        form->addWidget(decimals,0,3);
        auto* zeros=new QComboBox(&options);
        zeros->setObjectName(QStringLiteral("plotZeros"));
        zeros->addItems({QStringLiteral("前导抑零"),QStringLiteral("后导抑零"),QStringLiteral("全位宽，不省略零")});
        auto* unit=new QComboBox(&options);
        unit->setObjectName(QStringLiteral("plotUnit"));
        unit->addItems({QStringLiteral("毫米"),QStringLiteral("英寸")});
        unit->setCurrentIndex(source.metric ? 0 : 1);
        form->addWidget(zeros,1,0,1,2);
        form->addWidget(unit,1,2,1,2);
        const auto check=[&](const char* name,const QString& text,int row,int column) {
            auto* box=new QCheckBox(text,&options);
            box->setObjectName(QString::fromLatin1(name));
            form->addWidget(box,row,column,1,2);
            return box;
        };
        auto* increment=check("plotIncrement",QStringLiteral("增量坐标"),2,0);
        auto* g54=check("plotG54",QStringLiteral("选光圈时加 G54"),2,2);
        auto* skip=check("plotOmit",QStringLiteral("省去原地空移"),3,0);
        auto* crlf=check("plotCrlf",QStringLiteral("CRLF（不选则为 LF）"),3,2);
        crlf->setChecked(true);
        auto* preview=new QPlainTextEdit(&options);
        preview->setObjectName(QStringLiteral("plotFormatPreview"));
        preview->setReadOnly(true);
        form->addWidget(preview,4,0,1,4);
        auto* message=new QLabel(&options);
        message->setObjectName(QStringLiteral("plotFormatStatus"));
        message->setTextFormat(Qt::PlainText);
        message->setWordWrap(true);
        form->addWidget(message,5,0,1,4);
        auto* verify=new QPushButton(QStringLiteral("重读并预览"),&options);
        verify->setObjectName(QStringLiteral("plotFormatVerify"));
        auto* publish=new QPushButton(QStringLiteral("另存新文件…"),&options);
        publish->setObjectName(QStringLiteral("plotFormatSave"));
        form->addWidget(verify,6,0,1,2);
        form->addWidget(publish,6,2,1,2);
        QByteArray formattedBytes;
        const auto invalidate=[&] {
            formattedBytes.clear(); preview->clear(); publish->setEnabled(false);
            message->setText(QStringLiteral("先预览并检查精度。光圈保留最多六位小数，不改变图元顺序。"));
        };
        for (auto* spin : {integers,decimals}) connect(spin,&QSpinBox::valueChanged,&options,invalidate);
        for (auto* combo : {zeros,unit}) connect(combo,&QComboBox::currentIndexChanged,&options,invalidate);
        for (auto* box : {increment,g54,skip,crlf}) connect(box,&QCheckBox::toggled,&options,invalidate);
        connect(verify,&QPushButton::clicked,&options,[&] {
            invalidate();
            PlotFormat format{integers->value(),decimals->value(),static_cast<PlotZeros>(zeros->currentIndex()),
                increment->isChecked(),g54->isChecked(),skip->isChecked(),(unit->currentIndex()==0)!=source.metric,crlf->isChecked()};
            const auto result=source.rebuild(operations(),&formattedBytes,format);
            if (!result.error.isEmpty()) { message->setText(result.error); return; }
            preview->setPlainText(QString::fromLatin1(formattedBytes.left(8192)));
            message->setText(QStringLiteral("%1 个图元重读一致，%2 字节。仅预览前 8192 字节。").arg(result.operations.size()).arg(formattedBytes.size()));
            publish->setEnabled(true);
        });
        connect(publish,&QPushButton::clicked,&options,[&] {
            auto path=QFileDialog::getSaveFileName(&options,QStringLiteral("另存格式副本"),{},QStringLiteral("Gerber (*.gbr)"));
            if (path.isEmpty()) return;
            if (QFileInfo(path).suffix().isEmpty()) path+=QStringLiteral(".gbr");
            const auto error=writeNewFile(path,QStringLiteral("gbr"),formattedBytes);
            if (!error.isEmpty()) { message->setText(error); return; }
            saved=bytes;
            status->setText(QStringLiteral("已按指定格式另存：%1").arg(path));
            options.accept();
        });
        invalidate();
        options.exec();
    }
    void reject() override {
        if (bytes!=saved && QMessageBox::question(this,QStringLiteral("光绘副本"),QStringLiteral("放弃未另存的编辑并返回原图？"),
            QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
        QDialog::reject();
    }
public:
    PlotEditor(const GerberPlot& plot,QWidget* parent) : QDialog(parent),source(plot) {
        setObjectName(QStringLiteral("plotEditor"));
        setWindowTitle(QStringLiteral("光绘编辑副本 · 仅供复核"));
        resize(1030,610);
        auto* form=new QVBoxLayout(this);
        form->addWidget(new QLabel(QStringLiteral("坐标单位：%1。按绘制顺序编辑；默认另存为绝对 4.6，保留光圈和极性，不保留原注释和空移指令。")
            .arg(source.metric ? QStringLiteral("毫米") : QStringLiteral("英寸"))));
        auto* bar=new QHBoxLayout;
        form->addLayout(bar);
        const auto button=[&](const char* id,const QString& title,auto action) {
            auto* b=new QPushButton(title,this);
            b->setAutoDefault(false);
            b->setObjectName(QString::fromLatin1(id));
            bar->addWidget(b);
            connect(b,&QPushButton::clicked,this,action);
            return b;
        };
        button("addFlash",QStringLiteral("放闪光…"),[this] { edit(PlotKind::Flash,-1); });
        button("addStroke",QStringLiteral("放直线…"),[this] { edit(PlotKind::Line,-1); });
        modify=button("plotModify",QStringLiteral("编辑选中…"),[this] {
            const int index=rows->currentRow();
            if (index>=0) edit(operations()[index].kind,index);
        });
        remove=button("plotDelete",QStringLiteral("删除"),[this] {
            const int index=rows->currentRow();
            if (index<0) return;
            auto next=operations(); next.removeAt(index); apply(next,index);
        });
        undo=button("plotUndo",QStringLiteral("撤销"),[this] { apply(past.last(),qMax(0,rows->currentRow()),-1); });
        redo=button("plotRedo",QStringLiteral("重做"),[this] { apply(future.last(),qMax(0,rows->currentRow()),1); });
        button("plotBlock",QStringLiteral("块操作…"),[this] {
            const auto next=editPlotBlock(this,source,canvas->plot);
            if (next) apply(*next,0);
        });
        button("plotEditFit",QStringLiteral("适配全图"),[this] { canvas->fit(); });
        save=button("plotSave",QStringLiteral("另存副本…"),[this] {
            auto path=QFileDialog::getSaveFileName(this,QStringLiteral("另存复核副本"),{},QStringLiteral("Gerber (*.gbr)"));
            if (path.isEmpty()) return;
            if (QFileInfo(path).suffix().isEmpty()) path+=QStringLiteral(".gbr");
            const auto error=writeNewFile(path,QStringLiteral("gbr"),bytes);
            if (!error.isEmpty()) { status->setText(error); return; }
            saved=bytes;
            status->setText(QStringLiteral("已另存：%1").arg(path));
        });
        formatted=button("plotFormat",QStringLiteral("按格式另存…"),[this] { saveWithFormat(); });
        button("plotBack",QStringLiteral("返回原图"),[this] { reject(); });
        auto* grid=new QHBoxLayout;
        auto* visible=new QDoubleSpinBox(this);
        visible->setObjectName(QStringLiteral("plotGrid"));
        snapStep->setObjectName(QStringLiteral("plotSnapStep"));
        for (auto* spin : {visible,snapStep}) {
            spin->setDecimals(6);
            spin->setRange(0,9999);
            spin->setSpecialValueText(QStringLiteral("关闭"));
            spin->setSingleStep(source.metric ? 0.1 : 0.01);
            spin->setSuffix(source.metric ? QStringLiteral(" mm") : QStringLiteral(" in"));
        }
        grid->addWidget(new QLabel(QStringLiteral("显示网格（过密隐藏）")));
        grid->addWidget(visible);
        grid->addWidget(new QLabel(QStringLiteral("坐标吸附步长")));
        grid->addWidget(snapStep);
        origin=new QPushButton(QStringLiteral("中心线左下移至原点"),this);
        origin->setAutoDefault(false);
        origin->setObjectName(QStringLiteral("plotOrigin"));
        grid->addWidget(origin);
        form->addLayout(grid);
        connect(visible,&QDoubleSpinBox::valueChanged,this,[this](double step) {
            canvas->gridMm=step*(source.metric ? 1.0 : 25.4);
            canvas->update();
        });
        connect(origin,&QPushButton::clicked,this,[this] {
            const auto next=canvas->plot.atOrigin();
            if (next==operations()) { status->setText(QStringLiteral("中心线左下界已在原点。")); return; }
            if (apply(next,qMax(0,rows->currentRow()))) status->setText(QStringLiteral("已整体移至中心线原点，光圈边缘可延伸至负坐标。可撤销。"));
        });
        auto* body=new QHBoxLayout;
        canvas->setObjectName(QStringLiteral("plotEditCanvas"));
        canvas->setMinimumSize(410,340);
        rows->setMinimumWidth(380);
        rows->setObjectName(QStringLiteral("plotObjects"));
        body->addWidget(canvas,3);
        body->addWidget(rows,2);
        form->addLayout(body,1);
        status->setTextFormat(Qt::PlainText);
        status->setWordWrap(true);
        status->setObjectName(QStringLiteral("plotEditStatus"));
        form->addWidget(status);
        connect(rows,&QListWidget::currentRowChanged,this,[this](int row) { canvas->selected=row; canvas->update(); });
        canvas->plot=source.rebuild(source.operations,&bytes);
        saved=bytes;
        refresh(0);
        if (!canvas->plot.error.isEmpty()) {
            status->setText(canvas->plot.error);
            findChild<QPushButton*>(QStringLiteral("addFlash"))->setEnabled(false);
            findChild<QPushButton*>(QStringLiteral("addStroke"))->setEnabled(false);
        }
    }
};
}

void StudioDialog::viewGerber(QWidget* parent) {
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("gerberDialog"));
    dialog.setWindowTitle(QStringLiteral("光绘查看器 · 文件独立解析 · 仅供复核"));
    dialog.resize(940,600);
    auto* form = new QVBoxLayout(&dialog);
    auto* actions = new QHBoxLayout;
    form->addLayout(actions);
    const auto button = [&](const QString& id,const QString& title) {
        auto* b = new QPushButton(title,&dialog);
        b->setObjectName(id);
        actions->addWidget(b);
        return b;
    };
    auto* open = button("plotOpen",QStringLiteral("打开 Gerber…"));
    auto* editor=button("plotEdit",QStringLiteral("编辑副本…"));
    editor->setEnabled(false);
    auto* drawing=button("plotDrawing",QStringLiteral("图纸 PS/EPS…"));
    drawing->setEnabled(false);
    auto* table = button("plotApt",QStringLiteral("光圈表…"));
    connect(table,&QPushButton::clicked,&dialog,[&] { manageApertures(&dialog); });
    auto* zoomIn = button("plotZoomIn",QStringLiteral("放大"));
    auto* zoomOut = button("plotZoomOut",QStringLiteral("缩小"));
    auto* fit = button("plotFit",QStringLiteral("适配全图"));
    actions->addStretch();
    auto* close = button("plotClose",QStringLiteral("返回"));
    auto* summary = new QLabel(QStringLiteral("打开一份含内嵌光圈和 FS 声明的光绘文件。支持绝对或增量、前导或后导抑零、毫米或英寸。"),&dialog);
    summary->setObjectName(QStringLiteral("plotSummary"));
    summary->setTextFormat(Qt::PlainText);
    summary->setWordWrap(true);
    form->addWidget(summary);
    auto* body = new QHBoxLayout;
    auto* canvas = new PlotCanvas(&dialog);
    canvas->setObjectName(QStringLiteral("plotCanvas"));
    canvas->setMinimumSize(450,340);
    auto* tools = new QListWidget(&dialog);
    tools->setObjectName(QStringLiteral("plotApertures"));
    tools->setMinimumWidth(315);
    body->addWidget(canvas,3);
    body->addWidget(tools,1);
    form->addLayout(body,1);
    auto* status = new QLabel(&dialog);
    status->setObjectName(QStringLiteral("plotStatus"));
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    form->addWidget(status);
    connect(zoomIn,&QPushButton::clicked,&dialog,[canvas] { canvas->scaleBy(1.25,QRectF(canvas->rect()).center()); });
    connect(zoomOut,&QPushButton::clicked,&dialog,[canvas] { canvas->scaleBy(0.8,QRectF(canvas->rect()).center()); });
    connect(fit,&QPushButton::clicked,canvas,&PlotCanvas::fit);
    connect(close,&QPushButton::clicked,&dialog,&QDialog::reject);
    connect(tools,&QListWidget::currentItemChanged,&dialog,[canvas](QListWidgetItem* item) {
        canvas->highlight = item ? item->data(Qt::UserRole).toInt() : 0;
        canvas->update();
    });
    connect(drawing,&QPushButton::clicked,&dialog,[&] { exportPlotDrawing(&dialog,canvas->plot); });
    connect(editor,&QPushButton::clicked,&dialog,[&] {
        if (canvas->plot.operations.size()>3000) {
            status->setText(QStringLiteral("超过 3000 个图元，仅支持查看。"));
            return;
        }
        PlotEditor copy(canvas->plot,&dialog);
        copy.exec();
    });
    connect(open,&QPushButton::clicked,&dialog,[&] {
        const auto path = QFileDialog::getOpenFileName(&dialog,QStringLiteral("只读打开光绘"),{},QStringLiteral("光绘 (*.gbr *.ger *.gtl *.gbl);;所有文件 (*)"));
        if (path.isEmpty()) return;
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) { status->setText(file.errorString()); return; }
        const auto bytes = file.read(GerberPlot::maxBytes+1);
        if (file.error() != QFile::NoError) { status->setText(file.errorString()); return; }
        auto data = GerberPlot::parse(bytes);
        if (!data.error.isEmpty()) { status->setText(data.error + QStringLiteral(" 未替换当前视图。")); return; }
        canvas->plot = std::move(data);
        editor->setEnabled(true);
        drawing->setEnabled(true);
        canvas->fit();
        const auto& plot = canvas->plot;
        tools->clear();
        tools->addItem(QStringLiteral("全部光圈 · 尺寸 mm"));
        int flashes = 0, lines = 0, arcs = 0;
        for (auto it = plot.tools.cbegin(); it != plot.tools.cend(); ++it) {
            const auto& t = it.value();
            auto* row = new QListWidgetItem(QStringLiteral("D%1  %2  %3 × %4\n闪光 %5 · 直线 %6 · 弧 %7")
                .arg(it.key()).arg(t.shape).arg(t.width,0,'f',6).arg(t.height,0,'f',6).arg(t.flashes).arg(t.lines).arg(t.arcs),tools);
            row->setData(Qt::UserRole,it.key());
            flashes += t.flashes; lines += t.lines; arcs += t.arcs;
        }
        tools->setCurrentRow(0);
        const auto bounds = plot.bounds;
        summary->setText(QStringLiteral("%1 · 源单位 %2 · 光圈 %3 · 闪光 %4 · 直线 %5 · 弧 %6\n图元外框：左下 (%7, %8) · %9 × %10 mm")
            .arg(QFileInfo(path).fileName(),plot.metric ? QStringLiteral("毫米") : QStringLiteral("英寸"))
            .arg(plot.tools.size()).arg(flashes).arg(lines).arg(arcs).arg(bounds.left(),0,'f',4).arg(bounds.top(),0,'f',4)
            .arg(bounds.width(),0,'f',4).arg(bounds.height(),0,'f',4)
            +QStringLiteral("\n%1.%2 %3 · %4抑零 · 开光 %5 mm · 关光 %6 mm（首点前不计）")
                .arg(plot.integerDigits).arg(plot.fractionalDigits)
                .arg(plot.incremental ? QStringLiteral("增量") : QStringLiteral("绝对"),
                     plot.trailing ? QStringLiteral("后导") : QStringLiteral("前导"))
                .arg(plot.lightOn,0,'f',4).arg(plot.lightOff,0,'f',4));
        status->setText(QStringLiteral("拖动平移，滚轮缩放；选择光圈高亮，清除图元显示虚线轮廓。图元外框包含清除记录，非实际板框。"));
    });
    dialog.exec();
}
}

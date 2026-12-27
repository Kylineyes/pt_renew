#include "ui/StudioDialog.h"
#include "geometry/StudioGerberView.h"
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

namespace pt {
namespace {
class PlotCanvas final : public QWidget {
public:
    using QWidget::QWidget;
    GerberPlot plot;
    int highlight = 0;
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
        for (const auto& mark : plot.marks) {
            if (!visible.intersects(mark.area.boundingRect())) continue;
            const auto color = !highlight ? QColor(225,173,77) : mark.aperture == highlight ? QColor(95,255,172) : QColor(97,103,111);
            painter.fillPath(mark.area,mark.dark ? color : background);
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

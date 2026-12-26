#include "ui/StudioPrint.h"
#include "ui/BoardRenderer.h"
#include "geometry/BoardGeometry.h"
#include "application/StudioBoard.h"
#include <QBuffer>
#include <QPainter>
#include <QPdfWriter>

namespace pt {
StudioPrint printSheet(const BoardDocument& board, int layer, bool landscape, bool fit, bool mirror) {
    StudioPrint result;
    const auto side = landscape ? QPageLayout::Landscape : QPageLayout::Portrait;
    const QPageLayout layout(QPageSize(QPageSize::A4),side,QMarginsF(0,0,0,0),QPageLayout::Millimeter);
    const auto paper = layout.fullRect(QPageLayout::Millimeter);
    const auto bounds = board.bounds();
    const auto area = paper.adjusted(12,18,-12,-20);
    const auto limit = qMin(area.width()/bounds.width(),area.height()/bounds.height())/0.0254;
    if (limit < 1 && !fit) {
        result.output.error = QStringLiteral("原尺寸超过 A4 可用范围，请切换方向或选择适配页面。未裁切图形。");
        return result;
    }
    result.scale = fit ? limit : 1.0;
    result.output.summary = QStringLiteral("A4 · %1 · 比例 %2:1 · %3 · 含板框、校准线；文字和倒角为近似显示。")
        .arg(layerName(layer)).arg(result.scale,0,'f',4).arg(mirror ? QStringLiteral("水平镜像") : QStringLiteral("正向"));
    const auto draw = [&](QPainter& painter, double units) {
        painter.setRenderHint(QPainter::Antialiasing);
        painter.scale(units,units);
        painter.setPen(QPen(Qt::black,0.2));
        QFont font; font.setPixelSize(3); painter.setFont(font);
        painter.drawText(QPointF(12,11),result.output.summary);
        painter.save();
        painter.translate(area.center());
        const double s = result.scale*0.0254;
        painter.scale(mirror ? -s : s,-s);
        painter.translate(-bounds.center());
        const auto visible = [&](int l) { return l==layer || l==11 || (l==13 && signalLayer(layer)); };
        const auto render = [&](const auto& list, PrimitiveKind kind) {
            for (qsizetype i=0; i<list.size(); ++i) {
                const PrimitiveId id{kind,i};
                if (visible(primitiveLayer(board,id))) painter.fillPath(primitiveOutline(board,id),Qt::black);
            }
        };
        render(board.tracks,PrimitiveKind::Track); render(board.arcs,PrimitiveKind::Arc);
        render(board.fills,PrimitiveKind::Fill); render(board.pads,PrimitiveKind::Pad); render(board.vias,PrimitiveKind::Via);
        for (const auto& t : board.texts) if (visible(t.layer)) {
            painter.save(); painter.setWorldTransform(boardTextTransform(t),true);
            painter.setFont(boardTextFont()); painter.setPen(Qt::black); painter.drawText(QPointF(),t.value); painter.restore();
        }
        painter.setPen(Qt::NoPen); painter.setBrush(Qt::white);
        const auto bore = [&](QPointF p,int d) { if (d>0) painter.drawEllipse(p,d/2.0,d/2.0); };
        for (const auto& pad : board.pads) if (visible(pad.layer)) bore(pad.center,pad.drill);
        if (signalLayer(layer)) for (const auto& via : board.vias) bore(via.center,via.drill);
        painter.restore();
        const double y=paper.height()-12;
        painter.drawLine(QPointF(12,y),QPointF(37.4,y));
        for (double x : {12.0,37.4}) painter.drawLine(QPointF(x,y-1.5),QPointF(x,y+1.5));
        painter.drawText(QPointF(40,y+1),QStringLiteral("25.4 mm · 仅供复核，打印时请关闭二次缩放"));
    };
    result.page=QImage((paper.size()*4).toSize(),QImage::Format_RGB32);
    result.page.fill(Qt::white);
    { QPainter painter(&result.page); draw(painter,4); }
    QBuffer buffer(&result.output.bytes);
    if (!buffer.open(QIODevice::WriteOnly)) { result.output.error=buffer.errorString(); return result; }
    {
        QPdfWriter writer(&buffer);
        writer.setResolution(600);
        if (!writer.setPageLayout(layout)) { result.output.error=QStringLiteral("无法设置 A4 纸面。"); return result; }
        QPainter painter;
        if (!painter.begin(&writer)) { result.output.error=QStringLiteral("无法开始 PDF 输出。"); return result; }
        draw(painter,writer.resolution()/25.4);
        if (!painter.end()) result.output.error=QStringLiteral("PDF 输出未完成。");
    }
    buffer.close();
    return result;
}
}

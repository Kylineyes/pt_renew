#include "io/StudioOutput.h"
#include "application/StudioBoard.h"
#include "io/StudioApertures.h"
#include <QMap>
#include <QSet>

namespace pt {
StudioOutput gerberOutput(const BoardDocument& board, int layer, bool metric, const Apertures* table) {
    if (!signalLayer(layer) && layer != 7 && layer != 8 && layer != 11 && layer != 12)
        return {{},{},QStringLiteral("仅支持正片信号、丝印、板框和禁布层。")};
    const auto include = [layer](int n) { return n == layer || (n == 13 && signalLayer(layer)); };
    for (const auto& text : board.texts)
        if (include(text.layer)) return {{},{},QStringLiteral("本层含未确认笔画的文字，拒绝生成不完整光绘。")};
    const qint64 factor = metric ? 25400 : 1000;
    const auto number = [factor](qreal value) { return QByteArray::number(qRound64(value*factor)); };
    const auto point = [&](QPointF p) { return 'X'+number(p.x())+'Y'+number(p.y()); };
    const auto size = [factor](int mil) {
        const qint64 units = mil*factor;
        return QByteArray::number(units/1000000) + '.' + QByteArray::number(units%1000000).rightJustified(6,'0');
    };
    QByteArray header = "G04 PT Renew review layer " + QByteArray::number(layer) + "*\r\n%FSLAX46Y46*%\r\n";
    header += metric ? "%MOMM*%\r\n" : "%MOIN*%\r\n";
    QByteArray body;
    QMap<QByteArray,int> codes;
    QSet<int> emitted;
    QString error;
    int current=0, flashes=0, lines=0, arcs=0;
    const auto select = [&](const QByteArray& aperture, int x, int y, bool stroke) {
        if (!error.isEmpty()) return;
        const auto key = table ? aperture + (stroke ? ":L" : ":F") : aperture;
        if (!codes.contains(key)) {
            int code = 10 + int(codes.size());
            if (table) {
                code = 0;
                const auto shape = aperture.startsWith("C,") ? QStringLiteral("CIRCULAR") : QStringLiteral("RECTANGULAR");
                const auto use = stroke ? QStringLiteral("LINE") : QStringLiteral("FLASH");
                for (auto it = table->entries().cbegin(); it != table->entries().cend(); ++it) {
                    if (aperture.startsWith("O,") || it->hole || it->shape != shape || it->x != x || it->y != y
                        || (it->use != use && it->use != "MULTI")) continue;
                    if (code) { error = QStringLiteral("存在多个可匹配光圈：D%1 和 D%2。").arg(code).arg(it.key()); return; }
                    code = it.key();
                }
                if (!code) {
                    error = QStringLiteral("未找到唯一实心光圈：%1 × %2 mil，%3，%4。")
                        .arg(x).arg(y).arg(aperture.startsWith("O,") ? QStringLiteral("长圆") : shape,use);
                    return;
                }
            }
            codes.insert(key,code);
            if (!emitted.contains(code)) {
                emitted.insert(code);
                header += "%ADD" + QByteArray::number(code) + aperture + "*%\r\n";
            }
        }
        const auto code = codes.value(key);
        if (code != current) body += 'D' + QByteArray::number(code) + "*\r\n";
        current = code;
    };
    const auto flash = [&](QPointF p, int w, int h, bool rectangle) {
        if (!rectangle && w==h) select("C,"+size(w),w,h,false);
        else select((rectangle ? QByteArray("R,") : QByteArray("O,")) + size(w) + 'X' + size(h),w,h,false);
        body += point(p)+"D03*\r\n";
        ++flashes;
    };
    for (const auto& fill : board.fills) if (include(fill.layer))
        flash(fill.rectangle.center(),int(fill.rectangle.width()),int(fill.rectangle.height()),true);
    for (const auto& pad : board.pads) if (include(pad.layer)) {
        if (pad.shape != 1 && pad.shape != 2)
            return {{},{},QStringLiteral("本层有近似焊盘，不能可靠表示为标准光圈，已拒绝整层。")};
        flash(pad.center,pad.width,pad.height,pad.shape==2);
    }
    if (signalLayer(layer)) for (const auto& via : board.vias) flash(via.center,via.diameter,via.diameter,false);
    for (const auto& track : board.tracks) if (include(track.layer)) {
        select("C,"+size(track.width),track.width,track.width,true);
        body += "G01*\r\n" + point(track.start) + "D02*\r\n" + point(track.end) + "D01*\r\n";
        ++lines;
    }
    const QPointF axes[]{{1,0},{0,1},{-1,0},{0,-1},{1,0}};
    for (const auto& arc : board.arcs) if (include(arc.layer)) {
        select("C,"+size(arc.width),arc.width,arc.width,true);
        for (int q=0; q<4; ++q) if (arc.quadrants & (1<<q)) {
            const auto v=axes[q]*arc.radius;
            body += "G75*\r\n"+point(arc.center+v)+"D02*\r\nG03*\r\n"+point(arc.center+axes[q+1]*arc.radius)
                + 'I' + number(-v.x()) + 'J' + number(-v.y()) + "D01*\r\nG01*\r\n";
            ++arcs;
        }
    }
    if (!error.isEmpty()) return {{},{},error};
    if (!current || emitted.size()>990) return {{},{},QStringLiteral("图层为空或所需标准光圈超过 990 种。")};
    return {header+"%LPD*%\r\n"+body+"M02*\r\n",QStringLiteral("正片层 %1 · 标准光圈 %2 种 · 闪光 %3、线 %4、象限弧 %5。机械钻孔另存，未生成阻焊或负片。")
        .arg(layer).arg(emitted.size()).arg(flashes).arg(lines).arg(arcs),{}};
}
}

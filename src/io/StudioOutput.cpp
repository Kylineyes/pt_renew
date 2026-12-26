#include "io/StudioOutput.h"
#include <QSet>
#include <cmath>

namespace pt {
StudioOutput drillOutput(const BoardDocument& board, bool metric, bool table) {
    QMap<int,QList<QPoint>> tools;
    QSet<QPoint> centers;
    const auto add = [&](QPointF p, int drill) {
        if (drill <= 0 || drill > 1000000 || !std::isfinite(p.x()) || !std::isfinite(p.y())
            || std::abs(p.x()) > 1000000 || std::abs(p.y()) > 1000000 || QPointF(p.toPoint()) != p || centers.contains(p.toPoint())) return false;
        centers.insert(p.toPoint());
        tools[drill].append(p.toPoint());
        return true;
    };
    for (const auto& p : board.pads) {
        if (!p.drill) continue;
        if (!add(p.center,p.drill)) return {{},{},QStringLiteral("焊盘存在重复孔心或孔参数无效，未生成。")};
    }
    for (const auto& v : board.vias)
        if (!add(v.center,v.drill)) return {{},{},QStringLiteral("过孔存在重复孔心或孔参数无效，未生成。")};
    if (tools.isEmpty() || tools.size()>99) return {{},{},QStringLiteral("需要 1–99 种明确孔径。")};
    const auto decimal = [metric](int mil) {
        const qint64 units = qAbs(qint64(mil)) * (metric ? 254 : 1);
        const int divisor = metric ? 10000 : 1000;
        return (mil<0 ? QByteArray("-") : QByteArray()) + QByteArray::number(units/divisor) + '.'
            + QByteArray::number(units%divisor).rightJustified(metric ? 4 : 3,'0');
    };
    const QByteArray unit = metric ? "METRIC" : "INCH";
    QByteArray header = "M48\r\n" + unit + "\r\n", body = "%\r\nG90\r\nG05\r\n";
    QByteArray list = "tool,diameter_" + (metric ? QByteArray("mm") : QByteArray("inch")) + ",diameter_mil,hits\r\n";
    int n=0;
    for (auto it=tools.cbegin(); it!=tools.cend(); ++it) {
        const auto code = 'T' + QByteArray::number(++n).rightJustified(2,'0');
        header += code + 'C' + decimal(it.key()) + "\r\n";
        list += code + ',' + decimal(it.key()) + ',' + QByteArray::number(it.key()) + ',' + QByteArray::number(it->size()) + "\r\n";
        body += code + "\r\n";
        for (auto p : it.value()) body += 'X'+decimal(p.x())+'Y'+decimal(p.y())+"\r\n";
    }
    return {table ? list : header+body+"M30\r\n", QStringLiteral("%1 个孔，%2 种刀径；绝对坐标，板原点，Y 向上。")
        .arg(centers.size()).arg(tools.size()),{}};
}
}

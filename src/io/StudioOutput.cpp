#include "io/StudioOutput.h"
#include "io/DosText.h"
#include <QRegularExpression>
#include <QSet>
#include <cmath>

namespace pt {
QString DrillTools::readMil(const QByteArray& bytes) {
    if (bytes.size() > 65536 || dosTextEnd(bytes) < 0) return QStringLiteral("刀表过大或 DOS 结束符位置错误。");
    static const QRegularExpression pattern(QStringLiteral(R"(^T(0[1-9]|[1-9][0-9]) ([1-9][0-9]{0,5})$)"));
    QMap<int,int> next;
    QSet<int> codes;
    int line = 0;
    for (auto row : bytes.left(dosTextEnd(bytes)).split('\n')) {
        ++line;
        if (row.endsWith('\r')) row.chop(1);
        for (auto ch : row) if (ch != '\t' && (ch < 32 || ch > 126)) return QStringLiteral("刀表中存在非 ASCII 或控制字符。");
        row = row.simplified();
        if (row.isEmpty() || row.startsWith(';')) continue;
        const auto m = pattern.match(QString::fromLatin1(row));
        if (!m.hasMatch()) return QStringLiteral("第 %1 行应为 T01–T99 加整数刀径 mil。").arg(line);
        const auto code = m.captured(1).toInt(), mil = m.captured(2).toInt();
        if (codes.contains(code) || next.contains(mil)) return QStringLiteral("第 %1 行刀号或刀径重复。").arg(line);
        codes.insert(code);
        next.insert(mil,code);
    }
    if (next.isEmpty()) return QStringLiteral("刀表为空。");
    m_codes = next;
    return {};
}

StudioOutput drillOutput(const BoardDocument& board, bool metric, bool table, const DrillTools* assigned, bool tol) {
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
    QByteArray toolTable;
    for (auto it=tools.cbegin(); it!=tools.cend(); ++it) {
        const int number = assigned ? assigned->codeFor(it.key()) : ++n;
        if (!number) return {{},{},QStringLiteral("刀表缺少 %1 mil 刀径，未生成。").arg(it.key())};
        if (tol && it.key() > 999999) return {{},{},QStringLiteral("刀径超出 TOL 表示范围。")};
        const auto code = 'T' + QByteArray::number(number).rightJustified(2,'0');
        toolTable += code + ' ' + QByteArray::number(it.key()) + "\r\n";
        header += code + 'C' + decimal(it.key()) + "\r\n";
        list += code + ',' + decimal(it.key()) + ',' + QByteArray::number(it.key()) + ',' + QByteArray::number(it->size()) + "\r\n";
        body += code + "\r\n";
        for (auto p : it.value()) body += 'X'+decimal(p.x())+'Y'+decimal(p.y())+"\r\n";
    }
    if (tol) return {toolTable, QStringLiteral("%1 种使用中的刀径；TOL 以整数 mil 表示。").arg(tools.size()),{}};
    return {table ? list : header+body+"M30\r\n", QStringLiteral("%1 个孔，%2 种刀径；绝对坐标，板原点，Y 向上。")
        .arg(centers.size()).arg(tools.size()),{}};
}
}

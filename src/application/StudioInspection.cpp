#include "application/StudioBoard.h"

#include <algorithm>
#include <cmath>

namespace pt {
namespace {
QString xy(QPoint p) {
    return QStringLiteral("(%1, %2)").arg(p.x()).arg(p.y());
}
struct Drill {
    QPoint center;
    int diameter;
    QString label;
};
}

StudioInspection StudioDocument::inspect() const {
    StudioInspection report;
    if (const auto reason = validate(); !reason.isEmpty()) {
        report.findings.append(QStringLiteral("结构错误：") + reason);
        report.violations = 1;
        return report;
    }
    auto record = [&](const QString& label, const QString& rule, double actual, int limit) {
        if (actual >= limit) return;
        ++report.violations;
        if (report.findings.size() < 200)
            report.findings.append(QStringLiteral("%1：%2 %3 < %4 mil").arg(label, rule).arg(actual, 0, 'f', 3).arg(limit));
    };
    auto edge = [&](QPoint p) { return edgeClearance(p,p); };
    QList<Drill> drills;
    auto hole = [&](const QString& label, QPoint p, int outer, int drill) {
        record(label, QStringLiteral("孔径"), drill, 12);
        record(label, QStringLiteral("孔环"), (outer - drill) / 2.0, 5);
        record(label, QStringLiteral("板边距"), edge(p) - outer / 2.0, 10);
        drills.append({p, drill, label});
    };
    for (const auto& t : tracks) {
        const auto label = QStringLiteral("走线 %1 · 层 %2 · %3 至 %4 · 宽 %5")
            .arg(report.items.size()+1).arg(t.layer).arg(xy(t.start), xy(t.end)).arg(t.width);
        report.items.append(label);
        if (!signalLayer(t.layer)) continue;
        record(label, QStringLiteral("线宽"), t.width, 8);
        record(label, QStringLiteral("板边距"), edgeClearance(t.start,t.end) - t.width / 2.0, 10);
    }
    for (const auto& h : holes) {
        const auto label = QStringLiteral("%1 %2 · %3 · %4 × %5 · 孔径 %6 · 层 %7")
            .arg(h.via ? QStringLiteral("过孔") : QStringLiteral("焊盘 ") + h.name).arg(report.items.size()+1)
            .arg(xy(h.center)).arg(h.diameter).arg(h.sizeY()).arg(h.drill).arg(h.layer);
        report.items.append(label);
        const auto bounds = h.bounds();
        record(label, QStringLiteral("板边距"), edgeClearance(bounds), 10);
        if (h.drill) {
            record(label, QStringLiteral("孔径"), h.drill, 12);
            record(label, QStringLiteral("孔环"), (qMin(h.diameter, h.sizeY()) - h.drill) / 2.0, 5);
            drills.append({h.center, h.drill, label});
        }
    }
    for (const auto& p : parts) {
        const auto name = p.designator();
        if (p.definition) {
            const auto geometry = p.placed();
            report.items.append(QStringLiteral("%1 · %2 · %3 · %4° · %5 脚").arg(name,p.footprint,xy(p.origin)).arg(p.turns*90).arg(geometry.pads.size()));
            for (const auto& pin : geometry.pads) {
                const auto pinLabel = name + '-' + pin.name + ' ' + xy(pin.center.toPoint());
                if (pin.drill) {
                    record(pinLabel, QStringLiteral("孔径"), pin.drill, 12);
                    record(pinLabel, QStringLiteral("孔环"), (qMin(pin.width,pin.height)-pin.drill)/2.0, 5);
                    drills.append({pin.center.toPoint(),pin.drill,pinLabel});
                }
                const QPointF half(pin.width / 2.0, pin.height / 2.0);
                record(pinLabel,QStringLiteral("板边距"), edgeClearance(QRectF(pin.center-half,pin.center+half)),10);
            }
            continue;
        }
        report.items.append(QStringLiteral("%1 · AXIAL300 · %2 至 %3 · %4°").arg(name, xy(p.origin), xy(p.second())).arg(p.turns * 90));
        hole(name + QStringLiteral("-1 ") + xy(p.origin), p.origin, 80, 30);
        hole(name + QStringLiteral("-2 ") + xy(p.second()), p.second(), 80, 30);
    }
    for (const auto& z : zones) {
        if (z.layer == 7 || z.layer == 8) {
            report.items.append(QStringLiteral("丝印矩形 %1 · 层 %2 · %3 至 %4")
                .arg(report.items.size()+1).arg(z.layer).arg(xy(z.low),xy(z.high)));
            continue;
        }
        if (z.layer == 12) {
            report.items.append(QStringLiteral("禁布区 %1 · 全信号层 · %2 至 %3")
                .arg(report.items.size()+1).arg(xy(z.low), xy(z.high)));
            continue;
        }
        const auto label = QStringLiteral("铜区 %1 · 层 %2 · %3 至 %4")
            .arg(report.items.size()+1).arg(z.layer).arg(xy(z.low), xy(z.high));
        report.items.append(label);
        record(label, QStringLiteral("板边距"), edgeClearance(QRectF(z.low,z.high)), 10);
    }
    for (const auto& a : arcs) {
        const auto label = QStringLiteral("圆弧 %1 · 层 %2 · 圆心 %3 · 半径 %4 · 象限掩码 %5 · 宽 %6")
            .arg(report.items.size()+1).arg(a.layer).arg(xy(a.center)).arg(a.radius).arg(a.quadrants).arg(a.width);
        report.items.append(label);
        if (a.layer == 7 || a.layer == 8) continue;
        const auto box = a.bounds();
        record(label, QStringLiteral("线宽"), a.width, 8);
        record(label, QStringLiteral("板边距"), edgeClearance(box), 10);
    }
    for (const auto& text : texts) {
        const auto label = QStringLiteral("文字 %1 · 层 %2 · %3 · 高 %4 · 线宽 %5 · ")
            .arg(report.items.size()+1).arg(text.layer).arg(xy(text.position)).arg(text.height).arg(text.stroke) + text.value;
        report.items.append(label);
        if (signalLayer(text.layer)) {
            record(label, QStringLiteral("线宽"), text.stroke, 8);
            const auto box = text.bounds();
            record(label, QStringLiteral("板边距（近似）"), edgeClearance(box), 10);
        }
    }
    for (qsizetype i = 0; i < drills.size(); ++i) {
        const auto& a = drills.at(i);
        for (qsizetype j = 0; j < i; ++j) {
            const auto& b = drills.at(j);
            const auto delta = a.center - b.center;
            const double radii = (a.diameter + b.diameter) / 2.0;
            if (std::abs(delta.x()) >= radii + 10 || std::abs(delta.y()) >= radii + 10) continue;
            const auto gap = std::hypot(delta.x(), delta.y()) - radii;
            if (gap >= 10) continue;
            if (report.findings.size() >= 200) ++report.violations;
            else record(a.label + QStringLiteral(" 与 ") + b.label, QStringLiteral("孔壁间距"), gap, 10);
        }
    }
    return report;
}

}

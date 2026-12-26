#include "application/StudioBoard.h"
#include "geometry/PrimitiveHit.h"
#include <QLineF>

namespace pt {
namespace {
double separation(QPointF a, QPointF b, QPointF c, QPointF d) {
    if (QLineF(a,b).intersects(QLineF(c,d)) == QLineF::BoundedIntersection) return 0;
    return std::min({segmentDistance(a,c,d), segmentDistance(b,c,d), segmentDistance(c,a,b), segmentDistance(d,a,b)});
}
bool interior(const QList<QPoint>& polygon, QPointF p) {
    bool inside = false;
    QPointF a = polygon.last();
    for (QPointF b : polygon) {
        if ((a.y() > p.y()) != (b.y() > p.y()) && p.x() < a.x() + (b.x()-a.x())*(p.y()-a.y())/(b.y()-a.y()))
            inside = !inside;
        a = b;
    }
    return inside;
}
}

QList<QPoint> StudioDocument::perimeter() const {
    if (!outline.isEmpty()) return outline;
    return {{0,0},{width,0},{width,height},{0,height}};
}

double StudioDocument::edgeClearance(QPointF a, QPointF b) const {
    if (outline.isEmpty()) return std::min({a.x(),a.y(),width-a.x(),height-a.y(),b.x(),b.y(),width-b.x(),height-b.y()});
    if (!interior(outline,a) || !interior(outline,b)) return -1;
    double gap = 100000;
    QPointF c = outline.last();
    for (QPointF d : outline) {
        gap = qMin(gap, separation(a,b,c,d));
        c = d;
    }
    return gap;
}

double StudioDocument::edgeClearance(QRectF box) const {
    if (outline.isEmpty()) return edgeClearance(box.topLeft(),box.bottomRight());
    return std::min({edgeClearance(box.topLeft(),box.topRight()),edgeClearance(box.topRight(),box.bottomRight()),
                     edgeClearance(box.bottomRight(),box.bottomLeft()),edgeClearance(box.bottomLeft(),box.topLeft())});
}

QString StudioDocument::validateKeepouts() const {
    QList<QRectF> forbidden;
    for (const auto& zone : zones) if (zone.layer == 12) forbidden.append(QRectF(zone.low, zone.high));
    if (forbidden.isEmpty()) return {};
    for (const auto& line : tracks) {
        if (!signalLayer(line.layer)) continue;
        const auto r = line.width / 2.0;
        const auto bounds = QRectF(line.start,line.end).normalized().adjusted(-r,-r,r,r);
        for (const auto& box : std::as_const(forbidden)) {
            if (bounds.right() < box.left() || bounds.left() > box.right() || bounds.bottom() < box.top() || bounds.top() > box.bottom()) continue;
            if (box.contains(line.start) || box.contains(line.end)
                || separation(line.start,line.end,box.topLeft(),box.topRight()) <= r
                || separation(line.start,line.end,box.topRight(),box.bottomRight()) <= r
                || separation(line.start,line.end,box.bottomRight(),box.bottomLeft()) <= r
                || separation(line.start,line.end,box.bottomLeft(),box.topLeft()) <= r)
                return QStringLiteral("走线含线宽触及禁布区，操作已取消。");
        }
    }
    const auto firstZone = firstArc() - zones.size();
    for (qsizetype row = tracks.size(); row < firstText() + texts.size(); ++row) {
        if (row >= firstZone && row < firstArc() && !signalLayer(zones.at(row-firstZone).layer)) continue;
        if (row >= firstArc() && row < firstText() && (arcs.at(row-firstArc()).layer == 7 || arcs.at(row-firstArc()).layer == 8)) continue;
        if (row >= firstText() && !signalLayer(texts.at(row-firstText()).layer)) continue;
        const auto bounds = itemBounds(row);
        for (const auto& box : std::as_const(forbidden)) {
            if (bounds.right() >= box.left() && bounds.left() <= box.right() && bounds.bottom() >= box.top() && bounds.top() <= box.bottom())
                return QStringLiteral("清单第 %1 项外框触及禁布区，操作已取消。").arg(row+1);
        }
    }
    return {};
}

QString StudioDocument::validateOutline() const {
    if (outline.isEmpty()) return {};
    const auto count = outline.size();
    if (count < 3 || count > 128) return QStringLiteral("板框须有 3–128 个顶点。");
    QPoint high;
    for (const auto p : outline) {
        if (p.x() < 0 || p.y() < 0 || p.x() > width || p.y() > height) return QStringLiteral("板框顶点越界。");
        high = QPoint(qMax(high.x(), p.x()), qMax(high.y(), p.y()));
    }
    if (high != QPoint(width,height)) return QStringLiteral("板框尺寸与顶点不符。");
    for (qsizetype i = 0; i < count; ++i) {
        const QPointF a = outline.at(i), b = outline.at((i+1)%count), c = outline.at((i+2)%count);
        const auto u = b-a, v = c-b;
        if (u.x()*v.y() == u.y()*v.x()) return QStringLiteral("板框有重复、折返或多余共线点。");
        for (qsizetype j = i+2; j < count; ++j) {
            if (i == 0 && j == count-1) continue;
            if (separation(a,b,outline.at(j),outline.at((j+1)%count)) <= 1e-8)
                return QStringLiteral("板框不能自交或自接触。");
        }
    }
    for (const auto& track : tracks)
        if (edgeClearance(track.start,track.end) < track.width/2.0) return QStringLiteral("走线越过板框或线宽超出边界。");
    for (qsizetype row = tracks.size(); row < firstText()+texts.size(); ++row)
        if (edgeClearance(itemBounds(row)) <= 0) return QStringLiteral("清单第 %1 项外框触及或越过多边形板框。").arg(row+1);
    return {};
}

bool StudioSession::setOutline(QList<QPoint> points, QString* error) {
    auto candidate = m_document;
    QPoint high;
    for (auto p : points) high = QPoint(qMax(high.x(), p.x()), qMax(high.y(), p.y()));
    candidate.width = high.x();
    candidate.height = high.y();
    candidate.outline.clear();
    if (points != candidate.perimeter()) candidate.outline = std::move(points);
    if (candidate.perimeter() == m_document.perimeter()) {
        if (error) *error = QStringLiteral("板框未改变。");
        return false;
    }
    return commit(std::move(candidate),error);
}
}

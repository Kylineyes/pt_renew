#include "application/StudioBoard.h"

#include <cmath>

namespace pt {
namespace {
double distanceToSegment(QPointF p, QPointF a, QPointF b) {
    const auto d = b - a;
    const auto t = qBound(0.0, QPointF::dotProduct(p - a, d) / QPointF::dotProduct(d, d), 1.0);
    const auto offset = p - a - t * d;
    return std::hypot(offset.x(), offset.y());
}
QRectF expanded(QPoint a, QPoint b, double r) {
    return QRectF(a, b).normalized().adjusted(-r, -r, r, r);
}
}

QList<qsizetype> StudioDocument::hits(QPointF point, int layer, double tolerance) const {
    QList<qsizetype> rows;
    qsizetype row = 0;
    for (const auto& t : tracks) {
        if (t.layer == layer && distanceToSegment(point, t.start, t.end) <= tolerance + t.width / 2.0)
            rows.prepend(row);
        ++row;
    }
    for (const auto& h : holes) {
        const auto d = point - h.center;
        if (std::hypot(d.x(), d.y()) <= tolerance + h.diameter / 2.0) rows.prepend(row);
        ++row;
    }
    for (const auto& p : parts) {
        const auto first = point - p.origin, second = point - p.second();
        if (std::hypot(first.x(), first.y()) <= tolerance + 40 || std::hypot(second.x(), second.y()) <= tolerance + 40
            || distanceToSegment(point, p.origin, p.second()) <= tolerance) rows.prepend(row);
        ++row;
    }
    for (qsizetype i = zones.size(); i-- > 0;) {
        const auto& z = zones.at(i);
        if (z.layer == layer && expanded(z.low, z.high, tolerance).contains(point)) rows.append(row + i);
    }
    return rows;
}

QRectF StudioDocument::itemBounds(qsizetype row) const {
    if (row < 0) return {};
    if (row < tracks.size()) {
        const auto& t = tracks.at(row);
        return expanded(t.start, t.end, t.width / 2.0);
    }
    row -= tracks.size();
    if (row < holes.size()) {
        const auto& h = holes.at(row);
        return expanded(h.center, h.center, h.diameter / 2.0);
    }
    row -= holes.size();
    if (row < parts.size()) {
        const auto& p = parts.at(row);
        return expanded(p.origin, p.second(), 40);
    }
    row -= parts.size();
    if (row < zones.size()) return QRectF(zones.at(row).low, zones.at(row).high);
    return {};
}

bool StudioSession::moveItem(qsizetype row, quint64 expectedRevision, QPoint delta, QString* error) {
    if (error) error->clear();
    if (row < 0 || expectedRevision != revision() || delta.isNull()) return false;
    const auto bounds = m_document.itemBounds(row);
    if (bounds.isEmpty() || !QRectF(0, 0, m_document.width, m_document.height).contains(bounds.translated(delta))) {
        if (error) *error = QStringLiteral("移动超出板框，已保留原位置。");
        return false;
    }
    auto candidate = m_document;
    if (row < candidate.tracks.size()) {
        auto& line = candidate.tracks[row];
        line.start += delta;
        line.end += delta;
    } else if ((row -= candidate.tracks.size()) < candidate.holes.size()) {
        candidate.holes[row].center += delta;
    } else if ((row -= candidate.holes.size()) < candidate.parts.size()) {
        candidate.parts[row].origin += delta;
    } else {
        auto& zone = candidate.zones[row - candidate.parts.size()];
        zone.low += delta;
        zone.high += delta;
    }
    return commit(std::move(candidate), error);
}

}

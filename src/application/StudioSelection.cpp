#include "application/StudioBoard.h"

#include "geometry/PrimitiveHit.h"

namespace pt {
namespace {
QRectF expanded(QPoint a, QPoint b, double r) {
    return QRectF(a, b).normalized().adjusted(-r, -r, r, r);
}
}

QList<qsizetype> StudioDocument::hits(QPointF point, int layer, double tolerance) const {
    QList<qsizetype> rows;
    qsizetype row = 0;
    for (const auto& t : tracks) {
        if (t.layer == layer && segmentDistance(point, t.start, t.end) <= tolerance + t.width / 2.0)
            rows.prepend(row);
        ++row;
    }
    for (const auto& h : holes) {
        if (h.visibleOn(layer) && padHit(h.pad(), point, tolerance)) rows.prepend(row);
        ++row;
    }
    for (const auto& p : parts) {
        if (p.definition) {
            if (p.hit(point, layer, tolerance)) rows.prepend(row);
            ++row;
            continue;
        }
        const auto first = point - p.origin, second = point - p.second();
        if (std::hypot(first.x(), first.y()) <= tolerance + 40 || std::hypot(second.x(), second.y()) <= tolerance + 40
            || (layer == 1 && segmentDistance(point, p.origin, p.second()) <= tolerance)) rows.prepend(row);
        ++row;
    }
    for (qsizetype i = zones.size(); i-- > 0;) {
        const auto& z = zones.at(i);
        if ((z.layer == layer || z.layer == 12) && expanded(z.low, z.high, tolerance).contains(point)) rows.append(row + i);
    }
    for (qsizetype i = 0; i < arcs.size(); ++i) {
        const auto& a = arcs.at(i);
        if ((a.layer == 13 || a.layer == layer) && arcHit(a.arc(), point, tolerance)) rows.prepend(firstArc() + i);
    }
    for (qsizetype i = 0; i < texts.size(); ++i) {
        const auto& text = texts.at(i);
        if (text.visibleOn(layer) && text.bounds().adjusted(-tolerance,-tolerance,tolerance,tolerance).contains(point))
            rows.prepend(firstText() + i);
    }
    return rows;
}

std::optional<StudioObject> StudioDocument::item(qsizetype row) const {
    if (row < 0) return {};
    if (row < tracks.size()) return tracks.at(row);
    row -= tracks.size();
    if (row < holes.size()) return holes.at(row);
    row -= holes.size();
    if (row < parts.size()) return parts.at(row);
    row -= parts.size();
    if (row < zones.size()) return zones.at(row);
    row -= zones.size();
    if (row < arcs.size()) return arcs.at(row);
    row -= arcs.size();
    if (row < texts.size()) return texts.at(row);
    return {};
}

bool StudioSession::replaceItem(qsizetype row, quint64 expectedRevision, StudioObject value, QString* error) {
    if (error) error->clear();
    const auto current = m_document.item(row);
    if (expectedRevision != m_revision || !current || current->index() != value.index()) {
        if (error) *error = QStringLiteral("选中对象已失效，请重新选择。");
        return false;
    }
    auto candidate = m_document;
    if (auto* t = std::get_if<StudioItem>(&value)) {
        t->id = candidate.tracks.at(row).id;
        candidate.tracks[row] = *t;
    } else if (auto* h = std::get_if<StudioHole>(&value)) {
        auto& dest = candidate.holes[row - candidate.tracks.size()];
        h->id = dest.id;
        h->via = dest.via;
        dest = *h;
    } else if (const auto* p = std::get_if<StudioPart>(&value)) {
        const auto& old = std::get<StudioPart>(*current);
        if (p->definition != old.definition || (old.definition && (p->number != old.number || p->footprint != old.footprint))) {
            if (error) *error = QStringLiteral("属性编辑不能替换封装定义。");
            return false;
        }
        candidate.parts[row - candidate.tracks.size() - candidate.holes.size()] = *p;
    } else if (auto* text = std::get_if<StudioText>(&value)) {
        auto& dest = candidate.texts[row - candidate.firstText()];
        text->id = dest.id;
        dest = *text;
    } else if (auto* a = std::get_if<StudioArc>(&value)) {
        auto& dest = candidate.arcs[row - candidate.firstArc()];
        a->id = dest.id;
        dest = *a;
    } else {
        auto& dest = candidate.zones[row - candidate.tracks.size() - candidate.holes.size() - candidate.parts.size()];
        auto z = std::get<StudioZone>(value);
        z.id = dest.id;
        dest = z;
    }
    if (candidate.encode() == m_document.encode()) {
        if (error) *error = QStringLiteral("属性没有变化。");
        return false;
    }
    if (!commit(std::move(candidate), error)) return false;
    if (const auto* p = std::get_if<StudioPart>(&value)) m_nextPart = qMax(m_nextPart, p->number + 1);
    return true;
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
        return h.bounds();
    }
    row -= holes.size();
    if (row < parts.size()) {
        const auto& p = parts.at(row);
        if (p.definition) return p.placed().bounds();
        return expanded(p.origin, p.second(), 40);
    }
    row -= parts.size();
    if (row < zones.size()) return QRectF(zones.at(row).low, zones.at(row).high);
    row -= zones.size();
    if (row < arcs.size()) return arcs.at(row).bounds();
    row -= arcs.size();
    if (row < texts.size()) return texts.at(row).bounds();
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
    } else if ((row -= candidate.parts.size()) < candidate.zones.size()) {
        auto& zone = candidate.zones[row];
        zone.low += delta;
        zone.high += delta;
    } else if ((row -= candidate.zones.size()) < candidate.arcs.size()) {
        candidate.arcs[row].center += delta;
    } else {
        candidate.texts[row - candidate.arcs.size()].position += delta;
    }
    return commit(std::move(candidate), error);
}

}

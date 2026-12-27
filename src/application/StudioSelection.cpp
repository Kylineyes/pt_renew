#include "application/StudioBoard.h"
#include "application/BoardEditSession.h"

#include "geometry/PrimitiveHit.h"
#include <QHash>
#include <QSet>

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
        if (visibleArtwork(t.layer,layer) && segmentDistance(point, t.start, t.end) <= tolerance + t.width / 2.0)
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
        if ((visibleArtwork(z.layer,layer) || z.layer == 12) && expanded(z.low, z.high, tolerance).contains(point)) rows.append(row + i);
    }
    for (qsizetype i = 0; i < arcs.size(); ++i) {
        const auto& a = arcs.at(i);
        if ((a.layer == 13 || visibleArtwork(a.layer,layer)) && arcHit(a.arc(), point, tolerance)) rows.prepend(firstArc() + i);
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

QList<qsizetype> StudioDocument::matchingSizes(qsizetype row, bool all) const {
    QList<qsizetype> matches;
    const auto source = item(row);
    if (!source) return matches;
    if (const auto* line = std::get_if<StudioItem>(&*source)) {
        for (qsizetype i=0; i<tracks.size(); ++i) if (all || tracks.at(i).width == line->width) matches.append(i);
    } else if (const auto* pad = std::get_if<StudioHole>(&*source)) {
        for (qsizetype i=0; i<holes.size(); ++i) {
            const auto& target = holes.at(i);
            if (target.via != pad->via || (target.drill == 0) != (pad->drill == 0)) continue;
            if (all || target.drill == pad->drill) matches.append(tracks.size()+i);
        }
    } else if (const auto* text = std::get_if<StudioText>(&*source)) {
        for (qsizetype i=0; i<texts.size(); ++i) if (all || texts.at(i).height == text->height) matches.append(firstText()+i);
    }
    return matches;
}

bool StudioSession::changeSizes(qsizetype row, quint64 expectedRevision, const StudioObject& value, bool all, QString* error) {
    const auto source = m_document.item(row);
    if (expectedRevision != m_revision || !source || source->index() != value.index()) {
        if (error) *error = QStringLiteral("编辑对象已失效。");
        return false;
    }
    auto candidate = m_document;
    for (const auto i : m_document.matchingSizes(row,all)) {
        if (const auto* line = std::get_if<StudioItem>(&value)) candidate.tracks[i].width = line->width;
        else if (const auto* hole = std::get_if<StudioHole>(&value)) {
            auto& dest = candidate.holes[i-candidate.tracks.size()];
            dest.diameter = hole->diameter;
            dest.height = hole->height;
            dest.drill = hole->drill;
        } else if (const auto* text = std::get_if<StudioText>(&value)) {
            auto& dest = candidate.texts[i-candidate.firstText()];
            dest.height = text->height;
            dest.stroke = text->stroke;
        }
    }
    if (candidate.encode() == m_document.encode()) {
        if (error) *error = QStringLiteral("没有需要改动的尺寸。");
        return false;
    }
    return commit(std::move(candidate),error);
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

QString StudioSession::followPins(StudioDocument& candidate) const {
    if (candidate.parts.size() != m_document.parts.size() || candidate.tracks.isEmpty()
        || candidate.parts.constData() == m_document.parts.constData()) return {};
    const auto pins = [](const StudioPart& part) {
        if (part.definition) return part.placed().pads;
        return QList<Pad>{{part.origin,80,80,1,30,0,13,QStringLiteral("1"),{}},
                          {part.second(),80,80,1,30,0,13,QStringLiteral("2"),{}}};
    };
    using Key = QPair<QPoint,int>;
    QHash<Key,QPair<QPoint,int>> targets;
    QSet<Key> ambiguous, changed;
    auto insert = [&](QPoint from, int layer, QPoint to, int targetLayer) {
        for (int l = 1; l <= 6; ++l) {
            if (layer != 13 && layer != l) continue;
            const Key key{from,l};
            if (from != to || layer != targetLayer) changed.insert(key);
            if (targets.contains(key)) ambiguous.insert(key);
            targets.insert(key,{to,targetLayer});
        }
    };
    for (const auto& h : m_document.holes) insert(h.center,h.layer,h.center,h.layer);
    for (qsizetype i = 0; i < candidate.parts.size(); ++i) {
        const auto before = pins(m_document.parts.at(i)), after = pins(candidate.parts.at(i));
        if (before.size() != after.size()) return QStringLiteral("元件引脚集合发生变化，不能自动拖线。");
        for (qsizetype j = 0; j < before.size(); ++j) {
            const auto& p = before.at(j);
            const auto& q = after.at(j);
            if (p.name != q.name) return QStringLiteral("引脚次序变化，不能自动拖线。");
            insert(p.center.toPoint(),p.layer,q.center.toPoint(),q.layer);
        }
    }
    for (auto& line : candidate.tracks) {
        for (auto* endpoint : {&line.start,&line.end}) {
            const Key key{*endpoint,line.layer};
            if (!changed.contains(key)) continue;
            const auto it = targets.constFind(key);
            if (it == targets.cend()) continue;
            if (ambiguous.contains(key)) return QStringLiteral("走线端点有多个同心焊盘或过孔，不能确认跟随对象。");
            if (it->second != 13 && it->second != line.layer) return QStringLiteral("翻面会让端点离开原铜层，请先处理走线。");
            *endpoint = it->first;
        }
    }
    return candidate.validate();
}

bool StudioSession::splitTrack(qsizetype row, quint64 expectedRevision, QPoint point, QString* error) {
    if (expectedRevision != revision() || row < 0 || row >= m_document.tracks.size()) {
        if (error) *error = QStringLiteral("走线选择已失效。");
        return false;
    }
    const auto t = m_document.tracks.at(row);
    if (!signalLayer(t.layer) || !BoardEditSession::isSplitPoint({t.start,t.end,t.width,t.layer},point)) {
        if (error) *error = QStringLiteral("分点须为信号层走线内部的整数点，不能是端点或偏离中心线。");
        return false;
    }
    auto next = m_document;
    next.tracks[row].end = point;
    next.tracks.append({point,t.end,m_nextId,t.width,t.layer});
    if (!commit(std::move(next),error,false,0,false)) return false;
    ++m_nextId;
    return true;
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

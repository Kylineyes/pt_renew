#include "domain/BoardDocument.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace pt {

bool translateComponentGeometry(BoardDocument& candidate, qsizetype index, QPoint delta) {
    if (index < 0 || index >= candidate.components.size() || delta.isNull()) return false;
    auto next = candidate;
    auto& component = next.components[index];
    bool valid = true;
    auto shifted = [&](QPointF point) {
        point += delta;
        for (const auto value : {point.x(), point.y()})
            if (!std::isfinite(value) || std::abs(value) > 1000000 || std::trunc(value) != value) valid = false;
        return point;
    };
    component.origin = shifted(component.origin);
    component.commentLabel.position = shifted(component.commentLabel.position);
    component.designatorLabel.position = shifted(component.designatorLabel.position);
    // 前方自由走线可能已经删除，不能复用原板的走线数组下标。
    auto move = [&](auto& items, auto translate) {
        for (qsizetype i = 0; i < items.size(); ++i)
            if (items.at(i).source.component == index) translate(items[i]);
    };
    move(next.tracks, [&](Track& t) { t.start = shifted(t.start); t.end = shifted(t.end); });
    auto center = [&](auto& item) { item.center = shifted(item.center); };
    move(next.pads, center);
    move(next.vias, center);
    move(next.arcs, center);
    move(next.fills, [&](Fill& f) {
        f.rectangle = QRectF(shifted(f.rectangle.topLeft()), shifted(f.rectangle.bottomRight()));
    });
    move(next.texts, [&](BoardText& t) { t.position = shifted(t.position); });
    if (valid) candidate = std::move(next);
    return valid;
}

QRectF BoardText::previewEnvelope() const {
    if (value.isEmpty()) return {};
    const qreal radius = std::hypot(height * 1.5 * value.size(), height * 1.5);
    const QPointF extent(radius, radius);
    return QRectF(position - extent, position + extent);
}

qsizetype BoardDocument::primitiveCount() const {
    return tracks.size() + pads.size() + vias.size() + arcs.size() + fills.size() + texts.size();
}

QRectF BoardDocument::bounds() const {
    qreal left = std::numeric_limits<qreal>::max();
    qreal top = left, right = -left, bottom = -left;
    auto add = [&](const QRectF& rectangle) {
        const auto r = rectangle.normalized();
        left = std::min(left, r.left()); top = std::min(top, r.top());
        right = std::max(right, r.right()); bottom = std::max(bottom, r.bottom());
    };
    for (const auto& t : tracks) add(QRectF(t.start, t.end).normalized().adjusted(-t.width / 2.0, -t.width / 2.0, t.width / 2.0, t.width / 2.0));
    for (const auto& p : pads) add(QRectF(p.center.x() - p.width / 2.0, p.center.y() - p.height / 2.0, p.width, p.height));
    for (const auto& v : vias) add(QRectF(v.center.x() - v.diameter / 2.0, v.center.y() - v.diameter / 2.0, v.diameter, v.diameter));
    for (const auto& a : arcs) {
        const qreal r = a.radius + a.width / 2.0;
        add(QRectF(a.center - QPointF(r, r), a.center + QPointF(r, r)));
    }
    for (const auto& f : fills) add(f.rectangle);
    for (const auto& t : texts) {
        const auto box = t.previewEnvelope();
        if (!box.isEmpty()) add(box);
    }
    return left <= right ? QRectF(QPointF(left, top), QPointF(right, bottom)) : QRectF(-500, -500, 1000, 1000);
}

}

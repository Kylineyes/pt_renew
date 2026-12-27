#include "domain/BoardDocument.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace pt {

bool transformComponentGeometry(BoardDocument& candidate, qsizetype index, QPoint delta, int quarterTurns) {
    if (index < 0 || index >= candidate.components.size() || quarterTurns < 0 || quarterTurns > 3
        || (!quarterTurns && delta.isNull())) return false;
    auto next = candidate;
    auto& component = next.components[index];
    const auto origin = component.origin;
    bool valid = true;
    auto shifted = [&](QPointF point) {
        // 板上坐标已经包含实例姿态；只绕旧原点增量旋转，不解释 placement。
        for (int i = 0; i < quarterTurns; ++i) {
            const auto offset = point - origin;
            point = origin + QPointF(-offset.y(), offset.x());
        }
        point += delta;
        for (const auto value : {point.x(), point.y()})
            if (!std::isfinite(value) || std::abs(value) > 1000000 || std::trunc(value) != value) valid = false;
        return point;
    };
    auto text = [&](auto& t) {
        t.position = shifted(t.position);
        if (!quarterTurns) return;
        if (t.direction < 0 || t.direction > 3) { valid = false; return; }
        t.direction = rotatedTextDirection(t.direction, t.mirrored, quarterTurns);
    };
    component.origin = shifted(component.origin);
    text(component.commentLabel);
    text(component.designatorLabel);
    // 前方自由走线可能已经删除，不能复用原板的走线数组下标。
    auto move = [&](auto& items, auto translate) {
        for (qsizetype i = 0; i < items.size(); ++i)
            if (items.at(i).source.component == index) translate(items[i]);
    };
    move(next.tracks, [&](Track& t) { t.start = shifted(t.start); t.end = shifted(t.end); });
    move(next.pads, [&](Pad& p) {
        p.center = shifted(p.center);
        if (quarterTurns % 2) std::swap(p.width, p.height);
    });
    move(next.vias, [&](Via& v) { v.center = shifted(v.center); });
    move(next.arcs, [&](Arc& a) {
        a.center = shifted(a.center);
        if (quarterTurns) {
            if (a.quadrants < 1 || a.quadrants > 15) { valid = false; return; }
            a.quadrants = ((a.quadrants << quarterTurns) & 15) | (a.quadrants >> (4 - quarterTurns));
        }
    });
    move(next.fills, [&](Fill& f) {
        const QRectF box(shifted(f.rectangle.topLeft()), shifted(f.rectangle.bottomRight()));
        f.rectangle = quarterTurns ? box.normalized() : box;
    });
    move(next.texts, text);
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

QString BoardDocument::dimensionsText() const {
    const auto format = [](double mil) {
        return QStringLiteral("%1 mil / %2 mm").arg(mil,0,'f',2).arg(mil*0.0254,0,'f',4);
    };
    const auto extent = [&](QRectF box) {
        return QStringLiteral("最小 X：%1\n最小 Y：%2\nX 尺寸：%3\nY 尺寸：%4")
            .arg(format(box.left()),format(box.top()),format(box.width()),format(box.height()));
    };
    QStringList rows{QStringLiteral("板图尺寸 · 当前修订 %1 · Y 向上").arg(workingRevision)};
    qsizetype count = 0;
    double x0 = 0, x1 = 0, y0 = 0, y1 = 0;
    for (const auto& line : tracks) {
        if (line.layer != 11 || line.source.component >= 0) continue;
        if (!count++) { x0 = x1 = line.start.x(); y0 = y1 = line.start.y(); }
        for (const auto p : {line.start,line.end}) {
            x0 = qMin(x0,p.x()); y0 = qMin(y0,p.y());
            x1 = qMax(x1,p.x()); y1 = qMax(y1,p.y());
        }
    }
    if (count) rows << QStringLiteral("\n板框层自由线中心范围（%1 段，不判定闭合）").arg(count)
                    << extent({QPointF(x0,y0),QPointF(x1,y1)});
    else rows << QStringLiteral("\n无板框层自由线，不推断板框尺寸。");
    if (primitiveCount() > texts.size() || std::any_of(texts.cbegin(),texts.cend(),[](const auto& t) { return !t.value.isEmpty(); }))
        rows << QStringLiteral("\n全部图元预览范围（含线宽，文字与圆弧为保守外框）") << extent(bounds());
    else rows << QStringLiteral("\n没有可量取的图元。");
    rows << QStringLiteral("\n按全部图层统计，不随视口或图层显隐变化，不用于生产定尺寸。");
    return rows.join('\n') + '\n';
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

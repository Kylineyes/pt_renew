#pragma once

#include "domain/BoardDocument.h"
#include <algorithm>
#include <cmath>

namespace pt {
inline qreal segmentDistance(QPointF point, QPointF a, QPointF b) {
    const auto delta = b-a;
    const auto squared = QPointF::dotProduct(delta,delta);
    const auto t = squared > 0 ? std::clamp(QPointF::dotProduct(point-a,delta)/squared,0.0,1.0) : 0.0;
    const auto offset = point-(a+t*delta);
    return std::hypot(offset.x(),offset.y());
}
inline qreal padRadius(const Pad& pad) {
    const auto minor = qMin(pad.width,pad.height);
    return pad.shape == 1 ? minor/2.0 : pad.shape == 4 ? minor/4.0 : 0.0;
}
inline const qreal bevelFraction = 1.0-1.0/std::sqrt(2.0);

inline bool padHit(const Pad& pad, QPointF point, qreal tolerance) {
    const qreal x = std::abs(point.x()-pad.center.x()), y = std::abs(point.y()-pad.center.y());
    const qreal w = pad.width/2.0, h = pad.height/2.0;
    if (pad.shape == 3) {
        const qreal dx = pad.width*bevelFraction, dy = pad.height*bevelFraction;
        // 折到第一象限。投影越过斜边端点时，最近点可能是端点而非延长线上的垂足。
        if (x <= w-dx) return y <= h+tolerance;
        if (y <= h-dy) return x <= w+tolerance;
        if ((x-w+dx)*dy <= (h-y)*dx) return true;
        return segmentDistance({x,y},{w-dx,h},{w,h-dy}) <= tolerance;
    }
    if (pad.shape != 1 && pad.shape != 2 && pad.shape != 4) return false;
    const qreal radius = padRadius(pad);
    return std::hypot(qMax(0.0,x-(w-radius)),qMax(0.0,y-(h-radius))) <= radius+tolerance;
}
}

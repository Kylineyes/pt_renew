#pragma once
#include "application/StudioBoard.h"
#include <QHash>
#include <QSet>

namespace pt {
struct BoardBorder {
    QPoint origin;
    StudioDocument shape;
    bool collect(const BoardDocument& board) {
        shape={};
        QHash<QPoint,QList<QPoint>> neighbors;
        QPoint start;
        int n=0;
        for (const auto& line : board.tracks) if (line.layer==11) {
            if (line.source.component>=0 || ++n>128 || line.start==line.end) return false;
            const auto a=line.start.toPoint(), b=line.end.toPoint();
            if (n==1) start=origin=a;
            origin={qMin(origin.x(),qMin(a.x(),b.x())),qMin(origin.y(),qMin(a.y(),b.y()))};
            neighbors[a].append(b); neighbors[b].append(a);
        }
        for (const auto& arc : board.arcs) if (arc.layer==11) return false;
        for (const auto& fill : board.fills) if (fill.layer==11) return false;
        if (n<3 || neighbors.size()!=n) return false;
        QPoint prior=start, here=start, high;
        QSet<QPoint> seen;
        for (int i=0; i<n; ++i) {
            const auto linked=neighbors.value(here);
            if (linked.size()!=2 || seen.contains(here)) return false;
            seen.insert(here);
            const auto p=here-origin;
            high={qMax(high.x(),p.x()),qMax(high.y(),p.y())};
            shape.outline.append(p);
            const auto next=linked.first()==prior ? linked.last() : linked.first();
            prior=here; here=next;
        }
        shape.width=high.x(); shape.height=high.y();
        return here==start && shape.validateOutline().isEmpty();
    }
};
}

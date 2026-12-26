#pragma once
#include "application/StudioBoard.h"
#include "geometry/StudioClearance.h"

namespace pt {
struct PlaneOptions {
    QRectF area;
    int layer = 1, grid = 100, width = 20;
    qsizetype net = -1;
    SpacingRules spacing;
};
struct PlaneResult {
    QString error;
    QList<StudioItem> tracks;
    qsizetype removed = 0, anchors = 0;
    std::shared_ptr<const BoardDocument> preview;
};
PlaneResult externalPlanePlan(const StudioSession& session, const Netlist* netlist, const PlaneOptions& options);
}

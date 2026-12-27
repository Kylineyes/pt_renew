#pragma once
#include "application/StudioBoard.h"

namespace pt {

struct PlacementPlan {
    QString error;
    QList<QPoint> targets;
    QList<int> turns;
    qint64 beforeMil = 0, afterMil = 0;
    int swaps = 0, relocations = 0;
    QStringList protectedParts;
    std::shared_ptr<const BoardDocument> preview;
};

PlacementPlan alignPlacement(const StudioSession& session, int grid, int gap);
PlacementPlan optimizePlacement(const StudioSession& session, const Netlist& netlist, int gap, int searchGrid = 0,
                                bool tryRotations = false);

}

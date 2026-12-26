#pragma once
#include "application/StudioBoard.h"

namespace pt {

struct PlacementPlan {
    QString error;
    QList<QPoint> targets;
    qint64 beforeMil = 0, afterMil = 0;
    int swaps = 0;
    std::shared_ptr<const BoardDocument> preview;
};

PlacementPlan optimizePlacement(const StudioSession& session, const Netlist& netlist, int gap);

}

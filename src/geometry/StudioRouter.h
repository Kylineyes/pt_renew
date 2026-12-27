#pragma once

#include "application/StudioBoard.h"
#include "geometry/StudioClearance.h"
#include "geometry/CopperConnectivity.h"

namespace pt {
enum class RoutePass { Memory, Horizontal, Vertical, L, Z, C, AnyTwo, Maze, AnyThree };
QList<RoutePass> routingPasses();
QString routePassName(RoutePass pass);
struct RouterOptions {
    int width = 12, step = 50, diameter = 50, drill = 20;
    QList<int> layers{1};
    WireBias bias = WireBias::Shortest;
    SpacingRules spacing;
    qsizetype net = -1, wire = -1;
    bool preferFewerVias = false;
    QMap<int,WireBias> layerBias;
    QList<RoutePass> passes;
    bool processPreRoutes=false;
};
struct RouterResult {
    QList<StudioItem> tracks;
    QList<StudioHole> vias;
    QString error;
    qsizetype connections = 0;
    std::shared_ptr<const BoardDocument> preview;
    QList<qsizetype> removedRows;
    qsizetype removedVias = 0;
    QStringList replacedNets;
    QStringList passReport;
};
struct RoutePrunePlan {
    QString error;
    QList<qsizetype> rows;
    double removedMil = 0;
    QList<StudioItem> replacements;
    std::shared_ptr<const BoardDocument> preview;
};
RoutePrunePlan removeViaPair(StudioSession session, const Netlist& nets, qsizetype net, const SpacingRules& rules);
enum class RoutePruneMode { Loops, Stubs };
RoutePrunePlan pruneSimpleRoutes(StudioSession session, const Netlist& nets, qsizetype net, RoutePruneMode mode);
RouterResult previewNetRemoval(StudioSession session, const Netlist& nets, qsizetype net);
RouterResult rerouteStudio(StudioSession session, const Netlist& nets, const RouterOptions& options);
RouterResult routeStudio(StudioSession session, const Netlist& nets, const RouterOptions& options);
}

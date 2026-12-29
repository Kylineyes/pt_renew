#pragma once

#include "application/StudioBoard.h"
#include "geometry/StudioClearance.h"
#include "geometry/CopperConnectivity.h"
#include <QSet>
#include <optional>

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
enum class FinishPass { MinimizeVias, Loops, DoubleBack, Stubs, TwoVias, Corners };
QList<FinishPass> finishPasses();
QString finishPassName(FinishPass pass);
struct FinishOptions {
    QList<FinishPass> passes=finishPasses();
    int radius=50;
    qsizetype net=-1;
    SpacingRules spacing;
};
class RouteOptimization {
public:
    static RouteOptimization relayout(StudioSession session,const Netlist& nets,int gap,int grid,const SpacingRules& spacing);
    static RouteOptimization calculate(StudioSession session,const Netlist& nets,const FinishOptions& options);
    const QString& error() const { return m_error; }
    const QStringList& report() const { return m_report; }
    std::shared_ptr<const BoardDocument> preview() const { return m_preview; }
    bool apply(StudioSession& session,const Netlist& nets,QString* error) const;
private:
    QString m_error;
    QStringList m_report;
    std::shared_ptr<const BoardDocument> m_preview;
    StudioDocument m_candidate;
    QByteArray m_source;
    Netlist m_nets;
    quint64 m_revision=0, m_firstId=0, m_nextId=0;
};
struct RouteStubEnd {
    QPoint point;
    int layer = 0, width = 0;
};
struct RouteStub {
    // 从悬空端到第一个分叉、孔或引脚，坐标相对于当前输入板图。
    QPolygonF path;
    int layer = 0, width = 0;
    double length = 0;
    bool endsAtVia = false;
    QStringList protection;
    bool readOnly() const { return !protection.isEmpty(); }
    RouteStubEnd tip() const { return {path.first().toPoint(),layer,width}; }
    QString description() const;
};
struct InlineVia {
    qsizetype index;
    int layer, width;
};
struct ViaPair {
    QList<qsizetype> bridges;
    qsizetype startVia, endVia;
    int targetLayer;
};
struct RouteLoopPath {
    qsizetype cut;
    QList<qsizetype> rows;
};
struct RouteLoop : RouteLoopPath {
    QList<RouteLoopPath> alternatives;
};
struct RoutePrunePlan {
    QString error;
    QList<qsizetype> rows;
    QSet<qsizetype> loopBreaks;
    QList<RouteLoop> loops;
    double removedMil = 0;
    QList<StudioItem> replacements;
    std::shared_ptr<const BoardDocument> preview;
    QList<RouteStub> stubs, protectedStubs;
    QList<InlineVia> inlineVias;
    QList<ViaPair> viaPairs;
};
RoutePrunePlan reviewViaPairs(StudioSession session, const Netlist& nets, qsizetype net, const SpacingRules& rules,
                              std::optional<qsizetype> bridge = {});
RoutePrunePlan reviewInlineVias(StudioSession session, const Netlist& nets, qsizetype net,
                                std::optional<qsizetype> selected = {});
RoutePrunePlan removeViaPair(StudioSession session, const Netlist& nets, qsizetype net, const SpacingRules& rules);
enum class RoutePruneMode { Loops, Stubs, SingleStub, SingleLoop };
RoutePrunePlan pruneSimpleRoutes(StudioSession session, const Netlist& nets, qsizetype net, RoutePruneMode mode,
                                 std::optional<RouteStubEnd> tip = {}, std::optional<qsizetype> loopCut = {},
                                 std::optional<qsizetype> keepRow = {}, std::optional<qsizetype> alternativeCut = {});
RouterResult previewNetRemoval(StudioSession session, const Netlist& nets, qsizetype net);
RouterResult rerouteStudio(StudioSession session, const Netlist& nets, const RouterOptions& options);
RouterResult routeStudio(StudioSession session, const Netlist& nets, const RouterOptions& options);
}

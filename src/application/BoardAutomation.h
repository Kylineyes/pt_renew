#pragma once
#include "application/BoardEditSession.h"
#include "application/RoutePreviewController.h"
#include "geometry/StudioRouter.h"
#include <QLineF>
#include <QSet>

namespace pt {
struct BoardRoutingRules {
    QList<RoutePass> passes=routingPasses();
    QMap<int,WireBias> directions;
    SpacingRules spacing;
    bool useExisting=true;
    int diameter=50,drill=20;
};
struct BoardLoopLine {
    qsizetype line;
    QLineF segment;
    int layer, width;
    bool breaksLoop;
    QString description() const;
    bool operator==(const BoardLoopLine& other) const;
};
struct BoardLoopPath {
    qsizetype cut=-1;
    QList<BoardLoopLine> lines;
    QString description() const;
    bool operator==(const BoardLoopPath& other) const { return cut==other.cut && lines==other.lines; }
};
struct BoardLoopChoice : BoardLoopPath {
    quint64 revision=0;
    QString boardDigest, networkDigest;
    QList<BoardLoopPath> alternatives;
    QSet<qsizetype> keepLines;
    std::optional<qsizetype> alternativeCut;
    bool protects(const BoardLoopPath& path) const;
    QString protectionText() const;
    const BoardLoopPath* selectedPath() const;
    bool operator==(const BoardLoopChoice& other) const;
};
struct BoardViaEnd {
    qsizetype index=-1, line=0;
    QPoint center;
    int diameter=0, drill=0;
    bool operator==(const BoardViaEnd& other) const;
    QString description() const;
};
struct BoardViaBridge {
    QList<qsizetype> rows, lines;
    int targetLayer;
    BoardViaEnd end;
    bool operator==(const BoardViaBridge& other) const;
};
struct BoardViaChoice {
    BoardViaEnd start;
    int layer=0, width=0;
    quint64 revision=0;
    QString boardDigest, networkDigest;
    std::optional<BoardViaBridge> bridge;
    QString description() const;
};
class BoardAutomation final {
public:
    BoardAutomation() = default;
    BoardAutomation(const BoardEditSession& session,std::shared_ptr<const Netlist> network);
    PadPairController manualPair() const;
    BoardAutomation manualRoute(const ManualRouteCandidate& candidate,const DrcRules& rules={}) const;
    BoardAutomation route(const QList<int>& layers,int grid,int width,qsizetype net=-1,
                          const QList<qsizetype>& connection={},const BoardRoutingRules& rules={}) const;
    BoardAutomation reroute(const QList<int>& layers,int grid,int width,qsizetype net,const BoardRoutingRules& rules={}) const;
    BoardAutomation cleanup(qsizetype net,FinishPass pass,const SpacingRules& spacing={},
                            std::optional<RouteStubEnd> stubTip={},std::optional<BoardViaChoice> via={}) const;
    BoardAutomation reviewLoop(qsizetype net,const SpacingRules& spacing={},std::optional<BoardLoopChoice> choice={}) const;
    const QList<BoardLoopChoice>& loopChoices() const { return m_loopChoices; }
    const QList<BoardLoopLine>& loopLines() const { return m_loopLines; }
    const std::optional<BoardLoopChoice>& reviewedLoop() const { return m_reviewedLoop; }
    const QList<BoardViaChoice>& viaChoices() const { return m_vias; }
    const QList<RouteStub>& stubChoices() const { return m_stubs; }
    const QList<RouteStub>& protectedStubs() const { return m_protectedStubs; }
    BoardAutomation movePart(qsizetype index,QPoint target,int turns) const;
    BoardAutomation place(const QSet<QString>& locked,int grid,int gap) const;
    const QString& report() const { return m_report; }
    const std::shared_ptr<const BoardDocument>& preview() const { return m_preview; }
    bool apply(BoardEditSession& session,const std::shared_ptr<const Netlist>& network,QString* error=nullptr) const;
private:
    QString verifySelectedMerge(const BoardDocument& candidate,qsizetype net,const QList<qsizetype>& connection) const;
    std::optional<ManualRouteCandidate> m_manual;
    DrcRules m_manualRules;
    BoardAutomation newPlan() const;
    QList<RouteStub> m_stubs,m_protectedStubs;
    QList<BoardViaChoice> m_vias;
    QList<BoardLoopLine> m_loopLines;
    QList<BoardLoopChoice> m_loopChoices;
    std::optional<BoardLoopChoice> m_reviewedLoop;
    BoardAutomation cleanupPlan(qsizetype net,FinishPass pass,const SpacingRules& spacing,
                                std::optional<RouteStubEnd> stubTip,const std::optional<BoardViaChoice>& via,
                                bool singleLoop,const std::optional<BoardLoopChoice>& loop) const;
    BoardAutomation verifyPlacement(const BoardDocument& candidate,const QList<int>& rotation,int* separated=nullptr) const;
    QString project(struct BoardBorder& frame,class StudioSession& studio) const;
    std::shared_ptr<const BoardDocument> m_opening,m_base,m_preview;
    std::shared_ptr<const Netlist> m_network;
    QString m_digest,m_report;
};
}

#pragma once
#include "application/PadPairController.h"
#include "application/BoardBorder.h"
#include "application/RouteRuleCheck.h"

namespace pt {
// 只读几何候选，不含编辑或写出接口；0.180仅由BoardAutomation重新验证后显式消费。
struct ManualRouteCandidate {
    std::shared_ptr<const BoardDocument> board;
    std::shared_ptr<const Netlist> network;
    qsizetype first=-1,second=-1,net=-1;
    int layer=0;
    QList<QPointF> vertices;
    bool completed=false;
    int width=12;
    std::optional<ManualTrackEnd> firstEndpoint,secondEndpoint;
    QPointF startPoint() const { return firstEndpoint ? firstEndpoint->point : board->pads[first].center; }
    QPointF endPoint() const { return secondEndpoint ? secondEndpoint->point : board->pads[second].center; }
};
class RoutePreviewController final {
public:
    static RoutePreviewController prepare(const PadPairController& pair,const DrcRules& rules={});
    const QString& error() const { return m_error; }
    const ManualRouteCandidate& candidate() const { return m_candidate; }
    bool active() const { return m_error.isEmpty() && !m_candidate.vertices.isEmpty(); }
    QPointF target() const;
    // 目标优先于网格；主轴按25 mil取整，其余坐标维持水平／垂直／45°。
    QPointF snapped(QPointF raw,double targetRadius) const;
    QString validate(QPointF point) const;
    QString append(QPointF point);
    bool back();
    double length() const;
    RouteRuleReport feedback(std::optional<QPointF> temporary={},const CopperAnalysisLimits& limits={}) const;
    const DrcRules& rules() const { return m_check.rules(); }
private:
    ManualRouteCandidate m_candidate;
    BoardBorder m_border;
    QString m_error;
    RouteRuleCheck m_check;
    RouteRuleReport m_confirmed;
};
}

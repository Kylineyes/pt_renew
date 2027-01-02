#pragma once
#include "application/BoardBorder.h"
#include "application/PadPairController.h"
#include "geometry/StudioDrc.h"

namespace pt {
struct ManualRouteCandidate;
struct RouteRuleFinding {
    bool unknown=false;
    PrimitiveId primitive;
    int layer=0;
    qsizetype segment=0;
    QRectF bounds;
    QString reason;
};
// 规则结论与几何完成、写入授权互不替代；本版没有写入接口。
struct RouteRuleReport {
    qsizetype violations=0,unknown=0,compared=0;
    QList<RouteRuleFinding> findings;
    bool passed() const { return !violations && !unknown; }
    QString text() const;
    void add(bool unresolved,PrimitiveId id,int layer,qsizetype segment,QRectF bounds,const QString& reason);
    void merge(const RouteRuleReport& other);
};
// 一次准备严格归属和空间粗筛数据；鼠标移动只检查新增临时段，不重跑整板铜连通。
class RouteRuleCheck final {
public:
    static RouteRuleCheck prepare(const ManualRouteCandidate& candidate,const CopperOwnership& ownership,const DrcRules& rules);
    RouteRuleReport evaluate(const ManualRouteCandidate& candidate,const CopperAnalysisLimits& limits={}) const;
    const DrcRules& rules() const { return m_rules; }
private:
    friend class RoutePreviewController;
    RouteRuleReport evaluateFrom(const ManualRouteCandidate& candidate,qsizetype firstSegment,const CopperAnalysisLimits& limits) const;
    std::shared_ptr<const BoardDocument> m_board;
    std::shared_ptr<const Netlist> m_network;
    CopperOwnership m_ownership;
    DrcRules m_rules;
    BoardBorder m_border;
    QList<CopperShape> m_shapes;
    QList<std::pair<PrimitiveId,QRectF>> m_keepouts;
    qsizetype m_first=-1,m_second=-1,m_net=-1;
    int m_layer=0;
    QString m_unknown;
    std::optional<ManualTrackEnd> m_firstEndpoint,m_secondEndpoint;
};
}

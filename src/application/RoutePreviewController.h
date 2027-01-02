#pragma once
#include "application/PadPairController.h"
#include "application/BoardBorder.h"

namespace pt {
// 仅几何候选，不含编辑或写出接口。完成只表示中心线精确抵达目标，未做完整电气检查。
struct ManualRouteCandidate {
    std::shared_ptr<const BoardDocument> board;
    std::shared_ptr<const Netlist> network;
    qsizetype first=-1,second=-1,net=-1;
    int layer=0;
    QList<QPointF> vertices;
    bool completed=false;
};
class RoutePreviewController final {
public:
    static RoutePreviewController prepare(const PadPairController& pair);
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
private:
    ManualRouteCandidate m_candidate;
    BoardBorder m_border;
    QString m_error;
};
}

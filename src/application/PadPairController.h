#pragma once
#include "geometry/CopperConnectivity.h"
#include <memory>

namespace pt {
// 保存整条线几何而非旧索引；每次重读必须重新唯一定位，并重新证明自由接头。
struct ManualTrackEnd {
    QPointF start,end,point;
    int width=0,layer=0;
    qsizetype resolve(const BoardDocument& board) const;
    bool operator==(const ManualTrackEnd& other) const {
        return start==other.start && end==other.end && point==other.point && width==other.width && layer==other.layer;
    }
    bool operator!=(const ManualTrackEnd& other) const { return !(*this==other); }
};
// 只读两盘控制器：仅持有不可变快照与选点状态；不持有编辑会话，也没有写入接口。
// 后续折线预览应消费已核验端点，而不能把显示飞线当成可提交几何。
class PadPairController final {
public:
    static PadPairController prepare(std::shared_ptr<const BoardDocument> board,
                                     std::shared_ptr<const Netlist> network);
    const QString& error() const { return m_error; }
    QString pick(QPointF point,const QSet<int>& visible,bool confirm);
    QString select(qsizetype pad,const QSet<int>& visible,bool confirm=true);
    QString selectEndpoint(const ManualTrackEnd& endpoint,const QSet<int>& visible,bool confirm=true);
    QPointF firstPoint() const;
    QPointF secondPoint() const;
    const std::optional<ManualTrackEnd>& firstEndpoint() const { return m_firstEndpoint; }
    const std::optional<ManualTrackEnd>& secondEndpoint() const { return m_secondEndpoint; }
    QList<qsizetype> targets(const QSet<int>& visible) const;
    QString description() const;
    qsizetype first() const { return m_first; }
    qsizetype second() const { return m_second; }
    qsizetype net() const { return m_net; }
    int accessLayer() const { return m_accessLayer; }
    qsizetype remaining() const;
private:
    friend class RoutePreviewController;
    QList<int> layers(qsizetype pad,const QSet<int>& visible) const;
    QString validate(qsizetype pad,const QSet<int>& visible) const;
    QString label(qsizetype pad) const;
    std::shared_ptr<const BoardDocument> m_board;
    std::shared_ptr<const Netlist> m_network;
    QMap<qsizetype,QSet<qsizetype>> m_visibleOverlaps;
    CopperOwnership m_ownership;
    QString m_error;
    qsizetype m_first=-1,m_second=-1,m_net=-1;
    int m_accessLayer=0;
    std::optional<ManualTrackEnd> m_firstEndpoint,m_secondEndpoint;
};
}

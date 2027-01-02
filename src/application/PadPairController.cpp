#include "application/PadPairController.h"
#include "application/BoardBorder.h"
#include "application/ComponentMovePreflight.h"
#include "geometry/BoardGeometry.h"
#include "geometry/StudioClearance.h"
#include "io/LegacyPcbReader.h"
#include <algorithm>

namespace pt {
qsizetype ManualTrackEnd::resolve(const BoardDocument& board) const {
    if (point!=start && point!=end) return -1;
    qsizetype found=-1;
    for (qsizetype i=0;i<board.tracks.size();++i) {
        const auto& t=board.tracks[i];
        if (t.start!=start || t.end!=end || t.width!=width || t.layer!=layer || t.extra || t.source.component>=0) continue;
        if (found>=0) return -1;
        found=i;
    }
    return found;
}
QPointF PadPairController::firstPoint() const {
    return m_firstEndpoint ? m_firstEndpoint->point : m_board && m_first>=0 ? m_board->pads[m_first].center : QPointF();
}
QPointF PadPairController::secondPoint() const {
    return m_secondEndpoint ? m_secondEndpoint->point : m_board && m_second>=0 ? m_board->pads[m_second].center : QPointF();
}
QString PadPairController::selectEndpoint(const ManualTrackEnd& endpoint,const QSet<int>& visible,bool confirm) {
    if (!m_error.isEmpty()) return m_error;
    if (!m_board || m_second>=0 || m_firstEndpoint || m_secondEndpoint)
        return QStringLiteral("仅允许一个自由信号线端与一个元件引脚连接，请重新选择。");
    const auto index=endpoint.resolve(*m_board);
    if (index<0 || (endpoint.layer!=1 && endpoint.layer!=6) || !visible.contains(endpoint.layer)
        || endpoint.start==endpoint.end) return QStringLiteral("线端身份不唯一、层不可见或不是顶底自由信号线。");
    const PrimitiveId id{PrimitiveKind::Track,index};
    const auto net=m_ownership.owner(id),group=m_ownership.trackGroups.value(index,-1);
    if (net<0 || group<0 || m_ownership.uncertainGroups.contains(group)) return QStringLiteral("线端没有可证网络及铜组归属。");
    BoardBorder border;
    if (!border.collect(*m_board) || border.shape.edgeClearance(endpoint.point-border.origin,endpoint.point-border.origin)<=endpoint.width/2.0)
        return QStringLiteral("线端越界或触及板框。");
    // 接头圆帽内不能接触任何其它铜；分支、重叠、交叉及贴盘接头均不是自由端。
    const CopperShape joint{CopperKind::Track,{},endpoint.layer,{endpoint.point},endpoint.width/2.0,false};
    for (const auto& shape:copperShapes(*m_board)) {
        if (shape.id==id || (shape.layer!=endpoint.layer && shape.layer!=13)) continue;
        if (copperGap(joint,shape)<=1e-7) return QStringLiteral("接头有分支、重叠、交叉或其它铜接触，不能唯一继续。");
    }
    qsizetype pad=-1;
    for (auto i=m_ownership.padGroups.cbegin();i!=m_ownership.padGroups.cend();++i)
        if (i.value()==group && m_ownership.owner({PrimitiveKind::Pad,i.key()})==net) { pad=i.key();break; }
    if (pad<0) return QStringLiteral("线端铜组没有稳定引脚身份。");
    if (m_first>=0) {
        if (net!=m_net) return QStringLiteral("目标线端属于异网，拒绝连接。");
        if (group==m_ownership.padGroups.value(m_first,-1)) return QStringLiteral("目标线端已在起点同一铜组。");
        if (!layers(m_first,visible).contains(endpoint.layer)) return QStringLiteral("引脚与线端没有共同可见层，不支持换层。");
    }
    if (!confirm) return {};
    if (m_first<0) { m_first=pad;m_net=net;m_firstEndpoint=endpoint; }
    else { m_second=pad;m_secondEndpoint=endpoint;m_accessLayer=endpoint.layer; }
    return {};
}
PadPairController PadPairController::prepare(std::shared_ptr<const BoardDocument> board,
                                            std::shared_ptr<const Netlist> network) {
    PadPairController result;
    result.m_board=std::move(board); result.m_network=std::move(network);
    const auto fail=[&](const QString& reason) { result.m_error=reason; return result; };
    if (!result.m_board || !result.m_network) return fail(QStringLiteral("需要旧板和唯一外部 NET 来源。"));
    const auto& b=*result.m_board; const auto& n=*result.m_network;
    if (b.sourceBytes.size()>2*1024*1024 || b.embeddedNetlist || b.recordCounts.value("NETDEF")
        || !LegacyPcbReader::parseWithLayout(b.sourceBytes).succeeded()
        || n.sourceBytes.size()>1024*1024 || !ComponentMovePreflight::frozenNetwork(n,b))
        return fail(QStringLiteral("仅支持无 NETDEF 的 PCB FILE 4（最多 2 MiB）及匹配冻结外部 NET（最多 1 MiB）。"));
    BoardBorder border;
    if (b.components.size()<2 || b.components.size()>64 || b.primitiveCount()>2048 || !border.collect(b))
        return fail(QStringLiteral("需要完整单环直线板框、2–64 个元件、不超过 2048 个图元。"));
    const auto mapping=mapNetlist(n,&b);
    if (!mapping.diagnostics.isEmpty() || mapping.missing || mapping.ambiguous || mapping.duplicates || mapping.conflicting
        || mapping.resolved!=b.pads.size() || mapping.resolved>512 || n.nets.isEmpty())
        return fail(QStringLiteral("外部 NET 必须唯一覆盖全部引脚，最多 512 个节点；缺失、歧义、重复或冲突均拒绝。"));
    for (const auto& p:b.pads) if (p.source.component<0 || p.source.component>=b.components.size() || p.planeFlags
        || (p.layer!=1 && p.layer!=6 && p.layer!=13))
        return fail(QStringLiteral("仅支持无平面标志的顶底层或镀通元件引脚，不支持自由焊盘及内层接入。"));
    for (const auto& t:b.tracks) if (t.source.component>=0 || t.extra.value_or(0)!=0
        || (t.layer!=11 && t.layer!=7 && t.layer!=8 && t.layer!=1 && t.layer!=6) || (t.layer!=11 && t.extra))
        return fail(QStringLiteral("仅支持普通单环板框、六字段顶底层信号线和自由丝印线。"));
    for (const auto& v:b.vias) if (v.source.component>=0 || v.drill<12 || v.diameter>400 || v.diameter-v.drill<10)
        return fail(QStringLiteral("自由过孔须满足外径不超过 400、孔径至少 12、单侧孔环至少 5 mil。"));
    for (const auto& a:b.arcs) if (a.source.component>=0 || (a.layer!=7 && a.layer!=8))
        return fail(QStringLiteral("仅支持自由丝印圆弧。"));
    for (const auto& f:b.fills) if (f.source.component>=0 || (f.layer!=7 && f.layer!=8 && f.layer!=12)
        || (f.layer==12 && (!f.rectangle.isValid() || border.shape.edgeClearance(f.rectangle.translated(-border.origin))<=0)))
        return fail(QStringLiteral("仅支持自由丝印填充和板框内矩形禁布区。"));
    for (const auto& t:b.texts) if (t.source.component>=0 || (t.layer!=7 && t.layer!=8))
        return fail(QStringLiteral("仅支持自由丝印文字，不支持可见元件标签。"));
    result.m_ownership=copperOwnership(b,n);
    if (!result.m_ownership.error.isEmpty()) return fail(QStringLiteral("严格铜归属未通过：")+result.m_ownership.error);
    for (qsizetype i=0;i<b.pads.size();++i)
        if (!result.m_ownership.padGroups.contains(i) || result.m_ownership.owner({PrimitiveKind::Pad,i})<0)
            return fail(QStringLiteral("有引脚缺少可证的铜组或网络归属。"));
    QList<QPainterPath> outlines;
    for (const auto& p:b.pads) outlines.append(padOutline(p));
    for (qsizetype i=0;i<b.pads.size();++i) for (qsizetype j=i+1;j<b.pads.size();++j)
        if (outlines[i].boundingRect().intersects(outlines[j].boundingRect()) && outlines[i].intersects(outlines[j])) {
            result.m_visibleOverlaps[i].insert(j);result.m_visibleOverlaps[j].insert(i);
        }
    return result;
}
QList<int> PadPairController::layers(qsizetype pad,const QSet<int>& visible) const {
    QList<int> result;
    if (!m_board || pad<0 || pad>=m_board->pads.size()) return result;
    const auto layer=m_board->pads[pad].layer;
    if (!visible.contains(layer)) return result;
    for (int l:{1,6}) if (visible.contains(l) && (layer==13 || layer==l)) result.append(l);
    return result;
}
QString PadPairController::validate(qsizetype pad,const QSet<int>& visible) const {
    if (!m_error.isEmpty()) return m_error;
    if (!m_board || pad<0 || pad>=m_board->pads.size()) return QStringLiteral("请选择元件引脚铜面或可证唯一自由信号线端；空白、线中、孔内及过孔不能接入。");
    const auto access=layers(pad,visible);
    if (access.isEmpty()) return QStringLiteral("引脚层或顶底接入层不可见。");
    for (const auto other:m_visibleOverlaps.value(pad)) if (visible.contains(m_board->pads[other].layer))
        return QStringLiteral("多个可见引脚重叠，接入点有歧义；本版不按层序猜测。");
    if (m_second>=0) return QStringLiteral("两盘已选定；请重新进入以选择新连接。");
    if (m_first<0) return {};
    if (m_ownership.owner({PrimitiveKind::Pad,pad})!=m_net) return QStringLiteral("目标属于异网，拒绝连接。");
    if (m_ownership.padGroups.value(pad,-1)==m_ownership.padGroups.value(m_first,-1))
        return QStringLiteral("目标已在起点同一铜组，无需待布连接。");
    const auto start=m_firstEndpoint ? (visible.contains(m_firstEndpoint->layer) ? QList<int>{m_firstEndpoint->layer} : QList<int>{}) : layers(m_first,visible);
    if (std::none_of(access.cbegin(),access.cend(),[&](int l){ return start.contains(l); }))
        return QStringLiteral("两端没有共同可见接入层；本版不预览换层或过孔。");
    return {};
}
QString PadPairController::select(qsizetype pad,const QSet<int>& visible,bool confirm) {
    const auto reason=validate(pad,visible);
    if (!reason.isEmpty() || !confirm) return reason;
    if (m_first<0) { m_first=pad; m_net=m_ownership.owner({PrimitiveKind::Pad,pad}); }
    else {
        m_second=pad;
        const auto start=m_firstEndpoint ? QList<int>{m_firstEndpoint->layer} : layers(m_first,visible);
        for (int l:layers(pad,visible)) if (start.contains(l)) { m_accessLayer=l; break; }
    }
    return {};
}
QString PadPairController::pick(QPointF point,const QSet<int>& visible,bool confirm) {
    if (!m_error.isEmpty()) return m_error;
    qsizetype found=-1;
    if (m_board) for (qsizetype i=0;i<m_board->pads.size();++i) {
        const auto& p=m_board->pads[i];
        if (!visible.contains(p.layer) || !padOutline(p).contains(point)) continue;
        // 钻孔不作为接入铜面；同屏多盘不按绘制顺序猜测。
        if (p.drill>0 && QLineF(point,p.center).length()<=p.drill/2.0) continue;
        if (found>=0) return QStringLiteral("多个可见引脚重叠，接入点有歧义；请改选明确铜面。");
        found=i;
    }
    if (found>=0) return select(found,visible,confirm);
    std::optional<ManualTrackEnd> endpoint;
    if (m_board) for (const auto& t:m_board->tracks) {
        if ((t.layer!=1 && t.layer!=6) || !visible.contains(t.layer)) continue;
        for (const auto p:{t.start,t.end}) if (QLineF(point,p).length()<=qMax(8.0,t.width/2.0)) {
            if (endpoint || found>=0) return QStringLiteral("端点与其它线端或引脚重叠，拒绝猜测。");
            endpoint=ManualTrackEnd{t.start,t.end,p,t.width,t.layer};
        }
    }
    if (endpoint) return selectEndpoint(*endpoint,visible,confirm);
    // 悬停空白只延伸动态飞线；只有点击空白才拒绝，不把自由鼠标跟随误报成失败。
    if (!confirm && found<0 && m_first>=0) return {};
    return select(found,visible,confirm);
}
QList<qsizetype> PadPairController::targets(const QSet<int>& visible) const {
    QList<qsizetype> result;
    if (!m_board || m_first<0 || m_second>=0 || !m_error.isEmpty()) return result;
    for (qsizetype i=0;i<m_board->pads.size();++i) if (validate(i,visible).isEmpty()) result.append(i);
    return result;
}
qsizetype PadPairController::remaining() const {
    if (m_net<0) return 0;
    QSet<qsizetype> groups;
    for (auto i=m_ownership.padGroups.cbegin();i!=m_ownership.padGroups.cend();++i)
        if (m_ownership.owner({PrimitiveKind::Pad,i.key()})==m_net) groups.insert(i.value());
    return qMax<qsizetype>(0,groups.size()-1);
}
QString PadPairController::label(qsizetype pad) const {
    if (pad<0) return QStringLiteral("未选");
    const auto& p=m_board->pads[pad];
    const auto endpoint=pad==m_first ? m_firstEndpoint : m_secondEndpoint;
    if (endpoint) return QStringLiteral("自由线端 (%1, %2) mil · 层 %3 · 铜组 %4 · 稳定引脚 %5-%6")
        .arg(endpoint->point.x()).arg(endpoint->point.y()).arg(endpoint->layer).arg(m_ownership.padGroups.value(pad)+1)
        .arg(m_board->components[p.source.component].designator,p.name);
    return QStringLiteral("%1-%2 · (%3, %4) mil · 层 %5 · 铜组 %6")
        .arg(m_board->components[p.source.component].designator,p.name).arg(p.center.x()).arg(p.center.y())
        .arg(p.layer).arg(m_ownership.padGroups.value(pad)+1);
}
QString PadPairController::description() const {
    if (!m_error.isEmpty()) return m_error;
    return QStringLiteral("同网两盘 · 只读动态飞线\n起点：%1\n终点：%2\n网络：%3 · 剩余待布 %4 条%5\n%6\n不修改文件、板图或历史；飞线不是物理走线，也不是 DRC 通过。Esc、失焦或上下文变化作废。")
        .arg(label(m_first),label(m_second),m_net>=0 ? m_network->nets[m_net].name : QStringLiteral("待选"))
        .arg(remaining()).arg(m_accessLayer ? QStringLiteral(" · 接入层 %1").arg(m_accessLayer) : QString())
        .arg(m_second>=0 ? QStringLiteral("端点已选定，剩余待布不会因只读飞线减少。")
            : m_first>=0 ? QStringLiteral("青色轮廓为同网不同铜组可选目标；移动鼠标查看飞线，再点目标铜面。")
                         : QStringLiteral("请点起始元件引脚铜面或唯一自由信号线端；同层连接，不支持换层。"));
}
}

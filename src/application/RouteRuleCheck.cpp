#include "application/RouteRuleCheck.h"
#include "application/RoutePreviewController.h"
#include <QElapsedTimer>
#include <QLineF>
#include <algorithm>
#include <cmath>

namespace pt {
namespace {
constexpr double epsilon=1e-7;
QString objectName(PrimitiveId id) {
    if (id.index<0) return QStringLiteral("候选／规则");
    return QStringList{QStringLiteral("走线"),QStringLiteral("焊盘"),QStringLiteral("过孔"),QStringLiteral("圆弧"),QStringLiteral("填充"),QStringLiteral("文字")}
        .at(int(id.kind))+QStringLiteral(" #%1").arg(id.index+1);
}
// copperGap 的公开接口截断负净距；移除半径后再相减，区分胶囊的相切和正面积接触。
double signedGap(CopperShape a,CopperShape b) {
    const double radii=a.radius+b.radius;a.radius=0;b.radius=0;
    return copperGap(a,b)-radii;
}
}
void RouteRuleReport::add(bool unresolved,PrimitiveId id,int layer,qsizetype segment,QRectF bounds,const QString& reason) {
    if (unresolved) ++unknown;else ++violations;
    if (findings.size()<80) findings.append({unresolved,id,layer,segment,bounds,reason});
}
void RouteRuleReport::merge(const RouteRuleReport& other) {
    violations+=other.violations;unknown+=other.unknown;compared+=other.compared;
    for (const auto& item:other.findings) if (findings.size()<80) findings.append(item);
}
QString RouteRuleReport::text() const {
    QStringList rows{passed() ? QStringLiteral("已检查范围内合规（非完整DRC；未确认禁止提交）")
        : QStringLiteral("违规 %1 · 未知 %2；禁止提交").arg(violations).arg(unknown)};
    for (const auto& f:findings) rows.append(QStringLiteral("[%1] 段 %2 · %3 · 层 %4：%5")
        .arg(f.unknown ? QStringLiteral("未知") : QStringLiteral("违规")).arg(f.segment).arg(objectName(f.primitive)).arg(f.layer).arg(f.reason));
    if (findings.size()<violations+unknown) rows.append(QStringLiteral("明细仅显示前80项，计数未截断。"));
    return rows.join('\n');
}
RouteRuleCheck RouteRuleCheck::prepare(const ManualRouteCandidate& c,const CopperOwnership& ownership,const DrcRules& rules) {
    RouteRuleCheck result;
    result.m_board=c.board;result.m_network=c.network;result.m_first=c.first;result.m_second=c.second;
    result.m_net=c.net;result.m_layer=c.layer;result.m_rules=rules;result.m_ownership=ownership;
    result.m_firstEndpoint=c.firstEndpoint;result.m_secondEndpoint=c.secondEndpoint;
    const auto fail=[&](const QString& reason) { result.m_unknown=reason;return result; };
    if (!c.board || !c.network || c.first<0 || c.second<0 || c.first==c.second || c.first>=c.board->pads.size()
        || c.second>=c.board->pads.size() || c.net<0 || c.net>=c.network->nets.size() || (c.layer!=1 && c.layer!=6))
        return fail(QStringLiteral("端点、网络或顶底接入层未覆盖。"));
    const auto valid=[](int x) { return x>=1 && x<=1000; };
    if (!valid(rules.width) || !valid(rules.edge) || !rules.planeProfile.isEmpty()
        || !std::all_of(rules.clearance.gaps.begin(),rules.clearance.gaps.end(),valid))
        return fail(QStringLiteral("规则无效或存在本版未覆盖的内平面。"));
    if (!ownership.error.isEmpty() || !ownership.inspectionComplete)
        return fail(QStringLiteral("严格分组未知或覆盖／预算不完整：")+ownership.error);
    if (c.firstEndpoint || c.secondEndpoint) {
        auto pair=PadPairController::prepare(c.board,c.network);
        auto why=c.firstEndpoint ? pair.selectEndpoint(*c.firstEndpoint,{c.layer,13}) : pair.select(c.first,{c.layer,13});
        if (why.isEmpty()) why=c.secondEndpoint ? pair.selectEndpoint(*c.secondEndpoint,{c.layer,13}) : pair.select(c.second,{c.layer,13});
        if (!why.isEmpty() || pair.first()!=c.first || pair.second()!=c.second || pair.net()!=c.net || pair.accessLayer()!=c.layer)
            return fail(QStringLiteral("自由线端接头重新证明失败：")+why);
    }
    for (auto pad:{c.first,c.second}) {
        const bool lineEnd=(pad==c.first && c.firstEndpoint) || (pad==c.second && c.secondEndpoint);
        const auto& p=c.board->pads[pad];const PrimitiveId id{PrimitiveKind::Pad,pad};
        if ((!lineEnd && p.layer!=c.layer && p.layer!=13) || ownership.owner(id)!=c.net || !ownership.padGroups.contains(pad)
            || ownership.uncertainGroups.contains(ownership.padGroups.value(pad)))
            return fail(QStringLiteral("没有同层有证端点铜面接入，不能推断通过。"));
    }
    if (ownership.padGroups.value(c.first)==ownership.padGroups.value(c.second))
        return fail(QStringLiteral("两端不是严格分离铜组。"));
    if (!result.m_border.collect(*c.board)) return fail(QStringLiteral("板框未覆盖，不能判定板边。"));
    result.m_shapes=copperShapes(*c.board);
    std::stable_sort(result.m_shapes.begin(),result.m_shapes.end(),[](const auto& a,const auto& b) { return a.bounds().left()<b.bounds().left(); });
    for (qsizetype i=0;i<c.board->fills.size();++i) {
        const auto& f=c.board->fills[i];
        if (f.layer==12) result.m_keepouts.append({{PrimitiveKind::Fill,i},f.rectangle});
    }
    // 不接受空间粗筛之外的缺失铜模型或禁布模型；与两盘入口支持范围保持一致。
    for (const auto& t:c.board->tracks) if (t.layer==12 || (t.layer>=9 && t.layer<=10) || t.layer==13
        || ((t.layer>=1 && t.layer<=6) && t.extra.has_value())) return fail(QStringLiteral("走线附加字段／平面或非矩形禁布未覆盖。"));
    for (const auto& a:c.board->arcs) if (a.layer==12 || (a.layer>=1 && a.layer<=6) || a.layer==13)
        return fail(QStringLiteral("铜弧或禁布圆弧未精确覆盖。"));
    for (const auto& t:c.board->texts) if ((t.layer>=1 && t.layer<=6) || t.layer==12 || t.layer==13)
        return fail(QStringLiteral("铜字形或禁布文字未覆盖。"));
    return result;
}
RouteRuleReport RouteRuleCheck::evaluate(const ManualRouteCandidate& c,const CopperAnalysisLimits& limits) const {
    return evaluateFrom(c,1,limits);
}
RouteRuleReport RouteRuleCheck::evaluateFrom(const ManualRouteCandidate& c,qsizetype firstSegment,const CopperAnalysisLimits& limits) const {
    RouteRuleReport out;
    const auto unknown=[&](const QString& why) { out.add(true,{},m_layer,0,{},why);return out; };
    if (!m_unknown.isEmpty()) return unknown(m_unknown);
    if (!m_board || c.board!=m_board || c.network!=m_network || c.first!=m_first || c.second!=m_second || c.net!=m_net || c.layer!=m_layer
        || c.firstEndpoint!=m_firstEndpoint || c.secondEndpoint!=m_secondEndpoint
        || c.vertices.isEmpty() || c.vertices.first()!=c.startPoint())
        return unknown(QStringLiteral("候选身份或快照失效；必须重新进入。"));
    if (c.width!=12 || c.width<m_rules.width) return unknown(QStringLiteral("本版仅支持定宽12 mil，且不得小于最小线宽。"));
    if (m_shapes.size()>limits.maximumElements || limits.maximumMilliseconds<=0 || limits.maximumPairChecks<=0 || c.vertices.size()>256)
        return unknown(QStringLiteral("检查预算耗尽／图元或点数超限，未检查部分未知。"));
    QElapsedTimer timer;timer.start();
    const auto expired=[&] { return timer.elapsed()>=limits.maximumMilliseconds || out.compared>=limits.maximumPairChecks; };
    if (c.vertices.size()==1) return unknown(QStringLiteral("尚无完整线段；只有起点，不能判定候选路径。"));
    if (firstSegment<1 || firstSegment>=c.vertices.size()) return unknown(QStringLiteral("检查段范围无效，未覆盖路径不能判定通过。"));
    const double maxGap=*std::max_element(m_rules.clearance.gaps.begin(),m_rules.clearance.gaps.end());
    for (qsizetype i=qMax<qsizetype>(1,firstSegment);i<c.vertices.size();++i) {
        const auto a=c.vertices[i-1],b=c.vertices[i];
        if (!std::isfinite(a.x()) || !std::isfinite(a.y()) || !std::isfinite(b.x()) || !std::isfinite(b.y()) || QLineF(a,b).length()<epsilon)
            return unknown(QStringLiteral("存在无效或零长线段。"));
        const CopperShape line{CopperKind::Track,{},m_layer,{a,b},c.width/2.0,false};
        const auto bounds=line.bounds();
        const double edge=m_border.shape.edgeClearance(a-m_border.origin,b-m_border.origin)-line.radius;
        if (edge<m_rules.edge-epsilon) out.add(false,{},11,i,bounds,QStringLiteral("整段／端帽板边距 %1 < %2 mil").arg(edge,0,'f',3).arg(m_rules.edge));
        for (const auto& [id,area]:m_keepouts) {
            if (expired()) return unknown(QStringLiteral("检查预算耗尽，禁布或铜间距尚未完成。"));
            ++out.compared;
            const CopperShape box{CopperKind::Track,id,13,{area.topLeft(),area.topRight(),area.bottomRight(),area.bottomLeft()},0,false};
            const double gap=signedGap(line,box);
            if (gap<=epsilon) out.add(std::abs(gap)<=epsilon,id,12,i,area,QStringLiteral("线段／拐角端帽接触矩形禁布区；相切不判通过。"));
        }
        for (const auto& shape:m_shapes) {
            if (expired()) return unknown(QStringLiteral("检查预算耗尽，剩余铜与临时段未知。"));
            ++out.compared;
            const auto box=shape.bounds();
            if (box.left()>bounds.right()+maxGap+epsilon) break;
            if (box.right()<bounds.left()-maxGap-epsilon || box.bottom()<bounds.top()-maxGap-epsilon || box.top()>bounds.bottom()+maxGap+epsilon) continue;
            if (shape.layer!=m_layer && shape.layer!=13) continue;
            const double gap=signedGap(line,shape);
            const auto limit=m_rules.clearance.minimum(CopperKind::Track,shape.kind);
            if (gap>=limit-epsilon) continue;
            const auto owner=m_ownership.owner(shape.id);
            // 仅所选端盘在首／末段可豁免；不以同网或铜组相同豁免整段其它铜。
            const bool start=!c.firstEndpoint && shape.id==PrimitiveId{PrimitiveKind::Pad,m_first} && i==1 && a==c.startPoint();
            const bool end=!c.secondEndpoint && shape.id==PrimitiveId{PrimitiveKind::Pad,m_second} && i==c.vertices.size()-1 && b==c.endPoint();
            const auto jointOnly=[&](const std::optional<ManualTrackEnd>& endpoint,bool first) {
                if (!endpoint || shape.id!=PrimitiveId{PrimitiveKind::Track,endpoint->resolve(*m_board)}) return false;
                if (first ? (i!=1 || a!=endpoint->point) : (i!=c.vertices.size()-1 || b!=endpoint->point)) return false;
                const auto inward=(endpoint->point==endpoint->start ? endpoint->end : endpoint->start)-endpoint->point;
                const auto outward=(first ? b : a)-endpoint->point;
                // 只豁免确切线接头的外向半平面；端点相同不能掩盖沿源线折返、重叠或别的铜。
                return QPointF::dotProduct(inward,outward)<=epsilon;
            };
            if ((start || end || jointOnly(c.firstEndpoint,true) || jointOnly(c.secondEndpoint,false))
                && owner==m_net && !shape.envelope && gap<-epsilon) continue;
            const bool tangent=std::abs(gap)<=epsilon;
            const bool unresolved=shape.envelope || owner<0 || tangent;
            const auto why=shape.envelope ? QStringLiteral("近似铜轮廓未覆盖") : owner<0 ? QStringLiteral("无归属铜，不能按同网豁免")
                : tangent ? QStringLiteral("相切／数值边界接触未知") : owner==m_net ? QStringLiteral("同网第三铜组或非端点接入，不允许误接") : QStringLiteral("异网铜净距不足");
            out.add(unresolved,shape.id,shape.layer,i,box,why+QStringLiteral(" · 净距 %1 < %2 mil").arg(qMax(0.0,gap),0,'f',3).arg(limit));
        }
    }
    if (expired()) return unknown(QStringLiteral("检查预算耗尽，结论不完整。"));
    return out;
}
}

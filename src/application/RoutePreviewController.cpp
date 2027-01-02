#include "application/RoutePreviewController.h"
#include <QLineF>
#include <cmath>

namespace pt {
namespace {
constexpr double epsilon=1e-7;
double cross(QPointF a,QPointF b) { return a.x()*b.y()-a.y()*b.x(); }
bool intersects(QPointF a,QPointF b,QPointF c,QPointF d) {
    const double x=cross(b-a,c-a),y=cross(b-a,d-a),z=cross(d-c,a-c),w=cross(d-c,b-c);
    if (qMax(a.x(),b.x())+epsilon<qMin(c.x(),d.x()) || qMax(c.x(),d.x())+epsilon<qMin(a.x(),b.x())
        || qMax(a.y(),b.y())+epsilon<qMin(c.y(),d.y()) || qMax(c.y(),d.y())+epsilon<qMin(a.y(),b.y())) return false;
    return x*y<=epsilon && z*w<=epsilon;
}
}
RoutePreviewController RoutePreviewController::prepare(const PadPairController& pair,const DrcRules& rules) {
    RoutePreviewController result;
    if (!pair.m_error.isEmpty() || !pair.m_board || !pair.m_network || pair.m_first<0 || pair.m_second<0
        || (pair.m_accessLayer!=1 && pair.m_accessLayer!=6) || !result.m_border.collect(*pair.m_board)) {
        result.m_error=QStringLiteral("须先选定已核验的同网异组两盘及共同顶底接入层。");return result;
    }
    result.m_candidate={pair.m_board,pair.m_network,pair.m_first,pair.m_second,pair.m_net,pair.m_accessLayer,
        {pair.firstPoint()},false};
    result.m_candidate.firstEndpoint=pair.m_firstEndpoint;
    result.m_candidate.secondEndpoint=pair.m_secondEndpoint;
    const auto p=result.m_candidate.vertices.first(),t=result.target();
    if (result.m_border.shape.edgeClearance(p-result.m_border.origin,p-result.m_border.origin)<=0
        || result.m_border.shape.edgeClearance(t-result.m_border.origin,t-result.m_border.origin)<=0)
        result.m_error=QStringLiteral("端点中心不在有效板框内部，拒绝试走。");
    result.m_check=RouteRuleCheck::prepare(result.m_candidate,pair.m_ownership,rules);
    return result;
}
QPointF RoutePreviewController::target() const {
    return m_candidate.board && m_candidate.second>=0 ? m_candidate.endPoint() : QPointF();
}
QPointF RoutePreviewController::snapped(QPointF raw,double targetRadius) const {
    if (!active() || !std::isfinite(raw.x()) || !std::isfinite(raw.y())) return raw;
    if (m_border.shape.edgeClearance(raw-m_border.origin,raw-m_border.origin)<=0) return raw;
    if (QLineF(raw,target()).length()<=qMax(0.0,targetRadius)) return target();
    const auto a=m_candidate.vertices.last(),v=raw-a;
    const auto grid=[&](double x,double goal) {
        return std::abs(x-goal)<=qMax(0.0,targetRadius) ? goal : std::round(x/25.0)*25.0;
    };
    const double ax=std::abs(v.x()),ay=std::abs(v.y());
    if (ay<=ax*0.414213562373095) return {grid(raw.x(),target().x()),a.y()};
    if (ax<=ay*0.414213562373095) return {a.x(),grid(raw.y(),target().y())};
    if (ax>=ay) { const double dx=grid(raw.x(),target().x())-a.x();return {a.x()+dx,a.y()+std::copysign(std::abs(dx),v.y())}; }
    const double dy=grid(raw.y(),target().y())-a.y();return {a.x()+std::copysign(std::abs(dy),v.x()),a.y()+dy};
}
QString RoutePreviewController::validate(QPointF point) const {
    if (!active()) return m_error.isEmpty() ? QStringLiteral("折线候选未建立或已失效。") : m_error;
    if (m_candidate.completed) return QStringLiteral("试走已完成（未写入），退点可继续，Esc作废。");
    if (m_candidate.vertices.size()>=256) return QStringLiteral("试走最多256个点，请退点或取消。");
    if (!std::isfinite(point.x()) || !std::isfinite(point.y()) || std::abs(point.x())>1000000 || std::abs(point.y())>1000000)
        return QStringLiteral("坐标无效或越界。");
    const auto& v=m_candidate.vertices;const auto a=v.last(),delta=point-a;
    const auto dx=std::abs(delta.x()),dy=std::abs(delta.y());
    if (dx<epsilon && dy<epsilon) return QStringLiteral("拒绝零长段；未增加拐点。");
    if (dx>epsilon && dy>epsilon && std::abs(dx-dy)>epsilon) return QStringLiteral("仅允许水平、垂直或45°；目标中心不能强行取整。");
    if (m_border.shape.edgeClearance(a-m_border.origin,point-m_border.origin)<=0) return QStringLiteral("中心线越出或触及板框，拒绝试走。");
    if (v.size()>1) {
        const auto prior=a-v[v.size()-2];
        if (std::abs(cross(prior,delta))<epsilon && QPointF::dotProduct(prior,delta)<0)
            return QStringLiteral("拒绝折返重叠；请用Backspace退最后一点。");
    }
    for (qsizetype i=1;i+1<v.size();++i) if (intersects(v[i-1],v[i],a,point))
        return QStringLiteral("拒绝自交、重叠或触及先前线段。");
    // 不允许途中经过终点后继续走；完成须明确点击精确目标中心。
    if (point!=target() && intersects(a,point,target(),target())) return QStringLiteral("经过目标中心时须在中心结束。");
    return {};
}
QString RoutePreviewController::append(QPointF point) {
    const auto reason=validate(point);if (!reason.isEmpty()) return reason;
    m_candidate.vertices.append(point);m_candidate.completed=point==target();
    m_confirmed=m_check.evaluate(m_candidate);return {};
}
bool RoutePreviewController::back() {
    if (!active() || m_candidate.vertices.size()<=1) return false;
    m_candidate.vertices.removeLast();m_candidate.completed=false;
    m_confirmed=m_candidate.vertices.size()>1 ? m_check.evaluate(m_candidate) : RouteRuleReport{};return true;
}
RouteRuleReport RoutePreviewController::feedback(std::optional<QPointF> temporary,const CopperAnalysisLimits& limits) const {
    if (!temporary || m_candidate.completed || !active()) return m_check.evaluate(m_candidate,limits);
    auto report=m_confirmed;
    auto path=m_candidate;path.vertices.append(*temporary);path.completed=*temporary==target();
    report.merge(m_check.evaluateFrom(path,m_candidate.vertices.size(),limits));return report;
}
double RoutePreviewController::length() const {
    double result=0;const auto& v=m_candidate.vertices;
    for (qsizetype i=1;i<v.size();++i) result+=QLineF(v[i-1],v[i]).length();
    return result;
}
}

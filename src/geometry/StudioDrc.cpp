#include "geometry/StudioDrc.h"
#include "geometry/StudioStack.h"
#include "application/StudioBoard.h"
#include <QElapsedTimer>
#include <QSet>
#include <QLineF>
#include <utility>
#include <algorithm>
#include <cmath>

namespace pt {
void DrcReport::add(bool unknown, const QString& category, const QString& detail, PrimitiveId first, PrimitiveId second) {
    if (unknown) ++unresolved;
    else ++violations;
    if (findings.size() < 500) findings.append({unknown,category,detail,first,second});
}
QString DrcReport::status() const {
    if (violations) return unresolved ? QStringLiteral("发现违规且有未判定项") : QStringLiteral("发现违规");
    if (unresolved) return QStringLiteral("检查不完整，不能判定");
    return QStringLiteral("已检查规则内未发现违规");
}
QString DrcReport::text() const {
    QStringList rows{status(),QStringLiteral("违规 %1 项 · 未判定 %2 项 · 明细 %3 项 · 几何比较 %4 次")
        .arg(violations).arg(unresolved).arg(findings.size()).arg(compared),scope};
    for (const auto& item : findings) rows << (item.unresolved ? QStringLiteral("[待核] ") : QStringLiteral("[违规] "))
        + item.category + QStringLiteral("：") + item.detail;
    if (findings.size() < violations + unresolved) rows << QStringLiteral("明细只保留前 500 项，计数未截断。");
    return rows.join('\n') + '\n';
}
namespace {
QString measured(double value,int limit);
QHash<QString,QSet<qsizetype>> planeConnections(DrcReport& result, const BoardDocument& board,
        const Netlist& net, const DrcRules& rules, const CopperOwnership& owners) {
    if (rules.planeProfile.isEmpty()) {
        result.scope += QStringLiteral("未启用独立内平面。\n");
        return {};
    }
    const auto profile = PlaneConfig::decode(rules.planeProfile,board,net);
    const auto doc = StudioDocument::decode(board.sourceBytes);
    if (!profile || !doc || !owners.error.isEmpty()) {
        result.add(true,QStringLiteral("内平面"),QStringLiteral("定义失效、输入不匹配或铜归属不明，未用于判断连接。"));
        return {};
    }
    const auto stack = buildPlaneStack(*doc,board,net,*profile);
    if (!stack.error.isEmpty()) {
        result.add(true,QStringLiteral("内平面"),stack.error);
        return {};
    }
    QHash<QPoint,PrimitiveId> holes;
    for (qsizetype i = 0; i < board.pads.size(); ++i) if (board.pads.at(i).drill)
        holes.insert(board.pads.at(i).center.toPoint(),{PrimitiveKind::Pad,i});
    for (qsizetype i = 0; i < board.vias.size(); ++i)
        holes.insert(board.vias.at(i).center.toPoint(),{PrimitiveKind::Via,i});
    QHash<QString,QSet<qsizetype>> joined;
    for (const auto& layer : stack.layers) {
        const auto title = QStringLiteral("第 %1 层 %2").arg(layer.number).arg(layer.net);
        if (profile->inset < rules.edge) result.add(false,QStringLiteral("内平面板边距"),title+" · "+measured(profile->inset,rules.edge));
        int thermal = 0;
        for (const auto& h : layer.holes) {
            const auto id = holes.value(h.center);
            const auto kind = id.kind == PrimitiveKind::Pad ? CopperKind::Pad : CopperKind::Via;
            if (!h.direct && !h.spoke) {
                const auto gap = rules.clearance.minimum(CopperKind::Track,kind);
                if (profile->gap < gap) result.add(false,QStringLiteral("平面避空"),title+" / "+h.name+" · "+measured(profile->gap,gap),id);
                continue;
            }
            const auto root = id.kind == PrimitiveKind::Pad ? owners.padGroups.value(id.index,-1) : owners.viaGroups.value(id.index,-1);
            const auto owner = owners.owner(id);
            if (root < 0 || owner < 0 || net.nets.at(owner).name != layer.net) {
                result.add(true,QStringLiteral("内平面"),title+QStringLiteral(" 孔归属不一致，未计入平面连接。"),id);
                return {};
            }
            if (h.spoke) {
                ++thermal;
                if (h.spoke < rules.width) result.add(false,QStringLiteral("热桥宽度"),title+" / "+h.name+" · "+measured(h.spoke,rules.width),id);
            }
            joined[layer.net].insert(root);
        }
        result.scope += QStringLiteral("%1：直连 %2、热桥 %3、避空 %4，连接 %5 个信号铜组。\n")
            .arg(title).arg(layer.connections-thermal).arg(thermal).arg(layer.holes.size()-layer.connections).arg(joined.value(layer.net).size());
    }
    return joined;
}

struct Border {
    QPoint origin;
    StudioDocument shape;
    bool collect(const BoardDocument& board) {
        QHash<QPoint,QList<QPoint>> neighbors;
        QPoint start;
        int n = 0;
        for (const auto& line : board.tracks) if (line.layer == 11) {
            if (line.source.component >= 0 || ++n > 128 || line.start == line.end) return false;
            const auto a = line.start.toPoint(), b = line.end.toPoint();
            if (n == 1) start = origin = a;
            origin = {qMin(origin.x(),qMin(a.x(),b.x())),qMin(origin.y(),qMin(a.y(),b.y()))};
            neighbors[a].append(b); neighbors[b].append(a);
        }
        for (const auto& arc : board.arcs) if (arc.layer == 11) return false;
        for (const auto& fill : board.fills) if (fill.layer == 11) return false;
        if (n < 3 || neighbors.size() != n) return false;
        QPoint prior = start, here = start, high;
        QSet<QPoint> seen;
        for (int i = 0; i < n; ++i) {
            const auto linked = neighbors.value(here);
            if (linked.size() != 2 || seen.contains(here)) return false;
            seen.insert(here);
            const auto p = here-origin;
            high = {qMax(high.x(),p.x()),qMax(high.y(),p.y())};
            shape.outline.append(p);
            const auto next = linked.first() == prior ? linked.last() : linked.first();
            prior = here; here = next;
        }
        shape.width = high.x(); shape.height = high.y();
        return here == start && shape.validateOutline().isEmpty();
    }
    double clearance(const CopperShape& copper) const {
        if (copper.core.size() <= 2)
            return shape.edgeClearance(copper.core.first()-origin,copper.core.last()-origin)-copper.radius;
        double result = 1e9;
        for (qsizetype i = 0; i < copper.core.size(); ++i)
            result = qMin(result,shape.edgeClearance(copper.core.at(i)-origin,copper.core.at((i+1)%copper.core.size())-origin));
        return result-copper.radius;
    }
};
QString objectName(PrimitiveId id) {
    static const QStringList names{QStringLiteral("走线"),QStringLiteral("焊盘"),QStringLiteral("过孔"),QStringLiteral("圆弧"),QStringLiteral("填充"),QStringLiteral("文字")};
    return names.at(int(id.kind)) + QStringLiteral(" #%1").arg(id.index+1);
}
QString measured(double value,int limit) {
    return QStringLiteral("%1 < %2 mil").arg(value,0,'f',3).arg(limit);
}
}

QString componentBorderRestriction(const BoardDocument& board) {
    if (std::none_of(board.tracks.cbegin(),board.tracks.cend(),[](const Track& line) { return line.layer==11; })) return {};
    Border border;
    if (!border.collect(board)) return QStringLiteral("板框层必须为单一、简单、闭合的直线轮廓。");
    const auto offset=QPointF(border.origin);
    for (const auto& pad : board.pads) {
        const QRectF box(pad.center-offset-QPointF(pad.width/2.0,pad.height/2.0),QSizeF(pad.width,pad.height));
        if (border.shape.edgeClearance(box)<10)
            return QStringLiteral("第 %1 行焊盘越过板框或外框距板边不足 10 mil。").arg(pad.source.line);
    }
    for (const auto& line : board.tracks) {
        if (line.layer==11) continue;
        if (border.shape.edgeClearance(line.start-offset,line.end-offset)-line.width/2.0<10)
            return QStringLiteral("第 %1 行走线越过板框或距板边不足 10 mil。").arg(line.source.line);
    }
    return {};
}

DrcReport checkDesign(const BoardDocument& board, const Netlist* net, const DrcRules& rules, const CopperAnalysisLimits& limits) {
    DrcReport result;
    result.scope = QStringLiteral("工作修订 %1 · 原输入 SHA-256：%2\nNET：%3\n线宽 %4 · 孔径 %5 · 单边孔环 %6 · 板边 %7 · 孔壁 %8 mil\n")
        .arg(board.workingRevision).arg(board.sha256,net ? net->sha256 : QStringLiteral("未加载"))
        .arg(rules.width).arg(rules.drill).arg(rules.annulus).arg(rules.edge).arg(rules.wall);
    const auto labels = SpacingRules::labels();
    for (int i = 0; i < 6; ++i) result.scope += labels.at(i) + QString::number(rules.clearance.gaps[i]) + ' ';
    result.scope += QStringLiteral("mil\n按六信号层及理想镀通模型检查。加工公差和实际镀层不在本检查范围，不作制造放行。\n");
    const auto valid = [](int value) { return value >= 1 && value <= 1000; };
    if (!valid(rules.width) || !valid(rules.drill) || !valid(rules.annulus) || !valid(rules.edge) || !valid(rules.wall)
        || !std::all_of(rules.clearance.gaps.begin(),rules.clearance.gaps.end(),valid)) {
        result.add(true,QStringLiteral("规则"),QStringLiteral("下限应为 1–1000 mil。")); return result;
    }
    if (board.primitiveCount() > 20000 || limits.maximumMilliseconds <= 0 || limits.maximumPairChecks <= 0) {
        result.add(true,QStringLiteral("资源"),QStringLiteral("图元超过 20000 或没有可用的检查预算。")); return result;
    }
    QElapsedTimer timer; timer.start();
    Border border;
    const bool hasBorder = border.collect(board);
    if (!hasBorder) result.add(true,QStringLiteral("板框"),QStringLiteral("未取得单一闭合、无自交的板框层线环，板边规则未判定。"));
    const Netlist empty;
    const auto& source = net ? *net : empty;
    if (source.nets.isEmpty()) result.add(true,QStringLiteral("网表"),QStringLiteral("没有网络声明，无法判断断线或跨网连接。"));
    const auto mapping = mapNetlist(source,&board);
    CopperAnalysis analysis;
    const auto owners = copperOwnership(board,source,limits,&analysis);
    if (!owners.error.isEmpty()) result.add(true,QStringLiteral("铜归属"),owners.error);
    if (!analysis.coverageComplete || analysis.limitReached) result.add(true,QStringLiteral("铜覆盖"),
        QStringLiteral("未覆盖 %1 项，资源超限：%2。").arg(analysis.coverageIssueCount).arg(analysis.limitReached ? QStringLiteral("是") : QStringLiteral("否")));
    for (const auto& issue : analysis.coverageIssues) result.add(true,QStringLiteral("铜模型"),issue.reason,issue.primitive);
    for (const auto& detail : mapping.diagnostics) result.add(true,QStringLiteral("网络声明"),detail);
    const auto joined = planeConnections(result,board,source,rules,owners);
    QSet<qsizetype> declared;
    for (qsizetype i = 0; i < mapping.nets.size(); ++i) {
        const auto& n = mapping.nets.at(i);
        QMap<qsizetype,QStringList> groups;
        QSet<QString> tokens;
        for (const auto& node : n.nodes) {
            if (node.pads.size() != 1 || node.ambiguous || node.conflicting || tokens.contains(node.token))
                result.add(false,QStringLiteral("引脚映射"),n.name + " / " + node.token + " · " + node.status);
            tokens.insert(node.token);
        }
        const auto planeRoots = joined.value(n.name);
        for (const auto index : n.uniquePads) {
            declared.insert(index);
            if (!owners.padGroups.contains(index)) continue;
            const auto& pin = board.pads.at(index);
            const auto root = owners.padGroups.value(index);
            groups[planeRoots.contains(root) ? -1 : root].append(board.components.at(pin.source.component).designator + '-' + pin.name);
        }
        const auto& state = analysis.nets.at(i);
        if (state.state == CopperNetState::Indeterminate) result.add(true,QStringLiteral("网络连通"),n.name + " · " + state.reason);
        if (state.state == CopperNetState::Separated && (planeRoots.isEmpty() || groups.size() > 1)) {
            QStringList details;
            for (const auto& group : std::as_const(groups)) if (details.size() < 20) details << group.mid(0,20).join(',');
            const auto count = planeRoots.isEmpty() ? state.definiteGroups : groups.size();
            result.add(false,QStringLiteral("网络分离"),QStringLiteral("%1 · 明确组 %2、可能组 %3 · %4")
                .arg(n.name,QString::number(count),QString::number(planeRoots.isEmpty() ? state.possibleGroups : count),details.join(" / ")));
        }
    }
    for (const auto& contact : analysis.crossNetContacts) result.add(false,QStringLiteral("跨网铜接触"),contact.nets.join(" / ") + QStringLiteral("（模型内，非实物短路结论）"));
    for (const auto& contact : analysis.uncertainCrossNetContacts) result.add(true,QStringLiteral("可能跨网"),contact.nets.join(" / "));
    struct Hole { QPointF p; double radius; PrimitiveId id; };
    QList<Hole> holes;
    const auto hole = [&](QPointF p,int diameter,int drill,PrimitiveId id) {
        if (drill < rules.drill) result.add(false,QStringLiteral("最小孔径"),objectName(id) + " · " + measured(drill,rules.drill),id);
        const auto annulus = (diameter-drill)/2.0;
        if (annulus < rules.annulus) result.add(false,QStringLiteral("单边孔环"),objectName(id) + " · " + measured(annulus,rules.annulus),id);
        holes.append({p,drill/2.0,id});
    };
    for (qsizetype i = 0; i < board.pads.size(); ++i) {
        const auto& p = board.pads.at(i);
        const PrimitiveId id{PrimitiveKind::Pad,i};
        if (p.drill) hole(p.center,qMin(p.width,p.height),p.drill,id);
        if (p.planeFlags) result.add(true,QStringLiteral("旧平面标志"),objectName(id)+" · "+QString::number(p.planeFlags),id);
        const auto owner = owners.owner(id);
        if (owner >= 0 && !declared.contains(i)) {
            const auto label = p.source.component < 0 ? objectName(id) : board.components.at(p.source.component).designator + '-' + p.name;
            result.add(false,QStringLiteral("额外焊盘"),label + QStringLiteral(" 接入 ") + source.nets.at(owner).name,id);
        }
    }
    for (qsizetype i = 0; i < board.vias.size(); ++i) {
        const auto& v = board.vias.at(i);
        hole(v.center,v.diameter,v.drill,{PrimitiveKind::Via,i});
    }
    const auto expired = [&] {
        if (timer.elapsed() < limits.maximumMilliseconds && result.compared < limits.maximumPairChecks) return false;
        result.add(true,QStringLiteral("资源"),QStringLiteral("比较或时间预算耗尽，以下规则未完成。"));
        return true;
    };
    std::sort(holes.begin(),holes.end(),[](const auto& a,const auto& b) { return a.p.x()-a.radius < b.p.x()-b.radius; });
    for (qsizetype i = 0; i < holes.size(); ++i) {
        const auto& a = holes.at(i);
        for (qsizetype j = i+1; j < holes.size(); ++j) {
            const auto& b = holes.at(j);
            if (b.p.x()-b.radius >= a.p.x()+a.radius+rules.wall) break;
            if (expired()) return result;
            ++result.compared;
            const auto gap = QLineF(a.p,b.p).length()-a.radius-b.radius;
            if (gap < rules.wall) result.add(false,QStringLiteral("孔壁间距"),objectName(a.id)+" / "+objectName(b.id)+" · "+measured(gap,rules.wall),a.id,b.id);
        }
    }
    QList<QRectF> keepouts;
    for (const auto& f : board.fills) if (f.layer == 12) keepouts.append(f.rectangle);
    for (const auto& t : board.tracks) if (t.layer == 12) result.add(true,QStringLiteral("禁布区"),QStringLiteral("非矩形禁布线尚未建模。"));
    for (const auto& a : board.arcs) if (a.layer == 12) result.add(true,QStringLiteral("禁布区"),QStringLiteral("禁布圆弧尚未建模。"));
    struct Entry { CopperShape shape; QRectF bounds; qsizetype owner; };
    QList<Entry> entries;
    for (const auto& shape : copperShapes(board)) {
        if (expired()) return result;
        const auto id = shape.id;
        const auto owner = owners.owner(id);
        const auto bounds = shape.bounds();
        entries.append({shape,bounds,owner});
        if (owner < 0 && owners.error.isEmpty() && net) result.add(true,QStringLiteral("未归属铜"),objectName(id),id);
        if (shape.envelope) result.add(true,QStringLiteral("近似轮廓"),objectName(id),id);
        int width = 0;
        if (id.kind == PrimitiveKind::Track) width = board.tracks.at(id.index).width;
        if (id.kind == PrimitiveKind::Arc) width = board.arcs.at(id.index).width;
        if (id.kind == PrimitiveKind::Text) width = board.texts.at(id.index).stroke;
        if (width && width < rules.width) result.add(false,QStringLiteral("最小线宽"),objectName(id)+" · "+measured(width,rules.width),id);
        if (hasBorder) {
            const auto gap = border.clearance(shape);
            if (gap < rules.edge) result.add(shape.envelope,QStringLiteral("板边距"),objectName(id)+" · "+(gap < 0 ? QStringLiteral("越界") : measured(gap,rules.edge)),id);
        }
        for (const auto& area : std::as_const(keepouts)) {
            if (expired()) return result;
            ++result.compared;
            const CopperShape box{CopperKind::Track,{},13,{area.topLeft(),area.topRight(),area.bottomRight(),area.bottomLeft()},0,false};
            if (copperGap(shape,box) <= 0) result.add(shape.envelope,QStringLiteral("禁布区接触"),objectName(id),id);
        }
    }
    if (entries.isEmpty()) result.add(true,QStringLiteral("铜图元"),QStringLiteral("没有可检查的铜图元。"));
    std::sort(entries.begin(),entries.end(),[](const auto& a,const auto& b) { return a.bounds.left() < b.bounds.left(); });
    const auto maximum = *std::max_element(rules.clearance.gaps.begin(),rules.clearance.gaps.end());
    for (qsizetype i = 0; i < entries.size(); ++i) {
        const auto& a = entries.at(i);
        for (qsizetype j = i+1; j < entries.size(); ++j) {
            const auto& b = entries.at(j);
            if (b.bounds.left() >= a.bounds.right()+maximum) break;
            if (expired()) return result;
            ++result.compared;
            if (a.owner >= 0 && a.owner == b.owner) continue;
            const auto gap = copperGap(a.shape,b.shape);
            const auto limit = rules.clearance.minimum(a.shape.kind,b.shape.kind);
            if (gap >= limit) continue;
            const bool unknown = a.owner < 0 || b.owner < 0 || a.shape.envelope || b.shape.envelope;
            const auto networks = unknown ? QString() : source.nets.at(a.owner).name + " / " + source.nets.at(b.owner).name + " · ";
            result.add(unknown,unknown ? QStringLiteral("间距待核") : QStringLiteral("异网净距"),networks
                +objectName(a.shape.id)+" / "+objectName(b.shape.id)+" · "+measured(gap,limit),a.shape.id,b.shape.id);
        }
    }
    if (timer.elapsed() >= limits.maximumMilliseconds) result.add(true,QStringLiteral("资源"),QStringLiteral("检查超过时间预算。"));
    return result;
}
}

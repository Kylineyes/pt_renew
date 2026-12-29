#include "geometry/StudioRouter.h"
#include "geometry/StudioDrc.h"
#include "application/StudioPlacement.h"
#include <QSet>
#include <QLineF>
#include <vector>
#include <algorithm>
#include <map>
#include <set>
#include <tuple>
#include <utility>

namespace pt {
namespace {
bool doublesBack(const StudioItem& a,const StudioItem& b) {
    const auto joint=(a.start==b.start || a.start==b.end) ? a.start : a.end;
    const auto u=(joint==a.start ? a.end : a.start)-joint;
    const auto v=(joint==b.start ? b.end : b.start)-joint;
    return qint64(u.x())*v.y()==qint64(u.y())*v.x() && QPointF::dotProduct(u,v)>0;
}

// 端点按网络、坐标和层区分；只有通孔中心才允许把不同层的端点折叠为同一节点。
using Node = std::tuple<qsizetype,int,int,int>;
struct Topology {
    std::set<Node> pins, vias;
    std::map<Node,Node> parents;
    std::map<Node,int> degree;
    std::map<Node,unsigned> layers;
    Node root(Node p) {
        while (parents.count(p)) p = parents.at(p);
        return p;
    }
    Node endpoint(qsizetype net, QPoint point, int layer) {
        const Node through{net,point.x(),point.y(),13};
        const auto node = pins.count(through) || vias.count(through) ? through : Node{net,point.x(),point.y(),layer};
        ++degree[node];
        layers[node] |= 1u << layer;
        return node;
    }
    bool add(qsizetype net, const StudioItem& line) {
        const auto a = root(endpoint(net,line.start,line.layer));
        const auto b = root(endpoint(net,line.end,line.layer));
        if (a == b) return false;
        parents.emplace(a,b);
        return true;
    }
    bool anchored() const {
        for (const auto& [node,count] : degree) if (count < 2 && !pins.count(node)) return false;
        for (const auto& via : vias) {
            if (!layers.count(via)) return false;
            const auto mask = layers.at(via);
            if (!(mask & (mask-1))) return false;
        }
        return true;
    }
};
}

enum class ViaMode { Inline, Pairs, FirstPair };
static RoutePrunePlan pruneVias(StudioSession& session, const Netlist& nets, qsizetype net, const SpacingRules& rules,
                                ViaMode mode, std::optional<qsizetype> selected = {}) {
    const auto fail = [](const QString& reason) { RoutePrunePlan plan; plan.error = reason; return plan; };
    const auto board = session.snapshot();
    if (!board || net < 0 || net >= nets.nets.size()) return fail(QStringLiteral("请选择有效的网络。"));
    for (auto gap : rules.gaps) if (gap < 1 || gap > 500) return fail(QStringLiteral("铜间距设置无效。"));
    const auto ownership = copperOwnership(*board,nets);
    if (!ownership.error.isEmpty()) return fail(ownership.error);
    const auto mapping = mapNetlist(nets,board.get());
    for (qsizetype i = 0; i < board->pads.size(); ++i) {
        if (ownership.owner({PrimitiveKind::Pad,i}) == net && !mapping.nets.at(net).uniquePads.contains(i))
            return fail(QStringLiteral("存在未声明焊盘，禁止自动移孔。"));
    }
    const auto& doc = session.document();
    const auto first = doc.perimeter().size();
    const auto shapes = copperShapes(*board);
    QHash<QPoint,qsizetype> viaIndex;
    QList<qsizetype> viaRows;
    for (qsizetype i = 0; i < doc.holes.size(); ++i) {
        const auto& hole = doc.holes.at(i);
        if (!hole.via) continue;
        const auto v = viaRows.size();
        viaRows.append(doc.tracks.size()+i);
        if (ownership.owner({PrimitiveKind::Via,v}) != net) continue;
        if (viaIndex.contains(hole.center)) return fail(QStringLiteral("过孔中心重复。"));
        viaIndex.insert(hole.center,v);
    }
    QHash<QPoint,QList<qsizetype>> ends;
    for (qsizetype i = 0; i < doc.tracks.size(); ++i) {
        if (ownership.owner({PrimitiveKind::Track,first+i}) != net) continue;
        ends[doc.tracks.at(i).start].append(i);
        ends[doc.tracks.at(i).end].append(i);
    }
    const auto verify = [&](RoutePrunePlan plan) {
        QString error;
        if (!session.editBlock(plan.rows,session.revision(),BlockAction::Remove,{},1,&error)) return fail(error);
        if (!plan.replacements.isEmpty() && !session.appendRouting(session.revision(),plan.replacements,{},&error)) return fail(error);
        plan.preview = session.snapshot();
        if (!plan.preview) return fail(QStringLiteral("移孔候选重读失败。"));
        CopperAnalysis analysis;
        const auto after = copperOwnership(*plan.preview,nets,{},&analysis);
        if (!after.error.isEmpty()) return fail(after.error);
        if (analysis.nets.at(net).state != CopperNetState::Connected)
            return fail(QStringLiteral("无法确认移孔后目标网仍连通。"));
        return plan;
    };
    int budget = 250000;
    if (mode==ViaMode::Inline) {
        RoutePrunePlan plan;
        for (qsizetype i=0;i<viaRows.size();++i) {
            if (selected && i!=*selected) continue;
            if (ownership.owner({PrimitiveKind::Via,i})!=net) continue;
            const auto& via=board->vias.at(i);
            const auto p=via.center.toPoint();
            const auto rows=ends.value(p);
            if (rows.size()!=2 || rows.first()==rows.last()) continue;
            const auto& a=doc.tracks.at(rows.first());
            const auto& b=doc.tracks.at(rows.last());
            if (a.width!=b.width || a.layer!=b.layer) continue;
            const auto u=(a.start==p ? a.end : a.start)-p;
            const auto v=(b.start==p ? b.end : b.start)-p;
            if (qint64(u.x())*v.y()!=qint64(u.y())*v.x() || QPointF::dotProduct(u,v)>=0) continue;
            const CopperShape land{CopperKind::Via,{PrimitiveKind::Via,i},13,{via.center},via.diameter/2.0,false};
            bool isolated=true;
            for (const auto& other : shapes) {
                if (--budget<0) return fail(QStringLiteral("比较预算不足，未移孔。"));
                if (other.id==land.id || (other.id.kind==PrimitiveKind::Track && rows.contains(other.id.index-first))) continue;
                if (copperGap(land,other)<=0) { isolated=false; break; }
            }
            if (!isolated) continue;
            plan.inlineVias.append({i,a.layer,a.width});
            if (!selected) continue;
            plan.rows={viaRows.at(i)};
            return verify(plan);
        }
        if (selected) return fail(QStringLiteral("所选过孔不满足同层直线接点条件。"));
        if (!plan.inlineVias.isEmpty()) return plan;
        return fail(QStringLiteral("未找到只连接两段同层等宽直线的过孔。"));
    }
    RoutePrunePlan plan;
    QHash<qsizetype,int> uses;
    for (qsizetype i = 0; i < doc.tracks.size(); ++i) {
        const auto& seed=doc.tracks.at(i);
        if (ownership.owner({PrimitiveKind::Track,first+i})!=net) continue;
        QList<qsizetype> bridges{i};
        // 两端都从记录序最早的一段向外走，原记录可以反向，也可以不相邻。
        const auto extend=[&](QPoint& p,QPoint prev) {
            auto row=i;
            while (!viaIndex.contains(p)) {
                if (mode!=ViaMode::Pairs || bridges.size()>=16) return false;
                const auto adjacent=ends.value(p);
                if (adjacent.size()!=2) return false;
                row=adjacent.first()==row ? adjacent.last() : adjacent.first();
                if (row<=i || bridges.contains(row)) return false;
                const auto& line=doc.tracks.at(row);
                if (line.layer!=seed.layer || line.width!=seed.width) return false;
                const auto next=line.start==p ? line.end : line.start;
                const auto u=p-prev,v=next-p;
                if (qint64(u.x())*v.y()!=qint64(u.y())*v.x() || QPointF::dotProduct(u,v)<=0) return false;
                bridges.append(row);
                prev=p;
                p=next;
            }
            return true;
        };
        auto from=seed.start,to=seed.end;
        if (!extend(from,seed.end) || !extend(to,seed.start) || from==to) continue;
        const auto a=ends.value(from),b=ends.value(to);
        if (a.size()!=2 || b.size()!=2) continue;
        const auto left=bridges.contains(a.first()) ? a.last() : a.first();
        const auto right=bridges.contains(b.first()) ? b.last() : b.first();
        const StudioItem t{from,to,0,seed.width,seed.layer};
        const auto layer = doc.tracks.at(left).layer;
        if (left == right || layer == t.layer || doc.tracks.at(right).layer != layer
            || t.width != doc.tracks.at(left).width || t.width != doc.tracks.at(right).width
            || doublesBack(t,doc.tracks.at(left)) || doublesBack(t,doc.tracks.at(right))) continue;
        const auto v1 = viaIndex.value(t.start), v2 = viaIndex.value(t.end);
        // 连续交替换层时，同一枚孔可能落在两组往返中。间距筛选不能掩盖这种共用。
        if (mode==ViaMode::Pairs) {
            ++uses[v1]; ++uses[v2];
            if (selected && i!=*selected) continue;
        }
        const CopperShape old{CopperKind::Track,{},t.layer,{t.start,t.end},t.width/2.0,false};
        const CopperShape next{CopperKind::Track,{},layer,{t.start,t.end},t.width/2.0,false};
        const CopperShape start{CopperKind::Via,{},13,{t.start},board->vias.at(v1).diameter/2.0,false};
        const CopperShape end{CopperKind::Via,{},13,{t.end},board->vias.at(v2).diameter/2.0,false};
        if (doc.edgeClearance(t.start,t.end) < t.width/2.0+10) continue;
        bool clear = true;
        for (auto row : std::as_const(bridges)) {
            const auto& part=doc.tracks.at(row);
            for (auto point : {part.start,part.end}) {
                if (point==from || point==to) continue;
                if (QLineF(point,from).length()<=start.radius+old.radius || QLineF(point,to).length()<=end.radius+old.radius)
                    clear=false;
            }
        }
        if (!clear) continue;
        for (const auto& shape : shapes) {
            if (--budget < 0) return fail(QStringLiteral("比较预算不足，未移孔。"));
            const auto id = shape.id;
            if (id.kind == PrimitiveKind::Via && (id.index == v1 || id.index == v2)) continue;
            if (id.kind == PrimitiveKind::Track && bridges.contains(id.index-first)) continue;
            const bool l = id.kind == PrimitiveKind::Track && id.index == first+left;
            const bool r = id.kind == PrimitiveKind::Track && id.index == first+right;
            if ((!l && copperGap(start,shape) <= 0) || (!r && copperGap(end,shape) <= 0) || copperGap(old,shape) <= 0
                || (!l && !r && copperGap(next,shape) < rules.minimum(CopperKind::Track,shape.kind))) {
                clear = false;
                break;
            }
        }
        if (!clear) continue;
        std::sort(bridges.begin(),bridges.end());
        plan.viaPairs.append({bridges,v1,v2,layer});
        if (mode==ViaMode::FirstPair) break;
    }
    if (mode==ViaMode::Pairs) {
        plan.viaPairs.removeIf([&](const ViaPair& pair) {
            return uses.value(pair.startVia)>1 || uses.value(pair.endVia)>1;
        });
        if (plan.viaPairs.isEmpty()) return fail(QStringLiteral("未找到满足间距且不共用过孔的无分支往返孔对。"));
        if (!selected) return plan;
    }
    if (plan.viaPairs.isEmpty()) return fail(QStringLiteral("未找到无分支且满足间距的往返过孔对。"));
    const auto& pair=plan.viaPairs.first();
    plan.rows=pair.bridges;
    plan.rows<<viaRows.at(pair.startVia)<<viaRows.at(pair.endVia);
    for (auto row : pair.bridges) {
        const auto& t=doc.tracks.at(row);
        plan.replacements.append({t.start,t.end,0,t.width,pair.targetLayer});
    }
    return verify(plan);
}

RoutePrunePlan reviewInlineVias(StudioSession session, const Netlist& nets, qsizetype net, std::optional<qsizetype> selected) {
    return pruneVias(session,nets,net,{},ViaMode::Inline,selected);
}

RoutePrunePlan reviewViaPairs(StudioSession session, const Netlist& nets, qsizetype net, const SpacingRules& rules,
                              std::optional<qsizetype> bridge) {
    return pruneVias(session,nets,net,rules,ViaMode::Pairs,bridge);
}

RoutePrunePlan removeViaPair(StudioSession session, const Netlist& nets, qsizetype net, const SpacingRules& rules) {
    return pruneVias(session,nets,net,rules,ViaMode::FirstPair);
}

QString RouteStub::description() const {
    if (path.size()<2) return {};
    auto text=QStringLiteral("第 %1 层悬空端 (%2, %3) → (%4, %5)，%6 %7 mil，%8 段共 %9 mil")
        .arg(layer).arg(path.first().x()).arg(path.first().y()).arg(path.last().x()).arg(path.last().y())
        .arg(readOnly() ? QStringLiteral("末段线宽") : QStringLiteral("线宽")).arg(width).arg(path.size()-1).arg(length,0,'f',1);
    if (endsAtVia && !readOnly()) text+=QStringLiteral("，保留终点过孔及原接线层");
    if (readOnly()) text=QStringLiteral("仅供查看：")+text+QStringLiteral("。\n保护原因：")+protection.join(QStringLiteral("；"));
    return text;
}

namespace {
struct Edge { qsizetype row; Node a,b; double length; bool remove = false; };

// 非树边与树中唯一通路组成一个环。共享节点的环不提供逐环选择。
static QList<RouteLoop> independentLoops(const std::vector<Edge>& edges,const Topology& graph) {
    std::map<Node,std::vector<const Edge*>> tree;
    for (const auto& edge : edges) if (!edge.remove) {
        tree[edge.a].push_back(&edge);
        tree[edge.b].push_back(&edge);
    }
    struct Cycle { qsizetype cut; QList<Node> nodes; QList<qsizetype> path; };
    std::vector<Cycle> cycles;
    std::map<Node,int> uses;
    for (const auto& cut : edges) if (cut.remove) {
        std::map<Node,const Edge*> parent{{cut.a,nullptr}};
        std::vector<Node> stack{cut.a};
        while (!stack.empty() && !parent.count(cut.b)) {
            const auto u=stack.back(); stack.pop_back();
            for (const auto* edge : tree.at(u)) {
                const auto v=edge->a==u ? edge->b : edge->a;
                if (parent.emplace(v,edge).second) stack.push_back(v);
            }
        }
        Cycle cycle{cut.row,{cut.b},{}};
        ++uses[cut.b];
        for (auto u=cut.b;u!=cut.a;) {
            const auto* edge=parent.at(u);
            cycle.path.append(edge->row);
            u=edge->a==u ? edge->b : edge->a;
            cycle.nodes.append(u);
            ++uses[u];
        }
        cycles.push_back(std::move(cycle));
    }
    std::map<qsizetype,qsizetype> rank;
    qsizetype index=0;
    for (const auto& edge : edges) rank.emplace(edge.row,index++);
    QList<RouteLoop> choices;
    for (const auto& cycle : cycles) {
        if (std::any_of(cycle.nodes.cbegin(),cycle.nodes.cend(),[&](const Node& n){ return uses.at(n)>1; })) continue;
        QList<qsizetype> anchors;
        for (qsizetype i=0;i<cycle.nodes.size();++i) {
            const auto& n=cycle.nodes.at(i);
            if (graph.pins.count(n) || graph.degree.at(n)>2) anchors.append(i);
        }
        if (anchors.size()<2) continue;
        RouteLoop loop{{cycle.cut,{cycle.cut}},{}};
        for (qsizetype i=0;i<cycle.path.size();++i)
            if (i<anchors.first() || i>=anchors.last()) loop.rows.append(cycle.path.at(i));
        std::sort(loop.rows.begin(),loop.rows.end());

        // 在相邻接入点间断开任意一段，剪叶后都删掉同一条路径。每条路径只列一次。
        for (qsizetype i=1;i<anchors.size();++i) {
            const auto left=anchors.at(i-1),right=anchors.at(i);
            auto rows=cycle.path.mid(left,right-left);
            const auto cut=*std::max_element(rows.cbegin(),rows.cend(),
                [&](qsizetype a,qsizetype b){ return rank.at(a)<rank.at(b); });
            std::sort(rows.begin(),rows.end());
            loop.alternatives.append(RouteLoopPath{cut,std::move(rows)});
        }
        // 保留默认路径时，首选仍是其余边中按生成树次序最后加入的那一条。
        std::sort(loop.alternatives.begin(),loop.alternatives.end(),[&](const auto& a,const auto& b){
            return rank.at(a.cut)>rank.at(b.cut);
        });
        choices.append(std::move(loop));
    }
    std::sort(choices.begin(),choices.end(),[](const auto& a,const auto& b){ return a.cut<b.cut; });
    return choices;
}
}

RoutePrunePlan pruneSimpleRoutes(StudioSession session, const Netlist& nets, qsizetype net, RoutePruneMode mode,
                                 std::optional<RouteStubEnd> tip, std::optional<qsizetype> loopCut,
                                 const QSet<qsizetype>& keepRows, std::optional<qsizetype> alternativeCut) {
    const auto fail = [](const QString& reason) { RoutePrunePlan result; result.error = reason; return result; };
    const bool single=mode==RoutePruneMode::SingleStub;
    const bool oneLoop=mode==RoutePruneMode::SingleLoop;
    if ((!keepRows.isEmpty() || alternativeCut) && (!oneLoop || !loopCut)) return fail(QStringLiteral("请先选择一个独立回路，再指定保留线或断环方案。"));
    if (loopCut && !oneLoop) return fail(QStringLiteral("只能在逐个去环时选择断环段。"));
    if (tip && (!single || !signalLayer(tip->layer) || tip->width<=0)) return fail(QStringLiteral("请指定单支路、有效的信号层和线宽。"));
    const auto board = session.snapshot();
    if (!board || net < 0 || net >= nets.nets.size()) return fail(QStringLiteral("请选择有效的网络。"));
    const auto ownership = copperOwnership(*board,nets);
    if (!ownership.error.isEmpty()) return fail(ownership.error);
    const auto mapping = mapNetlist(nets,board.get());
    const auto& pins = mapping.nets.at(net).uniquePads;
    if (pins.size() < 2) return fail(QStringLiteral("至少需要两个确定引脚。"));
    for (auto it = ownership.owners.cbegin(); it != ownership.owners.cend(); ++it) {
        if (it.value() != net) continue;
        const auto [kind,index] = it.key();
        if (single && kind==PrimitiveKind::Via) continue;
        if (kind != PrimitiveKind::Track && !(kind == PrimitiveKind::Pad && pins.contains(index)))
            return fail(single ? QStringLiteral("逐支检查不支持铜弧、填充或未声明焊盘。")
                               : QStringLiteral("只整理不含过孔、填充、铜弧和未声明焊盘的单层网络。"));
    }
    const auto& doc = session.document();
    const auto first = doc.perimeter().size();
    std::vector<Edge> edges;
    int layer = 0, width = 0;
    Topology graph;
    for (const auto pin : pins) {
        const auto& pad = board->pads.at(pin);
        const auto p = pad.center.toPoint();
        graph.pins.emplace(net,p.x(),p.y(),pad.layer);
    }
    const auto shapes=copperShapes(*board);
    int budget=250000;
    if (single) for (const auto& shape : shapes) {
        if (shape.id.kind!=PrimitiveKind::Via || ownership.owner(shape.id)!=net) continue;
        const auto p=board->vias.at(shape.id.index).center.toPoint();
        const Node via{net,p.x(),p.y(),13};
        if (graph.pins.count(via) || !graph.vias.insert(via).second) return fail(QStringLiteral("过孔中心重合，不剪除。"));
        for (const auto& other : shapes) {
            if (other.id==shape.id || other.id.kind==PrimitiveKind::Track) continue;
            if (--budget<0) return fail(QStringLiteral("过孔接触检查超限，未剪除。"));
            if (copperGap(shape,other)<=0) return fail(QStringLiteral("过孔与其他孔盘接触，不剪除。"));
        }
    }
    for (qsizetype i = 0; i < doc.tracks.size(); ++i) {
        if (ownership.owner({PrimitiveKind::Track,first+i}) != net) continue;
        const auto& t = doc.tracks.at(i);
        if (!single && layer && (layer!=t.layer || width!=t.width))
            return fail(QStringLiteral("候选必须同层且等宽。"));
        layer = t.layer;
        width = t.width;
        edges.push_back({i,graph.endpoint(net,t.start,layer),graph.endpoint(net,t.end,layer),QLineF(t.start,t.end).length()});
    }
    if (edges.empty() || edges.size() > 512) return fail(QStringLiteral("需要 1–512 段走线。"));
    for (const auto& via : graph.vias) {
        const auto mask=graph.layers[via];
        if (!(mask & (mask-1))) return fail(QStringLiteral("目标网含未按中心端点实际换层的过孔，不能逐支剪除。"));
    }
    if ((oneLoop || mode==RoutePruneMode::Loops) && !graph.anchored()) return fail(QStringLiteral("请先检查悬空支路。"));
    // 中途搭接不属于端点图；即使去环后引脚仍通，也不能据此拆除搭接段。
    for (const auto& edge : edges) {
        const auto& t = doc.tracks.at(edge.row);
        const CopperShape line{CopperKind::Track,{PrimitiveKind::Track,first+edge.row},t.layer,{t.start,t.end},t.width/2.0,false};
        for (const auto& other : shapes) {
            if (other.id==line.id || (other.layer!=t.layer && other.layer!=13) || ownership.owner(other.id)!=net) continue;
            if (other.kind==CopperKind::Pad) {
                const auto center=board->pads.at(other.id.index).center;
                if (center==t.start || center==t.end) continue;
            } else if (other.kind==CopperKind::Via) {
                const auto center=board->vias.at(other.id.index).center;
                if ((center==t.start || center==t.end) && edge.length>other.radius) continue;
            } else if (other.id.kind==PrimitiveKind::Track) {
                const auto& line2=board->tracks.at(other.id.index);
                if (line2.start==t.start || line2.end==t.start || line2.start==t.end || line2.end==t.end) {
                    if (mode!=RoutePruneMode::Stubs && doublesBack(t,{line2.start.toPoint(),line2.end.toPoint()}))
                        return fail(QStringLiteral("端点处存在重叠线段，不自动拆除。"));
                    continue;
                }
            }
            if (line.bounds().adjusted(-1,-1,1,1).intersects(other.bounds()) && copperGap(line,other)<=0)
                return fail(QStringLiteral("存在非端点接触或引脚、过孔未对中，不能可靠整理。"));
        }
    }
    // 等长候选优先保留直接连接引脚的边，避免输入次序使直连被绕行替代。
    std::stable_sort(edges.begin(),edges.end(),[&](const Edge& a,const Edge& b) {
        if (a.length!=b.length) return a.length<b.length;
        return graph.pins.count(a.a)+graph.pins.count(a.b)>graph.pins.count(b.a)+graph.pins.count(b.b);
    });
    const auto drop = [&](Edge& edge) {
        edge.remove = true;
        --graph.degree[edge.a];
        --graph.degree[edge.b];
    };
    for (auto& edge : edges) {
        const auto a = graph.root(edge.a), b = graph.root(edge.b);
        if (a != b) graph.parents.emplace(a,b);
        else if (oneLoop) edge.remove=true;
        else if (mode == RoutePruneMode::Loops) drop(edge);
    }
    const auto root = graph.root(*graph.pins.begin());
    for (const auto& pin : graph.pins)
        if (graph.root(pin) != root) return fail(QStringLiteral("引脚未在精确端点图中连通，不清理。"));
    for (const auto& edge : edges)
        if (graph.root(edge.a) != root) return fail(QStringLiteral("存在仅通过线段中部接入的线路，不清理。"));
    const auto leaf = [&](const Node& p) { return !graph.pins.count(p) && graph.degree.at(p) == 1; };
    RoutePrunePlan result;
    if (oneLoop) {
        const auto loops=independentLoops(edges,graph);
        if (loops.empty()) return fail(QStringLiteral("未找到可单独整理的独立回路。共用节点或只有一个接入点时不拆线。"));
        if (!loopCut) {
            result.loops=loops;
            return result;
        }
        const auto choice=std::find_if(loops.cbegin(),loops.cend(),[&](const auto& item){ return item.cut==*loopCut; });
        if (choice==loops.cend()) return fail(QStringLiteral("所选回路已失效，请重新查找。"));
        qsizetype matched=0;
        const RouteLoopPath* firstAllowed=nullptr;
        const RouteLoopPath* requested=nullptr;
        const auto consider=[&](const RouteLoopPath& path,bool isDefault) {
            const auto count=std::count_if(path.rows.cbegin(),path.rows.cend(),[&](auto row){ return keepRows.contains(row); });
            if (isDefault || choice->alternatives.size()>1) matched+=count;
            if (count) return;
            if (!firstAllowed) firstAllowed=&path;
            if (!isDefault && alternativeCut==path.cut) requested=&path;
        };
        consider(*choice,true);
        for (const auto& path : choice->alternatives) consider(path,false);
        if (matched!=keepRows.size()) return fail(QStringLiteral("保留线不属于所选回路的可保护路径。"));
        if (!firstAllowed) return fail(QStringLiteral("全部路径均受保护，无法断环。"));
        const auto* removal=alternativeCut ? requested : firstAllowed;
        if (!removal) return fail(QStringLiteral("该断环方案无效或会移除必须保留的路径，请改选方案。"));
        result.loops.append(*choice);
        result.loopBreaks.insert(removal->cut);
        result.rows=removal->rows;
        for (const auto& edge : edges) if (std::binary_search(result.rows.cbegin(),result.rows.cend(),edge.row)) {
            result.removedMil+=edge.length;
            --graph.degree[edge.a]; --graph.degree[edge.b];
        }
        for (const auto& [node,degree] : graph.degree)
            if (degree==1 && !graph.pins.count(node)) return fail(QStringLiteral("所选回路会留下新的悬空线，未拆线。"));
    } else if (mode==RoutePruneMode::SingleStub) {
        // 选定一支时只看原图的度数，不把本次剪除产生的新叶端继续纳入。
        std::map<Node,std::vector<const Edge*>> adjacent;
        for (const auto& edge : edges) {
            adjacent[edge.a].push_back(&edge);
            adjacent[edge.b].push_back(&edge);
        }
        const auto position=[](const Node& n) { return QPoint(std::get<1>(n),std::get<2>(n)); };
        for (const auto& [node,arms] : adjacent) {
            if (!leaf(node)) continue;
            const auto& outer=doc.tracks.at(arms.front()->row);
            if (tip && (position(node)!=tip->point || outer.layer!=tip->layer || outer.width!=tip->width)) continue;
            const CopperShape end{CopperKind::Track,{PrimitiveKind::Track,first+arms.front()->row},outer.layer,{position(node)},outer.width/2.0,false};
            bool exposed=true;
            for (const auto& shape : shapes) {
                if (--budget<0) return fail(QStringLiteral("支路端点检查超限，未剪除。"));
                if (shape.id!=end.id && copperGap(end,shape)<=0) { exposed=false; break; }
            }
            RouteStub stub;
            if (!exposed) stub.protection<<QStringLiteral("悬空端含线宽的外缘碰到其他铜");
            stub.layer=outer.layer;
            stub.width=outer.width;
            stub.path.append(position(node));
            auto current=node;
            const Edge* edge=arms.front();
            QList<qsizetype> rows;
            int changedWidth=0;
            for (;;) {
                const auto segmentWidth=doc.tracks.at(edge->row).width;
                if (!changedWidth && segmentWidth!=stub.width) changedWidth=segmentWidth;
                rows.append(edge->row);
                stub.length+=edge->length;
                current=current==edge->a ? edge->b : edge->a;
                stub.path.append(position(current));
                const auto& next=adjacent.at(current);
                if (graph.vias.count(current) || graph.pins.count(current) || next.size()!=2) break;
                edge=next.front()==edge ? next.back() : next.front();
            }
            // 变宽可能是刻意保留的接触区；既不截取末段，也不移除宽于同层接入线的支路。
            if (changedWidth) stub.protection<<QStringLiteral("从悬空端向内，线宽由 %1 变为 %2 mil，不能截取末段")
                .arg(stub.width).arg(changedWidth);
            int narrowest=0;
            for (const auto* other : adjacent.at(current)) {
                const auto& t=doc.tracks.at(other->row);
                if (other!=edge && t.layer==stub.layer && (!narrowest || t.width<narrowest)) narrowest=t.width;
            }
            stub.endsAtVia=graph.vias.count(current)!=0;
            if (stub.endsAtVia && !narrowest)
                stub.protection<<QStringLiteral("这是第 %1 层接入终点过孔的唯一走线").arg(stub.layer);
            if (!changedWidth && narrowest && stub.width>narrowest)
                stub.protection<<QStringLiteral("该支路比终点同层最窄的接入线（%1 mil）更宽").arg(narrowest);
            if (stub.readOnly()) {
                if (tip) return fail(QStringLiteral("该支路只读。保护原因：")+stub.protection.join(QStringLiteral("；")));
                result.protectedStubs.append(stub);
                continue;
            }
            if (tip) result.rows=rows;
            result.stubs.append(stub);
        }
        if (result.stubs.isEmpty() && result.protectedStubs.isEmpty()) return fail(tip ? QStringLiteral("所选端点不是可剪除的悬空支路，请重新查找。")
                                                      : QStringLiteral("没有可确认的悬空支路。"));
        if (!tip) return result;
        result.removedMil=result.stubs.first().length;
    } else {
        if (mode==RoutePruneMode::Loops)
            for (const auto& edge : edges) if (edge.remove) result.loopBreaks.insert(edge.row);
        bool changed;
        do {
            changed = false;
            for (auto& edge : edges) if (!edge.remove && (leaf(edge.a) || leaf(edge.b))) {
                drop(edge);
                changed = true;
            }
        } while (changed);
        for (const auto& edge : edges) if (edge.remove) {
            result.rows.append(edge.row);
            result.removedMil += edge.length;
        }
    }
    if (result.rows.isEmpty()) return fail(mode == RoutePruneMode::Loops ? QStringLiteral("未找到可去除的回路。")
        : QStringLiteral("没有可剪除的悬空支路。"));
    std::sort(result.rows.begin(),result.rows.end());
    QString error;
    if (!session.editBlock(result.rows,session.revision(),BlockAction::Remove,{},1,&error)) return fail(error);
    result.preview = session.snapshot();
    if (!result.preview) return fail(QStringLiteral("候选重读失败。"));
    const auto check = copperOwnership(*result.preview,nets);
    if (!check.error.isEmpty()) return fail(check.error);
    const auto analysis = analyzeCopper(*result.preview,nets);
    if (analysis.nets.at(net).state != CopperNetState::Connected) return fail(QStringLiteral("清理后无法确认引脚仍全部连通。"));
    return result;
}

static RouterResult rebuildNetwork(StudioSession session, const Netlist& nets, const RouterOptions& options, bool removeOnly) {
    const auto fail = [](const QString& reason) { RouterResult r; r.error = reason; return r; };
    if (options.net < -1 || options.net >= nets.nets.size() || options.wire != -1 || nets.nets.isEmpty())
        return fail(QStringLiteral("重布范围须为整网或全板。"));
    const auto board = session.snapshot();
    if (!board) return fail(QStringLiteral("无法生成重布前快照。"));
    const auto mapping = mapNetlist(nets,board.get());
    const auto ownership = copperOwnership(*board,nets);
    if (!ownership.error.isEmpty()) return fail(ownership.error);
    const auto selected = [&](qsizetype net) { return net >= 0 && (options.net == -1 || net == options.net); };
    Topology topology;
    QSet<qsizetype> declared, affected;
    for (qsizetype i = 0; i < mapping.nets.size(); ++i) {
        if (!selected(i)) continue;
        const auto& net = mapping.nets.at(i);
        if (net.uniquePads.size() < 2) return fail(QStringLiteral("重布网络必须至少有两个明确引脚。"));
        for (const auto index : net.uniquePads) {
            declared.insert(index);
            const auto& pad = board->pads.at(index);
            const auto p = pad.center.toPoint();
            topology.pins.emplace(i,p.x(),p.y(),pad.layer);
        }
    }
    for (auto it = ownership.owners.cbegin(); it != ownership.owners.cend(); ++it) {
        if (!selected(it.value())) continue;
        const auto [kind,index] = it.key();
        if (kind == PrimitiveKind::Pad && !declared.contains(index))
            return fail(QStringLiteral("目标铜组接触未声明焊盘，不能自动拆线。"));
        if (kind == PrimitiveKind::Arc || kind == PrimitiveKind::Fill)
            return fail(QStringLiteral("目标铜组含圆弧或填充，不能只拆直线。"));
    }
    const auto& doc = session.document();
    QList<qsizetype> rows;
    qsizetype viaCount = 0;
    for (qsizetype i = 0, index = 0; i < doc.holes.size(); ++i) {
        const auto& hole = doc.holes.at(i);
        if (!hole.via) continue;
        const auto owner = ownership.owner({PrimitiveKind::Via,index++});
        if (!selected(owner)) continue;
        const Node node{owner,hole.center.x(),hole.center.y(),13};
        if (topology.pins.count(node) || !topology.vias.insert(node).second)
            return fail(QStringLiteral("存在重叠孔中心，无法确认可拆过孔。"));
        rows.append(doc.tracks.size()+i);
        affected.insert(owner);
        ++viaCount;
    }
    const auto first = doc.perimeter().size();
    for (qsizetype i = 0; i < doc.tracks.size(); ++i) {
        const auto owner = ownership.owner({PrimitiveKind::Track,first+i});
        if (!selected(owner)) continue;
        if (!topology.add(owner,doc.tracks.at(i))) return fail(QStringLiteral("目标走线含回路或重复段，请先人工复核。"));
        rows.append(i);
        affected.insert(owner);
    }
    if (rows.isEmpty()) return fail(QStringLiteral("范围内没有可确定归属的旧走线。"));
    if (!topology.anchored()) return fail(QStringLiteral("存在悬空端点、网格铜或非换层孔，未拆线。"));
    const auto original = planAirwires(*board,nets,options.bias);
    if (!original.error.isEmpty() || original.skipped) return fail(QStringLiteral("旧板连接存在不确定项，未拆线。"));
    QString error;
    if (!session.editBlock(rows,session.revision(),BlockAction::Remove,{},1,&error)) return fail(error);
    if (removeOnly) {
        RouterResult removed;
        removed.preview = session.snapshot();
        if (!removed.preview) return fail(QStringLiteral("拆线候选无法重读。"));
        const auto after = copperOwnership(*removed.preview,nets);
        if (!after.error.isEmpty()) return fail(after.error);
        if (removed.preview->pads.size() != board->pads.size()) return fail(QStringLiteral("拆线改变了焊盘清单。"));
        for (qsizetype i = 0; i < board->pads.size(); ++i) {
            const PrimitiveId id{PrimitiveKind::Pad,i};
            if (ownership.owner(id) != after.owner(id)) return fail(QStringLiteral("拆线改变了焊盘归属。"));
        }
        removed.removedRows = rows;
        removed.removedVias = viaCount;
        for (qsizetype i=0;i<nets.nets.size();++i) if (affected.contains(i)) removed.replacedNets.append(nets.nets.at(i).name);
        return removed;
    }
    auto ordered = nets;
    if (options.net == -1) {
        QSet<QString> pending;
        for (const auto& wire : original.edges) pending.insert(nets.nets.at(wire.net).name);
        std::stable_partition(ordered.nets.begin(),ordered.nets.end(),[&](const Net& net) { return pending.contains(net.name); });
    }
    auto result = routeStudio(session,ordered,options);
    if (!result.preview && options.net == -1 && ordered.nets.size() > 1) {
        std::reverse(ordered.nets.begin(),ordered.nets.end());
        result = routeStudio(session,ordered,options);
    }
    if (!result.preview) return fail(result.error);
    if (result.preview->sourceBytes == board->sourceBytes) return fail(QStringLiteral("原走线已与重布结果相同。"));
    const auto after = copperOwnership(*result.preview,nets);
    if (!after.error.isEmpty()) return fail(after.error);
    const auto remaining = planAirwires(*result.preview,nets,options.bias);
    if (!remaining.error.isEmpty() || remaining.skipped) return fail(QStringLiteral("重布后网络完整性无法确认。"));
    for (const auto& edge : remaining.edges)
        if (selected(edge.net)) return fail(QStringLiteral("目标网络仍有飞线，未提交。"));
    if (result.preview->pads.size() != board->pads.size()) return fail(QStringLiteral("重布后焊盘清单变化。"));
    for (qsizetype i = 0; i < board->pads.size(); ++i) {
        const PrimitiveId id{PrimitiveKind::Pad,i};
        if (ownership.owner(id) != after.owner(id)) return fail(QStringLiteral("重布后焊盘归属变化。"));
    }
    result.removedRows = rows;
    result.removedVias = viaCount;
    for (qsizetype i = 0; i < nets.nets.size(); ++i)
        if (affected.contains(i)) result.replacedNets.append(nets.nets.at(i).name);
    return result;
}

RouteOptimization RouteOptimization::relayout(StudioSession session,const Netlist& nets,int gap,int grid,const SpacingRules& spacing) {
    const auto fail=[](const QString& reason) { RouteOptimization plan; plan.m_error=reason; return plan; };
    const auto before=session.snapshot();
    if (!before || before->primitiveCount()>512 || nets.nets.isEmpty() || nets.nets.size()>64 || grid<25 || grid>500)
        return fail(QStringLiteral("联合优化限 512 个图元、1–64 个网络、25–500 mil 网格。"));
    DrcRules rules;
    rules.clearance=spacing;
    const auto initial=checkDesign(*before,&nets,rules);
    if (initial.violations || initial.unresolved)
        return fail(QStringLiteral("原板须通过六层全板检查：")+initial.status());
    RouterOptions options;
    options.spacing=spacing;
    options.step=grid;
    options.preferFewerVias=true;
    options.layers.clear();
    double originalLength=0;
    for (const auto& line : session.document().tracks) {
        if (!signalLayer(line.layer)) continue;
        if (options.layers.isEmpty()) options.width=line.width;
        if (line.width!=options.width) return fail(QStringLiteral("联合优化不合并不同线宽，请单独重布。"));
        if (!options.layers.contains(line.layer)) options.layers.append(line.layer);
        originalLength+=QLineF(line.start,line.end).length();
    }
    if (options.layers.isEmpty()) return fail(QStringLiteral("没有可重排的信号线。"));
    if (!before->vias.isEmpty()) {
        options.diameter=before->vias.first().diameter;
        options.drill=before->vias.first().drill;
        for (const auto& v : before->vias) if (v.diameter!=options.diameter || v.drill!=options.drill)
            return fail(QStringLiteral("联合优化不替换不同规格的过孔。"));
    }
    const auto removal=rebuildNetwork(session,nets,options,true);
    if (!removal.preview) return fail(removal.error);
    if (removal.replacedNets.size()!=nets.nets.size() || removal.removedVias!=before->vias.size())
        return fail(QStringLiteral("并非所有网络都有可拆路径，未改板。"));
    RouteOptimization result;
    result.m_revision=session.revision();
    result.m_source=before->sourceBytes;
    result.m_firstId=session.m_nextId;
    result.m_nets=nets;
    QString error;
    if (!session.editBlock(removal.removedRows,session.revision(),BlockAction::Remove,{},1,&error)) return fail(error);
    if (session.document().encode()!=removal.preview->sourceBytes) return fail(QStringLiteral("拆线候选不一致。"));
    for (const auto& line : session.document().tracks) if (signalLayer(line.layer))
        return fail(QStringLiteral("拆线后仍有未确认的信号线。"));
    const auto placement=optimizePlacement(session,nets,gap,grid,true);
    if (!placement.preview) return fail(placement.error);
    QStringList moved;
    for (qsizetype i=0;i<placement.targets.size();++i) {
        const auto& part=session.document().parts.at(i);
        if (part.origin==placement.targets.at(i) && part.turns==placement.turns.at(i)) continue;
        moved.append(QStringLiteral("%1 (%2,%3) %4°").arg(part.designator()).arg(placement.targets.at(i).x())
            .arg(placement.targets.at(i).y()).arg(placement.turns.at(i)*90));
    }
    if (!session.repositionParts(session.revision(),placement.targets,gap,&error,placement.turns)) return fail(error);
    if (session.document().encode()!=placement.preview->sourceBytes) return fail(QStringLiteral("排件预览已改变。"));
    const auto route=routeStudio(session,nets,options);
    if (!route.preview) return fail(route.error);
    if (route.vias.size()>removal.removedVias) return fail(QStringLiteral("重布会增加过孔，整批未提交。"));
    double newLength=0;
    for (const auto& line : route.tracks) newLength+=QLineF(line.start,line.end).length();
    if (newLength+1e-6>=originalLength) return fail(QStringLiteral("排件估算虽有改善，重布后的实际线长未减少。"));
    if (!session.appendRouting(session.revision(),route.tracks,route.vias,&error)) return fail(error);
    if (session.document().encode()!=route.preview->sourceBytes) return fail(QStringLiteral("重布候选已改变。"));
    const auto after=checkDesign(*route.preview,&nets,rules);
    if (after.violations || after.unresolved) return fail(QStringLiteral("候选未通过六层全板检查：")+after.status());
    const auto oldGroups=copperOwnership(*before,nets), newGroups=copperOwnership(*route.preview,nets);
    if (!oldGroups.error.isEmpty() || !newGroups.error.isEmpty() || before->pads.size()!=route.preview->pads.size())
        return fail(QStringLiteral("未能核对重布后的焊盘归属。"));
    for (qsizetype i=0;i<before->pads.size();++i) {
        const PrimitiveId id{PrimitiveKind::Pad,i};
        const auto& a=before->pads.at(i);
        const auto& b=route.preview->pads.at(i);
        if (a.source.component!=b.source.component || a.name!=b.name || oldGroups.owner(id)!=newGroups.owner(id))
            return fail(QStringLiteral("重布改变了引脚或网络归属。"));
    }
    result.m_report.append(QStringLiteral("全板 %1 网 · 实际走线 %2 → %3 mil · 过孔 %4 → %5 · 前后规则检查通过")
        .arg(nets.nets.size()).arg(originalLength,0,'f',2).arg(newLength,0,'f',2).arg(removal.removedVias).arg(route.vias.size()));
    result.m_report.append(QStringLiteral("新位置及方向：")+moved.join(QStringLiteral("、")));
    result.m_candidate=session.document();
    result.m_nextId=session.m_nextId;
    result.m_preview=route.preview;
    return result;
}

RouterResult rerouteStudio(StudioSession session, const Netlist& nets, const RouterOptions& options) {
    return rebuildNetwork(std::move(session),nets,options,false);
}

RouterResult previewNetRemoval(StudioSession session, const Netlist& nets, qsizetype net) {
    if (net < 0) {
        RouterResult result;
        result.error = QStringLiteral("请选择一个高亮网络。");
        return result;
    }
    RouterOptions options;
    options.net = net;
    return rebuildNetwork(std::move(session),nets,options,true);
}
}

#include "geometry/StudioRouter.h"
#include <QSet>
#include <QLineF>
#include <vector>
#include <algorithm>
#include <map>
#include <set>
#include <tuple>

namespace pt {
namespace {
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

RoutePrunePlan removeViaPair(StudioSession session, const Netlist& nets, qsizetype net, const SpacingRules& rules) {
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
    int budget = 250000;
    for (qsizetype i = 0; i < doc.tracks.size(); ++i) {
        const auto& t = doc.tracks.at(i);
        if (ownership.owner({PrimitiveKind::Track,first+i}) != net || !viaIndex.contains(t.start) || !viaIndex.contains(t.end)) continue;
        const auto a = ends.value(t.start), b = ends.value(t.end);
        if (a.size() != 2 || b.size() != 2) continue;
        const auto left = a.first() == i ? a.last() : a.first();
        const auto right = b.first() == i ? b.last() : b.first();
        const auto layer = doc.tracks.at(left).layer;
        if (left == right || layer == t.layer || doc.tracks.at(right).layer != layer
            || t.width != doc.tracks.at(left).width || t.width != doc.tracks.at(right).width) continue;
        const auto v1 = viaIndex.value(t.start), v2 = viaIndex.value(t.end);
        const CopperShape old{CopperKind::Track,{},t.layer,{t.start,t.end},t.width/2.0,false};
        const CopperShape next{CopperKind::Track,{},layer,{t.start,t.end},t.width/2.0,false};
        const CopperShape start{CopperKind::Via,{},13,{t.start},board->vias.at(v1).diameter/2.0,false};
        const CopperShape end{CopperKind::Via,{},13,{t.end},board->vias.at(v2).diameter/2.0,false};
        if (doc.edgeClearance(t.start,t.end) < t.width/2.0+10) continue;
        bool clear = true;
        for (const auto& shape : shapes) {
            if (--budget < 0) return fail(QStringLiteral("比较预算不足，未移孔。"));
            const auto id = shape.id;
            if (id.kind == PrimitiveKind::Via && (id.index == v1 || id.index == v2)) continue;
            if (id.kind == PrimitiveKind::Track && id.index == first+i) continue;
            const bool l = id.kind == PrimitiveKind::Track && id.index == first+left;
            const bool r = id.kind == PrimitiveKind::Track && id.index == first+right;
            if ((!l && copperGap(start,shape) <= 0) || (!r && copperGap(end,shape) <= 0) || copperGap(old,shape) <= 0
                || (!l && !r && copperGap(next,shape) < rules.minimum(CopperKind::Track,shape.kind))) {
                clear = false;
                break;
            }
        }
        if (!clear) continue;
        RoutePrunePlan plan;
        plan.rows = {i,viaRows.at(v1),viaRows.at(v2)};
        plan.replacements.append({t.start,t.end,0,t.width,layer});
        QString error;
        if (!session.editBlock(plan.rows,session.revision(),BlockAction::Remove,{},1,&error)
            || !session.appendRouting(session.revision(),plan.replacements,{},&error)) return fail(error);
        plan.preview = session.snapshot();
        if (!plan.preview) return fail(QStringLiteral("移孔候选重读失败。"));
        const auto after = copperOwnership(*plan.preview,nets);
        if (!after.error.isEmpty()) return fail(after.error);
        if (analyzeCopper(*plan.preview,nets).nets.at(net).state != CopperNetState::Connected)
            return fail(QStringLiteral("无法确认移孔后目标网仍连通。"));
        return plan;
    }
    return fail(QStringLiteral("未找到无分支且满足间距的往返过孔对。"));
}

RoutePrunePlan pruneSimpleRoutes(StudioSession session, const Netlist& nets, qsizetype net, RoutePruneMode mode) {
    const auto fail = [](const QString& reason) { RoutePrunePlan result; result.error = reason; return result; };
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
        if (kind != PrimitiveKind::Track && !(kind == PrimitiveKind::Pad && pins.contains(index)))
            return fail(QStringLiteral("只整理不含过孔、填充、铜弧和未声明焊盘的单层网络。"));
    }
    const auto& doc = session.document();
    const auto first = doc.perimeter().size();
    struct Edge { qsizetype row; Node a,b; double length; bool remove = false; };
    std::vector<Edge> edges;
    int layer = 0, width = 0;
    Topology graph;
    for (const auto pin : pins) {
        const auto& pad = board->pads.at(pin);
        const auto p = pad.center.toPoint();
        graph.pins.emplace(net,p.x(),p.y(),pad.layer);
    }
    for (qsizetype i = 0; i < doc.tracks.size(); ++i) {
        if (ownership.owner({PrimitiveKind::Track,first+i}) != net) continue;
        const auto& t = doc.tracks.at(i);
        if (layer && (layer != t.layer || width != t.width)) return fail(QStringLiteral("候选必须同层且等宽。"));
        layer = t.layer;
        width = t.width;
        edges.push_back({i,graph.endpoint(net,t.start,layer),graph.endpoint(net,t.end,layer),QLineF(t.start,t.end).length()});
    }
    if (edges.empty() || edges.size() > 512) return fail(QStringLiteral("需要 1–512 段单层等宽走线。"));
    if (mode == RoutePruneMode::Loops && !graph.anchored()) return fail(QStringLiteral("请先检查悬空支路。"));
    if (mode == RoutePruneMode::Stubs) {
        const auto shapes = copperShapes(*board);
        for (const auto& edge : edges) {
            const auto& t = doc.tracks.at(edge.row);
            const CopperShape line{CopperKind::Track,{PrimitiveKind::Track,first+edge.row},layer,{t.start,t.end},width/2.0,false};
            for (const auto& other : shapes) {
                if (other.id == line.id || ownership.owner(other.id) != net) continue;
                if (other.kind == CopperKind::Pad) {
                    const auto center = board->pads.at(other.id.index).center;
                    if (center == t.start || center == t.end) continue;
                } else if (other.kind == CopperKind::Track) {
                    const auto& line2 = board->tracks.at(other.id.index);
                    if (line2.start == t.start || line2.end == t.start || line2.start == t.end || line2.end == t.end) continue;
                }
                if (line.bounds().intersects(other.bounds()) && copperGap(line,other) <= 0)
                    return fail(QStringLiteral("存在非端点接触或引脚未对中，不能可靠剪除支路。"));
            }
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
        else if (mode == RoutePruneMode::Loops) drop(edge);
    }
    const auto root = graph.root(*graph.pins.begin());
    for (const auto& pin : graph.pins)
        if (graph.root(pin) != root) return fail(QStringLiteral("引脚未在精确端点图中连通，不清理。"));
    for (const auto& edge : edges)
        if (graph.root(edge.a) != root) return fail(QStringLiteral("存在仅通过线段中部接入的线路，不清理。"));
    const auto leaf = [&](const Node& p) { return !graph.pins.count(p) && graph.degree.at(p) == 1; };
    bool changed;
    do {
        changed = false;
        for (auto& edge : edges) if (!edge.remove && (leaf(edge.a) || leaf(edge.b))) {
            drop(edge);
            changed = true;
        }
    } while (changed);
    RoutePrunePlan result;
    for (const auto& edge : edges) if (edge.remove) {
        result.rows.append(edge.row);
        result.removedMil += edge.length;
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
        removed.replacedNets.append(nets.nets.at(options.net).name);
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

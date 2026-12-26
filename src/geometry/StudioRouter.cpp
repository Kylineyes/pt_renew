#include "geometry/StudioRouter.h"
#include <QElapsedTimer>
#include <QSet>
#include <algorithm>
#include <limits>
#include <queue>

namespace pt {
namespace {
QList<int> axis(int bound, int step, int start, int end) {
    QList<int> values{start,end};
    for (int n=step; n<bound; n+=step) values.append(n);
    std::sort(values.begin(),values.end());
    values.erase(std::unique(values.begin(),values.end()),values.end());
    return values;
}
struct Obstacle {
    CopperShape copper;
    QRectF bounds;
    qsizetype owner;
};
struct Search {
    const StudioDocument& document;
    const RouterOptions& options;
    QList<Obstacle> obstacles;
    QElapsedTimer timer;
    int budget = 8000000;
    void add(CopperShape shape, qsizetype owner = -1) {
        obstacles.append({shape,shape.bounds(),owner});
    }
    bool clear(const CopperShape& shape, qsizetype net) {
        const auto bounds = shape.bounds();
        const bool via = shape.kind == CopperKind::Via;
        if (document.edgeClearance(shape.core.first(),shape.core.last()) < shape.radius + 10) return false;
        for (const auto& other : std::as_const(obstacles)) {
            if (--budget < 0) return false;
            if (!via && other.owner == net) continue;
            const int gap = options.spacing.minimum(shape.kind,other.copper.kind);
            const auto& b = other.bounds;
            if (bounds.left() >= b.right()+gap || bounds.right() <= b.left()-gap
                || bounds.top() >= b.bottom()+gap || bounds.bottom() <= b.top()-gap) continue;
            if (copperGap(shape,other.copper) < gap) return false;
        }
        return true;
    }
    bool connect(const Pad& from, const Pad& to, qsizetype net, RouterResult& result) {
        const auto start = from.center.toPoint(), end = to.center.toPoint();
        const auto xs = axis(document.width,options.step,start.x(),end.x());
        const auto ys = axis(document.height,options.step,start.y(),end.y());
        const int nx = int(xs.size()), ny = int(ys.size()), plane = nx*ny;
        if (plane*options.layers.size()>300000) return false;
        const auto node = [&](QPoint p) { return int(ys.indexOf(p.y()))*nx + int(xs.indexOf(p.x())); };
        const auto pos = [&](int k) { return QPoint(xs.at(k%nx),ys.at(k%plane/nx)); };
        const auto layer = [&](int k) { return options.layers.at(k/plane); };
        const int count = plane*int(options.layers.size());
        QList<int> parent(count,-1);
        using Cost = std::pair<int,qint64>;
        QList<Cost> cost(count,Cost{std::numeric_limits<int>::max(),std::numeric_limits<qint64>::max()});
        using Entry = std::tuple<int,qint64,qint64,int>;
        std::priority_queue<Entry,std::vector<Entry>,std::greater<Entry>> pending;
        const auto offer = [&](int k,int previous,Cost value) {
            if (value >= cost.at(k)) return;
            parent[k]=previous; cost[k]=value;
            pending.emplace(value.first,value.second+(pos(k)-end).manhattanLength(),value.second,k);
        };
        for (int k=node(start); k<count; k+=plane) if (from.layer==13 || from.layer==layer(k)) offer(k,-1,{0,0});
        int goal = -1;
        while (!pending.empty()) {
            if (--budget < 0 || timer.elapsed()>5000) return false;
            const auto [viaRank,estimate,distance,k] = pending.top(); pending.pop();
            Q_UNUSED(estimate);
            if (cost.at(k)!=Cost{viaRank,distance}) continue;
            const auto p=pos(k);
            if (p==end && (to.layer==13 || to.layer==layer(k))) { goal=k; break; }
            for (int delta : {-1,1,-nx,nx}) {
                const int next=k+delta;
                if (next<0 || next>=count || next/plane!=k/plane || (qAbs(delta)==1 && next/nx!=k/nx)) continue;
                const auto q=pos(next);
                const bool horizontal = q.y()==p.y();
                const auto preference = options.layerBias.value(layer(k),options.bias);
                const bool against = preference==(horizontal ? WireBias::Vertical : WireBias::Horizontal);
                int price = (p-q).manhattanLength()*(against?2:1);
                const int previous=parent.at(k);
                if (previous>=0 && layer(previous)==layer(k) && (pos(previous).y()==p.y())!=horizontal) price+=options.step;
                const Cost value{viaRank,distance+price};
                if (value >= cost.at(next)) continue;
                if (clear({CopperKind::Track,{},layer(k),{p,q},options.width/2.0,false},net)) offer(next,k,value);
            }
            for (int next=k%plane; next<count; next+=plane) {
                const Cost value{viaRank + (options.preferFewerVias ? 1 : 0),distance + options.step*12};
                if (value >= cost.at(next)) continue;
                if (clear({CopperKind::Via,{},13,{p},options.diameter/2.0,false},net)) offer(next,k,value);
            }
        }
        if (goal<0) return false;
        QList<int> path;
        for (int k=goal;k>=0;k=parent.at(k)) path.prepend(k);
        const auto first=result.tracks.size();
        for (qsizetype i=1;i<path.size();++i) {
            const int u=path.at(i-1), v=path.at(i);
            const auto p=pos(u), q=pos(v);
            if (layer(u)!=layer(v)) {
                const CopperShape via{CopperKind::Via,{},13,{p},options.diameter/2.0,false};
                if (!clear(via,net)) return false;
                result.vias.append({p,options.diameter,options.drill,true,0});
                add(via,net);
                continue;
            }
            if (result.tracks.size()>first) {
                auto& last=result.tracks.last();
                if (last.layer==layer(v) && last.end==p && ((last.start.x()==p.x())==(p.x()==q.x()))) {
                    last.end=q;
                    continue;
                }
            }
            result.tracks.append({p,q,0,options.width,layer(v)});
        }
        for (qsizetype i=first;i<result.tracks.size();++i) {
            const auto& t=result.tracks.at(i);
            add({CopperKind::Track,{},t.layer,{t.start,t.end},options.width/2.0,false},net);
        }
        return first != result.tracks.size();
    }
};
}

RouterResult routeStudio(StudioSession session, const Netlist& nets, const RouterOptions& options) {
    const auto fail=[](QString error) { RouterResult r; r.error=error; return r; };
    if (options.layers.isEmpty() || options.layers.size()>6 || options.step<25 || options.step>500 || options.width<8 || options.width>200
        || options.drill<12 || options.drill>390 || options.diameter<options.drill+10 || options.diameter>400)
        return fail(QStringLiteral("请核对图层、网格、线宽及过孔参数。"));
    QSet<int> usedLayers;
    for (const auto layer : options.layers) {
        if (!signalLayer(layer) || usedLayers.contains(layer)) return fail(QStringLiteral("布线层无效或重复。"));
        usedLayers.insert(layer);
    }
    for (auto it = options.layerBias.cbegin(); it != options.layerBias.cend(); ++it) {
        if (!usedLayers.contains(it.key()) || (it.value() != WireBias::Horizontal && it.value() != WireBias::Vertical
            && it.value() != WireBias::Shortest)) return fail(QStringLiteral("层方向设置无效。"));
    }
    for (auto gap : options.spacing.gaps) if (gap<1 || gap>500) return fail(QStringLiteral("间距规则无效。"));
    const auto board = session.snapshot();
    if (!board) return fail(QStringLiteral("无法生成板图快照。"));
    const auto plan = planAirwires(*board,nets,options.bias);
    if (!plan.error.isEmpty()) return fail(plan.error);
    if (plan.skipped) return fail(QStringLiteral("存在未覆盖、不确定、缺失或冲突网络，请先复核。"));
    const auto mapping = mapNetlist(nets,board.get());
    QHash<qsizetype,qsizetype> owners;
    for (qsizetype i=0;i<mapping.nets.size();++i) for (auto pin : mapping.nets.at(i).uniquePads) owners.insert(pin,i);
    Search search{session.document(),options,{},QElapsedTimer()};
    search.timer.start();
    for (const auto& shape : copperShapes(*board))
        search.add(shape,shape.kind==CopperKind::Pad ? owners.value(shape.id.index,-1) : -1);
    for (const auto& z : session.document().zones) if (z.layer==12) {
        const QRectF box(z.low,z.high);
        search.add({CopperKind::Track,{},13,{box.topLeft(),box.topRight(),box.bottomRight(),box.bottomLeft()},0,false});
    }
    RouterResult result;
    for (qsizetype i=0;i<plan.edges.size();++i) {
        const auto& wire = plan.edges.at(i);
        if ((options.net>=0 && wire.net!=options.net) || (options.wire>=0 && i!=options.wire)) continue;
        if (!search.connect(board->pads.at(wire.a),board->pads.at(wire.b),wire.net,result))
            return fail(QStringLiteral("网络 %1 未找到安全路径或超过搜索预算，请调整网格、图层或障碍。整批未提交。").arg(nets.nets.at(wire.net).name));
        ++result.connections;
    }
    if (!result.connections) return fail(QStringLiteral("此范围没有待布连接。"));
    QString error;
    if (!session.appendRouting(session.revision(),result.tracks,result.vias,&error)) return fail(error);
    result.preview = session.snapshot();
    if (!result.preview) return fail(QStringLiteral("候选重读失败。"));
    const auto after = planAirwires(*result.preview,nets);
    if (!after.error.isEmpty() || after.skipped || after.edges.size() > plan.edges.size()-result.connections)
        return fail(QStringLiteral("候选未通过连通或跨网接触复核。"));
    return result;
}
}

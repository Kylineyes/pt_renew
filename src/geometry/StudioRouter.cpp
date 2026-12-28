#include "geometry/StudioRouter.h"
#include <QElapsedTimer>
#include <QSet>
#include <algorithm>
#include <limits>
#include <queue>

namespace pt {
QList<RoutePass> routingPasses() {
    using P=RoutePass;
    return {P::Memory,P::Horizontal,P::Vertical,P::L,P::Z,P::C,P::AnyTwo,P::Maze,P::AnyThree};
}
QString routePassName(RoutePass pass) {
    switch (pass) {
    case RoutePass::Memory:return QStringLiteral("记忆路径");
    case RoutePass::Horizontal:return QStringLiteral("水平");
    case RoutePass::Vertical:return QStringLiteral("垂直");
    case RoutePass::L:return QStringLiteral("L 形（至多 1 孔）");
    case RoutePass::Z:return QStringLiteral("Z 形（至多 2 孔）");
    case RoutePass::C:return QStringLiteral("C 形（至多 2 孔）");
    case RoutePass::AnyTwo:return QStringLiteral("任意节点（至多 2 孔）");
    case RoutePass::Maze:return QStringLiteral("迷宫（至多 3 孔）");
    case RoutePass::AnyThree:return QStringLiteral("任意节点（至多 3 孔）");
    }
    return {};
}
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
    bool expired() const { return budget<=0 || timer.elapsed()>5000; }
    bool pattern(RoutePass pass,const Pad& from,const Pad& to,qsizetype net,RouterResult& result) {
        const auto a=from.center.toPoint(), b=to.center.toPoint();
        if (a==b) return false;
        const auto trial=[&](const QList<QPoint>& path) {
            if (--budget<=0 || expired()) return false;
            QList<int> chosen,best;
            std::pair<int,int> minimum{4,0};
            const auto assign=[&](auto&& self,int n,int vias,int against)->void {
                if (n==path.size()) {
                    if (std::pair{vias,against}<minimum) { minimum={vias,against}; best=chosen; }
                    return;
                }
                const auto u=path[n-1], v=path[n];
                if (u==v) return;
                for (int layer : options.layers) {
                    if (budget<=0 || (n==1 && from.layer!=13 && from.layer!=layer)
                        || (n==path.size()-1 && to.layer!=13 && to.layer!=layer)) continue;
                    const bool change=n>1 && chosen.last()!=layer;
                    if (vias+int(change)>minimum.first) continue;
                    const auto bias=options.layerBias.value(layer,options.bias);
                    const int penalty=bias==(u.x()==v.x() ? WireBias::Horizontal : WireBias::Vertical) ? (u-v).manhattanLength() : 0;
                    if (std::pair{vias+int(change),against+penalty}>=minimum) continue;
                    if (change) {
                        if (vias && (u-path[1]).manhattanLength()<options.diameter+options.spacing.minimum(CopperKind::Via,CopperKind::Via)) continue;
                        if (!clear({CopperKind::Via,{},13,{u},options.diameter/2.0,false},net)) continue;
                    }
                    if (!clear({CopperKind::Track,{},layer,{u,v},options.width/2.0,false},net)) continue;
                    chosen.append(layer);
                    self(self,n+1,vias+int(change),against+penalty);
                    chosen.removeLast();
                }
            };
            assign(assign,1,0,0);
            if (best.isEmpty() || expired()) return false;
            for (int i=0; i<best.size(); ++i) {
                const auto p=path[i], q=path[i+1];
                if (i && best[i]!=best[i-1]) {
                    result.vias.append({p,options.diameter,options.drill,true,0});
                    add({CopperKind::Via,{},13,{p},options.diameter/2.0,false},net);
                }
                result.tracks.append({p,q,0,options.width,best[i]});
                add({CopperKind::Track,{},best[i],{p,q},options.width/2.0,false},net);
            }
            return true;
        };
        if (pass==RoutePass::Horizontal) return a.y()==b.y() && trial({a,b});
        if (pass==RoutePass::Vertical) return a.x()==b.x() && trial({a,b});
        if (pass==RoutePass::L) {
            const auto h=QPoint(b.x(),a.y()), v=QPoint(a.x(),b.y());
            const bool vertical=options.bias==WireBias::Vertical;
            return trial({a,vertical ? v : h,b}) || trial({a,vertical ? h : v,b});
        }
        // Z 形在端点跨度内换向，C 形从跨度外绕行。先试总长度较短的折点。
        QList<QList<QPoint>> paths;
        for (bool horizontal : {true,false}) {
            const auto x=horizontal ? a.x() : a.y(), y=horizontal ? b.x() : b.y();
            if ((horizontal && a.y()==b.y()) || (!horizontal && a.x()==b.x())) continue;
            const int bound=horizontal ? document.width : document.height;
            for (int k=options.step; k<bound; k+=options.step) {
                if (k==x || k==y || ((k>qMin(x,y) && k<qMax(x,y))!=(pass==RoutePass::Z))) continue;
                paths.append({a,horizontal ? QPoint(k,a.y()) : QPoint(a.x(),k),horizontal ? QPoint(k,b.y()) : QPoint(b.x(),k),b});
            }
        }
        const auto score=[&](const QList<QPoint>& path) {
            const auto u=path[1]-a, v=path[2]-b;
            return std::pair{u.manhattanLength()+v.manhattanLength()+(path[2]-path[1]).manhattanLength(),
                qAbs(u.manhattanLength()-v.manhattanLength())};
        };
        std::stable_sort(paths.begin(),paths.end(),[&](const auto& x,const auto& y) { return score(x)<score(y); });
        for (const auto& path : std::as_const(paths)) {
            if (expired()) return false;
            if (trial(path)) return true;
        }
        return false;
    }
    bool connect(const Pad& from, const Pad& to, qsizetype net, RouterResult& result, int viaLimit=-1) {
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
            if (viaLimit>=0 && viaRank>=viaLimit) continue;
            for (int next=k%plane; next<count; next+=plane) {
                const Cost value{viaRank + (options.preferFewerVias || viaLimit>=0 ? 1 : 0),distance + options.step*12};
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

using Paths=QHash<qsizetype,QList<Pad>>;
void addNode(Paths& nodes,qsizetype root,QPointF point,int layer) {
    auto& group=nodes[root];
    if (group.size()>=64) return;
    for (const auto& node : std::as_const(group)) if (node.center==point && node.layer==layer) return;
    Pad node;
    node.center=point;
    node.layer=layer;
    group.append(node);
}

bool runPasses(Search& search,const BoardDocument& board,const Netlist& netlist,const CopperOwnership& owner,
               QList<Airwire> pending,RouterResult& result) {
    const auto& options=search.options;
    Paths nodes;
    QHash<qsizetype,qsizetype> roots;
    for (auto it=owner.padGroups.cbegin(); it!=owner.padGroups.cend(); ++it) {
        const auto& pad=board.pads[it.key()];
        if (owner.owner({PrimitiveKind::Pad,it.key()})<0) continue;
        roots.insert(it.key(),it.value());
        addNode(nodes,it.value(),pad.center,pad.layer);
    }
    int pre=0;
    QHash<QPoint,QList<StudioItem>> templates;
    if (options.processPreRoutes || options.passes.contains(RoutePass::Memory)) {
        for (auto it=owner.trackGroups.cbegin(); it!=owner.trackGroups.cend(); ++it) {
            const auto& track=board.tracks[it.key()];
            if (owner.owner({PrimitiveKind::Track,it.key()})<0 || !options.layers.contains(track.layer)) continue;
            if (options.processPreRoutes) {
                addNode(nodes,it.value(),track.start,track.layer);
                addNode(nodes,it.value(),track.end,track.layer);
                ++pre;
            }
            const auto delta=track.end.toPoint()-track.start.toPoint();
            if (track.width==options.width && !delta.isNull() && (!delta.x() || !delta.y()))
                templates.insert(delta,{{{},delta,0,track.width,track.layer}});
        }
    }
    if (options.processPreRoutes) {
        int vias=0;
        for (auto it=owner.viaGroups.cbegin();it!=owner.viaGroups.cend();++it) {
            if (owner.owner({PrimitiveKind::Via,it.key()})<0) continue;
            const auto count=nodes[it.value()].size();
            addNode(nodes,it.value(),board.vias.at(it.key()).center,13);
            if (nodes[it.value()].size()!=count) ++vias;
        }
        result.passReport.append(QStringLiteral("预布处理：纳入 %1 段已有同网线的端点、%2 个已有同网过孔中心").arg(pre).arg(vias));
    }
    for (const auto pass : options.passes) {
        QList<Airwire> remaining;
        int done=0;
        const auto viaStart=result.vias.size();
        for (const auto& edge : std::as_const(pending)) {
            if (search.expired()) { result.error=QStringLiteral("多轮搜索预算已用尽，整批未提交。"); return false; }
            const auto& from=board.pads[edge.a];
            const auto& to=board.pads[edge.b];
            const auto start=from.center.toPoint(), end=to.center.toPoint();
            const auto left=roots.value(edge.a,-1),right=roots.value(edge.b,-1);
            if (left<0 || right<0 || left==right) { result.error=QStringLiteral("待布端点与铜组不一致。"); return false; }
            const auto begin=result.tracks.size(), holes=result.vias.size(), obstacles=search.obstacles.size();
            const auto rollback=[&] {
                result.tracks.resize(begin); result.vias.resize(holes); search.obstacles.resize(obstacles);
            };
            const auto attempt=[&](const Pad& a,const Pad& b,int limit) {
                if (a.center==b.center || search.expired()) return false;
                if (search.connect(a,b,edge.net,result,limit)) return true;
                rollback(); return false;
            };
            bool ok=false;
            if (pass==RoutePass::Memory) {
                const auto stored=templates.value(end-start);
                if (!stored.isEmpty() && (from.layer==13 || from.layer==stored.first().layer) && (to.layer==13 || to.layer==stored.last().layer)) {
                    ok=true;
                    for (auto t : stored) {
                        t.start+=start; t.end+=start;
                        CopperShape shape{CopperKind::Track,{},t.layer,{t.start,t.end},t.width/2.0,false};
                        if (!search.clear(shape,edge.net)) { ok=false; rollback(); break; }
                        search.add(shape,edge.net); result.tracks.append(t);
                    }
                }
            } else if (pass==RoutePass::Maze) ok=attempt(from,to,3);
            else if (pass==RoutePass::AnyTwo || pass==RoutePass::AnyThree) {
                const auto& a=nodes[left]; const auto& b=nodes[right];
                QList<std::tuple<int,int,int>> pairs;
                for (int i=0; i<a.size(); ++i) for (int j=0; j<b.size(); ++j)
                    pairs.append({(a[i].center-b[j].center).toPoint().manhattanLength(),i,j});
                std::sort(pairs.begin(),pairs.end());
                for (const auto& [distance,i,j] : std::as_const(pairs)) {
                    if (!distance || search.expired()) continue;
                    if (attempt(a[i],b[j],pass==RoutePass::AnyTwo ? 2 : 3)) { ok=true; break; }
                }
            } else ok=search.pattern(pass,from,to,edge.net,result);
            if (!ok) { remaining.append(edge); continue; }
            ++done; ++result.connections;
            if (holes==result.vias.size() && result.tracks[begin].start==start && result.tracks.last().end==end) {
                auto path=result.tracks.mid(begin);
                for (auto& t : path) { t.start-=start; t.end-=start; }
                templates.insert(end-start,path);
            }
            for (auto it=roots.begin(); it!=roots.end(); ++it) if (it.value()==right) it.value()=left;
            const auto extra=nodes.take(right);
            for (const auto& node : extra) addNode(nodes,left,node.center,node.layer);
            for (auto i=begin; i<result.tracks.size(); ++i) {
                const auto& t=result.tracks[i]; addNode(nodes,left,t.start,t.layer); addNode(nodes,left,t.end,t.layer);
            }
            for (auto i=holes; i<result.vias.size(); ++i) addNode(nodes,left,result.vias[i].center,13);
        }
        pending=std::move(remaining);
        result.passReport.append(QStringLiteral("%1：完成 %2，新增孔 %3，剩余 %4").arg(routePassName(pass)).arg(done)
            .arg(result.vias.size()-viaStart).arg(pending.size()));
        if (pending.isEmpty()) return true;
    }
    result.error=QStringLiteral("仍有 %1 条未布（首网 %2），整批未提交。").arg(pending.size()).arg(netlist.nets[pending.first().net].name);
    return false;
}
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
    CopperOwnership ownership;
    if (!options.passes.isEmpty()) {
        QSet<RoutePass> seen;
        for (auto pass : options.passes) {
            if (seen.contains(pass) || routePassName(pass).isEmpty()) return fail(QStringLiteral("布线轮次未知或重复。"));
            seen.insert(pass);
        }
        ownership=copperOwnership(*board,nets);
        if (!ownership.error.isEmpty()) return fail(ownership.error);
        for (auto it=ownership.padGroups.cbegin(); it!=ownership.padGroups.cend(); ++it)
            if (ownership.owner({PrimitiveKind::Pad,it.key()})>=0 && !owners.contains(it.key()))
                return fail(QStringLiteral("已有铜接触未声明焊盘，不能执行多轮布线。"));
    }
    Search search{session.document(),options,{},QElapsedTimer()};
    search.timer.start();
    for (const auto& shape : copperShapes(*board)) {
        auto net=shape.kind==CopperKind::Pad ? owners.value(shape.id.index,-1) : -1;
        if (!options.passes.isEmpty() && options.processPreRoutes && (shape.id.kind==PrimitiveKind::Track || shape.id.kind==PrimitiveKind::Via))
            net=ownership.owner(shape.id);
        search.add(shape,net);
    }
    for (const auto& z : session.document().zones) if (z.layer==12) {
        const QRectF box(z.low,z.high);
        search.add({CopperKind::Track,{},13,{box.topLeft(),box.topRight(),box.bottomRight(),box.bottomLeft()},0,false});
    }
    RouterResult result;
    QList<Airwire> tasks;
    for (qsizetype i=0;i<plan.edges.size();++i) {
        const auto& wire = plan.edges.at(i);
        if ((options.net>=0 && wire.net!=options.net) || (options.wire>=0 && i!=options.wire)) continue;
        tasks.append(wire);
    }
    if (tasks.isEmpty()) return fail(QStringLiteral("此范围没有待布连接。"));
    if (!options.passes.isEmpty()) {
        if (tasks.size()>512) return fail(QStringLiteral("多轮布线一次最多处理 512 条连接。"));
        if (!runPasses(search,*board,nets,ownership,tasks,result)) {
            auto rejected=fail(result.error);
            rejected.passReport=result.passReport;
            return rejected;
        }
    } else for (const auto& wire : std::as_const(tasks)) {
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
    if (!options.passes.isEmpty()) {
        const auto finalOwners=copperOwnership(*result.preview,nets);
        if (!finalOwners.error.isEmpty()) return fail(finalOwners.error);
        for (const auto& task : std::as_const(tasks)) {
            if (!finalOwners.padGroups.contains(task.a) || finalOwners.padGroups.value(task.a)!=finalOwners.padGroups.value(task.b,-1)
                || finalOwners.owner({PrimitiveKind::Pad,task.a})!=task.net || finalOwners.owner({PrimitiveKind::Pad,task.b})!=task.net)
                return fail(QStringLiteral("目标引脚未归入同一明确铜组。"));
        }
        for (auto it=ownership.padGroups.cbegin(); it!=ownership.padGroups.cend(); ++it) {
            const PrimitiveId id{PrimitiveKind::Pad,it.key()};
            if (finalOwners.owner(id)!=ownership.owner(id)) return fail(QStringLiteral("布线改变了焊盘归属。"));
        }
    }
    return result;
}
}

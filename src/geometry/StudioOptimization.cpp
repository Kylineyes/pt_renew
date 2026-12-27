#include "geometry/StudioRouter.h"
#include <QElapsedTimer>
#include <QSet>
#include <algorithm>

namespace pt {
QList<FinishPass> finishPasses() {
    using F=FinishPass;
    return {F::MinimizeVias,F::Loops,F::DoubleBack,F::Stubs,F::TwoVias,F::Corners};
}
QString finishPassName(FinishPass pass) {
    switch (pass) {
    case FinishPass::MinimizeVias:return QStringLiteral("减少过孔");
    case FinishPass::Loops:return QStringLiteral("清除回路");
    case FinishPass::DoubleBack:return QStringLiteral("清除折返");
    case FinishPass::Stubs:return QStringLiteral("剪除双端支路");
    case FinishPass::TwoVias:return QStringLiteral("移除往返孔对");
    case FinishPass::Corners:return QStringLiteral("圆弧替换");
    }
    return {};
}
namespace {
bool sameNets(const Netlist& a,const Netlist& b) {
    if (a.sourceBytes!=b.sourceBytes || a.sha256!=b.sha256 || a.embedded!=b.embedded || a.components.size()!=b.components.size()
        || a.nets.size()!=b.nets.size()) return false;
    for (qsizetype i=0; i<a.components.size(); ++i) {
        const auto& x=a.components[i]; const auto& y=b.components[i];
        if (x.designator!=y.designator || x.footprint!=y.footprint || x.comment!=y.comment || x.additionalFields!=y.additionalFields) return false;
    }
    for (qsizetype i=0; i<a.nets.size(); ++i) {
        const auto& x=a.nets[i]; const auto& y=b.nets[i];
        if (x.name!=y.name || x.metadata!=y.metadata || x.metadataBlocks!=y.metadataBlocks || x.nodes.size()!=y.nodes.size()) return false;
        for (qsizetype n=0; n<x.nodes.size(); ++n) if (x.nodes[n].token!=y.nodes[n].token) return false;
    }
    return true;
}
struct Change {
    QList<qsizetype> rows;
    QList<StudioItem> lines;
    std::optional<StudioArc> arc;
};
QPoint opposite(const StudioItem& t,QPoint p) { return t.start==p ? t.end : t.start; }
CopperShape stroke(const StudioItem& t) {
    return {CopperKind::Track,{},t.layer,{t.start,t.end},t.width/2.0,false};
}
struct Context {
    const StudioDocument& doc;
    const BoardDocument& board;
    const CopperOwnership& ownership;
    const FinishOptions& options;
    qsizetype net;
    QList<CopperShape> shapes;
    QHash<QPoint,QList<qsizetype>> ends;
    QSet<QPoint> anchors,through;
    qsizetype offset;
    Context(const StudioDocument& d,const BoardDocument& b,const CopperOwnership& o,const FinishOptions& settings,qsizetype target)
        : doc(d),board(b),ownership(o),options(settings),net(target),shapes(copperShapes(b)),offset(d.perimeter().size()) {
        for (qsizetype i=0; i<doc.tracks.size(); ++i) {
            if (ownership.owner({PrimitiveKind::Track,offset+i})!=net) continue;
            ends[doc.tracks[i].start].append(i); ends[doc.tracks[i].end].append(i);
        }
        for (qsizetype i=0; i<board.pads.size(); ++i) {
            const auto& p=board.pads[i];
            anchors.insert(p.center.toPoint());
            if (p.layer==13 && p.drill && ownership.owner({PrimitiveKind::Pad,i})==net) through.insert(p.center.toPoint());
        }
        for (const auto& via : board.vias) anchors.insert(via.center.toPoint());
    }
    bool clear(const CopperShape& next) const {
        if (next.envelope) {
            if (doc.edgeClearance(next.bounds())<10) return false;
        } else if (doc.edgeClearance(next.core.first(),next.core.last())<10+next.radius) return false;
        for (const auto& s : shapes) {
            if (ownership.owner(s.id)==net) continue;
            if (copperGap(next,s)<options.spacing.minimum(CopperKind::Track,s.kind)) return false;
        }
        return true;
    }
    bool isolated(QPoint joint,const QList<qsizetype>& adjacent,qsizetype via=-1) const {
        const double r=via<0 ? doc.tracks[adjacent.first()].width/2.0 : board.vias[via].diameter/2.0;
        const CopperShape test{CopperKind::Via,{},13,{joint},r,false};
        for (const auto& shape : shapes) {
            if (shape.id.kind==PrimitiveKind::Via && shape.id.index==via) continue;
            if (shape.id.kind==PrimitiveKind::Track && adjacent.contains(shape.id.index-offset)) continue;
            if (copperGap(test,shape)<=0) return false;
        }
        return true;
    }
    Change singleVia() const {
        qsizetype index=-1;
        for (qsizetype h=0; h<doc.holes.size(); ++h) {
            const auto& v=doc.holes[h];
            if (!v.via) continue;
            if (ownership.owner({PrimitiveKind::Via,++index})!=net) continue;
            const auto rows=ends.value(v.center);
            if (rows.size()!=2 || !isolated(v.center,rows,index)) continue;
            for (int k=0;k<2;++k) {
                auto t=doc.tracks.at(rows[k]);
                const auto& other=doc.tracks.at(rows[1-k]);
                if (t.layer==other.layer || !through.contains(opposite(t,v.center))) continue;
                t.layer=other.layer;
                t.id=0;
                if (clear(stroke(t))) return {{rows[k],doc.tracks.size()+h},{t},{}};
            }
        }
        return {};
    }
    Change bend(bool round) const {
        for (qsizetype i=0;i<doc.tracks.size();++i) {
            const auto& t=doc.tracks.at(i);
            for (const auto joint : {t.start,t.end}) {
                if (anchors.contains(joint)) continue;
                const auto rows=ends.value(joint);
                if (rows.size()!=2 || rows.first()!=i) continue;
                const auto& second=doc.tracks.at(rows[1]);
                if (second.layer!=t.layer || second.width!=t.width || !isolated(joint,rows)) continue;
                auto a=opposite(t,joint), b=opposite(second,joint);
                const auto u=a-joint, v=b-joint;
                if (a==b || (u.x() && u.y()) || (v.x() && v.y())) continue;
                if (!round) {
                    if ((u.x()==0)==(v.x()==0)) {
                        if (qint64(u.x())*v.x()+qint64(u.y())*v.y()<=0) continue;
                        const StudioItem line{a,b,0,t.width,t.layer};
                        if (clear(stroke(line))) return {rows,{line},{}};
                        continue;
                    }
                    // 两个连续直角折回同一轴，只有两外端对齐才直接跨接。
                    const auto tail=ends.value(b);
                    if (anchors.contains(b) || tail.size()!=2 || !isolated(b,tail)) continue;
                    const auto last=tail.first()==rows[1] ? tail.last() : tail.first();
                    const auto& third=doc.tracks.at(last);
                    const auto c=opposite(third,b);
                    if (third.layer!=t.layer || third.width!=t.width || c-a!=v) continue;
                    const StudioItem line{a,c,0,t.width,t.layer};
                    if (clear(stroke(line))) return {{i,rows[1],last},{line},{}};
                    continue;
                }
                if ((u.x()==0)==(v.x()==0) || u.manhattanLength()<=options.radius || v.manhattanLength()<=options.radius) continue;
                if (u.x()==0) std::swap(a,b);
                const auto arc=roundedBend(a,b,options.radius,t.width,t.layer);
                if (!arc) continue;
                const auto box=arc->bounds();
                const CopperShape envelope{CopperKind::Track,{},t.layer,{box.topLeft(),box.topRight(),box.bottomRight(),box.bottomLeft()},0,true};
                if (!clear(envelope)) continue;
                bool otherContact=false;
                for (const auto& s : shapes) {
                    if (s.id.kind==PrimitiveKind::Track && rows.contains(s.id.index-offset)) continue;
                    if (copperGap(envelope,s)<=0) { otherContact=true; break; }
                }
                if (otherContact) continue;
                return {rows,{{a,{arc->center.x(),a.y()},0,t.width,t.layer},{{b.x(),arc->center.y()},b,0,t.width,t.layer}},arc};
            }
        }
        return {};
    }
};
}

RouteOptimization RouteOptimization::calculate(StudioSession session,const Netlist& nets,const FinishOptions& options) {
    RouteOptimization plan;
    const auto fail=[&](const QString& message) { plan.m_error=message; plan.m_preview.reset(); return plan; };
    if (options.net< -1 || options.net>=nets.nets.size() || nets.nets.isEmpty() || nets.nets.size()>64 || options.passes.isEmpty()
        || options.radius<1 || options.radius>50000) return fail(QStringLiteral("需要 1–64 个网络、有效半径和至少一项优化轮次。"));
    for (auto gap : options.spacing.gaps) if (gap<1 || gap>500) return fail(QStringLiteral("间距超限。"));
    QSet<FinishPass> seen;
    for (auto pass : options.passes) {
        if (seen.contains(pass) || finishPassName(pass).isEmpty()) return fail(QStringLiteral("优化轮次重复或无效。"));
        seen.insert(pass);
    }
    const auto initial=session.snapshot();
    if (!initial || initial->primitiveCount()>512) return fail(QStringLiteral("分轮优化限 512 个图元。"));
    QElapsedTimer timer; timer.start();
    CopperAnalysis analysis;
    auto owner=copperOwnership(*initial,nets,{},&analysis);
    if (!owner.error.isEmpty()) return fail(owner.error);
    const auto mapping=mapNetlist(nets,initial.get());
    QSet<qsizetype> targets;
    for (qsizetype i=0; i<nets.nets.size(); ++i) if (options.net<0 || i==options.net) {
        if (analysis.nets.at(i).state!=CopperNetState::Connected || mapping.nets.at(i).uniquePads.size()<2)
            return fail(QStringLiteral("请先接通所选网络：")+nets.nets[i].name);
        targets.insert(i);
    }
    for (qsizetype i=0; i<initial->pads.size(); ++i) {
        const auto net=owner.owner({PrimitiveKind::Pad,i});
        if (targets.contains(net) && !mapping.nets.at(net).uniquePads.contains(i)) return fail(QStringLiteral("目标网接触未声明焊盘。"));
    }
    plan.m_source=initial->sourceBytes;
    plan.m_revision=session.revision(); plan.m_firstId=session.m_nextId; plan.m_nets=nets;
    auto board=initial;
    int changes=0;
    for (const auto pass : options.passes) {
        int hits=0;
        const auto linesBefore=session.document().tracks.size(), holesBefore=board->vias.size();
        for (qsizetype net=0; net<nets.nets.size(); ++net) {
            if (!targets.contains(net)) continue;
            for (;;) {
                if (timer.elapsed()>8000) return fail(QStringLiteral("优化超时，整批未提交。"));
                Change change;
                if (pass==FinishPass::Loops || pass==FinishPass::Stubs || pass==FinishPass::TwoVias) {
                    const auto simple=pass==FinishPass::TwoVias ? removeViaPair(session,nets,net,options.spacing)
                        : pruneSimpleRoutes(session,nets,net,pass==FinishPass::Loops ? RoutePruneMode::Loops : RoutePruneMode::Stubs);
                    if (!simple.preview) break;
                    change.rows=simple.rows; change.lines=simple.replacements;
                } else {
                    const Context context(session.document(),*board,owner,options,net);
                    change=pass==FinishPass::MinimizeVias ? context.singleVia() : context.bend(pass==FinishPass::Corners);
                    if (change.rows.isEmpty()) break;
                }
                if (changes>=64) return fail(QStringLiteral("超过 64 个局部变换，请缩小范围。"));
                auto next=session;
                QString why;
                if (!next.editBlock(change.rows,next.revision(),BlockAction::Remove,{},1,&why)) return fail(why);
                if (!change.lines.isEmpty() && !next.appendRouting(next.revision(),change.lines,{},&why)) return fail(why);
                if (change.arc && !next.addArc(*change.arc,&why)) return fail(why);
                const auto candidate=next.snapshot();
                if (!candidate || candidate->pads.size()!=board->pads.size()) return fail(QStringLiteral("无法复核候选焊盘。"));
                auto checked=copperOwnership(*candidate,nets,{},&analysis);
                if (!checked.error.isEmpty()) return fail(checked.error);
                for (const auto id : targets) if (analysis.nets.at(id).state!=CopperNetState::Connected)
                    return fail(QStringLiteral("候选导致目标网不再明确连通，整批未提交。"));
                for (qsizetype i=0; i<board->pads.size(); ++i) {
                    const PrimitiveId id{PrimitiveKind::Pad,i};
                    if (owner.owner(id)!=checked.owner(id)) return fail(QStringLiteral("候选改变焊盘归属。"));
                }
                const auto copperIds=[](const StudioDocument& doc,const CopperOwnership& owners,const BoardDocument& snapshot) {
                    QHash<quint64,qsizetype> ids;
                    const auto offset=doc.perimeter().size();
                    for (qsizetype i=0; i<doc.tracks.size(); ++i)
                        ids.insert(doc.tracks[i].id,owners.owner({PrimitiveKind::Track,offset+i}));
                    qsizetype v=0;
                    for (const auto& hole : doc.holes) if (hole.via)
                        ids.insert(hole.id,owners.owner({PrimitiveKind::Via,v++}));
                    const auto first=snapshot.arcs.size()-doc.arcs.size();
                    for (qsizetype i=0; i<doc.arcs.size(); ++i)
                        ids.insert(doc.arcs[i].id,owners.owner({PrimitiveKind::Arc,first+i}));
                    return ids;
                };
                const auto oldIds=copperIds(session.document(),owner,*board);
                const auto newIds=copperIds(next.document(),checked,*candidate);
                for (auto it=newIds.cbegin(); it!=newIds.cend(); ++it) {
                    if (oldIds.value(it.key(),net)!=it.value()) return fail(QStringLiteral("修改导致残留线路脱网或新增图元归属不一致。"));
                }
                board=candidate; owner=std::move(checked); session=std::move(next);
                ++hits; ++changes;
            }
        }
        plan.m_report.append(QStringLiteral("%1：%2 次 · 线 %3→%4，孔 %5→%6，弧 %7").arg(finishPassName(pass)).arg(hits)
            .arg(linesBefore).arg(session.document().tracks.size()).arg(holesBefore).arg(board->vias.size()).arg(session.document().arcs.size()));
    }
    if (!changes || board->sourceBytes==plan.m_source) return fail(QStringLiteral("没有符合本轮条件的可优化图形。"));
    plan.m_candidate=session.document(); plan.m_nextId=session.m_nextId; plan.m_preview=board;
    return plan;
}

bool RouteOptimization::apply(StudioSession& session,const Netlist& nets,QString* error) const {
    if (!m_preview || m_revision!=session.revision() || m_firstId!=session.m_nextId || !sameNets(nets,m_nets)
        || m_source!=session.document().encode() || m_candidate.encode()!=m_preview->sourceBytes) {
        if (error) *error=QStringLiteral("板图、网表或优化候选已改变，请重新计算。");
        return false;
    }
    if (!session.commit(m_candidate,error,false,0,false)) return false;
    session.m_nextId=m_nextId;
    return true;
}
}

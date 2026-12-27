#include "geometry/StudioStack.h"
#include "geometry/StudioClearance.h"
#include "geometry/CopperConnectivity.h"
#include <QElapsedTimer>
#include <QSet>

namespace pt {
StringerPlan planStringers(StudioSession session,const Netlist& net,const PlaneConfig& config,
                           const SpacingRules& rules,int step,int width,int diameter,int drill) {
    const auto fail=[](const QString& error) { StringerPlan result; result.error=error; return result; };
    const auto before=session.snapshot();
    const auto& doc=session.document();
    if (!before || config.encode(*before,net).isEmpty()) return fail(QStringLiteral("请选择有效且不同的电源或地网络。"));
    if (step<10 || step>500 || width<8 || width>200 || drill<12 || diameter<drill+10 || diameter>400)
        return fail(QStringLiteral("需要步长 10–500、线宽 8–200、过孔孔径至少 12、外径不超过 400、单边孔环至少 5 mil。"));
    for (int gap : rules.gaps) if (gap<1 || gap>500) return fail(QStringLiteral("间距规则无效。"));
    if (config.gap<qMax(rules.minimum(CopperKind::Track,CopperKind::Via),rules.minimum(CopperKind::Track,CopperKind::Pad)))
        return fail(QStringLiteral("平面避空间距小于当前线孔或线盘间距。"));
    if (!doc.outline.isEmpty() || before->primitiveCount()>1024) return fail(QStringLiteral("贴片引出仅支持 1024 个图元以内的矩形板。"));
    for (const auto& zone : doc.zones) if (zone.layer==12) return fail(QStringLiteral("带禁布区的板不能直接采用连续内平面。"));
    const auto owners=copperOwnership(*before,net);
    if (!owners.error.isEmpty()) return fail(owners.error);
    const auto mapping=mapNetlist(net,before.get());
    if (!mapping.diagnostics.isEmpty()) return fail(mapping.diagnostics.first());
    QSet<qsizetype> through;
    for (qsizetype i=0;i<before->pads.size();++i) {
        const auto& p=before->pads[i];
        const auto n=owners.owner({PrimitiveKind::Pad,i});
        if (n<0) continue;
        if (!mapping.nets[n].uniquePads.contains(i)) return fail(QStringLiteral("已声明网络接入额外焊盘。"));
        if (p.layer==13 && p.drill>0) through.insert(owners.padGroups.value(i));
    }
    for (auto root : owners.viaGroups) through.insert(root);
    auto obstacles=copperShapes(*before);
    StringerPlan plan;
    QList<qsizetype> indices;
    int budget=1000000;
    QElapsedTimer timer; timer.start();
    for (qsizetype n=0; n<net.nets.size(); ++n) {
        const auto& name=net.nets[n].name;
        if (name!=config.power && name!=config.ground) continue;
        for (const auto pin : mapping.nets[n].uniquePads) {
            const auto& pad=before->pads[pin];
            const auto root=owners.padGroups.value(pin,-1);
            if (root<0) return fail(QStringLiteral("无法确认贴片铜组。"));
            if (through.contains(root)) continue;
            if (pad.drill || (pad.layer!=1 && pad.layer!=6) || pad.source.component<0 || pad.planeFlags!=0)
                return fail(QStringLiteral("引出目标必须是明确的顶底层无孔贴片。"));
            if (plan.vias.size()>=128) return fail(QStringLiteral("一次最多引出 128 组贴片。"));
            const auto label=before->components[pad.source.component].designator+'-'+pad.name;
            const auto start=pad.center.toPoint();
            bool placed=false;
            for (int distance=step; distance<=qMax(500,step*4) && !placed; distance+=step) {
                for (const auto delta : {QPoint(1,0),QPoint(0,1),QPoint(-1,0),QPoint(0,-1)}) {
                    if (timer.elapsed()>4000) return fail(QStringLiteral("贴片引出超时。"));
                    const auto end=start+delta*distance;
                    const auto radius=diameter/2.0;
                    if (doc.edgeClearance(start,end)<width/2.0+10 || doc.edgeClearance(end,end)<config.inset+config.gap+radius+1) continue;
                    const CopperShape track{CopperKind::Track,{},pad.layer,{start,end},width/2.0,false};
                    const CopperShape hole{CopperKind::Via,{},13,{end},radius,false};
                    bool clear=true;
                    for (const auto& shape : std::as_const(obstacles)) {
                        if (--budget<0) return fail(QStringLiteral("贴片引出超过间距比较预算。"));
                        if (copperGap(hole,shape)<rules.minimum(CopperKind::Via,shape.kind)
                            || (shape.id!=PrimitiveId{PrimitiveKind::Pad,pin} && copperGap(track,shape)<rules.minimum(CopperKind::Track,shape.kind))) {
                            clear=false; break;
                        }
                    }
                    if (!clear) continue;
                    plan.tracks.append({start,end,0,width,pad.layer});
                    plan.vias.append({end,diameter,drill,true,0});
                    plan.details.append(QStringLiteral("%1 · %2 · 层 %3 · (%4,%5) → (%6,%7) mil")
                        .arg(name,label).arg(pad.layer).arg(start.x()).arg(start.y()).arg(end.x()).arg(end.y()));
                    through.insert(root); indices.append(pin);
                    obstacles.append(track); obstacles.append(hole);
                    placed=true; break;
                }
            }
            if (!placed) return fail(QStringLiteral("未找到满足间距的贴片引出位置：%1。整批未提交。").arg(label));
        }
    }
    if (plan.tracks.isEmpty()) return fail(QStringLiteral("所选网络没有需要独立引出的贴片铜组。"));
    QString error;
    if (!session.appendRouting(session.revision(),plan.tracks,plan.vias,&error)) return fail(error);
    plan.preview=session.snapshot();
    if (!plan.preview || plan.preview->pads.size()!=before->pads.size()) return fail(QStringLiteral("引出后焊盘重读失败。"));
    const auto after=copperOwnership(*plan.preview,net);
    if (!after.error.isEmpty()) return fail(after.error);
    for (qsizetype i=0;i<indices.size();++i) {
        const auto via=before->vias.size()+i;
        if (after.padGroups.value(indices[i],-1)!=after.viaGroups.value(via,-2)
            || after.owner({PrimitiveKind::Via,via})!=owners.owner({PrimitiveKind::Pad,indices[i]}))
            return fail(QStringLiteral("引出孔未接入指定引脚铜组。"));
    }
    const auto stack=buildPlaneStack(session.document(),*plan.preview,net,config);
    if (!stack.error.isEmpty()) return fail(stack.error);
    plan.profile=config.encode(*plan.preview,net);
    return plan;
}
}

#include "geometry/StudioClearance.h"
#include "geometry/CopperConnectivity.h"
#include "geometry/PrimitiveHit.h"
#include "application/StudioBoard.h"
#include <QElapsedTimer>
#include <QLineF>
#include <QSet>
#include <utility>
#include <limits>

namespace pt {

int SpacingRules::minimum(CopperKind a, CopperKind b) const {
    const auto low = int(qMin(a,b)), high = int(qMax(a,b));
    return gaps.at(high*(high+1)/2 + low);
}
QStringList SpacingRules::labels() {
    return {QStringLiteral("线线"),QStringLiteral("线孔"),QStringLiteral("孔孔"),
            QStringLiteral("线盘"),QStringLiteral("孔盘"),QStringLiteral("盘盘")};
}
QRectF CopperShape::bounds() const {
    return core.boundingRect().adjusted(-radius,-radius,radius,radius);
}
namespace {
QPolygonF box(QRectF r) {
    if (r.width() == 0 && r.height() == 0) return {r.center()};
    if (r.width() == 0 || r.height() == 0) return {r.topLeft(),r.bottomRight()};
    return {r.topLeft(),r.topRight(),r.bottomRight(),r.bottomLeft()};
}
QString label(const CopperShape& shape) {
    const auto p = shape.core.constFirst();
    return QStringLiteral("%1%2 层%3 (%4,%5)")
        .arg(QStringList{"FT","FP","FV","FA","FF","FS"}.at(int(shape.id.kind)))
        .arg(shape.id.index+1).arg(shape.layer).arg(p.x()).arg(p.y());
}
}
QList<CopperShape> copperShapes(const BoardDocument& board) {
    QList<CopperShape> shapes;
    for (qsizetype i=0; i<board.tracks.size(); ++i) {
        const auto& t = board.tracks.at(i);
        if (signalLayer(t.layer)) shapes.append({CopperKind::Track,{PrimitiveKind::Track,i},t.layer,{t.start,t.end},t.width/2.0,false});
    }
    for (qsizetype i=0; i<board.vias.size(); ++i) {
        const auto& v = board.vias.at(i);
        shapes.append({CopperKind::Via,{PrimitiveKind::Via,i},13,{v.center},v.diameter/2.0,false});
    }
    for (qsizetype i=0; i<board.pads.size(); ++i) {
        const auto& p = board.pads.at(i);
        const QPointF half(p.width/2.0,p.height/2.0);
        const auto r = padRadius(p);
        const QRectF b(p.center-half,p.center+half);
        auto vertices = box(b.adjusted(r,r,-r,-r));
        if (p.shape == 3) {
            const auto x=p.width*bevelFraction, y=p.height*bevelFraction;
            vertices = QPolygonF{{b.left()+x,b.top()},{b.right()-x,b.top()},{b.right(),b.top()+y},{b.right(),b.bottom()-y},
                {b.right()-x,b.bottom()},{b.left()+x,b.bottom()},{b.left(),b.bottom()-y},{b.left(),b.top()+y}};
        }
        shapes.append({CopperKind::Pad,{PrimitiveKind::Pad,i},p.layer,vertices,r,p.shape>=3});
    }
    for (qsizetype i=0; i<board.fills.size(); ++i) {
        const auto& f = board.fills.at(i);
        if (signalLayer(f.layer)) shapes.append({CopperKind::Track,{PrimitiveKind::Fill,i},f.layer,box(f.rectangle),0,false});
    }
    for (qsizetype i=0; i<board.arcs.size(); ++i) {
        const auto& a = board.arcs.at(i);
        if (!signalLayer(a.layer) && a.layer!=13) continue;
        StudioArc arc{a.center.toPoint(),a.radius,a.quadrants,a.width,a.layer};
        shapes.append({CopperKind::Track,{PrimitiveKind::Arc,i},a.layer,box(arc.bounds()),0,true});
    }
    for (qsizetype i=0; i<board.texts.size(); ++i) {
        const auto& t=board.texts.at(i);
        if (!signalLayer(t.layer)) continue;
        StudioText text{t.position.toPoint(),t.value,t.height,t.direction,t.stroke,t.layer,t.mirrored};
        shapes.append({CopperKind::Track,{PrimitiveKind::Text,i},t.layer,box(text.bounds()),0,true});
    }
    return shapes;
}

double copperGap(const CopperShape& a, const CopperShape& b) {
    if (a.layer != b.layer && a.layer != 13 && b.layer != 13) return std::numeric_limits<double>::infinity();
    const auto& p = a.core;
    const auto& q = b.core;
    if ((p.size()>2 && p.containsPoint(q.first(),Qt::OddEvenFill)) || (q.size()>2 && q.containsPoint(p.first(),Qt::OddEvenFill))) return 0;
    double distance = std::numeric_limits<double>::infinity();
    const auto count = [](qsizetype n) { return n <= 2 ? qsizetype(1) : n; };
    for (qsizetype i=0; i<count(p.size()); ++i) {
        const auto u=p.at(i), v=p.at((i+1)%p.size());
        for (qsizetype j=0; j<count(q.size()); ++j) {
            const auto x=q.at(j), y=q.at((j+1)%q.size());
            if (QLineF(u,v).intersects(QLineF(x,y)) == QLineF::BoundedIntersection) return 0;
            distance = std::min({distance,segmentDistance(u,x,y),segmentDistance(v,x,y),segmentDistance(x,u,v),segmentDistance(y,u,v)});
        }
    }
    return qMax(0.0,distance-a.radius-b.radius);
}

namespace {
struct NetReview {
    const Netlist& net;
    const CopperOwnership& ownership;
    int other = 0, same = 0, unknown = 0;
    QStringList messages;
    void compare(const CopperShape& a,const CopperShape& b,double gap,int limit) {
        if (!ownership.error.isEmpty()) return;
        const auto u = ownership.owner(a.id), v = ownership.owner(b.id);
        if (u < 0 || v < 0 || a.envelope || b.envelope) { ++unknown; return; }
        if (u == v) { ++same; return; }
        if (++other <= 200) messages.append(QStringLiteral("异网净距：%1 / %2，%3 与 %4：%5 < %6 mil")
            .arg(net.nets.at(u).name,net.nets.at(v).name,label(a),label(b),QString::number(gap,'f',3),QString::number(limit)));
    }
    QStringList report(const BoardDocument& board, const NetlistMapping& mapping, bool complete) const {
        QStringList lines{QStringLiteral("逐网 DRC · 六信号层模型（不含独立地层和电源层）")};
        if (!ownership.error.isEmpty()) {
            lines << QStringLiteral("无法可靠划分子网及间距归属：") + ownership.error;
            return lines;
        }
        QSet<qsizetype> declared;
        int count = 0;
        for (const auto& n : mapping.nets) {
            QMap<qsizetype,QStringList> groups;
            for (const auto& pin : n.nodes) {
                const auto id = pin.pads.first();
                declared.insert(id);
                groups[ownership.padGroups.value(id)].append(pin.token);
            }
            if (groups.size() < 2) continue;
            int index = 0;
            for (const auto& group : std::as_const(groups)) {
                if (++count > 200) continue;
                lines << QStringLiteral("网络 %1 · 子网 %2/%3：%4").arg(n.name,QString::number(++index),QString::number(groups.size()),
                    group.mid(0,30).join(QStringLiteral("、")) + (group.size() > 30 ? QStringLiteral("…") : QString()));
            }
        }
        if (count > 200) lines << QStringLiteral("共 %1 个分离子网，仅显示前 200 个。").arg(count);
        int extra = 0;
        for (qsizetype i = 0; i < board.pads.size(); ++i) {
            if (declared.contains(i)) continue;
            const auto owner = ownership.owner({PrimitiveKind::Pad,i});
            if (owner < 0 || ++extra > 200) continue;
            const auto& p = board.pads.at(i);
            const auto name = p.source.component < 0 ? QStringLiteral("自由焊盘 #%1").arg(i+1)
                : board.components.at(p.source.component).designator + '-' + p.name;
            lines << QStringLiteral("额外焊盘：%1 接入网络 %2，未在 NET 声明。").arg(name,net.nets.at(owner).name);
        }
        lines << QStringLiteral("未声明接入焊盘 %1 个；异网净距不足 %2 对，同网近距或接触 %3 对，归属或几何待核 %4 对。各类明细最多 200 项。")
            .arg(extra).arg(other).arg(same).arg(unknown);
        if (!complete) lines << QStringLiteral("间距比较未完成，以上仅为已检查部分。");
        lines << messages;
        return lines;
    }
};

SpacingReport checkSpacing(const BoardDocument& board, const SpacingRules& rules, int budget, NetReview* review) {
    SpacingReport result;
    QElapsedTimer timer; timer.start();
    struct Entry { CopperShape shape; QRectF bounds; };
    QList<Entry> entries;
    for (const auto& s : copperShapes(board)) entries.append({s,s.bounds()});
    std::stable_sort(entries.begin(),entries.end(),[](const Entry& a,const Entry& b){return a.bounds.left()<b.bounds.left();});
    const auto maxGap = *std::max_element(rules.gaps.begin(),rules.gaps.end());
    for (qsizetype i=0; i<entries.size(); ++i) {
        const auto& a = entries.at(i);
        for (qsizetype j=i+1; j<entries.size(); ++j) {
            const auto& b = entries.at(j);
            if (b.bounds.left() > a.bounds.right()+maxGap) break;
            if (result.compared >= budget || timer.elapsed() > 1000) { result.complete=false; return result; }
            ++result.compared;
            const auto limit = rules.minimum(a.shape.kind,b.shape.kind);
            if (a.bounds.bottom()+limit < b.bounds.top() || b.bounds.bottom()+limit < a.bounds.top()) continue;
            const double gap = copperGap(a.shape,b.shape);
            if (gap >= limit) continue;
            if (review) review->compare(a.shape,b.shape,gap,limit);
            auto* lines = &result.warnings;
            if (a.shape.envelope || b.shape.envelope) { ++result.uncertain; lines = &result.estimates; }
            else if (gap <= 0) { ++result.contacts; lines = &result.touches; }
            else ++result.violations;
            if (lines->size()<200) lines->append(QStringLiteral("%1 与 %2：%3 < %4 mil")
                .arg(label(a.shape),label(b.shape)).arg(gap,0,'f',3).arg(limit));
        }
    }
    return result;
}
}

SpacingReport inspectSpacing(const BoardDocument& board, const SpacingRules& rules, int budget) {
    return checkSpacing(board,rules,budget,nullptr);
}

QString designReportText(const StudioDocument& doc, const BoardDocument& board, const Netlist* net, const SpacingRules& rules) {
    QStringList lines;
    lines << QStringLiteral("独立画板设计检查 · 修订 %1 · %2 × %3 mil").arg(board.workingRevision).arg(doc.width).arg(doc.height)
          << QStringLiteral("PCB 快照 SHA-256：") + board.sha256
          << QStringLiteral("检查仅覆盖下列模型，不能作为制造放行或断短路证明。")
          << QStringLiteral("\n几何下限 (mil)：线宽 8、孔径 12、单边孔环 5、板边距 10、孔壁间距 10。");
    const auto basic = doc.inspect();
    lines << QStringLiteral("几何告警 %1 项（最多列 200 项）").arg(basic.violations) << basic.findings;
    QStringList settings;
    const auto labels = SpacingRules::labels();
    for (int i=0; i<6; ++i) settings << labels.at(i) + QString::number(rules.gaps[i]);
    CopperAnalysis analysis;
    CopperOwnership ownership;
    std::optional<NetReview> review;
    if (net) {
        ownership = copperOwnership(board,*net,{},&analysis);
        review.emplace(NetReview{*net,ownership});
    }
    const auto spacing = checkSpacing(board,rules,250000,review ? &*review : nullptr);
    lines << QStringLiteral("\n铜间距下限 (mil)：") + settings.join(QStringLiteral("、"))
          << QStringLiteral("孔为过孔铜外缘，盘为焊盘铜外缘。零距接触单列，不自动豁免同网。")
          << spacing.text();
    if (!net) {
        lines << QStringLiteral("\n未载入网表，未检查网络连通及跨网接触。");
    } else {
        lines << QStringLiteral("\n网表 SHA-256：") + net->sha256;
        const auto mapping = mapNetlist(*net,&board);
        lines << QStringLiteral("唯一映射 %1，缺失 %2，歧义 %3，冲突 %4，重复 %5。")
            .arg(mapping.resolved).arg(mapping.missing).arg(mapping.ambiguous).arg(mapping.conflicting).arg(mapping.duplicates);
        lines << mapping.diagnostics.mid(0,200);
        if (mapping.diagnostics.size() > 200) lines << QStringLiteral("映射诊断只列前 200 项。");
        int issues = 0;
        for (const auto& n : mapping.nets) {
            for (const auto& pin : n.nodes) {
                if (pin.pads.size() == 1 && !pin.ambiguous && !pin.conflicting) continue;
                if (++issues <= 200) lines << n.name + " / " + pin.token + " : " + pin.status;
            }
        }
        if (issues > 200) lines << QStringLiteral("节点诊断只列前 200 项。");
        lines << review->report(board,mapping,spacing.complete);
        lines << copperAnalysisText(analysis);
    }
    return lines.join('\n') + '\n';
}

QString SpacingReport::text() const {
    QStringList rows;
    if (!complete) rows << QStringLiteral("检查未完成：已达时间或比较次数上限，结果不可判为通过。");
    rows << QStringLiteral("净间距不足 %1 对 · 接触 %2 对 · 近似待核 %3 对（每类最多列 200 对）").arg(violations).arg(contacts).arg(uncertain);
    if (violations) rows << QStringLiteral("正间距小于下限：") << warnings;
    if (contacts) rows << QStringLiteral("相切或重叠，需按网络区分连接与短路：") << touches;
    if (uncertain) rows << QStringLiteral("近似轮廓或包围框，需人工核对：") << estimates;
    return rows.join('\n');
}
}

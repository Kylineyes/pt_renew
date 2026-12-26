#include "geometry/StudioPlane.h"
#include "geometry/CopperConnectivity.h"
#include <QElapsedTimer>
#include <algorithm>
#include <cmath>
#include <utility>

namespace pt {
PlaneResult externalPlanePlan(const StudioSession& session, const Netlist* netlist, const PlaneOptions& options) {
    const auto fail = [](const QString& reason) { PlaneResult r; r.error = reason; return r; };
    const auto& doc = session.document();
    const auto area = options.area;
    const int layer = options.layer, step = options.grid, width = options.width;
    if (!signalLayer(layer) || step < 10 || step > 1000 || width < 8 || width > 200
        || !area.isValid() || !QRectF(0,0,doc.width,doc.height).contains(area))
        return fail(QStringLiteral("请核对框选范围、信号层、网格（10–1000）和线宽（8–200 mil）。"));
    for (const auto gap : options.spacing.gaps) if (gap < 1 || gap > 500) return fail(QStringLiteral("铜间距规则无效。"));
    if (options.net < -1 || (options.net >= 0 && (!netlist || options.net >= netlist->nets.size())))
        return fail(QStringLiteral("所选网络无效。"));
    const auto before = session.snapshot();
    if (!before) return fail(QStringLiteral("不能生成铺铜前快照。"));
    const Netlist empty;
    const auto& nets = netlist ? *netlist : empty;
    const auto owners = copperOwnership(*before,nets);
    if (!owners.error.isEmpty()) return fail(owners.error);
    const double radius = width / 2.0;
    const auto inside = area.adjusted(radius,radius,-radius,-radius);
    if (!inside.isValid()) return fail(QStringLiteral("区域比线宽小。"));
    QList<int> xs, ys;
    for (int x = int(std::ceil(inside.left()/step))*step; x <= inside.right(); x += step) xs.append(x);
    for (int y = int(std::ceil(inside.top()/step))*step; y <= inside.bottom(); y += step) ys.append(y);
    PlaneResult result;
    if (options.net >= 0) {
        const auto mapped = mapNetlist(nets,before.get());
        for (const auto index : mapped.nets.at(options.net).uniquePads) {
            const auto& pad = before->pads.at(index);
            if ((pad.layer != layer && pad.layer != 13) || !inside.contains(pad.center)) continue;
            xs.append(pad.center.toPoint().x());
            ys.append(pad.center.toPoint().y());
            ++result.anchors;
        }
        if (!result.anchors) return fail(QStringLiteral("范围内没有所选网络在本层可接入的引脚中心。"));
    }
    for (auto* axis : {&xs,&ys}) {
        std::sort(axis->begin(),axis->end());
        axis->erase(std::unique(axis->begin(),axis->end()),axis->end());
    }
    if (xs.size() < 2 || ys.size() < 2) return fail(QStringLiteral("框内网格不足两行两列，请减小间距。"));
    if (xs.size()*ys.size() > 40000) return fail(QStringLiteral("网格交点超过 40000，请增大间距或缩小范围。"));
    QList<CopperShape> obstacles;
    for (const auto& shape : copperShapes(*before)) {
        if (shape.layer != layer && shape.layer != 13) continue;
        if (options.net >= 0 && owners.owner(shape.id) == options.net) continue;
        obstacles.append(shape);
    }
    for (const auto& zone : doc.zones) if (zone.layer == 12) {
        const QRectF box(zone.low,zone.high);
        obstacles.append({CopperKind::Track,{},13,{box.topLeft(),box.topRight(),box.bottomRight(),box.bottomLeft()},0,false});
    }
    int budget = 4000000;
    QElapsedTimer timer;
    timer.start();
    const auto clear = [&](QPoint a, QPoint b) {
        if (doc.edgeClearance(a,b) < radius + 10) return false;
        const CopperShape line{CopperKind::Track,{},layer,{a,b},radius,false};
        const auto bounds = line.bounds();
        for (const auto& obstacle : std::as_const(obstacles)) {
            if (--budget < 0) return false;
            const auto gap = options.spacing.minimum(CopperKind::Track,obstacle.kind);
            if (!bounds.adjusted(-gap,-gap,gap,gap).intersects(obstacle.bounds())) continue;
            if (copperGap(line,obstacle) < gap) return false;
        }
        return true;
    };
    for (const bool horizontal : {true,false}) {
        const auto& rows = horizontal ? ys : xs;
        const auto& along = horizontal ? xs : ys;
        for (const auto row : rows) {
            const auto point = [&](int v) { return horizontal ? QPoint(v,row) : QPoint(row,v); };
            std::optional<QPoint> start;
            for (qsizetype i = 1; i < along.size(); ++i) {
                const auto a = point(along.at(i-1)), b = point(along.at(i));
                const bool open = clear(a,b);
                if (budget < 0 || timer.elapsed() > 4000) return fail(QStringLiteral("铺铜搜索超出预算，请缩小范围。"));
                if (open && !start) start = a;
                if (start && (!open || i+1 == along.size())) {
                    result.tracks.append({*start,open ? b : a,0,width,layer});
                    start.reset();
                    if (result.tracks.size() + doc.tracks.size() > 4096) return fail(QStringLiteral("候选超出走线容量。"));
                }
            }
        }
    }
    if (result.tracks.isEmpty()) return fail(QStringLiteral("没有满足板边、禁布和间距要求的网格线。"));
    // 自由 FT 位于板框之后、所有 COMP 成员之前，不能用整个快照的走线数作偏移。
    const auto first = doc.perimeter().size() + doc.tracks.size();
    for (int pass = 0; pass < 2; ++pass) {
        auto copy = session;
        QString error;
        if (!copy.appendRouting(session.revision(),result.tracks,{},&error)) return fail(error);
        result.preview = copy.snapshot();
        if (!result.preview) return fail(QStringLiteral("铺铜候选重读失败。"));
        const auto check = copperOwnership(*result.preview,nets);
        if (!check.error.isEmpty()) return fail(check.error);
        QList<StudioItem> kept;
        for (qsizetype i = 0; i < result.tracks.size(); ++i) {
            const PrimitiveId id{PrimitiveKind::Track,first+i};
            if (!check.owners.contains({id.kind,id.index})) return fail(QStringLiteral("候选线未完整纳入铜分析。"));
            const auto owner = check.owner(id);
            if (owner == options.net) kept.append(result.tracks.at(i));
            else if (owner >= 0) return fail(QStringLiteral("铺铜碰到其他网络。"));
        }
        if (kept.isEmpty()) return fail(QStringLiteral("网格未能可靠接入目标网络。"));
        if (kept.size() == result.tracks.size()) return result;
        result.removed += result.tracks.size()-kept.size();
        result.tracks = std::move(kept);
    }
    return fail(QStringLiteral("去除孤岛后网络归属仍不确定。"));
}
}

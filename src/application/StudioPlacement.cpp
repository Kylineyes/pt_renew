#include "application/StudioPlacement.h"
#include "application/NetlistMapping.h"
#include <algorithm>

namespace pt {
namespace {
QString checkBoard(const StudioDocument& doc, int gap) {
    if (doc.parts.isEmpty() || doc.parts.size() > 64 || doc.itemCount() != doc.parts.size() || !doc.outline.isEmpty())
        return QStringLiteral("仅支持有 1–64 个元件、无自由图元和布线的矩形板。");
    if (gap < 1 || gap > 1000) return QStringLiteral("外框间距须为 1–1000 mil。");
    return {};
}

bool fits(const StudioDocument& doc, const QList<QRectF>& boxes, qsizetype index, int gap) {
    const auto box = boxes.at(index);
    if (!QRectF(0,0,doc.width,doc.height).contains(box)) return false;
    const auto expanded = box.adjusted(-gap,-gap,gap,gap);
    for (qsizetype i = 0; i < boxes.size(); ++i)
        if (i != index && expanded.intersects(boxes.at(i))) return false;
    return true;
}
}

bool StudioSession::repositionParts(quint64 revision, const QList<QPoint>& targets, int gap, QString* error) {
    const auto fail = [&](const QString& reason) { if (error) *error = reason; return false; };
    if (revision != m_revision || targets.size() != m_document.parts.size()) return fail(QStringLiteral("位置预览已失效。"));
    if (const auto reason = checkBoard(m_document,gap); !reason.isEmpty()) return fail(reason);
    auto next = m_document;
    QList<QRectF> boxes;
    bool changed = false;
    for (qsizetype i = 0; i < targets.size(); ++i) {
        const auto target = targets.at(i);
        if (target.x() < 0 || target.y() < 0 || target.x() > next.width || target.y() > next.height)
            return fail(QStringLiteral("元件锚点超出板框。"));
        changed |= next.parts.at(i).origin != target;
        next.parts[i].origin = target;
        boxes.append(next.itemBounds(i));
    }
    if (!changed) return fail(QStringLiteral("没有需要移动的元件。"));
    for (qsizetype i = 0; i < boxes.size(); ++i)
        if (!fits(next,boxes,i,gap)) return fail(QStringLiteral("元件越界或外框间距不足：") + next.parts.at(i).designator());
    return commit(std::move(next),error);
}

PlacementPlan alignPlacement(const StudioSession& session, int grid, int gap) {
    PlacementPlan result;
    if (grid < 1 || grid > 1000) {
        result.error = QStringLiteral("对齐网格须为 1–1000 mil。");
        return result;
    }
    const auto align = [grid](int v) { return ((v + grid/2) / grid) * grid; };
    for (const auto& part : session.document().parts) {
        const auto p = part.origin;
        result.targets.append(session.partLocked(part.number) ? p : QPoint(align(p.x()),align(p.y())));
    }
    auto copy = session;
    if (!copy.repositionParts(session.revision(),result.targets,gap,&result.error)) {
        result.targets.clear();
        return result;
    }
    result.preview = copy.snapshot();
    if (!result.preview) result.error = QStringLiteral("对齐候选无法重读。");
    return result;
}

PlacementPlan optimizePlacement(const StudioSession& session, const Netlist& netlist, int gap) {
    const auto fail = [](const QString& reason) { PlacementPlan result; result.error = reason; return result; };
    const auto& doc = session.document();
    if (const auto reason = checkBoard(doc,gap); !reason.isEmpty()) return fail(reason);
    const auto board = session.snapshot();
    if (!board || netlist.nets.isEmpty() || netlist.nets.size() > 256) return fail(QStringLiteral("需要有效板图和 1–256 个网络。"));
    const auto mapping = mapNetlist(netlist, board.get());
    if (mapping.missing || mapping.ambiguous || mapping.conflicting || mapping.duplicates || !mapping.diagnostics.isEmpty()
        || mapping.resolved > 512) return fail(QStringLiteral("要求网表声明一致、引脚唯一且完整，最多 512 个节点。"));
    struct Terminal { qsizetype part; QPoint offset; };
    QList<QList<Terminal>> nets;
    for (const auto& net : mapping.nets) {
        if (net.uniquePads.size() < 2) return fail(QStringLiteral("网络有效引脚不足：") + net.name);
        auto& pins = nets.emplaceBack();
        for (const auto index : net.uniquePads) {
            const auto& pad = board->pads.at(index);
            const auto owner = pad.source.component;
            if (owner < 0 || owner >= doc.parts.size() || board->components.at(owner).designator != doc.parts.at(owner).designator())
                return fail(QStringLiteral("元件快照与引脚归属不一致。"));
            pins.append({owner,pad.center.toPoint() - doc.parts.at(owner).origin});
        }
    }
    PlacementPlan result;
    QList<QRectF> boxes, local;
    QList<qsizetype> free;
    for (qsizetype i = 0; i < doc.parts.size(); ++i) {
        const auto& part = doc.parts.at(i);
        result.targets.append(part.origin);
        boxes.append(doc.itemBounds(i));
        local.append(boxes.last().translated(-part.origin));
        if (!session.partLocked(part.number)) free.append(i);
    }
    const auto score = [&] {
        qint64 total = 0;
        for (const auto& net : std::as_const(nets)) {
            int x0 = doc.width, x1 = 0, y0 = doc.height, y1 = 0;
            for (const auto& pin : net) {
                const auto p = result.targets.at(pin.part) + pin.offset;
                x0 = qMin(x0,p.x()); x1 = qMax(x1,p.x());
                y0 = qMin(y0,p.y()); y1 = qMax(y1,p.y());
            }
            total += (x1-x0) + (y1-y0);
        }
        return total;
    };
    const auto exchange = [&](qsizetype a, qsizetype b) {
        result.targets.swapItemsAt(a,b);
        for (auto index : {a,b}) boxes[index] = local.at(index).translated(result.targets.at(index));
    };
    result.beforeMil = result.afterMil = score();
    for (int round = 0; round < 12; ++round) {
        auto best = result.afterMil;
        qsizetype left = -1, right = -1;
        for (qsizetype i = 0; i < free.size(); ++i) for (qsizetype j = i+1; j < free.size(); ++j) {
            const auto a = free.at(i), b = free.at(j);
            exchange(a,b);
            if (fits(doc,boxes,a,gap) && fits(doc,boxes,b,gap)) {
                const auto value = score();
                if (value < best) { best = value; left = a; right = b; }
            }
            exchange(a,b);
        }
        if (left < 0) break;
        exchange(left,right);
        result.afterMil = best;
        ++result.swaps;
    }
    if (!result.swaps) return fail(QStringLiteral("可交换位置中没有找到缩短估算长度的方案。"));
    auto copy = session;
    QString error;
    if (!copy.repositionParts(session.revision(),result.targets,gap,&error)) return fail(error);
    result.preview = copy.snapshot();
    if (!result.preview) return fail(QStringLiteral("候选重读失败。"));
    return result;
}
}

#include "application/StudioPlacement.h"
#include "application/NetlistMapping.h"
#include <algorithm>
#include <cmath>
#include <QSet>

namespace pt {
namespace {
QString checkBoard(const StudioDocument& doc, int gap, bool allowObstacles) {
    if (doc.parts.isEmpty() || doc.parts.size()>64) return QStringLiteral("排件需要 1–64 个元件。");
    if (!allowObstacles && (doc.itemCount()!=doc.parts.size() || !doc.outline.isEmpty()))
        return QStringLiteral("交换和对齐只支持仅有元件的矩形板。请改用网格空位搜索。");
    if (doc.itemCount()>256) return QStringLiteral("空位搜索最多处理 256 个元件和自由图元。");
    if (gap < 1 || gap > 1000) return QStringLiteral("外框间距须为 1–1000 mil。");
    return {};
}

QList<QRectF> placementBoxes(const StudioDocument& doc) {
    QList<QRectF> boxes;
    const auto first=doc.tracks.size()+doc.holes.size();
    for (qsizetype i=0; i<doc.parts.size(); ++i) boxes.append(doc.itemBounds(first+i));
    for (qsizetype i=0; i<doc.itemCount(); ++i)
        if (i<first || i>=first+doc.parts.size()) boxes.append(doc.itemBounds(i));
    return boxes;
}

bool fits(const StudioDocument& doc, const QList<QRectF>& boxes, qsizetype index, int gap) {
    const auto box = boxes.at(index);
    if (!QRectF(0,0,doc.width,doc.height).contains(box)) return false;
    const auto expanded = box.adjusted(-gap,-gap,gap,gap);
    for (qsizetype i = 0; i < boxes.size(); ++i)
        if (i != index && expanded.intersects(boxes.at(i))) return false;
    return doc.outline.isEmpty() || doc.edgeClearance(box)>0;
}
}

bool StudioSession::repositionParts(quint64 revision, const QList<QPoint>& targets, int gap, QString* error,
                                    const QList<int>& turns) {
    const auto fail = [&](const QString& reason) { if (error) *error = reason; return false; };
    if (revision != m_revision || targets.size() != m_document.parts.size()) return fail(QStringLiteral("位置预览已失效。"));
    if (const auto reason = checkBoard(m_document,gap,true); !reason.isEmpty()) return fail(reason);
    if (!turns.isEmpty() && turns.size()!=targets.size()) return fail(QStringLiteral("排件角度数量不符。"));
    const auto before=placementBoxes(m_document);
    const bool constrained=m_document.itemCount()!=m_document.parts.size() || !m_document.outline.isEmpty();
    auto next = m_document;
    bool changed = false;
    for (qsizetype i = 0; i < targets.size(); ++i) {
        const auto target = targets.at(i);
        if (target.x() < 0 || target.y() < 0 || target.x() > next.width || target.y() > next.height)
            return fail(QStringLiteral("元件锚点超出板框。"));
        const int angle=turns.isEmpty() ? next.parts.at(i).turns : turns.at(i);
        if (angle<0 || angle>3) return fail(QStringLiteral("排件角度须为四分之一圈的整数倍。"));
        if (target==next.parts.at(i).origin && angle==next.parts.at(i).turns) continue;
        if (constrained && !fits(m_document,before,i,1)) return fail(QStringLiteral("原位置可能与现有图元接触，不能移走：")+next.parts.at(i).designator());
        changed=true;
        next.parts[i].origin = target;
        next.parts[i].turns = angle;
    }
    if (!changed) return fail(QStringLiteral("没有需要移动的元件。"));
    const auto boxes=placementBoxes(next);
    for (qsizetype i = 0; i < targets.size(); ++i) {
        if (constrained && targets.at(i)==m_document.parts.at(i).origin && next.parts.at(i).turns==m_document.parts.at(i).turns) continue;
        if (!fits(next,boxes,i,gap)) return fail(QStringLiteral("元件越界或外框间距不足：") + next.parts.at(i).designator());
    }
    return commit(std::move(next),error,false);
}

PlacementPlan alignPlacement(const StudioSession& session, int grid, int gap) {
    PlacementPlan result;
    if (grid < 1 || grid > 1000) {
        result.error = QStringLiteral("对齐网格须为 1–1000 mil。");
        return result;
    }
    result.error=checkBoard(session.document(),gap,false);
    if (!result.error.isEmpty()) return result;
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

PlacementPlan optimizePlacement(const StudioSession& session, const Netlist& netlist, int gap, int searchGrid, bool tryRotations) {
    const auto fail = [](const QString& reason) { PlacementPlan result; result.error = reason; return result; };
    const auto& doc = session.document();
    if (const auto reason = checkBoard(doc,gap,searchGrid>0); !reason.isEmpty()) return fail(reason);
    if (searchGrid<0 || searchGrid>1000 || (tryRotations && !searchGrid)) return fail(QStringLiteral("空位搜索网格须为 1–1000 mil。"));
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
    auto boxes=placementBoxes(doc);
    QList<QRectF> local;
    const bool constrained=doc.itemCount()!=doc.parts.size() || !doc.outline.isEmpty();
    QList<qsizetype> free;
    for (qsizetype i = 0; i < doc.parts.size(); ++i) {
        const auto& part = doc.parts.at(i);
        result.targets.append(part.origin);
        if (tryRotations) result.turns.append(part.turns);
        local.append(boxes.at(i).translated(-part.origin));
        if (session.partLocked(part.number)) continue;
        if (constrained && !fits(doc,boxes,i,1)) result.protectedParts.append(part.designator());
        else free.append(i);
    }
    if (free.isEmpty() && !result.protectedParts.isEmpty())
        return fail(QStringLiteral("没有可移动元件。已保护可能与其它图元接触的元件：")+result.protectedParts.join(QStringLiteral("、")));
    const auto pinPosition=[&](const Terminal& pin) {
        auto offset=pin.offset;
        if (tryRotations) {
            const auto turn=(result.turns.at(pin.part)+4-doc.parts.at(pin.part).turns)%4;
            for (int j=0;j<turn;++j) offset=QPoint(-offset.y(),offset.x());
        }
        return result.targets.at(pin.part)+offset;
    };
    const auto score = [&] {
        qint64 total = 0;
        for (const auto& net : std::as_const(nets)) {
            const auto start=pinPosition(net.first());
            int x0=start.x(),x1=x0,y0=start.y(),y1=y0;
            for (const auto& pin : net) {
                const auto p=pinPosition(pin);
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
    if (searchGrid) {
        struct Choice { int position; qint64 delta; };
        const auto axisChoices=[&](qsizetype index,bool horizontal,qint64 base) {
            const auto original=result.targets.at(index);
            const auto& shape=local.at(index);
            const auto extent=horizontal ? doc.width : doc.height;
            const auto low=horizontal ? shape.left() : shape.top();
            const auto high=horizontal ? shape.right() : shape.bottom();
            const int first=qMax(0,int(std::ceil(-low/searchGrid)));
            const int last=qMin(extent/searchGrid,int(std::floor((extent-high)/searchGrid)));
            QList<Choice> choices;
            if (first>last) return choices;
            const auto cost=[&](int step) {
                auto point=original;
                if (horizontal) point.setX(step*searchGrid);
                else point.setY(step*searchGrid);
                result.targets[index]=point;
                return score()-base;
            };
            // 固定其它元件后，网络包围框半周长是 X、Y 两个离散凸函数之和。
            int a=first,b=last;
            while (a<b) {
                const int mid=(a+b)/2;
                if (cost(mid)<=cost(mid+1)) b=mid;
                else a=mid+1;
            }
            QSet<int> steps{a};
            // 每个无碰撞区间的最优点在无约束极小值或某个避让边界上。
            for (qsizetype i=0; i<boxes.size(); ++i) if (i!=index) {
                const auto& obstacle=boxes.at(i);
                const auto left=horizontal ? obstacle.left() : obstacle.top();
                const auto right=horizontal ? obstacle.right() : obstacle.bottom();
                steps.insert(int(std::floor((left-gap-high)/searchGrid)));
                steps.insert(int(std::ceil((right+gap-low)/searchGrid)));
            }
            for (const auto vertex : doc.outline) {
                const int edge=horizontal ? vertex.x() : vertex.y();
                steps.insert(int(std::floor((edge-low)/searchGrid))+1);
                steps.insert(int(std::ceil((edge-high)/searchGrid))-1);
            }
            for (const auto step : std::as_const(steps)) if (step>=first && step<=last)
                choices.append({step*searchGrid,cost(step)});
            result.targets[index]=original;
            std::sort(choices.begin(),choices.end(),[](const Choice& x,const Choice& y) {
                return x.delta!=y.delta ? x.delta<y.delta : x.position<y.position;
            });
            return choices;
        };
        int budget=250000;
        for (int pass=0; pass<8; ++pass) {
            const auto start=result.afterMil;
            for (const auto index : std::as_const(free)) {
                auto best=result.afterMil;
                auto chosen=result.targets.at(index);
                auto bestBox=local.at(index);
                const int initial=tryRotations ? result.turns.at(index) : doc.parts.at(index).turns;
                int bestTurn=initial;
                for (int turn=0; turn<(tryRotations ? 4 : 1); ++turn) {
                    const int angle=(initial+turn)%4;
                    if (tryRotations) {
                        result.turns[index]=angle;
                        StudioDocument trial;
                        trial.parts.append(doc.parts.at(index));
                        trial.parts.first().turns=angle;
                        local[index]=trial.itemBounds(0).translated(-trial.parts.first().origin);
                    }
                    // 当前姿态的代价包含旋转贡献，两个轴只计算相对于该姿态的平移增量。
                    const auto base=turn ? score() : result.afterMil;
                    const auto xs=axisChoices(index,true,base), ys=axisChoices(index,false,base);
                    if (xs.isEmpty() || ys.isEmpty()) continue;
                    for (const auto& x : xs) {
                        if (base+x.delta+ys.first().delta>=best) break;
                        for (const auto& y : ys) {
                            if (base+x.delta+y.delta>=best) break;
                            if (--budget<0) return fail(QStringLiteral("空位搜索超过 25 万个位置，未生成部分候选。"));
                            const QPoint candidate(x.position,y.position);
                            boxes[index]=local.at(index).translated(candidate);
                            if (!fits(doc,boxes,index,gap)) continue;
                            chosen=candidate;
                            best=base+x.delta+y.delta;
                            bestTurn=angle;
                            bestBox=local.at(index);
                            break;
                        }
                    }
                }
                if (tryRotations) result.turns[index]=bestTurn;
                local[index]=bestBox;
                boxes[index]=bestBox.translated(chosen);
                if (best==result.afterMil) continue;
                result.targets[index]=chosen;
                result.afterMil=best;
                ++result.relocations;
            }
            if (result.afterMil==start) break;
        }
        if (!result.relocations) return fail(QStringLiteral("没有找到可缩短估算长度的网格空位。"));
        if (score()!=result.afterMil) return fail(QStringLiteral("候选长度复核不一致。"));
    }
    for (int round = 0; !searchGrid && round < 12; ++round) {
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
    if (!searchGrid && !result.swaps) return fail(QStringLiteral("可交换位置中没有找到缩短估算长度的方案。"));
    auto copy = session;
    QString error;
    if (!copy.repositionParts(session.revision(),result.targets,gap,&error,result.turns)) return fail(error);
    result.preview = copy.snapshot();
    if (!result.preview) return fail(QStringLiteral("候选重读失败。"));
    if (tryRotations) {
        const auto checked=mapNetlist(netlist,result.preview.get());
        if (!checked.diagnostics.isEmpty() || checked.nets.size()!=nets.size() || checked.resolved!=mapping.resolved
            || checked.missing || checked.ambiguous || checked.conflicting || checked.duplicates)
            return fail(QStringLiteral("试转后引脚映射发生变化。"));
        qint64 verified=0;
        for (qsizetype i=0;i<checked.nets.size();++i) {
            const auto& pins=checked.nets.at(i).uniquePads;
            if (pins!=mapping.nets.at(i).uniquePads) return fail(QStringLiteral("试转后网络引脚顺序或归属不符。"));
            const auto first=result.preview->pads.at(pins.first()).center.toPoint();
            int x0=first.x(),x1=x0,y0=first.y(),y1=y0;
            for (const auto pad : pins) {
                const auto p=result.preview->pads.at(pad).center.toPoint();
                x0=qMin(x0,p.x()); x1=qMax(x1,p.x()); y0=qMin(y0,p.y()); y1=qMax(y1,p.y());
            }
            verified+=x1-x0+y1-y0;
        }
        if (verified!=result.afterMil) return fail(QStringLiteral("试转后引脚包围框估算与重读结果不符。"));
    }
    return result;
}
}

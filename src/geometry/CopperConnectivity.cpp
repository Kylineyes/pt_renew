#include "geometry/CopperConnectivity.h"
#include <limits>
#include "geometry/BoardGeometry.h"
#include "io/LegacyNetlistReader.h"

#include <QHash>
#include <QElapsedTimer>
#include <QPolygonF>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <numeric>

namespace pt {
namespace {
constexpr int circleSides=64;
constexpr qreal numericalBand=0.0001;
constexpr int allCopperLayers=0x3f;
struct Element {
    QPainterPath inside,outside;
    QRectF bounds;
    int layers=0;
    qsizetype pad=-1;
    bool bandApplied=false;
    double centerlineMil=0;
    PrimitiveId primitive;
};
struct DisjointSet {
    explicit DisjointSet(qsizetype count):parent(count) { std::iota(parent.begin(),parent.end(),qsizetype(0)); }
    qsizetype find(qsizetype index) {
        qsizetype root=index;while (parent[root]!=root) root=parent[root];
        while (parent[index]!=index) { const auto next=parent[index];parent[index]=root;index=next; }
        return root;
    }
    void join(qsizetype a,qsizetype b) { a=find(a);b=find(b);if (a!=b) parent[qMax(a,b)]=qMin(a,b); }
    QList<qsizetype> parent;
};
int copperMask(int layer) { return layer>=1 && layer<=6 ? 1<<(layer-1):0; }
bool plane(int layer) { return layer==9 || layer==10; }
qreal cross(const QPointF& a,const QPointF& b,const QPointF& c) {
    return (b.x()-a.x())*(c.y()-a.y())-(b.y()-a.y())*(c.x()-a.x());
}
QPainterPath hull(QList<QPointF> points) {
    std::sort(points.begin(),points.end(),[](const QPointF& a,const QPointF& b) { return a.x()==b.x()?a.y()<b.y():a.x()<b.x(); });
    QList<QPointF> result;
    for (const auto& point:points) {
        while (result.size()>1 && cross(result[result.size()-2],result.last(),point)<=0) result.removeLast();
        result.append(point);
    }
    const auto lower=result.size();
    for (qsizetype i=points.size()-2;i>=0;--i) {
        while (result.size()>lower && cross(result[result.size()-2],result.last(),points[i])<=0) result.removeLast();
        result.append(points[i]);
    }
    QPainterPath path;if (result.size()>2) { result.removeLast();path.addPolygon(QPolygonF(result));path.closeSubpath(); }
    return path;
}
QPainterPath capsule(const QPointF& a,const QPointF& b,qreal radius,bool outer) {
    QList<QPointF> points;points.reserve(2*circleSides);
    const qreal pi=std::acos(-1.0);
    if (outer) radius/=std::cos(pi/circleSides);
    for (const auto& center:{a,b}) for (int i=0;i<circleSides;++i) {
        const qreal angle=2*pi*i/circleSides;
        points.append(center+QPointF(radius*std::cos(angle),radius*std::sin(angle)));
    }
    return hull(points);
}
QPainterPath rectangle(const QRectF& box) { QPainterPath path;path.addRect(box);return path; }
bool continuousAnnulus(int minorDiameter,int drill) {
    // 三类外形都包含同相位的内接正多边形。按边法向比较它和外接孔的边距，
    // 防止扣孔后仅剩分离的端部或角部，却仍作为一个明确铜组入图。
    const auto cosine=std::cos(std::acos(-1.0)/circleSides);
    return (minorDiameter*cosine-drill)/2>numericalBand;
}
void removeHole(Element& item,const QPointF& center,qreal radius) {
    if (radius<=0) return;
    item.inside=item.inside.subtracted(capsule(center,center,radius,true));
    item.outside=item.outside.subtracted(capsule(center,center,radius,false));
}
QPainterPath arcQuadrantEnvelope(const Arc& arc,int quadrant,bool outer) {
    const qreal halfWidth=arc.width/2.0;
    const qreal pi=std::acos(-1.0);
    const qreal step=2*pi/circleSides;
    const qreal cosine=std::cos(step/2);
    const qreal outerRadius=(arc.radius+halfWidth)/(outer?cosine:1);
    const qreal innerRadius=qMax<qreal>(0,arc.radius-halfWidth)/(outer?1:cosine);
    QPolygonF sector;
    constexpr QPointF axes[]{{1,0},{0,1},{-1,0},{0,-1}};
    const auto point=[&](qreal radius,int index) {
        // 扇区边界与端帽共用精确轴向，避免大半径放大三角函数的轴向残差。
        if (index==0) return arc.center+axes[quadrant]*radius;
        if (index==circleSides/4) return arc.center+axes[(quadrant+1)%4]*radius;
        const qreal angle=quadrant*pi/2+index*step;
        return arc.center+QPointF(radius*std::cos(angle),radius*std::sin(angle));
    };
    for (int i=0;i<=circleSides/4;++i) sector.append(point(outerRadius,i));
    if (innerRadius>0) for (int i=circleSides/4;i>=0;--i) sector.append(point(innerRadius,i));
    else sector.append(arc.center);
    QPainterPath result;result.addPolygon(sector);result.closeSubpath();
    // 圆环扇区加两端圆头；各象限单独入图，避免隔开的弧段被同一记录隐式连通。
    for (const int index:{quadrant,(quadrant+1)%4}) {
        const auto center=arc.center+axes[index]*arc.radius;
        result=result.united(capsule(center,center,halfWidth,outer));
    }
    return result;
}
bool positiveIntersection(const QPainterPath& a,const QPainterPath& b) {
    const auto overlap=a.intersected(b);
    // 明确正面积重叠才是已知连接；相切和零面积退化不算确定边。
    qreal area=0;
    for (const auto& polygon:overlap.toFillPolygons()) {
        qreal sum=0;
        const auto origin=polygon.isEmpty()?QPointF():polygon.first();
        for (qsizetype i=1;i+1<polygon.size();++i) sum+=cross(origin,polygon[i],polygon[i+1]);
        area+=qAbs(sum)/2;
    }
    return area>1e-8;
}
QPainterPath expanded(const QPainterPath& path) {
    QPainterPathStroker stroker;stroker.setWidth(2*numericalBand);stroker.setJoinStyle(Qt::RoundJoin);
    return path.united(stroker.createStroke(path));
}
const QPainterPath& possibleOutline(Element& item) {
    // 候选筛选使用已包含数值带的包围框；只有可能接触判定需要实际扩展路径。
    if (!item.bandApplied) {
        item.outside=expanded(item.outside);
        item.bandApplied=true;
    }
    return item.outside;
}
QString stateText(CopperNetState state) {
    switch (state) {
    case CopperNetState::Connected:return QStringLiteral("支持模型内已连接");
    case CopperNetState::Separated:return QStringLiteral("支持模型内仍分离");
    case CopperNetState::Indeterminate:return QStringLiteral("无法确定");
    }
    return {};
}

struct PinGroup {
    qsizetype pad, net, definite, possible;
};

struct LineTotals {
    QHash<qsizetype, double> length;
    QHash<qsizetype, qsizetype> definiteCount, possibleCount;
};

CopperAnalysis analyzeCopperImpl(const BoardDocument& board, const Netlist& netlist,
                                 const CopperAnalysisLimits& limits, QList<PinGroup>* pins, LineTotals* lines = nullptr,
                                 CopperOwnership* ownership = nullptr) {
    CopperAnalysis result;QElapsedTimer timer;timer.start();
    QList<Element> elements;QHash<qsizetype,qsizetype> padElements;
    QSet<QString> unsupported;
    auto unknown=[&](const QString& reason,PrimitiveId primitive=PrimitiveId{}) {
        result.coverageComplete=false;unsupported.insert(reason);++result.coverageIssueCount;
        if (result.coverageIssues.size()>=maximumCopperCoverageIssues) return;
        QString object;
        switch (primitive.kind) {
        case PrimitiveKind::Track:object=QStringLiteral("走线");break;
        case PrimitiveKind::Pad:object=QStringLiteral("焊盘");break;
        case PrimitiveKind::Via:object=QStringLiteral("过孔");break;
        case PrimitiveKind::Arc:object=QStringLiteral("圆弧");break;
        case PrimitiveKind::Fill:object=QStringLiteral("填充");break;
        case PrimitiveKind::Text:object=QStringLiteral("文字");break;
        }
        if (primitive.index<0) object=QStringLiteral("分析任务");
        else object+=QStringLiteral(" #%1").arg(primitive.index+1);
        if (primitive.kind==PrimitiveKind::Text && primitive.index>=0 && primitive.index<board.texts.size()) {
            const auto& text=board.texts[primitive.index].value;
            object+=QStringLiteral("「%1%2」").arg(text.left(80),text.size()>80?QStringLiteral("……"):QString());
        }
        result.coverageIssues.append({primitive,primitiveSource(board,primitive),primitiveLayer(board,primitive),object,reason});
    };
    auto append=[&](Element item,PrimitiveId primitive) {
        if (timer.elapsed()>=qMax<qint64>(0,limits.maximumMilliseconds)) {
            result.limitReached=true;unknown(QStringLiteral("几何构建超过时间预算，结果不完整。"),primitive);return;
        }
        if (elements.size()>=qMax<qsizetype>(0,limits.maximumElements)) {
            result.limitReached=true;unknown(QStringLiteral("铜图元超过分析数量上限。"),primitive);return;
        }
        if (item.inside.isEmpty() || item.outside.isEmpty()) { unknown(QStringLiteral("铜图元没有可验证的正面积轮廓。"),primitive);return; }
        item.bounds=item.outside.boundingRect().adjusted(-numericalBand,-numericalBand,numericalBand,numericalBand);
        if (item.pad>=0) padElements.insert(item.pad,elements.size());
        if (lines && primitive.kind == PrimitiveKind::Track) {
            const auto& track = board.tracks.at(primitive.index);
            const auto delta = track.end - track.start;
            item.centerlineMil = std::hypot(delta.x(),delta.y());
        } else if (lines && primitive.kind == PrimitiveKind::Arc) {
            // 每个弧元素只对应一个已启用的象限。
            item.centerlineMil = board.arcs.at(primitive.index).radius * std::acos(-1.0) / 2;
        }
        if (primitive.kind==PrimitiveKind::Pad || primitive.kind==PrimitiveKind::Via)
            result.modeledPadsAndVias.append(primitive);
        item.primitive = primitive;
        elements.append(std::move(item));
    };
    for (qsizetype i=0;i<board.tracks.size();++i) {
        if (result.limitReached) break;
        const auto& track=board.tracks[i];
        const PrimitiveId primitive{PrimitiveKind::Track,i};
        const int mask=copperMask(track.layer);
        if (!mask) { if (plane(track.layer) || track.layer==13) unknown(QStringLiteral("存在平面层或多层编号的走线，未建模。"),primitive);continue; }
        if (track.extra.has_value()) unknown(QStringLiteral("铜层走线含未解释的第七附加字段，几何分组仅供诊断。"),primitive);
        if (track.width<=0) { unknown(QStringLiteral("走线尺寸无效。"),primitive);continue; }
        append({capsule(track.start,track.end,track.width/2.0,false),capsule(track.start,track.end,track.width/2.0,true),{},mask,-1},primitive);
    }
    for (qsizetype i=0;i<board.pads.size();++i) {
        if (result.limitReached) break;
        const auto& pad=board.pads[i];
        const PrimitiveId primitive{PrimitiveKind::Pad,i};
        int mask=copperMask(pad.layer);
        if (pad.layer==13) {
            if (pad.drill<=0) { unknown(QStringLiteral("多层无孔焊盘的跨层关系未知。"),primitive);continue; }
            mask=allCopperLayers;
        }
        if (!mask) { if (plane(pad.layer)) unknown(QStringLiteral("存在平面层焊盘，未建模。"),primitive);continue; }
        if (pad.width<=0 || pad.height<=0 || pad.drill<0 || pad.drill>=qMin(pad.width,pad.height)) { unknown(QStringLiteral("焊盘外形或孔径退化。"),primitive);continue; }
        if (pad.shape!=1 && pad.shape!=2) { unknown(QStringLiteral("铜层八角/圆角或其他焊盘轮廓尚未精确支持。"),primitive);continue; }
        if (pad.planeFlags>1) unknown(QStringLiteral("焊盘平面连接标志尚未解释，不能确认负片平面连通。"),primitive);
        if (pad.drill>0 && !continuousAnnulus(qMin(pad.width,pad.height),pad.drill)) {
            unknown(QStringLiteral("焊盘孔环过薄，64 边包络无法确认连续铜带。"),primitive);continue;
        }
        Element item;item.layers=mask;item.pad=i;
        if (pad.shape==2) item.inside=item.outside=rectangle(QRectF(pad.center-QPointF(pad.width/2.0,pad.height/2.0),QSizeF(pad.width,pad.height)));
        else {
            const qreal radius=qMin(pad.width,pad.height)/2.0;
            const QPointF delta=pad.width>=pad.height?QPointF((pad.width-pad.height)/2.0,0):QPointF(0,(pad.height-pad.width)/2.0);
            item.inside=capsule(pad.center-delta,pad.center+delta,radius,false);
            item.outside=capsule(pad.center-delta,pad.center+delta,radius,true);
        }
        removeHole(item,pad.center,pad.drill/2.0);append(std::move(item),primitive);
    }
    for (qsizetype i=0;i<board.vias.size();++i) {
        if (result.limitReached) break;
        const auto& via=board.vias[i];
        const PrimitiveId primitive{PrimitiveKind::Via,i};
        if (via.diameter<=0 || via.drill<=0 || via.drill>=via.diameter) { unknown(QStringLiteral("过孔尺寸退化或无孔，跨层关系未知。"),primitive);continue; }
        if (!continuousAnnulus(via.diameter,via.drill)) {
            unknown(QStringLiteral("过孔孔环过薄，64 边包络无法确认连续铜带。"),primitive);continue;
        }
        Element item{capsule(via.center,via.center,via.diameter/2.0,false),capsule(via.center,via.center,via.diameter/2.0,true),{},allCopperLayers,-1};
        removeHole(item,via.center,via.drill/2.0);append(std::move(item),primitive);
    }
    for (qsizetype i=0;i<board.fills.size();++i) {
        if (result.limitReached) break;
        const auto& fill=board.fills[i];
        const PrimitiveId primitive{PrimitiveKind::Fill,i};
        const auto mask=copperMask(fill.layer);
        if (!mask) { if (plane(fill.layer) || fill.layer==13) unknown(QStringLiteral("存在平面层/多层填充，未建模。"),primitive);continue; }
        if (fill.rectangle.width()<=0 || fill.rectangle.height()<=0) { unknown(QStringLiteral("铜填充尺寸退化。"),primitive);continue; }
        const auto path=rectangle(fill.rectangle);append({path,path,{},mask,-1},primitive);
    }
    for (qsizetype i=0;i<board.arcs.size();++i) {
        if (result.limitReached) break;
        const auto& arc=board.arcs[i];
        const PrimitiveId primitive{PrimitiveKind::Arc,i};
        const auto mask=copperMask(arc.layer);
        if (!mask) {
            if (plane(arc.layer) || arc.layer==13) unknown(QStringLiteral("存在平面层或多层编号的圆弧，未建模。"),primitive);
            continue;
        }
        if (arc.radius<=0 || arc.width<=0 || arc.quadrants<1 || arc.quadrants>15) {
            unknown(QStringLiteral("圆弧尺寸或象限掩码无效。"),primitive);continue;
        }
        const qreal cosine=std::cos(std::acos(-1.0)/circleSides);
        const qreal innerRadius=qMax<qreal>(0,arc.radius-arc.width/2.0);
        // 包络过宽时内接环可能分裂；整条弧保留未知，不能把分裂轮廓当作一个明确铜组。
        if ((arc.radius+arc.width/2.0)*cosine-innerRadius/cosine<=numericalBand) {
            unknown(QStringLiteral("圆弧线宽相对半径过小，64 边包络无法建立连续内接铜轮廓。"),primitive);continue;
        }
        for (int quadrant=0;quadrant<4 && !result.limitReached;++quadrant) if (arc.quadrants&(1<<quadrant)) {
            append({arcQuadrantEnvelope(arc,quadrant,false),arcQuadrantEnvelope(arc,quadrant,true),{},mask,-1},primitive);
        }
    }
    for (qsizetype i=0;i<board.texts.size();++i) {
        const auto& text=board.texts[i];
        if ((copperMask(text.layer) || plane(text.layer) || text.layer==13) && !text.value.isEmpty())
            unknown(QStringLiteral("存在铜层文字，原始字形尚未恢复。"),{PrimitiveKind::Text,i});
    }
    result.copperElements=elements.size();
    DisjointSet definite(elements.size()),possible(elements.size());
    QList<qsizetype> order(elements.size());std::iota(order.begin(),order.end(),qsizetype(0));
    std::sort(order.begin(),order.end(),[&](qsizetype a,qsizetype b) { return elements[a].bounds.left()<elements[b].bounds.left(); });
    const auto contactTimeExceeded=[&] {
        if (timer.elapsed()<qMax<qint64>(0,limits.maximumMilliseconds)) return false;
        result.limitReached=true;
        unknown(QStringLiteral("接触分析超过时间预算，结果不完整。"));
        return true;
    };
    for (qsizetype a=0;a<order.size() && !result.limitReached;++a) for (qsizetype b=a+1;b<order.size();++b) {
        const auto left=order[a],right=order[b];auto& x=elements[left];auto& y=elements[right];
        if (y.bounds.left()>x.bounds.right()) break;
        if (result.pairChecks%64==0 && contactTimeExceeded()) break;
        if (result.pairChecks>=qMax<qsizetype>(0,limits.maximumPairChecks)) { result.limitReached=true;unknown(QStringLiteral("候选比较次数达到上限，结果不完整。"));break; }
        ++result.pairChecks;
        if (!(x.layers&y.layers) || !x.bounds.intersects(y.bounds)) continue;
        // 明确接触也必在可能图中合并；已同属明确组的候选仍计入预算，但无需再求交。
        if (definite.find(left)==definite.find(right)) continue;
        if (positiveIntersection(x.inside,y.inside)) { definite.join(left,right);possible.join(left,right); }
        // 同属可能组只可省去外轮廓求交，不能跳过上面的明确接触判断。
        else if (possible.find(left)!=possible.find(right)) {
            // 含孔路径的扩带可能比整批粗筛更慢，不能只等下一批检查时间。
            if (contactTimeExceeded()) break;
            const auto& outline=possibleOutline(x);
            if (!y.bandApplied && contactTimeExceeded()) break;
            if (outline.intersects(possibleOutline(y))) possible.join(left,right);
        }
    }
    if (!result.limitReached && result.pairChecks>0) contactTimeExceeded();
    if (lines && result.coverageComplete) {
        for (qsizetype i = 0; i < elements.size(); ++i) {
            const double length = elements.at(i).centerlineMil;
            if (!length) continue;
            const auto root = definite.find(i);
            lines->length[root] += length;
            ++lines->definiteCount[root];
            ++lines->possibleCount[possible.find(i)];
        }
    }
    const auto mapping=mapNetlist(netlist,&board);
    if (ownership && result.coverageComplete && !result.limitReached) {
        QHash<qsizetype,QSet<qsizetype>> outerGroups;
        for (qsizetype i=0;i<elements.size();++i) {
            const auto id=elements.at(i).primitive;
            const auto root=definite.find(i);
            ownership->inspectionGroups[{id.kind,id.index}].insert(root);
            outerGroups[possible.find(i)].insert(root);
        }
        for (const auto& roots:outerGroups) if (roots.size()>1) ownership->uncertainGroups.unite(roots);
        for (qsizetype n=0;n<mapping.nets.size();++n) {
            const auto& mapped=mapping.nets.at(n);
            const auto& declared=netlist.nets.at(n);
            QStringList issues;
            if (!declared.metadata.isEmpty() || !declared.metadataBlocks.isEmpty())
                issues.append(QStringLiteral("所属声明含未解释的网络元数据。"));
            QSet<QString> tokens;
            bool invalid=false;
            for (const auto& node:mapped.nodes) {
                invalid=invalid || node.pads.size()!=1 || node.ambiguous || node.conflicting || tokens.contains(node.token);
                tokens.insert(node.token);
            }
            if (invalid) issues.append(QStringLiteral("所属声明有缺失、歧义、重复或冲突引脚。"));
            QSet<qsizetype> roots,declaredRoots;
            for (const auto& node:mapped.nodes) for (const auto pad:node.pads) {
                if (!padElements.contains(pad)) continue;
                const auto root=definite.find(padElements.value(pad));
                roots.insert(root);
                // 歧义候选只带未知原因，不能猜成明确跨网接触。
                if (node.pads.size()==1 && !node.ambiguous) declaredRoots.insert(root);
            }
            for (const auto root:declaredRoots) ownership->inspectionNets[root].insert(n);
            for (const auto root:roots) ownership->inspectionIssues[root].append(issues);
        }
        ownership->inspectionComplete=true;
    }
    if (ownership && result.coverageComplete) {
        const auto assign = [&]() -> QString {
            if (mapping.missing || mapping.ambiguous || mapping.conflicting || mapping.duplicates)
                return QStringLiteral("网表有缺失、歧义、冲突或重复节点，不能推断铜归属。");
            QHash<qsizetype,qsizetype> nets, inner;
            for (qsizetype n = 0; n < mapping.nets.size(); ++n) {
                const auto& declared = netlist.nets.at(n);
                if (!declared.metadata.isEmpty() || !declared.metadataBlocks.isEmpty() || declared.nodes.isEmpty())
                    return QStringLiteral("存在空网络或未解释的网络元数据。");
                for (const auto pad : mapping.nets.at(n).uniquePads) {
                    if (!padElements.contains(pad)) return QStringLiteral("有未纳入铜模型的网络引脚。");
                    const auto root = definite.find(padElements.value(pad));
                    if (nets.value(root,n) != n) return QStringLiteral("同一铜组连接了多个网络，请先复核。");
                    nets.insert(root,n);
                }
            }
            for (qsizetype i = 0; i < elements.size(); ++i) {
                const auto root = definite.find(i), outer = possible.find(i);
                if (inner.value(outer,root) != root) return QStringLiteral("存在相切或不确定铜接触，不能可靠划分铜组。");
                inner.insert(outer,root);
                const auto id = elements.at(i).primitive;
                const auto key = std::make_pair(id.kind,id.index);
                const auto net = nets.value(root,-1);
                if (ownership->owners.value(key,net) != net) return QStringLiteral("同一图元各段归属不同，不能整件处理。");
                ownership->owners.insert(key,net);
                if (id.kind == PrimitiveKind::Pad) ownership->padGroups.insert(id.index,root);
                if (id.kind == PrimitiveKind::Via) ownership->viaGroups.insert(id.index,root);
                if (id.kind == PrimitiveKind::Track) ownership->trackGroups.insert(id.index,root);
            }
            return {};
        };
        ownership->error = assign();
    }
    struct AssignedPad { qsizetype index,definiteRoot; QString net; };
    using Groups=QHash<qsizetype,QList<AssignedPad>>;
    Groups definitePads,possiblePads;
    for (qsizetype i=0;i<mapping.nets.size();++i) {
        const auto& net=mapping.nets[i];const auto& declaration=netlist.nets[i];
        CopperNetResult item;item.name=net.name;item.padCount=net.uniquePads.size();
        bool mappedAll=declaration.metadata.isEmpty() && !net.nodes.isEmpty();
        for (const auto& node:net.nodes) if (node.pads.size()!=1 || node.ambiguous || node.conflicting) mappedAll=false;
        QSet<qsizetype> definiteRoots,possibleRoots;
        for (const auto pad:net.uniquePads) {
            if (!padElements.contains(pad)) { mappedAll=false;continue; }
            const auto element=padElements.value(pad),root=definite.find(element),outer=possible.find(element);
            definiteRoots.insert(root);possibleRoots.insert(outer);
            if (pins) pins->append({pad, i, root, outer});
            const AssignedPad assigned{pad,root,net.name};
            definitePads[root].append(assigned);possiblePads[outer].append(assigned);
        }
        item.definiteGroups=definiteRoots.size();item.possibleGroups=possibleRoots.size();
        if (!mappedAll) item.reason=QStringLiteral("节点缺失、歧义、冲突、未支持焊盘或未解释 NETDEF 元数据。");
        else if (!result.coverageComplete) item.reason=QStringLiteral("全板铜几何覆盖不完整；本网络的支持模型分组仅供诊断，不可判为通过或断路。%1")
            .arg(item.padCount<2?QStringLiteral("有效焊盘少于两个。") : QString());
        else if (item.padCount<2) item.reason=QStringLiteral("去重后的有效焊盘少于两个，不判断连接。");
        else if (item.definiteGroups==1) { item.state=CopperNetState::Connected;item.reason=QStringLiteral("支持图元的内接铜轮廓存在明确正面积接触路径。"); }
        else if (item.possibleGroups>1) { item.state=CopperNetState::Separated;item.reason=QStringLiteral("即使考虑外接轮廓及数值带仍有多个独立铜组。"); }
        else item.reason=QStringLiteral("连接依赖相切、数值边界或内外轮廓差异，需要精确对照。");
        result.nets.append(item);
    }
    const auto collectGroups=[&](Groups& groups,bool uncertain) {
        QList<CopperContact> contacts;
        for (auto& pads:groups) {
            if (pads.size()<2) continue;
            // 同一可能组必须横跨多个明确组才有额外的不确定关系，不重复报告单一明确组。
            if (uncertain && std::all_of(pads.cbegin(),pads.cend(),[root=pads.constFirst().definiteRoot](const auto& p) {
                return p.definiteRoot==root;
            })) continue;
            QSet<QString> names;
            for (const auto& p:pads) names.insert(p.net);
            if (names.size()<2) continue;
            CopperContact group;
            group.nets=names.values();std::sort(group.nets.begin(),group.nets.end());
            std::sort(pads.begin(),pads.end(),[](const auto& a,const auto& b){return a.index<b.index;});
            for (const auto& p:pads) {
                const auto& pad=board.pads[p.index];
                const auto owner=pad.source.component;
                group.pads.append(p.index);group.padNets.append(p.net);
                group.identities.append(owner>=0 && owner<board.components.size()
                    ? board.components[owner].designator+QLatin1Char('-')+pad.name
                    : QStringLiteral("自由焊盘[%1]").arg(p.index+1));
            }
            contacts.append(std::move(group));
        }
        std::sort(contacts.begin(),contacts.end(),[](const auto& a,const auto& b){return a.pads.first()<b.pads.first();});
        return contacts;
    };
    result.crossNetContacts=collectGroups(definitePads,false);
    result.uncertainCrossNetContacts=collectGroups(possiblePads,true);
    result.limitations=unsupported.values();std::sort(result.limitations.begin(),result.limitations.end());
    result.limitations.prepend(QStringLiteral("按六个铜层及理想镀通孔筒建模；多层有孔焊盘和有效过孔假设为镀通，不验证实际镀层、盲埋孔或负片平面。"));
    result.limitations.append(QStringLiteral("圆/长圆、钻孔及圆弧用 64 边内接/外接包络；圆弧按象限拆分并假设圆头端帽；仅明确正面积接触确认为连接。0.0001 mil 数值带用于可能接触图及孔环、圆弧的连续性保护。钻孔只从所属图元扣除，不模拟贯穿其他图元的钻削。未做生产精度或完整 DRC 验收。"));
    return result;
}

QString collectPins(const BoardDocument& board, const Netlist& netlist, const CopperAnalysisLimits& limits,
                    QList<PinGroup>& pins) {
    const auto analysis = analyzeCopperImpl(board, netlist, limits, &pins);
    if (analysis.limitReached) return QStringLiteral("铜分析超出预算。");
    if (!analysis.coverageComplete)
        return QStringLiteral("铜模型覆盖不完整：") + analysis.coverageIssues.constFirst().reason;
    qsizetype nodes = 0;
    for (const auto& net : netlist.nets) {
        if (net.nodes.isEmpty() || !net.metadata.isEmpty() || !net.metadataBlocks.isEmpty())
            return QStringLiteral("存在空网络或未解释的网络元数据。");
        nodes += net.nodes.size();
    }
    // uniquePads 按网去重且排除缺失、歧义与冲突；每个节点必须恰好贡献一个已建模焊盘。
    if (nodes != pins.size()) return QStringLiteral("节点缺失、重复、歧义、跨网冲突或焊盘未建模。");
    if (nodes < 2) return QStringLiteral("至少需要两个已声明焊盘。");
    if (nodes > 4000) return QStringLiteral("声明焊盘超过对照上限。");
    return {};
}

CopperNetState relation(const PinGroup& a, const PinGroup& b) {
    if (a.definite == b.definite) return CopperNetState::Connected;
    if (a.possible != b.possible) return CopperNetState::Separated;
    return CopperNetState::Indeterminate;
}
}

CopperOwnership copperOwnership(const BoardDocument& board, const Netlist& netlist, const CopperAnalysisLimits& limits,
                                CopperAnalysis* report) {
    CopperOwnership result;
    const auto analysis = analyzeCopperImpl(board, netlist, limits, nullptr, nullptr, &result);
    if (report) *report = analysis;
    result.inspectionError = !analysis.coverageComplete || analysis.limitReached
        ? QStringLiteral("铜模型覆盖不完整或达到资源限制：") + analysis.coverageIssues.value(0).reason : QString();
    if (!analysis.coverageComplete || analysis.limitReached)
        result.error = QStringLiteral("铜分析不完整：") + analysis.coverageIssues.value(0).reason;
    if (!result.error.isEmpty()) { result.owners.clear(); result.padGroups.clear(); result.viaGroups.clear(); result.trackGroups.clear(); }
    return result;
}

CopperIdentification identifyCopper(const BoardDocument& board, const Netlist* netlist,
                                    const NetlistMapping& mapping, const CopperOwnership* ownership, PrimitiveId id) {
    CopperIdentification result;
    if ((id.kind!=PrimitiveKind::Track && id.kind!=PrimitiveKind::Pad && id.kind!=PrimitiveKind::Via)
        || id.index<0 || (id.kind==PrimitiveKind::Track && id.index>=board.tracks.size())
        || (id.kind==PrimitiveKind::Pad && id.index>=board.pads.size())
        || (id.kind==PrimitiveKind::Via && id.index>=board.vias.size())) {
        result.text=QStringLiteral("未知：请选择单条走线、焊盘或过孔。\n");
        return result;
    }
    QStringList declarations;
    if (id.kind==PrimitiveKind::Pad) for (const auto& net:mapping.nets) for (const auto& node:net.nodes) {
        if (!node.pads.contains(id.index)) continue;
        declarations.append(QStringLiteral("%1：%2（%3）").arg(net.name,node.token,node.status));
    }
    declarations.removeDuplicates();
    result.text=QStringLiteral("引脚声明：%1\n").arg(declarations.isEmpty()
        ? QStringLiteral("无；不能由位置或 FT 第七字段推测网号") : declarations.join(QStringLiteral("；")));
    if (!ownership) {
        result.text+=QStringLiteral("铜组：未知，等待后台受限铜分析。\n");
        return result;
    }
    if (!ownership->inspectionComplete) {
        result.text+=QStringLiteral("铜组：未知。%1\n").arg(ownership->inspectionError);
        return result;
    }
    const auto groups=ownership->inspectionGroups.value({id.kind,id.index});
    if (groups.size()!=1) {
        result.text+=groups.isEmpty() ? QStringLiteral("铜组：未知，该图元未纳入支持的铜模型（例如非铜层）。\n")
            : QStringLiteral("铜组：未知，同一图元分属多个明确铜组。\n");
        return result;
    }
    const auto group=*groups.cbegin();
    result.text+=QStringLiteral("支持模型内明确铜组：%1（仅当前快照有效）\n").arg(group+1);
    const auto nets=ownership->inspectionNets.value(group);
    QStringList names;
    for (const auto n:nets) if (netlist && n>=0 && n<netlist->nets.size()) names.append(netlist->nets.at(n).name);
    names.sort();
    if (nets.size()>1) {
        result.text+=QStringLiteral("冲突：当前铜组明确接触多个声明网络：%1；不是完整短路或 DRC 结论。\n").arg(names.join(QStringLiteral("、")));
    } else if (ownership->uncertainGroups.contains(group)) {
        result.text+=QStringLiteral("未知：当前铜组存在相切、数值边界或包络不确定接触，不能确认归属。\n");
    } else if (!ownership->inspectionIssues.value(group).isEmpty()) {
        auto issues=ownership->inspectionIssues.value(group);issues.removeDuplicates();
        result.text+=QStringLiteral("未知：%1\n").arg(issues.join(QStringLiteral("；")));
    } else if (nets.isEmpty()) {
        result.text+=netlist ? QStringLiteral("无归属：当前铜组没有唯一可映射的引脚声明，不猜网络。\n")
            : QStringLiteral("无归属：尚无网络来源；仅显示几何铜组，不猜网络。\n");
    } else {
        result.net=*nets.cbegin();
        result.text+=QStringLiteral("支持模型内实际接触归属：%1。由当前铜组的明确引脚声明追溯，非完整 DRC。\n").arg(names.join(QStringLiteral("、")));
    }
    return result;
}

CopperNetlistDraft deriveCopperNetlist(const BoardDocument& board, const CopperAnalysisLimits& limits) {
    const auto fail = [](const QString& reason) { return CopperNetlistDraft{{}, reason}; };
    const auto printable = [](const QString& value) {
        return value.size() <= 255 && std::all_of(value.cbegin(), value.cend(), [](QChar ch) {
            return ch.unicode() >= 32 && ch.unicode() <= 126;
        });
    };
    QByteArray bytes;
    QSet<QString> names;
    for (const auto& part : board.components) {
        if (part.designator.isEmpty() || names.contains(part.designator) || part.designator.contains(' ')
            || !printable(part.designator) || !printable(part.footprint) || !printable(part.comment))
            return fail(QStringLiteral("元件标号重复或声明无法用受支持的 ASCII 网表表示。"));
        names.insert(part.designator);
        bytes += "[\r\n" + part.designator.toLatin1() + "\r\n" + part.footprint.toLatin1() + "\r\n"
            + part.comment.toLatin1() + "\r\n]\r\n";
    }
    // 探针只列举全部元件引脚，不把同一声明当成铜连接。
    Netlist probe;
    Net terminals;
    terminals.name = QStringLiteral("BOARD");
    for (const auto& pad : board.pads) {
        const auto owner = pad.source.component;
        if (owner == -1) continue;
        if (owner < 0 || owner >= board.components.size() || pad.name.isEmpty() || pad.name.contains(' '))
            return fail(QStringLiteral("存在无效引脚名或元件归属。"));
        const auto token = board.components.at(owner).designator + '-' + pad.name;
        if (!printable(token)) return fail(QStringLiteral("引脚标识超长或不是可打印 ASCII。"));
        terminals.nodes.append({token});
    }
    probe.nets.append(terminals);
    QList<PinGroup> pins;
    if (const auto reason = collectPins(board, probe, limits, pins); !reason.isEmpty()) return fail(reason);
    QHash<qsizetype, qsizetype> possibleOwners, groupIds;
    QList<QList<qsizetype>> groups;
    for (const auto& pin : pins) {
        if (possibleOwners.value(pin.possible, pin.definite) != pin.definite)
            return fail(QStringLiteral("不同引脚组之间存在相切或不确定接触，不能可靠生成网表。"));
        possibleOwners.insert(pin.possible, pin.definite);
        if (!groupIds.contains(pin.definite)) {
            groupIds.insert(pin.definite, groups.size());
            groups.emplaceBack();
        }
        groups[groupIds.value(pin.definite)].append(pin.pad);
    }
    CopperNetlistDraft draft;
    QList<QList<qsizetype>> expected;
    for (const auto& group : groups) {
        if (group.size() == 1) { ++draft.isolatedPins; continue; }
        expected.append(group);
        bytes += "(\r\nCOPPER_" + QByteArray::number(++draft.nets) + "\r\n";
        for (const auto index : group) {
            const auto& pad = board.pads.at(index);
            bytes += board.components.at(pad.source.component).designator.toLatin1() + '-' + pad.name.toLatin1() + "\r\n";
            ++draft.connectedPins;
        }
        bytes += ")\r\n";
    }
    if (!draft.nets) return fail(QStringLiteral("没有明确连通两个或更多元件引脚的铜组。"));
    const auto read = LegacyNetlistReader::parse(bytes);
    if (!read.succeeded()) return fail(read.error);
    const auto mapped = mapNetlist(*read.netlist, &board);
    if (!mapped.diagnostics.isEmpty() || mapped.nets.size() != expected.size() || mapped.resolved != draft.connectedPins)
        return fail(QStringLiteral("生成的网表重读后与板图声明不一致。"));
    for (qsizetype i = 0; i < expected.size(); ++i)
        if (mapped.nets.at(i).uniquePads != expected.at(i)) return fail(QStringLiteral("重读后引脚分组不一致。"));
    draft.bytes = bytes;
    return draft;
}

AirwirePlan planAirwires(const BoardDocument& board, const Netlist& netlist, WireBias bias) {
    QList<PinGroup> pins;
    LineTotals lines;
    const auto analysis = analyzeCopperImpl(board,netlist,{},&pins,&lines);
    AirwirePlan plan;
    plan.lengths.resize(netlist.nets.size());
    if (!analysis.coverageComplete || analysis.limitReached) {
        plan.error = QStringLiteral("铜模型覆盖不全，飞线暂停；请查看铜分析。");
        return plan;
    }
    QSet<QString> unsafe;
    for (const auto& contact : analysis.crossNetContacts) for (const auto& n : contact.nets) unsafe.insert(n);
    for (const auto& contact : analysis.uncertainCrossNetContacts) for (const auto& n : contact.nets) unsafe.insert(n);
    qsizetype begin = 0;
    for (qsizetype net = 0; net < analysis.nets.size(); ++net) {
        const auto& item = analysis.nets.at(net);
        const auto first = begin;
        while (begin < pins.size() && pins.at(begin).net == net) ++begin;
        const auto count = begin - first;
        if (unsafe.contains(item.name) || count != netlist.nets.at(net).nodes.size() || item.state == CopperNetState::Indeterminate
            || item.definiteGroups != item.possibleGroups || count > 2048) {
            ++plan.skipped;
            continue;
        }
        auto& length = plan.lengths[net];
        length.airwireMil = 0;
        length.copperMil = 0;
        QSet<qsizetype> counted;
        for (qsizetype i = first; i < begin; ++i) {
            const auto& pin = pins.at(i);
            if (counted.contains(pin.definite)) continue;
            counted.insert(pin.definite);
            if (lines.definiteCount.value(pin.definite) != lines.possibleCount.value(pin.possible)) {
                length.copperMil.reset();
                break;
            }
            *length.copperMil += lines.length.value(pin.definite);
        }
        if (item.state == CopperNetState::Connected || count < 2) continue;
        // 已连通的整组引脚同时加入树，组内不再画飞线。
        QList<bool> used(count, false);
        QList<double> best(count, std::numeric_limits<double>::infinity());
        QList<qsizetype> parent(count, -1);
        qsizetype chosen = 0;
        for (;;) {
            const auto group = pins.at(first+chosen).definite;
            for (qsizetype i = 0; i < count; ++i) {
                if (used.at(i) || pins.at(first+i).definite != group) continue;
                used[i] = true;
                const auto a = board.pads.at(pins.at(first+i).pad).center;
                for (qsizetype j = 0; j < count; ++j) {
                    if (used.at(j)) continue;
                    const auto d = board.pads.at(pins.at(first+j).pad).center - a;
                    const auto cost = d.x()*d.x()*(bias == WireBias::Vertical ? 4 : 1)
                                    + d.y()*d.y()*(bias == WireBias::Horizontal ? 4 : 1);
                    if (cost < best.at(j)) { best[j] = cost; parent[j] = i; }
                }
            }
            chosen = -1;
            for (qsizetype i = 0; i < count; ++i)
                if (!used.at(i) && (chosen < 0 || best.at(i) < best.at(chosen))) chosen = i;
            if (chosen < 0) break;
            const auto a = pins.at(first+parent.at(chosen)).pad;
            const auto b = pins.at(first+chosen).pad;
            const auto delta = board.pads.at(a).center - board.pads.at(b).center;
            *length.airwireMil += std::hypot(delta.x(), delta.y());
            plan.edges.append({a,b,net});
        }
    }
    return plan;
}

QString networkLengthsText(const Netlist& netlist, const AirwirePlan& plan) {
    if (!plan.error.isEmpty()) return plan.error;
    if (netlist.nets.size() != plan.lengths.size()) return QStringLiteral("网表与计算结果不一致。");
    const auto format = [](std::optional<double> mil) {
        if (!mil) return QStringLiteral("未判定");
        return QStringLiteral("%1 mil (%2 mm)").arg(*mil,0,'f',2).arg(*mil * 0.0254,0,'f',4);
    };
    double copper = 0, air = 0;
    qsizetype copperCount = 0, airCount = 0;
    QStringList rows;
    for (qsizetype i = 0; i < plan.lengths.size(); ++i) {
        const auto& length = plan.lengths.at(i);
        if (length.copperMil) { copper += *length.copperMil; ++copperCount; }
        if (length.airwireMil) { air += *length.airwireMil; ++airCount; }
        rows << QStringLiteral("%1：已布 %2；剩余飞线 %3").arg(netlist.nets.at(i).name, format(length.copperMil), format(length.airwireMil));
    }
    const auto total = [&](qsizetype count, double sum) {
        return QStringLiteral("%1（%2/%3 网）").arg(count ? format(sum) : QStringLiteral("未判定")).arg(count).arg(plan.lengths.size());
    };
    return QStringLiteral("已布小计 %1\n剩余飞线小计 %2\n\n已布按明确连接引脚的铜组累计直线与弧中心线，包含支路和重叠记录，不计过孔深度、焊盘和填充。\n"
        "飞线按当前偏好的连接树取直线距离，不受显示筛选影响。未判定项不参与小计。两者不相加，不代表电气延迟或实际布通所需长度。\n\n")
        .arg(total(copperCount,copper),total(airCount,air)) + rows.join('\n');
}

CopperAnalysis analyzeCopper(const BoardDocument& board, const Netlist& netlist, const CopperAnalysisLimits& limits) {
    return analyzeCopperImpl(board, netlist, limits, nullptr);
}

ComponentCopperImpact compareComponentCopper(const BoardDocument& board, qsizetype index, QPoint delta,
                                             const Netlist& netlist, const CopperAnalysisLimits& limits,
                                             int quarterTurns) {
    BoardDocument target = board;
    if (!transformComponentGeometry(target, index, delta, quarterTurns))
        return {QStringLiteral("元件、位移或转角无效。")};
    return compareLayoutCopper(board, target, netlist, limits);
}

ComponentCopperImpact compareLayoutCopper(const BoardDocument& board, const BoardDocument& target,
                                          const Netlist& netlist, const CopperAnalysisLimits& limits) {
    if (board.components.size() != target.components.size() || board.pads.size() != target.pads.size())
        return {QStringLiteral("前后元件或焊盘数量不一致。")};
    for (qsizetype i = 0; i < board.components.size(); ++i)
        if (board.components.at(i).designator != target.components.at(i).designator)
            return {QStringLiteral("前后元件标号或顺序不一致。")};
    for (qsizetype i = 0; i < board.pads.size(); ++i) {
        const auto& a = board.pads.at(i);
        const auto& b = target.pads.at(i);
        if (a.source.component != b.source.component || a.name != b.name)
            return {QStringLiteral("前后焊盘归属或引脚名不一致。")};
    }
    QList<PinGroup> before, after;
    if (const auto error = collectPins(board, netlist, limits, before); !error.isEmpty())
        return {QStringLiteral("原位：") + error};
    if (const auto error = collectPins(target, netlist, limits, after); !error.isEmpty())
        return {QStringLiteral("目标：") + error};
    // 同一网表的网序和每网焊盘序固定，两个接触图的根编号则不能跨图比较。
    for (qsizetype i = 0; i < before.size(); ++i)
        if (before.at(i).pad != after.at(i).pad || before.at(i).net != after.at(i).net)
            return {QStringLiteral("前后焊盘映射不一致。")};

    ComponentCopperImpact result;
    result.declaredPads = before.size();
    auto pin = [&](const PinGroup& item) {
        const auto& pad = board.pads[item.pad];
        return board.components[pad.source.component].designator + QLatin1Char('-') + pad.name;
    };
    for (qsizetype i = 0; i < before.size(); ++i) {
        for (qsizetype j = i + 1; j < before.size(); ++j) {
            const auto& a = before.at(i);
            const auto& b = before.at(j);
            const auto from = relation(a, b);
            const auto to = relation(after.at(i), after.at(j));
            if (a.net != b.net && from == CopperNetState::Connected) ++result.existingCrossNet;
            if (from == CopperNetState::Indeterminate || to == CopperNetState::Indeterminate) {
                ++result.uncertainPairs;
                continue;
            }
            if (from == to) continue;
            const bool lost = from == CopperNetState::Connected;
            if (a.net == b.net) {
                if (lost) ++result.lostSameNet;
                else ++result.gainedSameNet;
            } else {
                if (lost) ++result.removedCrossNet;
                else ++result.addedCrossNet;
            }
            if (result.example.isEmpty())
                result.example = QStringLiteral("%1 / %2：%3").arg(pin(a), pin(b),
                    lost ? QStringLiteral("连接变分离") : QStringLiteral("分离变连接"));
        }
    }
    return result;
}

QString copperCoverageIssueText(const CopperCoverageIssue& issue) {
    const auto source=issue.source.line>0?QStringLiteral("源行 %1").arg(issue.source.line):QStringLiteral("无源行");
    return QStringLiteral("%1；层 %2；%3：%4").arg(issue.object,QString::number(issue.layer),source,issue.reason);
}

QString copperAnalysisText(const CopperAnalysis& analysis) {
    QString result=QStringLiteral("受限铜层几何分析（不是完整 DRC）\n支持覆盖：%1；资源限制：%2\n已建模铜对象：%3；候选比较：%4\n\n")
        .arg(analysis.coverageComplete?QStringLiteral("完整支持模型"):QStringLiteral("存在未覆盖内容"))
        .arg(analysis.limitReached?QStringLiteral("已触发"):QStringLiteral("未触发")).arg(analysis.copperElements).arg(analysis.pairChecks);
    qsizetype connected=0,separated=0,indeterminate=0;
    for (const auto& net:analysis.nets) {
        if (net.state==CopperNetState::Connected) ++connected;
        else if (net.state==CopperNetState::Separated) ++separated;
        else ++indeterminate;
    }
    result+=QStringLiteral("网络汇总：支持模型内连接 %1，仍分离 %2，无法确定 %3\n明确跨网接触候选 %4 组，跨网接触无法确定 %5 组（非短路结论，见下方清单）\n\n")
        .arg(connected).arg(separated).arg(indeterminate).arg(analysis.crossNetContacts.size()).arg(analysis.uncertainCrossNetContacts.size());
    result+=QStringLiteral("覆盖诊断：%1 条，列出 %2 条，省略 %3 条。达到资源限制时不代表已扫描所有图元。\n")
        .arg(analysis.coverageIssueCount).arg(analysis.coverageIssues.size()).arg(analysis.coverageIssueCount-analysis.coverageIssues.size());
    for (const auto& issue:analysis.coverageIssues) result+=copperCoverageIssueText(issue)+QLatin1Char('\n');
    result+=QLatin1Char('\n');
    for (const auto& net:analysis.nets) result+=QStringLiteral("%1：%2；有效焊盘 %3；明确铜组 %4 / 可能铜组 %5\n%6\n\n")
        .arg(net.name,stateText(net.state),QString::number(net.padCount),QString::number(net.definiteGroups),
             QString::number(net.possibleGroups),net.reason);
    const auto listGroups=[&](const QList<CopperContact>& groups) {
        for (const auto& contact:groups) {
            QStringList identities;
            for (qsizetype i=0;i<contact.identities.size();++i) {
                if (i>=12) { identities.append(QStringLiteral("……"));break; }
                identities.append(QStringLiteral("%1 [%2]").arg(contact.identities[i],contact.padNets.value(i)));
            }
            result+=contact.nets.join(QStringLiteral("、"))+QStringLiteral("；焊盘 [网络]：")+identities.join(QStringLiteral(", "))+QLatin1Char('\n');
        }
    };
    result+=QStringLiteral("跨网络明确铜接触候选组：%1\n").arg(analysis.crossNetContacts.size());
    listGroups(analysis.crossNetContacts);
    if (!analysis.uncertainCrossNetContacts.isEmpty()) {
        result+=QStringLiteral("跨网接触无法确定：可能包络连接了不同明确铜组，不能据此确认接触或隔离。\n");
        listGroups(analysis.uncertainCrossNetContacts);
    }
    result+=QStringLiteral("\n模型假设与限制：\n");
    for (const auto& limitation:analysis.limitations) result+=limitation+QLatin1Char('\n');
    return result;
}
}

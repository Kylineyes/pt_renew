#include "geometry/BoardGeometry.h"

#include <QFontDatabase>
#include <QFontMetricsF>
#include <QPainterPathStroker>
#include <QTransform>
#include <algorithm>
#include <cmath>

namespace pt {
namespace {
bool valid(const BoardDocument& board, PrimitiveId id) {
    if (id.index < 0) return false;
    switch (id.kind) {
    case PrimitiveKind::Track: return id.index < board.tracks.size();
    case PrimitiveKind::Pad: return id.index < board.pads.size();
    case PrimitiveKind::Via: return id.index < board.vias.size();
    case PrimitiveKind::Arc: return id.index < board.arcs.size();
    case PrimitiveKind::Fill: return id.index < board.fills.size();
    case PrimitiveKind::Text: return id.index < board.texts.size();
    }
    return false;
}
QRectF centered(const QPointF& point, qreal width, qreal height) {
    return {point.x()-width/2, point.y()-height/2, width, height};
}
qreal segmentDistance(QPointF point, QPointF a, QPointF b) {
    const auto delta=b-a;
    const auto squared=QPointF::dotProduct(delta,delta);
    const auto t=squared>0 ? std::clamp(QPointF::dotProduct(point-a,delta)/squared,0.0,1.0) : 0.0;
    const auto offset=point-(a+t*delta);
    return std::hypot(offset.x(),offset.y());
}
qreal padRadius(const Pad& pad) {
    const auto minor=qMin(pad.width,pad.height);
    return pad.shape==1 ? minor/2.0 : pad.shape==4 ? minor/4.0 : 0.0;
}
const qreal bevelFraction=1.0-1.0/std::sqrt(2.0);

bool padHit(const Pad& pad, QPointF point, qreal tolerance) {
    const qreal x=std::abs(point.x()-pad.center.x()), y=std::abs(point.y()-pad.center.y());
    const qreal w=pad.width/2.0, h=pad.height/2.0;
    if (pad.shape==3) {
        const qreal dx=pad.width*bevelFraction, dy=pad.height*bevelFraction;
        // 折到第一象限。投影越过斜边端点时，最近点可能是端点而非延长线上的垂足。
        if (x<=w-dx) return y<=h+tolerance;
        if (y<=h-dy) return x<=w+tolerance;
        if ((x-w+dx)*dy<=(h-y)*dx) return true;
        return segmentDistance({x,y},{w-dx,h},{w,h-dy})<=tolerance;
    }
    if (pad.shape!=1 && pad.shape!=2 && pad.shape!=4) return false;
    const qreal radius=padRadius(pad);
    return std::hypot(qMax(0.0,x-(w-radius)),qMax(0.0,y-(h-radius)))<=radius+tolerance;
}
bool arcHit(const Arc& arc, QPointF point, qreal tolerance) {
    const auto limit=arc.width/2.0+tolerance;
    auto p=point-arc.center;
    for (int q=0;q<4;++q,p={p.y(),-p.x()}) {
        if (!(arc.quadrants & (1<<q))) continue;
        // 当前象限转到右上方。径向投影不在弧段上时，最近点只能是两个端点之一。
        if (p.x()>=0 && p.y()>=0) return std::abs(std::hypot(p.x(),p.y())-arc.radius)<=limit;
        if (std::hypot(p.x()-arc.radius,p.y())<=limit || std::hypot(p.x(),p.y()-arc.radius)<=limit) return true;
    }
    return false;
}
QPainterPath stroke(const QPainterPath& path, qreal width) {
    QPainterPathStroker stroker;
    stroker.setWidth(width);
    stroker.setCapStyle(Qt::RoundCap);
    stroker.setJoinStyle(Qt::RoundJoin);
    return stroker.createStroke(path);
}
QString length(qreal value) {
    return QStringLiteral("%1 mil（%2 mm）").arg(QString::number(value,'g',12),QString::number(value*0.0254,'f',4));
}
QString point(const QPointF& value) {
    return QStringLiteral("X：%1\nY：%2").arg(length(value.x()),length(value.y()));
}
}

QFont boardTextFont() {
    auto font=QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setPixelSize(100);
    return font;
}

bool boardTextFontAvailable() {
    // 离屏后端可能返回有效的替代字体对象，即使字体库为空。
    return QFontMetricsF(boardTextFont()).inFont(QLatin1Char('A')) || !QFontDatabase::families().isEmpty();
}

QTransform boardTextTransform(const BoardText& text) {
    QTransform transform;
    transform.translate(text.position.x(),text.position.y());
    if (text.mirrored) transform.scale(-1,1);
    transform.rotate(text.direction*90);
    transform.scale(text.height/100.0,-text.height/100.0);
    return transform;
}

QRectF boardTextLocalBounds(const QString& value) {
    if (value.isEmpty()) return {};
    const QFontMetricsF metrics(boardTextFont());
    QRectF box(0,-metrics.ascent(),metrics.horizontalAdvance(value),metrics.height());
    // 无可用字体时，离屏后端的墨迹框可能远离基线；不能据此把点击框移到板外。
    const auto ink=metrics.boundingRect(value);
    if (box.intersects(ink)) box=box.united(ink);
    return box;
}

QPainterPath padOutline(const Pad& pad) {
    QPainterPath path;
    setPadOutline(path,pad);
    return path;
}

void setPadOutline(QPainterPath& path, const Pad& pad) {
    path.clear();
    const QRectF box=centered(pad.center,pad.width,pad.height);
    switch (pad.shape) {
    case 1:
    case 4: path.addRoundedRect(box,padRadius(pad),padRadius(pad)); break;
    case 2: path.addRect(box); break;
    case 3: {
        const qreal x=pad.width*bevelFraction;
        const qreal y=pad.height*bevelFraction;
        path.moveTo(box.left()+x,box.top());
        path.lineTo(box.right()-x,box.top()); path.lineTo(box.right(),box.top()+y);
        path.lineTo(box.right(),box.bottom()-y); path.lineTo(box.right()-x,box.bottom());
        path.lineTo(box.left()+x,box.bottom()); path.lineTo(box.left(),box.bottom()-y);
        path.lineTo(box.left(),box.top()+y); path.closeSubpath();
        break;
    }
    }
}

QPainterPath arcCenterline(const Arc& arc) {
    QPainterPath path;
    if (arc.quadrants<1 || arc.quadrants>15 || arc.radius<=0) return path;
    // 单条四分之一圆贝塞尔曲线的径向误差会随半径放大，细弧甚至会整体偏出线宽。
    const int pieces=arc.radius<=32 ? 1 : arc.radius<=2000 ? 2 : arc.radius<=100000 ? 4 : 8;
    const auto step=std::acos(-1.0)/(2*pieces);
    const auto handle=(4.0/3.0)*std::tan(step/4)*arc.radius;
    const QPointF axes[]={{1,0},{0,1},{-1,0},{0,-1}};
    const auto tangent=[](QPointF p) {return QPointF(-p.y(),p.x());};
    // 从缺口后开始，跨零度的相邻象限也必须是同一子路径。
    int first=0;
    if (arc.quadrants!=15) while (arc.quadrants&(1<<((first+3)%4))) ++first;
    bool connected=false;
    for (int i=0;i<4;++i) {
        const int q=(first+i)%4;
        if (!(arc.quadrants&(1<<q))) { connected=false; continue; }
        auto u=axes[q];
        if (!connected) path.moveTo(arc.center+arc.radius*u);
        for (int j=1;j<=pieces;++j) {
            const auto angle=(q*pieces+j)*step;
            const auto v=j==pieces ? axes[(q+1)%4] : QPointF(std::cos(angle),std::sin(angle));
            const auto end=arc.center+arc.radius*v;
            path.cubicTo(path.currentPosition()+handle*tangent(u),end-handle*tangent(v),end);
            u=v;
        }
        connected=true;
    }
    if (arc.quadrants==15) path.closeSubpath();
    return path;
}

QPainterPath primitiveOutline(const BoardDocument& board, PrimitiveId id) {
    QPainterPath path;
    if (!valid(board,id)) return path;
    switch (id.kind) {
    case PrimitiveKind::Track: {
        const auto& t=board.tracks[id.index];
        if (t.start==t.end) { path.addEllipse(t.start,t.width/2.0,t.width/2.0); return path; }
        path.moveTo(t.start); path.lineTo(t.end); return stroke(path,t.width);
    }
    case PrimitiveKind::Pad: return padOutline(board.pads[id.index]);
    case PrimitiveKind::Via: {
        const auto& v=board.vias[id.index]; path.addEllipse(v.center,v.diameter/2.0,v.diameter/2.0); break;
    }
    case PrimitiveKind::Arc: return stroke(arcCenterline(board.arcs[id.index]),board.arcs[id.index].width);
    case PrimitiveKind::Fill: path.addRect(board.fills[id.index].rectangle); break;
    case PrimitiveKind::Text: {
        const auto& t=board.texts[id.index];
        if (t.value.isEmpty()) return path;
        path.addRect(boardTextLocalBounds(t.value));
        return boardTextTransform(t).map(path);
    }
    }
    return path;
}

QRectF primitiveBounds(const BoardDocument& board, PrimitiveId id) {
    if (!valid(board,id)) return {};
    switch (id.kind) {
    case PrimitiveKind::Track: {
        const auto& t=board.tracks[id.index];
        const qreal r=t.width/2.0;
        return QRectF(t.start,t.end).normalized().adjusted(-r,-r,r,r);
    }
    case PrimitiveKind::Pad: {
        const auto& p=board.pads[id.index]; return centered(p.center,p.width,p.height);
    }
    case PrimitiveKind::Via: {
        const auto& v=board.vias[id.index]; return centered(v.center,v.diameter,v.diameter);
    }
    case PrimitiveKind::Arc: {
        const auto& a=board.arcs[id.index]; return centered(a.center,2.0*a.radius+a.width,2.0*a.radius+a.width);
    }
    case PrimitiveKind::Fill: return board.fills[id.index].rectangle;
    case PrimitiveKind::Text: return primitiveOutline(board,id).boundingRect();
    }
    return {};
}

int primitiveLayer(const BoardDocument& board, PrimitiveId id) {
    if (!valid(board,id)) return 0;
    switch (id.kind) {
    case PrimitiveKind::Track: return board.tracks[id.index].layer;
    case PrimitiveKind::Pad: return board.pads[id.index].layer;
    case PrimitiveKind::Via: return 13;
    case PrimitiveKind::Arc: return board.arcs[id.index].layer;
    case PrimitiveKind::Fill: return board.fills[id.index].layer;
    case PrimitiveKind::Text: return board.texts[id.index].layer;
    }
    return 0;
}

PrimitiveSource primitiveSource(const BoardDocument& board, PrimitiveId id) {
    if (!valid(board,id)) return {};
    switch (id.kind) {
    case PrimitiveKind::Track: return board.tracks[id.index].source;
    case PrimitiveKind::Pad: return board.pads[id.index].source;
    case PrimitiveKind::Via: return board.vias[id.index].source;
    case PrimitiveKind::Arc: return board.arcs[id.index].source;
    case PrimitiveKind::Fill: return board.fills[id.index].source;
    case PrimitiveKind::Text: return board.texts[id.index].source;
    }
    return {};
}

QString primitiveDescription(const BoardDocument& board, PrimitiveId id) {
    if (!valid(board,id)) return QStringLiteral("尚未选择图元。");
    QString text;
    switch (id.kind) {
    case PrimitiveKind::Track: {
        const auto& t=board.tracks[id.index];
        text=QStringLiteral("类型：走线\n起点\n%1\n终点\n%2\n线宽：%3\n长度：%4\n")
            .arg(point(t.start),point(t.end),length(t.width),length(std::hypot(t.end.x()-t.start.x(),t.end.y()-t.start.y())));
        if (t.extra) text+=QStringLiteral("附加字段：%1（语义未确认）\n").arg(*t.extra);
        break;
    }
    case PrimitiveKind::Pad: {
        const auto& p=board.pads[id.index];
        text=QStringLiteral("类型：焊盘\n名称：%1\n中心\n%2\n宽：%3\n高：%4\n孔径：%5\n形状编号：%6\n平面标志：%7（未做电气解释）\n")
            .arg(p.name,point(p.center),length(p.width),length(p.height),length(p.drill),QString::number(p.shape),QString::number(p.planeFlags));
        break;
    }
    case PrimitiveKind::Via: {
        const auto& v=board.vias[id.index];
        text=QStringLiteral("类型：过孔\n中心\n%1\n外径：%2\n孔径：%3\n").arg(point(v.center),length(v.diameter),length(v.drill));
        break;
    }
    case PrimitiveKind::Arc: {
        const auto& a=board.arcs[id.index];
        text=QStringLiteral("类型：圆弧\n中心\n%1\n半径：%2\n线宽：%3\n象限掩码：%4\n")
            .arg(point(a.center),length(a.radius),length(a.width)).arg(a.quadrants);
        break;
    }
    case PrimitiveKind::Fill: {
        const auto& f=board.fills[id.index];
        text=QStringLiteral("类型：矩形填充\n最小坐标\n%1\n最大坐标\n%2\n宽：%3\n高：%4\n")
            .arg(point(f.rectangle.topLeft()),point(f.rectangle.bottomRight()),length(f.rectangle.width()),length(f.rectangle.height()));
        break;
    }
    case PrimitiveKind::Text: {
        const auto& t=board.texts[id.index];
        text=QStringLiteral("类型：文字\n内容：%1\n基准点\n%2\n字高：%3\n方向：%4°\n镜像：%5\n原始笔画宽：%6\n预览字体与命中框为近似值。\n")
            .arg(t.value,point(t.position),length(t.height),QString::number(t.direction*90),
                 t.mirrored?QStringLiteral("是"):QStringLiteral("否"),length(t.stroke));
        if (!boardTextFontAvailable()) text+=QStringLiteral("预览字体不可用，非空白文字仅显示虚框。\n");
        break;
    }
    }
    text+=QStringLiteral("\n图层编号：%1\n本图元序号：%2\n").arg(primitiveLayer(board,id)).arg(id.index+1);
    const auto source=primitiveSource(board,id);
    if (source.line>0) text+=QStringLiteral("源文件行：%1\n").arg(source.line);
    if (source.byteOffset>=0) text+=QStringLiteral("源文件字节偏移：0x%1\n").arg(source.byteOffset,0,16);
    if (source.component>=0 && source.component<board.components.size()) {
        const auto& c=board.components[source.component];
        text+=QStringLiteral("\n所属元件：%1\n封装：%2\n注释：%3\n元件原点\n%4\n").arg(c.designator,c.footprint,c.comment,point(c.origin));
    } else if (!board.sourceContext.isEmpty()) text+=QStringLiteral("\n来源：%1\n").arg(board.sourceContext);
    else text+=QStringLiteral("\n所属：自由图元\n");
    return text+QStringLiteral("\n全部属性仅供查看，不可编辑；未建立网络连通性或生产校验。");
}

QTransform ComponentProjection::rotation(int quarterTurns) const {
    QTransform transform;
    transform.translate(origin.x(), origin.y());
    transform.rotate(90.0 * quarterTurns);
    transform.translate(-origin.x(), -origin.y());
    return transform;
}

ComponentProjection ComponentProjection::rotated(int quarterTurns) const {
    const auto transform = rotation(quarterTurns);
    ComponentProjection result = *this;
    result.bounds = transform.mapRect(bounds);
    // 四分之一转只交换坐标轴及符号；对角两点仍然给出全部坐标极值。
    const auto span = QRectF(transform.map(minimum), transform.map(maximum)).normalized();
    result.minimum = span.topLeft();
    result.maximum = span.bottomRight();
    return result;
}

std::optional<QPointF> ComponentProjection::targetOrigin(QPoint delta) const {
    const auto low = minimumDelta(), high = maximumDelta();
    if (delta.x() < low.x() || delta.y() < low.y() || delta.x() > high.x() || delta.y() > high.y()) return {};
    return origin + delta;
}

std::optional<ComponentProjection> componentProjection(const BoardDocument& board, qsizetype index) {
    if (index < 0 || index >= board.components.size()) return {};
    ComponentProjection result;
    result.origin = result.minimum = result.maximum = board.components[index].origin;
    // 约束的是记录坐标，不是线宽、焊盘外缘或近似文字框。
    auto point = [&](QPointF p) {
        result.minimum = {qMin(result.minimum.x(), p.x()), qMin(result.minimum.y(), p.y())};
        result.maximum = {qMax(result.maximum.x(), p.x()), qMax(result.maximum.y(), p.y())};
    };
    const auto& component = board.components[index];
    if (component.sourceLine > 0) {
        point(component.commentLabel.position);
        point(component.designatorLabel.position);
    }
    auto include = [&](PrimitiveKind kind, const auto& items, auto coordinates) {
        for (qsizetype i = 0; i < items.size(); ++i) {
            if (items[i].source.component != index) continue;
            const PrimitiveId id{kind, i};
            result.members.append(id);
            coordinates(items[i]);
            const auto box = primitiveBounds(board, id);
            if (!box.isEmpty()) result.bounds = result.bounds.united(box);
        }
    };
    include(PrimitiveKind::Track, board.tracks, [&](const Track& t) { point(t.start); point(t.end); });
    auto center = [&](const auto& item) { point(item.center); };
    include(PrimitiveKind::Pad, board.pads, center);
    include(PrimitiveKind::Via, board.vias, center);
    include(PrimitiveKind::Arc, board.arcs, center);
    include(PrimitiveKind::Fill, board.fills, [&](const Fill& f) { point(f.rectangle.topLeft()); point(f.rectangle.bottomRight()); });
    include(PrimitiveKind::Text, board.texts, [&](const BoardText& t) { point(t.position); });
    if (result.bounds.isEmpty()) result.bounds = centered(result.origin, 1, 1);
    return result;
}

QRectF componentBounds(const BoardDocument& board, qsizetype index) {
    const auto projection = componentProjection(board, index);
    return projection ? projection->bounds : QRectF();
}

QString componentDescription(const BoardDocument& board, qsizetype index) {
    if (index<0 || index>=board.components.size()) return QStringLiteral("尚未定位元件。");
    const auto& c=board.components[index];
    return QStringLiteral("类型：元件定位\n标号：%1\n封装：%2\n注释：%3\n元件原点\n%4\n放置属性：%5（原值）\n\n"
        "仅定位视图，不移动元件。定位框包括标签，可能大于实际封装；隐藏图层不会自动开启。\n"
        "没有图元的元件按原点定位，不能由此推断封装尺寸。\n\n全部属性只读。")
        .arg(c.designator,c.footprint,c.comment,point(c.origin),QString::number(c.placement));
}

void BoardHitTester::setDocument(std::shared_ptr<const BoardDocument> document) {
    m_document=std::move(document);
    m_layers = {};
    if (!m_document) return;
    const auto& board=*m_document;
    auto append=[&](PrimitiveKind kind, qsizetype count) {
        for (qsizetype index=0;index<count;++index) {
            const PrimitiveId id{kind,index};
            const int layer=primitiveLayer(board,id);
            if (layer < 1 || layer >= int(m_layers.size())) continue;
            const auto box=primitiveBounds(board,id);
            if (!box.isEmpty()) m_layers[layer].append({id,box});
        }
    };
    // 每层内部须保持渲染器的类型顺序和原始下标顺序。
    append(PrimitiveKind::Fill,board.fills.size());
    append(PrimitiveKind::Track,board.tracks.size());
    append(PrimitiveKind::Arc,board.arcs.size());
    append(PrimitiveKind::Pad,board.pads.size());
    append(PrimitiveKind::Via,board.vias.size());
    append(PrimitiveKind::Text,board.texts.size());
}

QList<PrimitiveId> BoardHitTester::hitTest(const QPointF& position, qreal toleranceMil, const QSet<int>& visible) const {
    QList<PrimitiveId> result;
    if (!m_document || !std::isfinite(position.x()) || !std::isfinite(position.y()) ||
        !std::isfinite(toleranceMil) || toleranceMil<0) return result;
    for (auto layer=boardLayerDrawOrder.crbegin();layer!=boardLayerDrawOrder.crend();++layer) {
        if (!visible.contains(*layer)) continue;
        const auto& items=m_layers[*layer];
        for (auto item=items.crbegin();item!=items.crend();++item) {
            if (!item->bounds.adjusted(-toleranceMil,-toleranceMil,toleranceMil,toleranceMil).contains(position)) continue;
            // 低倍率下容差可能大于整个图元；对闭合轮廓再描粗边会产生空洞或越界。
            if (item->id.kind==PrimitiveKind::Track) {
                const auto& track=m_document->tracks[item->id.index];
                if (segmentDistance(position,track.start,track.end)<=track.width/2.0+toleranceMil) result.append(item->id);
                continue;
            }
            if (item->id.kind==PrimitiveKind::Pad) {
                if (padHit(m_document->pads[item->id.index],position,toleranceMil)) result.append(item->id);
                continue;
            }
            if (item->id.kind==PrimitiveKind::Via) {
                const auto& via=m_document->vias[item->id.index];
                const auto d=position-via.center;
                if (std::hypot(d.x(),d.y())<=via.diameter/2.0+toleranceMil) result.append(item->id);
                continue;
            }
            if (item->id.kind==PrimitiveKind::Arc) {
                if (arcHit(m_document->arcs[item->id.index],position,toleranceMil)) result.append(item->id);
                continue;
            }
            const auto outline=primitiveOutline(*m_document,item->id);
            if (outline.contains(position) || (toleranceMil>0 && stroke(outline,2*toleranceMil).contains(position))) result.append(item->id);
        }
    }
    return result;
}
}

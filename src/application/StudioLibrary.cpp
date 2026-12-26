#include "application/StudioBoard.h"
#include "domain/FootprintLibrary.h"
#include "geometry/PrimitiveHit.h"
#include "io/LegacyLibraryReader.h"
#include <QMap>
#include <QSet>

namespace pt {
namespace {
bool ascii(const QString& text, int limit, bool spaces = false) {
    if (text.size() > limit || (!spaces && text.isEmpty())) return false;
    for (auto c : text) if (c.unicode() < (spaces ? 32 : 33) || c.unicode() > 126) return false;
    return true;
}
QByteArray xy(QPointF p) { return QByteArray::number(int(p.x())) + ' ' + QByteArray::number(int(p.y())); }
}

void StudioPart::mirrorGeometry(BoardDocument& board) {
    const auto axis = board.components.first().origin.x();
    const auto mirror = [axis](QPointF p) { return QPointF(2*axis - p.x(), p.y()); };
    const auto layer = [](int n) { return n == 1 ? 6 : n == 6 ? 1 : n == 7 ? 8 : n == 8 ? 7 : n; };
    for (auto& p : board.pads) {
        p.center = mirror(p.center);
        p.layer = layer(p.layer);
    }
    for (auto& t : board.tracks) {
        t.start = mirror(t.start);
        t.end = mirror(t.end);
        t.layer = layer(t.layer);
    }
    for (auto& a : board.arcs) {
        a.center = mirror(a.center);
        a.layer = layer(a.layer);
        a.quadrants = ((a.quadrants & 5) << 1) | ((a.quadrants & 10) >> 1);
    }
    for (auto& f : board.fills) {
        f.rectangle = QRectF(mirror(f.rectangle.topLeft()), mirror(f.rectangle.bottomRight())).normalized();
        f.layer = layer(f.layer);
    }
}

BoardDocument StudioPart::placed() const {
    if (!definition || definition->components.size() != 1) return {};
    auto result = *definition;
    if (flipped) mirrorGeometry(result);
    const auto delta = origin - definition->components.first().origin.toPoint();
    if ((!delta.isNull() || turns) && !transformComponentGeometry(result, 0, delta, turns)) return {};
    return result;
}

QString StudioPart::validateInstance(int width, int height) const {
    if (!ascii(reference, 16) || reference.contains('-') || !ascii(comment, 32, true) || !ascii(footprint, 15, true)
        || footprint.trimmed().isEmpty() || footprint == QStringLiteral("AXIAL300"))
        return QStringLiteral("请检查位号、封装名与备注。位号限 16 个非空格 ASCII 字符，不含连字符；备注限 32 个可打印 ASCII 字符。");
    const QRectF board(0,0,width,height);
    if (!board.contains(origin)) return QStringLiteral("元件原点越界。");
    const auto b = placed();
    if (b.pads.isEmpty() || b.primitiveCount() > 512 || !b.texts.isEmpty() || !b.vias.isEmpty())
        return QStringLiteral("当前仅支持带引脚的封装，最多 512 个成员，不含库文字或过孔。");
    QSet<QString> names;
    bool anchored = false;
    for (const auto& pin : b.pads) {
        if (!ascii(pin.name,13) || pin.name.contains('-') || names.contains(pin.name.toUpper()))
            return QStringLiteral("引脚名须唯一，且为不含空格和连字符的 ASCII。");
        names.insert(pin.name.toUpper());
        if (pin.center == origin) anchored = true;
        if (pin.planeFlags || pin.shape < 1 || pin.shape > 4 || pin.width < 2 || pin.height < 2
            || pin.width > 400 || pin.height > 400 || (pin.layer != 1 && pin.layer != 6 && pin.layer != 13)
            || (pin.layer == 13 ? pin.drill <= 0 || pin.drill >= qMin(pin.width,pin.height) : pin.drill != 0))
            return QStringLiteral("此封装包含未支持的孔型、图层、尺寸或平面标志。");
    }
    if (!anchored) return QStringLiteral("落点必须对应明确的锚点引脚。");
    const auto silk = [](int layer) { return layer == 7 || layer == 8; };
    for (const auto& t : b.tracks) if (!silk(t.layer) || t.start == t.end || t.extra) return QStringLiteral("仅支持简单丝印轮廓线。");
    for (const auto& a : b.arcs) if (!silk(a.layer)) return QStringLiteral("仅支持丝印轮廓弧。");
    for (const auto& f : b.fills) if (!silk(f.layer)) return QStringLiteral("仅支持丝印填充。");
    if (!board.contains(b.bounds())) return QStringLiteral("元件外框超出画板，未放置。");
    return {};
}

bool StudioPart::hit(QPointF point, int layer, double tolerance) const {
    const auto b = placed();
    const int silk = layer == 1 ? 7 : 8;
    for (const auto& pin : b.pads) if ((pin.layer == 13 || pin.layer == layer) && padHit(pin,point,tolerance)) return true;
    for (const auto& t : b.tracks) if (t.layer == silk && segmentDistance(point,t.start,t.end) <= tolerance+t.width/2.0) return true;
    for (const auto& a : b.arcs) if (a.layer == silk && arcHit(a,point,tolerance)) return true;
    for (const auto& f : b.fills) if (f.layer == silk && f.rectangle.contains(point)) return true;
    return false;
}

QByteArray StudioPart::encodeInstance() const {
    const auto b = placed();
    const auto n = [](int v) { return QByteArray::number(v); };
    QByteArray bytes = "COMP\r\n" + reference.toLatin1() + "\r\n" + footprint.toLatin1() + "\r\n" + comment.toLatin1() + "\r\n";
    bytes += (xy(origin) + " 11 " + n(turns + (flipped ? 16 : 0)) + (flipped ? " 1 8\r\n" : " 1 7\r\n")).repeated(2) + xy(origin) + " 2 2 2\r\n";
    QMap<qsizetype,QByteArray> members;
    for (const auto& p : b.pads) members[p.source.line] = "CP\r\n" + xy(p.center) + ' ' + n(p.width) + ' ' + n(p.height)
        + ' ' + n(p.shape) + ' ' + n(p.drill) + " 0 " + n(p.layer) + "\r\n" + p.name.toLatin1() + "\r\n";
    for (const auto& t : b.tracks) members[t.source.line] = "CT\r\n" + xy(t.start) + ' ' + xy(t.end) + ' ' + n(t.width) + ' ' + n(t.layer) + "\r\n";
    for (const auto& a : b.arcs) members[a.source.line] = "CA\r\n" + xy(a.center) + ' ' + n(a.radius) + ' ' + n(a.quadrants) + ' ' + n(a.width) + ' ' + n(a.layer) + "\r\n";
    for (const auto& f : b.fills) members[f.source.line] = "CF\r\n" + xy(f.rectangle.topLeft()) + ' ' + xy(f.rectangle.bottomRight()) + ' ' + n(f.layer) + "\r\n";
    for (const auto& member : members) bytes += member;
    return bytes + "ENDCOMP\r\n";
}

bool StudioSession::placeFootprint(const FootprintLibrary& library, int slot, const QString& anchor, QPoint target,
                                   const QString& reference, const QString& comment, int turns, QString* error) {
    auto fail = [&](const QString& reason) { if (error) *error = reason; return false; };
    const auto checked = LegacyLibraryReader::parse(library.sourceBytes);
    if (!checked.succeeded() || checked.library->sha256 != library.sha256) return fail(QStringLiteral("库快照与摘要不符。"));
    for (const auto& entry : checked.library->entries) {
        if (entry.slot != slot) continue;
        if (!entry.preview || !entry.error.isEmpty() || entry.endRecord <= entry.firstRecord) return fail(QStringLiteral("封装无法完整解码。"));
        auto definition = std::make_shared<BoardDocument>(*entry.preview);
        Component c;
        bool found = false;
        for (const auto& p : entry.preview->pads) if (p.name == anchor) { c.origin = p.center; found = true; }
        if (!found) return fail(QStringLiteral("请选择锚点引脚。"));
        definition->components.append(c);
        const auto bind = [](auto& list) {
            for (auto& item : list) {
                item.source.component = 0;
                item.source.line = item.source.byteOffset / LegacyLibraryReader::recordSize;
            }
        };
        bind(definition->tracks); bind(definition->pads); bind(definition->arcs); bind(definition->fills);
        auto candidate = m_document;
        candidate.parts.append({m_nextPart, target, turns, reference, entry.name, comment, definition});
        if (!commit(std::move(candidate),error)) return false;
        ++m_nextPart;
        return true;
    }
    return fail(QStringLiteral("库目录槽不存在。"));
}

}

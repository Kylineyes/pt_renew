#include "application/StudioBoard.h"
#include "domain/FootprintLibrary.h"
#include "geometry/PrimitiveHit.h"
#include "io/LegacyLibraryReader.h"
#include "io/LegacyPcbReader.h"
#include "application/NetlistMapping.h"
#include <algorithm>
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

QString StudioPart::validateInstance(int width, int height, QPoint lower) const {
    if (!ascii(reference, 16) || reference.contains('-') || !ascii(comment, 32, true) || !ascii(footprint, 15, true)
        || footprint.trimmed().isEmpty() || footprint == QStringLiteral("AXIAL300"))
        return QStringLiteral("请检查位号、封装名与备注。位号限 16 个非空格 ASCII 字符，不含连字符；备注限 32 个可打印 ASCII 字符。");
    const QRectF board(lower,QSizeF(width,height));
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
    const int silk = overlayFor(layer);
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

std::shared_ptr<const BoardDocument> StudioPart::libraryDefinition(const LibraryEntry& entry, const QString& anchor) {
    if (!entry.preview || !entry.error.isEmpty() || entry.primitiveCount > 512 || entry.endRecord <= entry.firstRecord) return {};
    auto definition = std::make_shared<BoardDocument>(*entry.preview);
    Component c;
    bool found = false;
    for (const auto& p : entry.preview->pads) if (p.name == anchor) { c.origin = p.center; found = true; }
    if (!found) return {};
    definition->components.append(c);
    const auto bind = [](auto& list) {
        for (auto& item : list) {
            item.source.component = 0;
            item.source.line = item.source.byteOffset / LegacyLibraryReader::recordSize;
        }
    };
    bind(definition->tracks); bind(definition->pads); bind(definition->arcs); bind(definition->fills);
    return definition;
}

bool StudioSession::explodePart(int number, QString* error) {
    auto candidate = m_document;
    auto id = m_nextId;
    for (qsizetype i=0; i<m_document.parts.size(); ++i) {
        const auto& part = m_document.parts.at(i);
        if (part.number != number) continue;
        candidate.parts.removeAt(i);
        if (!part.definition) {
            candidate.holes.append({part.origin,80,30,false,id++,80,1,13,QStringLiteral("1")});
            candidate.holes.append({part.second(),80,30,false,id++,80,1,13,QStringLiteral("2")});
        } else {
            const auto b = part.placed();
            for (const auto& p : b.pads) candidate.holes.append({p.center.toPoint(),p.width,p.drill,false,id++,p.height,p.shape,p.layer,p.name});
            for (const auto& t : b.tracks) candidate.tracks.append({t.start.toPoint(),t.end.toPoint(),id++,t.width,t.layer});
            for (const auto& a : b.arcs) candidate.arcs.append({a.center.toPoint(),a.radius,a.quadrants,a.width,a.layer,id++});
            for (const auto& f : b.fills) candidate.zones.append({f.rectangle.topLeft().toPoint(),f.rectangle.bottomRight().toPoint(),f.layer,id++});
        }
        if (!commit(std::move(candidate),error,false)) return false;
        m_nextId = id;
        return true;
    }
    if (error) *error = QStringLiteral("未找到待拆元件。");
    return false;
}

bool StudioSession::populate(const Netlist& net, const FootprintLibrary& library, int clearance, int grid, QString* error) {
    auto fail = [&](const QString& reason) { if (error) *error = reason; return false; };
    if (net.components.isEmpty() || net.components.size() > 512 || clearance < 1 || clearance > 1000 || grid < 25 || grid > 1000)
        return fail(QStringLiteral("需要 1–512 项元件声明、1–1000 mil 间距和 25–1000 mil 网格。"));
    const auto checked = LegacyLibraryReader::parse(library.sourceBytes);
    if (!checked.succeeded() || checked.library->sha256 != library.sha256) return fail(QStringLiteral("库快照与摘要不符。"));
    QHash<QString,QList<qsizetype>> choices;
    const auto& entries = checked.library->entries;
    for (qsizetype i = 0; i < entries.size(); ++i) choices[entries.at(i).name].append(i);
    QHash<QString,QString> present;
    for (const auto& p : m_document.parts) present.insert(p.designator(),p.definition ? p.footprint : QStringLiteral("AXIAL300"));
    QList<QRectF> occupied;
    for (qsizetype i = 0; i < m_document.firstText()+m_document.texts.size(); ++i) occupied.append(m_document.itemBounds(i));
    QSet<QString> declared;
    auto candidate = m_document;
    int next = m_nextPart;
    int budget = 5000000;
    for (const auto& component : net.components) {
        const auto& ref = component.designator;
        if (declared.contains(ref.toUpper())) return fail(QStringLiteral("重复声明：") + ref);
        declared.insert(ref.toUpper());
        for (const auto& field : component.additionalFields)
            if (!field.trimmed().isEmpty()) return fail(QStringLiteral("元件有未解释附加字段：") + ref);
        if (present.contains(ref)) {
            if (present.value(ref) != component.footprint) return fail(QStringLiteral("已有元件封装不符：") + ref);
            continue;
        }
        const auto indices = choices.value(component.footprint);
        if (indices.size() != 1) return fail(QStringLiteral("库中找不到唯一封装：") + component.footprint);
        const auto& entry = entries.at(indices.first());
        const auto definition = StudioPart::libraryDefinition(entry,QStringLiteral("1"));
        if (!definition) return fail(QStringLiteral("封装无有效 1 脚或解码失败：") + ref);
        const auto local = definition->bounds().translated(-definition->components.first().origin);
        const auto envelope = local.adjusted(-clearance,-clearance,clearance,clearance);
        bool placed = false;
        for (int y = 0; y <= candidate.height && !placed; y += grid) {
            for (int x = 0; x <= candidate.width; x += grid) {
                if (--budget < 0) return fail(QStringLiteral("排件搜索达到上限，请增大网格或分批放置。"));
                const auto box = envelope.translated(x,y);
                if (!QRectF(0,0,candidate.width,candidate.height).contains(box)) continue;
                bool blocked = false;
                for (const auto& obstacle : std::as_const(occupied)) {
                    if (--budget < 0) return fail(QStringLiteral("排件比较达到上限，请增大网格或分批放置。"));
                    if (obstacle.intersects(box)) { blocked = true; break; }
                }
                if (blocked) continue;
                if (!candidate.outline.isEmpty()) {
                    budget -= int(candidate.outline.size())*4;
                    if (candidate.edgeClearance(box) <= 0) continue;
                }
                candidate.parts.append({next++, {x,y}, 0, ref, entry.name, component.comment, definition});
                occupied.append(local.translated(x,y));
                placed = true;
                break;
            }
        }
        if (!placed) return fail(QStringLiteral("网格中没有足够空间：") + ref);
    }
    if (next == m_nextPart) return fail(QStringLiteral("所有声明元件均已在板上。"));
    if (const auto reason = candidate.validate(); !reason.isEmpty()) return fail(reason);
    const auto read = LegacyPcbReader::parse(candidate.encode());
    if (!read.succeeded()) return fail(read.error);
    const auto map = mapNetlist(net,read.document.get());
    if (map.missing || map.ambiguous || map.conflicting || map.duplicates)
        return fail(QStringLiteral("候选含缺失、歧义、跨网或重复引脚，未放置。"));
    if (!commit(std::move(candidate),error)) return false;
    m_nextPart = next;
    return true;
}

bool StudioSession::replaceFootprint(int number, quint64 revision, const FootprintLibrary& library, int slot,
                                     const QString& anchor, QString* error) {
    const auto fail = [&](const QString& reason) { if (error) *error = reason; return false; };
    if (revision != m_revision) return fail(QStringLiteral("板图已改变，请重新选择元件。"));
    const auto checked = LegacyLibraryReader::parse(library.sourceBytes);
    if (!checked.succeeded() || checked.library->sha256 != library.sha256) return fail(QStringLiteral("库快照与摘要不符。"));
    const auto& entries = checked.library->entries;
    const auto match = std::find_if(entries.cbegin(), entries.cend(), [slot](const auto& entry) { return entry.slot == slot; });
    if (match == entries.cend()) return fail(QStringLiteral("库目录槽不存在。"));
    const auto definition = StudioPart::libraryDefinition(*match, anchor);
    if (!definition) return fail(QStringLiteral("封装无法解码或指定锚点不存在。"));
    auto candidate = m_document;
    for (auto& part : candidate.parts) {
        if (part.number != number) continue;
        const auto original = part;
        auto oldPads = original.placed().pads;
        if (!original.definition) {
            oldPads.append({original.origin,80,80,1,30,0,13,QStringLiteral("1"),{}});
            oldPads.append({original.second(),80,80,1,30,0,13,QStringLiteral("2"),{}});
            part.reference = original.designator();
            part.comment = QStringLiteral("R");
        }
        part.definition = definition;
        part.footprint = match->name;
        if (const auto reason = part.validateInstance(candidate.width,candidate.height); !reason.isEmpty()) return fail(reason);
        const auto next = part.placed();
        if (oldPads.size() != next.pads.size()) return fail(QStringLiteral("引脚数不一致，不能替换。"));
        QMap<QString,Pad> oldByName;
        for (const auto& pad : oldPads) oldByName.insert(pad.name,pad);
        for (const auto& pad : next.pads) {
            const auto old = oldByName.constFind(pad.name);
            if (old == oldByName.cend() || old->center != pad.center || old->layer != pad.layer || old->shape != pad.shape
                || old->width != pad.width || old->height != pad.height || old->drill != pad.drill || old->planeFlags != pad.planeFlags)
                return fail(QStringLiteral("引脚 %1 的名称、板上位置、层或铜孔尺寸不匹配，请核对锚点与封装。").arg(pad.name));
        }
        if (original.definition && original.encodeInstance() == part.encodeInstance()) return fail(QStringLiteral("封装与当前实例完全相同。"));
        if (const auto reason = candidate.validate(); !reason.isEmpty()) return fail(reason);
        QString reason;
        if (!StudioDocument::decode(candidate.encode(), &reason)) return fail(reason);
        return commit(std::move(candidate),error,false);
    }
    return fail(QStringLiteral("找不到待替换元件。"));
}

bool StudioSession::placeFootprint(const FootprintLibrary& library, int slot, const QString& anchor, QPoint target,
                                   const QString& reference, const QString& comment, int turns, QString* error) {
    auto fail = [&](const QString& reason) { if (error) *error = reason; return false; };
    const auto checked = LegacyLibraryReader::parse(library.sourceBytes);
    if (!checked.succeeded() || checked.library->sha256 != library.sha256) return fail(QStringLiteral("库快照与摘要不符。"));
    for (const auto& entry : checked.library->entries) {
        if (entry.slot != slot) continue;
        const auto definition = StudioPart::libraryDefinition(entry,anchor);
        if (!definition) return fail(QStringLiteral("封装无法解码或指定锚点不存在。"));
        auto candidate = m_document;
        candidate.parts.append({m_nextPart, target, turns, reference, entry.name, comment, definition});
        if (!commit(std::move(candidate),error)) return false;
        ++m_nextPart;
        return true;
    }
    return fail(QStringLiteral("库目录槽不存在。"));
}

}

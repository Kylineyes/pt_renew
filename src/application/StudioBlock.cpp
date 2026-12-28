#include "application/StudioBoard.h"
#include "io/LegacyPcbReader.h"
#include <QSet>
#include <QtMath>
#include <algorithm>
#include <numeric>
#include <tuple>
#include <type_traits>

namespace pt {
namespace {
bool belongs(const StudioObject& object, int layer) {
    if (!layer) return true;
    return std::visit([layer](const auto& obj) {
        using T = std::decay_t<decltype(obj)>;
        if constexpr (std::is_same_v<T,StudioPart>) return false;
        else return obj.layer == layer || obj.layer == overlayFor(layer);
    },object);
}
void move(StudioItem& t, QPoint d) { t.start += d; t.end += d; }
void move(StudioArc& a, QPoint d) { a.center += d; }
void move(StudioHole& h, QPoint d) { h.center += d; }
void move(StudioText& t, QPoint d) { t.position += d; }
void move(StudioZone& z, QPoint d) { z.low += d; z.high += d; }
void move(StudioPart& p, QPoint d) { p.origin += d; }
}

QMap<qsizetype,qsizetype> StudioDocument::redundantTracks(int layer, bool contained) const {
    struct Interval { int start, end; qsizetype row; };
    using Line = std::tuple<int,int,int,int,qint64>;
    QMap<Line,QList<Interval>> lines;
    for (qsizetype row = 0; row < tracks.size(); ++row) {
        const auto& t = tracks.at(row);
        if (!signalLayer(t.layer) || (layer && layer != t.layer)) continue;
        int dx = t.end.x() - t.start.x(), dy = t.end.y() - t.start.y();
        const int divisor = std::gcd(dx,dy);
        if (!divisor) continue;
        dx /= divisor;
        dy /= divisor;
        if (dx < 0 || (dx == 0 && dy < 0)) { dx = -dx; dy = -dy; }
        // 同一支撑直线以最简整数方向和叉积为键，斜线不做浮点容差合并。
        const auto cross = qint64(dx)*t.start.y() - qint64(dy)*t.start.x();
        const int a = dx ? t.start.x() : t.start.y();
        const int b = dx ? t.end.x() : t.end.y();
        lines[{t.layer,t.width,dx,dy,cross}].append({qMin(a,b),qMax(a,b),row});
    }
    QMap<qsizetype,qsizetype> removed;
    for (auto& spans : lines) {
        std::sort(spans.begin(),spans.end(),[](const Interval& a, const Interval& b) {
            if (a.start != b.start) return a.start < b.start;
            if (a.end != b.end) return a.end > b.end;
            return a.row < b.row;
        });
        auto keep = spans.first();
        for (qsizetype i = 1; i < spans.size(); ++i) {
            const auto& span = spans.at(i);
            if (contained ? span.end <= keep.end : span.start == keep.start && span.end == keep.end)
                removed.insert(span.row,keep.row);
            else keep = span;
        }
    }
    return removed;
}

QList<qsizetype> StudioDocument::blockRows(QRectF area, int layer, bool outside) const {
    QList<qsizetype> rows;
    area = area.normalized();
    if (area.isEmpty() || (layer && !signalLayer(layer))) return rows;
    for (qsizetype row=0; row<itemCount(); ++row) {
        if (!belongs(*item(row),layer)) continue;
        const auto bounds = itemBounds(row);
        const bool disjoint = bounds.right()<area.left() || bounds.left()>area.right()
                           || bounds.bottom()<area.top() || bounds.top()>area.bottom();
        if (outside ? disjoint : area.contains(bounds)) rows.append(row);
    }
    return rows;
}

QByteArray StudioDocument::blockBytes(QRectF area, int layer) const {
    const auto rows = blockRows(area, layer);
    if (rows.isEmpty()) return {};
    const QSet<qsizetype> selected(rows.cbegin(), rows.cend());
    StudioDocument block;
    area = area.normalized();
    if (!QRectF(0,0,width,height).contains(area)) return {};
    block.width = qMax(200, qCeil(area.width()));
    block.height = qMax(200, qCeil(area.height()));
    const auto delta = -area.topLeft().toPoint();
    qsizetype row = 0;
    const auto collect = [&](const auto& items, auto& destination) {
        for (auto item : items) {
            if (!selected.contains(row++)) continue;
            move(item,delta);
            destination.append(item);
        }
    };
    collect(tracks,block.tracks); collect(holes,block.holes); collect(parts,block.parts);
    collect(zones,block.zones); collect(arcs,block.arcs); collect(texts,block.texts);
    const auto bytes = block.encode();
    if (bytes.isEmpty()) return {};
    return "PT RENEW BLOCK 1\r\n" + bytes;
}

QByteArray StudioDocument::pcbBlockBytes(QRectF area, int layer) const {
    const auto block = blockBytes(area,layer);
    if (block.isEmpty()) return {};
    const auto bytes = block.mid(QByteArrayLiteral("PT RENEW BLOCK 1\r\n").size());
    const auto read = LegacyPcbReader::parseWithLayout(bytes);
    if (!read.succeeded() || read.layout.topLevelRecords.size() < 6) return {};
    // 独立矩形块的前四段是临时板框，不属于被选中的图元。
    const auto payload = bytes.mid(read.layout.topLevelRecords.at(4).beginOffset);
    const auto raw = "PCB FILE 4\r\n" + payload;
    const auto check = LegacyPcbReader::parseWithLayout(raw);
    if (!check.succeeded() || check.layout.topLevelRecords.size() != read.layout.topLevelRecords.size()-4) return {};
    return raw;
}

std::optional<StudioObject> StudioSession::lastPlacement() const {
    return m_history.canUndo() ? m_history.previous().placement : std::nullopt;
}

bool StudioSession::repeatPlacement(int count, QPoint offset, QString* error) {
    auto object = lastPlacement();
    if (!object || count < 1 || count > 1000 || offset.isNull() || offset.x() < -10000 || offset.x() > 10000
        || offset.y() < -10000 || offset.y() > 10000) {
        if (error) *error = QStringLiteral("请先放置单个对象，并设置有效次数和非零偏移。");
        return false;
    }
    auto candidate = m_document;
    auto nextId = m_nextId;
    auto nextPart = m_nextPart;
    QSet<QString> names;
    for (const auto& p : m_document.parts) names.insert(p.designator().toUpper());
    std::visit([&](auto& item) {
        using T = std::decay_t<decltype(item)>;
        for (int i=0; i<count; ++i) {
            move(item,offset);
            if constexpr (std::is_same_v<T,StudioPart>) {
                do {
                    item.number = nextPart++;
                    if (item.definition) item.reference = QStringLiteral("U%1").arg(item.number);
                } while (names.contains(item.designator().toUpper()));
                names.insert(item.designator().toUpper());
                candidate.parts.append(item);
            } else {
                item.id = nextId++;
                if constexpr (std::is_same_v<T,StudioItem>) candidate.tracks.append(item);
                if constexpr (std::is_same_v<T,StudioHole>) candidate.holes.append(item);
                if constexpr (std::is_same_v<T,StudioZone>) candidate.zones.append(item);
                if constexpr (std::is_same_v<T,StudioText>) candidate.texts.append(item);
                if constexpr (std::is_same_v<T,StudioArc>) candidate.arcs.append(item);
            }
        }
    },*object);
    if (!commit(std::move(candidate),error,false)) return false;
    m_history.last().placement = object;
    m_nextId = nextId;
    m_nextPart = nextPart;
    return true;
}

bool StudioSession::insertBlock(const QByteArray& bytes, QPoint anchor, QString* error) {
    const QByteArray magic("PT RENEW BLOCK 1\r\n");
    if (!bytes.startsWith(magic) || bytes.size() > 8*1024*1024 || anchor.x() < 0 || anchor.x() > m_document.width
        || anchor.y() < 0 || anchor.y() > m_document.height) {
        if (error) *error = QStringLiteral("块头、长度或插入位置不正确。");
        return false;
    }
    const auto block = StudioDocument::decode(bytes.mid(magic.size()),error);
    if (!block) return false;
    if (block->itemCount() == 0 || !block->outline.isEmpty()) {
        if (error) *error = QStringLiteral("仅接受非空的独立矩形块文件。");
        return false;
    }
    return appendBlock(*block,anchor,error);
}

bool StudioSession::insertPcbBlock(const QByteArray& bytes, QPoint anchor, QString* error) {
    const auto fail = [&](const QString& message) { if (error) *error = message; return false; };
    if (bytes.size() > 8*1024*1024 || !QRectF(0,0,m_document.width,m_document.height).contains(anchor))
        return fail(QStringLiteral("PCB 块超过 8 MiB 或插入坐标无效。"));
    const auto source = LegacyPcbReader::parseWithLayout(bytes);
    if (!source.succeeded()) return fail(source.error);
    const auto& board = *source.document;
    if (board.embeddedNetlist || board.components.size() > 512 || source.layout.topLevelRecords.size() > 10001)
        return fail(QStringLiteral("块包含内嵌网络或记录过多，未插入。"));
    StudioDocument block;
    for (const auto& line : board.tracks) {
        if (line.source.component >= 0) continue;
        if (!artworkLayer(line.layer) || line.extra.value_or(0) != 0)
            return fail(QStringLiteral("块含板框、特殊层走线或非零附加字段，不能无损转为独立图元。"));
        block.tracks.append({line.start.toPoint(),line.end.toPoint(),0,line.width,line.layer});
    }
    qsizetype pad = 0, via = 0;
    QByteArray components;
    for (const auto& record : source.layout.topLevelRecords) {
        if (record.tag == "FP") {
            while (pad < board.pads.size() && board.pads.at(pad).source.component >= 0) ++pad;
            if (pad >= board.pads.size()) return fail(QStringLiteral("焊盘记录归属不符。"));
            const auto& p = board.pads.at(pad++);
            if (p.planeFlags) return fail(QStringLiteral("块含未解释焊盘平面标志。"));
            block.holes.append({p.center.toPoint(),p.width,p.drill,false,0,p.height,p.shape,p.layer,p.name});
        } else if (record.tag == "FV") {
            while (via < board.vias.size() && board.vias.at(via).source.component >= 0) ++via;
            if (via >= board.vias.size()) return fail(QStringLiteral("过孔记录归属不符。"));
            const auto& v = board.vias.at(via++);
            block.holes.append({v.center.toPoint(),v.diameter,v.drill,true,0});
        } else if (record.tag == "COMP") {
            auto chunk = bytes.mid(record.beginOffset,record.endOffset-record.beginOffset);
            chunk.replace("\r\n","\n");
            chunk.replace("\n","\r\n");
            components += chunk;
        }
    }
    if (!components.isEmpty()) {
        StudioDocument frame;
        frame.width = frame.height = 50000;
        auto framed = frame.encode();
        framed.insert(framed.lastIndexOf("ENDPCB\r\n"),components);
        const auto decoded = StudioDocument::decode(framed,error);
        if (!decoded || decoded->parts.size() != board.components.size())
            return fail(QStringLiteral("块中有独立画板不能完整重建的元件或标签字段。"));
        block.parts = decoded->parts;
    }
    for (const auto& z : board.fills) if (z.source.component < 0)
        block.zones.append({z.rectangle.topLeft().toPoint(),z.rectangle.bottomRight().toPoint(),z.layer,0});
    for (const auto& a : board.arcs) if (a.source.component < 0)
        block.arcs.append({a.center.toPoint(),a.radius,a.quadrants,a.width,a.layer,0});
    for (const auto& t : board.texts) if (t.source.component < 0)
        block.texts.append({t.position.toPoint(),t.value,t.height,t.direction,t.stroke,t.layer,t.mirrored,0});
    if (!block.itemCount() || block.itemCount()+1 != source.layout.topLevelRecords.size())
        return fail(QStringLiteral("PCB 块为空或含未处理的顶层记录。"));
    return appendBlock(block,anchor,error);
}

bool StudioSession::appendBlock(const StudioDocument& block, QPoint anchor, QString* error) {
    auto candidate = m_document;
    quint64 id = m_nextId;
    int number = m_nextPart;
    QSet<QString> names;
    for (const auto& p : candidate.parts) names.insert(p.designator().toUpper());
    const auto add = [&](const auto& items, auto& dest) {
        for (auto item : items) {
            if constexpr (std::is_same_v<decltype(item),StudioPart>) {
                do {
                    item.number = number++;
                    if (item.definition) item.reference = QStringLiteral("U%1").arg(item.number);
                } while (names.contains(item.designator().toUpper()));
                names.insert(item.designator().toUpper());
            } else item.id = id++;
            move(item,anchor);
            dest.append(item);
        }
    };
    add(block.tracks,candidate.tracks); add(block.holes,candidate.holes); add(block.parts,candidate.parts);
    add(block.zones,candidate.zones); add(block.arcs,candidate.arcs); add(block.texts,candidate.texts);
    if (!commit(std::move(candidate),error,false)) return false;
    m_nextPart = number;
    m_nextId = id;
    return true;
}

bool StudioSession::editBlock(const QList<qsizetype>& rows, quint64 revision, BlockAction action,
                              QPoint delta, int count, QString* error) {
    const auto fail = [error](const QString& reason) { if (error) *error = reason; return false; };
    if (revision != m_revision || rows.isEmpty()) return fail(QStringLiteral("选区为空或项目已变化。"));
    if (count < 1 || count > 256 || (action != BlockAction::Copy && count != 1)
        || (action != BlockAction::Remove && delta.isNull()) || delta.x() < -50000 || delta.x() > 50000
        || delta.y() < -50000 || delta.y() > 50000 || rows.size()*count > 10000)
        return fail(QStringLiteral("请输入有效的非零偏移或减少重复次数。"));
    const QSet<qsizetype> chosen(rows.cbegin(),rows.cend());
    if (chosen.size() != rows.size()) return fail(QStringLiteral("选区中存在重复项。"));
    for (auto row : rows) if (row < 0 || row >= m_document.itemCount()) return fail(QStringLiteral("选区超出清单范围。"));
    auto candidate = m_document;
    auto nextId = m_nextId;
    auto nextPart = m_nextPart;
    QSet<QString> names;
    for (const auto& p : m_document.parts) names.insert(p.designator().toUpper());
    qsizetype offset = 0;
    const auto edit = [&](auto& list) {
        const auto size = list.size();
        for (qsizetype i = size; i-- > 0;) {
            if (!chosen.contains(offset+i)) continue;
            if (action == BlockAction::Remove) list.removeAt(i);
            else if (action == BlockAction::Move) move(list[i],delta);
            else {
                for (int n=1; n<=count; ++n) {
                    auto copy = list.at(i);
                    if constexpr (std::is_same_v<decltype(copy),StudioPart>) {
                        do {
                            copy.number = nextPart++;
                            if (copy.definition) copy.reference = QStringLiteral("U%1").arg(copy.number);
                        } while (names.contains(copy.designator().toUpper()));
                        names.insert(copy.designator().toUpper());
                    } else copy.id = nextId++;
                    move(copy,delta*n);
                    list.append(copy);
                }
            }
        }
        offset += size;
    };
    edit(candidate.tracks); edit(candidate.holes); edit(candidate.parts);
    edit(candidate.zones); edit(candidate.arcs); edit(candidate.texts);
    if (!commit(std::move(candidate),error,false)) return false;
    m_nextId = nextId;
    m_nextPart = nextPart;
    return true;
}
}

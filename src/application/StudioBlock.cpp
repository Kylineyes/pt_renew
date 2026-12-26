#include "application/StudioBoard.h"
#include <QSet>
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

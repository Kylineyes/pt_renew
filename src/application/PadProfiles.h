#pragma once
#include "application/StudioBoard.h"
#include <QMap>

namespace pt {
struct LegacyPadType {
    QString name;
    int shape, type, x, y, drill;
};
class LegacyPadTable {
public:
    const QList<LegacyPadType>& entries() const { return m_entries; }
    QString add(const LegacyPadType& pad);
    QString replace(qsizetype row, const LegacyPadType& pad);
    QString mergeNamed(const LegacyPadTable& source, const QString& name);
    void remove(qsizetype row) { if (row >= 0 && row < m_entries.size()) m_entries.removeAt(row); }
    QString read(const QByteArray& data, bool merge);
    QByteArray encode() const;
private:
    QList<LegacyPadType> m_entries;
};

class PadProfiles {
public:
    const QMap<QString,StudioHole>& entries() const { return m_entries; }
    QString add(QString title, StudioHole pin);
    void remove(const QString& title) { m_entries.remove(title); }
    QByteArray encode() const;
    QString read(const QByteArray& data, bool merge);
private:
    QMap<QString,StudioHole> m_entries;
};
}

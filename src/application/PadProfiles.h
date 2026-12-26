#pragma once
#include "application/StudioBoard.h"
#include <QMap>

namespace pt {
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

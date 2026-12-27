#pragma once
#include <QByteArray>
#include <QMap>
#include <QStringList>

namespace pt {
struct Aperture {
    QString shape;
    int x = 0, y = 0, hole = 0;
    QString use;
};
class Apertures {
public:
    static constexpr int maxBytes = 256*1024;
    static QStringList shapes();
    static QStringList uses();
    const QMap<int,Aperture>& entries() const { return m_entries; }
    QString set(int oldCode, int code, const Aperture& value);
    void remove(int code) { m_entries.remove(code); }
    QString read(const QByteArray& bytes, bool merge);
    QByteArray encode() const;
private:
    QMap<int,Aperture> m_entries;
};
}

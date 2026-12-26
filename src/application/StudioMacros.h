#pragma once
#include <QMap>
#include <QString>
#include <QList>

namespace pt {
struct MacroStep {
    QString key;
    int value;
};
struct StudioMacro {
    QString name;
    QList<MacroStep> steps;
};
class StudioMacros {
public:
    const QMap<int,StudioMacro>& bindings() const { return m_bindings; }
    QString bind(int key, const StudioMacro& macro);
    void remove(int key) { m_bindings.remove(key); }
    QByteArray encode() const;
    QString load(const QByteArray& bytes, bool merge);
private:
    QMap<int,StudioMacro> m_bindings;
};
}

#pragma once
#include <QMap>
#include <QString>
#include <QList>
#include <QStringList>

namespace pt {
struct LegacyKey {
    QString name, trigger;
    QStringList tokens;
    QString shortcut() const;
    QString action(bool manual = false) const;
};
struct KeyExpansion {
    QStringList keys, commands;
    bool depthLimit = false, queueFull = false;
    QString reason, literal;
    QList<qsizetype> commandKeys;
    bool exclusive = false;
    // 供需要保留字面字段的调用方核对。整条别名转调不算改写序列中的字符。
    QString substitutedCharacter;
};
class LegacyKeyQueue {
public:
    static constexpr qsizetype capacity = 2000;
    QString enqueue(const KeyExpansion& plan);
    QString takeNext();
    qsizetype remainingKeys() const { return m_count; }
    void clear();
private:
    struct Step { QString command; qsizetype keys; };
    QList<Step> m_steps;
    qsizetype m_count = 0;
    bool m_exclusive = false;
};
class LegacyKeyTable {
public:
    enum class Target { Studio, MainCanvas };
    KeyExpansion expand(const QString& trigger, bool manual = false, Target target = Target::Studio) const;
    QString update(qsizetype index, const LegacyKey& macro);
    QString mergeDefinition(const LegacyKeyTable& source, qsizetype index);
    void erase(qsizetype index) { if (index >= 0 && index < m_entries.size()) m_entries.removeAt(index); }
    QString read(const QByteArray& bytes, bool merge);
    QByteArray encode() const;
    const QList<LegacyKey>& entries() const { return m_entries; }
private:
    QList<LegacyKey> m_entries;
};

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

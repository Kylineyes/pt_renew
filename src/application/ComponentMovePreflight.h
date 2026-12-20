#pragma once

#include "geometry/CopperConnectivity.h"

namespace pt {
class BoardEditSession;

// 仅验证受限的内部平移或旋转事务，不授予文件写出权限。
class ComponentMovePreflight final {
public:
    static ComponentMovePreflight check(const std::shared_ptr<const BoardDocument>& original,
                                        const std::shared_ptr<const BoardDocument>& current,
                                        const std::shared_ptr<const Netlist>& network,
                                        qsizetype componentLine, QPoint delta, int quarterTurns = 0);
    bool ready() const { return m_error.isEmpty(); }
    const QString& error() const { return m_error; }
    const ComponentCopperImpact& impact() const { return m_impact; }
    bool apply(BoardEditSession& session, const std::shared_ptr<const Netlist>& network,
               QString* error = nullptr) const;

private:
    ComponentMovePreflight() = default;
    QString m_error;
    ComponentCopperImpact m_impact;
    std::weak_ptr<const BoardDocument> m_original, m_current;
    std::weak_ptr<const Netlist> m_network;
    QString m_boardDigest, m_networkDigest;
    quint64 m_revision = 0;
    qsizetype m_line = 0;
    QPoint m_delta;
    int m_quarterTurns = 0;
};
}

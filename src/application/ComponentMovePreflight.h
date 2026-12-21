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
    static ComponentMovePreflight check(const BoardEditSession& session, const std::shared_ptr<const Netlist>& network,
                                        qsizetype componentLine, QPoint delta, int quarterTurns = 0);
    class Preview;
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

// 预览只能得到下一步的只读快照，不持有可执行计划或编辑会话。
class ComponentMovePreflight::Preview final {
public:
    struct Report {
        ComponentCopperImpact impact;
        QString restriction;
        std::shared_ptr<const Preview> next;
    };
    Preview(std::shared_ptr<const BoardDocument> original, std::shared_ptr<const BoardDocument> current,
            std::shared_ptr<const Netlist> network, qsizetype componentLine);
    std::shared_ptr<const Preview> selectComponent(qsizetype componentLine) const;
    Report compare(QPoint delta, int quarterTurns) const;
    const std::shared_ptr<const BoardDocument>& document() const { return m_current; }
    quint64 steps() const { return m_steps; }
    int netQuarterTurns(qsizetype index) const { return m_checkedTurns ? m_checkedTurns->value(index) : 0; }
private:
    friend class ComponentMovePreflight;
    ComponentMovePreflight evaluate(QPoint delta, int quarterTurns, Preview* next = nullptr) const;
    std::shared_ptr<const BoardDocument> m_original, m_current;
    std::shared_ptr<const Netlist> m_network;
    qsizetype m_line;
    std::optional<QList<int>> m_checkedTurns;
    QString m_networkDigest;
    quint64 m_steps = 0;
};
}

#pragma once

#include "application/BoardEditSession.h"
#include "geometry/CopperConnectivity.h"

namespace pt {

struct BoardWriteResult;

class ComponentMovePreflight final {
public:
    static bool frozenNetwork(const Netlist& network,const BoardDocument& board);
    static QString editingRestriction(const BoardEditSession& session, const std::shared_ptr<const Netlist>& network);
    static BoardWriteResult prepareCheckedCopy(const BoardEditSession& session,quint64 revision,
                                                const std::shared_ptr<const Netlist>& network);
    static BoardWriteResult saveCheckedCopy(const QString& path, const BoardEditSession& session, quint64 revision,
                                            const std::shared_ptr<const Netlist>& network);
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
    struct Change {
        qsizetype sourceLine;
        QString designator;
        QPoint before, after;
        int quarterTurns;
    };
    struct LayoutReport {
        QString error, sha256;
        qsizetype changedComponents = 0, byteSize = 0;
        ComponentCopperImpact impact;
        bool passed() const { return error.isEmpty() && !sha256.isEmpty(); }
    };
    LayoutReport verifyLayout(const CopperAnalysisLimits& limits = {}) const;
    QList<Change> changes() const;
    std::shared_ptr<const Preview> selectComponent(qsizetype componentLine) const;
    Report compare(QPoint delta, int quarterTurns) const;
    const std::shared_ptr<const BoardDocument>& document() const { return m_current; }
    qsizetype componentLine() const { return m_line; }
    quint64 steps() const { return quint64(m_position); }
    bool canUndo() const { return m_position > 0; }
    quint64 redoSteps() const { return quint64(m_history.size() - m_position); }
    bool canRedo() const { return redoSteps() != 0; }
    std::shared_ptr<const Preview> undo() const { return replay(false); }
    std::shared_ptr<const Preview> redo() const { return replay(true); }
    int netQuarterTurns(qsizetype index) const { return m_checkedTurns ? m_checkedTurns->value(index) : 0; }
private:
    friend class ComponentMovePreflight;
    ComponentMovePreflight evaluate(QPoint delta, int quarterTurns, Preview* next = nullptr) const;
    std::shared_ptr<const Preview> replay(bool forward) const;
    QList<int> updatedTurns(qsizetype index, int quarterTurns) const;
    std::shared_ptr<const BoardDocument> m_original, m_opening, m_current;
    std::shared_ptr<const Netlist> m_network;
    qsizetype m_line;
    std::optional<QList<int>> m_checkedTurns;
    QString m_networkDigest;
    QList<BoardEditSession::ComponentMove> m_history;
    qsizetype m_position = 0;
};
}

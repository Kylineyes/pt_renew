#pragma once

#include "domain/BoardDocument.h"
#include <variant>
#include <vector>

namespace pt {

enum class TrackEndpoint { Start, End };

// 历史不持有整板快照；组移只保存目标原值及公共位移。
class BoardEditSession final {
public:
    void reset(std::shared_ptr<const BoardDocument> original = {});
    const std::shared_ptr<const BoardDocument>& original() const { return m_original; }
    const std::shared_ptr<const BoardDocument>& document() const { return m_current; }
    quint64 revision() const { return m_revision; }
    bool dirty() const { return !m_savedPosition || m_position != *m_savedPosition; }
    void markSaved() { m_savedPosition = m_position; }
    bool canUndo() const { return m_position > 0; }
    bool canRedo() const { return m_position < m_history.size(); }
    bool editable(PrimitiveId id, quint64 revision) const;
    bool moveTrack(PrimitiveId id, quint64 revision, QPointF delta, QString* error = nullptr);
    bool moveTracks(const QList<qsizetype>& indices, quint64 revision, QPointF delta, QString* error = nullptr);
    bool setTrackEndpoint(PrimitiveId id, quint64 revision, TrackEndpoint endpoint, QPointF point, QString* error = nullptr);
    bool setTrackLayer(PrimitiveId id, quint64 revision, int layer, QString* error = nullptr);
    static std::optional<QPointF> suggestedSplitPoint(const Track& track);
    static bool isSplitPoint(const Track& track, QPointF point);
    bool splitTrack(PrimitiveId id, quint64 revision, QPointF point, QString* error = nullptr);
    TrackEdits trackEdits() const;
    bool deleteTrack(PrimitiveId id, quint64 revision);
    // 核心编辑不承诺可写出；正式入口另按原输入、编码和全板记录数限制新增。
    bool addTrack(QPointF start, QPointF end, int width, int layer, quint64 revision, QString* error = nullptr);
    bool undo();
    bool redo();
private:
    struct Operation {
        qsizetype index;
        std::optional<Track> before, after;
        // 分段的后段几何可由前后值还原；仅保留追加身份，重做不能重新分配。
        quint64 splitSequence = 0;
    };
    struct BlockMove {
        struct Target { qsizetype index; Track before; };
        std::vector<Target> targets;
        QPointF delta;
    };
    using HistoryEntry = std::variant<Operation, BlockMove>;
    bool checkSimpleTrack(PrimitiveId id, quint64 revision, QString* error);
    bool apply(const HistoryEntry& entry, bool forward);
    bool record(HistoryEntry entry);
    std::shared_ptr<const BoardDocument> m_original, m_current;
    std::vector<HistoryEntry> m_history;
    size_t m_position = 0;
    std::optional<size_t> m_savedPosition = 0;
    quint64 m_revision = 0;
    quint64 m_nextTrackSequence = 1;
    bool m_identitiesValid = false;
    std::optional<bool> m_simpleSource;
};

}

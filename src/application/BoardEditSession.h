#pragma once

#include "application/EditHistory.h"
#include "domain/BoardDocument.h"
#include <QSet>
#include <variant>
#include <vector>

namespace pt {

enum class TrackEndpoint { Start, End };

// 历史不持有整板快照；块操作按原位置保存目标，复制重做沿用首次分配的序号。
class BoardEditSession final {
public:
    // 预检按当前快照认定唯一会话；不能复制出另一条共享同一快照的可写历史。
    BoardEditSession() = default;
    BoardEditSession(const BoardEditSession&) = delete;
    BoardEditSession& operator=(const BoardEditSession&) = delete;
    BoardEditSession(BoardEditSession&&) = default;
    BoardEditSession& operator=(BoardEditSession&&) = default;
    void reset(std::shared_ptr<const BoardDocument> original = {});
    const std::shared_ptr<const BoardDocument>& original() const { return m_original; }
    const std::shared_ptr<const BoardDocument>& document() const { return m_current; }
    quint64 revision() const { return m_revision; }
    bool dirty() const { return m_history.dirty(); }
    void markSaved() { m_history.markSaved(); }
    bool canUndo() const { return m_history.canUndo(); }
    bool canRedo() const { return m_history.canRedo(); }
    bool editable(PrimitiveId id, quint64 revision) const;
    bool mixedTrackEditable(PrimitiveId id,quint64 revision) const;
    bool hasComponentEdits() const { return m_componentMoves != 0; }
    bool hasRecordEdits() const { return m_recordEdits!=0; }
    bool canEditRecords(quint64 revision) const;
    bool addLibraryComponent(quint64 revision,const struct FootprintLibrary& library,int slot,const QString& anchor,
                             QPoint target,int turns,const QString& reference,const QString& comment,QString* error=nullptr);
    bool removeIsolatedComponent(quint64 revision,qsizetype index,QString* error=nullptr);
    static QString validateLand(const Pad& pad,bool via);
    bool addBoardTrack(quint64 revision,QPoint start,QPoint end,int layer,int width,QString* error=nullptr);
    struct PlacedLand { Pad pad; bool via; };
    QString landRejection(quint64 revision,const Pad& pad,bool via) const;
    bool addLand(quint64 revision,const Pad& pad,bool via,QString* error=nullptr);
    std::optional<PlacedLand> lastPlacedLand() const;
    bool repeatLand(quint64 revision,int count,QPoint delta,QString* error=nullptr);
    bool removeLand(quint64 revision,PrimitiveId id,QString* error=nullptr);
    using Artwork=std::variant<Arc,Fill,BoardText>;
    struct PlacedBlock {
        int count;
        QPoint step;
        qsizetype groupSize;
        quint64 lastOffset;
        QSet<int> layers;
    };
    using RecordPlacement=std::variant<Artwork,PlacedLand,PlacedBlock>;
    static QString validateArtworkParameters(const Artwork& art);
    QString artworkRejection(quint64 revision,const Artwork& art) const;
    bool addArtwork(quint64 revision,const Artwork& art,QString* error=nullptr);
    std::optional<Artwork> lastPlacedArtwork() const;
    bool repeatArtwork(quint64 revision,int count,QPoint delta,QString* error=nullptr);
    bool removeArtwork(quint64 revision,PrimitiveId id,QString* error=nullptr);
    bool hasViaEdits() const { return m_viaEdits!=0; }
    bool viaEditable(PrimitiveId id, quint64 revision) const;
    // 试算沿用提交的参数、原件与候选校验，但不发布修订或触碰历史。
    enum class Intent { Commit, Preview };
    bool changeFreeVia(PrimitiveId id,quint64 revision,QPoint center,int diameter,int drill,QString* error=nullptr,Intent intent=Intent::Commit);
    bool hasWidthEdits() const { return m_widthEdits!=0; }
    bool widthEditable(PrimitiveId id,quint64 revision) const;
    bool changeTrackWidth(PrimitiveId id,quint64 revision,int width,QString* error=nullptr);
    bool hasPadEdits() const { return m_padEdits!=0; }
    bool padEditable(PrimitiveId id,quint64 revision) const;
    bool changeFreePad(PrimitiveId id,quint64 revision,QPoint center,int width,int height,QString* error=nullptr,Intent intent=Intent::Commit);
    bool hasSilkEdits() const { return m_silkEdits!=0; }
    bool silkEditable(PrimitiveId id, quint64 revision) const;
    bool changeSilkText(PrimitiveId id, quint64 revision, const BoardText& value, QString* error=nullptr,Intent intent=Intent::Commit);
    bool changeSilkFill(PrimitiveId id,quint64 revision,QRectF rectangle,QString* error=nullptr,Intent intent=Intent::Commit);
    bool changeSilkArc(PrimitiveId id, quint64 revision, const Arc& value, QString* error=nullptr,Intent intent=Intent::Commit);
    bool componentNetworkMatches(const Netlist* active, bool forRedo = false) const;
    // 未经预检直接发起的元件事务不授予磁盘写出权限。
    bool moveComponent(qsizetype componentLine, quint64 revision, QPointF delta, QString* error = nullptr);
    bool rotateComponent(qsizetype componentLine, quint64 revision, QPointF delta, int quarterTurns,
                         QString* error = nullptr);
    bool moveTrack(PrimitiveId id, quint64 revision, QPointF delta, QString* error = nullptr,Intent intent=Intent::Commit);
    bool canSelectMixedBlock(quint64 revision,const Netlist* active) const;
    bool moveMixedBlock(const MixedBlock& block,quint64 revision,QPointF delta,const Netlist* active,
                        QString* error=nullptr,Intent intent=Intent::Commit);
    std::optional<PlacedBlock> lastPlacedBlock() const;
    MixedBlock lastMixedGroup() const;
    // 各份尚未平移的几何，含按原记录顺序分配的新位号；仅供显示，提交重新生成。
    QList<BoardDocument> mixedCopyTemplates(const MixedBlock& block,quint64 revision,int count,const Netlist* active,QString* error) const;
    bool copyMixedBlock(const MixedBlock& block,quint64 revision,int count,QPointF step,const Netlist* active,
                        QString* error=nullptr,Intent intent=Intent::Commit);
    bool moveTracks(const QList<qsizetype>& indices, quint64 revision, QPointF delta, QString* error = nullptr);
    bool copyTracks(const QList<qsizetype>& indices, quint64 revision, QPointF delta, QString* error = nullptr);
    QByteArray trackBlock(const QList<qsizetype>& indices, quint64 revision, QString* error = nullptr) const;
    bool insertTrackBlock(const QByteArray& bytes, QPointF delta, quint64 revision, QString* error = nullptr);
    bool deleteTracks(const QList<qsizetype>& indices, quint64 revision, QString* error = nullptr);
    bool setTrackEndpoint(PrimitiveId id, quint64 revision, TrackEndpoint endpoint, QPointF point, QString* error = nullptr);
    bool setTrackLayer(PrimitiveId id, quint64 revision, int layer, QString* error = nullptr);
    static std::optional<QPointF> suggestedSplitPoint(const Track& track);
    static bool isSplitPoint(const Track& track, QPointF point);
    bool splitTrack(PrimitiveId id, quint64 revision, QPointF point, QString* error = nullptr);
    std::optional<Track> previewJoin(const QList<qsizetype>& indices, quint64 revision, QString* error = nullptr);
    bool joinTracks(const QList<qsizetype>& indices, quint64 revision, QString* error = nullptr);
    TrackEdits trackEdits() const;
    bool deleteTrack(PrimitiveId id, quint64 revision,QString* error=nullptr);
    // 核心编辑不承诺可写出；正式入口另按原输入、编码和全板记录数限制新增。
    bool addTrack(QPointF start, QPointF end, int width, int layer, quint64 revision, QString* error = nullptr);
    struct DeletedItem { TrackIdentity identity; QString description; QList<int> layers; };
    qsizetype deletedItemCount() const { return m_deletedItems; }
    QList<DeletedItem> recentDeletedItems(qsizetype count) const;
    bool restoreDeleted(quint64 revision,qsizetype count,QString* error=nullptr);
    qsizetype deletedTrackCount() const { return m_deletedTracks; }
    QList<Track> recentDeletedTracks(qsizetype count) const;
    bool restoreTracks(quint64 revision,qsizetype count,QString* error=nullptr);
    std::optional<Track> lastPlacedTrack() const;
    bool repeatTrack(quint64 revision,int count,QPoint delta,QString* error=nullptr);
    bool addPolyline(const QList<QPointF>& points, int layer, quint64 revision, QString* error = nullptr);
    bool undo();
    bool redo();
private:
    struct Operation {
        qsizetype index;
        std::optional<Track> before, after;
        // 分段的后段几何可由前后值还原；仅保留追加身份，重做不能重新分配。
        quint64 splitSequence = 0;
        bool plainSignal=false;
    };
    enum class BlockAction { Move, Copy, Delete, Join, Restore };
    struct BlockEdit {
        struct Target { qsizetype index; Track before; };
        BlockAction action;
        qsizetype originalCount;
        QPointF delta;
        quint64 firstSequence = 0;
        std::vector<Target> targets;
        bool replay(const QList<Track>& current, QList<Track>& next, bool forward) const;
    };
    struct PolylineAddition {
        QList<QPointF> points;
        int layer;
        qsizetype originalCount;
        quint64 firstSequence;
        bool replay(const QList<Track>& current, QList<Track>& next, bool forward) const;
    };
    struct ComponentMove {
        qsizetype index, sourceLine;
        QPointF origin, delta;
        int quarterTurns;
        // 仅由预检入口写入，随历史前缀一起撤销、重做；不延长外部网表寿命。
        std::weak_ptr<const Netlist> checkedNetwork;
        QString networkDigest;
        int turns(bool forward) const { return forward ? quarterTurns : (4 - quarterTurns) % 4; }
        bool replay(BoardDocument& next, bool forward) const;
    };
    bool transformComponent(qsizetype line, quint64 revision, QPointF delta, int quarterTurns, QString* error,
                            const std::shared_ptr<const Netlist>& checkedNetwork = {});
    friend class ComponentMovePreflight;
    friend class LegacyPcbWriter;
    struct BlockAddition {
        qsizetype originalCount;
        QList<Track> tracks;
        bool repeated=false;
        bool replay(const QList<Track>& current, QList<Track>& next, bool forward) const;
    };
    struct SilkEdit {
        qsizetype index;
        BoardText before, after;
    };
    size_t m_silkEdits=0;
    struct ArcEdit {
        qsizetype index;
        Arc before, after;
    };
    struct PadEdit {
        qsizetype index;
        Pad before, after;
    };
    size_t m_padEdits=0;
    struct WidthEdit {
        qsizetype index;
        Track before;
        int width;
    };
    size_t m_widthEdits=0;
    struct ViaEdit {
        qsizetype index;
        Via before,after;
    };
    size_t m_viaEdits=0;
    struct FillEdit {
        qsizetype index;
        Fill before,after;
    };
    struct Deletion {
        TrackIdentity identity;
        QByteArray bytes;
        std::optional<Track> plain;
    };
    QList<Deletion> recentDeletions(qsizetype count) const;
    struct Insertion {
        TrackIdentity identity;
        qsizetype offset; // 同一批都相对恢复前的字节，允许相邻记录共用一个插入点。
        QByteArray bytes;
    };
    struct RecordEdit {
        qsizetype offset=0;
        QByteArray before,after;
        QString beforeDigest,afterDigest,networkDigest;
        bool placement=false;
        std::shared_ptr<const RecordPlacement> placed;
        TrackIdentity removed;
        QList<Insertion> restored;
        quint64 firstSequence=0;
        QList<TrackIdentity> beforeNetwork;
        bool mixedBlock=false;
    };
    // 顶层记录按冻结行号或新增序号排序，不把重读后的物理行号当作会话身份。
    QList<TrackIdentity> m_recordKeys;
    bool replayKeys(const RecordEdit& edit,bool forward,const struct LegacyPcbLayout& layout,QList<TrackIdentity>& keys) const;
    static bool bindTrackKeys(BoardDocument& board,const LegacyPcbLayout& layout,const QList<TrackIdentity>& keys);
    static bool spliceRestored(QByteArray& bytes,const QList<Insertion>& pieces,bool forward);
    QString restoreRejection(const BoardDocument& board,const QSet<qsizetype>& lines) const;
    friend class BoardAutomation;
    size_t m_recordEdits=0,m_plainTracks=0;
    bool m_framedInput=false;
    QList<Track> m_prefixTracks;
    bool changeMixedTrack(PrimitiveId id,std::optional<QPoint> delta,QString* error,Intent intent=Intent::Commit);
    QList<BoardDocument> prepareMixedCopies(const MixedBlock& block,quint64 revision,int count,const Netlist* active,
        struct LegacyPcbLayoutReadResult& input,QMap<qsizetype,QByteArray>& lines,QString* error) const;
    QByteArray m_recordBytes;
    bool prepareArtwork(RecordEdit& edit,quint64 revision,const Artwork& art,QString* error) const;
    bool prepareLand(RecordEdit& edit,quint64 revision,const Pad& pad,bool via,QString* error) const;
    bool prepareSplice(RecordEdit& edit,quint64 revision,const QByteArray& tag,qsizetype line,const QByteArray& addition,
                       QString* error,int count,std::shared_ptr<const RecordPlacement> placed) const;
    bool spliceRecord(quint64 revision,const QByteArray& tag,qsizetype line,const QByteArray& addition,QString* error,
                      int count=1,std::shared_ptr<const RecordPlacement> placed={});
    bool replayRecord(const RecordEdit& edit,bool forward,QString* error);
    using HistoryEntry = std::variant<Operation, BlockEdit, PolylineAddition, ComponentMove, BlockAddition, SilkEdit, ArcEdit, FillEdit, PadEdit, WidthEdit, ViaEdit, RecordEdit>;
    bool editBlock(BlockAction action, const QList<qsizetype>& indices, quint64 revision, QPointF delta, QString* error);
    bool checkSimpleTrack(PrimitiveId id, quint64 revision, QString* error);
    enum class HistoryAction { Commit, Undo, Redo };
    bool apply(const HistoryEntry& entry, HistoryAction action, QString* error = nullptr);
    QByteArray recordInput() const;
    bool recordCandidate(const QByteArray& before,const QByteArray& after,const QString& networkDigest,QString* error,
                         Intent intent=Intent::Commit,bool mixedBlock=false);
    bool recordProperty(HistoryEntry entry,QString* error,Intent intent=Intent::Commit);
    const HistoryEntry* lastPlacement() const;
    bool record(HistoryEntry entry, QString* error = nullptr);
    // 仅记录当前历史前缀相对冻结原件的净转数，不从对称轮廓或 placement 猜角度。
    QList<int> m_componentTurns;
    size_t m_componentMoves = 0;
    std::shared_ptr<const BoardDocument> m_original, m_current;
    EditHistory<std::vector<HistoryEntry>> m_history;
    qsizetype m_deletedTracks=0,m_deletedItems=0;
    std::vector<size_t> m_placementIndices;
    quint64 m_revision = 0;
    quint64 m_nextTrackSequence = 1;
    bool m_identitiesValid = false;
    std::optional<bool> m_simpleSource;
};

}

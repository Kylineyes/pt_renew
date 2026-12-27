#pragma once

#include <QByteArray>
#include <QList>
#include <QMap>
#include <QPoint>
#include <QString>
#include <QStringList>
#include <QRectF>
#include "domain/BoardDocument.h"
#include <optional>
#include <variant>

namespace pt {

constexpr bool signalLayer(int layer) { return layer >= 1 && layer <= 6; }
constexpr bool artworkLayer(int layer) { return layer >= 1 && layer <= 8; }
constexpr int overlayFor(int layer) { return layer == 1 ? 7 : layer == 6 ? 8 : 0; }
constexpr bool visibleArtwork(int layer, int copper) { return layer == copper || layer == overlayFor(copper); }

enum class ViaPolicy { AutoPlace, ExistingOnly };
struct StudioVertex {
    QPoint point;
    int layer;
};

struct StudioItem {
    QPoint start, end;
    quint64 id = 0;
    int width = 12;
    int layer = 1;
};

struct Pad;
struct StudioHole {
    QPoint center;
    int diameter, drill;
    bool via;
    quint64 id;
    int height = 0, shape = 1, layer = 13;
    QString name = QStringLiteral("P");
    int sizeY() const { return height ? height : diameter; }
    bool visibleOn(int copper) const { return layer == 13 || layer == copper; }
    Pad pad() const;
    QRectF bounds() const;
};

struct FootprintLibrary;
struct StudioPart {
    int number;
    QPoint origin;
    int turns;
    QPoint second() const;
    QString reference, footprint, comment;
    std::shared_ptr<const BoardDocument> definition;
    bool flipped = false;
    static void mirrorGeometry(BoardDocument& board);
    QString designator() const { return definition ? reference : QStringLiteral("R%1").arg(number); }
    BoardDocument placed() const;
    static std::shared_ptr<const BoardDocument> libraryDefinition(const struct LibraryEntry& entry,const QString& anchor);
    QString validateInstance(int width, int height, QPoint lower = {}) const;
    QByteArray encodeInstance() const;
    bool hit(QPointF point, int layer, double tolerance) const;
};

struct StudioZone {
    QPoint low, high;
    int layer;
    quint64 id;
};

struct StudioInspection {
    QStringList items;
    QStringList findings;
    int violations = 0;
};

struct Arc;
struct StudioArc {
    QPoint center;
    int radius, quadrants, width, layer;
    quint64 id = 0;
    QRectF bounds() const;
    Arc arc() const;
};

std::optional<StudioArc> roundedBend(QPoint a, QPoint b, int radius, int width, int layer);

struct StudioText {
    QPoint position;
    QString value;
    int height = 100, direction = 0, stroke = 6, layer = 7;
    bool mirrored = false;
    quint64 id = 0;
    bool visibleOn(int copper) const { return layer == copper || (layer == 7 && copper == 1) || (layer == 8 && copper == 6); }
    double advance() const { return height * 0.65 * value.size(); }
    QRectF bounds() const;
};

using StudioObject = std::variant<StudioItem, StudioHole, StudioPart, StudioZone, StudioArc, StudioText>;

struct StudioDocument {
    QList<QPoint> outline;
    QMap<qsizetype,qsizetype> redundantTracks(int layer, bool contained) const;
    QList<qsizetype> matchingSizes(qsizetype row, bool all) const;
    qsizetype itemCount() const { return firstText() + texts.size(); }
    QByteArray blockBytes(QRectF area, int layer) const;
    QByteArray pcbBlockBytes(QRectF area, int layer) const;
    QList<qsizetype> blockRows(QRectF area, int layer, bool outside = false) const;
    QList<QPoint> perimeter() const;
    QString validateKeepouts() const;
    QString validateOutline() const;
    double edgeClearance(QPointF a, QPointF b) const;
    double edgeClearance(QRectF bounds) const;
    QList<StudioText> texts;
    qsizetype firstText() const { return firstArc() + arcs.size(); }
    QList<StudioArc> arcs;
    qsizetype firstArc() const { return tracks.size() + holes.size() + parts.size() + zones.size(); }
    std::optional<StudioObject> item(qsizetype row) const;
    StudioInspection inspect() const;
    QList<qsizetype> hits(QPointF point, int layer, double tolerance) const;
    QRectF itemBounds(qsizetype row) const;
    QList<StudioZone> zones;
    QList<StudioPart> parts;
    QList<StudioHole> holes;
    int width = 3000, height = 2000;
    QList<StudioItem> tracks;

    QPoint snap(QPoint point, int layer, int radius, int grid = 1) const;
    QString validate() const;
    QByteArray encode() const;
    static std::optional<StudioDocument> decode(const QByteArray& bytes, QString* error = nullptr);
};

enum class PartAction { Move, Rotate, Remove };
enum class BlockAction { Move, Copy, Remove };

class StudioSession final {
    bool m_dragPins = false;
    QString followPins(StudioDocument& candidate) const;
    int m_nextPart = 1;
public:
    void setDragPins(bool enabled) { m_dragPins = enabled; }
    bool replaceFootprint(int number, quint64 revision, const FootprintLibrary& library, int slot,
                          const QString& anchor, QString* error = nullptr);
    bool placeFootprint(const FootprintLibrary& library, int slot, const QString& anchor, QPoint target,
                        const QString& reference, const QString& comment, int turns, QString* error = nullptr);
    bool repositionParts(quint64 revision, const QList<QPoint>& targets, int gap, QString* error = nullptr,
                         const QList<int>& turns = {});
    bool populate(const Netlist& net, const FootprintLibrary& library, int clearance, int grid, QString* error = nullptr);
    bool editBlock(const QList<qsizetype>& rows, quint64 revision, BlockAction action, QPoint delta, int count, QString* error = nullptr);
    bool insertBlock(const QByteArray& bytes, QPoint anchor, QString* error = nullptr);
    bool insertPcbBlock(const QByteArray& bytes, QPoint anchor, QString* error = nullptr);
    bool explodePart(int number, QString* error = nullptr);
    bool addPart(QPoint origin, QString* error = nullptr);
    bool editPart(int number, PartAction action, QPoint origin = {}, QString* error = nullptr);
    StudioSession();

    std::shared_ptr<const BoardDocument> snapshot() const;
    const StudioDocument& document() const { return m_document; }
    const QString& path() const { return m_path; }
    quint64 revision() const { return m_revision; }
    bool dirty() const;
    void markSaved() { m_savedState = m_stateId; }
    bool setPartLocked(int number, bool locked);
    bool partLocked(int number) const { return m_locked.contains(number); }
    bool canUndo() const { return m_position > 0 && respectsLocks(m_history.at(m_position-1).before); }
    bool canRedo() const { return m_position < m_history.size() && respectsLocks(m_history.at(m_position).after); }
    bool setOutline(QList<QPoint> points, QString* error = nullptr);
    bool resizeBoard(int width, int height, QString* error = nullptr);
    bool addTrack(QPoint start, QPoint end, int width, int layer, QString* error = nullptr);
    bool addText(StudioText text, QString* error = nullptr);
    bool addArc(StudioArc arc, QString* error = nullptr);
    bool addPad(StudioHole pad, QString* error = nullptr);
    bool addHole(QPoint center, int diameter, int drill, bool via, QString* error = nullptr);
    bool replaceRouting(quint64 expectedRevision, const QList<qsizetype>& rows, const QList<StudioItem>& tracks,
                        const QList<StudioHole>& vias, const QByteArray& expectedBytes, QString* error = nullptr);
    bool appendRouting(quint64 expectedRevision, const QList<StudioItem>& tracks, const QList<StudioHole>& vias, QString* error = nullptr);
    bool addPolyline(const QList<StudioVertex>& path, int width, int diameter, int drill, QString* error = nullptr,
                     ViaPolicy policy = ViaPolicy::AutoPlace);
    bool addRoundedRoute(QPoint start, QPoint end, int radius, int width, int layer, QString* error = nullptr);
    bool addRoute(QPoint start, QPoint end, int width, int layer, QString* error = nullptr);
    bool addZone(QPoint a, QPoint b, int layer, QString* error = nullptr);
    bool splitTrack(qsizetype row, quint64 expectedRevision, QPoint point, QString* error = nullptr);
    bool moveItem(qsizetype row, quint64 expectedRevision, QPoint delta, QString* error = nullptr);
    bool changeSizes(qsizetype row, quint64 expectedRevision, const StudioObject& value, bool all, QString* error = nullptr);
    bool replaceItem(qsizetype row, quint64 expectedRevision, StudioObject value, QString* error = nullptr);
    bool removeItem(qsizetype row, quint64 expectedRevision);
    std::optional<StudioObject> lastPlacement() const;
    bool repeatPlacement(int count, QPoint offset, QString* error = nullptr);
    qsizetype deletedCount() const { return deleted().size(); }
    bool undelete(int count, QString* error = nullptr);
    bool undo();
    bool redo();
    bool load(const QByteArray& bytes, const QString& path = {}, QString* error = nullptr);
    bool loadFile(const QString& path, QString* error = nullptr);
    QString saveAs(const QString& path);
    bool ownsOutput() const { return !m_ownedBytes.isEmpty(); }
    QString outputConflict() const;
    QString saveOwned(quint64 expectedRevision, const QString& expectedPath, QString* backupPath);
    QString backupTo(const QString& directory, QString* backupPath) const;

private:
    friend class RouteOptimization;
    using DeletedObjects = QList<std::shared_ptr<const StudioObject>>;
    struct Change {
        StudioDocument before, after;
        quint64 beforeState = 0, afterState = 0;
        std::optional<StudioObject> placement;
        DeletedObjects deletedBefore, deletedAfter;
    };
    DeletedObjects deleted() const;
    bool commit(StudioDocument candidate, QString* error, bool follow = true, int restore = 0, bool recordObjects = true);
    void advance();

    bool appendBlock(const StudioDocument& block, QPoint anchor, QString* error);
    bool respectsLocks(const StudioDocument& candidate) const;
    QMap<int, StudioPart> m_locked;
    StudioDocument m_document;
    QList<Change> m_history;
    qsizetype m_position = 0;
    quint64 m_revision = 0, m_nextId = 1;
    quint64 m_nextState = 1, m_stateId = 0, m_savedState = 0;
    QByteArray m_ownedBytes;
    QString m_ownedCanonical;
    QString m_path;
};

}

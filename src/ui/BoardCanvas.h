#pragma once

#include "geometry/BoardGeometry.h"
#include "geometry/EndpointSnapIndex.h"
#include "domain/Measurement.h"
#include "ui/BoardRenderer.h"
#include <QImage>
#include <QLineF>
#include <QPainterPath>
#include <QPointF>
#include <QPolygonF>
#include <QSet>
#include <QWidget>

namespace pt {

class BoardCanvas final : public QWidget {
    Q_OBJECT
public:
    explicit BoardCanvas(QWidget* parent = nullptr);
    QString documentNotice() const;
    bool gridVisible() const { return m_gridVisible; }
    qreal zoom() const { return m_zoom; }
    void setGridVisible(bool visible);
    const QSet<PrimitiveKind>& draftKinds() const { return m_draft; }
    static QHash<int,QColor> defaultColors();
    const QHash<int,QColor>& boardColors() const { return m_colors; }
    void setBoardColors(const QHash<int,QColor>& colors);
    void setDraftKinds(const QSet<PrimitiveKind>& kinds);
    void zoomIn();
    void zoomOut();
    void centerView();
    void resetView();
    enum class Preview { None, Original, Candidate, ProtectedPath };
    void setDocument(std::shared_ptr<const BoardDocument> document, bool preserveView = false,
                     Preview preview = Preview::None);
    const BoardDocument* document() const { return m_document.get(); }
    void setNetPads(const QList<qsizetype>& pads);
    void setConnection(qsizetype first, qsizetype second);
    void setHighlightedPath(int layer, const QPolygonF& path, bool markEnd = false);
    void setHighlightedSegments(int layer, const QList<QLineF>& segments);
    struct PadPairPreview {
        std::optional<QPointF> start,end;
        QList<qsizetype> targets;
        QString notice;
        bool rejected=false;
        QList<QPointF> route;
        bool routing=false,completed=false;
        bool ruleFailed=false;
        QList<std::pair<int,QRectF>> obstacles;
    };
    void setPadPairPreview(std::optional<PadPairPreview> preview);
    const std::optional<PadPairPreview>& padPairPreview() const { return m_padPairPreview; }
    bool hasConnection() const { return m_connection; }
    const QList<qsizetype>& netPads() const { return m_netPads; }
    bool focusPrimitive(PrimitiveId id);
    bool focusPad(qsizetype index);
    void setLayerVisible(int layer, bool visible);
    bool layerVisible(int layer) const { return m_visibleLayers.contains(layer); }
    QPointF boardToScreen(const QPointF& point) const;
    QPointF screenToBoard(const QPointF& point) const;
    std::optional<PrimitiveId> selection() const { return m_selection; }
    qsizetype overlapCount() const { return m_hits.size(); }
    qsizetype overlapPosition() const { return m_hitPosition; }
    struct BlockSelection {
        MixedBlock records;
        QPainterPath outline;
        QPointF anchor;
        int layer=0;
        QString summary;
    };
    BlockSelection describeMixedBlock(QRectF area,const MixedBlock* repeat=nullptr) const;
    void beginBlockSelection(bool mixed=false);
    const std::optional<BlockSelection>& mixedBlock() const { return m_mixedBlock; }
    bool definingBlock() const { return m_definingBlock; }
    const QList<qsizetype>& selectedTracks() const { return m_selectedTracks; }
    void clearSelection();
    void selectNextOverlap();
    bool focusComponent(qsizetype index);
    std::optional<qsizetype> focusedComponent() const { return m_focusedComponent; }
    void centerOn(const QPointF& position);
    void setMeasurementMode(bool enabled);
    bool measurementMode() const { return m_measurementMode; }
    std::optional<Measurement> measurement() const { return m_measurement; }
    std::optional<QPointF> measurementStart() const { return m_measurementStart; }
    void clearMeasurement();
    void setMeasurementSnapEnabled(bool enabled);
    bool measurementSnapEnabled() const { return m_measurementSnap; }
    std::optional<SnapPoint> snapPreview() const { return m_snapPreview; }
    void setEndpointDragEnabled(bool enabled);
    void cancelEndpointDrag();
    void setTrackGridSnapEnabled(bool enabled);
    void setTrackEndpointSnapEnabled(bool enabled);
    // 只保存绘制数据；永久身份、文档修订及提交由主窗控制器管理。
    void setTrackPlacementPreview(bool active, int width = 0, int layer = 0,
                                  std::optional<QPointF> start = {}, std::optional<QPointF> end = {},
                                  const QList<QPointF>& vertices = {});
    bool trackPlacementMode() const { return m_trackPlacementMode; }
    // 画布仅管理取点、吸附和临时轮廓；业务层按每次点击重新校验，不提交绘制缓存。
    struct PointerPreview {
        QPointF point;
        QPainterPath outline;
        QString rejection;
        bool glyphs=false;
    };
    struct PointerOrigin {
        QPointF point;
        QPainterPath outline;
        int turns=-1; // 仅整件移动可旋转。
        MixedBlock copySource;
    };
    void setPointerTool(const QString& caption,std::optional<PointerOrigin> origin={});
    void setPointerTurns(int turns);
    const std::optional<PointerOrigin>& pointerOrigin() const { return m_pointerOrigin; }
    bool pointerMode() const { return !m_pointerCaption.isEmpty(); }
    const std::optional<PointerPreview>& pointerPreview() const { return m_pointerPreview; }
    void showPointerPreview(PointerPreview preview);
    QString pointerNotice() const;

signals:
    void padPairHoverEnded();
    void padPairStartRequested();
    void padPairCommitRequested();
    void padPairBackRequested();
    void padPairPoint(QPointF point,bool confirm);
    void legacyMenuRequested(const QString& key);
    void viewChanged();
    void selectionChanged();
    void measurementChanged();
    void endpointDropped(bool start, QPointF point, QPointF raw, qsizetype trackIndex);
    void pointerPoint(QPointF point, bool commit);
    void trackPlacementPointPicked(QPointF point, QPointF raw, qsizetype trackIndex);
    void trackPlacementEndPreviewed(QPointF point);
    void trackHoverEnded();
    void interactionCancelRequested();
    void trackPlacementContextChanged();

protected:
    void paintEvent(QPaintEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    std::optional<PadPairPreview> m_padPairPreview;
    std::optional<QPointF> m_pairScreen;
    void pointAt(QPointF screen, bool commit = false);
    void clearPointerHover();
    void drawPointer(QPainter& painter, int top) const;
    QString m_pointerCaption;
    std::optional<PointerOrigin> m_pointerOrigin;
    std::optional<SnapPoint> m_pointerSnap;
    std::optional<QPointF> m_pointerScreen;
    std::optional<PointerPreview> m_pointerPreview;
    void resetSelection(bool definingBlock,bool mixed=false);
    std::optional<BlockSelection> m_mixedBlock;
    qreal baseScale() const;
    void zoomAt(qreal factor, const QPointF& anchor);
    std::optional<SnapPoint> measurementSnapAt(const QPointF& screen);
    void clearSnapPreview();
    enum class TrackSnap { None, Grid, Endpoint };
    struct TrackPick {
        QPointF point;
        TrackSnap snap = TrackSnap::None;
        qsizetype trackIndex = -1;
    };
    struct EndpointDrag {
        bool start;
        QPointF press, fixed, preview;
        int layer;
    };
    bool m_endpointDragEnabled = false;
    std::optional<EndpointDrag> m_drag;
    TrackPick trackPickAt(const QPointF& screen);
    void updateTrackHover();
    void clearTrackHover();
    void applyBoardTransform(QPainter& painter) const;
    void drawBackground(QPainter& painter) const;
    void paintBackground(QPainter& painter);
    QImage m_background;
    bool m_trackPlacementMode = false;
    int m_trackWidth = 0, m_trackLayer = 0;
    QList<QPointF> m_trackVertices;
    std::optional<QPointF> m_trackStart, m_trackEnd;
    bool m_trackGridSnap = false, m_trackEndpointSnap = false;
    std::optional<QPointF> m_trackHoverScreen;
    std::optional<TrackPick> m_trackSnapPreview;
    bool m_gridVisible = true;
    bool m_panning = false;
    qreal m_zoom = 1.0;
    QPointF m_pan;
    QPointF m_lastMouse;
    quint64 m_documentGeneration = 0;
    std::shared_ptr<const BoardDocument> m_document;
    Preview m_preview = Preview::None;
    QSet<int> m_visibleLayers;
    QRectF m_boardBounds;
    BoardHitTester m_hitTester;
    QHash<int,QColor> m_colors=defaultColors();
    QSet<PrimitiveKind> m_draft;
    BoardRenderIndex m_renderIndex;
    bool m_definingBlock = false;
    std::optional<QRectF> m_blockDrag;
    QList<qsizetype> m_selectedTracks;
    std::optional<PrimitiveId> m_selection;
    QList<PrimitiveId> m_hits;
    qsizetype m_hitPosition = -1;
    std::optional<QPointF> m_lastPickScreen;
    std::optional<qsizetype> m_focusedComponent;
    QRectF m_componentBox;
    bool m_measurementMode=false;
    std::optional<QPointF> m_measurementStart;
    std::optional<Measurement> m_measurement;
    bool m_measurementSnap = false;
    std::optional<EndpointSnapIndex> m_snapIndex;
    std::optional<SnapPoint> m_snapPreview;
    std::optional<PrimitiveId> m_startAnchor;
    QList<qsizetype> m_netPads;
    QPolygonF m_highlightPath;
    QList<QLineF> m_highlightSegments;
    int m_highlightLayer=0;
    bool m_markHighlightEnd=false;
    bool m_connection=false;
};

}

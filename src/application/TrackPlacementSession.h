#pragma once

#include "domain/BoardDocument.h"
#include <QPointF>
#include <QString>
#include <memory>
#include <optional>

namespace pt {

enum class TrackPlacementState {
    Idle,
    WaitingForStart,
    WaitingForEnd,
};

// 确认结果只描述待提交的几何与上下文，不携带任何永久身份或原文件来源。
struct TrackPlacementRequest {
    QPointF start;
    QPointF end;
    int width = 0;
    int layer = 0;
    quint64 revision = 0;
    std::shared_ptr<const BoardDocument> document;
};

// 纯核心放置状态；预览期间不触碰 BoardEditSession 或 BoardDocument 内容。
class TrackPlacementSession final {
public:
    TrackPlacementState state() const { return m_state; }
    const std::shared_ptr<const BoardDocument>& document() const { return m_document; }
    quint64 revision() const { return m_revision; }
    int width() const { return m_width; }
    int layer() const { return m_layer; }
    std::optional<QPointF> startPoint() const { return m_start; }
    std::optional<QPointF> previewEndPoint() const { return m_end; }
    bool isPolyline() const { return m_polyline; }
    bool polylineFull() const;
    const QList<QPointF>& vertices() const { return m_vertices; }
    bool appendVertex(QPointF point, QString* error);
    void removeVertex();

    // 参数非法时不改变当前活动状态或已有预览。
    bool begin(std::shared_ptr<const BoardDocument> document, quint64 revision, int width,
               int layer, bool targetLayerVisible, QString* error = nullptr, bool polyline = false);
    // 单段模式重新指定起点会丢弃旧终点预览；折线已有顶点时不能替换起点。
    bool setStart(QPointF start, QString* error = nullptr);
    // 单段放置拒绝时保留已有预览；折线仅清除悬停末段，不影响已选顶点。
    bool previewEnd(QPointF end, QString* error = nullptr);
    void clearEndPreview() { m_end.reset(); }

    // 检查当前文档身份、修订和目标层可见性；失效时取消活动放置并返回 false。
    bool checkContext(const std::shared_ptr<const BoardDocument>& currentDocument,
                      quint64 currentRevision, bool targetLayerVisible);
    // 准备请求不清除有效预览；上下文失效仍会取消，供编辑后端成功后再结束放置。
    std::optional<TrackPlacementRequest> prepareRequest(
        const std::shared_ptr<const BoardDocument>& currentDocument,
        quint64 currentRevision, bool targetLayerVisible, QString* error = nullptr);
    // 只在上下文和完整几何均有效时返回一次请求，并回到 Idle。
    std::optional<TrackPlacementRequest> confirm(
        const std::shared_ptr<const BoardDocument>& currentDocument,
        quint64 currentRevision, bool targetLayerVisible, QString* error = nullptr);
    // 幂等丢弃上下文和临时预览。
    void cancel();

private:
    static bool coordinate(qreal value);
    static bool point(QPointF value);
    static bool validParameters(const std::shared_ptr<const BoardDocument>& document,
                                quint64 revision, int width, int layer,
                                bool targetLayerVisible, QString* error);
    static bool fail(QString* error, const QString& message);
    QString vertexRejection(QPointF point) const;
    void clear();

    TrackPlacementState m_state = TrackPlacementState::Idle;
    std::shared_ptr<const BoardDocument> m_document;
    quint64 m_revision = 0;
    int m_width = 0;
    int m_layer = 0;
    bool m_polyline = false;
    QList<QPointF> m_vertices;
    std::optional<QPointF> m_start;
    std::optional<QPointF> m_end;
};

}

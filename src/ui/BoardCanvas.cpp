#include "ui/BoardCanvas.h"

#include "application/CommandCatalog.h"
#include "application/StudioBoard.h"
#include "ui/BoardRenderer.h"
#include <QApplication>
#include <QLineF>
#include <QResizeEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace pt {

namespace {
constexpr qreal trackGridMil = 25.0;
constexpr qreal snapRadiusPixels = 10.0;
// 与走线放置会话允许的坐标范围一致。
constexpr qreal trackCoordinateLimit = 1000000.0;

QPointF gridPoint(QPointF position) {
    // 中点远离零；越界原值交业务层拒绝，不能把非法点拉回坐标边界。
    const auto snap=[](qreal v) { return std::round(v/trackGridMil)*trackGridMil; };
    if (!(std::abs(position.x())<=trackCoordinateLimit && std::abs(position.y())<=trackCoordinateLimit)) return position;
    return {snap(position.x()),snap(position.y())};
}

void drawEmptyHelp(QPainter& painter,const QRect& area) {
    const auto help = (trackPlacementUserEntryAvailable()
        ? QStringLiteral("Ctrl+N 新建空白板图，F3 放置走线，可选网格吸附。\n") : QString())
        + QStringLiteral("自由走线移动、删除与撤销重做；另存为新 PCB，保留原件\n"
        "Ctrl+O 板图；网络菜单载入 NET，再运行几何分析。不是完整 DRC 或制造验收。\n"
        "画布内按 F/P/N 等唤出菜单；滚轮缩放，中键拖动，Esc 返回工作区。");
    // 先收窄边距，仍放不下时才为本次绘制选择能完整显示的最大字号。
    auto box=area.adjusted(32,30,-32,-30);
    auto fits=[&] {
        const auto size=painter.boundingRect(box,Qt::TextWordWrap,help).size();
        return size.width()<=box.width() && size.height()<=box.height();
    };
    if (!fits()) {
        box=area.adjusted(16,14,-16,-14);
        if (!fits()) {
            // 某些离屏字体引擎的 QFontInfo 返回 -1，直接按请求字号与绘制设备取上界。
            auto font=painter.font();
            int low=1;
            int high=font.pixelSize()>0 ? font.pixelSize()
                                        : qRound(font.pointSizeF()*painter.device()->logicalDpiY()/72.0);
            while (low<high) {
                const int mid=low+(high-low+1)/2;
                font.setPixelSize(mid);
                painter.setFont(font);
                if (fits()) low=mid;
                else high=mid-1;
            }
            font.setPixelSize(low);
            painter.setFont(font);
        }
    }
    box.setHeight(painter.boundingRect(box,Qt::TextWordWrap,help).height());
    painter.fillRect(box.adjusted(-12,-10,12,10),QColor(26,30,35,235));
    painter.setPen(QColor(214,220,229));
    painter.drawText(box,Qt::TextWordWrap,help);
}

struct Notice {
    QString summary, limit;
    QString text() const { return summary+QStringLiteral(" · ")+limit; }
};

Notice noticeFor(const BoardDocument& document,BoardCanvas::Preview preview) {
    if (!document.sourceContext.isEmpty()) {
        return {QStringLiteral("LIB 只读预览 · %1 个图元").arg(document.primitiveCount()),
                QStringLiteral("未放置到板图，不支持编辑或保存")};
    }
    if (preview!=BoardCanvas::Preview::None) {
        const auto label=preview==BoardCanvas::Preview::ProtectedPath ? QStringLiteral("改动前 · 亮线为保留路径")
                        : preview==BoardCanvas::Preview::Original ? QStringLiteral("改动前") : QStringLiteral("候选预览，尚未提交");
        return {QStringLiteral("%1 · %2 个图元").arg(label).arg(document.primitiveCount()),
                QStringLiteral("轮廓近似，不可用于生产输出")};
    }
    return {QStringLiteral("当前工作副本 · %1 个图元 · 可另存为新 PCB").arg(document.primitiveCount()),
            QStringLiteral("轮廓近似，不可用于生产输出")};
}
}

BoardCanvas::BoardCanvas(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("boardCanvas"));
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(360, 280);
    connect(this, &BoardCanvas::selectionChanged, this, &BoardCanvas::cancelEndpointDrag);
    connect(this,&BoardCanvas::viewChanged,this,[this] {
        if (m_pointerScreen) pointAt(*m_pointerScreen);
        if (m_padPairPreview && m_pairScreen && !m_panning) emit padPairPoint(screenToBoard(*m_pairScreen),false);
    });
    setAccessibleName(QStringLiteral("板图工作区"));
    for (int layer = 1; layer <= 13; ++layer) m_visibleLayers.insert(layer);
}

void BoardCanvas::setDocument(std::shared_ptr<const BoardDocument> document, bool preserveView, Preview preview) {
    // 取消交互、清空选择或测量的同步槽可能已递归安装另一块板（包括空板）。
    const auto generation = ++m_documentGeneration;
    emit interactionCancelRequested();
    if (generation != m_documentGeneration) return;
    setTrackPlacementPreview(false);
    const bool snap = m_measurementSnap;
    m_selectedTracks.clear();
    m_mixedBlock.reset();
    m_document = std::move(document);
    m_preview = preview;
    m_highlightPath.clear();
    m_highlightSegments.clear();
    m_netPads.clear();
    m_connection=false;
    m_panning=false;
    m_background = {};
    m_snapIndex.reset();
    m_hitTester.setDocument(m_document);
    m_renderIndex.setDocument(m_document);
    // 同步槽也能读到新文档的完整说明；视觉换行不改变无障碍文本。
    setAccessibleDescription(m_document ? noticeFor(*m_document,m_preview).text() : QString());
    if (generation != m_documentGeneration) return;
    m_measurementSnap = preserveView && snap;
    clearSnapPreview();
    setMouseTracking(false);
    clearSelection();
    if (generation != m_documentGeneration) return;
    m_measurementMode=false;
    setCursor(Qt::ArrowCursor);
    clearMeasurement();
    if (generation != m_documentGeneration) return;
    // 编辑时保留视图变换的参考包围盒，移动边缘走线也不引起缩放或平移跳动。
    if (!preserveView) {
        m_boardBounds = m_document ? m_document->bounds() : QRectF();
        resetView();
    } else { update(); emit viewChanged(); }
}

void BoardCanvas::setHighlightedPath(int layer, const QPolygonF& path, bool markEnd) {
    m_markHighlightEnd=markEnd;
    m_highlightLayer=layer;
    m_highlightPath=path;
    m_highlightSegments.clear();
    update();
}

void BoardCanvas::setHighlightedSegments(int layer, const QList<QLineF>& segments) {
    m_highlightLayer=layer;
    m_highlightPath.clear();
    m_highlightSegments=segments;
    update();
}

void BoardCanvas::setConnection(qsizetype first, qsizetype second) {
    setNetPads({first,second});
    m_connection=m_netPads.size()==2;
    if (!m_connection) m_netPads.clear();
    update();
}

void BoardCanvas::setNetPads(const QList<qsizetype>& pads) {
    m_connection=false;
    m_netPads.clear();QSet<qsizetype> seen;
    if (m_document) for (const auto index:pads) if (index>=0 && index<m_document->pads.size() && !seen.contains(index)) {
        seen.insert(index);m_netPads.append(index);
    }
    update();
}

bool BoardCanvas::focusPrimitive(PrimitiveId id) {
    const auto document=m_document;
    const auto generation=m_documentGeneration;
    if (!document || primitiveLayer(*document,id)==0) return false;
    const auto bounds=primitiveBounds(*document,id);
    if (!bounds.isValid()) return false;
    emit interactionCancelRequested();
    if (generation!=m_documentGeneration || document!=m_document) return false;
    setMeasurementMode(false);
    if (generation!=m_documentGeneration || document!=m_document) return false;
    clearSelection();
    if (generation!=m_documentGeneration || document!=m_document) return false;
    centerOn(bounds.center());
    if (generation!=m_documentGeneration || document!=m_document) return false;
    m_selection=id;update();emit selectionChanged();
    return generation==m_documentGeneration && document==m_document;
}

bool BoardCanvas::focusPad(qsizetype index) {
    return focusPrimitive({PrimitiveKind::Pad,index});
}

void BoardCanvas::setLayerVisible(int layer, bool visible) {
    clearSnapPreview();
    if (layer == m_trackLayer) clearTrackHover();
    if (visible) m_visibleLayers.insert(layer); else m_visibleLayers.remove(layer);
    m_background = {};
    // 通知可同步重入块命令。先撤回旧图层组合的整批身份，再通知控制器退出取点。
    m_mixedBlock.reset();
    emit trackPlacementContextChanged();
    if (m_definingBlock || !m_selectedTracks.isEmpty()
        || (m_selection && m_document && !visible && primitiveLayer(*m_document,*m_selection)==layer)) {
        clearSelection();
    } else {
        // 图层集合改变后，旧的重叠候选列表不再可靠。
        m_hits.clear(); m_hitPosition=-1; m_lastPickScreen.reset();
        emit selectionChanged();
    }
    update();
}

qreal BoardCanvas::baseScale() const {
    if (!m_document) return 1.0;
    return qMin(qMax(1, width()-80) / qMax(1.0, m_boardBounds.width()),
                qMax(1, height()-100) / qMax(1.0, m_boardBounds.height()));
}

QPointF BoardCanvas::boardToScreen(const QPointF& point) const {
    const QPointF delta = point - (m_document ? m_boardBounds.center() : QPointF());
    const qreal scale = baseScale() * m_zoom;
    return QPointF(rect().center()) + m_pan + QPointF(delta.x()*scale, -delta.y()*scale);
}

QPointF BoardCanvas::screenToBoard(const QPointF& point) const {
    const qreal scale=baseScale()*m_zoom;
    const QPointF delta=point-QPointF(rect().center())-m_pan;
    return (m_document?m_boardBounds.center():QPointF())+QPointF(delta.x()/scale,-delta.y()/scale);
}

void BoardCanvas::beginBlockSelection(bool mixed) {
    if (!m_document || pointerMode() || m_trackPlacementMode || m_measurementMode || m_panning) return;
    resetSelection(true,mixed);
}

BoardCanvas::BlockSelection BoardCanvas::describeMixedBlock(QRectF area,const MixedBlock* repeat) const {
    const auto& board=*m_document;
    BlockSelection selection;
    auto& block=selection.records;
    std::array<int,6> counts{};
    QMap<qsizetype,QList<PrimitiveId>> members;
    QSet<qsizetype> incomplete;
    const auto highlight=[&](PrimitiveId id,QPointF anchor) {
        if (!selection.layer) {
            selection.anchor=anchor;
            selection.layer=primitiveLayer(board,id);
        }
        bool glyphs=false;
        // 超长旧正文不可移动，只标出命中框，避免为拒绝项缓存数万字的字形路径。
        selection.outline.addPath(id.kind==PrimitiveKind::Text && board.texts.at(id.index).value.size()>32
            ? primitiveOutline(board,id) : moveOutline(board,id,glyphs));
    };
    const auto collect=[&](PrimitiveKind kind,const auto& list,auto anchor) {
        for (qsizetype i=0;i<list.size();++i) {
            const PrimitiveId id{kind,i};
            const auto part=list.at(i).source.component;
            const int layer=primitiveLayer(board,id);
            if (layer==11 || !layerVisible(layer)) {
                if (part>=0) incomplete.insert(part);
                continue;
            }
            auto box=primitiveBounds(board,id);
            if (kind==PrimitiveKind::Arc) {
                const auto& a=board.arcs.at(i);
                box=StudioArc{a.center.toPoint(),a.radius,a.quadrants,a.width,a.layer}.bounds();
            }
            // 丝印弧取实际象限，文字取随方向与镜像变换的命中框。整件还须全部成员可见、完整入框。
            const auto bounds=QRectF(boardToScreen(box.topLeft()),boardToScreen(box.bottomRight())).normalized();
            const bool inside=repeat ? (part>=0 ? repeat->components.contains(part) : repeat->free.contains(id))
                : box.isValid() && area.contains(bounds.topLeft()) && area.contains(bounds.bottomRight());
            if (part>=0) {
                if (inside) members[part].append(id);
                else {
                    incomplete.insert(part);
                    if (!repeat && area.intersects(bounds)) block.partialComponent=true;
                }
            } else if (inside) {
                block.free.append(id);
                ++counts[size_t(kind)];
                highlight(id,anchor(list.at(i)));
            }
        }
    };
    const auto center=[](const auto& item){ return item.center; };
    collect(PrimitiveKind::Track,board.tracks,[](const Track& t){ return t.start; });
    collect(PrimitiveKind::Pad,board.pads,center);
    collect(PrimitiveKind::Via,board.vias,center);
    collect(PrimitiveKind::Arc,board.arcs,center);
    collect(PrimitiveKind::Fill,board.fills,[](const Fill& f){ return f.rectangle.topLeft(); });
    collect(PrimitiveKind::Text,board.texts,[](const BoardText& t){ return t.position; });
    int skipped=0;
    for (auto it=members.cbegin();it!=members.cend();++it) {
        if (incomplete.contains(it.key())) { ++skipped; continue; }
        block.components.append(it.key());
        for (const auto id : it.value()) highlight(id,board.components.at(it.key()).origin);
    }
    selection.summary=QStringLiteral("已框选 %1 项 · 整件 %2\n走线 %3　焊盘 %4　过孔 %5\n圆弧 %6　填充 %7　文字 %8")
        .arg(block.free.size()+block.components.size()).arg(block.components.size())
        .arg(counts[0]).arg(counts[1]).arg(counts[2]).arg(counts[3]).arg(counts[4]).arg(counts[5]);
    if (!block.isEmpty()) selection.summary+=QStringLiteral("\n基点 (%1, %2) mil").arg(selection.anchor.x()).arg(selection.anchor.y());
    if (skipped) {
        block.partialComponent=true;
        selection.summary+=QStringLiteral("\n未选 %1 个部分入框或含隐藏层的元件。").arg(skipped);
    }
    return selection;
}

void BoardCanvas::clearSelection() {
    resetSelection(false);
}

void BoardCanvas::resetSelection(bool definingBlock,bool mixed) {
    m_mixedBlock.reset();
    if (mixed) m_mixedBlock.emplace();
    if (m_definingBlock || definingBlock)
        setCursor(definingBlock || m_trackPlacementMode || m_measurementMode ? Qt::CrossCursor : Qt::ArrowCursor);
    m_definingBlock = definingBlock;
    m_blockDrag.reset();
    m_selectedTracks.clear();
    m_selection.reset(); m_hits.clear(); m_hitPosition=-1; m_lastPickScreen.reset();
    m_focusedComponent.reset(); m_componentBox={};
    update();
    emit selectionChanged();
}

void BoardCanvas::selectNextOverlap() {
    if (!m_document || m_hits.isEmpty()) return;
    m_hitPosition=(m_hitPosition+1)%m_hits.size();
    m_selection=m_hits[m_hitPosition];
    update(); emit selectionChanged();
}

void BoardCanvas::centerOn(const QPointF& position) {
    clearSnapPreview();
    clearTrackHover();
    if (!std::isfinite(position.x()) || !std::isfinite(position.y())) return;
    const auto center=m_document?m_boardBounds.center():QPointF();
    const qreal scale=baseScale()*m_zoom;
    m_pan=QPointF((center.x()-position.x())*scale,(position.y()-center.y())*scale);
    m_background = {};
    m_lastPickScreen.reset();
    update(); emit viewChanged();
}

bool BoardCanvas::focusComponent(qsizetype index) {
    const auto document=m_document;
    const auto generation=m_documentGeneration;
    if (!document || index<0 || index>=document->components.size()) return false;
    emit interactionCancelRequested();
    if (generation!=m_documentGeneration || document!=m_document) return false;
    setMeasurementMode(false);
    if (generation!=m_documentGeneration || document!=m_document) return false;
    clearSelection();
    if (generation!=m_documentGeneration || document!=m_document) return false;
    const auto box=componentBounds(*document,index);
    const qreal fit=qMin(qMax(1,width()-100)/qMax(1.0,box.width()),
                        qMax(1,height()-100)/qMax(1.0,box.height()));
    m_zoom=std::clamp(fit/baseScale(),0.125,16.0);
    centerOn(box.center());
    if (generation!=m_documentGeneration || document!=m_document) return false;
    m_componentBox=box;
    m_focusedComponent=index;
    emit selectionChanged();
    return generation==m_documentGeneration && document==m_document;
}

void BoardCanvas::setMeasurementMode(bool enabled) {
    if (enabled) { emit interactionCancelRequested(); setTrackPlacementPreview(false); }
    m_measurementMode=enabled && m_document!=nullptr;
    m_measurementStart.reset();
    m_startAnchor.reset();
    clearSnapPreview();
    setMouseTracking(pointerMode() || (m_measurementMode && m_measurementSnap));
    if (m_measurementMode) clearSelection();
    setCursor(pointerMode() || m_measurementMode?Qt::CrossCursor:Qt::ArrowCursor);
    update(); emit measurementChanged();
}

void BoardCanvas::setEndpointDragEnabled(bool enabled) {
    m_endpointDragEnabled = enabled;
    if (!enabled) cancelEndpointDrag();
}

void BoardCanvas::cancelEndpointDrag() {
    if (!m_drag) return;
    m_drag.reset();
    m_trackSnapPreview.reset();
    if (m_trackGridSnap) m_background = {};
    update();
}

void BoardCanvas::setPadPairPreview(std::optional<PadPairPreview> preview) {
    m_padPairPreview=std::move(preview);
    if (!m_padPairPreview) m_pairScreen.reset();
    setProperty("routePreviewActive",m_padPairPreview && m_padPairPreview->routing);
    setProperty("routePreviewCompleted",m_padPairPreview && m_padPairPreview->completed);
    setProperty("routePreviewCount",m_padPairPreview ? m_padPairPreview->route.size() : 0);
    setProperty("padPairActive",m_padPairPreview.has_value());
    setProperty("padPairEnd",m_padPairPreview && m_padPairPreview->end ? QVariant(*m_padPairPreview->end) : QVariant());
    setMouseTracking(m_padPairPreview.has_value() || pointerMode() || m_trackPlacementMode || (m_measurementMode && m_measurementSnap));
    setCursor(m_padPairPreview || pointerMode() || m_trackPlacementMode || m_measurementMode ? Qt::CrossCursor : Qt::ArrowCursor);
    update();
}

void BoardCanvas::focusOutEvent(QFocusEvent* event) {
    // 完成候选的本窗网络菜单由主窗口限定；其它弹出菜单在主窗Show守卫作废。
    if (m_padPairPreview && !(m_padPairPreview->completed && event->reason()==Qt::PopupFocusReason)) emit interactionCancelRequested();
    if (m_blockDrag) clearSelection();
    cancelEndpointDrag();
    QWidget::focusOutEvent(event);
}

void BoardCanvas::setTrackGridSnapEnabled(bool enabled) {
    if (m_trackGridSnap == enabled) return;
    if (m_drag) clearTrackHover();
    m_trackGridSnap = enabled;
    if (m_trackPlacementMode) {
        m_background = {};
        updateTrackHover();
        update();
    }
}

void BoardCanvas::setTrackEndpointSnapEnabled(bool enabled) {
    if (m_trackEndpointSnap == enabled) return;
    if (m_drag) clearTrackHover();
    m_trackEndpointSnap = enabled;
    updateTrackHover();
    if (m_pointerOrigin && m_pointerScreen) pointAt(*m_pointerScreen);
}

void BoardCanvas::setTrackPlacementPreview(bool active, int width, int layer,
                                            std::optional<QPointF> start, std::optional<QPointF> end,
                                            const QList<QPointF>& vertices) {
    m_trackVertices = vertices;
    if (m_trackGridSnap && active != m_trackPlacementMode) m_background = {};
    if (!active || layer != m_trackLayer || start != m_trackStart) clearTrackHover();
    m_trackPlacementMode = active;
    m_trackWidth = width; m_trackLayer = layer; m_trackStart = start; m_trackEnd = end;
    setMouseTracking(active || (m_measurementMode && m_measurementSnap));
    setCursor(active || m_measurementMode ? Qt::CrossCursor : Qt::ArrowCursor);
    update();
}

BoardCanvas::TrackPick BoardCanvas::trackPickAt(const QPointF& screen) {
    const auto position = screenToBoard(screen);
    if (!std::isfinite(position.x()) || !std::isfinite(position.y())
        || std::abs(position.x()) > trackCoordinateLimit || std::abs(position.y()) > trackCoordinateLimit)
        return {position};
    const int layer = m_drag ? m_drag->layer : m_trackLayer;
    if (m_trackEndpointSnap && m_visibleLayers.contains(layer)) {
        if (!m_snapIndex) m_snapIndex.emplace().setDocument(m_document.get());
        // 仅补偿屏幕逆变换的浮点误差，保留恰好位于 10 像素边界的端点。
        constexpr qreal roundoffMil = 4 * std::numeric_limits<qreal>::epsilon() * trackCoordinateLimit;
        const qreal tolerance = snapRadiusPixels / (baseScale() * m_zoom) + roundoffMil;
        const auto endpoint = m_snapIndex->nearest(position, tolerance, QSet<int>{layer}, PrimitiveKind::Track);
        if (endpoint) return {endpoint->position, TrackSnap::Endpoint, endpoint->primitive.index};
    }
    if (m_trackGridSnap) return {gridPoint(position),TrackSnap::Grid};
    return {position};
}

void BoardCanvas::updateTrackHover() {
    if (!m_trackPlacementMode || !m_document || !m_trackHoverScreen) return;
    const auto pick = trackPickAt(*m_trackHoverScreen);
    if (m_trackSnapPreview || pick.snap != TrackSnap::None) {
        m_trackSnapPreview = pick.snap == TrackSnap::None ? std::nullopt : std::optional<TrackPick>(pick);
        update();
    }
    emit trackPlacementEndPreviewed(pick.point);
}

void BoardCanvas::clearTrackHover() {
    if (m_blockDrag) { m_blockDrag.reset(); update(); }
    cancelEndpointDrag();
    m_trackHoverScreen.reset();
    if (m_trackSnapPreview) { m_trackSnapPreview.reset(); update(); }
}

void BoardCanvas::clearMeasurement() {
    m_measurementStart.reset(); m_measurement.reset(); m_startAnchor.reset();
    clearSnapPreview();
    update(); emit measurementChanged();
}

void BoardCanvas::setMeasurementSnapEnabled(bool enabled) {
    m_measurementSnap = enabled && m_document != nullptr;
    clearSnapPreview();
    setMouseTracking(pointerMode() || m_trackPlacementMode || (m_measurementMode && m_measurementSnap));
    update(); emit measurementChanged();
}

std::optional<SnapPoint> BoardCanvas::measurementSnapAt(const QPointF& screen) {
    if (!m_measurementMode || !m_measurementSnap || !m_document) return {};
    if (!m_snapIndex) m_snapIndex.emplace().setDocument(m_document.get());
    // 捕捉半径保持为10个逻辑像素，不随缩放改变屏幕操作距离。
    return m_snapIndex->nearest(screenToBoard(screen), snapRadiusPixels / (baseScale() * m_zoom), m_visibleLayers);
}

void BoardCanvas::clearSnapPreview() {
    if (m_snapPreview) { m_snapPreview.reset(); update(); }
}

void BoardCanvas::setPointerTool(const QString& caption,std::optional<PointerOrigin> origin) {
    m_pointerCaption=caption;
    m_pointerOrigin=std::move(origin);
    clearPointerHover();
    clearTrackHover();
    m_panning=false;
    m_background={};
    setMouseTracking(pointerMode() || m_trackPlacementMode || (m_measurementMode && m_measurementSnap));
    setCursor(pointerMode() || m_measurementMode || m_trackPlacementMode || m_definingBlock ? Qt::CrossCursor : Qt::ArrowCursor);
    update();
}

void BoardCanvas::setPointerTurns(int turns) {
    if (!m_pointerOrigin || m_pointerOrigin->turns<0) return;
    m_pointerOrigin->turns=turns;
    m_pointerPreview.reset();
    if (m_pointerScreen) pointAt(*m_pointerScreen);
    update();
}

void BoardCanvas::clearPointerHover() {
    m_pointerScreen.reset();
    m_pointerSnap.reset();
    if (m_pointerPreview) { m_pointerPreview.reset(); update(); }
}

void BoardCanvas::pointAt(QPointF screen,bool commit) {
    if (!pointerMode() || !m_document || m_panning) return;
    if (!(screen.x()>=0 && screen.y()>=0 && screen.x()<width() && screen.y()<height())) { clearPointerHover(); return; }
    m_pointerScreen=screen;
    const auto raw=screenToBoard(screen);
    m_pointerSnap.reset();
    if (m_pointerOrigin && m_trackEndpointSnap && std::abs(raw.x())<=trackCoordinateLimit && std::abs(raw.y())<=trackCoordinateLimit) {
        if (!m_snapIndex) m_snapIndex.emplace().setDocument(m_document.get());
        const bool copying=!m_pointerOrigin->copySource.isEmpty();
        const bool line=!copying && m_selection && m_selection->kind==PrimitiveKind::Track;
        const auto visible=line ? QSet<int>{primitiveLayer(*m_document,*m_selection)} : m_visibleLayers;
        const auto exclude=[&](PrimitiveId id) {
            const auto component=primitiveSource(*m_document,id).component;
            if (copying) return component>=0 ? m_pointerOrigin->copySource.components.contains(component)
                                              : m_pointerOrigin->copySource.free.contains(id);
            if (m_mixedBlock) return component>=0 ? m_mixedBlock->records.components.contains(component)
                                                  : m_mixedBlock->records.free.contains(id);
            return id==m_selection || (m_focusedComponent && component==*m_focusedComponent);
        };
        m_pointerSnap=m_snapIndex->nearest(raw,snapRadiusPixels/(baseScale()*m_zoom),visible,
            line ? std::optional(PrimitiveKind::Track) : std::nullopt,exclude);
    }
    const auto point=m_pointerSnap ? m_pointerSnap->position : gridPoint(raw);
    if (!commit && m_pointerPreview && m_pointerPreview->point.x()==point.x() && m_pointerPreview->point.y()==point.y()) {
        if (m_pointerOrigin) update();
        return;
    }
    emit pointerPoint(point,commit);
}

void BoardCanvas::showPointerPreview(PointerPreview preview) {
    if (!pointerMode()) return;
    m_pointerPreview=std::move(preview);
    update();
}

QString BoardCanvas::pointerNotice() const {
    if (!pointerMode()) return {};
    QString status=QStringLiteral("移入画布选点");
    if (m_pointerPreview) {
        const auto& p=*m_pointerPreview;
        status=QStringLiteral("(%1, %2) mil · ").arg(p.point.x(),0,'f',0).arg(p.point.y(),0,'f',0)
            +(p.rejection.isEmpty() ? QStringLiteral("可放置") : QStringLiteral("不可放置：")+p.rejection);
    }
    if (m_pointerOrigin) {
        const auto& source=*m_pointerOrigin;
        const bool copying=!source.copySource.isEmpty();
        auto caption=m_pointerCaption;
        if (source.turns>=0) caption+=QStringLiteral(" · 逆时针 %1°（R 旋转）").arg(source.turns*90);
        if (m_pointerPreview) {
            const auto& p=*m_pointerPreview;
            const auto delta=p.point-source.point;
            status=(copying ? QStringLiteral("首份 (%1, %2) · 每份 Δ (%3, %4) mil · ") : QStringLiteral("目标 (%1, %2) · Δ (%3, %4) mil · "))
                .arg(p.point.x(),0,'f',0).arg(p.point.y(),0,'f',0).arg(delta.x(),0,'f',0).arg(delta.y(),0,'f',0)
                +(copying ? (p.rejection.isEmpty() ? QStringLiteral("可复制") : QStringLiteral("不可复制：")+p.rejection)
                          : (p.rejection.isEmpty() ? QStringLiteral("可移动") : QStringLiteral("不可移动：")+p.rejection));
        }
        const auto snap=m_pointerSnap ? QStringLiteral("已吸附对象 #%1").arg(m_pointerSnap->primitive.index+1) : QStringLiteral("25 mil 网格");
        return caption+'\n'+status+'\n'+snap+(copying ? QStringLiteral(" · 左击整批复制 · Esc 取消") : QStringLiteral(" · 左击移动一次 · Esc 取消"));
    }
    return m_pointerCaption+'\n'+status+QStringLiteral("\n25 mil 网格 · 左击逐个放置 · Esc 退出");
}

void BoardCanvas::drawPointer(QPainter& painter,int top) const {
    const QColor ink=m_pointerPreview && !m_pointerPreview->rejection.isEmpty() ? QColor(255,137,129) : QColor(108,240,210);
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    bool above=false;
    if (m_pointerOrigin) {
        painter.save();
        applyBoardTransform(painter);
        QPen pen(QColor(255,214,133),2,Qt::DashLine);
        pen.setCosmetic(true);
        painter.setPen(pen);
        painter.setBrush(QColor(16,26,35,160));
        painter.drawPath(m_pointerOrigin->outline);
        painter.restore();
        const auto origin=boardToScreen(m_pointerOrigin->point);
        painter.setPen(QPen(QColor(255,214,133),1,Qt::DotLine));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(origin,5,5);
        if (m_pointerPreview) painter.drawLine(origin,boardToScreen(m_pointerPreview->point));
    }
    if (m_pointerPreview) {
        const auto& p=*m_pointerPreview;
        const auto center=boardToScreen(p.point);
        above=center.y()>height()/2;
        painter.save();
        applyBoardTransform(painter);
        if (p.glyphs) painter.fillPath(p.outline,ink);
        else {
            QPen pen(ink,2); pen.setCosmetic(true);
            painter.setPen(pen);
            auto fill=ink; fill.setAlpha(95); painter.setBrush(fill);
            painter.drawPath(p.outline);
        }
        painter.restore();
        if (m_pointerSnap) {
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(QColor(255,218,90),2));
            painter.drawRect(QRectF(center-QPointF(6,6),QSizeF(12,12)));
        }
        painter.setPen(QPen(ink,1));
        painter.drawLine(center-QPointF(8,0),center+QPointF(8,0));
        painter.drawLine(center-QPointF(0,8),center+QPointF(0,8));
    }
    const auto text=pointerNotice();
    constexpr int flags=Qt::TextWrapAnywhere | Qt::AlignLeft | Qt::AlignTop;
    auto box=painter.boundingRect(QRect(20,0,width()-40,height()),flags,text);
    box.moveTop(above ? top+14 : height()-box.height()-18);
    painter.setPen(QPen(ink,1)); painter.setBrush(QColor(16,26,35,245));
    painter.drawRoundedRect(box.adjusted(-10,-7,10,7),5,5);
    painter.drawText(box,flags,text);
    painter.restore();
}

void BoardCanvas::enterEvent(QEnterEvent* event) {
    pointAt(event->position());
    QWidget::enterEvent(event);
}

void BoardCanvas::leaveEvent(QEvent* event) {
    m_pairScreen.reset();
    if (m_padPairPreview && m_padPairPreview->routing) emit padPairHoverEnded();
    clearPointerHover();
    clearSnapPreview();
    clearTrackHover();
    if (!m_trackVertices.isEmpty() && m_trackEnd) emit trackHoverEnded();
    QWidget::leaveEvent(event);
}

void BoardCanvas::resizeEvent(QResizeEvent* event) {
    clearSnapPreview();
    clearTrackHover();
    if (m_document && event->oldSize().isValid()) {
        const qreal previous=qMin(qMax(1,event->oldSize().width()-80)/qMax(1.0,m_boardBounds.width()),
                                  qMax(1,event->oldSize().height()-100)/qMax(1.0,m_boardBounds.height()));
        if (previous>0) m_pan*=baseScale()/previous;
    }
    m_background = {};
    QWidget::resizeEvent(event);
    if (m_pointerScreen) pointAt(*m_pointerScreen);
    if (m_padPairPreview && m_pairScreen && !m_panning) emit padPairPoint(screenToBoard(*m_pairScreen),false);
    update();
}

QHash<int,QColor> BoardCanvas::defaultColors() {
    QHash<int,QColor> result{{0,QColor(26,30,35)}, {14,QColor(65,72,81)},
                             {15,QColor(255,187,91)}, {16,QColor(100,240,220)}};
    for (int layer=1;layer<=13;++layer) result.insert(layer,layerColor(layer));
    return result;
}

void BoardCanvas::setBoardColors(const QHash<int,QColor>& colors) {
    if (m_colors==colors) return;
    for (int i=0;i<=16;++i) if (!colors.value(i).isValid() || colors.value(i).alpha()!=255) return;
    m_colors=colors;
    m_background={};
    update();
}

void BoardCanvas::setDraftKinds(const QSet<PrimitiveKind>& kinds) {
    if (m_draft==kinds) return;
    m_draft=kinds;
    m_background={};
    update();
    emit viewChanged();
}

void BoardCanvas::setGridVisible(bool visible) {
    m_background = {};
    m_gridVisible = visible;
    update();
    emit viewChanged();
}

void BoardCanvas::zoomIn() { zoomAt(1.25, rect().center()); }
void BoardCanvas::zoomOut() { zoomAt(0.8, rect().center()); }

void BoardCanvas::centerView() {
    clearSnapPreview();
    clearTrackHover();
    m_pan = {};
    m_background = {};
    update();
    emit viewChanged();
}

void BoardCanvas::resetView() {
    m_boardBounds = m_document ? m_document->bounds() : QRectF();
    m_zoom = 1.0;
    centerView();
}

void BoardCanvas::zoomAt(qreal factor, const QPointF& anchor) {
    clearSnapPreview();
    clearTrackHover();
    const qreal next = std::clamp(m_zoom * factor, 0.125, 16.0);
    const QPointF center = rect().center();
    const QPointF origin = center + m_pan;
    m_pan = anchor + (origin - anchor) * (next / m_zoom) - center;
    m_zoom = next;
    m_background = {};
    update();
    emit viewChanged();
}

QString BoardCanvas::documentNotice() const {
    if (!m_document) return {};
    const auto notice=noticeFor(*m_document,m_preview);
    const auto line=notice.text();
    // 优先将完整限制语移到下一行，避免裁掉“不可”或只露出半句。
    return fontMetrics().horizontalAdvance(line)<=width()-32 ? line : notice.summary+QLatin1Char('\n')+notice.limit;
}

void BoardCanvas::applyBoardTransform(QPainter& painter) const {
    painter.translate(QPointF(rect().center()) + m_pan);
    const qreal scale = baseScale() * m_zoom;
    painter.scale(scale, -scale);
    painter.translate(-m_boardBounds.center());
}

void BoardCanvas::drawBackground(QPainter& painter) const {
    painter.fillRect(rect(),m_colors.value(0));
    const QPointF origin = QPointF(rect().center()) + m_pan;
    if (m_gridVisible) {
        const bool placementGrid = m_document && (pointerMode() || ((m_trackPlacementMode || m_drag) && m_trackGridSnap));
        const qreal gridMil = placementGrid ? trackGridMil : 100.0;
        qreal spacing = (m_document ? gridMil * baseScale() : 24.0) * m_zoom;
        while (spacing < 8.0) spacing *= 2.0;
        // 放置网格缩小时可以省略部分点，放大时不画出无法吸附的细分点。
        while (!placementGrid && spacing > 64.0) spacing /= 2.0;
        const QPointF gridOrigin = m_document ? boardToScreen(QPointF()) : origin;
        painter.setPen(m_colors.value(14));
        for (qreal x = std::fmod(gridOrigin.x(), spacing); x < width(); x += spacing) {
            for (qreal y = std::fmod(gridOrigin.y(), spacing); y < height(); y += spacing) {
                painter.drawPoint(QPointF(x, y));
            }
        }
    }
    painter.setPen(QColor(163, 173, 185));
    painter.drawLine(origin + QPointF(-12, 0), origin + QPointF(12, 0));
    painter.drawLine(origin + QPointF(0, -12), origin + QPointF(0, 12));
    if (m_document) {
        painter.save();
        applyBoardTransform(painter);
        m_renderIndex.draw(painter,m_visibleLayers,m_draft,m_colors);
        painter.restore();
    }
}

void BoardCanvas::paintBackground(QPainter& painter) {
    // 只缓存网格与板图，不含选择、网络和测量。分数缩放的像素相位、文字的字体环境可能改变。
    const qreal ratio = devicePixelRatioF();
    const QSize pixels = size() * ratio;
    constexpr qint64 maxPixels = 8 * 1024 * 1024;
    if (!m_document || m_document->primitiveCount() < 5000 || !m_document->texts.isEmpty()
        || ratio != std::floor(ratio) || qint64(pixels.width()) * pixels.height() > maxPixels) {
        m_background = {};
        drawBackground(painter);
        return;
    }
    if (m_background.size() != pixels || m_background.devicePixelRatio() != ratio) {
        m_background = QImage(pixels, QImage::Format_RGB32);
        if (m_background.isNull()) {
            drawBackground(painter);
            return;
        }
        m_background.setDevicePixelRatio(ratio);
        QPainter background(&m_background);
        background.setWindow(rect());
        background.setViewport(rect());
        drawBackground(background);
    }
    painter.drawImage(QPointF(), m_background);
}

void BoardCanvas::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    paintBackground(painter);
    if (m_document) {
        painter.save();
        applyBoardTransform(painter);
        if (m_padPairPreview) {
            QPen pen(QColor(90,235,220),3); pen.setCosmetic(true);
            painter.setPen(pen); painter.setBrush(Qt::NoBrush);
            for (const auto i:m_padPairPreview->targets) if (i>=0 && i<m_document->pads.size())
                painter.drawPath(padOutline(m_document->pads[i]));
            pen.setColor(m_padPairPreview->rejected ? QColor(255,115,115) : QColor(255,210,80));
            pen.setStyle(Qt::DashLine); painter.setPen(pen);
            if (m_padPairPreview->routing) {
                pen.setColor(m_padPairPreview->ruleFailed ? QColor(255,115,115) : QColor(255,210,80));
                pen.setStyle(Qt::SolidLine);painter.setPen(pen);
                painter.drawPolyline(QPolygonF(m_padPairPreview->route));
                for (const auto& p:m_padPairPreview->route) painter.drawEllipse(p,5,5);
                if (!m_padPairPreview->completed && m_padPairPreview->end && !m_padPairPreview->route.isEmpty()) {
                    pen.setColor(m_padPairPreview->rejected ? QColor(255,115,115) : QColor(255,210,80));
                    pen.setStyle(Qt::DashLine);painter.setPen(pen);
                    painter.drawLine(m_padPairPreview->route.last(),*m_padPairPreview->end);
                }
            } else if (m_padPairPreview->start && m_padPairPreview->end)
                painter.drawLine(*m_padPairPreview->start,*m_padPairPreview->end);
            for (const auto p:{m_padPairPreview->start,m_padPairPreview->end}) if (p) painter.drawEllipse(*p,12,12);
            pen.setColor(QColor(255,85,100));pen.setStyle(Qt::DashDotLine);painter.setPen(pen);
            for (const auto& [layer,box]:m_padPairPreview->obstacles) if (layerVisible(layer)) {
                painter.drawRect(box.adjusted(-8,-8,8,8));
                painter.drawLine(box.topLeft()-QPointF(8,8),box.bottomRight()+QPointF(8,8));
            }
        }
        if (m_connection && m_netPads.size()==2) {
            const auto& a=m_document->pads[m_netPads.first()];
            const auto& b=m_document->pads[m_netPads.last()];
            if (layerVisible(a.layer) && layerVisible(b.layer)) {
                QPen connection(m_colors.value(15),2,Qt::DashLine);
                connection.setCosmetic(true);
                painter.setPen(connection);
                painter.drawLine(a.center,b.center);
            }
        }
        if (!m_netPads.isEmpty()) {
            QPen netPen(m_colors.value(16));netPen.setCosmetic(true);netPen.setWidthF(2);
            painter.setPen(netPen);painter.setBrush(Qt::NoBrush);
            for (const auto index:m_netPads) if (m_visibleLayers.contains(m_document->pads[index].layer)) painter.drawPath(padOutline(m_document->pads[index]));
        }
        if (m_mixedBlock && !m_pointerOrigin && !m_mixedBlock->records.isEmpty()) {
            painter.save();
            QPen pen(QColor(255,224,100),2);
            pen.setCosmetic(true);
            painter.setPen(pen);
            painter.setBrush(QColor(255,224,100,65));
            painter.drawPath(m_mixedBlock->outline);
            painter.resetTransform();
            painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(boardToScreen(m_mixedBlock->anchor),6,6);
            painter.restore();
        }
        if (!m_selectedTracks.isEmpty()) {
            QPen pen(QColor(255, 224, 100), 3);
            pen.setCosmetic(true);
            painter.setPen(pen);
            for (const auto index : m_selectedTracks) {
                const auto& track = m_document->tracks[index];
                painter.drawLine(track.start, track.end);
            }
        }
        if (!m_pointerOrigin && m_selection && m_visibleLayers.contains(primitiveLayer(*m_document,*m_selection))) {
            painter.setBrush(Qt::NoBrush);
            QPen pen(QColor(250,250,250)); pen.setWidthF(2); pen.setCosmetic(true); pen.setStyle(Qt::DashLine);
            painter.setPen(pen);
            painter.drawPath(primitiveOutline(*m_document,*m_selection));
        }
        if (!m_pointerOrigin && m_focusedComponent) {
            QPen pen(QColor(250,250,250)); pen.setCosmetic(true); pen.setWidthF(2); pen.setStyle(Qt::DashLine);
            painter.setPen(pen); painter.setBrush(Qt::NoBrush); painter.drawRect(m_componentBox);
        }
        if (m_drag) {
            QPen pen(QColor(255,218,90), 2, Qt::DashLine);
            pen.setCosmetic(true);
            painter.setPen(pen);
            painter.drawLine(m_drag->fixed, m_drag->preview);
        }
        if (m_trackPlacementMode && m_trackVertices.size() >= 2 && m_visibleLayers.contains(m_trackLayer)) {
            QPen pen(m_colors.value(m_trackLayer,layerColor(m_trackLayer)));
            pen.setWidthF(m_trackWidth); pen.setCapStyle(Qt::RoundCap); pen.setJoinStyle(Qt::RoundJoin);
            painter.setPen(pen);
            painter.drawPolyline(m_trackVertices.constData(), int(m_trackVertices.size()));
            QPen center(QColor(255,218,90), 1, Qt::DashLine);
            center.setCosmetic(true);
            painter.setPen(center);
            painter.drawPolyline(m_trackVertices.constData(), int(m_trackVertices.size()));
        }
        if (m_trackPlacementMode && m_trackStart && m_trackEnd && m_visibleLayers.contains(m_trackLayer)) {
            QPen pen(m_colors.value(m_trackLayer,layerColor(m_trackLayer))); pen.setWidthF(m_trackWidth); pen.setCapStyle(Qt::RoundCap);
            painter.setOpacity(0.65); painter.setPen(pen); painter.drawLine(*m_trackStart, *m_trackEnd);
            painter.setOpacity(1);
        }
        painter.restore();
        if (!m_highlightSegments.isEmpty() && layerVisible(m_highlightLayer)) {
            painter.save();
            painter.setPen(QPen(m_colors.value(16),3));
            for (const auto& segment : std::as_const(m_highlightSegments))
                painter.drawLine(boardToScreen(segment.p1()),boardToScreen(segment.p2()));
            painter.restore();
        }
        if (!m_highlightPath.isEmpty() && layerVisible(m_highlightLayer)) {
            QPolygonF path;
            for (const auto& point : std::as_const(m_highlightPath)) path.append(boardToScreen(point));
            painter.save();
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(m_colors.value(16),3));
            if (path.size()>1) painter.drawPolyline(path);
            painter.drawEllipse(path.first(),6,6);
            if (m_markHighlightEnd) painter.drawEllipse(path.last(),6,6);
            painter.restore();
        }
        if (m_trackPlacementMode && m_trackStart) {
            painter.setPen(QPen(QColor(255,218,90),2)); painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(boardToScreen(*m_trackStart),5,5);
        }
        if (m_trackSnapPreview) {
            const auto point = boardToScreen(m_trackSnapPreview->point);
            painter.setBrush(Qt::NoBrush);
            if (m_trackSnapPreview->snap == TrackSnap::Endpoint) {
                painter.setPen(QPen(QColor(255,218,90),2));
                painter.drawRect(QRectF(point - QPointF(6,6), QSizeF(12,12)));
            } else {
                painter.setPen(QPen(QColor(150,205,255),2));
                const QPointF diamond[]{point + QPointF(0,-6), point + QPointF(6,0),
                                        point + QPointF(0,6), point + QPointF(-6,0)};
                painter.drawPolygon(diamond, 4);
            }
        }
        // 测量覆盖层在屏幕坐标中绘制，线宽和端点标记不随缩放增粗。
        if (m_measurement) {
            painter.setPen(QPen(QColor(120,235,215),2,Qt::DashLine));
            const QPointF a=boardToScreen(m_measurement->start), b=boardToScreen(m_measurement->end);
            painter.drawLine(a,b);
            for (const auto& p : {a,b}) {
                painter.drawLine(p-QPointF(5,0),p+QPointF(5,0));
                painter.drawLine(p-QPointF(0,5),p+QPointF(0,5));
            }
        }
        if (m_measurementStart) {
            painter.setPen(QPen(QColor(120,235,215),2));
            const auto p=boardToScreen(*m_measurementStart);
            painter.drawEllipse(p,5,5);
        }
        if (m_snapPreview) {
            painter.setPen(QPen(QColor(255, 218, 90), 2));
            painter.setBrush(Qt::NoBrush);
            const auto point = boardToScreen(m_snapPreview->position);
            painter.drawRect(QRectF(point - QPointF(6, 6), QSizeF(12, 12)));
        }
        if (m_blockDrag) {
            painter.setPen(QPen(QColor(255, 224, 100), 2, Qt::DashLine));
            painter.setBrush(QColor(255, 224, 100, 28));
            painter.drawRect(m_blockDrag->normalized());
        }
        const auto notice=documentNotice();
        const int flags=Qt::AlignVCenter | Qt::TextWordWrap;
        QRect textRect(16,6,width()-32,28);
        textRect.setHeight(qMax(textRect.height(),painter.boundingRect(textRect,flags,notice).height()));
        painter.setPen(QColor(214,220,229));
        painter.fillRect(textRect.adjusted(-8,0,8,0),QColor(26,30,35,230));
        painter.drawText(textRect,flags,notice);
        if (m_padPairPreview) {
            QRect box(16,textRect.bottom()+10,width()-32,175);
            painter.setPen(QColor(255,225,130));
            painter.fillRect(box.adjusted(-8,-4,8,4),QColor(26,30,35,240));
            painter.drawText(box,Qt::AlignTop|Qt::TextWordWrap,m_padPairPreview->notice);
        }
        if (pointerMode()) drawPointer(painter,textRect.bottom());
        return;
    }
    drawEmptyHelp(painter,rect());
}

void BoardCanvas::keyPressEvent(QKeyEvent* event) {
    if (m_padPairPreview && event->modifiers()==Qt::NoModifier
        && (event->key()==Qt::Key_Space || (m_padPairPreview->routing && (event->key()==Qt::Key_Backspace
            || event->key()==Qt::Key_Return || event->key()==Qt::Key_Enter)))) {
        if (!event->isAutoRepeat()) {
            if (event->key()==Qt::Key_Space) emit padPairStartRequested();
            else if (event->key()==Qt::Key_Backspace) emit padPairBackRequested();
            else emit padPairCommitRequested();
        }
        event->accept();return;
    }
    if ((m_padPairPreview || pointerMode() || m_trackPlacementMode || m_measurementMode)
        && event->key()==Qt::Key_Escape && event->modifiers()==Qt::NoModifier) {
        emit interactionCancelRequested();
        setTrackPlacementPreview(false); setMeasurementMode(false); clearSelection();
        event->accept(); return;
    }
    // 兼容字母只在画布焦点内生效，不截获文件名或属性编辑框输入。
    if (event->modifiers() == Qt::NoModifier) {
        if (event->key() == Qt::Key_PageUp) { zoomIn(); event->accept(); return; }
        if (event->key() == Qt::Key_PageDown) { zoomOut(); event->accept(); return; }
        if (event->key() >= Qt::Key_A && event->key() <= Qt::Key_Z) {
            const QString key(QChar(event->key()));
            for (const auto& menu : commandCatalog()) {
                if (menu.key == key) {
                    emit legacyMenuRequested(key);
                    event->accept();
                    return;
                }
            }
        }
    }
    QWidget::keyPressEvent(event);
}

void BoardCanvas::wheelEvent(QWheelEvent* event) {
    if (event->angleDelta().y() == 0) { event->ignore(); return; }
    if (pointerMode() && !m_panning) m_pointerScreen=event->position();
    if (m_padPairPreview && !m_panning) m_pairScreen=event->position();
    zoomAt(std::pow(1.25, event->angleDelta().y() / 120.0), event->position());
    event->accept();
}

void BoardCanvas::mousePressEvent(QMouseEvent* event) {
    const auto selection = m_selection;
    const auto generation = m_documentGeneration;
    const bool pointing=pointerMode();
    setFocus(Qt::MouseFocusReason);
    if (event->button()==Qt::LeftButton && m_document) {
        if (generation != m_documentGeneration || selection != m_selection || pointing!=pointerMode()) { event->accept(); return; }
        if (m_padPairPreview) {
            m_pairScreen=event->position();
            if (event->modifiers()==Qt::NoModifier && event->buttons()==Qt::LeftButton)
                emit padPairPoint(screenToBoard(event->position()),true);
            event->accept(); return;
        }
        if (pointing) {
            if (event->modifiers()==Qt::NoModifier && event->buttons()==Qt::LeftButton) {
                pointAt(event->position(),true);
                // 单次提交会刷新文档。按新变换重算下一点，不能沿用上一修订的绿色预览。
                if (pointerMode() && !m_pointerPreview) pointAt(event->position());
            }
            event->accept(); return;
        }
        if (m_trackPlacementMode) {
            const auto pick = trackPickAt(event->position());
            clearTrackHover();
            emit trackPlacementPointPicked(pick.point, screenToBoard(event->position()), pick.trackIndex);
            event->accept(); return;
        }
        if (m_measurementMode) {
            const auto snap = measurementSnapAt(event->position());
            const auto position = snap ? snap->position : screenToBoard(event->position());
            const auto anchor = snap ? std::optional<PrimitiveId>(snap->primitive) : std::nullopt;
            clearSnapPreview();
            if (m_measurementStart) {
                m_measurement=Measurement{*m_measurementStart,position,m_startAnchor,anchor};
                m_measurementStart.reset(); m_startAnchor.reset();
            } else {
                m_measurement.reset(); m_measurementStart=position; m_startAnchor=anchor;
            }
            update(); emit measurementChanged(); event->accept(); return;
        }
        if (m_definingBlock) {
            if (!m_panning) m_blockDrag = QRectF(event->position(), event->position());
            update();
            event->accept(); return;
        }
        m_selectedTracks.clear();
        m_mixedBlock.reset();
        if (m_endpointDragEnabled && !m_panning && event->modifiers() == Qt::ShiftModifier
            && m_selection && m_selection->kind == PrimitiveKind::Track) {
            const auto& track = m_document->tracks[m_selection->index];
            const auto near = [&](QPointF p) {
                return QLineF(event->position(), boardToScreen(p)).length() <= snapRadiusPixels;
            };
            const bool start = near(track.start), end = near(track.end);
            if (start && end) { event->accept(); return; }
            if ((start || end) && m_visibleLayers.contains(track.layer)) {
                m_drag = EndpointDrag{start, event->position(), start ? track.end : track.start,
                                      start ? track.start : track.end, track.layer};
                if (m_trackGridSnap) m_background = {};
                update();
                event->accept(); return;
            }
        }
        m_focusedComponent.reset(); m_componentBox={};
        const auto hits=m_hitTester.hitTest(screenToBoard(event->position()),6.0/(baseScale()*m_zoom),m_visibleLayers);
        const bool samePlace=m_lastPickScreen && (event->position()-*m_lastPickScreen).manhattanLength()<=4;
        const bool cycle=samePlace && hits==m_hits && !hits.isEmpty() && m_hitPosition>=0;
        m_hits=hits;
        m_lastPickScreen=event->position();
        if (m_hits.isEmpty()) { clearSelection(); }
        else {
            m_hitPosition=cycle?(m_hitPosition+1)%m_hits.size():0;
            m_selection=m_hits[m_hitPosition];
            update(); emit selectionChanged();
        }
        event->accept(); return;
    }
    if (event->button() == Qt::MiddleButton) {
        clearPointerHover();
        clearSnapPreview();
        clearTrackHover();
        m_panning = true;
        m_pairScreen.reset();
        if (m_padPairPreview && m_padPairPreview->routing) emit padPairHoverEnded();
        m_lastMouse = event->position();
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void BoardCanvas::mouseMoveEvent(QMouseEvent* event) {
    if (m_panning) {
        m_pan += event->position() - m_lastMouse;
        m_background = {};
        m_lastMouse = event->position();
        update();
        event->accept();
        return;
    }
    if (m_padPairPreview) {
        m_pairScreen=event->position();
        emit padPairPoint(screenToBoard(event->position()),false);
        event->accept(); return;
    }
    if (pointerMode()) {
        pointAt(event->position());
        event->accept(); return;
    }
    if (m_blockDrag) {
        if (event->buttons() & Qt::LeftButton) m_blockDrag->setBottomRight(event->position());
        else m_blockDrag.reset();
        update();
        event->accept(); return;
    }
    if (m_drag) {
        if (!(event->buttons() & Qt::LeftButton)) { clearTrackHover(); return; }
        const auto pick = trackPickAt(event->position());
        m_drag->preview = pick.point;
        m_trackSnapPreview = pick.snap == TrackSnap::None ? std::nullopt : std::optional<TrackPick>(pick);
        update();
        event->accept(); return;
    }
    if (m_trackPlacementMode && m_document) {
        m_trackHoverScreen = event->position();
        updateTrackHover();
        event->accept(); return;
    }
    if (m_measurementMode && m_measurementSnap) {
        m_snapPreview = measurementSnapAt(event->position());
        update();
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void BoardCanvas::mouseReleaseEvent(QMouseEvent* event) {
    if (m_blockDrag && event->button() == Qt::LeftButton) {
        const auto start = m_blockDrag->topLeft();
        const auto area = QRectF(start, event->position()).normalized();
        m_blockDrag.reset();
        const bool validDrag = m_document && area.isValid() && rect().contains(event->position().toPoint())
            && (event->position() - start).manhattanLength() >= QApplication::startDragDistance();
        // 混合板无效手势只撤掉临时矩形，保留十字光标和拖框提示；有效空框仍正常结束。
        if (m_mixedBlock && !validDrag) {
            update();
            event->accept();
            return;
        }
        m_definingBlock = false;
        if (validDrag) {
            if (m_mixedBlock) m_mixedBlock=describeMixedBlock(area);
            // 规范板仍按中心线两端的精确屏幕位置框选，不算线宽、端帽或单击容差。
            else for (qsizetype i = 0; i < m_document->tracks.size(); ++i) {
                const auto& track = m_document->tracks[i];
                if (track.source.component < 0 && m_visibleLayers.contains(track.layer)
                    && area.contains(boardToScreen(track.start)) && area.contains(boardToScreen(track.end)))
                    m_selectedTracks.append(i);
            }
        }
        setCursor(Qt::ArrowCursor);
        update();
        event->accept();
        emit selectionChanged();
        return;
    }
    if (m_drag && event->button() == Qt::LeftButton) {
        const auto drag = *m_drag;
        const auto raw = screenToBoard(event->position());
        const auto pick = trackPickAt(event->position());
        clearTrackHover();
        event->accept();
        if (rect().contains(event->position().toPoint())
            && (event->position() - drag.press).manhattanLength() >= QApplication::startDragDistance())
            emit endpointDropped(drag.start, pick.point, raw, pick.trackIndex);
        return;
    }
    if (event->button() == Qt::MiddleButton && m_panning) {
        m_panning = false;
        setCursor(m_padPairPreview || pointerMode() || m_trackPlacementMode || m_measurementMode || m_definingBlock ? Qt::CrossCursor : Qt::ArrowCursor);
        if (m_padPairPreview) {
            m_pairScreen=event->position();
            emit padPairPoint(screenToBoard(event->position()),false);
        }
        pointAt(event->position());
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

}

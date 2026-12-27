#include "ui/BoardRenderer.h"
#include "geometry/BoardGeometry.h"
#include <QPainter>

namespace pt {
QColor layerColor(int layer) {
    static const QColor colors[]{QColor(230,230,230), QColor(239,85,70), QColor(198,120,220),
        QColor(105,194,225), QColor(239,162,83), QColor(110,210,180), QColor(85,145,250),
        QColor(245,215,95), QColor(215,165,105), QColor(115,190,125), QColor(195,125,190),
        QColor(190,205,220), QColor(225,125,175), QColor(239,105,65)};
    return colors[qBound(0, layer, 13)];
}

QString layerName(int layer) {
    static const QStringList names{QStringLiteral("无"), QStringLiteral("顶层铜"), QStringLiteral("内层 1"),
        QStringLiteral("内层 2"), QStringLiteral("内层 3"), QStringLiteral("内层 4"), QStringLiteral("底层铜"),
        QStringLiteral("顶层丝印"), QStringLiteral("底层丝印"), QStringLiteral("地平面"), QStringLiteral("电源平面"),
        QStringLiteral("板框"), QStringLiteral("禁止布线层"), QStringLiteral("多层焊盘 / 过孔")};
    return names.value(layer, QStringLiteral("未知图层"));
}

void BoardRenderIndex::setDocument(std::shared_ptr<const BoardDocument> document) {
    m_document=std::move(document);
    m_tracks={};
    m_pads={};
    if (!m_document) return;
    // 连续分块保持同层绘制顺序；最后的钻孔也必须落入焊盘块的包围框。
    auto build=[](const auto& items, QList<Block>& blocks, auto bounds) {
        if (items.size()<5000) return;
        blocks.reserve((items.size()+blockSize-1)/blockSize);
        for (qsizetype i=0;i<items.size();++i) {
            if (i%blockSize==0) blocks.append(Block{});
            auto& block=blocks.last();
            const auto& item=items[i];
            block.bounds=block.bounds.united(bounds(item));
            if (item.layer>=1 && item.layer<=13) block.layers|=1u<<item.layer;
        }
    };
    build(m_document->tracks,m_tracks,[](const Track& track) {
        const qreal r=track.width/2.0;
        return QRectF(track.start,track.end).normalized().adjusted(-r,-r,r,r);
    });
    build(m_document->pads,m_pads,[](const Pad& pad) {
        const qreal w=qMax(pad.width,pad.drill),h=qMax(pad.height,pad.drill);
        return QRectF(pad.center-QPointF(w/2,h/2),QSizeF(w,h));
    });
}

void BoardRenderIndex::draw(QPainter& painter, const QSet<int>& visible, const QSet<PrimitiveKind>& draft,
                            const QHash<int,QColor>& colors) const {
    if (m_document) drawImpl(painter,*m_document,visible,colors,draft);
}

void drawBoard(QPainter& painter, const BoardDocument& board, const QSet<int>& visible,
               const QHash<int,QColor>& colors, const QSet<PrimitiveKind>& draft) {
    BoardRenderIndex().drawImpl(painter,board,visible,colors,draft);
}

void BoardRenderIndex::drawImpl(QPainter& painter, const BoardDocument& board, const QSet<int>& visible,
                                const QHash<int,QColor>& colors, const QSet<PrimitiveKind>& draft) const {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    // 只对当前视口内的图元提交绘图；图元从不创建 QWidget 子控件。
    bool invertible = false;
    const auto inverse = painter.worldTransform().inverted(&invertible);
    const QRectF viewport = invertible ? inverse.mapRect(QRectF(painter.viewport())).normalized() : board.bounds();
    auto inView = [&](const QRectF& bounds) { return viewport.intersects(bounds.normalized().adjusted(-1, -1, 1, 1)); };
    auto visit=[&](const auto& items,const QList<Block>& blocks,int layer,auto draw) {
        if (blocks.isEmpty()) {
            for (const auto& item:items) draw(item);
            return;
        }
        for (qsizetype i=0;i<blocks.size();++i) {
            const auto& block=blocks[i];
            if (layer && !(block.layers & (1u<<layer))) continue;
            if (!inView(block.bounds)) continue;
            const auto end=qMin(items.size(),(i+1)*blockSize);
            for (auto j=i*blockSize;j<end;++j) draw(items[j]);
        }
    };
    const bool missingFont=!board.texts.isEmpty() && !boardTextFontAvailable();
    for (int layer : boardLayerDrawOrder) {
        if (!visible.contains(layer)) continue;
        const QColor color = colors.value(layer,layerColor(layer));
        const auto shapeStyle=[&](PrimitiveKind kind) {
            if (draft.contains(kind)) { painter.setPen(QPen(color,0)); painter.setBrush(Qt::NoBrush); }
            else { painter.setPen(Qt::NoPen); painter.setBrush(color); }
        };
        shapeStyle(PrimitiveKind::Fill);
        for (const auto& fill : board.fills) {
            if (fill.layer == layer && inView(fill.rectangle)) painter.drawRect(fill.rectangle);
        }
        const bool thinTracks=draft.contains(PrimitiveKind::Track);
        int penWidth=-1;
        visit(board.tracks,m_tracks,layer,[&](const Track& track) {
            if (track.layer != layer) return;
            const qreal margin = track.width / 2.0;
            if (!inView(QRectF(track.start, track.end).normalized().adjusted(-margin,-margin,margin,margin))) return;
            const int width=thinTracks ? 0 : track.width;
            if (width!=penWidth) {
                penWidth=width;
                painter.setPen(QPen(color,penWidth,Qt::SolidLine,Qt::RoundCap));
            }
            painter.drawLine(track.start, track.end);
        });
        painter.setBrush(Qt::NoBrush);
        for (const auto& arc : board.arcs) {
            if (arc.layer != layer) continue;
            const QRectF box(arc.center.x() - arc.radius, arc.center.y() - arc.radius, 2.0 * arc.radius, 2.0 * arc.radius);
            if (!inView(box.adjusted(-arc.width,-arc.width,arc.width,arc.width))) continue;
            painter.setPen(QPen(color, draft.contains(PrimitiveKind::Arc) ? 0 : arc.width, Qt::SolidLine, Qt::RoundCap));
            painter.drawPath(arcCenterline(arc));
        }
        shapeStyle(PrimitiveKind::Pad);
        QPainterPath outline;
        visit(board.pads,m_pads,layer,[&](const Pad& pad) {
            if (pad.layer != layer) return;
            const qreal x = pad.center.x(), y = pad.center.y(), w = pad.width, h = pad.height;
            const QRectF box(x-w/2, y-h/2, w,h);
            if (!inView(box)) return;
            setPadOutline(outline,pad);
            painter.drawPath(outline);
        });
        if (layer == 13) {
            shapeStyle(PrimitiveKind::Via);
            for (const auto& via : board.vias) {
                const qreal r = via.diameter/2.0;
                if (inView(QRectF(via.center-QPointF(r,r),via.center+QPointF(r,r)))) painter.drawEllipse(via.center,r,r);
            }
        }
        for (const auto& text : board.texts) {
            if (text.layer != layer || text.value.isEmpty() || !inView(text.previewEnvelope())) continue;
            painter.save();
            painter.setWorldTransform(boardTextTransform(text),true);
            if (draft.contains(PrimitiveKind::Text)) {
                painter.setPen(QPen(color,0)); painter.setBrush(Qt::NoBrush);
                painter.drawRect(boardTextLocalBounds(text.value));
            } else if (missingFont) {
                // 缺字体时后端绘制的替代方块可能不跟随旋转，用虚框标出文字区域。
                if (!text.value.trimmed().isEmpty()) {
                    painter.setPen(QPen(color,0,Qt::DashLine)); painter.setBrush(Qt::NoBrush);
                    painter.drawRect(boardTextLocalBounds(text.value));
                }
            } else {
                painter.setFont(boardTextFont()); painter.setPen(color);
                painter.drawText(QPointF(0,0), text.value);
            }
            painter.restore();
        }
    }
    painter.setPen(Qt::NoPen); painter.setBrush(colors.value(0,QColor(26,30,35)));
    visit(board.pads,m_pads,0,[&](const Pad& pad) {
        const qreal r = pad.drill/2.0;
        if (visible.contains(pad.layer) && r > 0 && inView(QRectF(pad.center-QPointF(r,r),pad.center+QPointF(r,r)))) painter.drawEllipse(pad.center,r,r);
    });
    if (visible.contains(13)) for (const auto& via : board.vias) {
        const qreal r = via.drill/2.0;
        if (r > 0 && inView(QRectF(via.center-QPointF(r,r),via.center+QPointF(r,r)))) painter.drawEllipse(via.center,r,r);
    }
    painter.restore();
}
}

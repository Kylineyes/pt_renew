#pragma once

#include <QRectF>

namespace pt {

class StudioViewport {
public:
    void configure(QRectF view, QSize board) {
        m_view = view;
        if (board != m_board) {
            m_board = board;
            fit();
        }
    }
    void fit() {
        m_zoom = 1;
        m_center = {m_board.width() / 2.0, m_board.height() / 2.0};
    }
    void setOrigin(QPoint origin) { m_origin = origin; m_relative = true; }
    void setRelative(bool relative) { m_relative = relative; }
    bool relative() const { return m_relative; }
    QPoint origin() const { return m_origin; }
    QPoint coordinates(QPoint absolute) const { return m_relative ? absolute-m_origin : absolute; }
    QPoint absolute(QPoint coordinates) const { return m_relative ? coordinates+m_origin : coordinates; }
    qreal zoom() const { return m_zoom; }
    qreal scale() const {
        return m_zoom * qMin(m_view.width() / m_board.width(), m_view.height() / m_board.height());
    }
    QPointF project(QPointF point) const {
        const auto d = point - m_center;
        return m_view.center() + QPointF(d.x(), -d.y()) * scale();
    }
    QPointF unproject(QPointF pixel) const {
        const auto d = (pixel - m_view.center()) / scale();
        return m_center + QPointF(d.x(), -d.y());
    }
    QRectF boardRect() const {
        return {project({0, qreal(m_board.height())}), project({qreal(m_board.width()), 0})};
    }
    void pan(QPointF pixels) {
        m_center += QPointF(-pixels.x(), pixels.y()) / scale();
        m_center.setX(qBound(0.0, m_center.x(), qreal(m_board.width())));
        m_center.setY(qBound(0.0, m_center.y(), qreal(m_board.height())));
    }
    void zoomAt(qreal value, QPointF pixel) {
        const auto point = unproject(pixel);
        m_zoom = qBound(0.125, value, 64.0);
        pan(pixel - project(point));
    }
    static QPoint edgePan(QPoint pixel, QSize size) {
        if (!QRect(QPoint(),size).contains(pixel) || pixel.y()<28) return {};
        return {pixel.x()<18 ? 10 : pixel.x()>=size.width()-18 ? -10 : 0,
                pixel.y()<46 ? 10 : pixel.y()>=size.height()-18 ? -10 : 0};
    }
    void centerOn(QPointF point) { pan(m_view.center() - project(point)); }
    void zoomBy(qreal factor) { zoomAt(m_zoom * factor, m_view.center()); }
private:
    QRectF m_view{0, 0, 1, 1};
    QSize m_board{1, 1};
    QPointF m_center{0.5, 0.5};
    QPoint m_origin;
    bool m_relative = false;
    qreal m_zoom = 1;
};

}

#pragma once

#include "domain/BoardDocument.h"
#include <QFont>
#include <QPainterPath>
#include <QSet>
#include <QTransform>
#include <array>
#include <optional>

namespace pt {

inline constexpr std::array<int,13> boardLayerDrawOrder{11,12,9,10,5,4,3,2,6,1,13,8,7};

// 与显示端共享的轮廓，均为板坐标（mil，Y 向上）。
void setPadOutline(QPainterPath& path, const Pad& pad);
QPainterPath padOutline(const Pad& pad);
QPainterPath arcCenterline(const Arc& arc);
QPainterPath arcOutline(const Arc& arc);
QFont boardTextFont();
bool boardTextFontAvailable();
QTransform boardTextTransform(const BoardText& text);
QRectF boardTextLocalBounds(const QString& value);
QPainterPath boardTextOutline(const BoardText& text,bool& glyphs);
QPainterPath primitiveOutline(const BoardDocument& board, PrimitiveId id);
QPainterPath moveOutline(const BoardDocument& board,PrimitiveId id,bool& glyphs);
QRectF primitiveBounds(const BoardDocument& board, PrimitiveId id);
int primitiveLayer(const BoardDocument& board, PrimitiveId id);
PrimitiveSource primitiveSource(const BoardDocument& board, PrimitiveId id);
QString primitiveDescription(const BoardDocument& board, PrimitiveId id);
// 成员下标仅对传入的不可变板图有效，不作为写出身份。
struct ComponentProjection {
    QList<PrimitiveId> members;
    QRectF bounds;
    QPointF origin, minimum, maximum;
    QPointF minimumDelta() const { return QPointF(-1000000, -1000000) - minimum; }
    QPointF maximumDelta() const { return QPointF(1000000, 1000000) - maximum; }
    QTransform rotation(int quarterTurns) const;
    ComponentProjection rotated(int quarterTurns) const;
    std::optional<QPointF> targetOrigin(QPoint delta) const;
};
std::optional<ComponentProjection> componentProjection(const BoardDocument& board, qsizetype index);
QRectF componentBounds(const BoardDocument& board, qsizetype index);
QString componentDescription(const BoardDocument& board, qsizetype index);

// 缓存包围盒粗筛，候选再做轮廓精测，不按包围盒直接选中圆弧内部空白。
class BoardHitTester {
public:
    void setDocument(std::shared_ptr<const BoardDocument> document);
    QList<PrimitiveId> hitTest(const QPointF& position, qreal toleranceMil, const QSet<int>& visible) const;
private:
    struct Item { PrimitiveId id; QRectF bounds; };
    std::shared_ptr<const BoardDocument> m_document;
    std::array<QList<Item>, 14> m_layers;
};

}

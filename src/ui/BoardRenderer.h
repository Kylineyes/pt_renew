#pragma once
#include "domain/BoardDocument.h"
#include <QColor>
#include <QHash>
#include <QSet>

class QPainter;
namespace pt {

QColor layerColor(int layer);
QString layerName(int layer);

// 索引和绘制共用不可变快照，不能将旧索引套到新文档上。
class BoardRenderIndex {
public:
    void setDocument(std::shared_ptr<const BoardDocument> document);
    void draw(QPainter& painter, const QSet<int>& visibleLayers, const QSet<PrimitiveKind>& draft = {},
              const QHash<int,QColor>& colors = {}) const;
private:
    friend void drawBoard(QPainter&, const BoardDocument&, const QSet<int>&, const QHash<int,QColor>&, const QSet<PrimitiveKind>&);
    void drawImpl(QPainter&, const BoardDocument&, const QSet<int>&, const QHash<int,QColor>& colors = {},
                  const QSet<PrimitiveKind>& draft = {}) const;
    struct Block { QRectF bounds; unsigned layers=0; };
    static constexpr qsizetype blockSize=64;
    std::shared_ptr<const BoardDocument> m_document;
    QList<Block> m_tracks, m_pads;
};

// 只负责绘图，不持有文件或编辑状态；外部设置 mil 到屏幕的变换。
void drawBoard(QPainter& painter, const BoardDocument& board, const QSet<int>& visibleLayers,
               const QHash<int,QColor>& colors = {}, const QSet<PrimitiveKind>& draft = {});

}

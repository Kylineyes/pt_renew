#pragma once
#include "application/StudioBoard.h"
#include "io/StudioOutput.h"

namespace pt {
struct CatalogItem {
    QString name;
    int count = 0;
    QByteArray body;
};
QString addCatalogFootprint(QList<CatalogItem>& items,const QString& name);
QString mergeCatalog(QList<CatalogItem>& items, const QByteArray& source);
QString mergeFootprint(QList<CatalogItem>& items, const FootprintLibrary& source, const QString& name);
StudioOutput encodeCatalog(const QList<CatalogItem>& items);
std::shared_ptr<const BoardDocument> catalogPreview(const CatalogItem& item);
QString changeCatalogPin(CatalogItem& item,qsizetype index,const std::optional<Pad>& replacement);
StudioOutput footprintFromBlock(const StudioDocument& board, QRectF area, const QString& name, bool autoNumber);
}

#pragma once
#include "application/StudioBoard.h"
#include "io/StudioOutput.h"

namespace pt {
struct CatalogItem {
    QString name;
    int count = 0;
    QByteArray body;
};
QString mergeCatalog(QList<CatalogItem>& items, const QByteArray& source);
QString mergeFootprint(QList<CatalogItem>& items, const FootprintLibrary& source, const QString& name);
StudioOutput encodeCatalog(const QList<CatalogItem>& items);
StudioOutput footprintFromBlock(const StudioDocument& board, QRectF area, const QString& name, bool autoNumber);
}

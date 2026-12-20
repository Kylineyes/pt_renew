#pragma once

#include "domain/BoardDocument.h"
#include "io/LegacyFreeTrackCodec.h"

namespace pt {

// 固定版本兼容对照支持的正式新增用途，不推断原软件的通用默认值。
namespace TrackCreationPolicy {
constexpr int widthMil = 12;
constexpr qsizetype maximumPolylineSegments = 256;
// 前缀须已逐点通过同一检查；仅核本折线的中心线，不检查板上其它图元。
QString polylinePointRejection(const QList<QPointF>& prefix, QPointF point);
bool acceptsLayer(int layer);

struct CheckedBoard {
    BoardReadResult read;
    QString rejection;
};

// 仅供载入时判断入口；另存仍须重新核验原件和编辑结果。
CheckedBoard readForEditing(const QString& path);
CheckedBoard newBoard();

// 仅用于已通过源策略的纯自由走线板，按当前工作副本计算余量。
QString capacityRejection(const BoardDocument& current, qsizetype additional = 1);

// 空字符串表示适用；检查冻结字节，不读取宿主路径或工作副本的派生内容。
QString sourceRejection(const BoardDocument& original);

// 仅用于普通另存含 Created 的工作副本；原件与身份校验仍由 writer 负责。
QString saveRejection(const BoardDocument& original, const BoardDocument& current);
LegacyFreeTrackCodec::Options encoding();
}

}

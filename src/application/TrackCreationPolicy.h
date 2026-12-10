#pragma once

#include "io/LegacyFreeTrackCodec.h"

namespace pt {

struct BoardDocument;

// 固定版本兼容对照支持的正式新增用途，不推断原软件的通用默认值。
namespace TrackCreationPolicy {
constexpr int widthMil = 12;
bool acceptsLayer(int layer);

// 空字符串表示适用；检查冻结字节，不读取宿主路径或工作副本的派生内容。
QString sourceRejection(const BoardDocument& original);

// 仅用于普通另存含 Created 的工作副本；原件与身份校验仍由 writer 负责。
QString saveRejection(const BoardDocument& original, const BoardDocument& current);
LegacyFreeTrackCodec::Options encoding();
}

}

#pragma once

#include "domain/BoardDocument.h"

namespace pt {
struct StudioOutput {
    QByteArray bytes;
    QString summary, error;
};
StudioOutput dxfOutput(const BoardDocument& board, bool metric);
StudioOutput gerberOutput(const BoardDocument& board, int layer, bool metric);
StudioOutput drillOutput(const BoardDocument& board, bool metric, bool table);
}

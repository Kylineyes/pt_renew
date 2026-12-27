#pragma once

#include "domain/BoardDocument.h"

namespace pt {
struct StudioOutput {
    QByteArray bytes;
    QString summary, error;
};
StudioOutput dxfOutput(const BoardDocument& board, bool metric);
class Apertures;
StudioOutput gerberOutput(const BoardDocument& board, int layer, bool metric, const Apertures* table = nullptr);
StudioOutput drillOutput(const BoardDocument& board, bool metric, bool table);
}

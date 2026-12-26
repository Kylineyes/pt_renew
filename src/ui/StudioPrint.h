#pragma once
#include "io/StudioOutput.h"
#include <QImage>
namespace pt {
struct StudioPrint {
    StudioOutput output;
    QImage page;
    double scale = 0;
};
StudioPrint printSheet(const BoardDocument& board, int layer, bool landscape, bool fit, bool mirror);
}

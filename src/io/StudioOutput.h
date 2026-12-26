#pragma once

#include "domain/BoardDocument.h"

namespace pt {
struct StudioOutput {
    QByteArray bytes;
    QString summary, error;
};
StudioOutput drillOutput(const BoardDocument& board, bool metric, bool table);
}

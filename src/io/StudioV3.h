#pragma once
#include "io/StudioOutput.h"

namespace pt {
struct V3Options {
    bool elongated = false;
    bool comments = true;
    bool designators = true;
};
StudioOutput convertPcb3(QByteArray input, const V3Options& options = {});
StudioOutput convertLib3(const QByteArray& input, bool elongated = false);
StudioOutput readV3(const QString& path, const V3Options& options = {}, bool library = false);
}

#pragma once
#include "io/StudioOutput.h"

namespace pt {
StudioOutput convertPadsBoard(const QByteArray& asc,const QByteArray& mapping);
StudioOutput readPadsBoard(const QString& asc,const QString& mapping);
}

#pragma once
#include "io/StudioOutput.h"

namespace pt {
StudioOutput convertPadsBoard(const QByteArray& asc,const QByteArray& mapping,bool originalStyle=false);
StudioOutput readPadsBoard(const QString& asc,const QString& mapping,bool originalStyle=false);
}

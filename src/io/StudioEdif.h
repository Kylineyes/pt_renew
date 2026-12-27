#pragma once
#include "domain/Netlist.h"
#include "io/StudioOutput.h"

namespace pt {
StudioOutput edifToNet(const QByteArray& bytes);
StudioOutput netToEdif(const Netlist& netlist);
QString convertNetworkFile(const QString& source, const QString& target);
}

#pragma once
#include "domain/Netlist.h"
#include "io/StudioOutput.h"

namespace pt {
StudioOutput edifToNet(const QByteArray& bytes, const QByteArray* translations=nullptr);
StudioOutput translateEdif(const QByteArray& bytes, const QString& translationPath);
StudioOutput netToEdif(const Netlist& netlist);
QString convertNetworkFile(const QString& source, const QString& target, const QString& translationPath={});
}

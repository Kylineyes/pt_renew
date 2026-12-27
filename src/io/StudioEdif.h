#pragma once
#include "domain/Netlist.h"
#include "io/StudioOutput.h"
#include <QHash>

namespace pt {
StudioOutput edifToNet(const QByteArray& bytes, const QByteArray* translations=nullptr);
enum class NetSource { Edif, Schema, Pads, Schema2Net, Pads2Net };
StudioOutput dialectToNet(const QByteArray& bytes, NetSource source, const QHash<QString,QString>& translations);
StudioOutput importNet(const QByteArray& bytes, const QString& translationPath, NetSource source);
StudioOutput netToEdif(const Netlist& netlist);
QString convertNetworkFile(const QString& source, const QString& target, const QString& translationPath={},
                           NetSource format=NetSource::Edif);
}

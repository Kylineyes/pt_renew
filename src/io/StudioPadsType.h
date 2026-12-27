#pragma once
#include "io/StudioPadsRoute.h"
#include <QSet>
#include <QString>
#include <functional>

namespace pt::pads {
struct PartType {
    QList<QByteArray> decals;
    QSet<int> gatePins,auxPins;
    int gates=0, power=0, extra=0;
};
QString readPartType(const QList<QByteArray>& fields,const std::function<QByteArray()>& next,PartType& type);
}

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
class DrillTools {
public:
    QString readMil(const QByteArray& bytes);
    int codeFor(int mil) const { return m_codes.value(mil); }
private:
    QMap<int,int> m_codes;
};
StudioOutput drillOutput(const BoardDocument& board, bool metric, bool table, const DrillTools* tools = nullptr, bool tol = false);
}

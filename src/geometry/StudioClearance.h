#pragma once

#include "domain/BoardDocument.h"
#include <QPolygonF>
#include <array>

namespace pt {

enum class CopperKind { Track, Via, Pad };
struct SpacingRules {
    std::array<int,6> gaps{10,10,10,10,10,10};
    int minimum(CopperKind a, CopperKind b) const;
    static QStringList labels();
};

struct CopperShape {
    CopperKind kind;
    PrimitiveId id;
    int layer;
    QPolygonF core;
    double radius;
    bool envelope;
    QRectF bounds() const;
};

struct SpacingReport {
    int violations = 0, contacts = 0, uncertain = 0, compared = 0;
    bool complete = true;
    QStringList warnings, touches, estimates;
    QString text() const;
};

struct StudioDocument;
QString designReportText(const StudioDocument& doc, const BoardDocument& board, const Netlist* net, const SpacingRules& rules);
QList<CopperShape> copperShapes(const BoardDocument& board);
double copperGap(const CopperShape& a, const CopperShape& b);
SpacingReport inspectSpacing(const BoardDocument& board, const SpacingRules& rules, int budget = 250000);

}

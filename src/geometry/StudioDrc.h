#pragma once
#include "geometry/StudioClearance.h"
#include "geometry/CopperConnectivity.h"

namespace pt {
struct DrcRules {
    int width = 8, drill = 12, annulus = 5, edge = 10, wall = 10;
    SpacingRules clearance;
    QByteArray planeProfile;
};
struct DrcFinding {
    bool unresolved;
    QString category, detail;
    PrimitiveId first, second;
};
struct DrcReport {
    int violations = 0, unresolved = 0, separatedNets = 0;
    qsizetype compared = 0;
    QList<DrcFinding> findings;
    QString scope;
    void add(bool unknown, const QString& category, const QString& detail, PrimitiveId first = {}, PrimitiveId second = {});
    QString status() const;
    QString text() const;
};
QString componentBorderRestriction(const BoardDocument& board);
DrcReport checkDesign(const BoardDocument& board, const Netlist* net, const DrcRules& rules = {}, const CopperAnalysisLimits& limits = {});
}

#pragma once
#include "application/StudioBoard.h"

namespace pt {

struct PlaneConfig {
    QString ground, power;
    int inset = 25, gap = 20;
    QByteArray encode(const BoardDocument& board, const Netlist& net) const;
    static std::optional<PlaneConfig> decode(const QByteArray& bytes, const BoardDocument& board, const Netlist& net);
};

struct PlaneHole {
    QPoint center;
    int diameter = 0, drill = 0;
    QString name;
    bool direct = false;
};
struct StackLayer {
    QString net;
    int number = 0;
    QRectF area;
    QList<PlaneHole> holes;
    int connections = 0;
};
struct PlaneStack {
    QString error;
    QList<StackLayer> layers;
};
PlaneStack buildPlaneStack(const StudioDocument& document, const BoardDocument& board, const Netlist& net, const PlaneConfig& config);

}

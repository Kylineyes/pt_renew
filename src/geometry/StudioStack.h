#pragma once
#include "application/StudioBoard.h"
#include "io/StudioOutput.h"

namespace pt {

struct PlaneConfig {
    QString ground, power;
    int inset = 25, gap = 20;
    int groundSpoke = 0, powerSpoke = 0;
    QByteArray encode(const BoardDocument& board, const Netlist& net) const;
    static std::optional<PlaneConfig> decode(const QByteArray& bytes, const BoardDocument& board, const Netlist& net);
};

struct SpacingRules;
struct StringerPlan {
    QList<StudioItem> tracks;
    QList<StudioHole> vias;
    QStringList details;
    QString error;
    QByteArray profile;
    std::shared_ptr<const BoardDocument> preview;
};
StringerPlan planStringers(StudioSession session,const Netlist& net,const PlaneConfig& config,
                           const SpacingRules& rules,int step,int width,int diameter,int drill);
struct PlaneHole {
    QPoint center;
    int diameter = 0, drill = 0;
    QString name;
    bool direct = false;
    int land = 0, spoke = 0;
    QRectF horizontalBridge() const {
        return {center.x()-diameter/2.0-1,center.y()-spoke/2.0,diameter+2.0,double(spoke)};
    }
    QRectF verticalBridge() const {
        return {center.x()-spoke/2.0,center.y()-diameter/2.0-1,double(spoke),diameter+2.0};
    }
    double reach() const;
};
struct StackLayer {
    QString net;
    int number = 0;
    QRectF area;
    QList<PlaneHole> holes;
    int connections = 0;
};
StudioOutput planeArtwork(const StackLayer& layer, bool metric);
struct PlaneStack {
    QString error;
    QList<StackLayer> layers;
};
PlaneStack buildPlaneStack(const StudioDocument& document, const BoardDocument& board, const Netlist& net, const PlaneConfig& config);

}

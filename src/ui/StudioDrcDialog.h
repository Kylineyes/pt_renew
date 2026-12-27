#pragma once
#include "geometry/StudioDrc.h"
#include <functional>
class QWidget;
namespace pt {
void showDesignCheck(QWidget* parent, std::shared_ptr<const BoardDocument> board,
                     std::shared_ptr<const Netlist> network, const DrcRules& initial,
                     const std::function<bool()>& current);
}

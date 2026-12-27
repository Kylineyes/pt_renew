#pragma once
#include "geometry/StudioGerberView.h"
#include <optional>

class QWidget;
namespace pt {
std::optional<QList<PlotOperation>> editPlotBlock(QWidget* parent, const GerberPlot& source, const GerberPlot& working);
}

#pragma once

#include <QByteArray>
#include <QMap>
#include <QPainterPath>
#include <QString>

namespace pt {
struct PlotTool {
    QChar shape;
    double width, height;
    int flashes = 0, lines = 0, arcs = 0;
};
struct PlotMark {
    int aperture;
    bool dark;
    QPainterPath area;
};
struct GerberPlot {
    static constexpr int maxBytes = 4*1024*1024;
    QMap<int,PlotTool> tools;
    QList<PlotMark> marks;
    QRectF bounds;
    bool metric = true;
    bool incremental = false, trailing = false;
    int integerDigits = 4, fractionalDigits = 6;
    double lightOn = 0, lightOff = 0;
    QString error;
    static GerberPlot parse(const QByteArray& bytes);
};
}

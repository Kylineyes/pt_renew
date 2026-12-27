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
enum class PlotKind { Flash, Line, Arc };
struct PlotOperation {
    int aperture;
    bool dark;
    PlotKind kind;
    // 坐标以源单位的百万分之一保存；闪光起终点重合，弧心偏移相对于起点。
    qint64 x, y, endX, endY, i=0, j=0;
    bool operator==(const PlotOperation& other) const;
};
enum class PlotZeros { Leading, Trailing, Fixed };
struct PlotFormat {
    int integers=4, decimals=6;
    PlotZeros zeros=PlotZeros::Leading;
    bool incremental=false, useG54=false, omitStationary=false, changeUnit=false, crlf=true;
};
struct GerberPlot {
    static constexpr int maxBytes = 4*1024*1024;
    QMap<int,PlotTool> tools;
    QList<PlotMark> marks;
    QList<PlotOperation> operations;
    QList<int> matchingOperations(int index) const;
    QList<PlotOperation> atOrigin() const;
    static qint64 snap(qint64 value, qint64 step);
    QByteArray definitions;
    GerberPlot rebuild(const QList<PlotOperation>& operations, QByteArray* output, PlotFormat format={}) const;
    QRectF bounds;
    bool metric = true;
    bool incremental = false, trailing = false;
    int integerDigits = 4, fractionalDigits = 6;
    double lightOn = 0, lightOff = 0;
    QString error;
    QByteArray postScript(bool encapsulated, double widthMm, double heightMm, QString* reason) const;
    static GerberPlot parse(const QByteArray& bytes);
};
enum class PlotBlockAction { Move, Copy, InsideDelete, OutsideDelete, Write, Read };
struct PlotBlock {
    QList<PlotOperation> operations;
    int affected=0, crossing=0, clears=0;
    QString error;
};
PlotBlock preparePlotBlock(const GerberPlot& source, const GerberPlot& working, PlotBlockAction action,
                           QRectF regionMm, qint64 dx, qint64 dy, const GerberPlot* imported=nullptr);
}

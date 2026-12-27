#include "geometry/StudioGerberView.h"
#include <cmath>

namespace pt {
QByteArray GerberPlot::postScript(bool encapsulated, double widthMm, double heightMm, QString* reason) const {
    reason->clear();
    if (!error.isEmpty() || marks.isEmpty() || !bounds.isValid() || !std::isfinite(widthMm) || !std::isfinite(heightMm)
        || widthMm<1 || heightMm<1 || widthMm>2000 || heightMm>2000) {
        *reason=QStringLiteral("需要有效光绘及 1–2000 mm 的图纸尺寸。");
        return {};
    }
    constexpr double points=72/25.4;
    const auto w=widthMm*points, h=heightMm*points;
    const auto scale=qMin(w/bounds.width(),h/bounds.height());
    const auto number=[](double v) { return QByteArray::number(v,'f',6); };
    const auto xy=[&](const QPainterPath::Element& e) {
        return number((e.x-bounds.center().x())*scale+w/2)+' '+number((e.y-bounds.center().y())*scale+h/2);
    };
    QByteArray result=encapsulated ? "%!PS-Adobe-3.0 EPSF-3.0\n" : "%!PS-Adobe-3.0\n";
    result+="%%Creator: PT Renew\n%%BoundingBox: 0 0 "+QByteArray::number(int(std::ceil(w)))+' '+QByteArray::number(int(std::ceil(h)))+'\n';
    result+="%%HiResBoundingBox: 0 0 "+number(w)+' '+number(h)+"\n%%LanguageLevel: 2\n%%Pages: 1\n%%EndComments\n";
    if (!encapsulated) result+="%%BeginSetup\n<< /PageSize ["+number(w)+' '+number(h)+"] >> setpagedevice\n%%EndSetup\n";
    result+="%%Page: 1 1\ngsave\n1 setgray\n0 0 "+number(w)+' '+number(h)+" rectfill\n";
    for (const auto& mark : marks) {
        result+=mark.dark ? "0 setgray\n" : "1 setgray\n";
        result+="newpath\n";
        const auto& path=mark.area;
        if (path.isEmpty() || path.elementCount()>1000 || !path.boundingRect().isValid()
            || qMin(path.boundingRect().width(),path.boundingRect().height())*scale<0.00001) {
            *reason=QStringLiteral("存在空轮廓、过多控制点或缩放后无法清晰表达的图元。");
            return {};
        }
        for (int i=0; i<path.elementCount(); ++i) {
            const auto e=path.elementAt(i);
            if (e.isMoveTo()) result+=xy(e)+" moveto\n";
            else if (e.isLineTo()) result+=xy(e)+" lineto\n";
            else if (e.isCurveTo() && i+2<path.elementCount()) {
                result+=xy(e)+' '+xy(path.elementAt(i+1))+' '+xy(path.elementAt(i+2))+" curveto\n";
                i+=2;
            } else {
                *reason=QStringLiteral("无法转换光绘曲线控制点。");
                return {};
            }
        }
        result+=path.fillRule()==Qt::OddEvenFill ? "eofill\n" : "fill\n";
        if (result.size()>16*1024*1024-64) {
            *reason=QStringLiteral("PostScript 输出超过 16 MiB。");
            return {};
        }
    }
    result+="grestore\n";
    if (!encapsulated) result+="showpage\n";
    result+="%%EOF\n";
    return result;
}
}

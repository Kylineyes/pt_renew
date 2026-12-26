#include "io/StudioOutput.h"
#include "geometry/PrimitiveHit.h"

namespace pt {
StudioOutput dxfOutput(const BoardDocument& board, bool metric) {
    const QByteArray layers("0T1234BOMGPDKU");
    QByteArray bytes;
    auto field = [&](int code, const QByteArray& value) { bytes += QByteArray::number(code)+"\r\n"+value+"\r\n"; };
    auto length = [metric](double mil) { return QByteArray::number(mil*(metric?0.0254:0.001),'f',7); };
    auto point = [&](int index, QPointF p) { field(10+index,length(p.x())); field(20+index,length(p.y())); field(30+index,"0"); };
    int handle = 256;
    const auto next = [&] { field(5,QByteArray::number(handle++,16).toUpper()); };
    field(0,"SECTION"); field(2,"HEADER"); field(9,"$ACADVER"); field(1,"AC1015");
    field(9,"$INSUNITS"); field(70,metric ? "4" : "1"); field(0,"ENDSEC");
    field(0,"SECTION"); field(2,"TABLES"); field(0,"TABLE"); field(2,"LAYER"); next();
    field(100,"AcDbSymbolTable"); field(70,QByteArray::number(layers.size()));
    for (char layer : layers) {
        field(0,"LAYER"); next(); field(100,"AcDbSymbolTableRecord"); field(100,"AcDbLayerTableRecord");
        field(2,QByteArray(1,layer)); field(70,"0"); field(62,"7"); field(6,"CONTINUOUS");
    }
    field(0,"ENDTAB");field(0,"ENDSEC");field(0,"SECTION");field(2,"ENTITIES");
    int entities=0;
    const auto begin = [&](const char* name,const char* type,int layer) {
        field(0,name);next();field(100,"AcDbEntity");field(8,QByteArray(1,layers.at(layer)));field(100,type);++entities;
    };
    const auto line = [&](int layer,QPointF a,QPointF b) {
        begin("LINE","AcDbLine",layer); point(0,a);point(1,b);
    };
    const auto solid = [&](int layer,QRectF r) {
        begin("SOLID","AcDbTrace",layer);point(0,r.topLeft());point(1,r.topRight());point(2,r.bottomLeft());point(3,r.bottomRight());
    };
    const auto curve = [&](int layer,QPointF p,double r,int start,int end) {
        const bool circle=start==0 && end==360;
        begin(circle?"CIRCLE":"ARC","AcDbCircle",layer);point(0,p);field(40,length(r));
        if (!circle) { field(100,"AcDbArc");field(50,QByteArray::number(start));field(51,QByteArray::number(end)); }
    };
    for (const auto& t : board.tracks) line(t.layer,t.start,t.end);
    for (const auto& a : board.arcs) {
        if (a.quadrants==15) curve(a.layer,a.center,a.radius,0,360);
        else for (int q=0;q<4;++q) if (a.quadrants & (1<<q)) curve(a.layer,a.center,a.radius,q*90,(q+1)*90);
    }
    for (const auto& v : board.vias) curve(13,v.center,v.diameter/2.0,0,360);
    for (const auto& f : board.fills) solid(f.layer,f.rectangle);
    for (const auto& p : board.pads) {
        const QPointF half(p.width/2.0,p.height/2.0);
        const QRectF b(p.center-half,p.center+half);
        if (p.shape==2) { solid(p.layer,b); continue; }
        if (p.shape==1 && p.width==p.height) { curve(p.layer,p.center,p.width/2.0,0,360); continue; }
        const auto r=padRadius(p);
        const auto x=p.shape==3 ? p.width*bevelFraction : r, y=p.shape==3 ? p.height*bevelFraction : r;
        const QPointF corners[] = {{b.left()+x,b.top()},{b.right()-x,b.top()},{b.right(),b.top()+y},{b.right(),b.bottom()-y},
                                    {b.right()-x,b.bottom()},{b.left()+x,b.bottom()},{b.left(),b.bottom()-y},{b.left(),b.top()+y}};
        for (int i=0;i<8;++i) {
            const auto a=corners[i], z=corners[(i+1)%8];
            if (!(i%2) || p.shape==3) { if (a!=z) line(p.layer,a,z); }
            else {
                const QPointF center = i==1 || i==5 ? QPointF(a.x(),z.y()) : QPointF(z.x(),a.y());
                const int angle=((i+5)%8)*45;
                curve(p.layer,center,r,angle,angle+90);
            }
        }
    }
    for (const auto& t : board.texts) {
        if (t.value.contains(QStringLiteral("%%"))) return {{},{},QStringLiteral("正文含 DXF 转义序列，已拒绝以防显示变化。")};
        begin("TEXT","AcDbText",t.layer);point(0,t.position);field(40,length(t.height));field(1,t.value.toLatin1());
        field(50,QByteArray::number((t.mirrored?(4-t.direction)%4:t.direction)*90));field(71,t.mirrored?"2":"0");field(100,"AcDbText");
    }
    field(0,"ENDSEC");field(0,"EOF");
    return {bytes,QStringLiteral("DXF 分层草图 · %1 个实体。走线按中心线，孔盘按外形，文字使用 CAD 字体，非生产图。").arg(entities),{}};
}
}

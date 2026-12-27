#pragma once
#include <QByteArray>
#include <QList>
#include <QPoint>

namespace pt {
struct PadsRoutePoint {
    QPoint position;
    int layer=-1, width=0;
    bool last=false;
};
inline bool padsInteger(const QByteArray& text,int minimum,int maximum,int& value) {
    bool ok=false;
    value=text.toInt(&ok);
    return ok && value>=minimum && value<=maximum;
}
// T31 终止本对端点的点列，不是可映射的 PADS 图层。
inline bool padsRoutePoint(const QList<QByteArray>& fields,bool first,bool extended,PadsRoutePoint& point) {
    point={};
    if (fields.size()<2 || !padsInteger(fields[0],-1000000,1000000,point.position.rx())
        || !padsInteger(fields[1],-1000000,1000000,point.position.ry())) return false;
    if (extended) {
        if ((fields.size()!=5 && fields.size()!=6) || fields[4]!="0"
            || !padsInteger(fields[2],1,30,point.layer) || !padsInteger(fields[3],1,10000,point.width)) return false;
        if (first) return fields.size()==6 && fields[5]=="T1";
        if (fields.size()==5) return true;
        point.last=fields[5]=="T31";
        return point.last;
    }
    if (fields.size()==2) return !first;
    if (fields.size()>4 || !fields[2].startsWith('T')) return false;
    if (fields[2]=="T31") {
        point.last=true;
        return !first && fields.size()==3;
    }
    if (!padsInteger(fields[2].mid(1),0,30,point.layer)) return false;
    return fields.size()==3 || padsInteger(fields[3],1,10000,point.width);
}
}

#include "io/StudioPadsBoard.h"
#include "io/StudioPadsRoute.h"
#include "application/StudioBoard.h"
#include "io/StudioPadsReader.h"
#include "io/LegacyPcbReader.h"
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>

namespace pt {
namespace {
constexpr int maxSource=4*1024*1024, maxTable=16*1024;
using pads::Lines;
QMap<int,int> layerTable(const QByteArray& bytes) {
    const QList<QByteArray> names={"TOPLAYER","MIDLAYER1","MIDLAYER2","MIDLAYER3","MIDLAYER4","BOTTOMLAYER",
        "TOPOVERLAY","BOTTOMOVERLAY","GROUNDLAYER","POWERLAYER","BOARDLAYER","KEEPOUTLAYER","MULTILAYER"};
    QMap<int,int> map;
    Lines table(bytes,QStringLiteral("DAT"),maxTable);
    for (;;) {
        const auto line=table.next();
        if (line.isEmpty()) break;
        const auto pair=line.split(' ');
        if (pair.size()!=2) table.fail(QStringLiteral("请输入源层号和目标层名。"));
        const int level=table.number(pair[0],0,30);
        const int target=int(names.indexOf(pair[1].toUpper()))+1;
        if (!target || map.contains(level)) table.fail(QStringLiteral("未知层名或重复的源层号。"));
        map.insert(level,target);
    }
    if (map.isEmpty()) table.fail(QStringLiteral("必须明确提供层对照表。"));
    return map;
}
QByteArray segment(QPoint a,QPoint b,int width,int layer) {
    return "FT\r\n"+QByteArray::number(a.x())+' '+QByteArray::number(a.y())+' '+QByteArray::number(b.x())+' '
        +QByteArray::number(b.y())+' '+QByteArray::number(width)+' '+QByteArray::number(layer);
}
QByteArray routes(Lines& source,const QMap<int,int>& map,QSet<int>& used,QPoint origin,int limit,int& count,
                  const pads::Instances& parts) {
    QByteArray body,signal;
    QHash<QByteArray,QByteArray> claims;
    QSet<QByteArray> networks;
    int defaultWidth=0;
    bool havePair=false;
    for (;;) {
        const auto line=source.next();
        if (line=="*END*") {
            if (!havePair) source.fail(QStringLiteral("路由段缺少完整信号。"));
            return body;
        }
        const auto words=line.split(' ');
        if (words.size()!=3) source.fail(QStringLiteral("需要信号名及线宽，或一组 R/P 端点。"));
        if (words[0]=="*SIGNAL*") {
            if ((!signal.isEmpty() && !havePair) || networks.contains(words[1]) || words[1].startsWith('*'))
                source.fail(QStringLiteral("信号重名、无效或没有端点。"));
            signal=words[1]; networks.insert(signal);
            defaultWidth=source.number(words[2],1,10000);
            havePair=false;
            continue;
        }
        if (signal.isEmpty() || (words[2]!="R" && words[2]!="P") || words[0]==words[1])
            source.fail(QStringLiteral("路由需要两个不同的端点和 R/P 标记。"));
        for (const auto& endpoint : {words[0],words[1]}) {
            if (endpoint.count('.')!=1 || endpoint.startsWith('.') || endpoint.endsWith('.') || endpoint.startsWith('*')
                || (claims.contains(endpoint) && claims.value(endpoint)!=signal)) source.fail(QStringLiteral("路由端点缺失或跨网冲突。"));
            claims.insert(endpoint,signal);
        }
        PadsRoutePoint start;
        if (!padsRoutePoint(source.next().split(' '),true,false,start)) source.fail(QStringLiteral("路由首点应为 X Y T层 [线宽]。"));
        const int layer=map.value(start.layer);
        if (!signalLayer(layer)) source.fail(QStringLiteral("路由层必须明确映射到信号层。"));
        used.insert(start.layer);
        const int width=start.width ? start.width : defaultWidth;
        const auto checkPin=[&](const QByteArray& pin,QPoint pos) {
            if (!parts.count) return;
            const auto it=parts.pins.constFind(pin);
            if (it==parts.pins.cend() || it->center!=pos || (it->layer!=13 && it->layer!=layer))
                source.fail(QStringLiteral("路由端点 %1 与元件脚号、层或中心坐标不一致。").arg(QString::fromLatin1(pin)));
        };
        auto from=origin+start.position;
        checkPin(words[0],from);
        for (;;) {
            PadsRoutePoint point;
            if (!padsRoutePoint(source.next().split(' '),false,false,point)) source.fail(QStringLiteral("路由点无效或缺少 T31 终点。"));
            if (point.layer>=0) source.fail(QStringLiteral("中间换层缺少确认的过孔尺寸，拒绝转换。"));
            const auto to=origin+point.position;
            if (to==from || ++count>limit) source.fail(QStringLiteral("路由出现零长线或总图元数超限。"));
            body+=segment(from,to,width,layer)+" 0\r\n";
            from=to;
            if (point.last) { checkPin(words[1],to); break; }
        }
        havePair=true;
    }
}
QString checkLoop(const QList<QPoint>& points) {
    StudioDocument draft;
    int x=points.first().x(), y=points.first().y();
    for (auto p : points) { x=qMin(x,p.x()); y=qMin(y,p.y()); }
    draft.width=draft.height=0;
    for (auto p : points) {
        p-=QPoint(x,y);
        draft.outline.append(p);
        draft.width=qMax(draft.width,p.x()); draft.height=qMax(draft.height,p.y());
    }
    return draft.validateOutline();
}
QByteArray boundedRead(const QString& path,int limit) {
    QFile file(path);
    if (!QFileInfo(path).isFile()) throw QStringLiteral("请选择已有的常规文件。");
    if (!file.open(QIODevice::ReadOnly)) throw file.errorString();
    auto data=file.read(limit+1);
    if (file.error()!=QFile::NoError) throw file.errorString();
    return data;
}
}
StudioOutput convertPadsBoard(const QByteArray& asc,const QByteArray& mapping,bool originalStyle) {
    try {
        const auto map=layerTable(mapping);
        Lines source(asc,QStringLiteral("ASC"),maxSource);
        static const QRegularExpression header(QStringLiteral(R"(^!PADS-(?:POWERPCB|PCB)-V[0-9]+(?:\.[0-9]+)*-MILS!(?: .*)?$)"));
        if (!header.match(QString::fromLatin1(source.next())).hasMatch()) source.fail(QStringLiteral("需要明确的 PADS MILS 文件头。"));
        const auto xy=[&](const QByteArray& x,const QByteArray& y) { return source.xy(x,y); };
        auto section=source.next();
        QPoint origin;
        int labelHeight=0,labelStroke=0;
        if (originalStyle && (section=="*PCB*" || section.startsWith("*PCB* "))) {
            bool hasOrigin=false;
            for (;;) {
                section=source.next();
                if (section.startsWith('*')) break;
                const auto fields=section.split(' ');
                if (fields.size()==3 && fields[0]=="ORIGIN" && !hasOrigin) {
                    origin=xy(fields[1],fields[2]);
                    hasOrigin=true;
                } else if (fields.size()==3 && fields[0]=="REFNAMESIZE" && !labelHeight) {
                    labelHeight=source.number(fields[1],4,1000)/4*3;
                    labelStroke=source.number(fields[2],1,labelHeight);
                } else source.fail(QStringLiteral("PCB 参数段仅支持不重复的 ORIGIN 和 REFNAMESIZE。"));
            }
            if (!hasOrigin && !labelHeight) source.fail(QStringLiteral("PCB 参数段为空。"));
        }
        pads::Instances parts;
        QByteArray bytes;
        QSet<int> used;
        int segments=0,loops=0,circles=0,routed=0,texts=0;
        if (originalStyle && (section=="*TEXT*" || section.startsWith("*TEXT* "))) {
            for (;;) {
                section=source.next();
                if (section.startsWith('*')) break;
                const auto fields=section.split(' ');
                if (fields.size()!=7) source.fail(QStringLiteral("丝印文字需要 X、Y、方向、层、字高、笔画和镜像方式。"));
                const auto pos=origin+xy(fields[0],fields[1]);
                const int angle=source.number(fields[2],0,270);
                const int level=source.number(fields[3],0,30), layer=map.value(level);
                const int height=source.number(fields[4],1,1000), stroke=source.number(fields[5],1,height);
                if (layer!=7 && layer!=8) source.fail(QStringLiteral("文字必须明确映射到顶层或底层丝印。"));
                if (angle%90 || (fields[6]!="M" && fields[6]!="N")) source.fail(QStringLiteral("方向须为 90° 整数倍，镜像仅接受 M 或 N。"));
                const auto text=source.next(true);
                if (text.trimmed().isEmpty() || text.size()>32 || text.contains('\t') || text.trimmed().startsWith('*'))
                    source.fail(QStringLiteral("丝印正文须为 1–32 个可打印 ASCII 字符且不能与段标记混淆。"));
                if (++texts>20000) source.fail(QStringLiteral("文字超过 20000 条。"));
                used.insert(level);
                const int direction=angle/90+(fields[6]=="M" ? 16 : 0);
                bytes+="FS\r\n"+QByteArray::number(pos.x())+' '+QByteArray::number(pos.y())+' '+QByteArray::number(height)+' '
                       +QByteArray::number(direction)+' '+QByteArray::number(stroke)+' '+QByteArray::number(layer)+"\r\n"+text+"\r\n";
            }
            if (!texts) source.fail(QStringLiteral("文字段没有有效文字。"));
        }
        const bool textOnly=texts && section=="*END*";
        if (!textOnly && section!="*LINES*" && !section.startsWith("*LINES* ")) source.fail(QStringLiteral("需要 *LINES* 几何段。"));
        const int limit=20000-texts;
        while (!textOnly) {
            auto line=source.next();
            if (originalStyle && line=="*PARTDECAL*") {
                if (!segments && !circles) source.fail(QStringLiteral("元件前需要有效线图。"));
                parts=pads::readParts(source,map,used,origin,labelHeight,labelStroke,limit-segments-circles,line);
                bytes.prepend(parts.records);
                if (line!="*END*" && line!="*ROUTE*" && !line.startsWith("*ROUTE* "))
                    source.fail(QStringLiteral("元件段后需要 *ROUTE* 或 *END*。"));
            }
            if (line=="*END*") break;
            if (originalStyle && (line=="*ROUTE*" || line.startsWith("*ROUTE* "))) {
                if (!segments && !circles) source.fail(QStringLiteral("路由前需要有效的线图对象。"));
                const int remaining=limit-segments-circles-int(parts.pins.size())-parts.tracks-2*parts.count;
                bytes.prepend(routes(source,map,used,origin,remaining,routed,parts));
                segments+=routed;
                break;
            }
            if (line.isEmpty()) source.fail(QStringLiteral("缺少 *END*。"));
            const auto object=line.split(' ');
            if (object.size()!=6 || object[0].startsWith('*') || (object[1]!="BOARD" && object[1]!="LINES")
                || (!originalStyle && (object[2]!="0" || object[3]!="0")) || object[5]!="0")
                source.fail(QStringLiteral("需要无附带文字的 BOARD 或 LINES 对象，非零偏移请选原式。"));
            const auto offset=origin+xy(object[2],object[3]);
            const bool board=object[1]=="BOARD";
            const int pieces=source.number(object[4],1,1024);
            for (int piece=0; piece<pieces; ++piece) {
                const auto row=source.next().split(' ');
                const bool circle=originalStyle && row.first()=="CIRCLE";
                if (row.size()!=4 || (row[0]!="OPEN" && row[0]!="CLOSED" && !circle)) source.fail(QStringLiteral("未知图形子段或参数不完整。"));
                const bool closed=row[0]=="CLOSED";
                const int count=source.number(row[1],closed ? 3 : 2,circle ? 2 : closed ? 129 : 20001);
                const int width=source.number(row[2],1,10000);
                const int level=source.number(row[3],0,30);
                const int layer=map.value(level);
                if (!layer) source.fail(QStringLiteral("源层 %1 没有映射。").arg(level));
                if (board ? (layer!=11 || !closed || ++loops>1) : (layer>8))
                    source.fail(QStringLiteral("只允许一个闭合板框映射到 BoardLayer，普通线限信号或丝印层。"));
                used.insert(level);
                QList<QPoint> points;
                for (int n=0; n<count; ++n) {
                    const auto point=source.next().split(' ');
                    if (point.size()!=2) source.fail(QStringLiteral("仅接受两坐标的直线顶点，拒绝圆弧和附加属性。"));
                    const auto p=xy(point[0],point[1])+offset;
                    if (qAbs(p.x())>1000000 || qAbs(p.y())>1000000) source.fail(QStringLiteral("应用偏移后顶点越界。"));
                    points.append(p);
                }
                if (circle) {
                    const auto a=points[0], b=points[1], delta=b-a;
                    const int dx=qAbs(delta.x()),dy=qAbs(delta.y());
                    const int diameter=qMax(dx,dy);
                    if (!diameter || (dx && dy && dx!=dy) || diameter<=width
                        || a.x()%2 || a.y()%2 || b.x()%2 || b.y()%2)
                        source.fail(QStringLiteral("整圆需要轴向直径或正方形对角点，偏移后坐标须为偶数，直径须大于线宽。"));
                    const auto center=(a+b)/2;
                    if (++circles+segments>limit) source.fail(QStringLiteral("图元数量超限。"));
                    bytes+="FA\r\n"+QByteArray::number(center.x())+' '+QByteArray::number(center.y())+' '
                        +QByteArray::number(diameter/2)+" 15 "+QByteArray::number(width)+' '+QByteArray::number(layer)+"\r\n";
                    continue;
                }
                if (closed) {
                    if (originalStyle && points.first()!=points.last()) source.fail(QStringLiteral("原式 CLOSED 必须显式重复首点。"));
                    if (points.first()==points.last()) points.removeLast();
                    const auto why=checkLoop(points);
                    if (!why.isEmpty()) source.fail(why);
                    points.append(points.first());
                }
                for (int i=1; i<points.size(); ++i) {
                    const auto a=points[i-1], b=points[i];
                    if (a==b || ++segments+circles>limit) source.fail(QStringLiteral("零长线或图元超过 20000 个。"));
                    bytes+=segment(a,b,width,layer)+(originalStyle ? " 1\r\n" : "\r\n");
                }
            }
        }
        if ((!textOnly && !segments && !circles) || !source.next().isEmpty()) source.fail(QStringLiteral("无几何图元或结束后仍有记录。"));
        bytes.prepend("PCB FILE 4\r\n");
        bytes+="ENDPCB\r\n";
        const auto check=LegacyPcbReader::parse(bytes);
        if (!check.succeeded()) source.fail(QStringLiteral("输出重读失败：%1").arg(check.error));
        const auto verifyCount=[&](const QString& kind,qsizetype actual,qsizetype expected) {
            if (actual!=expected) source.fail(QStringLiteral("重读%1数量不符：实际 %2，预期 %3。").arg(kind).arg(actual).arg(expected));
        };
        verifyCount(QStringLiteral("线段"),check.document->tracks.size(),segments+parts.tracks);
        verifyCount(QStringLiteral("圆弧"),check.document->arcs.size(),circles);
        verifyCount(QStringLiteral("文字"),check.document->texts.size(),texts+parts.count);
        verifyCount(QStringLiteral("元件"),check.document->components.size(),parts.count);
        verifyCount(QStringLiteral("焊盘"),check.document->pads.size(),parts.pins.size());
        QStringList layers;
        for (auto it=map.cbegin(); it!=map.cend(); ++it) if (used.contains(it.key())) layers.append(QStringLiteral("%1→%2").arg(it.key()).arg(it.value()));
        auto summary=QStringLiteral("PCB FILE 4：%1 条线段，板框 %2 个。源层→目标层：%3。仅几何，未导入网络。")
            .arg(segments).arg(loops).arg(layers.join(QStringLiteral("、")));
        if (originalStyle) summary+=QStringLiteral(" 原点 (%1,%2)，整圆 %3 个，保留 FT 附加词，补写 ENDPCB。")
            .arg(origin.x()).arg(origin.y()).arg(circles);
        if (texts) summary+=QStringLiteral(" 丝印文字 %1 条，已分隔数值并保留完整正文。").arg(texts);
        if (parts.count) summary+=QStringLiteral(" 元件 %1 个，焊盘 %2 个，封装轮廓 %3 段。")
            .arg(parts.count).arg(parts.pins.size()).arg(parts.tracks);
        if (parts.gates || parts.auxiliary) summary+=QStringLiteral(" 门组 %1，附加脚记录 %2，未执行门交换。").arg(parts.gates).arg(parts.auxiliary);
        if (parts.multiple) summary+=QStringLiteral(" 多候选 %1 件，非首选 %2 件。采用实例索引的实际尺寸，可能与旧程序不同，请复核。").arg(parts.multiple).arg(parts.alternatives);
        if (parts.unmirroredOutline) summary+=QStringLiteral(" 注意：按原式，零度 M 元件的焊盘镜像而丝印线不镜像，请复核。");
        if (routed) summary+=QStringLiteral(" 其中路由 %1 段，未生成 NETDEF。").arg(routed);
        return {bytes,summary,{}};
    } catch (const QString& reason) { return {{},{},reason}; }
}
StudioOutput readPadsBoard(const QString& asc,const QString& mapping,bool originalStyle) {
    try { return convertPadsBoard(boundedRead(asc,maxSource),boundedRead(mapping,maxTable),originalStyle); }
    catch (const QString& reason) { return {{},{},reason}; }
}
}

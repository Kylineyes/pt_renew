#include "io/StudioPadsReader.h"
#include "io/StudioPadsType.h"

namespace pt::pads {
namespace {
struct Style { int size,shape,drill,layer; };
struct Stroke { QPoint a,b; int width,layer; };
struct Decal {
    QList<Stroke> lines;
    QList<QPoint> pins;
    QMap<int,Style> styles;
    QPoint label;
    int turns=0;
};
QByteArray xy(QPoint p) { return QByteArray::number(p.x())+' '+QByteArray::number(p.y()); }
int turns(Lines& source,const QByteArray& word) {
    const auto degrees=source.number(word,0,270);
    if (degrees%90) source.fail(QStringLiteral("封装及标注只支持四分之一圈的整数倍。"));
    return degrees/90;
}
bool name(const QByteArray& text) {
    if (text.isEmpty() || text.size()>12) return false;
    for (char c : text) if (!(c>='0' && c<='9') && !(c>='A' && c<='Z') && !(c>='a' && c<='z') && c!='_') return false;
    return true;
}
Style readStack(Lines& source,int count) {
    if (count!=1 && count!=3) source.fail(QStringLiteral("只支持单层贴片或三层一致的通孔焊盘定义。"));
    Style result{};
    for (int i=0; i<count; ++i) {
        const auto layer=source.next().split(' ');
        if (layer.size()!=4 || (layer[2]!="R" && layer[2]!="S")) source.fail(QStringLiteral("焊盘只接受 R 圆形或 S 方形及明确孔径。"));
        const auto face=source.number(layer[0],-2,0);
        const auto size=source.number(layer[1],1,1000);
        const auto drill=source.number(layer[3],0,size-1);
        const int shape=layer[2]=="R" ? 1 : 2;
        if (count==1) {
            if (face==-1 || drill!=0) source.fail(QStringLiteral("贴片仅允许 −2 或 0 面且孔径为 0。"));
            return {size,shape,0,face==-2 ? 1 : 6};
        }
        if (face!=i-2 || !drill || (i && (size!=result.size || shape!=result.shape || drill!=result.drill)))
            source.fail(QStringLiteral("通孔定义需要 −2、−1、0 顺序且形状、外径、孔径均一致。"));
        result={size,shape,drill,13};
    }
    return result;
}
Decal readDecal(Lines& source,const QList<QByteArray>& row,const QMap<int,int>& map,QSet<int>& used) {
    if (row.size()!=10 || !name(row[0]) || row[1]!="0" || row[2]!="0" || row[9]!="0")
        source.fail(QStringLiteral("封装需要十字段头、零偏移且无附加文字。"));
    Decal decal;
    decal.label=source.xy(row[3],row[4]);
    decal.turns=turns(source,row[5]);
    const int pieces=source.number(row[6],0,128), pins=source.number(row[7],1,512), stacks=source.number(row[8],1,pins);
    if (stacks!=pins) source.fail(QStringLiteral("焊盘必须逐脚明确声明，不能猜测默认脚号。"));
    for (int i=0; i<pieces; ++i) {
        const auto header=source.next().split(' ');
        if (header.size()!=4 || header[0]!="OPEN") source.fail(QStringLiteral("封装轮廓仅支持 OPEN 折线。"));
        const int count=source.number(header[1],2,513), width=source.number(header[2],1,1000);
        const int level=source.number(header[3],0,30), layer=map.value(level);
        if ((layer!=7 && layer!=8) || decal.lines.size()+count-1>512) source.fail(QStringLiteral("轮廓限 512 段且须映射到丝印层。"));
        used.insert(level);
        QPoint prev;
        for (int k=0; k<count; ++k) {
            const auto pair=source.next().split(' ');
            if (pair.size()!=2) source.fail(QStringLiteral("封装轮廓顶点需要两坐标。"));
            const auto p=source.xy(pair[0],pair[1]);
            if (k && p==prev) source.fail(QStringLiteral("轮廓不能有零长段。"));
            if (k) decal.lines.append({prev,p,width,layer});
            prev=p;
        }
    }
    QSet<QPoint> points;
    for (int i=0; i<pins; ++i) {
        const auto t=source.next().split(' ');
        if (t.size()!=4 || !t[0].startsWith('T') || t[2]!="0" || t[3]!="0") source.fail(QStringLiteral("需要 T相对X 相对Y 0 0 格式的端子。"));
        const auto pos=source.xy(t[0].mid(1),t[1]);
        if (points.contains(pos)) source.fail(QStringLiteral("封装内多个端子重合。"));
        points.insert(pos); decal.pins.append(pos);
    }
    for (int i=0; i<stacks; ++i) {
        const auto def=source.next().split(' ');
        if (def.size()!=3 || def[0]!="PAD") source.fail(QStringLiteral("需要逐脚 PAD 定义。"));
        const int pin=source.number(def[1],1,pins);
        if (decal.styles.contains(pin)) source.fail(QStringLiteral("焊盘脚号重复。"));
        decal.styles.insert(pin,readStack(source,source.number(def[2],1,3)));
    }
    return decal;
}
}

Instances readParts(Lines& source,const QMap<int,int>& map,QSet<int>& used,QPoint origin,
                    int labelHeight,int stroke,int budget,QByteArray& nextSection) {
    if (!labelHeight || !stroke) source.fail(QStringLiteral("元件需要有效的 REFNAMESIZE 字高与笔画。"));
    QHash<QByteArray,Decal> decals;
    QHash<QByteArray,PartType> types;
    QSet<QByteArray> ids;
    Instances result;
    auto line=source.next();
    while (!line.isEmpty() && !line.startsWith('*')) {
        const auto row=line.split(' ');
        if (decals.size()>=1024 || decals.contains(row.first())) source.fail(QStringLiteral("封装重名或数量超限。"));
        decals.insert(row.first(),readDecal(source,row,map,used));
        line=source.next();
    }
    if (line!="*PARTTYPE*" || decals.isEmpty()) source.fail(QStringLiteral("缺少封装定义或 *PARTTYPE*。"));
    line=source.next();
    while (!line.isEmpty() && !line.startsWith('*')) {
        const auto row=line.split(' ');
        if (row.size()!=6 || !name(row[0]) || !name(row[2]) || types.contains(row[0]) || types.size()>=4096)
            source.fail(QStringLiteral("类型名重复、类型行错误或类型数量超限。"));
        PartType type;
        const auto error=readPartType(row,[&] { return source.next(); },type);
        if (!error.isEmpty()) source.fail(error);
        for (const auto& candidate : std::as_const(type.decals)) {
            const auto found=decals.constFind(candidate);
            if (found==decals.cend()) source.fail(QStringLiteral("候选封装未定义。"));
            for (int id : std::as_const(type.gatePins)) if (id>found->pins.size()) source.fail(QStringLiteral("门引脚越过候选封装末端。"));
            for (int id : std::as_const(type.auxPins)) if (id>found->pins.size()) source.fail(QStringLiteral("附加引脚越过候选封装末端。"));
        }
        result.gates+=type.gates;
        result.auxiliary+=type.extra+type.power;
        types.insert(row[0],type);
        line=source.next();
    }
    if (line!="*PART*" || types.isEmpty()) source.fail(QStringLiteral("缺少有效的类型表或 *PART*。"));
    line=source.next();
    auto& bytes=result.records;
    while (!line.isEmpty() && !line.startsWith('*')) {
        const auto row=line.split(' ');
        if (row.size()!=11 || !name(row[0]) || row[0].size()>8 || ids.contains(row[0].toUpper()) || !types.contains(row[1])
            || (row[5]!="G" && row[5]!="0") || (row[6]!="M" && row[6]!="N"))
            source.fail(QStringLiteral("元件位号、类型、放置或镜像字段未通过检查。"));
        ids.insert(row[0].toUpper());
        const auto& options=types.constFind(row[1])->decals;
        const int choice=source.number(row[10],0,int(options.size())-1);
        if (options.size()>1) ++result.multiple;
        if (choice) ++result.alternatives;
        const auto& decal=decals.constFind(options.at(choice)).value();
        budget-=int(decal.pins.size()+decal.lines.size()+2);
        if (++result.count>1024 || budget<0) source.fail(QStringLiteral("元件超过 1024 个或展开图元超限。"));
        const auto base=origin+source.xy(row[2],row[3]);
        const auto angle=turns(source,row[4]);
        const auto transform=[&](QPoint p) {
            for (int i=0; i<angle; ++i) p={-p.y(),p.x()};
            if (row[6]=="M") p.setX(-p.x());
            return base+p;
        };
        const auto local=source.xy(row[7],row[8]);
        const int labelTurns=turns(source,row[9]);
        if (local.isNull() && labelTurns) source.fail(QStringLiteral("未指定标签位置时不可覆盖角度。"));
        const QPoint label=local.isNull() ? decal.label : local;
        const int direction=(angle+(local.isNull() ? decal.turns : labelTurns))%4;
        const auto style=' '+QByteArray::number(labelHeight)+' '+QByteArray::number(direction)+' '+QByteArray::number(stroke)+" 7\r\n";
        bytes+="COMP\r\n"+row[0]+"\r\n"+row[1]+"\r\n\r\n"+xy(transform(label-QPoint(0,labelHeight)))+style+xy(transform(label))+style;
        bytes+=xy(base)+(row[5]=="G" ? " 1 1 2\r\n" : " 1 1 0\r\n");
        // PADS2PCB 对零度 M 的丝印线跳过镜像；焊盘仍然镜像。
        const auto outlinePoint=[&](QPoint p) {
            if (!angle && row[6]=="M") { result.unmirroredOutline=true; return base+p; }
            return transform(p);
        };
        for (const auto& item : decal.lines) {
            bytes+="CT\r\n"+xy(outlinePoint(item.a))+' '+xy(outlinePoint(item.b))+' '+QByteArray::number(item.width)+' '
                +QByteArray::number(item.layer)+" 1\r\n";
            ++result.tracks;
        }
        for (int i=0; i<decal.pins.size(); ++i) {
            const auto pin=QByteArray::number(i+1);
            const auto pad=decal.styles.value(i+1);
            const auto center=transform(decal.pins[i]);
            const auto size=QByteArray::number(pad.size);
            bytes+="CP\r\n"+xy(center)+' '+size+' '+size+' '+QByteArray::number(pad.shape)+' '+QByteArray::number(pad.drill)
                +" 1 "+QByteArray::number(pad.layer)+"\r\n"+pin+"\r\n";
            result.pins.insert(row[0]+'.'+pin,{center,pad.layer});
        }
        bytes+="ENDCOMP\r\n";
        line=source.next();
    }
    if (!result.count) source.fail(QStringLiteral("缺少元件实例。"));
    nextSection=line;
    return result;
}
}

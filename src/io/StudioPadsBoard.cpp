#include "io/StudioPadsBoard.h"
#include "application/StudioBoard.h"
#include "io/DosText.h"
#include "io/LegacyPcbReader.h"
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>

namespace pt {
namespace {
constexpr int maxSource=4*1024*1024, maxTable=16*1024;
struct Lines {
    QList<QByteArray> rows;
    QString kind;
    int index=0;
    [[noreturn]] void fail(const QString& cause) const {
        throw QStringLiteral("%1 第 %2 行：%3").arg(kind).arg(qMax(1,index)).arg(cause);
    }
    Lines(const QByteArray& data,const QString& name,int limit) : kind(name) {
        const auto end=dosTextEnd(data);
        if (data.size()>limit || data.count('\n')>100000 || end<0) fail(QStringLiteral("文件超限或 DOS EOF 无效。"));
        rows=data.left(end).split('\n');
    }
    QByteArray next() {
        while (index<rows.size()) {
            auto line=rows.at(index++);
            if (line.endsWith('\r')) line.chop(1);
            if (line.size()>512) fail(QStringLiteral("单行超过 512 字节。"));
            for (char c : std::as_const(line)) if ((c<32 && c!='\t') || c>126) fail(QStringLiteral("仅支持 ASCII。"));
            line=line.simplified();
            if (line.isEmpty() || line=="*REMARK*" || line.startsWith("*REMARK* ")) continue;
            return line;
        }
        return {};
    }
    int number(const QByteArray& value,int lo,int hi) const {
        bool ok=false;
        const int n=value.toInt(&ok);
        if (!ok || n<lo || n>hi) fail(QStringLiteral("整数 %1 不在 %2 至 %3 之间。").arg(QString::fromLatin1(value)).arg(lo).arg(hi));
        return n;
    }
};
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
StudioOutput convertPadsBoard(const QByteArray& asc,const QByteArray& mapping) {
    try {
        const auto map=layerTable(mapping);
        Lines source(asc,QStringLiteral("ASC"),maxSource);
        static const QRegularExpression header(QStringLiteral(R"(^!PADS-(?:POWERPCB|PCB)-V[0-9]+(?:\.[0-9]+)*-MILS!(?: .*)?$)"));
        if (!header.match(QString::fromLatin1(source.next())).hasMatch()) source.fail(QStringLiteral("需要明确的 PADS MILS 文件头。"));
        const auto section=source.next();
        if (section!="*LINES*" && !section.startsWith("*LINES* ")) source.fail(QStringLiteral("仅支持 *LINES* 几何段。"));
        QByteArray bytes="PCB FILE 4\r\n";
        QSet<int> used;
        int segments=0,loops=0;
        for (;;) {
            const auto line=source.next();
            if (line=="*END*") break;
            if (line.isEmpty()) source.fail(QStringLiteral("缺少 *END*。"));
            const auto object=line.split(' ');
            if (object.size()!=6 || object[0].startsWith('*') || (object[1]!="BOARD" && object[1]!="LINES")
                || object[2]!="0" || object[3]!="0" || object[5]!="0")
                source.fail(QStringLiteral("只接受零偏移、无附带文字的 BOARD 或 LINES 对象。"));
            const bool board=object[1]=="BOARD";
            const int pieces=source.number(object[4],1,1024);
            for (int piece=0; piece<pieces; ++piece) {
                const auto row=source.next().split(' ');
                if (row.size()!=4 || (row[0]!="OPEN" && row[0]!="CLOSED")) source.fail(QStringLiteral("只支持 OPEN 和 CLOSED 四字段子段。"));
                const bool closed=row[0]=="CLOSED";
                const int count=source.number(row[1],closed ? 3 : 2,closed ? 129 : 20001);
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
                    points.append(QPoint(source.number(point[0],-1000000,1000000),source.number(point[1],-1000000,1000000)));
                }
                if (closed) {
                    if (points.first()==points.last()) points.removeLast();
                    const auto why=checkLoop(points);
                    if (!why.isEmpty()) source.fail(why);
                    points.append(points.first());
                }
                for (int i=1; i<points.size(); ++i) {
                    const auto a=points[i-1], b=points[i];
                    if (a==b || ++segments>20000) source.fail(QStringLiteral("零长线或线段超过 20000 条。"));
                    bytes+="FT\r\n"+QByteArray::number(a.x())+' '+QByteArray::number(a.y())+' '+QByteArray::number(b.x())+' '
                        +QByteArray::number(b.y())+' '+QByteArray::number(width)+' '+QByteArray::number(layer)+"\r\n";
                }
            }
        }
        if (!segments || !source.next().isEmpty()) source.fail(QStringLiteral("无几何图元或结束后仍有记录。"));
        bytes+="ENDPCB\r\n";
        const auto check=LegacyPcbReader::parse(bytes);
        if (!check.succeeded() || check.document->tracks.size()!=segments) source.fail(QStringLiteral("输出重读失败。"));
        QStringList layers;
        for (auto it=map.cbegin(); it!=map.cend(); ++it) if (used.contains(it.key())) layers.append(QStringLiteral("%1→%2").arg(it.key()).arg(it.value()));
        return {bytes,QStringLiteral("PCB FILE 4：%1 条线段，板框 %2 个。源层→目标层：%3。仅几何，未导入网络。")
            .arg(segments).arg(loops).arg(layers.join(QStringLiteral("、"))),{}};
    } catch (const QString& reason) { return {{},{},reason}; }
}
StudioOutput readPadsBoard(const QString& asc,const QString& mapping) {
    try { return convertPadsBoard(boundedRead(asc,maxSource),boundedRead(mapping,maxTable)); }
    catch (const QString& reason) { return {{},{},reason}; }
}
}

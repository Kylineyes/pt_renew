#include "io/StudioV3.h"
#include "io/LegacyPcbReader.h"
#include <QFile>
#include <QFileInfo>
#include <QSet>

namespace pt {
namespace {
constexpr int maxBytes = 2*1024*1024;
struct Failure { QString message; };
QByteArray fields(std::initializer_list<int> values) {
    QByteArray row;
    for (int value : values) {
        if (!row.isEmpty()) row += ' ';
        row += QByteArray::number(value);
    }
    return row + "\r\n";
}
struct Primitive {
    QByteArray record;
    bool member;
    bool used = false;
};
class Pcb3Reader {
public:
    Pcb3Reader(QByteArray data, V3Options options) : bytes(std::move(data)), opt(options) {}
    StudioOutput convert() {
        if (bytes.isEmpty() || bytes.size()>maxBytes) fail(QStringLiteral("板图为空或超过 2 MiB。"));
        if (bytes.endsWith('\x1a')) bytes.chop(1);
        QList<Primitive> objects;
        const int count = quantity(27000);
        for (int i=0; i<count; ++i) objects.append(primitive());
        QByteArray labels;
        const int texts = quantity(1000);
        for (int i=0; i<texts; ++i) {
            const auto value = text(20);
            const auto pos = numbers(4);
            const auto style = numbers(5);
            if (pos[0]<1 || pos[0]>2730 || pos[3]<1 || pos[3]>13 || style[0]<0 || style[0]>3
                || style[1] || style[2] || style[3] || style[4]) fail(QStringLiteral("不支持的文字尺寸、图层或属性。"));
            labels += "FS\r\n" + fields({pos[1],pos[2],pos[0]*12,style[0],10,pos[3]}) + value + "\r\n";
        }
        QByteArray output("PCB FILE 4\r\n");
        QSet<QByteArray> names;
        const int parts = quantity(1000);
        for (int i=0; i<parts; ++i) {
            const auto id = text(8).trimmed();
            if (names.contains(id.toUpper())) fail(QStringLiteral("元件位号重复。"));
            names.insert(id.toUpper());
            const auto package = text(8).trimmed();
            const auto comment = text(16,true);
            const auto p = numbers(8);
            const int start = p[4]-1, end = start+p[5];
            if (p[0]>p[1] || p[2]>p[3] || p[3]>32667 || start<0 || p[5]<1 || end>count)
                fail(QStringLiteral("元件边界或成员范围无效。"));
            output += "COMP\r\n" + id + "\r\n" + package + "\r\n" + comment + "\r\n";
            output += ' ' + fields({p[0],p[3]+20,60,0,10,7});
            output += ' ' + fields({p[0],p[3]+(opt.comments ? 100 : 20),60,0,10,7});
            // PCB3CON 隐藏标记为 0，当前 PCB FILE 4 读取器的隐藏标记为 2。
            output += fields({p[6],p[7],opt.designators ? 1 : 2,opt.comments ? 1 : 2,2});
            for (int j=start; j<end; ++j) {
                auto& obj = objects[j];
                if (!obj.member || obj.used) fail(QStringLiteral("元件引用了自由或已分配的图元。"));
                obj.used = true;
                output += obj.record;
            }
            output += "ENDCOMP\r\n";
        }
        if (offset!=bytes.size()) fail(QStringLiteral("元件段后仍有数据。"));
        output += labels;
        for (const auto& obj : std::as_const(objects)) {
            if (!obj.member) output += obj.record;
            else if (!obj.used) fail(QStringLiteral("存在未分配的元件图元。"));
        }
        output += "ENDPCB\r\n";
        const auto checked = LegacyPcbReader::parse(output);
        if (!checked.succeeded()) fail(QStringLiteral("输出重读失败：%1").arg(checked.error));
        return {output,QStringLiteral("PCB FILE 4：%1 个图元、%2 条自由文字、%3 个元件。")
                .arg(count).arg(texts).arg(parts),{}};
    }
private:
    [[noreturn]] void fail(const QString& why) const {
        throw Failure{QStringLiteral("旧板第 %1 行：%2").arg(qMax(1,line)).arg(why)};
    }
    QByteArray next() {
        ++line;
        if (offset>=bytes.size()) fail(QStringLiteral("记录截断。"));
        auto end = bytes.indexOf('\n',offset);
        if (end<0) end=bytes.size();
        if (end-offset>256) fail(QStringLiteral("行过长。"));
        auto row = bytes.mid(offset,end-offset);
        offset = qMin(end+1,bytes.size());
        if (end<bytes.size() && row.endsWith('\r')) row.chop(1);
        for (char c : std::as_const(row)) if (c<32 || c>126) fail(QStringLiteral("仅支持可打印 ASCII。"));
        return row;
    }
    QByteArray text(int limit, bool empty=false) {
        const auto value=next();
        if (value.size()>limit || (!empty && value.trimmed().isEmpty())) fail(QStringLiteral("名称或正文为空或过长。"));
        return value;
    }
    QList<int> numbers(int n) {
        const auto tokens=next().simplified().split(' ');
        if (tokens.size()!=n) fail(QStringLiteral("需要 %1 个十进制整数。").arg(n));
        QList<int> result;
        for (const auto& token : tokens) {
            bool ok=false;
            const int value=token.toShort(&ok,10);
            if (!ok) fail(QStringLiteral("不是有符号 16 位整数。"));
            result.append(value);
        }
        return result;
    }
    int quantity(int maximum) {
        const int n=numbers(1).first();
        if (n<0 || n>maximum) fail(QStringLiteral("对象计数超限。"));
        return n;
    }
    Primitive primitive() {
        const auto p=numbers(7);
        const int type=p[0], x=p[1], a=p[2], y=p[3], b=p[4], layer=p[5]&15;
        const bool member=(p[5]&128)!=0;
        if ((p[5]&~143) || p[6] || layer<1 || layer>13) fail(QStringLiteral("未知属性、附加值或图层。"));
        QByteArray row(member ? "C" : "F");
        if (type>=30 && type<=33) {
            constexpr int widths[]={12,30,50,100};
            row += "T\r\n" + fields({x,y,a,b,widths[type-30],layer});
        } else if (type==11) {
            row += "A\r\n" + fields({x,y,a,b,10,layer});
        } else if (type==15) {
            row += "F\r\n" + fields({x,y,a,b,layer});
        } else if (type==20) {
            row += pad(x,y,a,b,layer,member);
        } else fail(QStringLiteral("不支持的图元类型 %1。").arg(type));
        return {row,member};
    }
    QByteArray pad(int x, int y, int code, int pin, int layer, bool member) {
        constexpr int sizes[]={50,70,100,150,200,250,40};
        const int kind=code&255;
        const bool dip=kind>=20 && kind<=23;
        const bool square=kind>=10 && kind<=15;
        if (pin<0 || pin>255 || code<1 || code>511 || (!dip && (code!=kind || (!square && (kind<1 || kind>7)))))
            fail(QStringLiteral("未知焊盘子型、方向或脚号。"));
        int w=sizes[dip ? kind%2 : square ? kind-10 : kind-1], h=w;
        if (!member && !pin && (kind<=3 || kind==7))
            return "V\r\n" + fields({x,y,w,kind==3 ? 35 : kind==7 ? 26 : 28});
        if (layer!=13) fail(QStringLiteral("只支持多层通孔焊盘。"));
        int shape=square || kind>=22 ? 2 : 1;
        if (dip && opt.elongated) {
            h=120;
            if (code>=256) std::swap(w,h);
            if (shape==1) shape=4;
        }
        return "P\r\n" + fields({x,y,w,h,shape,30,1,13}) + fields({pin});
    }
    QByteArray bytes;
    V3Options opt;
    qsizetype offset=0;
    int line=0;
};
}
StudioOutput convertPcb3(QByteArray input, const V3Options& options) {
    try { return Pcb3Reader(std::move(input),options).convert(); }
    catch (const Failure& error) { return {{},{},error.message}; }
}
StudioOutput readV3(const QString& path, const V3Options& options, bool library) {
    const QFileInfo info(path);
    const auto suffix=library ? QStringLiteral("lib") : QStringLiteral("pcb");
    if (!info.isFile() || info.suffix().compare(suffix,Qt::CaseInsensitive)!=0)
        return {{},{},QStringLiteral("请指定已有的 3.xx .%1 文件。").arg(suffix)};
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {{},{},file.errorString()};
    const auto bytes=file.read(maxBytes+1);
    if (file.error()!=QFile::NoError) return {{},{},file.errorString()};
    return library ? convertLib3(bytes,options.elongated) : convertPcb3(bytes,options);
}
}

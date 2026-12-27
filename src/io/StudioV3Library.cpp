#include "io/StudioV3.h"
#include "io/StudioCatalog.h"
#include <QBitArray>
#include <QtEndian>

namespace pt {
namespace {
constexpr int oldSize=12;
constexpr int directorySize=200;
int word(const char* p) { return qFromLittleEndian<qint16>(p); }
void put(QByteArray& record, int at, int value) {
    qToLittleEndian(quint16(value),record.data()+at);
}
QByteArray continuation(int type, const QByteArray& value) {
    QByteArray record(16,'\0');
    record[1]=char(type);
    record[2]=char(value.size());
    record.replace(3,value.size(),value);
    return record;
}
struct Entry {
    QString name;
    int first, end;
};
StudioOutput reject(const QString& reason) { return {{},{},reason}; }

bool setPad(QByteArray& record, int code, int layer, bool elongated) {
    if (code<1 || code>511) return false;
    const int kind=code&255;
    const bool dip=kind>=20 && kind<=23;
    const bool surface=(kind>=30 && kind<=33) || kind==40;
    const bool square=kind>=10 && kind<=15;
    if (!dip && !surface && (code!=kind || (!square && (kind<1 || kind>7)))) return false;
    int width, height, shape, drill;
    if (surface) {
        if (layer!=1 && layer!=6) return false;
        constexpr int sizes[][2]={{50,250},{50,500},{80,500},{120,1000},{40,40}};
        const auto& dimensions=sizes[kind==40 ? 4 : kind-30];
        width=dimensions[0]; height=dimensions[1]; shape=2; drill=0;
    } else {
        if (layer!=13) return false;
        // 库版的长形 DIP 窄边及钻孔与板图版不同。
        if (dip && elongated) {
            width=kind%2==0 ? 40 : 70;
            height=120; shape=kind>=22 ? 2 : 4; drill=27;
        } else {
            constexpr int sizes[]={50,70,100,150,200,250,40};
            width=height=sizes[dip ? kind%2 : square ? kind-10 : kind-1];
            shape=square || kind>=22 ? 2 : 1;
            drill=28;
        }
    }
    if (code>=256) std::swap(width,height);
    record[1]=3;
    put(record,6,width); put(record,8,height); put(record,10,drill);
    record[12]=char(shape); record[13]=1;
    return true;
}
QString appendMember(CatalogItem& item, const QByteArray& input, int& index, int end, bool elongated) {
    const char* p=input.constData()+index*oldSize;
    const int type=word(p), a=word(p+6), b=word(p+8), layer=word(p+10);
    if (layer<1 || layer>13) return QStringLiteral("未知图层或属性位。");
    QByteArray record(16,'\0');
    record[0]=char(layer);
    put(record,2,word(p+2)); put(record,4,word(p+4));
    if (type>=30 && type<=33) {
        constexpr int widths[]={12,30,50,100};
        record[1]=5;
        put(record,6,a); put(record,8,b); put(record,10,widths[type-30]);
    } else if (type==15) {
        record[1]=2;
        put(record,6,a); put(record,8,b);
    } else if (type==11) {
        if (a<=0 || b<1 || b>15) return QStringLiteral("弧半径或象限无效。");
        record[1]=1;
        put(record,6,a); record[8]=char(b); record[9]=10;
    } else if (type==20) {
        if (b<0 || b>255 || !setPad(record,a,layer,elongated)) return QStringLiteral("不支持的焊盘尺寸、脚号或层。");
        record+=continuation(4,QByteArray::number(b));
    } else if (type==50) {
        if (a<1 || a>2730 || b<0 || b>3 || index+1>=end) return QStringLiteral("文字属性无效或缺少续记录。");
        const char* next=p+oldSize;
        const int length=word(next+10);
        if (word(next)!=0 || length<1 || length>8) return QStringLiteral("不支持的文字续记录。");
        for (int i=0; i<8; ++i) {
            const char c=next[i+2];
            if (i<length ? (c<32 || c>126) : (c!=' ' && c!='\0')) return QStringLiteral("文字不是 ASCII 或尾部存在未知内容。");
        }
        record[1]=6;
        put(record,6,a*12); record[8]=10; record[9]=char(b);
        record+=continuation(7,QByteArray(next+2,length));
        ++index;
    } else return QStringLiteral("不支持的库图元类型 %1。").arg(type);
    item.body+=record;
    ++item.count;
    return {};
}
}
StudioOutput convertLib3(const QByteArray& input, bool elongated) {
    if (input.size()%oldSize || input.size()<=directorySize*oldSize || input.size()>32768*oldSize)
        return reject(QStringLiteral("旧库必须有 200 个目录槽及完整的 12 字节成员记录，最多 32768 条记录。"));
    const int records=int(input.size()/oldSize);
    QBitArray used(records);
    QList<Entry> entries;
    for (int slot=0; slot<directorySize; ++slot) {
        const char* p=input.constData()+slot*oldSize;
        const int first=word(p+8), count=word(p+10);
        auto name=QByteArray(p,8);
        if ((name==QByteArray(8,' ') || name==QByteArray(8,'\0')) && ((first==0 && count==0) || (first==-1 && count==-1))) continue;
        while (name.endsWith(' ')) name.chop(1);
        if (name.isEmpty() || first<directorySize || count<=0 || first+count>records)
            return reject(QStringLiteral("旧库目录槽 %1 的名称或成员范围无效。").arg(slot+1));
        for (char c : std::as_const(name)) if (c<33 || c>126)
            return reject(QStringLiteral("旧库目录槽 %1 需要无空格 ASCII 名称。").arg(slot+1));
        for (int i=first; i<first+count; ++i) {
            if (used.testBit(i)) return reject(QStringLiteral("旧库目录槽 %1 与其他封装成员重叠。").arg(slot+1));
            used.setBit(i);
        }
        entries.append({QString::fromLatin1(name),first,first+count});
    }
    if (used.count(true)!=records-directorySize) return reject(QStringLiteral("成员区含未引用记录，拒绝丢弃数据。"));
    QList<CatalogItem> items;
    int total=0;
    for (const auto& entry : std::as_const(entries)) {
        CatalogItem item{entry.name,0,{}};
        for (int i=entry.first; i<entry.end; ++i) {
            const auto error=appendMember(item,input,i,entry.end,elongated);
            if (!error.isEmpty()) return reject(QStringLiteral("封装 %1，记录 %2：%3").arg(entry.name).arg(i).arg(error));
        }
        total+=item.count;
        items.append(std::move(item));
    }
    auto result=encodeCatalog(items);
    if (result.error.isEmpty()) result.summary=QStringLiteral("PCB 4 LIBRARY：%1 个封装、%2 个图元，已逐项重读。")
        .arg(items.size()).arg(total);
    return result;
}
}

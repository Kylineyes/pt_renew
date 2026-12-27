#include "io/StudioCatalog.h"
#include "io/LegacyLibraryReader.h"
#include <QSet>
#include <QtEndian>

namespace pt {
namespace {
void word(QByteArray& bytes, int index, int value) {
    qToLittleEndian(quint16(value),bytes.data()+index);
}
bool printable(const QString& name, int max) {
    if (name.isEmpty() || name.size()>max) return false;
    for (auto c : name) if (c.unicode()<33 || c.unicode()>126) return false;
    return true;
}
StudioOutput reject(const QString& error) { return {{},{},error}; }
QString appendEntry(QList<CatalogItem>& items,const FootprintLibrary& source,const LibraryEntry& entry) {
    if (!entry.preview || !entry.error.isEmpty() || entry.firstRecord<LegacyLibraryReader::firstDataRecord
        || entry.firstRecord>=entry.endRecord || entry.endRecord>entry.limitRecord
        || entry.limitRecord>source.sourceBytes.size()/LegacyLibraryReader::recordSize || entry.name.toLatin1()!=entry.nameBytes)
        return QStringLiteral("封装 %1 不能完整解码，未导入。").arg(entry.name);
    const auto start=qsizetype(entry.firstRecord)*LegacyLibraryReader::recordSize;
    const auto size=qsizetype(entry.endRecord-entry.firstRecord)*LegacyLibraryReader::recordSize;
    items.append({entry.name,entry.primitiveCount,source.sourceBytes.mid(start,size)});
    return {};
}
}

QString mergeFootprint(QList<CatalogItem>& items,const FootprintLibrary& source,const QString& name) {
    const LibraryEntry* match=nullptr;
    for (const auto& entry : source.entries) if (entry.name.compare(name,Qt::CaseInsensitive)==0) {
        if (match) return QStringLiteral("源库存在多个同名封装，不能按名称选取。");
        match=&entry;
    }
    if (!match) return QStringLiteral("源库没有完整匹配的封装名。");
    for (const auto& item : std::as_const(items)) if (item.name.compare(name,Qt::CaseInsensitive)==0)
        return QStringLiteral("当前库已有同名封装：")+item.name;
    auto next=items;
    if (const auto error=appendEntry(next,source,*match); !error.isEmpty()) return error;
    const auto check=encodeCatalog(next);
    if (!check.error.isEmpty()) return check.error;
    items=std::move(next);
    return {};
}
QString mergeCatalog(QList<CatalogItem>& items, const QByteArray& source) {
    const auto parsed=LegacyLibraryReader::parse(source);
    if (!parsed.succeeded()) return parsed.error;
    if (parsed.library->entries.isEmpty()) return QStringLiteral("库中没有可合并条目。");
    auto combined = items;
    for (const auto& entry : parsed.library->entries) {
        if (const auto error=appendEntry(combined,*parsed.library,entry); !error.isEmpty()) return error;
    }
    const auto check = encodeCatalog(combined);
    if (!check.error.isEmpty()) return check.error;
    items=std::move(combined);
    return {};
}

StudioOutput encodeCatalog(const QList<CatalogItem>& items) {
    if (items.isEmpty() || items.size()>LegacyLibraryReader::directorySlots) return reject(QStringLiteral("库须包含 1–200 个封装。"));
    QByteArray data(6416,'\0');
    data.replace(0,16,QByteArray("\0\0\x0d" "PCB 4 LIBRARY",16));
    for (int i=0; i<200; ++i) {
        word(data,34+32*i,65535);
        word(data,36+32*i,65535);
    }
    QSet<QString> known;
    for (int i=0; i<items.size(); ++i) {
        const auto& e=items.at(i);
        if (!printable(e.name,15) || known.contains(e.name.toUpper()) || e.name.toUpper()==QStringLiteral("AXIAL300"))
            return reject(QStringLiteral("库名须唯一、1–15 个非空格 ASCII 字符，不可使用保留名 AXIAL300。"));
        known.insert(e.name.toUpper());
        if (e.count<1 || e.count>512 || e.body.isEmpty() || e.body.size()%16 || data.size()+e.body.size()>65535*16)
            return reject(QStringLiteral("库记录尺寸或图元数量超出上限。"));
        const int offset=16+i*32;
        data[offset+2]=char(e.name.size());
        data.replace(offset+3,e.name.size(),e.name.toLatin1());
        word(data,offset+18,e.count);
        word(data,offset+20,int(data.size()/16));
        data+=e.body;
    }
    const auto parsed=LegacyLibraryReader::parse(data);
    if (!parsed.succeeded() || parsed.library->entries.size()!=items.size()) return reject(QStringLiteral("库目录重读失败。"));
    for (const auto& e : parsed.library->entries) {
        if (!e.preview || !e.error.isEmpty() || e.endRecord!=e.limitRecord || e.name!=items.at(e.slot).name)
            return reject(QStringLiteral("封装成员重读不完整。"));
    }
    return {data,QStringLiteral("封装库共 %1 项。").arg(items.size()),{}};
}

StudioOutput footprintFromBlock(const StudioDocument& board, QRectF area, const QString& name, bool autoNumber) {
    if (!board.validate().isEmpty()) return reject(QStringLiteral("板图无效。"));
    const auto rows=board.blockRows(area,0);
    if (rows.isEmpty() || rows.size()>512) return reject(QStringLiteral("选区需包含 1–512 个完整图元。"));
    const auto anchor=area.normalized().topLeft().toPoint();
    const auto coordinate = [&](QByteArray& record,int at,QPoint p) {
        p-=anchor;
        if (p.x() < -32768 || p.x()>32767 || p.y() < -32768 || p.y()>32767) return false;
        word(record,at,p.x()); word(record,at+2,p.y()); return true;
    };
    QSet<QString> names;
    CatalogItem entry{name,int(rows.size()),{}};
    for (auto row : rows) {
        const auto obj=board.item(row);
        QByteArray record(16,'\0');
        bool valid=false;
        if (const auto* p=std::get_if<StudioHole>(&*obj); p && !p->via) {
            const auto pin=autoNumber ? QString::number(names.size()+1) : p->name;
            if (!printable(pin,13) || pin.contains('-') || names.contains(pin.toUpper()))
                return reject(QStringLiteral("引脚名须唯一、无连字符且不超过 13 字节，或选自动编号。"));
            names.insert(pin.toUpper());
            record[0]=char(p->layer); record[1]=3;
            valid=coordinate(record,2,p->center);
            word(record,6,p->diameter); word(record,8,p->sizeY()); word(record,10,p->drill);
            record[12]=char(p->shape);
            QByteArray label(16,'\0'); label[1]=4; label[2]=char(pin.size()); label.replace(3,pin.size(),pin.toLatin1());
            record+=label;
        } else if (const auto* t=std::get_if<StudioItem>(&*obj)) {
            record[0]=7; record[1]=5;
            valid=coordinate(record,2,t->start) && coordinate(record,6,t->end);
            word(record,10,t->width);
        } else if (const auto* a=std::get_if<StudioArc>(&*obj)) {
            record[0]=7; record[1]=1;
            valid=coordinate(record,2,a->center);
            word(record,6,a->radius); record[8]=char(a->quadrants); record[9]=char(a->width);
        } else if (const auto* z=std::get_if<StudioZone>(&*obj); z && z->layer!=12) {
            record[0]=7; record[1]=2;
            valid=coordinate(record,2,z->low) && coordinate(record,6,z->high);
        } else return reject(QStringLiteral("选区含过孔、禁布区、文字或整件，只接收自由焊盘、线、弧和填充。"));
        if (!valid) return reject(QStringLiteral("成员相对选区左下角超出库坐标范围。"));
        entry.body+=record;
    }
    if (names.isEmpty()) return reject(QStringLiteral("请至少选择一个焊盘。"));
    return encodeCatalog({entry});
}
}

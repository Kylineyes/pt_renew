#include "io/StudioCatalog.h"
#include "io/LegacyLibraryReader.h"
#include <QSet>
#include <QtEndian>
#include <algorithm>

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

QString addCatalogFootprint(QList<CatalogItem>& items,const QString& name) {
    QByteArray body(32,'\0');
    body[0]=13; body[1]=3;
    word(body,6,80); word(body,8,80); word(body,10,30);
    body[12]=1;
    body[17]=4; body[18]=1; body[19]='1';
    auto candidate=items;
    candidate.append({name,1,body});
    const auto check=encodeCatalog(candidate);
    if (!check.error.isEmpty()) return check.error;
    items=std::move(candidate);
    return {};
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

std::shared_ptr<const BoardDocument> catalogPreview(const CatalogItem& item) {
    const auto encoded=encodeCatalog({item});
    if (!encoded.error.isEmpty()) return {};
    const auto parsed=LegacyLibraryReader::parse(encoded.bytes);
    if (!parsed.succeeded() || parsed.library->entries.size()!=1) return {};
    return parsed.library->entries.first().preview;
}

namespace {
QList<int> artworkOffsets(const BoardDocument& board) {
    QList<int> offsets;
    const auto collect=[&](const auto& list) {
        for (const auto& member : list) if (member.layer==7 || member.layer==8)
            offsets.append(int(member.source.byteOffset-LegacyLibraryReader::firstDataRecord*LegacyLibraryReader::recordSize));
    };
    collect(board.tracks); collect(board.arcs); collect(board.fills);
    std::sort(offsets.begin(),offsets.end());
    return offsets;
}
}

QList<CatalogArtwork> catalogArtwork(const CatalogItem& item) {
    const auto board=catalogPreview(item);
    if (!board) return {};
    QList<CatalogArtwork> entries;
    for (const int at : artworkOffsets(*board)) {
        const auto* data=item.body.constData()+at;
        const auto point=[&](int i) { return QPoint(qFromLittleEndian<qint16>(data+i),qFromLittleEndian<qint16>(data+i+2)); };
        CatalogArtwork art;
        art.layer=data[0];
        art.start=point(2);
        if (data[1]==1) {
            art.kind=PrimitiveKind::Arc;
            art.radius=qFromLittleEndian<quint16>(data+6);
            art.quadrants=quint8(data[8]); art.width=quint8(data[9]);
        } else {
            art.end=point(6);
            if (data[1]==2) art.kind=PrimitiveKind::Fill;
            else art.width=qFromLittleEndian<quint16>(data+10);
        }
        entries.append(art);
    }
    return entries;
}

QString changeCatalogArtwork(CatalogItem& item,qsizetype index,const std::optional<CatalogArtwork>& replacement) {
    const auto board=catalogPreview(item);
    if (!board) return QStringLiteral("无法完整解码封装。");
    const auto offsets=artworkOffsets(*board);
    if (index< -1 || index>=offsets.size() || (index<0 && !replacement)) return QStringLiteral("丝印序号无效。");
    const int offset=index<0 ? int(item.body.size()) : offsets.at(index);
    auto next=item;
    if (!replacement) {
        if (item.count<=1) return QStringLiteral("不能移除封装最后一个图元。");
        next.body.remove(offset,16);
        --next.count;
    } else {
        const auto& art=*replacement;
        const auto valid=[](QPoint p) { return p.x()>=-32768 && p.x()<=32767 && p.y()>=-32768 && p.y()<=32767; };
        if ((art.layer!=7 && art.layer!=8) || !valid(art.start) || (art.kind!=PrimitiveKind::Arc && !valid(art.end)))
            return QStringLiteral("仅支持顶底丝印，局部坐标限 −32768 至 32767 mil。");
        QByteArray data(16,'\0');
        data[0]=char(art.layer);
        word(data,2,art.start.x()); word(data,4,art.start.y());
        if (art.kind==PrimitiveKind::Arc) {
            if (art.radius<1 || art.radius>65535 || art.quadrants<1 || art.quadrants>15 || art.width<1 || art.width>255 || art.width>=2*art.radius)
                return QStringLiteral("圆弧半径、象限或线宽无效，线宽须小于直径。");
            data[1]=1; word(data,6,art.radius); data[8]=char(art.quadrants); data[9]=char(art.width);
        } else {
            word(data,6,art.end.x()); word(data,8,art.end.y());
            if (art.kind==PrimitiveKind::Track) {
                if (art.start==art.end || art.width<1 || art.width>65535) return QStringLiteral("丝印线须有长度和有效宽度。");
                data[1]=5; word(data,10,art.width);
            } else if (art.kind==PrimitiveKind::Fill) {
                if (art.start.x()==art.end.x() || art.start.y()==art.end.y()) return QStringLiteral("矩形宽高不能为零。");
                data[1]=2;
            } else return QStringLiteral("不支持该丝印类型。");
        }
        if (index<0) { next.body+=data; ++next.count; }
        else next.body.replace(offset,16,data);
    }
    if (next.body==item.body) return QStringLiteral("丝印没有变化。");
    if (!catalogPreview(next)) return QStringLiteral("候选超限或无法重读。");
    item=std::move(next);
    return {};
}

QString changeCatalogPin(CatalogItem& item,qsizetype index,const std::optional<Pad>& replacement) {
    const auto board=catalogPreview(item);
    if (!board || index< -1 || index>=board->pads.size() || (index<0 && !replacement))
        return QStringLiteral("封装或引脚序号无效。");
    if (!replacement && board->pads.size()<=1) return QStringLiteral("至少保留一个引脚。");
    if (!board->vias.isEmpty()) return QStringLiteral("含过孔的封装暂不编辑引脚。");
    for (const auto& line : board->tracks) if (line.layer!=7 && line.layer!=8) return QStringLiteral("封装含非丝印走线。");
    for (const auto& arc : board->arcs) if (arc.layer!=7 && arc.layer!=8) return QStringLiteral("封装含非丝印圆弧。");
    for (const auto& fill : board->fills) if (fill.layer!=7 && fill.layer!=8) return QStringLiteral("封装含非丝印填充。");
    for (const auto& text : board->texts) if (text.layer!=7 && text.layer!=8) return QStringLiteral("封装含非丝印文字。");
    const auto valid=[](const Pad& p) {
        return printable(p.name,13) && !p.name.contains('-') && p.planeFlags==0 && p.shape>=1 && p.shape<=4
            && p.width>=2 && p.height>=2 && p.width<=400 && p.height<=400
            && (p.layer==13 ? p.drill>=1 && p.drill<=qMin(p.width,p.height)-10 : (p.layer==1 || p.layer==6) && p.drill==0);
    };
    const auto coordinate=[](qreal v) { return v>=-32768 && v<=32767 && v==int(v); };
    if (replacement && (!valid(*replacement) || !coordinate(replacement->center.x()) || !coordinate(replacement->center.y())))
        return QStringLiteral("请输入合法引脚名、整数坐标和尺寸，通孔单侧孔环至少 5 mil，贴片无孔。");
    QSet<QString> names;
    if (replacement) names.insert(replacement->name.toUpper());
    for (qsizetype i=0;i<board->pads.size();++i) {
        const auto& p=board->pads.at(i);
        if (!valid(p)) return QStringLiteral("原封装含不支持的引脚或平面标志。");
        if (i==index) continue;
        if (names.contains(p.name.toUpper())) return QStringLiteral("引脚名称重复：")+p.name;
        names.insert(p.name.toUpper());
        if (replacement && (p.layer==13 || replacement->layer==13 || p.layer==replacement->layer)
            && qAbs(p.center.x()-replacement->center.x())*2<=p.width+replacement->width
            && qAbs(p.center.y()-replacement->center.y())*2<=p.height+replacement->height)
            return QStringLiteral("引脚外框触及其它引脚：")+p.name;
    }
    CatalogItem next=item;
    int offset=int(item.body.size());
    if (index>=0) {
        // 预览只编码这一项，成员偏移以单项库数据区为基准，不能按引脚序号乘记录长。
        offset=int(board->pads.at(index).source.byteOffset-LegacyLibraryReader::firstDataRecord*LegacyLibraryReader::recordSize);
        if (offset<0 || offset+32>item.body.size() || item.body.at(offset+1)!=3 || item.body.at(offset+17)!=4)
            return QStringLiteral("未找到引脚及名称续记录。");
    }
    if (!replacement) {
        next.body.remove(offset,32);
        --next.count;
    } else {
        const auto& p=*replacement;
        if (index<0) { next.body.append(QByteArray(32,'\0')); ++next.count; }
        auto& data=next.body;
        data[offset]=char(p.layer); data[offset+1]=3;
        word(data,offset+2,int(p.center.x())); word(data,offset+4,int(p.center.y()));
        word(data,offset+6,p.width); word(data,offset+8,p.height); word(data,offset+10,p.drill);
        data[offset+12]=char(p.shape);
        if (index<0 || board->pads.at(index).name!=p.name) {
            QByteArray label(16,'\0'); label[1]=4; label[2]=char(p.name.size());
            label.replace(3,p.name.size(),p.name.toLatin1());
            data.replace(offset+16,16,label);
        }
    }
    if (next.body==item.body) return QStringLiteral("引脚没有变化。");
    const auto check=catalogPreview(next);
    if (!check || check->pads.size()!=board->pads.size()+next.count-item.count)
        return QStringLiteral("修改后封装无法完整重读，或图元数量超限。");
    if (replacement) {
        const auto& pin=check->pads.at(index<0 ? check->pads.size()-1 : index);
        if (pin.name!=replacement->name || pin.center!=replacement->center || pin.width!=replacement->width
            || pin.height!=replacement->height || pin.drill!=replacement->drill || pin.shape!=replacement->shape
            || pin.layer!=replacement->layer || pin.planeFlags!=0) return QStringLiteral("引脚参数与重读结果不一致。");
    }
    item=std::move(next);
    return {};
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

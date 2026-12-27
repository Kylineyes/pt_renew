#include "application/BoardEditSession.h"
#include "io/LegacyPcbReader.h"
#include "io/LegacyPcbWriter.h"
#include <QCryptographicHash>
#include <cmath>

namespace pt {
namespace {
constexpr qsizetype recordLimit=2*1024*1024;
bool validPoint(QPointF p) {
    for (auto v : {p.x(),p.y()}) if (!std::isfinite(v) || std::abs(v)>1000000 || std::trunc(v)!=v) return false;
    return true;
}
QByteArray fields(std::initializer_list<int> values) {
    QByteArray result;
    for (int value : values) {
        if (!result.isEmpty()) result+=' ';
        result+=QByteArray::number(value);
    }
    return result+"\r\n";
}
QString digest(const QByteArray& bytes) {
    return QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());
}
}

bool BoardEditSession::canEditRecords(quint64 revision) const {
    return m_current && m_original && m_revision==revision && m_current->workingRevision==revision && m_identitiesValid
        && !m_original->workingRevision && m_original->sourceContext.isEmpty() && !m_original->embeddedNetlist
        && !m_original->sourceBytes.isEmpty() && m_original->sourceBytes.size()<=recordLimit && m_recordEdits==m_position;
}

bool BoardEditSession::addArtwork(quint64 revision,const Artwork& art,QString* error) {
    const auto fail=[&](const QString& reason) { if (error) *error=reason; return false; };
    const auto layer=std::visit([](const auto& a) { return a.layer; },art);
    if (layer!=7 && layer!=8) return fail(QStringLiteral("仅支持新增顶底丝印图元。"));
    if (const auto* arc=std::get_if<Arc>(&art)) {
        if (!validPoint(arc->center) || arc->radius<1 || arc->radius>1000000 || arc->width<1
            || arc->width>1000000 || arc->width>=2*arc->radius || arc->quadrants<1 || arc->quadrants>15)
            return fail(QStringLiteral("请检查圆心、半径和象限，线宽必须小于直径。"));
        return spliceRecord(revision,"FA",0,"FA\r\n"+fields({int(arc->center.x()),int(arc->center.y()),arc->radius,arc->quadrants,arc->width,layer}),error);
    }
    if (const auto* fill=std::get_if<Fill>(&art)) {
        const auto& box=fill->rectangle;
        if (!box.isValid() || !validPoint(box.topLeft()) || !validPoint(box.bottomRight()))
            return fail(QStringLiteral("矩形须有正宽高且角点为 ±1000000 mil 内的整数。"));
        return spliceRecord(revision,"FF",0,"FF\r\n"+fields({int(box.left()),int(box.top()),int(box.right()),int(box.bottom()),layer}),error);
    }
    const auto& text=std::get<BoardText>(art);
    if (!validPoint(text.position) || text.height<1 || text.height>1000 || text.stroke<1 || text.stroke>text.height
        || text.direction<0 || text.direction>3 || text.value.trimmed().isEmpty() || text.value.size()>32)
        return fail(QStringLiteral("请检查坐标、方向及字高，正文限 1–32 个非全空格字符，笔画不能大于字高。"));
    for (auto c : text.value) if (c.unicode()<32 || c.unicode()>126) return fail(QStringLiteral("正文限可打印 ASCII 字符。"));
    return spliceRecord(revision,"FS",0,"FS\r\n"+fields({int(text.position.x()),int(text.position.y()),text.height,
        text.direction+(text.mirrored ? 16 : 0),text.stroke,layer})+text.value.toLatin1()+"\r\n",error);
}

bool BoardEditSession::removeArtwork(quint64 revision,PrimitiveId id,QString* error) {
    if (!canEditRecords(revision) || id.index<0) return false;
    const auto remove=[&](const auto& list,const QByteArray& tag) {
        if (id.index>=list.size()) return false;
        const auto& item=list.at(id.index);
        if (item.source.component>=0 || item.source.line<=0 || (item.layer!=7 && item.layer!=8)) return false;
        return spliceRecord(revision,tag,item.source.line,{},error);
    };
    if (id.kind==PrimitiveKind::Arc) return remove(m_current->arcs,"FA");
    if (id.kind==PrimitiveKind::Fill) return remove(m_current->fills,"FF");
    if (id.kind==PrimitiveKind::Text) return remove(m_current->texts,"FS");
    return false;
}

bool BoardEditSession::spliceRecord(quint64 revision,const QByteArray& tag,qsizetype line,const QByteArray& addition,QString* error) {
    const auto fail=[&](const QString& reason) { if (error) *error=reason; return false; };
    if (!canEditRecords(revision)) return fail(QStringLiteral("增删限 2 MiB 以内、无 NETDEF 的独立历史。请检查板图和修订。"));
    if (!hasRecordEdits() && !LegacyPcbWriter::prepare(*m_original,*m_current).succeeded())
        return fail(QStringLiteral("原始板图与当前对象不符。"));
    const auto& raw=hasRecordEdits() ? m_recordBytes : m_original->sourceBytes;
    const auto input=LegacyPcbReader::parseWithLayout(raw);
    if (!input.succeeded() || input.layout.insertion.kind!=LegacyPcbInsertionKind::BeforeEndPcb || input.layout.netdefCount)
        return fail(QStringLiteral("无法定位完整的板图记录。"));
    auto offset=input.layout.endPcbOffset;
    QByteArray removed;
    if (line) {
        for (const auto& record : input.layout.topLevelRecords) if (record.line==line && record.tag==tag) {
            offset=record.beginOffset;
            removed=raw.mid(offset,record.endOffset-offset);
            break;
        }
        if (removed.isEmpty() || !addition.isEmpty()) return fail(QStringLiteral("找不到选中自由图元的记录区间。"));
    } else if (addition.isEmpty()) return false;
    if (offset<0 || raw.size()-removed.size()+addition.size()>recordLimit) return fail(QStringLiteral("记录位置无效或结果超过 2 MiB。"));
    auto bytes=raw;
    bytes.replace(offset,removed.size(),addition);
    const auto result=LegacyPcbReader::parseWithLayout(bytes);
    if (!result.succeeded()) return fail(result.error);
    const auto expected=input.layout.topLevelRecords.size()+(line ? -1 : 1);
    const auto& records=result.layout.topLevelRecords;
    if (records.size()!=expected || result.layout.netdefCount || (!line && (records.size()<2
        || records.at(records.size()-2).tag!=tag || records.at(records.size()-2).beginOffset!=offset
        || records.at(records.size()-2).endOffset!=offset+addition.size())))
        return fail(QStringLiteral("增删后顶层记录区间复核失败。"));
    return record(RecordEdit{offset,removed,addition,input.document->sha256,result.document->sha256},error);
}

bool BoardEditSession::replayRecord(const RecordEdit& edit,bool forward,QString* error) {
    if (!canEditRecords(m_revision) || (!forward && !m_recordEdits)) return false;
    const auto& prior=forward ? edit.before : edit.after;
    const auto& next=forward ? edit.after : edit.before;
    auto bytes=hasRecordEdits() ? m_recordBytes : m_original->sourceBytes;
    if (digest(bytes)!=(forward ? edit.beforeDigest : edit.afterDigest) || edit.offset<0 || edit.offset>bytes.size()
        || bytes.mid(edit.offset,prior.size())!=prior) return false;
    bytes.replace(edit.offset,prior.size(),next);
    const auto parsed=LegacyPcbReader::parse(bytes,m_original->filePath);
    if (!parsed.succeeded() || parsed.document->sha256!=(forward ? edit.afterDigest : edit.beforeDigest)) {
        if (error) *error=QStringLiteral("图元历史的字节复核失败。");
        return false;
    }
    // 当前几何按新布局重建行号；公开来源元数据仍只描述冻结原件。
    auto document=std::make_shared<BoardDocument>(*parsed.document);
    document->sourceBytes=m_original->sourceBytes;
    document->sha256=m_original->sha256;
    document->byteSize=m_original->byteSize;
    document->recordCounts=m_original->recordCounts;
    if (forward) ++m_recordEdits; else --m_recordEdits;
    m_recordBytes=m_recordEdits ? std::move(bytes) : QByteArray{};
    document->workingRevision=++m_revision;
    m_current=std::move(document);
    return true;
}
}

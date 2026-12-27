#include "application/BoardEditSession.h"
#include "application/BoardBorder.h"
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

namespace {
QRectF landBox(QPointF center,int width,int height) {
    return QRectF(center-QPointF(width/2.0,height/2.0),QSizeF(width,height));
}
QString isolatedArea(const BoardDocument& board,QRectF area,PrimitiveId skip={}) {
    if (board.primitiveCount()>2048) return QStringLiteral("隔离检查限 2048 个图元。");
    const auto keep=area.adjusted(-10,-10,10,10);
    bool framed=false;
    for (const auto& t : board.tracks) {
        if (t.layer==7 || t.layer==8) continue;
        if (t.layer==11 && !t.extra.value_or(0)) { framed=true; continue; }
        if (!signalLayer(t.layer) || (t.extra && *t.extra!=0 && *t.extra!=1)) return QStringLiteral("存在未支持的走线层或附加值。");
        const auto r=t.width/2.0;
        if (keep.intersects(QRectF(t.start,t.end).normalized().adjusted(-r,-r,r,r))) return QStringLiteral("与走线外框间距不足 10 mil。");
    }
    for (const auto& t : board.texts) if (t.layer!=7 && t.layer!=8) return QStringLiteral("不支持含非丝印文字的板图。");
    for (const auto& a : board.arcs) {
        if (a.layer==7 || a.layer==8) continue;
        if (!signalLayer(a.layer) && a.layer!=13) return QStringLiteral("存在未支持的圆弧层。");
        const double r=a.radius+a.width/2.0;
        if (keep.intersects(QRectF(a.center-QPointF(r,r),QSizeF(r*2,r*2)))) return QStringLiteral("与圆弧外框间距不足 10 mil。");
    }
    for (const auto& f : board.fills) {
        if (f.layer==7 || f.layer==8) continue;
        if (!signalLayer(f.layer) && f.layer!=12) return QStringLiteral("存在未支持的填充层。");
        if (keep.intersects(f.rectangle)) return QStringLiteral("与填充或禁布区间距不足 10 mil。");
    }
    for (qsizetype i=0;i<board.pads.size();++i) {
        if (skip==PrimitiveId{PrimitiveKind::Pad,i}) continue;
        const auto& p=board.pads.at(i);
        if ((!signalLayer(p.layer) && p.layer!=13) || p.planeFlags>1) return QStringLiteral("存在未支持的焊盘层或平面标志。");
        if (keep.intersects(landBox(p.center,p.width,p.height))) return QStringLiteral("与焊盘外框间距不足 10 mil。");
    }
    for (qsizetype i=0;i<board.vias.size();++i) {
        if (skip==PrimitiveId{PrimitiveKind::Via,i}) continue;
        const auto& v=board.vias.at(i);
        if (keep.intersects(landBox(v.center,v.diameter,v.diameter))) return QStringLiteral("与过孔外框间距不足 10 mil。");
    }
    if (framed) {
        BoardBorder border;
        if (!border.collect(board) || border.shape.edgeClearance(area.translated(-border.origin))<10)
            return QStringLiteral("板框不完整、目标越界或距板边不足 10 mil。");
    }
    return {};
}
}

QString BoardEditSession::validateLand(const Pad& p,bool via) {
    if (!validPoint(p.center) || p.width<2 || p.width>400 || p.height<2 || p.height>400 || p.shape<1 || p.shape>4
        || p.planeFlags!=0 || (via && (p.width!=p.height || p.shape!=1 || p.layer!=13)))
        return QStringLiteral("请检查盘孔位置、形状与尺寸（2–400 mil）。");
    if (p.layer==13 ? p.drill<1 || p.drill>qMin(p.width,p.height)-10 : ((p.layer!=1 && p.layer!=6) || p.drill!=0))
        return QStringLiteral("通孔单侧孔环至少 5 mil；顶底贴片必须无孔。");
    if (!via) {
        if (p.name.isEmpty() || p.name.size()>32) return QStringLiteral("焊盘名限 1–32 字符。");
        for (const auto c : p.name) if (c.unicode()<33 || c.unicode()>126) return QStringLiteral("焊盘名限非空格可打印 ASCII。");
    }
    return {};
}

bool BoardEditSession::addLand(quint64 revision,const Pad& p,bool via,QString* error) {
    const auto fail=[&](const QString& why) { if (error) *error=why; return false; };
    if (!canEditRecords(revision) || m_current->primitiveCount()>=2048) return fail(QStringLiteral("修订不符或增添后超过 2048 图元。"));
    if (const auto reason=validateLand(p,via); !reason.isEmpty()) return fail(reason);
    if (const auto reason=isolatedArea(*m_current,landBox(p.center,p.width,p.height)); !reason.isEmpty()) return fail(reason);
    const int x=int(p.center.x()),y=int(p.center.y());
    if (via) return spliceRecord(revision,"FV",0,"FV\r\n"+fields({x,y,p.width,p.drill}),error);
    return spliceRecord(revision,"FP",0,"FP\r\n"+fields({x,y,p.width,p.height,p.shape,p.drill,0,p.layer})+p.name.toLatin1()+"\r\n",error);
}

bool BoardEditSession::removeLand(quint64 revision,PrimitiveId id,QString* error) {
    const auto fail=[&](const QString& why) { if (error) *error=why; return false; };
    if (!canEditRecords(revision) || id.index<0) return fail(QStringLiteral("选择或修订已失效。"));
    const bool via=id.kind==PrimitiveKind::Via;
    Pad p;
    if (via && id.index<m_current->vias.size()) {
        const auto& v=m_current->vias.at(id.index);
        p=Pad{v.center,v.diameter,v.diameter,1,v.drill,0,13,{},v.source};
    } else if (id.kind==PrimitiveKind::Pad && id.index<m_current->pads.size()) p=m_current->pads.at(id.index);
    else return fail(QStringLiteral("请选择自由焊盘或过孔。"));
    if (p.source.component>=0 || p.source.line<1 || p.planeFlags!=0) return fail(QStringLiteral("不能移除元件成员或带平面标志的焊盘。"));
    if (const auto reason=validateLand(p,via); !reason.isEmpty()) return fail(reason);
    if (const auto reason=isolatedArea(*m_current,landBox(p.center,p.width,p.height),id); !reason.isEmpty()) return fail(reason);
    return spliceRecord(revision,via ? "FV" : "FP",p.source.line,{},error);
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

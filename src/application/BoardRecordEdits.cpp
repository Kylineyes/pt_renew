#include "application/BoardEditSession.h"
#include "application/BoardBorder.h"
#include "application/TrackCreationPolicy.h"
#include "io/LegacyLibraryReader.h"
#include "io/LegacyPcbReader.h"
#include "io/LegacyPcbWriter.h"
#include <QCryptographicHash>
#include <algorithm>
#include <cmath>
#include <limits>

namespace pt {
namespace {
constexpr qsizetype recordLimit=2*1024*1024;
bool validPoint(QPointF p,int limit=1000000) {
    for (auto v : {p.x(),p.y()}) if (!std::isfinite(v) || std::abs(v)>limit || std::trunc(v)!=v) return false;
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
        && !m_original->sourceBytes.isEmpty() && m_original->sourceBytes.size()<=recordLimit
        && m_plainTracks+m_recordEdits+m_silkEdits+m_widthEdits+m_viaEdits+m_padEdits==m_history.position();
}

QByteArray BoardEditSession::recordInput() const {
    if (!canEditRecords(m_revision)) return {};
    if (hasRecordEdits()) return m_recordBytes;
    if (!m_history.position()) return LegacyPcbWriter::prepare(*m_original,*m_current).succeeded() ? m_original->sourceBytes : QByteArray{};
    const auto fields=m_plainTracks ? LegacyPcbWriter::prepare(*m_original,*m_current)
                                    : LegacyPcbWriter::prepareProperties(*this,m_revision);
    return fields.succeeded() && fields.bytes.size()<=recordLimit ? fields.bytes : QByteArray{};
}

bool BoardEditSession::recordCandidate(const QByteArray& before,const QByteArray& after,const QString& networkDigest,QString* error,
                                       Intent intent,bool mixedBlock) {
    if (before.isEmpty() || after.isEmpty() || before==after || after.size()>recordLimit) {
        if (error) *error=QStringLiteral("图元候选无变化或超过 2 MiB。");
        return false;
    }
    if (intent==Intent::Preview) return true;
    qsizetype first=0,last=0;
    const auto length=qMin(before.size(),after.size());
    while (first<length && before.at(first)==after.at(first)) ++first;
    while (last<length-first && before.at(before.size()-1-last)==after.at(after.size()-1-last)) ++last;
    RecordEdit edit{first,before.mid(first,before.size()-first-last),after.mid(first,after.size()-first-last),
                    digest(before),digest(after),networkDigest};
    edit.mixedBlock=mixedBlock;
    return record(std::move(edit),error);
}

bool BoardEditSession::recordProperty(HistoryEntry entry,QString* error,Intent intent) {
    using Fields=LegacyPcbWriter::Fields;
    const auto kind=std::holds_alternative<ViaEdit>(entry) ? Fields::Via : std::holds_alternative<PadEdit>(entry) ? Fields::Pad
        : std::holds_alternative<WidthEdit>(entry) ? Fields::Width : Fields::Silk;
    const auto count=kind==Fields::Via ? m_viaEdits : kind==Fields::Pad ? m_padEdits : kind==Fields::Width ? m_widthEdits : m_silkEdits;
    // 单类修改始终相对原词编码，数值改回时可保留原有正号和前导零。
    const bool single=count==m_history.position();
    if (single && intent==Intent::Commit) return record(std::move(entry),error);
    // 单类试算与 apply 一样，基于当前几何生成候选、相对原件核验。混合历史则先重建当前记录布局。
    auto reference=m_original;
    if (!single) {
        const auto input=LegacyPcbReader::parse(recordInput(),m_original->filePath);
        if (!input.succeeded()) { if (error) *error=input.error; return false; }
        reference=input.document;
    }
    auto candidate=single ? *m_current : *reference;
    const auto replace=[&](auto& items,const auto& step) {
        auto& item=items[step.index];
        const auto source=item.source;
        item=step.after;
        item.source=source;
    };
    if (const auto* width=std::get_if<WidthEdit>(&entry)) candidate.tracks[width->index].width=width->width;
    else if (const auto* pad=std::get_if<PadEdit>(&entry)) replace(candidate.pads,*pad);
    else if (const auto* via=std::get_if<ViaEdit>(&entry)) replace(candidate.vias,*via);
    else if (const auto* text=std::get_if<SilkEdit>(&entry)) replace(candidate.texts,*text);
    else if (const auto* arc=std::get_if<ArcEdit>(&entry)) replace(candidate.arcs,*arc);
    else if (const auto* fill=std::get_if<FillEdit>(&entry)) replace(candidate.fills,*fill);
    else return false;
    const auto output=LegacyPcbWriter::prepareFields(*reference,candidate,kind);
    if (!output.succeeded()) { if (error) *error=output.error; return false; }
    if (single) return true;
    const auto net=hasRecordEdits() ? std::get<RecordEdit>(m_history.previous()).networkDigest : QString{};
    return recordCandidate(reference->sourceBytes,output.bytes,net,error,intent);
}

namespace {
QRectF landBox(QPointF center,int width,int height) {
    return QRectF(center-QPointF(width/2.0,height/2.0),QSizeF(width,height));
}
QString isolatedArea(const BoardDocument& board,QRectF area,PrimitiveId skip={},const Track* connection=nullptr,
                     BoardBorder* batchBorder=nullptr,qsizetype skipComponent=-1) {
    if (board.primitiveCount()>2048) return QStringLiteral("隔离检查限 2048 个图元。");
    const auto keep=area.adjusted(-10,-10,10,10);
    bool framed=false;
    for (qsizetype i=0;i<board.tracks.size();++i) {
        if (skip==PrimitiveId{PrimitiveKind::Track,i}) continue;
        const auto& t=board.tracks.at(i);
        if (t.layer==7 || t.layer==8) continue;
        if (t.layer==11 && !t.extra.value_or(0)) { framed=true; continue; }
        if (!signalLayer(t.layer) || (t.extra && *t.extra!=0 && *t.extra!=1)) return QStringLiteral("存在未支持的走线层或附加值。");
        if (connection && t.layer==connection->layer && (t.start==connection->start || t.start==connection->end
            || t.end==connection->start || t.end==connection->end)) {
            const auto joint=(t.start==connection->start || t.start==connection->end) ? t.start : t.end;
            const auto u=(joint==t.start ? t.end : t.start)-joint;
            const auto v=(joint==connection->start ? connection->end : connection->start)-joint;
            if (t.source.component<0 && !t.extra && !u.isNull() && QPointF::dotProduct(u,v)<=0) continue;
        }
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
        if (skipComponent>=0 && p.source.component==skipComponent) continue;
        if ((!signalLayer(p.layer) && p.layer!=13) || p.planeFlags>1) return QStringLiteral("存在未支持的焊盘层或平面标志。");
        if (connection && (p.center==connection->start || p.center==connection->end)
            && (p.layer==13 || p.layer==connection->layer) && BoardEditSession::validateLand(p,false).isEmpty()
            && connection->width<=qMin(p.width,p.height)) continue;
        if (keep.intersects(landBox(p.center,p.width,p.height))) return QStringLiteral("与焊盘外框间距不足 10 mil。");
    }
    for (qsizetype i=0;i<board.vias.size();++i) {
        if (skip==PrimitiveId{PrimitiveKind::Via,i}) continue;
        const auto& v=board.vias.at(i);
        if (connection && (v.center==connection->start || v.center==connection->end) && v.source.component<0
            && v.drill>0 && v.diameter-v.drill>=10 && connection->width<=v.diameter) continue;
        if (keep.intersects(landBox(v.center,v.diameter,v.diameter))) return QStringLiteral("与过孔外框间距不足 10 mil。");
    }
    if (framed) {
        BoardBorder local;
        auto& border=batchBorder ? *batchBorder : local;
        if ((border.shape.outline.isEmpty() && !border.collect(board)) || border.shape.edgeClearance(area.translated(-border.origin))<10)
            return QStringLiteral("板框不完整、目标越界或距板边不足 10 mil。");
    }
    return {};
}

// 两次都面对完整布局。只挑本批记录做主体检查，但障碍始终取全板，含不可见层和同批其余对象。
QString blockAreaRejection(const BoardDocument& board,const QMap<qsizetype,QByteArray>& lines) {
    BoardBorder border;
    if (!border.collect(board)) return QStringLiteral("需要完整单环直线板框。");
    const QRectF limits(-1000000,-1000000,2000000,2000000);
    const auto selected=[&](PrimitiveSource source) {
        return lines.contains(source.component<0 ? source.line : board.components.at(source.component).sourceLine);
    };
    QMap<qsizetype,QRectF> parts;
    QMap<qsizetype,QSet<QString>> pins;
    const auto outside=QStringLiteral("图元越界或丝印触及板边。");
    const auto check=[&](QRectF box,PrimitiveSource source,PrimitiveId copper={}) -> QString {
        if (!box.isValid() || !limits.contains(box)) return outside;
        if (source.component>=0) parts[source.component]|=box;
        if (copper.index>=0) return isolatedArea(board,box,copper,nullptr,&border);
        return border.shape.edgeClearance(box.translated(-border.origin))>0 ? QString{} : outside;
    };
    for (qsizetype i=0;i<board.tracks.size();++i) {
        const auto& t=board.tracks.at(i);
        if (t.layer==11 && t.extra.value_or(0)) return QStringLiteral("板框附加词不受支持。");
        if (!selected(t.source)) continue;
        const bool silk=t.layer==7 || t.layer==8;
        if ((!silk && (!signalLayer(t.layer) || t.source.component>=0)) || t.width<1 || t.width>200 || t.start==t.end
            || (t.extra && *t.extra!=0 && *t.extra!=1)) return QStringLiteral("走线层、长度、线宽、附加词或元件内部铜线不受支持。");
        const double r=t.width/2.0;
        const auto box=QRectF(t.start,t.end).normalized().adjusted(-r,-r,r,r);
        if (const auto why=check(box,t.source,silk ? PrimitiveId{} : PrimitiveId{PrimitiveKind::Track,i}); !why.isEmpty()) return why;
    }
    for (qsizetype i=0;i<board.pads.size();++i) {
        const auto& p=board.pads.at(i);
        if (!selected(p.source)) continue;
        if (const auto why=BoardEditSession::validateLand(p,false); !why.isEmpty()) return why;
        if (p.source.component>=0) {
            auto& names=pins[p.source.component];
            if (names.contains(p.name.toCaseFolded())) return QStringLiteral("元件引脚重名。");
            names.insert(p.name.toCaseFolded());
        }
        if (const auto why=check(landBox(p.center,p.width,p.height),p.source,{PrimitiveKind::Pad,i}); !why.isEmpty()) return why;
    }
    for (qsizetype i=0;i<board.vias.size();++i) {
        const auto& v=board.vias.at(i);
        if (!selected(v.source)) continue;
        if (v.source.component>=0) return QStringLiteral("暂不支持含内部过孔的元件。");
        if (const auto why=BoardEditSession::validateLand({v.center,v.diameter,v.diameter,1,v.drill},true); !why.isEmpty()) return why;
        if (const auto why=check(landBox(v.center,v.diameter,v.diameter),v.source,{PrimitiveKind::Via,i}); !why.isEmpty()) return why;
    }
    const auto silk=[&](const auto& item,QRectF box) {
        if (item.layer!=7 && item.layer!=8) return QStringLiteral("弧、填充与文字限两面丝印，铜面与禁布区不可移动。");
        const auto why=BoardEditSession::validateArtworkParameters(item);
        return why.isEmpty() ? check(box,item.source) : why;
    };
    for (const auto& a : board.arcs) if (selected(a.source)) {
        const auto box=StudioArc{a.center.toPoint(),a.radius,a.quadrants,a.width,a.layer}.bounds();
        if (const auto why=silk(a,box); !why.isEmpty()) return why;
    }
    for (const auto& f : board.fills) if (selected(f.source)) {
        if (const auto why=silk(f,f.rectangle); !why.isEmpty()) return why;
    }
    for (const auto& t : board.texts) if (selected(t.source)) {
        const auto box=StudioText{t.position.toPoint(),t.value,t.height,t.direction,t.stroke,t.layer,t.mirrored}.bounds();
        if (const auto why=silk(t,box); !why.isEmpty()) return why;
    }
    for (qsizetype i=0;i<board.components.size();++i) {
        const auto& part=board.components.at(i);
        if (!lines.contains(part.sourceLine)) continue;
        if (part.placement!=2 || part.designator.trimmed().isEmpty() || pins.value(i).isEmpty()
            || border.shape.edgeClearance(part.origin-border.origin,part.origin-border.origin)<=0)
            return QStringLiteral("元件放置状态、位号、原点或引脚不符合整件移动条件。");
        for (const auto& other : board.components) if (other.sourceLine!=part.sourceLine
            && other.designator.compare(part.designator,Qt::CaseInsensitive)==0) return QStringLiteral("元件位号不唯一。");
        // 引脚逐一核验过，再用整件包络避开其它铜、禁布与板边；只排除自身的脚。
        if (const auto why=isolatedArea(board,parts.value(i),{},nullptr,&border,i); !why.isEmpty()) return part.designator+QStringLiteral("：")+why;
    }
    return {};
}
}

bool BoardEditSession::canSelectMixedBlock(quint64 revision,const Netlist* active) const {
    return !active && m_framedInput && canEditRecords(revision) && m_current->primitiveCount()<=2048
        && m_current->components.size()<=512 && componentNetworkMatches(nullptr);
}

namespace {
QString markBlock(BoardDocument& candidate,const MixedBlock& block,QMap<qsizetype,QByteArray>& lines,QPointF delta={}) {
    const auto mark=[&](PrimitiveSource source,const char* tag) {
        if (source.component>=0 || source.line<1 || lines.contains(source.line)) return false;
        lines.insert(source.line,tag);
        return true;
    };
    const auto invalid=QStringLiteral("选区包含重复、失效、不可移动的记录或元件子图元。");
    for (const auto id : block.free) {
        const auto shift=[&](auto& list,const char* tag,auto translate) {
            if (id.index<0 || id.index>=list.size() || !mark(list.at(id.index).source,tag)) return false;
            if (!delta.isNull()) translate(list[id.index]);
            return true;
        };
        const auto center=[&](auto& item){ item.center+=delta; };
        bool ok=false;
        switch (id.kind) {
        case PrimitiveKind::Track: ok=shift(candidate.tracks,"FT",[&](Track& t){ t.start+=delta; t.end+=delta; }); break;
        case PrimitiveKind::Pad: ok=shift(candidate.pads,"FP",center); break;
        case PrimitiveKind::Via: ok=shift(candidate.vias,"FV",center); break;
        case PrimitiveKind::Arc: ok=shift(candidate.arcs,"FA",center); break;
        case PrimitiveKind::Fill: ok=shift(candidate.fills,"FF",[&](Fill& f){ f.rectangle.translate(delta); }); break;
        case PrimitiveKind::Text: ok=shift(candidate.texts,"FS",[&](BoardText& t){ t.position+=delta; }); break;
        }
        if (!ok) return invalid;
    }
    for (const auto index : block.components) {
        if (index<0 || index>=candidate.components.size() || !mark({candidate.components.at(index).sourceLine},"COMP")) return invalid;
        if (!delta.isNull() && !translateComponentGeometry(candidate,index,delta.toPoint())) return QStringLiteral("整件移动后坐标越界（含隐藏标注）。");
    }
    return {};
}

QString nextDesignator(const QString& source,QSet<QString>& used) {
    if (source.isEmpty() || source.size()>16) return {};
    for (auto c : source) if (c.unicode()<33 || c.unicode()>126 || c=='-') return {};
    auto n=source.size();
    while (n && source.at(n-1).isDigit()) --n;
    if (!n) return {};
    const auto prefix=source.left(n),suffix=source.mid(n);
    // 至多 15 位十进制数，不经 int；保留尾号原宽度，进位允许增宽但不截短前缀。
    auto serial=suffix.toULongLong();
    for (;;) {
        const auto name=prefix+QString::number(++serial).rightJustified(suffix.size(),'0');
        if (name.size()>16) return {};
        if (!used.contains(name.toCaseFolded())) { used.insert(name.toCaseFolded()); return name; }
    }
}
}

bool BoardEditSession::moveMixedBlock(const MixedBlock& block,quint64 revision,QPointF delta,const Netlist* active,
                                      QString* error,Intent intent) {
    if (error) error->clear();
    const auto fail=[&](const QString& reason) { if (error) *error=reason; return false; };
    if (!canSelectMixedBlock(revision,active) || block.isEmpty() || block.free.size()>m_current->primitiveCount()
        || block.components.size()>m_current->components.size())
        return fail(QStringLiteral("请选择当前修订的有框混合板对象，限无外部 NET 和 NETDEF、2 MiB、2048 图元。"));
    if (!validPoint(delta,2000000))
        return fail(QStringLiteral("两轴位移须为 ±2000000 mil 内的整数。"));
    if (delta.isNull()) return fail(QStringLiteral("位移不能同时为零。"));
    const auto input=LegacyPcbReader::parseWithLayout(recordInput(),m_original->filePath);
    if (!input.succeeded() || input.layout.netdefCount) return fail(QStringLiteral("无法复核无 NETDEF 的当前记录。"));
    const auto& board=*input.document;
    auto candidate=board;
    QMap<qsizetype,QByteArray> lines;
    if (const auto why=markBlock(candidate,block,lines,delta); !why.isEmpty()) return fail(why);
    if (const auto why=blockAreaRejection(board,lines); !why.isEmpty()) return fail(QStringLiteral("原位：")+why);
    if (const auto why=blockAreaRejection(candidate,lines); !why.isEmpty()) return fail(QStringLiteral("目标：")+why);
    const auto output=LegacyPcbWriter::prepareBlockTranslation(input,*m_current,candidate,lines,delta.toPoint());
    if (!output.succeeded()) return fail(output.error);
    return recordCandidate(board.sourceBytes,output.bytes,{},error,intent,true);
}

QList<BoardDocument> BoardEditSession::mixedCopyTemplates(const MixedBlock& block,quint64 revision,int count,
                                                         const Netlist* active,QString* error) const {
    LegacyPcbLayoutReadResult input;
    QMap<qsizetype,QByteArray> lines;
    return prepareMixedCopies(block,revision,count,active,input,lines,error);
}

QList<BoardDocument> BoardEditSession::prepareMixedCopies(const MixedBlock& block,quint64 revision,int count,const Netlist* active,
    LegacyPcbLayoutReadResult& input,QMap<qsizetype,QByteArray>& lines,QString* error) const {
    if (error) error->clear();
    const auto fail=[&](const QString& why){ if (error) *error=why; return QList<BoardDocument>{}; };
    if (!canSelectMixedBlock(revision,active) || block.isEmpty() || block.free.size()>m_current->primitiveCount()
        || block.components.size()>m_current->components.size()) return fail(QStringLiteral("选区、修订或无网表有框板条件已失效。"));
    if (block.partialComponent) return fail(QStringLiteral("有元件未完整选中，请显示全部成员层并重新框选。"));
    if (count<1 || count>1000) return fail(QStringLiteral("新增份数限 1–1000。"));
    if (block.components.size()>(512-m_current->components.size())/count) return fail(QStringLiteral("新增后超过 512 个元件。"));
    if (hasRecordEdits() && !LegacyPcbWriter::prepareRecords(*this,revision,nullptr).succeeded())
        return fail(QStringLiteral("当前记录与冻结来源不符。"));
    input=LegacyPcbReader::parseWithLayout(recordInput(),m_original->filePath);
    if (!input.succeeded() || input.layout.netdefCount) return fail(QStringLiteral("无法复核无 NETDEF 的当前记录。"));
    const auto& board=*input.document;
    auto checked=board;
    if (const auto why=markBlock(checked,block,lines); !why.isEmpty()) return fail(why);
    if (const auto why=blockAreaRejection(board,lines); !why.isEmpty()) return fail(QStringLiteral("原位：")+why);
    BoardDocument group;
    QMap<qsizetype,qsizetype> parts;
    QSet<QString> used;
    for (qsizetype i=0;i<board.components.size();++i) {
        const auto& c=board.components.at(i);
        used.insert(c.designator.toCaseFolded());
        if (!lines.contains(c.sourceLine)) continue;
        parts.insert(i,group.components.size());
        group.components.append(c);
    }
    const auto collect=[&](const auto& items,auto& target) {
        for (auto item : items) {
            auto& source=item.source;
            if (source.component<0) { if (!lines.contains(source.line)) continue; }
            else {
                if (!parts.contains(source.component)) continue;
                source.component=parts.value(source.component);
            }
            target.append(item);
        }
    };
    collect(board.tracks,group.tracks); collect(board.pads,group.pads); collect(board.vias,group.vias);
    collect(board.arcs,group.arcs); collect(board.fills,group.fills); collect(board.texts,group.texts);
    if (group.primitiveCount()>(2048-board.primitiveCount())/count) return fail(QStringLiteral("新增后超过 2048 个图元。"));
    if (!parts.isEmpty() && m_deletedItems) {
        const auto pending=recentDeletions(m_deletedItems);
        if (pending.size()!=m_deletedItems) return fail(QStringLiteral("无法复核全部待恢复位号。"));
        for (const auto& item : pending) {
            if (item.plain || item.bytes.first(item.bytes.indexOf('\n')).trimmed()!="COMP") continue;
            const auto one=LegacyPcbReader::parse("PCB FILE 4\n"+item.bytes+"ENDPCB\n");
            if (!one.succeeded() || one.document->components.size()!=1) return fail(QStringLiteral("待恢复元件记录不完整。"));
            used.insert(one.document->components.first().designator.toCaseFolded());
        }
    }
    QList<BoardDocument> copies;
    for (int i=0;i<count;++i) {
        auto& copy=copies.emplaceBack(group);
        for (auto& part : copy.components) {
            const auto name=nextDesignator(part.designator,used);
            if (name.isEmpty()) return fail(QStringLiteral("第 %1 份位号不合规或递增后超过 16 字符。请检查位号前缀与尾号。").arg(i+1));
            part.designator=name;
        }
        // 显示位号是 COMP 的隐式文字；同名备注及 CS 正文绝不替换。
        for (auto& t : copy.texts) if (t.source.component>=0) {
            const auto& part=copy.components.at(t.source.component);
            if (part.designatorLabel.visible && t.source.line==part.sourceLine+5) t.value=part.designator;
        }
    }
    return copies;
}

bool BoardEditSession::copyMixedBlock(const MixedBlock& block,quint64 revision,int count,QPointF step,const Netlist* active,
                                      QString* error,Intent intent) {
    const auto fail=[&](const QString& why){ if (error) *error=why; return false; };
    if (count<1 || count>1000 || !validPoint(step,2000000) || step.isNull() || !validPoint(step*count,2000000))
        return fail(QStringLiteral("新增 1–1000 份，增量为非零整数 mil 向量，累计每轴不超过 ±2000000。"));
    LegacyPcbLayoutReadResult input;
    QMap<qsizetype,QByteArray> lines;
    const auto copies=prepareMixedCopies(block,revision,count,active,input,lines,error);
    if (copies.isEmpty()) return false;
    const auto result=LegacyPcbWriter::prepareBlockCopies(input,*m_current,lines,copies,step.toPoint());
    if (!result.succeeded()) return fail(result.error);
    const auto& rows=result.layout.topLevelRecords;
    const auto first=input.layout.topLevelRecords.size()-1;
    const auto size=lines.size();
    // 源不让位；最终全板的源与每份副本均作主体，连同整件包络一起核验。
    for (auto i=first;i<rows.size()-1;++i) lines.insert(rows.at(i).line,rows.at(i).tag);
    if (const auto why=blockAreaRejection(*result.document,lines); !why.isEmpty()) return fail(QStringLiteral("整批：")+why);
    const auto offset=input.layout.endPcbOffset;
    const auto added=result.document->sourceBytes.mid(offset,result.layout.endPcbOffset-offset);
    if (!m_nextTrackSequence || quint64(added.count('\n'))+1>std::numeric_limits<quint64>::max()-m_nextTrackSequence)
        return fail(QStringLiteral("新增记录的会话身份余量不足。"));
    if (intent==Intent::Preview) return true;
    PlacedBlock placed{count,step.toPoint(),size,quint64(rows.at(rows.size()-1-size).line-rows.at(first).line)};
    const auto layers=[&](const auto& items){ for (const auto& item : items) placed.layers.insert(item.layer); };
    const auto& g=copies.last();
    layers(g.tracks); layers(g.pads); layers(g.arcs); layers(g.fills); layers(g.texts);
    if (!g.vias.isEmpty()) placed.layers.insert(13);
    RecordEdit edit{offset,{},added,input.document->sha256,result.document->sha256,{},true,std::make_shared<const RecordPlacement>(placed)};
    edit.mixedBlock=true;
    return record(std::move(edit),error);
}

std::optional<BoardEditSession::PlacedBlock> BoardEditSession::lastPlacedBlock() const {
    const auto* edit=std::get_if<RecordEdit>(lastPlacement());
    const auto* p=edit ? std::get_if<PlacedBlock>(edit->placed.get()) : nullptr;
    // 创建序号单调，恢复只能插回更早的记录。末组少一条就不得借相邻记录凑数。
    if (!p || m_recordKeys.size()<p->groupSize || m_recordKeys.at(m_recordKeys.size()-p->groupSize)
        !=TrackIdentity::created(edit->firstSequence+p->lastOffset)) return {};
    return *p;
}

MixedBlock BoardEditSession::lastMixedGroup() const {
    const auto p=lastPlacedBlock();
    if (!p) return {};
    const auto current=LegacyPcbReader::parseWithLayout(m_recordBytes);
    if (!current.succeeded() || current.layout.topLevelRecords.size()!=m_recordKeys.size()+1) return {};
    const auto first=current.layout.topLevelRecords.at(m_recordKeys.size()-p->groupSize).line;
    MixedBlock group;
    const auto collect=[&](const auto& items,PrimitiveKind kind) {
        for (qsizetype i=0;i<items.size();++i) {
            const auto source=items.at(i).source;
            if (source.component<0 && source.line>=first) group.free.append({kind,i});
        }
    };
    collect(m_current->tracks,PrimitiveKind::Track); collect(m_current->pads,PrimitiveKind::Pad);
    collect(m_current->vias,PrimitiveKind::Via); collect(m_current->arcs,PrimitiveKind::Arc);
    collect(m_current->fills,PrimitiveKind::Fill); collect(m_current->texts,PrimitiveKind::Text);
    for (qsizetype i=0;i<m_current->components.size();++i)
        if (m_current->components.at(i).sourceLine>=first) group.components.append(i);
    return group.free.size()+group.components.size()==p->groupSize ? group : MixedBlock{};
}

bool BoardEditSession::mixedTrackEditable(PrimitiveId id,quint64 revision) const {
    if (!canEditRecords(revision) || !m_framedInput || m_current->primitiveCount()>2048 || editable(id,revision)
        || !componentNetworkMatches(nullptr) || id.kind!=PrimitiveKind::Track || id.index<0 || id.index>=m_current->tracks.size()) return false;
    const auto& t=m_current->tracks.at(id.index);
    return t.source.component<0 && signalLayer(t.layer) && t.start!=t.end && t.width>=1 && t.width<=200
        && (!t.extra || *t.extra==0 || *t.extra==1);
}

bool BoardEditSession::changeMixedTrack(PrimitiveId id,std::optional<QPoint> delta,QString* error,Intent intent) {
    const auto fail=[&](const QString& reason) { if (error) *error=reason; return false; };
    const auto input=LegacyPcbReader::parse(recordInput(),m_original->filePath);
    BoardBorder border;
    if (!input.succeeded() || !border.collect(*input.document)) return fail(QStringLiteral("混合编辑走线需要完整的单环直线板框。"));
    auto candidate=*input.document;
    auto& line=candidate.tracks[id.index];
    const auto gap=[&] {
        const auto r=line.width/2.0;
        return isolatedArea(candidate,QRectF(line.start,line.end).normalized().adjusted(-r,-r,r,r),id);
    };
    if (const auto reason=gap(); !reason.isEmpty()) return fail(QStringLiteral("原位：")+reason);
    if (delta) {
        line.start+=*delta;
        line.end+=*delta;
        if (const auto reason=gap(); !reason.isEmpty()) return fail(QStringLiteral("目标：")+reason);
    } else candidate.tracks.removeAt(id.index);
    const auto output=LegacyPcbWriter::prepare(*input.document,candidate);
    if (!output.succeeded()) return fail(output.error);
    if (!delta) {
        // 最长公共前后缀在同形相邻记录间会切到另一条 FT 内部；删除必须记完整的选中区间。
        RecordEdit edit;
        if (!prepareSplice(edit,m_revision,"FT",m_current->tracks.at(id.index).source.line,{},error,1,{})) return false;
        if (edit.afterDigest!=digest(output.bytes)) return fail(QStringLiteral("删除走线的两种区间复核不一致。"));
        return record(std::move(edit),error);
    }
    return recordCandidate(input.document->sourceBytes,output.bytes,{},error,intent);
}

QString BoardEditSession::restoreRejection(const BoardDocument& board,const QSet<qsizetype>& lines) const {
    // 仅原本就是规范无框简单板的走线历史保留旧的同形、框选和新建段语义。
    // 不能根据删去板框后的工作副本判为简单板，亦不改变混合记录事务的限制。
    if (!hasRecordEdits() && !m_framedInput
        && (m_simpleSource ? *m_simpleSource : TrackCreationPolicy::sourceRejection(*m_original).isEmpty())) return {};
    if (board.primitiveCount()>2048) return QStringLiteral("恢复后超过 2048 个图元。");
    const auto framed=[](const BoardDocument& doc) {
        const auto edge=[](const auto& item) { return item.layer==11; };
        return std::any_of(doc.tracks.cbegin(),doc.tracks.cend(),edge)
            || std::any_of(doc.arcs.cbegin(),doc.arcs.cend(),edge) || std::any_of(doc.fills.cbegin(),doc.fills.cend(),edge);
    };
    BoardBorder border;
    const bool hasFrame=framed(board);
    if ((hasFrame || framed(*m_original)) && !border.collect(board)) return QStringLiteral("恢复需要完整的单环直线板框。");
    const auto restored=[&](PrimitiveSource source) {
        return lines.contains(source.component<0 ? source.line : board.components.at(source.component).sourceLine);
    };
    // 板边本身也可能是本批的 FT。按最终闭环检查仍在板上的对象，不能借拆边、移线、补边绕过边距。
    const bool restoringBorder=std::any_of(board.tracks.cbegin(),board.tracks.cend(),[&](const Track& t) {
        return t.layer==11 && restored(t.source);
    });
    const auto edgeConflict=[&](QRectF box) {
        return restoringBorder && border.shape.edgeClearance(box.translated(-border.origin))<10;
    };
    const auto tooClose=QStringLiteral("恢复板框后铜外框越界或距板边不足 10 mil。");
    const QRectF limits(-1000000,-1000000,2000000,2000000);
    const auto silk=[&](QRectF box) {
        return limits.contains(box)
            && (!hasFrame || border.shape.edgeClearance(box.translated(-border.origin))>0);
    };
    const auto outside=QStringLiteral("丝印越界或触及板边，整批未恢复。");
    for (const auto& a : board.arcs) if (restored(a.source) || restoringBorder) {
        if (a.radius>1000000 || a.width>1000000 || a.width>=2*a.radius) return outside;
        const auto box=StudioArc{a.center.toPoint(),a.radius,a.quadrants,a.width,a.layer}.bounds();
        if (a.layer==7 || a.layer==8) { if (!silk(box)) return outside; }
        else if (edgeConflict(box)) return tooClose;
    }
    for (const auto& f : board.fills) if (restored(f.source) || restoringBorder) {
        if (f.layer==7 || f.layer==8 || f.layer==12) { if (!silk(f.rectangle)) return outside; }
        else if (edgeConflict(f.rectangle)) return tooClose;
    }
    // 旧文字的预览包络不是字形；按文字基准点检查，不以显示字体推断轮廓。
    for (const auto& t : board.texts) if ((restored(t.source) || restoringBorder) && hasFrame
        && border.shape.edgeClearance(t.position-border.origin,t.position-border.origin)<=0) return outside;
    for (const auto& c : board.components) if (lines.contains(c.sourceLine)) {
        if (board.components.size()>512) return QStringLiteral("恢复后元件数超过 512。");
        for (const auto& other : board.components) if (other.sourceLine!=c.sourceLine
            && c.designator.compare(other.designator,Qt::CaseInsensitive)==0) return QStringLiteral("位号 %1 已被使用。").arg(c.designator);
    }
    // 删除时已逐件核实类型和成员；此处针对整批插回后的布局检查，不能漏掉批内冲突。
    for (qsizetype i=0;i<board.tracks.size();++i) {
        const auto& t=board.tracks.at(i);
        const bool adding=restored(t.source);
        if (!adding && !restoringBorder) continue;
        if (t.layer==11) {
            if (t.extra.value_or(0)) return QStringLiteral("板框走线附加值不受支持。");
            continue; // 已按整环核验，不把板边当成一条需离自身 10 mil 的信号线。
        }
        const auto r=t.width/2.0;
        const auto box=QRectF(t.start,t.end).normalized().adjusted(-r,-r,r,r);
        if (t.layer==7 || t.layer==8) { if (!silk(box)) return outside; continue; }
        if (!adding) { if (edgeConflict(box)) return tooClose; continue; }
        if (!signalLayer(t.layer) || (!hasFrame && hasRecordEdits()) || t.width>200 || t.start==t.end
            || (t.extra && *t.extra!=0 && *t.extra!=1)) return QStringLiteral("不支持该走线层、几何或附加值，混合记录恢复信号线须有板框。");
        if (const auto why=isolatedArea(board,box,{PrimitiveKind::Track,i},nullptr,&border); !why.isEmpty()) return why;
    }
    for (qsizetype i=0;i<board.pads.size();++i) {
        const auto& p=board.pads.at(i);
        const auto box=landBox(p.center,p.width,p.height);
        if (edgeConflict(box)) return tooClose;
        if (!restored(p.source)) continue;
        if (const auto why=validateLand(p,false); !why.isEmpty()) return why;
        if (!limits.contains(box)) return QStringLiteral("焊盘外框超出坐标范围。");
        const auto why=isolatedArea(board,box,{PrimitiveKind::Pad,i},nullptr,&border);
        if (!why.isEmpty()) return why;
    }
    for (qsizetype i=0;i<board.vias.size();++i) {
        const auto& v=board.vias.at(i);
        const auto box=landBox(v.center,v.diameter,v.diameter);
        if (edgeConflict(box)) return tooClose;
        if (!restored(v.source)) continue;
        if (!limits.contains(box)) return QStringLiteral("过孔外框超出坐标范围。");
        const auto why=isolatedArea(board,box,{PrimitiveKind::Via,i},nullptr,&border);
        if (!why.isEmpty()) return why;
    }
    return {};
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

bool BoardEditSession::addLibraryComponent(quint64 revision,const FootprintLibrary& library,int slot,const QString& anchor,
                                           QPoint target,int turns,const QString& reference,const QString& comment,QString* error) {
    const auto fail=[&](const QString& why) { if (error) *error=why; return false; };
    if (!canEditRecords(revision) || turns<0 || turns>3 || !validPoint(target) || m_current->components.size()>=512)
        return fail(QStringLiteral("请检查修订、转角、坐标或元件数量。"));
    for (const auto& c : m_current->components) if (c.designator.compare(reference,Qt::CaseInsensitive)==0)
        return fail(QStringLiteral("板上已有相同位号。"));
    BoardBorder border;
    if (!border.collect(*m_current)) return fail(QStringLiteral("放置元件需要完整单环直线板框。"));
    const auto read=LegacyLibraryReader::parse(library.sourceBytes);
    if (!read.succeeded() || read.library->sha256!=library.sha256) return fail(QStringLiteral("库字节与摘要不符。"));
    for (const auto& entry : read.library->entries) if (entry.slot==slot) {
        const auto definition=StudioPart::libraryDefinition(entry,anchor);
        if (!definition) return fail(QStringLiteral("无法解码封装或找不到锚点。"));
        const StudioPart instance{1,target,turns,reference,entry.name,comment,definition};
        const auto invalid=instance.validateInstance(border.shape.width,border.shape.height,border.origin);
        if (!invalid.isEmpty()) return fail(invalid);
        const auto part=instance.placed();
        if (part.primitiveCount()+m_current->primitiveCount()>2048) return fail(QStringLiteral("放置后图元数超过 2048。"));
        for (qsizetype i=0;i<part.pads.size();++i) {
            const auto& pad=part.pads.at(i);
            if (const auto reason=validateLand(pad,false); !reason.isEmpty()) return fail(reason);
            const auto box=landBox(pad.center,pad.width,pad.height);
            for (qsizetype j=0;j<i;++j) {
                const auto& other=part.pads.at(j);
                if (box.adjusted(-10,-10,10,10).intersects(landBox(other.center,other.width,other.height)))
                    return fail(QStringLiteral("封装内引脚外框间距不足 10 mil。"));
            }
        }
        if (const auto reason=isolatedArea(*m_current,part.bounds()); !reason.isEmpty()) return fail(reason);
        const auto block=instance.encodeInstance();
        const auto check=LegacyPcbReader::parse("PCB FILE 4\r\n"+block+"ENDPCB\r\n");
        if (!check.succeeded() || check.document->components.size()!=1 || check.document->primitiveCount()!=part.primitiveCount()
            || check.document->pads.size()!=part.pads.size() || check.document->components.first().designator!=reference)
            return fail(QStringLiteral("封装实体记录重读不一致。"));
        for (qsizetype i=0;i<part.pads.size();++i) {
            const auto& a=part.pads.at(i); const auto& b=check.document->pads.at(i);
            if (a.name!=b.name || a.center!=b.center || a.width!=b.width || a.height!=b.height || a.drill!=b.drill
                || a.shape!=b.shape || a.layer!=b.layer || a.planeFlags!=b.planeFlags)
                return fail(QStringLiteral("重读引脚与目标位置或几何不一致。"));
        }
        return spliceRecord(revision,"COMP",0,block,error);
    }
    return fail(QStringLiteral("不存在指定目录槽。"));
}

bool BoardEditSession::removeIsolatedComponent(quint64 revision,qsizetype index,QString* error) {
    const auto fail=[&](const QString& why) { if (error) *error=why; return false; };
    if (!canEditRecords(revision) || index<0 || index>=m_current->components.size() || m_current->primitiveCount()>2048)
        return fail(QStringLiteral("元件或修订无效，或超过 2048 个图元。"));
    const auto& part=m_current->components.at(index);
    if (part.placement!=2 || part.designator.isEmpty()) return fail(QStringLiteral("不支持该元件的标注或放置状态。"));
    for (const auto& c : m_current->components) if (c.sourceLine!=part.sourceLine && c.designator.compare(part.designator,Qt::CaseInsensitive)==0)
        return fail(QStringLiteral("位号不唯一。"));
    const auto supported=[&](const auto& list) {
        for (const auto& item : list) if (item.source.component==index && item.layer!=7 && item.layer!=8) return false;
        return true;
    };
    if (!supported(m_current->tracks) || !supported(m_current->arcs) || !supported(m_current->texts) || !supported(m_current->fills))
        return fail(QStringLiteral("元件包含非丝印轮廓，不能安全移除。"));
    for (const auto& via : m_current->vias) if (via.source.component==index) return fail(QStringLiteral("元件含内部过孔。"));
    int pins=0;
    for (qsizetype i=0;i<m_current->pads.size();++i) {
        const auto& pad=m_current->pads.at(i);
        if (pad.source.component!=index) continue;
        if (const auto reason=validateLand(pad,false); !reason.isEmpty()) return fail(reason);
        if (const auto reason=isolatedArea(*m_current,landBox(pad.center,pad.width,pad.height),{PrimitiveKind::Pad,i}); !reason.isEmpty())
            return fail(part.designator+'-'+pad.name+QStringLiteral("：")+reason);
        ++pins;
    }
    if (!pins) return fail(QStringLiteral("未找到可核验的元件引脚。"));
    return spliceRecord(revision,"COMP",part.sourceLine,{},error);
}

bool BoardEditSession::addBoardTrack(quint64 revision,QPoint start,QPoint end,int layer,int width,QString* error) {
    const auto fail=[&](const QString& message) { if (error) *error=message; return false; };
    if (!canEditRecords(revision) || m_current->primitiveCount()>=2048 || !signalLayer(layer) || width<1 || width>200
        || !validPoint(start) || !validPoint(end) || start==end)
        return fail(QStringLiteral("需要当前修订、有效的非零长度信号线及 1–200 mil 线宽，放置后最多 2048 个图元。"));
    BoardBorder border;
    if (!border.collect(*m_current)) return fail(QStringLiteral("按当前参数放线需要单环直线板框。"));
    const Track line{start,end,width,layer};
    const double r=width/2.0;
    const auto box=QRectF(start,end).normalized().adjusted(-r,-r,r,r);
    for (const auto point : {start,end}) {
        int hits=0;
        for (const auto& p : m_current->pads) if (p.center==point) ++hits;
        for (const auto& v : m_current->vias) if (v.center==point) ++hits;
        if (hits>1) return fail(QStringLiteral("端点存在重合盘孔，无法确定目标。"));
    }
    if (const auto reason=isolatedArea(*m_current,box,{},&line); !reason.isEmpty()) return fail(reason);
    return spliceRecord(revision,"FT",0,"FT\r\n"+fields({start.x(),start.y(),end.x(),end.y(),width,layer}),error);
}

namespace {
QByteArray landRecord(const Pad& p,bool via) {
    const int x=int(p.center.x()),y=int(p.center.y());
    if (via) return "FV\r\n"+fields({x,y,p.width,p.drill});
    return "FP\r\n"+fields({x,y,p.width,p.height,p.shape,p.drill,0,p.layer})+p.name.toLatin1()+"\r\n";
}
}

QString BoardEditSession::landRejection(quint64 revision,const Pad& p,bool via) const {
    // 只在内存复核本点候选，不取得提交权、不触碰历史或上次放置模板。
    RecordEdit candidate;
    QString error;
    if (prepareLand(candidate,revision,p,via,&error)) return {};
    return error.isEmpty() ? QStringLiteral("无法复核盘孔记录。") : error;
}

bool BoardEditSession::addLand(quint64 revision,const Pad& p,bool via,QString* error) {
    RecordEdit edit;
    return prepareLand(edit,revision,p,via,error) && record(std::move(edit),error);
}

bool BoardEditSession::prepareLand(RecordEdit& edit,quint64 revision,const Pad& p,bool via,QString* error) const {
    const auto fail=[&](const QString& why) { if (error) *error=why; return false; };
    if (!canEditRecords(revision) || m_current->primitiveCount()>=2048) return fail(QStringLiteral("修订不符或增添后超过 2048 图元。"));
    if (const auto reason=validateLand(p,via); !reason.isEmpty()) return fail(reason);
    if (const auto reason=isolatedArea(*m_current,landBox(p.center,p.width,p.height)); !reason.isEmpty()) return fail(reason);
    auto placed=PlacedLand{p,via};
    placed.pad.source={};
    if (via) placed.pad.name.clear();
    return prepareSplice(edit,revision,via ? "FV" : "FP",0,landRecord(p,via),error,1,std::make_shared<const RecordPlacement>(placed));
}

bool BoardEditSession::repeatLand(quint64 revision,int count,QPoint delta,QString* error) {
    const auto fail=[&](const QString& why) { if (error) *error=why; return false; };
    auto placed=lastPlacedLand();
    if (!placed || !canEditRecords(revision)) return fail(QStringLiteral("没有有效的隔离盘孔模板，请检查板图和修订。"));
    if (count<1 || count>1000 || delta.isNull() || delta.x() < -10000 || delta.x()>10000 || delta.y() < -10000 || delta.y()>10000)
        return fail(QStringLiteral("新增数量限 1–1000，偏移每轴限 ±10000 mil，不能同时为零。"));
    if (m_current->primitiveCount()+count>2048) return fail(QStringLiteral("新增后超过 2048 图元，整批未新增。"));
    auto& p=placed->pad;
    const bool via=placed->via;
    auto candidate=*m_current;
    BoardBorder border;
    QByteArray bytes;
    for (int i=1;i<=count;++i) {
        p.center+=delta;
        auto reason=validateLand(p,via);
        if (reason.isEmpty()) reason=isolatedArea(candidate,landBox(p.center,p.width,p.height),{},nullptr,&border);
        if (!reason.isEmpty()) return fail(QStringLiteral("第 %1 份：%2整批未新增。").arg(i).arg(reason));
        if (via) candidate.vias.append(Via{p.center,p.width,p.drill});
        else candidate.pads.append(p);
        bytes+=landRecord(p,via);
    }
    return spliceRecord(revision,via ? "FV" : "FP",0,bytes,error,count,std::make_shared<const RecordPlacement>(*placed));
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

QString BoardEditSession::validateArtworkParameters(const Artwork& art) {
    // 取点前只检查与位置无关的参数。宽超过 1000000 的填充仍可从负坐标起放。
    const auto layer=std::visit([](const auto& a) { return a.layer; },art);
    if (layer!=7 && layer!=8) return QStringLiteral("仅支持新增顶底丝印图元。");
    if (const auto* arc=std::get_if<Arc>(&art)) {
        if (arc->radius<1 || arc->radius>1000000 || arc->width<1 || arc->width>1000000
            || arc->width>=2*arc->radius || arc->quadrants<1 || arc->quadrants>15)
            return QStringLiteral("请检查半径和象限，线宽必须小于直径。");
    } else if (const auto* fill=std::get_if<Fill>(&art)) {
        for (auto size : {fill->rectangle.width(),fill->rectangle.height()})
            if (!(size>=1 && size<=2000000 && std::trunc(size)==size)) return QStringLiteral("填充宽高须为 1–2000000 mil 的整数。");
    } else {
        const auto& text=std::get<BoardText>(art);
        if (text.height<1 || text.height>1000 || text.stroke<1 || text.stroke>text.height
            || text.direction<0 || text.direction>3 || text.value.trimmed().isEmpty() || text.value.size()>32)
            return QStringLiteral("请检查方向及字高，正文限 1–32 个非全空格字符，笔画不能大于字高。");
        for (auto c : text.value) if (c.unicode()<32 || c.unicode()>126) return QStringLiteral("正文限可打印 ASCII 字符。");
    }
    return {};
}

namespace {
QByteArray artworkRecord(const BoardEditSession::Artwork& art,QString* error) {
    const auto fail=[&](const QString& reason) { if (error) *error=reason; return QByteArray{}; };
    if (const auto reason=BoardEditSession::validateArtworkParameters(art); !reason.isEmpty()) return fail(reason);
    if (const auto* arc=std::get_if<Arc>(&art)) {
        if (!validPoint(arc->center)) return fail(QStringLiteral("圆心须在 ±1000000 mil 整数坐标内。"));
        return "FA\r\n"+fields({int(arc->center.x()),int(arc->center.y()),arc->radius,arc->quadrants,arc->width,arc->layer});
    }
    if (const auto* fill=std::get_if<Fill>(&art)) {
        const auto& box=fill->rectangle;
        if (!validPoint(box.topLeft()) || !validPoint(box.bottomRight()))
            return fail(QStringLiteral("矩形角点须为 ±1000000 mil 内的整数。"));
        return "FF\r\n"+fields({int(box.left()),int(box.top()),int(box.right()),int(box.bottom()),fill->layer});
    }
    const auto& text=std::get<BoardText>(art);
    if (!validPoint(text.position)) return fail(QStringLiteral("文字基准点须在 ±1000000 mil 整数坐标内。"));
    return "FS\r\n"+fields({int(text.position.x()),int(text.position.y()),text.height,
        text.direction+(text.mirrored ? 16 : 0),text.stroke,text.layer})+text.value.toLatin1()+"\r\n";
}
}

QString BoardEditSession::artworkRejection(quint64 revision,const Artwork& art) const {
    RecordEdit candidate;
    QString error;
    if (prepareArtwork(candidate,revision,art,&error)) return {};
    return error.isEmpty() ? QStringLiteral("无法复核丝印记录。") : error;
}

bool BoardEditSession::addArtwork(quint64 revision,const Artwork& art,QString* error) {
    RecordEdit edit;
    return prepareArtwork(edit,revision,art,error) && record(std::move(edit),error);
}

bool BoardEditSession::prepareArtwork(RecordEdit& edit,quint64 revision,const Artwork& art,QString* error) const {
    const auto bytes=artworkRecord(art,error);
    if (bytes.isEmpty()) return false;
    // 只校验本次新增的 FF/FA。弧只取实际象限，外扩半个线宽，不以整圆误拒靠边的四分之一弧。
    if (m_current && !std::holds_alternative<BoardText>(art)) {
        QRectF box;
        if (const auto* arc=std::get_if<Arc>(&art))
            box=StudioArc{arc->center.toPoint(),arc->radius,arc->quadrants,arc->width,arc->layer}.bounds();
        else box=std::get<Fill>(art).rectangle;
        if (!QRectF(-1000000,-1000000,2000000,2000000).contains(box)) {
            if (error) *error=QStringLiteral("丝印外框须在 ±1000000 mil 坐标范围内。");
            return false;
        }
        const auto hasBorder=[](const auto& items) {
            return std::any_of(items.cbegin(),items.cend(),[](const auto& item) { return item.layer==11; });
        };
        if (hasBorder(m_current->tracks) || hasBorder(m_current->arcs) || hasBorder(m_current->fills)) {
            BoardBorder border;
            if (!border.collect(*m_current) || border.shape.edgeClearance(box.translated(-border.origin))<=0) {
                if (error) *error=QStringLiteral("需要完整的单环直线板框，丝印外框不能触及或越过板边。");
                return false;
            }
        }
    }
    auto placed=art;
    std::visit([](auto& item){ item.source={}; },placed);
    return prepareSplice(edit,revision,bytes.left(2),0,bytes,error,1,std::make_shared<const RecordPlacement>(placed));
}

bool BoardEditSession::repeatArtwork(quint64 revision,int count,QPoint delta,QString* error) {
    const auto fail=[&](const QString& reason) { if (error) *error=reason; return false; };
    auto prior=lastPlacedArtwork();
    if (!prior || !canEditRecords(revision)) return fail(QStringLiteral("没有有效的自由丝印放置模板，请检查板图和修订。"));
    if (count<1 || count>1000 || delta.isNull() || delta.x() < -10000 || delta.x()>10000 || delta.y() < -10000 || delta.y()>10000)
        return fail(QStringLiteral("新增数量限 1–1000，偏移每轴限 ±10000 mil，不能同时为零。"));
    QByteArray bytes;
    for (int i=1;i<=count;++i) {
        if (auto* arc=std::get_if<Arc>(&*prior)) arc->center+=delta;
        else if (auto* fill=std::get_if<Fill>(&*prior)) fill->rectangle.translate(delta);
        else std::get<BoardText>(*prior).position+=delta;
        const auto item=artworkRecord(*prior,nullptr);
        if (item.isEmpty()) return fail(QStringLiteral("第 %1 份超出坐标范围，整批未新增。").arg(i));
        bytes+=item;
    }
    return spliceRecord(revision,bytes.left(2),0,bytes,error,count,std::make_shared<const RecordPlacement>(*prior));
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

bool BoardEditSession::spliceRecord(quint64 revision,const QByteArray& tag,qsizetype line,const QByteArray& addition,QString* error,
                                    int count,std::shared_ptr<const RecordPlacement> placed) {
    RecordEdit edit;
    return prepareSplice(edit,revision,tag,line,addition,error,count,std::move(placed)) && record(std::move(edit),error);
}

bool BoardEditSession::prepareSplice(RecordEdit& edit,quint64 revision,const QByteArray& tag,qsizetype line,
                                     const QByteArray& addition,QString* error,int count,std::shared_ptr<const RecordPlacement> placed) const {
    const auto fail=[&](const QString& reason) { if (error) *error=reason; return false; };
    if (!canEditRecords(revision)) return fail(QStringLiteral("增删限 2 MiB 以内、无 NETDEF 的记录或属性历史。请检查板图和修订。"));
    const auto raw=recordInput();
    const auto input=LegacyPcbReader::parseWithLayout(raw);
    if (!input.succeeded() || input.layout.insertion.kind!=LegacyPcbInsertionKind::BeforeEndPcb || input.layout.netdefCount)
        return fail(QStringLiteral("无法定位完整的板图记录。"));
    const auto originalLine=line;
    if (line && !m_recordEdits && m_plainTracks && m_deletedTracks) {
        // 删除 FT 后同一物理行可能已是另一个同类对象；按未删类别中的下标映射，不能直接套用原行号。
        const auto mapped=[&](const auto& items,const auto& parsed,auto sourceLine) -> qsizetype {
            if (items.size()==parsed.size()) for (qsizetype i=0;i<items.size();++i)
                if (sourceLine(items.at(i))==line) return sourceLine(parsed.at(i));
            return -1;
        };
        const auto source=[](const auto& item) { return item.source.line; };
        const auto& parsed=*input.document;
        if (tag=="COMP") line=mapped(m_current->components,parsed.components,[](const Component& c){return c.sourceLine;});
        else if (tag=="FP") line=mapped(m_current->pads,parsed.pads,source);
        else if (tag=="FV") line=mapped(m_current->vias,parsed.vias,source);
        else if (tag=="FS") line=mapped(m_current->texts,parsed.texts,source);
        else if (tag=="FA") line=mapped(m_current->arcs,parsed.arcs,source);
        else if (tag=="FF") line=mapped(m_current->fills,parsed.fills,source);
        else return fail(QStringLiteral("不支持跨历史映射该记录。"));
        if (line<=0) return fail(QStringLiteral("无法复核删线后的记录位置。"));
    }
    auto offset=input.layout.endPcbOffset;
    QByteArray removed;
    TrackIdentity key;
    if (line) {
        const auto& records=input.layout.topLevelRecords;
        for (qsizetype i=0;i<records.size();++i) {
            const auto& record=records.at(i);
            if (record.line!=line || record.tag!=tag) continue;
            key=hasRecordEdits() ? m_recordKeys.value(i) : TrackIdentity::loaded(originalLine);
            if (!key.valid()) return fail(QStringLiteral("找不到选中记录的会话身份。"));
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
    const auto expected=input.layout.topLevelRecords.size()+(line ? -1 : count);
    const auto& records=result.layout.topLevelRecords;
    if (records.size()!=expected || result.layout.netdefCount)
        return fail(QStringLiteral("增删后顶层记录数量复核失败。"));
    if (!line) {
        if (count<1 || count>1000 || records.size()<=count || (count>1 && !placed))
            return fail(QStringLiteral("新增数量或放置模板无效。"));
        auto cursor=offset;
        for (qsizetype i=records.size()-1-count;i<records.size()-1;++i) {
            const auto& row=records.at(i);
            if (row.tag!=tag || row.beginOffset!=cursor || row.endOffset<=cursor)
                return fail(QStringLiteral("新增图元的类型或记录区间复核失败。"));
            cursor=row.endOffset;
        }
        if (cursor!=offset+addition.size()) return fail(QStringLiteral("新增图元的记录长度复核失败。"));
    }
    const auto network=hasRecordEdits() ? std::get<RecordEdit>(m_history.at(m_history.position()-1)).networkDigest : QString{};
    edit=RecordEdit{offset,removed,addition,input.document->sha256,result.document->sha256,network,!line,std::move(placed),key};
    return true;
}

bool BoardEditSession::replayRecord(const RecordEdit& edit,bool forward,QString* error) {
    if (!canEditRecords(m_revision) || (!forward && !m_recordEdits)) return false;
    const auto& prior=forward ? edit.before : edit.after;
    const auto& next=forward ? edit.after : edit.before;
    auto bytes=recordInput();
    if (digest(bytes)!=(forward ? edit.beforeDigest : edit.afterDigest) || edit.offset<0 || edit.offset>bytes.size()
        || bytes.mid(edit.offset,prior.size())!=prior) return false;
    if (!edit.restored.isEmpty()) {
        if (!spliceRestored(bytes,edit.restored,forward)) return false;
    } else bytes.replace(edit.offset,prior.size(),next);
    const auto parsed=LegacyPcbReader::parseWithLayout(bytes,m_original->filePath);
    if (!parsed.succeeded() || parsed.document->sha256!=(forward ? edit.afterDigest : edit.beforeDigest)) {
        if (error) *error=QStringLiteral("图元历史的字节复核失败。");
        return false;
    }
    // 当前几何按新布局重建行号；公开来源元数据仍只描述冻结原件。
    auto document=std::make_shared<BoardDocument>(*parsed.document);
    QList<TrackIdentity> keys;
    if (!replayKeys(edit,forward,parsed.layout,keys) || !bindTrackKeys(*document,parsed.layout,keys)) {
        if (error) *error=QStringLiteral("顶层记录身份或顺序冲突，未提交。");
        return false;
    }
    document->sourceBytes=m_original->sourceBytes;
    document->sha256=m_original->sha256;
    document->byteSize=m_original->byteSize;
    document->recordCounts=m_original->recordCounts;
    if (!forward && m_recordEdits==1 && m_plainTracks) {
        // 原走线前缀按冻结行号标识。删行后的重读身份只在记录事务中有效。
        *document=*m_original;
        document->tracks=m_prefixTracks;
        const auto restored=LegacyPcbWriter::prepare(*m_original,*document);
        if (!restored.succeeded() || restored.bytes!=bytes) return false;
        m_prefixTracks.clear();
    } else if (forward && !m_recordEdits && m_plainTracks) {
        m_prefixTracks=m_current->tracks;
    } else if (!forward && m_recordEdits==1 && m_history.position()>1) {
        // 单类属性前缀以冻结输入为基准；变长数字会使重读后的字节偏移与历史中记录的原偏移不同。
        const auto restore=[](auto& items,const auto& original) {
            if (items.size()!=original.size()) return false;
            for (qsizetype i=0;i<items.size();++i) {
                if (items.at(i).source.line!=original.at(i).source.line) return false;
                items[i].source=original.at(i).source;
            }
            return true;
        };
        if (!restore(document->tracks,m_original->tracks) || !restore(document->vias,m_original->vias)
            || !restore(document->pads,m_original->pads) || !restore(document->texts,m_original->texts)
            || !restore(document->arcs,m_original->arcs) || !restore(document->fills,m_original->fills)) return false;
    }
    const auto track=[](const QByteArray& piece) { return piece.first(piece.indexOf('\n')).trimmed()=="FT"; };
    qsizetype deletedTracks=edit.removed.valid() && track(edit.before) ? 1 : 0;
    for (const auto& piece : edit.restored) if (track(piece.bytes)) --deletedTracks;
    m_deletedTracks+=forward ? deletedTracks : -deletedTracks;
    m_deletedItems+=(forward ? 1 : -1)*((edit.removed.valid() ? 1 : 0)-edit.restored.size());
    if (forward) ++m_recordEdits; else --m_recordEdits;
    m_recordKeys=m_recordEdits ? std::move(keys) : QList<TrackIdentity>{};
    m_recordBytes=m_recordEdits ? std::move(bytes) : QByteArray{};
    document->workingRevision=++m_revision;
    m_current=std::move(document);
    return true;
}
}

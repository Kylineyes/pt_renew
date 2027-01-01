#include "application/BoardEditSession.h"
#include "io/LegacyPcbReader.h"
#include "io/LegacyPcbWriter.h"
#include <QSet>
#include <algorithm>
#include <iterator>

namespace pt {
namespace {
bool earlier(TrackIdentity a,TrackIdentity b) {
    if (a.kind!=b.kind) return a.kind==TrackIdentity::Kind::Loaded;
    return a.value<b.value;
}

// 删除片段只来自已核对的顶层边界。单独解读清单，不在历史中常驻图形副本。
BoardReadResult readPiece(const QByteArray& bytes) {
    return LegacyPcbReader::parse("PCB FILE 4\n"+bytes+"ENDPCB\n");
}
}

QList<Track> BoardEditSession::recentDeletedTracks(qsizetype count) const {
    QList<Track> result;
    if (count>m_deletedTracks) return result;
    for (const auto& item : recentDeletions(count)) {
        if (item.plain) result.append(*item.plain);
        else {
            const auto one=readPiece(item.bytes);
            if (!one.succeeded() || !one.document->components.isEmpty() || one.document->tracks.size()!=1) return {};
            auto track=one.document->tracks.first();
            track.identity=item.identity;
            result.append(track);
        }
    }
    return result;
}

QList<BoardEditSession::DeletedItem> BoardEditSession::recentDeletedItems(qsizetype count) const {
    QList<DeletedItem> result;
    for (const auto& item : recentDeletions(count)) {
        DeletedItem row{item.identity};
        const auto point=[](QPointF p) { return QStringLiteral("(%1,%2)").arg(p.x()).arg(p.y()); };
        const auto line=[&](const Track& t) {
            row.description=QStringLiteral("走线 %1 mil · %2 → %3").arg(t.width).arg(point(t.start),point(t.end));
            row.layers={t.layer};
        };
        if (item.plain) line(*item.plain);
        else {
            const auto one=readPiece(item.bytes);
            if (!one.succeeded()) return {};
            const auto& d=*one.document;
            const auto layers=[&](const auto& items) {
                for (const auto& v : items) if (!row.layers.contains(v.layer)) row.layers.append(v.layer);
            };
            layers(d.tracks); layers(d.pads); layers(d.texts); layers(d.arcs); layers(d.fills);
            if (!d.components.isEmpty()) {
                const auto& c=d.components.first();
                row.description=QStringLiteral("元件 %1 · %2 个引脚 · %3").arg(c.designator).arg(d.pads.size()).arg(point(c.origin));
            } else if (!d.tracks.isEmpty()) line(d.tracks.first());
            else if (!d.pads.isEmpty()) {
                const auto& p=d.pads.first();
                row.description=QStringLiteral("焊盘 %1 · %2").arg(p.name,point(p.center));
            } else if (!d.vias.isEmpty()) {
                row.layers={13};
                row.description=QStringLiteral("过孔 · %1").arg(point(d.vias.first().center));
            } else if (!d.texts.isEmpty()) {
                const auto& t=d.texts.first();
                row.description=QStringLiteral("丝印文字 · %1 · %2").arg(point(t.position),t.value);
            } else if (!d.arcs.isEmpty()) row.description=QStringLiteral("丝印弧 · %1").arg(point(d.arcs.first().center));
            else if (!d.fills.isEmpty()) row.description=QStringLiteral("丝印填充 · %1").arg(point(d.fills.first().rectangle.topLeft()));
            else return {};
        }
        result.append(row);
    }
    return result;
}

// 当前布局只存一份顶层身份表。FT 与 COMP 内 CT 共用各自块首至成员的相对行距。
bool BoardEditSession::bindTrackKeys(BoardDocument& board,const LegacyPcbLayout& layout,const QList<TrackIdentity>& keys) {
    const auto& rows=layout.topLevelRecords;
    if (rows.size()!=keys.size()+1) return false;
    qsizetype i=0;
    for (auto& t : board.tracks) {
        while (i<keys.size() && rows.at(i+1).line<=t.source.line) ++i;
        if (i>=keys.size() || rows.at(i).line>t.source.line || rows.at(i).tag!=(t.source.component<0 ? "FT" : "COMP")) return false;
        t.identity=keys.at(i);
        t.identity.value+=quint64(t.source.line-rows.at(i).line);
    }
    return true;
}

bool BoardEditSession::replayKeys(const RecordEdit& edit,bool forward,const LegacyPcbLayout& layout,QList<TrackIdentity>& keys) const {
    if (!edit.networkDigest.isEmpty()) {
        // 自动布线可拆线、替换或重排；外网历史不参与恢复。只在首次跨入时保留之前的身份表供撤销。
        if (!forward && !edit.beforeNetwork.isEmpty()) keys=edit.beforeNetwork;
        else for (const auto& row : layout.topLevelRecords) if (row.tag!="ENDPCB") keys.append(TrackIdentity::loaded(row.line));
        return true;
    }
    if (hasRecordEdits()) keys=m_recordKeys;
    else {
        // 普通走线前缀可能删除了部分原 FT；其余类别仍在冻结位置，不能按当前物理行号猜测。
        const auto base=LegacyPcbReader::parseWithLayout(m_original->sourceBytes);
        if (!base.succeeded()) return false;
        QSet<qsizetype> tracks;
        for (const auto& t : m_current->tracks) tracks.insert(t.source.line);
        for (const auto& row : base.layout.topLevelRecords)
            if (row.tag!="ENDPCB" && (row.tag!="FT" || tracks.contains(row.line))) keys.append(TrackIdentity::loaded(row.line));
    }
    const auto& rows=layout.topLevelRecords;
    const auto size=rows.size()-1;
    if (edit.removed.valid() || !edit.restored.isEmpty()) {
        QList<TrackIdentity> changes,next;
        if (edit.removed.valid()) changes.append(edit.removed);
        else for (const auto& piece : edit.restored) changes.append(piece.identity);
        if (forward==edit.removed.valid())
            std::set_difference(keys.cbegin(),keys.cend(),changes.cbegin(),changes.cend(),std::back_inserter(next),earlier);
        else std::merge(keys.cbegin(),keys.cend(),changes.cbegin(),changes.cend(),std::back_inserter(next),earlier);
        keys=std::move(next);
    } else if (edit.firstSequence && size!=keys.size()) {
        if (forward) {
            if (size<keys.size()) return false;
            const auto first=rows.at(keys.size()).line;
            while (keys.size()<size) keys.append(TrackIdentity::created(edit.firstSequence+quint64(rows.at(keys.size()).line-first)));
        } else {
            if (size<0 || size>=keys.size() || keys.at(size)!=TrackIdentity::created(edit.firstSequence)) return false;
            keys.resize(size);
        }
    }
    if (size!=keys.size()) return false;
    for (qsizetype i=0;i<size;++i) if (!keys.at(i).valid() || (i && !earlier(keys.at(i-1),keys.at(i)))) return false;
    return true;
}

bool BoardEditSession::spliceRestored(QByteArray& bytes,const QList<Insertion>& pieces,bool forward) {
    QByteArray result;
    qsizetype copied=0,added=0;
    for (const auto& piece : pieces) {
        const auto offset=piece.offset+(forward ? 0 : added);
        if (offset<copied || offset>bytes.size() || piece.bytes.isEmpty()) return false;
        result.append(bytes.constData()+copied,offset-copied);
        copied=offset;
        if (forward) result+=piece.bytes;
        else {
            if (bytes.mid(offset,piece.bytes.size())!=piece.bytes) return false;
            added+=piece.bytes.size();
            copied+=piece.bytes.size();
        }
    }
    result.append(bytes.constData()+copied,bytes.size()-copied);
    bytes=std::move(result);
    return true;
}

bool BoardEditSession::restoreDeleted(quint64 revision,qsizetype count,QString* error) {
    const auto fail=[&](const QString& reason) { if (error) *error=reason; return false; };
    if (!hasRecordEdits()) return restoreTracks(revision,count,error);
    if (!canEditRecords(revision) || !componentNetworkMatches(nullptr) || count<1 || count>5000 || count>m_deletedItems)
        return fail(QStringLiteral("修订、删除数量或外部网络状态不允许恢复。"));
    if (!LegacyPcbWriter::prepareRecords(*this,revision,nullptr).succeeded())
        return fail(QStringLiteral("当前记录与冻结来源或历史摘要不符，未恢复。"));
    auto recent=recentDeletions(count);
    const auto invalid=[&] { return fail(QStringLiteral("无法核对删除记录的身份、顺序或原字节。")); };
    if (recent.size()!=count) return invalid();
    std::sort(recent.begin(),recent.end(),[](const auto& a,const auto& b) { return earlier(a.identity,b.identity); });
    // 仅为普通走线前缀中删前移动过的 FT 取回当时的词法补丁，不以原板替换当前板。
    auto prefix=*m_original;
    bool moved=false;
    for (const auto& item : recent) if (item.plain) {
        const auto it=std::lower_bound(prefix.tracks.cbegin(),prefix.tracks.cend(),item.identity,
            [](const Track& t,TrackIdentity id) { return earlier(t.identity,id); });
        if (it==prefix.tracks.cend() || it->identity!=item.identity) return invalid();
        if (it->start!=item.plain->start || it->end!=item.plain->end) {
            const auto index=it-prefix.tracks.cbegin();
            prefix.tracks[index]=*item.plain;
            moved=true;
        }
    }
    const auto raw=moved ? LegacyPcbWriter::prepare(*m_original,prefix).bytes : m_original->sourceBytes;
    const auto base=LegacyPcbReader::parseWithLayout(raw);
    const auto current=LegacyPcbReader::parseWithLayout(m_recordBytes);
    if (!base.succeeded() || !current.succeeded() || current.layout.topLevelRecords.size()!=m_recordKeys.size()+1) return invalid();
    RecordEdit edit;
    edit.beforeDigest=current.document->sha256;
    qsizetype cursor=0,n=0,shift=0,added=0;
    const auto& rows=current.layout.topLevelRecords;
    const auto insert=[&](qsizetype offset,const QByteArray& bytes) {
        added+=bytes.size();
        edit.restored.append({recent.at(n).identity,offset,bytes});
        ++n;
    };
    // 保留记录之间的空行：只累计仍在板上记录的长度差和缺失区间，绝不搜索相同字节串。
    for (const auto& row : base.layout.topLevelRecords) {
        if (row.tag=="ENDPCB") break;
        const auto id=TrackIdentity::loaded(row.line);
        if (cursor<m_recordKeys.size() && m_recordKeys.at(cursor)==id) {
            const auto& live=rows.at(cursor++);
            if (live.tag!=row.tag || live.beginOffset!=row.beginOffset+shift) return invalid();
            shift+=live.endOffset-live.beginOffset;
        } else if (n<count && recent.at(n).identity==id) {
            const auto& item=recent.at(n);
            insert(row.beginOffset+shift,item.plain ? raw.mid(row.beginOffset,row.endOffset-row.beginOffset) : item.bytes);
        }
        shift-=row.endOffset-row.beginOffset;
    }
    while (n<count) {
        const auto& item=recent.at(n);
        if (item.identity.kind!=TrackIdentity::Kind::Created) return invalid();
        while (cursor<m_recordKeys.size() && earlier(m_recordKeys.at(cursor),item.identity)) ++cursor;
        insert(rows.at(cursor).beginOffset,item.bytes);
    }
    if (m_recordBytes.size()+added>2*1024*1024) return fail(QStringLiteral("恢复后超过 2 MiB，整批未恢复。"));
    auto bytes=m_recordBytes;
    if (!spliceRestored(bytes,edit.restored,true)) return invalid();
    const auto result=LegacyPcbReader::parseWithLayout(bytes);
    if (!result.succeeded() || result.layout.netdefCount || result.layout.topLevelRecords.size()!=rows.size()+count) return invalid();
    QSet<qsizetype> lines;
    cursor=added=0;
    for (const auto& piece : edit.restored) {
        const auto& records=result.layout.topLevelRecords;
        while (cursor<records.size() && records.at(cursor).beginOffset<piece.offset+added) ++cursor;
        if (cursor>=records.size()) return invalid();
        const auto& row=records.at(cursor);
        if (row.beginOffset!=piece.offset+added || row.endOffset!=row.beginOffset+piece.bytes.size()) return invalid();
        lines.insert(row.line);
        added+=piece.bytes.size();
    }
    if (const auto reason=restoreRejection(*result.document,lines); !reason.isEmpty()) return fail(reason);
    edit.afterDigest=result.document->sha256;
    return record(std::move(edit),error);
}
}

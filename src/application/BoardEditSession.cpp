#include "application/BoardEditSession.h"
#include "application/BoardBorder.h"
#include "application/TrackCreationPolicy.h"
#include "io/LegacyPcbWriter.h"
#include "io/LegacyPcbReader.h"
#include <QSet>
#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace pt {
namespace {
bool coordinate(qreal value) {
    return std::isfinite(value) && std::trunc(value) == value && std::abs(value) <= 1000000;
}
bool validEndpoints(const Track& track) {
    return coordinate(track.start.x()) && coordinate(track.start.y())
        && coordinate(track.end.x()) && coordinate(track.end.y());
}
bool validDelta(QPointF delta) {
    for (const auto value : {delta.x(), delta.y()})
        if (!std::isfinite(value) || std::trunc(value) != value || std::abs(value) > 2000000) return false;
    return true;
}
Track translated(Track track, QPointF delta) {
    track.start += delta;
    track.end += delta;
    return track;
}
std::optional<Track> joinedTrack(Track first, const Track& second) {
    if (first.layer != second.layer || first.width != second.width) return {};
    // 只延长第一条的公共端，保留其原始方向、身份和来源。公共点必须严格位于结果内部。
    for (auto* end : {&first.start, &first.end}) {
        const auto joint = *end;
        if (joint == second.start) *end = second.end;
        else if (joint == second.end) *end = second.start;
        else continue;
        if (BoardEditSession::isSplitPoint(first, joint)) return first;
        return {};
    }
    return {};
}
bool sameTrack(const Track& a, const Track& b) {
    return a.identity == b.identity && a.start == b.start && a.end == b.end
        && a.width == b.width && a.layer == b.layer && a.extra == b.extra
        && a.source.line == b.source.line && a.source.component == b.source.component
        && a.source.byteOffset == b.source.byteOffset;
}
}

void BoardEditSession::reset(std::shared_ptr<const BoardDocument> original) {
    m_original = std::move(original);
    m_simpleSource.reset();
    // 深历史的容量不跨板保留；clear 只销毁操作，不释放存储。
    m_history.reset();
    m_recordBytes.clear();
    m_recordEdits=0;
    m_plainTracks=0;
    m_prefixTracks.clear();
    m_framedInput=m_original && m_original->primitiveCount()<=2048 && m_original->sourceBytes.size()<=2*1024*1024
        && BoardBorder{}.collect(*m_original);
    m_deletedTracks=m_deletedItems=0;
    m_recordKeys={};
    std::vector<size_t>().swap(m_placementIndices);
    ++m_revision;
    m_componentMoves = 0;
    m_silkEdits=0;
    m_viaEdits=0;
    m_widthEdits=0;
    m_padEdits=0;
    m_componentTurns = {};
    m_nextTrackSequence = 1;
    m_identitiesValid = m_original != nullptr;
    QSet<quint64> loadedLines;
    if (m_original) {
        for (const auto& track : m_original->tracks) {
            if (!track.identity.valid() || track.identity.kind != TrackIdentity::Kind::Loaded
                || track.identity != TrackIdentity::loaded(track.source.line) || loadedLines.contains(track.identity.value)) {
                m_identitiesValid = false; break;
            }
            loadedLines.insert(track.identity.value);
        }
    }
    // 工作文档与来源分开；Qt 容器在真正写入时才分离数据。
    auto current = m_original ? std::make_shared<BoardDocument>(*m_original) : nullptr;
    if (current) current->workingRevision = m_revision;
    m_current = std::move(current);
}

bool BoardEditSession::viaEditable(PrimitiveId id,quint64 revision) const {
    if (!canEditRecords(revision) || m_current->primitiveCount()>512
        || id.kind!=PrimitiveKind::Via || id.index<0 || id.index>=m_current->vias.size()) return false;
    const auto& v=m_current->vias.at(id.index);
    return v.source.component<0 && v.source.line>0 && v.diameter<=1000 && v.drill>0 && v.diameter-v.drill>=10;
}

bool BoardEditSession::changeFreeVia(PrimitiveId id,quint64 revision,QPoint center,int diameter,int drill,QString* error,Intent intent) {
    const auto fail=[&](const QString& reason) { if (error) *error=reason; return false; };
    if (!viaEditable(id,revision)) return fail(QStringLiteral("仅支持记录或属性历史中的自由过孔。"));
    if (!coordinate(center.x()) || !coordinate(center.y()) || diameter<11 || diameter>1000 || drill<1 || drill>diameter-10)
        return fail(QStringLiteral("过孔中心须在坐标范围内，外径不超过 1000 mil、孔径为正，单侧孔环至少 5 mil。"));
    const auto& old=m_current->vias.at(id.index);
    if (old.center==center && old.diameter==diameter && old.drill==drill) return fail(QStringLiteral("过孔没有变化。"));
    return recordProperty(ViaEdit{id.index,old,{center,diameter,drill,old.source}},error,intent);
}

bool BoardEditSession::widthEditable(PrimitiveId id,quint64 revision) const {
    if (!canEditRecords(revision) || m_current->primitiveCount()>512
        || id.kind!=PrimitiveKind::Track || id.index<0 || id.index>=m_current->tracks.size()) return false;
    const auto& t=m_current->tracks[id.index];
    return t.source.component<0 && t.source.line>0 && t.start!=t.end && t.width>0 && t.width<=200
        && t.layer>=1 && t.layer<=6 && (!t.extra || *t.extra==0 || *t.extra==1);
}

bool BoardEditSession::changeTrackWidth(PrimitiveId id,quint64 revision,int width,QString* error) {
    if (!widthEditable(id,revision) || width<1 || width>200 || m_current->tracks[id.index].width==width) {
        if (error) *error=QStringLiteral("请选择当前修订的自由信号线，输入不同的 1–200 mil 线宽。");
        return false;
    }
    return recordProperty(WidthEdit{id.index,m_current->tracks[id.index],width},error);
}

bool BoardEditSession::padEditable(PrimitiveId id,quint64 revision) const {
    if (!canEditRecords(revision) || m_current->primitiveCount()>512
        || id.kind!=PrimitiveKind::Pad || id.index<0 || id.index>=m_current->pads.size()) return false;
    const auto& pad=m_current->pads[id.index];
    return pad.source.component<0 && pad.source.line>0 && (pad.planeFlags==0 || pad.planeFlags==1) && pad.width<=1000 && pad.height<=1000
        && (pad.shape==2 || (pad.shape==1 && pad.width==pad.height))
        && ((pad.layer==13 && pad.drill>0 && qMin(pad.width,pad.height)-pad.drill>=10)
            || ((pad.layer==1 || pad.layer==6) && !pad.drill));
}
bool BoardEditSession::changeFreePad(PrimitiveId id,quint64 revision,QPoint center,int width,int height,QString* error,Intent intent) {
    const auto fail=[&](const QString& message) { if (error) *error=message; return false; };
    if (!padEditable(id,revision)) return fail(QStringLiteral("仅支持记录或属性历史中的常规自由焊盘。"));
    const auto& old=m_current->pads[id.index];
    if (!coordinate(center.x()) || !coordinate(center.y()) || width<1 || width>1000 || height<1 || height>1000
        || (old.shape==1 && width!=height)) return fail(QStringLiteral("请指定有效坐标及 1–1000 mil 的尺寸，圆盘必须等宽高。"));
    if (old.drill && qMin(width,height)-old.drill<10) return fail(QStringLiteral("通孔每侧孔环至少 5 mil。"));
    if (old.center==center && old.width==width && old.height==height) return fail(QStringLiteral("焊盘没有变化。"));
    auto pad=old; pad.center=center; pad.width=width; pad.height=height;
    return recordProperty(PadEdit{id.index,old,pad},error,intent);
}

bool BoardEditSession::silkEditable(PrimitiveId id,quint64 revision) const {
    if (!m_current || revision!=m_revision || (m_silkEdits!=m_history.position() && !canEditRecords(revision)) || !m_identitiesValid
        || !m_original->sourceContext.isEmpty() || m_original->workingRevision || m_original->sourceBytes.isEmpty()
        || m_original->sourceBytes.size()>2*1024*1024 || id.index<0) return false;
    if (id.kind==PrimitiveKind::Fill && id.index<m_current->fills.size()) {
        const auto& fill=m_current->fills.at(id.index);
        return fill.source.component<0 && fill.source.line>0 && (fill.layer==7 || fill.layer==8) && fill.rectangle.isValid();
    }
    if (id.kind==PrimitiveKind::Arc && id.index<m_current->arcs.size()) {
        const auto& arc=m_current->arcs[id.index];
        return arc.source.component<0 && arc.source.line>0 && (arc.layer==7 || arc.layer==8)
            && arc.width>0 && arc.radius>0 && arc.width<2*arc.radius;
    }
    if (id.kind!=PrimitiveKind::Text || id.index>=m_current->texts.size()) return false;
    const auto& t=m_current->texts[id.index];
    if (t.source.component>=0 || t.source.line<=0 || (t.layer!=7 && t.layer!=8)
        || t.height>1000 || t.stroke>t.height || t.value.isEmpty() || t.value.size()>32) return false;
    for (auto c : t.value) if (c.unicode()<32 || c.unicode()>126) return false;
    return true;
}

namespace {
bool sameSilk(const Fill& a,const Fill& b) {
    return a.rectangle.x()==b.rectangle.x() && a.rectangle.y()==b.rectangle.y()
        && a.rectangle.width()==b.rectangle.width() && a.rectangle.height()==b.rectangle.height()
        && a.layer==b.layer && a.source.line==b.source.line && a.source.component==b.source.component
        && a.source.byteOffset==b.source.byteOffset;
}
bool sameSilk(const Arc& a,const Arc& b) {
    return a.center.x()==b.center.x() && a.center.y()==b.center.y() && a.radius==b.radius && a.width==b.width
        && a.layer==b.layer && a.quadrants==b.quadrants && a.source.line==b.source.line
        && a.source.component==b.source.component && a.source.byteOffset==b.source.byteOffset;
}
bool sameSilk(const BoardText& a,const BoardText& b) {
    return a.value==b.value && a.height==b.height && a.stroke==b.stroke && a.direction==b.direction
        && a.mirrored==b.mirrored && a.layer==b.layer && a.position.x()==b.position.x() && a.position.y()==b.position.y()
        && a.source.line==b.source.line && a.source.component==b.source.component && a.source.byteOffset==b.source.byteOffset;
}
}
bool BoardEditSession::changeSilkFill(PrimitiveId id,quint64 revision,QRectF rectangle,QString* error,Intent intent) {
    const auto fail=[&](const QString& message) { if (error) *error=message; return false; };
    if (id.kind!=PrimitiveKind::Fill || !silkEditable(id,revision)) return fail(QStringLiteral("请选择可编辑的自由丝印填充。"));
    if (!rectangle.isValid() || !coordinate(rectangle.left()) || !coordinate(rectangle.top())
        || !coordinate(rectangle.right()) || !coordinate(rectangle.bottom()))
        return fail(QStringLiteral("矩形最小坐标须小于最大坐标，四边均须为 ±1000000 mil 内的整数。"));
    const auto& old=m_current->fills.at(id.index);
    auto after=old;
    after.rectangle=rectangle;
    if (sameSilk(old,after)) return fail(QStringLiteral("填充没有变化。"));
    return recordProperty(FillEdit{id.index,old,after},error,intent);
}

bool BoardEditSession::changeSilkArc(PrimitiveId id,quint64 revision,const Arc& arc,QString* error,Intent intent) {
    const auto fail=[&](const QString& message) { if (error) *error=message; return false; };
    if (id.kind!=PrimitiveKind::Arc || !silkEditable(id,revision)) return fail(QStringLiteral("请选择可编辑的自由丝印圆弧。"));
    const auto& old=m_current->arcs[id.index];
    if (!coordinate(arc.center.x()) || !coordinate(arc.center.y()) || arc.radius<1 || arc.radius>1000000
        || arc.width<1 || arc.width>1000000 || arc.width>=2*arc.radius || arc.quadrants<1 || arc.quadrants>15)
        return fail(QStringLiteral("请选择有效象限，线宽须为正且小于直径，圆心和尺寸须在有效范围内。"));
    if (sameSilk(old,arc)) return fail(QStringLiteral("圆弧没有变化。"));
    if (arc.layer!=old.layer || arc.source.line!=old.source.line || arc.source.component!=old.source.component
        || arc.source.byteOffset!=old.source.byteOffset) return fail(QStringLiteral("圆弧来源或图层已变化。"));
    return recordProperty(ArcEdit{id.index,old,arc},error,intent);
}
bool BoardEditSession::changeSilkText(PrimitiveId id,quint64 revision,const BoardText& t,QString* error,Intent intent) {
    const auto fail=[&](const QString& message) { if (error) *error=message; return false; };
    if (id.kind!=PrimitiveKind::Text || !silkEditable(id,revision)) return fail(QStringLiteral("请选择可编辑的自由丝印文字。"));
    const auto& old=m_current->texts[id.index];
    if (old.source.line!=t.source.line || old.source.component!=t.source.component || old.source.byteOffset!=t.source.byteOffset
        || old.layer!=t.layer || old.mirrored!=t.mirrored || !coordinate(t.position.x()) || !coordinate(t.position.y())
        || t.height<1 || t.height>1000 || t.stroke<1 || t.stroke>t.height || t.direction<0 || t.direction>3)
        return fail(QStringLiteral("来源、层、镜像或文字参数不合法。笔画宽度不能大于字高。"));
    if (t.value.trimmed().isEmpty() || t.value.size()>32) return fail(QStringLiteral("文字需要 1–32 个字符，不能全为空格。"));
    for (auto ch : t.value) if (ch.unicode()<32 || ch.unicode()>126) return fail(QStringLiteral("只支持可打印 ASCII 文字。"));
    if (sameSilk(old,t)) return fail(QStringLiteral("文字没有变化。"));
    return recordProperty(SilkEdit{id.index,old,t},error,intent);
}

bool BoardEditSession::editable(PrimitiveId id, quint64 revision) const {
    return revision == m_revision && m_current && !hasRecordEdits() && !hasViaEdits() && !hasWidthEdits() && !hasSilkEdits() && !hasPadEdits() && m_identitiesValid && m_original->sourceContext.isEmpty()
        && id.kind == PrimitiveKind::Track && id.index >= 0 && id.index < m_current->tracks.size()
        && m_current->tracks[id.index].source.component < 0;
}

bool BoardEditSession::componentNetworkMatches(const Netlist* active, bool forRedo) const {
    if (forRedo ? !canRedo() : !m_history.position()) return true;
    const auto& entry = m_history.at(forRedo ? m_history.position() : m_history.position()-1);
    if (forRedo && active && !active->embedded) {
        if (const auto* edit=std::get_if<RecordEdit>(&entry); edit && (edit->mixedBlock || !edit->restored.isEmpty())) return false;
        if (const auto* block=std::get_if<BlockEdit>(&entry); block && block->action==BlockAction::Restore) return false;
    }
    if (const auto* patch=std::get_if<RecordEdit>(&entry))
        return patch->networkDigest.isEmpty() || (active && !active->embedded && active->sha256==patch->networkDigest);
    if (!forRedo && !hasComponentEdits()) return true;
    const auto* step = std::get_if<ComponentMove>(&entry);
    if (!step) return forRedo;
    return active && !active->embedded && !step->networkDigest.isEmpty() && step->networkDigest == active->sha256;
}

bool BoardEditSession::moveComponent(qsizetype componentLine, quint64 revision, QPointF delta, QString* error) {
    return transformComponent(componentLine, revision, delta, 0, error);
}

bool BoardEditSession::rotateComponent(qsizetype componentLine, quint64 revision, QPointF delta,
                                       int quarterTurns, QString* error) {
    if (quarterTurns < 1 || quarterTurns > 3) {
        if (error) *error = QStringLiteral("元件旋转仅支持逆时针 90°、180° 或 270°。");
        return false;
    }
    return transformComponent(componentLine, revision, delta, quarterTurns, error);
}

bool BoardEditSession::transformComponent(qsizetype componentLine, quint64 revision, QPointF delta,
                                          int quarterTurns, QString* error,
                                          const std::shared_ptr<const Netlist>& checkedNetwork) {
    if (error) error->clear();
    const auto fail = [error](const QString& message) { if (error) *error = message; return false; };
    if (!m_current || revision != m_revision || !m_identitiesValid || componentLine <= 0)
        return fail(QStringLiteral("元件来源或修订已失效。"));
    if (!validDelta(delta) || (!quarterTurns && delta.isNull()))
        return fail(QStringLiteral("位移须为整数 mil，且位移和转角不能同时为零。"));
    const auto& components = m_current->components;
    for (qsizetype i = 0; i < components.size(); ++i) {
        const auto& c = components[i];
        if (c.sourceLine == componentLine)
            return record(ComponentMove{i, componentLine, c.origin, delta, quarterTurns, checkedNetwork,
                                        checkedNetwork ? checkedNetwork->sha256 : QString{}}, error);
    }
    return fail(QStringLiteral("当前板图中没有对应原始行的元件。"));
}

bool BoardEditSession::ComponentMove::replay(BoardDocument& next, bool forward) const {
    if (index < 0 || index >= next.components.size()) return false;
    const auto& component = next.components.at(index);
    const auto expected = forward ? origin : origin + delta;
    if (component.sourceLine != sourceLine || component.origin.x() != expected.x() || component.origin.y() != expected.y())
        return false;
    return transformComponentGeometry(next, index, (forward ? delta : -delta).toPoint(), turns(forward));
}

bool BoardEditSession::moveTrack(PrimitiveId id, quint64 revision, QPointF delta, QString* error,Intent intent) {
    if (error) error->clear();
    const bool mixed=mixedTrackEditable(id,revision);
    if (!mixed && !editable(id,revision)) return false;
    auto fail = [&] { if (error) *error = QStringLiteral("位移须为 ±2000000 mil 内的整数，移动后的端点须在 ±1000000 mil 内。"); return false; };
    if (!validDelta(delta)) return fail();
    if (delta.isNull()) return false;
    const auto& before = m_current->tracks[id.index];
    const auto after = translated(before, delta);
    if (!validEndpoints(after)) return fail();
    if (mixed) return changeMixedTrack(id,delta.toPoint(),error,intent);
    if (intent==Intent::Preview) return !hasComponentEdits() && before.identity.valid();
    return record(Operation{id.index,before,after,0,m_framedInput && before.layer>=1 && before.layer<=6},error);
}

bool BoardEditSession::moveTracks(const QList<qsizetype>& indices, quint64 revision, QPointF delta, QString* error) {
    return editBlock(BlockAction::Move, indices, revision, delta, error);
}

bool BoardEditSession::copyTracks(const QList<qsizetype>& indices, quint64 revision, QPointF delta, QString* error) {
    return editBlock(BlockAction::Copy, indices, revision, delta, error);
}

bool BoardEditSession::deleteTracks(const QList<qsizetype>& indices, quint64 revision, QString* error) {
    return editBlock(BlockAction::Delete, indices, revision, {}, error);
}

bool BoardEditSession::editBlock(BlockAction action, const QList<qsizetype>& indices, quint64 revision,
                                 QPointF delta, QString* error) {
    const auto fail = [error](const QString& why) { if (error) *error = why; return false; };
    if (indices.isEmpty() || !m_current || indices.size() > m_current->tracks.size())
        return fail(QStringLiteral("请重新框选自由走线。"));
    if (action != BlockAction::Delete && (!validDelta(delta) || delta.isNull()))
        return fail(QStringLiteral("位移须为 ±2000000 mil 内的整数，且不能同时为零。"));
    BlockEdit block{action, m_current->tracks.size(), delta};
    if (action == BlockAction::Copy) {
        const auto reason = TrackCreationPolicy::capacityRejection(*m_current, indices.size());
        if (!reason.isEmpty()) return fail(reason);
        if (!m_nextTrackSequence || quint64(indices.size() - 1) > std::numeric_limits<quint64>::max() - m_nextTrackSequence)
            return fail(QStringLiteral("会话剩余走线身份不足，请重新载入板图。"));
        block.firstSequence = m_nextTrackSequence;
    }
    block.targets.reserve(indices.size());
    for (const auto index : indices) {
        if (!block.targets.empty() && index <= block.targets.back().index)
            return fail(QStringLiteral("走线下标须严格递增，不能重复。"));
        if (!checkSimpleTrack({PrimitiveKind::Track, index}, revision, error)) return false;
        const auto& track = m_current->tracks[index];
        if (action == BlockAction::Copy && track.start == track.end)
            return fail(QStringLiteral("走线 #%1 长度为零，整组未复制。").arg(index + 1));
        if (action != BlockAction::Delete && !validEndpoints(translated(track, delta)))
            return fail(QStringLiteral("走线 #%1 偏移后超出 ±1000000 mil，整组未修改。").arg(index + 1));
        block.targets.push_back({index, track});
    }
    if (!record(std::move(block))) return fail(QStringLiteral("走线历史状态不一致，整组未修改。"));
    if (action == BlockAction::Copy) m_nextTrackSequence += quint64(indices.size());
    return true;
}

bool BoardEditSession::checkSimpleTrack(PrimitiveId id, quint64 revision, QString* error) {
    if (error) error->clear();
    if (!editable(id, revision)) {
        if (error) *error = QStringLiteral("走线已失效，请重新选择当前板图中的自由走线。");
        return false;
    }
    const auto& track = m_current->tracks[id.index];
    if (!m_simpleSource) m_simpleSource = TrackCreationPolicy::sourceRejection(*m_original).isEmpty();
    if (!*m_simpleSource || track.width != TrackCreationPolicy::widthMil || !TrackCreationPolicy::acceptsLayer(track.layer)) {
        if (error) *error = QStringLiteral("仅支持规范简单板上的 12 mil 顶层或底层自由走线。");
        return false;
    }
    return true;
}

bool BoardEditSession::setTrackLayer(PrimitiveId id, quint64 revision, int layer, QString* error) {
    if (!checkSimpleTrack(id, revision, error)) return false;
    const auto& before = m_current->tracks[id.index];
    if (!TrackCreationPolicy::acceptsLayer(layer) || layer == before.layer || before.start == before.end) {
        if (error) *error = QStringLiteral("仅支持非零长度走线在顶层 1 与底层 6 之间切换。");
        return false;
    }
    auto after = before;
    after.layer = layer;
    return record(Operation{id.index, before, after});
}

bool BoardEditSession::setTrackEndpoint(PrimitiveId id, quint64 revision, TrackEndpoint endpoint,
                                        QPointF point, QString* error) {
    if (!checkSimpleTrack(id, revision, error)) return false;
    const auto fail = [error](const QString& why) { if (error) *error = why; return false; };
    if (endpoint != TrackEndpoint::Start && endpoint != TrackEndpoint::End)
        return fail(QStringLiteral("请选择起点或终点。"));
    if (!coordinate(point.x()) || !coordinate(point.y()))
        return fail(QStringLiteral("端点坐标须为 ±1000000 mil 内的整数。"));
    const auto& before = m_current->tracks[id.index];
    auto after = before;
    auto& target = endpoint == TrackEndpoint::Start ? after.start : after.end;
    if (target == point) return fail(QStringLiteral("端点坐标未变化。"));
    target = point;
    if (after.start == after.end) return fail(QStringLiteral("走线起点和终点不能相同。"));
    return record(Operation{id.index, before, after});
}

std::optional<QPointF> BoardEditSession::suggestedSplitPoint(const Track& track) {
    if (!validEndpoints(track)) return {};
    const auto delta = track.end - track.start;
    const int intervals = std::gcd(int(delta.x()), int(delta.y()));
    if (intervals < 2) return {};
    // 中点不在整数格上时取靠起点一侧的格点，不能分别对 X 和 Y 舍入。
    return track.start + QPointF(int(delta.x()) / intervals, int(delta.y()) / intervals) * (intervals / 2);
}

bool BoardEditSession::isSplitPoint(const Track& track, QPointF point) {
    if (!coordinate(point.x()) || !coordinate(point.y()) || !validEndpoints(track)) return false;
    const auto a = point - track.start, b = track.end - point;
    // 坐标差最大 2000000 mil；整数叉积判共线，点积严格为正排除端点及延长线。
    return qint64(a.x()) * qint64(b.y()) == qint64(a.y()) * qint64(b.x())
        && qint64(a.x()) * qint64(b.x()) + qint64(a.y()) * qint64(b.y()) > 0;
}

bool BoardEditSession::splitTrack(PrimitiveId id, quint64 revision, QPointF point, QString* error) {
    if (!checkSimpleTrack(id, revision, error)) return false;
    const auto fail = [error](const QString& why) { if (error) *error = why; return false; };
    const auto& before = m_current->tracks[id.index];
    if (!isSplitPoint(before, point)) return fail(QStringLiteral("分点必须是走线内部的整数坐标，不含两端。"));
    const auto reason = TrackCreationPolicy::capacityRejection(*m_current);
    if (!reason.isEmpty()) return fail(reason);
    if (m_nextTrackSequence == 0) return fail(QStringLiteral("会话走线身份已耗尽，请重新载入板图。"));
    auto after = before;
    after.end = point;
    if (!record(Operation{id.index, before, after, m_nextTrackSequence}))
        return fail(QStringLiteral("走线历史状态不一致，未分段。"));
    ++m_nextTrackSequence;
    return true;
}

std::optional<Track> BoardEditSession::previewJoin(const QList<qsizetype>& indices, quint64 revision, QString* error) {
    if (indices.size() != 2 || indices[0] >= indices[1]) {
        if (error) *error = QStringLiteral("请按原顺序框选两条不同的自由走线。");
        return {};
    }
    for (const auto index : indices)
        if (!checkSimpleTrack({PrimitiveKind::Track, index}, revision, error)) return {};
    const auto& tracks = m_current->tracks;
    const auto& first = tracks[indices[0]];
    const auto result = joinedTrack(first, tracks[indices[1]]);
    if (!result) {
        if (error) *error = QStringLiteral("须选同层、共线且仅在一个端点相接的两段走线。");
        return {};
    }
    const auto joint = first.start == result->start ? first.end : first.start;
    for (qsizetype i = 0; i < tracks.size(); ++i) {
        const auto& other = tracks[i];
        if (i == indices[0] || i == indices[1] || other.layer != first.layer) continue;
        if (other.start == joint || other.end == joint || isSplitPoint(other, joint)) {
            if (error) *error = QStringLiteral("同层走线 #%1 也经过公共端点，不能合并。").arg(i + 1);
            return {};
        }
    }
    return result;
}

bool BoardEditSession::joinTracks(const QList<qsizetype>& indices, quint64 revision, QString* error) {
    if (!previewJoin(indices, revision, error)) return false;
    const auto& tracks = m_current->tracks;
    BlockEdit join{BlockAction::Join, tracks.size(), {}};
    for (const auto index : indices) join.targets.push_back({index, tracks[index]});
    if (record(std::move(join))) return true;
    if (error) *error = QStringLiteral("走线历史状态不一致，未合并。");
    return false;
}

TrackEdits BoardEditSession::trackEdits() const {
    TrackEdits edits;
    if (m_simpleSource.value_or(false)) {
        edits.m_original = m_original;
        edits.m_snapshot = m_current;
    }
    return edits;
}

bool BoardEditSession::deleteTrack(PrimitiveId id,quint64 revision,QString* error) {
    if (error) error->clear();
    if (mixedTrackEditable(id,revision)) return changeMixedTrack(id,std::nullopt,error);
    if (!editable(id,revision)) return false;
    const auto& line=m_current->tracks.at(id.index);
    return record(Operation{id.index,line,{},0,m_framedInput && line.layer>=1 && line.layer<=6},error);
}

bool BoardEditSession::addTrack(QPointF start, QPointF end, int width, int layer, quint64 revision, QString* error) {
    if (error) error->clear();
    auto fail = [&](const QString& message) { if (error) *error = message; return false; };
    if (!m_current || !m_identitiesValid || !m_original->sourceContext.isEmpty())
        return fail(QStringLiteral("只能在具有唯一载入走线身份的 PCB 工作副本中新增自由走线。"));
    if (m_componentMoves) return fail(QStringLiteral("元件位移事务不支持混入新增走线。"));
    if (revision != m_revision) return fail(QStringLiteral("板图已变化，请基于当前修订重新确认走线。"));
    for (const auto value : {start.x(), start.y(), end.x(), end.y()})
        if (!coordinate(value)) return fail(QStringLiteral("走线端点须为 ±1000000 mil 内的整数。"));
    if (start == end) return fail(QStringLiteral("走线起点和终点不能相同。"));
    if (width <= 0 || width > 1000000) return fail(QStringLiteral("走线宽度须为 1 至 1000000 mil 的整数。"));
    if (layer != 1 && layer != 6) return fail(QStringLiteral("新增自由走线仅支持顶层 1 或底层 6。"));
    if (m_current->tracks.size() >= 200000) return fail(QStringLiteral("走线数量已达到 200000 的安全限制。"));
    if (m_nextTrackSequence == 0) return fail(QStringLiteral("会话走线身份已耗尽，请重新载入板图。"));
    // 新建记录不伪造来源行，也不从已有线复制未解释的附加字段。
    Track after{start, end, width, layer, {}, {}, TrackIdentity::created(m_nextTrackSequence)};
    if (!record(Operation{m_current->tracks.size(), {}, after})) return fail(QStringLiteral("走线历史状态不一致，未提交新增。"));
    ++m_nextTrackSequence;
    return true;
}

QList<BoardEditSession::Deletion> BoardEditSession::recentDeletions(qsizetype count) const {
    QList<Deletion> result;
    if (count<1 || count>5000 || count>m_deletedItems) return result;
    // 反向扫描当前历史前缀，先前恢复过的记录须从各自对应的删除批次中跳过。
    qsizetype skip=0;
    for (auto i=m_history.position(); i>0 && result.size()<count; --i) {
        const auto& entry=m_history.at(i-1);
        if (const auto* patch=std::get_if<RecordEdit>(&entry)) {
            skip+=patch->restored.size();
            if (!patch->removed.valid()) continue;
            if (skip) --skip;
            else result.append({patch->removed,patch->before,{}});
        } else if (const auto* single=std::get_if<Operation>(&entry)) {
            if (!single->before || single->after) continue;
            if (skip) --skip;
            else result.append({single->before->identity,{},single->before});
        } else if (const auto* block=std::get_if<BlockEdit>(&entry)) {
            if (block->action==BlockAction::Restore) skip+=qsizetype(block->targets.size());
            if (block->action!=BlockAction::Delete) continue;
            const auto size=qsizetype(block->targets.size());
            if (skip>=size) { skip-=size; continue; }
            for (auto n=size-skip; n>0 && result.size()<count; --n) {
                const auto& t=block->targets[size_t(n-1)].before;
                result.append({t.identity,{},t});
            }
            skip=0;
        }
    }
    return result;
}

bool BoardEditSession::restoreTracks(quint64 revision,qsizetype count,QString* error) {
    const auto fail=[&](const QString& message) { if (error) *error=message; return false; };
    if (!m_current || revision!=m_revision || !m_identitiesValid || m_componentMoves || count<1 || count>5000
        || count>m_deletedTracks) return fail(QStringLiteral("修订或可恢复走线数量不符。"));
    if (m_original->sourceBytes.size()>2*1024*1024) return fail(QStringLiteral("恢复删除限原输入 2 MiB 以内。"));
    auto recent=recentDeletedTracks(count);
    if (recent.size()!=count) return fail(QStringLiteral("无法定位对应删除记录。"));
    if (hasRecordEdits()) return restoreDeleted(revision,count,error);
    const auto less=[](const Track& a,const Track& b) {
        if (a.identity.kind!=b.identity.kind) return a.identity.kind==TrackIdentity::Kind::Loaded;
        return a.identity.value<b.identity.value;
    };
    std::sort(recent.begin(),recent.end(),less);
    const auto& lines=m_current->tracks;
    BlockEdit restore{BlockAction::Restore,lines.size()+count,{}};
    qsizetype index=0;
    for (qsizetype i=0; i<count; ++i) {
        const auto& line=recent.at(i);
        while (index<lines.size() && less(lines.at(index),line)) ++index;
        if (!line.identity.valid() || line.source.component>=0 || (i && !less(recent.at(i-1),line))
            || (index<lines.size() && !less(line,lines.at(index)))) return fail(QStringLiteral("原走线身份冲突，未恢复。"));
        restore.targets.push_back({index+i,line});
    }
    return record(std::move(restore),error);
}

const BoardEditSession::HistoryEntry* BoardEditSession::lastPlacement() const {
    const auto end=std::lower_bound(m_placementIndices.cbegin(),m_placementIndices.cend(),m_history.position());
    return end==m_placementIndices.cbegin() ? nullptr : &m_history.at(*(end-1));
}

std::optional<Track> BoardEditSession::lastPlacedTrack() const {
    const auto* entry=lastPlacement();
    if (const auto* single=std::get_if<Operation>(entry)) return single->after;
    if (const auto* batch=std::get_if<BlockAddition>(entry)) return batch->tracks.last();
    return {};
}

std::optional<BoardEditSession::Artwork> BoardEditSession::lastPlacedArtwork() const {
    const auto* edit=std::get_if<RecordEdit>(lastPlacement());
    if (const auto* art=edit ? std::get_if<Artwork>(edit->placed.get()) : nullptr) return *art;
    return {};
}

std::optional<BoardEditSession::PlacedLand> BoardEditSession::lastPlacedLand() const {
    const auto* edit=std::get_if<RecordEdit>(lastPlacement());
    if (const auto* land=edit ? std::get_if<PlacedLand>(edit->placed.get()) : nullptr) return *land;
    return {};
}

bool BoardEditSession::repeatTrack(quint64 revision,int count,QPoint delta,QString* error) {
    const auto fail=[&](const QString& reason) { if (error) *error=reason; return false; };
    const auto prior=lastPlacedTrack();
    if (!prior || !m_current || revision!=m_revision || !m_identitiesValid || prior->width!=TrackCreationPolicy::widthMil
        || !TrackCreationPolicy::acceptsLayer(prior->layer) || prior->extra) return fail(QStringLiteral("没有有效的单段走线放置模板。"));
    if (count<1 || count>1000 || delta.isNull() || delta.x() < -10000 || delta.x()>10000 || delta.y() < -10000 || delta.y()>10000)
        return fail(QStringLiteral("新增数量限 1–1000，偏移每轴限 ±10000 mil，不能同时为零。"));
    if (const auto reason=TrackCreationPolicy::saveRejection(*m_original,*m_current); !reason.isEmpty()) return fail(reason);
    if (const auto reason=TrackCreationPolicy::capacityRejection(*m_current,count); !reason.isEmpty()) return fail(reason);
    if (!m_nextTrackSequence || quint64(count-1)>std::numeric_limits<quint64>::max()-m_nextTrackSequence)
        return fail(QStringLiteral("走线身份余量不足。"));
    BlockAddition addition{m_current->tracks.size(),{},true};
    for (int i=0; i<count; ++i) {
        auto line=translated(*prior,delta*(i+1));
        if (!validEndpoints(line)) return fail(QStringLiteral("第 %1 份超出坐标范围，整批未新增。").arg(i+1));
        line.identity=TrackIdentity::created(m_nextTrackSequence+quint64(i));
        addition.tracks.append(line);
    }
    if (!record(std::move(addition),error)) return false;
    m_nextTrackSequence+=quint64(count);
    return true;
}

bool BoardEditSession::addPolyline(const QList<QPointF>& points, int layer, quint64 revision, QString* error) {
    if (error) error->clear();
    const auto fail = [error](const QString& reason) { if (error) *error = reason; return false; };
    if (!m_current || !m_identitiesValid || revision != m_revision || !TrackCreationPolicy::acceptsLayer(layer))
        return fail(QStringLiteral("折线的板图、修订或目标层已失效。"));
    const auto count = points.size() - 1;
    if (count < 1 || count > TrackCreationPolicy::maximumPolylineSegments)
        return fail(QStringLiteral("折线须有 1 至 %1 段。").arg(TrackCreationPolicy::maximumPolylineSegments));
    if (!m_simpleSource) m_simpleSource = TrackCreationPolicy::sourceRejection(*m_original).isEmpty();
    if (!*m_simpleSource) return fail(QStringLiteral("仅支持在规范简单板上绘制自由折线。"));
    const auto capacity = TrackCreationPolicy::capacityRejection(*m_current, count);
    if (!capacity.isEmpty()) return fail(capacity);
    if (!m_nextTrackSequence || quint64(count - 1) > std::numeric_limits<quint64>::max() - m_nextTrackSequence)
        return fail(QStringLiteral("会话剩余走线身份不足，请重新载入板图。"));
    QList<QPointF> checked;
    checked.reserve(points.size());
    for (const auto& point : points) {
        const auto reason = TrackCreationPolicy::polylinePointRejection(checked, point);
        if (!reason.isEmpty()) return fail(reason);
        checked.append(point);
    }
    if (!record(PolylineAddition{std::move(checked), layer, m_current->tracks.size(), m_nextTrackSequence}))
        return fail(QStringLiteral("走线历史状态不一致，整条折线未提交。"));
    m_nextTrackSequence += quint64(count);
    return true;
}

bool BoardEditSession::record(HistoryEntry operation, QString* error) {
    // 先验证并应用，再截断重做分支；失败不能丢失历史或保存点。
    auto* patch=std::get_if<RecordEdit>(&operation);
    quint64 reserve=0;
    if (patch && !patch->networkDigest.isEmpty() && hasRecordEdits() && componentNetworkMatches(nullptr))
        patch->beforeNetwork=m_recordKeys;
    if (patch && patch->placement) {
        // 包括追加的 COMP 内部行；分支不复用已发出的序号。
        reserve=quint64(patch->after.count('\n'))+1;
        if (!m_nextTrackSequence || reserve>std::numeric_limits<quint64>::max()-m_nextTrackSequence) return false;
        patch->firstSequence=m_nextTrackSequence;
    }
    if (!apply(operation, HistoryAction::Commit, error)) return false;
    m_nextTrackSequence+=reserve;
    while (!m_placementIndices.empty() && m_placementIndices.back()>=m_history.position()) m_placementIndices.pop_back();
    const auto* single=std::get_if<Operation>(&operation);
    const auto* batch=std::get_if<BlockAddition>(&operation);
    if ((single && !single->before && single->after) || (batch && batch->repeated) || (patch && patch->placement))
        m_placementIndices.push_back(m_history.position());
    m_history.commit(std::move(operation));
    return true;
}

bool BoardEditSession::BlockEdit::replay(const QList<Track>& current, QList<Track>& next, bool forward) const {
    const auto count = qsizetype(targets.size());
    if (action == BlockAction::Join) {
        if (count != 2 || current.size() != (forward ? originalCount : originalCount - 1)) return false;
        const auto& keep = targets.front();
        const auto& remove = targets.back();
        const auto joined = joinedTrack(keep.before, remove.before);
        if (!joined || !sameTrack(current[keep.index], forward ? keep.before : *joined)) return false;
        if (forward) {
            if (!sameTrack(current[remove.index], remove.before)) return false;
            next.removeAt(remove.index);
            next[keep.index] = *joined;
        } else {
            next.insert(remove.index, remove.before);
            next[keep.index] = keep.before;
        }
        return true;
    }
    if (action == BlockAction::Delete || action==BlockAction::Restore) {
        if (action==BlockAction::Restore) forward=!forward;
        if (current.size() != (forward ? originalCount : originalCount - count)) return false;
        // 删除和恢复都按删除前的下标归并；逐条 removeAt/insert 会反复移动整个后缀。
        QList<Track> result;
        result.reserve(forward ? originalCount - count : originalCount);
        auto target = targets.cbegin();
        qsizetype source = 0;
        for (qsizetype i = 0; i < originalCount; ++i) {
            if (target != targets.cend() && target->index == i) {
                if (forward) {
                    if (!sameTrack(current[source++], target->before)) return false;
                } else {
                    result.append(target->before);
                }
                ++target;
            } else {
                result.append(current[source++]);
            }
        }
        next = std::move(result);
        return true;
    }
    if (action == BlockAction::Move) {
        if (current.size() != originalCount) return false;
        for (const auto& target : targets) {
            const auto after = translated(target.before, delta);
            if (!sameTrack(current[target.index], forward ? target.before : after)) return false;
            next[target.index] = forward ? after : target.before;
        }
        return true;
    }
    if (current.size() != (forward ? originalCount : originalCount + count)) return false;
    const auto last = current[originalCount - 1].identity;
    if (last.kind == TrackIdentity::Kind::Created && last.value >= firstSequence) return false;
    if (forward) next.reserve(originalCount + count);
    qsizetype copied = 0;
    for (const auto& target : targets) {
        if (!sameTrack(current[target.index], target.before)) return false;
        const auto& t = target.before;
        const Track copy{t.start + delta, t.end + delta, t.width, t.layer, {}, {},
                         TrackIdentity::created(firstSequence + quint64(copied))};
        if (forward) next.append(copy);
        else if (!sameTrack(current[originalCount + copied], copy)) return false;
        ++copied;
    }
    if (!forward) next.resize(originalCount);
    return true;
}

QByteArray BoardEditSession::trackBlock(const QList<qsizetype>& indices, quint64 revision, QString* error) const {
    if (error) error->clear();
    const auto fail = [&](const QString& reason) { if (error) *error = reason; return QByteArray{}; };
    if (!m_original || !m_current || revision != m_revision || indices.isEmpty()) return fail(QStringLiteral("框选为空或修订已改变。"));
    if (const auto reason = TrackCreationPolicy::saveRejection(*m_original,*m_current); !reason.isEmpty()) return fail(reason);
    QByteArray bytes("PCB FILE 4\r\n");
    qsizetype previous = -1;
    for (const auto index : indices) {
        if (index <= previous || !editable({PrimitiveKind::Track,index},revision)) return fail(QStringLiteral("走线块索引无效或重复。"));
        const auto& t = m_current->tracks.at(index);
        if (t.width != TrackCreationPolicy::widthMil || !TrackCreationPolicy::acceptsLayer(t.layer)
            || (t.identity.kind == TrackIdentity::Kind::Loaded ? t.extra != 1 : t.extra.has_value()))
            return fail(QStringLiteral("走线不符合规范块的输出条件。"));
        const auto item = LegacyFreeTrackCodec::encode(t.start,t.end,t.width,t.layer,TrackCreationPolicy::encoding());
        if (!item.succeeded()) return fail(item.error);
        bytes += item.bytes;
        previous = index;
    }
    bytes += "ENDPCB\r\n";
    const auto check = LegacyPcbReader::parse(bytes);
    if (!check.succeeded() || check.document->tracks.size() != indices.size() || !TrackCreationPolicy::sourceRejection(*check.document).isEmpty())
        return fail(QStringLiteral("块文件未通过重读检查。"));
    return bytes;
}

bool BoardEditSession::insertTrackBlock(const QByteArray& bytes, QPointF delta, quint64 revision, QString* error) {
    if (error) error->clear();
    const auto fail = [&](const QString& reason) { if (error) *error = reason; return false; };
    if (!m_current || !m_original || !m_identitiesValid || revision != m_revision || !validDelta(delta))
        return fail(QStringLiteral("受限板图、修订或整数偏移无效。"));
    if (const auto reason = TrackCreationPolicy::saveRejection(*m_original,*m_current); !reason.isEmpty()) return fail(reason);
    const auto block = LegacyPcbReader::parse(bytes);
    if (!block.succeeded()) return fail(block.error);
    if (const auto reason = TrackCreationPolicy::sourceRejection(*block.document); !reason.isEmpty()) return fail(reason);
    const auto count = block.document->tracks.size();
    if (!count || !m_nextTrackSequence || quint64(count-1) > std::numeric_limits<quint64>::max()-m_nextTrackSequence)
        return fail(QStringLiteral("走线块为空或会话序号不足。"));
    if (const auto reason = TrackCreationPolicy::capacityRejection(*m_current,count); !reason.isEmpty()) return fail(reason);
    BlockAddition addition{m_current->tracks.size(),{}};
    addition.tracks.reserve(count);
    for (const auto& t : block.document->tracks) {
        Track created{t.start+delta,t.end+delta,t.width,t.layer,{}, {},TrackIdentity::created(m_nextTrackSequence+quint64(addition.tracks.size()))};
        if (!validEndpoints(created) || created.start == created.end) return fail(QStringLiteral("块中存在偏移后越界或零长走线。"));
        addition.tracks.append(created);
    }
    if (!record(std::move(addition),error)) return false;
    m_nextTrackSequence += quint64(count);
    return true;
}

bool BoardEditSession::BlockAddition::replay(const QList<Track>& current, QList<Track>& next, bool forward) const {
    if (tracks.isEmpty() || current.size() != (forward ? originalCount : originalCount+tracks.size())) return false;
    if (originalCount) {
        const auto prior = current.at(originalCount-1).identity;
        if (prior.kind == TrackIdentity::Kind::Created && prior.value >= tracks.first().identity.value) return false;
    }
    if (forward) next.append(tracks);
    else {
        for (qsizetype i = 0; i < tracks.size(); ++i) if (!sameTrack(current.at(originalCount+i),tracks.at(i))) return false;
        next.resize(originalCount);
    }
    return true;
}

bool BoardEditSession::PolylineAddition::replay(const QList<Track>& current, QList<Track>& next, bool forward) const {
    const auto count = points.size() - 1;
    if (current.size() != (forward ? originalCount : originalCount + count)) return false;
    if (originalCount) {
        const auto last = current[originalCount - 1].identity;
        if (last.kind == TrackIdentity::Kind::Created && last.value >= firstSequence) return false;
    }
    if (forward) next.reserve(originalCount + count);
    for (qsizetype i = 0; i < count; ++i) {
        const Track segment{points[i], points[i+1], TrackCreationPolicy::widthMil, layer, {}, {},
                            TrackIdentity::created(firstSequence + quint64(i))};
        if (forward) next.append(segment);
        else if (!sameTrack(current[originalCount + i], segment)) return false;
    }
    if (!forward) next.resize(originalCount);
    return true;
}

bool BoardEditSession::apply(const HistoryEntry& entry, HistoryAction action, QString* error) {
    if (!m_current) return false;
    const bool forward = action != HistoryAction::Undo;
    if (const auto* edit=std::get_if<RecordEdit>(&entry)) return replayRecord(*edit,forward,error);
    if (hasRecordEdits()) {
        if (error) *error=QStringLiteral("请另存重开图元增删，或先撤销全部增删。");
        return false;
    }
    const auto* component = std::get_if<ComponentMove>(&entry);
    if (const auto* via=std::get_if<ViaEdit>(&entry)) {
        if (m_viaEdits!=m_history.position() || via->index<0 || via->index>=m_current->vias.size()) return false;
        const auto& expected=forward ? via->before : via->after;
        const auto& actual=m_current->vias.at(via->index);
        if (actual.source.line!=expected.source.line || actual.source.component!=expected.source.component
            || actual.source.byteOffset!=expected.source.byteOffset || actual.center!=expected.center
            || actual.diameter!=expected.diameter || actual.drill!=expected.drill) return false;
        auto next=std::make_shared<BoardDocument>(*m_current);
        next->vias[via->index]=forward ? via->after : via->before;
        const auto check=LegacyPcbWriter::prepareFields(*m_original,*next,LegacyPcbWriter::Fields::Via);
        if (!check.succeeded()) { if (error) *error=check.error; return false; }
        if (forward) ++m_viaEdits; else --m_viaEdits;
        next->workingRevision=++m_revision;
        m_current=std::move(next);
        return true;
    }
    if (m_viaEdits) return false;
    if (const auto* width=std::get_if<WidthEdit>(&entry)) {
        if (m_widthEdits!=m_history.position() || width->index<0 || width->index>=m_current->tracks.size()) return false;
        auto after=width->before;
        after.width=width->width;
        if (!sameTrack(m_current->tracks.at(width->index),forward ? width->before : after)) return false;
        auto next=std::make_shared<BoardDocument>(*m_current);
        next->tracks[width->index]=forward ? after : width->before;
        const auto check=LegacyPcbWriter::prepareFields(*m_original,*next,LegacyPcbWriter::Fields::Width);
        if (!check.succeeded()) { if (error) *error=check.error; return false; }
        if (forward) ++m_widthEdits; else --m_widthEdits;
        next->workingRevision=++m_revision;
        m_current=std::move(next);
        return true;
    }
    if (m_widthEdits) {
        if (error) *error=QStringLiteral("请先另存并重开线宽修改，或撤销全部线宽修改。");
        return false;
    }
    if (const auto* pad=std::get_if<PadEdit>(&entry)) {
        if (m_padEdits!=m_history.position() || pad->index<0 || pad->index>=m_current->pads.size()) return false;
        const auto& expected=forward ? pad->before : pad->after;
        const auto& actual=m_current->pads[pad->index];
        if (actual.source.line!=expected.source.line || actual.center!=expected.center || actual.width!=expected.width
            || actual.height!=expected.height || actual.name!=expected.name || actual.layer!=expected.layer
            || actual.drill!=expected.drill || actual.shape!=expected.shape || actual.planeFlags!=expected.planeFlags
            || actual.source.component!=expected.source.component || actual.source.byteOffset!=expected.source.byteOffset) return false;
        auto next=std::make_shared<BoardDocument>(*m_current);
        next->pads[pad->index]=forward ? pad->after : pad->before;
        const auto checked=LegacyPcbWriter::prepareFields(*m_original,*next,LegacyPcbWriter::Fields::Pad);
        if (!checked.succeeded()) { if (error) *error=checked.error; return false; }
        if (forward) ++m_padEdits; else --m_padEdits;
        next->workingRevision=++m_revision;
        m_current=std::move(next);
        return true;
    }
    if (m_padEdits) return false;
    const auto* silk=std::get_if<SilkEdit>(&entry);
    const auto* arc=std::get_if<ArcEdit>(&entry);
    const auto* fill=std::get_if<FillEdit>(&entry);
    if (silk || arc || fill) {
        if (m_silkEdits!=m_history.position()) return false;
        auto next=std::make_shared<BoardDocument>(*m_current);
        const auto replay=[&](auto& items,const auto& step) {
            if (step.index<0 || step.index>=items.size() || !sameSilk(items.at(step.index),forward ? step.before : step.after)) return false;
            items[step.index]=forward ? step.after : step.before;
            return true;
        };
        if (silk ? !replay(next->texts,*silk) : arc ? !replay(next->arcs,*arc) : !replay(next->fills,*fill)) return false;
        const auto checked=LegacyPcbWriter::prepareFields(*m_original,*next,LegacyPcbWriter::Fields::Silk);
        if (!checked.succeeded()) { if (error) *error=checked.error; return false; }
        if (forward) ++m_silkEdits; else --m_silkEdits;
        next->workingRevision=++m_revision;
        m_current=std::move(next);
        return true;
    }
    if (m_silkEdits) {
        if (error) *error=QStringLiteral("请先另存并重开丝印修改，或撤销全部丝印修改。");
        return false;
    }
    auto publish = [&](std::shared_ptr<BoardDocument> next) {
        auto turns = m_componentTurns;
        if (component && component->quarterTurns) {
            if (turns.isEmpty()) turns.fill(0, next->components.size());
            auto& angle = turns[component->index];
            angle = (angle + component->turns(forward)) % 4;
        }
        // 混合历史的每个新状态都必须能完整重读。回放仅重建已经核实过的状态。
        if (action == HistoryAction::Commit && (component || m_componentMoves)) {
            const auto check = LegacyPcbWriter::prepareComponentState(*m_original, *next, turns);
            if (!check.succeeded()) {
                if (error) *error = check.error;
                return false;
            }
        }
        qsizetype deleted=0;
        bool plainSignalRestore=false;
        if (const auto* block=std::get_if<BlockEdit>(&entry)) {
            if (block->action==BlockAction::Delete) deleted=qsizetype(block->targets.size());
            if (block->action==BlockAction::Restore) {
                deleted=-qsizetype(block->targets.size());
                // 全为信号线只决定能否接续记录编辑，不是跳过混合层恢复校验的条件。
                plainSignalRestore=m_framedInput && std::all_of(block->targets.begin(),block->targets.end(),[](const auto& item) {
                    return signalLayer(item.before.layer);
                });
                if (action==HistoryAction::Commit) {
                    QSet<qsizetype> lines;
                    for (const auto& item : block->targets) lines.insert(item.before.source.line);
                    const auto rejection=restoreRejection(*next,lines);
                    if (!rejection.isEmpty()) { if (error) *error=rejection; return false; }
                    auto edits=trackEdits();
                    if (m_simpleSource.value_or(false)) edits.m_snapshot=next;
                    const bool created=next->tracks.last().identity.kind==TrackIdentity::Kind::Created;
                    if (created) {
                        const auto reason=TrackCreationPolicy::saveRejection(*m_original,*next);
                        if (!reason.isEmpty()) { if (error) *error=reason; return false; }
                    }
                    const auto check=created ? LegacyPcbWriter::prepareWithCreated(*m_original,*next,TrackCreationPolicy::encoding(),edits)
                                             : LegacyPcbWriter::prepare(*m_original,*next,edits);
                    if (!check.succeeded()) { if (error) *error=check.error; return false; }
                }
            }
        } else if (const auto* single=std::get_if<Operation>(&entry); single && single->before && !single->after) deleted=1;
        m_deletedTracks+=forward ? deleted : -deleted;
        m_deletedItems+=forward ? deleted : -deleted;
        if (const auto* single=std::get_if<Operation>(&entry); plainSignalRestore || (single && single->plainSignal)) {
            if (forward) ++m_plainTracks; else --m_plainTracks;
        }
        if (component) {
            m_componentTurns = std::move(turns);
            if (forward) ++m_componentMoves;
            else --m_componentMoves;
        }
        next->workingRevision = ++m_revision;
        m_current = std::move(next);
        return true;
    };
    if (!std::holds_alternative<Operation>(entry)) {
        auto next = std::make_shared<BoardDocument>(*m_current);
        if (component) {
            if (!component->replay(*next, forward)) {
                if (error) *error = QStringLiteral("元件来源不符或变换后几何无效。");
                return false;
            }
        } else if (const auto* block = std::get_if<BlockEdit>(&entry)) {
            if (!block->replay(m_current->tracks, next->tracks, forward)) return false;
        } else if (const auto* addition = std::get_if<BlockAddition>(&entry)) {
            if (!addition->replay(m_current->tracks,next->tracks,forward)) return false;
        } else if (!std::get<PolylineAddition>(entry).replay(m_current->tracks, next->tracks, forward)) {
            return false;
        }
        return publish(std::move(next));
    }
    const auto& operation = std::get<Operation>(entry);
    if (!operation.before && !operation.after) return false;
    if (operation.before && operation.after && operation.before->identity != operation.after->identity) return false;
    const auto& expected = forward ? operation.before : operation.after;
    const auto& replacement = forward ? operation.after : operation.before;
    const auto index = operation.index;
    if (index < 0 || index > m_current->tracks.size()) return false;
    if (expected) {
        if (index == m_current->tracks.size() || !expected->identity.valid()
            || !sameTrack(m_current->tracks[index], *expected)) return false;
    } else {
        // 撤销删除或重做新增时也核对身份，不能在当前位置插入重复记录。
        if (!replacement || !replacement->identity.valid()
            || std::any_of(m_current->tracks.cbegin(), m_current->tracks.cend(), [&](const Track& track) {
                return track.identity == replacement->identity;
            })) return false;
    }
    auto next = std::make_shared<BoardDocument>(*m_current);
    if (operation.splitSequence) {
        if (!operation.before || !operation.after) return false;
        const auto& original = *operation.before;
        const Track tail{operation.after->end, original.end, original.width, original.layer, {}, {},
                         TrackIdentity::created(operation.splitSequence)};
        if (forward) {
            // 所有 Created 都按序号递增，撤销之后重做也必须满足这一顺序。
            const auto last = m_current->tracks.constLast().identity;
            if (last.kind == TrackIdentity::Kind::Created && last.value >= operation.splitSequence) return false;
            next->tracks.append(tail);
        } else {
            if (index >= m_current->tracks.size() - 1 || !sameTrack(m_current->tracks.constLast(), tail)) return false;
            next->tracks.removeLast();
        }
    }
    if (expected && replacement) next->tracks[index] = *replacement;
    else if (expected) next->tracks.removeAt(index);
    else next->tracks.insert(index, *replacement);
    return publish(std::move(next));
}

bool BoardEditSession::undo() {
    return m_history.undo([&](const HistoryEntry& step) { return apply(step,HistoryAction::Undo); });
}
bool BoardEditSession::redo() {
    return m_history.redo([&](const HistoryEntry& step) { return apply(step,HistoryAction::Redo); });
}

}

#include "application/BoardAutomation.h"
#include "application/BoardBorder.h"
#include "application/ComponentMovePreflight.h"
#include "application/StudioPlacement.h"
#include "geometry/StudioDrc.h"
#include "geometry/StudioRouter.h"
#include "io/LegacyPcbReader.h"
#include "io/LegacyPcbWriter.h"

namespace pt {
BoardAutomation::BoardAutomation(const BoardEditSession& session,std::shared_ptr<const Netlist> network)
    : m_opening(session.document()),m_network(std::move(network)) {
    if (!session.canEditRecords(session.revision()) || !m_network || !session.componentNetworkMatches(m_network.get())) return;
    m_digest=m_network->sha256;
    if (session.hasRecordEdits()) m_base=LegacyPcbReader::parse(session.m_recordBytes,m_opening->filePath).document;
    else if (LegacyPcbWriter::prepare(*session.original(),*m_opening).succeeded()) m_base=session.original();
}

QString BoardAutomation::project(BoardBorder& frame,StudioSession& studio) const {
    if (!m_base || !m_network || m_network->sourceBytes.size()>1024*1024 || m_network->sha256!=m_digest
        || !ComponentMovePreflight::frozenNetwork(*m_network,*m_base))
        return QStringLiteral("需要可编辑的记录历史和匹配的冻结外部 NET（最多 1 MiB）。");
    const auto& board=*m_base;
    if (board.components.size()<2 || board.components.size()>64 || board.primitiveCount()>2048 || !frame.collect(board))
        return QStringLiteral("需要单环直线板框、2–64 个元件和不超过 2048 个图元。");
    const auto mapping=mapNetlist(*m_network,&board);
    if (!mapping.diagnostics.isEmpty() || mapping.missing || mapping.ambiguous || mapping.duplicates || mapping.conflicting
        || mapping.resolved!=board.pads.size() || mapping.resolved>512 || m_network->nets.isEmpty())
        return QStringLiteral("外部 NET 必须唯一覆盖所有引脚，最多 512 个节点。");
    if (!board.vias.isEmpty() || !board.texts.isEmpty()) return QStringLiteral("不支持过孔、文字或可见标签。");
    for (const auto& p : board.pads) if (p.source.component<0 || p.planeFlags) return QStringLiteral("不支持自由焊盘或平面标志。");
    for (const auto& f : board.fills) if (f.source.component<0) return QStringLiteral("不支持自由填充或禁布区。");
    for (const auto& a : board.arcs) if (a.source.component<0) return QStringLiteral("不支持自由圆弧。");
    for (const auto& t : board.tracks) {
        if (t.source.component>=0) continue;
        if (t.layer==11 && t.extra.value_or(0)==0) continue;
        if (!signalLayer(t.layer) || t.extra) return QStringLiteral("仅支持普通板框和六字段信号线。");
        frame.shape.tracks.append({t.start.toPoint()-frame.origin,t.end.toPoint()-frame.origin,quint64(frame.shape.tracks.size()+1),t.width,t.layer});
    }
    // 只在求解副本中归零板框、整理记录顺序；旧板输出从不取用该副本的编码。
    auto normalized=board;
    normalized.workingRevision=m_opening->workingRevision;
    if (!frame.origin.isNull()) for (qsizetype i=0;i<board.components.size();++i)
        if (!transformComponentGeometry(normalized,i,-frame.origin,0)) return QStringLiteral("元件坐标转换失败。");
    const auto translated=LegacyPcbWriter::prepareComponentState(board,normalized);
    if (!translated.succeeded()) return translated.error;
    const auto layout=LegacyPcbReader::parseWithLayout(translated.bytes);
    if (!layout.succeeded()) return layout.error;
    auto bytes=frame.shape.encode();
    if (bytes.isEmpty()) return frame.shape.validate();
    QByteArray parts;
    for (const auto& block : layout.layout.topLevelRecords) if (block.tag=="COMP")
        parts+=translated.bytes.mid(block.beginOffset,block.endOffset-block.beginOffset);
    parts.replace("\r\n","\n").replace("\n","\r\n");
    bytes.insert(bytes.lastIndexOf("ENDPCB\r\n"),parts);
    if (!studio.load(bytes,{}) || studio.document().parts.size()!=board.components.size())
        return QStringLiteral("元件不能无损投影到独立画板，请检查封装、隐藏标签及引脚锚点。");
    const auto drc=checkDesign(board,m_network.get());
    if (drc.unresolved || drc.violations!=drc.separatedNets) return QStringLiteral("原板除待布连接外仍有违规或未判定项，请先执行全板检查。");
    return {};
}

BoardAutomation BoardAutomation::place(const QSet<QString>& locked,int grid,int gap) const {
    auto result=*this;
    result.m_preview.reset();
    const auto fail=[&](const QString& reason) { result.m_report=reason; return result; };
    BoardBorder frame;
    StudioSession studio;
    if (const auto reason=project(frame,studio); !reason.isEmpty()) return fail(reason);
    if (grid<1 || gap<10) return fail(QStringLiteral("搜索网格须为正，外框间距至少 10 mil。"));
    qsizetype count=0;
    for (const auto& part : studio.document().parts)
        if (locked.contains(part.designator()) && studio.setPartLocked(part.number,true)) ++count;
    if (count!=locked.size()) return fail(QStringLiteral("锁定位号与板图不符。"));
    const auto plan=optimizePlacement(studio,*m_network,gap,grid);
    if (!plan.preview) return fail(plan.error);
    auto candidate=*m_base;
    candidate.workingRevision=m_opening->workingRevision;
    QStringList changes;
    for (qsizetype i=0;i<plan.targets.size();++i) {
        const auto& part=m_base->components.at(i);
        const auto start=part.origin.toPoint(),end=plan.targets.at(i)+frame.origin;
        if (start==end) continue;
        if (locked.contains(part.designator) || !transformComponentGeometry(candidate,i,end-start,0))
            return fail(QStringLiteral("锁定或坐标复核失败：")+part.designator);
        changes<<QStringLiteral("%1：(%2, %3) → (%4, %5)").arg(part.designator).arg(start.x()).arg(start.y()).arg(end.x()).arg(end.y());
    }
    const auto output=LegacyPcbWriter::prepareComponentState(*m_base,candidate);
    if (!output.succeeded()) return fail(output.error);
    const auto read=LegacyPcbReader::parse(output.bytes,m_base->filePath);
    if (!read.succeeded() || output.bytes.size()>2*1024*1024) return fail(QStringLiteral("候选重读失败或超过 2 MiB。"));
    const auto impact=compareLayoutCopper(*m_base,*read.document,*m_network);
    if (!impact.error.isEmpty() || impact.declaredPads!=candidate.pads.size() || impact.uncertainPairs || impact.existingCrossNet
        || impact.addedCrossNet || impact.removedCrossNet || impact.lostSameNet || impact.gainedSameNet)
        return fail(QStringLiteral("无法确认所有引脚的连接保持不变。"));
    const auto drc=checkDesign(*read.document,m_network.get());
    if (drc.unresolved || drc.violations!=drc.separatedNets) return fail(QStringLiteral("候选存在其他违规或未判定项。"));
    result.m_report=QStringLiteral("估算半周长 %1 → %2 mil；移动 %3 件，锁定 %4 件，仍分离 %5 网。\n")
        .arg(plan.beforeMil).arg(plan.afterMil).arg(changes.size()).arg(count).arg(drc.separatedNets)+changes.join('\n');
    if (!plan.protectedParts.isEmpty()) result.m_report+=QStringLiteral("\n接触保护：")+plan.protectedParts.join(QStringLiteral("、"));
    result.m_preview=read.document;
    return result;
}

BoardAutomation BoardAutomation::route(const QList<int>& layers,int grid,int width) const {
    auto result=*this;
    result.m_preview.reset();
    const auto fail=[&](const QString& reason) { result.m_report=reason; return result; };
    BoardBorder frame;
    StudioSession studio;
    if (const auto reason=project(frame,studio); !reason.isEmpty()) return fail(reason);
    RouterOptions options;
    options.layers=layers;
    options.width=width;
    options.step=grid;
    options.passes=routingPasses();
    options.processPreRoutes=true;
    const auto plan=routeStudio(studio,*m_network,options);
    if (!plan.preview) return fail(plan.error);
    const auto count=plan.tracks.size()+plan.vias.size();
    if (!count || !plan.removedRows.isEmpty() || count+m_base->primitiveCount()>2048)
        return fail(QStringLiteral("只允许追加线路且结果不超过 2048 个图元。"));
    const auto source=LegacyPcbReader::parseWithLayout(m_base->sourceBytes);
    if (!source.succeeded() || source.layout.insertion.kind!=LegacyPcbInsertionKind::BeforeEndPcb)
        return fail(QStringLiteral("找不到可安全追加的板尾。"));
    QByteArray addition;
    const auto point=[&](QPoint p) {
        p+=frame.origin;
        return QByteArray::number(p.x())+' '+QByteArray::number(p.y());
    };
    for (const auto& t : plan.tracks) {
        if (t.width!=width || !layers.contains(t.layer)) return fail(QStringLiteral("自动布线层或宽度与预期不符。"));
        addition+="FT\r\n"+point(t.start)+' '+point(t.end)+' '+QByteArray::number(width)+' '+QByteArray::number(t.layer)+"\r\n";
    }
    for (const auto& v : plan.vias)
        addition+="FV\r\n"+point(v.center)+' '+QByteArray::number(v.diameter)+' '+QByteArray::number(v.drill)+"\r\n";
    auto bytes=m_base->sourceBytes;
    bytes.insert(source.layout.endPcbOffset,addition);
    const auto read=LegacyPcbReader::parseWithLayout(bytes,m_base->filePath);
    if (bytes.size()>2*1024*1024 || !read.succeeded() || read.layout.topLevelRecords.size()!=source.layout.topLevelRecords.size()+count
        || read.document->tracks.size()!=m_base->tracks.size()+plan.tracks.size() || read.document->vias.size()!=plan.vias.size())
        return fail(QStringLiteral("追加线路重读不符或超过 2 MiB。"));
    for (qsizetype i=0;i<plan.tracks.size();++i) {
        const auto& actual=read.document->tracks.at(m_base->tracks.size()+i);
        const auto& target=plan.tracks.at(i);
        if (actual.start!=target.start+frame.origin || actual.end!=target.end+frame.origin || actual.width!=target.width
            || actual.layer!=target.layer || actual.extra || actual.source.component>=0) return fail(QStringLiteral("走线重读不符。"));
    }
    for (qsizetype i=0;i<plan.vias.size();++i) {
        const auto& actual=read.document->vias.at(i);
        const auto& target=plan.vias.at(i);
        if (actual.center!=target.center+frame.origin || actual.diameter!=target.diameter || actual.drill!=target.drill
            || actual.source.component>=0) return fail(QStringLiteral("过孔重读不符。"));
    }
    const auto drc=checkDesign(*read.document,m_network.get());
    if (drc.unresolved || drc.violations) return fail(QStringLiteral("候选仍有违规、断线或未判定项，整批未提交。\n")+drc.text());
    result.m_report=QStringLiteral("已连接 %1 条，新增 %2 段、%3 孔。默认 DRC 无违规或未判定项，不作生产放行。\n")
        .arg(plan.connections).arg(plan.tracks.size()).arg(plan.vias.size())+plan.passReport.join('\n');
    result.m_preview=read.document;
    return result;
}

bool BoardAutomation::apply(BoardEditSession& session,const std::shared_ptr<const Netlist>& network,QString* error) const {
    if (!m_preview || !m_base || session.document()!=m_opening || !session.canEditRecords(m_opening->workingRevision)
        || network!=m_network || !network || network->sha256!=m_digest || !ComponentMovePreflight::frozenNetwork(*network,*m_base)) {
        if (error) *error=QStringLiteral("板图、网表或预览已失效。请重新计算。");
        return false;
    }
    const auto& before=m_base->sourceBytes;
    const auto& after=m_preview->sourceBytes;
    qsizetype first=0,last=0;
    const auto length=qMin(before.size(),after.size());
    while (first<length && before.at(first)==after.at(first)) ++first;
    while (last<length-first && before.at(before.size()-1-last)==after.at(after.size()-1-last)) ++last;
    return session.record(BoardEditSession::RecordEdit{first,before.mid(first,before.size()-first-last),
        after.mid(first,after.size()-first-last),m_base->sha256,m_preview->sha256,m_digest},error);
}
}

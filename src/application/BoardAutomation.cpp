#include "application/BoardAutomation.h"
#include "application/BoardBorder.h"
#include "application/ComponentMovePreflight.h"
#include "application/StudioPlacement.h"
#include "geometry/StudioDrc.h"
#include "geometry/StudioRouter.h"
#include "io/LegacyPcbReader.h"
#include "io/LegacyPcbWriter.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace pt {
namespace {
bool preservesConnections(const BoardDocument& before,const BoardDocument& after,const Netlist& net) {
    const auto impact=compareLayoutCopper(before,after,net);
    return impact.error.isEmpty() && impact.declaredPads==after.pads.size() && !impact.uncertainPairs && !impact.existingCrossNet
        && !impact.addedCrossNet && !impact.removedCrossNet && !impact.lostSameNet && !impact.gainedSameNet;
}
}

BoardAutomation::BoardAutomation(const BoardEditSession& session,std::shared_ptr<const Netlist> network)
    : m_opening(session.document()),m_network(std::move(network)) {
    if (!session.canEditRecords(session.revision()) || !m_network || !session.componentNetworkMatches(m_network.get())) return;
    m_digest=m_network->sha256;
    // 公开工作快照保留冻结原件元数据；已有记录事务必须先按当前字节、几何及记录身份对照。
    const auto bytes=session.hasRecordEdits()
        ? LegacyPcbWriter::prepareRecords(session,session.revision(),m_network.get()).bytes : session.recordInput();
    m_base=LegacyPcbReader::parse(bytes,m_opening->filePath).document;
}

PadPairController BoardAutomation::manualPair() const {
    // 控制器仍绑定真实工作快照；业务重核使用独立重读的当前记录，不将缓存换成授权。
    return PadPairController::prepare(m_base ? m_opening : nullptr,m_network);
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
    const auto silk=[](int layer) { return layer==7 || layer==8; };
    for (const auto& p : board.pads) if (p.source.component<0 || p.planeFlags) return QStringLiteral("不支持自由焊盘或平面标志。");
    for (const auto& t : board.tracks) {
        if (t.source.component>=0) continue;
        if (t.layer==11 && t.extra.value_or(0)==0) continue;
        if (!artworkLayer(t.layer) || t.extra) return QStringLiteral("仅支持普通板框和六字段信号线或丝印线。");
        frame.shape.tracks.append({t.start.toPoint()-frame.origin,t.end.toPoint()-frame.origin,quint64(frame.shape.tracks.size()+1),t.width,t.layer});
    }
    for (const auto& v : board.vias) {
        if (v.source.component>=0 || v.drill<12 || v.diameter>400 || v.diameter-v.drill<10)
            return QStringLiteral("仅支持外径不超过 400 mil、孔径至少 12 mil、单侧孔环至少 5 mil 的自由过孔。");
        frame.shape.holes.append({v.center.toPoint()-frame.origin,v.diameter,v.drill,true,quint64(frame.shape.itemCount()+1)});
    }
    for (const auto& f : board.fills) if (f.source.component<0) {
        if (!silk(f.layer) && f.layer!=12) return QStringLiteral("仅支持自由丝印填充和第 12 层矩形禁布区。");
        if (f.layer==12 && (!f.rectangle.isValid() || frame.shape.edgeClearance(f.rectangle.translated(-frame.origin))<=0))
            return QStringLiteral("矩形禁布区必须有正面积并位于单环板框内部。");
        frame.shape.zones.append({f.rectangle.topLeft().toPoint()-frame.origin,f.rectangle.bottomRight().toPoint()-frame.origin,
                                  f.layer,quint64(frame.shape.itemCount()+1)});
    }
    for (const auto& a : board.arcs) if (a.source.component<0) {
        if (!silk(a.layer)) return QStringLiteral("仅支持自由丝印圆弧。");
        frame.shape.arcs.append({a.center.toPoint()-frame.origin,a.radius,a.quadrants,a.width,a.layer,quint64(frame.shape.itemCount()+1)});
    }
    for (const auto& text : board.texts) {
        if (text.source.component>=0 || !silk(text.layer)) return QStringLiteral("仅支持自由丝印文字，不支持可见元件标签。");
        frame.shape.texts.append({text.position.toPoint()-frame.origin,text.value,text.height,text.direction,text.stroke,text.layer,
                                  text.mirrored,quint64(frame.shape.itemCount()+1)});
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
    const auto skeleton=LegacyPcbReader::parseWithLayout(bytes);
    if (!skeleton.succeeded()) return skeleton.error;
    auto insertion=skeleton.layout.endPcbOffset;
    for (const auto& record : skeleton.layout.topLevelRecords) {
        if (record.tag=="FA" || record.tag=="FF" || record.tag=="FS") { insertion=record.beginOffset; break; }
    }
    bytes.insert(insertion,parts);
    if (!studio.load(bytes,{}) || studio.document().parts.size()!=board.components.size())
        return QStringLiteral("元件不能无损投影到独立画板，请检查封装、隐藏标签及引脚锚点。");
    const auto drc=checkDesign(board,m_network.get());
    if (drc.unresolved || drc.violations!=drc.separatedNets) return QStringLiteral("原板除待布连接外仍有违规或未判定项，请先执行全板检查。");
    return {};
}

BoardAutomation BoardAutomation::newPlan() const {
    auto result=*this;
    result.m_preview.reset();
    result.m_manual.reset();
    result.m_stubs.clear();
    result.m_protectedStubs.clear();
    result.m_vias.clear();
    result.m_loopLines.clear();
    result.m_loopChoices.clear();
    result.m_reviewedLoop.reset();
    result.m_report.clear();
    return result;
}

BoardAutomation BoardAutomation::movePart(qsizetype index,QPoint target,int turns) const {
    auto result=newPlan();
    const auto fail=[&](const QString& reason) { result.m_preview.reset(); result.m_report=reason; return result; };
    BoardBorder frame;
    StudioSession studio;
    if (const auto reason=project(frame,studio); !reason.isEmpty()) return fail(reason);
    const auto parts=studio.document().parts;
    if (index<0 || index>=parts.size() || turns<0 || turns>3 || target.x() < -1000000 || target.x()>1000000
        || target.y() < -1000000 || target.y()>1000000) return fail(QStringLiteral("目标元件、坐标或转角无效。"));
    const auto& part=parts.at(index);
    const auto& original=m_base->components.at(index);
    if (turns && !part.definition) return fail(QStringLiteral("内置 AXIAL300 的标签方向固定，旧板混合编辑仅支持平移。"));
    QList<QPoint> targets;
    QList<int> angles;
    for (const auto& p : parts) { targets.append(p.origin); angles.append(p.turns); }
    targets[index]=target-frame.origin;
    angles[index]=(part.turns+turns)%4;
    QString reason;
    if (!studio.repositionParts(studio.revision(),targets,10,&reason,angles)) return fail(reason);
    auto candidate=*m_base;
    candidate.workingRevision=m_opening->workingRevision;
    if (!transformComponentGeometry(candidate,index,target-original.origin.toPoint(),turns))
        return fail(QStringLiteral("元件目标坐标无法安全变换。"));
    QList<int> rotation(parts.size(),0);
    rotation[index]=turns;
    result=verifyPlacement(candidate,rotation);
    if (!result.preview()) return result;
    const auto check=studio.snapshot();
    if (!check || check->pads.size()!=result.preview()->pads.size()) return fail(QStringLiteral("候选引脚数不一致。"));
    for (qsizetype i=0;i<check->pads.size();++i) {
        const auto& a=check->pads.at(i);
        const auto& b=result.preview()->pads.at(i);
        if (a.center+frame.origin!=b.center || a.width!=b.width || a.height!=b.height || a.name!=b.name
            || a.source.component!=b.source.component || a.layer!=b.layer) {
            return fail(QStringLiteral("元件转角或引脚归属与目标不符。"));
        }
    }
    result.m_report=QStringLiteral("%1 → (%2, %3) mil，逆时针 %4°。已核对 %5 个引脚及连接，未提交。")
        .arg(original.designator).arg(target.x()).arg(target.y()).arg(turns*90).arg(check->pads.size());
    return result;
}

BoardAutomation BoardAutomation::place(const QSet<QString>& locked,int grid,int gap) const {
    auto result=newPlan();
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
    int separated=0;
    result=verifyPlacement(candidate,{},&separated);
    if (!result.preview()) return result;
    result.m_report=QStringLiteral("估算半周长 %1 → %2 mil；移动 %3 件，锁定 %4 件，仍分离 %5 网。\n")
        .arg(plan.beforeMil).arg(plan.afterMil).arg(changes.size()).arg(count).arg(separated)+changes.join('\n');
    if (!plan.protectedParts.isEmpty()) result.m_report+=QStringLiteral("\n接触保护：")+plan.protectedParts.join(QStringLiteral("、"));
    return result;
}

BoardAutomation BoardAutomation::verifyPlacement(const BoardDocument& candidate,const QList<int>& rotation,int* separated) const {
    auto result=newPlan();
    const auto fail=[&](const QString& reason) { result.m_report=reason; return result; };
    const auto output=LegacyPcbWriter::prepareComponentState(*m_base,candidate,rotation);
    if (!output.succeeded()) return fail(output.error);
    const auto read=LegacyPcbReader::parse(output.bytes,m_base->filePath);
    if (!read.succeeded() || output.bytes.size()>2*1024*1024) return fail(QStringLiteral("候选重读失败或超过 2 MiB。"));
    if (!preservesConnections(*m_base,*read.document,*m_network))
        return fail(QStringLiteral("无法确认所有引脚的连接保持不变。"));
    const auto drc=checkDesign(*read.document,m_network.get());
    if (drc.unresolved || drc.violations!=drc.separatedNets) return fail(QStringLiteral("候选存在其他违规或未判定项。"));
    if (separated) *separated=drc.separatedNets;
    result.m_preview=read.document;
    return result;
}

BoardAutomation BoardAutomation::reroute(const QList<int>& layers,int grid,int width,qsizetype net,const BoardRoutingRules& rules) const {
    auto result=newPlan();
    const auto fail=[&](const QString& why) { result.m_report=why; return result; };
    BoardBorder frame;
    StudioSession studio;
    if (const auto reason=project(frame,studio); !reason.isEmpty()) return fail(reason);
    if (net<0 || net>=m_network->nets.size()) return fail(QStringLiteral("重布须指定一个网络。"));
    const auto removal=previewNetRemoval(studio,*m_network,net);
    if (!removal.preview) return fail(removal.error);
    const auto owners=copperOwnership(*m_base,*m_network);
    if (!owners.error.isEmpty()) return fail(owners.error);
    QSet<qsizetype> rows;
    QMap<qsizetype,QByteArray> erase;
    qsizetype freeTrack=0;
    for (qsizetype i=0;i<m_base->tracks.size();++i) {
        const auto& line=m_base->tracks.at(i);
        if (line.source.component>=0 || line.layer==11) continue;
        if (owners.owner({PrimitiveKind::Track,i})==net) {
            if (!signalLayer(line.layer) || line.extra) return fail(QStringLiteral("不支持拆除特殊走线。"));
            rows.insert(freeTrack);
            erase.insert(line.source.line,"FT");
        }
        ++freeTrack;
    }
    for (qsizetype i=0;i<m_base->vias.size();++i) if (owners.owner({PrimitiveKind::Via,i})==net) {
        rows.insert(freeTrack+i);
        erase.insert(m_base->vias.at(i).source.line,"FV");
    }
    if (rows.isEmpty() || rows.size()!=erase.size() || rows.size()!=removal.removedRows.size()
        || rows!=QSet<qsizetype>(removal.removedRows.cbegin(),removal.removedRows.cend()))
        return fail(QStringLiteral("原板与求解副本的拆线范围不符。"));
    const auto stripped=LegacyPcbWriter::prepareRoutingPatch(*m_base,erase);
    if (!stripped.succeeded()) return fail(stripped.error);
    auto trial=result;
    trial.m_base=stripped.document;
    const auto next=trial.route(layers,grid,width,net,{},rules);
    if (!next.preview()) return fail(QStringLiteral("未替换原线路：")+next.report());
    const auto after=copperOwnership(*next.preview(),*m_network);
    if (!after.error.isEmpty()) return fail(after.error);
    for (auto i=0;i<m_base->pads.size();++i) {
        const PrimitiveId pin{PrimitiveKind::Pad,i};
        if (owners.owner(pin)!=after.owner(pin)) return fail(QStringLiteral("重布改变了引脚归属。"));
    }
    if (next.preview()->sourceBytes==m_base->sourceBytes) return fail(QStringLiteral("重布与当前记录完全一致，无需替换。"));
    result.m_report=QStringLiteral("将拆除 %1 段、%2 孔并替换所选网络线路。\n")
        .arg(rows.size()-removal.removedVias).arg(removal.removedVias)+next.report();
    result.m_preview=next.preview();
    return result;
}

QString BoardLoopLine::description() const {
    return QStringLiteral("第 %1 行：%2，第 %3 层 (%4, %5) → (%6, %7)，线宽 %8 mil，长 %9 mil")
        .arg(line).arg(breaksLoop ? QStringLiteral("断环") : QStringLiteral("断环后悬空"))
        .arg(layer).arg(segment.x1()).arg(segment.y1()).arg(segment.x2()).arg(segment.y2())
        .arg(width).arg(segment.length(),0,'f',1);
}

bool BoardLoopLine::operator==(const BoardLoopLine& other) const {
    return line==other.line && segment==other.segment && layer==other.layer && width==other.width && breaksLoop==other.breaksLoop;
}

bool BoardLoopChoice::protects(const BoardLoopPath& path) const {
    return std::any_of(path.lines.cbegin(),path.lines.cend(),[&](const auto& item){ return keepLines.contains(item.line); });
}

QString BoardLoopChoice::protectionText() const {
    if (keepLines.isEmpty()) return {};
    auto sorted=keepLines.values();
    std::sort(sorted.begin(),sorted.end());
    QStringList numbers;
    for (auto line : sorted) numbers<<QString::number(line);
    return QStringLiteral("保留第 %1 行及所在路径").arg(numbers.join(QStringLiteral("、")));
}

const BoardLoopPath* BoardLoopChoice::selectedPath() const {
    if (!keepLines.isEmpty()) {
        auto unmatched=keepLines;
        for (const auto& line : lines) unmatched.remove(line.line);
        if (alternatives.size()>1)
            for (const auto& path : alternatives)
                for (const auto& line : path.lines) unmatched.remove(line.line);
        if (!unmatched.isEmpty()) return nullptr;
    }
    if (!alternativeCut && !protects(*this)) return this;
    for (const auto& path : alternatives)
        if ((!alternativeCut || path.cut==*alternativeCut) && !protects(path)) return &path;
    return nullptr;
}

bool BoardLoopChoice::operator==(const BoardLoopChoice& other) const {
    return BoardLoopPath::operator==(other) && alternatives==other.alternatives && keepLines==other.keepLines
        && alternativeCut==other.alternativeCut && revision==other.revision && boardDigest==other.boardDigest
        && networkDigest==other.networkDigest;
}

QString BoardLoopPath::description() const {
    qsizetype cutLine=0;
    double length=0;
    for (const auto& item : lines) {
        if (item.breaksLoop) cutLine=item.line;
        length+=item.segment.length();
    }
    return QStringLiteral("第 %1 行断环 · 移除 %2 段 · %3 mil").arg(cutLine).arg(lines.size()).arg(length,0,'f',1);
}

bool BoardViaEnd::operator==(const BoardViaEnd& other) const {
    return index==other.index && line==other.line && center==other.center && diameter==other.diameter && drill==other.drill;
}

bool BoardViaBridge::operator==(const BoardViaBridge& other) const {
    return rows==other.rows && lines==other.lines && targetLayer==other.targetLayer && end==other.end;
}

QString BoardViaEnd::description() const {
    return QStringLiteral("第 %1 行：孔心 (%2, %3)，外径/孔径 %4/%5 mil")
        .arg(line).arg(center.x()).arg(center.y()).arg(diameter).arg(drill);
}

QString BoardViaChoice::description() const {
    if (!bridge) return start.description()+QStringLiteral("，第 %1 层线宽 %2 mil").arg(layer).arg(width);
    QStringList lines;
    for (auto line : bridge->lines) lines<<QString::number(line);
    return QStringLiteral("孔间线 %1 段（第 %2 行）从第 %3 层移至第 %4 层，线宽 %5 mil。移除 2 孔：%6；%7")
        .arg(lines.size()).arg(lines.join(QStringLiteral("、"))).arg(layer).arg(bridge->targetLayer).arg(width)
        .arg(start.description(),bridge->end.description());
}

BoardAutomation BoardAutomation::cleanup(qsizetype net,FinishPass pass,const SpacingRules& spacing,
                                          std::optional<RouteStubEnd> stubTip,std::optional<BoardViaChoice> via) const {
    return cleanupPlan(net,pass,spacing,stubTip,via,false,{});
}

BoardAutomation BoardAutomation::reviewLoop(qsizetype net,const SpacingRules& spacing,std::optional<BoardLoopChoice> choice) const {
    return cleanupPlan(net,FinishPass::Loops,spacing,{}, {},true,choice);
}

BoardAutomation BoardAutomation::cleanupPlan(qsizetype net,FinishPass pass,const SpacingRules& spacing,
                                             std::optional<RouteStubEnd> stubTip,const std::optional<BoardViaChoice>& via,
                                             bool singleLoop,const std::optional<BoardLoopChoice>& loop) const {
    auto result=newPlan();
    const auto fail=[&](const QString& why) { result.m_report=why; return result; };
    const bool single=pass==FinishPass::MinimizeVias;
    const bool pair=pass==FinishPass::TwoVias;
    if (via && ((!single && !pair) || via->bridge.has_value()!=pair))
        return fail(QStringLiteral("请按本次整理方式选择单孔或往返孔对。"));
    const bool stub=pass==FinishPass::Stubs;
    if (stubTip && (!stub || !signalLayer(stubTip->layer) || stubTip->point.x() < -1000000 || stubTip->point.x()>1000000
        || stubTip->point.y() < -1000000 || stubTip->point.y()>1000000))
        return fail(QStringLiteral("所选支路端点无效。"));
    BoardBorder frame;
    StudioSession studio;
    if (const auto reason=project(frame,studio); !reason.isEmpty()) return fail(reason);
    if (via && (via->revision!=m_opening->workingRevision || via->boardDigest!=m_base->sha256
                || via->networkDigest!=m_digest))
        return fail(QStringLiteral("过孔选择已失效，请重新查找。"));
    if (net<0 || net>=m_network->nets.size() || (!stub && !single && !pair && pass!=FinishPass::Loops))
        return fail(QStringLiteral("请指定一个网络和受支持的整理方式。"));
    for (const int gap : spacing.gaps) if (gap<10 || gap>500) return fail(QStringLiteral("六类间距须在 10–500 mil 范围内。"));
    CopperAnalysis analysis;
    const auto owners=copperOwnership(*m_base,*m_network,{},&analysis);
    if (!owners.error.isEmpty()) return fail(owners.error);
    if (analysis.nets.at(net).state!=CopperNetState::Connected || analysis.nets.at(net).padCount<2)
        return fail(QStringLiteral("布后整理需要至少两个已明确接通的引脚。"));
    if (loop && (loop->revision!=m_opening->workingRevision || loop->boardDigest!=m_base->sha256
                 || loop->networkDigest!=m_digest || loop->cut<0 || loop->lines.isEmpty()))
        return fail(QStringLiteral("回路选择已失效，请重新查找。"));
    // 投影先排自由线（含丝印）再排孔；板框和元件成员不占这些行。
    const auto& doc=studio.document();
    QList<qsizetype> tracks;
    QSet<qsizetype> keepRows;
    for (qsizetype i=0;i<m_base->tracks.size();++i) {
        const auto& t=m_base->tracks.at(i);
        if (t.source.component>=0 || t.layer==11) continue;
        if (loop && loop->keepLines.contains(t.source.line)) keepRows.insert(tracks.size());
        tracks.append(i);
    }
    if (loop && loop->keepLines.size()!=keepRows.size()) return fail(QStringLiteral("保留线不在当前工作副本中，请重新查找。"));
    if (tracks.size()!=doc.tracks.size() || m_base->vias.size()!=doc.holes.size())
        return fail(QStringLiteral("原板与投影的线孔数量不符。"));
    const auto mode=singleLoop ? RoutePruneMode::SingleLoop : stub ? RoutePruneMode::SingleStub : RoutePruneMode::Loops;
    auto tip=stubTip;
    if (tip) tip->point-=frame.origin;
    std::optional<qsizetype> selected;
    if (via) selected=pair ? via->bridge->rows.value(0,-1) : via->start.index;
    if (loop) selected=loop->cut;
    auto plan=single ? reviewInlineVias(studio,*m_network,net,selected)
              : pair ? reviewViaPairs(studio,*m_network,net,spacing,selected)
                     : pruneSimpleRoutes(studio,*m_network,net,mode,tip,selected,keepRows,loop ? loop->alternativeCut : std::nullopt);
    if (!plan.error.isEmpty()) return fail(plan.error);
    if (stub) {
        for (auto& branch : plan.stubs) branch.path.translate(frame.origin);
        if (!stubTip) {
            for (auto& branch : plan.protectedStubs) branch.path.translate(frame.origin);
            result.m_stubs=plan.stubs;
            result.m_protectedStubs=plan.protectedStubs;
            result.m_report=QStringLiteral("网络 %1：可预览剪除 %2 条，受保护 %3 条。\n按层、坐标和线宽选择。标为“只读”的支路只能定位和查看原因。\n尚未剪除。测试点、天线、调长和预留引线请保留。")
                .arg(m_network->nets.at(net).name,QString::number(plan.stubs.size()),QString::number(plan.protectedStubs.size()));
            return result;
        }
        if (plan.stubs.size()!=1 || plan.stubs.first().readOnly() || plan.stubs.first().path.size()!=plan.rows.size()+1
            || plan.stubs.first().path.first()!=stubTip->point || plan.stubs.first().layer!=stubTip->layer
            || plan.stubs.first().width!=stubTip->width)
            return fail(QStringLiteral("支路与所选层、端点或线宽不符。"));
    }
    const auto matchesVia=[&](qsizetype i) {
        if (i<0 || i>=m_base->vias.size()) return false;
        const auto& v=m_base->vias.at(i);
        const auto& h=doc.holes.at(i);
        return h.via && v.center==h.center+frame.origin && v.diameter==h.diameter && v.drill==h.drill
            && owners.owner({PrimitiveKind::Via,i})==net;
    };
    const auto matchesTrack=[&](qsizetype row) {
        if (row<0 || row>=tracks.size()) return false;
        const auto i=tracks.at(row);
        const auto& t=m_base->tracks.at(i);
        const auto& p=doc.tracks.at(row);
        return signalLayer(t.layer) && !t.extra && owners.owner({PrimitiveKind::Track,i})==net
            && t.start==p.start+frame.origin && t.end==p.end+frame.origin && t.layer==p.layer && t.width==p.width;
    };
    if (singleLoop) {
        QList<BoardLoopChoice> choices;
        const auto mapPath=[&](const RouteLoopPath& input, BoardLoopPath& path) {
            if (!input.rows.contains(input.cut)) return false;
            path.cut=input.cut;
            for (const auto row : input.rows) {
                if (!matchesTrack(row)) return false;
                const auto& t=m_base->tracks.at(tracks.at(row));
                path.lines.append({t.source.line,QLineF(t.start,t.end),t.layer,t.width,row==input.cut});
            }
            return true;
        };
        for (const auto& group : std::as_const(plan.loops)) {
            BoardLoopChoice choice;
            choice.revision=m_opening->workingRevision;
            choice.boardDigest=m_base->sha256;
            choice.networkDigest=m_digest;
            if (!mapPath(group,choice)) return fail(QStringLiteral("回路与原板走线不符。"));
            for (const auto& alternative : group.alternatives) {
                BoardLoopPath path;
                if (!mapPath(alternative,path)) return fail(QStringLiteral("断环方案与原板走线不符。"));
                choice.alternatives.append(std::move(path));
            }
            choices.append(std::move(choice));
        }
        if (!loop) {
            result.m_loopChoices=choices;
            result.m_report=QStringLiteral("网络 %1：可单独预览 %2 个独立回路。\n按默认断环段选择回路，再按需指定必须保留的线。尚未拆线。")
                .arg(m_network->nets.at(net).name,QString::number(choices.size()));
            return result;
        }
        if (choices.size()!=1 || choices.first().cut!=loop->cut || choices.first().lines!=loop->lines
            || choices.first().alternatives!=loop->alternatives || !loop->selectedPath())
            return fail(QStringLiteral("回路或断环方案与所选原记录不符，请重新查找。"));
    }
    if (single || pair) {
        const auto hole=[&](qsizetype i) {
            const auto& v=m_base->vias.at(i);
            return BoardViaEnd{i,v.source.line,v.center.toPoint(),v.diameter,v.drill};
        };
        QList<BoardViaChoice> choices;
        for (const auto& item : std::as_const(plan.inlineVias)) {
            if (!matchesVia(item.index)) return fail(QStringLiteral("过孔列表与原板不符。"));
            choices.append({hole(item.index),item.layer,item.width,m_opening->workingRevision,m_base->sha256,m_digest,{}});
        }
        for (const auto& item : std::as_const(plan.viaPairs)) {
            if (!matchesVia(item.startVia) || !matchesVia(item.endVia) || item.bridges.isEmpty())
                return fail(QStringLiteral("往返孔对与原板不符。"));
            const auto a=hole(item.startVia),b=hole(item.endVia);
            QHash<QPoint,int> degree;
            QList<qsizetype> lines;
            int layer=0,width=0;
            for (const auto row : item.bridges) {
                if (!matchesTrack(row)) return fail(QStringLiteral("孔间线与原板不符。"));
                const auto& t=m_base->tracks.at(tracks.at(row));
                if (layer && (layer!=t.layer || width!=t.width || t.source.line<=lines.last()))
                    return fail(QStringLiteral("孔间线层、线宽或行序不符。"));
                lines.append(t.source.line);
                layer=t.layer; width=t.width;
                ++degree[t.start.toPoint()]; ++degree[t.end.toPoint()];
            }
            if (a.index==b.index || degree.take(a.center)!=1 || degree.take(b.center)!=1 || !signalLayer(item.targetLayer)
                || item.targetLayer==layer || degree.size()!=lines.size()-1 || !std::all_of(degree.cbegin(),degree.cend(),[](int n){ return n==2; }))
                return fail(QStringLiteral("孔心与孔间线端点或换层方向不符。"));
            choices.append({a,layer,width,m_opening->workingRevision,m_base->sha256,m_digest,
                            BoardViaBridge{item.bridges,lines,item.targetLayer,b}});
        }
        if (!via) {
            result.m_vias=choices;
            result.m_report=(pair ? QStringLiteral("网络 %1：可预览移除 %2 对过孔。按孔间线行号排列，共用过孔的往返不列入。")
                                  : QStringLiteral("网络 %1：可预览移除 %2 个过孔。按工作副本行号排列。"))
                .arg(m_network->nets.at(net).name,QString::number(choices.size()))
                +QStringLiteral("\n尚未移孔。请保留测试、散热、屏蔽及用途不明的孔。");
            return result;
        }
        if (choices.size()!=1 || !(choices.first().start==via->start) || !(choices.first().bridge==via->bridge)
            || choices.first().layer!=via->layer || choices.first().width!=via->width)
            return fail(QStringLiteral("待移除过孔与所选记录或接线不符。"));
        QList<qsizetype> expected;
        if (pair) expected=via->bridge->rows;
        expected.append(tracks.size()+via->start.index);
        if (pair) expected.append(tracks.size()+via->bridge->end.index);
        if (plan.rows!=expected) return fail(QStringLiteral("移孔范围与所选记录不符。"));
    }
    if (!plan.preview || plan.rows.isEmpty() || (single && (plan.rows.size()!=1 || plan.inlineVias.size()!=1))
        || plan.replacements.size()!=(pair ? via->bridge->rows.size() : 0))
        return fail(QStringLiteral("整理候选范围不符。"));
    QMap<qsizetype,QByteArray> erase;
    QSet<qsizetype> layerLines;
    const int newLayer=pair ? via->bridge->targetLayer : 0;
    QList<BoardLoopLine> loopLines;
    QStringList details;
    for (const auto row : plan.rows) {
        if (row<0 || row>=tracks.size()+doc.holes.size()) return fail(QStringLiteral("整理行号越界。"));
        if (row>=tracks.size()) {
            const auto i=row-tracks.size();
            if ((!pair && !single) || !matchesVia(i)) return fail(QStringLiteral("待移除过孔的几何或归属不符。"));
            const auto& v=m_base->vias.at(i);
            erase.insert(v.source.line,"FV");
            continue;
        }
        if (single) return fail(QStringLiteral("移除单孔不能改动走线。"));
        const auto i=tracks.at(row);
        const auto& t=m_base->tracks.at(i);
        const auto& projected=doc.tracks.at(row);
        if (stubTip && (t.layer!=stubTip->layer || t.width!=stubTip->width))
            return fail(QStringLiteral("待剪走线的层或线宽与支路不符。"));
        if (!matchesTrack(row)) return fail(QStringLiteral("目标走线的几何或归属不符。"));
        if (pair) {
            const auto& next=plan.replacements.at(layerLines.size());
            if (next.start!=projected.start || next.end!=projected.end || next.width!=t.width || next.layer!=newLayer)
                return fail(QStringLiteral("孔间走线不是原位换层。"));
            layerLines.insert(t.source.line);
        } else {
            erase.insert(t.source.line,"FT");
            if (pass==FinishPass::Loops) {
                loopLines.append({t.source.line,QLineF(t.start,t.end),t.layer,t.width,plan.loopBreaks.contains(row)});
                details<<loopLines.last().description();
            } else details<<QStringLiteral("第 %1 行：移除第 %2 层线 (%3, %4) → (%5, %6)")
                .arg(t.source.line).arg(t.layer).arg(t.start.x()).arg(t.start.y()).arg(t.end.x()).arg(t.end.y());
        }
    }
    if (loop) {
        const auto* chosen=loop->selectedPath();
        if (!chosen || plan.loopBreaks.size()!=1 || loopLines!=chosen->lines)
            return fail(QStringLiteral("回路待删线与所选原记录不符，请重新查找。"));
        const auto dropsProtected=[&](const BoardLoopPath& path) {
            return loop->protects(path) && std::any_of(path.lines.cbegin(),path.lines.cend(),
                [&](const auto& line){ return erase.contains(line.line); });
        };
        if (dropsProtected(*loop) || std::any_of(loop->alternatives.cbegin(),loop->alternatives.cend(),dropsProtected))
            return fail(QStringLiteral("重算会剪除须保留的路径，未拆线。"));
    }
    if (pair ? (layerLines.size()!=plan.replacements.size() || erase.size()!=2) : erase.size()!=plan.rows.size())
        return fail(QStringLiteral("整理记录缺失或重复。"));
    const auto read=LegacyPcbWriter::prepareRoutingPatch(*m_base,erase,layerLines,newLayer);
    if (!read.succeeded()) return fail(read.error);
    const auto& candidate=*read.document;
    if (!preservesConnections(*m_base,candidate,*m_network))
        return fail(QStringLiteral("整理后无法确认全部引脚连接不变。"));
    const auto after=copperOwnership(candidate,*m_network);
    if (!after.error.isEmpty()) return fail(after.error);
    for (qsizetype i=0,j=0;i<m_base->tracks.size();++i) {
        if (erase.contains(m_base->tracks.at(i).source.line)) continue;
        if (owners.owner({PrimitiveKind::Track,i})!=after.owner({PrimitiveKind::Track,j++}))
            return fail(QStringLiteral("整理改变了保留走线的网属。"));
    }
    for (qsizetype i=0,j=0;i<m_base->vias.size();++i) {
        if (erase.contains(m_base->vias.at(i).source.line)) continue;
        if (owners.owner({PrimitiveKind::Via,i})!=after.owner({PrimitiveKind::Via,j++}))
            return fail(QStringLiteral("整理改变了保留过孔的网属。"));
    }
    DrcRules checks;
    checks.clearance=spacing;
    const auto drc=checkDesign(candidate,m_network.get(),checks);
    if (drc.unresolved || drc.violations!=drc.separatedNets)
        return fail(QStringLiteral("整理候选有违规或未判定项，未修改。\n")+drc.text(m_opening->workingRevision));
    if (pass==FinishPass::Loops) {
        const auto breaks=std::count_if(loopLines.cbegin(),loopLines.cend(),[](const auto& line){ return line.breaksLoop; });
        if (!breaks || breaks!=plan.loopBreaks.size() || loopLines.size()!=erase.size())
            return fail(QStringLiteral("去环明细与待删除记录不符。"));
        result.m_loopLines=loopLines;
        result.m_reviewedLoop=loop;
    }
    QString loopAction=singleLoop ? QStringLiteral("只清除所选回路，") : QStringLiteral("清除回路，");
    if (loop && (!keepRows.isEmpty() || loop->alternativeCut)) {
        const auto cut=std::find_if(loopLines.cbegin(),loopLines.cend(),[](const auto& line){ return line.breaksLoop; });
        if (!keepRows.isEmpty()) {
            auto protection=loop->protectionText();
            if (loop->keepLines.size()>8) {
                details.append(protection);
                protection=QStringLiteral("保留指定的 %1 段及所在路径（行号见明细）").arg(loop->keepLines.size());
            }
            loopAction=protection+(plan.loopBreaks.contains(loop->cut) ? QStringLiteral("，在第 %1 行断环，")
                                                                      : QStringLiteral("，改在第 %1 行断环，")).arg(cut->line);
        } else loopAction=QStringLiteral("按所选方案在第 %1 行断环，").arg(cut->line);
    }
    const auto change=stub ? QStringLiteral("剪除一条支路，")+plan.stubs.first().description()
                  : single ? via->description()+QStringLiteral("，仅移除此孔，不改走线")
                    : pair ? via->description()
                           : loopAction
                                 +QStringLiteral("移除 %1 段（%2 mil），第 %3 层，线宽 %4 mil。断环 %5 段，断环后悬空 %6 段")
                                 .arg(erase.size()).arg(plan.removedMil,0,'f',1).arg(loopLines.first().layer).arg(loopLines.first().width)
                                 .arg(plan.loopBreaks.size()).arg(erase.size()-plan.loopBreaks.size());
    result.m_report=QStringLiteral("仅整理 %1：%2。\n全部引脚连接不变，仍分离 %3 网。请核实并联、调长、测试或散热用途。")
        .arg(m_network->nets.at(net).name,change,QString::number(drc.separatedNets));
    if (!details.isEmpty()) result.m_report+='\n'+details.join('\n');
    result.m_preview=read.document;
    return result;
}

QString BoardAutomation::verifySelectedMerge(const BoardDocument& candidate,qsizetype net,const QList<qsizetype>& connection) const {
    if (!m_base || !m_network || connection.size()!=2 || candidate.pads.size()!=m_base->pads.size())
        return QStringLiteral("所选两组或稳定引脚集合无效。");
    const auto before=copperOwnership(*m_base,*m_network),after=copperOwnership(candidate,*m_network);
    if (!before.error.isEmpty() || !after.error.isEmpty() || !before.inspectionComplete || !after.inspectionComplete
        || !before.uncertainGroups.isEmpty() || !after.uncertainGroups.isEmpty())
        return QStringLiteral("严格铜归属存在未知，整条拒绝。");
    const auto left=before.padGroups.value(connection.first(),-1),right=before.padGroups.value(connection.last(),-1);
    if (left<0 || right<0 || left==right) return QStringLiteral("所选两铜组已失效。");
    // 用位号和脚名跨重读定位，再逐对核对；组号本身不作为稳定身份。
    QMap<QString,qsizetype> identities;
    const auto identity=[](const BoardDocument& b,qsizetype i) {
        const auto& p=b.pads[i];
        return b.components[p.source.component].designator+QChar(0x1f)+p.name;
    };
    for (qsizetype i=0;i<candidate.pads.size();++i) {
        const auto key=identity(candidate,i);
        if (identities.contains(key)) return QStringLiteral("重读引脚身份重复。");
        identities.insert(key,i);
    }
    QList<qsizetype> mapped;
    for (qsizetype i=0;i<m_base->pads.size();++i) {
        const auto j=identities.value(identity(*m_base,i),-1);
        if (j<0 || before.owner({PrimitiveKind::Pad,i})!=after.owner({PrimitiveKind::Pad,j})
            || before.owner({PrimitiveKind::Pad,i})<0 || !before.padGroups.contains(i) || !after.padGroups.contains(j))
            return QStringLiteral("稳定引脚身份或网络归属变化。");
        mapped.append(j);
    }
    for (qsizetype i=0;i<mapped.size();++i) for (qsizetype j=i+1;j<mapped.size();++j) {
        const auto a=before.padGroups.value(i),b=before.padGroups.value(j);
        const bool selected=(a==left && b==right) || (a==right && b==left);
        if (selected && (before.owner({PrimitiveKind::Pad,i})!=net || before.owner({PrimitiveKind::Pad,j})!=net))
            return QStringLiteral("选择端点与声明网络不符。");
        if ((after.padGroups.value(mapped[i])==after.padGroups.value(mapped[j]))!=(a==b || selected))
            return QStringLiteral("连接变化超出指定两组：拒绝串接第三组、拆分或改动其它网络。");
    }
    for (const auto& shape:copperShapes(*m_base))
        if (before.owner(shape.id)!=after.owner(shape.id)) return QStringLiteral("已有铜归属改变。");
    for (qsizetype i=m_base->tracks.size();i<candidate.tracks.size();++i)
        if (after.owner({PrimitiveKind::Track,i})!=net) return QStringLiteral("新增线未明确属于目标网络。");
    return {};
}

BoardAutomation BoardAutomation::manualRoute(const ManualRouteCandidate& c,const DrcRules& rules) const {
    auto result=newPlan();
    const auto fail=[&](const QString& why) { result.m_report=why;return result; };
    if (!m_base || !m_opening || c.board!=m_opening || c.network!=m_network || !c.completed || c.width!=12
        || c.vertices.size()<2 || c.vertices.size()>256 || (c.layer!=1 && c.layer!=6)
        || !ComponentMovePreflight::frozenNetwork(*m_network,*m_base))
        return fail(QStringLiteral("候选、板图、修订或冻结NET失效；须重新手选两盘。"));
    auto pair=PadPairController::prepare(m_base,m_network);
    if (!pair.error().isEmpty()) return fail(pair.error());
    const auto firstWhy=c.firstEndpoint ? pair.selectEndpoint(*c.firstEndpoint,{c.layer,13}) : pair.select(c.first,{c.layer,13});
    if (!firstWhy.isEmpty()) return fail(firstWhy);
    const auto secondWhy=c.secondEndpoint ? pair.selectEndpoint(*c.secondEndpoint,{c.layer,13}) : pair.select(c.second,{c.layer,13});
    if (!secondWhy.isEmpty()) return fail(secondWhy);
    if (pair.first()!=c.first || pair.second()!=c.second || pair.net()!=c.net || pair.accessLayer()!=c.layer || c.vertices.first()!=pair.firstPoint())
        return fail(QStringLiteral("端点、网络、接入层或起点与当前板不符。"));
    auto replay=RoutePreviewController::prepare(pair,rules);
    if (!replay.active()) return fail(replay.error());
    for (qsizetype i=0;i<c.vertices.size();++i) {
        const auto p=c.vertices[i];
        if (!std::isfinite(p.x()) || !std::isfinite(p.y()) || p.x()!=std::round(p.x()) || p.y()!=std::round(p.y()))
            return fail(QStringLiteral("PCB坐标须为有限整数，不允许取整替代。"));
        if (i) if (const auto why=replay.append(p); !why.isEmpty()) return fail(why);
    }
    if (!replay.candidate().completed) return fail(QStringLiteral("整条尚未精确到达目标中心。"));
    const auto feedback=replay.feedback();
    if (!feedback.passed()) return fail(feedback.text());
    const auto initial=checkDesign(*m_base,m_network.get(),rules);
    if (initial.unresolved || initial.violations!=initial.separatedNets)
        return fail(QStringLiteral("原板存在待布以外违规或未知，整条拒绝。"));
    const auto count=c.vertices.size()-1;
    if (m_base->primitiveCount()+count>2048) return fail(QStringLiteral("整条追加后超过2048个图元，未写入半条。"));
    const auto source=LegacyPcbReader::parseWithLayout(m_base->sourceBytes);
    if (!source.succeeded() || source.layout.insertion.kind!=LegacyPcbInsertionKind::BeforeEndPcb)
        return fail(QStringLiteral("没有合法板尾追加布局。"));
    QByteArray addition;
    const auto point=[](QPointF p) { return QByteArray::number(qint64(p.x()))+' '+QByteArray::number(qint64(p.y())); };
    for (qsizetype i=1;i<c.vertices.size();++i)
        addition+="FT\r\n"+point(c.vertices[i-1])+' '+point(c.vertices[i])+" 12 "+QByteArray::number(c.layer)+"\r\n";
    if (m_base->sourceBytes.size()+addition.size()>2*1024*1024) return fail(QStringLiteral("整条追加后超过2 MiB，未写入半条。"));
    auto bytes=m_base->sourceBytes;bytes.insert(source.layout.endPcbOffset,addition);
    const auto read=LegacyPcbReader::parseWithLayout(bytes,m_base->filePath);
    if (!read.succeeded() || read.document->tracks.size()!=m_base->tracks.size()+count
        || read.layout.topLevelRecords.size()!=source.layout.topLevelRecords.size()+count)
        return fail(QStringLiteral("追加FT重读不符。"));
    auto restored=bytes;restored.remove(source.layout.endPcbOffset,addition.size());
    if (restored!=m_base->sourceBytes) return fail(QStringLiteral("原记录或尾字节改变。"));
    for (qsizetype i=0;i<count;++i) {
        const auto& t=read.document->tracks[m_base->tracks.size()+i];
        if (t.start!=c.vertices[i] || t.end!=c.vertices[i+1] || t.width!=12 || t.layer!=c.layer || t.extra || t.source.component>=0)
            return fail(QStringLiteral("六字段FT逐段重读不符。"));
    }
    if (const auto why=verifySelectedMerge(*read.document,c.net,{c.first,c.second}); !why.isEmpty()) return fail(why);
    const auto checked=checkDesign(*read.document,m_network.get(),rules);
    if (checked.unresolved || checked.violations!=checked.separatedNets) return fail(QStringLiteral("整板复核仍有违规或未知，整条拒绝。"));
    result.m_preview=read.document;result.m_manual=c;result.m_manualRules=rules;
    result.m_report=QStringLiteral("仅合并选定两铜组，新增 %1 段12 mil第 %2 层FT；仍有 %3 网分离。\n原记录和尾字节不变；确认后整条一次提交，可撤销／重做。检查范围有限，非完整DRC或生产放行。")
        .arg(count).arg(c.layer).arg(checked.separatedNets);
    return result;
}

BoardAutomation BoardAutomation::route(const QList<int>& layers,int grid,int width,qsizetype net,
                                       const QList<qsizetype>& connection,const BoardRoutingRules& rules) const {
    auto result=newPlan();
    const auto fail=[&](const QString& reason) { result.m_report=reason; return result; };
    BoardBorder frame;
    StudioSession studio;
    if (const auto reason=project(frame,studio); !reason.isEmpty()) return fail(reason);
    if (net < -1 || net>=m_network->nets.size()) return fail(QStringLiteral("布线范围已失效。"));
    RouterOptions options;
    if (!connection.isEmpty()) {
        if (connection.size()!=2 || net!=-1) return fail(QStringLiteral("单连接范围须指定两个引脚，不能同时选择整网。"));
        const auto board=studio.snapshot();
        if (!board) return fail(QStringLiteral("无法重建待布连接。"));
        const auto wires=planAirwires(*board,*m_network);
        if (!wires.error.isEmpty() || wires.skipped) return fail(QStringLiteral("存在无法核实的待布连接。"));
        for (qsizetype i=0;i<wires.edges.size();++i) {
            const auto& edge=wires.edges.at(i);
            if ((edge.a==connection.first() && edge.b==connection.last()) || (edge.b==connection.first() && edge.a==connection.last())) {
                options.wire=i;
                net=edge.net;
                break;
            }
        }
        if (options.wire<0) return fail(QStringLiteral("高亮的两个引脚已不是当前待布连接，请重新选择。"));
    }
    options.net=net;
    options.layers=layers;
    options.width=width;
    options.step=grid;
    if (rules.passes.isEmpty()) return fail(QStringLiteral("至少选择一轮寻路。"));
    for (const int gap : rules.spacing.gaps) if (gap<10 || gap>500) return fail(QStringLiteral("六类间距须在 10–500 mil 范围内。"));
    options.passes=rules.passes;
    options.processPreRoutes=rules.useExisting;
    options.spacing=rules.spacing;
    options.diameter=rules.diameter;
    options.drill=rules.drill;
    for (const int layer : layers) options.layerBias.insert(layer,rules.directions.value(layer,WireBias::Shortest));
    const auto plan=routeStudio(studio,*m_network,options);
    if (!plan.preview) return fail(plan.error+'\n'+plan.passReport.join('\n'));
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
        || read.document->tracks.size()!=m_base->tracks.size()+plan.tracks.size() || read.document->vias.size()!=m_base->vias.size()+plan.vias.size())
        return fail(QStringLiteral("追加线路重读不符或超过 2 MiB。"));
    for (qsizetype i=0;i<plan.tracks.size();++i) {
        const auto& actual=read.document->tracks.at(m_base->tracks.size()+i);
        const auto& target=plan.tracks.at(i);
        if (actual.start!=target.start+frame.origin || actual.end!=target.end+frame.origin || actual.width!=target.width
            || actual.layer!=target.layer || actual.extra || actual.source.component>=0) return fail(QStringLiteral("走线重读不符。"));
    }
    for (qsizetype i=0;i<plan.vias.size();++i) {
        const auto& actual=read.document->vias.at(m_base->vias.size()+i);
        const auto& target=plan.vias.at(i);
        if (actual.center!=target.center+frame.origin || actual.diameter!=target.diameter || actual.drill!=target.drill
            || actual.source.component>=0) return fail(QStringLiteral("过孔重读不符。"));
    }
    DrcRules checks;
    checks.clearance=rules.spacing;
    const auto drc=checkDesign(*read.document,m_network.get(),checks);
    if (drc.unresolved || drc.violations!=(net<0 ? 0 : drc.separatedNets))
        return fail(QStringLiteral("候选仍有违规或未判定项，整批未提交。\n")+drc.text(m_opening->workingRevision));
    if (!connection.isEmpty()) {
        if (const auto reason=verifySelectedMerge(*read.document,net,connection); !reason.isEmpty()) return fail(reason);
    }
    QString summary;
    if (net>=0) {
        const auto before=copperOwnership(*m_base,*m_network);
        const auto after=copperOwnership(*read.document,*m_network);
        if (!before.error.isEmpty() || !after.error.isEmpty()) return fail(QStringLiteral("无法核对分网布线的铜组归属。"));
        QMap<qsizetype,qsizetype> forward,reverse;
        const auto left=connection.isEmpty() ? -1 : before.padGroups.value(connection.first(),-1);
        const auto right=connection.isEmpty() ? -1 : before.padGroups.value(connection.last(),-1);
        if (!connection.isEmpty() && (left<0 || right<0 || left==right || plan.connections!=1))
            return fail(QStringLiteral("所选连接已失效或已接通。"));
        QSet<qsizetype> groups;
        qsizetype target=-1;
        for (qsizetype i=0;i<m_base->pads.size();++i) {
            const PrimitiveId pin{PrimitiveKind::Pad,i};
            const auto a=before.padGroups.value(i,-1),b=after.padGroups.value(i,-1);
            if (a<0 || b<0 || before.owner(pin)<0 || before.owner(pin)!=after.owner(pin))
                return fail(QStringLiteral("分网布线后引脚归属不一致。"));
            if (after.owner(pin)==net) groups.insert(b);
            if (after.owner(pin)==net && (connection.isEmpty() || a==left || a==right)) {
                if (target>=0 && target!=b) return fail(QStringLiteral("目标连接仍未接通。"));
                target=b;
            } else {
                // 重读可能更换组号；双向映射同时排除未选网络被合并或拆分。
                if (forward.value(a,b)!=b || reverse.value(b,a)!=a) return fail(QStringLiteral("未选网络的引脚连接发生变化。"));
                forward.insert(a,b); reverse.insert(b,a);
            }
        }
        if (target<0 || reverse.contains(target)) return fail(QStringLiteral("目标铜组未找到，或接入了未选引脚组。"));
        for (auto i=m_base->tracks.size();i<read.document->tracks.size();++i)
            if (after.owner({PrimitiveKind::Track,i})!=net) return fail(QStringLiteral("新增走线未归入目标网络。"));
        for (auto i=m_base->vias.size();i<read.document->vias.size();++i)
            if (after.owner({PrimitiveKind::Via,i})!=net) return fail(QStringLiteral("新增过孔未归入目标网络。"));
        if (!connection.isEmpty()) {
            const auto pinName=[&](qsizetype i) {
                const auto& p=m_base->pads.at(i);
                return m_base->components.at(p.source.component).designator+'-'+p.name;
            };
            summary=QStringLiteral("仅布 %1：%2 ↔ %3。本网络剩余 %4 条待布连接；全板剩余 %5 网未连通。\n")
                .arg(m_network->nets.at(net).name,pinName(connection.first()),pinName(connection.last()))
                .arg(groups.size()-1).arg(drc.separatedNets);
        } else summary=QStringLiteral("仅布 %1；其他网络连接不变。全板剩余 %2 网未连通。\n").arg(m_network->nets.at(net).name).arg(drc.separatedNets);
    }
    result.m_report=summary+QStringLiteral("已连接 %1 条，新增 %2 段、%3 孔。除上述分离外，按本次间距规则未发现其他违规或未判定项，不作生产放行。\n")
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
    if (m_manual) {
        const auto fresh=BoardAutomation(session,network).manualRoute(*m_manual,m_manualRules);
        if (!fresh.preview() || fresh.preview()->sourceBytes!=m_preview->sourceBytes) {
            if (error) *error=QStringLiteral("整条提交重新核验失败，未写入：")+fresh.report();
            return false;
        }
    }
    return session.recordCandidate(m_base->sourceBytes,m_preview->sourceBytes,m_digest,error);
}
}

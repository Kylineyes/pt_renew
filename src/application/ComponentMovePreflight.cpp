#include "application/ComponentMovePreflight.h"
#include "application/BoardEditSession.h"
#include "io/LegacyNetlistReader.h"
#include "io/LegacyPcbReader.h"
#include "io/LegacyPcbWriter.h"
#include "geometry/StudioDrc.h"
#include <QSet>

namespace pt {
// 外部声明既要匹配冻结字节，也要与本次受检的板上实例一致。
bool ComponentMovePreflight::frozenNetwork(const Netlist& network,const BoardDocument& board) {
    if (network.embedded) return false;
    const auto read = LegacyNetlistReader::parse(network.sourceBytes, network.filePath);
    if (!read.succeeded() || read.netlist->components.size()!=network.components.size() || read.netlist->sha256 != network.sha256
        || read.netlist->nets.size() != network.nets.size()) return false;
    if (!network.components.isEmpty()) {
        if (network.components.size()!=board.components.size()) return false;
        QHash<QString,qsizetype> remaining;
        for (qsizetype i=0; i<board.components.size(); ++i) remaining.insert(board.components[i].designator,i);
        for (qsizetype i=0; i<network.components.size(); ++i) {
            const auto& part=network.components[i];
            const auto& frozen=read.netlist->components[i];
            if (part.designator!=frozen.designator || part.footprint!=frozen.footprint || part.comment!=frozen.comment
                || part.additionalFields!=frozen.additionalFields || part.sourceLine!=frozen.sourceLine) return false;
            for (const auto& extra : part.additionalFields) if (!extra.isEmpty()) return false;
            const auto it=remaining.find(part.designator);
            if (it==remaining.end()) return false;
            const auto& instance=board.components[it.value()];
            if (instance.footprint!=part.footprint || instance.comment!=part.comment) return false;
            remaining.erase(it);
        }
        if (!remaining.isEmpty()) return false;
    }
    for (qsizetype i = 0; i < network.nets.size(); ++i) {
        const auto& net = network.nets[i];
        const auto& source = read.netlist->nets[i];
        if (net.name != source.name || net.sourceLine != source.sourceLine || net.nodes.size() != source.nodes.size()
            || !net.metadata.isEmpty() || !net.metadataBlocks.isEmpty()) return false;
        for (qsizetype j = 0; j < net.nodes.size(); ++j)
            if (net.nodes[j].token != source.nodes[j].token || net.nodes[j].sourceLine != source.nodes[j].sourceLine)
                return false;
    }
    return true;
}

namespace {
QString copperRestriction(const ComponentCopperImpact& impact, qsizetype padCount) {
    if (!impact.error.isEmpty()) return impact.error;
    if (impact.declaredPads != padCount) return QStringLiteral("外部 NET 未逐一覆盖全部焊盘。");
    if (impact.existingCrossNet)
        return QStringLiteral("原位已存在跨网连接：%1 对，即使数量不变也不接受。").arg(impact.existingCrossNet);
    if (impact.uncertainPairs) return QStringLiteral("原位或目标有无法确定的焊盘对。");
    if (impact.addedCrossNet || impact.removedCrossNet || impact.lostSameNet || impact.gainedSameNet)
        return QStringLiteral("变换会改变声明焊盘之间的连接。");
    return {};
}

QString checkFields(const BoardDocument& original) {
    const auto& raw = original.sourceBytes;
    const auto read = LegacyPcbReader::parseWithLayout(raw, original.filePath);
    if (!read.succeeded()) return read.error;
    const auto& board = *read.document;
    if (board.pads.size() + board.tracks.size() > 4000 || board.components.size() > board.pads.size())
        return QStringLiteral("预检要求每个元件有焊盘，且整板焊盘和走线合计不超过 4000 个。");
    if (!board.vias.isEmpty() || !board.arcs.isEmpty() || !board.fills.isEmpty() || !board.texts.isEmpty())
        return QStringLiteral("仅预检隐藏双标签、只含受支持焊盘的元件和顶层自由走线。");
    for (const auto& t : board.tracks) {
        const bool border=t.layer==11 && t.extra.value_or(0)==0;
        if (t.source.component>=0 || t.start==t.end || (!border && (t.extra || t.layer!=1)))
            return QStringLiteral("只接受六字段的非零长顶层自由走线和附加值缺省或为 0 的独立直线板框。");
    }
    for (const auto& p : board.pads) {
        const bool surface=p.layer==1 && p.shape==2 && p.drill==0;
        const bool through=p.layer==13 && p.drill>0 && qMin(p.width,p.height)-p.drill>=10
            && (p.shape==2 || (p.shape==1 && p.width==p.height));
        if (p.source.component<0 || (!surface && !through) || p.planeFlags!=1
            || p.name.trimmed().isEmpty() || p.name.contains(QChar::ReplacementCharacter))
            return QStringLiteral("仅预检具名、标志 1 的顶层矩形贴片或第 13 层圆形、矩形通孔焊盘，通孔每侧至少留 5 mil 孔环。");
    }
    auto style = [&](qsizetype begin, qsizetype end) {
        const auto fields = raw.mid(begin, end - begin).simplified().split(' ');
        return fields.size() == 6 && fields[2] == "10" && fields[3].size() == 1
            && fields[3].front() >= '0' && fields[3].front() <= '3' && fields[4] == "1" && fields[5] == "7";
    };
    QSet<QString> designators;
    for (qsizetype i = 0; i < board.components.size(); ++i) {
        const auto& c = board.components[i];
        const auto& layout = read.layout.components[i];
        if (c.designator.trimmed().isEmpty() || designators.contains(c.designator) || c.footprint.trimmed().isEmpty()
            || c.designator.contains(QChar::ReplacementCharacter) || c.footprint.contains(QChar::ReplacementCharacter)
            || c.comment.contains(QChar::ReplacementCharacter))
            return QStringLiteral("元件标号或封装缺失、标号重复或存在未知编码。");
        designators.insert(c.designator);
        // 隐藏标签没有显示图元；从严格布局核对两个原始样式，不把放置值解释为角度。
        if (layout.members.isEmpty() || c.placement != 2 || c.commentLabel.visible || c.designatorLabel.visible
            || c.commentLabel.direction != c.designatorLabel.direction
            || !style(layout.commentStyleOffset, layout.designatorStyleOffset)
            || !style(layout.designatorStyleOffset, layout.placementOffset))
            return QStringLiteral("第 %1 行元件的成员、放置属性或标签样式不在预检范围。").arg(c.sourceLine);
    }
    return {};
}

// 闭区间包含边界；斜线按整个外框拒绝，不以中心线距离或相切作为放行依据。
bool touches(const QRectF& a, const QRectF& b) {
    return a.left() <= b.right() && b.left() <= a.right() && a.top() <= b.bottom() && b.top() <= a.bottom();
}
QRectF padBox(const Pad& p) {
    return {p.center - QPointF(p.width / 2.0, p.height / 2.0), QSizeF(p.width, p.height)};
}
QString checkIsolation(const BoardDocument& board, std::optional<qsizetype> index = std::nullopt) {
    if (const auto reason=componentBorderRestriction(board); !reason.isEmpty()) return reason;
    for (const auto& pad : board.pads) {
        if (index && pad.source.component != *index) continue;
        const auto box = padBox(pad);
        const auto padLabel = [&] {
            const auto& owner = board.components.at(pad.source.component);
            const auto name = owner.designator.size() > 24 ? owner.designator.left(24) + QStringLiteral("…") : owner.designator;
            return QStringLiteral("%1 第 %2 行焊盘").arg(name, QString::number(pad.source.line));
        };
        for (const auto& other : board.pads)
            if (&pad != &other && touches(box, padBox(other)))
                return padLabel() + QStringLiteral("与第 %1 行焊盘外框接触或重叠。").arg(other.source.line);
        for (const auto& t : board.tracks) {
            if (t.layer==11) continue;
            const auto radius = t.width / 2.0;
            const auto bounds = QRectF(t.start, t.end).normalized().adjusted(-radius, -radius, radius, radius);
            if (touches(box, bounds))
                return padLabel() + QStringLiteral("与第 %1 行自由走线外框接触或重叠。").arg(t.source.line);
        }
    }
    return {};
}
}

QString ComponentMovePreflight::editingRestriction(const BoardEditSession& session, const std::shared_ptr<const Netlist>& network) {
    const auto& original = session.original();
    const auto& current = session.document();
    if (!original || !current || original->workingRevision || original->embeddedNetlist || !original->sourceContext.isEmpty()
        || !current->workingRevision || current->workingRevision != session.revision() || original->components.isEmpty())
        return QStringLiteral("仅允许编辑来自无 NETDEF 的 PCB 工作副本中的元件。");
    if (original->sourceBytes.size() > 2*1024*1024 || original->pads.size()+original->tracks.size() > 512)
        return QStringLiteral("直接编辑限 2 MiB、焊盘和走线合计不超过 512。");
    if (!network || network->sourceBytes.size() > 1024*1024 || !frozenNetwork(*network,*current))
        return QStringLiteral("需要冻结外部 NET（最多 1 MiB）。若含元件声明，必须完整匹配位号、封装和备注，不得有非空附加字段。");
    if (session.m_componentMoves != session.m_history.position())
        return QStringLiteral("请先另存并重开走线修改，不能与元件编辑混用。");
    for (size_t i = 0; i < session.m_history.position(); ++i) {
        const auto* step = std::get_if<BoardEditSession::ComponentMove>(&session.m_history.at(i));
        if (!step || step->networkDigest.isEmpty() || step->networkDigest != network->sha256)
            return QStringLiteral("历史中有未预检的变换或外部 NET 已改变。");
    }
    if (const auto reason = checkFields(*original); !reason.isEmpty()) return reason;
    const auto checked = LegacyPcbWriter::prepareComponentEdits(session,session.revision());
    if (!checked.succeeded()) return checked.error;
    const auto mapping = mapNetlist(*network,current.get());
    if (mapping.resolved != current->pads.size() || mapping.missing || mapping.duplicates || mapping.conflicting || mapping.ambiguous)
        return QStringLiteral("外部 NET 必须唯一覆盖全部引脚，无缺失、重复或跨网冲突。");
    if (const auto reason = checkIsolation(*original); !reason.isEmpty()) return QStringLiteral("原板：") + reason;
    return checkIsolation(*current);
}

BoardWriteResult ComponentMovePreflight::saveCheckedCopy(const QString& path, const BoardEditSession& session,
                                                          quint64 revision, const std::shared_ptr<const Netlist>& network) {
    auto output=prepareCheckedCopy(session,revision,network);
    if (!output.succeeded()) return output;
    return LegacyPcbWriter::publishVerifiedCopy(path,*session.original(),std::move(output));
}

BoardWriteResult ComponentMovePreflight::prepareCheckedCopy(const BoardEditSession& session,quint64 revision,
                                                           const std::shared_ptr<const Netlist>& network) {
    const auto fail = [](const QString& message) { return BoardWriteResult{{},{},{},message}; };
    if (!session.hasComponentEdits() || session.revision() != revision) return fail(QStringLiteral("无有效的元件编辑修订。"));
    if (const auto reason = editingRestriction(session,network); !reason.isEmpty()) return fail(reason);
    auto output = LegacyPcbWriter::prepareComponentEdits(session,revision);
    if (!output.succeeded()) return output;
    const auto read = LegacyPcbReader::parse(output.bytes);
    if (!read.succeeded()) return fail(read.error);
    if (const auto reason = checkFields(*read.document); !reason.isEmpty()) return fail(reason);
    if (const auto reason = checkIsolation(*read.document); !reason.isEmpty()) return fail(reason);
    const auto impact = compareLayoutCopper(*session.original(),*read.document,*network);
    if (const auto reason = copperRestriction(impact,session.original()->pads.size()); !reason.isEmpty()) return fail(reason);
    return output;
}

ComponentMovePreflight ComponentMovePreflight::check(const std::shared_ptr<const BoardDocument>& original,
                                                      const std::shared_ptr<const BoardDocument>& current,
                                                      const std::shared_ptr<const Netlist>& network,
                                                      qsizetype componentLine, QPoint delta, int quarterTurns) {
    return Preview(original, current, network, componentLine).evaluate(delta, quarterTurns);
}

ComponentMovePreflight ComponentMovePreflight::check(const BoardEditSession& session,
                                                      const std::shared_ptr<const Netlist>& network,
                                                      qsizetype componentLine, QPoint delta, int quarterTurns) {
    Preview state(session.original(), session.document(), network, componentLine);
    if (session.document() && session.m_componentMoves) {
        // 每笔受检事务都要求前缀已经通过；插入普通操作后，只有撤销回该前缀才可继续。
        const auto& last = session.m_history.at(session.m_history.position() - 1);
        const auto* move = std::get_if<BoardEditSession::ComponentMove>(&last);
        if (!move || !network || move->checkedNetwork.lock() != network) {
            ComponentMovePreflight rejected;
            rejected.m_error = QStringLiteral("连续预检要求上一笔是同一网表下的受检元件变换。");
            rejected.m_impact.error = rejected.m_error;
            return rejected;
        }
        state.m_checkedTurns = session.m_componentTurns;
        state.m_networkDigest = move->networkDigest;
    }
    return state.evaluate(delta, quarterTurns);
}

ComponentMovePreflight::Preview::Preview(std::shared_ptr<const BoardDocument> original,
                                         std::shared_ptr<const BoardDocument> current,
                                         std::shared_ptr<const Netlist> network, qsizetype componentLine)
    : m_original(std::move(original)), m_opening(current), m_current(std::move(current)), m_network(std::move(network)),
      m_line(componentLine) {}

ComponentMovePreflight::Preview::LayoutReport
ComponentMovePreflight::Preview::verifyLayout(const CopperAnalysisLimits& limits) const {
    LayoutReport report;
    const auto fail = [&](const QString& reason) {
        report.error = reason;
        return report;
    };
    if (!m_position || !m_checkedTurns) return fail(QStringLiteral("没有已接受的试摆步骤。"));
    if (!m_network || !m_current || m_network->sha256 != m_networkDigest || !frozenNetwork(*m_network,*m_current))
        return fail(QStringLiteral("外部 NET 与试摆时的声明或摘要不一致。"));
    if (!m_opening->workingRevision || m_current->workingRevision != m_opening->workingRevision)
        return fail(QStringLiteral("工作修订已改变。"));
    {
        const auto start = LegacyPcbWriter::prepare(*m_original, *m_opening);
        if (!start.succeeded()) return fail(start.error);
    }
    if (const auto reason = checkFields(*m_original); !reason.isEmpty()) return fail(reason);
    if (m_opening->tracks.size() != m_current->tracks.size()) return fail(QStringLiteral("试摆期间走线数量改变。"));
    for (qsizetype i = 0; i < m_opening->tracks.size(); ++i) {
        const auto& a = m_opening->tracks.at(i);
        const auto& b = m_current->tracks.at(i);
        if (a.identity != b.identity || a.start.x() != b.start.x() || a.start.y() != b.start.y()
            || a.end.x() != b.end.x() || a.end.y() != b.end.y())
            return fail(QStringLiteral("试摆期间走线身份或端点改变。"));
    }
    report.changedComponents = changes().size();
    if (!report.changedComponents) return fail(QStringLiteral("试摆没有净变化。"));
    const auto output = LegacyPcbWriter::prepareComponentState(*m_original, *m_current, *m_checkedTurns);
    if (!output.succeeded()) return fail(output.error);
    const auto read = LegacyPcbReader::parse(output.bytes, m_original->filePath);
    if (!read.succeeded()) return fail(read.error);
    // 对照实际重读的候选；隔离诊断保留工作快照上的原板行，不采用删线后重排的行号。
    report.impact = compareLayoutCopper(*m_opening, *read.document, *m_network, limits);
    if (const auto reason = copperRestriction(report.impact, m_opening->pads.size()); !reason.isEmpty()) return fail(reason);
    if (const auto reason = checkIsolation(*m_opening); !reason.isEmpty()) return fail(QStringLiteral("原位：") + reason);
    if (const auto reason = checkIsolation(*m_current); !reason.isEmpty()) return fail(QStringLiteral("目标：") + reason);
    report.byteSize = output.bytes.size();
    report.sha256 = output.sha256;
    return report;
}

QList<ComponentMovePreflight::Preview::Change> ComponentMovePreflight::Preview::changes() const {
    QList<Change> result;
    if (!m_position) return result;
    // 首步预检已确认工作板与冻结原板的元件逐一相同；前置自由线编辑不改变元件顺序。
    for (qsizetype i = 0; i < m_current->components.size(); ++i) {
        const auto& c = m_current->components.at(i);
        const auto before = m_original->components.at(i).origin.toPoint();
        const auto after = c.origin.toPoint();
        const auto turns = netQuarterTurns(i);
        if (before != after || turns)
            result.append({c.sourceLine, c.designator, before, after, turns});
    }
    return result;
}

std::shared_ptr<const ComponentMovePreflight::Preview>
ComponentMovePreflight::Preview::selectComponent(qsizetype componentLine) const {
    if (!m_current || componentLine <= 0) return {};
    bool found = false;
    for (const auto& component : m_current->components) {
        if (component.sourceLine != componentLine) continue;
        if (found) return {};
        found = true;
    }
    if (!found) return {};
    auto selected = std::make_shared<Preview>(*this);
    selected->m_line = componentLine;
    return selected;
}

std::shared_ptr<const ComponentMovePreflight::Preview>
ComponentMovePreflight::Preview::replay(bool forward) const {
    if (forward ? !canRedo() : !canUndo()) return {};
    const auto& step = m_history.at(forward ? m_position : m_position - 1);
    if (!m_network || step.checkedNetwork.lock() != m_network || step.networkDigest != m_network->sha256) return {};
    auto board = std::make_shared<BoardDocument>(*m_current);
    if (!step.replay(*board, forward)) return {};
    auto next = std::make_shared<Preview>(*this);
    next->m_current = std::move(board);
    next->m_line = step.sourceLine;
    next->m_position += forward ? 1 : -1;
    // 撤回第一步后，新分支仍须按未试摆的工作板检查；纯平移前缀则是已检查的空转数表。
    if (!next->m_position) next->m_checkedTurns.reset();
    else next->m_checkedTurns = updatedTurns(step.index, step.turns(forward));
    return next;
}

QList<int> ComponentMovePreflight::Preview::updatedTurns(qsizetype index, int quarterTurns) const {
    auto turns = m_checkedTurns.value_or(QList<int>{});
    if (quarterTurns) {
        if (turns.isEmpty()) turns.fill(0, m_current->components.size());
        turns[index] = (turns.at(index) + quarterTurns) % 4;
    }
    return turns;
}

ComponentMovePreflight::Preview::Report ComponentMovePreflight::Preview::compare(QPoint delta, int quarterTurns) const {
    auto next = std::make_shared<Preview>(*this);
    const auto result = evaluate(delta, quarterTurns, next.get());
    return {result.impact(), result.error(), result.ready() ? next : nullptr};
}

ComponentMovePreflight ComponentMovePreflight::Preview::evaluate(QPoint delta, int quarterTurns, Preview* next) const {
    const auto& original = m_original;
    const auto& current = m_current;
    const auto& network = m_network;
    ComponentMovePreflight result;
    const auto fail = [&](const QString& reason) {
        result.m_error = reason;
        if (!result.m_impact.declaredPads && result.m_impact.error.isEmpty()) result.m_impact.error = reason;
        return result;
    };
    if (!current || m_line <= 0 || !network)
        return fail(QStringLiteral("缺少板图、有效元件行或活动网表。"));
    if ((m_checkedTurns || canRedo()) && network->sha256 != m_networkDigest)
        return fail(QStringLiteral("连续预检的网表摘要已改变。"));
    if (quarterTurns < 0 || quarterTurns > 3 || (!quarterTurns && delta.isNull()))
        return fail(QStringLiteral("转角无效，或位移与转角同时为零。"));
    qsizetype index = 0;
    while (index < current->components.size() && current->components[index].sourceLine != m_line) ++index;
    if (index == current->components.size()) return fail(QStringLiteral("找不到该原始元件行。"));
    // 即使不在预检范围，仍保留原有的只读铜比较，不把两种结果互相替代。
    result.m_impact = compareComponentCopper(*current, index, delta, *network, {}, quarterTurns);
    const auto& impact = result.m_impact;
    if (current->embeddedNetlist || network->embedded) return fail(QStringLiteral("含板内 NETDEF，仅支持比较。"));
    if (!impact.error.isEmpty()) return fail(impact.error);
    if (!original || original->workingRevision || !current->workingRevision)
        return fail(QStringLiteral("缺少冻结原板或当前工作修订。"));
    if (!frozenNetwork(*network,*current)) return fail(QStringLiteral("外部 NET 与冻结字节不符，或元件声明未完整匹配板图。"));
    if (const auto reason = copperRestriction(impact, current->pads.size()); !reason.isEmpty()) return fail(reason);
    {
        const auto base = m_checkedTurns ? LegacyPcbWriter::prepareComponentState(*original, *current, *m_checkedTurns)
                                         : LegacyPcbWriter::prepare(*original, *current);
        if (!base.succeeded()) return fail(base.error);
    }
    if (const auto reason = checkFields(*original); !reason.isEmpty()) return fail(reason);
    if (const auto reason = checkIsolation(*current, index); !reason.isEmpty()) return fail(QStringLiteral("原位：") + reason);
    BoardDocument target = *current;
    if (!transformComponentGeometry(target, index, delta, quarterTurns)) return fail(QStringLiteral("变换后坐标无效。"));
    if (const auto reason = checkIsolation(target, index); !reason.isEmpty()) return fail(QStringLiteral("目标：") + reason);
    auto turns = updatedTurns(index, quarterTurns);
    const auto output = LegacyPcbWriter::prepareComponentState(*original, target, turns);
    if (!output.succeeded()) return fail(output.error);
    if (next) {
        next->m_current = std::make_shared<const BoardDocument>(std::move(target));
        next->m_checkedTurns = std::move(turns);
        next->m_networkDigest = network->sha256;
        next->m_history.resize(m_position);
        next->m_history.append(BoardEditSession::ComponentMove{index, m_line, current->components.at(index).origin,
                                                               delta, quarterTurns, network, network->sha256});
        ++next->m_position;
    }
    result.m_original = original;
    result.m_current = current;
    result.m_network = network;
    result.m_boardDigest = original->sha256;
    result.m_networkDigest = network->sha256;
    result.m_revision = current->workingRevision;
    result.m_line = m_line;
    result.m_delta = delta;
    result.m_quarterTurns = quarterTurns;
    return result;
}

bool ComponentMovePreflight::apply(BoardEditSession& session, const std::shared_ptr<const Netlist>& network,
                                   QString* error) const {
    if (!ready() || !network || !session.document() || !session.original() || m_original.lock() != session.original()
        || m_current.lock() != session.document() || m_network.lock() != network || session.revision() != m_revision
        || session.document()->workingRevision != m_revision || m_boardDigest != session.original()->sha256
        || m_networkDigest != network->sha256) {
        if (error) *error = ready() ? QStringLiteral("预检的板图、网表或修订已失效。") : m_error;
        return false;
    }
    const auto fresh = check(session, network, m_line, m_delta, m_quarterTurns);
    if (!fresh.ready()) {
        if (error) *error = fresh.error();
        return false;
    }
    return session.transformComponent(m_line, m_revision, m_delta, m_quarterTurns, error, network);
}
}

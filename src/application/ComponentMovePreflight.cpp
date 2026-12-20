#include "application/ComponentMovePreflight.h"
#include "application/BoardEditSession.h"
#include "io/LegacyNetlistReader.h"
#include "io/LegacyPcbReader.h"
#include "io/LegacyPcbWriter.h"
#include <QSet>

namespace pt {
namespace {
// 只接受纯节点声明。显示名、文件路径或摘要相同都不能替代节点与冻结输入的逐项核对。
bool frozenNodes(const Netlist& network) {
    if (network.embedded || !network.components.isEmpty()) return false;
    const auto read = LegacyNetlistReader::parse(network.sourceBytes, network.filePath);
    if (!read.succeeded() || !read.netlist->components.isEmpty() || read.netlist->sha256 != network.sha256
        || read.netlist->nets.size() != network.nets.size()) return false;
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

QString checkFields(const BoardDocument& original) {
    const auto& raw = original.sourceBytes;
    const auto read = LegacyPcbReader::parseWithLayout(raw, original.filePath);
    if (!read.succeeded()) return read.error;
    const auto& board = *read.document;
    if (board.pads.size() + board.tracks.size() > 4000 || board.components.size() > board.pads.size())
        return QStringLiteral("预检要求每个元件有焊盘，且整板焊盘和走线合计不超过 4000 个。");
    if (!board.vias.isEmpty() || !board.arcs.isEmpty() || !board.fills.isEmpty() || !board.texts.isEmpty())
        return QStringLiteral("仅预检隐藏双标签、只含矩形焊盘的元件和顶层自由走线。");
    for (const auto& t : board.tracks)
        if (t.source.component >= 0 || t.extra || t.layer != 1 || t.start == t.end)
            return QStringLiteral("只接受非零长度、六字段的顶层自由走线。");
    for (const auto& p : board.pads)
        if (p.source.component < 0 || p.layer != 1 || p.shape != 2 || p.drill || p.planeFlags != 1
            || p.name.trimmed().isEmpty() || p.name.contains(QChar::ReplacementCharacter))
            return QStringLiteral("仅预检有明确引脚名、平面标志为 1 的元件顶层实心矩形焊盘。");
    auto style = [&](qsizetype begin, qsizetype end) {
        const auto fields = raw.mid(begin, end - begin).simplified().split(' ');
        return fields.size() == 6 && fields[2] == "10" && fields[3] == "0" && fields[4] == "1" && fields[5] == "7";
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
QString checkIsolation(const BoardDocument& board, qsizetype index) {
    for (const auto& pad : board.pads) {
        if (pad.source.component != index) continue;
        const auto box = padBox(pad);
        for (const auto& other : board.pads)
            if (&pad != &other && touches(box, padBox(other)))
                return QStringLiteral("第 %1 行焊盘与第 %2 行焊盘外框接触或重叠。").arg(pad.source.line).arg(other.source.line);
        for (const auto& t : board.tracks) {
            const auto radius = t.width / 2.0;
            const auto bounds = QRectF(t.start, t.end).normalized().adjusted(-radius, -radius, radius, radius);
            if (touches(box, bounds))
                return QStringLiteral("第 %1 行焊盘与第 %2 行自由走线外框接触或重叠。").arg(pad.source.line).arg(t.source.line);
        }
    }
    return {};
}
}

ComponentMovePreflight ComponentMovePreflight::check(const std::shared_ptr<const BoardDocument>& original,
                                                      const std::shared_ptr<const BoardDocument>& current,
                                                      const std::shared_ptr<const Netlist>& network,
                                                      qsizetype componentLine, QPoint delta, int quarterTurns) {
    ComponentMovePreflight result;
    const auto fail = [&](const QString& reason) {
        result.m_error = reason;
        if (!result.m_impact.declaredPads && result.m_impact.error.isEmpty()) result.m_impact.error = reason;
        return result;
    };
    if (!current || componentLine <= 0 || !network)
        return fail(QStringLiteral("缺少板图、有效元件行或活动网表。"));
    if (quarterTurns < 0 || quarterTurns > 3 || (!quarterTurns && delta.isNull()))
        return fail(QStringLiteral("转角无效，或位移与转角同时为零。"));
    qsizetype index = 0;
    while (index < current->components.size() && current->components[index].sourceLine != componentLine) ++index;
    if (index == current->components.size()) return fail(QStringLiteral("找不到该原始元件行。"));
    // 即使不在预检范围，仍保留原有的只读铜比较，不把两种结果互相替代。
    result.m_impact = compareComponentCopper(*current, index, delta, *network, {}, quarterTurns);
    const auto& impact = result.m_impact;
    if (current->embeddedNetlist || network->embedded) return fail(QStringLiteral("含板内 NETDEF，仅支持比较。"));
    if (!impact.error.isEmpty()) return fail(impact.error);
    if (!original || original->workingRevision || !current->workingRevision)
        return fail(QStringLiteral("缺少冻结原板或当前工作修订。"));
    if (!frozenNodes(*network)) return fail(QStringLiteral("仅预检与冻结字节一致、只含节点声明的外部 NET。"));
    if (impact.declaredPads != current->pads.size()) return fail(QStringLiteral("外部 NET 未逐一覆盖全部焊盘。"));
    if (impact.existingCrossNet)
        return fail(QStringLiteral("原位已存在跨网连接：%1 对，即使数量不变也不接受。").arg(impact.existingCrossNet));
    if (impact.uncertainPairs) return fail(QStringLiteral("原位或目标有无法确定的焊盘对。"));
    if (impact.addedCrossNet || impact.removedCrossNet || impact.lostSameNet || impact.gainedSameNet)
        return fail(QStringLiteral("变换会改变声明焊盘之间的连接。"));
    if (const auto base = LegacyPcbWriter::prepare(*original, *current); !base.succeeded()) return fail(base.error);
    if (const auto reason = checkFields(*original); !reason.isEmpty()) return fail(reason);
    if (const auto reason = checkIsolation(*current, index); !reason.isEmpty()) return fail(QStringLiteral("原位：") + reason);
    BoardDocument target = *current;
    if (!transformComponentGeometry(target, index, delta, quarterTurns)) return fail(QStringLiteral("变换后坐标无效。"));
    if (const auto reason = checkIsolation(target, index); !reason.isEmpty()) return fail(QStringLiteral("目标：") + reason);
    // 普通 prepare 已排除当前元件的净变化，只有目标实例相对原板转动。
    QList<int> turns;
    if (quarterTurns) {
        turns.fill(0, target.components.size());
        turns[index] = quarterTurns;
    }
    const auto output = LegacyPcbWriter::prepareComponentState(*original, target, turns);
    if (!output.succeeded()) return fail(output.error);
    result.m_original = original;
    result.m_current = current;
    result.m_network = network;
    result.m_boardDigest = original->sha256;
    result.m_networkDigest = network->sha256;
    result.m_revision = current->workingRevision;
    result.m_line = componentLine;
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
    const auto fresh = check(session.original(), session.document(), network, m_line, m_delta, m_quarterTurns);
    if (!fresh.ready()) {
        if (error) *error = fresh.error();
        return false;
    }
    if (m_quarterTurns) return session.rotateComponent(m_line, m_revision, m_delta, m_quarterTurns, error);
    return session.moveComponent(m_line, m_revision, m_delta, error);
}
}

#include "io/StudioEdif.h"
#include "io/LegacyNetlistReader.h"
#include "io/NewFile.h"
#include <QHash>
#include <QSet>

namespace pt {
namespace {
bool plain(const QString& text) {
    if (text.size() > 255) return false;
    for (auto ch : text) if (ch.unicode() < 32 || ch.unicode() > 126 || ch == '"' || ch == '%') return false;
    return true;
}
}
StudioOutput netToEdif(const Netlist& netlist) {
    const auto fail = [](const QString& error) { return StudioOutput{{},{},error}; };
    if (netlist.components.isEmpty() || netlist.components.size() > 4096 || netlist.nets.isEmpty() || netlist.nets.size() > 8192)
        return fail(QStringLiteral("需要有元件声明和网络的 NET，最多 4096 件、8192 网。"));
    QHash<QString,qsizetype> ids;
    QList<QMap<QString,int>> pins(netlist.components.size());
    for (qsizetype i = 0; i < netlist.components.size(); ++i) {
        const auto& c = netlist.components.at(i);
        if (c.designator.isEmpty() || c.designator.contains(' ') || ids.contains(c.designator) || !plain(c.designator)
            || !plain(c.footprint) || !plain(c.comment) || !c.additionalFields.isEmpty())
            return fail(QStringLiteral("元件声明重复、字段过长或含未支持的字符和附加字段：") + c.designator);
        ids.insert(c.designator,i);
    }
    QSet<QString> names, nodes;
    QByteArray connections;
    for (qsizetype n = 0; n < netlist.nets.size(); ++n) {
        const auto& net = netlist.nets.at(n);
        if (net.name.isEmpty() || !plain(net.name) || names.contains(net.name) || net.nodes.isEmpty()
            || !net.metadata.isEmpty() || !net.metadataBlocks.isEmpty()) return fail(QStringLiteral("网络名重复、网络为空或存在不支持的元数据。"));
        names.insert(net.name);
        connections += "     (net (rename N" + QByteArray::number(n+1) + " \"" + net.name.toLatin1() + "\") (joined\r\n";
        for (const auto& node : net.nodes) {
            if (nodes.size() >= 20000 || !plain(node.token) || node.token.contains(' ') || nodes.contains(node.token))
                return fail(QStringLiteral("节点超限、重复或标识不合法：") + node.token);
            nodes.insert(node.token);
            qsizetype owner = -1;
            QString pin;
            for (qsizetype j = 1; j+1 < node.token.size(); ++j) {
                if (node.token.at(j) != '-') continue;
                const auto it = ids.constFind(node.token.left(j));
                if (it == ids.cend()) continue;
                if (owner != -1) return fail(QStringLiteral("节点有多个可能位号：") + node.token);
                owner = it.value();
                pin = node.token.mid(j+1);
            }
            if (owner < 0) return fail(QStringLiteral("缺少节点对应的元件声明：") + node.token);
            const int port = int(pins.at(owner).size()) + 1;
            pins[owner].insert(pin,port);
            connections += "      (portRef P" + QByteArray::number(port) + " (instanceRef I" + QByteArray::number(owner+1) + "))\r\n";
        }
        connections += "     ))\r\n";
    }
    QByteArray bytes = "(edif PT_RENEW\r\n (edifVersion 2 0 0)\r\n (edifLevel 0)\r\n (keywordMap (keywordLevel 0))\r\n"
                       " (library PARTS (edifLevel 0) (technology (numberDefinition))\r\n";
    QByteArray instances;
    for (qsizetype i = 0; i < pins.size(); ++i) {
        const auto& c = netlist.components.at(i);
        const auto id = QByteArray::number(i+1);
        bytes += "  (cell C" + id + " (cellType GENERIC) (view V (viewType NETLIST) (interface\r\n";
        for (auto it = pins.at(i).cbegin(); it != pins.at(i).cend(); ++it)
            bytes += "   (port (rename P" + QByteArray::number(it.value()) + " \"" + it.key().toLatin1() + "\"))\r\n";
        bytes += "  )))\r\n";
        instances += "     (instance (rename I" + id + " \"" + c.designator.toLatin1() + "\") (viewRef V (cellRef C" + id + "))\r\n"
            "      (property FOOTPRINT (string \"" + c.footprint.toLatin1() + "\")) (property COMMENT_TEXT (string \"" + c.comment.toLatin1() + "\")))\r\n";
    }
    bytes += "  (cell TOP (cellType GENERIC) (view MAIN (viewType NETLIST) (interface)\r\n    (contents\r\n";
    bytes += instances + connections + "    )))\r\n )\r\n (design BOARD (cellRef TOP (libraryRef PARTS)))\r\n)\r\n";
    if (bytes.size() > 8*1024*1024) return fail(QStringLiteral("EDIF 输出超过 8 MiB。"));
    return {bytes,QStringLiteral("EDIF 2.0.0 · %1 个元件、%2 个网络、%3 个节点。仅转换显式声明和连接，不推断信号方向。")
        .arg(ids.size()).arg(names.size()).arg(nodes.size()),{}};
}

QString convertNetworkFile(const QString& source, const QString& target) {
    const auto read = LegacyNetlistReader::readFile(source);
    if (!read.succeeded()) return read.error;
    const auto out = netToEdif(*read.netlist);
    if (!out.error.isEmpty()) return out.error;
    return writeNewFile(target,QStringLiteral("edf"),out.bytes);
}
}

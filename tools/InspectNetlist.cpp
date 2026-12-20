#include "io/LegacyNetlistReader.h"
#include "io/LegacyPcbReader.h"
#include "application/NetlistMapping.h"
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QHash>
#include <iostream>

namespace {
QJsonObject assignedPadFootprints(const pt::Netlist& net,const pt::BoardDocument& board,const pt::NetlistMapping& mapping) {
    enum class Match { Same, Different, Unknown, Undeclared };
    QHash<QString,QString> footprints;
    for (const auto& declaration:net.components) footprints.insert(declaration.designator,declaration.footprint);
    QList<Match> owners;
    owners.reserve(board.components.size());
    for (const auto& part:board.components) {
        const auto it=footprints.constFind(part.designator);
        if (it==footprints.cend()) owners.append(Match::Undeclared);
        else if (it->trimmed().isEmpty() || part.footprint.trimmed().isEmpty() || part.footprint.contains(QChar::ReplacementCharacter))
            owners.append(Match::Unknown);
        else owners.append(*it==part.footprint ? Match::Same : Match::Different);
    }
    // uniquePads 已排除重复声明、歧义与跨网冲突，并去掉同网重复节点。
    qint64 same=0,different=0,unknown=0,undeclared=0,affectedNets=0;
    for (const auto& mapped:mapping.nets) {
        const auto before=different;
        for (const auto index:mapped.uniquePads) {
            switch (owners.at(board.pads.at(index).source.component)) {
            case Match::Same: ++same; break;
            case Match::Different: ++different; break;
            case Match::Unknown: ++unknown; break;
            case Match::Undeclared: ++undeclared; break;
            }
        }
        if (different!=before) ++affectedNets;
    }
    return {{"same_name",same},{"different_name",different},{"unknown_name",unknown},{"undeclared",undeclared},
            {"nets_with_different_name",affectedNets}};
}
}

int main(int argc,char** argv) {
    QCoreApplication app(argc,argv);const auto args=app.arguments();
    if (args.size()<2 || args.size()>3) { std::cerr<<"用法：pt-netlist-check <NET> [PCB]\n";return 1; }
    const auto net=pt::LegacyNetlistReader::readFile(args[1]);
    if (!net.succeeded()) { std::cout<<QJsonDocument(QJsonObject{{"error",net.error}}).toJson().constData();return 1; }
    pt::BoardReadResult board;
    if (args.size()==3) { board=pt::LegacyPcbReader::readFile(args[2]);if (!board.succeeded()) {std::cout<<QJsonDocument(QJsonObject{{"error",board.error}}).toJson().constData();return 1;} }
    const auto mapping=pt::mapNetlist(*net.netlist,board.document.get());qsizetype nodes=0;for (const auto& n:net.netlist->nets) nodes+=n.nodes.size();
    const QJsonObject result{{"sha256",net.netlist->sha256},{"components",qint64(net.netlist->components.size())},{"nets",qint64(mapping.nets.size())},
        {"nodes",qint64(nodes)},{"board_loaded",board.succeeded()},{"resolved",qint64(mapping.resolved)},{"missing",qint64(mapping.missing)},
        {"board_sha256",board.document ? QJsonValue(board.document->sha256) : QJsonValue(QJsonValue::Null)},
        {"assigned_pad_footprints",board.document ? QJsonValue(assignedPadFootprints(*net.netlist,*board.document,mapping)) : QJsonValue(QJsonValue::Null)},
        {"ambiguous",qint64(mapping.ambiguous)},{"conflicting",qint64(mapping.conflicting)},{"duplicates",qint64(mapping.duplicates)},
        {"diagnostics",QJsonArray::fromStringList(mapping.diagnostics)},{"notice",QStringLiteral("仅引脚归属映射，不是铜线连通或 DRC 检查。")}};
    std::cout<<QJsonDocument(result).toJson().constData();return mapping.missing || mapping.ambiguous || mapping.conflicting?2:0;
}

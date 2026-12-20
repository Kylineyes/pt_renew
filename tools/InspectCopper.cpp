#include "geometry/CopperConnectivity.h"
#include "io/LegacyPcbReader.h"
#include "io/LegacyNetlistReader.h"
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>
#include <QMap>
#include <iostream>
#include <tuple>

namespace {
QJsonArray padStacks(const pt::BoardDocument& board,const pt::CopperAnalysis& analysis) {
    // 过孔记录没有层号或平面标志；内部哨兵 0 不属于 PCB 合法层号。
    using Key=std::tuple<int,int,bool>;
    struct Counts { qint64 input=0,modeled=0; };
    QMap<Key,Counts> counts;
    const auto padKey=[](const pt::Pad& pad) { return Key{pad.layer,pad.planeFlags,pad.drill>0}; };
    const auto viaKey=[](const pt::Via& via) { return Key{0,0,via.drill>0}; };
    for (const auto& pad:board.pads) ++counts[padKey(pad)].input;
    for (const auto& via:board.vias) ++counts[viaKey(via)].input;
    for (const auto& id:analysis.modeledPadsAndVias) {
        const auto key=id.kind==pt::PrimitiveKind::Pad ? padKey(board.pads.at(id.index)) : viaKey(board.vias.at(id.index));
        ++counts[key].modeled;
    }
    QJsonArray rows;
    for (auto it=counts.cbegin();it!=counts.cend();++it) {
        const auto& [layer,flags,drilled]=it.key();
        rows.append(QJsonObject{{"kind",layer ? "pad" : "via"},{"layer",layer ? QJsonValue(layer) : QJsonValue(QJsonValue::Null)},
            {"plane_flags",layer ? QJsonValue(flags) : QJsonValue(QJsonValue::Null)},{"drilled",drilled},
            {"input_count",it->input},{"modeled_count",it->modeled}});
    }
    return rows;
}
}

int main(int argc,char** argv) {
    QCoreApplication application(argc,argv);const auto args=application.arguments();
    if (args.size()<2 || args.size()>3) { std::cerr<<"用法：pt-copper-check <PCB> [NET；省略则使用板内 NETDEF]\n";return 1; }
    const auto board=pt::LegacyPcbReader::readFile(args[1]);
    if (!board.succeeded()) { std::cout<<QJsonDocument(QJsonObject{{"error",board.error}}).toJson().constData();return 1; }
    auto network=board.document->embeddedNetlist;
    if (args.size()==3) {
        const auto input=pt::LegacyNetlistReader::readFile(args[2]);
        if (!input.succeeded()) { std::cout<<QJsonDocument(QJsonObject{{"error",input.error}}).toJson().constData();return 1; }
        network=input.netlist;
    }
    if (!network || network->nets.isEmpty()) { std::cout<<QJsonDocument(QJsonObject{{"error",QStringLiteral("没有可用网络，请指定 NET 或提供含 NETDEF 的板图。")}}).toJson().constData();return 1; }
    const auto result=pt::analyzeCopper(*board.document,*network);QJsonArray nets;
    int connected=0,separated=0,unknown=0;
    for (qsizetype i=0;i<result.nets.size();++i) {
        const auto& net=result.nets[i];
        QString state;
        if (net.state==pt::CopperNetState::Connected) { ++connected;state=QStringLiteral("connected_in_model"); }
        else if (net.state==pt::CopperNetState::Separated) { ++separated;state=QStringLiteral("separated_in_model"); }
        else { ++unknown;state=QStringLiteral("indeterminate"); }
        nets.append(QJsonObject{{"name",net.name},{"source_line",qint64(network->nets[i].sourceLine)},
            {"state",state},{"pads",qint64(net.padCount)},
            {"definite_groups",qint64(net.definiteGroups)},{"possible_groups",qint64(net.possibleGroups)},{"reason",net.reason}});
    }
    const auto contacts=[](const QList<pt::CopperContact>& groups) {
        QJsonArray rows;
        for (const auto& contact:groups) {
            QJsonArray indices;for (const auto pad:contact.pads) indices.append(qint64(pad+1));
            rows.append(QJsonObject{{"nets",QJsonArray::fromStringList(contact.nets)},{"pad_numbers_1_based",indices},
                {"pad_identities",QJsonArray::fromStringList(contact.identities)},{"pad_nets",QJsonArray::fromStringList(contact.padNets)}});
        }
        return rows;
    };
    QJsonArray coverageIssues;
    for (const auto& issue:result.coverageIssues) {
        QString kind;
        switch (issue.primitive.kind) {
        case pt::PrimitiveKind::Track:kind=QStringLiteral("track");break;
        case pt::PrimitiveKind::Pad:kind=QStringLiteral("pad");break;
        case pt::PrimitiveKind::Via:kind=QStringLiteral("via");break;
        case pt::PrimitiveKind::Arc:kind=QStringLiteral("arc");break;
        case pt::PrimitiveKind::Fill:kind=QStringLiteral("fill");break;
        case pt::PrimitiveKind::Text:kind=QStringLiteral("text");break;
        }
        if (issue.primitive.index<0) kind=QStringLiteral("analysis");
        coverageIssues.append(QJsonObject{{"kind",kind},{"primitive_number_1_based",qint64(issue.primitive.index+1)},
            {"layer",issue.layer},{"source_line",qint64(issue.source.line)},
            {"component_number_1_based",qint64(issue.source.component+1)},
            {"object",issue.object},{"reason",issue.reason}});
    }
    const QJsonObject output{{"board_sha256",board.document->sha256},{"netlist_sha256",network->sha256},
        {"coverage_complete",result.coverageComplete},{"limit_reached",result.limitReached},{"connected",connected},
        {"separated",separated},{"indeterminate",unknown},{"cross_net_contact_groups",qint64(result.crossNetContacts.size())},
        {"modeled_copper_elements",qint64(result.copperElements)},{"pad_stacks",padStacks(*board.document,result)},
        {"pair_checks",qint64(result.pairChecks)},{"nets",nets},{"cross_net_contacts",contacts(result.crossNetContacts)},
        {"uncertain_cross_net_groups",qint64(result.uncertainCrossNetContacts.size())},
        {"uncertain_cross_net_contacts",contacts(result.uncertainCrossNetContacts)},
        {"coverage_issue_count",qint64(result.coverageIssueCount)},
        {"coverage_issues_omitted",qint64(result.coverageIssueCount-result.coverageIssues.size())},
        {"coverage_issues",coverageIssues},
        {"limitations",QJsonArray::fromStringList(result.limitations)},
        {"notice",QStringLiteral("理想镀通孔及受限几何模型，不是完整 DRC；退出码 0 也不代表制造验收通过。")}};
    std::cout<<QJsonDocument(output).toJson().constData();
    if (!result.coverageComplete || unknown>0 || !result.uncertainCrossNetContacts.isEmpty()) return 3;
    return separated>0 || !result.crossNetContacts.isEmpty()?2:0;
}

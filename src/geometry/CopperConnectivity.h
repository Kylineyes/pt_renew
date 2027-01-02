#pragma once

#include "application/NetlistMapping.h"
#include <QSet>
#include <optional>
#include <utility>

namespace pt {

enum class WireBias { Shortest, Horizontal, Vertical };
struct Airwire {
    qsizetype a, b, net;
};
struct NetworkLength {
    std::optional<double> copperMil, airwireMil;
};
struct AirwirePlan {
    QList<Airwire> edges;
    QString error;
    qsizetype skipped = 0;
    QList<NetworkLength> lengths;
};
QString networkLengthsText(const Netlist& netlist, const AirwirePlan& plan);
AirwirePlan planAirwires(const BoardDocument& board, const Netlist& netlist, WireBias bias = WireBias::Shortest);

enum class CopperNetState { Connected, Separated, Indeterminate };
struct CopperNetResult {
    QString name;
    CopperNetState state=CopperNetState::Indeterminate;
    qsizetype padCount=0;
    qsizetype definiteGroups=0,possibleGroups=0;
    QString reason;
};
struct CopperContact {
    QStringList nets;
    QList<qsizetype> pads;
    // nets 是去重后的网络集合；逐盘归属按 pads 和 identities 的顺序记录。
    QStringList identities,padNets;
};
struct CopperCoverageIssue {
    PrimitiveId primitive;
    PrimitiveSource source;
    int layer=0;
    QString object,reason;
};
inline constexpr qsizetype maximumCopperCoverageIssues=200;
struct CopperAnalysis {
    QList<CopperNetResult> nets;
    QList<CopperCoverageIssue> coverageIssues;
    qsizetype coverageIssueCount=0;
    QList<CopperContact> crossNetContacts,uncertainCrossNetContacts;
    QStringList limitations;
    qsizetype copperElements=0,pairChecks=0;
    // 只记录已入图的物理对象；覆盖问题可能对应入图对象，也可能被限额截断。
    QList<PrimitiveId> modeledPadsAndVias;
    bool coverageComplete=true;
    bool limitReached=false;
};
struct CopperAnalysisLimits {
    qsizetype maximumElements=4000;
    qsizetype maximumPairChecks=250000;
    qint64 maximumMilliseconds=10000;
};

// 用内接/外接多边形建立两个接触图；边界接触只进入“可能图”，避免近似误报通过。
CopperAnalysis analyzeCopper(const BoardDocument& board,const Netlist& netlist,
                            const CopperAnalysisLimits& limits={});
struct CopperOwnership {
    QString error;
    QMap<qsizetype,qsizetype> padGroups, viaGroups, trackGroups;
    QMap<std::pair<PrimitiveKind,qsizetype>,qsizetype> owners;
    qsizetype owner(PrimitiveId id) const { return owners.value({id.kind,id.index},-1); }
    // 只读诊断保留局部分组；不放宽上面的整板编辑归属门禁，error 时也不得用于写入。
    QMap<std::pair<PrimitiveKind,qsizetype>,QSet<qsizetype>> inspectionGroups;
    QMap<qsizetype,QSet<qsizetype>> inspectionNets;
    QSet<qsizetype> uncertainGroups;
    QMap<qsizetype,QStringList> inspectionIssues;
    bool inspectionComplete=false;
    QString inspectionError;
};
struct CopperIdentification {
    QString text;
    // 仅唯一、无冲突的支持模型归属允许定位网络；引脚声明另行展示。
    qsizetype net=-1;
};
CopperIdentification identifyCopper(const BoardDocument& board, const Netlist* netlist,
                                    const NetlistMapping& mapping, const CopperOwnership* ownership, PrimitiveId id);
CopperOwnership copperOwnership(const BoardDocument& board, const Netlist& netlist, const CopperAnalysisLimits& limits = {},
                                CopperAnalysis* report = nullptr);

struct CopperNetlistDraft {
    QByteArray bytes;
    QString error;
    qsizetype nets = 0, connectedPins = 0, isolatedPins = 0;
};
CopperNetlistDraft deriveCopperNetlist(const BoardDocument& board, const CopperAnalysisLimits& limits = {});

struct ComponentCopperImpact {
    QString error;
    qsizetype declaredPads = 0;
    qsizetype lostSameNet = 0, gainedSameNet = 0;
    qsizetype addedCrossNet = 0, removedCrossNet = 0;
    qsizetype uncertainPairs = 0;
    qsizetype existingCrossNet = 0;
    QString example;
};

// 只比较所选网表已声明的无序焊盘对；任一侧不确定时不计作明确变化。
ComponentCopperImpact compareComponentCopper(const BoardDocument& board, qsizetype index, QPoint delta,
                                             const Netlist& netlist, const CopperAnalysisLimits& limits = {},
                                             int quarterTurns = 0);
// 前后布局须保持元件及焊盘顺序与归属；前置走线删除可使重读行号变化。
ComponentCopperImpact compareLayoutCopper(const BoardDocument& board, const BoardDocument& target,
                                          const Netlist& netlist, const CopperAnalysisLimits& limits = {});
QString copperCoverageIssueText(const CopperCoverageIssue& issue);
QString copperAnalysisText(const CopperAnalysis& analysis);

}

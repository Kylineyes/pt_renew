#include "geometry/StudioStack.h"
#include "geometry/CopperConnectivity.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <cmath>

namespace pt {
namespace {
QString checkConfig(const PlaneConfig& config, const Netlist& net) {
    if (config.ground.isEmpty() && config.power.isEmpty()) return QStringLiteral("至少要分配一个地层或电源层网络。");
    if (config.ground == config.power) return QStringLiteral("地层和电源层不能选同一网络。");
    if (config.inset < 10 || config.inset > 1000 || config.gap < 1 || config.gap > 500)
        return QStringLiteral("板边内缩或避空间距超限。");
    if (config.groundSpoke < 0 || config.groundSpoke > 100 || config.powerSpoke < 0 || config.powerSpoke > 100
        || (config.ground.isEmpty() && config.groundSpoke) || (config.power.isEmpty() && config.powerSpoke))
        return QStringLiteral("热焊盘桥宽须在 1–100 mil 内，未分配网络时应为 0。");
    QSet<QString> names;
    for (const auto& n : net.nets) {
        if (n.name.trimmed().isEmpty() || names.contains(n.name)) return QStringLiteral("网表有空名或重名网络。");
        names.insert(n.name);
    }
    for (const auto& name : {config.ground,config.power})
        if (!name.isEmpty() && !names.contains(name)) return QStringLiteral("找不到指定的网络：") + name;
    return {};
}
}

QByteArray PlaneConfig::encode(const BoardDocument& board, const Netlist& net) const {
    if (board.sha256.size() != 64 || net.sha256.size() != 64 || !checkConfig(*this,net).isEmpty()) return {};
    QJsonObject obj{{"format","PT Renew Planes 1"},{"pcb",board.sha256},{"net",net.sha256},
        {"ground",ground},{"power",power},{"inset",inset},{"gap",gap}};
    if (groundSpoke || powerSpoke) {
        obj.insert("format","PT Renew Planes 2");
        obj.insert("groundSpoke",groundSpoke);
        obj.insert("powerSpoke",powerSpoke);
    }
    return QJsonDocument(obj).toJson();
}

std::optional<PlaneConfig> PlaneConfig::decode(const QByteArray& bytes, const BoardDocument& board, const Netlist& net) {
    if (bytes.isEmpty() || bytes.size() > 16384) return {};
    const auto obj = QJsonDocument::fromJson(bytes).object();
    PlaneConfig v{obj.value("ground").toString(),obj.value("power").toString(),obj.value("inset").toInt(-1),obj.value("gap").toInt(-1)};
    if (obj.value("format").toString() == "PT Renew Planes 2") {
        v.groundSpoke = obj.value("groundSpoke").toInt(-1);
        v.powerSpoke = obj.value("powerSpoke").toInt(-1);
    }
    if (v.encode(board,net) != bytes) return {};
    return v;
}

StudioOutput planeArtwork(const StackLayer& layer, bool metric) {
    if ((layer.number != 9 && layer.number != 10) || !layer.area.isValid() || layer.holes.isEmpty() || !layer.connections)
        return {{},{},QStringLiteral("未取得可输出的独立内平面。")};
    const qint64 factor = metric ? 25400 : 1000;
    const auto size = [factor](qreal mil) {
        const auto n = qRound64(mil*factor);
        return QByteArray::number(n/1000000) + '.' + QByteArray::number(n%1000000).rightJustified(6,'0');
    };
    QByteArray head = "G04 PT Renew internal plane review L" + QByteArray::number(layer.number) + "*\r\n%FSLAX46Y46*%\r\n";
    head += metric ? "%MOMM*%\r\n" : "%MOIN*%\r\n";
    QMap<QByteArray,int> apertures;
    QByteArray body;
    const auto flash = [&](const QByteArray& aperture, QPointF p) {
        if (!apertures.contains(aperture)) {
            const auto code = 10 + int(apertures.size());
            apertures.insert(aperture,code);
            head += "%ADD" + QByteArray::number(code) + aperture + "*%\r\n";
        }
        body += 'D' + QByteArray::number(apertures.value(aperture)) + "*\r\nX" + QByteArray::number(qRound64(p.x()*factor))
            + 'Y' + QByteArray::number(qRound64(p.y()*factor)) + "D03*\r\n";
    };
    const auto rect = [&](QRectF box) { flash("R," + size(box.width()) + 'X' + size(box.height()),box.center()); };
    body += "%LPD*%\r\n";
    rect(layer.area);
    body += "%LPC*%\r\n";
    int clears = 0, reliefs = 0;
    for (const auto& hole : layer.holes) {
        if (hole.direct) continue;
        flash("C," + size(hole.diameter),hole.center);
        ++clears;
    }
    body += "%LPD*%\r\n";
    for (const auto& hole : layer.holes) {
        if (!hole.spoke) continue;
        flash("C," + size(hole.land),hole.center);
        rect(hole.horizontalBridge());
        rect(hole.verticalBridge());
        ++reliefs;
    }
    if (apertures.size() > 990) return {{},{},QStringLiteral("所需光圈超过 990 个。")};
    return {head + body + "M02*\r\n",QStringLiteral("第 %1 层：避空 %2 处，热焊盘 %3 个。钻孔另存，非生产验证。")
        .arg(layer.number).arg(clears).arg(reliefs),{}};
}

double PlaneHole::reach() const {
    return spoke ? std::hypot(diameter/2.0+1,spoke/2.0) : diameter/2.0;
}

PlaneStack buildPlaneStack(const StudioDocument& document, const BoardDocument& board, const Netlist& net, const PlaneConfig& config) {
    const auto fail = [](const QString& error) { return PlaneStack{error,{}}; };
    if (const auto error = checkConfig(config,net); !error.isEmpty()) return fail(error);
    if (board.sourceBytes.isEmpty() || document.encode() != board.sourceBytes) return fail(QStringLiteral("平面快照与板图不一致。"));
    if (!document.outline.isEmpty()) return fail(QStringLiteral("当前内平面仅支持矩形板。"));
    for (const auto& zone : document.zones) if (zone.layer == 12) return fail(QStringLiteral("存在禁布区，请勿将其忽略为连续内平面。"));
    const QRectF area(config.inset,config.inset,document.width-2*config.inset,document.height-2*config.inset);
    if (!area.isValid()) return fail(QStringLiteral("板边内缩后没有可用平面。"));
    const auto ownership = copperOwnership(board,net);
    if (!ownership.error.isEmpty()) return fail(ownership.error);
    const auto mapping = mapNetlist(net,&board);
    if (!mapping.diagnostics.isEmpty()) return fail(QStringLiteral("请先处理网表诊断：") + mapping.diagnostics.first());
    QHash<qsizetype,QString> explicitNets;
    for (const auto& n : mapping.nets) for (auto index : n.uniquePads) explicitNets.insert(index,n.name);
    struct Hole { QPoint center; int outer, drill; QString name, owner; bool round = false, via = false; };
    QList<Hole> holes;
    for (qsizetype i = 0; i < board.pads.size(); ++i) {
        const auto& pad = board.pads.at(i);
        if (!pad.drill) continue;
        if (pad.layer != 13 || pad.planeFlags != 0) return fail(QStringLiteral("钻孔层或原始平面标志不支持。"));
        const auto label = pad.source.component < 0 ? QStringLiteral("自由焊盘 %1").arg(i+1)
            : board.components.at(pad.source.component).designator + '-' + pad.name;
        const int outer = pad.shape == 1 ? qMax(pad.width,pad.height) : int(std::ceil(std::hypot(pad.width,pad.height)));
        holes.append({pad.center.toPoint(),outer,pad.drill,label,explicitNets.value(i),pad.shape == 1 && pad.width == pad.height});
    }
    for (qsizetype i = 0; i < board.vias.size(); ++i) {
        const auto& via = board.vias.at(i);
        const auto owner = ownership.owner({PrimitiveKind::Via,i});
        holes.append({via.center.toPoint(),via.diameter,via.drill,QStringLiteral("过孔 %1").arg(i+1),
                      owner < 0 ? QString() : net.nets.at(owner).name,true,true});
    }
    if (holes.size() > 1024) return fail(QStringLiteral("平面复核最多处理 1024 个贯穿孔。"));
    PlaneStack result;
    for (int number : {9,10}) {
        const auto name = number == 9 ? config.ground : config.power;
        if (name.isEmpty()) continue;
        StackLayer layer{name,number,area};
        for (const auto& h : std::as_const(holes)) {
            const bool connected = h.owner == name;
            const int spoke = connected && !h.via ? (number == 9 ? config.groundSpoke : config.powerSpoke) : 0;
            if (spoke && (!h.round || spoke*2 > h.outer))
                return fail(QStringLiteral("热焊盘要求圆形引脚且桥宽不超过外径一半：") + h.name);
            const bool direct = connected && !spoke;
            const int diameter = h.outer + (direct ? 0 : 2*config.gap);
            const PlaneHole hole{h.center,diameter,h.drill,h.name,direct,h.outer,spoke};
            const double r = hole.reach() + 1;
            if (!area.contains(QRectF(h.center.x()-r,h.center.y()-r,2*r,2*r)))
                return fail(QStringLiteral("孔或避空区触及内缩边界：") + h.name);
            for (const auto& previous : std::as_const(layer.holes)) {
                const auto d = previous.center-h.center;
                if (std::hypot(d.x(),d.y()) < r + previous.reach())
                    return fail(QStringLiteral("孔或避空区间隔不足 1 mil：") + previous.name + " / " + h.name);
            }
            layer.holes.append(hole);
            if (connected) ++layer.connections;
        }
        if (!layer.connections) return fail(QStringLiteral("本层没有可连接的贯穿孔：") + name);
        result.layers.append(std::move(layer));
    }
    return result;
}
}

#include "application/PadProfiles.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace pt {
QString PadProfiles::add(QString title, StudioHole pin) {
    title=title.trimmed();
    if (title.isEmpty() || title.size()>40 || m_entries.contains(title) || m_entries.size()>=128)
        return QStringLiteral("模板名不能为空、重名或超过 40 字，最多 128 项。");
    for (auto ch : title) if (!ch.isPrint()) return QStringLiteral("模板名不可含控制字符。");
    if (pin.via) return QStringLiteral("请选择焊盘而非过孔。");
    pin.center={500,500}; pin.id=1; pin.height=pin.sizeY(); pin.name=QStringLiteral("P");
    StudioDocument probe;
    probe.holes.append(pin);
    if (const auto reason=probe.validate(); !reason.isEmpty()) return reason;
    pin.center={}; pin.id=0;
    m_entries.insert(title,pin);
    return {};
}
QByteArray PadProfiles::encode() const {
    QJsonArray pads;
    for (auto it=m_entries.cbegin(); it!=m_entries.cend(); ++it)
        pads.append(QJsonArray{it.key(),it->diameter,it->sizeY(),it->drill,it->shape,it->layer});
    return QJsonDocument(QJsonObject{{"format","PT Renew PAD 1"},{"pads",pads}}).toJson();
}
QString PadProfiles::read(const QByteArray& data, bool merge) {
    const auto invalid=QStringLiteral("不支持的模板格式、字段或数量。");
    if (data.size()>128*1024) return invalid;
    const auto obj=QJsonDocument::fromJson(data).object();
    if (obj.size()!=2 || obj.value("format").toString()!="PT Renew PAD 1" || !obj.value("pads").isArray()) return invalid;
    const auto list = obj.value("pads").toArray();
    if (list.isEmpty() || list.size()>128) return invalid;
    PadProfiles next=merge ? *this : PadProfiles{};
    for (const auto& entry : list) {
        const auto a=entry.toArray();
        if (a.size()!=6 || !a.first().isString()) return invalid;
        for (int i=1; i<6; ++i) if (a.at(i).toInt(-1)<0) return invalid;
        if (!a.at(2).toInt()) return invalid;
        const auto reason=next.add(a.first().toString(),{{},a.at(1).toInt(),a.at(3).toInt(),false,0,a.at(2).toInt(),a.at(4).toInt(),a.at(5).toInt()});
        if (!reason.isEmpty()) return reason;
    }
    *this=std::move(next);
    return {};
}
}

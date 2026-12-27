#include "application/PadProfiles.h"
#include "io/DosText.h"
#include <QRegularExpression>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace pt {
QString LegacyPadTable::add(const LegacyPadType& pad) {
    if (m_entries.size() >= 128 || pad.name.isEmpty() || pad.name.size() > 16)
        return QStringLiteral("最多 128 项，名称限 1–16 个非空格 ASCII 字符。");
    for (const auto c : pad.name) if (c.unicode() < 33 || c.unicode() > 126)
        return QStringLiteral("原式模板名含非法字符。");
    for (const auto& other : std::as_const(m_entries)) if (other.name.compare(pad.name,Qt::CaseInsensitive) == 0)
        return QStringLiteral("模板名重复：") + pad.name;
    if (pad.shape < 1 || pad.shape > 6 || (pad.type != 1 && pad.type != 2) || pad.x < 2 || pad.y < 2
        || pad.x > 50000 || pad.y > 50000 || pad.drill < 0 || pad.drill >= qMin(pad.x,pad.y))
        return QStringLiteral("PAD 形状、层类型、尺寸或孔径不合法。");
    if (pad.shape >= 5 ? pad.type != 1 || pad.drill || pad.x != pad.y : (pad.type == 1) != (pad.drill > 0))
        return QStringLiteral("通孔、贴片或定位标记参数不符合已支持的 PAD 组合。");
    m_entries.append(pad);
    return {};
}

QString LegacyPadTable::replace(qsizetype row, const LegacyPadType& pad) {
    if (row<0 || row>=m_entries.size()) return QStringLiteral("请选择要编辑的 PAD 定义。");
    auto candidate=*this;
    candidate.remove(row);
    const auto reason=candidate.add(pad);
    if (!reason.isEmpty()) return reason;
    candidate.m_entries.move(candidate.m_entries.size()-1,row);
    *this=std::move(candidate);
    return {};
}

QString LegacyPadTable::mergeNamed(const LegacyPadTable& source, const QString& name) {
    for (const auto& pad : source.entries()) {
        if (pad.name.compare(name,Qt::CaseInsensitive)==0) return add(pad);
    }
    return QStringLiteral("源表中没有完整匹配的定义。");
}

QString LegacyPadTable::read(const QByteArray& data, bool merge) {
    if (data.size() > 128*1024 || dosTextEnd(data) < 0) return QStringLiteral("PAD 文件过大或文件尾无效。");
    auto rows = data.left(dosTextEnd(data)).split('\n');
    for (auto& row : rows) {
        if (row.endsWith('\r')) row.chop(1);
        for (auto c : row) if (c != '\t' && (c < 32 || c > 126)) return QStringLiteral("PAD 仅支持 ASCII 文本。");
    }
    while (!rows.isEmpty() && rows.last().trimmed().isEmpty()) rows.removeLast();
    if (rows.size() < 3 || rows.size()%2 != 1 || rows.first() != "PADMACROFILE")
        return QStringLiteral("PAD 文件头无效或名称和参数不成对。");
    LegacyPadTable next = merge ? *this : LegacyPadTable{};
    static const QRegularExpression values(QStringLiteral(R"(^([1-6]) ([12]) ([0-9]{1,5}) ([0-9]{1,5}) ([0-9]{1,5})$)"));
    for (qsizetype i = 1; i < rows.size(); i += 2) {
        const auto m = values.match(QString::fromLatin1(rows.at(i+1).simplified()));
        if (!m.hasMatch()) return QStringLiteral("第 %1 行不是五项 PAD 参数。").arg(i+2);
        const auto reason = next.add({QString::fromLatin1(rows.at(i)),m.captured(1).toInt(),m.captured(2).toInt(),
                                      m.captured(3).toInt(),m.captured(4).toInt(),m.captured(5).toInt()});
        if (!reason.isEmpty()) return reason;
    }
    *this = std::move(next);
    return {};
}

QByteArray LegacyPadTable::encode() const {
    if (m_entries.isEmpty()) return {};
    QByteArray bytes = "PADMACROFILE\r\n";
    for (const auto& pad : m_entries) {
        bytes += pad.name.toLatin1() + "\r\n";
        for (int field : {pad.shape,pad.type,pad.x,pad.y,pad.drill}) bytes += QByteArray::number(field).rightJustified(6,' ');
        bytes += "\r\n";
    }
    return bytes;
}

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

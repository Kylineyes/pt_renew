#include "io/StudioPadsType.h"

namespace pt::pads {
QString readPartType(const QList<QByteArray>& fields,const std::function<QByteArray()>& next,PartType& type) {
    if (fields.size()!=6 || !padsInteger(fields[3],0,128,type.gates) || !padsInteger(fields[4],0,512,type.power)
        || !padsInteger(fields[5],0,512,type.extra)) return QStringLiteral("类型行应包含三个有效计数。");
    type.decals=fields[1].split(':');
    if (type.decals.size()>3) return QStringLiteral("一个类型最多三个候选封装。");
    QSet<QByteArray> seen;
    for (const auto& decal : std::as_const(type.decals)) {
        if (decal.isEmpty() || decal.size()>12 || decal.contains(',') || decal.contains('*') || seen.contains(decal.toUpper()))
            return QStringLiteral("候选封装为空、重复或无效。");
        seen.insert(decal.toUpper());
    }
    const auto readPins=[&](int count,bool group) {
        QSet<int> pins;
        while (count>0) {
            const auto line=next();
            if (line.isEmpty() || line.startsWith('*')) return false;
            const auto tokens=line.split(' ');
            if (tokens.size()>count) return false;
            count-=int(tokens.size());
            for (const auto& token : tokens) {
                const auto words=token.split('.');
                int id=0,swap=0;
                if (!padsInteger(words[0],1,512,id) || pins.contains(id)) return false;
                if (words.size()!=1 && !(group && words.size()==3 && padsInteger(words[1],0,255,swap)
                    && (words[2]=="I" || words[2]=="O" || words[2]=="S"))) return false;
                pins.insert(id);
                if (group) {
                    if (type.gatePins.contains(id)) return false;
                    type.gatePins.insert(id);
                } else type.auxPins.insert(id);
            }
        }
        return true;
    };
    for (int n=0; n<type.gates; ++n) {
        const auto gate=next().split(' ');
        int swap=0,count=0;
        if (gate.size()!=3 || (gate[0]!="G" && gate[0]!="S") || !padsInteger(gate[1],0,255,swap)
            || !padsInteger(gate[2],1,512,count) || !readPins(count,true))
            return QStringLiteral("门记录的种类、计数或引脚列表无效。");
    }
    QSet<int> powerPins;
    for (int n=0; n<type.power; ++n) {
        const auto row=next().split(' ');
        int pin=0;
        if (row.size()!=4 || row[0]!="S" || !padsInteger(row[1],1,512,pin) || row[2]!="0"
            || row[3].size()>12 || row[3].startsWith('*') || powerPins.contains(pin)) return QStringLiteral("附加 S 引脚记录无效。");
        powerPins.insert(pin);
        type.auxPins.insert(pin);
    }
    if (!readPins(type.extra,false)) return QStringLiteral("附加引脚列表的计数或内容无效。");
    return {};
}
}

#include "application/StudioMacros.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace pt {
QString StudioMacros::bind(int key, const StudioMacro& macro) {
    if (key<1 || key>9 || macro.name.trimmed().isEmpty() || macro.name.size()>40 || macro.steps.isEmpty() || macro.steps.size()>100)
        return QStringLiteral("请选择 Ctrl+1 至 Ctrl+9，填写 1–40 字名称，并录制 1–100 个参数操作。");
    for (auto it=m_bindings.cbegin();it!=m_bindings.cend();++it)
        if (key!=it.key() && it->name==macro.name) return QStringLiteral("宏名称重复。");
    for (const auto& step : macro.steps) {
        const auto v=step.value;
        if ((step.key=="studioTool" && v>=0 && v<=19) || (step.key=="studioLayer" && v>=0 && v<6)
            || (step.key=="studioGrid" && v>=0 && v<3) || (step.key=="snapGridMil" && v>=1 && v<=1000)
            || (step.key=="studioWidth" && v>=1 && v<=200)
            || (step.key=="studioOuter" && v>=2 && v<=400) || (step.key=="studioHole" && v>=1 && v<=399)
            || (step.key=="routeRadius" && v>=1 && v<=50000)) continue;
        return QStringLiteral("宏含未知操作或越界参数。");
    }
    m_bindings.insert(key,macro);
    return {};
}
QByteArray StudioMacros::encode() const {
    QJsonArray list;
    for (auto it=m_bindings.cbegin();it!=m_bindings.cend();++it) {
        QJsonArray steps;
        for (const auto& step : it->steps) steps.append(QJsonArray{step.key,step.value});
        list.append(QJsonArray{it.key(),it->name,steps});
    }
    return QJsonDocument(QJsonObject{{"format","PT Renew Macro 1"},{"bindings",list}}).toJson();
}
QString StudioMacros::load(const QByteArray& bytes, bool merge) {
    const auto error=QStringLiteral("宏文件无效、超限或热键冲突。");
    if (bytes.size()>128*1024) return error;
    const auto root=QJsonDocument::fromJson(bytes).object();
    if (root.size()!=2 || root.value("format").toString()!="PT Renew Macro 1" || !root.value("bindings").isArray()) return error;
    StudioMacros candidate=merge ? *this : StudioMacros{};
    for (const auto& value : root.value("bindings").toArray()) {
        const auto fields=value.toArray();
        if (fields.size()!=3 || candidate.bindings().contains(fields.at(0).toInt())) return error;
        StudioMacro macro{fields.at(1).toString(),{}};
        for (const auto& record : fields.at(2).toArray()) {
            const auto step=record.toArray();
            if (step.size()!=2) return error;
            macro.steps.append({step.at(0).toString(),step.at(1).toInt(-1)});
        }
        const auto reason=candidate.bind(fields.at(0).toInt(),macro);
        if (!reason.isEmpty()) return reason;
    }
    *this=std::move(candidate);
    return {};
}
}

#include "application/StudioMacros.h"
#include "io/DosText.h"
#include <QRegularExpression>
#include <QSet>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace pt {
QString LegacyKey::shortcut() const {
    static const QRegularExpression supported(QStringLiteral(R"(^<((?:SHIFT-|ALT-)?F(?:[1-9]|10)|\^[AFGKLTUX])>$)"));
    const auto m = supported.match(trigger);
    if (!m.hasMatch() || trigger == "<ALT-F4>") return {};
    return m.captured(1).replace("SHIFT-","Shift+").replace("ALT-","Alt+").replace('^',"Ctrl+");
}

QString LegacyKey::action() const {
    if (shortcut().isEmpty()) return {};
    static const QMap<QString,QString> actions{
        {"<ESC>|<ESC>|P|P|<ENTER>|<ESC>","pad"}, {"<ESC>|<ESC>|P|T|<ENTER>","track"},
        {"<ESC>|<ESC>|P|A|<ENTER>","arc"}, {"<ESC>|<ESC>|P|F","fill"},
        {"<ESC>|<ESC>|P|S","text"}, {"<ESC>|<ESC>|P|C","part"},
        {"<ESC>|<ESC>|B","block"}, {"<ESC>|<ESC>","cancel"},
        {"<END>","redraw"}, {"<HOME>","fit"}, {"<PGUP>","in"}, {"<PGDN>","out"}, {"+","layer"},
        {"<ESC>|<ESC>|G|S","grid"}, {"<ESC>|<ESC>|C|T","width"}, {"<ESC>|<ESC>|J|C","jump"}
    };
    if (tokens.contains(QStringLiteral("|"))) return {};
    return actions.value(tokens.join('|'));
}

QString LegacyKeyTable::read(const QByteArray& bytes, bool merge) {
    if (bytes.size() > 128*1024 || dosTextEnd(bytes) < 0) return QStringLiteral("KEY 文件超出限制或文件尾无效。");
    auto lines = bytes.left(dosTextEnd(bytes)).split('\n');
    for (auto& line : lines) {
        if (line.endsWith('\r')) line.chop(1);
        for (auto ch : line) if (ch < 32 || ch > 126) return QStringLiteral("KEY 仅支持可打印 ASCII。");
    }
    while (!lines.isEmpty() && lines.last().isEmpty()) lines.removeLast();
    if (lines.size() < 6 || lines.first() != "KEYMACROFILE") return QStringLiteral("KEY 文件头无效或未包含定义。");
    LegacyKeyTable candidate = merge ? *this : LegacyKeyTable{};
    QSet<QString> names, keys;
    for (const auto& prior : candidate.entries()) { names.insert(prior.name.toUpper()); keys.insert(prior.trigger); }
    const auto token = [](const QByteArray& text) {
        return text.size() == 1 || (text.size() >= 3 && text.size() <= 24 && text.startsWith('<') && text.endsWith('>')
            && !text.mid(1,text.size()-2).contains('<') && text.count('>') == 1 && text != "<DEF>" && text != "<ENDDEF>");
    };
    for (qsizetype i = 1; i < lines.size();) {
        if (candidate.entries().size() >= 48 || i+3 >= lines.size() || lines.at(i++) != "<DEF>")
            return QStringLiteral("宏定义不完整或超过 48 项。");
        LegacyKey macro;
        macro.name = QString::fromLatin1(lines.at(i++));
        const auto trigger = lines.at(i++);
        macro.trigger = QString::fromLatin1(trigger).toUpper();
        if (macro.name.trimmed().isEmpty() || macro.name.size() > 40 || !token(trigger) || names.contains(macro.name.toUpper())
            || keys.contains(macro.trigger)) return QStringLiteral("宏名称或触发键无效、重复。");
        while (i < lines.size() && lines.at(i) != "<ENDDEF>") {
            if (macro.tokens.size() >= 100 || !token(lines.at(i))) return QStringLiteral("存在无效按键或超过 100 步。");
            macro.tokens.append(QString::fromLatin1(lines.at(i++)));
        }
        if (i == lines.size() || macro.tokens.isEmpty()) return QStringLiteral("宏缺少结束符或没有按键。");
        ++i;
        names.insert(macro.name.toUpper()); keys.insert(macro.trigger);
        candidate.m_entries.append(macro);
    }
    if (candidate.encode().size() > 128*1024) return QStringLiteral("规范 KEY 表超过 128 KiB。");
    *this = std::move(candidate);
    return {};
}

QByteArray LegacyKeyTable::encode() const {
    if (m_entries.isEmpty()) return {};
    QByteArray result = "KEYMACROFILE\r\n";
    for (const auto& macro : m_entries) {
        result += "<DEF>\r\n" + macro.name.toLatin1() + "\r\n" + macro.trigger.toLatin1() + "\r\n";
        for (const auto& token : macro.tokens) result += token.toLatin1() + "\r\n";
        result += "<ENDDEF>\r\n";
    }
    return result;
}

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

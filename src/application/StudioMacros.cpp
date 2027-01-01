#include "application/StudioMacros.h"
#include "io/DosText.h"
#include <QRegularExpression>
#include <QSet>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <tuple>

namespace pt {
namespace {
QString setupCommand(const QStringList& keys,QString& reason) {
    if (keys.size()<6 || keys[0]!="<ESC>" || keys[1]!="<ESC>" || keys[2].toUpper()!="S") return {};
    const auto group=keys[3].toUpper();
    if (group!="O" && group!="R" && group!="C" && group!="S") return {};
    static const QRegularExpression setting(QStringLiteral("^(?:SOC[ASL]|SO[AVFQ](?:ON|OFF)|SR[AFPSTV][DF]|SC[CD][SH]|SCL[CO]|SS[DC][0-9]{1,4})$"));
    QSet<QString> seen;
    QStringList options;
    for (qsizetype i=0;i<keys.size();) {
        if (i+2>=keys.size() || keys.at(i)!="<ESC>" || keys.at(i+1)!="<ESC>") break;
        i+=2;
        QString command;
        while (i<keys.size() && keys.at(i).size()==1 && command.size()<7) command+=keys.at(i++).toUpper();
        const bool entered=i<keys.size() && keys.at(i)=="<ENTER>";
        if (entered) ++i;
        if (!setting.match(command).hasMatch() || (command.startsWith("SS") && (!entered || command.mid(3).toInt()>1000))) break;
        const auto field=command.left(3);
        if (seen.contains(field) || (field=="SSD" && seen.contains("SCD")) || (field=="SSC" && seen.contains("SCC"))
            || (field=="SCD" && seen.contains("SSD")) || (field=="SCC" && seen.contains("SSC"))) {
            reason=QStringLiteral("同一设置字段不能重复指定。");
            return {};
        }
        seen.insert(field);
        options.append(command);
        if (i==keys.size()) return QStringLiteral("setup:")+options.join(';');
    }
    if (!options.isEmpty() || group=="S") reason=QStringLiteral("设置参数有误，不能混入其它命令或确认键。");
    return {};
}

struct ValueCommand {
    const char* name;
    int minimum,maximum;
};
// 参数占用至本次 Enter。命令字母不区分大小写，不能把参数内的键解释成下一条指令。
QString parameterCommand(const QStringList& keys,qsizetype index,qsizetype& used,QString& reason,
                         LegacyKeyTable::Target target) {
    if (index+3>=keys.size() || keys[index]!="<ESC>" || keys[index+1]!="<ESC>") return {};
    static const QMap<QString,ValueCommand> parameters{
        {"CT",{"trackWidth",1,200}}, {"CA",{"arcWidth",0,200}}, {"CS",{"textHeight",1,1000}},
        {"PFX",{"fillWidth",1,2000000}}, {"PFY",{"fillHeight",1,2000000}},
        {"PAR",{"arcRadius",1,50000}}, {"PAW",{"arcStroke",1,200}},
        {"PAQ",{"arcQuadrants",1,15}}, {"PAD",{"arcQuadrants",0,3}},
        {"CV",{"viaOuter",2,400}}, {"CPX",{"padWidth",2,400}}, {"CPY",{"padHeight",2,400}}, {"CVH",{"viaDrill",1,399}},
        {"GS",{"snap",1,1000}}, {"CG",{"snap",1,1000}}, {"CL",{"copper",1,6}},
        {"U",{"restore",1,5000}}, {"GV",{"visible",0,1000}}, {"RC",{"repeatCount",1,1000}}, {"RE",{"repeat",1,1000}},
        {"RX",{"repeatX",-10000,10000}}, {"RY",{"repeatY",-10000,10000}}
    };
    const bool restore=keys[index+2].compare(QStringLiteral("U"),Qt::CaseInsensitive)==0;
    auto command=restore ? QStringLiteral("U") : (keys[index+2]+keys[index+3]).toUpper();
    const bool main=target==LegacyKeyTable::Target::MainCanvas;
    const bool land=main && (command=="CP" || command=="CV");
    const bool silk=main && (command=="PA" || command=="PF");
    const bool defaults=main && (command=="CA" || command=="CS");
    qsizetype cursor=index+(restore ? 3 : 4);
    // 主画布 U E 与 U 共用数量建议；裸 U E 仍走无参数入口，不模拟确认。
    if (main && restore && cursor+1<keys.size() && keys.at(cursor).toUpper()=="E") ++cursor;
    if (silk) {
        // 原式 P A 及 P A Enter 都只打开窗口；显式字段是主画布扩展，不消费自动确认键。
        if (command=="PA" && keys.value(cursor)=="<ENTER>" && cursor+1==keys.size()) ++cursor;
        if (cursor==keys.size()) command=command=="PA" ? "PAR" : "PFX";
        else command+=keys.at(cursor++).toUpper();
        if (!parameters.contains(command)) { reason=QStringLiteral("填充请用 X/Y，圆弧请用 R/W/Q 或 D。"); return {}; }
    } else if (land) {
        // 主画布沿用 C V 数字指定外径；X、Y、H 是 PT Renew 专用字段，不改独立画板的命令。
        const auto field=keys.value(cursor).toUpper();
        if ((command=="CP" && (field=="X" || field=="Y")) || (command=="CV" && field=="H")) {
            command+=field;
            ++cursor;
        } else if (command=="CP" && cursor==keys.size()) command="CPX";
        if (!parameters.contains(command)) { reason=QStringLiteral("焊盘尺寸须以 X 或 Y 指定宽高。"); return {}; }
    } else if (!defaults && index+4>=keys.size()) return {};
    const auto it=parameters.constFind(command);
    if (it==parameters.cend()) return {};
    if ((land || silk || defaults) && cursor==keys.size()) {
        used=cursor-index;
        return QString::fromLatin1(it->name);
    }
    const bool signedOffset=it->minimum<0;
    const bool negative=signedOffset && keys.at(cursor)=="-";
    if (negative || (signedOffset && keys.at(cursor)=="+")) ++cursor;
    const int maxDigits=silk ? (command.startsWith("PF") ? 7 : 5) : signedOffset ? 5 : 4;
    QString digits;
    while (cursor<keys.size() && keys.at(cursor).size()==1 && keys.at(cursor).at(0).isDigit()) {
        if (digits.size()>=maxDigits) { reason=QStringLiteral("参数超过 %1 位整数。").arg(maxDigits); return {}; }
        digits+=keys.at(cursor++);
    }
    if (digits.isEmpty()) {
        if (silk || defaults) reason=QStringLiteral("丝印参数缺少整数或含多余按键。");
        else if (land) reason=QStringLiteral("当前盘孔参数缺少整数或含多余按键。");
        else if (signedOffset || command=="RC") reason=QStringLiteral("重复放置参数缺少整数。");
        return {};
    }
    const int value=negative ? -digits.toInt() : digits.toInt();
    if (cursor==keys.size() || keys.at(cursor)!="<ENTER>" || value<it->minimum || value>it->maximum) {
        reason=QStringLiteral("%1 需要 %2–%3 的整数并以 Enter 结束。").arg(command).arg(it->minimum).arg(it->maximum);
        return {};
    }
    used=cursor-index+1;
    // D 为从右上起逆时针的单象限序号。立即归一到掩码，D 和 Q 不能重复指定。
    return QString::fromLatin1(it->name)+':'+QString::number(command=="PAD" ? 1<<value : value);
}
}
QString LegacyKey::shortcut() const {
    static const QRegularExpression supported(QStringLiteral(R"(^<((?:SHIFT-|ALT-)?F(?:[1-9]|10)|\^[AEFGKLNOPTUWX])>$)"));
    const auto m = supported.match(trigger);
    if (!m.hasMatch() || trigger == "<ALT-F4>") return {};
    return m.captured(1).replace("SHIFT-","Shift+").replace("ALT-","Alt+").replace('^',"Ctrl+");
}

QString LegacyKey::action(bool manual) const {
    if (!manual && shortcut().isEmpty()) return {};
    const auto sequence=tokens.join('|').toUpper();
    if (manual && sequence=="<ESC>|<ESC>|F|Q") return QStringLiteral("closeRequest");
    if (manual && sequence=="<ESC>|<ESC>|C|S") return QStringLiteral("defaults");
    if (manual && sequence=="<ESC>|<ESC>|M|S|<ENTER>") return QStringLiteral("item:moveText");
    static const QMap<QString,QString> actions{
        {"<ESC>|<ESC>|P|P|<ENTER>|<ESC>","pad"}, {"<ESC>|<ESC>|P|T|<ENTER>","track"},
        {"<ESC>|<ESC>|P|A|<ENTER>","arc"}, {"<ESC>|<ESC>|P|F","fill"},
        {"<ESC>|<ESC>|P|S","text"}, {"<ESC>|<ESC>|P|C","part"},
        {"<ESC>|<ESC>|P|V","via"}, {"<ESC>|<ESC>|P|E","plane"},
        {"<ESC>|<ESC>|B","block"}, {"<ESC>|<ESC>","cancel"}, {"<ESC>","cancel"},
        {"<ESC>|<ESC>|I|H","listHighlight"}, {"<ESC>|<ESC>|D|H","removeHighlight"},
        {"<ESC>|<ESC>|I|C","inspect"}, {"<ESC>|<ESC>|I|P","planes"},
        {"<ESC>|<ESC>|M|B|<ENTER>","split"},
        {"<ESC>|<ESC>|M|R|<ENTER>","reroute"}, {"<ESC>|<ESC>|M|C|<ENTER>","movePart"},
        {"<ESC>|<ESC>|M|T|<ENTER>","select"}, {"<ESC>|<ESC>|M|S|<ENTER>","select"},
        {"<ESC>|<ESC>|C|P","pads"}, {"<ESC>|<ESC>|H|M","netlist"},
        {"<ESC>|<ESC>|E|C|<ENTER>","item:editPart"}, {"<ESC>|<ESC>|E|P","item:editPad"},
        {"<ESC>|<ESC>|E|P|N","item:namePad"}, {"<ESC>|<ESC>|E|P|P","planes"},
        {"<ESC>|<ESC>|E|P|<ENTER>","item:editPad"}, {"<ESC>|<ESC>|E|P|<ENTER>|D","item:namePad"},
        {"<ESC>|<ESC>|E|P|<ENTER>|X","item:widthPad"}, {"<ESC>|<ESC>|E|P|<ENTER>|Y","item:heightPad"},
        {"<ESC>|<ESC>|E|P|<ENTER>|H","item:drillPad"}, {"<ESC>|<ESC>|E|V|<ENTER>|H","item:drillVia"},
        {"<ESC>|<ESC>|E|V|<ENTER>|S","item:sizeVia"}, {"<ESC>|<ESC>|E|A|<ENTER>|R","item:radiusArc"},
        {"<ESC>|<ESC>|E|A|<ENTER>|W","item:widthArc"}, {"<ESC>|<ESC>|E|S|<ENTER>|T","item:valueText"},
        {"<ESC>|<ESC>|E|S|<ENTER>|S","item:heightText"}, {"<ESC>|<ESC>|E|S|<ENTER>|L","item:strokeText"},
        {"<ESC>|<ESC>|E|C|<ENTER>|C","item:commentPart"}, {"<ESC>|<ESC>|E|C|<ENTER>|D","item:namePart"},
        {"<ESC>|<ESC>|E|T|<ENTER>|W","item:widthTrack"}, {"<ESC>|<ESC>|E|T|<ENTER>|L","item:layerTrack"},
        {"<ESC>|<ESC>|E|T|<ENTER>","item:editTrack"}, {"<ESC>|<ESC>|E|S|<ENTER>","item:editText"},
        {"<ESC>|<ESC>|E|F|<ENTER>","item:editFill"}, {"<ESC>|<ESC>|E|A|<ENTER>","item:editArc"},
        {"<ESC>|<ESC>|E|V|<ENTER>","item:editVia"}, {"<ESC>|<ESC>|I|L","library"},
        {"<ESC>|<ESC>|D|P|<ENTER>|Y|<ESC>","item:deletePad"}, {"<ESC>|<ESC>|D|T|<ENTER>|Y|<ESC>","item:deleteTrack"},
        {"<ESC>|<ESC>|D|C|<ENTER>","item:deletePart"}, {"<ESC>|<ESC>|D|S|<ENTER>","item:deleteText"},
        {"<ESC>|<ESC>|D|A|<ENTER>","item:deleteArc"}, {"<ESC>|<ESC>|D|V|<ENTER>","item:deleteVia"},
        {"<ESC>|<ESC>|D|F|<ENTER>","item:deleteFill"},
        {"<ESC>|<ESC>|U","restore"}, {"<ESC>|<ESC>|U|<ENTER>","restore"},
        {"<ESC>|<ESC>|S|O|F","viewSettings"}, {"<ESC>|<ESC>|S|O|C","viewSettings"},
        {"<ESC>|<ESC>|S|O|V","viewSettings"}, {"<ESC>|<ESC>|S|O|T","route"}, {"<ESC>|<ESC>|U|E","restore"},
        {"<END>","redraw"}, {"<HOME>","fit"}, {"<PGUP>","in"}, {"<PGDN>","out"}, {"+","layer"},
        {"<ESC>|<ESC>|G|S","grid"}, {"<ESC>|<ESC>|C|T","width"}, {"<ESC>|<ESC>|J|C","jump"},
        {"<ESC>|<ESC>|C|L|T","copper:1"}, {"<ESC>|<ESC>|C|L|B","copper:6"},
        {"<ESC>|<ESC>|C|L","chooseLayer"}, {"<ESC>|<ESC>|C|A","openDefaults"}, {"<ESC>|<ESC>|C|V","openDefaults"},
        {"<ESC>|<ESC>|G|V","viewSettings"}, {"<ESC>|<ESC>|C|G","grid"},
        {"<ESC>|<ESC>|P|P","pad"}, {"<ESC>|<ESC>|P|T","track"}, {"<ESC>|<ESC>|P|A","arc"},
        {"<ESC>|<ESC>|Z|A","fit"}, {"<ESC>|<ESC>|Z|E","in"}, {"<ESC>|<ESC>|Z|C","out"}, {"<ESC>|<ESC>|Z|R","redraw"},
        {"<ESC>|<ESC>|J|L","jump"}, {"<ESC>|<ESC>|J|N","jump"}, {"<ESC>|<ESC>|J|P","jump"},
        {"<ESC>|<ESC>|J|S","jump"}, {"<ESC>|<ESC>|J|O","origin"}, {"<ESC>|<ESC>|I|B","inspect"}, {"<ESC>|<ESC>|I|N","showNet"},
        {"<ESC>|<ESC>|H|R","clearHighlight"}, {"<ESC>|<ESC>|H|N","showNet"},
        {"<ESC>|<ESC>|N|N","showNet"}, {"<ESC>|<ESC>|N|P","planes"}, {"<ESC>|<ESC>|N|L","lengths"},
        {"<ESC>|<ESC>|N|S|A","allWires"}, {"<ESC>|<ESC>|N|H|A","hideWires"},
        {"<ESC>|<ESC>|N|S|S","netWires"}, {"<ESC>|<ESC>|N|S|N","partWires"},
        {"<ESC>|<ESC>|N|A","placement"}, {"<ESC>|<ESC>|N|D","drc"},
        {"<ESC>|<ESC>|N|R|B","autoRoute"}, {"<ESC>|<ESC>|N|R|M","route"},
        {"<ESC>|<ESC>|N|R|S","spacing"}, {"<ESC>|<ESC>|N|R|R","autoRoute"},
        {"<ESC>|<ESC>|S|R","viewSettings"}, {"<ESC>|<ESC>|S|C","viewSettings"},
        {"<ESC>|<ESC>|S|L","viewSettings"}, {"<ESC>|<ESC>|S|T","layers"}, {"<ESC>|<ESC>|S|P","pads"},
        {"<ESC>|<ESC>|R|E","repeat"}, {"<ESC>|<ESC>|B|D","block"}, {"<ESC>|<ESC>|B|R","insertBlock"}
    };
    if (tokens.contains(QStringLiteral("|"))) return {};
    return actions.value(sequence);
}

KeyExpansion LegacyKeyTable::expand(const QString& trigger, bool manual, Target target) const {
    QMap<QString,qsizetype> bindings;
    for (qsizetype i = 0; i < m_entries.size(); ++i) bindings.insert(m_entries.at(i).trigger,i);
    KeyExpansion result;
    const auto key = trigger.toUpper();
    if (!bindings.contains(key)) { result.reason = QStringLiteral("触发键未定义"); return result; }
    constexpr qsizetype capacity = LegacyKeyQueue::capacity;
    constexpr int maxDepth = 10;
    QMap<std::tuple<qsizetype,int,bool>,KeyExpansion> cache;
    const auto flatten = [&](auto&& self,qsizetype index,int depth,bool fragment) -> KeyExpansion {
        KeyExpansion out;
        if (depth >= maxDepth) { out.depthLimit = true; return out; }
        const auto id = std::make_tuple(index,depth,fragment);
        if (const auto i = cache.constFind(id); i != cache.cend()) return i.value();
        const auto& body = m_entries.at(index).tokens;
        // 整条转调是别名；一旦拼入其它按键，单键子定义也可能改写字段或数字。
        const bool part = fragment || body.size()>1;
        for (const auto& token : body) {
            if (out.keys.size() == capacity) { out.queueFull = true; break; }
            const auto callee = bindings.constFind(token.toUpper());
            if (callee == bindings.cend()) { out.keys.append(token); continue; }
            const auto nested = self(self,callee.value(),depth+1,part);
            if (out.substitutedCharacter.isEmpty())
                out.substitutedCharacter = token.size()==1 && part ? token : nested.substitutedCharacter;
            const auto room = capacity - out.keys.size();
            out.depthLimit |= nested.depthLimit;
            out.queueFull |= nested.queueFull || nested.keys.size() > room;
            out.keys.append(nested.keys.mid(0,room));
            if (out.queueFull) break;
        }
        cache.insert(id,out);
        return out;
    };
    const auto& entry = m_entries.at(bindings.value(key));
    result = flatten(flatten,bindings.value(key),0,false);
    if (result.queueFull) result.reason = QStringLiteral("超过 2000 键，未执行");
    else if (result.depthLimit) result.reason = QStringLiteral("超过 10 层调用，未执行");
    else if (!manual && entry.shortcut().isEmpty()) result.reason = QStringLiteral("保留触发键，不绑定");
    if (!result.reason.isEmpty()) return result;
    if (manual && !result.keys.isEmpty()) {
        bool literal = true;
        for (const auto& token : std::as_const(result.keys)) if (token.size() != 1) { literal = false; break; }
        if (literal && result.keys.count(QStringLiteral("+")) != result.keys.size()) {
            result.literal = result.keys.join(QString());
            return result;
        }
    }
    const auto setup=setupCommand(result.keys,result.reason);
    if (!result.reason.isEmpty()) return result;
    if (!setup.isEmpty()) {
        result.exclusive=true;
        result.commands.append(setup);
        result.commandKeys.append(result.keys.size());
        return result;
    }
    static const QSet<QString> terminal{"split","jump","grid","width","inspect","planes","reroute","pads","netlist","restore",
        "chooseLayer","openDefaults","viewSettings","lengths","placement","drc","autoRoute","spacing","layers","repeat"};
    QString parameterGroup;
    QSet<QString> fields;
    for (qsizetype i = 0; i < result.keys.size();) {
        qsizetype count=0;
        auto action=parameterCommand(result.keys,i,count,result.reason,target);
        if (!result.reason.isEmpty()) { result.commands.clear(); result.commandKeys.clear(); return result; }
        if (target==Target::MainCanvas) {
            // 同组、互异、全是数值才能合成一个核对窗口。默认设置与单次放置绝不合并。
            static const QMap<QString,QString> groups{
                {"padWidth","pad"}, {"padHeight","pad"}, {"viaOuter","via"}, {"viaDrill","via"},
                {"fillWidth","fill"}, {"fillHeight","fill"}, {"arcRadius","arc"}, {"arcStroke","arc"},
                {"arcQuadrants","arc"}, {"arcWidth","defaultArc"}, {"textHeight","defaultText"}
            };
            const auto field=action.section(':',0,0);
            const auto group=groups.value(field);
            if (!parameterGroup.isEmpty() || !group.isEmpty()) {
                if (i && (parameterGroup!=group || fields.contains(field) || !action.contains(':'))) {
                    result.reason=QStringLiteral("只可组合同一窗口的不同数值字段，不能重复、混入定位或其它命令。");
                    result.commands.clear();
                    result.commandKeys.clear();
                    return result;
                }
                parameterGroup=group;
                fields.insert(field);
                result.exclusive=true;
                result.commands.append(action);
                result.commandKeys.append(count);
                i+=count;
                continue;
            }
        }
        if (action.isEmpty()) {
            count=qMin<qsizetype>(7,result.keys.size()-i);
            for (; count>0; --count) {
                action=LegacyKey{entry.name,entry.trigger,result.keys.mid(i,count)}.action(manual);
                if (!action.isEmpty()) break;
            }
        }
        if (action=="jump" && i+count<result.keys.size()) {
            const auto kind=result.keys.at(i+count-1).toUpper();
            QStringList args;
            QString token;
            bool valid=result.keys.last()=="<ENTER>";
            for (auto j=i+count; j<result.keys.size() && valid; ++j) {
                const auto& input=result.keys.at(j);
                if (input=="<ENTER>") {
                    if (token.trimmed().isEmpty()) valid=false;
                    args.append(token);
                    token.clear();
                } else if (input.size()==1 && token.size()<128) token+=input;
                else valid=false;
            }
            if (kind=="L") {
                static const QRegularExpression integer(QStringLiteral("^[+-]?[0-9]{1,5}$"));
                valid=valid && args.size()==2;
                for (auto& arg : args) {
                    if (!integer.match(arg).hasMatch() || qAbs(arg.toInt())>50000) { valid=false; break; }
                    arg=QString::number(arg.toInt());
                }
            } else valid=valid && args.size()==1;
            if (!valid) {
                result.reason=QStringLiteral("跳转需要完整名称或两个有符号坐标，每项以 Enter 结束，不接受后续命令。");
                result.commands.clear();
                return result;
            }
            action=QStringLiteral("jump:")+kind+':'+args.join(':');
            count=result.keys.size()-i;
        }
        if (action=="text" && i+count<result.keys.size() && result.keys.at(i+count)!="<ESC>") {
            QString value;
            auto cursor=i+count;
            while (cursor<result.keys.size() && result.keys[cursor].size()==1 && value.size()<=32)
                value+=result.keys[cursor++];
            if (value.trimmed().isEmpty() || value.size()>32 || cursor!=result.keys.size()-1 || result.keys.last()!="<ENTER>") {
                result.reason=QStringLiteral("放置文字须以 1–32 个可打印字符和末尾 Enter 结束，不能追加指令。");
                result.commands.clear();
                return result;
            }
            action=QStringLiteral("placeText:")+value;
            count=result.keys.size()-i;
        }
        if (action.startsWith("item:") && i+count<result.keys.size()) {
            static const QMap<QString,QPair<int,int>> ranges{
                {"widthTrack",{1,200}}, {"layerTrack",{1,6}}, {"widthArc",{1,200}}, {"radiusArc",{1,50000}},
                {"widthPad",{2,400}}, {"heightPad",{2,400}}, {"drillPad",{1,399}}, {"sizeVia",{2,400}},
                {"drillVia",{1,399}}, {"heightText",{1,1000}}, {"strokeText",{1,200}}
            };
            static const QSet<QString> labels{"valueText","namePad","namePart","commentPart"};
            const auto field=action.mid(5);
            const auto tokens=result.keys.mid(i+count,result.keys.size()-i-count-1);
            const auto value=tokens.join(QString());
            bool valid=result.keys.last()=="<ENTER>" && !value.trimmed().isEmpty() && value.size()<=32 && value.size()==tokens.size();
            if (ranges.contains(field)) {
                const auto range=ranges.value(field);
                valid=valid && value.size()<=5;
                for (const auto ch : value) if (!ch.isDigit()) valid=false;
                valid=valid && value.toInt()>=range.first && value.toInt()<=range.second;
            } else {
                valid=valid && labels.contains(field);
                if (field=="namePad" || field=="namePart") valid=valid && !value.contains(' ');
                if (field=="namePart") valid=valid && value.size()<=16 && !value.contains('-');
            }
            if (!valid) {
                result.reason=QStringLiteral("该对象字段不接受此参数，请检查范围、按键及末尾 Enter。");
                result.commands.clear();
                return result;
            }
            action+=':'+value;
            count=result.keys.size()-i;
        }
        const bool object = action.startsWith("item:") || action == "listHighlight" || action == "removeHighlight"
            || action == "closeRequest" || action == "defaults" || action=="restore" || action.startsWith("restore:");
        result.exclusive=terminal.contains(action) || action=="library" || object || action.startsWith("placeText:")
            || action.startsWith("repeat:") || action.startsWith("jump:");
        if (action.isEmpty() || (result.exclusive && i+count != result.keys.size())
            || (object && i != 0)) {
            result.reason = action.isEmpty() ? QStringLiteral("第 %1 键未适配").arg(i+1)
                : object ? QStringLiteral("对象命令必须单独调用") : QStringLiteral("输入或对话框命令须在末尾");
            result.commands.clear();
            return result;
        }
        result.commands.append(action);
        result.commandKeys.append(count);
        i += count;
    }
    return result;
}

QString LegacyKeyQueue::enqueue(const KeyExpansion& plan) {
    if (!plan.reason.isEmpty() || plan.depthLimit || plan.queueFull || plan.commands.isEmpty()
        || plan.commandKeys.size()!=plan.commands.size()) return QStringLiteral("宏未完整解析，未加入队列。");
    if (m_count && (m_exclusive || plan.exclusive))
        return QStringLiteral("对象、输入或对话框宏须单独执行，请等队列结束。");
    if (plan.keys.size()>capacity-m_count)
        return QStringLiteral("队列剩余容量不足，本次宏未加入（上限 2000 键）。");
    qsizetype total=0;
    for (const auto cost : plan.commandKeys) {
        if (cost<=0 || cost>plan.keys.size()-total) return QStringLiteral("宏指令键数无效。");
        total+=cost;
    }
    if (total!=plan.keys.size()) return QStringLiteral("宏指令键数不符。");
    for (qsizetype i=0;i<plan.commands.size();++i) m_steps.append({plan.commands.at(i),plan.commandKeys.at(i)});
    m_count+=total;
    m_exclusive=plan.exclusive;
    return {};
}

QString LegacyKeyQueue::takeNext() {
    if (m_steps.isEmpty()) return {};
    auto step=m_steps.takeFirst();
    m_count-=step.keys;
    if (!m_count) m_exclusive=false;
    return step.command;
}

void LegacyKeyQueue::clear() {
    m_steps.clear();
    m_count=0;
    m_exclusive=false;
}

QString LegacyKeyTable::update(qsizetype index, const LegacyKey& macro) {
    if (index < -1 || index >= m_entries.size() || macro.tokens.isEmpty() || macro.tokens.size() > 100)
        return QStringLiteral("请选择有效条目，按键为 1–100 步。");
    const auto ascii = [](const QString& value) {
        if (value.isEmpty()) return false;
        for (auto c : value) if (c.unicode() < 32 || c.unicode() > 126) return false;
        return true;
    };
    if (macro.name.size() > 40 || !ascii(macro.name) || !ascii(macro.trigger) || macro.trigger.size() > 24)
        return QStringLiteral("名称或触发键不是支持的 ASCII 文本。");
    for (const auto& token : macro.tokens) if (!ascii(token) || token.size() > 24 || token == "<DEF>" || token == "<ENDDEF>")
        return QStringLiteral("按键行为空、过长、非 ASCII 或与分隔符冲突。");
    auto candidate = *this;
    if (index < 0) candidate.m_entries.append(macro);
    else candidate.m_entries[index] = macro;
    return read(candidate.encode(),false);
}

QString LegacyKeyTable::mergeDefinition(const LegacyKeyTable& source, qsizetype index) {
    if (index<0 || index>=source.entries().size()) return QStringLiteral("请选择源表定义。");
    const auto& selected=source.entries().at(index);
    const auto plan=source.expand(selected.trigger,true);
    if (plan.queueFull || plan.depthLimit) return plan.reason;
    QMap<QString,qsizetype> local, incoming;
    for (qsizetype i=0; i<m_entries.size(); ++i) local.insert(m_entries.at(i).trigger,i);
    for (qsizetype i=0; i<source.entries().size(); ++i) incoming.insert(source.entries().at(i).trigger,i);
    QSet<QString> needed{selected.trigger};
    QList<qsizetype> pending{index};
    while (!pending.isEmpty()) {
        const auto& definition=source.entries().at(pending.takeLast());
        for (const auto& token : definition.tokens) {
            const auto key=token.toUpper();
            if (needed.contains(key)) continue;
            if (incoming.contains(key)) {
                needed.insert(key);
                pending.append(incoming.value(key));
            } else if (local.contains(key)) {
                return QStringLiteral("本表的 %1 会改变源定义 %2 的展开。").arg(key,definition.name);
            }
        }
    }
    LegacyKeyTable additions;
    for (const auto& definition : source.entries()) {
        if (!needed.contains(definition.trigger)) continue;
        const auto i=local.value(definition.trigger,-1);
        if (i<0) additions.m_entries.append(definition);
        else if (m_entries.at(i).name!=definition.name || m_entries.at(i).tokens!=definition.tokens)
            return QStringLiteral("触发键 %1 已绑定不同定义，未合并。").arg(definition.trigger);
    }
    if (additions.entries().isEmpty()) return QStringLiteral("选中定义及依赖已全部存在。");
    // 现有定义中未绑定的字符或键码不能因合并而变成宏调用。
    for (const auto& entry : std::as_const(m_entries)) for (const auto& token : entry.tokens) {
        const auto key=token.toUpper();
        if (needed.contains(key) && !local.contains(key))
            return QStringLiteral("新增键 %1 会改变现有定义 %2 的展开。").arg(key,entry.name);
    }
    return read(additions.encode(),true);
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
        if (macro.name.trimmed().isEmpty() || macro.name.size() > 40 || !token(trigger))
            return QStringLiteral("KEY 第 %1 行附近的宏名称或触发键无效。").arg(i);
        if (names.contains(macro.name.toUpper())) return QStringLiteral("宏名称重复：") + macro.name;
        if (keys.contains(macro.trigger)) return QStringLiteral("宏触发键重复：") + macro.trigger;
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

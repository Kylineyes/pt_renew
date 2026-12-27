#include "io/StudioEdif.h"
#include "io/DosText.h"
#include "io/StudioPadsRoute.h"
#include "io/StudioPadsType.h"
#include "io/LegacyNetlistReader.h"
#include <QSet>
#include <algorithm>

namespace pt {
namespace {
struct Reader {
    const QHash<QString,QString>& table;
    QList<QByteArray> lines;
    qsizetype pos=0;
    QByteArray output;
    QSet<QByteArray> parts,names,assigned;
    int hits=0,generated=0,ignored=0;
    bool originalStyle=false;
    QList<std::pair<QByteArray,QByteArray>> declarations;
    static bool refLess(const QByteArray& a,const QByteArray& b) {
        const auto prefix=[](const QByteArray& id) {
            auto p=id.size();
            while (p>0 && id[p-1]>='0' && id[p-1]<='9') --p;
            return p;
        };
        const auto i=prefix(a), j=prefix(b);
        const auto order=a.left(i).compare(b.left(j));
        if (order) return order<0;
        if (a.size()-i!=b.size()-j) return a.size()-i<b.size()-j;
        return a<b;
    }
    void optionalLine() {
        const auto extra=take();
        if (extra.isEmpty()) return;
        if (!originalStyle || (extra.size()==1 && QByteArray("[](){}").contains(extra)))
            fail(QStringLiteral("非空附加字段或错位的分隔符。"));
        ++ignored;
    }
    explicit Reader(const QHash<QString,QString>& entries) : table(entries) {}
    [[noreturn]] void fail(const QString& reason) const {
        throw QStringLiteral("源网表第 %1 行：%2").arg(qMax<qsizetype>(1,pos)).arg(reason);
    }
    void load(const QByteArray& input) {
        if (input.isEmpty() || input.size()>8*1024*1024 || input.count('\n')>120000) fail(QStringLiteral("输入为空或超限。"));
        const auto end=dosTextEnd(input);
        if (end<0) fail(QStringLiteral("DOS EOF 之后存在数据。"));
        lines=input.left(end).split('\n');
        if (!lines.isEmpty() && lines.last().isEmpty()) lines.removeLast();
        for (auto& row : lines) {
            ++pos;
            if (row.endsWith('\r')) row.chop(1);
            if (row.size()>255) fail(QStringLiteral("单行超过 255 字节。"));
            for (char c : std::as_const(row)) if (c<32 || c>126) fail(QStringLiteral("只接受可打印 ASCII。"));
        }
        pos=0;
    }
    QByteArray take() {
        if (pos>=lines.size()) fail(QStringLiteral("文件提前结束。"));
        return lines.at(pos++);
    }
    void expect(const QByteArray& wanted) {
        if (take()!=wanted) fail(wanted.isEmpty() ? QStringLiteral("未确认的附加行必须为空。") : QStringLiteral("缺少 %1 分隔符。").arg(QString::fromLatin1(wanted)));
    }
    void identifier(const QByteArray& value, int limit) const {
        if (value.isEmpty() || value.size()>limit || value.contains(' ') || value.startsWith('*')
            || value=="NETDEF" || value=="ENDPCB" || (value.size()==1 && QByteArray("[](){}").contains(value)))
            fail(QStringLiteral("标识为空、过长或含保留分隔符。"));
    }
    void component(const QByteArray& id,const QByteArray& package,const QByteArray& comment) {
        identifier(id,40); identifier(package,32);
        if (parts.size()>=4096 || parts.contains(id)) fail(QStringLiteral("位号重复或元件超限。"));
        parts.insert(id);
        auto footprint=package;
        const auto found=table.constFind(QString::fromLatin1(package));
        if (found!=table.cend()) { footprint=found.value().toLatin1(); ++hits; }
        const auto record="[\r\n"+id+"\r\n"+footprint+"\r\n"+comment+"\r\n";
        if (originalStyle) declarations.append(std::make_pair(id,record+"\r\n\r\n\r\n]\r\n"));
        else output+=record+"]\r\n";
    }
    void network(const QByteArray& name,const QList<QByteArray>& pins) {
        identifier(name,40);
        if (pins.isEmpty() || names.contains(name) || names.size()>=8192) fail(QStringLiteral("网络为空、重名或超限。"));
        names.insert(name);
        output+="(\r\n"+name+"\r\n";
        for (const auto& pin : pins) {
            if (assigned.contains(pin) || assigned.size()>=20000) fail(QStringLiteral("引脚重复、跨网冲突或节点超限：%1").arg(QString::fromLatin1(pin)));
            assigned.insert(pin);
            output+=pin+"\r\n";
        }
        output+=")\r\n";
    }
    void schema() {
        while (pos<lines.size() && lines[pos]=="[") {
            ++pos;
            const auto part=take(); identifier(part,10);
            const auto id=take();
            if (id.contains('-') || id.startsWith('$')) fail(QStringLiteral("位号含 SCHEMA 节点分隔符。"));
            optionalLine();
            const auto comment=take();
            if (comment.size()>32) fail(QStringLiteral("元件描述超过 32 字节。"));
            optionalLine(); optionalLine(); expect("]");
            component(id,part,comment);
        }
        while (pos<lines.size()) {
            expect("(");
            QList<QByteArray> pins;
            QByteArray name;
            while (true) {
                const auto token=take();
                if (token==")") break;
                const auto split=token.indexOf('-');
                if (token.startsWith('$') || split<1) {
                    if (!name.isEmpty()) fail(QStringLiteral("同一连接组含多个网络名。"));
                    identifier(token,40);
                    name=token;
                } else {
                    identifier(token.mid(split+1),40);
                    if (!parts.contains(token.left(split))) fail(QStringLiteral("节点引用未声明的位号。"));
                    pins.append(token);
                }
            }
            if (name.isEmpty() && originalStyle) name='N'+QByteArray::number(++generated);
            network(name,pins);
        }
    }
    int routes=0,geometrySections=0,gateCount=0,alternatives=0,auxiliary=0;
    QHash<QByteArray,int> terminalCounts;
    void skipPadsGraphics() {
        // NET 只描述声明的意图。非网表段里可能有外观像段名的一整行文字。
        int section=0;
        const QList<QByteArray> headers={"*PCB*","*TEXT*","*LINES*","*PARTDECAL*"};
        while (pos<lines.size()) {
            const auto line=take().simplified();
            if (line.isEmpty() || line=="*REMARK*" || line.startsWith("*REMARK* ")) continue;
            if (pos==1 && line.startsWith("!PADS-") && line.endsWith('!')) continue;
            const auto fields=line.split(' ');
            const auto& tag=fields.first();
            if (tag=="*PARTTYPE*") { --pos; return; }
            if (tag.startsWith('*')) {
                const int next=int(headers.indexOf(tag))+1;
                if (next<=section) fail(QStringLiteral("PADS 网表前置段未知、重复或顺序错误。"));
                section=next;
                ++geometrySections;
            } else if (!section) fail(QStringLiteral("需要 PADS 的类型段或明确的板图段。"));
            else if (section==2) {
                if (fields.size()!=7) fail(QStringLiteral("无法定位 PADS 文字的完整正文行。"));
                take();
            } else if (section==4 && fields.size()==10) {
                int count=0;
                if (fields.last()!="0" || !padsInteger(fields[7],1,512,count) || terminalCounts.contains(tag))
                    fail(QStringLiteral("封装头重复、端子计数无效或包含附加文字。"));
                terminalCounts.insert(tag,count);
            }
        }
        fail(QStringLiteral("PADS 输入缺少 *PARTTYPE* 段。"));
    }
    void routePoints() {
        bool first=true,extended=false;
        while (pos<lines.size()) {
            const auto line=take().simplified();
            if (line.isEmpty() || line=="*REMARK*" || line.startsWith("*REMARK* ")) continue;
            const auto words=line.split(' ');
            if (first) extended=words.size()==6;
            PadsRoutePoint point;
            if (!padsRoutePoint(words,first,extended,point)) fail(QStringLiteral("路由点列格式有误或缺少 T31 终点。"));
            if (point.last) { ++routes; return; }
            first=false;
        }
        fail(QStringLiteral("路由点列缺少 T31 终点。"));
    }
    void pads() {
        if (originalStyle) skipPadsGraphics();
        enum class Section { Start, Types, Instances, Routes, End };
        Section section=Section::Start;
        QHash<QByteArray,pt::pads::PartType> types;
        QHash<QByteArray,int> limits;
        QByteArray signal;
        QList<QByteArray> pins;
        QSet<QByteArray> seen;
        const auto flush=[&] {
            if (signal.isEmpty()) return;
            network(signal,pins);
            pins.clear(); seen.clear(); signal.clear();
        };
        const auto endpoint=[&](const QByteArray& token) {
            const auto dot=token.indexOf('.');
            if (dot<1 || token.count('.')!=1 || !parts.contains(token.left(dot)))
                fail(QStringLiteral("PADS 端点须为已声明的位号.引脚。"));
            const auto pin=token.mid(dot+1);
            identifier(pin,40);
            const int limit=limits.value(token.left(dot),0);
            int number=0;
            if (limit && !padsInteger(pin,1,limit,number)) fail(QStringLiteral("路由端点不在已选封装的端子范围内。"));
            return token.left(dot)+'-'+pin;
        };
        while (pos<lines.size()) {
            const auto line=take().simplified();
            if (line.isEmpty()) continue;
            if (section==Section::End) fail(QStringLiteral("*END* 后仍有数据。"));
            if (line=="*REMARK*" || line.startsWith("*REMARK* ")) continue;
            if (pos==1 && line.startsWith("!PADS-") && line.endsWith('!')) continue;
            const auto words=line.split(' ');
            const auto& tag=words.first();
            if (tag=="*PARTTYPE*" && section==Section::Start) { section=Section::Types; continue; }
            if (tag=="*PART*" && section==Section::Types && !types.isEmpty()) { section=Section::Instances; continue; }
            if (tag=="*ROUTE*" && section==Section::Instances && !parts.isEmpty()) { section=Section::Routes; continue; }
            if (tag=="*SIGNAL*" && section==Section::Routes && (words.size()==2 || (originalStyle && words.size()==3))) {
                int width=0;
                if (words.size()==3 && !padsInteger(words[2],1,10000,width)) fail(QStringLiteral("路由信号默认线宽无效。"));
                flush();
                signal=words[1]; identifier(signal,40);
                continue;
            }
            if (line=="*END*" && section==Section::Routes && !signal.isEmpty()) {
                flush(); section=Section::End; continue;
            }
            if (tag.startsWith('*')) fail(QStringLiteral("未知段、段顺序错误或信号名无效。"));
            if (section==Section::Types) {
                if (words.size()!=6 || (!originalStyle && (words[3]!="0" || words[4]!="0" || words[5]!="0" || words[1].contains(':'))))
                    fail(QStringLiteral("需要六字段类型行，含门或多封装时请选原式。"));
                identifier(tag,32); identifier(words[2],32);
                if (types.contains(tag) || types.size()>=4096) fail(QStringLiteral("类型重名或超限。"));
                pt::pads::PartType type;
                const auto error=pt::pads::readPartType(words,[&] { return take().simplified(); },type);
                if (!error.isEmpty()) fail(error);
                for (const auto& decal : std::as_const(type.decals)) {
                    identifier(decal,10);
                    if (!terminalCounts.isEmpty() && !terminalCounts.contains(decal)) fail(QStringLiteral("未找到候选封装。"));
                    const int limit=terminalCounts.value(decal,512);
                    for (int pin : std::as_const(type.gatePins)) if (pin>limit) fail(QStringLiteral("门引脚超出候选封装的端子范围。"));
                    for (int pin : std::as_const(type.auxPins)) if (pin>limit) fail(QStringLiteral("附加引脚超出候选封装的端子范围。"));
                }
                gateCount+=type.gates;
                auxiliary+=type.power+type.extra;
                types.insert(tag,type);
            } else if (section==Section::Instances) {
                if (words.size()!=11 || tag.contains('.') || tag.contains('-') || !types.contains(words[1])
                    || (words[6]!="N" && words[6]!="M")) fail(QStringLiteral("未知类型、位号或元件行格式。"));
                for (int i=2; i<10; ++i) {
                    if (i==6 || (i==5 && originalStyle && words[i]=="G")) continue;
                    bool ok=false;
                    const auto value=words[i].toInt(&ok);
                    if (!ok || (i>=7 && value!=0)) fail(QStringLiteral("元件参数有误或含未支持的附加记录。"));
                }
                const auto& options=types.constFind(words[1])->decals;
                int choice=0;
                if (!padsInteger(words[10],0,int(options.size())-1,choice)) fail(QStringLiteral("元件封装索引越界。"));
                const auto& decal=options.at(choice);
                if (choice) ++alternatives;
                if (terminalCounts.contains(decal)) limits.insert(tag,terminalCounts.value(decal));
                component(tag,decal,words[1]);
            } else if (section==Section::Routes && !signal.isEmpty()) {
                if (words.size()!=2 && !(originalStyle && words.size()==3 && (words[2]=="R" || words[2]=="P" || words[2]=="0")))
                    fail(QStringLiteral("端点对或路由类别无效。带点列时请明确选用 PADS 原式。"));
                const auto a=endpoint(tag), b=endpoint(words[1]);
                if (a==b) fail(QStringLiteral("两个端点相同。"));
                for (const auto& pin : {a,b}) if (!seen.contains(pin)) {
                    if (seen.size()+assigned.size()>=20000) fail(QStringLiteral("网表节点超限。"));
                    seen.insert(pin); pins.append(pin);
                }
                if (originalStyle) routePoints();
            } else fail(QStringLiteral("未识别的 PADS 网表记录。"));
        }
        if (section!=Section::End) fail(QStringLiteral("缺少 *END* 或 PADS 必需段。"));
    }
    StudioOutput finish(const QString& format) {
        if (originalStyle) {
            std::sort(declarations.begin(),declarations.end(),[](const auto& a,const auto& b) { return refLess(a.first,b.first); });
            QByteArray header;
            for (const auto& declaration : std::as_const(declarations)) header+=declaration.second;
            output.prepend(header);
        }
        const auto check=LegacyNetlistReader::parse(output);
        if (!check.succeeded()) fail(check.error);
        auto validation=*check.netlist;
        if (originalStyle) for (auto& part : validation.components) {
            if (part.additionalFields!=QStringList{QString(),QString(),QString()}) fail(QStringLiteral("元件保留行不匹配。"));
            part.additionalFields.clear();
        }
        const auto verified=netToEdif(validation);
        if (!verified.error.isEmpty()) fail(verified.error);
        if (check.netlist->components.size()!=parts.size() || check.netlist->nets.size()!=names.size()) fail(QStringLiteral("转换后重读数量不一致。"));
        auto text=QStringLiteral("%1 转 NET：%2 个元件、%3 个网络、%4 个节点。")
            .arg(format).arg(parts.size()).arg(names.size()).arg(assigned.size());
        if (!table.isEmpty()) text+=QStringLiteral(" 封装映射命中 %1 个元件。").arg(hits);
        if (originalStyle && format==QStringLiteral("SCHEMA")) text+=QStringLiteral(" 无名网编号 %1 个，忽略非空保留字段 %2 行。").arg(generated).arg(ignored);
        if (gateCount || auxiliary || alternatives) text+=QStringLiteral(" 门组 %1，附加脚记录 %2，非首选封装 %3 件。未推断隐式网络。").arg(gateCount).arg(auxiliary).arg(alternatives);
        if (geometrySections) text+=QStringLiteral(" 跳过 %1 个板图段，不检查焊盘几何。").arg(geometrySections);
        if (routes) text+=QStringLiteral(" 校验 %1 组路由点列，仅输出引脚关系。").arg(routes);
        return {output,text,{}};
    }
};
}
StudioOutput dialectToNet(const QByteArray& bytes,NetSource source,const QHash<QString,QString>& translations) {
    try {
        Reader reader(translations);
        reader.load(bytes);
        if (source==NetSource::Pads || source==NetSource::Pads2Net) {
            reader.originalStyle=source==NetSource::Pads2Net;
            reader.pads();
            return reader.finish(QStringLiteral("PADS"));
        }
        reader.originalStyle=source==NetSource::Schema2Net;
        if (!reader.originalStyle && source!=NetSource::Schema) return {{},{},QStringLiteral("未指定支持的旧网表类型。")};
        reader.schema();
        return reader.finish(QStringLiteral("SCHEMA"));
    } catch (const QString& error) { return {{},{},error}; }
}
}

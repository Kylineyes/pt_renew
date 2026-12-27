#include "io/StudioEdif.h"
#include "io/DosText.h"
#include "io/LegacyNetlistReader.h"
#include <QSet>

namespace pt {
namespace {
struct Reader {
    const QHash<QString,QString>& table;
    QList<QByteArray> lines;
    qsizetype pos=0;
    QByteArray output;
    QSet<QByteArray> parts,names,assigned;
    int hits=0;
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
        output+="[\r\n"+id+"\r\n"+footprint+"\r\n"+comment+"\r\n]\r\n";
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
            expect({});
            const auto comment=take();
            if (comment.size()>32) fail(QStringLiteral("元件描述超过 32 字节。"));
            expect({}); expect({}); expect("]");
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
            network(name,pins);
        }
    }
    StudioOutput finish(const QString& format) {
        const auto check=LegacyNetlistReader::parse(output);
        if (!check.succeeded()) fail(check.error);
        const auto verified=netToEdif(*check.netlist);
        if (!verified.error.isEmpty()) fail(verified.error);
        if (check.netlist->components.size()!=parts.size() || check.netlist->nets.size()!=names.size()) fail(QStringLiteral("转换后重读数量不一致。"));
        auto text=QStringLiteral("%1 转 NET：%2 个元件、%3 个网络、%4 个节点。")
            .arg(format).arg(parts.size()).arg(names.size()).arg(assigned.size());
        if (!table.isEmpty()) text+=QStringLiteral(" 封装映射命中 %1 个元件。").arg(hits);
        return {output,text,{}};
    }
};
}
StudioOutput dialectToNet(const QByteArray& bytes,NetSource source,const QHash<QString,QString>& translations) {
    try {
        Reader reader(translations);
        reader.load(bytes);
        if (source!=NetSource::Schema) return {{},{},QStringLiteral("未指定支持的旧网表类型。")};
        reader.schema();
        return reader.finish(QStringLiteral("SCHEMA"));
    } catch (const QString& error) { return {{},{},error}; }
}
}

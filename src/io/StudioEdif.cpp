#include "io/StudioEdif.h"
#include "io/LegacyNetlistReader.h"
#include "io/NewFile.h"
#include <QRegularExpression>
#include <QHash>
#include <QSet>

namespace pt {
namespace {
bool plain(const QString& text) {
    if (text.size() > 255) return false;
    for (auto ch : text) if (ch.unicode() < 32 || ch.unicode() > 126 || ch == '"' || ch == '%') return false;
    return true;
}
}
StudioOutput netToEdif(const Netlist& netlist) {
    const auto fail = [](const QString& error) { return StudioOutput{{},{},error}; };
    if (netlist.components.isEmpty() || netlist.components.size() > 4096 || netlist.nets.isEmpty() || netlist.nets.size() > 8192)
        return fail(QStringLiteral("需要有元件声明和网络的 NET，最多 4096 件、8192 网。"));
    QHash<QString,qsizetype> ids;
    QList<QMap<QString,int>> pins(netlist.components.size());
    int padded=0;
    for (qsizetype i = 0; i < netlist.components.size(); ++i) {
        const auto& c = netlist.components.at(i);
        if (!c.additionalFields.isEmpty()) {
            if (c.additionalFields!=QStringList{QString(),QString(),QString()})
                return fail(QStringLiteral("元件只接受原式三个空保留行：")+c.designator);
            ++padded;
        }
        if (c.designator.isEmpty() || c.designator.contains(' ') || ids.contains(c.designator) || !plain(c.designator)
            || !plain(c.footprint) || !plain(c.comment))
            return fail(QStringLiteral("元件声明重复、字段过长或含未支持的字符和附加字段：") + c.designator);
        ids.insert(c.designator,i);
    }
    QSet<QString> names, nodes;
    QByteArray connections;
    for (qsizetype n = 0; n < netlist.nets.size(); ++n) {
        const auto& net = netlist.nets.at(n);
        if (net.name.isEmpty() || !plain(net.name) || names.contains(net.name) || net.nodes.isEmpty()
            || !net.metadata.isEmpty() || !net.metadataBlocks.isEmpty()) return fail(QStringLiteral("网络名重复、网络为空或存在不支持的元数据。"));
        names.insert(net.name);
        connections += "     (net (rename N" + QByteArray::number(n+1) + " \"" + net.name.toLatin1() + "\") (joined\r\n";
        for (const auto& node : net.nodes) {
            if (nodes.size() >= 20000 || !plain(node.token) || node.token.contains(' ') || nodes.contains(node.token))
                return fail(QStringLiteral("节点超限、重复或标识不合法：") + node.token);
            nodes.insert(node.token);
            qsizetype owner = -1;
            QString pin;
            for (qsizetype j = 1; j+1 < node.token.size(); ++j) {
                if (node.token.at(j) != '-') continue;
                const auto it = ids.constFind(node.token.left(j));
                if (it == ids.cend()) continue;
                if (owner != -1) return fail(QStringLiteral("节点有多个可能位号：") + node.token);
                owner = it.value();
                pin = node.token.mid(j+1);
            }
            if (owner < 0) return fail(QStringLiteral("缺少节点对应的元件声明：") + node.token);
            const int port = int(pins.at(owner).size()) + 1;
            pins[owner].insert(pin,port);
            connections += "      (portRef P" + QByteArray::number(port) + " (instanceRef I" + QByteArray::number(owner+1) + "))\r\n";
        }
        connections += "     ))\r\n";
    }
    QByteArray bytes = "(edif PT_RENEW\r\n (edifVersion 2 0 0)\r\n (edifLevel 0)\r\n (keywordMap (keywordLevel 0))\r\n"
                       " (library PARTS (edifLevel 0) (technology (numberDefinition))\r\n";
    QByteArray instances;
    for (qsizetype i = 0; i < pins.size(); ++i) {
        const auto& c = netlist.components.at(i);
        const auto id = QByteArray::number(i+1);
        bytes += "  (cell C" + id + " (cellType GENERIC) (view V (viewType NETLIST) (interface\r\n";
        for (auto it = pins.at(i).cbegin(); it != pins.at(i).cend(); ++it)
            bytes += "   (port (rename P" + QByteArray::number(it.value()) + " \"" + it.key().toLatin1() + "\"))\r\n";
        bytes += "  )))\r\n";
        instances += "     (instance (rename I" + id + " \"" + c.designator.toLatin1() + "\") (viewRef V (cellRef C" + id + "))\r\n"
            "      (property FOOTPRINT (string \"" + c.footprint.toLatin1() + "\")) (property COMMENT_TEXT (string \"" + c.comment.toLatin1() + "\"))";
        if (!c.additionalFields.isEmpty()) instances+=" (property PT_EMPTY_ROWS (string \"3\"))";
        instances+=")\r\n";
    }
    bytes += "  (cell TOP (cellType GENERIC) (view MAIN (viewType NETLIST) (interface)\r\n    (contents\r\n";
    bytes += instances + connections + "    )))\r\n )\r\n (design BOARD (cellRef TOP (libraryRef PARTS)))\r\n)\r\n";
    if (bytes.size() > 8*1024*1024) return fail(QStringLiteral("EDIF 输出超过 8 MiB。"));
    auto summary=QStringLiteral("EDIF 2.0.0 · %1 个元件、%2 个网络、%3 个节点。仅转换显式声明和连接，不推断信号方向。")
        .arg(ids.size()).arg(names.size()).arg(nodes.size());
    if (padded) summary+=QStringLiteral(" 已标记 %1 个元件的 2NET 三空行格式。").arg(padded);
    return {bytes,summary,{}};
}

namespace {
constexpr int tableLimit=256*1024;
QString readTranslations(QByteArray bytes, const QString& format, QHash<QString,QString>& entries) {
    if (bytes.size()>tableLimit) return QStringLiteral("封装映射表超过 256 KiB。");
    if (bytes.endsWith('\x1a')) bytes.chop(1);
    if (bytes.count('\n')>8192) return QStringLiteral("封装映射表超过行数上限。");
    QString section;
    QSet<QString> sections, keys;
    int line=0;
    const auto fail=[&](const QString& reason) { return QStringLiteral("封装映射表第 %1 行：%2").arg(line).arg(reason); };
    for (auto row : bytes.split('\n')) {
        ++line;
        if (row.endsWith('\r')) row.chop(1);
        if (row.isEmpty()) continue;
        const auto text=QString::fromLatin1(row);
        if (text=="EDIF" || text=="SCHEMA" || text=="PADS") {
            if (sections.contains(text)) return fail(QStringLiteral("重复格式段：%1。").arg(text));
            sections.insert(text);
            section=text;
            keys.clear();
            continue;
        }
        const auto pair=text.split(',');
        if (pair.size()!=2) return fail(QStringLiteral("需要格式段名或一对逗号分隔的封装名。"));
        for (const auto& field : pair) {
            if (field.isEmpty() || !plain(field) || field!=field.trimmed() || field=="NETDEF" || field=="ENDPCB"
                || (field.size()==1 && QStringLiteral("[](){}").contains(field)))
                return fail(QStringLiteral("封装名为空、过长或含不支持的字符。"));
        }
        if (keys.contains(pair[0])) return fail(QStringLiteral("段内重复的源名：%1。").arg(pair[0]));
        keys.insert(pair[0]);
        if (!section.isEmpty() && section!=format) continue;
        if (entries.contains(pair[0])) return fail(QStringLiteral("通用段与专用段有重复的源名：%1。").arg(pair[0]));
        entries.insert(pair[0],pair[1]);
    }
    return entries.isEmpty() ? QStringLiteral("表中没有通用映射或 %1 映射。").arg(format) : QString();
}
struct EdifReader {
    struct Name { QString id, text; };
    struct Cell { QString view; QHash<QString,QString> pins; QString label; };
    QHash<QString,QString> translations;
    int hits=0;
    struct Instance { QString ref, cell; };
    const QByteArray& data;
    qsizetype pos = 0;
    QHash<QString,Cell> cells;
    QHash<QString,Instance> instances;
    QSet<QString> networks;
    QByteArray output;
    QString library, top;
    int nodes = 0;

    explicit EdifReader(const QByteArray& bytes) : data(bytes) {}
    [[noreturn]] void fail() const {
        throw QStringLiteral("EDIF 字节 %1：不支持的结构、重复定义或无效引用。").arg(pos+1);
    }
    char peek() {
        while (pos < data.size() && QByteArrayView(" \r\n\t").contains(data.at(pos))) ++pos;
        return pos < data.size() ? data.at(pos) : 0;
    }
    void expect(char symbol) { if (peek() != symbol) fail(); ++pos; }
    QString word() {
        peek();
        const auto start = pos;
        while (pos < data.size() && !QByteArrayView("() \r\n\t\"").contains(data.at(pos))) ++pos;
        if (start == pos || pos-start > 255) fail();
        return QString::fromLatin1(data.constData()+start,pos-start);
    }
    QString id() {
        static const QRegularExpression pattern(QStringLiteral("^(?:[a-zA-Z]|&[0-9])[a-zA-Z0-9_]*$"));
        const auto value = word();
        if (!pattern.match(value).hasMatch()) fail();
        return value;
    }
    void keyword(const QString& value) { if (word().compare(value,Qt::CaseInsensitive)) fail(); }
    void open(const QString& tag) { expect('('); keyword(tag); }
    void close() { expect(')'); }
    QString quoted() {
        expect('"');
        const auto last = data.indexOf('"',pos);
        if (last < pos || last-pos > 255) fail();
        const auto text = QString::fromLatin1(data.constData()+pos,last-pos);
        if (!plain(text)) fail();
        pos = last+1;
        return text;
    }
    Name name() {
        if (peek() != '(') { const auto n = id(); return {n.toUpper(),n}; }
        open("rename");
        Name n{id().toUpper(),quoted()};
        if (n.text.isEmpty() || n.text.trimmed() != n.text) fail();
        close();
        return n;
    }
    void cellRef(const QString& cell) {
        open("cellRef");
        if (id().toUpper() != cell) fail();
        if (peek() == '(') { open("libraryRef"); keyword(library); close(); }
        close();
    }
    void instance() {
        const auto item = name();
        if (instances.contains(item.id) || instances.size() >= 4096) fail();
        open("viewRef");
        const auto view = id().toUpper();
        open("cellRef");
        const auto cell = id().toUpper();
        if (!cells.contains(cell) || cells.value(cell).view != view) fail();
        if (peek() == '(') { open("libraryRef"); keyword(library); close(); }
        close(); close();
        QHash<QString,QString> fields;
        while (peek() == '(') {
            open("property");
            const auto field = id().toUpper();
            if (fields.contains(field) || (field != "FOOTPRINT" && field != "COMMENT_TEXT" && field != "PT_EMPTY_ROWS")) fail();
            open("string");
            const auto value=quoted();
            if (field=="PT_EMPTY_ROWS" && value!="3") fail();
            fields.insert(field,value); close(); close();
        }
        close();
        instances.insert(item.id,{item.text,cell});
        auto package=fields.value("FOOTPRINT");
        const auto found=translations.constFind(package.isEmpty() ? cells.constFind(cell)->label : package);
        if (found!=translations.cend()) {
            package=found.value();
            ++hits;
        }
        output += "[\r\n" + item.text.toLatin1() + "\r\n" + package.toLatin1() + "\r\n"
            + fields.value("COMMENT_TEXT").toLatin1() + "\r\n";
        if (fields.contains("PT_EMPTY_ROWS")) output+="\r\n\r\n\r\n";
        output+="]\r\n";
    }
    void network() {
        const auto n = name();
        if (networks.contains(n.id) || networks.size() >= 8192) fail();
        networks.insert(n.id);
        output += "(\r\n" + n.text.toLatin1() + "\r\n";
        open("joined");
        if (peek() != '(') fail();
        while (peek() == '(') {
            open("portRef"); const auto port = id().toUpper();
            open("instanceRef"); const auto key = id().toUpper(); close(); close();
            const auto part = instances.constFind(key);
            if (part == instances.cend() || ++nodes > 20000) fail();
            const auto pin = cells.value(part->cell).pins.value(port);
            if (pin.isEmpty() || part->ref.contains(' ') || pin.contains(' ')) fail();
            output += part->ref.toLatin1() + '-' + pin.toLatin1() + "\r\n";
        }
        close(); close();
        output += ")\r\n";
    }
    void cell() {
        open("cell");
        const auto cellName=name();
        const auto key=cellName.id;
        if (cells.contains(key) || cells.size() > 4096 || !top.isEmpty()) fail();
        open("cellType"); keyword("generic"); close();
        open("view");
        Cell def{name().id,{},cellName.text};
        open("viewType"); keyword("netlist"); close();
        open("interface");
        QSet<QString> labels;
        while (peek() == '(') {
            open("port"); const auto port = name(); close();
            if (def.pins.contains(port.id) || labels.contains(port.text) || def.pins.size() >= 20000) fail();
            labels.insert(port.text);
            def.pins.insert(port.id,port.text);
        }
        close();
        if (peek() == '(') {
            if (!def.pins.isEmpty()) fail();
            top = key;
            open("contents");
            while (peek() == '(') {
                expect('(');
                const auto tag = word().toLower();
                if (tag == "instance" && networks.isEmpty()) instance();
                else if (tag == "net") network();
                else fail();
            }
            close();
        } else cells.insert(key,def);
        close(); close();
    }
    void parse() {
        open("edif"); name();
        open("edifVersion"); keyword("2"); keyword("0"); keyword("0"); close();
        open("edifLevel"); keyword("0"); close();
        open("keywordMap"); open("keywordLevel"); keyword("0"); close(); close();
        open("library"); library = name().id;
        open("edifLevel"); keyword("0"); close();
        open("technology"); open("numberDefinition"); close(); close();
        while (peek() == '(') cell();
        close();
        open("design"); name(); cellRef(top); close(); close();
        peek();
        if (pos != data.size() || top.isEmpty() || !nodes || output.size() > 8*1024*1024) fail();
    }
};
}

StudioOutput edifToNet(const QByteArray& bytes, const QByteArray* translations) {
    if (bytes.size() > 8*1024*1024) return {{},{},QStringLiteral("EDIF 超过 8 MiB。")};
    EdifReader reader(bytes);
    if (translations) {
        const auto error=readTranslations(*translations,QStringLiteral("EDIF"),reader.translations);
        if (!error.isEmpty()) return {{},{},error};
    }
    try { reader.parse(); } catch (const QString& error) { return {{},{},error}; }
    const auto check = LegacyNetlistReader::parse(reader.output);
    if (!check.succeeded()) return {{},{},check.error};
    const auto verified = netToEdif(*check.netlist);
    if (!verified.error.isEmpty()) return {{},{},verified.error};
    auto summary=QStringLiteral("NET · %1 个元件、%2 个网络、%3 个节点。")
        .arg(reader.instances.size()).arg(reader.networks.size()).arg(reader.nodes);
    if (translations) summary+=QStringLiteral(" 封装映射命中 %1 个元件，未命中 %2 个。")
        .arg(reader.hits).arg(reader.instances.size()-reader.hits);
    return {reader.output,summary,{}};
}

StudioOutput importNet(const QByteArray& bytes,const QString& translationPath,NetSource source) {
    if (translationPath.isEmpty()) return source==NetSource::Edif ? edifToNet(bytes) : dialectToNet(bytes,source,{});
    QFile file(translationPath);
    if (!QFileInfo(translationPath).isFile()) return {{},{},QStringLiteral("请指定已有的封装映射表。")};
    if (!file.open(QIODevice::ReadOnly)) return {{},{},file.errorString()};
    const auto table=file.read(tableLimit+1);
    if (file.error()!=QFile::NoError) return {{},{},file.errorString()};
    if (source==NetSource::Edif) return edifToNet(bytes,&table);
    QHash<QString,QString> entries;
    const auto section=(source==NetSource::Pads || source==NetSource::Pads2Net) ? QStringLiteral("PADS") : QStringLiteral("SCHEMA");
    const auto error=readTranslations(table,section,entries);
    if (!error.isEmpty()) return {{},{},error};
    return dialectToNet(bytes,source,entries);
}

QString convertNetworkFile(const QString& source,const QString& target,const QString& translationPath,NetSource format) {
    if (QFileInfo(target).suffix().compare("net",Qt::CaseInsensitive) == 0) {
        QFile file(source);
        if (!file.open(QIODevice::ReadOnly)) return file.errorString();
        const auto bytes = file.read(8*1024*1024+1);
        if (file.error() != QFile::NoError) return file.errorString();
        const auto out = importNet(bytes,translationPath,format);
        if (!out.error.isEmpty()) return out.error;
        return writeNewFile(target,QStringLiteral("net"),out.bytes);
    }
    if (!translationPath.isEmpty() || format!=NetSource::Edif) return QStringLiteral("旧网表来源和封装映射仅适用于转换到 NET。");
    const auto read = LegacyNetlistReader::readFile(source);
    if (!read.succeeded()) return read.error;
    const auto out = netToEdif(*read.netlist);
    if (!out.error.isEmpty()) return out.error;
    return writeNewFile(target,QStringLiteral("edf"),out.bytes);
}
}

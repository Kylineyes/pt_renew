#include "io/StudioEdif.h"
#include <QCoreApplication>
#include <QTextStream>

int main(int argc, char** argv) {
    QCoreApplication app(argc,argv);
    const auto args=app.arguments();
    const auto usage=[] {
        QTextStream(stderr) << QStringLiteral("用法：pt-net-convert 输入.net 新文件.edf，或 pt-net-convert 来源 新文件.net [--from edif|schema|pads|schema-2net|pads-2net] [--trans 表.txt]\n");
        return 2;
    };
    if (args.size()<3 || args.size()%2==0) return usage();
    QString table;
    auto format=pt::NetSource::Edif;
    bool specified=false;
    for (int i=3; i<args.size(); i+=2) {
        if (args[i+1].isEmpty()) return usage();
        if (args[i]=="--trans" && table.isEmpty()) table=args[i+1];
        else if (args[i]=="--from" && !specified) {
            specified=true;
            const auto name=args[i+1].toLower();
            if (name=="schema") format=pt::NetSource::Schema;
            else if (name=="schema-2net") format=pt::NetSource::Schema2Net;
            else if (name=="pads") format=pt::NetSource::Pads;
            else if (name=="pads-2net") format=pt::NetSource::Pads2Net;
            else if (name!="edif") return usage();
        } else return usage();
    }
    if (specified && !args[2].endsWith(".net",Qt::CaseInsensitive)) return usage();
    if (format==pt::NetSource::Pads2Net)
        QTextStream(stderr)<<QStringLiteral("PADS 原式只输出声明，忽略板图几何，不验证焊盘与路由位置。\n");
    if (format==pt::NetSource::Schema2Net)
        QTextStream(stderr)<<QStringLiteral("SCHEMA 原式转换：三个保留行不写入输出，无名网自动编号。\n");
    const auto error=pt::convertNetworkFile(args[1],args[2],table,format);
    if (!error.isEmpty()) { QTextStream(stderr) << error << '\n'; return 1; }
    QTextStream(stdout) << QStringLiteral("已另存转换结果：") << args.at(2) << '\n';
    return 0;
}

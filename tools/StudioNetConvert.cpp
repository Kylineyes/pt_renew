#include "io/StudioEdif.h"
#include <QCoreApplication>
#include <QTextStream>

int main(int argc, char** argv) {
    QCoreApplication app(argc,argv);
    const auto args = app.arguments();
    if (args.size()!=3 && !(args.size()==5 && args[3]==QStringLiteral("--trans") && !args[4].isEmpty())) {
        QTextStream(stderr) << QStringLiteral("用法：pt-net-convert 输入.net 新文件.edf，或 pt-net-convert 输入.edf 新文件.net [--trans 表.txt]\n");
        return 2;
    }
    const auto error = pt::convertNetworkFile(args.at(1),args.at(2),args.value(4));
    if (!error.isEmpty()) { QTextStream(stderr) << error << '\n'; return 1; }
    QTextStream(stdout) << QStringLiteral("已另存转换结果：") << args.at(2) << '\n';
    return 0;
}

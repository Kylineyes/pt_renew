#include "io/StudioEdif.h"
#include <QCoreApplication>
#include <QTextStream>

int main(int argc, char** argv) {
    QCoreApplication app(argc,argv);
    const auto args = app.arguments();
    if (args.size() != 3) {
        QTextStream(stderr) << QStringLiteral("用法：pt-net-convert 输入.net 新文件.edf\n");
        return 2;
    }
    const auto error = pt::convertNetworkFile(args.at(1),args.at(2));
    if (!error.isEmpty()) { QTextStream(stderr) << error << '\n'; return 1; }
    QTextStream(stdout) << QStringLiteral("已另存 EDIF：") << args.at(2) << '\n';
    return 0;
}

#include "io/NewFile.h"
#include "io/StudioPadsBoard.h"
#include <QCoreApplication>
#include <QTextStream>

int main(int argc,char** argv) {
    QCoreApplication app(argc,argv);
    const auto args=app.arguments();
    if (args.size()!=4 && !(args.size()==5 && args[4]=="--pads2pcb")) {
        QTextStream(stderr)<<QStringLiteral("用法：pt-pads-convert 板图.asc 层对照.dat 新文件.pcb [--pads2pcb]\n");
        return 2;
    }
    const auto result=pt::readPadsBoard(args[1],args[2],args.size()==5);
    const auto error=result.error.isEmpty() ? pt::writeNewFile(args[3],QStringLiteral("pcb"),result.bytes) : result.error;
    if (!error.isEmpty()) { QTextStream(stderr)<<error<<'\n'; return 1; }
    QTextStream(stdout)<<result.summary<<'\n';
    return 0;
}

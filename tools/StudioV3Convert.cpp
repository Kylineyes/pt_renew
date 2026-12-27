#include "io/NewFile.h"
#include "io/StudioV3.h"
#include <QCoreApplication>
#include <QTextStream>

int main(int argc, char** argv) {
    QCoreApplication app(argc,argv);
    const auto args=app.arguments();
    const auto usage=[] {
        QTextStream(stderr) << QStringLiteral("用法：pt-v3-convert 输入.pcb 新文件.pcb [--elongated] [--hide-comments] [--hide-designators]\n"
                                               "或：pt-v3-convert 输入.lib 新文件.lib [--elongated]\n");
        return 2;
    };
    if (args.size()<3) return usage();
    pt::V3Options options;
    for (int i=3; i<args.size(); ++i) {
        if (args[i]==QStringLiteral("--elongated")) options.elongated=true;
        else if (args[i]==QStringLiteral("--hide-comments")) options.comments=false;
        else if (args[i]==QStringLiteral("--hide-designators")) options.designators=false;
        else return usage();
    }
    const bool library=QFileInfo(args[1]).suffix().compare(QStringLiteral("lib"),Qt::CaseInsensitive)==0;
    if (library && (!options.comments || !options.designators)) return usage();
    const auto result=pt::readV3(args[1],options,library);
    const auto suffix=library ? QStringLiteral("lib") : QStringLiteral("pcb");
    const auto error=result.error.isEmpty() ? pt::writeNewFile(args[2],suffix,result.bytes) : result.error;
    if (!error.isEmpty()) { QTextStream(stderr) << error << '\n'; return 1; }
    QTextStream(stdout) << result.summary << '\n';
    return 0;
}

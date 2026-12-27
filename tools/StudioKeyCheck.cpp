#include "application/StudioMacros.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>

int main(int argc, char** argv) {
    QCoreApplication app(argc,argv);
    const auto args = app.arguments();
    if (args.size() != 2) {
        QTextStream(stderr) << QStringLiteral("用法：pt-key-check 输入.key\n");
        return 2;
    }
    QFile file(args.at(1));
    if (!file.open(QIODevice::ReadOnly)) { QTextStream(stderr) << file.errorString() << '\n'; return 1; }
    const auto bytes = file.read(128*1024+1);
    if (file.error() != QFile::NoError) { QTextStream(stderr) << file.errorString() << '\n'; return 1; }
    pt::LegacyKeyTable table, roundtrip;
    const auto error = table.read(bytes,false);
    if (!error.isEmpty()) { QTextStream(stderr) << error << '\n'; return 1; }
    const auto encoded = table.encode();
    if (!roundtrip.read(encoded,false).isEmpty() || roundtrip.encode() != encoded) {
        QTextStream(stderr) << QStringLiteral("规范化重读不一致。\n");
        return 1;
    }
    int ready = 0, reserved = 0, truncated = 0, manual = 0, literal = 0;
    QJsonArray definitions;
    for (const auto& entry : table.entries()) {
        const auto result = table.expand(entry.trigger);
        if (!result.commands.isEmpty()) ++ready;
        else {
            const auto explicitRun = table.expand(entry.trigger,true);
            if (!explicitRun.commands.isEmpty()) ++manual;
            if (!explicitRun.literal.isEmpty()) ++literal;
        }
        if (entry.shortcut().isEmpty()) ++reserved;
        if (result.queueFull || result.depthLimit) ++truncated;
        definitions.append(QJsonObject{{"trigger",entry.trigger},{"keys",int(result.keys.size())},
            {"commands",QJsonArray::fromStringList(result.commands)},{"reason",result.reason}});
    }
    const QJsonObject output{{"inputSha256",QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex())},
        {"count",int(definitions.size())},{"ready",ready},{"reserved",reserved},{"truncated",truncated},
        {"manualOnly",manual},{"literalOnly",literal},{"unsupported",int(definitions.size())-ready-manual-literal},
        {"canonicalRoundTrip",true},{"identicalBytes",bytes == encoded},{"executed",false},{"definitions",definitions}};
    const auto json = QJsonDocument(output).toJson();
    QFile stream;
    if (!stream.open(stdout,QIODevice::WriteOnly) || stream.write(json) != json.size() || !stream.flush()) return 1;
    return 0;
}

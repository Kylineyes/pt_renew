#pragma once

#include <QFileInfo>
#include <QRegularExpression>
#include <QTemporaryFile>

namespace pt {
inline QString writeNewFile(const QString& path, const QString& extension, const QByteArray& bytes) {
    const QFileInfo target(path);
    static const QRegularExpression reserved(QStringLiteral("^(CON|NUL|AUX|PRN|COM[0-9¹²³]|LPT[0-9¹²³]|CONIN\\$|CONOUT\\$)$"),
                                             QRegularExpression::CaseInsensitiveOption);
    if (bytes.isEmpty() || target.fileName().contains(':') || reserved.match(target.fileName().section('.',0,0).trimmed()).hasMatch()
        || target.suffix().compare(extension,Qt::CaseInsensitive) != 0 || target.completeBaseName().isEmpty())
        return QStringLiteral("请选择常规的 .%1 文件名并确保输出内容非空。").arg(extension);
    if (target.exists() || target.isSymLink()) return QStringLiteral("目标已存在，禁止覆盖。");
    QTemporaryFile file(target.absolutePath()+QStringLiteral("/.pt-renew-XXXXXX"));
    if (!file.open() || file.write(bytes) != bytes.size() || !file.flush()) return file.errorString();
    file.close();
    if (!file.rename(target.absoluteFilePath())) return file.errorString();
    file.setAutoRemove(false);
    return {};
}
}

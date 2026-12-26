#include "application/StudioDefaults.h"

#include <QJsonDocument>
#include <QJsonObject>

namespace pt {

QString StudioDefaults::validate() const {
    if (grid < 1 || grid > 1000 || track < 1 || track > 200 || arc < 0 || arc > 200
        || textHeight < 1 || textHeight > 1000 || textStroke < 1 || textStroke > 200)
        return QStringLiteral("网格、走线、圆弧或文字尺寸超出范围。");
    if (outer < 2 || outer > 400 || drill < 1 || drill >= outer)
        return QStringLiteral("通孔外径须为 2–400 mil，孔径须为正且小于外径。");
    return {};
}

QByteArray StudioDefaults::encode() const {
    if (!validate().isEmpty()) return {};
    return QJsonDocument(QJsonObject{{"format", "PT Renew Defaults 1"}, {"grid", grid}, {"track", track},
        {"outer", outer}, {"drill", drill}, {"arc", arc}, {"textHeight", textHeight}, {"textStroke", textStroke}}).toJson();
}

std::optional<StudioDefaults> StudioDefaults::decode(const QByteArray& bytes) {
    if (bytes.size() > maxBytes) return {};
    const auto obj = QJsonDocument::fromJson(bytes).object();
    if (obj.size() != 8 || obj.value("format").toString() != QStringLiteral("PT Renew Defaults 1")) return {};
    StudioDefaults next{obj.value("grid").toInt(-1), obj.value("track").toInt(-1), obj.value("outer").toInt(-1),
        obj.value("drill").toInt(-1), obj.value("arc").toInt(-1), obj.value("textHeight").toInt(-1),
        obj.value("textStroke").toInt(-1)};
    if (!next.validate().isEmpty()) return {};
    return next;
}

}

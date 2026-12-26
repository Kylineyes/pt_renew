#pragma once

#include <QByteArray>
#include <QString>
#include <optional>

namespace pt {

struct StudioDefaults {
    static constexpr int maxBytes = 4096;
    int grid = 100;
    int track = 12;
    int outer = 80;
    int drill = 30;
    int arc = 0;
    int textHeight = 100;
    int textStroke = 6;

    QString validate() const;
    QByteArray encode() const;
    static std::optional<StudioDefaults> decode(const QByteArray& bytes);
};

}

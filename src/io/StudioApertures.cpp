#include "io/StudioApertures.h"
#include "io/DosText.h"
#include <QRegularExpression>

namespace pt {
QStringList Apertures::shapes() {
    return {"CIRCULAR","RECTANGULAR","SQUARE","OCTAGONAL","ROUNDRECT","CROSSHAIR","MOIRE"};
}
QStringList Apertures::uses() { return {"MULTI","LINE","FLASH"}; }

QString Apertures::set(int oldCode, int code, const Aperture& value) {
    if (code < 10 || code > 999 || (oldCode && !m_entries.contains(oldCode))) return QStringLiteral("请使用 D10–D999 的有效编号。");
    if (oldCode != code && m_entries.contains(code)) return QStringLiteral("D%1 已存在，未覆盖。").arg(code);
    if (!shapes().contains(value.shape) || !uses().contains(value.use)) return QStringLiteral("形状或用途未支持。");
    if (value.x < 1 || value.x > 50000 || value.y < 1 || value.y > 50000 || value.hole < 0 || value.hole >= qMin(value.x,value.y))
        return QStringLiteral("X/Y 尺寸须为 1–50000 mil，开孔须为 0 或小于两轴尺寸。");
    if (value.shape == "SQUARE" && value.x != value.y) return QStringLiteral("方形光圈的 X 和 Y 须相等。");
    if (oldCode) m_entries.remove(oldCode);
    m_entries.insert(code,value);
    return {};
}

QString Apertures::read(const QByteArray& bytes, bool merge) {
    if (bytes.size() > maxBytes) return QStringLiteral("光圈表超过 256 KiB。");
    const auto end = dosTextEnd(bytes);
    if (end < 0) return QStringLiteral("DOS 结束符后有多余数据。");
    static const QRegularExpression pattern(QStringLiteral(R"(^D([0-9]{1,3}) ([A-Z]+) ([0-9]{1,5}) ([0-9]{1,5}) ([0-9]{1,5})(?: ([A-Z]+))?$)"));
    Apertures candidate = merge ? *this : Apertures{};
    int count = 0, line = 0;
    for (auto row : bytes.left(end).split('\n')) {
        ++line;
        if (row.endsWith('\r')) row.chop(1);
        for (auto c : row) if (c != '\t' && (c < 32 || c > 126)) return QStringLiteral("第 %1 行不是可打印 ASCII。").arg(line);
        row = row.simplified();
        if (row.isEmpty() || row.startsWith(';')) continue;
        const auto m = pattern.match(QString::fromLatin1(row).toUpper());
        if (!m.hasMatch()) return QStringLiteral("第 %1 行：应为 D码 形状 X Y 开孔 [用途]。").arg(line);
        const Aperture value{m.captured(2),m.captured(3).toInt(),m.captured(4).toInt(),m.captured(5).toInt(),
            m.hasCaptured(6) ? m.captured(6) : QStringLiteral("MULTI")};
        const auto error = candidate.set(0,m.captured(1).toInt(),value);
        if (!error.isEmpty()) return QStringLiteral("第 %1 行：").arg(line) + error;
        ++count;
    }
    if (!count) return QStringLiteral("光圈表为空。");
    *this = std::move(candidate);
    return {};
}

QByteArray Apertures::encode() const {
    QByteArray bytes;
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it) {
        bytes += 'D' + QByteArray::number(it.key()) + ' ' + it->shape.toLatin1() + ' ' + QByteArray::number(it->x)
            + ' ' + QByteArray::number(it->y) + ' ' + QByteArray::number(it->hole) + ' ' + it->use.toLatin1() + "\r\n";
    }
    return bytes;
}
}

#include "application/StudioBoard.h"
#include "io/LegacyPcbReader.h"
#include "io/NewFile.h"
#include <QSaveFile>
#include <QUuid>
#include <QLockFile>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace pt {
namespace {
constexpr int minimumBoard = 200;
constexpr int maximumBoard = 50000;
constexpr qsizetype maximumTracks = 4096;
constexpr qsizetype maximumHistory = 256;
constexpr qsizetype maximumDeleted = 5000;

QString destinationError(const QString& path, const QString& original) {
    if (path.trimmed().isEmpty()) return QStringLiteral("另存为路径不能为空。");
    const QFileInfo target(path);
    const auto name = target.fileName();
    const auto device = name.section(QLatin1Char('.'), 0, 0).toUpper();
    if (name.contains(QLatin1Char(':')) || device == QStringLiteral("CON") || device == QStringLiteral("PRN")
        || device == QStringLiteral("AUX") || device == QStringLiteral("NUL")
        || (device.size() == 4 && (device.startsWith(QStringLiteral("COM")) || device.startsWith(QStringLiteral("LPT")))
            && device[3] >= QLatin1Char('1') && device[3] <= QLatin1Char('9')))
        return QStringLiteral("目标必须是普通 PCB 文件名，不能使用设备名或备用数据流。");
    if (target.suffix().compare(QStringLiteral("pcb"), Qt::CaseInsensitive) != 0)
        return QStringLiteral("目标文件必须使用 .pcb 扩展名。");
    if (target.exists() || target.isSymLink()) return QStringLiteral("目标已存在，独立画板只允许另存为全新文件。");
    if (!original.isEmpty()) {
        const QFileInfo source(original);
        QString from = QDir::cleanPath((source.dir().canonicalPath().isEmpty() ? source.absolutePath() : source.dir().canonicalPath()) + QLatin1Char('/') + source.fileName());
        QString to = QDir::cleanPath((target.dir().canonicalPath().isEmpty() ? target.absolutePath() : target.dir().canonicalPath()) + QLatin1Char('/') + target.fileName());
#ifdef Q_OS_WIN
        if (from.compare(to, Qt::CaseInsensitive) == 0) return QStringLiteral("独立画板的现有源文件不可覆盖。");
#else
        if (from == to) return QStringLiteral("独立画板的现有源文件不可覆盖。");
#endif
    }
    if (!target.dir().exists()) return QStringLiteral("目标文件夹不存在。");
    return {};
}

bool inside(QPoint p, int width, int height) {
    return p.x() >= 0 && p.y() >= 0 && p.x() <= width && p.y() <= height;
}

QRectF strokeBounds(const StudioItem& item) {
    const auto half = qCeil(item.width / 2.0);
    return QRectF(item.start, item.end).normalized().adjusted(-half, -half, half, half);
}
}

QRectF StudioText::bounds() const {
    QPointF end(advance(), height);
    for (int turn = 0; turn < direction; ++turn) end = {-end.y(), end.x()};
    if (mirrored) end.setX(-end.x());
    const auto half = stroke / 2.0;
    return QRectF(position, QPointF(position) + end).normalized().adjusted(-half, -half, half, half);
}

Arc StudioArc::arc() const {
    return {center, radius, quadrants, width, layer, {}};
}

QRectF StudioArc::bounds() const {
    const double r = radius, half = width / 2.0;
    const QPointF low(center.x() - ((quadrants & 6) ? r : 0) - half,
                      center.y() - ((quadrants & 12) ? r : 0) - half);
    const QPointF high(center.x() + ((quadrants & 9) ? r : 0) + half,
                       center.y() + ((quadrants & 3) ? r : 0) + half);
    return {low, high};
}

Pad StudioHole::pad() const {
    return {center, diameter, sizeY(), shape, drill, 0, layer, name, {}};
}

QRectF StudioHole::bounds() const {
    return {center.x() - diameter / 2.0, center.y() - sizeY() / 2.0, qreal(diameter), qreal(sizeY())};
}

QPoint StudioPart::second() const {
    static const QPoint offsets[] = {{300, 0}, {0, 300}, {-300, 0}, {0, -300}};
    return origin + offsets[turns];
}

QPoint StudioDocument::snap(QPoint point, int layer, int radius, int grid) const {
    grid = qMax(1, grid);
    QPoint best(qRound(double(point.x()) / grid) * grid, qRound(double(point.y()) / grid) * grid);
    if (radius < 0) return best;
    double distance = radius;
    bool found = false;
    const auto consider = [&](QPoint p) {
        const double d = std::hypot(double(point.x()) - p.x(), double(point.y()) - p.y());
        if (d < distance || (!found && d == distance)) {
            best = p;
            distance = d;
            found = true;
        }
    };
    for (const auto& h : holes) if (h.visibleOn(layer)) consider(h.center);
    for (const auto& p : parts) {
        if (p.definition) {
            const auto geometry = p.placed();
            for (const auto& pin : geometry.pads)
                if (pin.layer == 13 || pin.layer == layer) consider(pin.center.toPoint());
        } else {
            consider(p.origin);
            consider(p.second());
        }
    }
    for (const auto& t : tracks) {
        if (t.layer != layer) continue;
        consider(t.start);
        consider(t.end);
    }
    return best;
}

QString StudioDocument::validate() const {
    if (width < minimumBoard || height < minimumBoard || width > maximumBoard || height > maximumBoard)
        return QStringLiteral("独立画板的两轴尺寸须为 200 至 50000 mil。");
    if (tracks.size() > maximumTracks) return QStringLiteral("自由走线数超过 4096 条安全限制。");
    if (parts.size() > 512) return QStringLiteral("封装上限为 512 件。");
    QSet<int> numbers;
    QSet<QString> references;
    qsizetype members = 0;
    const auto fits = [&](QPoint p) {
        return p.x() >= 40 && p.y() >= 40 && p.x() <= width - 40 && p.y() <= height - 40;
    };
    for (const auto& part : parts) {
        if (part.number < 1 || part.number > 999999 || numbers.contains(part.number) || part.turns < 0 || part.turns > 3)
            return QStringLiteral("元件位号重复或姿态无效。");
        numbers.insert(part.number);
        const auto ref = part.designator().toUpper();
        if (references.contains(ref)) return QStringLiteral("元件位号已被占用。");
        references.insert(ref);
        if (part.definition) {
            members += part.definition->primitiveCount();
            if (members > 4096) return QStringLiteral("库元件成员总数超出 4096。");
            const auto reason = part.validateInstance(width, height);
            if (!reason.isEmpty()) return reason;
        } else if (part.flipped || !fits(part.origin) || !fits(part.second())) return QStringLiteral("内置元件不支持翻面或焊盘越界。");
    }
    QSet<quint64> ids;
    if (texts.size() > 1024) return QStringLiteral("文字上限为 1024 条。");
    for (const auto& t : texts) {
        if (!t.id || ids.contains(t.id) || t.height < 1 || t.height > 1000 || t.stroke < 1 || t.stroke > 200
            || t.direction < 0 || t.direction > 3 || (t.layer < 1 || t.layer > 8))
            return QStringLiteral("文字的图层、方向或尺寸不符合规范。");
        if (t.value.trimmed().isEmpty() || t.value.size() > 32 || std::any_of(t.value.cbegin(), t.value.cend(),
                [](QChar c) { return c.unicode() < 32 || c.unicode() > 126; }))
            return QStringLiteral("正文限 1–32 个可打印 ASCII 字符，不能全为空格。");
        if (!QRectF(0, 0, width, height).contains(t.bounds())) return QStringLiteral("文字范围超出画板。");
        ids.insert(t.id);
    }
    if (arcs.size() > 1024) return QStringLiteral("圆弧上限为 1024 条。");
    for (const auto& a : arcs) {
        if (!a.id || ids.contains(a.id) || a.radius <= 0 || a.radius > 50000 || a.width < 1 || a.width > 200
            || (!artworkLayer(a.layer) && a.layer != 13) || a.quadrants < 1 || a.quadrants > 15)
            return QStringLiteral("圆弧须有正半径、1–200 mil 线宽和至少一个象限，位于顶、底或多层。");
        if (!QRectF(0, 0, width, height).contains(a.bounds())) return QStringLiteral("圆弧含线宽超出画板。");
        ids.insert(a.id);
    }
    if (zones.size() > 256) return QStringLiteral("矩形铜区上限为 256 个。");
    for (const auto& z : zones) {
        if (!z.id || ids.contains(z.id) || (!artworkLayer(z.layer) && z.layer != 12)) return QStringLiteral("矩形身份或图层无效。");
        ids.insert(z.id);
        if (!inside(z.low, width, height) || !inside(z.high, width, height)
            || z.low.x() >= z.high.x() || z.low.y() >= z.high.y())
            return QStringLiteral("请在板内选取矩形的两个对角，宽高均须大于零。");
    }
    if (holes.size() > 2048) return QStringLiteral("独立通孔总数超过 2048 个。");
    for (const auto& hole : holes) {
        if (!hole.id || ids.contains(hole.id)) return QStringLiteral("通孔身份无效。");
        ids.insert(hole.id);
        if (hole.diameter < 2 || hole.diameter > 400 || hole.sizeY() < 2 || hole.sizeY() > 400
            || hole.shape < 1 || hole.shape > 4 || (hole.layer != 1 && hole.layer != 6 && hole.layer != 13))
            return QStringLiteral("焊盘形状或图层无效，X/Y 尺寸限 2–400 mil。");
        if (hole.via && (hole.shape != 1 || hole.layer != 13 || hole.sizeY() != hole.diameter || hole.name != QStringLiteral("P")))
            return QStringLiteral("过孔必须是跨层圆形。");
        if (hole.layer == 13 ? hole.drill < 1 || hole.drill >= qMin(hole.diameter, hole.sizeY()) : hole.drill != 0)
            return QStringLiteral("通孔孔径须为正且小于两个外形尺寸；贴片孔径须为零。");
        if (hole.name.isEmpty() || hole.name.size() > 32 || std::any_of(hole.name.cbegin(), hole.name.cend(),
                [](QChar c) { return c.unicode() < 33 || c.unicode() > 126; }))
            return QStringLiteral("焊盘名限 1–32 个非空格可打印 ASCII 字符。");
        if (!QRectF(0, 0, width, height).contains(hole.bounds())) return QStringLiteral("焊盘或过孔越界。");
    }
    for (qsizetype i = 0; i < tracks.size(); ++i) {
        const auto& track = tracks.at(i);
        if (!track.id || ids.contains(track.id)) return QStringLiteral("自由走线身份为空或重复。");
        ids.insert(track.id);
        if (track.width < 1 || track.width > 200 || !artworkLayer(track.layer))
            return QStringLiteral("独立画板只允许 1 至 200 mil 信号层或丝印线。");
        if (track.start == track.end) return QStringLiteral("不允许零长度走线。");
        if (!inside(track.start, width, height) || !inside(track.end, width, height)
            || !QRectF(QPoint(0, 0), QSizeF(width, height)).contains(strokeBounds(track)))
            return QStringLiteral("走线含宽外框超出画板边界。");
    }
    if (const auto reason = validateOutline(); !reason.isEmpty()) return reason;
    return validateKeepouts();
}

QByteArray StudioDocument::encode() const {
    if (!validate().isEmpty()) return {};
    QByteArray result("PCB FILE 4\r\n");
    const auto points = perimeter();
    for (qsizetype i = 0; i < points.size(); ++i) {
        const auto a = points.at(i), b = points.at((i+1)%points.size());
        result += "FT\r\n" + QByteArray::number(a.x()) + ' ' + QByteArray::number(a.y()) + ' '
            + QByteArray::number(b.x()) + ' ' + QByteArray::number(b.y()) + " 8 11 0\r\n";
    }
    for (const auto& track : tracks) {
        result += "FT\r\n" + QByteArray::number(track.start.x()) + ' ' + QByteArray::number(track.start.y()) + ' '
            + QByteArray::number(track.end.x()) + ' ' + QByteArray::number(track.end.y()) + ' '
            + QByteArray::number(track.width) + ' ' + QByteArray::number(track.layer) + "\r\n";
    }
    for (const auto& h : holes) {
        const auto d = QByteArray::number(h.diameter);
        const auto drill = QByteArray::number(h.drill);
        result += h.via ? "FV\r\n" : "FP\r\n";
        result += QByteArray::number(h.center.x()) + ' ' + QByteArray::number(h.center.y()) + ' ' + d + ' ';
        result += h.via ? drill + "\r\n" : QByteArray::number(h.sizeY()) + ' ' + QByteArray::number(h.shape) + ' '
            + drill + " 0 " + QByteArray::number(h.layer) + "\r\n" + h.name.toLatin1() + "\r\n";
    }
    for (const auto& part : parts) {
        if (part.definition) {
            result += part.encodeInstance();
            continue;
        }
        const auto xy = [](QPoint p) { return QByteArray::number(p.x()) + ' ' + QByteArray::number(p.y()); };
        const auto origin = xy(part.origin);
        result += "COMP\r\nR" + QByteArray::number(part.number) + "\r\nAXIAL300\r\nR\r\n";
        result += (origin + " 10 0 1 7\r\n").repeated(2) + origin + " 2 2 2\r\n";
        result += "CP\r\n" + origin + " 80 80 1 30 0 13\r\n1\r\n";
        result += "CP\r\n" + xy(part.second()) + " 80 80 1 30 0 13\r\n2\r\nENDCOMP\r\n";
    }
    for (const auto& z : zones) {
        result += "FF\r\n" + QByteArray::number(z.low.x()) + ' ' + QByteArray::number(z.low.y()) + ' '
            + QByteArray::number(z.high.x()) + ' ' + QByteArray::number(z.high.y()) + ' ' + QByteArray::number(z.layer) + "\r\n";
    }
    for (const auto& a : arcs) {
        result += "FA\r\n" + QByteArray::number(a.center.x()) + ' ' + QByteArray::number(a.center.y()) + ' '
            + QByteArray::number(a.radius) + ' ' + QByteArray::number(a.quadrants) + ' '
            + QByteArray::number(a.width) + ' ' + QByteArray::number(a.layer) + "\r\n";
    }
    for (const auto& t : texts) {
        result += "FS\r\n" + QByteArray::number(t.position.x()) + ' ' + QByteArray::number(t.position.y()) + ' '
            + QByteArray::number(t.height) + ' ' + QByteArray::number(t.direction + (t.mirrored ? 16 : 0)) + ' '
            + QByteArray::number(t.stroke) + ' ' + QByteArray::number(t.layer) + "\r\n" + t.value.toLatin1() + "\r\n";
    }
    result += "ENDPCB\r\n";
    return result;
}

std::optional<StudioDocument> StudioDocument::decode(const QByteArray& bytes, QString* error) {
    if (error) error->clear();
    const auto fail = [&](const QString& reason) -> std::optional<StudioDocument> {
        if (error) *error = reason;
        return std::nullopt;
    };
    const auto read = LegacyPcbReader::parseWithLayout(bytes);
    if (!read.succeeded()) return fail(read.error);
    if (read.document->components.size() > 512
        || read.document->texts.size() > 1024
        || read.document->embeddedNetlist || read.document->tracks.size() < 3)
        return fail(QStringLiteral("独立板图缺少板框或包含不支持的图元。"));
    const auto& records = read.layout.topLevelRecords;
    const auto& all = read.document->tracks;
    StudioDocument result;
    QList<QPoint> points;
    QPoint high;
    for (const auto& edge : all) {
        if (edge.layer != 11 || edge.source.component >= 0) break;
        if (points.size() == 128 || edge.width != 8 || edge.extra != 0)
            return fail(QStringLiteral("板框应由最多 128 段宽 8 mil 的规范板框线组成。"));
        const auto p = edge.start.toPoint();
        high = {qMax(high.x(),p.x()), qMax(high.y(),p.y())};
        points.append(p);
    }
    if (points.size() < 3) return fail(QStringLiteral("板框未闭合。"));
    result.width = high.x();
    result.height = high.y();
    if (points != result.perimeter()) result.outline = points;
    for (qsizetype i = points.size(); i < all.size(); ++i) {
        const auto& source = all.at(i);
        if (source.source.component >= 0) continue;
        if (source.extra.has_value() || !artworkLayer(source.layer))
            return fail(QStringLiteral("独立画板只接受六字段信号层或丝印自由 FT。"));
        result.tracks.append({source.start.toPoint(), source.end.toPoint(), quint64(result.tracks.size() + 1), source.width, source.layer});
    }
    qsizetype padIndex = 0, viaIndex = 0;
    quint64 id = quint64(result.tracks.size()) + 1;
    for (const auto& record : records) {
        if (record.tag == "FP") {
            const auto& p = read.document->pads.at(padIndex++);
            result.holes.append({p.center.toPoint(), p.width, p.drill, false, id++, p.height, p.shape, p.layer, p.name});
        } else if (record.tag == "FV") {
            const auto& v = read.document->vias.at(viaIndex++);
            result.holes.append({v.center.toPoint(), v.diameter, v.drill, true, id++});
        }
    }
    QList<BoardDocument> groups(read.document->components.size());
    const auto group = [&](const auto& list, auto member) {
        for (auto primitive : list) {
            const auto index = primitive.source.component;
            if (index < 0) continue;
            primitive.source.component = 0;
            (groups[index].*member).append(primitive);
        }
    };
    group(read.document->pads, &BoardDocument::pads);
    group(read.document->tracks, &BoardDocument::tracks);
    group(read.document->arcs, &BoardDocument::arcs);
    group(read.document->fills, &BoardDocument::fills);
    QSet<int> reserved;
    for (const auto& c : read.document->components)
        if (c.footprint == QStringLiteral("AXIAL300")) reserved.insert(c.designator.mid(1).toInt());
    int sequence = 1;
    for (qsizetype i = 0; i < groups.size(); ++i) {
        const auto& c = read.document->components.at(i);
        auto& b = groups[i];
        if (c.footprint == QStringLiteral("AXIAL300")) {
            if (b.pads.size() != 2) return fail(QStringLiteral("双脚电阻的焊盘数不符。"));
            StudioPart p{c.designator.mid(1).toInt(), c.origin.toPoint(), 0};
            const auto pin = b.pads.at(1).center.toPoint();
            while (p.turns < 4 && p.second() != pin) ++p.turns;
            result.parts.append(p);
        } else {
            while (reserved.contains(sequence)) ++sequence;
            b.components.append(c);
            const int turns = c.designatorLabel.direction;
            if (turns && !transformComponentGeometry(b, 0, {}, 4 - turns)) return fail(QStringLiteral("封装反向变换失败。"));
            if (c.designatorLabel.mirrored) StudioPart::mirrorGeometry(b);
            result.parts.append({sequence++, c.origin.toPoint(), turns, c.designator, c.footprint, c.comment,
                                 std::make_shared<BoardDocument>(std::move(b)), c.designatorLabel.mirrored});
        }
    }
    for (const auto& f : read.document->fills) {
        if (f.source.component < 0) result.zones.append({f.rectangle.topLeft().toPoint(), f.rectangle.bottomRight().toPoint(), f.layer, id++});
    }
    for (const auto& a : read.document->arcs) {
        if (a.source.component < 0) result.arcs.append({a.center.toPoint(), a.radius, a.quadrants, a.width, a.layer, id++});
    }
    for (const auto& t : read.document->texts)
        result.texts.append({t.position.toPoint(), t.value, t.height, t.direction, t.stroke, t.layer, t.mirrored, id++});
    if (result.encode() != bytes) return fail(QStringLiteral("文件不是 PT Renew 独立画板规范编码。"));
    return result;
}

StudioSession::StudioSession() = default;
std::shared_ptr<const BoardDocument> StudioSession::snapshot() const {
    const auto result = LegacyPcbReader::parse(m_document.encode());
    if (!result.succeeded()) return {};
    auto board = std::make_shared<BoardDocument>(*result.document);
    board->workingRevision = m_revision;
    return board;
}

bool StudioSession::dirty() const { return m_stateId != m_savedState; }
void StudioSession::advance() { ++m_revision; }

StudioSession::DeletedObjects StudioSession::deleted() const {
    if (m_position) return m_history.at(m_position-1).deletedAfter;
    return m_history.isEmpty() ? DeletedObjects{} : m_history.first().deletedBefore;
}

bool StudioSession::undelete(int count, QString* error) {
    const auto recent = deleted();
    if (count < 1 || count > recent.size()) {
        if (error) *error = QStringLiteral("没有足够的可恢复对象。");
        return false;
    }
    auto candidate = m_document;
    for (qsizetype i=recent.size()-count; i<recent.size(); ++i) {
        std::visit([&](const auto& item) {
            using T = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<T,StudioItem>) candidate.tracks.append(item);
            if constexpr (std::is_same_v<T,StudioHole>) candidate.holes.append(item);
            if constexpr (std::is_same_v<T,StudioZone>) candidate.zones.append(item);
            if constexpr (std::is_same_v<T,StudioText>) candidate.texts.append(item);
            if constexpr (std::is_same_v<T,StudioArc>) candidate.arcs.append(item);
            if constexpr (std::is_same_v<T,StudioPart>) candidate.parts.append(item);
        },*recent.at(i));
    }
    return commit(std::move(candidate),error,false,count);
}

bool StudioSession::setPartLocked(int number, bool locked) {
    if (!locked) return m_locked.remove(number) != 0;
    for (const auto& part : m_document.parts) {
        if (part.number != number) continue;
        m_locked.insert(number, part);
        return true;
    }
    return false;
}

bool StudioSession::respectsLocks(const StudioDocument& candidate) const {
    if (m_locked.isEmpty()) return true;
    qsizetype found = 0;
    for (const auto& part : candidate.parts) {
        const auto lock = m_locked.constFind(part.number);
        if (lock == m_locked.cend()) continue;
        if (part.origin != lock->origin || part.turns != lock->turns || part.flipped != lock->flipped
            || part.definition != lock->definition || part.reference != lock->reference
            || part.footprint != lock->footprint || part.comment != lock->comment) return false;
        ++found;
    }
    return found == m_locked.size();
}

bool StudioSession::commit(StudioDocument candidate, QString* error, bool follow, int restore, bool recordObjects) {
    if (error) error->clear();
    if (!respectsLocks(candidate)) {
        if (error) *error = QStringLiteral("操作会更改已锁定元件，请先选择位号并解除锁定。");
        return false;
    }
    if (const auto reason = candidate.validate(); !reason.isEmpty()) {
        if (error) *error = reason;
        return false;
    }
    if (follow && m_dragPins) {
        if (const auto reason = followPins(candidate); !reason.isEmpty()) {
            if (error) *error = reason;
            return false;
        }
    }
    auto placement = lastPlacement();
    const auto before = deleted();
    auto after = before;
    if (restore) after.resize(after.size()-restore);
    else if (recordObjects && candidate.itemCount() < m_document.itemCount()) {
        const auto collect = [&](const auto& oldList,const auto& newList,auto key) {
            if (oldList.size() == newList.size()) return;
            QSet<quint64> kept;
            for (const auto& item : newList) kept.insert(key(item));
            for (const auto& item : oldList) if (!kept.contains(key(item))) after.append(std::make_shared<const StudioObject>(item));
        };
        const auto id = [](const auto& item) { return item.id; };
        collect(m_document.tracks,candidate.tracks,id);
        collect(m_document.holes,candidate.holes,id);
        collect(m_document.parts,candidate.parts,[](const auto& p) { return quint64(p.number); });
        collect(m_document.zones,candidate.zones,id);
        collect(m_document.arcs,candidate.arcs,id);
        collect(m_document.texts,candidate.texts,id);
        if (after.size() > maximumDeleted) after.remove(0,after.size()-maximumDeleted);
    }
    if (recordObjects && !restore && candidate.itemCount() == m_document.itemCount() + 1) {
        const auto remember = [&](const auto& oldList, const auto& newList) {
            if (newList.size() == oldList.size() + 1) placement = newList.last();
        };
        remember(m_document.tracks, candidate.tracks);
        remember(m_document.holes, candidate.holes);
        remember(m_document.parts, candidate.parts);
        remember(m_document.zones, candidate.zones);
        remember(m_document.arcs, candidate.arcs);
        remember(m_document.texts, candidate.texts);
    }
    m_history.resize(m_position);
    if (m_history.size() == maximumHistory) {
        m_history.removeFirst();
        --m_position;
    }
    m_history.append({m_document, std::move(candidate), m_stateId, m_nextState, placement, before, after});
    m_document = m_history.last().after;
    m_stateId = m_nextState++;
    ++m_position;
    advance();
    return true;
}

bool StudioSession::resizeBoard(int width, int height, QString* error) {
    if (error) error->clear();
    auto candidate = m_document;
    if (candidate.width == width && candidate.height == height && candidate.outline.isEmpty()) return false;
    candidate.outline.clear();
    candidate.width = width;
    candidate.height = height;
    return commit(std::move(candidate), error);
}

bool StudioSession::addTrack(QPoint start, QPoint end, int width, int layer, QString* error) {
    if (error) error->clear();
    if (m_document.tracks.size() >= maximumTracks) {
        if (error) *error = QStringLiteral("自由走线数超过 4096 条安全限制。");
        return false;
    }
    auto candidate = m_document;
    candidate.tracks.append({start, end, m_nextId, width, layer});
    if (!commit(std::move(candidate), error)) return false;
    ++m_nextId;
    return true;
}

bool StudioSession::addPart(QPoint origin, QString* error) {
    auto candidate = m_document;
    int next = m_nextPart;
    QSet<QString> taken;
    for (const auto& part : m_document.parts) taken.insert(part.designator().toUpper());
    while (taken.contains(QStringLiteral("R%1").arg(next))) ++next;
    candidate.parts.append({next, origin, 0});
    if (!commit(std::move(candidate), error)) return false;
    m_nextPart = next + 1;
    return true;
}

bool StudioSession::editPart(int number, PartAction action, QPoint origin, QString* error) {
    auto candidate = m_document;
    for (auto it = candidate.parts.begin(); it != candidate.parts.end(); ++it) {
        if (it->number != number) continue;
        if (action == PartAction::Remove) candidate.parts.erase(it);
        else if (action == PartAction::Rotate) it->turns = (it->turns + 1) % 4;
        else if (origin != it->origin) it->origin = origin;
        else { if (error) *error = QStringLiteral("元件已在此位置。"); return false; }
        return commit(std::move(candidate), error);
    }
    if (error) *error = QStringLiteral("请先放置并选择一个元件。");
    return false;
}

bool StudioSession::addHole(QPoint center, int diameter, int drill, bool via, QString* error) {
    return addPad({center, diameter, drill, via, 0}, error);
}

bool StudioSession::addPad(StudioHole pad, QString* error) {
    auto candidate = m_document;
    pad.id = m_nextId;
    candidate.holes.append(pad);
    if (!commit(std::move(candidate), error)) return false;
    ++m_nextId;
    return true;
}

bool StudioSession::replaceRouting(quint64 expectedRevision, const QList<qsizetype>& rows, const QList<StudioItem>& tracks,
                                   const QList<StudioHole>& vias, const QByteArray& expectedBytes, QString* error) {
    const auto fail = [&](const QString& reason) { if (error) *error = reason; return false; };
    if (expectedRevision != revision() || rows.isEmpty() || expectedBytes.isEmpty())
        return fail(QStringLiteral("拆线清单为空或重布候选已失效。"));
    for (const auto row : rows) {
        const auto item = m_document.item(row);
        if (!item) return fail(QStringLiteral("拆线清单越界。"));
        const auto* track = std::get_if<StudioItem>(&*item);
        const auto* hole = std::get_if<StudioHole>(&*item);
        if (!(track && signalLayer(track->layer)) && !(hole && hole->via))
            return fail(QStringLiteral("重布只允许拆除信号层走线和过孔。"));
    }
    auto temp = *this;
    if (!temp.editBlock(rows,expectedRevision,BlockAction::Remove,{},1,error)
        || !temp.appendRouting(temp.revision(),tracks,vias,error)) return false;
    if (temp.document().encode() != expectedBytes) return fail(QStringLiteral("重布内容与已复核预览不一致。"));
    if (expectedBytes == m_document.encode()) return fail(QStringLiteral("重布结果与原板相同。"));
    if (!commit(std::move(temp.m_document),error,false,0,false)) return false;
    m_nextId = temp.m_nextId;
    return true;
}

bool StudioSession::appendRouting(quint64 expectedRevision, const QList<StudioItem>& tracks, const QList<StudioHole>& vias, QString* error) {
    if (expectedRevision != revision() || tracks.isEmpty()) {
        if (error) *error = QStringLiteral("没有新走线或候选修订已过期。");
        return false;
    }
    auto candidate = m_document;
    auto id = m_nextId;
    for (auto t : tracks) { t.id = id++; candidate.tracks.append(t); }
    for (auto v : vias) {
        if (!v.via) { if (error) *error = QStringLiteral("候选含非过孔对象。"); return false; }
        v.id = id++;
        candidate.holes.append(v);
    }
    if (!commit(std::move(candidate),error,false)) return false;
    m_nextId = id;
    return true;
}

bool StudioSession::addPolyline(const QList<StudioVertex>& path, int width, int diameter, int drill, QString* error,
                                ViaPolicy policy) {
    auto fail = [error](const QString& reason) { if (error) *error = reason; return false; };
    if (path.size() < 2 || path.size() > 513) return fail(QStringLiteral("连续布线需 1–512 段。"));
    auto candidate = m_document;
    auto id = m_nextId;
    for (qsizetype i = 1; i < path.size(); ++i) {
        const auto& from = path.at(i-1);
        const auto& to = path.at(i);
        const auto dx = qAbs(qint64(to.point.x()) - from.point.x());
        const auto dy = qAbs(qint64(to.point.y()) - from.point.y());
        if (!signalLayer(from.layer) || !signalLayer(to.layer) || (dx && dy && dx != dy) || (!dx && !dy))
            return fail(QStringLiteral("每段须为非零水平、垂直或 45° 走线。"));
        if (from.layer != to.layer) {
            bool through = false;
            for (const auto& h : std::as_const(candidate.holes)) {
                if (h.center != from.point) continue;
                if (h.layer != 13) return fail(QStringLiteral("不在贴片中心自动钻孔，请另选换层点。"));
                through = true;
            }
            for (const auto& p : std::as_const(candidate.parts)) {
                if (!p.definition) {
                    if (p.origin == from.point || p.second() == from.point) through = true;
                    continue;
                }
                const auto b = p.placed();
                for (const auto& pin : b.pads) {
                    if (pin.center != from.point) continue;
                    if (pin.layer != 13) return fail(QStringLiteral("不能在贴片引脚中心自动换层。"));
                    through = true;
                }
            }
            if (!through && policy!=ViaPolicy::AutoPlace)
                return fail(QStringLiteral("自动加孔已关闭。换层点 (%1, %2) mil 没有同心贯穿孔，整条路径未提交。")
                    .arg(from.point.x()).arg(from.point.y()));
            if (!through) candidate.holes.append({from.point, diameter, drill, true, id++});
        }
        candidate.tracks.append({from.point,to.point,id++,width,to.layer});
    }
    if (!commit(std::move(candidate), error)) return false;
    m_nextId = id;
    return true;
}

std::optional<StudioArc> roundedBend(QPoint a, QPoint b, int radius, int width, int layer) {
    const auto dx = qint64(b.x())-a.x(), dy = qint64(b.y())-a.y();
    if (radius <= 0 || qAbs(dx) < radius || qAbs(dy) < radius || qint64(radius)*2 <= width) return {};
    const QPoint center(b.x() + (dx > 0 ? -radius : radius), a.y() + (dy > 0 ? radius : -radius));
    const int mask = dx > 0 ? (dy > 0 ? 8 : 1) : (dy > 0 ? 4 : 2);
    return StudioArc{center,radius,mask,width,layer};
}

bool StudioSession::addRoundedRoute(QPoint a, QPoint b, int radius, int width, int layer, QString* error) {
    if (a.x() == b.x() || a.y() == b.y()) return addTrack(a,b,width,layer,error);
    auto arc = roundedBend(a,b,radius,width,layer);
    if (!arc) {
        if (error) *error = QStringLiteral("圆角半径须大于半线宽，且不得超过水平或垂直跨度。");
        return false;
    }
    auto candidate = m_document;
    auto id = m_nextId;
    const QPoint first(arc->center.x(),a.y()), last(b.x(),arc->center.y());
    if (a != first) candidate.tracks.append({a,first,id++,width,layer});
    if (b != last) candidate.tracks.append({last,b,id++,width,layer});
    arc->id = id++;
    candidate.arcs.append(*arc);
    if (!commit(std::move(candidate),error)) return false;
    m_nextId = id;
    return true;
}

bool StudioSession::addRoute(QPoint start, QPoint end, int width, int layer, QString* error) {
    if (start.x() == end.x() || start.y() == end.y()) return addTrack(start, end, width, layer, error);
    const QPoint corner(end.x(), start.y());
    auto candidate = m_document;
    candidate.tracks.append({start, corner, m_nextId, width, layer});
    candidate.tracks.append({corner, end, m_nextId + 1, width, layer});
    if (!commit(std::move(candidate), error)) return false;
    m_nextId += 2;
    return true;
}

bool StudioSession::addZone(QPoint a, QPoint b, int layer, QString* error) {
    auto candidate = m_document;
    const QPoint low(qMin(a.x(), b.x()), qMin(a.y(), b.y()));
    const QPoint high(qMax(a.x(), b.x()), qMax(a.y(), b.y()));
    candidate.zones.append({low, high, layer, m_nextId});
    if (!commit(std::move(candidate), error)) return false;
    ++m_nextId;
    return true;
}

bool StudioSession::addText(StudioText text, QString* error) {
    auto candidate = m_document;
    text.id = m_nextId;
    candidate.texts.append(text);
    if (!commit(std::move(candidate), error)) return false;
    ++m_nextId;
    return true;
}

bool StudioSession::addArc(StudioArc arc, QString* error) {
    auto candidate = m_document;
    arc.id = m_nextId;
    candidate.arcs.append(arc);
    if (!commit(std::move(candidate), error)) return false;
    ++m_nextId;
    return true;
}

bool StudioSession::removeItem(qsizetype row, quint64 expectedRevision) {
    if (expectedRevision != m_revision || row < 0) return false;
    auto candidate = m_document;
    const auto eraseRow = [&](auto& list) {
        if (row < list.size()) {
            list.removeAt(row);
            return true;
        }
        row -= list.size();
        return false;
    };
    if (!eraseRow(candidate.tracks) && !eraseRow(candidate.holes)
        && !eraseRow(candidate.parts) && !eraseRow(candidate.zones) && !eraseRow(candidate.arcs) && !eraseRow(candidate.texts)) return false;
    return commit(std::move(candidate), nullptr);
}

bool StudioSession::undo() {
    if (!canUndo()) return false;
    m_document = m_history.at(m_position - 1).before;
    m_stateId = m_history.at(m_position - 1).beforeState;
    --m_position;
    advance();
    return true;
}

bool StudioSession::redo() {
    if (!canRedo()) return false;
    m_document = m_history.at(m_position).after;
    m_stateId = m_history.at(m_position).afterState;
    ++m_position;
    advance();
    return true;
}

bool StudioSession::load(const QByteArray& bytes, const QString& path, QString* error) {
    const auto candidate = StudioDocument::decode(bytes, error);
    if (!candidate) return false;
    m_document = *candidate;
    m_nextPart = 1;
    for (const auto& p : candidate->parts) m_nextPart = qMax(m_nextPart, p.number + 1);
    m_locked.clear();
    m_history.clear();
    m_position = 0;
    m_nextId = quint64(m_document.tracks.size() + m_document.holes.size() + m_document.zones.size() + m_document.arcs.size() + m_document.texts.size() + 1);
    m_stateId = m_nextState++;
    m_savedState = m_stateId;
    m_ownedBytes.clear();
    m_ownedCanonical.clear();
    m_path = path;
    advance();
    return true;
}

bool StudioSession::loadFile(const QString& path, QString* error) {
    if (error) error->clear();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("无法读取独立画板：%1").arg(file.errorString());
        return false;
    }
    if (file.size() > 64 * 1024 * 1024) {
        if (error) *error = QStringLiteral("独立画板超过 64 MiB 安全限制。");
        return false;
    }
    return load(file.readAll(), QFileInfo(path).absoluteFilePath(), error);
}

QString StudioSession::saveAs(const QString& path) {
    const auto reason = destinationError(path, m_path);
    if (!reason.isEmpty()) return reason;
    const auto bytes = m_document.encode();
    if (bytes.isEmpty()) return QStringLiteral("独立画板数据无效，不能另存。");
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return QStringLiteral("无法新建独立画板文件：%1").arg(file.errorString());
    const auto written = file.write(bytes);
    if (written != bytes.size() || !file.flush()) {
        file.close();
        QFile::remove(path);
        return QStringLiteral("独立画板写入不完整。");
    }
    file.close();
    m_path = QFileInfo(path).absoluteFilePath();
    m_ownedCanonical = QFileInfo(m_path).canonicalFilePath();
    m_ownedBytes = bytes;
    m_savedState = m_stateId;
    return {};
}

QString StudioSession::outputConflict() const {
    const QFileInfo info(m_path);
    if (!ownsOutput() || m_ownedCanonical.isEmpty() || !info.isFile() || info.isSymLink() || info.isJunction()
        || info.canonicalFilePath() != m_ownedCanonical) return QStringLiteral("目标不属于当前窗口、已消失或路径已更换，请另存新文件。");
    QFile file(m_path);
    if (!file.open(QIODevice::ReadOnly) || file.size()!=m_ownedBytes.size() || file.read(m_ownedBytes.size()+1)!=m_ownedBytes
        || file.error()!=QFile::NoError) return QStringLiteral("目标内容已改变或不能复核，请另存新文件。");
    return {};
}

namespace {
QString publishBackup(const QString& directory, const QByteArray& bytes, QString* backupPath) {
    if (backupPath) backupPath->clear();
    if (directory.isEmpty() || !QDir(directory).exists()) return QStringLiteral("未找到备份目录。");
    const auto name = QStringLiteral("pt-backup-%1.pcb").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    const auto path = QDir(directory).absoluteFilePath(name);
    if (const auto reason=writeNewFile(path,QStringLiteral("pcb"),bytes); !reason.isEmpty()) return reason;
    QFile check(path);
    if (!check.open(QIODevice::ReadOnly) || check.read(bytes.size()+1)!=bytes || check.error()!=QFile::NoError)
        return QStringLiteral("备份回读不符，操作已中止。");
    if (backupPath) *backupPath=path;
    return {};
}
}

QString StudioSession::backupTo(const QString& directory, QString* backupPath) const {
    return publishBackup(directory,m_document.encode(),backupPath);
}

QString StudioSession::saveOwned(quint64 expectedRevision, const QString& expectedPath, QString* backupPath) {
    if (backupPath) backupPath->clear();
    if (expectedRevision!=revision() || expectedPath!=m_path || !dirty()) return QStringLiteral("项目或保存目标已改变，未更新文件。");
    if (const auto reason=outputConflict(); !reason.isEmpty()) return reason;
    QLockFile lock(m_ownedCanonical + QStringLiteral(".pt-renew.lock"));
    lock.setStaleLockTime(0);
    if (!lock.tryLock(0)) return QStringLiteral("无法独占保存目标，请改用另存。");
    const auto bytes=m_document.encode();
    if (!StudioDocument::decode(bytes)) return QStringLiteral("待保存数据重读失败。");
    QSaveFile file(m_ownedCanonical);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.flush()) return file.errorString();
    if (const auto error=publishBackup(QFileInfo(m_ownedCanonical).absolutePath(),m_ownedBytes,backupPath); !error.isEmpty()) return error;
    if (const auto conflict=outputConflict(); !conflict.isEmpty()) return conflict;
    if (!file.commit()) return file.errorString();
    m_ownedBytes=bytes;
    m_savedState=m_stateId;
    return {};
}

}

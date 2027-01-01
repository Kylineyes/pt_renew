#include "io/LegacyPcbWriter.h"
#include "application/BoardEditSession.h"
#include "application/BoardBorder.h"
#include "io/LegacyPcbReader.h"
#include "io/LegacyTrackInsertionPlanner.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QTemporaryFile>
#include <algorithm>
#include <array>
#include <cmath>

namespace pt {
namespace {
constexpr qsizetype maximumBytes = 64 * 1024 * 1024;

// 文件模型要求精确一致；Qt 几何类型的模糊相等会放过小数篡改并静默丢弃修改。
bool samePoint(const QPointF& a, const QPointF& b) {
    return a.x() == b.x() && a.y() == b.y();
}
bool sameRectangle(const QRectF& a, const QRectF& b) {
    return a.x() == b.x() && a.y() == b.y() && a.width() == b.width() && a.height() == b.height();
}
bool sameSource(const PrimitiveSource& a, const PrimitiveSource& b, bool lines) {
    return a.component == b.component && (!lines || (a.line == b.line && a.byteOffset == b.byteOffset));
}
bool same(const Track& a, const Track& b, bool lines) {
    return samePoint(a.start, b.start) && samePoint(a.end, b.end) && a.width == b.width && a.layer == b.layer
        && a.extra == b.extra && sameSource(a.source, b.source, lines) && (!lines || a.identity == b.identity);
}
bool same(const Pad& a, const Pad& b, bool lines) {
    return samePoint(a.center, b.center) && a.width == b.width && a.height == b.height && a.shape == b.shape
        && a.drill == b.drill && a.planeFlags == b.planeFlags && a.layer == b.layer && a.name == b.name
        && sameSource(a.source, b.source, lines);
}
bool same(const Via& a, const Via& b, bool lines) {
    return samePoint(a.center, b.center) && a.diameter == b.diameter && a.drill == b.drill && sameSource(a.source, b.source, lines);
}
bool same(const Arc& a, const Arc& b, bool lines) {
    return samePoint(a.center, b.center) && a.radius == b.radius && a.quadrants == b.quadrants && a.width == b.width
        && a.layer == b.layer && sameSource(a.source, b.source, lines);
}
bool same(const Fill& a, const Fill& b, bool lines) {
    return sameRectangle(a.rectangle, b.rectangle) && a.layer == b.layer && sameSource(a.source, b.source, lines);
}
bool same(const BoardText& a, const BoardText& b, bool lines) {
    return samePoint(a.position, b.position) && a.height == b.height && a.direction == b.direction && a.stroke == b.stroke
        && a.layer == b.layer && a.mirrored == b.mirrored && a.value == b.value && sameSource(a.source, b.source, lines);
}
bool same(const ComponentLabel& a, const ComponentLabel& b) {
    return a.visible == b.visible && a.direction == b.direction && a.mirrored == b.mirrored
        && samePoint(a.position, b.position);
}
bool same(const Component& a, const Component& b, bool lines) {
    return a.designator == b.designator && a.footprint == b.footprint && a.comment == b.comment
        && samePoint(a.origin, b.origin) && a.placement == b.placement && (!lines || a.sourceLine == b.sourceLine)
        && same(a.commentLabel, b.commentLabel) && same(a.designatorLabel, b.designatorLabel);
}
template<class T> bool sameList(const QList<T>& a, const QList<T>& b, bool lines) {
    if (a.size() != b.size()) return false;
    for (qsizetype i = 0; i < a.size(); ++i) if (!same(a[i], b[i], lines)) return false;
    return true;
}
bool sameOtherGeometry(const BoardDocument& a, const BoardDocument& b, bool lines) {
    return sameList(a.pads, b.pads, lines) && sameList(a.vias, b.vias, lines) && sameList(a.arcs, b.arcs, lines)
        && sameList(a.fills, b.fills, lines) && sameList(a.texts, b.texts, lines) && sameList(a.components, b.components, lines);
}
bool sameNetlist(const std::shared_ptr<const Netlist>& a, const std::shared_ptr<const Netlist>& b, bool lines) {
    if (!a || !b) return a == b;
    // 输出重读时整板字节、摘要及行号可因走线编辑改变，原件和工作副本则必须共用冻结来源。
    if (a->filePath != b->filePath || (lines && (a->sha256 != b->sha256 || a->sourceBytes != b->sourceBytes))) return false;
    if (a->embedded != b->embedded || a->components.size() != b->components.size() || a->nets.size() != b->nets.size()) return false;
    for (qsizetype i = 0; i < a->components.size(); ++i) {
        const auto& x = a->components[i]; const auto& y = b->components[i];
        if (x.designator != y.designator || x.footprint != y.footprint || x.comment != y.comment
            || x.additionalFields != y.additionalFields || (lines && x.sourceLine != y.sourceLine)) return false;
    }
    for (qsizetype i = 0; i < a->nets.size(); ++i) {
        const auto& x = a->nets[i]; const auto& y = b->nets[i];
        if (x.name != y.name || x.metadata != y.metadata || x.metadataBlocks != y.metadataBlocks
            || x.nodes.size() != y.nodes.size() || (lines && x.sourceLine != y.sourceLine)) return false;
        for (qsizetype j = 0; j < x.nodes.size(); ++j)
            if (x.nodes[j].token != y.nodes[j].token || (lines && x.nodes[j].sourceLine != y.nodes[j].sourceLine)) return false;
    }
    return true;
}
bool matchesOriginal(const BoardDocument& original, const LegacyPcbLayoutReadResult& baseline) {
    return baseline.succeeded() && sameList(baseline.document->tracks, original.tracks, true)
        && sameOtherGeometry(*baseline.document, original, true)
        && sameNetlist(baseline.document->embeddedNetlist, original.embeddedNetlist, true)
        && baseline.document->recordCounts == original.recordCounts;
}

bool fieldSpace(char ch) {
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\v' || ch == '\f';
}
QByteArrayView nextField(QByteArrayView raw, qsizetype& cursor, qsizetype end) {
    while (cursor < end && fieldSpace(raw[cursor])) ++cursor;
    const auto begin = cursor;
    while (cursor < end && raw[cursor] != '\n' && !fieldSpace(raw[cursor])) ++cursor;
    return raw.sliced(begin, cursor - begin);
}
struct Replacement { qsizetype begin, end; QByteArray bytes; };
bool coordinate(qreal value) { return std::isfinite(value) && std::trunc(value) == value && std::abs(value) <= 1000000; }
// expectedTracks 的行来源与 Loaded 身份由替换范围或插入位置独立推导，不能从重解析结果反填。
BoardWriteResult verifyOutput(const QByteArray& output, const BoardDocument& current,
    const QList<Track>& expectedTracks, const QMap<QString, qsizetype>& expectedCounts,
    const LegacyPcbLayout& baseLayout, QByteArrayView baseBytes) {
    const auto fail = [](const QString& error) { return BoardWriteResult{{}, {}, {}, error}; };
    if (output.size() > maximumBytes) return fail(QStringLiteral("写出内容超过 64 MiB 安全限制。"));
    const auto reopened = LegacyPcbReader::parseWithLayout(output, current.filePath);
    if (!reopened.succeeded() || !sameList(reopened.document->tracks, expectedTracks, true)
        || reopened.document->recordCounts != expectedCounts
        || !sameOtherGeometry(*reopened.document, current, false)
        || !sameNetlist(reopened.document->embeddedNetlist, current.embeddedNetlist, false))
        return fail(QStringLiteral("写出内容严格重解析后的对象、重载身份或 NETDEF 与预期不一致，未创建目标文件。"));
    // 隐藏标签几何、原始角点顺序和高位字节不能从重读后的显示对象还原。
    if (reopened.layout.components.size() != baseLayout.components.size())
        return fail(QStringLiteral("写出后元件区间数量改变，未创建目标文件。"));
    for (qsizetype i = 0; i < baseLayout.components.size(); ++i) {
        const auto& before = baseLayout.topLevelRecords.at(baseLayout.components.at(i).topLevelIndex);
        const auto& after = reopened.layout.topLevelRecords.at(reopened.layout.components.at(i).topLevelIndex);
        if (baseBytes.sliced(before.beginOffset, before.endOffset - before.beginOffset)
            != QByteArrayView(output).sliced(after.beginOffset, after.endOffset - after.beginOffset))
            return fail(QStringLiteral("写出后第 %1 个元件的原始字节改变，未创建目标文件。").arg(i + 1));
    }
    // 高位字节可能同显；正文也可能恰好等于标签，必须按严格解析的完整 FS 区间核对。
    auto next = reopened.layout.topLevelRecords.cbegin();
    const auto end = reopened.layout.topLevelRecords.cend();
    for (const auto& before : baseLayout.topLevelRecords) {
        if (before.tag != "FS") continue;
        while (next != end && next->tag != "FS") ++next;
        if (next == end || baseBytes.sliced(before.beginOffset, before.endOffset - before.beginOffset)
            != QByteArrayView(output).sliced(next->beginOffset, next->endOffset - next->beginOffset))
            return fail(QStringLiteral("写出后原第 %1 行自由文字的原始字节改变，未创建目标文件。").arg(before.line));
        ++next;
    }
    return {output, {}, QString::fromLatin1(QCryptographicHash::hash(output, QCryptographicHash::Sha256).toHex()), {}};
}

BoardWriteResult publish(const QString& path, const BoardDocument& original, BoardWriteResult result);

QString normalizedDestination(const QString& path) {
    const QFileInfo info(path);
    const auto parent = info.dir().canonicalPath();
    return QDir::cleanPath((parent.isEmpty() ? info.absolutePath() : parent) + '/' + info.fileName());
}
bool samePath(const QString& a, const QString& b) {
#ifdef Q_OS_WIN
    return a.compare(b, Qt::CaseInsensitive) == 0;
#else
    return a == b;
#endif
}
}

BoardReadResult LegacyPcbWriter::prepareRoutingPatch(const BoardDocument& board,QMap<qsizetype,QByteArray> erase,
                                                     QSet<qsizetype> layerLines,int newLayer) {
    const auto fail=[](const QString& why) { return BoardReadResult{{},why}; };
    const auto& raw=board.sourceBytes;
    const auto source=LegacyPcbReader::parseWithLayout(raw,board.filePath);
    if (erase.isEmpty() || (layerLines.isEmpty() ? newLayer!=0 : !signalLayer(newLayer) || erase.size()!=2)
        || !matchesOriginal(board,source)) return fail(QStringLiteral("线路修改范围或原始记录无效。"));
    if (!layerLines.isEmpty()) for (auto it=erase.cbegin();it!=erase.cend();++it)
        if (it.value()!="FV" || layerLines.contains(it.key())) return fail(QStringLiteral("换层时只允许移除对应的两孔。"));
    auto expected=board;
    expected.tracks.removeIf([&](const Track& t) { return erase.value(t.source.line)=="FT"; });
    expected.vias.removeIf([&](const Via& v) { return erase.value(v.source.line)=="FV"; });
    for (auto& t : expected.tracks) if (layerLines.contains(t.source.line)) {
        if (t.extra || !signalLayer(t.layer) || t.layer==newLayer) return fail(QStringLiteral("不能对该走线换层。"));
        t.layer=newLayer;
    }
    // 仅按当前工作副本的顶层字节区间改动，求解副本的行号和编码均不可用于写出。
    QByteArray bytes;
    qsizetype copied=0;
    for (const auto& block : source.layout.topLevelRecords) {
        if (erase.contains(block.line)) {
            if ((block.tag!="FT" && block.tag!="FV") || block.tag!=erase.take(block.line) || block.beginOffset<copied
                || block.endOffset<=block.beginOffset) return fail(QStringLiteral("拆线记录边界不符。"));
            bytes.append(raw.constData()+copied,block.beginOffset-copied);
            copied=block.endOffset;
        } else if (layerLines.remove(block.line)) {
            qsizetype cursor=raw.indexOf('\n',block.beginOffset)+1;
            if (block.tag!="FT" || cursor<=block.beginOffset || cursor>=block.endOffset || block.beginOffset<copied)
                return fail(QStringLiteral("走线换层记录边界不符。"));
            QByteArrayView word;
            for (int i=0;i<6;++i) {
                word=nextField(raw,cursor,block.endOffset);
                if (word.isEmpty()) return fail(QStringLiteral("走线换层字段不完整。"));
            }
            bytes.append(raw.constData()+copied,cursor-word.size()-copied).append(QByteArray::number(newLayer));
            copied=cursor;
        }
    }
    if (!erase.isEmpty() || !layerLines.isEmpty()) return fail(QStringLiteral("缺少目标线路的完整记录。"));
    bytes+=raw.mid(copied);
    const auto read=LegacyPcbReader::parse(bytes,board.filePath);
    if (!read.succeeded() || !sameList(expected.tracks,read.document->tracks,false)
        || !sameOtherGeometry(expected,*read.document,false)) return fail(QStringLiteral("修改线路后重读与预期不符。"));
    return read;
}

BoardWriteResult LegacyPcbWriter::prepare(const BoardDocument& original, const BoardDocument& current,
                                           const TrackEdits& edits) {
    auto fail = [](const QString& error) { return BoardWriteResult{{}, {}, {}, error}; };
    if (!original.sourceContext.isEmpty() || !current.sourceContext.isEmpty()) return fail(QStringLiteral("库预览不能另存为 PCB。"));
    const auto& raw = original.sourceBytes;
    const auto digest = QString::fromLatin1(QCryptographicHash::hash(raw, QCryptographicHash::Sha256).toHex());
    if (raw.isEmpty() || raw.size() != original.byteSize || digest != original.sha256)
        return fail(QStringLiteral("缺少完整原始板图字节或原始摘要不符，不能写出。"));
    const auto baseline = LegacyPcbReader::parseWithLayout(raw, original.filePath);
    if (!matchesOriginal(original, baseline))
        return fail(QStringLiteral("原始文档与冻结字节不一致，不能写出。"));
    if (current.sourceBytes != raw || current.sha256 != original.sha256 || current.byteSize != original.byteSize
        || current.filePath != original.filePath || current.recordCounts != original.recordCounts
        || !sameOtherGeometry(original, current, true) || !sameNetlist(original.embeddedNetlist, current.embeddedNetlist, true))
        return fail(QStringLiteral("检测到受限自由走线编辑之外的文档或来源修改，不能另存。"));
    // 载入身份必须与原来源行一致，新建身份不能借用旧行绕过新增限制。
    QMap<qsizetype, qsizetype> indices;
    for (qsizetype i = 0; i < original.tracks.size(); ++i) {
        const auto line = original.tracks[i].source.line;
        if (line <= 0 || indices.contains(line)) return fail(QStringLiteral("原走线来源记录不唯一或越界。"));
        indices.insert(line, i);
    }
    QMap<qsizetype, Track> surviving;
    qsizetype previous = -1;
    for (const auto& track : current.tracks) {
        const auto found = indices.constFind(track.source.line);
        if (found == indices.cend() || found.value() <= previous) return fail(QStringLiteral("不支持新增、重复或重排走线。"));
        if (track.identity != original.tracks[found.value()].identity)
            return fail(QStringLiteral("走线身份与原记录不一致；新增走线的文件编码尚未开放。"));
        previous = found.value(); surviving.insert(track.source.line, track);
    }
    QList<Replacement> replacements;
    QList<Track> expectedTracks;
    qsizetype removedLines = 0;
    // 只从严格解析得到的顶层记录查找实际编辑的 FT 区间；空行及元件内 CT 不建立额外索引。
    const auto& records = baseline.layout.topLevelRecords;
    auto record = records.cbegin();
    for (const auto& before : original.tracks) {
        const auto line = before.source.line;
        const auto after = surviving.constFind(line);
        if (after != surviving.cend()) {
            auto expected = after.value();
            // 移动不改变换行；此前删除的原始区间决定重载行号及 Loaded 身份。
            expected.source.line -= removedLines;
            expected.identity = TrackIdentity::loaded(expected.source.line);
            expectedTracks.append(expected);
            if (same(before, after.value(), true)) continue;
        }
        const bool deleting = after == surviving.cend();
        if (before.source.component >= 0) return fail(deleting
            ? QStringLiteral("不支持删除元件内部走线。")
            : QStringLiteral("不支持修改元件内部走线。"));
        while (record != records.cend() && record->line < line) ++record;
        if (record == records.cend() || record->line != line || record->tag != "FT")
            return fail(QStringLiteral("严格解析未提供此自由走线的字节区间。"));
        const auto beginOffset = record->beginOffset;
        const auto endOffset = record->endOffset;
        if (deleting) {
            replacements.append({beginOffset, endOffset, {}});
            removedLines += std::count(raw.constData() + beginOffset, raw.constData() + endOffset, '\n');
            continue;
        }
        if (before.width != after->width || before.extra != after->extra || !sameSource(before.source, after->source, true))
            return fail(QStringLiteral("不支持修改走线来源、宽度和附加字段。"));
        const bool layerChanged = before.layer != after->layer;
        const auto delta = after->start - before.start;
        if ((layerChanged || !samePoint(after->end - before.end, delta))
            && (samePoint(after->start, after->end) || !edits.permits(original, current, expectedTracks.size() - 1)))
            return fail(QStringLiteral("走线形状或图层变化缺少当前编辑会话的修改依据。"));
        const qreal coordinates[] = {after->start.x(), after->start.y(), after->end.x(), after->end.y()};
        for (auto value : coordinates) if (!coordinate(value)) return fail(QStringLiteral("走线坐标必须是 ±1000000 mil 内的整数。"));
        // 以冻结输入为准；多次移动后回到原值的坐标也要保留符号和前导零。
        const qreal originalCoordinates[] = {before.start.x(), before.start.y(), before.end.x(), before.end.y()};
        const auto tagEnd = raw.indexOf('\n', beginOffset);
        if (tagEnd < beginOffset || tagEnd + 1 >= endOffset)
            return fail(QStringLiteral("原走线数值记录不完整。"));
        qsizetype cursor = tagEnd + 1;
        for (int i = 0; i < (layerChanged ? 6 : 4); ++i) {
            const auto field = nextField(raw, cursor, endOffset);
            if (field.isEmpty()) return fail(QStringLiteral("原走线数值记录不完整。"));
            const auto begin = cursor - field.size();
            if (i < 4 && coordinates[i] != originalCoordinates[i])
                replacements.append({begin, cursor, QByteArray::number(qint64(coordinates[i]))});
            if (i == 5) replacements.append({begin, cursor, QByteArray::number(after->layer)});
        }
    }
    QByteArray output;
    qsizetype cursor = 0;
    // 记录可能分布在元件前后，使用原字节偏移排序后一次顺序写出。
    std::sort(replacements.begin(), replacements.end(), [](const auto& a, const auto& b) { return a.begin < b.begin; });
    qint64 outputSize = raw.size();
    for (const auto& replacement : replacements) outputSize += replacement.bytes.size() - (replacement.end - replacement.begin);
    if (outputSize > maximumBytes) return fail(QStringLiteral("写出内容超过 64 MiB 安全限制。"));
    output.reserve(qsizetype(outputSize));
    for (const auto& replacement : replacements) {
        if (replacement.begin < cursor) return fail(QStringLiteral("走线替换范围重叠，已停止写出。"));
        output.append(raw.constData() + cursor, replacement.begin - cursor); output.append(replacement.bytes); cursor = replacement.end;
    }
    output.append(raw.constData() + cursor, raw.size() - cursor);
    auto expectedCounts = original.recordCounts;
    const auto removed = original.tracks.size() - current.tracks.size();
    if (removed) {
        expectedCounts[QStringLiteral("FT")] -= removed;
        if (expectedCounts[QStringLiteral("FT")] == 0) expectedCounts.remove(QStringLiteral("FT"));
    }
    return verifyOutput(output, current, expectedTracks, expectedCounts, baseline.layout, raw);
}

namespace {
enum class ComponentFields { Point, TwoPoints, Pad, Arc, Text };

QString appendComponentPatch(const QByteArray& raw, const LegacyPcbComponentLayout& fields,
                             const LegacyPcbRecordBoundary& block, QPoint origin, QPoint delta, int turns,
                             QByteArray& output, qsizetype& copied) {
    // 从冻结区间顺序拷贝，不从规范化矩形、显示文字或图元顺序反推原词。
    auto patch = [&](qsizetype cursor, qsizetype end, ComponentFields kind) {
        if (cursor < copied || cursor < block.beginOffset || end > fields.endTagOffset) return false;
        const int count = kind == ComponentFields::Point ? 2 : 4;
        std::array<qsizetype, 4> begin{}, finish{};
        std::array<qint64, 4> before{};
        for (int i = 0; i < count; ++i) {
            const auto field = nextField(raw, cursor, end);
            bool ok;
            before[i] = field.toInt(&ok);
            if (!ok) return false;
            begin[i] = cursor - field.size();
            finish[i] = cursor;
        }
        auto after = before;
        for (int i = 0; i < (kind == ComponentFields::TwoPoints ? 4 : 2); i += 2) {
            const auto x = before[i] - origin.x(), y = before[i+1] - origin.y();
            const qint64 rx[] = {x, -y, -x, y}, ry[] = {y, x, -y, -x};
            after[i] = rx[turns] + origin.x() + delta.x();
            after[i+1] = ry[turns] + origin.y() + delta.y();
            if (std::abs(after[i]) > 1000000 || std::abs(after[i+1]) > 1000000) return false;
        }
        if (kind == ComponentFields::Pad && turns % 2) std::swap(after[2], after[3]);
        if (kind == ComponentFields::Arc) {
            after[3] = 0;
            for (int q = 0; q < 4; ++q)
                if (before[3] & (qint64{1} << q)) after[3] |= qint64{1} << ((q + turns) % 4);
        }
        if (kind == ComponentFields::Text) {
            const auto mirror = before[3] & 16;
            after[3] = mirror | ((before[3] + (mirror ? 4 - turns : turns)) & 3);
        }
        for (int i = 0; i < count; ++i) {
            if (before[i] == after[i]) continue;
            const auto length = begin[i] - copied;
            const auto word = QByteArray::number(after[i]);
            if (length < 0 || output.size() + length + word.size() > maximumBytes) return false;
            output.append(raw.constData() + copied, length).append(word);
            copied = finish[i];
        }
        return true;
    };
    if (!patch(fields.commentStyleOffset, fields.designatorStyleOffset, ComponentFields::Text)
        || !patch(fields.designatorStyleOffset, fields.placementOffset, ComponentFields::Text)
        || !patch(fields.placementOffset, fields.headerEndOffset, ComponentFields::Point))
        return QStringLiteral("元件标签或原点超出范围，或记录不完整。");
    for (const auto& member : fields.members) {
        ComponentFields kind;
        if (member.tag == "CT" || member.tag == "CF") kind = ComponentFields::TwoPoints;
        else if (member.tag == "CP") kind = ComponentFields::Pad;
        else if (member.tag == "CV") kind = ComponentFields::Point;
        else if (member.tag == "CA") kind = ComponentFields::Arc;
        else if (member.tag == "CS") kind = ComponentFields::Text;
        else return QStringLiteral("不支持此元件成员的变换。");
        const auto tagEnd = raw.indexOf('\n', member.beginOffset);
        if (tagEnd < member.beginOffset || !patch(tagEnd + 1, member.endOffset, kind))
            return QStringLiteral("元件第 %1 行的坐标超出范围或记录不完整。").arg(member.line);
    }
    return {};
}

BoardReadResult patchedComponents(const BoardDocument& original, const BoardDocument& current,
                                  const QList<int>& turns) {
    const auto fail = [](const QString& error) { return BoardReadResult{{}, error}; };
    if (original.workingRevision || !original.sourceContext.isEmpty() || original.embeddedNetlist
        || original.components.isEmpty())
        return fail(QStringLiteral("元件变换对照只接受含元件且无内嵌网络的原板。"));
    const auto& raw = original.sourceBytes;
    if (current.components.size() != original.components.size() || current.sourceBytes != raw
        || current.byteSize != original.byteSize || current.sha256 != original.sha256
        || (!turns.isEmpty() && turns.size() != original.components.size()))
        return fail(QStringLiteral("工作副本与冻结原板不匹配。"));
    const auto baseline = LegacyPcbReader::parseWithLayout(raw, original.filePath);
    if (!matchesOriginal(original, baseline) || baseline.document->sha256 != original.sha256
        || raw.size() != original.byteSize || baseline.layout.netdefCount)
        return fail(QStringLiteral("元件原板与冻结字节不一致或含 NETDEF。"));
    QByteArray output;
    output.reserve(raw.size());
    qsizetype copied = 0;
    for (qsizetype i = 0; i < original.components.size(); ++i) {
        const auto& component = original.components[i];
        const auto origin = current.components[i].origin;
        const int angle = turns.value(i);
        if (!coordinate(origin.x()) || !coordinate(origin.y()) || angle < 0 || angle > 3)
            return fail(QStringLiteral("元件原点或净转角无效。"));
        const auto delta = (origin - component.origin).toPoint();
        if (delta.isNull() && !angle) continue;
        const auto& fields = baseline.layout.components[i];
        const auto& block = baseline.layout.topLevelRecords[fields.topLevelIndex];
        if (block.tag != "COMP" || block.line != component.sourceLine) return fail(QStringLiteral("元件来源行与记录不符。"));
        const auto error = appendComponentPatch(raw, fields, block, component.origin.toPoint(), delta, angle, output, copied);
        if (!error.isEmpty()) return fail(error);
    }
    if (output.size() + raw.size() - copied > maximumBytes) return fail(QStringLiteral("元件变换后超过 64 MiB。"));
    output.append(raw.constData() + copied, raw.size() - copied);
    return LegacyPcbReader::parse(output, original.filePath);
}

// 移动与复制共用同一行级补丁。复制时从记录起点开始，只有 COMP 的位号正文另行替换。
bool appendBlockRow(const LegacyPcbLayoutReadResult& input,const LegacyPcbRecordBoundary& row,qsizetype index,
                    QPoint delta,QByteArray& bytes,qsizetype& copied,const Component* renamed=nullptr) {
    const auto& raw=input.document->sourceBytes;
    if (row.beginOffset<copied || row.endOffset>raw.size()) return false;
    if (index>=0) {
        const auto& fields=input.layout.components.at(index);
        if (renamed) {
            const auto& original=input.document->components.at(index);
            if (renamed->sourceLine!=row.line || fields.designatorOffset<copied) return false;
            bytes.append(raw.constData()+copied,fields.designatorOffset-copied).append(renamed->designator.toLatin1());
            copied=fields.designatorOffset+original.designator.size();
            if (copied>=fields.footprintOffset || raw.mid(fields.designatorOffset,original.designator.size())!=original.designator.toLatin1())
                return false;
        }
        if (!appendComponentPatch(raw,fields,row,input.document->components.at(index).origin.toPoint(),delta,0,bytes,copied).isEmpty())
            return false;
    } else {
        // FF 保留原始两角次序；不变轴的正号、前导零以及坐标间所有空白原样保留。
        auto cursor=raw.indexOf('\n',row.beginOffset)+1;
        if (cursor<=row.beginOffset || cursor>=row.endOffset) return false;
        const int fields=row.tag=="FT" || row.tag=="FF" ? 4 : 2;
        for (int i=0;i<fields;++i) {
            const auto word=nextField(raw,cursor,row.endOffset);
            bool ok=false;
            const auto offset=i%2 ? delta.y() : delta.x();
            const qint64 value=qint64(word.toInt(&ok))+offset;
            if (!ok || std::abs(value)>1000000 || cursor-word.size()<copied) return false;
            if (!offset) continue;
            bytes.append(raw.constData()+copied,cursor-word.size()-copied).append(QByteArray::number(value));
            copied=cursor;
        }
    }
    if (copied>row.endOffset) return false;
    bytes.append(raw.constData()+copied,row.endOffset-copied);
    copied=row.endOffset;
    return true;
}
}

BoardWriteResult LegacyPcbWriter::prepareBlockTranslation(const LegacyPcbLayoutReadResult& input,
    const BoardDocument& working,const BoardDocument& candidate,QMap<qsizetype,QByteArray> lines,QPoint delta) {
    const auto fail=[] { return BoardWriteResult{{},{},{},QStringLiteral("框选记录、坐标或平移后重读与预期不符。")}; };
    const auto& board=*input.document;
    // 删除前缀可能改变物理行和重读身份，先按各类下标核对当前几何，再只按本次解析的边界落笔。
    if (!sameList(board.tracks,working.tracks,false) || !sameOtherGeometry(board,working,false)
        || input.layout.netdefCount || lines.isEmpty()) return fail();
    const auto& raw=board.sourceBytes;
    QByteArray bytes;
    qsizetype copied=0,component=0;
    for (const auto& row : input.layout.topLevelRecords) {
        const auto index=row.tag=="COMP" ? component++ : -1;
        if (!lines.contains(row.line)) continue;
        if (lines.take(row.line)!=row.tag || !appendBlockRow(input,row,index,delta,bytes,copied)) return fail();
    }
    if (!lines.isEmpty()) return fail();
    bytes+=raw.mid(copied);
    const auto result=LegacyPcbReader::parse(bytes,board.filePath);
    if (!result.succeeded() || result.document->embeddedNetlist || board.recordCounts!=result.document->recordCounts
        || !sameList(candidate.tracks,result.document->tracks,true) || !sameOtherGeometry(candidate,*result.document,true)) return fail();
    return {bytes,{},result.document->sha256,{}};
}

LegacyPcbLayoutReadResult LegacyPcbWriter::prepareBlockCopies(const LegacyPcbLayoutReadResult& input,
    const BoardDocument& working,const QMap<qsizetype,QByteArray>& lines,const QList<BoardDocument>& copies,QPoint step) {
    const auto fail=[](const QString& why){ return LegacyPcbLayoutReadResult{{},{},why}; };
    const auto mismatch=QStringLiteral("整组复制的来源、记录顺序或重读几何不一致。");
    const auto& board=*input.document;
    if (!sameList(board.tracks,working.tracks,false) || !sameOtherGeometry(board,working,false)
        || input.layout.insertion.kind!=LegacyPcbInsertionKind::BeforeEndPcb || input.layout.netdefCount) return fail(mismatch);
    const auto& raw=board.sourceBytes;
    const auto offset=input.layout.endPcbOffset;
    auto bytes=raw.left(offset);
    auto expected=board;
    for (qsizetype i=0;i<copies.size();++i) {
        const auto& group=copies.at(i);
        const QPoint delta=step*int(i+1); // 调用方已按末份核对乘积。
        qsizetype component=0,part=0,rows=0;
        for (const auto& row : input.layout.topLevelRecords) {
            const auto index=row.tag=="COMP" ? component++ : -1;
            if (!lines.contains(row.line)) continue;
            if (lines.value(row.line)!=row.tag || (index>=0 && part>=group.components.size())) return fail(mismatch);
            auto copied=row.beginOffset;
            const auto* rename=index<0 ? nullptr : &group.components.at(part++);
            if (!appendBlockRow(input,row,index,delta,bytes,copied,rename))
                return fail(QStringLiteral("第 %1 份坐标越界（含隐藏标注）或记录不完整。").arg(i+1));
            if (bytes.size()+raw.size()-offset>2*1024*1024) return fail(QStringLiteral("整批新增后超过 2 MiB。"));
            ++rows;
        }
        if (part!=group.components.size() || rows!=lines.size()) return fail(mismatch);
        // 独立从几何推导整板预期，覆盖可见文字、隐藏标注、成员归属和不变字段。
        const auto append=[&](auto& target,const auto& items,auto shift) {
            for (auto item : items) {
                if (item.source.component>=0) item.source.component+=expected.components.size();
                shift(item);
                target.append(item);
            }
        };
        const auto center=[&](auto& item){ item.center+=delta; };
        append(expected.tracks,group.tracks,[&](Track& t){ t.start+=delta; t.end+=delta; });
        append(expected.pads,group.pads,center);
        append(expected.vias,group.vias,center);
        append(expected.arcs,group.arcs,center);
        append(expected.fills,group.fills,[&](Fill& f){ f.rectangle.translate(delta); });
        append(expected.texts,group.texts,[&](BoardText& t){ t.position+=delta; });
        for (auto c : group.components) {
            c.origin+=delta; c.commentLabel.position+=delta; c.designatorLabel.position+=delta;
            expected.components.append(c);
        }
    }
    bytes+=raw.mid(offset);
    auto result=LegacyPcbReader::parseWithLayout(bytes,board.filePath);
    if (!result.succeeded() || result.layout.netdefCount || result.layout.endPcbOffset!=offset+bytes.size()-raw.size()
        || result.layout.topLevelRecords.size()!=input.layout.topLevelRecords.size()+lines.size()*copies.size()
        || !sameList(expected.tracks,result.document->tracks,false) || !sameOtherGeometry(expected,*result.document,false)) return fail(mismatch);
    auto cursor=offset;
    auto index=input.layout.topLevelRecords.size()-1;
    for (qsizetype i=0;i<copies.size();++i) for (const auto& tag : lines) {
        const auto& row=result.layout.topLevelRecords.at(index++);
        if (row.tag!=tag || row.beginOffset!=cursor || row.endOffset<=cursor) return fail(mismatch);
        cursor=row.endOffset;
    }
    if (cursor!=result.layout.endPcbOffset) return fail(mismatch);
    return result;
}

BoardWriteResult LegacyPcbWriter::prepareComponentTranslation(const BoardDocument& original,
                                                              qsizetype componentLine, QPoint delta) {
    if (componentLine <= 0 || delta.isNull()) return {{}, {}, {}, QStringLiteral("需要有效来源行和非零位移。")};
    for (qsizetype i = 0; i < original.components.size(); ++i) {
        if (original.components[i].sourceLine != componentLine) continue;
        auto target = original;
        if (!translateComponentGeometry(target, i, delta))
            return {{}, {}, {}, QStringLiteral("元件平移后坐标无效。")};
        const auto result = patchedComponents(original, target, {});
        if (!result.succeeded()) return {{}, {}, {}, result.error};
        const auto& board = *result.document;
        if (board.recordCounts != original.recordCounts || board.embeddedNetlist
            || !sameList(board.tracks, target.tracks, true) || !sameOtherGeometry(board, target, true))
            return {{}, {}, {}, QStringLiteral("元件平移后重读与独立推导不符。")};
        return {board.sourceBytes, {}, board.sha256, {}};
    }
    return {{}, {}, {}, QStringLiteral("未找到对应来源行的元件。")};
}

BoardWriteResult LegacyPcbWriter::prepareComponentState(const BoardDocument& original, const BoardDocument& current,
                                                        const QList<int>& turns) {
    const auto shifted = patchedComponents(original, current, turns);
    if (!shifted.succeeded()) return {{}, {}, {}, shifted.error};
    // COMP 补丁不增删行。用独立变换的工作模型核对重读结果，FT 路径再保护完整块并处理删行。
    BoardDocument rebased = current;
    rebased.sourceBytes = shifted.document->sourceBytes;
    rebased.byteSize = shifted.document->byteSize;
    rebased.sha256 = shifted.document->sha256;
    return prepare(*shifted.document, rebased);
}

BoardWriteResult LegacyPcbWriter::prepareComponentEdits(const BoardEditSession& session, quint64 revision) {
    if (!session.original() || !session.document() || revision != session.revision()
        || revision != session.document()->workingRevision)
        return {{}, {}, {}, QStringLiteral("元件变换会话已失效。")};
    return prepareComponentState(*session.original(), *session.document(), session.m_componentTurns);
}

BoardWriteResult LegacyPcbWriter::prepareWithCreated(const BoardDocument& original, const BoardDocument& current,
    const LegacyFreeTrackCodec::Options& options, const TrackEdits& edits) {
    const auto fail = [](const QString& error) { return BoardWriteResult{{}, {}, {}, error}; };
    // planner 仅调用默认 prepare 处理旧记录；默认路径不得反向调用 planner。
    const auto plan = LegacyTrackInsertionPlanner::prepare(original, current, edits);
    if (!plan.succeeded()) return fail(plan.error);
    if (plan.createdTracks.isEmpty()) return prepare(original, current, edits);
    const auto base = LegacyPcbReader::parse(plan.baseBytes, original.filePath);
    if (!base.succeeded()) return fail(base.error);
    const auto offset = plan.insertionByteOffset;
    if (offset < 0 || offset > plan.baseBytes.size()) return fail(QStringLiteral("新增走线插入位置越界。"));
    auto expectedTracks = base.document->tracks;
    qsizetype nextLine = 1 + std::count(plan.baseBytes.constData(), plan.baseBytes.constData() + offset, '\n');
    QByteArray inserted;
    for (auto track : plan.createdTracks) {
        const auto encoded = LegacyFreeTrackCodec::encode(track.start, track.end, track.width, track.layer, options);
        if (!encoded.succeeded()) return fail(encoded.error);
        if (encoded.bytes.size() > maximumBytes - plan.baseBytes.size() - inserted.size())
            return fail(QStringLiteral("写出内容超过 64 MiB 安全限制。"));
        // Created 序号按 planner 的严格顺序一一映射到输出标签行的 Loaded 身份。
        // 七字段附加值来自显式编码参数，不写回会话内尚未解释的 Created 对象。
        track.extra = options.extra;
        track.source = {nextLine, -1};
        track.identity = TrackIdentity::loaded(nextLine);
        expectedTracks.append(track);
        nextLine += encoded.bytes.count('\n');
        inserted.append(encoded.bytes);
    }
    QByteArray output;
    output.reserve(plan.baseBytes.size() + inserted.size());
    output.append(plan.baseBytes.constData(), offset);
    output.append(inserted);
    output.append(plan.baseBytes.constData() + offset, plan.baseBytes.size() - offset);
    auto expectedCounts = base.document->recordCounts;
    expectedCounts[QStringLiteral("FT")] += plan.createdTracks.size();
    return verifyOutput(output, current, expectedTracks, expectedCounts, plan.baseLayout, plan.baseBytes);
}

namespace {
QString clearanceRestriction(const BoardDocument& board, const QList<qsizetype>& changed, PrimitiveKind kind) {
    if (board.embeddedNetlist || board.primitiveCount()>512 || !board.fills.isEmpty())
        return QStringLiteral("仅支持 512 个图元以内且无 NETDEF 和填充的板图。");
    if (kind!=PrimitiveKind::Via && !board.vias.isEmpty()) return QStringLiteral("线宽与自由焊盘编辑不支持含过孔的板图。");
    for (const auto& arc : board.arcs) if (arc.layer!=7 && arc.layer!=8) return QStringLiteral("不支持含非丝印圆弧的板图。");
    for (const auto& text : board.texts) if (text.layer!=7 && text.layer!=8) return QStringLiteral("不支持含非丝印文字的板图。");
    QMap<qsizetype,QRectF> obstacles;
    bool framed=false;
    for (qsizetype i=0; i<board.tracks.size(); ++i) {
        const auto& line=board.tracks.at(i);
        if (line.layer==11 && !line.extra.value_or(0)) { framed=true; continue; }
        if (line.layer==7 || line.layer==8) continue;
        if (!signalLayer(line.layer) || (line.extra && (kind==PrimitiveKind::Pad || (*line.extra!=0 && *line.extra!=1))) || line.start==line.end)
            return QStringLiteral("走线含未支持的层、附加值或零长度。");
        const auto r=line.width/2.0;
        obstacles.insert(i,QRectF(line.start,line.end).normalized().adjusted(-r,-r,r,r));
    }
    BoardBorder border;
    if (framed && !border.collect(board)) return QStringLiteral("需要单个完整的直线板框。");
    QList<QRectF> boxes;
    for (const auto& p : board.pads) {
        if ((p.planeFlags!=1 && p.planeFlags!=0) || (p.shape!=1 && p.shape!=2) || (!signalLayer(p.layer) && p.layer!=13)
            || (p.layer==13)!=(p.drill>0) || p.drill>=qMin(p.width,p.height))
            return QStringLiteral("板上存在未知焊盘形状、层、孔或平面标志。");
        boxes.append(QRectF(p.center-QPointF(p.width/2.0,p.height/2.0),QSizeF(p.width,p.height)));
    }
    for (const auto& v : board.vias) {
        if (v.drill<=0 || v.drill>=v.diameter) return QStringLiteral("存在孔径或外径不合法的过孔。");
        const auto r=v.diameter/2.0;
        boxes.append(QRectF(v.center-QPointF(r,r),QSizeF(v.diameter,v.diameter)));
    }
    for (auto index : changed) {
        if (kind==PrimitiveKind::Track) {
            const auto& line=board.tracks.at(index);
            if (!obstacles.contains(index) || line.source.component>=0 || line.width<1 || line.width>200)
                return QStringLiteral("仅支持 1–200 mil 的自由信号线。");
            const auto box=obstacles.value(index);
            if (framed && border.shape.edgeClearance(box.translated(-border.origin))<10)
                return QStringLiteral("走线外框越界或距板边不足 10 mil。");
            const auto keep=box.adjusted(-10,-10,10,10);
            for (auto it=obstacles.cbegin(); it!=obstacles.cend(); ++it)
                if (it.key()!=index && keep.intersects(it.value())) return QStringLiteral("与其它走线外框间距不足 10 mil。");
            for (const auto& pad : std::as_const(boxes)) if (keep.intersects(pad))
                return QStringLiteral("与焊盘外框间距不足 10 mil。");
            continue;
        }
        if (kind==PrimitiveKind::Via) {
            const auto& via=board.vias.at(index);
            if (via.source.component>=0 || via.diameter>1000 || via.diameter-via.drill<10
                || !coordinate(via.center.x()) || !coordinate(via.center.y())) return QStringLiteral("仅接受单侧孔环至少 5 mil 的自由过孔。");
            index+=board.pads.size();
        } else {
            const auto& p=board.pads[index];
            if (p.source.component>=0 || p.width<1 || p.height<1 || p.width>1000 || p.height>1000
                || !coordinate(p.center.x()) || !coordinate(p.center.y()) || (p.shape==1 && p.width!=p.height)
                || (p.drill && qMin(p.width,p.height)-p.drill<10) || (p.layer!=1 && p.layer!=6 && p.layer!=13))
                return QStringLiteral("只接受圆形或矩形自由焊盘，通孔每侧孔环至少 5 mil。");
        }
        const auto box=boxes.at(index);
        if (framed && border.shape.edgeClearance(box.translated(-border.origin))<10)
            return QStringLiteral("盘孔外框越界或距板边不足 10 mil。");
        const auto keep=box.adjusted(-10,-10,10,10);
        for (qsizetype n=0; n<boxes.size(); ++n) if (n!=index && keep.intersects(boxes.at(n)))
            return QStringLiteral("与其他焊盘或过孔的外框间距不足 10 mil。");
        for (const auto& track : std::as_const(obstacles)) if (keep.intersects(track))
            return QStringLiteral("与走线的外框间距不足 10 mil。");
    }
    return {};
}
}

BoardWriteResult LegacyPcbWriter::prepareFields(const BoardDocument& original,const BoardDocument& current,Fields category) {
    const auto fail=[](const QString& message) { return BoardWriteResult{{},{},{},message}; };
    const auto& raw=original.sourceBytes;
    if (raw.isEmpty() || raw.size()>2*1024*1024 || original.workingRevision || !original.sourceContext.isEmpty()
        || !current.sourceContext.isEmpty() || raw!=current.sourceBytes || original.sha256!=current.sha256
        || current.byteSize!=raw.size() || original.byteSize!=raw.size() || current.filePath!=original.filePath
        || current.recordCounts!=original.recordCounts || original.texts.size()!=current.texts.size() || original.arcs.size()!=current.arcs.size()
        || original.fills.size()!=current.fills.size() || original.pads.size()!=current.pads.size() || original.tracks.size()!=current.tracks.size()
        || (category!=Fields::Width && !sameList(original.tracks,current.tracks,true))
        || !sameNetlist(original.embeddedNetlist,current.embeddedNetlist,true))
        return fail(QStringLiteral("图元编辑的来源、记录计数或网表改变。"));
    const auto baseline=LegacyPcbReader::parseWithLayout(raw,original.filePath);
    if (!matchesOriginal(original,baseline) || baseline.document->sha256!=original.sha256)
        return fail(QStringLiteral("图元编辑的原始字节核验失败。"));
    struct Patch {
        QByteArray tag;
        QList<int> values;
        QByteArray before, after;
    };
    QMap<qsizetype,Patch> changes;
    if (category==Fields::Via) {
        if (original.vias.size()!=current.vias.size() || baseline.layout.netdefCount || !sameList(original.pads,current.pads,true)
            || !sameList(original.arcs,current.arcs,true) || !sameList(original.texts,current.texts,true))
            return fail(QStringLiteral("过孔编辑不支持 NETDEF 或混合图元修改。"));
        QList<qsizetype> changed;
        for (qsizetype i=0; i<current.vias.size(); ++i) {
            const auto& a=original.vias.at(i);
            const auto& b=current.vias.at(i);
            if (same(a,b,true)) continue;
            if (!sameSource(a.source,b.source,true) || !coordinate(b.center.x()) || !coordinate(b.center.y()))
                return fail(QStringLiteral("过孔来源或中心坐标无效。"));
            changes.insert(a.source.line,Patch{"FV",{int(b.center.x()),int(b.center.y()),b.diameter,b.drill},{},{}});
            changed.append(i);
        }
        if (const auto reason=clearanceRestriction(original,changed,PrimitiveKind::Via); !reason.isEmpty()) return fail(QStringLiteral("原板：")+reason);
        if (const auto reason=clearanceRestriction(current,changed,PrimitiveKind::Via); !reason.isEmpty()) return fail(QStringLiteral("目标：")+reason);
    } else if (category==Fields::Width) {
        if (!sameOtherGeometry(original,current,true) || baseline.layout.netdefCount)
            return fail(QStringLiteral("线宽修改不支持 NETDEF 或混合图元修改。"));
        QList<qsizetype> changed;
        for (qsizetype n=0; n<current.tracks.size(); ++n) {
            auto expected=original.tracks.at(n);
            const auto& line=current.tracks.at(n);
            expected.width=line.width;
            if (!same(expected,line,true)) return fail(QStringLiteral("线宽修改不得改变走线身份、位置、层或附加字段。"));
            if (original.tracks.at(n).width==line.width) continue;
            changes.insert(line.source.line,Patch{"FT",{int(line.start.x()),int(line.start.y()),int(line.end.x()),int(line.end.y()),line.width},{},{}});
            changed.append(n);
        }
        if (const auto reason=clearanceRestriction(original,changed,PrimitiveKind::Track); !reason.isEmpty()) return fail(QStringLiteral("原板：")+reason);
        if (const auto reason=clearanceRestriction(current,changed,PrimitiveKind::Track); !reason.isEmpty()) return fail(QStringLiteral("目标：")+reason);
    } else if (category==Fields::Pad) {
        if (!sameList(original.arcs,current.arcs,true) || !sameList(original.texts,current.texts,true))
            return fail(QStringLiteral("不能混用丝印和焊盘修改。"));
        QList<qsizetype> changed;
        for (qsizetype n=0; n<current.pads.size(); ++n) {
            const auto& a=original.pads[n];
            const auto& b=current.pads[n];
            if (same(a,b,true)) continue;
            if (!sameSource(a.source,b.source,true) || a.name!=b.name || a.drill!=b.drill || a.layer!=b.layer
                || a.shape!=b.shape || a.planeFlags!=b.planeFlags || !coordinate(b.center.x()) || !coordinate(b.center.y()))
                return fail(QStringLiteral("不支持修改焊盘身份、形状、层、孔径或标志。"));
            changes.insert(a.source.line,Patch{"FP",{int(b.center.x()),int(b.center.y()),b.width,b.height,b.shape},{},{}});
            changed.append(n);
        }
        if (const auto reason=clearanceRestriction(original,changed,PrimitiveKind::Pad); !reason.isEmpty()) return fail(QStringLiteral("原板：")+reason);
        if (const auto reason=clearanceRestriction(current,changed,PrimitiveKind::Pad); !reason.isEmpty()) return fail(QStringLiteral("目标：")+reason);
    }
    for (qsizetype n=0; n<current.fills.size(); ++n) {
        const auto& a=original.fills[n];
        const auto& b=current.fills[n];
        if (same(a,b,true)) continue;
        const auto& box=b.rectangle;
        if (category!=Fields::Silk || a.source.component>=0 || !sameSource(a.source,b.source,true) || a.layer!=b.layer
            || (a.layer!=7 && a.layer!=8) || !box.isValid() || !coordinate(box.left()) || !coordinate(box.right())
            || !coordinate(box.top()) || !coordinate(box.bottom())) return fail(QStringLiteral("不支持的自由丝印填充修改。"));
        changes.insert(a.source.line,Patch{"FF",{int(box.left()),int(box.top()),int(box.right()),int(box.bottom())},{},{}});
    }
    for (qsizetype n=0; n<current.arcs.size(); ++n) {
        const auto& a=original.arcs[n];
        const auto& b=current.arcs[n];
        if (same(a,b,true)) continue;
        if (a.source.component>=0 || !sameSource(a.source,b.source,true) || a.layer!=b.layer || (a.layer!=7 && a.layer!=8)
            || !coordinate(b.center.x()) || !coordinate(b.center.y()) || b.radius<1 || b.radius>1000000
            || b.width<1 || b.width>1000000 || b.width>=2*b.radius || b.quadrants<1 || b.quadrants>15)
            return fail(QStringLiteral("不支持的自由丝印圆弧修改。"));
        changes.insert(a.source.line,Patch{"FA",{int(b.center.x()),int(b.center.y()),b.radius,b.quadrants,b.width},{},{}});
    }
    for (qsizetype n=0; n<current.texts.size(); ++n) {
        const auto& a=original.texts[n];
        const auto& b=current.texts[n];
        if (same(a,b,true)) continue;
        if (a.source.component>=0 || !sameSource(a.source,b.source,true) || a.layer!=b.layer || a.mirrored!=b.mirrored
            || (a.layer!=7 && a.layer!=8) || !coordinate(b.position.x()) || !coordinate(b.position.y())
            || b.value.trimmed().isEmpty() || b.value.size()>32 || b.direction<0 || b.direction>3
            || b.height<1 || b.height>1000 || b.stroke<1 || b.stroke>b.height)
            return fail(QStringLiteral("不支持的丝印修改。"));
        for (const auto& text : {a.value,b.value}) for (auto ch : text)
            if (ch.unicode()<32 || ch.unicode()>126) return fail(QStringLiteral("原文或目标含未验证编码。"));
        changes.insert(a.source.line,Patch{"FS",{int(b.position.x()),int(b.position.y()),b.height,
            b.direction+(b.mirrored ? 16 : 0),b.stroke},a.value.toLatin1(),b.value.toLatin1()});
    }
    QByteArray result;
    qsizetype copied=0;
    auto it=baseline.layout.topLevelRecords.cbegin();
    for (auto change=changes.cbegin(); change!=changes.cend(); ++change) {
        while (it!=baseline.layout.topLevelRecords.cend() && it->line<change.key()) ++it;
        if (it==baseline.layout.topLevelRecords.cend() || it->line!=change.key() || it->tag!=change->tag || it->beginOffset<copied)
            return fail(QStringLiteral("找不到精确的自由图元区间。"));
        qsizetype cursor=raw.indexOf('\n',it->beginOffset)+1;
        const auto fieldEnd=raw.indexOf('\n',cursor);
        if (cursor<=it->beginOffset || fieldEnd<cursor || fieldEnd>=it->endOffset)
            return fail(QStringLiteral("自由图元记录不完整。"));
        auto values=change->values;
        if (change->tag=="FF") {
            // 读取器将矩形归一化，原记录的两个轴可能分别逆序。
            auto probe=cursor;
            std::array<int,4> corners;
            for (auto& point : corners) {
                bool ok=false;
                point=nextField(raw,probe,fieldEnd).toInt(&ok);
                if (!ok) return fail(QStringLiteral("原填充角点不完整。"));
            }
            for (int axis : {0,1}) if (corners[axis]>corners[axis+2]) values.swapItemsAt(axis,axis+2);
        }
        for (int value : std::as_const(values)) {
            const auto field=nextField(raw,cursor,fieldEnd);
            bool ok=false;
            const int old=field.toInt(&ok);
            if (!ok) return fail(QStringLiteral("自由图元参数缺失。"));
            if (value==old) continue;
            result.append(raw.constData()+copied,cursor-field.size()-copied);
            result+=QByteArray::number(value);
            copied=cursor;
        }
        if (change->before!=change->after) {
            const auto body=fieldEnd+1;
            if (body+change->before.size()>=it->endOffset || raw.mid(body,change->before.size())!=change->before)
                return fail(QStringLiteral("原文字节不一致。"));
            result.append(raw.constData()+copied,body-copied);
            result+=change->after;
            copied=body+change->before.size();
        }
    }
    result.append(raw.constData()+copied,raw.size()-copied);
    if (result.size()>2*1024*1024) return fail(QStringLiteral("编辑后板图超过 2 MiB。"));
    const auto check=LegacyPcbReader::parse(result,original.filePath);
    if (!check.succeeded() || !sameList(check.document->tracks,current.tracks,true) || !sameOtherGeometry(*check.document,current,true)
        || check.document->recordCounts!=current.recordCounts || !sameNetlist(check.document->embeddedNetlist,current.embeddedNetlist,false))
        return fail(QStringLiteral("重读图元修改后对象、顺序或网表与工作副本不一致。"));
    return {result,{},check.document->sha256,{}};
}

BoardWriteResult LegacyPcbWriter::prepareProperties(const BoardEditSession& session,quint64 revision) {
    if (session.original() && session.document() && session.revision()==revision && session.document()->workingRevision==revision
        && session.m_history.position()) {
        const auto prepare=[&](Fields kind) { return prepareFields(*session.original(),*session.document(),kind); };
        if (session.m_silkEdits==session.m_history.position()) return prepare(Fields::Silk);
        if (session.m_viaEdits==session.m_history.position()) return prepare(Fields::Via);
        if (session.m_padEdits==session.m_history.position()) return prepare(Fields::Pad);
        if (session.m_widthEdits==session.m_history.position()) return prepare(Fields::Width);
    }
    return {{},{},{},QStringLiteral("没有有效的属性编辑修订。")};
}

BoardWriteResult LegacyPcbWriter::saveSilkCopy(const QString& path,const BoardEditSession& session,quint64 revision) {
    if (!session.hasSilkEdits() || session.m_silkEdits!=session.m_history.position() || session.revision()!=revision
        || !session.document() || session.document()->workingRevision!=revision || !session.original())
        return {{},{},{},QStringLiteral("没有有效的丝印编辑修订。")};
    return publish(path,*session.original(),prepareFields(*session.original(),*session.document(),Fields::Silk));
}

BoardWriteResult LegacyPcbWriter::saveRecordCopy(const QString& path,const BoardEditSession& session,quint64 revision,const Netlist* active) {
    auto result=prepareRecords(session,revision,active);
    if (!result.succeeded()) return result;
    return publish(path,*session.original(),std::move(result));
}

BoardWriteResult LegacyPcbWriter::prepareRecords(const BoardEditSession& session,quint64 revision,const Netlist* active) {
    if (!session.componentNetworkMatches(active)) return {{},{},{},QStringLiteral("请恢复自动编辑时的外部 NET 再另存。")};
    const auto fail=[] { return BoardWriteResult{{},{},{},QStringLiteral("图元增删来源、修订或字节核对失败。")}; };
    if (!session.hasRecordEdits() || !session.canEditRecords(revision)) return fail();
    const auto& original=*session.original();
    const auto& current=*session.document();
    const auto& bytes=session.m_recordBytes;
    const auto base=LegacyPcbReader::parseWithLayout(original.sourceBytes,original.filePath);
    const auto result=LegacyPcbReader::parseWithLayout(bytes,original.filePath);
    const auto* last=std::get_if<BoardEditSession::RecordEdit>(&session.m_history.at(session.m_history.position()-1));
    if (!last || !matchesOriginal(original,base) || base.document->sha256!=original.sha256
        || original.byteSize!=original.sourceBytes.size() || current.filePath!=original.filePath
        || current.sha256!=original.sha256 || current.sourceBytes!=original.sourceBytes || current.byteSize!=original.byteSize
        || !result.succeeded() || result.document->sha256!=last->afterDigest || result.layout.netdefCount
        || !sameOtherGeometry(*result.document,current,true)) return fail();
    auto verified=*result.document;
    if (!BoardEditSession::bindTrackKeys(verified,result.layout,session.m_recordKeys)
        || !sameList(verified.tracks,current.tracks,true)) return fail();
    return {bytes,{},result.document->sha256,{}};
}

BoardWriteResult LegacyPcbWriter::saveViaCopy(const QString& path,const BoardEditSession& session,quint64 revision) {
    if (!session.hasViaEdits() || session.m_viaEdits!=session.m_history.position() || session.revision()!=revision
        || !session.document() || session.document()->workingRevision!=revision || !session.original())
        return {{},{},{},QStringLiteral("没有有效的过孔编辑修订。")};
    return publish(path,*session.original(),prepareFields(*session.original(),*session.document(),Fields::Via));
}

BoardWriteResult LegacyPcbWriter::saveWidthCopy(const QString& path,const BoardEditSession& session,quint64 revision) {
    if (!session.hasWidthEdits() || session.m_widthEdits!=session.m_history.position() || session.revision()!=revision
        || !session.document() || session.document()->workingRevision!=revision || !session.original())
        return {{},{},{},QStringLiteral("没有有效的线宽编辑修订。")};
    return publish(path,*session.original(),prepareFields(*session.original(),*session.document(),Fields::Width));
}

BoardWriteResult LegacyPcbWriter::savePadCopy(const QString& path,const BoardEditSession& session,quint64 revision) {
    if (!session.hasPadEdits() || session.m_padEdits!=session.m_history.position() || session.revision()!=revision
        || !session.document() || session.document()->workingRevision!=revision || !session.original())
        return {{},{},{},QStringLiteral("没有有效的自由焊盘编辑修订。")};
    return publish(path,*session.original(),prepareFields(*session.original(),*session.document(),Fields::Pad));
}

BoardWriteResult LegacyPcbWriter::publishVerifiedCopy(const QString& path, const BoardDocument& original, BoardWriteResult verified) {
    return publish(path,original,std::move(verified));
}

BoardWriteResult LegacyPcbWriter::saveAs(const QString& path, const BoardDocument& original, const BoardDocument& current,
                                          const TrackEdits& edits) {
    return publish(path, original, prepare(original, current, edits));
}

BoardWriteResult LegacyPcbWriter::saveAsWithCreated(const QString& path, const BoardDocument& original, const BoardDocument& current,
    const LegacyFreeTrackCodec::Options& options, const TrackEdits& edits) {
    return publish(path, original, prepareWithCreated(original, current, options, edits));
}

namespace {
BoardWriteResult publish(const QString& path, const BoardDocument& original, BoardWriteResult result) {
    if (!result.succeeded()) return result;
    auto fail = [&](const QString& error) { result.error = error; return result; };
    if (path.trimmed().isEmpty()) return fail(QStringLiteral("另存为路径不能为空。"));
    const QFileInfo target(path);
    // Windows的冒号可指定已有文件的备用数据流，不能把它当作“全新文件”。
    const auto name = target.fileName();
    const auto device = name.section(QLatin1Char('.'), 0, 0).toUpper();
    if (name.contains(QLatin1Char(':')) || device == QStringLiteral("CON") || device == QStringLiteral("PRN")
        || device == QStringLiteral("AUX") || device == QStringLiteral("NUL")
        || (device.size() == 4 && (device.startsWith(QStringLiteral("COM")) || device.startsWith(QStringLiteral("LPT")))
            && device[3] >= QLatin1Char('1') && device[3] <= QLatin1Char('9')))
        return fail(QStringLiteral("目标必须是普通 PCB 文件名，不能使用设备名或备用数据流。"));
    const auto destination = normalizedDestination(path);
    if (!original.filePath.isEmpty() && samePath(destination, normalizedDestination(original.filePath)))
        return fail(QStringLiteral("原输入始终只读，请选择不同的新 PCB 文件名。"));
    if (target.exists() || target.isSymLink()) return fail(QStringLiteral("目标已存在；当前只允许另存为全新文件，不覆盖已有文件。"));
    if (target.suffix().compare(QStringLiteral("pcb"), Qt::CaseInsensitive) != 0)
        return fail(QStringLiteral("另存为目标必须使用 .pcb 扩展名。"));
    QTemporaryFile staging(target.absolutePath() + QStringLiteral("/.pt-renew-XXXXXX.tmp"));
    if (!staging.open()) return fail(QStringLiteral("无法在目标目录创建临时文件：%1").arg(staging.errorString()));
    if (staging.write(result.bytes) != result.bytes.size() || !staging.flush())
        return fail(QStringLiteral("临时文件写入失败：%1").arg(staging.errorString()));
    // QTemporaryFile的同目录原子改名不采用复制回退，并拒绝覆盖已出现的目标。
    staging.close();
    if (!staging.rename(target.absoluteFilePath())) return fail(QStringLiteral("无法发布新文件（目标可能已存在）：%1").arg(staging.errorString()));
    staging.setAutoRemove(false);
    result.filePath = target.absoluteFilePath();
    return result;
}
}
}

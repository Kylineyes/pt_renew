#include "io/LegacyPcbWriter.h"
#include "application/BoardEditSession.h"
#include "io/LegacyPcbReader.h"
#include "io/LegacyTrackInsertionPlanner.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QTemporaryFile>
#include <algorithm>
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
    return a.visible == b.visible && samePoint(a.position, b.position);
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
QString appendComponentPatch(const QByteArray& raw, const LegacyPcbComponentLayout& fields,
                             const LegacyPcbRecordBoundary& block, QPoint delta, QByteArray& output, qsizetype& copied) {
    // 从冻结区间顺序拷贝，不从规范化矩形、显示文字或图元顺序反推原词。
    auto translate = [&](qsizetype cursor, qsizetype end, int count) {
        if (cursor < copied || cursor < block.beginOffset || end > fields.endTagOffset) return false;
        for (int i = 0; i < count; ++i) {
            const auto field = nextField(raw, cursor, end);
            if (field.isEmpty()) return false;
            const int shift = i % 2 ? delta.y() : delta.x();
            if (!shift) continue;
            bool ok;
            const auto value = qint64(field.toInt(&ok)) + shift;
            if (!ok || value < -1000000 || value > 1000000) return false;
            const auto length = cursor - field.size() - copied;
            const auto word = QByteArray::number(value);
            if (length < 0 || output.size() + length + word.size() > maximumBytes) return false;
            output.append(raw.constData() + copied, length).append(word);
            copied = cursor;
        }
        return true;
    };
    if (!translate(fields.commentStyleOffset, fields.designatorStyleOffset, 2)
        || !translate(fields.designatorStyleOffset, fields.placementOffset, 2)
        || !translate(fields.placementOffset, fields.headerEndOffset, 2))
        return QStringLiteral("元件标签或原点的位移超出范围，或记录不完整。");
    for (const auto& member : fields.members) {
        const auto tagEnd = raw.indexOf('\n', member.beginOffset);
        const bool pair = member.tag == "CT" || member.tag == "CF";
        if (!pair && member.tag != "CP" && member.tag != "CV" && member.tag != "CA" && member.tag != "CS")
            return QStringLiteral("不支持此元件成员的位移。");
        if (tagEnd < member.beginOffset || !translate(tagEnd + 1, member.endOffset, pair ? 4 : 2))
            return QStringLiteral("元件第 %1 行的坐标超出范围或记录不完整。").arg(member.line);
    }
    return {};
}

BoardReadResult translatedComponents(const BoardDocument& original, const QList<QPoint>& deltas) {
    const auto fail = [](const QString& error) { return BoardReadResult{{}, error}; };
    if (original.workingRevision || !original.sourceContext.isEmpty() || original.embeddedNetlist
        || deltas.size() != original.components.size() || deltas.isEmpty())
        return fail(QStringLiteral("元件位移对照只接受含元件且无内嵌网络的原板。"));
    const auto& raw = original.sourceBytes;
    const auto baseline = LegacyPcbReader::parseWithLayout(raw, original.filePath);
    if (!matchesOriginal(original, baseline) || baseline.document->sha256 != original.sha256
        || raw.size() != original.byteSize || baseline.layout.netdefCount)
        return fail(QStringLiteral("元件原板与冻结字节不一致或含 NETDEF。"));
    QByteArray output;
    output.reserve(raw.size());
    qsizetype copied = 0;
    auto components = original.components;
    for (qsizetype i = 0; i < deltas.size(); ++i) {
        const auto delta = deltas[i];
        if (delta.isNull()) continue;
        const auto& fields = baseline.layout.components[i];
        const auto& block = baseline.layout.topLevelRecords[fields.topLevelIndex];
        auto& component = components[i];
        if (block.tag != "COMP" || block.line != component.sourceLine) return fail(QStringLiteral("元件来源行与记录不符。"));
        const auto error = appendComponentPatch(raw, fields, block, delta, output, copied);
        if (!error.isEmpty()) return fail(error);
        component.origin += delta;
        component.commentLabel.position += delta;
        component.designatorLabel.position += delta;
    }
    if (output.size() + raw.size() - copied > maximumBytes) return fail(QStringLiteral("元件位移后超过 64 MiB。"));
    output.append(raw.constData() + copied, raw.size() - copied);

    // 独立从原模型按归属推导结果，逐项检查重读后的来源行、几何和未改属性。
    const auto reopened = LegacyPcbReader::parse(output, original.filePath);
    if (!reopened.succeeded()) return fail(reopened.error);
    const auto& board = *reopened.document;
    auto matches = [&](const auto& before, const auto& after, auto move) {
        if (before.size() != after.size()) return false;
        for (qsizetype i = 0; i < before.size(); ++i) {
            auto expected = before[i];
            const auto owner = expected.source.component;
            if (owner >= 0) move(expected, deltas[owner]);
            if (!same(expected, after[i], true)) return false;
        }
        return true;
    };
    auto center = [](auto& item, QPoint delta) { item.center += delta; };
    if (board.recordCounts != original.recordCounts || board.embeddedNetlist
        || !sameList(components, board.components, true)
        || !matches(original.tracks, board.tracks, [](Track& t, QPoint d) { t.start += d; t.end += d; })
        || !matches(original.pads, board.pads, center) || !matches(original.vias, board.vias, center)
        || !matches(original.arcs, board.arcs, center)
        || !matches(original.fills, board.fills, [](Fill& f, QPoint d) { f.rectangle.translate(d); })
        || !matches(original.texts, board.texts, [](BoardText& t, QPoint d) { t.position += d; }))
        return fail(QStringLiteral("元件位移后重读与独立推导不符。"));
    return reopened;
}
}

BoardWriteResult LegacyPcbWriter::prepareComponentTranslation(const BoardDocument& original,
                                                              qsizetype componentLine, QPoint delta) {
    if (componentLine <= 0 || delta.isNull()) return {{}, {}, {}, QStringLiteral("需要有效来源行和非零位移。")};
    QList<QPoint> deltas(original.components.size());
    for (qsizetype i = 0; i < original.components.size(); ++i) {
        if (original.components[i].sourceLine != componentLine) continue;
        deltas[i] = delta;
        const auto result = translatedComponents(original, deltas);
        if (!result.succeeded()) return {{}, {}, {}, result.error};
        return {result.document->sourceBytes, {}, result.document->sha256, {}};
    }
    return {{}, {}, {}, QStringLiteral("未找到对应来源行的元件。")};
}

BoardWriteResult LegacyPcbWriter::prepareComponentState(const BoardDocument& original, const BoardDocument& current) {
    if (current.components.size() != original.components.size() || current.sourceBytes != original.sourceBytes
        || current.byteSize != original.byteSize || current.sha256 != original.sha256)
        return {{}, {}, {}, QStringLiteral("工作副本与冻结原板不匹配。")};
    QList<QPoint> deltas;
    deltas.reserve(original.components.size());
    for (qsizetype i = 0; i < original.components.size(); ++i) {
        const auto origin = current.components[i].origin;
        const auto delta = origin - original.components[i].origin;
        if (!coordinate(origin.x()) || !coordinate(origin.y()) || !coordinate(original.components[i].origin.x())
            || !coordinate(original.components[i].origin.y()))
            return {{}, {}, {}, QStringLiteral("元件原点无效。")};
        deltas.append(delta.toPoint());
    }
    // 先平移全部 COMP，不能改变任何行号；再由普通 FT 路径严格保护已平移的完整块并处理删行。
    const auto shifted = translatedComponents(original, deltas);
    if (!shifted.succeeded()) return {{}, {}, {}, shifted.error};
    BoardDocument rebased = current;
    rebased.sourceBytes = shifted.document->sourceBytes;
    rebased.byteSize = shifted.document->byteSize;
    rebased.sha256 = shifted.document->sha256;
    return prepare(*shifted.document, rebased);
}

BoardWriteResult LegacyPcbWriter::prepareComponentEdits(const BoardEditSession& session, quint64 revision) {
    if (!session.original() || !session.document() || revision != session.revision()
        || revision != session.document()->workingRevision)
        return {{}, {}, {}, QStringLiteral("元件位移会话已失效。")};
    return prepareComponentState(*session.original(), *session.document());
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

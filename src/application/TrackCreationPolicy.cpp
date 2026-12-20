#include "application/TrackCreationPolicy.h"
#include "io/LegacyPcbReader.h"
#include <QByteArrayView>
#include <charconv>
#include <iterator>

namespace pt::TrackCreationPolicy {

bool acceptsLayer(int layer) { return layer == 1 || layer == 6; }

LegacyFreeTrackCodec::Options encoding() {
    return {LegacyFreeTrackCodec::FieldLayout::SevenFields,
            LegacyFreeTrackCodec::LineEnding::CrLf, 1};
}

namespace {
// 严格读取器已验证坐标为 ±1000000 内的整数。逐字节核对 Loaded 记录，不能套用新建段的非零长度约束。
bool canonicalTrack(const Track& track, QByteArrayView record) {
    if (track.width != widthMil || !acceptsLayer(track.layer) || track.extra != 1) return false;
    char buffer[64] = "FT\r\n";
    auto* next = buffer + 4;
    for (int value : {int(track.start.x()), int(track.start.y()), int(track.end.x()), int(track.end.y()),
                      track.width, track.layer, *track.extra}) {
        const auto number = std::to_chars(next, std::end(buffer) - 2, value);
        if (number.ec != std::errc{}) return false;
        next = number.ptr;
        *next++ = ' ';
    }
    next[-1] = '\r';
    *next++ = '\n';
    return record == QByteArrayView(buffer, next - buffer);
}

// 布局和文档必须来自同一次严格解析，不接受外部拼装的边界或工作副本。
QString parsedRejection(const LegacyPcbLayoutReadResult& parsed, const BoardDocument* original = nullptr) {
    const auto reject = QStringLiteral("新增仅支持规范 CRLF 的简单 PCB FILE 4：七字段自由 FT、12 mil、顶层或底层、附加值 1；请另存为新文件。");
    if (!parsed.succeeded()) return reject;
    const auto& board = *parsed.document;
    if (original && (original->byteSize != board.byteSize || original->sha256 != board.sha256))
        return QStringLiteral("冻结原输入的大小或摘要不一致，不能新增。");
    const auto& bytes = board.sourceBytes;
    const auto& layout = parsed.layout;
    if (layout.insertion.kind != LegacyPcbInsertionKind::BeforeEndPcb
        || layout.dosEofOffset >= 0 || layout.netdefCount || layout.newlines.lfCount
        || layout.newlines.bareCarriageReturnCount || !layout.newlines.textEndsWithNewline
        || layout.topLevelRecords.size() != board.tracks.size() + 1)
        return reject;
    const QByteArrayView raw(bytes);
    constexpr char header[] = "PCB FILE 4\r\n";
    if (!raw.startsWith(header)) return reject;
    qsizetype position = sizeof(header) - 1, trackIndex = 0;
    for (const auto& boundary : layout.topLevelRecords) {
        if (boundary.beginOffset != position) return reject;
        if (boundary.tag == "ENDPCB") {
            if (boundary.endOffset != bytes.size() || trackIndex != board.tracks.size()
                || raw.sliced(position) != QByteArrayView("ENDPCB\r\n")) return reject;
        } else {
            if (boundary.tag != "FT" || trackIndex >= board.tracks.size()) return reject;
            const auto record = raw.sliced(position, boundary.endOffset - position);
            if (!canonicalTrack(board.tracks[trackIndex++], record)) return reject;
        }
        position = boundary.endOffset;
    }
    return {};
}

}

CheckedBoard readForEditing(const QString& path) {
    const auto parsed = LegacyPcbReader::readFileWithLayout(path);
    return {{parsed.document, parsed.error}, parsedRejection(parsed)};
}

CheckedBoard newBoard() {
    const auto parsed = LegacyPcbReader::parseWithLayout(QByteArrayLiteral("PCB FILE 4\r\nENDPCB\r\n"));
    return {{parsed.document, parsed.error}, parsedRejection(parsed)};
}

QString capacityRejection(const BoardDocument& current, qsizetype additional) {
    const auto remaining = LegacyPcbReader::maximumRecords - 1 - current.tracks.size();
    if (remaining <= 0)
        return QStringLiteral("板图已达到 %1 条记录上限（含 ENDPCB），无法再新增走线。")
            .arg(LegacyPcbReader::maximumRecords);
    if (additional > remaining)
        return QStringLiteral("只能再新增 %1 条走线，无法整组复制 %2 条。").arg(remaining).arg(additional);
    return {};
}

QString sourceRejection(const BoardDocument& original) {
    if (!original.sourceContext.isEmpty()) return QStringLiteral("库预览不能新增板图走线。");
    return parsedRejection(LegacyPcbReader::parseWithLayout(original.sourceBytes, original.filePath), &original);
}

QString saveRejection(const BoardDocument& original, const BoardDocument& current) {
    const auto reason = sourceRejection(original);
    if (!reason.isEmpty()) return reason;
    for (const auto& track : current.tracks) {
        if (track.identity.kind != TrackIdentity::Kind::Created) continue;
        if (track.width != widthMil || !acceptsLayer(track.layer) || track.extra)
            return QStringLiteral("正式新增另存仅接受 12 mil、顶层或底层且内存附加值为空的新建走线。");
        const auto encoded = LegacyFreeTrackCodec::encode(track.start, track.end, track.width, track.layer, encoding());
        if (!encoded.succeeded()) return encoded.error;
    }
    return {};
}

}

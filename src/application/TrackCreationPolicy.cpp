#include "application/TrackCreationPolicy.h"
#include "io/LegacyPcbReader.h"
#include <QByteArrayView>

namespace pt::TrackCreationPolicy {

bool acceptsLayer(int layer) { return layer == 1 || layer == 6; }

LegacyFreeTrackCodec::Options encoding() {
    return {LegacyFreeTrackCodec::FieldLayout::SevenFields,
            LegacyFreeTrackCodec::LineEnding::CrLf, 1};
}

QString sourceRejection(const BoardDocument& original) {
    const auto reject = QStringLiteral("新增仅支持规范 CRLF 的简单 PCB FILE 4：七字段自由 FT、12 mil、顶层或底层、附加值 1；请另存为新文件。");
    if (!original.sourceContext.isEmpty()) return QStringLiteral("库预览不能新增板图走线。");
    const auto& bytes = original.sourceBytes;
    const auto parsed = LegacyPcbReader::parseWithLayout(bytes, original.filePath);
    if (!parsed.succeeded()) return reject;
    const auto& board = *parsed.document;
    if (original.byteSize != board.byteSize || original.sha256 != board.sha256)
        return QStringLiteral("冻结原输入的大小或摘要不一致，不能新增。");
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
            const auto& track = board.tracks[trackIndex++];
            if (track.width != widthMil || !acceptsLayer(track.layer) || track.extra != std::optional<int>(1)) return reject;
            // 严格读者已验证原坐标为整数；这里仅比对规范字节，不给 Loaded 施加新增几何约束。
            QByteArray canonical = "FT\r\n";
            for (const auto coordinate : {track.start.x(), track.start.y(), track.end.x(), track.end.y()})
                canonical += QByteArray::number(static_cast<int>(coordinate)) + ' ';
            canonical += QByteArray::number(widthMil) + ' ' + QByteArray::number(track.layer) + " 1\r\n";
            if (raw.sliced(position, boundary.endOffset - position) != QByteArrayView(canonical)) return reject;
        }
        position = boundary.endOffset;
    }
    return {};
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

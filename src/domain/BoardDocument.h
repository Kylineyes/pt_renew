#pragma once

#include "domain/PrimitiveId.h"
#include "domain/TrackIdentity.h"
#include "domain/Netlist.h"
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QMap>
#include <memory>
#include <optional>

namespace pt {

// 旧格式以整数 mil 为单位（1 mil = 0.0254 mm），不使用屏幕像素保存几何。
struct Track {
    QPointF start, end;
    int width = 0, layer = 1;
    // 部分实测文件有第七字段，先原样保留，尚不推断其电气语义。
    std::optional<int> extra;
    PrimitiveSource source;
    TrackIdentity identity;
};
struct Pad {
    QPointF center;
    int width = 0, height = 0, shape = 1, drill = 0, planeFlags = 0, layer = 13;
    QString name;
    PrimitiveSource source;
};
struct Via { QPointF center; int diameter = 0, drill = 0; PrimitiveSource source; };
struct Arc { QPointF center; int radius = 0, quadrants = 15, width = 0, layer = 7; PrimitiveSource source; };
struct Fill { QRectF rectangle; int layer = 1; PrimitiveSource source; };
struct BoardText {
    QPointF position;
    int height = 0, direction = 0, stroke = 0, layer = 7;
    bool mirrored = false;
    QString value;
    PrimitiveSource source;
    // 仅供全板适配和视口粗筛，不能用于字形命中或判断铜面积。
    QRectF previewEnvelope() const;
};
// 显示模型先转动再镜像，因此板坐标增量在镜像文字的方向字段上符号相反。
inline int rotatedTextDirection(int direction, bool mirrored, int quarterTurns) {
    return (direction + (mirrored ? 4 - quarterTurns : quarterTurns)) % 4;
}
struct ComponentLabel {
    QPointF position;
    // 原记录显隐位与内容是否为空无关；隐藏或空标签不产生显示图元。
    bool visible = false;
    int direction = 0;
    bool mirrored = false;
};
struct Component {
    QString designator, footprint, comment;
    QPointF origin;
    int placement = 0;
    qsizetype sourceLine = 0;
    ComponentLabel commentLabel, designatorLabel;
};

// 仅对同一修订有效。元件按整件编号，不允许将其成员混入自由记录。
struct MixedBlock {
    QList<PrimitiveId> free;
    QList<qsizetype> components;
    bool partialComponent=false;
    bool isEmpty() const { return free.isEmpty() && components.isEmpty(); }
    bool operator==(const MixedBlock& other) const {
        return free==other.free && components==other.components && partialComponent==other.partialComponent;
    }
};

struct BoardDocument {
    // 摘要、字节数与记录数始终描述原输入，工作副本仅更新图元和修订身份。
    quint64 workingRevision = 0;
    QString filePath, sha256;
    QString sourceContext;
    // 载入时冻结的原字节用于受限另存为；Qt字节数组在文档副本间共享。
    QByteArray sourceBytes;
    qint64 byteSize = 0;
    QList<Track> tracks;
    QList<Pad> pads;
    QList<Via> vias;
    QList<Arc> arcs;
    QList<Fill> fills;
    QList<BoardText> texts;
    QList<Component> components;
    QMap<QString, qsizetype> recordCounts;
    QStringList warnings;
    std::shared_ptr<const Netlist> embeddedNetlist;

    QRectF bounds() const;
    QString dimensionsText() const;
    qsizetype primitiveCount() const;
};

// 只变换候选几何；不分配修订、不改原始字节，也不表示该板可写出。
bool transformComponentGeometry(BoardDocument& candidate, qsizetype index, QPoint delta, int quarterTurns);
inline bool translateComponentGeometry(BoardDocument& candidate, qsizetype index, QPoint delta) {
    return transformComponentGeometry(candidate, index, delta, 0);
}

// 普通快照不能自行声明载入 FT 的形状或图层变化。
class TrackEdits {
public:
    bool permits(const BoardDocument& original, const BoardDocument& current, qsizetype index) const {
        const auto snapshot = m_snapshot.lock();
        if (m_original.lock().get() != &original || !snapshot || snapshot->workingRevision != current.workingRevision
            || index < 0 || index >= snapshot->tracks.size() || index >= current.tracks.size()) return false;
        // 插入规划会复制并剥离末尾的 Created 段，Loaded 下标与来源必须仍相同。
        const auto& expected = snapshot->tracks[index];
        const auto& actual = current.tracks[index];
        return expected.identity == actual.identity && expected.source.line == actual.source.line
            && expected.layer == actual.layer
            && expected.start.x() == actual.start.x() && expected.start.y() == actual.start.y()
            && expected.end.x() == actual.end.x() && expected.end.y() == actual.end.y();
    }
private:
    friend class BoardEditSession;
    std::weak_ptr<const BoardDocument> m_original, m_snapshot;
};

struct BoardReadResult {
    std::shared_ptr<const BoardDocument> document;
    QString error;
    bool succeeded() const { return document != nullptr && error.isEmpty(); }
};

}

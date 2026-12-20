#pragma once
#include <QByteArray>
#include <QList>
#include <QStringList>
#include <memory>

namespace pt {
struct NetlistComponent {
    QString designator,footprint,comment;
    QStringList additionalFields;
    qsizetype sourceLine=0;
};
struct NetNode { QString token; qsizetype sourceLine=0; };
struct NetMetadataBlock {
    // 相对网络名称行首的原始字节区间；列表前为 -1，列表内只记已读节点数，不推断归属。
    qsizetype sectionOffset=0, byteCount=0, precedingNodes=-1;
    bool operator==(const NetMetadataBlock& other) const {
        return sectionOffset==other.sectionOffset && byteCount==other.byteCount && precedingNodes==other.precedingNodes;
    }
};
struct Net {
    QString name;
    QList<NetNode> nodes;
    qsizetype sourceLine=0;
    // NETDEF 中尚未解释的元数据原样保留，不推断连接或电气属性。
    QByteArray metadata;
    QList<NetMetadataBlock> metadataBlocks;
};
struct Netlist {
    QString filePath,sha256;
    QByteArray sourceBytes;
    QList<NetlistComponent> components;
    QList<Net> nets;
    QStringList warnings;
    bool embedded=false;
};
struct NetlistReadResult {
    std::shared_ptr<const Netlist> netlist;
    QString error;
    bool succeeded() const { return netlist!=nullptr && error.isEmpty(); }
};
}

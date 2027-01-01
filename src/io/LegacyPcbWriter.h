#pragma once

#include "domain/BoardDocument.h"
#include "io/LegacyFreeTrackCodec.h"
#include <QSet>

namespace pt {

class BoardEditSession;

struct BoardWriteResult {
    QByteArray bytes;
    QString filePath, sha256, error;
    bool succeeded() const { return error.isEmpty() && !bytes.isEmpty(); }
};

// 默认只移动或删除原始 FT；新增输出须使用显式编码入口，禁止覆盖任何现有文件。
class LegacyPcbWriter final {
public:
    static BoardWriteResult saveRecordCopy(const QString& path,const BoardEditSession& session,quint64 revision,
                                           const Netlist* active=nullptr);
    static BoardWriteResult saveViaCopy(const QString& path,const BoardEditSession& session,quint64 revision);
    static BoardWriteResult saveWidthCopy(const QString& path,const BoardEditSession& session,quint64 revision);
    static BoardWriteResult savePadCopy(const QString& path,const BoardEditSession& session,quint64 revision);
    static BoardWriteResult saveSilkCopy(const QString& path,const BoardEditSession& session,quint64 revision);
    static BoardWriteResult prepare(const BoardDocument& original, const BoardDocument& current,
                                    const TrackEdits& edits = {});
    static BoardWriteResult saveAs(const QString& path, const BoardDocument& original, const BoardDocument& current,
                                   const TrackEdits& edits = {});
    // 仅对冻结原件进行内存对照，不接收编辑会话，不提供元件发布入口。
    static BoardWriteResult prepareComponentTranslation(const BoardDocument& original, qsizetype componentLine,
                                                        QPoint delta);
    // 会话对照只返回经重读核对的内存字节，不发布文件或移动保存点。
    static BoardWriteResult prepareComponentEdits(const BoardEditSession& session, quint64 revision);
    // 编码参数不设默认值；仅证明严格格式与工作副本一致，不代表原 AUTOTRAX 兼容。
    // 无新建段时沿用 prepare/saveAs，不消费编码参数；不改变编辑会话保存点。
    static BoardWriteResult prepareWithCreated(const BoardDocument& original, const BoardDocument& current,
        const LegacyFreeTrackCodec::Options& options, const TrackEdits& edits = {});
    static BoardWriteResult saveAsWithCreated(const QString& path, const BoardDocument& original, const BoardDocument& current,
        const LegacyFreeTrackCodec::Options& options, const TrackEdits& edits = {});
private:
    enum class Fields { Silk, Pad, Width, Via };
    static BoardWriteResult prepareFields(const BoardDocument& original,const BoardDocument& current,Fields category);
    friend class BoardEditSession;
    friend class ComponentMovePreflight;
    friend class BoardAutomation;
    friend class MainWindow;
    static BoardReadResult prepareRoutingPatch(const BoardDocument& board,QMap<qsizetype,QByteArray> erase,
                                               QSet<qsizetype> layerLines={},int newLayer=0);
    static BoardWriteResult prepareBlockTranslation(const struct LegacyPcbLayoutReadResult& input,
        const BoardDocument& working,const BoardDocument& candidate,QMap<qsizetype,QByteArray> lines,QPoint delta);
    static LegacyPcbLayoutReadResult prepareBlockCopies(const LegacyPcbLayoutReadResult& input,const BoardDocument& working,
        const QMap<qsizetype,QByteArray>& lines,const QList<BoardDocument>& copies,QPoint step);
    static BoardWriteResult prepareProperties(const BoardEditSession& session,quint64 revision);
    static BoardWriteResult prepareRecords(const BoardEditSession& session,quint64 revision,const Netlist* active);
    static BoardWriteResult publishVerifiedCopy(const QString& path, const BoardDocument& original, BoardWriteResult verified);
    static BoardWriteResult prepareComponentState(const BoardDocument& original, const BoardDocument& current,
                                                  const QList<int>& turns = {});
};

}

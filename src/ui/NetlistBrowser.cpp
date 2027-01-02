#include "ui/NetlistBrowser.h"
#include "io/LegacyNetlistReader.h"
#include "geometry/CopperConnectivity.h"
#include "geometry/BoardGeometry.h"
#include <QAbstractListModel>
#include <QFileDialog>
#include <utility>
#include <QComboBox>
#include <QFutureWatcher>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QStyle>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QSplitter>
#include <QtConcurrent/QtConcurrentRun>

namespace pt {
namespace {
struct CopperSnapshot {
    CopperAnalysis report;
    CopperOwnership ownership;
};
// 状态变化只应影响所需高度。普通 QLabel 按词换行，连续的长文件名仍可能被截断。
class NetStatusLabel final : public QLabel {
public:
    explicit NetStatusLabel(QWidget* parent) : QLabel(parent) {
        setObjectName(QStringLiteral("netlistStatus"));
        setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        setTextFormat(Qt::PlainText);
        setWordWrap(true);
    }

    int heightForWidth(int width) const override {
        if (width>=minimumSizeHint().width()) return QLabel::heightForWidth(width);
        return fontMetrics().boundingRect(QRect(0,0,qMax(1,width),0),wrapFlags,text()).height();
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        if (width()>=minimumSizeHint().width()) return QLabel::paintEvent(event);
        QPainter painter(this);
        style()->drawItemText(&painter,contentsRect(),wrapFlags,palette(),isEnabled(),text(),foregroundRole());
    }

private:
    static constexpr int wrapFlags=Qt::AlignLeading | Qt::AlignVCenter | Qt::TextWrapAnywhere;
};
}

class NetlistBrowser::NodeListModel final : public QAbstractListModel {
public:
    using QAbstractListModel::QAbstractListModel;

    void setNodes(QList<NodeResolution> nodes) {
        // modelAboutToBeReset 的同步槽可能重新选网或关板；同一轮重置只安装最后的快照。
        m_pending=std::move(nodes);
        if (m_resetting) return;
        m_resetting=true;
        beginResetModel();
        m_rows=std::move(m_pending);
        m_resetting=false;
        endResetModel();
    }
    int rowCount(const QModelIndex& parent={}) const override {
        return parent.isValid() ? 0 : int(m_rows.size());
    }
    QVariant data(const QModelIndex& index,int role) const override {
        if (!checkIndex(index,CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid)) return {};
        const auto& node=m_rows.at(index.row());
        switch (role) {
        case Qt::DisplayRole: return node.token+QStringLiteral(" — ")+node.status;
        case Qt::ToolTipRole: return QStringLiteral("源行 %1：%2 — %3").arg(node.sourceLine).arg(node.token,node.status);
        case Qt::UserRole:
            return node.pads.size()==1 && !node.ambiguous && !node.conflicting ? node.pads.first() : qsizetype(-1);
        default: return {};
        }
    }
private:
    // 共享只读快照；映射替换到视图重置之间也不能引用已释放的网络。
    QList<NodeResolution> m_rows, m_pending;
    bool m_resetting=false;
};

NetlistBrowser::NetlistBrowser(QWidget* parent):QDockWidget(QStringLiteral("网表与引脚映射（只读）"),parent) {
    setObjectName(QStringLiteral("netlistDock"));
    auto* content=new QWidget(this);auto* layout=new QVBoxLayout(content);
    auto* buttons=new QHBoxLayout;
    m_open=new QPushButton(QStringLiteral("打开 NET…"),content);m_open->setObjectName(QStringLiteral("netlistOpen"));
    m_clear=new QPushButton(QStringLiteral("移除外部网表"),content);m_clear->setObjectName(QStringLiteral("netlistClear"));
    buttons->addWidget(m_open);buttons->addWidget(m_clear);layout->addLayout(buttons);
    m_identificationBox=new QWidget(content);
    auto* identificationLayout=new QVBoxLayout(m_identificationBox);
    identificationLayout->setContentsMargins(0,0,0,0);
    m_identification=new QPlainTextEdit(m_identificationBox);
    m_identification->setObjectName(QStringLiteral("netIdentification"));
    m_identification->setReadOnly(true);m_identification->setUndoRedoEnabled(false);
    m_identification->setMinimumHeight(340);
    identificationLayout->addWidget(m_identification);
    m_locateNet=new QPushButton(QStringLiteral("定位对应网络并高亮声明焊盘"),m_identificationBox);
    m_locateNet->setObjectName(QStringLiteral("netIdentifyLocate"));
    identificationLayout->addWidget(m_locateNet);
    connect(m_locateNet,&QPushButton::clicked,this,&NetlistBrowser::locateIdentifiedNet);
    layout->addWidget(m_identificationBox);m_identificationBox->hide();
    m_copper=new QPushButton(QStringLiteral("受限铜层几何分析（非 DRC）"),content);
    m_copper->setObjectName(QStringLiteral("copperAnalyze"));layout->addWidget(m_copper);
    connect(m_copper,&QPushButton::clicked,this,&NetlistBrowser::runCopperAnalysis);
    m_source=new QComboBox(content);m_source->setObjectName(QStringLiteral("netlistSource"));layout->addWidget(m_source);
    m_status=new NetStatusLabel(content);
    layout->addWidget(m_status);
    m_search=new QLineEdit(content);m_search->setObjectName(QStringLiteral("netlistSearch"));m_search->setPlaceholderText(QStringLiteral("按网络名筛选"));m_search->setClearButtonEnabled(true);layout->addWidget(m_search);
    auto* split=new QSplitter(Qt::Vertical,content);
    m_nets=new QListWidget(split);m_nets->setObjectName(QStringLiteral("netlistNets"));
    m_nets->setUniformItemSizes(true);
    auto* nodes=new QListView(split);nodes->setObjectName(QStringLiteral("netlistNodes"));
    nodes->setUniformItemSizes(true);
    m_nodes=new NodeListModel(nodes);
    nodes->setModel(m_nodes);
    m_coverageBox=new QWidget(split);m_coverageBox->setObjectName(QStringLiteral("copperCoverageBox"));
    auto* coverageLayout=new QVBoxLayout(m_coverageBox);coverageLayout->setContentsMargins(0,0,0,0);
    m_coverageStatus=new QLabel(m_coverageBox);m_coverageStatus->setObjectName(QStringLiteral("copperCoverageStatus"));
    m_coverageStatus->setWordWrap(true);m_coverageStatus->setTextFormat(Qt::PlainText);coverageLayout->addWidget(m_coverageStatus);
    m_coverageIssues=new QListWidget(m_coverageBox);m_coverageIssues->setObjectName(QStringLiteral("copperCoverageIssues"));
    m_coverageIssues->setAccessibleName(QStringLiteral("未覆盖图元，双击或 Enter 定位"));coverageLayout->addWidget(m_coverageIssues);
    m_coverageIssues->setWordWrap(true);
    m_coverageIssues->setTextElideMode(Qt::ElideNone);
    m_coverageIssues->setResizeMode(QListView::Adjust);
    m_coverageBox->hide();
    connect(m_coverageIssues,&QListWidget::itemActivated,this,[this](QListWidgetItem* item) {
        if (m_changingCoverage) return;
        const auto index=item->data(Qt::UserRole).toLongLong();
        if (index>=0) emit primitiveActivated({static_cast<PrimitiveKind>(item->data(Qt::UserRole+1).toInt()),index});
    });
    m_details=new QPlainTextEdit(split);m_details->setObjectName(QStringLiteral("netlistDetails"));m_details->setReadOnly(true);
    m_details->setUndoRedoEnabled(false);
    split->setSizes({150,100,170,220});layout->addWidget(split,1);setWidget(content);
    connect(m_open,&QPushButton::clicked,this,&NetlistBrowser::chooseFile);
    connect(m_clear,&QPushButton::clicked,this,&NetlistBrowser::clearExternal);
    connect(m_source,&QComboBox::currentIndexChanged,this,[this](int index) {
        if (index>=0 && m_source->itemData(index).toInt()>=0) { m_useExternal=m_source->itemData(index).toInt()==1;rebuild(); }
    });
    connect(m_search,&QLineEdit::textChanged,this,&NetlistBrowser::filter);
    connect(m_nets,&QListWidget::currentRowChanged,this,[this] { showCurrent(); });
    connect(nodes,&QListView::activated,this,[this](const QModelIndex& index) {
        const auto pad=index.data(Qt::UserRole);
        if (pad.isValid() && pad.toLongLong()>=0) emit padActivated(pad.toLongLong());
    });
    rebuild();
}
void NetlistBrowser::setBoard(std::shared_ptr<const BoardDocument> board, bool preserveExternal) {
    // mapNetlist 只读取有序焊盘和元件。两个不可变快照都在生存期内时才能比较共享范围。
    const bool samePins=preserveExternal && m_board && board
        && m_board->pads.size()==board->pads.size() && m_board->pads.constData()==board->pads.constData()
        && m_board->components.size()==board->components.size() && m_board->components.constData()==board->components.constData();
    ++m_generation;m_board=std::move(board);
    if (!preserveExternal) {
        m_external.reset();
        m_loadingGeneration.reset();
    }
    m_notice = preserveExternal
        ? (m_loadingGeneration ? QStringLiteral("工作文档已更新；正在读取的 NET 结果已放弃，请重新打开 NET。网表映射已同步。")
                     : QStringLiteral("工作文档已更新；网表映射已同步。"))
        : QString();
    m_error.clear();rebuild(samePins);
}
void NetlistBrowser::chooseFile() {
    if (m_loadingGeneration) return;
    const auto generation = m_generation;
    const auto path=QFileDialog::getOpenFileName(this,QStringLiteral("只读载入 Protel 网表"),{},QStringLiteral("Protel 网表 (*.net *.NET);;所有文件 (*)"));
    // 文件框的嵌套事件循环可换板、清空网表或安装另一份来源。
    if (!path.isEmpty() && generation == m_generation) requestFile(path);
}
void NetlistBrowser::requestFile(const QString& path) {
    // 同一代仍只接受一次读取；后继板的附带 NET 不必等旧代回调。
    if (m_loadingGeneration == m_generation) return;
    const auto generation=++m_generation;
    m_loadingGeneration = generation;
    emit sourceContextChanging();
    if (generation!=m_generation || m_loadingGeneration!=generation) return;
    ++m_copperGeneration;m_ownership.reset();updateIdentification();
    if (m_identifying) emit padsHighlighted({});
    if (generation!=m_generation || m_loadingGeneration!=generation) return;
    m_copper->setEnabled(false);
    m_open->setEnabled(false);
    m_clear->setEnabled(true);
    updateStatus();
    auto* watcher=new QFutureWatcher<NetlistReadResult>(this);
    connect(watcher,&QFutureWatcher<NetlistReadResult>::finished,this,[this,watcher,generation] {
        const auto result=watcher->result();
        watcher->deleteLater();
        if (m_loadingGeneration != generation) return;
        m_loadingGeneration.reset();
        m_open->setEnabled(true);
        if (m_loadingGeneration) return;
        if (generation == m_generation) {
            apply(result);
        } else {
            // 当前来源和映射已由作废操作更新；旧读取完成只恢复控件状态。
            m_clear->setEnabled(m_external != nullptr);
            m_copper->setEnabled(m_board != nullptr && m_active != nullptr && !m_analyzing);
        }
    });
    watcher->setFuture(QtConcurrent::run([path] { return LegacyNetlistReader::readFile(path); }));
}
bool NetlistBrowser::loadFile(const QString& path) {
    if (m_loadingGeneration) return false;
    const auto generation=++m_generation;
    emit sourceContextChanging();
    if (generation!=m_generation) return false;
    return apply(LegacyNetlistReader::readFile(path));
}
bool NetlistBrowser::apply(const NetlistReadResult& result) {
    if (!result.succeeded()) {
        m_error=result.error;
        m_notice=m_active ? QStringLiteral("当前网表、筛选与映射已保留。") : QString();
        updateStatus();
        m_clear->setEnabled(m_external!=nullptr);
        m_copper->setEnabled(m_board!=nullptr && m_active!=nullptr && !m_analyzing && !m_loadingGeneration);
        emit netlistLoaded(false);ensureIdentification();return false;
    }
    m_external=result.netlist; m_useExternal=true;
    m_error.clear();m_notice.clear();rebuild();emit netlistLoaded(true);return true;
}
void NetlistBrowser::clearExternal() {
    emit sourceContextChanging();
    ++m_generation;
    m_loadingGeneration.reset();
    m_external.reset();
    m_error.clear();
    m_notice.clear();
    rebuild();
}
void NetlistBrowser::focusSearch() { show();raise();m_search->setFocus(Qt::ShortcutFocusReason);m_search->selectAll(); }
void NetlistBrowser::clearHighlight() {
    if (m_nets->currentRow()>=0) m_nets->setCurrentRow(-1);
    else emit padsHighlighted({});
}
void NetlistBrowser::setSelectedPrimitive(std::optional<PrimitiveId> id) {
    if (m_selectedPrimitive==id) return;
    ++m_selectionGeneration;
    m_selectedPrimitive=id;
    if (m_identifying) emit padsHighlighted({});
    updateIdentification();
    ensureIdentification();
}
void NetlistBrowser::identifySelection() {
    m_identifying=true;
    m_identificationBox->show();
    show();raise();
    updateIdentification();
    ensureIdentification();
}
void NetlistBrowser::ensureIdentification() {
    if (m_identifying && m_selectedPrimitive && !m_ownership && !m_analyzing && !m_loadingGeneration
        && m_rowsReady && m_board) runCopperAnalysis();
}
void NetlistBrowser::updateIdentification() {
    if (!m_identifying) return;
    const auto generation=m_selectionGeneration;
    const auto copper=m_copperGeneration;
    m_locateNet->setEnabled(false);
    QString text=QStringLiteral("所选图元网络识别（只读，非完整 DRC）\n");
    qsizetype net=-1;
    if (!m_board || !m_selectedPrimitive) text+=QStringLiteral("请选择单条走线、焊盘或过孔。\n");
    else {
        text+=QStringLiteral("网络来源：%1\n工作修订：%2；网表摘要：%3\n")
            .arg(m_active ? (m_useExternal ? QStringLiteral("外部 NET") : QStringLiteral("板内 NETDEF")) : QStringLiteral("无"))
            .arg(m_board->workingRevision).arg(m_active ? m_active->sha256 : QStringLiteral("无"));
        const auto source=primitiveSource(*m_board,*m_selectedPrimitive);
        text+=QStringLiteral("图元：%1，索引 %2，源行 %3\n")
            .arg(m_selectedPrimitive->kind==PrimitiveKind::Track ? QStringLiteral("走线")
                 : m_selectedPrimitive->kind==PrimitiveKind::Pad ? QStringLiteral("焊盘")
                 : m_selectedPrimitive->kind==PrimitiveKind::Via ? QStringLiteral("过孔") : QStringLiteral("其他"))
            .arg(m_selectedPrimitive->index+1).arg(source.line);
        const auto identified=identifyCopper(*m_board,m_active.get(),m_mapping,m_ownership ? &*m_ownership : nullptr,*m_selectedPrimitive);
        text+=identified.text;net=identified.net;
        if (m_loadingGeneration) { text+=QStringLiteral("正在换网，旧响应不可使用。\n");net=-1; }
    }
    text+=QStringLiteral("仅六个铜层及理想镀通孔的支持模型；隐藏层不自动开启。\n定位仅高亮声明焊盘，不生成或修改铜线、文件与历史。");
    m_identification->setPlainText(text);
    if (generation==m_selectionGeneration && copper==m_copperGeneration)
        m_locateNet->setEnabled(net>=0 && !m_loadingGeneration);
}
void NetlistBrowser::locateIdentifiedNet() {
    if (!m_identifying || !m_board || !m_selectedPrimitive || !m_ownership || m_loadingGeneration || !m_rowsReady) return;
    const auto copper=m_copperGeneration,selection=m_selectionGeneration;
    const auto identified=identifyCopper(*m_board,m_active.get(),m_mapping,&*m_ownership,*m_selectedPrimitive);
    if (identified.net<0 || identified.net>=m_mapping.nets.size()) return;
    m_search->clear();
    if (copper!=m_copperGeneration || selection!=m_selectionGeneration) return;
    m_nets->setCurrentRow(int(identified.net));
    if (copper!=m_copperGeneration || selection!=m_selectionGeneration) return;
    showCurrent();
    if (copper!=m_copperGeneration || selection!=m_selectionGeneration) return;
    m_nets->scrollToItem(m_nets->currentItem());
}
void NetlistBrowser::clearCoverage() {
    m_coverageBox->hide();
    if (m_changingCoverage || !m_coverageIssues->count()) return;
    QScopedValueRollback<bool> changing(m_changingCoverage,true);
    m_coverageIssues->clear();
}
void NetlistBrowser::runCopperAnalysis() {
    if (m_analyzing || m_loadingGeneration || !m_rowsReady || !m_board || (!m_active && !m_identifying)) return;
    // Qt 的插入前通知早于行真正落入模型。等待本次插入返回，再清旧行并启动后继分析。
    if (m_changingCoverage) {
        ++m_copperGeneration;
        m_restartCopper=true;
        return;
    }
    const auto board=m_board;
    const auto network=m_active;
    const auto generation=++m_copperGeneration;
    m_analyzing=true;
    m_ownership.reset();updateIdentification();
    if (generation!=m_copperGeneration) {
        m_analyzing=false;ensureIdentification();return;
    }
    m_networkStart=-1;
    m_copperReport=QStringLiteral("正在后台执行受限铜层几何分析……不是完整 DRC。\n");
    clearCoverage();
    m_copper->setEnabled(false);
    if (generation==m_copperGeneration) updateStatus();
    if (generation==m_copperGeneration) showCurrent(!m_identifying);
    // 刷新高亮等同步通知可以关板或切换来源，不能让旧命令转而分析后继快照。
    if (generation!=m_copperGeneration) {
        m_analyzing=false;
        m_copper->setEnabled(m_board && m_active && !m_loadingGeneration);
        ensureIdentification();
        return;
    }
    auto* watcher=new QFutureWatcher<CopperSnapshot>(this);
    connect(watcher,&QFutureWatcher<CopperSnapshot>::finished,this,[this,watcher,generation,board,network] {
        const auto snapshot=watcher->result();watcher->deleteLater();m_analyzing=false;
        m_copper->setEnabled(m_board!=nullptr && m_active!=nullptr && !m_loadingGeneration);
        if (generation!=m_copperGeneration || board!=m_board || network!=m_active) { ensureIdentification();return; }
        const auto& report=snapshot.report;
        m_ownership=snapshot.ownership;
        updateIdentification();
        if (generation!=m_copperGeneration || board!=m_board || network!=m_active) return;
        m_networkStart=-1;
        m_copperReport=QStringLiteral("原板图输入 SHA-256：%1\n当前工作文档修订：%2\n网表摘要：%3\n\n")
            .arg(board->sha256).arg(board->workingRevision).arg(network ? network->sha256 : QStringLiteral("无来源"))+copperAnalysisText(report);
        m_coverageStatus->setText(QStringLiteral("未覆盖图元：%1 条诊断，列出 %2 条；双击或 Enter 定位，隐藏图层不会自动开启。")
            .arg(report.coverageIssueCount).arg(report.coverageIssues.size()));
        if (generation!=m_copperGeneration) return;
        for (const auto& issue:report.coverageIssues) {
            // 插入信号可同步清空列表；移交所有权后不再访问此项。
            auto* item=new QListWidgetItem(copperCoverageIssueText(issue));
            item->setToolTip(item->text());item->setData(Qt::UserRole,qlonglong(issue.primitive.index));
            item->setData(Qt::UserRole+1,static_cast<int>(issue.primitive.kind));
            if (issue.primitive.index<0) item->setFlags(item->flags()&~Qt::ItemIsSelectable);
            {
                QScopedValueRollback<bool> changing(m_changingCoverage,true);
                m_coverageIssues->addItem(item);
            }
            if (generation!=m_copperGeneration) {
                clearCoverage();
                if (std::exchange(m_restartCopper,false)) runCopperAnalysis();
                return;
            }
        }
        m_coverageBox->setVisible(!report.coverageIssues.isEmpty());
        if (generation!=m_copperGeneration) return;
        showCurrent(!m_identifying);
        if (generation!=m_copperGeneration) return;
        // 文本通知内的嵌套事件循环可能已经收回计算任务，但报告尚待写入。
        if (m_writingDetails) m_pendingCopperFinished=generation;
        else emit copperAnalysisFinished();
    });
    watcher->setFuture(QtConcurrent::run([board,network] {
        CopperSnapshot snapshot;
        snapshot.ownership=copperOwnership(*board,network ? *network : Netlist{}, {}, &snapshot.report);
        return snapshot;
    }));
}

void NetlistBrowser::rebuild(bool samePins) {
    const auto generation=++m_viewGeneration;
    m_networkStart=-1;
    ++m_copperGeneration;m_copperReport.clear();m_restartCopper=false;
    m_ownership.reset();
    const auto internal=m_board?m_board->embeddedNetlist:nullptr;
    if (!m_external) m_useExternal=false;
    if (!internal && m_external) m_useExternal=true;
    const auto active=m_useExternal?m_external:internal;
    // 在任何模型或高亮信号之前同步来源和映射，避免重入时将旧映射当作新板的结果。
    const bool reuseRows=m_rowsReady && samePins && active==m_active;
    m_rowsReady=false;
    const bool changed = active != m_active;
    if (!samePins || changed) {
        m_active=active;
        m_mapping=m_active?mapNetlist(*m_active,m_board.get()):NetlistMapping();
    }
    updateIdentification();
    if (generation!=m_viewGeneration) return;
    if (changed) emit activeNetlistChanged();
    if (generation!=m_viewGeneration) return;
    if (m_nodes->rowCount()) m_nodes->setNodes({});
    if (generation!=m_viewGeneration) return;
    clearCoverage();
    if (generation!=m_viewGeneration) return;
    emit padsHighlighted({});
    if (generation!=m_viewGeneration) return;
    {
        QSignalBlocker block(m_source);m_source->clear();
        if (internal) m_source->addItem(QStringLiteral("板内 NETDEF（不与外部自动合并）"),0);
        if (m_external) m_source->addItem(QStringLiteral("外部 NET（不与板内自动合并）"),1);
        if (m_source->count()==0) m_source->addItem(QStringLiteral("尚无网络来源"),-1);
        m_source->setCurrentIndex(qMax(0,m_source->findData(m_useExternal?1:0)));
    }
    if (generation!=m_viewGeneration) return;
    m_copper->setEnabled(m_board!=nullptr && m_active!=nullptr && !m_analyzing && !m_loadingGeneration);
    if (generation!=m_viewGeneration) return;
    {
        QSignalBlocker block(m_nets);
        if (reuseRows) {
            m_nets->setCurrentRow(-1);
        } else {
            m_nets->clear();
            if (generation!=m_viewGeneration) return;
            const auto rows=m_mapping.nets;
            for (const auto& net:rows) {
                auto* item=new QListWidgetItem(QStringLiteral("%1（%2 显式节点）").arg(net.name,QString::number(net.nodes.size())));
                item->setToolTip(QStringLiteral("网络：%1").arg(net.name));
                item->setData(Qt::UserRole,qsizetype(m_nets->count()));
                m_nets->addItem(item);
                if (generation!=m_viewGeneration) return;
            }
        }
    }
    if (generation!=m_viewGeneration) return;
    m_rowsReady=true;
    m_clear->setEnabled(m_external!=nullptr || m_loadingGeneration);
    if (m_search->text().isEmpty()) filter();
    else m_search->clear();
    m_open->setEnabled(!m_loadingGeneration);
    ensureIdentification();
}
void NetlistBrowser::filter() {
    if (!m_rowsReady) return;
    const auto query=m_search->text();
    QListWidgetItem* first=nullptr;
    m_matchCount=0;
    for (int i=0;i<m_nets->count();++i) {
        auto* item=m_nets->item(i);
        const bool match=m_mapping.nets.at(i).name.contains(query,Qt::CaseInsensitive);
        item->setHidden(!match);
        if (match) {
            ++m_matchCount;
            if (!first) first=item;
        }
    }
    updateStatus();
    if (!first && !m_nets->currentItem()) showCurrent();
    else if (!m_nets->currentItem() || m_nets->currentItem()->isHidden()) m_nets->setCurrentItem(first);
}
void NetlistBrowser::updateStatus() {
    // 筛选旧来源也会刷新文字；只有当前代读取可占用状态提示。
    if (m_loadingGeneration == m_generation) {
        m_status->setText(QStringLiteral("正在后台读取网表；移除外部网表可放弃结果。"));
        return;
    }
    const auto count=m_matchCount;
    QString text;
    if (m_active) text=QStringLiteral("%1：%2\n网络匹配 %3 / %4；唯一映射 %5，缺失 %6，歧义 %7，冲突节点 %8。\n仅引脚归属映射，不是铜线连通性检查。")
        .arg(m_active->embedded?QStringLiteral("内嵌 NETDEF"):QStringLiteral("外部 NET"),m_active->filePath,
             QString::number(count),QString::number(m_mapping.nets.size()),QString::number(m_mapping.resolved),
             QString::number(m_mapping.missing),QString::number(m_mapping.ambiguous),QString::number(m_mapping.conflicting));
    else text=QStringLiteral("尚无网表。可打开外部 NET；载入含 NETDEF 的板图后自动查看内嵌网络。");
    if (!m_board && m_active) text.prepend(QStringLiteral("未载入板图：仅查看声明，未执行焊盘映射。\n"));
    if (!m_error.isEmpty()) text.prepend(QStringLiteral("载入失败：%1\n").arg(m_error));
    if (!m_notice.isEmpty()) {
        auto notice=m_notice;
        if (m_error.isEmpty() && m_active && m_copperReport.isEmpty())
            notice+=QStringLiteral("旧铜层结论已清除，请重新分析。");
        text.prepend(notice+QLatin1Char('\n'));
    }
    m_status->setText(text);
}
void NetlistBrowser::showCurrent(bool highlight) {
    if (!m_rowsReady) return;
    const auto generation=++m_viewGeneration;
    const auto selection=m_selectionGeneration;
    const auto current=[&] { return generation==m_viewGeneration && (!m_identifying || selection==m_selectionGeneration); };
    if (highlight) emit padsHighlighted({});
    if (!current()) return;
    QString nodesText;
    auto* item=m_nets->currentItem();
    if (m_active && item && !item->isHidden()) {
        const auto index=item->data(Qt::UserRole).toLongLong();
        const auto& net=m_mapping.nets.at(index);
        const auto pads=net.uniquePads;
        nodesText=QStringLiteral("网络：%1\n源行：%2\n\n").arg(net.name,QString::number(m_active->nets[index].sourceLine));
        if (!m_active->nets[index].metadata.isEmpty()) nodesText+=QStringLiteral("附加元数据 %1 字节已保留但未解释。\n").arg(m_active->nets[index].metadata.size());
        m_nodes->setNodes(net.nodes);
        nodesText+=QStringLiteral("激活唯一匹配节点可居中查看，隐藏图层不会自动开启；高亮只标识焊盘，不绘制代表实际布线的连线。\n\n");
        if (!current()) return;
        if (highlight) emit padsHighlighted(pads);
    } else {
        m_nodes->setNodes({});
    }
    if (current()) updateDetails(std::move(nodesText));
}
void NetlistBrowser::updateDetails(QString nodesText) {
    // 文档通知可同步换板、清源或选网。一次写入返回后仅发布最后一次请求。
    m_pendingDetails=std::move(nodesText);
    if (m_writingDetails) return;
    m_writingDetails=true;
    while (m_pendingDetails) {
        const auto current=std::move(*m_pendingDetails);
        m_pendingDetails.reset();
        if (m_networkStart<0) {
            QString details;
            if (!m_copperReport.isEmpty()) details=m_copperReport+QStringLiteral("\n\n网表映射信息：\n");
            m_networkStart=details.size();
            details+=current;
            details+=QStringLiteral("只读引脚归属映射；未计算铜线实际连通、短路或 DRC。\n"
                "网络名、元件标号和引脚名精确区分大小写匹配；不拆分含多个连字符的标识，冲突/歧义节点不自动高亮。\n");
            if (m_active) {
                details+=QStringLiteral("\n来源摘要：%1\n声明元件：%2\n").arg(m_active->sha256).arg(m_active->components.size());
                for (const auto& warning:m_active->warnings) details+=warning+QLatin1Char('\n');
                for (const auto& issue:m_mapping.diagnostics) details+=issue+QLatin1Char('\n');
            }
            m_details->setPlainText(details);
        } else {
            // 同一报告内只替换当前网络段，不重排全板报告和映射诊断。
            QTextCursor cursor(m_details->document());
            cursor.setPosition(m_networkStart);
            cursor.setPosition(m_networkStart+m_networkLength,QTextCursor::KeepAnchor);
            if (current.isEmpty()) cursor.removeSelectedText();
            else cursor.insertText(current);
            m_details->moveCursor(QTextCursor::Start);
        }
        m_networkLength=current.size();
    }
    m_writingDetails=false;
    if (std::exchange(m_pendingCopperFinished,std::nullopt)==m_copperGeneration)
        emit copperAnalysisFinished();
}
}

#include "application/BoardAutomation.h"
#include "ui/MainWindow.h"
#include "ui/BoardCanvas.h"
#include "ui/LibraryBrowser.h"
#include "ui/NetlistBrowser.h"
#include "geometry/CopperConnectivity.h"
#include <QDockWidget>
#include <QPlainTextEdit>
#include <QAction>
#include <QFutureWatcher>
#include <QLineF>
#include <QtConcurrent/QtConcurrentRun>
#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QStatusBar>
#include <QVBoxLayout>

namespace pt {
void MainWindow::cancelPadPair() {
    if (!m_padPairContext) return;
    ++m_padPairGeneration;
    m_padPairContext.reset(); m_padPairReady=false;
    m_padPairController={};
    m_routePreview={};
    if (m_routePreviewStart) m_routePreviewStart->setEnabled(false);
    m_canvas->setProperty("routePreviewLength",0.0);
    m_canvas->setProperty("routePreviewRejected",false);
    m_canvas->setProperty("routeRulesPassed",false);
    m_canvas->setProperty("routeRuleViolations",0);
    m_canvas->setProperty("routeRuleUnknown",0);
    m_canvas->setProperty("routeCommitAllowed",false);
    m_canvas->setProperty("padPairFirst",-1);
    m_canvas->setProperty("padPairSecond",-1);
    m_canvas->setProperty("padPairTargets",0);
    m_canvas->setProperty("padPairRemaining",0);
    m_canvas->setProperty("padPairRejected",false);
    m_canvas->setPadPairPreview({});
    m_canvas->setNetPads({});
    if (m_padPairText) m_padPairText->setPlainText(QStringLiteral("两盘候选已作废，没有待提交走线。请重新进入。"));
    updateEditingActions();
}
bool MainWindow::padPairHistoryAvailable(const std::shared_ptr<const Netlist>& network) const {
    // 仅为当前匹配NET的可验证记录历史开放下一对；其它脏编辑状态仍只读。
    return network && m_editSession.componentNetworkMatches(network.get())
        && (!m_editSession.dirty() || (m_editSession.hasRecordEdits() && m_editSession.canEditRecords(m_editSession.revision())));
}
bool MainWindow::padPairCurrent() const {
    if (!m_padPairContext) return false;
    const auto& c=*m_padPairContext;
    return c.generation==m_padPairGeneration && c.networkGeneration==m_networkGeneration
        && isCurrent(c.state) && !m_loading && !m_confirmingDiscard && !m_netlistBrowser->readingNetlist()
        && padPairHistoryAvailable(c.network) && m_canvas->document()==c.state.document.get()
        && m_netlistBrowser->activeFor(c.state.document.get())==c.network && !m_libraryBrowser->isActiveWindow()
        && m_canvas->layerVisible(11);
}
void MainWindow::beginPadPair() {
    cancelPadPair();
    const auto state=fileState();
    const auto network=m_netlistBrowser->activeFor(state.document.get());
    if (!state.document || !padPairHistoryAvailable(network)) return;
    const auto connection=m_canvas->hasConnection() ? m_canvas->netPads() : QList<qsizetype>{};
    const auto generation=++m_padPairGeneration;
    const auto networkGeneration=m_networkGeneration;
    // 先明确只读边界；菜单及确认框的激活事件完成后，才建立可失焦取消的画布会话。
    QDialog entry(this);
    entry.setObjectName("padPairEntry");entry.setWindowTitle(QStringLiteral("同网两端 · 确认前只读"));
    auto* layout=new QVBoxLayout(&entry);
    auto* note=new QLabel(QStringLiteral("本版选择同网不同铜组元件引脚，或唯一自由信号线端与引脚。\n选择和试走不新增走线或过孔；仅整条明确确认才写入工作副本。\n开始后请在画布点铜面或线端；Esc、失焦及上下文变化作废。"),&entry);
    note->setWordWrap(true);layout->addWidget(note);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&entry);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("开始只读手选"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);layout->addWidget(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&entry,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&entry,&QDialog::reject);
    connect(m_canvas,&BoardCanvas::trackPlacementContextChanged,&entry,&QDialog::reject);
    connect(m_netlistBrowser,&NetlistBrowser::sourceContextChanging,&entry,&QDialog::reject);
    connect(m_netlistBrowser,&NetlistBrowser::activeNetlistChanged,&entry,&QDialog::reject);
    const auto current=[&] {
        return generation==m_padPairGeneration && isCurrent(state) && !m_loading && !m_confirmingDiscard
            && networkGeneration==m_networkGeneration && network==m_netlistBrowser->activeFor(state.document.get())
            && !m_netlistBrowser->readingNetlist() && !m_libraryBrowser->isActiveWindow();
    };
    connect(this,&MainWindow::editingContextRefreshed,&entry,[&] { if (!current()) entry.reject(); });
    if (entry.exec()!=QDialog::Accepted || !current()) return;
    m_padPairReady=false;
    if (!m_padPairDock) {
        m_padPairDock=new QDockWidget(QStringLiteral("两盘／折线 · 确认前不写入"),this);
        m_padPairDock->setObjectName("padPairDock");
        m_padPairText=new QPlainTextEdit(m_padPairDock);
        m_padPairText->setObjectName("padPairText");m_padPairText->setReadOnly(true);
        auto* routeLayout=new QVBoxLayout;
        m_routePreviewStart=new QPushButton(QStringLiteral("开始手工折线试走（未写入）"),m_padPairDock);
        m_routePreviewStart->setObjectName("routePreviewStart");m_routePreviewStart->setFocusPolicy(Qt::NoFocus);
        routeLayout->addWidget(m_padPairText);routeLayout->addWidget(m_routePreviewStart);
        auto* body=new QWidget(m_padPairDock);body->setLayout(routeLayout);m_padPairDock->setWidget(body);
        connect(m_routePreviewStart,&QPushButton::clicked,this,[this] { executeCommand("netlist.pair.preview"); });
        addDockWidget(Qt::RightDockWidgetArea,m_padPairDock);
        tabifyDockWidget(m_selectionDock,m_padPairDock);
        connect(m_padPairDock,&QDockWidget::visibilityChanged,this,[this](bool visible) {
            if (!visible) cancelPadPair();
        });
    }
    if (m_routePreviewStart) m_routePreviewStart->setEnabled(false);
    m_padPairDock->show(); m_padPairDock->raise();
    m_canvas->setFocus(Qt::ShortcutFocusReason);
    if (generation!=m_padPairGeneration || !isCurrent(state) || m_loading || m_confirmingDiscard
        || networkGeneration!=m_networkGeneration || network!=m_netlistBrowser->activeFor(state.document.get())) return;
    // 停靠区建立和焦点转交完成后才安装候选，避免把入口自身的布局失焦当成用户取消。
    m_padPairContext=PadPairContext{state,network,networkGeneration,m_keyContextGeneration,generation};
    if (!padPairCurrent()) { cancelPadPair(); return; }
    m_padPairText->setPlainText(QStringLiteral("正在核验严格铜归属；未确定时不能选择端点。"));
    if (!padPairCurrent()) { cancelPadPair(); return; }
    // 等待期间也安装只读模式，防止普通点选、失焦或旧任务回调悄悄复活候选。
    m_canvas->setNetPads({});
    m_canvas->setPadPairPreview(BoardCanvas::PadPairPreview{{},{},{},QStringLiteral("正在核验严格铜归属 · Esc 取消")});
    updateEditingActions();
    if (!padPairCurrent()) return;
    auto* watcher=new QFutureWatcher<PadPairController>(this);
    connect(watcher,&QFutureWatcher<PadPairController>::finished,this,[this,watcher,generation,connection] {
        auto result=watcher->result(); watcher->deleteLater();
        if (!m_padPairContext || m_padPairContext->generation!=generation) return;
        if (!padPairCurrent()) { cancelPadPair(); return; }
        m_padPairController=std::move(result);
        if (!m_padPairController.error().isEmpty()) {
            const auto error=m_padPairController.error();
            cancelPadPair();
            if (!m_padPairContext && generation+1==m_padPairGeneration) m_padPairText->setPlainText(error);
            return;
        }
        m_padPairReady=true;
        QSet<int> visible;
        for (int l:{1,6,13}) if (m_canvas->layerVisible(l)) visible.insert(l);
        QString rejection;
        if (connection.size()==2) {
            rejection=m_padPairController.select(connection.first(),visible);
            if (rejection.isEmpty()) rejection=m_padPairController.select(connection.last(),visible);
            // 高亮连接若不适用于严格接入，不保留半个旧候选。
            if (!rejection.isEmpty()) {
                m_padPairController=BoardAutomation(m_editSession,m_padPairContext->network).manualPair();
            }
        }
        syncPadPair({},rejection);
    });
    watcher->setFuture(QtConcurrent::run([source=BoardAutomation(m_editSession,network)] { return source.manualPair(); }));
}
void MainWindow::syncPadPair(std::optional<QPointF> hover,const QString& rejection) {
    if (!padPairCurrent() || !m_padPairReady) { if (m_padPairContext) cancelPadPair(); return; }
    const auto generation=m_padPairContext->generation;
    QSet<int> visible;
    for (int l:{1,6,13}) if (m_canvas->layerVisible(l)) visible.insert(l);
    const auto first=m_padPairController.first(),second=m_padPairController.second();
    BoardCanvas::PadPairPreview preview;
    if (first>=0) preview.start=m_padPairController.firstPoint();
    preview.end=second>=0 ? std::optional<QPointF>(m_padPairController.secondPoint()) : hover;
    preview.targets=m_padPairController.targets(visible);
    preview.rejected=!rejection.isEmpty();
    preview.notice=QStringLiteral("同网两盘 · 只读飞线（不是物理走线）\n%1\n可见同网不同组目标 %2 个 · Esc／失焦作废")
        .arg(rejection.isEmpty() ? second>=0 ? QStringLiteral("端点已选定；空格或右侧“开始手工折线试走”；没有新增铜线。")
            : first>=0 ? QStringLiteral("移动鼠标跟随，左击青色目标铜面。") : QStringLiteral("左击起始元件引脚铜面或唯一自由线端。") : rejection)
        .arg(preview.targets.size());
    m_canvas->setProperty("padPairFirst",int(first));
    m_canvas->setProperty("padPairSecond",int(second));
    m_canvas->setProperty("padPairTargets",preview.targets.size());
    m_canvas->setProperty("padPairRemaining",m_padPairController.remaining());
    m_canvas->setProperty("padPairRejected",preview.rejected);
    m_canvas->setPadPairPreview(std::move(preview));
    if (m_routePreviewStart) m_routePreviewStart->setEnabled(second>=0 && !m_routePreview.active());
    m_padPairText->setPlainText((rejection.isEmpty() ? QString() : rejection+'\n')+m_padPairController.description());
    if (!m_padPairContext || m_padPairContext->generation!=generation || !padPairCurrent()) return;
}
void MainWindow::padPairPoint(QPointF point,bool confirm) {
    if (!padPairCurrent()) { cancelPadPair(); return; }
    if (!m_padPairReady) return;
    if (m_routePreview.active()) {
        if (confirm) {
            const auto scale=QLineF(m_canvas->boardToScreen({0,0}),m_canvas->boardToScreen({1,0})).length();
            const auto snapped=m_routePreview.snapped(point,10.0/qMax(0.001,scale));
            const auto reason=m_routePreview.append(snapped);
            syncRoutePreview(reason.isEmpty() ? std::optional<QPointF>() : std::optional<QPointF>(point),reason);return;
        }
        syncRoutePreview(point);return;
    }
    if (m_padPairController.second()>=0) return;
    QSet<int> visible;
    for (int l:{1,6,13}) if (m_canvas->layerVisible(l)) visible.insert(l);
    const auto reason=m_padPairController.pick(point,visible,confirm);
    syncPadPair(point,reason);
}
void MainWindow::beginRoutePreview() {
    if (!padPairCurrent() || !m_padPairReady || m_padPairController.second()<0 || m_routePreview.active()) return;
    m_routePreview=RoutePreviewController::prepare(m_padPairController);
    if (!m_routePreview.active()) { syncPadPair({},m_routePreview.error());return; }
    syncRoutePreview();
    m_canvas->setFocus(Qt::ShortcutFocusReason);
}
void MainWindow::commitRoutePreview() {
    if (!padPairCurrent() || !m_routePreview.active() || !m_routePreview.candidate().completed) return;
    const auto candidate=m_routePreview.candidate();
    const auto rules=m_routePreview.rules();
    const auto context=*m_padPairContext;
    const auto plan=BoardAutomation(m_editSession,context.network).manualRoute(candidate,rules);
    if (!plan.preview()) { syncRoutePreview({},plan.report());return; }
    // 先安装失效守卫再消费画布候选；同步通知中的重入或层切换也不能被吸收到新授权。
    const auto generation=m_padPairGeneration+1;
    QDialog dialog(this);dialog.setObjectName("manualRouteConfirm");
    dialog.setWindowTitle(QStringLiteral("确认整条手工布线 · 默认取消"));
    auto* layout=new QVBoxLayout(&dialog);
    auto* note=new QLabel(plan.report()+QStringLiteral("\nEnter默认取消；只有明确点击“整条提交”才会写入工作副本。"),&dialog);
    note->setWordWrap(true);layout->addWidget(note);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    auto* ok=buttons->button(QDialogButtonBox::Ok);ok->setText(QStringLiteral("整条提交"));ok->setAutoDefault(false);ok->setDefault(false);
    auto* cancel=buttons->button(QDialogButtonBox::Cancel);cancel->setText(QStringLiteral("取消（默认）"));cancel->setDefault(true);cancel->setFocus();
    layout->addWidget(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    bool invalidated=false;
    const auto current=[&] {
        return !invalidated && generation==m_padPairGeneration && isCurrent(context.state) && !m_loading && !m_confirmingDiscard
            && context.networkGeneration==m_networkGeneration && m_canvas->document()==context.state.document.get()
            && !m_netlistBrowser->readingNetlist() && m_netlistBrowser->activeFor(context.state.document.get())==context.network
            && m_canvas->layerVisible(candidate.layer) && m_canvas->layerVisible(11) && !m_libraryBrowser->isActiveWindow();
    };
    const auto invalidate=[&] { invalidated=true;dialog.reject(); };
    connect(m_canvas,&BoardCanvas::trackPlacementContextChanged,&dialog,invalidate);
    connect(m_netlistBrowser,&NetlistBrowser::sourceContextChanging,&dialog,invalidate);
    connect(m_netlistBrowser,&NetlistBrowser::activeNetlistChanged,&dialog,invalidate);
    connect(this,&MainWindow::editingContextRefreshed,&dialog,[&] { if (!current()) dialog.reject(); });
    cancelPadPair();
    if (!current() || dialog.exec()!=QDialog::Accepted || !current()) return;
    QString error;
    if (!plan.apply(m_editSession,context.network,&error)) { statusBar()->showMessage(error,15000);return; }
    publishWorkingDocument(QStringLiteral("整条12 mil同层手工布线已提交一次，可撤销／重做；非完整DRC或生产放行。"));
}
void MainWindow::backRoutePreview() {
    if (!padPairCurrent() || !m_routePreview.active()) return;
    if (!m_routePreview.back()) { syncRoutePreview({},QStringLiteral("起点不可退；Esc取消本次候选。"));return; }
    syncRoutePreview();
}
void MainWindow::syncRoutePreview(std::optional<QPointF> hover,const QString& rejection) {
    if (!padPairCurrent() || !m_routePreview.active()) { if (m_padPairContext) cancelPadPair();return; }
    const auto& candidate=m_routePreview.candidate();
    if (candidate.completed) hover.reset();
    BoardCanvas::PadPairPreview preview;
    preview.start=candidate.vertices.first();preview.end=hover;
    preview.targets={candidate.first,candidate.second};preview.route=candidate.vertices;
    preview.routing=true;preview.completed=candidate.completed;preview.rejected=!rejection.isEmpty();
    const auto endpoint=m_routePreview.target();
    QString reason=rejection;
    if (hover && !candidate.completed) {
        const auto scale=QLineF(m_canvas->boardToScreen({0,0}),m_canvas->boardToScreen({1,0})).length();
        const double radius=10.0/qMax(0.001,scale);
        auto snapped=m_routePreview.snapped(*hover,radius);
        const auto error=m_routePreview.validate(snapped);
        preview.end=snapped;preview.rejected=!error.isEmpty();
        if (reason.isEmpty()) reason=error;
    }
    const auto feedback=m_routePreview.feedback(hover ? preview.end : std::optional<QPointF>{});
    preview.ruleFailed=!feedback.passed();
    for (const auto& finding:feedback.findings) if (finding.bounds.isValid())
        preview.obstacles.append({finding.layer,finding.bounds});
    const QString state=candidate.completed ? QStringLiteral("几何完成／抵达 · 未写入；Enter或N → Q确认整条（默认取消）") : QStringLiteral("折线预览 · 未写入 · 左击添加，Backspace退点，Esc取消");
    preview.notice=QStringLiteral("手工折线试走 · %1\n网络 %2 · 层 %3 · 当前线宽 %8 mil\n当前段 %4 mil · 累计 %5 mil\n目标中心 (%6, %7) mil · 必须精确落点\n检查整段、端帽／拐角；隐藏层铜不因隐藏而豁免")
        .arg(state,candidate.network->nets[candidate.net].name).arg(candidate.layer)
        .arg(hover ? QLineF(candidate.vertices.last(),*preview.end).length() : 0,0,'f',2)
        .arg(m_routePreview.length()+(hover ? QLineF(candidate.vertices.last(),*preview.end).length() : 0),0,'f',2)
        .arg(endpoint.x(),0,'f',2).arg(endpoint.y(),0,'f',2).arg(candidate.width);
    if (candidate.firstEndpoint || candidate.secondEndpoint) preview.notice+='\n'+m_padPairController.description();
    const auto& rules=m_routePreview.rules();
    preview.notice+=QStringLiteral("\n规则：最小线宽 %1 · 板边 %2 · 线线 %3／线盘 %4／线孔 %5 mil\n%6")
        .arg(rules.width).arg(rules.edge).arg(rules.clearance.minimum(CopperKind::Track,CopperKind::Track))
        .arg(rules.clearance.minimum(CopperKind::Track,CopperKind::Pad)).arg(rules.clearance.minimum(CopperKind::Track,CopperKind::Via))
        .arg(feedback.text());
    if (!reason.isEmpty()) preview.notice+=QStringLiteral("\n几何拒绝：")+reason;
    m_canvas->setProperty("routeRulesPassed",feedback.passed() && reason.isEmpty());
    m_canvas->setProperty("routeRuleViolations",int(feedback.violations));
    m_canvas->setProperty("routeRuleUnknown",int(feedback.unknown));
    m_canvas->setProperty("routeCommitAllowed",candidate.completed && feedback.passed() && reason.isEmpty());
    const auto notice=preview.notice;
    m_canvas->setProperty("routePreviewLength",m_routePreview.length()+(hover ? QLineF(candidate.vertices.last(),*preview.end).length() : 0));
    m_canvas->setProperty("routePreviewRejected",preview.rejected);
    m_canvas->setPadPairPreview(std::move(preview));
    if (m_routePreviewStart) m_routePreviewStart->setEnabled(false);
    m_padPairText->setPlainText(notice+QStringLiteral("\n25 mil主轴网格；水平／垂直／45°约束；目标10像素优先吸附。\n完成后：画布Enter或网络菜单“确认整条手工布线(Q)”；默认取消，确认前不写入。"));
    updateEditingActions();
}

void MainWindow::highlightConnection() {
    const auto before=fileState();
    const auto board=before.document;
    const auto network=m_netlistBrowser->activeFor(board.get());
    const auto current=[&] {
        return board && network && !m_loading && !m_confirmingDiscard && isCurrent(before)
            && !m_libraryBrowser->isActiveWindow() && m_canvas->document()==board.get()
            && m_netlistBrowser->activeFor(board.get())==network;
    };
    if (!current()) return;
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("connectionDialog"));
    dialog.setWindowTitle(QStringLiteral("高亮单条待布连接 · 非物理走线"));
    dialog.resize(620,410);
    auto* layout=new QVBoxLayout(&dialog);
    auto* search=new QLineEdit(&dialog);
    search->setObjectName(QStringLiteral("connectionSearch"));
    search->setPlaceholderText(QStringLiteral("筛选网络名、位号或引脚"));
    layout->addWidget(search);
    auto* edges=new QListWidget(&dialog);
    edges->setObjectName(QStringLiteral("connectionList"));
    layout->addWidget(edges);
    auto* info=new QLabel(QStringLiteral("正在分析铜连接…"),&dialog);
    info->setObjectName(QStringLiteral("connectionInfo"));
    info->setWordWrap(true);
    layout->addWidget(info);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    auto* ok=buttons->button(QDialogButtonBox::Ok);
    ok->setObjectName(QStringLiteral("connectionApply"));
    ok->setText(QStringLiteral("居中并高亮两端"));
    ok->setEnabled(false);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    layout->addWidget(buttons);
    QFutureWatcher<AirwirePlan> watcher;
    AirwirePlan plan;
    const auto visible=[&](const Airwire& edge) {
        return m_canvas->layerVisible(board->pads[edge.a].layer) && m_canvas->layerVisible(board->pads[edge.b].layer);
    };
    const auto label=[&](qsizetype index) {
        const auto& pad=board->pads[index];
        return board->components[pad.source.component].designator+'-'+pad.name;
    };
    const auto refresh=[&] {
        if (!current()) { dialog.reject(); return; }
        edges->clear(); ok->setEnabled(false);
        if (!plan.error.isEmpty()) { info->setText(plan.error); return; }
        const auto filter=search->text().trimmed();
        int count=0;
        for (qsizetype i=0; i<plan.edges.size(); ++i) {
            const auto& edge=plan.edges[i];
            if (!visible(edge)) continue;
            const auto title=network->nets[edge.net].name+QStringLiteral(" · ")+label(edge.a)+QStringLiteral(" ↔ ")+label(edge.b);
            if (!title.contains(filter,Qt::CaseInsensitive) || ++count>500) continue;
            const auto length=QLineF(board->pads[edge.a].center,board->pads[edge.b].center).length();
            auto* item=new QListWidgetItem(title+QStringLiteral(" · %1 mil").arg(length,0,'f',2),edges);
            item->setData(Qt::UserRole,i);
        }
        info->setText(QStringLiteral("待布 %1 条，可见匹配 %2 条（最多列 500 条），跳过 %3 个未判定或冲突网络。仅为端点间飞线，不是布线或 DRC 结论。")
            .arg(plan.edges.size()).arg(count).arg(plan.skipped));
        edges->setCurrentRow(0);
        ok->setEnabled(edges->currentRow()>=0);
    };
    connect(m_netlistBrowser,&NetlistBrowser::activeNetlistChanged,&dialog,&QDialog::reject);
    connect(m_canvas,&BoardCanvas::trackPlacementContextChanged,&dialog,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(edges,&QListWidget::itemActivated,&dialog,&QDialog::accept);
    connect(&watcher,&QFutureWatcher<AirwirePlan>::finished,&dialog,[&] {
        plan=watcher.result();
        refresh();
        connect(search,&QLineEdit::textChanged,&dialog,refresh);
    });
    watcher.setFuture(QtConcurrent::run([board,network] { return planAirwires(*board,*network); }));
    if (dialog.exec()!=QDialog::Accepted || !current() || !edges->currentItem()) return;
    const auto row=edges->currentItem()->data(Qt::UserRole).toLongLong();
    if (row<0 || row>=plan.edges.size()) return;
    const auto edge=plan.edges[row];
    if (!visible(edge)) return;
    m_netlistBrowser->clearHighlight();
    if (!current() || !visible(edge)) return;
    m_canvas->centerOn((board->pads[edge.a].center+board->pads[edge.b].center)/2);
    if (!current() || !visible(edge)) return;
    m_canvas->setConnection(edge.a,edge.b);
    statusBar()->showMessage(QStringLiteral("待布连接：")+edges->currentItem()->text()+QStringLiteral(" · 橙色虚线不是走线。"),15000);
    m_canvas->setFocus(Qt::ShortcutFocusReason);
}

void MainWindow::findNetTarget(bool jump) {
    const auto before = fileState();
    const auto network = m_netlistBrowser->activeFor(before.document.get());
    const auto current = [&] {
        return before.document && network && isCurrent(before) && !m_loading && !m_confirmingDiscard
            && !m_libraryBrowser->isActiveWindow() && m_canvas->document() == before.document.get()
            && network == m_netlistBrowser->activeFor(before.document.get());
    };
    if (!current()) return;
    const auto mapping = m_netlistBrowser->mapping();
    QDialog dialog(this);
    dialog.setWindowTitle(jump ? QStringLiteral("按网络引脚跳转") : QStringLiteral("高亮网络焊盘"));
    dialog.setObjectName(QStringLiteral("netTargetDialog"));
    dialog.resize(540,420);
    auto* layout = new QVBoxLayout(&dialog);
    auto* filter = new QLineEdit(&dialog);
    filter->setObjectName(QStringLiteral("netTargetSearch"));
    filter->setPlaceholderText(jump ? QStringLiteral("输入网名或完整引脚名的片段") : QStringLiteral("输入网络名称片段"));
    filter->setClearButtonEnabled(true);
    layout->addWidget(filter);
    auto* targets = new QListWidget(&dialog);
    targets->setObjectName(QStringLiteral("netTargetList"));
    layout->addWidget(targets);
    auto* note = new QLabel(&dialog);
    note->setWordWrap(true);
    layout->addWidget(note);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    auto* ok = buttons->button(QDialogButtonBox::Ok);
    ok->setText(jump ? QStringLiteral("居中并高亮") : QStringLiteral("高亮焊盘"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    layout->addWidget(buttons);
    const auto redraw = [&] {
        targets->clear();
        const auto query = filter->text().trimmed();
        int matches = 0;
        for (qsizetype index = 0; index < mapping.nets.size(); ++index) {
            const auto& n = mapping.nets.at(index);
            const bool nameMatches = n.name.contains(query,Qt::CaseInsensitive);
            if (!jump && !nameMatches) continue;
            int count = 0;
            for (const auto pad : n.uniquePads) {
                const auto& pin = before.document->pads.at(pad);
                if (!m_canvas->layerVisible(pin.layer)) continue;
                ++count;
                if (!jump) continue;
                const auto id = before.document->components.at(pin.source.component).designator + '-' + pin.name;
                if (!nameMatches && !id.contains(query,Qt::CaseInsensitive)) continue;
                if (++matches > 500) continue;
                auto* item = new QListWidgetItem(QStringLiteral("%1 · %2 · (%3, %4) mil")
                    .arg(n.name,id,QString::number(pin.center.x(),'f',0),QString::number(pin.center.y(),'f',0)),targets);
                item->setData(Qt::UserRole,index);
                item->setData(Qt::UserRole+1,pad);
            }
            if (!jump && count && ++matches <= 500) {
                auto* item = new QListWidgetItem(QStringLiteral("%1 · %2 个可见引脚").arg(n.name,QString::number(count)),targets);
                item->setData(Qt::UserRole,index);
            }
        }
        note->setText(QStringLiteral("匹配 %1 项（最多列 500 项）。仅列可见且唯一映射的引脚，不判断铜连通。").arg(matches));
        targets->setCurrentRow(0);
        ok->setEnabled(targets->currentRow() >= 0);
    };
    connect(filter,&QLineEdit::textChanged,&dialog,redraw);
    connect(m_netlistBrowser,&NetlistBrowser::activeNetlistChanged,&dialog,&QDialog::reject);
    connect(m_canvas,&BoardCanvas::trackPlacementContextChanged,&dialog,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(targets,&QListWidget::itemActivated,&dialog,&QDialog::accept);
    redraw();
    if (!current() || dialog.exec() != QDialog::Accepted || !current() || !targets->currentItem()) return;
    const auto index = targets->currentItem()->data(Qt::UserRole).toLongLong();
    const auto pin = targets->currentItem()->data(Qt::UserRole+1).toLongLong();
    if (index < 0 || index >= mapping.nets.size()) return;
    const auto& target = mapping.nets.at(index);
    if (jump && (!target.uniquePads.contains(pin) || !m_canvas->layerVisible(before.document->pads.at(pin).layer))) return;
    auto* search = m_netlistBrowser->findChild<QLineEdit*>(QStringLiteral("netlistSearch"));
    auto* list = m_netlistBrowser->findChild<QListWidget*>(QStringLiteral("netlistNets"));
    search->clear();
    if (!current() || list->count() != mapping.nets.size()) return;
    list->setCurrentRow(int(index));
    if (!current() || list->currentRow() != index) return;
    if (jump && (!m_canvas->layerVisible(before.document->pads.at(pin).layer) || !m_canvas->focusPad(pin))) return;
    if (!current() || list->currentRow() != index) return;
    m_canvas->setNetPads(target.uniquePads);
    statusBar()->showMessage(QStringLiteral("网络 %1 · 唯一映射焊盘 %2 个，隐藏层不显示。").arg(target.name,QString::number(target.uniquePads.size())),10000);
    m_canvas->setFocus(Qt::ShortcutFocusReason);
}
}

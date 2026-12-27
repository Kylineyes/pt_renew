#include "ui/StudioDialog.h"
#include "application/StudioPlacement.h"
#include "geometry/StudioRouter.h"
#include "ui/BoardCanvas.h"
#include "ui/NetlistBrowser.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QtConcurrent/QtConcurrentRun>

namespace pt {
void StudioDialog::optimizeRoutes() {
    const auto board=m_netBoard;
    const auto net=m_network->activeFor(board.get());
    if (!board || !net || net->nets.isEmpty()) { m_status->setText(QStringLiteral("请先载入项目网表。")); return; }
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("finishDialog"));
    dialog.setWindowTitle(QStringLiteral("布后分轮优化 · 仅处理已接通网络"));
    auto* form=new QFormLayout(&dialog);
    auto* target=new QComboBox(&dialog);
    target->setObjectName(QStringLiteral("finishNet"));
    target->addItem(QStringLiteral("全部网络"));
    for (const auto& n : net->nets) target->addItem(n.name);
    target->setCurrentIndex(m_network->findChild<QListWidget*>("netlistNets")->currentRow()+1);
    form->addRow(QStringLiteral("范围"),target);
    auto* grid=new QGridLayout;
    const auto ordered=finishPasses();
    QList<QCheckBox*> choices;
    for (int i=0;i<ordered.size();++i) {
        auto* box=new QCheckBox(finishPassName(ordered[i]),&dialog);
        box->setObjectName(QStringLiteral("finishPass%1").arg(i));
        choices.append(box);
        grid->addWidget(box,i/3,i%3);
    }
    form->addRow(grid);
    auto* radius=new QSpinBox(&dialog);
    radius->setRange(1,50000); radius->setValue(50); radius->setObjectName(QStringLiteral("finishRadius"));
    form->addRow(QStringLiteral("圆角半径 (mil)"),radius);
    form->addRow(new QLabel(QStringLiteral("会改变路径或拓扑。不要用于刻意保留的并联、测试支路、调长线或散热孔。\n无候选或不适用的轮次记 0 次。内平面定义需重新核对。"),&dialog));
    auto* canvas=new BoardCanvas(&dialog);
    canvas->setMinimumSize(620,255); canvas->setDocument(board); form->addRow(canvas);
    auto* report=new QListWidget(&dialog);
    report->setObjectName(QStringLiteral("finishReport")); report->setMaximumHeight(145); form->addRow(report);
    auto* note=new QLabel(&dialog);
    note->setObjectName(QStringLiteral("finishStatus")); note->setWordWrap(true); note->setTextFormat(Qt::PlainText); form->addRow(note);
    auto* actions=new QHBoxLayout;
    auto* run=new QPushButton(QStringLiteral("预览优化"),&dialog);
    auto* save=new QPushButton(QStringLiteral("确认整批替换"),&dialog);
    auto* close=new QPushButton(QStringLiteral("取消"),&dialog);
    run->setObjectName(QStringLiteral("finishRun")); save->setObjectName(QStringLiteral("finishApply"));
    close->setDefault(true); save->setAutoDefault(false); save->setEnabled(false);
    for (auto* b : {run,save,close}) actions->addWidget(b);
    form->addRow(actions);
    QFutureWatcher<RouteOptimization> watcher;
    RouteOptimization result;
    const auto spacing=m_spacing;
    int generation=0,request=-1;
    const auto current=[&] {
        return board==m_netBoard && m_session.revision()==board->workingRevision && spacing.gaps==m_spacing.gaps
            && net==m_network->activeFor(board.get()) && request==generation;
    };
    const auto clear=[&] {
        ++generation; result={}; save->setEnabled(false); report->clear(); canvas->setDocument(board); note->clear();
    };
    for (auto* choice : choices) connect(choice,&QCheckBox::toggled,&dialog,clear);
    connect(target,&QComboBox::currentIndexChanged,&dialog,clear);
    connect(radius,&QSpinBox::valueChanged,&dialog,clear);
    connect(run,&QPushButton::clicked,&dialog,[&] {
        clear(); request=generation;
        if (!current()) { dialog.reject(); return; }
        FinishOptions options;
        options.passes.clear(); options.radius=radius->value(); options.net=target->currentIndex()-1; options.spacing=spacing;
        for (int i=0; i<ordered.size(); ++i) if (choices[i]->isChecked()) options.passes.append(ordered[i]);
        if (options.passes.isEmpty()) { note->setText(QStringLiteral("请至少选择一个优化轮次。")); return; }
        run->setEnabled(false); note->setText(QStringLiteral("正在副本中处理并逐步重读…"));
        watcher.setFuture(QtConcurrent::run([session=m_session,net,options] { return RouteOptimization::calculate(session,*net,options); }));
    });
    connect(&watcher,&QFutureWatcher<RouteOptimization>::finished,&dialog,[&] {
        run->setEnabled(true);
        if (!current()) { clear(); note->setText(QStringLiteral("参数或来源变化，请重新计算。")); return; }
        result=watcher.result();
        report->addItems(result.report());
        if (!result.preview()) { note->setText(result.error()); return; }
        canvas->setDocument(result.preview());
        note->setText(QStringLiteral("候选已重读，所选网络保持连通。请核对图形，确认后一次提交。"));
        save->setEnabled(true);
    });
    connect(close,&QPushButton::clicked,&dialog,&QDialog::reject);
    connect(save,&QPushButton::clicked,&dialog,&QDialog::accept);
    if (dialog.exec()!=QDialog::Accepted || !current() || !result.preview()) return;
    QString error;
    if (result.apply(m_session,*net,&error)) { m_start.reset(); refresh(); }
    else m_status->setText(error);
}

void StudioDialog::pruneNetwork() {
    const auto board = m_netBoard;
    const auto net = m_network->activeFor(board.get());
    if (!board || !net || net->nets.isEmpty()) { m_status->setText(QStringLiteral("请先载入项目网表。")); return; }
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("routePrune"));
    dialog.setWindowTitle(QStringLiteral("网络整理 · 核对候选后提交"));
    auto* form = new QFormLayout(&dialog);
    auto* mode = new QComboBox(&dialog);
    mode->setObjectName(QStringLiteral("pruneMode"));
    mode->addItems({QStringLiteral("消除回路"),QStringLiteral("剪除悬空支路"),QStringLiteral("消除往返过孔对")});
    form->addRow(QStringLiteral("方式"),mode);
    auto* target = new QComboBox(&dialog);
    target->setObjectName(QStringLiteral("pruneTarget"));
    for (const auto& n : net->nets) target->addItem(n.name);
    target->setCurrentIndex(qMax(0,m_network->findChild<QListWidget*>(QStringLiteral("netlistNets"))->currentRow()));
    form->addRow(QStringLiteral("网络"),target);
    auto* warning = new QLabel(QStringLiteral("仅保留连接全部引脚的一棵树。不要用于有意并联、冗余供电、屏蔽或阻抗控制走线。"),&dialog);
    warning->setWordWrap(true);
    form->addRow(warning);
    auto* view = new BoardCanvas(&dialog);
    view->setMinimumSize(600,300);
    view->setDocument(board);
    form->addRow(view);
    auto* info = new QLabel(&dialog);
    info->setWordWrap(true);
    info->setTextFormat(Qt::PlainText);
    info->setObjectName(QStringLiteral("pruneSummary"));
    form->addRow(info);
    auto* rows = new QListWidget(&dialog);
    rows->setMaximumHeight(90);
    form->addRow(rows);
    auto* actions = new QHBoxLayout;
    auto* calculate = new QPushButton(QStringLiteral("预览整理结果"),&dialog);
    auto* apply = new QPushButton(QStringLiteral("确认删除"),&dialog);
    auto* cancel = new QPushButton(QStringLiteral("取消"),&dialog);
    calculate->setObjectName(QStringLiteral("prunePreview"));
    apply->setObjectName(QStringLiteral("pruneApply"));
    apply->setEnabled(false);
    apply->setAutoDefault(false);
    cancel->setDefault(true);
    for (auto* button : {calculate,apply,cancel}) actions->addWidget(button);
    form->addRow(actions);
    QFutureWatcher<RoutePrunePlan> watcher;
    RoutePrunePlan result;
    const auto rules = m_spacing;
    int index = -1, method = -1;
    const auto current = [&] {
        return rules.gaps == m_spacing.gaps && board == m_netBoard && m_session.revision() == board->workingRevision
            && net == m_network->activeFor(board.get()) && index == target->currentIndex() && method == mode->currentIndex();
    };
    const auto clear = [&] {
        result = {};
        apply->setEnabled(false);
        rows->clear();
        view->setDocument(board);
        info->clear();
    };
    connect(mode,&QComboBox::currentIndexChanged,&dialog,[&](int i) {
        clear();
        apply->setText(i == 2 ? QStringLiteral("确认移除两孔并换层") : QStringLiteral("确认删除"));
        if (i == 2) {
            warning->setText(QStringLiteral("一次处理一对往返过孔及中间直线。不要用于有意换层、散热或接地缝合。"));
            return;
        }
        warning->setText(i ? QStringLiteral("只剪除不通向引脚的悬空支路。不适用于测试点、天线、调谐或故意留出的引线。")
                           : QStringLiteral("仅保留连接全部引脚的一棵树。不要用于有意并联、冗余供电、屏蔽或阻抗控制走线。"));
    });
    connect(target,&QComboBox::currentIndexChanged,&dialog,clear);
    connect(calculate,&QPushButton::clicked,&dialog,[&] {
        clear();
        index = target->currentIndex();
        method = mode->currentIndex();
        mode->setEnabled(false);
        if (!current()) { dialog.reject(); return; }
        target->setEnabled(false);
        calculate->setEnabled(false);
        info->setText(QStringLiteral("正在检查铜归属和端点连接…"));
        watcher.setFuture(QtConcurrent::run([session=m_session,net,index,method,rules] {
            if (method == 2) return removeViaPair(session,*net,index,rules);
            return pruneSimpleRoutes(session,*net,index,method ? RoutePruneMode::Stubs : RoutePruneMode::Loops);
        }));
    });
    connect(&watcher,&QFutureWatcher<RoutePrunePlan>::finished,&dialog,[&] {
        if (!current()) { dialog.reject(); return; }
        mode->setEnabled(true);
        target->setEnabled(true);
        calculate->setEnabled(true);
        result = watcher.result();
        if (!result.preview) { info->setText(result.error); return; }
        if (!result.replacements.isEmpty()) {
            info->setText(QStringLiteral("拟删除 2 个过孔，中间线改至 %1，保留原线宽。请复核候选。")
                .arg(layerName(result.replacements.first().layer)));
        } else {
            info->setText(QStringLiteral("拟去除 %1 段，共 %2 mil。候选中目标引脚仍连通，请核对下列原走线。")
                .arg(result.rows.size()).arg(result.removedMil,0,'f',2));
        }
        view->setDocument(result.preview);
        for (const auto row : result.rows) {
            if (row >= m_session.document().tracks.size()) {
                const auto& via = m_session.document().holes.at(row-m_session.document().tracks.size());
                rows->addItem(QStringLiteral("#%1 · 过孔 (%2, %3) · 外径 %4 · 孔径 %5").arg(row+1)
                    .arg(via.center.x()).arg(via.center.y()).arg(via.diameter).arg(via.drill));
                continue;
            }
            const auto& t = m_session.document().tracks.at(row);
            rows->addItem(QStringLiteral("#%1 · 层 %2 · (%3, %4) 至 (%5, %6)").arg(row+1).arg(t.layer)
                .arg(t.start.x()).arg(t.start.y()).arg(t.end.x()).arg(t.end.y()));
        }
        apply->setEnabled(true);
    });
    connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    connect(apply,&QPushButton::clicked,&dialog,&QDialog::accept);
    if (dialog.exec() != QDialog::Accepted || !result.preview || !current()) return;
    QString error;
    const bool ok = result.replacements.isEmpty()
        ? m_session.editBlock(result.rows,board->workingRevision,BlockAction::Remove,{},1,&error)
        : m_session.replaceRouting(board->workingRevision,result.rows,result.replacements,{},result.preview->sourceBytes,&error);
    if (ok) { m_start.reset(); refresh(); }
    else m_status->setText(error);
}

void StudioDialog::cleanRoutes() {
    const auto revision = m_session.revision();
    const auto doc = m_session.document();
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("cleanRoutes"));
    dialog.setWindowTitle(QStringLiteral("整理走线 · 仅删除同层等宽的冗余记录"));
    dialog.resize(650,440);
    auto* form = new QFormLayout(&dialog);
    auto* scope = new QComboBox(&dialog);
    scope->setObjectName(QStringLiteral("cleanupScope"));
    scope->addItem(QStringLiteral("当前铜层"),m_layer->currentData());
    scope->addItem(QStringLiteral("全部信号层"),0);
    form->addRow(QStringLiteral("范围"),scope);
    auto* contained = new QCheckBox(QStringLiteral("同时清理单条长线完整覆盖的短线（可能减少可吸附端点）"),&dialog);
    contained->setObjectName(QStringLiteral("cleanupContained"));
    form->addRow(contained);
    form->addRow(new QLabel(QStringLiteral("默认仅去掉端点完全相同的重复线，方向可相反。不会拆线、缩短支路或移除过孔。"),&dialog));
    auto* rows = new QListWidget(&dialog);
    rows->setObjectName(QStringLiteral("cleanupRows"));
    rows->setSelectionMode(QAbstractItemView::NoSelection);
    form->addRow(rows);
    auto* apply = new QPushButton(&dialog);
    auto* cancel = new QPushButton(QStringLiteral("取消"),&dialog);
    cancel->setDefault(true);
    apply->setAutoDefault(false);
    apply->setObjectName(QStringLiteral("applyCleanup"));
    form->addRow(apply,cancel);
    QList<qsizetype> selection;
    const auto update = [&] {
        const auto matches = doc.redundantTracks(scope->currentData().toInt(),contained->isChecked());
        rows->clear();
        selection = matches.keys();
        for (auto it = matches.cbegin(); it != matches.cend(); ++it) {
            const auto& t = doc.tracks.at(it.key());
            rows->addItem(QStringLiteral("删除 #%1，保留 #%2 · 层 %3 · 宽 %4 · (%5, %6) 至 (%7, %8)")
                .arg(it.key()+1).arg(it.value()+1).arg(t.layer).arg(t.width).arg(t.start.x()).arg(t.start.y()).arg(t.end.x()).arg(t.end.y()));
        }
        apply->setEnabled(!selection.isEmpty());
        apply->setText(selection.isEmpty() ? QStringLiteral("没有冗余走线") : QStringLiteral("确认删除 %1 条").arg(selection.size()));
    };
    connect(scope,&QComboBox::currentIndexChanged,&dialog,update);
    connect(contained,&QCheckBox::toggled,&dialog,update);
    connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    connect(apply,&QPushButton::clicked,&dialog,&QDialog::accept);
    update();
    if (dialog.exec() != QDialog::Accepted || selection.isEmpty()) return;
    QString error;
    if (!m_session.editBlock(selection,revision,BlockAction::Remove,{},1,&error)) { m_status->setText(error); return; }
    m_start.reset();
    refresh();
}

void StudioDialog::improvePlacement() {
    const auto board = m_netBoard;
    const auto net = m_network->activeFor(board.get());
    if (!board) { m_status->setText(QStringLiteral("当前板图快照无效。")); return; }
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("优化排件 · 只移动未锁定元件"));
    dialog.setObjectName(QStringLiteral("improvePlacement"));
    auto* form = new QFormLayout(&dialog);
    auto* mode = new QComboBox(&dialog);
    mode->setObjectName(QStringLiteral("placementMode"));
    mode->addItems({QStringLiteral("按网表交换位置"),QStringLiteral("全部未锁定元件对齐网格"),QStringLiteral("按网表搜索网格空位"),
                    QStringLiteral("按网表搜索空位并试转四个方向"),QStringLiteral("全板拆线、试转排件并重新布线")});
    mode->setCurrentIndex(net ? 0 : 1);
    form->addRow(QStringLiteral("方式"),mode);
    auto* grid = new QSpinBox(&dialog);
    grid->setObjectName(QStringLiteral("placementGrid"));
    grid->setRange(1,1000);
    grid->setValue(findChild<QComboBox*>(QStringLiteral("studioGrid"))->currentData().toInt());
    grid->setEnabled(!net);
    form->addRow(QStringLiteral("对齐网格 (mil)"),grid);
    auto* gap = new QSpinBox(&dialog);
    gap->setObjectName(QStringLiteral("placementGap"));
    gap->setRange(1,1000);
    gap->setValue(50);
    form->addRow(QStringLiteral("外框最小间距 (mil)"),gap);
    auto* warning=new QLabel(QStringLiteral("将拆除全板信号线和换层孔，按原有层和统一线宽重新布线。\n请锁定方向敏感元件。不要用于调长、屏蔽、并联、散热或内平面设计。"),&dialog);
    warning->setObjectName(QStringLiteral("jointWarning"));
    form->addRow(warning);
    form->setRowVisible(warning,false);
    auto* view = new BoardCanvas(&dialog);
    view->setMinimumSize(580,300);
    view->setDocument(board);
    form->addRow(view);
    auto* notice = new QLabel(QStringLiteral("交换、对齐仅限纯元件矩形板。网格空位搜索可保留已有线路、禁布区和多边形板框。"),&dialog);
    notice->setTextFormat(Qt::PlainText);
    notice->setObjectName(QStringLiteral("placementScore"));
    notice->setWordWrap(true);
    notice->setMinimumHeight(notice->fontMetrics().lineSpacing()*3);
    form->addRow(notice);
    auto* consent=new QCheckBox(QStringLiteral("已核对新位置、方向及重布结果，同意替换全板原线路"),&dialog);
    consent->setObjectName(QStringLiteral("jointConsent"));
    form->addRow(consent);
    form->setRowVisible(consent,false);
    consent->setEnabled(false);
    auto* row = new QHBoxLayout;
    auto* preview = new QPushButton(QStringLiteral("计算候选"),&dialog);
    auto* apply = new QPushButton(QStringLiteral("整批移动"),&dialog);
    auto* cancel = new QPushButton(QStringLiteral("取消"),&dialog);
    preview->setObjectName(QStringLiteral("previewPlacement"));
    apply->setObjectName(QStringLiteral("applyPlacement"));
    apply->setEnabled(false);
    for (auto* button : {preview,apply,cancel}) row->addWidget(button);
    form->addRow(row);
    const auto current = [&] { return m_netBoard == board && board->workingRevision == m_session.revision()
        && net == m_network->activeFor(board.get()); };
    struct Candidates { PlacementPlan placement; RouteOptimization joint; };
    const auto spacing=m_spacing;
    QFutureWatcher<Candidates> watcher;
    PlacementPlan result;
    RouteOptimization joint;
    int requestedGap = 0, requestedGrid = 0, requestedMode = -1;
    const auto invalidate = [&] {
        apply->setEnabled(false);
        result = {};
        view->setDocument(board);
        grid->setEnabled(mode->currentIndex()!=0);
        joint={};
        const bool replace=mode->currentIndex()==4;
        consent->setChecked(false);
        consent->setEnabled(false);
        form->setRowVisible(warning,replace);
        form->setRowVisible(consent,replace);
        apply->setText(replace ? QStringLiteral("确认全板排件并替换线路") : QStringLiteral("整批移动"));
        apply->setAutoDefault(false);
        cancel->setDefault(true);
        if (replace) notice->setText(QStringLiteral("网格 25–500 mil。仅接受全板检查通过、走线缩短且过孔不增加的候选。"));
        else if (mode->currentIndex()==3) notice->setText(QStringLiteral("按 0°、90°、180°、270° 试转并搜索空位，不翻面。请先锁定对方向有要求的元件。"));
        else if (mode->currentIndex()==2) notice->setText(QStringLiteral("按外框固定可能已接线的元件，避让所有自由图元。最多八轮，只接受缩短估算长度的移动，不旋转或拖线。"));
        else notice->setText(mode->currentIndex() ? QStringLiteral("按板图原点对齐各元件锚点；半格向坐标增大方向取整。请计算候选。")
                                            : QStringLiteral("按引脚外框宽高之和估算，非实际布线长度。请计算候选。"));
    };
    connect(consent,&QCheckBox::toggled,&dialog,[&](bool checked) {
        apply->setEnabled(checked && consent->isEnabled() && mode->currentIndex()==4 && joint.preview());
    });
    connect(gap,&QSpinBox::valueChanged,&dialog,invalidate);
    connect(grid,&QSpinBox::valueChanged,&dialog,invalidate);
    connect(mode,&QComboBox::currentIndexChanged,&dialog,invalidate);
    const auto gridValue = [&] { return mode->currentIndex() ? grid->value() : 0; };
    connect(preview,&QPushButton::clicked,&dialog,[&] {
        if (!current()) { dialog.reject(); return; }
        requestedGap = gap->value();
        requestedGrid = gridValue();
        requestedMode=mode->currentIndex();
        if (requestedMode==4) invalidate();
        if (requestedMode!=1 && !net) { notice->setText(QStringLiteral("按网表优化需要先载入网表。")); return; }
        if (requestedMode==4 && !m_stackProfile.isEmpty()) {
            notice->setText(QStringLiteral("已有内平面定义，不能按普通信号线整板重布。"));
            return;
        }
        preview->setEnabled(false);
        apply->setEnabled(false);
        gap->setEnabled(false);
        mode->setEnabled(false);
        grid->setEnabled(false);
        notice->setText(QStringLiteral("正在比较候选位置…"));
        watcher.setFuture(QtConcurrent::run([session=m_session,net,requestedGap,requestedGrid,requestedMode,spacing] {
            Candidates plans;
            if (requestedMode==4) plans.joint=RouteOptimization::relayout(session,*net,requestedGap,requestedGrid,spacing);
            else plans.placement=requestedMode==1 ? alignPlacement(session,requestedGrid,requestedGap)
                                                : optimizePlacement(session,*net,requestedGap,requestedGrid,requestedMode==3);
            return plans;
        }));
    });
    connect(&watcher,&QFutureWatcher<Candidates>::finished,&dialog,[&] {
        if (!current() || requestedGap != gap->value() || requestedGrid != gridValue() || requestedMode!=mode->currentIndex()) { dialog.reject(); return; }
        gap->setEnabled(true);
        mode->setEnabled(true);
        grid->setEnabled(requestedGrid != 0);
        preview->setEnabled(true);
        if (requestedMode==4) {
            if (!m_stackProfile.isEmpty() || spacing.gaps!=m_spacing.gaps) { dialog.reject(); return; }
            joint=watcher.result().joint;
            view->setDocument(joint.preview() ? joint.preview() : board);
            notice->setText(joint.preview() ? joint.report().join('\n') : joint.error());
            consent->setEnabled(bool(joint.preview()));
            return;
        }
        result = watcher.result().placement;
        view->setDocument(result.preview ? result.preview : board);
        if (!result.preview) { notice->setText(result.error); return; }
        QStringList changed;
        for (qsizetype i = 0; i < result.targets.size(); ++i) {
            const auto& part = m_session.document().parts.at(i);
            if (!result.turns.isEmpty() && result.turns.at(i)!=part.turns)
                changed.append(QStringLiteral("%1 (%2°→%3°)").arg(part.designator()).arg(part.turns*90).arg(result.turns.at(i)*90));
            else if (part.origin != result.targets.at(i)) changed.append(part.designator());
        }
        if (requestedMode>=2) {
            notice->setText(QStringLiteral("估算 %1 → %2 mil · 网格 %3 mil · %4 次移位，非实际线长。移动：%5")
                .arg(result.beforeMil).arg(result.afterMil).arg(requestedGrid).arg(result.relocations).arg(changed.join(QStringLiteral("、"))));
            if (!result.protectedParts.isEmpty()) notice->setText(notice->text()+QStringLiteral("\n外框接触保护：")
                +result.protectedParts.join(QStringLiteral("、")));
        } else if (requestedMode==1) {
            notice->setText(QStringLiteral("对齐至 %1 mil 网格，移动 %2 个元件：%3")
                .arg(requestedGrid).arg(changed.size()).arg(changed.join(QStringLiteral("、"))));
        } else {
            notice->setText(QStringLiteral("估算 %1 → %2 mil · %3 次交换，非实际线长。移动：%4")
                .arg(result.beforeMil).arg(result.afterMil).arg(result.swaps).arg(changed.join(QStringLiteral("、"))));
        }
        apply->setEnabled(true);
    });
    connect(apply,&QPushButton::clicked,&dialog,&QDialog::accept);
    connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    if (dialog.exec() != QDialog::Accepted || !current() || requestedGap != gap->value()
        || requestedGrid != gridValue() || requestedMode!=mode->currentIndex()) return;
    QString error;
    if (requestedMode==4) {
        if (!net || !joint.preview() || !consent->isChecked() || !consent->isEnabled()
            || !m_stackProfile.isEmpty() || spacing.gaps!=m_spacing.gaps) return;
        if (!joint.apply(m_session,*net,&error)) { m_status->setText(error); return; }
        m_start.reset();
        refresh();
        return;
    }
    if (!result.preview) return;
    auto candidate=m_session;
    if (!candidate.repositionParts(board->workingRevision,result.targets,requestedGap,&error,result.turns)) { m_status->setText(error); return; }
    if (candidate.document().encode()!=result.preview->sourceBytes) {
        m_status->setText(QStringLiteral("提交位置与预览不一致，未移动。"));
        return;
    }
    m_session=std::move(candidate);
    m_start.reset();
    refresh();
}

void StudioDialog::autoRoute(bool reroute) {
    const auto board = m_netBoard;
    const auto net = m_network->activeFor(board.get());
    const auto wires = m_wires;
    if (!net || !wires || (!reroute && wires->edges.isEmpty()) || wires->skipped || !wires->error.isEmpty()) {
        m_status->setText(QStringLiteral("请先载入无冲突的项目网表并等待飞线计算。普通布线须有待布连接，重布允许已接通的网络。"));
        return;
    }
    QDialog dialog(this);
    dialog.setWindowTitle(reroute ? QStringLiteral("自动拆线重布 · 先在副本试算") : QStringLiteral("网格自动布线 · 预览后整批提交"));
    dialog.setObjectName(QStringLiteral("routeDialog"));
    auto* form = new QFormLayout(&dialog);
    auto* scope = new QComboBox(&dialog);
    scope->setObjectName(QStringLiteral("routeScope"));
    scope->addItem(reroute ? QStringLiteral("全板拆线重布") : QStringLiteral("全板待布连接"));
    const int selected = m_network->findChild<QListWidget*>(QStringLiteral("netlistNets"))->currentRow();
    if (reroute) {
        for (const auto& n : net->nets) scope->addItem(QStringLiteral("仅重布：") + n.name);
        if (selected >= 0) scope->setCurrentIndex(selected+1);
    } else if (selected >= 0) scope->addItem(QStringLiteral("当前网络：") + net->nets.at(selected).name);
    const int offset = scope->count();
    const auto name = [&](qsizetype index) {
        const auto& pin = board->pads.at(index);
        return board->components.at(pin.source.component).designator + '-' + pin.name;
    };
    if (!reroute) for (const auto& edge : wires->edges) scope->addItem(net->nets.at(edge.net).name + " : " + name(edge.a) + " — " + name(edge.b));
    form->addRow(QStringLiteral("范围"),scope);
    auto* mode = new QComboBox(&dialog);
    mode->setObjectName(QStringLiteral("routeLayers"));
    mode->addItems({QStringLiteral("仅当前层"),QStringLiteral("顶底层，允许换层"),QStringLiteral("六层，允许换层")});
    mode->addItem(QStringLiteral("自定义信号层和方向"));
    form->addRow(QStringLiteral("可用层"),mode);
    auto* custom = new QWidget(&dialog);
    auto* layers = new QGridLayout(custom);
    layers->setContentsMargins(0,0,0,0);
    QList<QComboBox*> directions;
    for (int layer = 1; layer <= 6; ++layer) {
        auto* choice = new QComboBox(custom);
        choice->setObjectName(QStringLiteral("routeLayer%1").arg(layer));
        choice->addItems({QStringLiteral("不用"), QStringLiteral("不限方向"), QStringLiteral("偏水平"), QStringLiteral("偏垂直")});
        choice->setCurrentIndex(layer == 1 ? 2 : layer == 6 ? 3 : 0);
        directions.append(choice);
        const int column = ((layer-1)/3)*2;
        layers->addWidget(new QLabel(layerName(layer),custom),(layer-1)%3,column);
        layers->addWidget(choice,(layer-1)%3,column+1);
    }
    form->addRow(custom);
    custom->hide();
    connect(mode,&QComboBox::currentIndexChanged,&dialog,[custom](int i) { custom->setVisible(i == 3); });
    auto* grid = new QSpinBox(&dialog);
    grid->setRange(25,500); grid->setValue(50);
    form->addRow(QStringLiteral("网格 (mil)"),grid);
    auto* fewerVias = new QCheckBox(QStringLiteral("优先减少新增过孔（逐条飞线，可增加线长和搜索时间）"), &dialog);
    fewerVias->setObjectName(QStringLiteral("routeFewerVias"));
    form->addRow(fewerVias);
    auto* multipass=new QCheckBox(QStringLiteral("分轮寻路（按顺序处理剩余连接，迷宫和任意节点优先少孔）"),&dialog);
    multipass->setObjectName(QStringLiteral("routeMultipass"));
    form->addRow(multipass);
    auto* stages=new QWidget(&dialog);
    auto* passes=new QGridLayout(stages);
    passes->setContentsMargins(0,0,0,0);
    auto* pre=new QCheckBox(QStringLiteral("预布处理：利用明确同网的已有线端点"),stages);
    pre->setChecked(true);
    pre->setObjectName(QStringLiteral("routePre"));
    passes->addWidget(pre,0,0,1,3);
    const auto ordered=routingPasses();
    QList<QCheckBox*> choices;
    for (int i=0; i<ordered.size(); ++i) {
        auto* choice=new QCheckBox(routePassName(ordered[i]),stages);
        choice->setObjectName(QStringLiteral("routePass%1").arg(i));
        choice->setChecked(true);
        choices.append(choice);
        passes->addWidget(choice,1+i/3,i%3);
    }
    auto* progress=new QListWidget(stages);
    progress->setObjectName(QStringLiteral("routePassReport"));
    progress->setMaximumHeight(88);
    passes->addWidget(progress,4,0,1,3);
    form->addRow(stages);
    stages->hide();
    auto* notice = new QLabel(QStringLiteral("采用当前线宽、过孔参数、飞线偏好和间距规则。已布铜及禁布区作为障碍。\n限 30 万网格状态和搜索预算。不会拆除既有线，不代表生产检查。"),&dialog);
    if (reroute) notice->setText(QStringLiteral("仅在副本中拆除目标网的明确走线和换层孔，按当前尺寸重新寻路。\n可能改变层、线宽、孔位和长度。预览成功后须确认替换，取消不改原板。"));
    notice->setWordWrap(true); notice->setTextFormat(Qt::PlainText); notice->setObjectName(QStringLiteral("routeNotice"));
    form->addRow(notice);
    auto* preview = new BoardCanvas(&dialog);
    preview->setMinimumSize(600,320);
    preview->setDocument(board);
    form->addRow(preview);
    auto* buttons = new QHBoxLayout;
    auto* calculate = new QPushButton(QStringLiteral("计算候选"),&dialog);
    auto* apply = new QPushButton(QStringLiteral("整批提交"),&dialog);
    auto* cancel = new QPushButton(QStringLiteral("取消"),&dialog);
    if (reroute) {
        apply->setText(QStringLiteral("确认拆除并重布"));
        apply->setAutoDefault(false);
        cancel->setDefault(true);
    }
    calculate->setObjectName(QStringLiteral("calculateRoute"));
    apply->setObjectName(QStringLiteral("applyRoute"));
    apply->setEnabled(false);
    buttons->addWidget(calculate); buttons->addWidget(apply); buttons->addWidget(cancel);
    form->addRow(buttons);
    QFutureWatcher<RouterResult> watcher;
    RouterResult result;
    auto clear = [&] {
        apply->setEnabled(false);
        result = {};
        preview->setDocument(board);
        progress->clear();
        notice->setText(QStringLiteral("参数已变化，请重新计算。"));
    };
    const auto current = [&] { return m_netBoard == board && m_network->activeFor(board.get()) == net && m_wires == wires
        && board && board->workingRevision==m_session.revision(); };
    connect(multipass,&QCheckBox::toggled,&dialog,[&](bool checked) {
        clear();
        stages->setVisible(checked);
        fewerVias->setEnabled(!checked);
        preview->setMinimumHeight(checked ? 210 : 320);
        dialog.adjustSize();
    });
    for (auto* choice : choices) connect(choice,&QCheckBox::toggled,&dialog,clear);
    connect(pre,&QCheckBox::toggled,&dialog,clear);
    for (auto* combo : {scope,mode}) connect(combo,&QComboBox::currentIndexChanged,&dialog,clear);
    for (auto* choice : directions) connect(choice,&QComboBox::currentIndexChanged,&dialog,clear);
    connect(fewerVias,&QCheckBox::toggled,&dialog,clear);
    connect(grid,&QSpinBox::valueChanged,&dialog,clear);
    connect(calculate,&QPushButton::clicked,&dialog,[&] {
        if (!current()) { dialog.reject(); return; }
        clear();
        RouterOptions options;
        options.preferFewerVias = fewerVias->isChecked();
        if (mode->currentIndex() == 3) {
            options.layers.clear();
            for (int layer = 1; layer <= 6; ++layer) {
                const int preference = directions.at(layer-1)->currentIndex();
                if (!preference) continue;
                options.layers.append(layer);
                options.layerBias.insert(layer, static_cast<WireBias>(preference-1));
            }
            if (options.layers.isEmpty()) { notice->setText(QStringLiteral("至少启用一个信号层。")); return; }
        }
        if (multipass->isChecked()) {
            options.processPreRoutes=pre->isChecked();
            for (int i=0; i<ordered.size(); ++i) if (choices[i]->isChecked()) options.passes.append(ordered[i]);
            if (options.passes.isEmpty()) { notice->setText(QStringLiteral("至少选择一个寻路轮次。")); return; }
        }
        stages->setEnabled(false);
        multipass->setEnabled(false);
        custom->setEnabled(false);
        fewerVias->setEnabled(false);
        options.width = m_trackWidth->value();
        options.step = grid->value();
        options.diameter = findChild<QSpinBox*>(QStringLiteral("studioOuter"))->value();
        options.drill = findChild<QSpinBox*>(QStringLiteral("studioHole"))->value();
        options.bias = static_cast<WireBias>(m_wireBias->currentIndex());
        options.spacing = m_spacing;
        if (mode->currentIndex() != 3) {
            options.layers = mode->currentIndex()==0 ? QList<int>{m_layer->currentData().toInt()}
                           : mode->currentIndex()==1 ? QList<int>{1,6} : QList<int>{1,2,3,4,5,6};
        }
        if (reroute) options.net=scope->currentIndex()-1;
        else if (scope->currentIndex()>=offset) options.wire=scope->currentIndex()-offset;
        else if (scope->currentIndex()!=0) options.net=selected;
        calculate->setEnabled(false); grid->setEnabled(false); mode->setEnabled(false); scope->setEnabled(false);
        notice->setText(QStringLiteral("正在搜索并复核候选，尚未改动画板…"));
        watcher.setFuture(QtConcurrent::run([session=m_session,net,options,reroute] {
            return reroute ? rerouteStudio(session,*net,options) : routeStudio(session,*net,options);
        }));
    });
    connect(&watcher,&QFutureWatcher<RouterResult>::finished,&dialog,[&] {
        if (!current()) { dialog.reject(); return; }
        result=watcher.result();
        custom->setEnabled(true);
        stages->setEnabled(true);
        multipass->setEnabled(true);
        fewerVias->setEnabled(!multipass->isChecked());
        progress->addItems(result.passReport);
        progress->scrollToBottom();
        calculate->setEnabled(true); grid->setEnabled(true); mode->setEnabled(true); scope->setEnabled(true);
        if (!result.preview) { notice->setText(result.error); return; }
        preview->setDocument(result.preview);
        if (reroute) {
            notice->setText(QStringLiteral("将拆除 %1 段走线、%2 个过孔；新增 %3 段走线、%4 个过孔。\n拆线网络：%5。请核对层、孔和线宽后确认。")
                .arg(result.removedRows.size()-result.removedVias).arg(result.removedVias)
                .arg(result.tracks.size()).arg(result.vias.size()).arg(result.replacedNets.join(QStringLiteral("、"))));
        } else {
            notice->setText(QStringLiteral("候选 %1 个连接、%2 段走线、%3 个过孔。请确认后提交。").arg(result.connections).arg(result.tracks.size()).arg(result.vias.size()));
        }
        apply->setEnabled(true);
    });
    connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    connect(apply,&QPushButton::clicked,&dialog,&QDialog::accept);
    if (dialog.exec()!=QDialog::Accepted || !current() || !result.preview) return;
    QString error;
    const bool ok = reroute
        ? m_session.replaceRouting(board->workingRevision,result.removedRows,result.tracks,result.vias,result.preview->sourceBytes,&error)
        : m_session.appendRouting(board->workingRevision,result.tracks,result.vias,&error);
    if (ok) { m_start.reset(); refresh(); }
    else m_status->setText(error);
}
}

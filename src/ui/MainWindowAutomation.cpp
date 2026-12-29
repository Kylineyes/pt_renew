#include "ui/MainWindow.h"
#include "application/BoardAutomation.h"
#include "ui/BoardCanvas.h"
#include "ui/NetlistBrowser.h"
#include <QAction>
#include <QComboBox>
#include <QCheckBox>
#include <QMessageBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStatusBar>
#include <QtConcurrent/QtConcurrentRun>
#include <utility>

namespace pt {
namespace {
bool editRoutingRules(QWidget* parent,BoardRoutingRules& rules,bool spacingOnly) {
    QDialog dialog(parent);
    dialog.setWindowTitle(spacingOnly ? QStringLiteral("本次整理 · 六类间距（mil）")
                                      : QStringLiteral("本次布线策略 · 间距和孔尺寸单位为 mil"));
    dialog.setObjectName("boardRoutingRules");
    auto* form=new QFormLayout(&dialog);
    auto* pre=new QCheckBox(QStringLiteral("利用已有同网线端点及过孔中心"),&dialog);
    pre->setChecked(rules.useExisting);
    form->addRow(pre);
    auto* stages=new QGridLayout;
    QList<QCheckBox*> choices;
    const auto passes=routingPasses();
    for (int i=0;i<passes.size();++i) {
        auto* field=new QCheckBox(routePassName(passes.at(i)),&dialog);
        field->setObjectName(QStringLiteral("boardPass%1").arg(i));
        field->setChecked(rules.passes.contains(passes.at(i)));
        choices.append(field);
        stages->addWidget(field,i/3,i%3);
    }
    form->addRow(new QLabel(QStringLiteral("寻路轮次（按行依次处理未完成连接）"),&dialog));
    form->addRow(stages);
    if (spacingOnly) for (int row=0;row<form->rowCount();++row) form->setRowVisible(row,false);
    QList<QComboBox*> directions;
    QList<QSpinBox*> gaps;
    auto* fields=new QGridLayout;
    const auto labels=SpacingRules::labels();
    for (int i=0;i<6;++i) {
        auto* direction=new QComboBox(&dialog);
        direction->setObjectName(QStringLiteral("boardDirection%1").arg(i+1));
        direction->addItems({QStringLiteral("不限方向"),QStringLiteral("偏水平"),QStringLiteral("偏垂直")});
        direction->setCurrentIndex(int(rules.directions.value(i+1,WireBias::Shortest)));
        directions.append(direction);
        auto* gap=new QSpinBox(&dialog);
        gap->setObjectName(QStringLiteral("boardGap%1").arg(i));
        gap->setRange(10,500); gap->setValue(rules.spacing.gaps[i]);
        gaps.append(gap);
        if (spacingOnly) direction->hide();
        else {
            fields->addWidget(new QLabel(QStringLiteral("第 %1 层").arg(i+1),&dialog),i,0);
            fields->addWidget(direction,i,1);
        }
        fields->addWidget(new QLabel(labels.at(i)+QStringLiteral("间距"),&dialog),i,2);
        fields->addWidget(gap,i,3);
    }
    form->addRow(fields);
    auto* outer=new QSpinBox(&dialog);
    auto* drill=new QSpinBox(&dialog);
    outer->setRange(22,400); outer->setValue(rules.diameter);
    drill->setRange(12,390); drill->setValue(rules.drill);
    form->addRow(QStringLiteral("新增过孔外径"),outer);
    form->addRow(QStringLiteral("新增过孔孔径"),drill);
    if (spacingOnly) {
        form->setRowVisible(outer,false);
        form->setRowVisible(drill,false);
    }
    auto* hint=new QLabel(spacingOnly ? QStringLiteral("按本次间距复核全板，不能低于 10 mil。")
                                     : QStringLiteral("方向仅为偏好，启用层由主对话框决定。间距下限为 10 mil。"),&dialog);
    form->addRow(hint);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("采用策略"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    form->addRow(buttons);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,[&] {
        if (spacingOnly) {
            for (int i=0;i<6;++i) rules.spacing.gaps[i]=gaps.at(i)->value();
            dialog.accept();
            return;
        }
        auto next=rules;
        next.passes.clear();
        for (int i=0;i<passes.size();++i) if (choices.at(i)->isChecked()) next.passes.append(passes.at(i));
        if (next.passes.isEmpty()) { hint->setText(QStringLiteral("至少选择一轮寻路。")); return; }
        if (outer->value()-drill->value()<10) { hint->setText(QStringLiteral("新增过孔单侧孔环至少 5 mil。")); return; }
        next.diameter=outer->value(); next.drill=drill->value(); next.useExisting=pre->isChecked();
        for (int i=0;i<6;++i) {
            next.directions.insert(i+1,static_cast<WireBias>(directions.at(i)->currentIndex()));
            next.spacing.gaps[i]=gaps.at(i)->value();
        }
        rules=next;
        dialog.accept();
    });
    return dialog.exec()==QDialog::Accepted;
}
}
void MainWindow::boardAutomationDialog(bool routing) {
    const auto state=fileState();
    const auto net=m_netlistBrowser->activeFor(state.document.get());
    const auto current=[&] {
        return !m_loading && !m_confirmingDiscard && isCurrent(state) && m_actions.value(routing ? "netlist.route" : "netlist.autoplace")->isEnabled()
            && net==m_netlistBrowser->activeFor(state.document.get());
    };
    QDialog dialog(this);
    dialog.setWindowTitle(routing ? QStringLiteral("旧板自动布线 · 保留已有线路") : QStringLiteral("旧板自动布局 · 仅平移，不拆线"));
    dialog.setObjectName("boardAutomation");
    auto* layout=new QHBoxLayout(&dialog);
    auto* form=new QFormLayout;
    layout->addLayout(form);
    int keepouts=0;
    for (const auto& f : state.document->fills) if (f.layer==12) ++keepouts;
    if (keepouts) form->addRow(new QLabel(QStringLiteral("第 12 层矩形禁布区：%1 处，所有信号层避让").arg(keepouts),&dialog));
    const auto connection=m_canvas->hasConnection() ? m_canvas->netPads() : QList<qsizetype>{};
    auto* scope=new QComboBox(&dialog);
    scope->setObjectName("boardRouteScope");
    scope->addItem(QStringLiteral("全板待布连接"));
    if (routing) {
        if (net->nets.size()<=512) for (const auto& n : net->nets) scope->addItem(QStringLiteral("网络：")+n.name);
        if (connection.size()==2) {
            const auto label=[&](qsizetype i) {
                const auto& p=state.document->pads.at(i);
                return state.document->components.value(p.source.component).designator+'-'+p.name;
            };
            scope->addItem(QStringLiteral("仅高亮：%1 ↔ %2").arg(label(connection.first()),label(connection.last())),true);
        }
        scope->setMaximumWidth(275);
        form->addRow(QStringLiteral("范围"),scope);
    } else scope->hide();
    auto* replace=new QCheckBox(QStringLiteral("拆除所选网的原线孔后重布"),&dialog);
    replace->setObjectName("boardReroute");
    if (routing) form->addRow(replace);
    else replace->hide();
    const auto allowReplacement=[&] { return routing && scope->currentIndex()>0 && !scope->currentData().toBool(); };
    auto* cleanup=new QComboBox(&dialog);
    cleanup->setObjectName("boardRouteCleanup");
    cleanup->addItem(QStringLiteral("不整理"));
    for (const auto pass : {FinishPass::Loops,FinishPass::TwoVias}) cleanup->addItem(finishPassName(pass),int(pass));
    cleanup->addItem(QStringLiteral("移除同层冗余过孔"),int(FinishPass::MinimizeVias));
    cleanup->addItem(QStringLiteral("逐条检查悬空支路"),int(FinishPass::Stubs));
    cleanup->addItem(QStringLiteral("逐个清除独立回路"),int(FinishPass::Loops));
    cleanup->setItemData(cleanup->count()-1,true,Qt::UserRole+1);
    if (routing) form->addRow(QStringLiteral("布后整理"),cleanup);
    else cleanup->hide();
    const auto cleaning=[&] { return cleanup->currentIndex()>0; };
    const auto reviewingLoop=[&] { return cleaning() && cleanup->currentData().toInt()==int(FinishPass::Loops); };
    const auto selectingPair=[&] { return cleaning() && cleanup->currentData().toInt()==int(FinishPass::TwoVias); };
    const auto selectingVia=[&] { return selectingPair() || (cleaning() && cleanup->currentData().toInt()==int(FinishPass::MinimizeVias)); };
    const auto singleLoop=[&] { return reviewingLoop() && cleanup->currentData(Qt::UserRole+1).toBool(); };
    const auto inspecting=[&] { return singleLoop() || selectingVia() || (cleaning() && cleanup->currentData().toInt()==int(FinishPass::Stubs)); };
    auto* choices=new QComboBox(&dialog);
    auto* choiceLabel=new QLabel(&dialog);
    form->addRow(choiceLabel,choices);
    auto* keepLine=new QComboBox(&dialog);
    keepLine->setObjectName("boardLoopKeep");
    keepLine->setMaximumWidth(275);
    keepLine->setPlaceholderText(QStringLiteral("请先选择回路"));
    keepLine->setToolTip(QStringLiteral("指定一段走线，保留它所在的两接入点之间的整条路径。仅本次去环有效。"));
    form->addRow(QStringLiteral("必须保留"),keepLine);
    auto* keepList=new QListWidget(&dialog);
    keepList->setObjectName("boardLoopKeeps");
    keepList->setToolTip(QStringLiteral("可多选。勾选任一段即保留整条路径；同一路径的勾选全部取消后才可移除。仅本次去环有效。"));
    keepList->setMaximumHeight(keepList->fontMetrics().height()*8);
    form->addRow(QStringLiteral("必须保留\n（可多选）"),keepList);
    auto* keepFocus=new QComboBox(&dialog);
    keepFocus->setObjectName("boardLoopKeepFocus");
    keepFocus->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    keepFocus->setSizePolicy(QSizePolicy::MinimumExpanding,QSizePolicy::Fixed);
    keepFocus->setToolTip(QStringLiteral("只在原板上查看整条保留路径，不改变勾选或断环方案。"));
    form->addRow(QStringLiteral("查看保留"),keepFocus);
    auto* loopPath=new QComboBox(&dialog);
    loopPath->setObjectName("boardLoopPath");
    loopPath->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    loopPath->setSizePolicy(QSizePolicy::MinimumExpanding,QSizePolicy::Fixed);
    loopPath->setToolTip(QStringLiteral("每项移除两个相邻接入点之间的一条路径。换方案后须重新预览；列表不表示已通过间距检查。"));
    form->addRow(QStringLiteral("断环方案"),loopPath);
    auto* loopLines=new QComboBox(&dialog);
    loopLines->setObjectName("boardLoopLines");
    loopLines->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    loopLines->setPlaceholderText(QStringLiteral("请先计算预览"));
    loopLines->setToolTip(QStringLiteral("只定位，不改变本次整批删除范围。"));
    form->addRow(QStringLiteral("待删线"),loopLines);
    BoardAutomation plan;
    QList<RouteStub> stubs;
    QList<BoardViaChoice> vias;
    QList<BoardLoopChoice> loops;
    std::optional<BoardLoopChoice> activeLoop;
    const auto selectedLoop=[&]() -> const BoardLoopChoice* { return activeLoop ? &*activeLoop : nullptr; };
    const auto comparingPaths=[&] { return activeLoop && activeLoop->alternatives.size()>1; };
    const auto selectedKeep=[&]() -> const BoardLoopLine* {
        const auto i=keepLine->currentIndex()-1;
        return activeLoop && i>=0 && i<activeLoop->lines.size() ? &activeLoop->lines.at(i) : nullptr;
    };
    const auto focusedPath=[&]() -> const BoardLoopPath* {
        const auto* group=selectedLoop();
        if (!group || keepFocus->currentIndex()<=0) return nullptr;
        const auto number=keepFocus->currentData().toInt();
        if (number<1 || number>group->alternatives.size()+1) return nullptr;
        const BoardLoopPath* path=number==1 ? group : &group->alternatives.at(number-2);
        return group->protects(*path) ? path : nullptr;
    };
    const auto resetFocus=[&] {
        const QSignalBlocker blocked(keepFocus);
        keepFocus->clear();
        const auto* group=selectedLoop();
        if (group && !group->keepLines.isEmpty()) {
            keepFocus->addItem(QStringLiteral("不单独查看"));
            const auto add=[&](const BoardLoopPath& path,int number) {
                if (!group->protects(path)) return;
                double length=0;
                for (const auto& line : path.lines) length+=line.segment.length();
                keepFocus->addItem(QStringLiteral("路径 %1 · %2 段 · %3 mil").arg(number).arg(path.lines.size()).arg(length,0,'f',1),number);
            };
            add(*group,1);
            for (int i=0;i<group->alternatives.size();++i) add(group->alternatives.at(i),i+2);
        }
        form->setRowVisible(keepFocus,keepFocus->count()>1);
    };
    const auto selectedPath=[&]() -> const BoardLoopPath* {
        const auto* group=selectedLoop();
        if (!group) return nullptr;
        if (!comparingPaths()) return group;
        if (loopPath->currentIndex()<0) return nullptr;
        const auto cut=loopPath->currentData().toLongLong();
        if (group->cut==cut && !group->protects(*group)) return group;
        for (const auto& path : group->alternatives) if (path.cut==cut && !group->protects(path)) return &path;
        return nullptr;
    };
    const auto selectedStub=[&]() -> const RouteStub* {
        const auto i=choices->currentIndex();
        return inspecting() && !selectingVia() && i>=0 && i<stubs.size() ? &stubs.at(i) : nullptr;
    };
    const auto selectedVia=[&]() -> const BoardViaChoice* {
        const auto i=choices->currentIndex();
        return selectingVia() && i>=0 && i<vias.size() ? &vias.at(i) : nullptr;
    };
    const auto mayPrune=[&] {
        if (singleLoop()) return selectedPath() && (comparingPaths() || keepLine->currentIndex()==0 || selectedKeep());
        if (selectingVia()) return selectedVia()!=nullptr;
        const auto* branch=selectedStub();
        return branch && !branch->readOnly();
    };
    auto* grid=new QSpinBox(&dialog);
    grid->setRange(routing ? 25 : 1,routing ? 500 : 1000); grid->setValue(50);
    form->addRow(QStringLiteral("网格 (mil)"),grid);
    auto* gap=new QSpinBox(&dialog);
    gap->setObjectName("automationSize");
    gap->setRange(routing ? 8 : 10,routing ? 200 : 1000); gap->setValue(routing ? m_currentWidth : 50);
    form->addRow(routing ? QStringLiteral("线宽 (mil)") : QStringLiteral("外框间距 (mil)"),gap);
    auto* locks=new QListWidget(&dialog);
    locks->setObjectName("automationLocks");
    if (routing) {
        for (int n=1;n<=6;++n) {
            auto* item=new QListWidgetItem(QStringLiteral("第 %1 信号层").arg(n),locks);
            item->setCheckState(n==m_currentSignalLayer && m_canvas->layerVisible(n) ? Qt::Checked : Qt::Unchecked);
            if (!m_canvas->layerVisible(n)) item->setFlags(Qt::NoItemFlags);
        }
    } else for (const auto& part : state.document->components) {
        auto* item=new QListWidgetItem(part.designator,locks);
        item->setCheckState(Qt::Unchecked);
    }
    auto* lockLabel=new QLabel(routing ? QStringLiteral("允许层（多层可新增过孔）") : QStringLiteral("本次锁定（勾选保持原位）"),&dialog);
    form->addRow(lockLabel);
    form->addRow(locks);
    auto* isolate=new QCheckBox(&dialog);
    isolate->setObjectName("boardStubLayerOnly");
    isolate->setToolTip(QStringLiteral("仅在预览中隐藏其他信号层，保留板框、通孔和丝印。连通性与间距仍检查全板。"));
    form->addRow(isolate);
    auto* compare=new QCheckBox(&dialog);
    compare->setObjectName("boardStubCompare");
    form->addRow(compare);
    BoardRoutingRules rules;
    QString strategyText=QStringLiteral("轮次、层方向与间距…（默认 50/20 mil 孔）");
    auto* strategy=new QPushButton(strategyText,&dialog);
    strategy->setObjectName("boardRules");
    if (routing) form->addRow(strategy);
    else strategy->hide();
    auto* view=new BoardCanvas(&dialog);
    view->setMinimumSize(460,320);
    const auto selectedLayer=[&](bool candidate) {
        if (reviewingLoop() && !plan.loopLines().isEmpty()) return plan.loopLines().first().layer;
        if (const auto* group=selectedLoop()) return group->lines.first().layer;
        if (const auto* branch=selectedStub()) return branch->layer;
        if (const auto* via=selectedVia()) return candidate && via->bridge ? via->bridge->targetLayer : via->layer;
        return 0;
    };
    const auto displayLayers=[&] {
        const int layer=selectedLayer(view->document()!=state.document.get());
        isolate->setText(layer ? QStringLiteral("信号层只看第 %1 层（仍检查全板）").arg(layer)
                               : QStringLiteral("信号层只看所选接线层"));
        const int only=isolate->isChecked() ? layer : 0;
        for (int n=1;n<=6;++n) {
            const bool visible=!only || n==only;
            if (view->layerVisible(n)!=visible) view->setLayerVisible(n,visible);
        }
    };
    connect(isolate,&QCheckBox::toggled,&dialog,displayLayers);
    layout->addWidget(view,1);
    auto* report=new QPlainTextEdit(&dialog);
    report->setReadOnly(true);
    report->setObjectName("automationReport");
    report->setMinimumWidth(310);
    form->addRow(report);
    auto* buttons=new QDialogButtonBox(&dialog);
    auto* compute=buttons->addButton(QStringLiteral("计算预览"),QDialogButtonBox::ActionRole);
    auto* apply=buttons->addButton(routing ? QStringLiteral("整批布线") : QStringLiteral("整批移动"),QDialogButtonBox::AcceptRole);
    buttons->addButton(QStringLiteral("取消"),QDialogButtonBox::RejectRole);
    compute->setObjectName("automationPreview"); apply->setObjectName("automationApply");
    form->addRow(buttons);
    QFutureWatcher<BoardAutomation> watcher;
    quint64 parameters=0,calculated=0;
    const auto busy=[&](bool running) {
        strategy->setEnabled(!running);
        replace->setEnabled(!running && allowReplacement() && !cleaning());
        cleanup->setEnabled(!running && allowReplacement() && !replace->isChecked());
        scope->setEnabled(!running);
        choices->setEnabled(!running && choices->count()>0);
        keepLine->setEnabled(!running && selectedLoop() && !comparingPaths());
        keepList->setEnabled(!running && comparingPaths());
        keepFocus->setEnabled(!running && keepFocus->count()>1);
        loopPath->setEnabled(!running && comparingPaths() && loopPath->count()>0);
        loopLines->setEnabled(!running && !plan.loopLines().isEmpty());
        isolate->setEnabled(!running && selectedLayer(false)!=0);
        compute->setEnabled(!running && (choices->count()==0 || mayPrune()));
        for (QWidget* field : QList<QWidget*>{grid,gap,locks}) field->setEnabled(!running && !cleaning());
    };
    const auto highlightLoop=[&] {
        const auto* group=selectedLoop();
        if (group && !plan.preview()) {
            if (comparingPaths()) {
                const auto* path=selectedPath();
                if (!path) {
                    report->setPlainText(loopPath->count() ? QStringLiteral("请选择一个断环方案。")
                        : QStringLiteral("全部路径均受保护，无法断环。请取消同一路径上的全部勾选，再重新预览。"));
                    return;
                }
                QList<QLineF> segments;
                QStringList rows;
                for (const auto& item : path->lines) {
                    segments.append(item.segment);
                    rows.append(QString::number(item.line));
                }
                view->setHighlightedSegments(path->lines.first().layer,segments);
                const auto note=group->keepLines.isEmpty() ? QString() : group->protectionText()+QStringLiteral("。\n");
                report->setPlainText(note+path->description()+QStringLiteral("。\n原板亮线为本方案拟移除的第 %1 行。须预览并通过全板检查。")
                    .arg(rows.join(QStringLiteral("、"))));
            } else if (const auto* kept=selectedKeep()) {
                view->setHighlightedPath(kept->layer,QPolygonF{kept->segment.p1(),kept->segment.p2()},true);
                report->setPlainText(QStringLiteral("原板亮线为必须保留的第 %1 行。\n重算后将保留该段所在路径，改在同一回路的其他位置断环。请重新核对待删线。")
                    .arg(kept->line));
            } else {
                QList<QLineF> segments;
                for (const auto& item : group->lines) segments.append(item.segment);
                view->setHighlightedSegments(group->lines.first().layer,segments);
                report->setPlainText(group->description()+QStringLiteral("。\n原板亮线为默认待删线。如需保留其中一段，请在“必须保留”中指定，再预览去环。"));
            }
            return;
        }
        const auto& lines=plan.loopLines();
        const int index=loopLines->currentIndex();
        if (index>0 && index<=lines.size()) {
            const auto& item=lines.at(index-1);
            view->setHighlightedPath(item.layer,QPolygonF{item.segment.p1(),item.segment.p2()},true);
            report->setPlainText(item.description()+QStringLiteral("。\n只定位这一段，确认后仍整批移除 %1 段。\n").arg(lines.size())+plan.report());
        } else if (!lines.isEmpty()) {
            QList<QLineF> segments;
            for (const auto& item : lines) segments.append(item.segment);
            view->setHighlightedSegments(lines.first().layer,segments);
            report->setPlainText(QStringLiteral("改动前：亮线为全部待删段。逐段定位不改变删除范围。\n")+plan.report());
        }
    };
    const auto showOriginal=[&](bool preserveView) {
        const auto* kept=focusedPath();
        view->setDocument(state.document,preserveView,kept ? BoardCanvas::Preview::ProtectedPath : BoardCanvas::Preview::Original);
        if (kept) {
            QList<QLineF> segments;
            QStringList rows,marked;
            for (const auto& line : kept->lines) {
                segments.append(line.segment);
                rows.append(QString::number(line.line));
                if (activeLoop->keepLines.contains(line.line)) marked.append(rows.last());
            }
            view->setHighlightedSegments(kept->lines.first().layer,segments);
            auto text=QStringLiteral("仅查看保留路径 %1：第 %2 行。\n指定保留第 %3 行，亮线为整条路径，不是待删线。")
                .arg(keepFocus->currentData().toInt()).arg(rows.join(QStringLiteral("、")),marked.join(QStringLiteral("、")));
            if (!mayPrune()) text+=QStringLiteral("\n全部路径均受保护，无法断环。");
            else if (!plan.preview() && !plan.report().isEmpty()) text+='\n'+plan.report();
            else if (plan.preview()) text+=QStringLiteral("\n选“不单独查看”可回到待删线对照。");
            report->setPlainText(text);
        } else if (selectedLoop() && !plan.preview() && !plan.report().isEmpty()) {
            report->setPlainText(plan.report());
        } else if (reviewingLoop()) highlightLoop();
        if (const auto* branch=selectedStub()) view->setHighlightedPath(branch->layer,branch->path);
        if (const auto* via=selectedVia()) {
            if (via->bridge) view->setHighlightedPath(via->layer,QPolygonF{via->start.center,via->bridge->end.center},true);
            else view->setHighlightedPath(13,QPolygonF{via->start.center});
        }
        displayLayers();
    };
    const auto showCandidate=[&] {
        view->setDocument(plan.preview(),cleaning(),BoardCanvas::Preview::Candidate);
        if (reviewingLoop()) report->setPlainText(plan.report());
        displayLayers();
    };
    const auto previewText=[&] { return singleLoop() ? (activeLoop && !activeLoop->keepLines.isEmpty() ? QStringLiteral("重算去环") : QStringLiteral("预览去环"))
        : selectingVia() ? QStringLiteral("预览移除") : QStringLiteral("预览剪除"); };
    const auto invalidate=[&](bool keepView=false) {
        const QSignalBlocker blockLines(loopLines);
        loopLines->clear();
        resetFocus();
        if (reviewingLoop()) apply->setText(QStringLiteral("确认去环…"));
        if (!keepView) isolate->setChecked(false);
        ++parameters;
        plan={}; apply->setEnabled(false);
        compare->setEnabled(false);
        compare->setChecked(false);
        if (!inspecting()) compute->setText(QStringLiteral("计算预览"));
        else if (!choices->count()) compute->setText(singleLoop() ? QStringLiteral("查找回路") : selectingPair() ? QStringLiteral("查找孔对")
            : selectingVia() ? QStringLiteral("查找过孔") : QStringLiteral("查找支路"));
        else compute->setText(selectedStub() && !mayPrune() ? QStringLiteral("只读保护") : previewText());
        busy(watcher.isRunning());
        showOriginal(keepView);
    };
    const auto resetPaths=[&](bool preserve) {
        const QSignalBlocker blocked(loopPath);
        const auto previous=preserve ? loopPath->currentData() : QVariant();
        loopPath->clear();
        form->setRowVisible(loopPath,comparingPaths());
        if (!comparingPaths()) return;
        const auto* group=selectedLoop();
        const auto addPath=[&](const BoardLoopPath& path) {
            loopPath->addItem(path.description(),qlonglong(path.cut));
            QStringList details;
            for (const auto& line : path.lines) details.append(line.description());
            loopPath->setItemData(loopPath->count()-1,details.join('\n'),Qt::ToolTipRole);
        };
        if (!group->protects(*group)) addPath(*group);
        for (const auto& path : group->alternatives) if (!group->protects(path)) addPath(path);
        loopPath->setCurrentIndex(loopPath->count() ? qMax(0,loopPath->findData(previous)) : -1);
    };
    const auto resetKeep=[&] {
        const QSignalBlocker blocked(keepLine),blockedList(keepList);
        keepLine->clear();
        keepList->clear();
        activeLoop.reset();
        const int index=choices->currentIndex();
        if (singleLoop() && index>=0 && index<loops.size()) activeLoop=loops.at(index);
        form->setRowVisible(keepLine,singleLoop() && !comparingPaths());
        form->setRowVisible(keepList,comparingPaths());
        if (const auto* group=selectedLoop()) {
            const auto addLines=[&](const BoardLoopPath& path,qsizetype number) {
                for (const auto& item : path.lines) {
                    const auto text=QStringLiteral("第 %1 行 · %2 mil").arg(item.line).arg(item.segment.length(),0,'f',1);
                    const auto tip=QStringLiteral("保留第 %1 行及所在路径：第 %2 层 (%3, %4) → (%5, %6)")
                        .arg(item.line).arg(item.layer).arg(item.segment.x1()).arg(item.segment.y1()).arg(item.segment.x2()).arg(item.segment.y2());
                    if (comparingPaths()) {
                        auto* entry=new QListWidgetItem(QStringLiteral("路径 %1 · ").arg(number)+text,keepList);
                        entry->setData(Qt::UserRole,qlonglong(item.line));
                        entry->setToolTip(tip);
                        entry->setCheckState(Qt::Unchecked);
                    } else {
                        keepLine->addItem(text);
                        keepLine->setItemData(keepLine->count()-1,tip,Qt::ToolTipRole);
                    }
                }
            };
            if (!comparingPaths()) keepLine->addItem(QStringLiteral("不指定（按默认方案）"));
            addLines(*group,1);
            if (comparingPaths()) {
                for (qsizetype i=0;i<group->alternatives.size();++i) addLines(group->alternatives.at(i),i+2);
            } else keepLine->setCurrentIndex(0);
        }
        resetPaths(false);
    };
    const auto reset=[&] {
        const QSignalBlocker blocked(choices);
        stubs.clear();
        vias.clear();
        loops.clear();
        choices->clear();
        resetKeep();
        choices->setObjectName(singleLoop() ? "boardIndependentLoops" : selectingPair() ? "boardRouteViaPairs"
            : selectingVia() ? "boardRouteVias" : "boardRouteStubs");
        const auto kind=singleLoop() ? QStringLiteral("回路") : selectingPair() ? QStringLiteral("孔对")
            : selectingVia() ? QStringLiteral("过孔") : QStringLiteral("支路");
        choices->setMaximumWidth(singleLoop() ? QWIDGETSIZE_MAX : 275);
        choices->setSizePolicy(singleLoop() ? QSizePolicy::MinimumExpanding : QSizePolicy::Preferred,QSizePolicy::Fixed);
        choices->setSizeAdjustPolicy(singleLoop() ? QComboBox::AdjustToContents : QComboBox::AdjustToContentsOnFirstShow);
        choices->setPlaceholderText(QStringLiteral("请先查找")+kind);
        choiceLabel->setText(singleLoop() ? QStringLiteral("回路（默认）") : selectingVia() ? kind : QStringLiteral("悬空端"));
        compare->setText(singleLoop() ? QStringLiteral("对照去环前的原板")
            : reviewingLoop() ? QStringLiteral("对照去环前的待删线")
            : selectingVia() ? QStringLiteral("对照移除前的")+kind : QStringLiteral("对照剪除前的高亮支路"));
        form->setRowVisible(choices,inspecting());
        form->setRowVisible(loopLines,reviewingLoop());
        form->setRowVisible(isolate,cleaning());
        form->setRowVisible(compare,cleaning());
        for (QWidget* field : QList<QWidget*>{grid,gap,lockLabel,locks}) form->setRowVisible(field,!cleaning());
        invalidate();
        if (routing) {
            dialog.setWindowTitle(cleaning() ? QStringLiteral("旧板布后整理 · 只处理所选网络")
                : replace->isChecked() ? QStringLiteral("旧板按网重布 · 预览后替换原线路") : QStringLiteral("旧板自动布线 · 保留已有线路"));
            strategy->setText(cleaning() ? QStringLiteral("本次整理的六类间距…") : strategyText);
        }
        report->setPlainText(routing ? QStringLiteral("原板。选定范围后请计算预览；单网提交可能留下其他未连通网络。")
                                    : QStringLiteral("原板。请计算预览，核对位移后再提交。\n仅检查默认规则，不作生产放行。"));
        if (cleaning()) {
            apply->setText(reviewingLoop() ? QStringLiteral("确认去环…") : selectingPair() ? QStringLiteral("确认移除一对…")
                          : selectingVia() ? QStringLiteral("确认移除一孔…") : QStringLiteral("确认剪除一支…"));
            if (singleLoop())
                report->setPlainText(QStringLiteral("先查找回路，再选一个单独预览。只列不与其他回路共用节点且至少有两个接入点的回路。请保留有意并联或调长的线路。"));
            else if (selectingPair())
                report->setPlainText(QStringLiteral("按孔间线选择一对无分支的往返孔，将孔间线移回相邻线所在层。请保留有意换层、测试、散热或屏蔽用孔。"));
            else if (selectingVia())
                report->setPlainText(QStringLiteral("查找两段同层等宽直线接点上的过孔。一次只移除明确选中的一孔，不改走线。请保留测试、散热或屏蔽用孔。"));
            else if (inspecting())
                report->setPlainText(QStringLiteral("同网可有多种线宽。只剪到首个分叉、引脚或过孔，保留中途变宽或比同层接入线更宽的支路。\n请保留测试点、天线、调长和预留引线。"));
            else report->setPlainText(QStringLiteral("仅整理已接通、同层等宽且无过孔的端点回路。请检查是否为有意并联或调长。"));
            report->appendPlainText(QStringLiteral("不重新寻路，忽略新增线路的网格、线宽和允许层设置。"));
        } else if (replace->isChecked()) {
            apply->setText(QStringLiteral("确认替换线路…"));
            report->setPlainText(QStringLiteral("将在计算副本中拆除所选网络所有层的受支持线孔。请先检查预览。"));
        } else if (routing && scope->currentData().toBool()) {
            apply->setText(QStringLiteral("提交单条连接"));
            view->setConnection(connection.first(),connection.last());
            report->setPlainText(scope->currentText()+QStringLiteral("\n仅连接两端的铜组，同网可能还有其他待布连接。"));
        } else if (routing) {
            apply->setText(scope->currentIndex()>0 ? QStringLiteral("提交所选网络") : QStringLiteral("整批布线"));
            if (connection.isEmpty()) report->appendPlainText(QStringLiteral("要布单条，请先按 H → C 高亮待布连接。"));
        }
    };
    reset();
    connect(strategy,&QPushButton::clicked,&dialog,[&] {
        if (!editRoutingRules(&dialog,rules,cleaning())) return;
        if (!current()) { dialog.reject(); return; }
        if (selectedKeep() || comparingPaths()) {
            invalidate(true);
            return;
        }
        if (!cleaning()) strategyText=QStringLiteral("策略：%1 轮 · 新孔 %2/%3 mil · 查看间距…")
            .arg(rules.passes.size()).arg(rules.diameter).arg(rules.drill);
        reset();
    });
    connect(scope,&QComboBox::currentIndexChanged,&dialog,[&] {
        replace->setChecked(false);
        cleanup->setCurrentIndex(0);
        reset();
    });
    connect(replace,&QCheckBox::toggled,&dialog,reset);
    connect(cleanup,&QComboBox::currentIndexChanged,&dialog,reset);
    connect(keepList,&QListWidget::itemChanged,&dialog,[&](QListWidgetItem* item) {
        if (!comparingPaths()) return;
        const auto line=item->data(Qt::UserRole).toLongLong();
        if (item->checkState()==Qt::Checked) activeLoop->keepLines.insert(line);
        else activeLoop->keepLines.remove(line);
        resetPaths(true);
        invalidate(true);
    });
    connect(keepLine,&QComboBox::currentIndexChanged,&dialog,[&] {
        if (!activeLoop || comparingPaths()) return;
        activeLoop->keepLines.clear();
        if (const auto* kept=selectedKeep()) activeLoop->keepLines.insert(kept->line);
        invalidate(true);
    });
    connect(loopPath,&QComboBox::currentIndexChanged,&dialog,[&] { invalidate(true); });
    connect(choices,&QComboBox::currentIndexChanged,&dialog,[&] {
        resetKeep();
        invalidate();
        if (singleLoop()) {
            if (!selectedLoop()) report->setPlainText(QStringLiteral("请选择一个独立回路。"));
        } else if (selectingVia()) {
            const auto* via=selectedVia();
            const auto hint=selectingPair() ? QStringLiteral("。\n圆圈标出两孔，亮线标出将换层的孔间段。请核实两孔和换层用途。")
                                           : QStringLiteral("。\n原板圆圈标出孔心。请核实测试、散热及屏蔽用途。");
            report->setPlainText(via ? via->description()+hint : selectingPair() ? QStringLiteral("请选择一对过孔。")
                                                                                : QStringLiteral("请选择一个过孔。"));
        } else if (const auto* branch=selectedStub()) {
            const auto hint=branch->readOnly() ? QStringLiteral("。\n原板高亮，仅可查看，不可剪除。")
                                              : QStringLiteral("。\n原板高亮，圆圈标记悬空端。不同层可能重叠，请核对层号及用途。");
            report->setPlainText(branch->description()+hint);
        } else report->setPlainText(QStringLiteral("请选择一条悬空支路。"));
    });
    const auto loopSelection=[&]() -> std::optional<BoardLoopChoice> {
        if (!selectedLoop() || !mayPrune()) return {};
        auto group=*selectedLoop();
        if (comparingPaths() && selectedPath()->cut!=group.cut) group.alternativeCut=selectedPath()->cut;
        return group;
    };
    const auto loopReviewReady=[&] {
        if (!reviewingLoop() || !plan.preview() || calculated!=parameters || plan.loopLines().isEmpty()
            || loopLines->count()!=plan.loopLines().size()+1) return false;
        if (!singleLoop()) return true;
        const auto selection=loopSelection();
        const auto& reviewed=plan.reviewedLoop();
        return selection && reviewed && *selection==*reviewed;
    };
    connect(keepFocus,&QComboBox::currentIndexChanged,&dialog,[&] {
        if (!keepFocus->isEnabled() || !selectedLoop()) return;
        apply->setEnabled(false);
        if (loopReviewReady() && !compare->isChecked()) compare->setChecked(true);
        else showOriginal(true);
    });
    connect(loopLines,&QComboBox::currentIndexChanged,&dialog,[&] {
        if (!loopReviewReady()) return;
        if (focusedPath()) keepFocus->setCurrentIndex(0);
        else if (compare->isChecked()) highlightLoop();
        else compare->setChecked(true);
    });
    connect(loopLines,&QComboBox::activated,&dialog,[&] {
        if (focusedPath() && loopReviewReady()) keepFocus->setCurrentIndex(0);
    });
    connect(compare,&QCheckBox::toggled,&dialog,[&](bool before) {
        if (reviewingLoop() ? !loopReviewReady() : !mayPrune() || !plan.preview() || calculated!=parameters) return;
        if (!before && focusedPath()) {
            const QSignalBlocker blocked(keepFocus);
            keepFocus->setCurrentIndex(0);
        }
        apply->setEnabled(!before);
        if (before) showOriginal(true);
        else showCandidate();
    });
    connect(locks,&QListWidget::itemChanged,&dialog,reset);
    connect(grid,&QSpinBox::valueChanged,&dialog,reset);
    connect(gap,&QSpinBox::valueChanged,&dialog,reset);
    connect(m_netlistBrowser,&NetlistBrowser::activeNetlistChanged,&dialog,&QDialog::reject);
    connect(m_canvas,&BoardCanvas::trackPlacementContextChanged,&dialog,&QDialog::reject);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(compute,&QPushButton::clicked,&dialog,[&] {
        if (!current() || (cleaning() && (!allowReplacement() || replace->isChecked()))) { dialog.reject(); return; }
        if (inspecting() && choices->count() && !mayPrune()) return;
        if (inspecting()) invalidate(selectedLayer(false)!=0);
        else reset();
        busy(true);
        std::optional<RouteStubEnd> stubTip;
        std::optional<BoardViaChoice> via;
        const auto loop=loopSelection();
        if (const auto* branch=selectedStub()) stubTip=branch->tip();
        if (const auto* hole=selectedVia()) via=*hole;
        report->setPlainText(QStringLiteral("计算中，可以取消。"));
        QSet<QString> locked;
        QList<int> layers;
        for (int i=0;i<locks->count();++i) if (locks->item(i)->checkState()==Qt::Checked) {
            if (routing) layers.append(i+1);
            else locked.insert(locks->item(i)->text());
        }
        if (!cleaning() && layers.size()>1 && !m_canvas->layerVisible(13)) {
            busy(false); report->setPlainText(QStringLiteral("多层布线请先显示第 13 层过孔。")); return;
        }
        if (replace->isChecked() || cleaning()) {
            for (const auto& line : state.document->tracks) if (signalLayer(line.layer) && !m_canvas->layerVisible(line.layer)) {
                busy(false); report->setPlainText(QStringLiteral("重布或整理前请显示已有走线的全部信号层。")); return;
            }
        }
        const bool single=scope->currentData().toBool();
        if (single && (!m_canvas->hasConnection() || m_canvas->netPads()!=connection)) { dialog.reject(); return; }
        calculated=parameters;
        watcher.setFuture(QtConcurrent::run([source=BoardAutomation(m_editSession,net),routing,layers,locked,step=grid->value(),
                                             space=gap->value(),selection=single ? -1 : scope->currentIndex()-1,
                                             pins=single ? connection : QList<qsizetype>{},rebuild=replace->isChecked(),rules,
                                             finish=cleanup->currentData(),stubTip,via,oneLoop=singleLoop(),loop] {
            if (oneLoop) return source.reviewLoop(selection,rules.spacing,loop);
            if (finish.isValid()) return source.cleanup(selection,static_cast<FinishPass>(finish.toInt()),rules.spacing,stubTip,via);
            if (rebuild) return source.reroute(layers,step,space,selection,rules);
            return routing ? source.route(layers,step,space,selection,pins,rules) : source.place(locked,step,space);
        }));
    });
    connect(&watcher,&QFutureWatcherBase::finished,&dialog,[&] {
        if (!current()) { dialog.reject(); return; }
        if (parameters!=calculated) { reset(); return; }
        plan=watcher.result(); report->setPlainText(plan.report());
        if (singleLoop() && !plan.loopChoices().isEmpty()) {
            const QSignalBlocker blocked(choices);
            loops=plan.loopChoices();
            choices->clear();
            choices->setPlaceholderText(QStringLiteral("请选择一个回路（共 %1 个）").arg(loops.size()));
            for (const auto& group : std::as_const(loops)) choices->addItem(group.description());
            choices->setCurrentIndex(-1);
            compute->setText(previewText());
        } else if (inspecting() && (!plan.stubChoices().isEmpty() || !plan.protectedStubs().isEmpty() || !plan.viaChoices().isEmpty())) {
            const QSignalBlocker blocked(choices);
            stubs=plan.stubChoices();
            stubs.append(plan.protectedStubs());
            vias=plan.viaChoices();
            choices->clear();
            choices->setPlaceholderText(selectingPair() ? QStringLiteral("请选择一对过孔（共 %1 对）").arg(vias.size())
                : selectingVia() ? QStringLiteral("请选择一个过孔（共 %1 个）").arg(vias.size())
                                 : QStringLiteral("请选择一条支路（共 %1 条）").arg(stubs.size()));
            for (const auto& via : std::as_const(vias)) {
                const auto& start=via.start;
                if (via.bridge) choices->addItem(QStringLiteral("线 %1（%2 段）· 孔 %3、%4 · %5 → %6 层")
                    .arg(via.bridge->lines.first()).arg(via.bridge->lines.size()).arg(start.line).arg(via.bridge->end.line)
                    .arg(via.layer).arg(via.bridge->targetLayer));
                else choices->addItem(QStringLiteral("第 %1 行 · (%2, %3) · %4/%5 mil")
                    .arg(start.line).arg(start.center.x()).arg(start.center.y()).arg(start.diameter).arg(start.drill));
                choices->setItemData(choices->count()-1,via.description(),Qt::ToolTipRole);
            }
            for (const auto& branch : std::as_const(stubs)) {
                const auto tip=branch.tip();
                const auto label=QStringLiteral("第 %1 层 · (%2, %3) · %4 mil")
                    .arg(tip.layer).arg(tip.point.x()).arg(tip.point.y()).arg(tip.width);
                choices->addItem(branch.readOnly() ? QStringLiteral("只读 · ")+label : label);
                choices->setItemData(choices->count()-1,branch.description(),Qt::ToolTipRole);
            }
            choices->setCurrentIndex(-1);
            compute->setText(previewText());
        }
        if (reviewingLoop() && plan.preview() && !plan.loopLines().isEmpty()) {
            const QSignalBlocker blocked(loopLines);
            loopLines->addItem(QStringLiteral("全部待删线（%1 段）").arg(plan.loopLines().size()));
            for (const auto& item : plan.loopLines()) {
                loopLines->addItem(QStringLiteral("第 %1 行 · %2 · %3 mil").arg(item.line)
                    .arg(item.breaksLoop ? QStringLiteral("断环") : QStringLiteral("断环后悬空"))
                    .arg(item.segment.length(),0,'f',1));
                loopLines->setItemData(loopLines->count()-1,item.description(),Qt::ToolTipRole);
            }
            loopLines->setCurrentIndex(0);
        }
        if (selectedLoop() && !plan.preview()) showOriginal(true);
        busy(false);
        if (loopReviewReady()) {
            apply->setText(QStringLiteral("确认移除 %1 段…").arg(plan.loopLines().size()));
            compare->setEnabled(true);
            compare->setChecked(true);
        } else if (plan.preview() && (!cleaning() || (!reviewingLoop() && mayPrune()))) {
            showCandidate();
            compare->setEnabled(inspecting());
            apply->setEnabled(true);
        }
    });
    if (dialog.exec()!=QDialog::Accepted || !current() || !apply->isEnabled() || calculated!=parameters) return;
    if (cleaning() && (focusedPath() || compare->isChecked() || view->document()!=plan.preview().get()
        || (reviewingLoop() ? !loopReviewReady() : !mayPrune()))) return;
    if (scope->currentData().toBool() && (!m_canvas->hasConnection() || m_canvas->netPads()!=connection)) return;
    if (replace->isChecked() || cleaning()) {
        QMessageBox confirm(QMessageBox::Warning,cleaning() ? QStringLiteral("确认整理所选网络线路") : QStringLiteral("确认替换所选网络线路"),
                            {},QMessageBox::Yes|QMessageBox::Cancel,this);
        confirm.setTextFormat(Qt::PlainText);
        confirm.setText(scope->currentText()+"\n"+plan.report().section('\n',0,cleaning() ? 1 : 2)+QStringLiteral("\n仅修改工作副本，可一次撤销。"));
        auto* yes=confirm.button(QMessageBox::Yes);
        yes->setText(cleaning() ? QStringLiteral("整理所选网线路") : QStringLiteral("替换所选网线路"));
        if (cleaning()) {
            QString checkText,checkName;
            if (reviewingLoop()) {
                confirm.setWindowTitle(singleLoop() ? QStringLiteral("确认只清除所选回路") : QStringLiteral("确认整批去环"));
                checkText=QStringLiteral("已核实全部待删线不用于并联载流、调长、测试或散热");
                checkName="boardLoopVerified";
                yes->setText(QStringLiteral("移除全部 %1 段").arg(plan.loopLines().size()));
            } else if (selectingPair()) {
                confirm.setWindowTitle(QStringLiteral("只移除所选往返孔对"));
                checkText=QStringLiteral("已核实两孔不用于测试、散热或屏蔽，且可取消这次换层");
                checkName="boardPairVerified";
                yes->setText(QStringLiteral("移除这一对"));
            } else if (selectingVia()) {
                confirm.setWindowTitle(QStringLiteral("只移除所选过孔"));
                checkText=QStringLiteral("已核实此孔不用于测试、散热或屏蔽");
                checkName="boardViaVerified";
                yes->setText(QStringLiteral("移除这一孔"));
            } else {
                confirm.setWindowTitle(QStringLiteral("只剪除所选悬空支路"));
                checkText=QStringLiteral("已核实不是测试点、天线、调长或预留引线");
                checkName="boardStubVerified";
                yes->setText(QStringLiteral("剪除这一支"));
            }
            auto* verified=new QCheckBox(checkText,&confirm);
            verified->setObjectName(checkName);
            confirm.setCheckBox(verified);
            if (reviewingLoop()) {
                // Qt 6.12 设置复选框时会重置明细按钮的文字。
                confirm.setDetailedText(plan.report().section('\n',2));
                for (auto* button : confirm.buttons()) if (confirm.buttonRole(button)==QMessageBox::ActionRole) {
                    button->setText(QStringLiteral("查看明细"));
                    connect(button,&QAbstractButton::clicked,&confirm,[button,expanded=false]() mutable {
                        expanded=!expanded;
                        button->setText(expanded ? QStringLiteral("收起明细") : QStringLiteral("查看明细"));
                    });
                }
            }
            yes->setEnabled(false);
            connect(verified,&QCheckBox::toggled,yes,&QAbstractButton::setEnabled);
        }
        confirm.button(QMessageBox::Cancel)->setText(QStringLiteral("取消"));
        confirm.setDefaultButton(QMessageBox::Cancel);
        connect(m_netlistBrowser,&NetlistBrowser::activeNetlistChanged,&confirm,&QDialog::reject);
        connect(m_canvas,&BoardCanvas::trackPlacementContextChanged,&confirm,&QDialog::reject);
        if (confirm.exec()!=QMessageBox::Yes || !current() || calculated!=parameters || !allowReplacement()) return;
        if (cleaning() && (!confirm.checkBox() || !confirm.checkBox()->isChecked() || compare->isChecked()
            || view->document()!=plan.preview().get())) return;
    }
    QString error;
    if (plan.apply(m_editSession,net,&error)) publishWorkingDocument();
    else statusBar()->showMessage(error,10000);
}
}

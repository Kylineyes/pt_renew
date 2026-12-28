#include "ui/MainWindow.h"
#include "application/BoardAutomation.h"
#include "ui/BoardCanvas.h"
#include "ui/NetlistBrowser.h"
#include <QAction>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStatusBar>
#include <QtConcurrent/QtConcurrentRun>

namespace pt {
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
    auto* scope=new QComboBox(&dialog);
    scope->setObjectName("boardRouteScope");
    scope->addItem(QStringLiteral("全板待布连接"));
    if (routing) {
        if (net->nets.size()<=512) for (const auto& n : net->nets) scope->addItem(QStringLiteral("仅布：")+n.name);
        scope->setMaximumWidth(275);
        form->addRow(QStringLiteral("范围"),scope);
    } else scope->hide();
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
    form->addRow(new QLabel(routing ? QStringLiteral("允许层（多层可新增 50/20 mil 孔）") : QStringLiteral("本次锁定（勾选保持原位）"),&dialog));
    form->addRow(locks);
    auto* view=new BoardCanvas(&dialog);
    view->setMinimumSize(460,320);
    view->setDocument(state.document);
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
    BoardAutomation plan;
    QFutureWatcher<BoardAutomation> watcher;
    quint64 parameters=0,calculated=0;
    const auto reset=[&] {
        ++parameters;
        plan={}; apply->setEnabled(false);
        view->setDocument(state.document);
        report->setPlainText(routing ? QStringLiteral("原板。选定范围后请计算预览；单网提交可能留下其他未连通网络。")
                                    : QStringLiteral("原板。请计算预览，核对位移后再提交。\n仅检查默认规则，不作生产放行。"));
        if (routing) apply->setText(scope->currentIndex()>0 ? QStringLiteral("提交所选网络") : QStringLiteral("整批布线"));
    };
    reset();
    connect(scope,&QComboBox::currentIndexChanged,&dialog,reset);
    connect(locks,&QListWidget::itemChanged,&dialog,reset);
    connect(grid,&QSpinBox::valueChanged,&dialog,reset);
    connect(gap,&QSpinBox::valueChanged,&dialog,reset);
    connect(m_netlistBrowser,&NetlistBrowser::activeNetlistChanged,&dialog,&QDialog::reject);
    connect(m_canvas,&BoardCanvas::trackPlacementContextChanged,&dialog,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    const auto busy=[&](bool running) {
        scope->setEnabled(!running);
        compute->setEnabled(!running); grid->setEnabled(!running); gap->setEnabled(!running); locks->setEnabled(!running);
    };
    connect(compute,&QPushButton::clicked,&dialog,[&] {
        if (!current()) { dialog.reject(); return; }
        reset(); busy(true);
        report->setPlainText(QStringLiteral("计算中，可以取消。"));
        QSet<QString> locked;
        QList<int> layers;
        for (int i=0;i<locks->count();++i) if (locks->item(i)->checkState()==Qt::Checked) {
            if (routing) layers.append(i+1);
            else locked.insert(locks->item(i)->text());
        }
        if (layers.size()>1 && !m_canvas->layerVisible(13)) {
            busy(false); report->setPlainText(QStringLiteral("多层布线请先显示第 13 层过孔。")); return;
        }
        calculated=parameters;
        watcher.setFuture(QtConcurrent::run([source=BoardAutomation(m_editSession,net),routing,layers,locked,step=grid->value(),
                                             space=gap->value(),selection=scope->currentIndex()-1] {
            return routing ? source.route(layers,step,space,selection) : source.place(locked,step,space);
        }));
    });
    connect(&watcher,&QFutureWatcherBase::finished,&dialog,[&] {
        if (!current()) { dialog.reject(); return; }
        busy(false);
        if (parameters!=calculated) { reset(); return; }
        plan=watcher.result(); report->setPlainText(plan.report());
        if (plan.preview()) { view->setDocument(plan.preview()); apply->setEnabled(true); }
    });
    if (dialog.exec()!=QDialog::Accepted || !current() || !apply->isEnabled()) return;
    QString error;
    if (plan.apply(m_editSession,net,&error)) publishWorkingDocument();
    else statusBar()->showMessage(error,10000);
}
}

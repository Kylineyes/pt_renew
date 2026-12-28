#include "ui/MainWindow.h"
#include "application/BoardAutomation.h"
#include "ui/BoardCanvas.h"
#include "ui/NetlistBrowser.h"
#include <QAction>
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
void MainWindow::boardAutomationDialog() {
    const auto state=fileState();
    const auto net=m_netlistBrowser->activeFor(state.document.get());
    const auto current=[&] {
        return !m_loading && !m_confirmingDiscard && isCurrent(state) && m_actions.value("netlist.autoplace")->isEnabled()
            && net==m_netlistBrowser->activeFor(state.document.get());
    };
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("旧板自动布局 · 仅平移，不拆线"));
    dialog.setObjectName("boardAutomation");
    auto* layout=new QHBoxLayout(&dialog);
    auto* form=new QFormLayout;
    layout->addLayout(form);
    auto* grid=new QSpinBox(&dialog);
    grid->setRange(1,1000); grid->setValue(50);
    form->addRow(QStringLiteral("网格 (mil)"),grid);
    auto* gap=new QSpinBox(&dialog);
    gap->setRange(10,1000); gap->setValue(50);
    form->addRow(QStringLiteral("外框间距 (mil)"),gap);
    auto* locks=new QListWidget(&dialog);
    locks->setObjectName("automationLocks");
    for (const auto& part : state.document->components) {
        auto* item=new QListWidgetItem(part.designator,locks);
        item->setCheckState(Qt::Unchecked);
    }
    form->addRow(new QLabel(QStringLiteral("本次锁定（勾选保持原位）"),&dialog));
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
    auto* apply=buttons->addButton(QStringLiteral("整批移动"),QDialogButtonBox::AcceptRole);
    buttons->addButton(QStringLiteral("取消"),QDialogButtonBox::RejectRole);
    compute->setObjectName("automationPreview"); apply->setObjectName("automationApply");
    form->addRow(buttons);
    BoardAutomation plan;
    QFutureWatcher<BoardAutomation> watcher;
    const auto reset=[&] {
        plan={}; apply->setEnabled(false);
        view->setDocument(state.document);
        report->setPlainText(QStringLiteral("原板。请计算预览，核对位移后再提交。\n仅检查默认规则，不作生产放行。"));
    };
    reset();
    connect(locks,&QListWidget::itemChanged,&dialog,reset);
    connect(grid,&QSpinBox::valueChanged,&dialog,reset);
    connect(gap,&QSpinBox::valueChanged,&dialog,reset);
    connect(m_netlistBrowser,&NetlistBrowser::activeNetlistChanged,&dialog,&QDialog::reject);
    connect(m_canvas,&BoardCanvas::trackPlacementContextChanged,&dialog,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    const auto busy=[&](bool running) {
        compute->setEnabled(!running); grid->setEnabled(!running); gap->setEnabled(!running); locks->setEnabled(!running);
    };
    connect(compute,&QPushButton::clicked,&dialog,[&] {
        if (!current()) { dialog.reject(); return; }
        reset(); busy(true);
        report->setPlainText(QStringLiteral("计算中，可以取消。"));
        QSet<QString> locked;
        for (int i=0;i<locks->count();++i) if (locks->item(i)->checkState()==Qt::Checked) locked.insert(locks->item(i)->text());
        watcher.setFuture(QtConcurrent::run([source=BoardAutomation(m_editSession,net),locked,step=grid->value(),space=gap->value()] {
            return source.place(locked,step,space);
        }));
    });
    connect(&watcher,&QFutureWatcherBase::finished,&dialog,[&] {
        if (!current()) { dialog.reject(); return; }
        busy(false);
        plan=watcher.result(); report->setPlainText(plan.report());
        if (plan.preview()) { view->setDocument(plan.preview()); apply->setEnabled(true); }
    });
    if (dialog.exec()!=QDialog::Accepted || !current() || !apply->isEnabled()) return;
    QString error;
    if (plan.apply(m_editSession,net,&error)) publishWorkingDocument();
    else statusBar()->showMessage(error,10000);
}
}

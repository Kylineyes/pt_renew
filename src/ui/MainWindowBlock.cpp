#include "ui/MainWindow.h"
#include "ui/BoardCanvas.h"
#include "ui/BoardCommandDialog.h"
#include "ui/NetlistBrowser.h"
#include "application/CommandCatalog.h"
#include <QLineEdit>
#include "ui/LibraryBrowser.h"
#include "application/TrackCreationPolicy.h"
#include "io/LegacyPcbReader.h"
#include "io/NewFile.h"
#include <QApplication>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QStatusBar>

namespace pt {
bool MainWindow::mixedBlockAvailable() const {
    return trackPlacementUserEntryAvailable() && !m_pointer && !m_loading && !m_confirmingDiscard
        && !m_libraryBrowser->isActiveWindow() && !m_canvas->measurementMode() && !m_canvas->trackPlacementMode()
        && trackPlacement().state()==TrackPlacementState::Idle && m_canvas->document()==m_editSession.document().get()
        && !m_netlistBrowser->readingNetlist() && m_editSession.canSelectMixedBlock(m_editSession.revision(),m_netlistBrowser->netlist());
}

void MainWindow::mixedBlockDialog() {
    const auto before=fileState();
    const auto context=m_keyContextGeneration,network=m_networkGeneration;
    const auto selection=*m_canvas->mixedBlock();
    const auto current=[&] {
        return isCurrent(before) && mixedBlockAvailable() && context==m_keyContextGeneration && network==m_networkGeneration
            && !m_canvas->definingBlock() && m_canvas->mixedBlock() && m_canvas->mixedBlock()->records==selection.records;
    };
    if (selection.records.isEmpty() || !current()) return;
    m_canvas->setFocus(Qt::ShortcutFocusReason);
    if (!current() || focusWidget()!=m_canvas || QApplication::activeModalWidget()) return;
    BoardCommandDialog dialog(this);
    dialog.setObjectName(QStringLiteral("mixedBlockDialog"));
    dialog.setWindowTitle(QStringLiteral("整批移动 · 不拖动框外对象"));
    auto* form=new QFormLayout(&dialog);
    form->addRow(new QLabel(selection.summary,&dialog));
    auto* x=new QLineEdit("0",&dialog);
    auto* y=new QLineEdit("0",&dialog);
    x->setObjectName(QStringLiteral("moveDeltaX")); y->setObjectName(QStringLiteral("moveDeltaY"));
    form->addRow(QStringLiteral("ΔX（向右为正，mil）"),x);
    form->addRow(QStringLiteral("ΔY（向上为正，mil）"),y);
    form->addRow(QStringLiteral("按基点定位，忽略 Δ"),movePointerButton(dialog));
    auto* error=new QLabel(QStringLiteral("原位与目标均须通过板边和隔离检查。\n铜外框间距至少 10 mil，整批一次撤销。"),&dialog);
    error->setObjectName(QStringLiteral("moveError"));
    error->setWordWrap(true);
    form->addRow(error);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,&dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("按位移移动"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    form->addRow(buttons);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(m_canvas,&BoardCanvas::selectionChanged,&dialog,&QDialog::reject);
    connect(m_netlistBrowser,&NetlistBrowser::activeNetlistChanged,&dialog,&QDialog::reject);
    connect(this,&MainWindow::editingContextRefreshed,&dialog,[&] { if (!current()) dialog.reject(); });
    std::optional<QPoint> delta;
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&] {
        if (!current() || QApplication::activeModalWidget()!=&dialog) { dialog.reject(); return; }
        bool xOk=false,yOk=false;
        const QPoint proposed(x->text().toInt(&xOk),y->text().toInt(&yOk));
        QString reason;
        if (!xOk || !yOk) reason=QStringLiteral("请输入整数 mil。");
        else if (m_editSession.moveMixedBlock(selection.records,before.revision,proposed,m_netlistBrowser->netlist(),
                                              &reason,BoardEditSession::Intent::Preview)) {
            delta=proposed;
            dialog.accept();
            return;
        }
        error->setText(reason);
    });
    if (!current()) return;
    const auto result=dialog.exec();
    // 模态返回后窗口可能尚未重新激活。先核对本窗的焦点归属；取点时仍须画布实际获焦。
    if (!current() || QApplication::activeModalWidget() || (focusWidget() && focusWidget()!=m_canvas)) return;
    m_canvas->setFocus(Qt::ShortcutFocusReason);
    if (!current() || focusWidget()!=m_canvas || !m_canvas->isVisible() || QApplication::activeModalWidget()) return;
    if (result==PointerRequested) {
        const PointerMove move{{},{},selection.anchor,network,-1,false,selection.records};
        const auto caption=QStringLiteral("整批移动 %1 项 · 基点 (%2, %3)")
            .arg(selection.records.free.size()+selection.records.components.size()).arg(selection.anchor.x()).arg(selection.anchor.y());
        beginPointer({before,selection.layer,caption,move,selection.outline.translated(-selection.anchor)},context);
    } else if (result==QDialog::Accepted && delta) {
        QString reason;
        if (m_editSession.moveMixedBlock(selection.records,before.revision,*delta,m_netlistBrowser->netlist(),&reason))
            publishWorkingDocument(QStringLiteral("整批移动已提交，可用 Ctrl+Z 一次撤销。"));
        else statusBar()->showMessage(reason,10000);
    }
}

void MainWindow::trackBlockFile(bool write) {
    const auto before = fileState();
    const auto indices = m_canvas->selectedTracks();
    const auto selection = m_canvas->selection();
    const bool top = m_canvas->layerVisible(1), bottom = m_canvas->layerVisible(6);
    const auto current = [&] {
        if (!isCurrent(before) || !before.document || m_confirmingDiscard || m_loading || m_libraryBrowser->isActiveWindow()
            || QApplication::activeModalWidget() || m_canvas->document() != before.document.get() || m_canvas->measurementMode()
            || m_canvas->definingBlock() || trackPlacement().state() != TrackPlacementState::Idle
            || m_canvas->layerVisible(1) != top || m_canvas->layerVisible(6) != bottom
            || m_canvas->selection() != selection || indices != m_canvas->selectedTracks()) return false;
        return write ? !indices.isEmpty() && blockSelectionAvailable() : trackPlacementEntryRejection().isEmpty();
    };
    if (!current()) return;
    const auto filter = QStringLiteral("规范走线块 (*.pcb *.PCB)");
    QString error;
    if (write) {
        const auto bytes = m_editSession.trackBlock(indices,before.revision,&error);
        if (bytes.isEmpty()) { statusBar()->showMessage(error,12000); return; }
        auto path = QFileDialog::getSaveFileName(this,QStringLiteral("保存所选走线的板图坐标 · 只写新文件"),{},filter);
        if (path.isEmpty() || !current()) return;
        if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".pcb");
        error = writeNewFile(path,QStringLiteral("pcb"),bytes);
        statusBar()->showMessage(error.isEmpty() ? QStringLiteral("已另存 %1 条走线，未更新主板保存点。").arg(indices.size()) : error,12000);
        return;
    }
    const auto path = QFileDialog::getOpenFileName(this,QStringLiteral("读取 12 mil 顶底层规范走线块"),{},filter);
    if (path.isEmpty() || !current()) return;
    const auto source = TrackCreationPolicy::readForEditing(path);
    if (!source.read.succeeded() || !source.rejection.isEmpty()) {
        statusBar()->showMessage(source.read.succeeded() ? source.rejection : source.read.error,12000);
        return;
    }
    const auto& input = source.read.document;
    if (input->tracks.isEmpty()) { statusBar()->showMessage(QStringLiteral("块内没有走线。"),10000); return; }
    if (const auto reason = TrackCreationPolicy::capacityRejection(*before.document,input->tracks.size()); !reason.isEmpty()) {
        statusBar()->showMessage(reason,12000);
        return;
    }
    for (const auto& t : input->tracks) if (!m_canvas->layerVisible(t.layer) || t.start == t.end) {
        statusBar()->showMessage(QStringLiteral("块内有隐藏层或零长走线，整块未加入。"),10000);
        return;
    }
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("trackBlockInput"));
    dialog.setWindowTitle(QStringLiteral("插入走线块 · 原坐标加整数偏移"));
    auto* form = new QFormLayout(&dialog);
    auto* view = new BoardCanvas(&dialog);
    view->setMinimumSize(540,280);
    view->setDocument(input);
    form->addRow(view);
    form->addRow(new QLabel(QStringLiteral("仅预览源块的 %1 条走线。插入不检查网络、重叠或制造间距。")
                            .arg(input->tracks.size()),&dialog));
    auto* dx = new QSpinBox(&dialog);
    auto* dy = new QSpinBox(&dialog);
    dx->setObjectName(QStringLiteral("trackBlockX"));
    dy->setObjectName(QStringLiteral("trackBlockY"));
    for (auto* field : {dx,dy}) field->setRange(-2000000,2000000);
    form->addRow(QStringLiteral("X 偏移 (mil)"),dx);
    form->addRow(QStringLiteral("Y 偏移 (mil)"),dy);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,&dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("全部插入"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    form->addRow(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if (!current() || dialog.exec() != QDialog::Accepted || !current()) return;
    if (!m_editSession.insertTrackBlock(input->sourceBytes,QPoint(dx->value(),dy->value()),before.revision,&error)) {
        statusBar()->showMessage(error,12000);
        return;
    }
    publishWorkingDocument(QStringLiteral("已插入 %1 条走线，可一次撤销；请另存新板。").arg(input->tracks.size()));
}
}

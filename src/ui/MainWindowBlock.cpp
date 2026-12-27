#include "ui/MainWindow.h"
#include "ui/BoardCanvas.h"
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

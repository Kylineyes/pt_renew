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
#include <QPlainTextEdit>
#include <QSpinBox>
#include <QStatusBar>

namespace pt {
bool MainWindow::mixedBlockAvailable() const {
    return trackPlacementUserEntryAvailable() && !m_pointer && !m_loading && !m_confirmingDiscard
        && !m_libraryBrowser->isActiveWindow() && !m_canvas->measurementMode() && !m_canvas->trackPlacementMode()
        && trackPlacement().state()==TrackPlacementState::Idle && m_canvas->document()==m_editSession.document().get()
        && !m_netlistBrowser->readingNetlist() && m_editSession.canSelectMixedBlock(m_editSession.revision(),m_netlistBrowser->netlist());
}

bool MainWindow::mixedRepeatAvailable() const {
    const auto placed=m_editSession.lastPlacedBlock();
    if (!placed || !mixedBlockAvailable() || m_canvas->definingBlock()) return false;
    for (int layer : placed->layers) if (!m_canvas->layerVisible(layer)) return false;
    return true;
}

namespace {
QPainterPath copyOutline(const BoardDocument& group,QPointF anchor) {
    QPainterPath path;
    const auto add=[&](const auto& list,PrimitiveKind kind) {
        for (qsizetype i=0;i<list.size();++i) {
            bool glyphs=false;
            path.addPath(moveOutline(group,{kind,i},glyphs));
        }
    };
    add(group.tracks,PrimitiveKind::Track); add(group.pads,PrimitiveKind::Pad); add(group.vias,PrimitiveKind::Via);
    add(group.arcs,PrimitiveKind::Arc); add(group.fills,PrimitiveKind::Fill); add(group.texts,PrimitiveKind::Text);
    return path.translated(-anchor);
}
}

void MainWindow::mixedBlockDialog(bool copying,bool repeating,const NumericValues& values) {
    const auto before=fileState();
    const auto context=m_keyContextGeneration,network=m_networkGeneration;
    const auto prior=m_editSession.lastPlacedBlock();
    const auto last=repeating ? m_editSession.lastMixedGroup() : MixedBlock{};
    const auto selection=repeating ? m_canvas->describeMixedBlock({},&last) : *m_canvas->mixedBlock();
    const auto current=[&] {
        return isCurrent(before) && mixedBlockAvailable() && context==m_keyContextGeneration && network==m_networkGeneration
            && !m_canvas->definingBlock() && (repeating ? mixedRepeatAvailable() && last==selection.records
                : m_canvas->mixedBlock() && m_canvas->mixedBlock()->records==selection.records);
    };
    if (selection.records.isEmpty() || !current()) return;
    m_canvas->setFocus(Qt::ShortcutFocusReason);
    if (!current() || focusWidget()!=m_canvas || QApplication::activeModalWidget()) return;
    BoardCommandDialog dialog(this);
    dialog.setObjectName(copying ? QStringLiteral("mixedCopyDialog") : QStringLiteral("mixedBlockDialog"));
    dialog.setWindowTitle(repeating ? QStringLiteral("重复放置 · 从末组继续") : copying ? QStringLiteral("整组复制 · 保留原位")
                                                                                   : QStringLiteral("整批移动 · 不拖动框外对象"));
    auto* form=new QFormLayout(&dialog);
    auto summary=selection.summary;
    if (repeating) summary.replace(QStringLiteral("已框选"),QStringLiteral("末组"));
    form->addRow(new QLabel(summary,&dialog));
    const auto initial=repeating ? prior->step : copying ? m_repeatOffset : QPoint{};
    auto* x=new QLineEdit(QString::number(values.value("repeatX",initial.x())),&dialog);
    auto* y=new QLineEdit(QString::number(values.value("repeatY",initial.y())),&dialog);
    QLineEdit* count=nullptr;
    if (copying) {
        const int n=values.value("repeat",values.value("repeatCount",repeating ? prior->count : m_repeatCount));
        count=new QLineEdit(QString::number(n),&dialog);
        count->setObjectName(QStringLiteral("copyCount"));
        form->addRow(QStringLiteral("新增份数（1–1000）"),count);
    }
    x->setObjectName(QStringLiteral("moveDeltaX")); y->setObjectName(QStringLiteral("moveDeltaY"));
    form->addRow(copying ? QStringLiteral("每份 ΔX（向右，mil）") : QStringLiteral("ΔX（向右为正，mil）"),x);
    form->addRow(copying ? QStringLiteral("每份 ΔY（向上，mil）") : QStringLiteral("ΔY（向上为正，mil）"),y);
    QList<BoardDocument> templates;
    QStringList names;
    int copies=0;
    std::optional<QStringList> confirmed;
    const auto inputs=[&]{ return QStringList{x->text(),y->text(),count ? count->text() : QString{}}; };
    if (copying) {
        dialog.setMinimumWidth(410);
        auto* plan=new QPlainTextEdit(&dialog);
        plan->setObjectName(QStringLiteral("copyPlan"));
        plan->setReadOnly(true);
        plan->setMaximumHeight(80);
        form->addRow(plan);
        auto* point=new QPushButton(QStringLiteral("在画布复制（25 mil 网格）"),&dialog);
        point->setObjectName(QStringLiteral("movePointer"));
        point->setAutoDefault(false);
        form->addRow(QStringLiteral("指定首份，忽略 Δ"),point);
        const auto refresh=[&,plan,point] {
            QString why;
            copies=count->text().toInt();
            templates=m_editSession.mixedCopyTemplates(selection.records,before.revision,copies,m_netlistBrowser->netlist(),&why);
            names.clear();
            QStringList allocation;
            for (const auto& group : std::as_const(templates)) {
                if (group.components.isEmpty()) break;
                QStringList row;
                for (qsizetype i=0;i<group.components.size();++i) {
                    const auto& from=before.document->components.at(selection.records.components.at(i));
                    const auto& to=group.components.at(i);
                    names.append(to.designator);
                    row.append(from.designator+QStringLiteral(" → ")+to.designator);
                }
                allocation.append(QStringLiteral("第 %1 份：").arg(allocation.size()+1)+row.join(QStringLiteral("、")));
            }
            point->setEnabled(!templates.isEmpty());
            plan->setPlainText(!why.isEmpty() ? why : names.isEmpty() ? QStringLiteral("仅复制自由图元，无须分配位号。")
                : QStringLiteral("位号分配（按原记录顺序）\n")+allocation.join('\n'));
        };
        connect(count,&QLineEdit::textChanged,&dialog,refresh);
        refresh();
        connect(point,&QPushButton::clicked,&dialog,[&] {
            if (!current() || templates.isEmpty() || count->text().toInt()!=copies || QApplication::activeModalWidget()!=&dialog) return;
            confirmed=inputs();
            dialog.done(PointerRequested);
        });
    } else form->addRow(QStringLiteral("按基点定位，忽略 Δ"),movePointerButton(dialog));
    auto* error=new QLabel(QStringLiteral("原位与目标均须通过板边和隔离检查。\n铜外框间距至少 10 mil，整批一次撤销。"),&dialog);
    error->setObjectName(QStringLiteral("moveError"));
    error->setWordWrap(true);
    form->addRow(error);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,&dialog);
    error->setTextFormat(Qt::PlainText);
    buttons->button(QDialogButtonBox::Ok)->setText(copying ? QStringLiteral("按增量复制") : QStringLiteral("按位移移动"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    form->addRow(buttons);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(m_canvas,&BoardCanvas::selectionChanged,&dialog,&QDialog::reject);
    connect(m_netlistBrowser,&NetlistBrowser::activeNetlistChanged,&dialog,&QDialog::reject);
    connect(this,&MainWindow::editingContextRefreshed,&dialog,[&] { if (!current()) dialog.reject(); });
    std::optional<QPoint> delta;
    const auto apply=[&](QPoint offset,QString& reason,BoardEditSession::Intent intent) {
        return copying ? m_editSession.copyMixedBlock(selection.records,before.revision,copies,offset,m_netlistBrowser->netlist(),&reason,intent)
                       : m_editSession.moveMixedBlock(selection.records,before.revision,offset,m_netlistBrowser->netlist(),&reason,intent);
    };
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&] {
        if (!current() || QApplication::activeModalWidget()!=&dialog) { dialog.reject(); return; }
        bool xOk=false,yOk=false;
        const QPoint proposed(x->text().toInt(&xOk),y->text().toInt(&yOk));
        QString reason;
        if (!xOk || !yOk) reason=QStringLiteral("请输入整数 mil。");
        else if (copying && count->text().toInt()!=copies) reason=QStringLiteral("新增份数与预览不符，请重新输入。");
        else if (apply(proposed,reason,BoardEditSession::Intent::Preview)) {
            confirmed=inputs();
            delta=proposed;
            dialog.accept();
            return;
        }
        error->setText(reason);
    });
    if (!current()) return;
    // 冻结确认时的输入，关框回调即使屏蔽控件信号也不能改写已预检的批次。
    const auto result=dialog.exec();
    // 模态返回后窗口可能尚未重新激活。先核对本窗的焦点归属；取点时仍须画布实际获焦。
    if (!current() || QApplication::activeModalWidget() || (focusWidget() && focusWidget()!=m_canvas)) return;
    m_canvas->setFocus(Qt::ShortcutFocusReason);
    if (!current() || focusWidget()!=m_canvas || !m_canvas->isVisible() || QApplication::activeModalWidget()) return;
    if (copying && (!confirmed || inputs()!=*confirmed || count->text().toInt()!=copies)) return;
    if (result==PointerRequested) {
        PointerMove move{{},{},selection.anchor,network,-1,false,selection.records};
        auto caption=QStringLiteral("整批移动 %1 项 · 基点 (%2, %3)")
            .arg(selection.records.free.size()+selection.records.components.size()).arg(selection.anchor.x()).arg(selection.anchor.y());
        if (copying) {
            if (templates.isEmpty()) return;
            move.repeating=repeating;
            for (const auto& group : std::as_const(templates)) move.copies.append(copyOutline(group,selection.anchor));
            caption=QStringLiteral("%1 %2 份 · 基点 (%3, %4)").arg(repeating ? QStringLiteral("末组重复") : QStringLiteral("整组复制"))
                .arg(copies).arg(selection.anchor.x()).arg(selection.anchor.y());
            if (!names.isEmpty()) caption+=QStringLiteral(" · 新位号 ")+names.mid(0,4).join(QStringLiteral("、"));
            if (names.size()>4) caption+=QStringLiteral("…共 %1 个").arg(names.size());
        }
        beginPointer({before,selection.layer,caption,move,selection.outline.translated(-selection.anchor)},context);
    } else if (result==QDialog::Accepted && delta) {
        QString reason;
        if (apply(*delta,reason,BoardEditSession::Intent::Commit))
            publishWorkingDocument(copying ? QStringLiteral("已复制 %1 份。R → R 从末组继续，Ctrl+Z 整批撤销。").arg(copies)
                                           : QStringLiteral("整批移动已提交，可用 Ctrl+Z 一次撤销。"));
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

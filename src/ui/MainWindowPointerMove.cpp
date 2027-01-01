#include "ui/MainWindow.h"
#include "application/BoardAutomation.h"
#include "application/ComponentMovePreflight.h"
#include "ui/BoardCanvas.h"
#include "ui/BoardRenderer.h"
#include "ui/NetlistBrowser.h"
#include <QApplication>
#include <QDialog>
#include <QPushButton>
#include <QStatusBar>
#include <cmath>

namespace pt {

QPushButton* MainWindow::movePointerButton(QDialog& dialog) {
    auto* button=new QPushButton(QStringLiteral("在画布移动（25 mil 网格）"),&dialog);
    button->setObjectName(QStringLiteral("movePointer"));
    button->setAutoDefault(false);
    connect(button,&QPushButton::clicked,&dialog,[&dialog] {
        if (dialog.isVisible() && QApplication::activeModalWidget()==&dialog) dialog.done(PointerRequested);
    });
    return button;
}

void MainWindow::beginPointerMove(const FileState& state,quint64 keyContext,int turns,bool mixed) {
    if (!isCurrent(state) || !state.document || m_canvas->document()!=state.document.get()
        || keyContext!=m_keyContextGeneration || m_loading || m_confirmingDiscard || QApplication::activeModalWidget()) return;
    const auto& board=*state.document;
    PointerMove move{m_canvas->selection(),m_canvas->focusedComponent(),{},m_networkGeneration,turns,mixed};
    QString caption;
    QPainterPath outline;
    int layer=1;
    bool glyphs=false;
    if (turns>=0) {
        if (!move.component || move.id || !componentPadsVisible()) return;
        const auto projection=componentProjection(board,*move.component);
        if (!projection || projection->members.isEmpty()) return;
        move.origin=projection->origin;
        for (const auto id : projection->members) {
            if (!m_canvas->layerVisible(primitiveLayer(board,id))) {
                statusBar()->showMessage(QStringLiteral("请先显示元件全部图元所在层。"),10000);
                return;
            }
            bool text=false;
            outline.addPath(moveOutline(board,id,text));
        }
        caption=QStringLiteral("移动整件 %1 · 元件原点").arg(board.components.at(*move.component).designator);
    } else {
        if (!move.id || move.component) return;
        const auto id=*move.id;
        layer=primitiveLayer(board,id);
        if (!layer || !m_canvas->layerVisible(layer)) return;
        switch (id.kind) {
        case PrimitiveKind::Track:
            if (!selectedTrackEditable()) return;
            move.origin=board.tracks.at(id.index).start;
            caption=QStringLiteral("移动整段走线 · 起点 · 宽 %1 mil").arg(board.tracks.at(id.index).width);
            break;
        case PrimitiveKind::Pad:
            move.origin=board.pads.at(id.index).center;
            caption=QStringLiteral("移动焊盘 · 中心"); break;
        case PrimitiveKind::Via:
            move.origin=board.vias.at(id.index).center;
            caption=QStringLiteral("移动过孔 · 中心"); break;
        case PrimitiveKind::Arc:
            move.origin=board.arcs.at(id.index).center;
            caption=QStringLiteral("移动圆弧 · 圆心"); break;
        case PrimitiveKind::Fill:
            move.origin=board.fills.at(id.index).rectangle.topLeft();
            caption=QStringLiteral("移动填充 · 左下角"); break;
        case PrimitiveKind::Text:
            move.origin=board.texts.at(id.index).position;
            caption=QStringLiteral("移动文字 · 基准点"); break;
        }
        caption+=QStringLiteral(" · ")+layerName(layer);
        outline=moveOutline(board,id,glyphs);
    }
    if (outline.isEmpty()) return;
    beginPointer({state,layer,caption,move,outline.translated(-move.origin),glyphs},keyContext);
}

bool MainWindow::movePointerTarget(const PointerMove& move,QPoint target,bool commit,QString& reason) {
    const auto& board=*m_pointer->state.document;
    const auto revision=m_pointer->state.revision;
    const auto delta=target-move.origin.toPoint();
    if (delta.isNull() && move.turns<=0) { reason=QStringLiteral("位置没有变化。"); return false; }
    if (move.component) {
        const auto net=m_netlistBrowser->activeFor(&board);
        if (move.mixed) {
            auto plan=BoardAutomation(m_editSession,net).movePart(*move.component,target,move.turns);
            if (!plan.preview()) { reason=plan.report(); return false; }
            return !commit || plan.apply(m_editSession,net,&reason);
        }
        const auto line=board.components.at(*move.component).sourceLine;
        auto plan=ComponentMovePreflight::check(m_editSession,net,line,delta,move.turns);
        if (!plan.ready()) { reason=plan.error(); return false; }
        return !commit || plan.apply(m_editSession,net,&reason);
    }
    const auto intent=commit ? BoardEditSession::Intent::Commit : BoardEditSession::Intent::Preview;
    if (!move.copies.isEmpty()) return m_editSession.copyMixedBlock(move.block,revision,int(move.copies.size()),delta,
        m_netlistBrowser->netlist(),&reason,intent);
    if (!move.block.isEmpty()) return m_editSession.moveMixedBlock(move.block,revision,delta,m_netlistBrowser->netlist(),&reason,intent);
    const auto id=*move.id;
    switch (id.kind) {
    case PrimitiveKind::Track:
        return m_editSession.moveTrack(id,revision,delta,&reason,intent);
    case PrimitiveKind::Via: {
        const auto& via=board.vias.at(id.index);
        return m_editSession.changeFreeVia(id,revision,target,via.diameter,via.drill,&reason,intent);
    }
    case PrimitiveKind::Pad: {
        const auto& pad=board.pads.at(id.index);
        return m_editSession.changeFreePad(id,revision,target,pad.width,pad.height,&reason,intent);
    }
    case PrimitiveKind::Arc: {
        auto arc=board.arcs.at(id.index);
        arc.center=target;
        return m_editSession.changeSilkArc(id,revision,arc,&reason,intent);
    }
    case PrimitiveKind::Fill:
        return m_editSession.changeSilkFill(id,revision,board.fills.at(id.index).rectangle.translated(delta),&reason,intent);
    case PrimitiveKind::Text: {
        auto text=board.texts.at(id.index);
        text.position=target;
        return m_editSession.changeSilkText(id,revision,text,&reason,intent);
    }
    }
    return false;
}

void MainWindow::movePointerPoint(const PointerMove& move,QPointF point,bool commit) {
    // 先验浮点原值，禁止越界点经 toPoint 取整后落回边界。左击重新取点、重新预检。
    QString reason;
    for (const auto v : {point.x(),point.y()}) {
        if (!std::isfinite(v)) { cancelPointer(); return; }
        if (std::abs(v)>1000000 || std::trunc(v)!=v) reason=QStringLiteral("目标须为 ±1000000 mil 内的整数。");
    }
    if (reason.isEmpty()) {
        if (!movePointerTarget(move,point.toPoint(),commit,reason)) {
            if (reason.isEmpty()) reason=QStringLiteral("目标或编辑历史不允许移动。");
        } else if (commit) {
            // 与连续放置不同，安装新副本时正常结束本次交互，不重新武装。
            publishWorkingDocument(move.copies.isEmpty() ? QStringLiteral("移动已提交到工作副本，可用 Ctrl+Z 整笔撤销。")
                : QStringLiteral("已复制 %1 份。R → R 从末组继续，Ctrl+Z 整批撤销。").arg(move.copies.size()));
            return;
        }
    }
    if (!move.copies.isEmpty()) {
        QPainterPath outlines;
        const auto step=point-move.origin;
        for (qsizetype i=0;i<move.copies.size();++i) {
            const auto target=point+step*qreal(i);
            if (std::abs(target.x())>3000000 || std::abs(target.y())>3000000) break;
            outlines.addPath(move.copies.at(i).translated(target));
        }
        m_canvas->showPointerPreview({point,outlines,reason});
        return;
    }
    QTransform transform;
    transform.translate(point.x(),point.y());
    if (move.turns>0) transform.rotate(move.turns*90);
    m_canvas->showPointerPreview({point,transform.map(m_pointer->localOutline),reason,m_pointer->glyphs});
}
}

#include <QFocusEvent>
#include "ui/MainWindow.h"

#include "application/CommandCatalog.h"
#include "application/ComponentMovePreflight.h"
#include "application/Version.h"
#include "io/LegacyPcbWriter.h"
#include "io/NewFile.h"
#include "ui/BoardRenderer.h"
#include <QListWidget>
#include <QIcon>
#include <QPixmap>
#include "ui/BoardCanvas.h"
#include "ui/BoardCommandDialog.h"
#include "ui/ComponentBrowser.h"
#include "ui/ComponentPreviewDialog.h"
#include "ui/LibraryBrowser.h"
#include "ui/StudioDialog.h"
#include "ui/StudioDrcDialog.h"
#include "ui/NetlistBrowser.h"
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#include <QAction>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QDir>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QSpinBox>
#include <QStatusBar>
#include <QStatusTipEvent>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCloseEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSessionManager>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QKeyEvent>
#include <QVBoxLayout>
#include <algorithm>

namespace pt {

static QString trackCreationDescription() {
    return trackPlacementUserEntryAvailable()
        ? QStringLiteral("Ctrl+N 新建空白板图。仅规范 CRLF 简单板可按 F3 放置 12 mil 自由走线，须明确选择可见顶层或底层。选中后按 Ctrl+E 修改单个端点或换层，Ctrl+B 分成两段；按住 Shift 可拖动端点，松开后确认。Ctrl+D 框选，Ctrl+Shift+B 整组移动。")
        : QStringLiteral("本版不能新增走线。");
}

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setObjectName(QStringLiteral("mainWindow"));
    setWindowTitle(QStringLiteral("PT Renew · 工作副本编辑 · 另存为新文件"));
    resize(1440, 850);
    m_canvas = new BoardCanvas(this);
    setCentralWidget(m_canvas);
    m_infoDock = new QDockWidget(QStringLiteral("原输入与工作副本"), this);
    m_infoDock->setObjectName(QStringLiteral("fileInfoDock"));
    auto* infoPanel = new QWidget(m_infoDock);
    auto* infoLayout = new QVBoxLayout(infoPanel);
    infoLayout->setContentsMargins(0, 0, 0, 0);
    m_trackAvailability = new QLabel(infoPanel);
    m_trackAvailability->setObjectName(QStringLiteral("trackPlacementAvailability"));
    m_trackAvailability->setAccessibleName(QStringLiteral("新增自由走线状态"));
    m_trackAvailability->setTextFormat(Qt::PlainText);
    m_trackAvailability->setWordWrap(true);
    infoLayout->addWidget(m_trackAvailability);
    m_infoText = new QPlainTextEdit(infoPanel);
    m_infoText->setObjectName(QStringLiteral("fileInfoText"));
    m_infoText->setReadOnly(true);
    m_infoText->setMinimumWidth(280);
    infoLayout->addWidget(m_infoText, 1);
    m_infoDock->setWidget(infoPanel);
    addDockWidget(Qt::RightDockWidgetArea, m_infoDock);
    m_selectionDock=new QDockWidget(QStringLiteral("图元属性（只读）"),this);
    m_selectionDock->setObjectName(QStringLiteral("selectionDock"));
    m_selectionText=new QPlainTextEdit(m_selectionDock);
    m_selectionText->setObjectName(QStringLiteral("selectionText"));
    m_selectionText->setReadOnly(true);
    m_selectionDock->setWidget(m_selectionText);
    addDockWidget(Qt::RightDockWidgetArea,m_selectionDock);
    splitDockWidget(m_infoDock,m_selectionDock,Qt::Vertical);
    auto* layerDock = new QDockWidget(QStringLiteral("图层显隐"), this);
    layerDock->setObjectName(QStringLiteral("layerDock"));
    auto* layers = new QListWidget(layerDock);
    layers->setObjectName(QStringLiteral("layerList"));
    for (int layer = 1; layer <= 13; ++layer) {
        auto* item = new QListWidgetItem(QStringLiteral("%1 · %2").arg(layer).arg(layerName(layer)), layers);
        item->setData(Qt::UserRole, layer);
        item->setCheckState(Qt::Checked);
        QPixmap swatch(16,16); swatch.fill(layerColor(layer)); item->setIcon(QIcon(swatch));
    }
    connect(layers, &QListWidget::itemChanged, this, [this](QListWidgetItem* item) {
        m_canvas->setLayerVisible(item->data(Qt::UserRole).toInt(), item->checkState() == Qt::Checked);
    });
    layerDock->setWidget(layers);
    addDockWidget(Qt::LeftDockWidgetArea, layerDock);
    m_componentBrowser=new ComponentBrowser(this);
    addDockWidget(Qt::LeftDockWidgetArea,m_componentBrowser);
    tabifyDockWidget(layerDock,m_componentBrowser);
    layerDock->raise();
    m_netlistBrowser=new NetlistBrowser(this);
    addDockWidget(Qt::LeftDockWidgetArea,m_netlistBrowser);
    tabifyDockWidget(m_componentBrowser,m_netlistBrowser);layerDock->raise();
    connect(m_netlistBrowser,&NetlistBrowser::activeNetlistChanged,this,[this] {
        ++m_networkGeneration;
        cancelPadPair();
        if (m_canvas->mixedBlock()) m_canvas->clearSelection();
        stopBoardKeys();
        updateEditingActions();
    });
    connect(m_netlistBrowser,&NetlistBrowser::netlistLoaded,this,[this](bool succeeded) {
        // 读取失败没有 activeNetlistChanged；同样作废读取前的块交互，重算读入期间禁用的入口。
        if (!succeeded && m_editSession.canSelectMixedBlock(m_editSession.revision(),nullptr)) {
            if (m_canvas->mixedBlock()) m_canvas->clearSelection();
            else updateEditingActions();
        }
    });
    connect(m_netlistBrowser,&NetlistBrowser::sourceContextChanging,this,&MainWindow::cancelPadPair);
    connect(m_netlistBrowser,&NetlistBrowser::padsHighlighted,this,[this] { cancelPadPair(); });
    connect(m_netlistBrowser,&NetlistBrowser::padsHighlighted,m_canvas,&BoardCanvas::setNetPads);
    connect(m_netlistBrowser,&NetlistBrowser::padActivated,this,[this](qsizetype index) {
        if (m_canvas->focusPad(index)) m_canvas->setFocus(Qt::ShortcutFocusReason);
    });
    connect(m_netlistBrowser,&NetlistBrowser::primitiveActivated,this,[this](PrimitiveId id) {
        if (m_canvas->focusPrimitive(id)) {
            m_selectionDock->show();m_selectionDock->raise();
            m_canvas->setFocus(Qt::ShortcutFocusReason);
            if (!m_loading) statusBar()->showMessage(QStringLiteral("已定位未覆盖图元；仅改变视图与选择，隐藏图层保持关闭。"),8000);
        }
    });
    m_measureDock=new QDockWidget(QStringLiteral("两点测量（只读）"),this);
    m_measureDock->setObjectName(QStringLiteral("measureDock"));
    m_measureText=new QPlainTextEdit(m_measureDock);
    m_measureText->setObjectName(QStringLiteral("measureText"));
    m_measureText->setReadOnly(true);
    m_measureDock->setWidget(m_measureText);
    addDockWidget(Qt::RightDockWidgetArea,m_measureDock);
    tabifyDockWidget(m_selectionDock,m_measureDock);
    m_selectionDock->raise();
    m_viewStatus = new QLabel(this);
    m_viewStatus->setObjectName(QStringLiteral("viewStatus"));
    statusBar()->addPermanentWidget(m_viewStatus);
    m_libraryBrowser=new LibraryBrowser(this);
    createMenus();
    auto* grid = m_actions.value(QStringLiteral("grid.snap"));
    auto* endpoints = m_actions.value(QStringLiteral("grid.endpoint"));
    connect(grid, &QAction::toggled, m_canvas, &BoardCanvas::setTrackGridSnapEnabled);
    connect(endpoints, &QAction::toggled, m_canvas, &BoardCanvas::setTrackEndpointSnapEnabled);
    m_trackDock = new QDockWidget(QStringLiteral("走线取点（整数 mil）"), this);
    m_trackDock->setObjectName(QStringLiteral("trackPlacementDock"));
    auto* trackPanel = new QWidget(m_trackDock);
    auto* trackLayout = new QFormLayout(trackPanel);
    m_trackStatus = new QLabel(trackPanel);
    // 预览坐标的字数不能推动停靠区变宽，否则同一屏幕点会对应不同板坐标。
    m_trackStatus->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_trackStatus->setWordWrap(true);
    m_trackStatus->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    m_trackStatus->setObjectName(QStringLiteral("trackPlacementStatus"));
    auto* details = new QScrollArea(trackPanel);
    details->setFrameShape(QFrame::NoFrame);
    details->setWidgetResizable(true);
    details->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    details->setMinimumHeight(140);
    details->setWidget(m_trackStatus);
    trackLayout->addRow(details);
    auto* x = new QLineEdit(trackPanel); x->setObjectName(QStringLiteral("trackPointX"));
    auto* y = new QLineEdit(trackPanel); y->setObjectName(QStringLiteral("trackPointY"));
    trackLayout->addRow(QStringLiteral("X（整数 mil）："), x);
    trackLayout->addRow(QStringLiteral("Y（整数 mil）："), y);
    auto* pick = new QPushButton(QStringLiteral("使用此点（起点 / 终点预览）"), trackPanel);
    pick->setObjectName(QStringLiteral("trackPointPick")); trackLayout->addRow(pick);
    auto* back = new QPushButton(QStringLiteral("退回一点"), trackPanel);
    back->setObjectName(QStringLiteral("trackPolylineBack"));
    trackLayout->addRow(back);
    back->hide();
    connect(back, &QPushButton::clicked, this, [this] {
        if (!trackPlacement().isPolyline() || !checkTrackPlacementContext(nullptr)) return;
        m_trackPlacement.removeVertex();
        syncPolylineFields();
        m_startSnapInfo.clear();
        m_endInput = EndInput::Canvas;
        syncTrackPlacement();
        m_canvas->setFocus(Qt::ShortcutFocusReason);
    });
    auto* commit = new QPushButton(QStringLiteral("确认提交预览"), trackPanel);
    commit->setObjectName(QStringLiteral("trackPlacementCommit")); commit->setEnabled(false);
    trackLayout->addRow(commit);
    connect(commit, &QPushButton::clicked, this, [this] {
        QString error;
        if (!commitTrackPlacement(&error)) m_trackStatus->setText(error);
    });
    auto* cancel = new QPushButton(QStringLiteral("取消放置"), trackPanel);
    cancel->setObjectName(QStringLiteral("trackPlacementCancel")); trackLayout->addRow(cancel);
    connect(cancel, &QPushButton::clicked, this, &MainWindow::cancelInteraction);
    const auto pointEdited = [this] {
        if (trackPlacement().state() != TrackPlacementState::WaitingForEnd || m_endInput == EndInput::PanelEditing) return;
        m_endInput = EndInput::PanelEditing;
        m_trackPlacement.clearEndPreview();
        syncTrackPlacement();
    };
    connect(x, &QLineEdit::textChanged, this, pointEdited);
    connect(y, &QLineEdit::textChanged, this, pointEdited);
    connect(pick, &QPushButton::clicked, this, [this, x, y, pointEdited] {
        pointEdited();
        bool xOk = false, yOk = false;
        const auto px = x->text().toLongLong(&xOk), py = y->text().toLongLong(&yOk);
        QString error;
        if (!xOk || !yOk || px < -1000000 || px > 1000000 || py < -1000000 || py > 1000000)
            error = QStringLiteral("请输入 ±1000000 范围内的整数 mil，不接受小数或非有限值。");
        else if (trackPlacement().isPolyline())
            appendPolylinePoint({qreal(px), qreal(py)}, QStringLiteral("（面板）"), &error);
        else if (trackPlacement().state() == TrackPlacementState::WaitingForStart)
            setTrackPlacementStart({qreal(px), qreal(py)}, &error);
        else previewEndFrom({qreal(px), qreal(py)}, EndInput::PanelPicked, &error);
        if (!error.isEmpty()) {
            syncTrackPlacement();
            m_trackStatus->setText(error + QLatin1Char('\n') + m_trackStatus->text());
        }
    });
    m_trackDock->setWidget(trackPanel); addDockWidget(Qt::RightDockWidgetArea, m_trackDock);
    m_trackDock->hide();
    connect(m_trackDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (!visible) cancelTrackPlacement();
    });
    clearFileInfo();
    updateViewStatus();
    updateSelectionInfo();
    updateMeasurementInfo();
    connect(m_componentBrowser,&ComponentBrowser::componentActivated,this,[this](qsizetype index) {
        if (m_canvas->focusComponent(index)) {
            m_canvas->setFocus(Qt::ShortcutFocusReason);
            if (!m_loading) statusBar()->showMessage(QStringLiteral("已定位元件，仅改变视图，不移动元件。"),8000);
        }
    });
    connect(m_canvas,&BoardCanvas::padPairPoint,this,&MainWindow::padPairPoint);
    connect(m_canvas,&BoardCanvas::padPairStartRequested,this,[this] { executeCommand("netlist.pair.preview"); });
    connect(m_canvas,&BoardCanvas::padPairCommitRequested,this,[this] { executeCommand("netlist.pair.commit"); });
    connect(m_canvas,&BoardCanvas::padPairBackRequested,this,[this] { executeCommand("netlist.pair.back"); });
    connect(m_canvas,&BoardCanvas::padPairHoverEnded,this,[this] { if (m_routePreview.active()) syncRoutePreview(); });
    connect(m_canvas,&BoardCanvas::pointerPoint,this,&MainWindow::pointerPoint);
    connect(m_canvas,&BoardCanvas::interactionCancelRequested,this,[this] {
        cancelPadPair();
        // 只放行本次提交安装新副本时的第一次取消。刷新中再次换板、定位等仍须退出。
        if (m_pointer && m_pointer->installing) {
            m_pointer->installing=false;
            m_canvas->setPointerTool({});
        } else cancelPointer();
        cancelTrackPlacement();
    });
    connect(m_canvas, &BoardCanvas::trackPlacementContextChanged, this, [this] {
        cancelPadPair();
        cancelPointer();
        if (trackPlacement().state() != TrackPlacementState::Idle) checkTrackPlacementContext(nullptr);
    });
    connect(m_canvas, &BoardCanvas::endpointDropped, this,
            [this](bool start, QPointF point, QPointF raw, qsizetype index) {
        if (!selectedSimpleTrackEditable()) return;
        for (const auto value : {point.x(), point.y()}) {
            if (!(value >= -1000000 && value <= 1000000) || value != int(value)) {
                statusBar()->showMessage(QStringLiteral("拖动需落在范围内的整数 mil 坐标。请开启网格吸附或用 Ctrl+E 输入。"), 10000);
                return;
            }
        }
        editTrackDialog(start ? TrackEndpoint::Start : TrackEndpoint::End, point, trackPickDetail(point, raw, index));
    });
    connect(m_canvas, &BoardCanvas::trackPlacementPointPicked, this, [this](QPointF point, QPointF raw, qsizetype index) {
        QString error;
        const bool snap = usingTrackSnap();
        if (trackPlacement().isPolyline()) {
            if (trackPlacement().polylineFull()) return;
            const auto detail = QLatin1Char('\n') + trackPickDetail(point, raw, index);
            if (!appendPolylinePoint(point, detail, &error)) {
                m_trackStatus->setText(error + QLatin1Char('\n') + m_trackStatus->text());
                if (!m_loading) statusBar()->showMessage(error, 10000);
            }
            return;
        }
        const bool confirm = snap && trackPlacement().state() == TrackPlacementState::WaitingForEnd;
        if (snap) {
            auto& detail = confirm ? m_endSnapInfo : m_startSnapInfo;
            detail = QLatin1Char('\n') + trackPickDetail(point, raw, index);
        }
        if (confirm) m_trackPlacement.clearEndPreview();
        if (!(confirm ? previewEndFrom(point, EndInput::CanvasPicked, &error) : pickTrackPlacementPoint(point, &error))) {
            const auto message = m_actions.value(QStringLiteral("grid.snap"))->isChecked()
                ? error : error + QStringLiteral(" 画布没有网格捕捉或取整，可在网格菜单开启吸附。");
            m_trackStatus->setText(m_trackStatus->text() + QLatin1Char('\n') + message);
            statusBar()->showMessage(message, 10000);
        }
    });
    connect(m_canvas, &BoardCanvas::trackHoverEnded, this, [this] {
        if (!trackPlacement().isPolyline()) return;
        m_trackPlacement.clearEndPreview();
        syncTrackPlacement();
    });
    connect(m_canvas, &BoardCanvas::trackPlacementEndPreviewed, this, [this](QPointF point) {
        if (m_endInput == EndInput::Canvas && trackPlacement().state() == TrackPlacementState::WaitingForEnd)
            previewTrackPlacementEnd(point);
    });
    connect(m_canvas,&BoardCanvas::measurementChanged,this,&MainWindow::updateMeasurementInfo);
    connect(m_canvas, &BoardCanvas::selectionChanged, this, [this] {
        stopBoardKeys();
        if (m_pointer && std::holds_alternative<PointerMove>(m_pointer->placement)) cancelPointer();
    });
    connect(m_canvas, &BoardCanvas::selectionChanged, this, &MainWindow::updateSelectionInfo);
    connect(m_canvas, &BoardCanvas::selectionChanged, this, &MainWindow::updateViewStatus);
    connect(m_canvas, &BoardCanvas::legacyMenuRequested, this, &MainWindow::showLegacyMenu);
    connect(m_canvas, &BoardCanvas::viewChanged, this, &MainWindow::updateViewStatus);
    connect(qApp, &QGuiApplication::commitDataRequest, this, [this](QSessionManager& manager) {
        if (!m_editSession.dirty()) return;
        if (!invalidatePendingLoad() || !manager.allowsInteraction() || !confirmDiscard()) manager.cancel();
    });
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget*,QWidget* now) {
        // 选块命令通知期间焦点转交其它面板，即便马上回到画布，也不复用旧请求。
        if (m_pointerCommand && (m_canvas->mixedBlock() || m_editSession.lastPlacedBlock())
            && now && now!=m_canvas && now->window()==this) stopBoardKeys();
        if (QApplication::activeModalWidget() || m_libraryBrowser->isActiveWindow()) cancelTrackPlacement();
        updateEditingActions();
    });
    qApp->installEventFilter(this);
    m_canvas->setFocus();
}

MainWindow::~MainWindow() {
    // QWidget 析构会改变全局焦点；成员销毁前先解除依赖编辑会话和菜单的回调。
    qApp->removeEventFilter(this);
    disconnect(qApp, nullptr, this, nullptr);
    disconnect(m_trackDock, nullptr, this, nullptr);
    if (m_padPairDock) disconnect(m_padPairDock,nullptr,this,nullptr);
    disconnect(m_canvas, nullptr, this, nullptr);
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (m_padPairContext) {
        const auto type=event->type();
        auto* widget=qobject_cast<QWidget*>(watched);
        // 仅允许完成候选打开本窗网络菜单；文本输入、其它弹窗与普通失焦仍立即作废。
        const bool commitMenu=m_routePreview.candidate().completed && type==QEvent::FocusOut
            && static_cast<QFocusEvent*>(event)->reason()==Qt::PopupFocusReason;
        if ((watched==m_canvas && ((type==QEvent::FocusOut && !commitMenu) || type==QEvent::Hide || type==QEvent::WindowDeactivate))
            || (watched==this && type==QEvent::WindowDeactivate)
            || (type==QEvent::Show && qobject_cast<QMenu*>(watched) && watched!=m_menus.value("N"))
            || (type==QEvent::Show && widget && widget->isWindow() && widget->windowModality()!=Qt::NonModal))
            cancelPadPair();
    }
    if (m_pointer) {
        const auto type=event->type();
        if (watched==m_canvas && type==QEvent::KeyPress) {
            auto* key=static_cast<QKeyEvent*>(event);
            auto* move=std::get_if<PointerMove>(&m_pointer->placement);
            if (move && move->component && key->key()==Qt::Key_R && key->modifiers()==Qt::NoModifier) {
                if (!key->isAutoRepeat() && !m_pointerBusy && !m_pointerCommand && pointerCurrent() && m_canvas->hasFocus()) {
                    move->turns=(move->turns+1)%4;
                    m_canvas->setPointerTurns(move->turns);
                }
                return true;
            }
        }
        if (watched==m_canvas && (m_pointerBusy || m_pointerCommand)
            && (type==QEvent::MouseButtonPress || type==QEvent::MouseButtonDblClick)) return true;
        if ((watched==m_canvas && (type==QEvent::FocusOut || type==QEvent::Hide || type==QEvent::WindowDeactivate))
            || (watched==this && type==QEvent::WindowDeactivate)) cancelPointer();
        else if (type==QEvent::Show) {
            auto* widget=qobject_cast<QWidget*>(watched);
            if (widget && widget->isWindow() && widget->windowModality()!=Qt::NonModal) cancelPointer();
        }
    }
    if (watched==m_canvas && (m_boardQueue.remainingKeys() || !m_notifyingBoardKey.isEmpty())) {
        if (event->type()==QEvent::FocusOut || event->type()==QEvent::MouseButtonPress || event->type()==QEvent::Hide
            || event->type()==QEvent::WindowDeactivate || event->type()==QEvent::Wheel) stopBoardKeys();
        else if (event->type()==QEvent::KeyPress) {
            const int code=static_cast<QKeyEvent*>(event)->key();
            if (code!=Qt::Key_Control && code!=Qt::Key_Shift && code!=Qt::Key_Alt) stopBoardKeys();
        }
    }
    if (watched == this && event->type() == QEvent::StatusTip) {
        // 收起菜单发来的空提示只能清除自己的文字，不能清掉嵌套事件循环中交付的读取结果。
        const auto tip = static_cast<QStatusTipEvent*>(event)->tip();
        if (m_loading || (tip.isEmpty() && statusBar()->currentMessage() != m_statusTip)) return true;
        m_statusTip = tip;
    }
    if (watched == m_canvas && trackPlacement().isPolyline() && event->type() == QEvent::KeyPress) {
        auto* key = static_cast<QKeyEvent*>(event);
        if (key->modifiers() == Qt::NoModifier && key->key() == Qt::Key_Backspace) {
            if (!key->isAutoRepeat()) m_trackDock->findChild<QPushButton*>(QStringLiteral("trackPolylineBack"))->click();
            return true;
        }
    }
    if (trackPlacement().state() != TrackPlacementState::Idle && event->type() == QEvent::KeyPress
        && (qobject_cast<QMenu*>(watched) || watched == menuBar())) {
        auto* key = static_cast<QKeyEvent*>(event);
        if (key->key() == Qt::Key_Escape && key->modifiers() == Qt::NoModifier) cancelInteraction();
    }
    if (trackPlacement().state() != TrackPlacementState::Idle) {
        auto* widget = qobject_cast<QWidget*>(watched);
        if (event->type() == QEvent::Show && widget && widget->isWindow()
            && widget->windowModality() != Qt::NonModal) cancelTrackPlacement();
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::cancelTrackPlacement() {
    if (m_canvas->definingBlock()) m_canvas->clearSelection();
    m_canvas->cancelEndpointDrag();
    if (trackPlacement().state() == TrackPlacementState::Idle && !m_canvas->trackPlacementMode()) return;
    m_trackPlacement.cancel();
    syncTrackPlacement();
}

void MainWindow::cancelInteraction() {
    cancelPadPair();
    cancelPointer();
    cancelTrackPlacement();
    m_canvas->setMeasurementMode(false);
    m_canvas->clearSelection();
}

QString MainWindow::trackPickDetail(QPointF point, QPointF raw, qsizetype index) const {
    const auto source = index >= 0 ? QStringLiteral("端点 #%1").arg(index + 1)
        : m_actions.value(QStringLiteral("grid.snap"))->isChecked() ? QStringLiteral("网格") : QStringLiteral("原点位");
    return QStringLiteral("%1：原 (%2, %3)，Δ (%4, %5)").arg(source)
        .arg(raw.x(), 0, 'f', 2).arg(raw.y(), 0, 'f', 2)
        .arg(point.x() - raw.x(), 0, 'f', 2).arg(point.y() - raw.y(), 0, 'f', 2);
}

bool MainWindow::usingTrackSnap() const {
    return m_actions.value(QStringLiteral("grid.snap"))->isChecked()
        || m_actions.value(QStringLiteral("grid.endpoint"))->isChecked();
}

void MainWindow::syncPolylineFields() {
    const auto last = trackPlacement().startPoint();
    auto* x = m_trackDock->findChild<QLineEdit*>(QStringLiteral("trackPointX"));
    auto* y = m_trackDock->findChild<QLineEdit*>(QStringLiteral("trackPointY"));
    // 由画布或退点同步的坐标不是待确认的新输入。
    const QSignalBlocker blockX(x), blockY(y);
    x->setText(last ? QString::number(int(last->x())) : QString());
    y->setText(last ? QString::number(int(last->y())) : QString());
}

void MainWindow::syncTrackPlacement() {
    const auto& placement = trackPlacement();
    const bool active = placement.state() != TrackPlacementState::Idle;
    if (placement.state() != TrackPlacementState::WaitingForEnd) {
        m_endInput = EndInput::Canvas;
        m_startSnapInfo.clear();
    }
    if (m_endInput != EndInput::CanvasPicked || !placement.previewEndPoint()) m_endSnapInfo.clear();
    const bool polyline = placement.isPolyline();
    const bool full = placement.polylineFull();
    const auto segments = qMax<qsizetype>(0, placement.vertices().size() - 1);
    m_canvas->setTrackPlacementPreview(active, placement.width(), placement.layer(),
                                      placement.startPoint(), placement.previewEndPoint(), placement.vertices());
    if (m_trackStatus) {
        QString text = active ? QStringLiteral("%1 mil · 层 %2 · %3\n画布：%4%5。面板不吸附。")
            .arg(placement.width()).arg(placement.layer())
            .arg(polyline ? QStringLiteral("折线已定 %1 段").arg(segments)
                 : placement.state() == TrackPlacementState::WaitingForStart
                ? QStringLiteral("等待起点") : usingTrackSnap() ? QStringLiteral("选终点后确认提交")
                    : QStringLiteral("输入终点预览后确认提交；画布第二次单击直接提交"))
            .arg(m_actions.value(QStringLiteral("grid.endpoint"))->isChecked() ? QStringLiteral("同层端点优先，") : QString(),
                 m_actions.value(QStringLiteral("grid.snap"))->isChecked() ? QStringLiteral("吸附 25 mil 网格") : QStringLiteral("不取整"))
            : QStringLiteral("放置已结束；没有待提交预览。");
        const auto pointText = [](QPointF p) { return QStringLiteral("(%1, %2) mil").arg(p.x(), 0, 'f', 0).arg(p.y(), 0, 'f', 0); };
        if (full) text += QStringLiteral("\n已达段数或板图容量上限，请提交或退回一点。");
        else if (polyline && !placement.startPoint()) text += QStringLiteral("\n请选起点，再沿水平、垂直或 45° 取点。");
        else if (polyline && m_endInput == EndInput::Canvas)
            text += QStringLiteral("\n水平、垂直或 45°；Backspace 退一点。悬停不提交。");
        if (placement.startPoint()) text += (polyline ? QStringLiteral("\n已定末点：") : QStringLiteral("\n起点："))
            + pointText(*placement.startPoint()) + m_startSnapInfo;
        if (m_endInput == EndInput::PanelEditing) text += polyline ? QStringLiteral("\n请点“加入此点”确认输入。")
                                                                : QStringLiteral("\n请点“使用此点”重新预览；悬停不会替换输入。");
        if (m_endInput == EndInput::InvalidVertex) text += QStringLiteral("\n取点无效，请重选或退回一点。");
        if (placement.previewEndPoint()) {
            text += QStringLiteral("\n预览终点：") + pointText(*placement.previewEndPoint());
            if (m_endInput == EndInput::CanvasPicked) text += QStringLiteral("（画布已选定）") + m_endSnapInfo;
            if (m_endInput == EndInput::PanelPicked) text += QStringLiteral("（面板已选定，悬停不改变）");
        }
        m_trackStatus->setText(text);
    }
    if (m_trackDock) {
        auto* commit = m_trackDock->findChild<QPushButton*>(QStringLiteral("trackPlacementCommit"));
        auto* pick = m_trackDock->findChild<QPushButton*>(QStringLiteral("trackPointPick"));
        auto* back = m_trackDock->findChild<QPushButton*>(QStringLiteral("trackPolylineBack"));
        back->setVisible(polyline);
        back->setEnabled(!placement.vertices().isEmpty());
        pick->setEnabled(!full);
        m_trackDock->findChild<QLineEdit*>(QStringLiteral("trackPointX"))->setReadOnly(full);
        m_trackDock->findChild<QLineEdit*>(QStringLiteral("trackPointY"))->setReadOnly(full);
        pick->setText(polyline ? QStringLiteral("加入此点") : QStringLiteral("使用此点（起点 / 终点预览）"));
        commit->setText(polyline ? QStringLiteral("提交折线（%1 段）").arg(segments) : QStringLiteral("确认提交预览"));
        commit->setEnabled(polyline ? segments > 0 && m_endInput == EndInput::Canvas
            : active && placement.previewEndPoint().has_value() && (!usingTrackSnap() || m_endInput != EndInput::Canvas));
    }
    updateEditingActions(); updateViewStatus();
}

bool MainWindow::checkTrackPlacementContext(QString* error) {
    const bool visible = m_canvas->document() == m_editSession.document().get()
        && !m_loading && !QApplication::activeModalWidget() && !m_libraryBrowser->isActiveWindow()
        && m_canvas->layerVisible(trackPlacement().layer());
    const bool valid = m_trackPlacement.checkContext(visible);
    if (!valid && error) *error = QStringLiteral("放置上下文已失效，预览已取消。");
    if (!valid) syncTrackPlacement();
    return valid;
}

bool MainWindow::beginTrackPlacement(int width, int layer, QString* error) {
    return startPlacement(width, layer, false, error);
}

bool MainWindow::startPlacement(int width, int layer, bool polyline, QString* error) {
    if (error) error->clear();
    if (m_pointer || m_pointerBusy || m_loading || QApplication::activeModalWidget() || m_libraryBrowser->isActiveWindow()
        || m_canvas->document() != m_editSession.document().get()) {
        if (error) *error = QStringLiteral("请在当前板图工作区、无模态窗口且读取结束后开始放置。");
        return false;
    }
    if (!m_trackPlacement.begin(width, layer, m_canvas->layerVisible(layer), error, polyline)) return false;
    if (polyline) syncPolylineFields();
    m_canvas->setMeasurementMode(false); m_canvas->clearMeasurement(); m_canvas->clearSelection();
    syncTrackPlacement();
    m_trackDock->show(); m_trackDock->raise();
    m_canvas->setFocus(Qt::ShortcutFocusReason);
    return true;
}

bool MainWindow::setTrackPlacementStart(QPointF point, QString* error) {
    if (error) error->clear();
    if (!checkTrackPlacementContext(error)) return false;
    const bool success = m_trackPlacement.setStart(point, true, error);
    if (success) m_endInput = EndInput::Canvas;
    syncTrackPlacement(); return success;
}

bool MainWindow::previewTrackPlacementEnd(QPointF point, QString* error) {
    return previewEndFrom(point, EndInput::Canvas, error);
}

bool MainWindow::previewEndFrom(QPointF point, EndInput input, QString* error) {
    if (error) error->clear();
    if (!checkTrackPlacementContext(error)) return false;
    const bool success = m_trackPlacement.previewEnd(point, true, error);
    if (success) m_endInput = input;
    syncTrackPlacement(); return success;
}

bool MainWindow::appendPolylinePoint(QPointF point, const QString& detail, QString* error) {
    if (!checkTrackPlacementContext(error)) return false;
    if (trackPlacement().polylineFull()) {
        if (error) *error = QStringLiteral("已达段数或板图容量上限，请提交或退回一点。");
        return false;
    }
    const bool success = m_trackPlacement.appendVertex(point, true, error);
    m_endInput = success ? EndInput::Canvas : EndInput::InvalidVertex;
    if (success) {
        m_startSnapInfo = detail;
        syncPolylineFields();
    }
    syncTrackPlacement();
    return success;
}

bool MainWindow::commitTrackPlacement(QString* error) {
    if (error) error->clear();
    if (!checkTrackPlacementContext(error)) return false;
    if (trackPlacement().isPolyline() && m_endInput != EndInput::Canvas) {
        if (error) *error = QStringLiteral("请先确认点位或退回一点。");
        return false;
    }
    const bool success = m_trackPlacement.commit(true, error);
    syncTrackPlacement();
    if (success) publishWorkingDocument();
    return success;
}

bool MainWindow::pickTrackPlacementPoint(QPointF point, QString* error) {
    if (trackPlacement().isPolyline()) return appendPolylinePoint(point, {}, error);
    if (trackPlacement().state() == TrackPlacementState::WaitingForStart) return setTrackPlacementStart(point, error);
    return previewTrackPlacementEnd(point, error) && commitTrackPlacement(error);
}

QString MainWindow::trackPlacementEntryRejection(bool requireNonModal) const {
    if (m_pointer) return QStringLiteral("请先按 Esc 退出画布连续放置。");
    if (!trackPlacementUserEntryAvailable()) return QStringLiteral("当前版本未开放正式新增走线。");
    if (m_editSession.hasRecordEdits()) return QStringLiteral("请先另存重开增删图元的板图，或撤销全部增删。");
    if (m_editSession.hasWidthEdits()) return QStringLiteral("线宽修改须另存重开或全部撤销后才能新增走线。");
    if (m_loading) return QStringLiteral("板图正在读取，请等待读取结束再新增走线。");
    if (m_libraryBrowser->isActiveWindow()) return QStringLiteral("库预览不能新增板图走线，请返回主板窗口。");
    const auto& original = m_editSession.original();
    if (!original) return QStringLiteral("请先载入适用的 PCB 板图再新增走线。");
    if (!original->sourceContext.isEmpty()) return QStringLiteral("库预览不能新增板图走线。");
    if (m_canvas->document() != m_editSession.document().get())
        return QStringLiteral("当前视图不是正在编辑的板图，不能新增走线。");
    if (requireNonModal && QApplication::activeModalWidget()) return QStringLiteral("请先关闭当前对话框再新增走线。");
    if (m_trackPolicyOriginal.lock() != original) return QStringLiteral("尚未核验当前原输入，不能新增走线。");
    if (!m_trackPolicyRejection.isEmpty()) return m_trackPolicyRejection;
    return TrackCreationPolicy::capacityRejection(*m_editSession.document());
}

void MainWindow::trackPlacementDialog() {
    const auto reason = trackPlacementEntryRejection();
    if (!reason.isEmpty()) { statusBar()->showMessage(reason, 10000); return; }
    const auto original = m_editSession.original();
    const auto document = m_editSession.document();
    const auto revision = m_editSession.revision();
    const auto generation = m_loadGeneration;
    cancelInteraction();
    QDialog dialog(this); dialog.setObjectName(QStringLiteral("trackPlacementDialog"));
    dialog.setWindowTitle(QStringLiteral("放置自由走线：明确参数"));
    auto* layout = new QFormLayout(&dialog);
    auto* width = new QLineEdit(QString::number(TrackCreationPolicy::widthMil), &dialog);
    width->setObjectName(QStringLiteral("trackWidth")); width->setReadOnly(true);
    auto* layer = new QLineEdit(&dialog); layer->setObjectName(QStringLiteral("trackLayer"));
    layout->addRow(QStringLiteral("宽度（固定 mil）："), width);
    layout->addRow(QStringLiteral("铜层（顶层 1 / 底层 6）："), layer);
    auto* grid = m_actions.value(QStringLiteral("grid.snap"));
    auto* endpoints = m_actions.value(QStringLiteral("grid.endpoint"));
    auto* gridChoice = new QCheckBox(QStringLiteral("吸附 25 mil 网格（推荐鼠标绘制）"), &dialog);
    gridChoice->setObjectName(QStringLiteral("trackGridSnap"));
    gridChoice->setChecked(grid->isChecked());
    auto* endpointChoice = new QCheckBox(QStringLiteral("优先吸附同层走线端点（10 像素）"), &dialog);
    endpointChoice->setObjectName(QStringLiteral("trackEndpointSnap"));
    endpointChoice->setChecked(endpoints->isChecked());
    layout->addRow(gridChoice);
    layout->addRow(endpointChoice);
    auto* polyline = new QCheckBox(QStringLiteral("连续折线（水平、垂直或 45°，整条提交）"), &dialog);
    polyline->setObjectName(QStringLiteral("trackPolyline"));
    layout->addRow(polyline);
    layer->setFocus();
    auto* message = new QLabel(QStringLiteral("仅支持规范 CRLF 简单板。单段吸附后需确认。折线逐点选定，不避障、不检查网络。面板不吸附。"), &dialog);
    message->setObjectName(QStringLiteral("trackPlacementParametersMessage"));
    message->setWordWrap(true); layout->addRow(message);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("开始取点"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消")); layout->addRow(buttons);
    int selectedLayer = 0;
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        bool layerOk = false;
        selectedLayer = layer->text().toInt(&layerOk);
        if (!layerOk || !TrackCreationPolicy::acceptsLayer(selectedLayer) || !m_canvas->layerVisible(selectedLayer)) {
            message->setText(QStringLiteral("请明确选择可见的顶层 1 或底层 6。")); return;
        }
        dialog.accept();
    });
    if (dialog.exec() != QDialog::Accepted) return;
    if (original != m_editSession.original() || document != m_editSession.document()
        || revision != m_editSession.revision() || generation != m_loadGeneration) {
        // 新读取尚未交付时，过期参数不能把持续加载提示换成旧命令的临时消息。
        if (!m_loading) statusBar()->showMessage(QStringLiteral("选择参数期间板图或读取状态已变化，请重新开始放置。"), 10000);
        return;
    }
    auto error = trackPlacementEntryRejection();
    if (error.isEmpty()) {
        if (!TrackCreationPolicy::acceptsLayer(selectedLayer) || !m_canvas->layerVisible(selectedLayer))
            error = QStringLiteral("请选择可见的顶层 1 或底层 6 后重新开始放置。");
        else {
            const auto before = fileState();
            grid->setChecked(gridChoice->isChecked());
            if (!isCurrent(before)) return;
            endpoints->setChecked(endpointChoice->isChecked());
            if (!isCurrent(before)) return;
            if (startPlacement(TrackCreationPolicy::widthMil, selectedLayer, polyline->isChecked(), &error)) return;
        }
    }
    statusBar()->showMessage(error, 10000);
}

void MainWindow::createMenus() {
    menuBar()->setNativeMenuBar(false);
    for (const auto& spec : commandCatalog()) {
        auto* menu = menuBar()->addMenu(spec.title);
        menu->setObjectName(QStringLiteral("menu.") + spec.key);
        menu->setToolTipsVisible(true);
        m_menus.insert(spec.key, menu);
        if (spec.key=="B" || spec.key=="C" || spec.key=="J" || spec.key=="M" || spec.key=="R" || spec.key=="U") {
            connect(menu,&QMenu::aboutToShow,menu,[menu] {
                const auto font=menu->fontMetrics();
                int titleWidth=0,shortcutWidth=0;
                for (const auto* item : menu->actions()) {
                    titleWidth=qMax(titleWidth,font.horizontalAdvance(item->text()));
                    shortcutWidth=qMax(shortcutWidth,font.horizontalAdvance(item->shortcut().toString(QKeySequence::NativeText)));
                }
                menu->setMinimumWidth(titleWidth+shortcutWidth+5*font.height());
            });
        }
        for (const auto& command : spec.commands) {
            QAction* action = m_actions.value(command.id, nullptr);
            if (!action) {
                action = new QAction(command.text, this);
                action->setObjectName(command.id);
                action->setEnabled(command.implemented);
                action->setCheckable(command.checkable);
                if (command.checkable) action->setChecked(command.id==QStringLiteral("view.grid"));
                QList<QKeySequence> keys;
                for (const auto& shortcut : command.shortcuts) {
                    keys.append(QKeySequence(shortcut, QKeySequence::PortableText));
                }
                action->setShortcuts(keys);
                action->setShortcutContext(Qt::WindowShortcut);
                const bool canvasShortcut = command.id.startsWith(QStringLiteral("selection."))
                    || command.id == QStringLiteral("measure.toggle") || command.id == QStringLiteral("measure.snap")
                    || command.id == QStringLiteral("jump.origin") || command.id == QStringLiteral("delete.track")
                    || command.id == QStringLiteral("edit.undo") || command.id == QStringLiteral("edit.redo")
                    || command.id == QStringLiteral("place.pad") || command.id == QStringLiteral("edit.track") || command.id == QStringLiteral("place.track")
                    || command.id == QStringLiteral("move.preview") || command.id == QStringLiteral("move.break")
                    || command.id == QStringLiteral("netlist.identify") || command.id == QStringLiteral("netlist.pair")
                    || command.id.startsWith(QStringLiteral("block."));
                if (canvasShortcut) {
                    action->setShortcutContext(Qt::WidgetShortcut);
                    m_canvas->addAction(action);
                }
                if (!command.implemented) {
                    action->setText(command.text + QStringLiteral("（未实现）"));
                    action->setToolTip(QStringLiteral("已保留命令入口，当前阶段尚未实现此业务。"));
                } else if (command.id == QStringLiteral("edit.repeat") || command.id==QStringLiteral("jump.pad")) {
                    action->setToolTip(command.id=="jump.pad" ? QStringLiteral("按位号-脚名或自由焊盘名居中，不含过孔。")
                        : QStringLiteral("按上次放置的单段走线、自由丝印、隔离盘孔或混合块末组累计偏移。"));
                    action->setStatusTip(action->toolTip());
                } else if (command.id == QStringLiteral("file.studio")) {
                    action->setToolTip(QStringLiteral("打开与当前板图、网表和编辑历史隔离的独立画板项目。"));
                    action->setStatusTip(action->toolTip());
                }
                connect(action, &QAction::triggered, this, [this, id = command.id] { executeCommand(id); });
                m_actions.insert(command.id, action);
            }
            menu->addAction(action);
        }
    }
}

void MainWindow::showLegacyMenu(const QString& key) {
    auto* menu = m_menus.value(key, nullptr);
    if (!menu) return;
    const QRect geometry = menuBar()->actionGeometry(menu->menuAction());
    menu->popup(menuBar()->mapToGlobal(geometry.bottomLeft()));
}

MainWindow::FileState MainWindow::fileState() const {
    return {m_loadGeneration, m_saveGeneration, m_editSession.revision(),
            m_editSession.document(), m_editSession.original()};
}

bool MainWindow::isCurrent(const FileState& state) const {
    return state.loadGeneration == m_loadGeneration && state.saveGeneration == m_saveGeneration
        && state.revision == m_editSession.revision() && state.document == m_editSession.document()
        && state.original == m_editSession.original();
}

void MainWindow::executeCommand(const QString& id,const CommandValues& values) {
    // 局部命令共用画布按键、菜单和面板，不注册全局快捷键。
    if (id=="netlist.pair.preview" || id=="netlist.pair.back" || id=="netlist.pair.commit") {
        if (m_routeCommand) { cancelPadPair();++m_padPairGeneration;return; }
        const bool commit=id=="netlist.pair.commit";
        if (!padPairCurrent() || (!commit && !m_canvas->hasFocus()) || QApplication::activeModalWidget()) return;
        QScopedValueRollback<bool> routeCommand(m_routeCommand,true);
        const auto generation=m_padPairGeneration;
        emit commandInvoked(id);
        if (!padPairCurrent() || generation!=m_padPairGeneration || (!commit && !m_canvas->hasFocus())) return;
        if (commit) commitRoutePreview();
        else if (id=="netlist.pair.preview") beginRoutePreview();else backRoutePreview();
        return;
    }
    // 纯视口命令保持候选；其余命令（含重入及规则入口）先废弃旧端点。
    const bool pairView=id=="view.zoom_in" || id=="view.zoom_out" || id=="view.center" || id=="view.reset" || id=="view.redraw";
    if (m_padPairContext && !pairView) cancelPadPair();
    if (!pairView) ++m_padPairGeneration;
    const bool silkDefaultCommand=id=="current.arc_width" || id=="current.text_height";
    const bool silkPlacement=id=="place.arc" || id=="place.fill" || id=="place.string";
    const bool repeatBlock=id=="edit.repeat" && m_editSession.lastPlacedBlock().has_value();
    const bool pointerMove=id=="move.pad" || id=="move.via" || id=="move.string" || id=="move.arc" || id=="move.fill"
        || id=="move.track" || id=="move.component" || id=="edit.component" || repeatBlock
        || ((id=="block.move" || id=="block.copy") && m_canvas->mixedBlock());
    const bool pointerEntry=pointerMove || silkPlacement || id=="place.pad" || id=="place.via";
    if (!m_notifyingBoardKey.isEmpty()) {
        stopBoardKeys();
        if (id==m_notifyingBoardKey || silkDefaultCommand || silkPlacement || pointerMove) return;
    }
    if (pointerEntry && (m_pointerCommand || m_pointerBusy || m_pointer)) return;
    QScopedValueRollback<bool> pointerCommand(m_pointerCommand,m_pointerCommand || pointerEntry);
    if (m_pointer && !id.startsWith("view.") && !id.startsWith("grid.")) {
        const auto opening=fileState();
        cancelPointer();
        if (!isCurrent(opening) || m_pointer) return;
    }
    if (m_silkDialogActive && (silkDefaultCommand || silkPlacement)) return;
    if (id == QStringLiteral("file.studio")) {
        if (m_loading || m_confirmingDiscard || m_libraryBrowser->isActiveWindow() || QApplication::activeModalWidget()) return;
        emit commandInvoked(id);
        if (m_loading || m_confirmingDiscard || QApplication::activeModalWidget()) return;
        StudioDialog dialog(this);
        dialog.exec();
        return;
    }
    const bool newBoard = id == QStringLiteral("file.new");
    if (newBoard && (!trackPlacementUserEntryAvailable() || m_loading || m_confirmingDiscard
        || m_libraryBrowser->isActiveWindow() || QApplication::activeModalWidget())) return;
    const bool fileCommand = newBoard || id == QStringLiteral("file.open") || id == QStringLiteral("file.close")
        || id == QStringLiteral("file.save_as") || id == QStringLiteral("app.exit");
    const auto before = fileState();
    const bool startedDuringLoad = m_loading;
    const auto selection = m_canvas->selection();
    const auto block = m_canvas->selectedTracks();
    const auto component = m_canvas->focusedComponent();
    const auto network = m_netlistBrowser->activeFor(before.document.get());
    const auto networkGeneration=m_networkGeneration;
    const auto pairGeneration=m_padPairGeneration;
    const auto keyContext=m_keyContextGeneration;
    // 出队后到通知返回前仍处于调度中，失焦后立刻回焦、重入命令也须作废建议。
    {
        QScopedValueRollback<QString> notifying(m_notifyingBoardKey,values.isEmpty() ? m_notifyingBoardKey : id);
        emit commandInvoked(id);
    }
    if (!values.isEmpty() && (keyContext!=m_keyContextGeneration || !boardKeysActive())) return;
    if (id==QStringLiteral("library.add") || id==QStringLiteral("library.merge")) {
        if (startedDuringLoad || m_loading || m_confirmingDiscard || !isCurrent(before) || m_libraryBrowser->isActiveWindow()
            || QApplication::activeModalWidget()) return;
        cancelTrackPlacement();
        if (isCurrent(before) && !m_loading && !m_confirmingDiscard && !QApplication::activeModalWidget())
            StudioDialog::manageCatalog(this,id==QStringLiteral("library.add"));
        return;
    }
    if ((id.startsWith("current.") || pointerEntry) && keyContext!=m_keyContextGeneration) return;
    if (id=="jump.net" && networkGeneration!=m_networkGeneration) return;
    const bool namedKey=!values.text.isEmpty() && (id=="jump.component" || id=="jump.net");
    if (id=="jump.location" || id=="jump.string" || id=="jump.pad" || namedKey) {
        if (!startedDuringLoad && isCurrent(before) && !m_loading && !m_confirmingDiscard
            && !QApplication::activeModalWidget() && m_actions.value(id)->isEnabled()
            && selection==m_canvas->selection() && block==m_canvas->selectedTracks() && component==m_canvas->focusedComponent()) {
            if (namedKey) {
                if (id!="jump.net" || (network && network==m_netlistBrowser->activeFor(before.document.get())))
                    jumpKeyTarget(id=="jump.net",values.text);
            } else if (id=="jump.location") jumpLocationDialog(values.numbers);
            else jumpNamedDialog(id=="jump.pad" ? PrimitiveKind::Pad : PrimitiveKind::Text,values.text);
        }
        return;
    }
    if (id==QStringLiteral("netlist.pair")) {
        if (startedDuringLoad || m_loading || !isCurrent(before) || m_confirmingDiscard || QApplication::activeModalWidget()
            || pairGeneration!=m_padPairGeneration || m_libraryBrowser->isActiveWindow() || networkGeneration!=m_networkGeneration || keyContext!=m_keyContextGeneration
            || network!=m_netlistBrowser->activeFor(before.document.get()) || !m_actions.value(id)->isEnabled()) return;
        beginPadPair();
        return;
    }
    if (id==QStringLiteral("netlist.identify")) {
        if (startedDuringLoad || m_loading || !isCurrent(before) || m_confirmingDiscard || QApplication::activeModalWidget()
            || m_libraryBrowser->isActiveWindow() || selection!=m_canvas->selection()
            || network!=m_netlistBrowser->activeFor(before.document.get()) || !m_actions.value(id)->isEnabled()) return;
        m_netlistBrowser->setSelectedPrimitive(selection);
        m_netlistBrowser->identifySelection();
        return;
    }
    if (id == QStringLiteral("jump.net") || id == QStringLiteral("highlight.net") || id == QStringLiteral("highlight.connection")) {
        if (startedDuringLoad || !isCurrent(before) || !network || m_confirmingDiscard || QApplication::activeModalWidget()
            || network != m_netlistBrowser->activeFor(before.document.get()) || !m_actions.value(id)->isEnabled()) return;
        if (id == QStringLiteral("highlight.connection")) highlightConnection();
        else findNetTarget(id == QStringLiteral("jump.net"));
        return;
    }
    if (id=="file.save") {
        if (!startedDuringLoad && !m_loading && isCurrent(before) && !m_confirmingDiscard && !QApplication::activeModalWidget()
            && network==m_netlistBrowser->activeFor(before.document.get()) && m_actions.value(id)->isEnabled()) saveOwnedDialog();
        return;
    }
    if (id=="netlist.autoplace" || id=="netlist.route") {
        if (!startedDuringLoad && !m_loading && !m_confirmingDiscard && !QApplication::activeModalWidget()
            && network && isCurrent(before) && network==m_netlistBrowser->activeFor(before.document.get())
            && m_actions.value(id)->isEnabled()) boardAutomationDialog(id=="netlist.route");
        return;
    }
    if (id == QStringLiteral("netlist.drc")) {
        if (!before.document || !isCurrent(before) || startedDuringLoad || m_loading || m_confirmingDiscard
            || QApplication::activeModalWidget() || m_libraryBrowser->isActiveWindow()
            || m_netlistBrowser->activeFor(before.document.get()) != network) return;
        showDesignCheck(this,before.document,network,{},[&] {
            return !m_loading && isCurrent(before) && network == m_netlistBrowser->activeFor(before.document.get());
        });
        return;
    }
    if (id == QStringLiteral("info.board")) {
        if (startedDuringLoad || m_loading || !before.document || !isCurrent(before) || m_confirmingDiscard
            || m_libraryBrowser->isActiveWindow() || QApplication::activeModalWidget()) return;
        QDialog dialog(this);
        dialog.setObjectName(QStringLiteral("dimensionsDialog"));
        dialog.setWindowTitle(QStringLiteral("板图尺寸 · 工作副本快照"));
        dialog.resize(570,420);
        auto* layout = new QVBoxLayout(&dialog);
        auto* report = new QPlainTextEdit(&dialog);
        report->setObjectName(QStringLiteral("dimensionsText"));
        report->setReadOnly(true);
        const auto text = before.document->dimensionsText();
        report->setPlainText(text);
        layout->addWidget(report);
        auto* info = new QLabel(&dialog);
        info->setTextFormat(Qt::PlainText);
        info->setWordWrap(true);
        layout->addWidget(info);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close,&dialog);
        buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("关闭"));
        auto* save = buttons->addButton(QStringLiteral("另存尺寸报告…"),QDialogButtonBox::ActionRole);
        save->setObjectName(QStringLiteral("saveDimensions"));
        layout->addWidget(buttons);
        connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        connect(save,&QPushButton::clicked,&dialog,[&] {
            if (!isCurrent(before) || m_loading) { dialog.reject(); return; }
            auto path = QFileDialog::getSaveFileName(&dialog,QStringLiteral("新建尺寸报告"),{},QStringLiteral("文本 (*.txt)"));
            if (path.isEmpty()) return;
            if (!isCurrent(before) || m_loading) { dialog.reject(); return; }
            if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".txt");
            const auto error = writeNewFile(path,QStringLiteral("txt"),text.toUtf8());
            info->setText(error.isEmpty() ? QStringLiteral("已另存尺寸报告：") + path : error);
        });
        if (isCurrent(before)) dialog.exec();
        return;
    }
    if (id=="current.layer" || id=="current.track_width" || id=="place.board_track") {
        if (startedDuringLoad || m_loading || m_confirmingDiscard || !isCurrent(before) || QApplication::activeModalWidget()
            || !m_actions.value(id)->isEnabled() || m_libraryBrowser->isActiveWindow()) return;
        boardTrackDialog(id,values.numbers);
        return;
    }
    if (id=="place.component" || id=="delete.component") {
        if (startedDuringLoad || m_loading || m_confirmingDiscard || !isCurrent(before) || QApplication::activeModalWidget()
            || !m_actions.value(id)->isEnabled() || component!=m_canvas->focusedComponent() || network || m_netlistBrowser->netlist()) return;
        changeComponentList(id=="place.component");
        return;
    }
    if (id=="current.pad" || id=="current.via" || id=="place.pad" || id=="place.via" || id=="delete.pad" || id=="delete.via") {
        if (startedDuringLoad || m_loading || m_confirmingDiscard || !isCurrent(before) || QApplication::activeModalWidget()
            || !m_actions.value(id)->isEnabled() || selection!=m_canvas->selection()) return;
        const bool via=id.endsWith(".via");
        if (!id.startsWith("delete.")) landDialog(via,id.startsWith("current."),values);
        else if (selection && selection->kind==(via ? PrimitiveKind::Via : PrimitiveKind::Pad)) removeLand(*selection);
        return;
    }
    if (silkDefaultCommand || silkPlacement || id=="delete.arc" || id=="delete.fill" || id=="delete.string") {
        if (startedDuringLoad || m_loading || m_confirmingDiscard || !isCurrent(before) || QApplication::activeModalWidget()
            || !m_actions.value(id)->isEnabled() || selection!=m_canvas->selection()) return;
        if (silkDefaultCommand) { silkDefault(id=="current.arc_width",values); return; }
        const auto kind=id.endsWith(".arc") ? PrimitiveKind::Arc : id.endsWith(".fill") ? PrimitiveKind::Fill : PrimitiveKind::Text;
        if (id.startsWith("place.")) editSilk({kind,-1},false,true,values);
        else if (selection && selection->kind==kind) removeSilk(*selection);
        return;
    }
    if (id==QStringLiteral("edit.undelete")) {
        if (!startedDuringLoad && isCurrent(before) && !m_loading && !m_confirmingDiscard
            && keyContext==m_keyContextGeneration && !QApplication::activeModalWidget() && m_actions.value(id)->isEnabled())
            restoreTracksDialog(values.numbers.value("restore",0));
        return;
    }
    if (id==QStringLiteral("edit.repeat") || id.startsWith("repeat.")) {
        if (!startedDuringLoad && isCurrent(before) && !m_loading && !m_confirmingDiscard
            && !QApplication::activeModalWidget() && m_actions.value(id)->isEnabled()) {
            if (!repeatBlock) repeatPlacementDialog(id,values.numbers);
            else if (keyContext==m_keyContextGeneration && networkGeneration==m_networkGeneration && mixedRepeatAvailable())
                mixedBlockDialog(true,true,values.numbers);
        }
        return;
    }
    if (id==QStringLiteral("edit.width")) {
        if (startedDuringLoad || !selection || !isCurrent(before) || m_canvas->selection()!=selection
            || !m_actions.value(id)->isEnabled()) return;
        editTrackWidth(*selection,values);
        return;
    }
    if (id==QStringLiteral("edit.pad") || id==QStringLiteral("move.pad") || id==QStringLiteral("edit.via") || id==QStringLiteral("move.via")) {
        if (startedDuringLoad || m_loading || m_confirmingDiscard || !selection || !isCurrent(before)
            || m_canvas->selection()!=selection || QApplication::activeModalWidget() || !m_actions.value(id)->isEnabled()) return;
        if (selection->kind!=(id.endsWith(".via") ? PrimitiveKind::Via : PrimitiveKind::Pad)) return;
        editFreePad(*selection,id.startsWith("move."),values);
        return;
    }
    if (id=="edit.string" || id=="edit.arc" || id=="edit.fill" || id=="move.fill" || id=="move.arc" || id=="move.string") {
        if (startedDuringLoad || m_loading || m_confirmingDiscard || !selection || !isCurrent(before)
            || m_canvas->selection()!=selection || QApplication::activeModalWidget() || !m_actions.value(id)->isEnabled()) return;
        const auto kind=id.endsWith(".arc") ? PrimitiveKind::Arc : id.endsWith(".fill") ? PrimitiveKind::Fill : PrimitiveKind::Text;
        if (selection->kind==kind) editSilk(*selection,id.startsWith("move."),false,values);
        return;
    }
    if (id == QStringLiteral("move.component") || id == QStringLiteral("edit.component")) {
        if (startedDuringLoad || m_loading || m_confirmingDiscard || !component || !isCurrent(before)
            || QApplication::activeModalWidget() || m_libraryBrowser->isActiveWindow() || m_canvas->focusedComponent() != component
            || !network || network != m_netlistBrowser->activeFor(before.document.get()) || !m_actions.value(id)->isEnabled()) return;
        editFocusedComponent();
        return;
    }
    if (id == QStringLiteral("move.preview")) {
        if (startedDuringLoad || m_loading || m_confirmingDiscard || m_libraryBrowser->isActiveWindow()
            || QApplication::activeModalWidget() || !component || !before.document || !isCurrent(before)
            || m_canvas->document() != before.document.get() || m_canvas->focusedComponent() != component
            || network != m_netlistBrowser->activeFor(before.document.get())) return;
        ComponentPreviewDialog dialog(before.original, before.document, *component, network, this);
        connect(m_netlistBrowser, &NetlistBrowser::activeNetlistChanged, &dialog, &QDialog::reject);
        connect(m_canvas, &BoardCanvas::selectionChanged, &dialog, &QDialog::reject);
        connect(m_actions.value(id), &QAction::enabledChanged, &dialog, [&dialog](bool enabled) {
            if (!enabled) dialog.reject();
        });
        if (isCurrent(before) && m_canvas->focusedComponent() == component
            && network == m_netlistBrowser->activeFor(before.document.get())) dialog.exec();
        return;
    }
    if (id == QStringLiteral("block.read") || id == QStringLiteral("block.write")) {
        if (startedDuringLoad || !isCurrent(before) || selection != m_canvas->selection() || block != m_canvas->selectedTracks()
            || m_confirmingDiscard || QApplication::activeModalWidget() || !m_actions.value(id)->isEnabled()) return;
        trackBlockFile(id == QStringLiteral("block.write"));
        return;
    }
    if (id == QStringLiteral("block.define") || id == QStringLiteral("block.move")
        || id == QStringLiteral("block.copy") || id == QStringLiteral("block.join") || id == QStringLiteral("block.delete")) {
        if (startedDuringLoad || !isCurrent(before) || selection != m_canvas->selection() || block != m_canvas->selectedTracks()
            || m_confirmingDiscard || QApplication::activeModalWidget()) return;
        if (mixedBlockAvailable()) {
            if (keyContext!=m_keyContextGeneration || networkGeneration!=m_networkGeneration || !m_actions.value(id)->isEnabled()) return;
            if (id=="block.define") {
                m_canvas->setFocus(Qt::ShortcutFocusReason);
                if (isCurrent(before) && mixedBlockAvailable() && keyContext==m_keyContextGeneration
                    && !QApplication::activeModalWidget()) m_canvas->beginBlockSelection(true);
            } else if ((id=="block.move" || id=="block.copy") && m_canvas->mixedBlock()) mixedBlockDialog(id=="block.copy");
            return;
        }
        if (!blockSelectionAvailable()) return;
        if (id == QStringLiteral("block.define")) {
            m_canvas->setFocus(Qt::ShortcutFocusReason);
            if (isCurrent(before) && blockSelectionAvailable()) m_canvas->beginBlockSelection();
        } else if (!block.isEmpty()) {
            if (id == QStringLiteral("block.copy")) trackActionDialog(TrackAction::CopyBlock);
            else if (id == QStringLiteral("block.join")) trackActionDialog(TrackAction::JoinBlock);
            else if (id == QStringLiteral("block.delete")) trackActionDialog(TrackAction::DeleteBlock);
            else trackActionDialog(TrackAction::MoveBlock);
        }
        return;
    }
    // 命令通知可以同步换选或重开同一路径；旧命令不能转而编辑新的目标。
    if ((id == QStringLiteral("edit.track") || id == QStringLiteral("move.break"))
        && (!isCurrent(before) || selection != m_canvas->selection())) return;
    if ((id == QStringLiteral("move.track") || id == QStringLiteral("delete.track"))
        && (before.revision != m_editSession.revision() || selection != m_canvas->selection())) return;
    if (fileCommand && !isCurrent(before)) return;
    if (fileCommand || id == QStringLiteral("library.file") || id == QStringLiteral("library.browse")
        || id == QStringLiteral("netlist.load") || id == QStringLiteral("app.about")) cancelTrackPlacement();
    if (fileCommand && !isCurrent(before)) return;
    if (id == QStringLiteral("place.track")) {
        const auto reason = trackPlacementEntryRejection();
        if (!reason.isEmpty()) statusBar()->showMessage(reason, 10000);
        else trackPlacementDialog();
        return;
    } else if (newBoard) {
        const auto blank = TrackCreationPolicy::newBoard();
        if (!blank.rejection.isEmpty()) {
            statusBar()->showMessage(blank.rejection, 10000);
            return;
        }
        const auto generation = ++m_loadGeneration;
        if (applyReadResult(blank, {}, generation) && m_editSession.original() == blank.read.document)
            m_canvas->setFocus(Qt::ShortcutFocusReason);
        return;
    } else if (id == QStringLiteral("file.open")) {
        const QString file = QFileDialog::getOpenFileName(this, QStringLiteral("打开旧 PCB 的工作副本（保留原件）"), {},
            QStringLiteral("AUTOTRAX 板图 (*.pcb *.PCB *.abk *.ABK);;所有文件 (*)"));
        // 选框内可以换板、关闭、另存或撤销到相同几何；旧选择不再代表当前意图。
        if (!isCurrent(before)) return;
        if (!file.isEmpty()) requestOpenFile(file);
    } else if (id == QStringLiteral("file.save_as")) {
        saveAsDialog();
    } else if (id == QStringLiteral("file.close")) {
        // 先撤销待载入结果，避免读取完成在放弃确认框内再弹出换图确认。
        if (!invalidatePendingLoad()) return;
        if (confirmDiscard()) clearFileInfo();
    } else if (id == QStringLiteral("edit.track")) {
        editTrackDialog();
        return;
    } else if (id == QStringLiteral("move.break")) {
        splitTrackDialog();
        return;
    } else if (id == QStringLiteral("move.track")) {
        trackActionDialog(TrackAction::MoveSingle);
    } else if (id == QStringLiteral("delete.track")) {
        deleteSelectedTrack();
    } else if (id == QStringLiteral("edit.undo")) {
        cancelInteraction();
        if (m_trackPlacement.undo()) publishWorkingDocument();
    } else if (id == QStringLiteral("edit.redo")) {
        cancelInteraction();
        if (!isCurrent(before) || !m_editSession.componentNetworkMatches(m_netlistBrowser->activeFor(before.document.get()).get(),true)) return;
        if (m_trackPlacement.redo()) publishWorkingDocument();
    } else if (id == QStringLiteral("app.exit")) {
        close();
    } else if (id == QStringLiteral("grid.snap") || id == QStringLiteral("grid.endpoint")) {
        if (trackPlacement().state() != TrackPlacementState::Idle) {
            if (m_endInput == EndInput::Canvas || m_endInput == EndInput::CanvasPicked) {
                m_endInput = EndInput::Canvas;
                m_trackPlacement.clearEndPreview();
            }
            syncTrackPlacement();
        }
        return;
    } else if (id == QStringLiteral("view.grid")) {
        m_canvas->setGridVisible(m_actions.value(id)->isChecked());
    } else if (id == QStringLiteral("view.zoom_in")) {
        m_canvas->zoomIn();
    } else if (id == QStringLiteral("view.zoom_out")) {
        m_canvas->zoomOut();
    } else if (id == QStringLiteral("view.reset")) {
        m_canvas->resetView();
    } else if (id == QStringLiteral("view.center")) {
        m_canvas->centerView();
    } else if (id == QStringLiteral("view.redraw")) {
        m_canvas->update();
    } else if (id == QStringLiteral("info.file")) {
        m_infoDock->show();
        m_infoDock->raise();
    } else if (id==QStringLiteral("netlist.load")) {
        m_netlistBrowser->show();m_netlistBrowser->raise();m_netlistBrowser->chooseFile();
    } else if (id==QStringLiteral("netlist.browse")) {
        m_netlistBrowser->focusSearch();
    } else if (id==QStringLiteral("netlist.copper")) {
        m_netlistBrowser->show();m_netlistBrowser->raise();m_netlistBrowser->runCopperAnalysis();
    } else if (id==QStringLiteral("netlist.clear")) {
        m_netlistBrowser->clearExternal();
    } else if (id==QStringLiteral("highlight.reset")) {
        m_netlistBrowser->clearHighlight();
    } else if (id==QStringLiteral("library.file")) {
        m_libraryBrowser->chooseFile();
    } else if (id==QStringLiteral("library.browse")) {
        m_libraryBrowser->showBrowser();
    } else if (id == QStringLiteral("jump.component") || id==QStringLiteral("info.components")) {
        m_componentBrowser->focusSearch();
    } else if (id == QStringLiteral("jump.origin")) {
        m_canvas->centerOn({0,0}); m_canvas->setFocus(Qt::ShortcutFocusReason);
    } else if (id == QStringLiteral("measure.toggle")) {
        m_canvas->setMeasurementMode(m_actions.value(id)->isChecked());
        m_canvas->setFocus(Qt::ShortcutFocusReason);
    } else if (id == QStringLiteral("measure.snap")) {
        m_canvas->setMeasurementSnapEnabled(m_actions.value(id)->isChecked());
    } else if (id == QStringLiteral("measure.clear")) {
        m_canvas->clearMeasurement();
    } else if (id == QStringLiteral("measure.info")) {
        m_measureDock->show(); m_measureDock->raise();
    } else if (id == QStringLiteral("selection.clear")) {
        cancelInteraction();
    } else if (id == QStringLiteral("selection.next")) {
        m_canvas->selectNextOverlap();
    } else if (id == QStringLiteral("info.selection")) {
        m_selectionDock->show(); m_selectionDock->raise();
    } else if (id==QStringLiteral("setup.palette")) {
        if (!startedDuringLoad && isCurrent(before) && !m_loading && !m_confirmingDiscard
            && !m_libraryBrowser->isActiveWindow() && !QApplication::activeModalWidget()) boardPalette();
        return;
    } else if (id==QStringLiteral("setup.menu_colors")) {
        if (!startedDuringLoad && isCurrent(before) && !m_loading && !m_confirmingDiscard
            && !m_libraryBrowser->isActiveWindow() && !QApplication::activeModalWidget()) menuColors();
        return;
    } else if (id==QStringLiteral("setup.keys")) {
        if (!startedDuringLoad && isCurrent(before) && !m_loading && !m_confirmingDiscard
            && !m_libraryBrowser->isActiveWindow() && !QApplication::activeModalWidget()) configureBoardKeys();
        return;
    } else if (id==QStringLiteral("setup.options")) {
        if (!startedDuringLoad && isCurrent(before) && !m_loading && !m_confirmingDiscard
            && !m_libraryBrowser->isActiveWindow() && !QApplication::activeModalWidget()) editingOptions();
        return;
    } else if (id == QStringLiteral("setup.layers")) {
        auto* dock = findChild<QDockWidget*>(QStringLiteral("layerDock"));
        dock->show(); dock->raise();
    } else if (id == QStringLiteral("app.about")) {
        QMessageBox::information(this, QStringLiteral("关于当前阶段"),
            QStringLiteral("PT Renew %1 · 开发中的工作副本编辑\n"
                           "支持自由走线移动、删除及撤销重做；原输入只读，另存仅创建新 PCB。\n"
                           "%2\n库/网表只读，铜层分析受限，不是完整 DRC。\n"
                           "Ctrl+Alt+B 进入独立画板，支持双脚封装和基本几何检查。\n"
                           "文字与部分轮廓为近似显示；旧板仅支持部分图元增删，不支持直接自动布线或生产输出。")
                .arg(QString::fromLatin1(ApplicationVersion), trackCreationDescription()));
    }
    // 读取失败不会换板或改变修订，但其提示可能已在命令的模态框内交付。
    if (!startedDuringLoad && !m_loading && isCurrent(before))
        statusBar()->showMessage(QStringLiteral("命令：%1").arg(id), 4000);
}

void MainWindow::openNetlist(const QString& path) {
    cancelPadPair();
    // 显示和置前停靠窗均可同步触发换板或关板。须在提交 NET 读取前再核 PCB 请求，
    // 不能让失效的启动 NET 在新板的代次下开始读取。
    const auto generation = m_loadGeneration;
    cancelPointer();
    cancelTrackPlacement();
    if (generation != m_loadGeneration) return;
    m_netlistBrowser->show();
    if (generation != m_loadGeneration) return;
    m_netlistBrowser->raise();
    if (generation == m_loadGeneration) m_netlistBrowser->requestFile(path);
}

void MainWindow::openLibrary(const QString& path) {
    cancelPadPair();
    cancelPointer();
    cancelTrackPlacement();
    m_libraryBrowser->showBrowser(); m_libraryBrowser->requestLibrary(path);
}

void MainWindow::requestOpenFile(const QString& path) {
    requestBoardRead(path, std::nullopt);
}

void MainWindow::requestOpenFileWithNetlist(const QString& path, const QString& netlistPath) {
    requestBoardRead(path, netlistPath);
}

void MainWindow::requestBoardRead(const QString& path, std::optional<QString> netlistPath) {
    cancelPadPair();
    const auto before = fileState();
    cancelPointer();
    cancelTrackPlacement();
    // 取消预览也会同步发布动作状态，槽内可能已有后继读取或换板。
    if (!isCurrent(before) || m_loading) return;
    const quint64 generation = ++m_loadGeneration;
    if (!updateLoadState(generation, true)) return;
    auto* watcher = new QFutureWatcher<TrackCreationPolicy::CheckedBoard>(this);
    connect(watcher, &QFutureWatcher<TrackCreationPolicy::CheckedBoard>::finished, this,
        [this, watcher, generation, path, netlistPath = std::move(netlistPath)] {
        const auto result = watcher->result();
        watcher->deleteLater();
        // 过期任务只回收自身，不能解锁后续载入或改写其动作状态。
        if (!updateLoadState(generation, false)) return;
        const bool success = applyReadResult(result, path, generation);
        if (generation != m_loadGeneration) return;
        // 启动 NET 属于本次读取，作废或未成功换板时不交给其他请求。
        if (success && netlistPath) openNetlist(*netlistPath);
        if (generation == m_loadGeneration) emit boardLoadFinished(success);
    });
    watcher->setFuture(QtConcurrent::run([path] { return TrackCreationPolicy::readForEditing(path); }));
}

bool MainWindow::updateLoadState(quint64 generation, bool loading) {
    // QAction 和状态栏可同步通知外部槽；后继请求接管后，旧调用不能再改动作或提示。
    if (generation != m_loadGeneration) return false;
    const bool wasLoading = m_loading;
    m_loading = loading;
    updateEditingActions();
    if (generation != m_loadGeneration) return false;
    m_actions.value(QStringLiteral("file.open"))->setEnabled(!loading);
    if (generation != m_loadGeneration) return false;
    if (loading) {
        m_actions.value(QStringLiteral("file.close"))->setEnabled(true);
        if (generation != m_loadGeneration) return false;
        statusBar()->showMessage(QStringLiteral("正在后台读取板图，当前工作副本仍保留；关闭板图可放弃本次载入。"));
    } else if (wasLoading) {
        statusBar()->clearMessage();
    }
    return generation == m_loadGeneration;
}

bool MainWindow::invalidatePendingLoad() {
    return updateLoadState(++m_loadGeneration, false);
}

bool MainWindow::inspectFile(const QString& path) {
    cancelPadPair();
    const auto before = fileState();
    cancelPointer();
    cancelTrackPlacement();
    if (!isCurrent(before) || !invalidatePendingLoad()) return false;
    const auto generation = m_loadGeneration;
    return applyReadResult(TrackCreationPolicy::readForEditing(path), path, generation);
}

bool MainWindow::applyReadResult(const TrackCreationPolicy::CheckedBoard& checked, const QString& path, quint64 generation) {
    if (generation != m_loadGeneration) return false;
    const auto& result = checked.read;
    if (!result.succeeded()) {
        auto reason = result.error;
        if (reason.endsWith(QLatin1Char('.')) || reason.endsWith(QChar(u'。'))) reason.chop(1);
        statusBar()->showMessage(QStringLiteral("读取失败：%1；当前工作副本和历史已保留。").arg(reason), 15000);
        if (generation != m_loadGeneration) return false;
        if (!m_editSession.document()) m_infoText->setPlainText(QStringLiteral("探测失败：%1\n未载入板图。").arg(result.error));
        if (generation == m_loadGeneration)
            m_actions.value(QStringLiteral("file.close"))->setEnabled(m_editSession.document()!=nullptr);
        return false;
    }
    // 放弃确认会进入嵌套事件循环，返回后仍须属于同一次载入。
    const bool replace = confirmDiscard();
    if (generation != m_loadGeneration) return false;
    if (!replace) {
        statusBar()->showMessage(QStringLiteral("已取消替换板图；当前工作副本和历史已保留。"), 10000);
        return false;
    }
    m_editSession.reset(result.document);
    m_trackPolicyOriginal = result.document;
    m_trackPolicyRejection = checked.rejection;
    m_savedPath.clear(); m_savedSha256.clear(); m_savedBytes = 0; m_owned={};
    const auto installed = fileState();
    refreshBoardViews(false);
    if (isCurrent(installed)) m_infoDock->show();
    if (isCurrent(installed)) m_infoDock->raise();
    if (isCurrent(installed))
        statusBar()->showMessage(path.isEmpty()
            ? QStringLiteral("已新建空白板图。画布按 F3 放置走线，Ctrl+Shift+S 另存为新文件。")
            : QStringLiteral("已载入 %1；原件只读，编辑后可另存为新 PCB 文件。").arg(QFileInfo(path).fileName()), 10000);
    return generation == m_loadGeneration;
}

void MainWindow::clearFileInfo() {
    cancelTrackPlacement();
    if (!invalidatePendingLoad()) return;
    m_editSession.reset();
    m_trackPolicyOriginal.reset(); m_trackPolicyRejection.clear();
    m_savedPath.clear(); m_savedSha256.clear(); m_savedBytes = 0; m_owned={};
    const auto cleared = fileState();
    refreshBoardViews(false);
    if (isCurrent(cleared)) statusBar()->clearMessage();
}

void MainWindow::refreshBoardViews(bool editing) {
    // 新请求可能在刷新时开始，当前板仍需完整显示。只有文档已替换才中止分发。
    const auto document = m_editSession.document();
    m_canvas->setDocument(document, editing);
    if (document != m_editSession.document()) return;
    m_componentBrowser->setDocument(document);
    if (document != m_editSession.document()) return;
    m_netlistBrowser->setBoard(document, editing);
    if (document != m_editSession.document()) return;
    m_actions.value(QStringLiteral("jump.component"))->setEnabled(document && !document->components.isEmpty());
    for (const auto& id : {"info.components", "jump.origin"}) {
        if (document != m_editSession.document()) return;
        m_actions.value(QString::fromLatin1(id))->setEnabled(document != nullptr);
    }
    if (document != m_editSession.document()) return;
    m_actions.value(QStringLiteral("file.close"))->setEnabled(document || m_loading);
    if (document != m_editSession.document()) return;
    updateFileInfo(); updateEditingActions(); updateViewStatus();
}

bool MainWindow::confirmDiscard() {
    if (m_confirmingDiscard) return false;
    const auto before = fileState();
    const auto ask = [this] {
        QMessageBox box(QMessageBox::Warning, QStringLiteral("放弃工作副本更改？"),
            QStringLiteral("工作副本有尚未另存为的更改。\n如需保留，请取消并使用“文件 → 另存为新 PCB”。\n放弃后无法恢复这些更改。"), QMessageBox::NoButton, this);
        box.setObjectName(QStringLiteral("discardChangesDialog"));
        auto* discard = box.addButton(QStringLiteral("放弃更改"), QMessageBox::DestructiveRole);
        auto* cancel = box.addButton(QStringLiteral("取消"), QMessageBox::RejectRole);
        box.setDefaultButton(cancel); box.setEscapeButton(cancel);
        box.exec();
        return box.clickedButton() == discard;
    };
    {
        QScopedValueRollback<bool> confirming(m_confirmingDiscard, true);
        cancelTrackPlacement();
        if (isCurrent(before)) {
            if (!m_editSession.dirty()) return true;
            // 析构也会同步发出通知；保持防递归标志，直到最后一次核对完成。
            if (ask() && isCurrent(before)) return true;
        }
    }
    // 关闭确认框时焦点刷新仍处于防递归期。保留工作副本时须按当前读取状态重算动作。
    updateEditingActions();
    return false;
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (invalidatePendingLoad() && confirmDiscard()) event->accept();
    else event->ignore();
}

bool MainWindow::selectedTrackEditable() const {
    const auto id = m_canvas->selection();
    return !m_pointer && !m_libraryBrowser->isActiveWindow() && !m_editSession.hasComponentEdits() && id && m_canvas->document()==m_editSession.document().get()
        && (m_editSession.editable(*id,m_editSession.revision()) || (!m_loading && !m_confirmingDiscard
            && !m_canvas->measurementMode() && !m_canvas->definingBlock()
            && m_editSession.mixedTrackEditable(*id,m_editSession.revision())))
        && m_canvas->layerVisible(primitiveLayer(*m_canvas->document(), *id));
}

bool MainWindow::selectedSimpleTrackEditable() const {
    return trackPlacementUserEntryAvailable() && !m_loading
        && trackPlacement().state() == TrackPlacementState::Idle && selectedTrackEditable()
        && m_editSession.editable(*m_canvas->selection(),m_editSession.revision())
        && m_trackPolicyOriginal.lock() == m_editSession.original() && m_trackPolicyRejection.isEmpty();
}

bool MainWindow::blockSelectionAvailable() const {
    const auto& board = m_editSession.document();
    return trackPlacementUserEntryAvailable() && !m_pointer && !m_loading && !m_libraryBrowser->isActiveWindow()
        && !m_canvas->measurementMode() && trackPlacement().state() == TrackPlacementState::Idle
        && !m_editSession.hasWidthEdits() && !m_editSession.hasRecordEdits() && board && m_canvas->document() == board.get() && !board->tracks.isEmpty()
        && m_trackPolicyOriginal.lock() == m_editSession.original() && m_trackPolicyRejection.isEmpty();
}

void MainWindow::updateEditingActions() {
    // QAction 的同步通知可重新选线或换板；嵌套刷新接管后不能再发布外层计算的值。
    const auto generation = ++m_editActionsGeneration;
    emit editingContextRefreshed();
    if (generation!=m_editActionsGeneration) return;
    if (m_padPairContext && !padPairCurrent()) { cancelPadPair(); return; }
    if (m_pointer && !m_pointerBusy && !pointerCurrent()) { cancelPointer(); return; }
    const bool placingTrack = trackPlacement().state() != TrackPlacementState::Idle;
    const bool placing = m_pointer || placingTrack || m_padPairContext;
    // Qt 模态本身阻止用户访问后台动作；不要把临时模态状态留在 QAction 的启用状态里。
    const auto rejection = trackPlacementEntryRejection(false);
    auto* place = m_actions.value(QStringLiteral("place.track"));
    place->setEnabled(rejection.isEmpty());
    if (generation != m_editActionsGeneration) return;
    place->setToolTip(rejection.isEmpty()
        ? QStringLiteral("放置 12 mil 自由走线；须明确选择可见顶层或底层，编辑后另存新文件。") : rejection);
    if (generation != m_editActionsGeneration) return;
    place->setStatusTip(place->toolTip());
    if (generation != m_editActionsGeneration) return;
    const auto availability = rejection.isEmpty()
        ? QStringLiteral("新增自由走线：可用（12 mil；须明确选择可见顶层或底层）")
        : QStringLiteral("新增自由走线：不可用 — ") + rejection;
    if (m_trackAvailability->text() != availability)
        m_trackAvailability->setText(availability);
    if (generation != m_editActionsGeneration) return;
    m_actions.value(QStringLiteral("edit.undelete"))->setEnabled(m_editSession.deletedItemCount()>0
        && !m_netlistBrowser->netlist() && m_editSession.componentNetworkMatches(nullptr)
        && !m_libraryBrowser->isActiveWindow() && !placing && !m_loading && !m_editSession.hasComponentEdits()
        && m_editSession.original() && m_editSession.original()->sourceBytes.size()<=2*1024*1024
        && m_canvas->document()==m_editSession.document().get() && !m_canvas->measurementMode() && !m_canvas->definingBlock());
    if (generation!=m_editActionsGeneration) return;
    const auto prior=m_editSession.lastPlacedTrack();
    const auto artwork=m_editSession.lastPlacedArtwork();
    const auto land=m_editSession.lastPlacedLand();
    const bool canRepeatRecord=(artwork || (land && m_editSession.document()->primitiveCount()<2048))
        && trackPlacementUserEntryAvailable() && !m_loading && !m_libraryBrowser->isActiveWindow()
        && m_canvas->document()==m_editSession.document().get() && m_editSession.canEditRecords(m_editSession.revision())
        && m_canvas->layerVisible(land ? land->pad.layer : std::visit([](const auto& item){ return item.layer; },*artwork));
    const bool canRepeatTrack=prior && rejection.isEmpty() && m_canvas->layerVisible(prior->layer)
        && prior->width==TrackCreationPolicy::widthMil && TrackCreationPolicy::acceptsLayer(prior->layer);
    m_actions.value(QStringLiteral("edit.repeat"))->setEnabled(!placing && !m_canvas->measurementMode()
        && !m_canvas->definingBlock() && (canRepeatTrack || canRepeatRecord || mixedRepeatAvailable()));
    if (generation!=m_editActionsGeneration) return;
    const bool canDefine = blockSelectionAvailable();
    const bool canMix=mixedBlockAvailable();
    m_actions.value(QStringLiteral("block.define"))->setEnabled(canDefine || canMix);
    if (generation != m_editActionsGeneration) return;
    const bool selectedBlock = canDefine && !m_canvas->selectedTracks().isEmpty();
    m_actions.value(QStringLiteral("block.read"))->setEnabled(!placing && rejection.isEmpty() && !m_canvas->measurementMode()
        && !m_canvas->definingBlock() && (m_canvas->layerVisible(1) || m_canvas->layerVisible(6)));
    if (generation != m_editActionsGeneration) return;
    m_actions.value(QStringLiteral("block.write"))->setEnabled(selectedBlock);
    if (generation != m_editActionsGeneration) return;
    const bool selectedMixed=canMix && m_canvas->mixedBlock() && !m_canvas->mixedBlock()->records.isEmpty();
    m_actions.value(QStringLiteral("block.move"))->setEnabled(selectedBlock || selectedMixed);
    if (generation != m_editActionsGeneration) return;
    m_actions.value(QStringLiteral("block.join"))->setEnabled(selectedBlock && m_canvas->selectedTracks().size() == 2);
    if (generation != m_editActionsGeneration) return;
    m_actions.value(QStringLiteral("block.delete"))->setEnabled(selectedBlock);
    if (generation != m_editActionsGeneration) return;
    const auto copyReason = selectedBlock
        ? TrackCreationPolicy::capacityRejection(*m_editSession.document(), m_canvas->selectedTracks().size()) : QString();
    auto* copy = m_actions.value(QStringLiteral("block.copy"));
    const bool partial=selectedMixed && m_canvas->mixedBlock()->records.partialComponent;
    copy->setEnabled((selectedBlock && copyReason.isEmpty()) || (selectedMixed && !partial));
    if (generation != m_editActionsGeneration) return;
    copy->setStatusTip(partial ? QStringLiteral("请重新框选完整元件。") : selectedMixed ? QStringLiteral("复制整组，可按固定增量放置多份，源不动。")
        : copyReason.isEmpty() ? QStringLiteral("按整数位移复制框选的非零长度走线，原线不动。") : copyReason);
    if (generation != m_editActionsGeneration) return;
    m_actions.value(QStringLiteral("selection.clear"))->setEnabled(placing || m_canvas->measurementMode()
        || m_canvas->definingBlock() || m_canvas->mixedBlock() || !m_canvas->selectedTracks().isEmpty()
        || m_canvas->selection().has_value() || m_canvas->focusedComponent().has_value());
    if (generation != m_editActionsGeneration) return;
    m_actions.value(QStringLiteral("move.preview"))->setEnabled(!m_loading && !placing && m_canvas->focusedComponent()
        && m_editSession.document() && m_canvas->document() == m_editSession.document().get());
    if (generation != m_editActionsGeneration) return;
    const auto selected=m_canvas->selection();
    const bool records=!m_loading && !placing && !m_libraryBrowser->isActiveWindow() && !m_canvas->measurementMode()
        && !m_canvas->definingBlock() && m_canvas->document()==m_editSession.document().get()
        && m_editSession.canEditRecords(m_editSession.revision());
    const bool placeSilk=records && (m_canvas->layerVisible(7) || m_canvas->layerVisible(8));
    const auto removable=[&](const auto& list) {
        if (!selected || selected->index<0 || selected->index>=list.size()) return false;
        const auto& item=list.at(selected->index);
        return item.source.component<0 && (item.layer==7 || item.layer==8) && m_canvas->layerVisible(item.layer);
    };
    const auto& doc=m_editSession.document();
    const bool options=!m_loading && !placing && !m_libraryBrowser->isActiveWindow() && !m_canvas->measurementMode() && !m_canvas->definingBlock();
    const bool jump=options && doc && m_canvas->document()==doc.get();
    m_actions.value("jump.location")->setEnabled(jump);
    if (generation!=m_editActionsGeneration) return;
    m_actions.value("jump.pad")->setEnabled(jump && !doc->pads.isEmpty());
    if (generation!=m_editActionsGeneration) return;
    m_actions.value("jump.string")->setEnabled(jump && !doc->texts.isEmpty());
    if (generation!=m_editActionsGeneration) return;
    const bool changeParts=records && !m_netlistBrowser->netlist() && doc->primitiveCount()<=2048;
    const bool framed=changeParts && m_canvas->layerVisible(11) && std::any_of(doc->tracks.cbegin(),doc->tracks.cend(),
        [](const Track& t) { return t.layer==11 && t.source.component<0; });
    const bool automation=records && doc->components.size()>=2 && doc->components.size()<=64
        && doc->primitiveCount()<=2048 && m_canvas->layerVisible(11) && m_netlistBrowser->activeFor(doc.get())
        && (m_canvas->layerVisible(12) || std::none_of(doc->fills.cbegin(),doc->fills.cend(),[](const Fill& f) { return f.layer==12; }))
        && std::all_of(doc->pads.cbegin(),doc->pads.cend(),[this](const Pad& p) { return m_canvas->layerVisible(p.layer); });
    m_actions.value("netlist.autoplace")->setEnabled(automation && (doc->vias.isEmpty() || m_canvas->layerVisible(13)));
    if (generation!=m_editActionsGeneration) return;
    m_actions.value("netlist.route")->setEnabled(automation && trackPlacementUserEntryAvailable()
        && (doc->vias.isEmpty() || m_canvas->layerVisible(13)));
    if (generation!=m_editActionsGeneration) return;
    m_actions.value("place.component")->setEnabled(framed);
    if (generation!=m_editActionsGeneration) return;
    m_actions.value("delete.component")->setEnabled(changeParts && m_canvas->focusedComponent().has_value());
    if (generation!=m_editActionsGeneration) return;
    const bool addLand=records && doc->primitiveCount()<2048;
    const bool dropPad=records && selected && selected->kind==PrimitiveKind::Pad && selected->index>=0 && selected->index<doc->pads.size()
        && doc->pads.at(selected->index).source.component<0 && !doc->pads.at(selected->index).planeFlags && m_canvas->layerVisible(doc->pads.at(selected->index).layer);
    const bool dropVia=records && selected && selected->kind==PrimitiveKind::Via && selected->index>=0 && selected->index<doc->vias.size()
        && doc->vias.at(selected->index).source.component<0 && m_canvas->layerVisible(13);
    m_actions.value("place.board_track")->setEnabled(trackPlacementUserEntryAvailable() && framed && doc->primitiveCount()<2048);
    if (generation!=m_editActionsGeneration) return;
    for (const auto& id : {"repeat.count","repeat.x","repeat.y"}) {
        m_actions.value(QString::fromLatin1(id))->setEnabled(options && trackPlacementUserEntryAvailable());
        if (generation!=m_editActionsGeneration) return;
    }
    for (const auto& id : {"current.pad","current.via","current.layer","current.track_width","current.arc_width","current.text_height"}) {
        m_actions.value(QString::fromLatin1(id))->setEnabled(options);
        if (generation!=m_editActionsGeneration) return;
    }
    m_actions.value("place.pad")->setEnabled(addLand && (m_canvas->layerVisible(1) || m_canvas->layerVisible(6) || m_canvas->layerVisible(13)));
    if (generation!=m_editActionsGeneration) return;
    m_actions.value("place.via")->setEnabled(addLand && m_canvas->layerVisible(13));
    if (generation!=m_editActionsGeneration) return;
    m_actions.value("delete.pad")->setEnabled(dropPad);
    if (generation!=m_editActionsGeneration) return;
    m_actions.value("delete.via")->setEnabled(dropVia);
    if (generation!=m_editActionsGeneration) return;
    const bool dropArc=records && selected && selected->kind==PrimitiveKind::Arc && removable(doc->arcs);
    const bool dropFill=records && selected && selected->kind==PrimitiveKind::Fill && removable(doc->fills);
    const bool dropText=records && selected && selected->kind==PrimitiveKind::Text && removable(doc->texts);
    for (const auto& id : {"place.arc","place.fill","place.string"}) {
        m_actions.value(QString::fromLatin1(id))->setEnabled(placeSilk);
        if (generation!=m_editActionsGeneration) return;
    }
    m_actions.value("delete.arc")->setEnabled(dropArc);
    if (generation!=m_editActionsGeneration) return;
    m_actions.value("delete.fill")->setEnabled(dropFill);
    if (generation!=m_editActionsGeneration) return;
    m_actions.value("delete.string")->setEnabled(dropText);
    if (generation!=m_editActionsGeneration) return;
    const bool silk=!m_loading && !placing && selected && !m_libraryBrowser->isActiveWindow()
        && !m_canvas->measurementMode() && m_canvas->document()==m_editSession.document().get()
        && m_editSession.silkEditable(*selected,m_editSession.revision()) && m_canvas->layerVisible(primitiveLayer(*m_canvas->document(),*selected));
    for (const auto& id : {"edit.fill","move.fill"}) {
        m_actions.value(QString::fromLatin1(id))->setEnabled(silk && selected->kind==PrimitiveKind::Fill);
        if (generation!=m_editActionsGeneration) return;
    }
    const bool silkText=silk && selected->kind==PrimitiveKind::Text;
    m_actions.value("edit.string")->setEnabled(silkText);
    if (generation!=m_editActionsGeneration) return;
    m_actions.value("move.string")->setEnabled(silkText && !doc->texts.at(selected->index).value.trimmed().isEmpty());
    if (generation!=m_editActionsGeneration) return;
    for (const auto& id : {"edit.arc","move.arc"}) {
        m_actions.value(QString::fromLatin1(id))->setEnabled(silk && selected->kind==PrimitiveKind::Arc);
        if (generation!=m_editActionsGeneration) return;
    }
    const bool pad=!m_loading && !placing && selected && !m_libraryBrowser->isActiveWindow()
        && !m_canvas->measurementMode() && !m_canvas->definingBlock() && m_canvas->document()==m_editSession.document().get()
        && m_editSession.padEditable(*selected,m_editSession.revision()) && m_canvas->layerVisible(primitiveLayer(*m_canvas->document(),*selected));
    for (const auto& id : {"move.pad","edit.pad"}) {
        m_actions.value(QString::fromLatin1(id))->setEnabled(pad);
        if (generation!=m_editActionsGeneration) return;
    }
    const bool via=!m_loading && !placing && selected && !m_libraryBrowser->isActiveWindow()
        && !m_canvas->measurementMode() && !m_canvas->definingBlock() && m_canvas->document()==m_editSession.document().get()
        && m_editSession.viaEditable(*selected,m_editSession.revision()) && m_canvas->layerVisible(13);
    for (const auto& id : {"move.via","edit.via"}) {
        m_actions.value(QString::fromLatin1(id))->setEnabled(via);
        if (generation!=m_editActionsGeneration) return;
    }
    const bool width=!m_loading && !placing && selected && !m_libraryBrowser->isActiveWindow()
        && !m_canvas->measurementMode() && !m_canvas->definingBlock() && m_canvas->document()==m_editSession.document().get()
        && m_editSession.widthEditable(*selected,m_editSession.revision()) && m_canvas->layerVisible(primitiveLayer(*m_canvas->document(),*selected));
    m_actions.value(QStringLiteral("edit.width"))->setEnabled(width);
    if (generation!=m_editActionsGeneration) return;
    const bool movePart = !m_loading && !placing && (automation || (!m_editSession.hasSilkEdits() && !m_editSession.hasPadEdits()
        && !m_editSession.hasWidthEdits() && !m_editSession.hasViaEdits() && !m_editSession.hasRecordEdits()))
        && m_canvas->focusedComponent() && !m_libraryBrowser->isActiveWindow()
        && m_editSession.document() && !m_editSession.document()->embeddedNetlist && componentPadsVisible()
        && m_canvas->document() == m_editSession.document().get() && m_netlistBrowser->activeFor(m_canvas->document());
    for (const auto& id : {"move.component", "edit.component"}) {
        m_actions.value(QString::fromLatin1(id))->setEnabled(movePart);
        if (generation != m_editActionsGeneration) return;
    }
    const bool editable = selectedTrackEditable();
    const bool simple = selectedSimpleTrackEditable();
    m_canvas->setEndpointDragEnabled(simple);
    m_actions.value(QStringLiteral("edit.track"))->setEnabled(simple);
    if (generation != m_editActionsGeneration) return;
    const bool canSplit = simple && rejection.isEmpty()
        && BoardEditSession::suggestedSplitPoint(m_editSession.document()->tracks[m_canvas->selection()->index]).has_value();
    m_actions.value(QStringLiteral("move.break"))->setEnabled(canSplit);
    if (generation != m_editActionsGeneration) return;
    m_actions.value(QStringLiteral("move.track"))->setEnabled(editable);
    if (generation != m_editActionsGeneration) return;
    m_actions.value(QStringLiteral("delete.track"))->setEnabled(editable);
    if (generation != m_editActionsGeneration) return;
    const bool boardContext = !m_libraryBrowser->isActiveWindow();
    const bool netTargets = boardContext && !m_loading && !placing && !m_canvas->definingBlock()
        && m_netlistBrowser->activeFor(m_editSession.document().get()) && m_netlistBrowser->mapping().resolved > 0;
    for (const auto& id : {"jump.net","highlight.net","highlight.connection"}) {
        m_actions.value(QString::fromLatin1(id))->setEnabled(netTargets);
        if (generation != m_editActionsGeneration) return;
    }
    const auto picked=m_canvas->selection();
    m_actions.value("netlist.pair.commit")->setEnabled(padPairCurrent() && m_canvas->property("routeCommitAllowed").toBool());
    m_actions.value("netlist.pair")->setEnabled(boardContext && !m_loading && !m_pointer && !placingTrack
        && !m_canvas->measurementMode() && !m_canvas->definingBlock() && doc && m_canvas->document()==doc.get()
        && padPairHistoryAvailable(m_netlistBrowser->activeFor(doc.get())) && !doc->embeddedNetlist && !m_netlistBrowser->readingNetlist() && m_netlistBrowser->activeFor(doc.get())
        && m_canvas->layerVisible(11));
    if (generation!=m_editActionsGeneration) return;
    m_actions.value(QStringLiteral("netlist.identify"))->setEnabled(boardContext && !m_loading && !placing
        && !m_canvas->definingBlock() && !m_canvas->focusedComponent() && m_canvas->selectedTracks().isEmpty()
        && !m_canvas->mixedBlock() && picked && (picked->kind==PrimitiveKind::Track || picked->kind==PrimitiveKind::Pad || picked->kind==PrimitiveKind::Via));
    if (generation != m_editActionsGeneration) return;
    m_actions.value(QStringLiteral("netlist.drc"))->setEnabled(boardContext && !m_loading && !placing && m_editSession.document() != nullptr);
    if (generation != m_editActionsGeneration) return;
    m_actions.value(QStringLiteral("info.board"))->setEnabled(boardContext && !m_loading && m_editSession.document() != nullptr);
    if (generation != m_editActionsGeneration) return;
    m_actions.value(QStringLiteral("file.new"))->setEnabled(trackPlacementUserEntryAvailable() && boardContext && !m_loading);
    if (generation != m_editActionsGeneration) return;
    m_actions.value(QStringLiteral("edit.undo"))->setEnabled(boardContext && (placingTrack || m_editSession.canUndo()));
    if (generation != m_editActionsGeneration) return;
    const auto active = m_netlistBrowser->activeFor(m_editSession.document().get());
    m_actions.value(QStringLiteral("edit.redo"))->setEnabled(boardContext && (placingTrack || (m_editSession.canRedo()
        && m_editSession.componentNetworkMatches(active.get(),true))));
    if (generation != m_editActionsGeneration) return;
    const auto& original = m_editSession.original();
    if (generation!=m_editActionsGeneration) return;
    m_actions.value("file.save")->setEnabled(boardContext && !m_loading && !placing && !m_confirmingDiscard
        && original && m_owned.valid() && m_editSession.dirty() && m_editSession.componentNetworkMatches(active.get()));
    if (generation!=m_editActionsGeneration) return;
    m_actions.value(QStringLiteral("file.save_as"))->setEnabled(boardContext && !m_loading && original
        && original->sourceContext.isEmpty() && !original->sourceBytes.isEmpty() && m_editSession.componentNetworkMatches(active.get()));
}

bool MainWindow::moveSelectedTrack(QPointF delta, QString* error) {
    if (!selectedTrackEditable()) return false;
    if (!m_editSession.moveTrack(*m_canvas->selection(), m_editSession.revision(), delta, error)) return false;
    publishWorkingDocument(); return true;
}

void MainWindow::editingOptions() {
    const auto before=fileState();
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("主板窗口 · 编辑选项与重绘质量"));
    dialog.setObjectName(QStringLiteral("boardOptions"));
    auto* form=new QFormLayout(&dialog);
    auto* ask=new QCheckBox(QStringLiteral("删除所选自由走线前询问"),&dialog);
    ask->setObjectName(QStringLiteral("askDeleteTrack"));
    ask->setChecked(m_askDeleteTrack);
    form->addRow(ask);
    auto* choices=new QHBoxLayout;
    QMap<PrimitiveKind,QCheckBox*> fields;
    const auto draft=[&](PrimitiveKind kind,const char* id,const QString& title) {
        auto* field=new QCheckBox(title,&dialog);
        field->setObjectName(QString::fromLatin1(id));
        field->setChecked(m_canvas->draftKinds().contains(kind));
        fields.insert(kind,field);
        choices->addWidget(field);
    };
    draft(PrimitiveKind::Arc,"draftArc",QStringLiteral("弧"));
    draft(PrimitiveKind::Fill,"draftFill",QStringLiteral("填充"));
    draft(PrimitiveKind::Pad,"draftPad",QStringLiteral("焊盘"));
    draft(PrimitiveKind::Text,"draftText",QStringLiteral("文字"));
    draft(PrimitiveKind::Track,"draftTrack",QStringLiteral("走线"));
    draft(PrimitiveKind::Via,"draftVia",QStringLiteral("过孔"));
    form->addRow(QStringLiteral("草图重绘"),choices);
    form->addRow(new QLabel(QStringLiteral("草图只画中心线或轮廓，不改变实际尺寸、命中或保存。\n独立画板另行设置，块删除仍须确认。"),&dialog));
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("应用"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    form->addRow(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if (dialog.exec()!=QDialog::Accepted || !isCurrent(before) || m_loading || m_confirmingDiscard) return;
    QSet<PrimitiveKind> kinds;
    for (auto it=fields.cbegin(); it!=fields.cend(); ++it) if (it.value()->isChecked()) kinds.insert(it.key());
    m_askDeleteTrack=ask->isChecked();
    m_canvas->setDraftKinds(kinds);
}

bool MainWindow::deleteSelectedTrack() {
    if (!selectedTrackEditable()) return false;
    const auto state=fileState();
    const auto id=*m_canvas->selection();
    if (m_askDeleteTrack) {
        if (m_loading || m_confirmingDiscard || QApplication::activeModalWidget()) return false;
        const auto& line=state.document->tracks.at(id.index);
        QMessageBox prompt(QMessageBox::Question,QStringLiteral("删除自由走线"),
            QStringLiteral("删除%1的 %2 mil 走线？\n(%3, %4) → (%5, %6) mil")
                .arg(layerName(line.layer)).arg(line.width).arg(line.start.x()).arg(line.start.y()).arg(line.end.x()).arg(line.end.y()),
            QMessageBox::Yes|QMessageBox::Cancel,this);
        prompt.setObjectName(QStringLiteral("trackDeleteConfirm"));
        prompt.setDefaultButton(QMessageBox::Cancel);
        prompt.button(QMessageBox::Yes)->setText(QStringLiteral("删除"));
        prompt.button(QMessageBox::Cancel)->setText(QStringLiteral("取消"));
        connect(m_canvas,&BoardCanvas::selectionChanged,&prompt,&QDialog::reject);
        if (prompt.exec()!=QMessageBox::Yes || !isCurrent(state) || m_loading || m_confirmingDiscard
            || m_canvas->selection()!=id || !selectedTrackEditable()) return false;
    }
    QString error;
    if (!m_editSession.deleteTrack(id,state.revision,&error)) {
        if (!error.isEmpty()) statusBar()->showMessage(error,10000);
        return false;
    }
    publishWorkingDocument(); return true;
}

bool MainWindow::pointerCurrent() const {
    if (!m_pointer || !isCurrent(m_pointer->state) || m_loading || m_confirmingDiscard) return false;
    if (const auto* move=std::get_if<PointerMove>(&m_pointer->placement)) {
        const auto net=m_netlistBrowser->activeFor(m_pointer->state.document.get());
        if (!move->block.isEmpty() && ((!move->repeating && (!m_canvas->mixedBlock() || !(move->block==m_canvas->mixedBlock()->records)))
            || (move->repeating && !m_editSession.lastPlacedBlock()) || m_netlistBrowser->readingNetlist()
            || !m_editSession.canSelectMixedBlock(m_pointer->state.revision,m_netlistBrowser->netlist()))) return false;
        if (move->networkGeneration!=m_networkGeneration || (!move->repeating && (move->component!=m_canvas->focusedComponent()
            || move->id!=m_canvas->selection())) || !m_editSession.componentNetworkMatches(net.get())
            || (move->component && (!net || !componentPadsVisible()))) return false;
    } else if (!m_editSession.canEditRecords(m_pointer->state.revision)) return false;
    return m_canvas->document()==m_pointer->state.document.get()
        && !m_libraryBrowser->isActiveWindow() && !QApplication::activeModalWidget() && !QApplication::activePopupWidget()
        && m_canvas->layerVisible(m_pointer->layer) && !m_canvas->measurementMode() && !m_canvas->definingBlock()
        && trackPlacement().state()==TrackPlacementState::Idle && !m_canvas->trackPlacementMode();
}

void MainWindow::beginPointer(PointerSession session,quint64 keyContext) {
    m_canvas->setFocus(Qt::ShortcutFocusReason);
    if (m_pointer || m_pointerBusy || !m_canvas->isVisible() || keyContext!=m_keyContextGeneration) return;
    m_pointer=std::move(session);
    if (!pointerCurrent()) { m_pointer.reset(); return; }
    stopBoardKeys();
    if (const auto* move=std::get_if<PointerMove>(&m_pointer->placement)) {
        const BoardCanvas::PointerOrigin origin{move->origin,m_pointer->localOutline.translated(move->origin),move->turns,
                                                move->copies.isEmpty() ? MixedBlock{} : move->block};
        m_canvas->setPointerTool(m_pointer->caption,origin);
    } else m_canvas->setPointerTool(m_pointer->caption);
    updateEditingActions();
}

void MainWindow::cancelPointer() {
    if (!m_pointer) return;
    m_pointer.reset();
    m_canvas->setPointerTool({});
    updateEditingActions();
}

void MainWindow::pointerPoint(QPointF point,bool commit) {
    if (m_pointerBusy || !m_pointer || !m_canvas->pointerMode() || (commit && m_pointerCommand)) return;
    if (!pointerCurrent() || !m_canvas->hasFocus()) { cancelPointer(); return; }
    QScopedValueRollback<bool> busy(m_pointerBusy,true);
    if (const auto* move=std::get_if<PointerMove>(&m_pointer->placement)) {
        movePointerPoint(*move,point,commit);
        return;
    }
    const auto revision=m_pointer->state.revision;
    QString reason,notice;
    bool added=false;
    if (const auto* land=std::get_if<BoardEditSession::PlacedLand>(&m_pointer->placement)) {
        auto [pad,via]=*land;
        pad.center=point;
        if (commit) {
            added=m_editSession.addLand(revision,pad,via,&reason);
            notice=via ? QStringLiteral("已放置一个过孔，可逐个撤销。") : QStringLiteral("已放置一个焊盘，可逐个撤销。");
        } else reason=m_editSession.landRejection(revision,pad,via);
    } else {
        auto art=std::get<BoardEditSession::Artwork>(m_pointer->placement);
        if (auto* arc=std::get_if<Arc>(&art)) arc->center=point;
        else if (auto* fill=std::get_if<Fill>(&art)) fill->rectangle.moveTopLeft(point);
        else std::get<BoardText>(art).position=point;
        if (commit) {
            added=m_editSession.addArtwork(revision,art,&reason);
            notice=QStringLiteral("已放置一个自由丝印图元，可逐个撤销。");
        } else reason=m_editSession.artworkRejection(revision,art);
    }
    if (!added) {
        if (commit && reason.isEmpty()) reason=QStringLiteral("提交失败，请重新核对板图和位置。");
        m_canvas->showPointerPreview({point,m_pointer->localOutline.translated(point),reason,m_pointer->glyphs});
        return;
    }
    // 发布会同步通知选择、网表、文件动作等槽。暂停画布取点，只有本次修订可续放。
    m_pointer->state=fileState();
    m_pointer->installing=true;
    publishWorkingDocument(notice);
    if (pointerCurrent() && !m_pointer->installing && m_canvas->hasFocus()) m_canvas->setPointerTool(m_pointer->caption);
    else cancelPointer();
}

void MainWindow::publishWorkingDocument(const QString& notice) {
    cancelTrackPlacement();
    const auto edited = fileState();
    refreshBoardViews(true);
    if (!m_loading && isCurrent(edited))
        statusBar()->showMessage(notice.isEmpty()
            ? QStringLiteral("工作副本已更新；编辑前的选择、测量和铜层结论已失效，网表映射已同步。可另存为新 PCB。")
            : notice, 10000);
}

bool MainWindow::saveAsFile(const QString& path, QString* error) {
    return saveAsFileImpl(path, nullptr, error);
}

bool MainWindow::saveAsFileWithCreated(const QString& path, const LegacyFreeTrackCodec::Options& options, QString* error) {
    return saveAsFileImpl(path, &options, error);
}

void MainWindow::saveOwnedDialog() {
    const auto before=fileState();
    const auto path=m_savedPath;
    const auto network=m_netlistBrowser->activeFor(before.document.get());
    if (const auto reason=m_owned.conflict(path); !reason.isEmpty()) {
        statusBar()->showMessage(reason,15000); return;
    }
    QMessageBox box(QMessageBox::Question,QStringLiteral("更新工作副本"),{},QMessageBox::Yes|QMessageBox::Cancel,this);
    box.setObjectName("confirmBoardSave");
    box.setTextFormat(Qt::PlainText);
    box.setText(QStringLiteral("先在同目录备份旧版，再更新本窗口另存的副本：\n%1\n原输入不改写。请勿在其他程序中同时写入。").arg(path));
    box.setDefaultButton(QMessageBox::Cancel);
    box.button(QMessageBox::Yes)->setText(QStringLiteral("备份并更新"));
    box.button(QMessageBox::Cancel)->setText(QStringLiteral("取消"));
    if (box.exec()!=QMessageBox::Yes) return;
    if (!isCurrent(before) || m_loading || m_confirmingDiscard || !m_actions.value("file.save")->isEnabled()
        || network!=m_netlistBrowser->activeFor(before.document.get()) || path!=m_savedPath) {
        statusBar()->showMessage(QStringLiteral("板图、网表或保存目标已变化，未执行更新。"),15000); return;
    }
    QString error;
    if (!saveAsFileImpl(path,nullptr,&error,true)) statusBar()->showMessage(error,15000);
}

bool MainWindow::saveAsFileImpl(const QString& path, const LegacyFreeTrackCodec::Options* options, QString* error,bool update) {
    const bool explicitEncoding=options!=nullptr;
    const auto before=fileState();
    cancelPointer();
    if (!update) cancelTrackPlacement();
    if (!isCurrent(before) || m_pointer) {
        if (error) *error=QStringLiteral("取消预览期间工作副本变化，请重新另存。");
        return false;
    }
    if (error) error->clear();
    const auto& original = m_editSession.original();
    if (m_loading || !original || m_libraryBrowser->isActiveWindow()) {
        if (error) *error = QStringLiteral("请先载入板图并等待读取结束，在主板窗口另存为。");
        return false;
    }
    const auto& current = *m_editSession.document();
    const auto policyEncoding = TrackCreationPolicy::encoding();
    // 记录历史的 FT 已有完整字节和专用重读校验，不属于简单板的待编码新增段。
    if (!options && !m_editSession.hasRecordEdits() && std::any_of(current.tracks.cbegin(), current.tracks.cend(), [](const Track& track) {
            return track.identity.kind == TrackIdentity::Kind::Created;
        })) {
        const auto reason = trackPlacementUserEntryAvailable()
            ? TrackCreationPolicy::saveRejection(*original, current)
            : QStringLiteral("本版不能另存含新增走线的工作副本。");
        if (!reason.isEmpty()) {
            if (error) *error = reason;
            statusBar()->showMessage(QStringLiteral("另存为失败：%1；工作副本和历史已保留。").arg(reason), 15000);
            return false;
        }
        options = &policyEncoding;
    }
    const auto edits = m_editSession.trackEdits();
    const auto net=m_netlistBrowser->activeFor(&current);
    auto result = m_editSession.hasRecordEdits()
        ? LegacyPcbWriter::prepareRecords(m_editSession,m_editSession.revision(),net.get())
        : (m_editSession.hasViaEdits() || m_editSession.hasWidthEdits() || m_editSession.hasPadEdits() || m_editSession.hasSilkEdits())
        ? LegacyPcbWriter::prepareProperties(m_editSession,m_editSession.revision())
        : m_editSession.hasComponentEdits()
        ? ComponentMovePreflight::prepareCheckedCopy(m_editSession,m_editSession.revision(),net)
        : options ? LegacyPcbWriter::prepareWithCreated(*original,current,*options,edits)
                  : LegacyPcbWriter::prepare(*original,current,edits);
    QString backup;
    if (result.succeeded() && update) {
        result.filePath=path;
        result.error=m_owned.update(path,result.bytes,&backup);
        if (!result.error.isEmpty() && !backup.isEmpty()) result.error+=QStringLiteral("\n旧版备份：")+backup;
    } else if (result.succeeded()) {
        result=LegacyPcbWriter::publishVerifiedCopy(path,*original,std::move(result));
        if (result.succeeded()) {
            m_owned={};
            if (!explicitEncoding) m_owned.remember(result.filePath,result.bytes);
        }
    }
    if (!result.succeeded()) {
        if (error) *error = result.error;
        if (update) updateEditingActions();
        else statusBar()->showMessage(QStringLiteral("另存为失败：%1；工作副本和历史已保留。").arg(result.error), 15000);
        return false;
    }
    // 成功发布会移动保存点或更换最近输出，但不增加编辑修订。
    ++m_saveGeneration;
    stopBoardKeys();
    m_editSession.markSaved();
    m_savedPath = result.filePath; m_savedSha256 = result.sha256; m_savedBytes = result.bytes.size();
    const auto saved = fileState();
    updateFileInfo(); updateEditingActions(); updateViewStatus();
    if (isCurrent(saved))
        statusBar()->showMessage(update ? QStringLiteral("已更新 %1；旧版备份：%2").arg(result.filePath,backup)
            : QStringLiteral("已另存为 %1；原件未改写，撤销与重做历史保留。").arg(result.filePath), 15000);
    return true;
}

void MainWindow::saveAsDialog() {
    cancelTrackPlacement();
    if (m_loading || !m_editSession.original() || !m_actions.value(QStringLiteral("file.save_as"))->isEnabled()) return;
    const auto before = fileState();
    const auto checkedNet = m_editSession.hasComponentEdits() ? m_netlistBrowser->activeFor(before.document.get()) : nullptr;
    const auto previous = m_savedPath.isEmpty() ? before.original->filePath : m_savedPath;
    const QFileInfo info(previous);
    const auto path = QFileDialog::getSaveFileName(this, QStringLiteral("另存为新 PCB（不覆盖已有文件）"),
        previous.isEmpty() ? QStringLiteral("未命名.pcb")
                           : info.dir().filePath(info.completeBaseName() + QStringLiteral("-edited.pcb")),
        QStringLiteral("AUTOTRAX 板图 (*.pcb)"), nullptr, QFileDialog::DontConfirmOverwrite);
    if (path.isEmpty()) return;
    if (!isCurrent(before) || m_loading || (m_editSession.hasComponentEdits()
        && (!checkedNet || checkedNet != m_netlistBrowser->activeFor(before.document.get())))) {
        QMessageBox::warning(this, QStringLiteral("尚未另存为"), QStringLiteral("选择路径期间板图、网表或保存状态已变化，或正在载入，请重新另存为。"));
        return;
    }
    QString error;
    if (!saveAsFile(path, &error)) QMessageBox::warning(this, QStringLiteral("另存为失败"), error);
}

void MainWindow::restoreTracksDialog(int requested) {
    const auto state=fileState();
    if (m_netlistBrowser->netlist() || m_netlistBrowser->readingNetlist()) return;
    const auto available=qMin<qsizetype>(5000,m_editSession.deletedItemCount());
    const auto recent=m_editSession.recentDeletedItems(available);
    if (recent.isEmpty()) return;
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("restoreTracksDialog"));
    dialog.setWindowTitle(QStringLiteral("恢复删除的图元或元件"));
    auto* form=new QFormLayout(&dialog);
    auto* count=new QSpinBox(&dialog);
    count->setObjectName(QStringLiteral("restoreTrackCount"));
    count->setRange(1,int(recent.size()));
    count->setValue(requested ? qMin(requested,int(recent.size())) : 1);
    form->addRow(QStringLiteral("从最近删除开始（最多 %1 条）").arg(recent.size()),count);
    if (requested) {
        auto* hint=new QLabel(requested>recent.size()
            ? QStringLiteral("KEY 请求 %1 条，按删除历史预填 %2 条。请核对清单。").arg(requested).arg(recent.size())
            : QStringLiteral("KEY 建议恢复 %1 条。请核对数量和清单后再确认。").arg(requested),&dialog);
        hint->setObjectName(QStringLiteral("restoreKeyHint"));
        form->addRow(hint);
    }
    auto* rows=new QListWidget(&dialog);
    rows->setMinimumWidth(660);
    rows->setWordWrap(true);
    rows->setObjectName(QStringLiteral("restoreTrackRows"));
    form->addRow(rows);
    auto* message=new QLabel(&dialog);
    message->setObjectName(QStringLiteral("restoreTrackNotice"));
    message->setWordWrap(true);
    message->setTextFormat(Qt::PlainText);
    form->addRow(message);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    auto* ok=buttons->button(QDialogButtonBox::Ok);
    ok->setText(QStringLiteral("确认恢复"));
    ok->setAutoDefault(false);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    form->addRow(buttons);
    const auto visible=[&] {
        for (int i=0;i<count->value();++i)
            for (int layer : recent.at(i).layers) if (!m_canvas->layerVisible(layer)) return false;
        return true;
    };
    const auto preview=[&] {
        rows->clear();
        for (int i=0;i<count->value();++i) {
            const auto& t=recent.at(i);
            const auto source=t.identity.kind==TrackIdentity::Kind::Loaded ? QStringLiteral("原第 %1 行").arg(t.identity.value)
                : QStringLiteral("新建 #%1").arg(t.identity.value);
            QStringList layers;
            for (int layer : t.layers) layers.append(layerName(layer));
            rows->addItem(QStringLiteral("%1 · %2 · %3").arg(source,layers.join(" / "),t.description));
        }
        ok->setEnabled(visible());
        message->setText(ok->isEnabled() ? QStringLiteral("最近删除的在前，整件算一条。保留中间修改；不替代电气检查。")
                                         : QStringLiteral("包含隐藏层图元，请先显示对应层或减少数量。"));
    };
    connect(count,&QSpinBox::valueChanged,&dialog,preview);
    const auto cancel=[&dialog] { if (dialog.isVisible()) dialog.reject(); };
    connect(this,&MainWindow::editingContextRefreshed,&dialog,[&,cancel] {
        if (!isCurrent(state) || m_loading || m_confirmingDiscard || m_canvas->measurementMode()
            || m_canvas->definingBlock() || trackPlacement().state()!=TrackPlacementState::Idle) cancel();
    });
    connect(m_canvas,&BoardCanvas::selectionChanged,&dialog,cancel);
    connect(m_canvas,&BoardCanvas::trackPlacementContextChanged,&dialog,cancel);
    connect(m_netlistBrowser,&NetlistBrowser::activeNetlistChanged,&dialog,cancel);
    connect(m_netlistBrowser,&NetlistBrowser::netlistLoaded,&dialog,cancel);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,cancel);
    bool applied=false;
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&] {
        if (!isCurrent(state) || m_loading || m_confirmingDiscard || !visible() || QApplication::activeModalWidget()!=&dialog
            || m_canvas->document()!=state.document.get() || m_netlistBrowser->netlist() || m_netlistBrowser->readingNetlist() || m_pointer
            || !m_actions.value(QStringLiteral("edit.undelete"))->isEnabled()) { cancel(); return; }
        QString error;
        if (!m_editSession.restoreDeleted(state.revision,count->value(),&error)) { message->setText(error); return; }
        applied=true;
        dialog.accept();
    });
    preview();
    dialog.exec();
    if (applied && state.original==m_editSession.original() && m_editSession.revision()==state.revision+1)
        publishWorkingDocument(QStringLiteral("已恢复 %1 个对象，可一次撤销。").arg(count->value()));
}

void MainWindow::boardTrackDialog(const QString& command,const NumericValues& values) {
    const auto state=fileState();
    const bool placing=command=="place.board_track";
    if (placing && !values.isEmpty()) return;
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("boardTrackDialog"));
    dialog.setWindowTitle(placing ? QStringLiteral("按当前参数放置单段信号线") : QStringLiteral("当前放线参数 · 本窗口"));
    auto* form=new QFormLayout(&dialog);
    auto* layer=new QComboBox(&dialog);
    layer->setObjectName(QStringLiteral("boardTrackLayer"));
    for (int i=1;i<=6;++i) layer->addItem(layerName(i),i);
    layer->setCurrentIndex(values.value("copper",m_currentSignalLayer)-1);
    form->addRow(QStringLiteral("信号层"),layer);
    const auto spin=[&](const char* id,const QString& title,int value,int low,int high) {
        auto* box=new QSpinBox(&dialog);
        box->setObjectName(QString::fromLatin1(id));
        box->setRange(low,high); box->setValue(value);
        form->addRow(title,box);
        return box;
    };
    auto* width=spin("boardTrackWidth",QStringLiteral("线宽 (mil)"),values.value("trackWidth",m_currentWidth),1,200);
    QSpinBox *x=nullptr,*y=nullptr,*u=nullptr,*v=nullptr;
    if (placing) {
        x=spin("boardStartX",QStringLiteral("起点 X"),0,-1000000,1000000);
        y=spin("boardStartY",QStringLiteral("起点 Y"),0,-1000000,1000000);
        u=spin("boardEndX",QStringLiteral("终点 X"),0,-1000000,1000000);
        v=spin("boardEndY",QStringLiteral("终点 Y"),0,-1000000,1000000);
        form->addRow(new QLabel(QStringLiteral("绝对坐标，单位 mil。仅在盘孔中心或同层简单线端连接。\n不检查网络，不允许放线后直接投产。请先核对目标引脚。"),&dialog));
    } else {
        form->addRow(new QLabel(QStringLiteral("用于 P → W 带板框放线和自动布线初值（自动布线至少 8 mil）。\nF3 的规范简单板仍使用固定 12 mil。"),&dialog));
        if (!values.isEmpty())
            form->addRow(new QLabel(QStringLiteral("KEY 建议值，请核对后再应用。不会自动放线。"),&dialog));
        if (command=="current.track_width") { width->setFocus(); width->selectAll(); }
        else layer->setFocus();
    }
    auto* message=new QLabel(&dialog);
    message->setObjectName(QStringLiteral("boardTrackNotice"));
    message->setWordWrap(true); message->setMinimumSize(410,message->fontMetrics().lineSpacing()*2);
    form->addRow(message);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    auto* ok=buttons->button(QDialogButtonBox::Ok);
    ok->setText(placing ? QStringLiteral("检查并放置") : QStringLiteral("应用参数")); ok->setAutoDefault(false);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    form->addRow(buttons);
    for (auto* box : {x,y,u,v,width}) if (box) connect(box,&QSpinBox::valueChanged,message,&QLabel::clear);
    connect(layer,&QComboBox::currentIndexChanged,message,&QLabel::clear);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    bool applied=false;
    if (!placing) {
        const auto cancel=[&dialog] { if (dialog.isVisible()) dialog.reject(); };
        connect(this,&MainWindow::editingContextRefreshed,&dialog,[&,cancel] {
            if (!isCurrent(state) || m_loading || m_confirmingDiscard || m_canvas->measurementMode()
                || m_canvas->definingBlock() || trackPlacement().state()!=TrackPlacementState::Idle) cancel();
        });
        connect(m_canvas,&BoardCanvas::selectionChanged,&dialog,cancel);
        connect(m_canvas,&BoardCanvas::trackPlacementContextChanged,&dialog,cancel);
    }
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&] {
        if (!isCurrent(state) || m_loading || m_confirmingDiscard || QApplication::activeModalWidget()!=&dialog
            || !m_actions.value(command)->isEnabled() || m_libraryBrowser->isActiveWindow()
            || trackPlacement().state()!=TrackPlacementState::Idle || m_canvas->measurementMode() || m_canvas->definingBlock()
            || (placing && (m_canvas->document()!=state.document.get() || !m_canvas->layerVisible(11) || m_netlistBrowser->netlist()))) {
            dialog.reject(); return;
        }
        const auto number=layer->currentData().toInt();
        if (!m_canvas->layerVisible(number)) { message->setText(QStringLiteral("请先显示目标图层。")); return; }
        if (!placing) { m_currentSignalLayer=number; m_currentWidth=width->value(); }
        else {
            const QPoint start(x->value(),y->value()),end(u->value(),v->value());
            if (!m_canvas->layerVisible(13)) {
                const auto endpoint=[&](const auto& p) { return p.center==start || p.center==end; };
                const auto& board=*state.document;
                if (std::any_of(board.vias.cbegin(),board.vias.cend(),endpoint)
                    || std::any_of(board.pads.cbegin(),board.pads.cend(),[&](const Pad& p) { return p.layer==13 && endpoint(p); })) {
                    message->setText(QStringLiteral("端点锚定了隐藏的通孔，请先显示第 13 层。")); return;
                }
            }
            QString error;
            if (!m_editSession.addBoardTrack(state.revision,start,end,number,width->value(),&error)) {
                message->setText(error); return;
            }
            applied=true;
        }
        dialog.accept();
    });
    dialog.exec();
    if (applied && state.original==m_editSession.original() && state.revision+1==m_editSession.revision()) publishWorkingDocument();
}

void MainWindow::jumpLocationDialog(const NumericValues& values) {
    const auto state=fileState();
    const auto center=m_canvas->screenToBoard(m_canvas->rect().center());
    BoardCommandDialog dialog(this);
    dialog.setObjectName(QStringLiteral("jumpLocationDialog"));
    dialog.setWindowTitle(QStringLiteral("按绝对坐标跳转"));
    auto* form=new QFormLayout(&dialog);
    form->addRow(new QLabel(values.isEmpty() ? QStringLiteral("初值为当前视图中心，取整到 mil。")
                                             : QStringLiteral("坐标来自 KEY，请核对后再居中。"),&dialog));
    const auto field=[&](const QString& id,const QString& label,qreal initial) {
        auto* edit=new QLineEdit(&dialog);
        edit->setObjectName(id);
        edit->setText(values.contains(id) ? QString::number(values.value(id)) : QString::number(initial,'f',0));
        form->addRow(label,edit);
        return edit;
    };
    auto* x=field("jumpX",QStringLiteral("绝对 X (mil)"),center.x());
    auto* y=field("jumpY",QStringLiteral("绝对 Y (mil)"),center.y());
    auto* notice=new QLabel(&dialog);
    form->addRow(notice);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    auto* ok=buttons->button(QDialogButtonBox::Ok);
    ok->setText(QStringLiteral("居中"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    form->addRow(buttons);
    const auto target=[&]() -> std::optional<QPoint> {
        bool validX=false,validY=false;
        const int a=x->text().toInt(&validX),b=y->text().toInt(&validY);
        if (!validX || !validY || a < -1000000 || a>1000000 || b < -1000000 || b>1000000) return {};
        return QPoint(a,b);
    };
    const auto refresh=[&] {
        const bool valid=target().has_value();
        ok->setEnabled(valid);
        notice->setText(valid ? QStringLiteral("只平移视图，可跳到板框外。保持当前缩放。")
                              : QStringLiteral("两轴均须输入 −1000000 至 1000000 的整数。"));
    };
    for (auto* edit : {x,y}) connect(edit,&QLineEdit::textChanged,&dialog,refresh);
    refresh();
    x->setFocus();
    x->selectAll();
    confirmJump(state,dialog,buttons,target);
}

void MainWindow::repeatPlacementDialog(const QString& command,const NumericValues& values) {
    const auto state=fileState();
    const bool settings=command!="edit.repeat";
    const auto line=m_editSession.lastPlacedTrack();
    const auto art=m_editSession.lastPlacedArtwork();
    const auto land=m_editSession.lastPlacedLand();
    if (!settings && !line && !art && !land) return;
    const auto layer=settings ? 0 : line ? line->layer : land ? land->pad.layer : std::visit([](const auto& item){ return item.layer; },*art);
    const auto current=[&] {
        return isCurrent(state) && !m_loading && !m_confirmingDiscard && !m_libraryBrowser->isActiveWindow()
            && m_canvas->document()==state.document.get() && (settings || m_canvas->layerVisible(layer))
            && trackPlacement().state()==TrackPlacementState::Idle && !m_canvas->measurementMode() && !m_canvas->definingBlock()
            && (settings || (line ? trackPlacementEntryRejection(false).isEmpty() : m_editSession.canEditRecords(state.revision)));
    };
    if (!current()) return;
    BoardCommandDialog dialog(this);
    dialog.setObjectName(land ? QStringLiteral("repeatLandDialog") : art ? QStringLiteral("repeatArtworkDialog") : QStringLiteral("repeatTrackDialog"));
    dialog.setWindowTitle(land ? (land->via ? QStringLiteral("重复放置隔离自由过孔") : QStringLiteral("重复放置隔离自由焊盘"))
                               : art ? QStringLiteral("重复放置自由丝印") : QStringLiteral("重复放置单段走线"));
    auto* form=new QFormLayout(&dialog);
    QPointF anchor;
    QString description;
    if (settings) {
        dialog.setObjectName(QStringLiteral("repeatDefaultsDialog"));
        dialog.setWindowTitle(QStringLiteral("重复放置 · 默认参数"));
        description=QStringLiteral("只设置本窗口后续重复放置的初值。\n不会放置图元，也不会修改板图或撤销历史。");
    } else if (line) {
        description=QStringLiteral("%1 · %2 mil · (%3, %4) → (%5, %6)\n按上次放置位置累计偏移。不检查网络、重叠和间距。")
            .arg(layerName(layer)).arg(line->width).arg(line->start.x()).arg(line->start.y()).arg(line->end.x()).arg(line->end.y());
    } else if (land) {
        const auto& pad=land->pad;
        anchor=pad.center;
        const auto detail=land->via ? QStringLiteral("外径 %1 mil · 孔径 %2 mil").arg(pad.width).arg(pad.drill)
            : QStringLiteral("%1 × %2 mil · 孔径 %3 mil · 形状 %4\n焊盘名保持不变：%5")
                .arg(pad.width).arg(pad.height).arg(pad.drill).arg(pad.shape).arg(pad.name);
        description=QStringLiteral("%1 · 放置中心 (%2, %3) mil\n%4\n外框须隔离至少 10 mil，不接网。任一份不合格整批取消。")
            .arg(layerName(layer)).arg(anchor.x()).arg(anchor.y()).arg(detail);
    } else {
        QString kind;
        if (const auto* arc=std::get_if<Arc>(&*art)) {
            anchor=arc->center;
            kind=QStringLiteral("圆弧 · 半径 %1 mil · 线宽 %2 mil · 象限 %3").arg(arc->radius).arg(arc->width).arg(arc->quadrants);
        } else if (const auto* fill=std::get_if<Fill>(&*art)) {
            anchor=fill->rectangle.topLeft();
            kind=QStringLiteral("填充 · 宽 %1 mil · 高 %2 mil").arg(fill->rectangle.width()).arg(fill->rectangle.height());
        } else {
            const auto& text=std::get<BoardText>(*art);
            anchor=text.position;
            kind=QStringLiteral("文字 · %1°%2 · %3").arg(text.direction*90).arg(text.mirrored ? QStringLiteral(" · 镜像") : QString(),text.value);
        }
        description=QStringLiteral("%1 · 放置基准 (%2, %3) mil\n按放置时的模板累计偏移，不检查板边或重叠。\n%4")
            .arg(layerName(layer)).arg(anchor.x()).arg(anchor.y()).arg(kind);
    }
    auto* summary=new QLabel(&dialog);
    summary->setTextFormat(Qt::PlainText);
    summary->setText(description);
    form->addRow(summary);
    const auto field=[&](const char* name,const QString& label,int value,int low,int high) {
        auto* box=new QSpinBox(&dialog);
        box->setObjectName(QString::fromLatin1(name));
        box->setRange(low,high);
        box->setValue(value);
        form->addRow(label,box);
        return box;
    };
    const bool limited=land && !settings;
    const int maximum=limited ? qMin(1000,2048-int(state.document->primitiveCount())) : 1000;
    if (maximum<1) return;
    const int requested=values.value("repeat",values.value("repeatCount",m_repeatCount));
    auto* count=field("repeatCount",settings ? QStringLiteral("默认数量") : limited ? QStringLiteral("新增数量（最多 %1）").arg(maximum)
                                                                                   : QStringLiteral("新增数量"),requested,1,maximum);
    auto* dx=field("repeatX",QStringLiteral("X 增量 (mil)"),values.value("repeatX",m_repeatOffset.x()),-10000,10000);
    auto* dy=field("repeatY",QStringLiteral("Y 增量 (mil)"),values.value("repeatY",m_repeatOffset.y()),-10000,10000);
    if (requested>maximum) form->addRow(new QLabel(QStringLiteral("原建议 %1 份，按板图余量限为 %2 份。请核对数量。").arg(requested).arg(maximum),&dialog));
    auto* message=new QLabel(&dialog);
    message->setObjectName(QStringLiteral("repeatTrackNotice"));
    message->setWordWrap(true);
    form->addRow(message);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    auto* ok=buttons->button(QDialogButtonBox::Ok);
    ok->setText(settings ? QStringLiteral("应用默认参数") : QStringLiteral("确认整批新增"));
    ok->setAutoDefault(false);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    form->addRow(buttons);
    const auto update=[&] {
        const QPoint step(dx->value(),dy->value());
        const auto last=step*count->value();
        message->setText(step.isNull() ? QStringLiteral("偏移不能同时为零。")
            : settings ? QStringLiteral("累计增量：(%1, %2) mil").arg(last.x()).arg(last.y())
            : !line ? QStringLiteral("末份基准：(%1, %2) mil").arg(anchor.x()+last.x()).arg(anchor.y()+last.y())
            : QStringLiteral("末份：(%1, %2) → (%3, %4) mil").arg(line->start.x()+last.x()).arg(line->start.y()+last.y())
                .arg(line->end.x()+last.x()).arg(line->end.y()+last.y()));
        ok->setEnabled(!step.isNull());
    };
    for (auto* box : {count,dx,dy}) connect(box,&QSpinBox::valueChanged,&dialog,update);
    update();
    bool applied=false;
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(this,&MainWindow::editingContextRefreshed,&dialog,[&] {
        if (!applied && dialog.isVisible() && !isCurrent(state)) dialog.reject();
    });
    connect(m_canvas,&BoardCanvas::trackPlacementContextChanged,&dialog,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&] {
        if (!current() || QApplication::activeModalWidget()!=&dialog) { dialog.reject(); return; }
        const QPoint offset(dx->value(),dy->value());
        if (offset.isNull()) return;
        if (settings) {
            m_repeatCount=count->value();
            m_repeatOffset=offset;
            dialog.accept();
            return;
        }
        QString error;
        const bool added=land ? m_editSession.repeatLand(state.revision,count->value(),offset,&error)
                       : art ? m_editSession.repeatArtwork(state.revision,count->value(),offset,&error)
                             : m_editSession.repeatTrack(state.revision,count->value(),offset,&error);
        if (!added) { message->setText(error); return; }
        m_repeatCount=count->value();
        m_repeatOffset=offset;
        applied=true;
        dialog.accept();
    });
    if (settings) {
        auto* fieldToEdit=command=="repeat.x" ? dx : command=="repeat.y" ? dy : count;
        fieldToEdit->setFocus();
        fieldToEdit->selectAll();
    }
    dialog.exec();
    if (applied && state.original==m_editSession.original() && m_editSession.revision()==state.revision+1)
        publishWorkingDocument(land ? QStringLiteral("已重复放置 %1 个隔离%2，可一次撤销。").arg(m_repeatCount)
                                           .arg(land->via ? QStringLiteral("过孔") : QStringLiteral("焊盘"))
                             : art ? QStringLiteral("已重复放置 %1 份自由丝印，可一次撤销。").arg(m_repeatCount)
                                   : QStringLiteral("已重复放置 %1 条走线，可一次撤销。").arg(m_repeatCount));
}

void MainWindow::editTrackWidth(PrimitiveId id,const CommandValues& values) {
    const auto state=fileState();
    const auto keyContext=m_keyContextGeneration;
    const bool fromKey=!values.isEmpty();
    // widthTrack 是所选 FT 的属性，不是当前放线参数 trackWidth。先验值，再交给会限幅的输入框。
    if (fromKey && (values.field!="widthTrack" || !values.text.isEmpty())) return;
    const auto suggestion=values.numbers.constFind(values.field);
    const bool suggested=suggestion!=values.numbers.cend();
    if (!values.numbers.isEmpty() && (!suggested || values.numbers.size()!=1 || *suggestion<1 || *suggestion>200)) return;
    const auto current=[&] {
        return isCurrent(state) && state.document && m_canvas->document()==state.document.get()
            && (!fromKey || keyContext==m_keyContextGeneration) && m_actions.value("edit.width")->isEnabled()
            && m_canvas->selection()==id && !m_loading && !m_confirmingDiscard && !m_libraryBrowser->isActiveWindow()
            && trackPlacement().state()==TrackPlacementState::Idle && !m_canvas->measurementMode() && !m_canvas->definingBlock()
            && m_editSession.widthEditable(id,state.revision) && m_canvas->layerVisible(primitiveLayer(*state.document,id));
    };
    if (!current() || QApplication::activeModalWidget()) return;
    const auto& line=state.document->tracks.at(id.index);
    BoardCommandDialog dialog(this);
    dialog.setObjectName(QStringLiteral("freeWidthDialog"));
    dialog.setWindowTitle(QStringLiteral("修改隔离自由走线宽度"));
    auto* form=new QFormLayout(&dialog);
    form->addRow(new QLabel(QStringLiteral("FT 第 %1 行 · %2 · 当前宽 %3 mil\n端点 (%4, %5) → (%6, %7) mil，保持端点、层和附加字段。\n原线和改后外框距各层其它线、焊盘及板边须至少 10 mil。")
        .arg(line.source.line).arg(layerName(line.layer)).arg(line.width)
        .arg(int(line.start.x())).arg(int(line.start.y())).arg(int(line.end.x())).arg(int(line.end.y())),&dialog));
    if (fromKey) {
        auto* hint=new QLabel(suggested ? QStringLiteral("KEY · W 建议 %1 mil，可修改。仅改所选线，不改放线默认值。").arg(*suggestion)
                                       : QStringLiteral("KEY · 已定位到 W 线宽，尚未修改。"),&dialog);
        hint->setObjectName(QStringLiteral("freeWidthKeyHint"));
        form->addRow(hint);
    }
    auto* input=new QSpinBox(&dialog);
    input->setObjectName(QStringLiteral("freeWidthValue"));
    input->setRange(1,200);
    input->setValue(suggested ? *suggestion : line.width);
    form->addRow(QStringLiteral("新线宽 (1–200 mil)"),input);
    if (fromKey) {
        input->setFocus();
        input->selectAll();
    }
    auto* message=new QLabel(&dialog);
    message->setObjectName(QStringLiteral("freeWidthNotice"));
    message->setMinimumHeight(message->fontMetrics().lineSpacing()*2);
    message->setWordWrap(true);
    message->setTextFormat(Qt::PlainText);
    form->addRow(message);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("检查并提交到副本"));
    buttons->button(QDialogButtonBox::Ok)->setAutoDefault(false);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    form->addRow(buttons);
    connect(input,&QSpinBox::valueChanged,message,&QLabel::clear);
    bool applied=false;
    QObject guard;
    const auto cancel=[&] { if (!applied && dialog.isVisible()) dialog.reject(); };
    connect(m_canvas,&BoardCanvas::selectionChanged,&guard,cancel);
    connect(m_canvas,&BoardCanvas::trackPlacementContextChanged,&guard,cancel);
    connect(this,&MainWindow::editingContextRefreshed,&guard,[&] {
        if (!current()) cancel();
    });
    connect(buttons,&QDialogButtonBox::rejected,&guard,cancel);
    connect(buttons,&QDialogButtonBox::accepted,&guard,[&] {
        if (applied || !dialog.isVisible() || !current() || QApplication::activeModalWidget()!=&dialog) { cancel(); return; }
        QString error;
        if (!m_editSession.changeTrackWidth(id,state.revision,input->value(),&error)) { message->setText(error); return; }
        applied=true;
        dialog.accept();
    });
    dialog.exec();
    if (applied && m_editSession.original()==state.original && m_editSession.revision()==state.revision+1)
        publishWorkingDocument(QStringLiteral("自由走线宽度已修改，可撤销或另存为新 PCB。"));
}

void MainWindow::editTrackDialog(std::optional<TrackEndpoint> dragged, QPointF point, const QString& detail) {
    if (!selectedSimpleTrackEditable() || QApplication::activeModalWidget() || m_confirmingDiscard) return;
    const auto before = fileState();
    const auto id = *m_canvas->selection();
    const auto& track = before.document->tracks[id.index];
    const int otherLayer = track.layer == 1 ? 6 : 1;
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("trackEndpointDialog"));
    dialog.setWindowTitle(QStringLiteral("编辑自由走线 · %1 · %2 mil").arg(layerName(track.layer)).arg(track.width));
    auto* layout = new QFormLayout(&dialog);
    auto* endpoint = new QComboBox(&dialog);
    endpoint->setObjectName(QStringLiteral("trackEndpoint"));
    endpoint->addItem(QStringLiteral("起点 (%1, %2)").arg(qint64(track.start.x())).arg(qint64(track.start.y())));
    endpoint->addItem(QStringLiteral("终点 (%1, %2)").arg(qint64(track.end.x())).arg(qint64(track.end.y())));
    if (dragged) {
        endpoint->setCurrentIndex(*dragged == TrackEndpoint::Start ? 0 : 1);
        endpoint->setEnabled(false);
    } else {
        endpoint->addItem(QStringLiteral("整段换到%1（层 %2）").arg(layerName(otherLayer)).arg(otherLayer));
    }
    auto* x = new QLineEdit(&dialog); x->setObjectName(QStringLiteral("endpointX"));
    auto* y = new QLineEdit(&dialog); y->setObjectName(QStringLiteral("endpointY"));
    auto* message = new QLabel(&dialog);
    message->setObjectName(QStringLiteral("endpointMessage"));
    message->setWordWrap(true);
    layout->addRow(QStringLiteral("修改项："), endpoint);
    if (dragged) {
        layout->addRow(new QLabel(QStringLiteral("拖动取点：(%1, %2) mil").arg(int(point.x())).arg(int(point.y())), &dialog));
        layout->addRow(new QLabel(detail, &dialog));
    }
    layout->addRow(QStringLiteral("绝对 X（mil）："), x);
    layout->addRow(QStringLiteral("绝对 Y（mil）："), y);
    layout->addRow(new QLabel(QStringLiteral("相邻走线不动，不自动补过孔。请自行核对连接。"), &dialog));
    layout->addRow(message);
    const auto preview = [&] {
        if (endpoint->currentIndex() == 2) {
            message->setText(m_canvas->layerVisible(otherLayer)
                ? QStringLiteral("只改图层：%1 → %2，端点与线宽不变。").arg(layerName(track.layer), layerName(otherLayer))
                : QStringLiteral("目标层已隐藏。请取消后先显示目标层。"));
            return;
        }
        bool xOk = false, yOk = false;
        const auto px = x->text().toInt(&xOk), py = y->text().toInt(&yOk);
        if (!xOk || !yOk || px < -1000000 || px > 1000000 || py < -1000000 || py > 1000000) {
            message->setText(QStringLiteral("坐标范围 ±1000000 mil，整数输入，不吸附。"));
            return;
        }
        const bool start = endpoint->currentIndex() == 0;
        const auto other = start ? track.end : track.start;
        message->setText(QStringLiteral("修改后：(%1, %2) → (%3, %4) mil")
            .arg(start ? px : int(other.x())).arg(start ? py : int(other.y()))
            .arg(start ? int(other.x()) : px).arg(start ? int(other.y()) : py));
    };
    connect(x, &QLineEdit::textChanged, &dialog, preview);
    connect(y, &QLineEdit::textChanged, &dialog, preview);
    const auto loadPoint = [&](int index) {
        const bool layer = index == 2;
        layout->setRowVisible(x, !layer);
        layout->setRowVisible(y, !layer);
        const auto p = dragged ? point : (index == 0 ? track.start : track.end);
        x->setText(QString::number(qint64(p.x())));
        y->setText(QString::number(qint64(p.y())));
        preview();
    };
    connect(endpoint, &QComboBox::currentIndexChanged, &dialog, loadPoint);
    loadPoint(endpoint->currentIndex());
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("应用修改"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    layout->addRow(buttons);
    connect(endpoint, &QComboBox::currentIndexChanged, &dialog, &QWidget::adjustSize);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        if (!isCurrent(before) || m_canvas->selection() != id || !selectedSimpleTrackEditable()) {
            dialog.reject();
            if (!m_loading) statusBar()->showMessage(QStringLiteral("板图或选择已变化，走线未修改。"), 10000);
            return;
        }
        const int index = endpoint->currentIndex();
        QString error;
        if (!dragged && index == 2) {
            if (!m_canvas->layerVisible(otherLayer)) { preview(); return; }
            if (!m_editSession.setTrackLayer(id, before.revision, otherLayer, &error)) {
                message->setText(error);
                return;
            }
        } else {
            bool xOk = false, yOk = false;
            const auto px = x->text().toInt(&xOk), py = y->text().toInt(&yOk);
            if (!xOk || !yOk) {
                message->setText(QStringLiteral("请输入整数坐标，不接受小数或空值。"));
                return;
            }
            if (index != 0 && index != 1) { message->setText(QStringLiteral("请选择起点或终点。")); return; }
            const auto which = index == 0 ? TrackEndpoint::Start : TrackEndpoint::End;
            if (dragged && which != *dragged) { dialog.reject(); return; }
            if (!m_editSession.setTrackEndpoint(id, before.revision, which, {qreal(px), qreal(py)}, &error)) {
                message->setText(error);
                return;
            }
        }
        publishWorkingDocument();
        dialog.accept();
    });
    dialog.exec();
    if (before.original == m_editSession.original() && !m_loading) m_canvas->setFocus(Qt::ShortcutFocusReason);
}

void MainWindow::splitTrackDialog() {
    if (!selectedSimpleTrackEditable() || m_confirmingDiscard || !trackPlacementEntryRejection().isEmpty()) return;
    m_canvas->cancelEndpointDrag();
    const auto before = fileState();
    const auto id = *m_canvas->selection();
    const auto& track = before.document->tracks[id.index];
    const auto suggested = BoardEditSession::suggestedSplitPoint(track);
    if (!suggested) return;

    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("splitTrackDialog"));
    dialog.setWindowTitle(QStringLiteral("打断自由走线 · %1 · %2 mil").arg(layerName(track.layer)).arg(track.width));
    auto* layout = new QFormLayout(&dialog);
    const auto format = [](QPointF p) { return QStringLiteral("(%1, %2)").arg(int(p.x())).arg(int(p.y())); };
    layout->addRow(new QLabel(QStringLiteral("原走线：%1 → %2 mil").arg(format(track.start), format(track.end)), &dialog));
    layout->addRow(new QLabel(QStringLiteral("选择线内整数点。两段在此相接，不留缺口。"), &dialog));
    auto* x = new QLineEdit(QString::number(int(suggested->x())), &dialog);
    auto* y = new QLineEdit(QString::number(int(suggested->y())), &dialog);
    x->setObjectName(QStringLiteral("splitX"));
    y->setObjectName(QStringLiteral("splitY"));
    layout->addRow(QStringLiteral("分点 X（mil）："), x);
    layout->addRow(QStringLiteral("分点 Y（mil）："), y);
    auto* message = new QLabel(&dialog);
    message->setObjectName(QStringLiteral("splitMessage"));
    message->setMinimumHeight(message->fontMetrics().lineSpacing() * 2);
    layout->addRow(message);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    auto* ok = buttons->button(QDialogButtonBox::Ok);
    ok->setText(QStringLiteral("分成两段"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    layout->addRow(buttons);
    const auto input = [&]() -> std::optional<QPointF> {
        bool xOk = false, yOk = false;
        const QPointF point(x->text().toInt(&xOk), y->text().toInt(&yOk));
        if (!xOk || !yOk || !BoardEditSession::isSplitPoint(track, point)) return {};
        return point;
    };
    const auto preview = [&] {
        const auto point = input();
        ok->setEnabled(point.has_value());
        message->setText(point ? QStringLiteral("前段：%1 → %2\n后段：%2 → %3").arg(format(track.start), format(*point), format(track.end))
                               : QStringLiteral("请输入原线段内部的整数坐标，不能选两端。"));
    };
    connect(x, &QLineEdit::textChanged, &dialog, preview);
    connect(y, &QLineEdit::textChanged, &dialog, preview);
    preview();
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        if (!isCurrent(before) || m_canvas->selection() != id || !selectedSimpleTrackEditable()) {
            dialog.reject();
            if (!m_loading) statusBar()->showMessage(QStringLiteral("板图或选择已变化，走线未分段。"), 10000);
            return;
        }
        const auto point = input();
        if (!point) return;
        QString error;
        if (!m_editSession.splitTrack(id, before.revision, *point, &error)) {
            message->setText(error);
            return;
        }
        publishWorkingDocument();
        dialog.accept();
    });
    dialog.exec();
    if (before.original == m_editSession.original() && !m_loading) m_canvas->setFocus(Qt::ShortcutFocusReason);
}

void MainWindow::trackActionDialog(TrackAction action) {
    const bool block = action != TrackAction::MoveSingle;
    const bool copying = action == TrackAction::CopyBlock;
    const auto keyContext=m_keyContextGeneration;
    const auto before = fileState();
    const auto selection = m_canvas->selection();
    const auto indices = m_canvas->selectedTracks();
    const auto targetIsCurrent = [&] {
        if (block) {
            if (!isCurrent(before) || !blockSelectionAvailable() || indices.isEmpty()
                || indices != m_canvas->selectedTracks() || m_confirmingDiscard) return false;
            for (const auto index : indices)
                if (!m_canvas->layerVisible(before.document->tracks[index].layer)) return false;
            return true;
        }
        // 单线移动允许仅排队读取；同一修订内换选也要拒绝旧位移。
        return before.revision == m_editSession.revision() && selection == m_canvas->selection() && selectedTrackEditable();
    };
    cancelTrackPlacement();
    if (!targetIsCurrent()) return;
    const bool joining = action == TrackAction::JoinBlock;
    QString counts;
    if (block && !joining) {
        qsizetype top = 0;
        for (const auto index : indices) if (before.document->tracks[index].layer == 1) ++top;
        counts = QStringLiteral("共 %1 条：顶层 %2 条，底层 %3 条。")
                     .arg(indices.size()).arg(top).arg(indices.size() - top);
    }
    if (joining || action == TrackAction::DeleteBlock) {
        QString error;
        if (joining) {
            const auto result = m_editSession.previewJoin(indices, before.revision, &error);
            if (!result) { statusBar()->showMessage(error, 10000); return; }
            const auto& first = before.document->tracks[indices[0]];
            const auto joint = first.start == result->start ? first.end : first.start;
            counts = QStringLiteral("%1 · 宽 %2 mil · 两段合为一条\n合并后：(%3, %4) → (%5, %6) mil\n移除公共端点：(%7, %8) mil\n保留走线 #%9，移除 #%10。")
                .arg(layerName(result->layer)).arg(result->width)
                .arg(int(result->start.x())).arg(int(result->start.y())).arg(int(result->end.x())).arg(int(result->end.y()))
                .arg(int(joint.x())).arg(int(joint.y())).arg(indices[0] + 1).arg(indices[1] + 1);
        }
        QMessageBox box(joining ? QMessageBox::Question : QMessageBox::Warning,
            joining ? QStringLiteral("合并两段共线走线？") : QStringLiteral("删除框选走线？"),
            counts + QStringLiteral("\n仅修改工作副本，Ctrl+Z 可整组撤销。"), QMessageBox::NoButton, this);
        box.setObjectName(joining ? QStringLiteral("joinBlockDialog") : QStringLiteral("deleteBlockDialog"));
        auto* confirm = joining ? box.addButton(QStringLiteral("合并为一条"), QMessageBox::AcceptRole)
                                : box.addButton(QStringLiteral("删除 %1 条走线").arg(indices.size()), QMessageBox::DestructiveRole);
        auto* cancel = box.addButton(QStringLiteral("取消"), QMessageBox::RejectRole);
        box.setDefaultButton(cancel);
        box.setEscapeButton(cancel);
        box.exec();
        if (box.clickedButton() == confirm && targetIsCurrent()) {
            const bool committed = joining ? m_editSession.joinTracks(indices, before.revision, &error)
                                           : m_editSession.deleteTracks(indices, before.revision, &error);
            if (committed) publishWorkingDocument();
            else statusBar()->showMessage(error, 10000);
        }
        if (before.original == m_editSession.original() && !m_loading) m_canvas->setFocus(Qt::ShortcutFocusReason);
        return;
    }
    if (copying && !TrackCreationPolicy::capacityRejection(*before.document, indices.size()).isEmpty()) return;
    BoardCommandDialog dialog(this);
    dialog.setObjectName(copying ? QStringLiteral("copyTrackDialog") : QStringLiteral("moveTrackDialog"));
    dialog.setWindowTitle(copying ? QStringLiteral("复制框选走线")
                                : block ? QStringLiteral("移动框选走线") : QStringLiteral("移动所选自由走线"));
    auto* layout = new QFormLayout(&dialog);
    if (block) {
        const auto note = copying ? QStringLiteral("\n原线不动。请核对副本位置，不自动检查重叠。")
                                  : QStringLiteral("\n未选走线不跟随，请核对连接。");
        layout->addRow(new QLabel(counts + note, &dialog));
    }
    if (!block && m_editSession.mixedTrackEditable(*selection,before.revision))
        layout->addRow(new QLabel(QStringLiteral("混合编辑：只移动隔离信号线，原位和目标均须留出 10 mil 间距。"),&dialog));
    auto* dx = new QLineEdit(QStringLiteral("0"), &dialog); dx->setObjectName(QStringLiteral("moveDeltaX"));
    auto* dy = new QLineEdit(QStringLiteral("0"), &dialog); dy->setObjectName(QStringLiteral("moveDeltaY"));
    layout->addRow(QStringLiteral("ΔX（整数 mil，向右为正）："), dx);
    layout->addRow(QStringLiteral("ΔY（整数 mil，向上为正）："), dy);
    if (!block) layout->addRow(QStringLiteral("按起点定位，不使用 Δ"),movePointerButton(dialog));
    const auto hint = QStringLiteral("位移范围 ±2000000；端点范围 ±1000000 mil。原件不改，编辑后可另存为。");
    auto* error = new QLabel(hint, &dialog);
    error->setWordWrap(true); error->setObjectName(QStringLiteral("moveError")); layout->addRow(error);
    for (auto* field : {dx, dy})
        connect(field, &QLineEdit::textChanged, &dialog, [error, hint] { error->setText(hint); });
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(copying ? QStringLiteral("复制") : QStringLiteral("移动"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消")); layout->addRow(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        bool xOk = false, yOk = false;
        const auto x = dx->text().toLongLong(&xOk), y = dy->text().toLongLong(&yOk);
        if (!xOk || !yOk || x < -2000000 || x > 2000000 || y < -2000000 || y > 2000000) {
            error->setText(QStringLiteral("请输入 ±2000000 范围内的整数 mil，不接受小数或非有限值。")); return;
        }
        if (!targetIsCurrent()) { dialog.reject(); return; }
        if (!block && x == 0 && y == 0) { dialog.accept(); return; }
        QString message;
        const QPointF delta{qreal(x), qreal(y)};
        if (block) {
            const bool committed = copying ? m_editSession.copyTracks(indices, before.revision, delta, &message)
                                           : m_editSession.moveTracks(indices, before.revision, delta, &message);
            if (!committed) {
                error->setText(message);
                return;
            }
            publishWorkingDocument(copying ? QStringLiteral("已复制 %1 条走线。按 Ctrl+0 查看全图，请核对副本位置和连接。")
                                                 .arg(indices.size()) : QString());
            dialog.accept();
        } else if (moveSelectedTrack(delta, &message)) dialog.accept();
        else error->setText(message);
    });
    if (dialog.exec()==PointerRequested && !block && targetIsCurrent() && isCurrent(before))
        beginPointerMove(before,keyContext);
    if (before.original == m_editSession.original() && !m_loading) m_canvas->setFocus(Qt::ShortcutFocusReason);
}

void MainWindow::updateFileInfo() {
    if (!m_editSession.original()) {
        m_infoText->setPlainText(QStringLiteral("尚未打开文件。\n\n"
            "Ctrl+O：只读载入原件并建立工作副本。\n"
            "画布内按 F，再按 L：同一命令的旧式入口。\n\n"
            "支持自由走线移动、删除及撤销重做。%1\n"
            "可另存为全新 PCB 文件，不能覆盖原件。").arg(trackCreationDescription()));
        if (!m_editSession.original()) setWindowTitle(QStringLiteral("PT Renew · 工作副本编辑 · 另存为新文件"));
        return;
    }
    const auto& original = *m_editSession.original();
    const auto& current = *m_editSession.document();
    QString text = QStringLiteral("当前工作副本：%1\n工作修订：%2\n当前图元：%3；走线：%4\n"
        "走线可移动、删除。%8另存为仅创建新文件，不覆盖任何已有文件。\n\n"
        "原输入（始终只读，以下不是工作副本的文件摘要）：\n文件：%5\n格式：PCB FILE 4\n原输入大小：%6 字节\n"
        "原输入 SHA-256：\n%7\n\n原输入记录数：\n")
        .arg(m_editSession.dirty()?QStringLiteral("有未另存为的更改"):QStringLiteral("未修改或与最近另存为一致"))
        .arg(m_editSession.revision()).arg(current.primitiveCount()).arg(current.tracks.size())
        .arg(original.filePath.isEmpty() ? QStringLiteral("新建空白板图（内存模板，无磁盘原件）") : original.filePath,
             QString::number(original.byteSize),original.sha256,trackCreationDescription());
    if (original.filePath.isEmpty() && m_savedPath.isEmpty())
        text.prepend(QStringLiteral("未命名板图，尚未另存。\n"));
    for (auto it = original.recordCounts.cbegin(); it != original.recordCounts.cend(); ++it)
        text += QStringLiteral("%1：%2\n").arg(it.key()).arg(it.value());
    text += QStringLiteral("\n单位：mil（1 mil = 0.0254 mm）\n文字与部分轮廓近似，不可用于生产输出。\n");
    for (const auto& warning : original.warnings) text += warning + QLatin1Char('\n');
    if (!m_savedPath.isEmpty())
        text += QStringLiteral("\n最近另存为：%1\n已写出大小：%2 字节\n已写出 SHA-256：\n%3\n外部 NET 仍独立载入，不会写入 PCB。\n")
            .arg(m_savedPath,QString::number(m_savedBytes),m_savedSha256);
    m_infoText->setPlainText(text);
    // textChanged 可以使旧来源失效；标题只能从回调返回后的实际来源读取。
    if (const auto& active = m_editSession.original()) {
        const auto path = active->filePath.isEmpty() ? m_savedPath : active->filePath;
        setWindowTitle(QStringLiteral("%1%2 · 工作副本 · 可另存为 · PT Renew")
            .arg(path.isEmpty() ? QStringLiteral("未命名板图") : QFileInfo(path).fileName(),
                 m_editSession.dirty() ? QStringLiteral(" * 已修改") : QString()));
    }
}

void MainWindow::updateSelectionInfo() {
    updateEditingActions();
    const auto id=m_canvas->selection();
    m_netlistBrowser->setSelectedPrimitive(m_canvas->focusedComponent() || m_canvas->mixedBlock()
        || m_canvas->definingBlock() || !m_canvas->selectedTracks().isEmpty() ? std::nullopt : id);
    m_actions.value(QStringLiteral("selection.next"))->setEnabled(m_canvas->overlapCount()>1);
    if (const auto& mixed=m_canvas->mixedBlock()) {
        auto text=mixed->summary;
        if (m_canvas->definingBlock() || text.isEmpty()) text=QStringLiteral("按住左键拖框，完整包入可见图元。\n元件须全部成员可见且入框。");
        else if (!mixed->records.isEmpty()) {
            text+=QStringLiteral("\nB → M 或 Ctrl+Shift+B 整批移动。");
            text+=mixed->records.partialComponent ? QStringLiteral("\n有元件未完整入框，不能复制。")
                : QStringLiteral("\nB → C 或 Ctrl+Shift+C 整组复制。");
        }
        text+=QStringLiteral("\n板框和隐藏层不选。仅隔离铜与两面丝印，任一不合格整批拒绝。Esc 清除。");
        if (!mixed->records.isEmpty()) text+=QStringLiteral("\n整件按一项计，成员不另计数。");
        m_selectionText->setPlainText(text);
        m_selectionDock->show(); m_selectionDock->raise();
        return;
    }
    if (m_canvas->definingBlock() || !m_canvas->selectedTracks().isEmpty()) {
        const auto* copy = m_actions.value(QStringLiteral("block.copy"));
        m_selectionText->setPlainText(m_canvas->definingBlock()
            ? QStringLiteral("按住左键拖出矩形，框选两端都在框内的可见自由走线。Esc 取消。")
            : QStringLiteral("已框选 %1 条自由走线。\nCtrl+Shift+B 移动整组。\n%2\n%3Ctrl+Delete 确认删除，Esc 清除选择。\n未选走线不跟随，不自动修复连接。")
                .arg(m_canvas->selectedTracks().size())
                .arg(copy->isEnabled() ? QStringLiteral("Ctrl+Shift+C 复制整组。") : copy->statusTip())
                .arg(m_canvas->selectedTracks().size() == 2 ? QStringLiteral("Ctrl+Shift+J 合并同层共线相接的两段。\n") : QString()));
        m_selectionDock->show(); m_selectionDock->raise();
        return;
    }
    if (m_canvas->focusedComponent() && m_canvas->document()) {
        m_selectionText->setPlainText(QStringLiteral("Ctrl+Alt+M 预览元件位移（只读）。\n\n")
            + componentDescription(*m_canvas->document(),*m_canvas->focusedComponent()));
        m_selectionDock->show(); m_selectionDock->raise();
        return;
    }
    if (!id || !m_canvas->document()) {
        m_selectionText->setPlainText(QStringLiteral("尚未选择图元。\n\n单击画布中的图元查看尺寸和来源。\n"
            "同位置再次单击或 Ctrl+Tab 切换本次点击的重叠候选。\n"
            "画布内 Esc 或单击空白处清除选择。\n\n"
            "钻孔内点击归属焊盘/过孔对象；文字按近似包围框选择。\n属性面板只读；可用菜单移动或删除所选自由走线，再另存为新 PCB。"));
    } else {
        QString info=primitiveDescription(*m_canvas->document(),*id);
        info.prepend(QStringLiteral("本次命中：%1 / %2\n图层：%3\n\n")
            .arg(m_canvas->overlapPosition()>=0?m_canvas->overlapPosition()+1:1)
            .arg(qMax<qsizetype>(1,m_canvas->overlapCount()))
            .arg(layerName(primitiveLayer(*m_canvas->document(),*id))));
        if (selectedSimpleTrackEditable()) {
            info += QStringLiteral("\n\nCtrl+E 编辑端点或换层。按住 Shift 拖动单个端点，松开后确认；建议开启网格吸附。");
            if (m_actions.value(QStringLiteral("move.break"))->isEnabled())
                info += QStringLiteral("\nCtrl+B 在整数坐标处分成相接的两段。");
            else if (id == m_canvas->selection() && !BoardEditSession::suggestedSplitPoint(m_canvas->document()->tracks[id->index]))
                info += QStringLiteral("\n线内没有整数坐标，不能分段。");
        }
        m_selectionText->setPlainText(info);
        m_selectionDock->show(); m_selectionDock->raise();
    }
}

void MainWindow::updateMeasurementInfo() {
    updateEditingActions();
    const auto result=m_canvas->measurement();
    const auto start=m_canvas->measurementStart();
    const bool active=m_canvas->measurementMode();
    m_actions.value(QStringLiteral("measure.toggle"))->setEnabled(m_canvas->document()!=nullptr);
    m_actions.value(QStringLiteral("measure.toggle"))->setChecked(active);
    m_actions.value(QStringLiteral("measure.snap"))->setEnabled(m_canvas->document()!=nullptr);
    m_actions.value(QStringLiteral("measure.snap"))->setChecked(m_canvas->measurementSnapEnabled());
    m_actions.value(QStringLiteral("measure.clear"))->setEnabled(result.has_value() || start.has_value());
    QString text=active?QStringLiteral("测量模式：依次单击两点，画布内 Esc 退出。\n"):QStringLiteral("测量模式已关闭。\n");
    auto unit=[](qreal value) { return QStringLiteral("%1 mil（%2 mm）").arg(QString::number(value,'f',2),QString::number(value*0.0254,'f',4)); };
    if (start) text+=QStringLiteral("\n第一点：X=%1，Y=%2 mil\n等待第二点。\n").arg(start->x(),0,'f',2).arg(start->y(),0,'f',2);
    if (result) {
        text+=QStringLiteral("\n起点：X=%1，Y=%2 mil\n终点：X=%3，Y=%4 mil\n\nΔX：%5\nΔY：%6\n距离：%7\n方向角：%8°\n")
            .arg(result->start.x(),0,'f',2).arg(result->start.y(),0,'f',2)
            .arg(result->end.x(),0,'f',2).arg(result->end.y(),0,'f',2)
            .arg(unit(result->deltaX()),unit(result->deltaY()),unit(result->distance()))
            .arg(result->angleDegrees(),0,'f',2);
        auto origin = [this](const std::optional<PrimitiveId>& anchor) {
            if (!anchor || !m_canvas->document()) return QStringLiteral("屏幕自由取点");
            const auto source = primitiveSource(*m_canvas->document(), *anchor);
            return QStringLiteral("模型几何捕捉（源文件行 %1）").arg(source.line);
        };
        text += QStringLiteral("起点来源：%1\n终点来源：%2\n").arg(origin(result->startAnchor), origin(result->endAnchor));
    } else if (!start) text+=active?QStringLiteral("\n尚无测量结果，请在画布依次单击两点。\n"):QStringLiteral("\n尚无测量结果。请在画布内按 Ctrl+M，或从信息菜单进入两点测量。\n");
    text += m_canvas->measurementSnapEnabled()
        ? QStringLiteral("\n端点捕捉已开启：靠近可见图元的端点或中心时显示黄色方框。\n超出捕捉范围时仍为自由取点，不捕捉网格或文字。\n")
        : QStringLiteral("\n当前为屏幕自由取点。可在信息菜单开启端点捕捉，或在画布内按 Ctrl+Shift+M。\n");
    text+=QStringLiteral("结果按当前模型坐标计算；自由取点受屏幕精度影响。\n不是 DRC 或制造尺寸验收；不写入板图。\n"
                        "完成一组后可继续取两点，清除命令删除结果；退出模式保留已完成结果。");
    m_measureText->setPlainText(text);
    if (active) { m_measureDock->show(); m_measureDock->raise(); }
    updateViewStatus();
}

void MainWindow::updateViewStatus() {
    m_viewStatus->setText(QStringLiteral("缩放 %1%　网格%2　%3　工作副本%4 · 另存为新文件")
        .arg(qRound(m_canvas->zoom() * 100)).arg(m_canvas->gridVisible() ? QStringLiteral("开") : QStringLiteral("关"))
        .arg(trackPlacement().state() != TrackPlacementState::Idle ? QStringLiteral("走线取点中")
             : m_canvas->definingBlock() ? QStringLiteral("框选中")
             : !m_canvas->selectedTracks().isEmpty() ? QStringLiteral("已选 %1 条").arg(m_canvas->selectedTracks().size())
             : m_canvas->measurementMode()?QStringLiteral("测量取点中"):QStringLiteral("选择模式"))
        .arg(m_editSession.dirty()?QStringLiteral("已修改"):QStringLiteral("未修改"))
        +(m_canvas->draftKinds().isEmpty() ? QString() : QStringLiteral(" · 草图 %1 类").arg(m_canvas->draftKinds().size())));
}

}

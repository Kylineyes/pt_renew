#pragma once

#include "application/BoardEditSession.h"
#include "application/StudioMacros.h"
#include "application/TrackCreationPolicy.h"
#include "application/PadPairController.h"
#include "application/RoutePreviewController.h"
#include "application/TrackPlacementController.h"
#include "io/LegacyFreeTrackCodec.h"
#include "io/OwnedBoardFile.h"
#include <QHash>
#include <QMainWindow>
#include <QMap>
#include <QPainterPath>
#include <functional>
#include <optional>

class QAction;
class QDialogButtonBox;
class QDockWidget;
class QLabel;
class QMenu;
class QPlainTextEdit;
class QPushButton;
class QShortcut;
class QTimer;

namespace pt {

class BoardCanvas;
class ComponentBrowser;
class LibraryBrowser;
class NetlistBrowser;

class MainWindow final : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;
    bool inspectFile(const QString& path);
    void requestOpenFile(const QString& path);
    void requestOpenFileWithNetlist(const QString& path, const QString& netlistPath);
    void openLibrary(const QString& path);
    void openNetlist(const QString& path);
    const BoardEditSession& editSession() const { return m_editSession; }
    bool moveSelectedTrack(QPointF delta, QString* error = nullptr);
    bool deleteSelectedTrack();
    bool saveAsFile(const QString& path, QString* error = nullptr);
    // 显式内部验收另存；调用方指定编码，不代表正式新增策略或原软件通用默认值。
    bool saveAsFileWithCreated(const QString& path, const LegacyFreeTrackCodec::Options& options,
        QString* error = nullptr);
    // 显式内部验收入口；正式命令另受 CommandCatalog 能力门与受限新增策略约束。
    bool beginTrackPlacement(int width, int layer, QString* error = nullptr);
    bool setTrackPlacementStart(QPointF point, QString* error = nullptr);
    bool previewTrackPlacementEnd(QPointF point, QString* error = nullptr);
    bool commitTrackPlacement(QString* error = nullptr);
    bool pickTrackPlacementPoint(QPointF point, QString* error = nullptr);
    void cancelTrackPlacement();
    const PadPairController& padPair() const { return m_padPairController; }
    bool padPairActive() const { return m_padPairContext.has_value(); }
    const RoutePreviewController& routePreview() const { return m_routePreview; }
    bool padPairReady() const { return m_padPairReady; }
    const TrackPlacementSession& trackPlacement() const { return m_trackPlacement.placement(); }

protected:
    void closeEvent(QCloseEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

signals:
    void commandInvoked(const QString& id);
    void boardLoadFinished(bool succeeded);

private:
    struct FileState {
        quint64 loadGeneration, saveGeneration, revision;
        std::shared_ptr<const BoardDocument> document, original;
    };
    FileState fileState() const;
    bool isCurrent(const FileState& state) const;
    void refreshBoardViews(bool editing);
    void requestBoardRead(const QString& path, std::optional<QString> netlistPath);
    bool applyReadResult(const TrackCreationPolicy::CheckedBoard& checked, const QString& path, quint64 generation);
    bool updateLoadState(quint64 generation, bool loading);
    bool invalidatePendingLoad();
    void createMenus();
    bool confirmDiscard();
    bool selectedTrackEditable() const;
    bool componentPadsVisible() const;
    void configureBoardKeys();
    void stopBoardKeys();
    bool boardKeysActive() const;
    using NumericValues=QMap<QString,int>;
    struct CommandValues {
        NumericValues numbers;
        QString text,field;
        bool isEmpty() const { return numbers.isEmpty() && text.isEmpty() && field.isEmpty(); }
    };
    KeyExpansion boardKeyPlan(const LegacyKeyTable& table, const LegacyKey& entry,CommandValues* values=nullptr) const;
    CommandValues m_keyValues;
    void jumpLocationDialog(const NumericValues& values);
    void jumpNamedDialog(PrimitiveKind kind,const QString& exact);
    void jumpKeyTarget(bool net,const QString& exact);
    void confirmJump(const FileState& state,QDialog& dialog,QDialogButtonBox* buttons,
                     const std::function<std::optional<QPointF>()>& target);
    LegacyKeyTable m_boardKeys;
    QList<QShortcut*> m_boardShortcuts;
    LegacyKeyQueue m_boardQueue;
    QTimer* m_boardTimer=nullptr;
    bool m_boardKeysEnabled=true;
    QString m_notifyingBoardKey;
    quint64 m_keyRevision=0, m_keyLoad=0, m_keyContextGeneration=0;
    std::optional<PrimitiveId> m_keySelection;
    bool m_askDeleteTrack=false;
    QStringList m_menuColors;
    void boardPalette();
    void menuColors();
    void editingOptions();
    int m_currentSignalLayer=1, m_currentWidth=12;
    void boardTrackDialog(const QString& command,const NumericValues& values);
    void editTrackWidth(PrimitiveId id,const CommandValues& values);
    Pad m_defaultPad{{},80,80,1,30,0,13,QStringLiteral("P")};
    Pad m_defaultVia{{},50,50,1,20,0,13,{}};
    struct PointerMove {
        std::optional<PrimitiveId> id;
        std::optional<qsizetype> component;
        QPointF origin;
        quint64 networkGeneration;
        int turns;
        bool mixed;
        MixedBlock block;
        QList<QPainterPath> copies;
        bool repeating=false;
    };
    struct PointerSession {
        FileState state;
        int layer;
        QString caption;
        std::variant<BoardEditSession::Artwork,BoardEditSession::PlacedLand,PointerMove> placement;
        QPainterPath localOutline;
        bool glyphs=false;
        bool installing=false;
    };
    std::optional<PointerSession> m_pointer;
    bool m_pointerBusy=false, m_pointerCommand=false;
    void beginPointer(PointerSession session,quint64 keyContext);
    bool pointerCurrent() const;
    void cancelPointer();
    void pointerPoint(QPointF point,bool commit);
    static constexpr int PointerRequested=2;
    QPushButton* movePointerButton(QDialog& dialog);
    void beginPointerMove(const FileState& state,quint64 keyContext,int turns=-1,bool mixed=false);
    void movePointerPoint(const PointerMove& move,QPointF point,bool commit);
    bool movePointerTarget(const PointerMove& move,QPoint target,bool commit,QString& reason);
    void landDialog(bool via,bool defaults,const CommandValues& values);
    void removeLand(PrimitiveId id);
    void editFreePad(PrimitiveId id,bool moveOnly,const CommandValues& values);
    int m_defaultArcWidth=8, m_defaultTextHeight=100;
    bool m_silkDialogActive=false;
    void silkDefault(bool arc,const CommandValues& values);
    void editSilk(PrimitiveId id,bool moveOnly,bool placing,const CommandValues& values);
    void removeSilk(PrimitiveId id);
    void changeComponentList(bool adding);
    void editFocusedComponent();
    void findNetTarget(bool jump);
    void highlightConnection();
    void beginRoutePreview();
    void commitRoutePreview();
    void backRoutePreview();
    void syncRoutePreview(std::optional<QPointF> hover={},const QString& rejection={});
    void beginPadPair();
    void cancelPadPair();
    bool padPairHistoryAvailable(const std::shared_ptr<const Netlist>& network) const;
    bool padPairCurrent() const;
    void padPairPoint(QPointF point,bool confirm);
    void syncPadPair(std::optional<QPointF> hover={},const QString& rejection={});
    struct PadPairContext {
        FileState state;
        std::shared_ptr<const Netlist> network;
        quint64 networkGeneration,keyContext,generation;
    };
    std::optional<PadPairContext> m_padPairContext;
    PadPairController m_padPairController;
    RoutePreviewController m_routePreview;
    QPushButton* m_routePreviewStart=nullptr;
    quint64 m_padPairGeneration=0;
    bool m_padPairReady=false,m_routeCommand=false;
    QDockWidget* m_padPairDock=nullptr;
    QPlainTextEdit* m_padPairText=nullptr;
    void boardAutomationDialog(bool routing);
    void trackBlockFile(bool write);
    bool blockSelectionAvailable() const;
    bool mixedBlockAvailable() const;
    bool mixedRepeatAvailable() const;
    void mixedBlockDialog(bool copying=false,bool repeating=false,const NumericValues& values={});
    enum class TrackAction { MoveSingle, MoveBlock, CopyBlock, JoinBlock, DeleteBlock };
    void trackActionDialog(TrackAction action);
    void restoreTracksDialog(int requested);
    void repeatPlacementDialog(const QString& command,const NumericValues& values);
    int m_repeatCount=1;
    QPoint m_repeatOffset{100,0};
    void splitTrackDialog();
    bool selectedSimpleTrackEditable() const;
    void editTrackDialog(std::optional<TrackEndpoint> dragged = {}, QPointF point = {}, const QString& detail = {});
    QString trackPickDetail(QPointF point, QPointF raw, qsizetype index) const;
    QString trackPlacementEntryRejection(bool requireNonModal = true) const;
    void trackPlacementDialog();
    bool startPlacement(int width, int layer, bool polyline, QString* error);
    bool appendPolylinePoint(QPointF point, const QString& detail, QString* error);
    enum class EndInput { Canvas, PanelEditing, PanelPicked, CanvasPicked, InvalidVertex };
    bool usingTrackSnap() const;
    bool previewEndFrom(QPointF point, EndInput input, QString* error);
    void syncPolylineFields();
    void syncTrackPlacement();
    bool checkTrackPlacementContext(QString* error);
    void cancelInteraction();
    void saveAsDialog();
    void saveOwnedDialog();
    OwnedBoardFile m_owned;
    bool saveAsFileImpl(const QString& path, const LegacyFreeTrackCodec::Options* options, QString* error,bool update=false);
    void publishWorkingDocument(const QString& notice = {});
    Q_SIGNAL void editingContextRefreshed();
    void updateEditingActions();
    void updateFileInfo();
    void executeCommand(const QString& id,const CommandValues& values={});
    void showLegacyMenu(const QString& key);
    void clearFileInfo();
    void updateViewStatus();
    void updateSelectionInfo();
    void updateMeasurementInfo();
    BoardEditSession m_editSession;
    // 仅在成功换板或清板时更新，不随工作修订或焦点变化重复解析。
    std::weak_ptr<const BoardDocument> m_trackPolicyOriginal;
    QString m_trackPolicyRejection;
    TrackPlacementController m_trackPlacement{m_editSession};
    QDockWidget* m_trackDock = nullptr;
    QLabel* m_trackStatus = nullptr;
    EndInput m_endInput = EndInput::Canvas;
    QString m_startSnapInfo, m_endSnapInfo;
    BoardCanvas* m_canvas = nullptr;
    QDockWidget* m_infoDock = nullptr;
    QLabel* m_trackAvailability = nullptr;
    QPlainTextEdit* m_infoText = nullptr;
    QDockWidget* m_selectionDock = nullptr;
    QPlainTextEdit* m_selectionText = nullptr;
    ComponentBrowser* m_componentBrowser=nullptr;
    LibraryBrowser* m_libraryBrowser=nullptr;
    NetlistBrowser* m_netlistBrowser=nullptr;
    QDockWidget* m_measureDock=nullptr;
    QPlainTextEdit* m_measureText=nullptr;
    QLabel* m_viewStatus = nullptr;
    QHash<QString, QAction*> m_actions;
    QHash<QString, QMenu*> m_menus;
    quint64 m_loadGeneration = 0;
    quint64 m_saveGeneration = 0;
    quint64 m_networkGeneration = 0;
    quint64 m_editActionsGeneration = 0;
    QString m_statusTip;
    bool m_loading = false;
    bool m_confirmingDiscard = false;
    QString m_savedPath, m_savedSha256;
    qint64 m_savedBytes = 0;
};

}

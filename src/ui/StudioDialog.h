#pragma once

#include "application/StudioBoard.h"
#include "application/PadProfiles.h"
#include "geometry/StudioClearance.h"
#include <QDialog>

class QComboBox;
class QLabel;
class QTimer;
class QPushButton;
class QSpinBox;

namespace pt {
class StudioCanvas;
class NetlistBrowser;

class StudioDialog final : public QDialog {
    Q_OBJECT
public:
    explicit StudioDialog(QWidget* parent = nullptr);
    static void manageCatalog(QWidget* parent,bool adding=false);
public slots:
    void reject() override;
protected:
    void closeEvent(QCloseEvent* event) override;
private:
    bool confirmDiscard();
    bool m_confirmedClose = false;
    void refresh();
    void placementDefaults();
    int m_arcWidth = 0;
    int m_textHeight = 100;
    int m_textStroke = 6;
    void selectSnapGrid(int mil);
    void setMacroGrid(int mil);
    void jumpToMacroOrigin();
    void jumpFromMacro(const QString& target);
    void setupFromMacro(const QString& options);
    void splitSelectedTrack();
    void cancelCanvasPoints();
    void installMacros(QWidget* canvas, QPushButton* control);
    void setupBackup();
    void backupNow();
    QTimer* m_backupTimer = nullptr;
    QString m_backupDirectory;
    std::optional<quint64> m_backupRevision;
    void saveCurrent();
    void saveAs();
    void openProject();
    void planeStack();
    QByteArray m_stackProfile;
    void externalPlane(QRectF area);
    int m_planeGrid = 100, m_planeWidth = 20;
    void inspectHighlight(bool previewRemoval);
    void optimizeRoutes();
    void pruneNetwork();
    void cleanRoutes();
    void autoRoute(bool reroute = false);
    void improvePlacement();
    void populateFromNet();
    void placeLibraryPart(QPoint point, int replaceNumber = 0);
    int m_repeatCount = 1;
    QPoint m_repeatOffset{100,0};
    void restoreDeleted(int requested);
    void repeatPlacement(int suggestedCount = 0);
    void insertBlockFile(QPoint anchor);
    void editBlock(QRectF area);
    void editItem(qsizetype row, quint64 revision);
    void dispatchSelected(const QString& action);
    void showProperties(qsizetype row, quint64 revision, StudioObject object, const QString& focus = {}, const QString& preset = {});
    SpacingRules m_spacing;
    PadProfiles m_profiles;
    QString m_profileName;
    bool managePads(std::optional<StudioHole> selected);
    void manageLibrary();
    void manageApertures(QWidget* parent);
    void viewGerber(QWidget* parent);
    void exportProject();
    void designReport();
    void generateNetlist();
    void inspectSpacingRules();
    void reviewLayers();
    unsigned m_hiddenReviewLayers = 0;
    void inspectProject();
    void deleteItem(qsizetype row, quint64 revision, bool forcePrompt = false);
    void updateBoardSize();
    StudioSession m_session;
    NetlistBrowser* m_network = nullptr;
    std::shared_ptr<const BoardDocument> m_netBoard;
    void syncNetwork(bool newProject = false);
    void updateAirwires();
    void displayAirwires();
    bool m_wireBusy = false;
    quint64 m_wireGeneration = 0;
    QComboBox *m_wireMode = nullptr, *m_wireBias = nullptr;
    QLabel* m_wireStatus = nullptr;
    std::shared_ptr<const struct AirwirePlan> m_wires;
    StudioCanvas* m_canvas = nullptr;
    QSpinBox* m_width = nullptr;
    QSpinBox* m_height = nullptr;
    QSpinBox* m_trackWidth = nullptr;
    QComboBox* m_layer = nullptr;
    QComboBox* m_parts = nullptr;
    QLabel* m_status = nullptr;
    std::optional<QPoint> m_start;
};

}

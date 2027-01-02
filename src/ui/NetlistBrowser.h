#pragma once
#include "geometry/CopperConnectivity.h"
#include <QDockWidget>
#include <optional>
class QListWidget;
class QComboBox;
class QLineEdit;
class QLabel;
class QPushButton;
class QPlainTextEdit;
namespace pt {
class NetlistBrowser final : public QDockWidget {
    Q_OBJECT
public:
    explicit NetlistBrowser(QWidget* parent=nullptr);
    void setBoard(std::shared_ptr<const BoardDocument> board, bool preserveExternal = false);
    void chooseFile();
    void requestFile(const QString& path);
    bool loadFile(const QString& path);
    void clearExternal();
    void focusSearch();
    void clearHighlight();
    void runCopperAnalysis();
    void setSelectedPrimitive(std::optional<PrimitiveId> id);
    void identifySelection();
    void locateIdentifiedNet();
    bool copperAnalysisRunning() const { return m_analyzing; }
    const NetlistMapping& mapping() const { return m_mapping; }
    const Netlist* netlist() const { return m_active.get(); }
    bool readingNetlist() const { return m_loadingGeneration.has_value(); }
    std::shared_ptr<const Netlist> activeFor(const BoardDocument* board) const {
        return board && board == m_board.get() ? m_active : nullptr;
    }
signals:
    void sourceContextChanging();
    void activeNetlistChanged();
    void padsHighlighted(const QList<qsizetype>& pads);
    void padActivated(qsizetype index);
    void primitiveActivated(pt::PrimitiveId id);
    void netlistLoaded(bool success);
    void copperAnalysisFinished();
private:
    void clearCoverage();
    void updateIdentification();
    void ensureIdentification();
    std::optional<PrimitiveId> m_selectedPrimitive;
    std::optional<CopperOwnership> m_ownership;
    bool m_identifying=false;
    quint64 m_selectionGeneration=0;
    QWidget* m_identificationBox=nullptr;
    QPlainTextEdit* m_identification=nullptr;
    QPushButton* m_locateNet=nullptr;
    void rebuild(bool samePins=false);
    void filter();
    void updateStatus();
    void showCurrent(bool highlight=true);
    void updateDetails(QString nodesText);
    bool apply(const NetlistReadResult& result);
    std::shared_ptr<const BoardDocument> m_board;
    std::shared_ptr<const Netlist> m_external,m_active;
    NetlistMapping m_mapping;
    quint64 m_viewGeneration=0;
    bool m_rowsReady=false;
    QLineEdit* m_search=nullptr;
    QComboBox* m_source=nullptr;
    bool m_useExternal=true;
    QListWidget* m_nets=nullptr;
    class NodeListModel;
    NodeListModel* m_nodes=nullptr;
    int m_matchCount=0;
    QWidget* m_coverageBox=nullptr;
    QLabel* m_coverageStatus=nullptr;
    QListWidget* m_coverageIssues=nullptr;
    QPlainTextEdit* m_details=nullptr;
    int m_networkStart=-1;
    int m_networkLength=0;
    bool m_writingDetails=false;
    std::optional<QString> m_pendingDetails;
    std::optional<quint64> m_pendingCopperFinished;
    QLabel* m_status=nullptr;
    QPushButton* m_open=nullptr;
    QPushButton* m_clear=nullptr;
    QPushButton* m_copper=nullptr;
    QString m_copperReport;
    quint64 m_copperGeneration=0;
    bool m_analyzing=false;
    bool m_changingCoverage=false;
    bool m_restartCopper=false;
    std::optional<quint64> m_loadingGeneration;
    quint64 m_generation=0;
    QString m_error, m_notice;
};
}

#pragma once

#include "../core/workloadManager.h"

#include <QWidget>

class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

// ---------------------------------------------------------------------------
// Workloads, as `dotnet workload` reports them.
//
// Everything in this view is discovered rather than declared: the table
// columns are whatever headers the CLI printed, and the action buttons are
// built from the verbs `dotnet workload --help` advertises. A workload, a
// column or a verb added by a future SDK therefore shows up without a change
// here, and one removed stops being offered.
//
// The only structural assumption is that the first column is the workload ID,
// which is what every verb takes as its argument.
// ---------------------------------------------------------------------------
class WorkloadsPanel : public QWidget
{
    Q_OBJECT

public:
    explicit WorkloadsPanel(WorkloadManager* manager, QWidget* parent = nullptr);

    // Re-runs `dotnet workload list` and the current search.
    void refresh();

signals:
    // A verb that changes something was asked for; the main window confirms
    // it and owns the log pane the output goes to.
    void verbRequested(const QString& verb, const QStringList& workloadIds);

private:
    void buildUi();
    void rebuildVerbButtons();
    void runSearch();
    void fillTable(QTableWidget* table, const WorkloadTable& data) const;
    void updateButtons() const;
    void refreshIcons() const;

    // IDs selected in whichever table has focus, so one set of buttons can
    // serve both tables.
    [[nodiscard]] QStringList selectedIds() const;

    WorkloadManager* m_manager = nullptr;

    QTableWidget* m_installed = nullptr;
    QTableWidget* m_available = nullptr;
    QLineEdit* m_search = nullptr;
    QPushButton* m_searchButton = nullptr;
    QLabel* m_status = nullptr;
    QLabel* m_notes = nullptr;
    QWidget* m_verbBar = nullptr;

    QStringList m_verbs;
    // Buttons keyed by the verb they run, so updateButtons() can enable each
    // one according to whether it needs a selection.
    QHash<QString, QPushButton*> m_verbButtons;
};

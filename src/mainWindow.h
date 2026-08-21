#pragma once

#include <QList>
#include <QMainWindow>

#include "core/installRunner.h"

class AvailablePanel;
class InstallRunner;
class InstalledPanel;
class OperationLog;
class ReleaseCatalog;
class WorkloadManager;
class WorkloadsPanel;
class QSplitter;
class QTabWidget;
struct InstalledComponent;

// ---------------------------------------------------------------------------
// The window: three tabs over a shared output pane.
//
// It owns the two things that must not run twice at once - the installer and
// the workload driver - and serializes access to them, because both write into
// the same .NET root and a second polkit prompt on top of a running install is
// not something a user can reason about.
// ---------------------------------------------------------------------------
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void buildToolbar();
    void buildCentralWidget();
    void connectOperations();
    void refreshTabIcons() const;

    void refreshAll();
    void refreshInstalledViews();
    void openSettings();

    // Shows or hides the pane and remembers the choice. Does nothing when the
    // pane is disabled entirely - that switch lives in Settings, not here.
    void setOutputOpen(bool open);
    // Re-reads the settings that change what the window is, rather than what
    // it is showing: the install root and whether the output pane exists.
    void applySettings();

    void handleInstallRequest(const QList<InstallRequest>& requests, bool preconfirmed);
    // Starts the next queued install, or reports the batch finished.
    void startNextQueued();
    void handleRemoveRequest(const InstalledComponent& component);
    void handleSetDefaultRequest(const InstalledComponent& component);
    void handleClearDefaultRequest();
    void handleWorkloadVerb(const QString& verb, const QStringList& workloadIds);

    void beginOperation(const QString& description);
    void endOperation(bool ok, const QString& message);

    // True when nothing is running, after telling the user why if something
    // is. Everything that would start a child process asks this first.
    [[nodiscard]] bool ensureIdle();
    void setOperationInProgress(bool running) const;

    QTabWidget* m_tabs = nullptr;
    QSplitter* m_splitter = nullptr;
    InstalledPanel* m_installedPanel = nullptr;
    AvailablePanel* m_availablePanel = nullptr;
    WorkloadsPanel* m_workloadsPanel = nullptr;
    OperationLog* m_log = nullptr;

    // Installs run one at a time: they all write into the same .NET root, and
    // a second polkit prompt on top of a running install is not something a
    // user can reason about.
    QList<InstallRequest> m_installQueue;
    int m_queueTotal = 0;
    int m_queueFailures = 0;

    ReleaseCatalog* m_catalog = nullptr;
    InstallRunner* m_installer = nullptr;
    WorkloadManager* m_workloads = nullptr;

    class SvgIconButton* m_refreshButton = nullptr;
    class SvgIconButton* m_outputButton = nullptr;
    // QToolBar::addWidget wraps the widget in a QAction, and it is the action
    // that owns visibility on a toolbar - hiding the widget alone leaves the
    // slot occupied.
    class QAction* m_outputAction = nullptr;
    class QLabel* m_rootLabel = nullptr;
};

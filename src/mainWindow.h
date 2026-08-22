#pragma once

#include <QList>
#include <QMainWindow>

#include "core/installRunner.h"
#include "core/installedCatalog.h"

class AvailablePanel;
class InstallRunner;
class InstalledPanel;
class OperationLog;
class OperationStatus;
class ReleaseCatalog;
class WorkloadManager;
class WorkloadsPanel;
class QSplitter;
class QTabWidget;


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
    // Moves the log into its own window, and back when that window closes.
    void popOutLog();
    void dockLog();
    // Re-reads the settings that change what the window is, rather than what
    // it is showing: the install root and whether the output pane exists.
    void applySettings();

    void handleInstallRequest(const QList<InstallRequest>& requests, bool preconfirmed);
    // Starts the next queued install, or reports the batch finished.
    void startNextQueued();
    void handleRemoveRequest(const QList<InstalledComponent>& components);
    // Hands package-owned versions to the package manager that owns them, as
    // a single command.
    void removeViaPackageManager(const QList<InstalledComponent>& components);
    // Both return a sentence describing what they changed, or an empty
    // string. The caller folds them into the one completion message rather
    // than popping a second toast on top of the first.
    //
    // Puts the default SDK back when a successful install moved it.
    QString restorePreviousDefaultSdk();
    // Keeps ~/global.json honest after anything changes what is installed: a
    // pin to a version that is gone makes every dotnet command fail, and the
    // first SDK on a machine should just work.
    QString reconcileDefaultSdk();
    void handleSetDefaultRequest(const InstalledComponent& component);
    void handleClearDefaultRequest();
    void handleWorkloadVerb(const QString& verb, const QStringList& workloadIds);

    // Output goes to the console and to the progress strip, which reads the
    // phase out of it.
    void appendOutputLine(const QString& line);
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
    OperationStatus* m_status = nullptr;

    // Installs run one at a time: they all write into the same .NET root, and
    // a second polkit prompt on top of a running install is not something a
    // user can reason about.
    QList<InstallRequest> m_installQueue;
    int m_queueTotal = 0;
    int m_queueFailures = 0;

    // The SDK that resolved before an install batch started. .NET makes the
    // newest installed SDK the default, so installing a newer one silently
    // changes it; this is what lets that be put back.
    DotnetVersion m_defaultBeforeInstall;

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
    // Owns the log while it is popped out; null while it is docked.
    class QDialog* m_logWindow = nullptr;
};

#include "mainWindow.h"

#include "appConfig.h"
#include "appVersion.h"
#include "core/defaultSdk.h"
#include "core/dotnetPaths.h"
#include "core/elevation.h"
#include "core/installRunner.h"
#include "core/installedCatalog.h"
#include "core/releaseCatalog.h"
#include "core/workloadManager.h"
#include "debug.h"
#include "dialogs/packageRemoveDialog.h"
#include "dialogs/setDefaultDialog.h"
#include "dialogs/settingsDialog.h"
#include "panels/availablePanel.h"
#include "panels/installedPanel.h"
#include "panels/workloadsPanel.h"
#include "iconUtils.h"
#include "themeManager.h"
#include "widgets/infoBanner.h"
#include "widgets/operationLog.h"
#include "widgets/operationStatus.h"
#include "widgets/svgIconButton.h"
#include "widgets/toastNotification.h"

#include <QAction>
#include <QCloseEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QDialog>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTabWidget>
#include <QToolBar>
#include <QVBoxLayout>

namespace
{
constexpr int WINDOW_WIDTH = 1000;
constexpr int WINDOW_HEIGHT = 720;
constexpr int TOOLBAR_ICON_PIXELS = 18;
// The log gets a third of the height, which is enough to read a stack of
// download progress lines without crowding out the list above it.
constexpr int PANEL_STRETCH = 2;
constexpr int LOG_STRETCH = 1;

// Floors for the splitter, not preferred sizes: between them the log can be
// dragged from a couple of lines to roughly three quarters of the window.
constexpr int TABS_MINIMUM_HEIGHT = 160;
constexpr int LOG_MINIMUM_HEIGHT = 90;

constexpr int LOG_WINDOW_WIDTH = 820;
constexpr int LOG_WINDOW_HEIGHT = 520;
constexpr int TAB_ICON_PIXELS = 15;

// Tab index to icon, in the order the tabs are added.
constexpr const char* TAB_ICONS[] = {
    ":/assets/box-seam.svg",
    ":/assets/box-arrow-down.svg",
    ":/assets/puzzle.svg",
};
} // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent)
{
    setObjectName(QStringLiteral("mainWindow"));
    setWindowTitle(tr(".NET Manager"));
    resize(WINDOW_WIDTH, WINDOW_HEIGHT);

    m_catalog   = new ReleaseCatalog(this);
    m_installer = new InstallRunner(this);
    m_workloads = new WorkloadManager(this);

    buildToolbar();
    buildCentralWidget();
    connectOperations();

    const QByteArray geometry = AppConfig::instance().windowGeometry();
    if (geometry.isEmpty() == false)
    {
        restoreGeometry(geometry);
    }
    const QByteArray splitter = AppConfig::instance().splitterState();
    if (splitter.isEmpty() == false)
    {
        m_splitter->restoreState(splitter);
    }

    // After restoreState, which would otherwise bring the pane back with the
    // saved sizes regardless of the preference.
    applySettings();

    refreshAll();
}

void MainWindow::buildToolbar()
{
    QToolBar* toolbar = addToolBar(tr("Main"));
    toolbar->setObjectName(QStringLiteral("toolbar"));
    toolbar->setMovable(false);
    toolbar->setFloatable(false);
    toolbar->setIconSize({TOOLBAR_ICON_PIXELS, TOOLBAR_ICON_PIXELS});

    m_rootLabel = new QLabel(toolbar);
    m_rootLabel->setObjectName(QStringLiteral("processLabel"));
    toolbar->addWidget(m_rootLabel);

    QWidget* spacer = new QWidget(toolbar);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    toolbar->addWidget(spacer);

    m_outputButton = new SvgIconButton(QStringLiteral(":/assets/terminal.svg"),
                                       {TOOLBAR_ICON_PIXELS, TOOLBAR_ICON_PIXELS}, toolbar);
    m_outputButton->setCheckable(true);
    connect(m_outputButton, &SvgIconButton::toggled, this,
            [this](const bool on)
            {
                setOutputOpen(on);
            });
    m_outputAction = toolbar->addWidget(m_outputButton);

    m_refreshButton = new SvgIconButton(QStringLiteral(":/assets/arrow-clockwise.svg"),
                                        {TOOLBAR_ICON_PIXELS, TOOLBAR_ICON_PIXELS}, toolbar);
    m_refreshButton->setToolTip(tr("Refresh everything"));
    connect(m_refreshButton, &SvgIconButton::clicked, this, [this]
    {
        if (ensureIdle() == false) return;
        m_availablePanel->refresh(true);
        refreshInstalledViews();
        m_workloadsPanel->refresh();
    });
    toolbar->addWidget(m_refreshButton);

    SvgIconButton* settings = new SvgIconButton(QStringLiteral(":/assets/gear.svg"),
                                                {TOOLBAR_ICON_PIXELS, TOOLBAR_ICON_PIXELS},
                                                toolbar);
    settings->setToolTip(tr("Settings"));
    connect(settings, &SvgIconButton::clicked, this, &MainWindow::openSettings);
    toolbar->addWidget(settings);
}

void MainWindow::buildCentralWidget()
{
    QWidget* central = new QWidget(this);
    QVBoxLayout* root = new QVBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Said once, up front: without polkit nothing that writes will work, and
    // finding that out at the end of a download is worse.
    const QString elevationProblem = Elevation::unavailableReason();
    if (elevationProblem.isEmpty() == false && DotnetPaths::installRootNeedsElevation())
    {
        root->addWidget(new InfoBanner(elevationProblem.toHtmlEscaped(), central));
    }

    m_splitter = new QSplitter(Qt::Vertical, central);
    m_splitter->setObjectName(QStringLiteral("mainSplitter"));
    m_splitter->setChildrenCollapsible(true);

    m_tabs = new QTabWidget(m_splitter);
    m_tabs->setObjectName(QStringLiteral("mainTabs"));

    m_installedPanel = new InstalledPanel(m_tabs);
    m_availablePanel = new AvailablePanel(m_catalog, m_tabs);
    m_workloadsPanel = new WorkloadsPanel(m_workloads, m_tabs);

    m_tabs->addTab(m_installedPanel, tr("Installed"));
    m_tabs->addTab(m_availablePanel, tr("Available"));
    m_tabs->addTab(m_workloadsPanel, tr("Workloads"));
    m_tabs->setIconSize({TAB_ICON_PIXELS, TAB_ICON_PIXELS});
    refreshTabIcons();

    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this,
            [this]
            {
                refreshTabIcons();
            });

    m_log = new OperationLog(m_splitter);

    m_splitter->addWidget(m_tabs);
    m_splitter->addWidget(m_log);
    m_splitter->setStretchFactor(0, PANEL_STRETCH);
    m_splitter->setStretchFactor(1, LOG_STRETCH);

    // A QTabWidget's minimumSizeHint is large enough to stop the splitter
    // giving the log much room at all. Lowering it is what lets the log be
    // dragged up to most of the window.
    m_tabs->setMinimumHeight(TABS_MINIMUM_HEIGHT);
    m_log->setMinimumHeight(LOG_MINIMUM_HEIGHT);

    root->addWidget(m_splitter, 1);

    // Outside the splitter, so popping the console out or turning it off
    // never takes the progress and Cancel with it.
    m_status = new OperationStatus(central);
    root->addWidget(m_status);

    setCentralWidget(central);
}

void MainWindow::refreshTabIcons() const
{
    const ThemeManager& theme = ThemeManager::instance();
    const QSize size(TAB_ICON_PIXELS, TAB_ICON_PIXELS);

    for (int i = 0; i < m_tabs->count() && i < static_cast<int>(std::size(TAB_ICONS)); ++i)
    {
        m_tabs->setTabIcon(i, IconUtils::themedIcon(QLatin1String(TAB_ICONS[i]),
                                                    theme.iconColor(),
                                                    theme.disabledIconColor(), size));
    }
}

void MainWindow::connectOperations()
{
    connect(m_installedPanel, &InstalledPanel::removeRequested, this,
            &MainWindow::handleRemoveRequest);
    connect(m_installedPanel, &InstalledPanel::setDefaultRequested, this,
            &MainWindow::handleSetDefaultRequest);
    connect(m_installedPanel, &InstalledPanel::clearDefaultRequested, this,
            &MainWindow::handleClearDefaultRequest);
    connect(m_availablePanel, &AvailablePanel::installRequested, this,
            &MainWindow::handleInstallRequest);
    connect(m_workloadsPanel, &WorkloadsPanel::verbRequested, this,
            &MainWindow::handleWorkloadVerb);

    connect(m_status, &OperationStatus::cancelRequested, this, [this]
    {
        m_installer->cancel();
        m_workloads->cancel();
    });
    connect(m_log, &OperationLog::popOutRequested, this, &MainWindow::popOutLog);

    connect(m_installer, &InstallRunner::started, this, &MainWindow::beginOperation);
    connect(m_installer, &InstallRunner::outputLine, this, &MainWindow::appendOutputLine);
    connect(m_installer, &InstallRunner::finished, this, &MainWindow::endOperation);

    connect(m_workloads, &WorkloadManager::started, this, &MainWindow::beginOperation);
    connect(m_workloads, &WorkloadManager::outputLine, this, &MainWindow::appendOutputLine);
    connect(m_workloads, &WorkloadManager::finished, this, &MainWindow::endOperation);
}

void MainWindow::appendOutputLine(const QString& line)
{
    m_log->appendLine(line);
    m_status->appendLine(line);
}

void MainWindow::beginOperation(const QString& description)
{
    // The pane is not forced open here. Whether it appears at all is the
    // user's setting, and overriding it because this code thinks the moment is
    // important is how a "hide this" switch stops meaning anything. The log is
    // still recorded either way, so turning the pane on mid-operation shows
    // everything that has happened so far.
    m_log->beginOperation(description);
    m_status->begin(description);
    setOperationInProgress(true);
}

void MainWindow::endOperation(const bool ok, const QString& message)
{
    m_log->endOperation(message);
    m_status->end();
    setOperationInProgress(false);

    // The disk changed either way: a failed install can still have unpacked
    // part of a version before giving up.
    QStringList notes;
    const QString reconciled = reconcileDefaultSdk();
    if (reconciled.isEmpty() == false)
    {
        notes << reconciled;
    }
    refreshInstalledViews();

    if (ok == false)
    {
        ++m_queueFailures;
        // One failure does not say the rest would fail too, but continuing to
        // prompt for a root password after something went wrong is worse than
        // stopping and letting the user read the log.
        const bool hadQueue = m_installQueue.isEmpty() == false;
        m_installQueue.clear();

        QStringList failureText{message};
        if (hadQueue)
        {
            failureText << tr("The remaining updates were not started.");
        }
        failureText += notes;

        QMessageBox::warning(this, tr("Operation failed"),
                             failureText.join(QStringLiteral("\n\n")));
        m_queueTotal = 0;
        return;
    }

    // A queued batch reports once at the end rather than per item.
    if (m_installQueue.isEmpty() == false)
    {
        startNextQueued();
        return;
    }

    const QString restored = restorePreviousDefaultSdk();
    if (restored.isEmpty() == false)
    {
        notes << restored;
    }

    // One toast: a second popping up on top of the first hides it.
    ToastNotification::popup(this, (QStringList{message} + notes).join(QLatin1Char(' ')));
}

void MainWindow::setOperationInProgress(const bool running) const
{

    // The tabs stay usable so the log can be read alongside the list, but
    // nothing that would start a second child process is reachable.
    m_installedPanel->setEnabled(running == false);
    m_availablePanel->setEnabled(running == false);
    m_workloadsPanel->setEnabled(running == false);
    m_refreshButton->setEnabled(running == false);
}

bool MainWindow::ensureIdle()
{
    if (m_installer->isRunning() == false && m_workloads->isRunning() == false)
    {
        return true;
    }

    QMessageBox::information(this, tr("Busy"),
                             tr("Wait for the operation in progress to finish, or cancel it."));
    return false;
}

void MainWindow::refreshAll()
{
    refreshInstalledViews();
    m_availablePanel->refresh();
    m_workloadsPanel->refresh();
}

void MainWindow::refreshInstalledViews()
{
    m_installedPanel->refresh();
    m_availablePanel->setInstalledVersions(InstalledCatalog::scan());
}

void MainWindow::openSettings()
{
    SettingsDialog dialog(this);
    connect(&dialog, &SettingsDialog::settingsChanged, this, [this]
    {
        // The install location can change here, which changes what every view
        // is about - not just its contents.
        applySettings();
        refreshInstalledViews();
        m_availablePanel->refresh();
    });
    dialog.exec();
}

void MainWindow::applySettings()
{
    const AppConfig& config = AppConfig::instance();

    m_rootLabel->setText(tr("Managing %1").arg(DotnetPaths::installRoot()));

    // With the pane turned off there is nothing to toggle, so the button goes
    // too rather than sitting there doing nothing.
    const bool enabled = config.outputPaneEnabled();
    m_outputAction->setVisible(enabled && m_logWindow == nullptr);

    // While the log is in its own window it is always visible, and the
    // docked-pane preference says nothing about it.
    if (m_logWindow != nullptr)
    {
        m_log->setVisible(true);
        return;
    }

    m_log->setVisible(enabled && config.outputPaneOpen());

    const QSignalBlocker blocker(m_outputButton);
    m_outputButton->setChecked(m_log->isVisible());
    m_outputButton->setToolTip(m_log->isVisible() ? tr("Hide the output pane")
                                                  : tr("Show the output pane"));
}

void MainWindow::popOutLog()
{
    if (m_logWindow != nullptr)
    {
        m_logWindow->raise();
        m_logWindow->activateWindow();
        return;
    }

    m_logWindow = new QDialog(this);
    m_logWindow->setWindowTitle(tr("Output - .NET Manager"));
    m_logWindow->setObjectName(QStringLiteral("logWindow"));
    m_logWindow->resize(LOG_WINDOW_WIDTH, LOG_WINDOW_HEIGHT);

    QVBoxLayout* layout = new QVBoxLayout(m_logWindow);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_log);

    m_log->setPopOutAvailable(false);
    m_log->setVisible(true);

    // Closing the window has to give the widget back, or the pane is gone for
    // the rest of the session.
    connect(m_logWindow, &QDialog::finished, this, &MainWindow::dockLog);

    m_logWindow->show();
    applySettings();
}

void MainWindow::dockLog()
{
    if (m_logWindow == nullptr)
    {
        return;
    }

    m_splitter->addWidget(m_log);
    m_log->setPopOutAvailable(true);

    m_logWindow->deleteLater();
    m_logWindow = nullptr;

    applySettings();
}

void MainWindow::setOutputOpen(const bool open)
{
    if (AppConfig::instance().outputPaneEnabled() == false)
    {
        return;
    }

    AppConfig::instance().setOutputPaneOpen(open);
    applySettings();
}

void MainWindow::handleInstallRequest(const QList<InstallRequest>& requests,
                                      const bool preconfirmed)
{
    if (requests.isEmpty() || ensureIdle() == false)
    {
        return;
    }

    // preconfirmed means a dialog has already listed every version involved.
    // Otherwise ask - and for a batch, name what is in it, because "Update"
    // on a channel row can cover an SDK and two runtimes at once.
    const bool needsConfirmation =
        preconfirmed == false
        && (requests.size() > 1 || AppConfig::instance().confirmBeforeInstall());

    if (needsConfirmation)
    {
        QStringList lines;
        for (const InstallRequest& request : requests)
        {
            lines << QStringLiteral("- ") + request.describe();
        }

        const QString question =
            requests.size() == 1
                ? tr("Install %1 into %2?")
                      .arg(requests.first().describe(), DotnetPaths::installRoot())
                : tr("Install the following into %1?\n\n%2")
                      .arg(DotnetPaths::installRoot(), lines.join(QLatin1Char('\n')));

        const QMessageBox::StandardButton answer =
            QMessageBox::question(this, tr("Install"), question,
                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
        if (answer != QMessageBox::Yes)
        {
            return;
        }
    }

    // Captured before anything is installed: .NET resolves the newest SDK, so
    // a successful install can move the default without the user asking.
    m_defaultBeforeInstall = InstalledCatalog::resolveDefaultSdk();

    m_installQueue = requests;
    m_queueTotal = static_cast<int>(requests.size());
    m_queueFailures = 0;
    startNextQueued();
}

QString MainWindow::reconcileDefaultSdk()
{
    QList<DotnetVersion> sdks;
    const QList<InstalledComponent> components = InstalledCatalog::scan();
    for (const InstalledComponent& component : components)
    {
        if (component.kind == ComponentKind::Sdk)
        {
            sdks.append(component.version);
        }
    }

    const DefaultPin pin = DefaultSdk::read();
    QString error;

    if (sdks.isEmpty())
    {
        // Nothing left to point at. A pin here would only make dotnet fail
        // with a resolver error on every command.
        if (pin.present && pin.version.isValid())
        {
            DefaultSdk::clear(&error);
            DBG_APP(QStringLiteral("No SDK left; cleared the default pin"));
        }
        return {};
    }

    DotnetVersion newest;
    bool pinnedStillInstalled = false;
    for (const DotnetVersion& version : sdks)
    {
        if (newest.isValid() == false || version > newest)
        {
            newest = version;
        }
        if (pin.version.isValid() && version == pin.version)
        {
            pinnedStillInstalled = true;
        }
    }

    if (pin.present && pin.version.isValid() && pinnedStillInstalled == false)
    {
        // The pinned SDK was removed. Falling back to the newest one keeps
        // dotnet working instead of leaving it pointing at nothing.
        if (DefaultSdk::pin(newest, AppConfig::instance().defaultRollForward(), &error))
        {
            DBG_APP(QStringLiteral("Default SDK was removed; now %1").arg(newest.toString()));
            return tr("SDK %1 is now the default.").arg(newest.toString());
        }
        return {};
    }

    // With no pin at all, dotnet already resolves the newest installed SDK,
    // which is what the first install on a machine should get.
    return {};
}

QString MainWindow::restorePreviousDefaultSdk()
{
    if (m_defaultBeforeInstall.isValid() == false
        || AppConfig::instance().keepDefaultSdkOnInstall() == false)
    {
        return {};
    }

    const DotnetVersion previous = m_defaultBeforeInstall;
    m_defaultBeforeInstall = {};

    const DotnetVersion now = InstalledCatalog::resolveDefaultSdk();
    if (now.isValid() == false || now == previous)
    {
        return {};
    }

    // The old default has to still exist to be pinned back to.
    bool stillInstalled = false;
    const QList<InstalledComponent> components = InstalledCatalog::scan();
    for (const InstalledComponent& component : components)
    {
        if (component.kind == ComponentKind::Sdk && component.version == previous)
        {
            stillInstalled = true;
            break;
        }
    }
    if (stillInstalled == false)
    {
        return {};
    }

    QString error;
    if (DefaultSdk::pin(previous, AppConfig::instance().defaultRollForward(), &error) == false)
    {
        DBG_APP(QStringLiteral("Could not keep SDK %1 as the default: %2")
                    .arg(previous.toString(), error));
        return {};
    }

    refreshInstalledViews();
    return tr("Kept SDK %1 as the default by writing %2.")
        .arg(previous.toString(), DefaultSdk::filePath());
}

void MainWindow::startNextQueued()
{
    if (m_installQueue.isEmpty())
    {
        if (m_queueTotal > 1)
        {
            const QString message =
                m_queueFailures == 0
                    ? tr("All %n install(s) finished.", nullptr, m_queueTotal)
                    : tr("%1 of %2 installs failed.")
                          .arg(QString::number(m_queueFailures), QString::number(m_queueTotal));
            ToastNotification::popup(this, message);
        }
        m_queueTotal = 0;
        restorePreviousDefaultSdk();
        return;
    }

    const InstallRequest next = m_installQueue.takeFirst();
    m_installer->install(next);
}

void MainWindow::handleRemoveRequest(const QList<InstalledComponent>& components)
{
    if (components.isEmpty() || ensureIdle() == false)
    {
        return;
    }

    QList<InstalledComponent> ours;
    QList<InstalledComponent> packaged;
    for (const InstalledComponent& component : components)
    {
        if (component.isPackageManaged())
        {
            packaged.append(component);
        }
        else
        {
            ours.append(component);
        }
    }

    // A package-owned version is a different operation with a different
    // confirmation, so the two cannot be folded into one delete.
    if (ours.isEmpty())
    {
        removeViaPackageManager(packaged);
        return;
    }

    if (packaged.isEmpty() == false)
    {
        QMessageBox::information(
            this, tr("Mixed selection"),
            tr("%1 of the selected versions belong to distribution packages and are removed a "
               "different way. Select those on their own to remove them.")
                .arg(packaged.size()));
    }

    QStringList lines;
    for (const InstalledComponent& component : ours)
    {
        lines << QStringLiteral("- ") + component.displayName();
    }

    // Always confirmed, even with confirmations turned off: this deletes
    // files, and the setting is about convenience, not about consent.
    const QMessageBox::StandardButton answer = QMessageBox::question(
        this, tr("Remove"),
        tr("Delete the following?\n\n%1\n\nThis cannot be undone.")
            .arg(lines.join(QLatin1Char('\n'))),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
    {
        return;
    }

    // One command, so one polkit prompt no matter how many were selected.
    m_queueTotal = 0;
    m_queueFailures = 0;
    m_installer->removeMany(ours);
}

void MainWindow::removeViaPackageManager(const QList<InstalledComponent>& components)
{
    // One command covering every selected package, so the user authenticates
    // once rather than once per version.
    QStringList packages;
    QStringList names;
    for (const InstalledComponent& component : components)
    {
        if (packages.contains(component.owningPackage) == false)
        {
            packages.append(component.owningPackage);
        }
        names.append(component.displayName());
    }

    PackageRemoveDialog dialog(packages, names.join(QStringLiteral(", ")), this);
    if (dialog.exec() != QDialog::Accepted)
    {
        return;
    }

    const QStringList parts = dialog.command();
    if (parts.isEmpty())
    {
        return;
    }

    m_installer->runPackageCommand(parts, dialog.needsRoot(), dialog.environment(),
                                   tr("Removing %1").arg(packages.join(QStringLiteral(", "))));
}

void MainWindow::handleSetDefaultRequest(const InstalledComponent& component)
{
    SetDefaultDialog dialog(component.version, this);
    if (dialog.exec() != QDialog::Accepted)
    {
        return;
    }

    QString error;
    if (DefaultSdk::pin(component.version, dialog.rollForward(), &error) == false)
    {
        QMessageBox::warning(this, tr("Could not set the default"), error);
        return;
    }

    refreshInstalledViews();
    ToastNotification::popup(this, tr("SDK %1 is now the default.")
                                       .arg(component.version.toString()));
}

void MainWindow::handleClearDefaultRequest()
{
    const DefaultPin pin = DefaultSdk::read();
    if (pin.present == false || pin.version.isValid() == false)
    {
        QMessageBox::information(this, tr("Nothing to clear"),
                                 tr("No global.json in your home directory is pinning an SDK "
                                    "version, so the newest installed SDK is already the "
                                    "default."));
        return;
    }

    QString error;
    if (DefaultSdk::clear(&error) == false)
    {
        QMessageBox::warning(this, tr("Could not clear the default"), error);
        return;
    }

    refreshInstalledViews();
    ToastNotification::popup(this, tr("The newest installed SDK is now the default."));
}

void MainWindow::handleWorkloadVerb(const QString& verb, const QStringList& workloadIds)
{
    if (ensureIdle() == false)
    {
        return;
    }

    const QString what = workloadIds.isEmpty()
                             ? tr("Run \"dotnet workload %1\"?").arg(verb)
                             : tr("Run \"dotnet workload %1\" on %2?")
                                   .arg(verb, workloadIds.join(QStringLiteral(", ")));

    const QMessageBox::StandardButton answer =
        QMessageBox::question(this, tr("Workloads"), what, QMessageBox::Yes | QMessageBox::No,
                              QMessageBox::Yes);
    if (answer != QMessageBox::Yes)
    {
        return;
    }

    DBG_WORKLOAD(QStringLiteral("User asked for verb: ") + verb);
    m_workloads->run(verb, workloadIds);
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    if (m_installer->isRunning() || m_workloads->isRunning())
    {
        const QMessageBox::StandardButton answer = QMessageBox::question(
            this, tr("Operation in progress"),
            tr("An operation is still running. Cancel it and quit?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes)
        {
            event->ignore();
            return;
        }
        m_installer->cancel();
        m_workloads->cancel();
    }

    AppConfig::instance().setWindowGeometry(saveGeometry());
    AppConfig::instance().setSplitterState(m_splitter->saveState());
    QMainWindow::closeEvent(event);
}

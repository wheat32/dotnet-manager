#include "settingsDialog.h"

#include "../appConfig.h"
#include "../core/dotnetPaths.h"
#include "../core/elevation.h"
#include "../core/packageManager.h"
#include "../themeManager.h"
#include "../widgets/numberSpinner.h"
#include "../widgets/toggleWithStatus.h"
#include "aboutDialog.h"

#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QStandardPaths>
#include <QUrl>
#include <QVBoxLayout>

namespace
{
constexpr int DIALOG_WIDTH  = 660;
constexpr int DIALOG_HEIGHT = 660;
constexpr int WIDE_SPINNER_PIXELS = 56;

constexpr int MIN_CACHE_HOURS = 0;
constexpr int MAX_CACHE_HOURS = 168;

// Adds a small gray explanation under a form row.
QLabel* hint(const QString& text, QWidget* parent)
{
    QLabel* label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("hintLabel"));
    label->setWordWrap(true);
    return label;
}
} // namespace

SettingsDialog::SettingsDialog(QWidget* parent) : QDialog(parent)
{
    setWindowTitle(tr("Settings"));
    setObjectName(QStringLiteral("settingsDialog"));
    resize(DIALOG_WIDTH, DIALOG_HEIGHT);

    QVBoxLayout* root = new QVBoxLayout(this);

    QScrollArea* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    QWidget* content = new QWidget(scroll);
    QVBoxLayout* contentLayout = new QVBoxLayout(content);
    contentLayout->setObjectName(QStringLiteral("settingsContentLayout"));
    contentLayout->addWidget(buildAppearanceSection());
    contentLayout->addWidget(buildCatalogSection());
    contentLayout->addWidget(buildSystemSection());
    contentLayout->addWidget(buildAdvancedSection());
    contentLayout->addWidget(buildLoggingSection());
    contentLayout->addStretch(1);

    scroll->setWidget(content);
    root->addWidget(scroll, 1);

    QDialogButtonBox* buttons = new QDialogButtonBox(this);
    QPushButton* about = buttons->addButton(tr("About"), QDialogButtonBox::HelpRole);
    QPushButton* reset = buttons->addButton(tr("Reset to defaults"), QDialogButtonBox::ResetRole);
    buttons->addButton(QDialogButtonBox::Close);

    connect(about, &QPushButton::clicked, this, [this] { AboutDialog(this).exec(); });
    connect(reset, &QPushButton::clicked, this, &SettingsDialog::confirmResetToDefaults);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
    root->addWidget(buttons);

    loadValues();
    applyDensity();
}

void SettingsDialog::applyDensity() const
{
    const DensityMetrics& metrics = ThemeManager::instance().metrics();

    // Every form row and the gap between group boxes, in one sweep.
    const QList<QLayout*> layouts = findChildren<QLayout*>();
    for (QLayout* layout : layouts)
    {
        layout->setSpacing(metrics.dialogSpacing);
    }
}

QWidget* SettingsDialog::buildAppearanceSection()
{
    QGroupBox* box = new QGroupBox(tr("Appearance"), this);
    QFormLayout* form = new QFormLayout(box);

    m_theme = new QComboBox(box);
    m_theme->addItem(tr("Follow system"), static_cast<int>(AppConfig::Theme::System));
    m_theme->addItem(tr("Dark"), static_cast<int>(AppConfig::Theme::Dark));
    m_theme->addItem(tr("Light"), static_cast<int>(AppConfig::Theme::Light));
    form->addRow(tr("Theme"), m_theme);

    m_density = new QComboBox(box);
    const std::array<UiDensity, 3>& densities = allUiDensities();
    for (const UiDensity density : densities)
    {
        m_density->addItem(uiDensityLabel(density), uiDensityKey(density));
    }
    form->addRow(tr("Density"), m_density);
    form->addRow(QString(), hint(tr("How much padding the interface uses. Compact fits more "
                                    "versions on screen; Comfortable is easier to read at a "
                                    "glance."),
                                 box));

    connect(m_theme, &QComboBox::currentIndexChanged, this, [this] {
        if (m_loading) return;
        const AppConfig::Theme theme =
            static_cast<AppConfig::Theme>(m_theme->currentData().toInt());
        AppConfig::instance().setTheme(theme);
        ThemeManager::instance().setTheme(theme);
    });

    connect(m_density, &QComboBox::currentIndexChanged, this, [this] {
        if (m_loading) return;
        const QString key = m_density->currentData().toString();
        AppConfig::instance().setDensityKey(key);
        ThemeManager::instance().setDensity(uiDensityFromKey(key).value_or(UiDensity::Default));
        applyDensity();
    });

    return box;
}

QWidget* SettingsDialog::buildCatalogSection()
{
    QGroupBox* box = new QGroupBox(tr("Available versions"), this);
    QFormLayout* form = new QFormLayout(box);

    m_showPrereleases = new ToggleWithStatus(box);
    form->addRow(tr("Show pre-releases"), m_showPrereleases);
    form->addRow(QString(), hint(tr("Preview and release-candidate builds. Microsoft supports "
                                    "these for evaluation only, not for production."),
                                 box));

    m_showDailyBuilds = new ToggleWithStatus(box);
    form->addRow(tr("Show daily builds"), m_showDailyBuilds);
    form->addRow(QString(), hint(tr("The newest build published on a channel, with no testing "
                                    "behind it. A daily build has no fixed version number, so "
                                    "each channel offers one row rather than a list."),
                                 box));

    m_showUnsupported = new ToggleWithStatus(box);
    form->addRow(tr("Show out-of-support channels"), m_showUnsupported);
    form->addRow(QString(), hint(tr("Channels past their end-of-life date. They receive no "
                                    "security fixes."),
                                 box));

    m_cacheHours = new NumberSpinner(box);
    m_cacheHours->setRange(MIN_CACHE_HOURS, MAX_CACHE_HOURS);
    m_cacheHours->setTextWidth(WIDE_SPINNER_PIXELS);
    form->addRow(tr("Reuse release data for (hours)"), m_cacheHours);
    form->addRow(QString(), hint(tr("Microsoft's release metadata is cached on disk so the app "
                                    "opens instantly and works offline. Set this to 0 to always "
                                    "fetch it. The refresh button ignores the cache either way."),
                                 box));

    connect(m_showPrereleases, &ToggleWithStatus::toggled, this, [this](const bool on) {
        if (m_loading) return;
        AppConfig::instance().setShowPrereleases(on);
        emit settingsChanged();
    });
    connect(m_showDailyBuilds, &ToggleWithStatus::toggled, this, [this](const bool on) {
        if (m_loading) return;
        AppConfig::instance().setShowDailyBuilds(on);
        emit settingsChanged();
    });
    connect(m_showUnsupported, &ToggleWithStatus::toggled, this, [this](const bool on) {
        if (m_loading) return;
        AppConfig::instance().setShowUnsupported(on);
        emit settingsChanged();
    });
    connect(m_cacheHours, &NumberSpinner::valueChanged, this, [this](const int value) {
        if (m_loading) return;
        AppConfig::instance().setCatalogCacheHours(value);
    });

    return box;
}

QWidget* SettingsDialog::buildSystemSection()
{
    QGroupBox* box = new QGroupBox(tr("System"), this);
    QFormLayout* form = new QFormLayout(box);

    // The field gets the whole column and the buttons sit beneath it: sharing
    // one row leaves a path field too narrow to read a path in.
    m_installRoot = new QLineEdit(box);
    m_installRoot->setPlaceholderText(DotnetPaths::defaultInstallRoot());
    m_installRoot->setClearButtonEnabled(true);
    form->addRow(tr("Install location"), m_installRoot);

    QWidget* rootButtons = new QWidget(box);
    QHBoxLayout* rootLayout = new QHBoxLayout(rootButtons);
    rootLayout->setContentsMargins(0, 0, 0, 0);

    QPushButton* browse = new QPushButton(tr("Browse..."), rootButtons);
    rootLayout->addWidget(browse);

    QPushButton* useDefault = new QPushButton(tr("Use default"), rootButtons);
    rootLayout->addWidget(useDefault);
    rootLayout->addStretch(1);

    form->addRow(QString(), rootButtons);

    m_installRootStatus = new QLabel(box);
    m_installRootStatus->setObjectName(QStringLiteral("hintLabel"));
    m_installRootStatus->setWordWrap(true);
    form->addRow(QString(), m_installRootStatus);

    form->addRow(QString(), hint(tr("Leave this empty to use %1, which is where every "
                                    "distribution's own .NET packages go and the only location "
                                    "the dotnet command on your PATH will find "
                                    "without extra configuration. Point it elsewhere and you "
                                    "will need DOTNET_ROOT set to match.")
                                     .arg(DotnetPaths::defaultInstallRoot()),
                                 box));

    connect(browse, &QPushButton::clicked, this, [this] {
        const QString chosen = QFileDialog::getExistingDirectory(
            this, tr("Choose an install location"),
            m_installRoot->text().isEmpty() ? DotnetPaths::installRoot() : m_installRoot->text());
        if (chosen.isEmpty()) return;
        m_installRoot->setText(chosen);
        commitInstallRoot(chosen);
    });
    connect(useDefault, &QPushButton::clicked, this, [this] {
        m_installRoot->clear();
        commitInstallRoot(QString());
    });
    connect(m_installRoot, &QLineEdit::editingFinished, this,
            [this] { commitInstallRoot(m_installRoot->text()); });

    QLabel* architecture = new QLabel(DotnetPaths::currentArchitecture(), box);
    form->addRow(tr("Architecture"), architecture);

    const PackageManagerInfo& packageManager = PackageManager::detect();
    QLabel* manager = new QLabel(
        packageManager.isValid() ? packageManager.displayName : tr("none detected"), box);
    form->addRow(tr("Package manager"), manager);
    form->addRow(QString(), hint(tr("Versions this package manager owns are shown read-only. "
                                    "Remove those with %1 rather than here.")
                                     .arg(packageManager.isValid()
                                              ? packageManager.displayName
                                              : tr("your package manager")),
                                 box));

    m_confirmBeforeInstall = new ToggleWithStatus(box);
    form->addRow(tr("Confirm before installing or removing"), m_confirmBeforeInstall);

    connect(m_confirmBeforeInstall, &ToggleWithStatus::toggled, this, [this](const bool on) {
        if (m_loading) return;
        AppConfig::instance().setConfirmBeforeInstall(on);
    });

    return box;
}

QWidget* SettingsDialog::buildAdvancedSection()
{
    QGroupBox* box = new QGroupBox(tr("Advanced"), this);
    QFormLayout* form = new QFormLayout(box);

    m_outputPaneEnabled = new ToggleWithStatus(box);
    form->addRow(tr("Output pane"), m_outputPaneEnabled);
    form->addRow(QString(), hint(tr("A pane at the bottom of the window showing the exact command "
                                    "that was run and everything it printed. With this off there "
                                    "is no output pane at all, including while an install is "
                                    "running; with it on, the terminal button in the toolbar "
                                    "opens and closes it."),
                                 box));

    connect(m_outputPaneEnabled, &ToggleWithStatus::toggled, this, [this](const bool on) {
        if (m_loading) return;
        AppConfig::instance().setOutputPaneEnabled(on);
        emit settingsChanged();
    });

    return box;
}

QWidget* SettingsDialog::buildLoggingSection()
{
    QGroupBox* box = new QGroupBox(tr("Logging"), this);
    QFormLayout* form = new QFormLayout(box);

    m_logToFile = new ToggleWithStatus(box);
    form->addRow(tr("Write log to file"), m_logToFile);

    QPushButton* openLogs = new QPushButton(tr("Open log folder"), box);
    form->addRow(QString(), openLogs);
    form->addRow(QString(), hint(tr("Diagnostics that print to the terminal are mirrored into a "
                                    "rotating log file under "
                                    "~/.local/state/dotnet-manager/logs."),
                                 box));

    connect(m_logToFile, &ToggleWithStatus::toggled, this, [this](const bool on) {
        if (m_loading) return;
        AppConfig::instance().setLogToFile(on);
    });
    connect(openLogs, &QPushButton::clicked, this, [] {
        const QString path = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation)
                             + QStringLiteral("/dotnet-manager/logs");
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    });

    return box;
}

void SettingsDialog::loadValues()
{
    m_loading = true;

    const AppConfig& config = AppConfig::instance();

    m_theme->setCurrentIndex(m_theme->findData(static_cast<int>(config.theme())));
    m_density->setCurrentIndex(qMax(0, m_density->findData(config.densityKey())));

    m_showPrereleases->setOn(config.showPrereleases(), false);
    m_showDailyBuilds->setOn(config.showDailyBuilds(), false);
    m_showUnsupported->setOn(config.showUnsupported(), false);
    m_cacheHours->setValue(config.catalogCacheHours());

    m_confirmBeforeInstall->setOn(config.confirmBeforeInstall(), false);
    m_logToFile->setOn(config.logToFile(), false);

    m_installRoot->setText(config.installRoot());
    m_outputPaneEnabled->setOn(config.outputPaneEnabled(), false);
    refreshInstallRootStatus();

    m_loading = false;
}

void SettingsDialog::commitInstallRoot(const QString& path)
{
    if (m_loading) return;

    const QString trimmed = path.trimmed();
    if (trimmed.isEmpty() == false && trimmed.startsWith(QLatin1Char('/')) == false)
    {
        QMessageBox::warning(this, tr("Invalid install location"),
                             tr("Enter an absolute path, starting with \"/\"."));
        m_installRoot->setText(AppConfig::instance().installRoot());
        return;
    }

    AppConfig& config = AppConfig::instance();
    if (config.installRoot() == QDir::cleanPath(trimmed) || (trimmed.isEmpty()
                                                             && config.installRoot().isEmpty()))
    {
        refreshInstallRootStatus();
        return;
    }

    config.setInstallRoot(trimmed);
    m_installRoot->setText(config.installRoot());
    refreshInstallRootStatus();
    emit settingsChanged();
}

void SettingsDialog::refreshInstallRootStatus() const
{
    const QString effective = DotnetPaths::installRoot();
    const QFileInfo info(effective);

    QStringList parts;
    parts << tr("In use: %1").arg(effective);

    if (info.exists() == false)
    {
        parts << tr("does not exist yet - it will be created on the first install");
    }

    if (Elevation::runningAsRoot())
    {
        parts << tr("running as root, so no prompt is needed");
    }
    else if (DotnetPaths::installRootNeedsElevation())
    {
        parts << (Elevation::pkexecAvailable()
                      ? tr("writes there are authorized through pkexec")
                      : tr("NOT WRITABLE - pkexec was not found, so nothing can be installed"));
    }
    else
    {
        parts << tr("writable without administrator rights");
    }

    m_installRootStatus->setText(parts.join(QStringLiteral(" - ")));
}

void SettingsDialog::confirmResetToDefaults()
{
    const QMessageBox::StandardButton answer = QMessageBox::question(
        this, tr("Reset settings"),
        tr("Reset every setting to its default?\n\nThis only affects this app. Nothing is "
           "uninstalled and your default SDK is left alone."),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);

    if (answer != QMessageBox::Yes)
        return;

    AppConfig::instance().resetToDefaults();
    ThemeManager::instance().apply(
        AppConfig::instance().theme(),
        uiDensityFromKey(AppConfig::instance().densityKey()).value_or(UiDensity::Default));
    loadValues();
    applyDensity();
    emit settingsChanged();
}

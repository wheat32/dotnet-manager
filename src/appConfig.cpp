#include "appConfig.h"

#include "debug.h"
#include "fileLogger.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

namespace
{
constexpr int MIN_CACHE_HOURS = 0;
constexpr int MAX_CACHE_HOURS = 168; // one week

// QStandardPaths::GenericConfigLocation resolves to ~/.config on a native
// install, or the sandbox's config dir under Flatpak.
QString configDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
           + QStringLiteral("/dotnet-manager");
}
QString configFile() { return configDir() + QStringLiteral("/app.json"); }

QString boolText(const bool value)
{
    return value ? QStringLiteral("true") : QStringLiteral("false");
}

QString themeText(const AppConfig::Theme theme)
{
    switch (theme)
    {
        case AppConfig::Theme::Dark:
            return QStringLiteral("dark");

        case AppConfig::Theme::Light:
            return QStringLiteral("light");

        case AppConfig::Theme::System:
            break;
    }
    return QStringLiteral("system");
}
} // namespace

AppConfig& AppConfig::instance()
{
    static AppConfig inst;
    return inst;
}

AppConfig::AppConfig() { load(); }

void AppConfig::load()
{
    QFile file(configFile());
    if (file.open(QIODevice::ReadOnly) == false)
        return; // no file yet - every value stays at its default

    const QJsonObject obj = QJsonDocument::fromJson(file.readAll()).object();
    file.close();

    const QString theme = obj.value(QStringLiteral("theme")).toString(QStringLiteral("system"));
    if (theme == QStringLiteral("dark"))
    {
        m_theme = Theme::Dark;
    }
    else if (theme == QStringLiteral("light"))
    {
        m_theme = Theme::Light;
    }
    else
    {
        m_theme = Theme::System;
    }

    m_densityKey = obj.value(QStringLiteral("density")).toString(m_densityKey);

    m_showPrereleases = obj.value(QStringLiteral("show_prereleases")).toBool(false);
    m_showDailyBuilds = obj.value(QStringLiteral("show_daily_builds")).toBool(false);
    m_showUnsupported = obj.value(QStringLiteral("show_unsupported")).toBool(false);
    m_catalogCacheHours =
        obj.value(QStringLiteral("catalog_cache_hours")).toInt(DEFAULT_CATALOG_CACHE_HOURS);

    m_confirmBeforeInstall = obj.value(QStringLiteral("confirm_before_install")).toBool(true);
    m_logToFile            = obj.value(QStringLiteral("log_to_file")).toBool(false);

    m_installRoot       = obj.value(QStringLiteral("install_root")).toString();
    m_keepDefaultSdkOnInstall =
        obj.value(QStringLiteral("keep_default_sdk_on_install")).toBool(true);
    m_defaultRollForward =
        obj.value(QStringLiteral("default_roll_forward")).toString(m_defaultRollForward);
    m_outputPaneEnabled = obj.value(QStringLiteral("output_pane_enabled")).toBool(false);
    m_outputPaneOpen    = obj.value(QStringLiteral("output_pane_open")).toBool(true);

    m_windowGeometry = QByteArray::fromBase64(
        obj.value(QStringLiteral("window_geometry")).toString().toLatin1());
    m_splitterState = QByteArray::fromBase64(
        obj.value(QStringLiteral("splitter_state")).toString().toLatin1());
}

void AppConfig::logLoadedConfig() const
{
    DBG_SETTINGS(QStringLiteral("Config loaded from: ") + configFile());
    DBG_SETTINGS(QStringLiteral("  theme                  = ") + themeText(m_theme));
    DBG_SETTINGS(QStringLiteral("  density                = ") + m_densityKey);
    DBG_SETTINGS(QStringLiteral("  show_prereleases       = ") + boolText(m_showPrereleases));
    DBG_SETTINGS(QStringLiteral("  show_daily_builds      = ") + boolText(m_showDailyBuilds));
    DBG_SETTINGS(QStringLiteral("  show_unsupported       = ") + boolText(m_showUnsupported));
    DBG_SETTINGS(QStringLiteral("  catalog_cache_hours    = ") + QString::number(m_catalogCacheHours));
    DBG_SETTINGS(QStringLiteral("  confirm_before_install = ") + boolText(m_confirmBeforeInstall));
    DBG_SETTINGS(QStringLiteral("  log_to_file            = ") + boolText(m_logToFile));
    DBG_SETTINGS(QStringLiteral("  install_root           = ")
                 + (m_installRoot.isEmpty() ? QStringLiteral("(default)") : m_installRoot));
    DBG_SETTINGS(QStringLiteral("  keep_default_sdk       = ")
                 + boolText(m_keepDefaultSdkOnInstall));
    DBG_SETTINGS(QStringLiteral("  default_roll_forward   = ") + m_defaultRollForward);
    DBG_SETTINGS(QStringLiteral("  output_pane_enabled    = ") + boolText(m_outputPaneEnabled));
    DBG_SETTINGS(QStringLiteral("  output_pane_open       = ") + boolText(m_outputPaneOpen));
}

bool AppConfig::save() const
{
    const QDir dir;
    if (dir.mkpath(configDir()) == false)
        return false;

    QJsonObject obj;
    obj[QStringLiteral("theme")]   = themeText(m_theme);
    obj[QStringLiteral("density")] = m_densityKey;

    obj[QStringLiteral("show_prereleases")]    = m_showPrereleases;
    obj[QStringLiteral("show_daily_builds")]   = m_showDailyBuilds;
    obj[QStringLiteral("show_unsupported")]    = m_showUnsupported;
    obj[QStringLiteral("catalog_cache_hours")] = m_catalogCacheHours;

    obj[QStringLiteral("confirm_before_install")] = m_confirmBeforeInstall;
    obj[QStringLiteral("log_to_file")]            = m_logToFile;
    obj[QStringLiteral("keep_default_sdk_on_install")] = m_keepDefaultSdkOnInstall;
    obj[QStringLiteral("default_roll_forward")]   = m_defaultRollForward;
    obj[QStringLiteral("output_pane_enabled")]    = m_outputPaneEnabled;
    obj[QStringLiteral("output_pane_open")]       = m_outputPaneOpen;

    // Absent rather than empty when unset, so the file says "not configured"
    // instead of "configured to nothing".
    if (m_installRoot.isEmpty() == false)
    {
        obj[QStringLiteral("install_root")] = m_installRoot;
    }

    if (m_windowGeometry.isEmpty() == false)
    {
        obj[QStringLiteral("window_geometry")] = QString::fromLatin1(m_windowGeometry.toBase64());
    }
    if (m_splitterState.isEmpty() == false)
    {
        obj[QStringLiteral("splitter_state")] = QString::fromLatin1(m_splitterState.toBase64());
    }

    QFile file(configFile());
    if (file.open(QIODevice::WriteOnly | QIODevice::Text) == false)
        return false;

    file.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    return true;
}

// ---------------------------------------------------------------------------
// Accessors. Each setter short-circuits on an unchanged value so that wiring a
// widget's changed() signal straight into it does not rewrite the file on
// every repaint.
// ---------------------------------------------------------------------------

AppConfig::Theme AppConfig::theme() const { return m_theme; }

void AppConfig::setTheme(const Theme value)
{
    if (m_theme == value) return;
    DBG_SETTINGS(QStringLiteral("Setting changed: theme = ") + themeText(value));
    m_theme = value;
    (void)save();
}

QString AppConfig::densityKey() const { return m_densityKey; }

void AppConfig::setDensityKey(const QString& value)
{
    if (m_densityKey == value) return;
    DBG_SETTINGS(QStringLiteral("Setting changed: density = ") + value);
    m_densityKey = value;
    (void)save();
}

bool AppConfig::showPrereleases() const { return m_showPrereleases; }

void AppConfig::setShowPrereleases(const bool value)
{
    if (m_showPrereleases == value) return;
    DBG_SETTINGS(QStringLiteral("Setting changed: show_prereleases = ") + boolText(value));
    m_showPrereleases = value;
    (void)save();
}

bool AppConfig::showDailyBuilds() const { return m_showDailyBuilds; }

void AppConfig::setShowDailyBuilds(const bool value)
{
    if (m_showDailyBuilds == value) return;
    DBG_SETTINGS(QStringLiteral("Setting changed: show_daily_builds = ") + boolText(value));
    m_showDailyBuilds = value;
    (void)save();
}

bool AppConfig::showUnsupported() const { return m_showUnsupported; }

void AppConfig::setShowUnsupported(const bool value)
{
    if (m_showUnsupported == value) return;
    DBG_SETTINGS(QStringLiteral("Setting changed: show_unsupported = ") + boolText(value));
    m_showUnsupported = value;
    (void)save();
}

int AppConfig::catalogCacheHours() const { return m_catalogCacheHours; }

void AppConfig::setCatalogCacheHours(const int value)
{
    const int clamped = qBound(MIN_CACHE_HOURS, value, MAX_CACHE_HOURS);
    if (m_catalogCacheHours == clamped) return;
    DBG_SETTINGS(QStringLiteral("Setting changed: catalog_cache_hours = ")
                 + QString::number(clamped));
    m_catalogCacheHours = clamped;
    (void)save();
}

bool AppConfig::confirmBeforeInstall() const { return m_confirmBeforeInstall; }

void AppConfig::setConfirmBeforeInstall(const bool value)
{
    if (m_confirmBeforeInstall == value) return;
    DBG_SETTINGS(QStringLiteral("Setting changed: confirm_before_install = ") + boolText(value));
    m_confirmBeforeInstall = value;
    (void)save();
}

bool AppConfig::logToFile() const { return m_logToFile; }

void AppConfig::setLogToFile(const bool value)
{
    if (m_logToFile == value) return;
    DBG_SETTINGS(QStringLiteral("Setting changed: log_to_file = ") + boolText(value));
    m_logToFile = value;
    (void)save();
    FileLogger::instance().setEnabled(value);
}

QString AppConfig::installRoot() const { return m_installRoot; }

void AppConfig::setInstallRoot(const QString& value)
{
    // A relative path would resolve against whatever directory the app was
    // started from, which is not something the user chose.
    const QString cleaned =
        value.trimmed().startsWith(QLatin1Char('/')) ? QDir::cleanPath(value.trimmed()) : QString();

    if (m_installRoot == cleaned) return;
    DBG_SETTINGS(QStringLiteral("Setting changed: install_root = ")
                 + (cleaned.isEmpty() ? QStringLiteral("(default)") : cleaned));
    m_installRoot = cleaned;
    (void)save();
}

bool AppConfig::keepDefaultSdkOnInstall() const { return m_keepDefaultSdkOnInstall; }

void AppConfig::setKeepDefaultSdkOnInstall(const bool value)
{
    if (m_keepDefaultSdkOnInstall == value) return;
    DBG_SETTINGS(QStringLiteral("Setting changed: keep_default_sdk_on_install = ")
                 + boolText(value));
    m_keepDefaultSdkOnInstall = value;
    (void)save();
}

QString AppConfig::defaultRollForward() const { return m_defaultRollForward; }

void AppConfig::setDefaultRollForward(const QString& value)
{
    if (value.isEmpty() || m_defaultRollForward == value) return;
    DBG_SETTINGS(QStringLiteral("Setting changed: default_roll_forward = ") + value);
    m_defaultRollForward = value;
    (void)save();
}

bool AppConfig::outputPaneEnabled() const { return m_outputPaneEnabled; }

void AppConfig::setOutputPaneEnabled(const bool value)
{
    if (m_outputPaneEnabled == value) return;
    DBG_SETTINGS(QStringLiteral("Setting changed: output_pane_enabled = ") + boolText(value));
    m_outputPaneEnabled = value;
    (void)save();
}

bool AppConfig::outputPaneOpen() const { return m_outputPaneOpen; }

void AppConfig::setOutputPaneOpen(const bool value)
{
    if (m_outputPaneOpen == value) return;
    m_outputPaneOpen = value;
    (void)save();
}

QByteArray AppConfig::windowGeometry() const { return m_windowGeometry; }

void AppConfig::setWindowGeometry(const QByteArray& value)
{
    if (m_windowGeometry == value) return;
    m_windowGeometry = value;
    (void)save();
}

QByteArray AppConfig::splitterState() const { return m_splitterState; }

void AppConfig::setSplitterState(const QByteArray& value)
{
    if (m_splitterState == value) return;
    m_splitterState = value;
    (void)save();
}

void AppConfig::resetToDefaults()
{
    DBG_SETTINGS(QStringLiteral("AppConfig::resetToDefaults() - deleting config file and "
                                "resetting all values"));

    // Delete the persisted file first so no stale data survives.
    QFile::remove(configFile());

    m_theme      = Theme::System;
    m_densityKey = QStringLiteral("default");

    m_showPrereleases   = false;
    m_showDailyBuilds   = false;
    m_showUnsupported   = false;
    m_catalogCacheHours = DEFAULT_CATALOG_CACHE_HOURS;

    m_confirmBeforeInstall = true;
    m_logToFile            = false;

    m_installRoot.clear();
    m_keepDefaultSdkOnInstall = true;
    m_defaultRollForward = QStringLiteral("latestPatch");
    m_outputPaneEnabled = false;
    m_outputPaneOpen    = true;

    m_windowGeometry.clear();
    m_splitterState.clear();

    FileLogger::instance().setEnabled(false);
}

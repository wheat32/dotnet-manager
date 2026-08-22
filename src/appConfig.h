#pragma once

#include <QByteArray>
#include <QString>

// ---------------------------------------------------------------------------
// AppConfig - app-level preferences, persisted to
//   ~/.config/dotnet-manager/app.json
//
// This holds how the app looks and behaves, and nothing about .NET itself.
// Which versions are installed lives on disk, and which one is the default
// lives in a global.json - duplicating either here would let the two
// disagree, and the copy would always be the wrong one.
//
// Every setter writes the whole file immediately. The file is small and
// settings change at human speed, so there is nothing to gain from batching.
// ---------------------------------------------------------------------------
class AppConfig
{
public:
    enum class Theme { System, Dark, Light };

    static constexpr int DEFAULT_CATALOG_CACHE_HOURS = 6;

    static AppConfig& instance();

    // Logs every loaded setting via DBG_SETTINGS. Split out from load() so
    // main() controls when it prints relative to other startup diagnostics.
    void logLoadedConfig() const;

    // -- appearance --------------------------------------------------------
    [[nodiscard]] Theme theme() const;
    void setTheme(Theme value);

    // Stable key from uiDensityKey(), e.g. "compact".
    [[nodiscard]] QString densityKey() const;
    void setDensityKey(const QString& value);

    // -- catalog -----------------------------------------------------------
    // Pre-releases and daily builds are off by default: most users should not
    // be running either, and the checkboxes are remembered so someone who
    // does need them is not re-checking them every launch.
    [[nodiscard]] bool showPrereleases() const;
    void setShowPrereleases(bool value);
    [[nodiscard]] bool showDailyBuilds() const;
    void setShowDailyBuilds(bool value);
    [[nodiscard]] bool showUnsupported() const;
    void setShowUnsupported(bool value);

    // How long Microsoft's release metadata is reused before it is fetched
    // again. Release metadata changes on patch day, not by the minute.
    [[nodiscard]] int catalogCacheHours() const;
    void setCatalogCacheHours(int value);

    // -- behavior ----------------------------------------------------------
    [[nodiscard]] bool confirmBeforeInstall() const;
    void setConfirmBeforeInstall(bool value);

    // -- advanced ----------------------------------------------------------
    // Where .NET is installed. Empty means "use the default", which is what
    // every distribution ships and what the dotnet on PATH will find; an
    // absolute path here overrides it. Stored rather than resolved so that
    // clearing the setting genuinely restores the default instead of freezing
    // whatever the default happened to be on the day it was set.
    [[nodiscard]] QString installRoot() const;
    void setInstallRoot(const QString& value);

    // .NET makes the newest installed SDK the default, so installing a newer
    // one moves it. On, the app pins the previous default back afterwards -
    // which means writing a ~/global.json the user did not ask for, so it is
    // a setting rather than unconditional behavior.
    [[nodiscard]] bool keepDefaultSdkOnInstall() const;
    void setKeepDefaultSdkOnInstall(bool value);

    // The global.json rollForward policy used when this app sets a default
    // SDK on the user's behalf, and preselected in the Set default dialog.
    [[nodiscard]] QString defaultRollForward() const;
    void setDefaultRollForward(const QString& value);

    // Whether the output pane exists at all. Off means the pane is not shown
    // under any circumstance and its toolbar button is not offered - not even
    // while an operation is running. On means it is available, and the toolbar
    // button decides whether it is open right now.
    [[nodiscard]] bool outputPaneEnabled() const;
    void setOutputPaneEnabled(bool value);

    // Whether the pane is open at the moment, remembered across sessions. Only
    // consulted when outputPaneEnabled() is true.
    [[nodiscard]] bool outputPaneOpen() const;
    void setOutputPaneOpen(bool value);
    [[nodiscard]] bool logToFile() const;
    void setLogToFile(bool value);

    // -- window state ------------------------------------------------------
    [[nodiscard]] QByteArray windowGeometry() const;
    void setWindowGeometry(const QByteArray& value);
    [[nodiscard]] QByteArray splitterState() const;
    void setSplitterState(const QByteArray& value);

    // Resets every setting to its compile-time default and deletes the config
    // file. In-memory state is usable immediately; the file is not recreated
    // until the next setter call.
    //
    // Nothing installed and no global.json is touched: this resets the app,
    // not the machine's .NET setup.
    void resetToDefaults();

private:
    AppConfig();
    void load();
    bool save() const;

    Theme m_theme = Theme::System;
    QString m_densityKey = QStringLiteral("default");

    bool m_showPrereleases = false;
    bool m_showDailyBuilds = false;
    bool m_showUnsupported = false;
    int m_catalogCacheHours = DEFAULT_CATALOG_CACHE_HOURS;

    bool m_confirmBeforeInstall = true;
    bool m_logToFile = false;

    QString m_installRoot;
    bool m_keepDefaultSdkOnInstall = true;
    QString m_defaultRollForward = QStringLiteral("latestPatch");
    bool m_outputPaneEnabled = false;
    bool m_outputPaneOpen = true;

    QByteArray m_windowGeometry;
    QByteArray m_splitterState;
};

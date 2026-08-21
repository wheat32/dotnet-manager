#pragma once

#include <QDialog>

class QComboBox;
class QLabel;
class QLineEdit;
class NumberSpinner;
class ToggleWithStatus;

// ---------------------------------------------------------------------------
// Settings, opened from the gear button in the toolbar. Also the home of the
// About button.
//
// Every control writes straight through to AppConfig - there is no OK/Apply
// step - and settingsChanged() tells the main window to pick up anything that
// affects what it is already showing.
// ---------------------------------------------------------------------------
class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SettingsDialog(QWidget* parent = nullptr);

signals:
    void settingsChanged();

private:
    QWidget* buildAppearanceSection();
    QWidget* buildCatalogSection();
    QWidget* buildSystemSection();
    QWidget* buildAdvancedSection();
    QWidget* buildLoggingSection();

    void commitInstallRoot(const QString& path);
    // Repaints the install-location row: what is in effect, and whether the
    // app can write there without help.
    void refreshInstallRootStatus() const;

    void loadValues();
    // Re-reads the layout spacing the stylesheet cannot set. Called on
    // construction and whenever the density combo changes, so the dialog
    // showing the setting reflects it immediately.
    void applyDensity() const;
    void confirmResetToDefaults();

    QComboBox* m_theme = nullptr;
    QComboBox* m_density = nullptr;

    NumberSpinner* m_cacheHours = nullptr;
    ToggleWithStatus* m_showPrereleases = nullptr;
    ToggleWithStatus* m_showDailyBuilds = nullptr;
    ToggleWithStatus* m_showUnsupported = nullptr;

    ToggleWithStatus* m_confirmBeforeInstall = nullptr;
    ToggleWithStatus* m_logToFile = nullptr;

    QLineEdit* m_installRoot = nullptr;
    QLabel* m_installRootStatus = nullptr;
    ToggleWithStatus* m_outputPaneEnabled = nullptr;

    // Set while loadValues() populates widgets, so their change signals do not
    // write the value straight back into AppConfig.
    bool m_loading = false;
};

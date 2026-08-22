#pragma once

#include "appConfig.h"
#include "uiDensity.h"

#include <QColor>
#include <QObject>

// ---------------------------------------------------------------------------
// Owns the application stylesheet, which is built from two halves: a
// style_*.qss carrying the colors and a density_*.qss carrying the padding.
// Theme and density are independent axes, so keeping them in separate files
// means three densities cost three files rather than six.
//
// In System theme mode it follows QStyleHints::colorScheme() and re-applies
// whenever the desktop switches, so the app tracks a day/night schedule
// without a restart.
// ---------------------------------------------------------------------------
class ThemeManager : public QObject
{
    Q_OBJECT

public:
    static ThemeManager& instance();

    // Applies both axes at once. Safe to call repeatedly; nothing is
    // re-applied if neither resolves to a change.
    void apply(AppConfig::Theme theme, UiDensity density);
    void setTheme(AppConfig::Theme theme);
    void setDensity(UiDensity density);

    [[nodiscard]] bool isDark() const { return m_dark; }
    [[nodiscard]] UiDensity density() const { return m_density; }
    // Layout margins, spacings and row heights for the current density.
    [[nodiscard]] const DensityMetrics& metrics() const { return densityMetrics(m_density); }

    // Color icons should be tinted with under the current theme, and the
    // washed-out variant for disabled buttons.
    [[nodiscard]] QColor iconColor() const;
    [[nodiscard]] QColor disabledIconColor() const;
    // Accent used for highlights and links.
    [[nodiscard]] QColor accentColor() const;
    // The recessed background a custom-painted control sits in, matching the
    // input colour the stylesheets use.
    [[nodiscard]] QColor grooveColor() const;

signals:
    // Emitted after the stylesheet swap, so widgets holding rendered SVG
    // icons can re-tint them.
    void themeChanged(bool dark);
    // Emitted after a density swap, so widgets can re-read metrics() and
    // update the margins and row heights the stylesheet cannot set.
    void densityChanged();

private:
    ThemeManager();

    void rebuild(bool dark, UiDensity density);

    [[nodiscard]] static bool systemPrefersDark();

    AppConfig::Theme m_requestedTheme = AppConfig::Theme::System;
    UiDensity m_density = UiDensity::Default;
    bool m_dark = true;
    bool m_applied = false;
};

#include "themeManager.h"

#include "debug.h"

#include <QApplication>
#include <QFile>
#include <QStyleHints>

namespace
{
constexpr const char* DARK_SHEET  = ":/style_dark.qss";
constexpr const char* LIGHT_SHEET = ":/style_light.qss";

// Icon tints, and the accent used by everything custom-painted. A Qt
// stylesheet cannot be read back, so these have to be stated here - and they
// must be the same values style_dark.qss and style_light.qss are written
// against, or a toggle switch ends up a different blue from the button beside
// it. Change these and those two sheets together.
constexpr QColor DARK_ICON{0xE6, 0xE9, 0xEF};          // text
constexpr QColor DARK_ICON_DISABLED{0x5C, 0x63, 0x73}; // disabled text
constexpr QColor DARK_ACCENT{0x9A, 0x82, 0xF5};        // accent tint

constexpr QColor LIGHT_ICON{0x1D, 0x24, 0x30};
constexpr QColor LIGHT_ICON_DISABLED{0xA8, 0xAE, 0xBA};
constexpr QColor LIGHT_ACCENT{0x51, 0x2B, 0xD4};       // .NET brand purple

constexpr QColor DARK_GROOVE{0x22, 0x26, 0x2F};        // input
constexpr QColor LIGHT_GROOVE{0xDF, 0xE3, 0xEA};       // border

QString readSheet(const QString& resource)
{
    QFile file(resource);
    if (file.open(QIODevice::ReadOnly | QIODevice::Text) == false)
    {
        DBG_APP(QStringLiteral("Could not load stylesheet: ") + resource);
        return {};
    }
    return QString::fromUtf8(file.readAll());
}
} // namespace

ThemeManager& ThemeManager::instance()
{
    static ThemeManager inst;
    return inst;
}

ThemeManager::ThemeManager()
{
    // Following the desktop only matters in System mode; apply() decides
    // whether to act on it.
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this,
            [this](Qt::ColorScheme)
            {
                if (m_requestedTheme == AppConfig::Theme::System)
                {
                    rebuild(systemPrefersDark(), m_density);
                }
            });
}

bool ThemeManager::systemPrefersDark()
{
    return QGuiApplication::styleHints()->colorScheme() != Qt::ColorScheme::Light;
}

void ThemeManager::apply(const AppConfig::Theme theme, const UiDensity density)
{
    m_requestedTheme = theme;

    bool dark = true;
    switch (theme)
    {
        case AppConfig::Theme::Dark:
            dark = true;
            break;
        case AppConfig::Theme::Light:
            dark = false;
            break;
        case AppConfig::Theme::System:
            dark = systemPrefersDark();
            break;
    }

    rebuild(dark, density);
}

void ThemeManager::setTheme(const AppConfig::Theme theme) { apply(theme, m_density); }

void ThemeManager::setDensity(const UiDensity density) { apply(m_requestedTheme, density); }

void ThemeManager::rebuild(const bool dark, const UiDensity density)
{
    const bool firstApply     = m_applied == false;
    const bool themeDiffers   = m_dark != dark;
    const bool densityDiffers = m_density != density;
    if (firstApply == false && themeDiffers == false && densityDiffers == false)
        return;

    const QString colors = readSheet(QLatin1String(dark ? DARK_SHEET : LIGHT_SHEET));
    if (colors.isEmpty())
        return;

    m_dark    = dark;
    m_density = density;
    m_applied = true;

    // Density is appended, so its padding wins over anything the color sheet
    // might still carry at the same specificity.
    qApp->setStyleSheet(colors + QLatin1Char('\n')
                        + readSheet(densityStyleSheetResource(density)));

    DBG_APP(QStringLiteral("Appearance applied: theme=%1 density=%2")
                .arg(dark ? QStringLiteral("dark") : QStringLiteral("light"),
                     uiDensityKey(density)));

    if (themeDiffers || firstApply)
    {
        emit themeChanged(dark);
    }
    if (densityDiffers || firstApply)
    {
        emit densityChanged();
    }
}

QColor ThemeManager::iconColor() const { return m_dark ? DARK_ICON : LIGHT_ICON; }

QColor ThemeManager::disabledIconColor() const
{
    return m_dark ? DARK_ICON_DISABLED : LIGHT_ICON_DISABLED;
}

QColor ThemeManager::accentColor() const { return m_dark ? DARK_ACCENT : LIGHT_ACCENT; }

QColor ThemeManager::grooveColor() const { return m_dark ? DARK_GROOVE : LIGHT_GROOVE; }

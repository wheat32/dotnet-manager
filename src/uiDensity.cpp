#include "uiDensity.h"

#include <QCoreApplication>

namespace
{
// The numbers the density_*.qss files are written against. A change on one
// side without the other produces a UI whose padding and margins disagree.
constexpr DensityMetrics COMPACT_METRICS = {
    .pageMargin = 8, .pageSpacing = 6, .dialogSpacing = 6,
    .tableRowHeight = 24, .spinnerHeight = 28, .toolbarHeight = 40,
    .progressHeight = 8};

constexpr DensityMetrics DEFAULT_METRICS = {
    .pageMargin = 12, .pageSpacing = 10, .dialogSpacing = 10,
    .tableRowHeight = 30, .spinnerHeight = 34, .toolbarHeight = 48,
    .progressHeight = 10};

constexpr DensityMetrics COMFORTABLE_METRICS = {
    .pageMargin = 18, .pageSpacing = 14, .dialogSpacing = 14,
    .tableRowHeight = 38, .spinnerHeight = 40, .toolbarHeight = 56,
    .progressHeight = 13};
} // namespace

QString uiDensityKey(const UiDensity density)
{
    switch (density)
    {
        case UiDensity::Compact:
            return QStringLiteral("compact");

        case UiDensity::Comfortable:
            return QStringLiteral("comfortable");

        case UiDensity::Default:
            break;
    }
    return QStringLiteral("default");
}

QString uiDensityLabel(const UiDensity density)
{
    switch (density)
    {
        case UiDensity::Compact:
            return QCoreApplication::translate("UiDensity", "Compact");

        case UiDensity::Comfortable:
            return QCoreApplication::translate("UiDensity", "Comfortable");

        case UiDensity::Default:
            break;
    }
    return QCoreApplication::translate("UiDensity", "Default");
}

std::optional<UiDensity> uiDensityFromKey(const QString& key)
{
    for (const UiDensity density : ALL_UI_DENSITIES)
    {
        if (uiDensityKey(density) == key)
        {
            return density;
        }
    }
    return std::nullopt;
}

QString densityStyleSheetResource(const UiDensity density)
{
    return QStringLiteral(":/density_") + uiDensityKey(density) + QStringLiteral(".qss");
}

const DensityMetrics& densityMetrics(const UiDensity density)
{
    switch (density)
    {
        case UiDensity::Compact:
            return COMPACT_METRICS;

        case UiDensity::Comfortable:
            return COMFORTABLE_METRICS;

        case UiDensity::Default:
            break;
    }
    return DEFAULT_METRICS;
}

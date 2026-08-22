#pragma once

#include <QString>

#include <array>
#include <optional>

// ---------------------------------------------------------------------------
// The geometry half of the two-axis styling system. The theme decides colors;
// the density decides how much room a control takes up.
//
// Most of a density is expressible in a stylesheet (density_*.qss). Layout
// contents margins and table row heights are not, so they live here as
// DensityMetrics. The two halves are one setting and must be edited together.
// ---------------------------------------------------------------------------
enum class UiDensity
{
    Compact,
    Default,
    Comfortable
};

struct DensityMetrics
{
    // Margin around the contents of a panel or page.
    int pageMargin;
    // Gap between sibling widgets inside a panel.
    int pageSpacing;
    // Gap between rows of a dialog's form layout.
    int dialogSpacing;
    // Fixed height of a table row. Qt sizes rows from the delegate, not the
    // stylesheet, so this cannot be expressed in QSS.
    int tableRowHeight;
    // Fixed height of the NumberSpinner composite widget.
    int spinnerHeight;
    // Height of the toolbar strip across the top of the window.
    int toolbarHeight;
    // Height of the activity bar shown during an operation.
    int progressHeight;
};

inline constexpr std::array<UiDensity, 3> ALL_UI_DENSITIES = {
    UiDensity::Compact, UiDensity::Default, UiDensity::Comfortable};

// Stable key persisted in app.json. Never change these strings.
QString uiDensityKey(UiDensity density);
// Translated name for the settings combo.
QString uiDensityLabel(UiDensity density);
// Nullopt when the key is unknown, so a config written by a newer version
// falls back rather than silently landing on Compact.
std::optional<UiDensity> uiDensityFromKey(const QString& key);

QString densityStyleSheetResource(UiDensity density);

const DensityMetrics& densityMetrics(UiDensity density);

inline const std::array<UiDensity, 3>& allUiDensities() { return ALL_UI_DENSITIES; }

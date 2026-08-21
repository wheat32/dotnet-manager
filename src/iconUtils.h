#pragma once

#include <QColor>
#include <QIcon>
#include <QSize>
#include <QString>

// ---------------------------------------------------------------------------
// The bundled icons are Bootstrap SVGs drawn with fill="currentColor", which
// Qt's SVG renderer does not resolve - it paints nothing. These helpers patch
// the literal out for a real color before rendering, so one asset serves both
// themes.
// ---------------------------------------------------------------------------
namespace IconUtils
{
// Renders `resource` at `size` in `color`, honoring the device pixel ratio so
// the result stays sharp on a HiDPI display. Results are cached per
// resource/color/size/ratio, so calling this on every theme change is cheap.
QIcon themedIcon(const QString& resource, const QColor& color, QSize size);

// Same, but also bakes in a dimmed copy for the icon's Disabled state.
QIcon themedIcon(const QString& resource, const QColor& color, const QColor& disabledColor,
                 QSize size);

// The underlying pixmap, for placing an SVG straight into a QLabel.
QPixmap themedPixmap(const QString& resource, const QColor& color, QSize size);
} // namespace IconUtils

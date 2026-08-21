#include "iconUtils.h"

#include <QFile>
#include <QGuiApplication>
#include <QHash>
#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>

namespace
{
QPixmap renderSvg(const QString& resource, const QColor& color, const QSize& size)
{
    static QHash<QString, QPixmap> cache;

    const qreal ratio = qGuiApp != nullptr ? qGuiApp->devicePixelRatio() : 1.0;
    const QString key = QStringLiteral("%1|%2|%3x%4|%5")
                            .arg(resource, color.name(QColor::HexArgb))
                            .arg(size.width())
                            .arg(size.height())
                            .arg(ratio);

    const auto cached = cache.constFind(key);
    if (cached != cache.constEnd())
    {
        return *cached;
    }

    QFile file(resource);
    if (file.open(QIODevice::ReadOnly) == false)
    {
        return {};
    }

    QByteArray data = file.readAll();
    data.replace("currentColor", color.name(QColor::HexRgb).toLatin1());

    QSvgRenderer renderer(data);
    if (renderer.isValid() == false)
    {
        return {};
    }

    QPixmap pixmap(size * ratio);
    pixmap.setDevicePixelRatio(ratio);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    renderer.render(&painter, QRectF(QPointF(0, 0), QSizeF(size)));
    painter.end();

    cache.insert(key, pixmap);
    return pixmap;
}
} // namespace

namespace IconUtils
{
QIcon themedIcon(const QString& resource, const QColor& color, const QSize size)
{
    const QPixmap pixmap = renderSvg(resource, color, size);
    return pixmap.isNull() ? QIcon() : QIcon(pixmap);
}

QIcon themedIcon(const QString& resource, const QColor& color, const QColor& disabledColor,
                 const QSize size)
{
    const QPixmap normal = renderSvg(resource, color, size);
    if (normal.isNull())
    {
        return {};
    }

    QIcon icon(normal);
    const QPixmap disabled = renderSvg(resource, disabledColor, size);
    if (disabled.isNull() == false)
    {
        icon.addPixmap(disabled, QIcon::Disabled);
    }
    return icon;
}

QPixmap themedPixmap(const QString& resource, const QColor& color, const QSize size)
{
    return renderSvg(resource, color, size);
}
} // namespace IconUtils

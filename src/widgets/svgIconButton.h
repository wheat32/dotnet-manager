#pragma once

#include <QToolButton>

#include "../iconUtils.h"
#include "../themeManager.h"

// A tool button whose icon is an SVG resource re-tinted whenever the theme
// changes. Use this instead of setIcon(QIcon(":/...")) so the icon does not
// stay dark-on-dark after a switch to the light theme.
class SvgIconButton : public QToolButton
{
    Q_OBJECT

public:
    explicit SvgIconButton(QString resource, const QSize iconSize, QWidget* parent = nullptr)
        : QToolButton(parent), m_resource(std::move(resource)), m_iconSize(iconSize)
    {
        setIconSize(iconSize);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
        refreshIcon();

        connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this,
                [this]
                {
                    refreshIcon();
                });
    }

    void setResource(const QString& resource)
    {
        if (m_resource == resource)
            return;
        m_resource = resource;
        refreshIcon();
    }

private:
    void refreshIcon()
    {
        const ThemeManager& theme = ThemeManager::instance();
        setIcon(IconUtils::themedIcon(m_resource, theme.iconColor(), theme.disabledIconColor(),
                                      m_iconSize));
    }

    QString m_resource;
    QSize m_iconSize;
};

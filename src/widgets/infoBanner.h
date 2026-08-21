#pragma once

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>

#include "../iconUtils.h"
#include "../themeManager.h"

// ============================================================
// InfoBanner - a dismissable horizontal warning/info banner.
//
// Usage:
//   auto* banner = new InfoBanner("Message text", parent);
//   layout->insertWidget(0, banner);
//
// Colors come from the active stylesheet via the #infoBanner object name, so
// the banner follows the light/dark theme. Call dismiss() programmatically or
// connect to the dismissed() signal. The widget deletes itself once dismissed.
// ============================================================
class InfoBanner : public QFrame
{
    static constexpr int BANNER_LEFT_MARGIN = 12;
    static constexpr int BANNER_MARGIN      = 8;
    static constexpr int DISMISS_BTN_SIZE   = 22;
    static constexpr int BANNER_ICON_PIXELS = 16;

    Q_OBJECT
public:
    explicit InfoBanner(const QString& htmlMessage, QWidget* parent = nullptr)
        : QFrame(parent)
    {
        setObjectName(QStringLiteral("infoBanner"));

        QHBoxLayout* layout = new QHBoxLayout(this);
        layout->setContentsMargins(BANNER_LEFT_MARGIN, BANNER_MARGIN, BANNER_MARGIN, BANNER_MARGIN);
        layout->setSpacing(BANNER_MARGIN);

        QLabel* iconLabel = new QLabel(this);
        iconLabel->setObjectName(QStringLiteral("infoBannerIcon"));
        iconLabel->setPixmap(IconUtils::themedPixmap(
            QStringLiteral(":/assets/exclamation-triangle.svg"),
            ThemeManager::instance().isDark() ? QColor(0xE6, 0xB2, 0x3C)
                                              : QColor(0xA5, 0x76, 0x1A),
            {BANNER_ICON_PIXELS, BANNER_ICON_PIXELS}));
        layout->addWidget(iconLabel, 0, Qt::AlignTop);

        QLabel* msgLabel = new QLabel(htmlMessage, this);
        msgLabel->setObjectName(QStringLiteral("infoBannerText"));
        msgLabel->setWordWrap(true);
        msgLabel->setTextFormat(Qt::RichText);
        msgLabel->setOpenExternalLinks(true);
        msgLabel->setTextInteractionFlags(Qt::TextBrowserInteraction);
        msgLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        layout->addWidget(msgLabel, 1);

        QPushButton* dismissBtn = new QPushButton(QStringLiteral("✕"), this);
        dismissBtn->setObjectName(QStringLiteral("infoBannerDismiss"));
        dismissBtn->setFixedSize(DISMISS_BTN_SIZE, DISMISS_BTN_SIZE);
        dismissBtn->setFlat(true);
        dismissBtn->setCursor(Qt::PointingHandCursor);
        connect(dismissBtn, &QPushButton::clicked, this, &InfoBanner::dismiss);
        layout->addWidget(dismissBtn, 0, Qt::AlignTop);
    }

signals:
    void dismissed();

public slots:
    void dismiss()
    {
        emit dismissed();
        setVisible(false);
        deleteLater();
    }
};

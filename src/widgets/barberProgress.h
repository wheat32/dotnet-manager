#pragma once

#include "../themeManager.h"

#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QWidget>

// ---------------------------------------------------------------------------
// A barber-pole activity strip: diagonal stripes sliding along a rounded
// groove.
//
// It shows that work is happening and deliberately says nothing about how much
// is left. dotnet-install.sh reports no percentage and no step count, so a
// filling bar would be inventing a number.
//
// This is custom painted rather than a styled QProgressBar because a Qt
// stylesheet can only give the chunk a flat colour and a width; diagonal
// stripes that scroll independently of the chunk are not expressible in QSS.
// ---------------------------------------------------------------------------
class BarberProgress : public QWidget
{
    // One stripe plus one gap. Narrow reads as faster.
    static constexpr int STRIPE_WIDTH = 9;
    static constexpr int STRIPE_GAP = 9;
    static constexpr int STRIPE_PERIOD = STRIPE_WIDTH + STRIPE_GAP;

    // ~30 fps, moving one period roughly every half second.
    static constexpr int FRAME_MS = 33;
    static constexpr int PIXELS_PER_FRAME = 1;

    Q_OBJECT

public:
    explicit BarberProgress(QWidget* parent = nullptr) : QWidget(parent)
    {
        setObjectName(QStringLiteral("barberProgress"));
        applyDensity();

        m_timer = new QTimer(this);
        m_timer->setInterval(FRAME_MS);
        connect(m_timer, &QTimer::timeout, this, [this]
        {
            m_offset = (m_offset + PIXELS_PER_FRAME) % STRIPE_PERIOD;
            update();
        });

        connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this,
                [this]
                {
                    update();
                });
        connect(&ThemeManager::instance(), &ThemeManager::densityChanged, this,
                [this]
                {
                    applyDensity();
                });
    }

    // Nothing repaints while stopped, so an idle window costs no timer wakeups.
    void start()
    {
        m_offset = 0;
        m_timer->start();
        update();
    }

    void stop()
    {
        m_timer->stop();
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        const ThemeManager& theme = ThemeManager::instance();
        const int w = width();
        const int h = height();
        const qreal radius = h / 2.0;

        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);

        QPainterPath groove;
        groove.addRoundedRect(QRectF(0, 0, w, h), radius, radius);

        painter.fillPath(groove, theme.grooveColor());
        painter.setClipPath(groove);

        if (m_timer->isActive() == false)
        {
            return;
        }

        // A 45-degree stripe is a parallelogram sheared by the strip's own
        // height, so the slant stays constant at every density.
        painter.setPen(Qt::NoPen);
        painter.setBrush(theme.accentColor());

        for (int x = -STRIPE_PERIOD - h; x < w + STRIPE_PERIOD + h; x += STRIPE_PERIOD)
        {
            const qreal left = x + m_offset;
            QPolygonF stripe;
            stripe << QPointF(left, h)
                   << QPointF(left + STRIPE_WIDTH, h)
                   << QPointF(left + STRIPE_WIDTH + h, 0)
                   << QPointF(left + h, 0);
            painter.drawPolygon(stripe);
        }
    }

private:
    void applyDensity()
    {
        setFixedHeight(ThemeManager::instance().metrics().progressHeight);
    }

    QTimer* m_timer = nullptr;
    int m_offset = 0;
};

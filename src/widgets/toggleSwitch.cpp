#include "toggleSwitch.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPropertyAnimation>

#include "../themeManager.h"

namespace
{
constexpr int   ANIM_DURATION_MS = 150;
constexpr qreal KNOB_POS_ON      = 1.0;
constexpr int   KNOB_INSET       = 4;
constexpr int   KNOB_OFFSET      = 2;

// The switch is custom-painted, so it cannot take these from the stylesheet
// the way the rest of the UI does. They are the same palette values
// style_dark.qss and style_light.qss use, so the switch sits in the same
// family as the controls beside it - change these and those two together.
constexpr QColor KNOB{0xFF, 0xFF, 0xFF};

constexpr QColor DARK_TRACK_OFF{0x3A, 0x40, 0x50};      // border strong
constexpr QColor DARK_TRACK_DISABLED{0x2B, 0x2F, 0x39}; // border
constexpr QColor DARK_KNOB_DISABLED{0x5C, 0x63, 0x73};  // disabled text

constexpr QColor LIGHT_TRACK_OFF{0xC8, 0xCF, 0xDA};
constexpr QColor LIGHT_TRACK_DISABLED{0xDF, 0xE3, 0xEA};
constexpr QColor LIGHT_KNOB_DISABLED{0xF2, 0xF4, 0xF7};

struct SwitchColors
{
    QColor trackOn;
    QColor trackOff;
    QColor trackDisabled;
    QColor knob;
    QColor knobDisabled;
};

SwitchColors currentColors()
{
    const ThemeManager& theme = ThemeManager::instance();
    if (theme.isDark())
    {
        return {theme.accentColor(),
                DARK_TRACK_OFF,
                DARK_TRACK_DISABLED,
                KNOB,
                DARK_KNOB_DISABLED};
    }
    return {theme.accentColor(),
            LIGHT_TRACK_OFF,
            LIGHT_TRACK_DISABLED,
            KNOB,
            LIGHT_KNOB_DISABLED};
}
} // namespace

ToggleSwitch::ToggleSwitch(QWidget* parent) : QWidget(parent)
{
    setFixedSize(ToggleSwitch::sizeHint());
    setCursor(Qt::PointingHandCursor);
    m_anim = new QPropertyAnimation(this, "knobPos", this);
    m_anim->setDuration(ANIM_DURATION_MS);
    m_anim->setEasingCurve(QEasingCurve::InOutQuad);

    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this,
            [this]
            {
                update();
            });
}

void ToggleSwitch::setOn(const bool on, const bool animate)
{
    if (m_on == on) return;
    m_on = on;

    m_anim->stop();

    if (animate == true)
    {
        m_anim->setStartValue(m_knobPos);
        m_anim->setEndValue(on == true ? KNOB_POS_ON : 0.0);
        m_anim->start();
    }
    else
    {
        m_knobPos = on == true ? KNOB_POS_ON : 0.0;
        update();
    }
}

void ToggleSwitch::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool enabled = isEnabled();
    const int  w       = width();
    const int  h       = height();
    const int  r       = h / 2;
    const SwitchColors colors = currentColors();

    if (enabled == true)
    {
        QColor track;
        track.setRed(static_cast<int>(colors.trackOff.red()     + (colors.trackOn.red()   - colors.trackOff.red())   * m_knobPos));
        track.setGreen(static_cast<int>(colors.trackOff.green() + (colors.trackOn.green() - colors.trackOff.green()) * m_knobPos));
        track.setBlue(static_cast<int>(colors.trackOff.blue()   + (colors.trackOn.blue()  - colors.trackOff.blue())  * m_knobPos));
        p.setBrush(track);
    }
    else
    {
        p.setBrush(colors.trackDisabled);
    }
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(0, 0, w, h, r, r);
    const int knobD   = h - KNOB_INSET;
    const int knobMin = KNOB_OFFSET;
    const int knobMax = w - knobD - KNOB_OFFSET;
    const int knobX   = static_cast<int>(knobMin + (knobMax - knobMin) * m_knobPos);
    p.setBrush(enabled == true ? colors.knob : colors.knobDisabled);
    p.drawEllipse(knobX, KNOB_OFFSET, knobD, knobD);
}

void ToggleSwitch::mousePressEvent(QMouseEvent* e)
{
    if (e->button() == Qt::LeftButton)
    {
        setOn(m_on == false);
        emit toggled(m_on);
    }
    QWidget::mousePressEvent(e);
}

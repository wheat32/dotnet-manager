#pragma once

#include <QFrame>
#include <QHBoxLayout>
#include <QIntValidator>
#include <QLineEdit>
#include <QPushButton>

#include "../iconUtils.h"
#include "../themeManager.h"

// This is a styled replacement for QSpinBox that
//  renders its up/down chevrons from SVG resources correctly,
//  even when the SVGs use fill="currentColor".

class NumberSpinner : public QFrame
{
    static constexpr int DEFAULT_TEXT_WIDTH = 40;
    static constexpr int BUTTON_WIDTH       = 24;
    static constexpr int ARROW_PIXELS       = 10;

    Q_OBJECT

public:
    explicit NumberSpinner(QWidget* parent = nullptr) : QFrame(parent)
    {
        setObjectName(QStringLiteral("numberSpinner"));
        setFixedWidth(DEFAULT_TEXT_WIDTH + BUTTON_WIDTH);
        applyDensity();

        QHBoxLayout* outer = new QHBoxLayout(this);
        outer->setContentsMargins(0, 0, 0, 0);
        outer->setSpacing(0);

        m_display = new QLineEdit(this);
        m_display->setAlignment(Qt::AlignCenter);
        m_display->setObjectName(QStringLiteral("numberSpinnerDisplay"));
        m_display->setValidator(new QIntValidator(m_min, m_max, m_display));
        outer->addWidget(m_display, 1);

        QFrame* btnFrame = new QFrame(this);
        btnFrame->setObjectName(QStringLiteral("numberSpinnerButtons"));
        QVBoxLayout* btnLayout = new QVBoxLayout(btnFrame);
        btnLayout->setContentsMargins(1, 0, 0, 0); // 1 px reveals the separator border
        btnLayout->setSpacing(0);

        m_upBtn   = makeArrowBtn(QStringLiteral(":/assets/chevron-up.svg"));
        m_downBtn = makeArrowBtn(QStringLiteral(":/assets/chevron-down.svg"));
        // Distinct names so QSS can round the correct corners of each button.
        m_upBtn->setObjectName(QStringLiteral("numberSpinnerBtnUp"));
        m_downBtn->setObjectName(QStringLiteral("numberSpinnerBtnDown"));
        btnLayout->addWidget(m_upBtn);
        btnLayout->addWidget(m_downBtn);
        outer->addWidget(btnFrame);

        connect(m_upBtn,   &QPushButton::clicked, this, [this]
        {
            step(+1);
        });
        connect(m_downBtn, &QPushButton::clicked, this, [this]
        {
            step(-1);
        });

        connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this,
                [this]
                {
                    refreshArrowIcons();
                });
        connect(&ThemeManager::instance(), &ThemeManager::densityChanged, this,
                [this]
                {
                    applyDensity();
                });

        connect(m_display, &QLineEdit::editingFinished, this, [this]()
        {
            bool ok = false;
            const int val = m_display->text().toInt(&ok);
            if (ok)
            {
                const int clamped = qBound(m_min, val, m_max);
                if (clamped != m_value)
                {
                    m_value = clamped;
                    refreshDisplay();
                    refreshButtons();
                    emit valueChanged(m_value);
                }
            }
            else
            {
                refreshDisplay(); // revert to last valid value
            }
        });

        refreshDisplay();
        applyDensity(); // again, now that the buttons exist to be sized
    }

    // Widens the text field. The default fits three digits; anything with a
    // larger range (millisecond intervals, megabyte budgets) needs more.
    void setTextWidth(const int pixels)
    {
        setFixedWidth(pixels + BUTTON_WIDTH);
    }

    void setRange(const int min, const int max)
    {
        m_min = min;
        m_max = max;
        m_value = qBound(m_min, m_value, m_max);

        if (QIntValidator* v = qobject_cast<QIntValidator*>(
                const_cast<QValidator*>(m_display->validator())))
        {
            v->setRange(m_min, m_max);
        }

        refreshDisplay();
        refreshButtons();
    }

    void setValue(const int value)
    {
        m_value = qBound(m_min, value, m_max);
        refreshDisplay();
        refreshButtons();
    }

    [[nodiscard]] int value() const { return m_value; }

signals:
    void valueChanged(int value);

private:
    // The spinner is a fixed-size composite, so its height cannot come from
    // the stylesheet the way ordinary controls' padding does.
    void applyDensity()
    {
        const int height = ThemeManager::instance().metrics().spinnerHeight;
        setFixedHeight(height);

        // Two stacked buttons share the full height; an odd height would
        // leave a one-pixel gap, so the lower one takes the remainder.
        if (m_upBtn != nullptr && m_downBtn != nullptr)
        {
            m_upBtn->setFixedHeight(height / 2);
            m_downBtn->setFixedHeight(height - height / 2);
        }
    }

    static QIcon svgIcon(const QString& resource)
    {
        const ThemeManager& theme = ThemeManager::instance();
        return IconUtils::themedIcon(resource, theme.iconColor(), theme.disabledIconColor(),
                                     {ARROW_PIXELS, ARROW_PIXELS});
    }

    QPushButton* makeArrowBtn(const QString& resource)
    {
        QPushButton* btn = new QPushButton(this);
        btn->setIcon(svgIcon(resource));
        btn->setIconSize({ARROW_PIXELS, ARROW_PIXELS});
        btn->setFixedWidth(BUTTON_WIDTH);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFocusPolicy(Qt::NoFocus);
        return btn;
    }

    void step(const int delta)
    {
        const int next = m_value + delta;
        if (next < m_min || next > m_max)
            return;
        m_value = next;
        refreshDisplay();
        refreshButtons();
        emit valueChanged(m_value);
    }

    void refreshDisplay() const { m_display->setText(QString::number(m_value)); }

    void refreshButtons() const
    {
        m_upBtn->setEnabled(m_value < m_max);
        m_downBtn->setEnabled(m_value > m_min);
    }

    void refreshArrowIcons()
    {
        m_upBtn->setIcon(svgIcon(QStringLiteral(":/assets/chevron-up.svg")));
        m_downBtn->setIcon(svgIcon(QStringLiteral(":/assets/chevron-down.svg")));
    }

    QLineEdit*   m_display  = nullptr;
    QPushButton* m_upBtn    = nullptr;
    QPushButton* m_downBtn  = nullptr;
    int m_min   =  0;
    int m_max   = 99;
    int m_value =  0;
};


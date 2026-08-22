#pragma once

#include <QLabel>
#include <QResizeEvent>
#include <QShowEvent>
#include <utility>

// ElideLabel is a QLabel that elides its text with "…" at the
//  right edge whenever it is too narrow to show the text in full.

class ElideLabel : public QLabel
{
public:
    explicit ElideLabel(QString  text, QWidget* parent = nullptr)
        : QLabel(parent), m_fullText(std::move(text))
    {
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        setMinimumWidth(0);
        QLabel::setText(elided());
    }

    // Override setText so callers can use it normally.
    void setText(const QString& text)
    {
        m_fullText = text;
        QLabel::setText(elided());
    }

protected:
    void resizeEvent(QResizeEvent* e) override
    {
        QLabel::resizeEvent(e);
        QLabel::setText(elided());
    }

    // Text set before the first layout is elided against a width the label
    // does not have yet, which can leave it showing a single character. By
    // showEvent the real width is known.
    void showEvent(QShowEvent* e) override
    {
        QLabel::showEvent(e);
        QLabel::setText(elided());
    }

private:
    [[nodiscard]] QString elided() const
    {
        return fontMetrics().elidedText(m_fullText, Qt::ElideRight, width() > 0 ? width() : 9999);
    }

    QString m_fullText;
};


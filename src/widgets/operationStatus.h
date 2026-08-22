#pragma once

#include "../core/operationPhase.h"
#include "barberProgress.h"
#include "elidaLabel.h"

#include <QHBoxLayout>
#include <QLocale>
#include <QPushButton>
#include <QTimer>
#include <QWidget>

// ---------------------------------------------------------------------------
// The strip shown while an operation runs: what is happening, an activity bar,
// and the way to stop it.
//
// It lives outside the output console on purpose. The console is off by
// default and can be popped out into another window, and an operation with no
// reachable Cancel leaves the window unusable until it finishes on its own.
// ---------------------------------------------------------------------------
class OperationStatus : public QWidget
{
    // The phase text changes length as an operation moves through its stages.
    // A label that resized with it would drag the bar's width around, so both
    // labels are fixed and elide instead.
    static constexpr int DESCRIPTION_WIDTH = 260;
    static constexpr int PHASE_LABEL_WIDTH = 210;

    // A trailing ellipsis that grows and resets, so the label reads as live
    // even while the phase itself has not changed for a while.
    static constexpr int ELLIPSIS_INTERVAL_MS = 500;
    static constexpr int MAX_ELLIPSIS_DOTS = 3;

    Q_OBJECT

public:
    explicit OperationStatus(QWidget* parent = nullptr) : QWidget(parent)
    {
        setObjectName(QStringLiteral("operationStatus"));

        QHBoxLayout* row = new QHBoxLayout(this);

        m_description = new ElideLabel(QString(), this);
        m_description->setObjectName(QStringLiteral("sectionLabel"));
        m_description->setFixedWidth(DESCRIPTION_WIDTH);
        m_description->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
        row->addWidget(m_description);

        m_progress = new BarberProgress(this);
        row->addWidget(m_progress, 1);

        m_phase = new ElideLabel(QString(), this);
        m_phase->setObjectName(QStringLiteral("mutedLabel"));
        m_phase->setFixedWidth(PHASE_LABEL_WIDTH);
        // ElideLabel asks for QSizePolicy::Ignored so it can be squeezed
        // anywhere. Here the width is the whole point - without this the
        // layout treats the label as zero-width and pushes the text off.
        m_phase->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
        row->addWidget(m_phase);

        m_cancel = new QPushButton(tr("Cancel"), this);
        m_cancel->setObjectName(QStringLiteral("dangerButton"));
        connect(m_cancel, &QPushButton::clicked, this, &OperationStatus::cancelRequested);
        row->addWidget(m_cancel);

        m_ellipsisTimer = new QTimer(this);
        m_ellipsisTimer->setInterval(ELLIPSIS_INTERVAL_MS);
        connect(m_ellipsisTimer, &QTimer::timeout, this, [this]
        {
            m_dots = (m_dots + 1) % (MAX_ELLIPSIS_DOTS + 1);
            refreshPhaseLabel();
        });

        setVisible(false);
    }

    void begin(const QString& description)
    {
        m_description->setText(description);
        m_downloadBytes = -1;
        m_dots = 0;
        m_phaseText = OperationPhase::generic();

        setVisible(true);
        refreshPhaseLabel();
        m_progress->start();
        m_ellipsisTimer->start();
        m_cancel->setEnabled(true);
    }

    void end()
    {
        m_progress->stop();
        m_ellipsisTimer->stop();
        m_cancel->setEnabled(false);
        setVisible(false);
    }

    // Reads the phase out of a line of child output. Unrecognized lines leave
    // the current phase alone.
    void appendLine(const QString& line)
    {
        const QString phase = OperationPhase::fromOutputLine(line);
        if (phase.isEmpty() == false)
        {
            m_phaseText = phase;
        }

        const qint64 bytes = OperationPhase::downloadBytesFromLine(line);
        if (bytes > 0)
        {
            m_downloadBytes = bytes;
        }

        if (phase.isEmpty() == false || bytes > 0)
        {
            refreshPhaseLabel();
        }
    }

signals:
    void cancelRequested();

private:
    void refreshPhaseLabel() const
    {
        QString text = m_phaseText;
        if (m_downloadBytes > 0)
        {
            text = tr("%1 (%2)").arg(text,
                                     QLocale::system().formattedDataSize(m_downloadBytes));
        }

        // The missing dots are padded with spaces so the string's width does
        // not change as they cycle. Without that the label would elide on the
        // long frames and un-elide on the short ones, which flickers.
        text += QString(m_dots, QLatin1Char('.'));
        text += QString(MAX_ELLIPSIS_DOTS - m_dots, QLatin1Char(' '));

        m_phase->setText(text);
    }

    ElideLabel* m_description = nullptr;
    BarberProgress* m_progress = nullptr;
    ElideLabel* m_phase = nullptr;
    QPushButton* m_cancel = nullptr;
    QTimer* m_ellipsisTimer = nullptr;

    QString m_phaseText;
    int m_dots = 0;
    qint64 m_downloadBytes = -1;
};

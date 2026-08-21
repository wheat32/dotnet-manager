#pragma once

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QPushButton>
#include <QVBoxLayout>

#include "../iconUtils.h"
#include "../themeManager.h"

// ---------------------------------------------------------------------------
// The pane at the bottom of the window that shows what a long-running
// operation is doing.
//
// Installing .NET means downloading a few hundred megabytes and unpacking
// them as root. That takes long enough that a spinner is not an honest
// answer, so the child process's own output is shown instead - including the
// exact command that was run, which is what makes a failure reportable.
// ---------------------------------------------------------------------------
class OperationLog : public QFrame
{
    static constexpr int MAX_RETAINED_LINES = 5000;
    static constexpr int HEADER_ICON_PIXELS = 14;

    Q_OBJECT

public:
    explicit OperationLog(QWidget* parent = nullptr) : QFrame(parent)
    {
        setObjectName(QStringLiteral("operationLog"));

        QVBoxLayout* root = new QVBoxLayout(this);
        root->setContentsMargins(0, 0, 0, 0);

        QHBoxLayout* header = new QHBoxLayout();

        m_icon = new QLabel(this);
        header->addWidget(m_icon);

        m_title = new QLabel(tr("Output"), this);
        m_title->setObjectName(QStringLiteral("sectionLabel"));
        header->addWidget(m_title, 1);

        m_cancel = new QPushButton(tr("Cancel"), this);
        m_cancel->setObjectName(QStringLiteral("dangerButton"));
        m_cancel->setEnabled(false);
        connect(m_cancel, &QPushButton::clicked, this, &OperationLog::cancelRequested);
        header->addWidget(m_cancel);

        m_clear = new QPushButton(tr("Clear"), this);
        connect(m_clear, &QPushButton::clicked, this, &OperationLog::clear);
        header->addWidget(m_clear);

        root->addLayout(header);

        m_view = new QPlainTextEdit(this);
        m_view->setObjectName(QStringLiteral("operationLogView"));
        m_view->setReadOnly(true);
        m_view->setMaximumBlockCount(MAX_RETAINED_LINES);
        m_view->setLineWrapMode(QPlainTextEdit::NoWrap);
        root->addWidget(m_view, 1);

        refreshIcon();
        connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this,
                [this] { refreshIcon(); });
    }

    void beginOperation(const QString& description)
    {
        m_title->setText(description);
        m_cancel->setEnabled(true);
    }

    void endOperation(const QString& message)
    {
        appendLine(message);
        m_title->setText(tr("Output"));
        m_cancel->setEnabled(false);
    }

    void appendLine(const QString& line)
    {
        m_view->appendPlainText(line);
        // Following the tail is what makes this readable while it scrolls.
        m_view->verticalScrollBar()->setValue(m_view->verticalScrollBar()->maximum());
    }

    void clear()
    {
        m_view->clear();
    }

signals:
    void cancelRequested();

private:
    void refreshIcon() const
    {
        m_icon->setPixmap(IconUtils::themedPixmap(QStringLiteral(":/assets/terminal.svg"),
                                                  ThemeManager::instance().iconColor(),
                                                  {HEADER_ICON_PIXELS, HEADER_ICON_PIXELS}));
    }

    QLabel* m_icon = nullptr;
    QLabel* m_title = nullptr;
    QPushButton* m_cancel = nullptr;
    QPushButton* m_clear = nullptr;
    QPlainTextEdit* m_view = nullptr;
};

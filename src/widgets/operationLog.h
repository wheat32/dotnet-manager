#pragma once

#include "../iconUtils.h"
#include "../themeManager.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QVBoxLayout>

// ---------------------------------------------------------------------------
// The console: the exact command that was run and everything it printed.
//
// Installing .NET means downloading a few hundred megabytes and unpacking them
// as root, and when that goes wrong the child's own output is the only thing
// that says why. This pane is off by default and can be popped out into its
// own window, so nothing an operation needs to stay usable lives here - see
// OperationStatus for the progress strip and Cancel.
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

        m_popOut = new QPushButton(tr("Pop out"), this);
        m_popOut->setToolTip(tr("Move the output into its own window"));
        m_popOut->setIconSize({HEADER_ICON_PIXELS, HEADER_ICON_PIXELS});
        connect(m_popOut, &QPushButton::clicked, this, &OperationLog::popOutRequested);
        header->addWidget(m_popOut);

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
                [this]
                {
                    refreshIcon();
                });
    }

    void beginOperation(const QString& description) const
    {
        m_title->setText(description);
    }

    void endOperation(const QString& message)
    {
        appendLine(message);
        m_title->setText(tr("Output"));
    }

    void appendLine(const QString& line)
    {
        m_view->appendPlainText(line);
        // Following the tail is what makes this readable while it scrolls.
        m_view->verticalScrollBar()->setValue(m_view->verticalScrollBar()->maximum());
    }

    void clear() { m_view->clear(); }

    // The button is meaningless once the pane is already in its own window.
    void setPopOutAvailable(const bool available) const { m_popOut->setVisible(available); }

signals:
    void popOutRequested();

private:
    void refreshIcon() const
    {
        const ThemeManager& theme = ThemeManager::instance();
        const QSize size(HEADER_ICON_PIXELS, HEADER_ICON_PIXELS);

        m_icon->setPixmap(
            IconUtils::themedPixmap(QStringLiteral(":/assets/terminal.svg"),
                                    theme.iconColor(), size));
        m_popOut->setIcon(IconUtils::themedIcon(
            QStringLiteral(":/assets/box-arrow-up-right.svg"), theme.iconColor(),
            theme.disabledIconColor(), size));
    }

    QLabel* m_icon = nullptr;
    QLabel* m_title = nullptr;
    QPushButton* m_popOut = nullptr;
    QPushButton* m_clear = nullptr;
    QPlainTextEdit* m_view = nullptr;
};

#include "packageRemoveDialog.h"

#include "../themeManager.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace
{
constexpr int DIALOG_WIDTH = 620;
constexpr int LIST_MAX_HEIGHT = 130;

// The wrapped explanation and the reason line both report a single-line
// sizeHint, so the dialog needs a floor to fit what it actually draws.
constexpr int MINIMUM_DIALOG_HEIGHT = 470;
} // namespace

PackageRemoveDialog::PackageRemoveDialog(const QStringList& packageNames,
                                         const QString& componentSummary, QWidget* parent)
    : QDialog(parent), m_packageNames(packageNames), m_managers(PackageManager::detectAll())
{
    setWindowTitle(tr("Remove with your package manager"));
    setObjectName(QStringLiteral("packageRemoveDialog"));
    setMinimumWidth(DIALOG_WIDTH);
    setMinimumHeight(MINIMUM_DIALOG_HEIGHT);

    const DensityMetrics& metrics = ThemeManager::instance().metrics();

    QVBoxLayout* root = new QVBoxLayout(this);
    root->setSpacing(metrics.dialogSpacing);

    QLabel* heading = new QLabel(
        m_packageNames.size() == 1
            ? tr("%1 belongs to the %2 package.")
                  .arg(componentSummary, m_packageNames.first())
            : tr("%1 belong to these packages: %2")
                  .arg(componentSummary, m_packageNames.join(QStringLiteral(", "))),
        this);
    heading->setObjectName(QStringLiteral("sectionLabel"));
    heading->setWordWrap(true);
    root->addWidget(heading);

    QLabel* intro = new QLabel(
        tr("Deleting its files directly would leave your package database describing files "
           "that are gone, so it is removed with the package manager that owns it."),
        this);
    intro->setObjectName(QStringLiteral("hintLabel"));
    intro->setWordWrap(true);
    root->addWidget(intro);

    m_list = new QListWidget(this);
    m_list->setMaximumHeight(LIST_MAX_HEIGHT);
    for (const PackageManagerInfo& manager : m_managers)
    {
        m_list->addItem(manager.displayName);
    }
    connect(m_list, &QListWidget::currentRowChanged, this, [this]
    {
        selectionChanged();
    });
    root->addWidget(m_list);

    m_withDependencies = new QCheckBox(this);
    connect(m_withDependencies, &QCheckBox::toggled, this, [this]
    {
        selectionChanged();
    });
    root->addWidget(m_withDependencies);

    QLabel* commandTitle = new QLabel(tr("Command"), this);
    commandTitle->setObjectName(QStringLiteral("sectionLabel"));
    root->addWidget(commandTitle);

    m_commandLabel = new QLabel(this);
    m_commandLabel->setObjectName(QStringLiteral("operationLogView"));
    m_commandLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_commandLabel->setWordWrap(true);
    root->addWidget(m_commandLabel);

    m_warning = new QLabel(this);
    m_warning->setObjectName(QStringLiteral("hintLabel"));
    m_warning->setWordWrap(true);
    root->addWidget(m_warning);

    QDialogButtonBox* buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_copy = buttons->addButton(tr("Copy command"), QDialogButtonBox::ActionRole);
    m_ok = buttons->button(QDialogButtonBox::Ok);
    m_ok->setText(tr("Run"));
    m_ok->setObjectName(QStringLiteral("dangerButton"));

    connect(m_copy, &QPushButton::clicked, this, [this]
    {
        QApplication::clipboard()->setText(command().join(QLatin1Char(' ')));
    });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);

    // Start on one this app can actually run, so the common case does not
    // open with the Run button greyed out.
    int firstRunnable = 0;
    for (qsizetype i = 0; i < m_managers.size(); ++i)
    {
        if (m_managers.at(i).cannotRunReason().isEmpty())
        {
            firstRunnable = static_cast<int>(i);
            break;
        }
    }
    if (m_managers.isEmpty() == false)
    {
        m_list->setCurrentRow(firstRunnable);
    }
    selectionChanged();
}

void PackageRemoveDialog::selectionChanged()
{
    const int row = m_list->currentRow();
    if (row < 0 || row >= m_managers.size())
    {
        m_commandLabel->setText(tr("No package manager was found."));
        m_warning->clear();
        m_ok->setEnabled(false);
        m_copy->setEnabled(false);
        return;
    }

    const PackageManagerInfo& manager = m_managers.at(row);

    // The option only exists for tools that can express it, so it appears and
    // disappears with the selection rather than sitting there doing nothing.
    m_withDependencies->setVisible(manager.supportsRemoveDependencies());
    if (manager.supportsRemoveDependencies())
    {
        m_withDependencies->setText(manager.removeDependenciesLabel());
    }

    const QStringList parts =
        manager.removeCommand(m_packageNames, m_withDependencies->isChecked()
                                                  && manager.supportsRemoveDependencies());

    QString shown = parts.join(QLatin1Char(' '));
    if (manager.removeNeedsRoot())
    {
        shown = QStringLiteral("pkexec ") + shown;
    }
    m_commandLabel->setText(shown);

    const QString reason = manager.cannotRunReason();
    m_warning->setText(reason);
    // A tool this app cannot drive can still be copied and run in a terminal.
    m_ok->setEnabled(reason.isEmpty());
    m_copy->setEnabled(parts.isEmpty() == false);
}

QStringList PackageRemoveDialog::command() const
{
    const int row = m_list->currentRow();
    if (row < 0 || row >= m_managers.size())
    {
        return {};
    }

    const PackageManagerInfo& manager = m_managers.at(row);
    return manager.removeCommand(m_packageNames, m_withDependencies->isChecked()
                                                     && manager.supportsRemoveDependencies());
}

QStringList PackageRemoveDialog::environment() const
{
    const int row = m_list->currentRow();
    if (row < 0 || row >= m_managers.size())
    {
        return {};
    }
    return m_managers.at(row).removeEnvironment();
}

bool PackageRemoveDialog::needsRoot() const
{
    const int row = m_list->currentRow();
    if (row < 0 || row >= m_managers.size())
    {
        return true;
    }
    return m_managers.at(row).removeNeedsRoot();
}

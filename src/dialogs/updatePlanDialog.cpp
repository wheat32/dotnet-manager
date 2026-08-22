#include "updatePlanDialog.h"

#include "../themeManager.h"

#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace
{
constexpr int DIALOG_WIDTH = 720;
constexpr int DIALOG_HEIGHT = 420;

constexpr int COLUMN_COMPONENT = 0;
constexpr int COLUMN_CURRENT = 1;
constexpr int COLUMN_TARGET = 2;
constexpr int COLUMN_NOTE = 3;
constexpr int COLUMN_COUNT = 4;
} // namespace

UpdatePlanDialog::UpdatePlanDialog(const UpdatePlan& plan, QWidget* parent) : QDialog(parent)
{
    setWindowTitle(tr("Update everything"));
    setObjectName(QStringLiteral("updatePlanDialog"));
    resize(DIALOG_WIDTH, DIALOG_HEIGHT);

    const DensityMetrics& metrics = ThemeManager::instance().metrics();

    QVBoxLayout* root = new QVBoxLayout(this);
    root->setSpacing(metrics.dialogSpacing);

    const int actionable = actionableCount(plan);

    QLabel* heading = new QLabel(
        actionable == 0
            ? tr("Nothing to update.")
            : tr("%n version(s) will be updated. Nothing is removed - .NET installs side "
                 "by side, so every version listed here stays on disk.",
                 nullptr, actionable),
        this);
    heading->setObjectName(QStringLiteral("sectionLabel"));
    heading->setWordWrap(true);
    root->addWidget(heading);

    m_table = new QTableWidget(this);
    m_table->setObjectName(QStringLiteral("workloadTable"));
    m_table->setColumnCount(COLUMN_COUNT);
    m_table->setHorizontalHeaderLabels(
        {tr("Component"), tr("Installed"), tr("Update to"), tr("Why not")});
    m_table->setSelectionMode(QAbstractItemView::NoSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->verticalHeader()->setVisible(false);
    m_table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    root->addWidget(m_table, 1);

    fillTable(plan);

    QDialogButtonBox* buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Update"));
    buttons->button(QDialogButtonBox::Ok)->setObjectName(QStringLiteral("primaryButton"));
    buttons->button(QDialogButtonBox::Ok)->setEnabled(actionable > 0);
    buttons->button(QDialogButtonBox::Ok)->setDefault(true);
    buttons->button(QDialogButtonBox::Ok)->setFocus();
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

void UpdatePlanDialog::fillTable(const UpdatePlan& plan) const
{
    m_table->setRowCount(static_cast<int>(plan.size()));

    const ThemeManager& theme = ThemeManager::instance();
    const int rowHeight = theme.metrics().tableRowHeight;

    for (qsizetype i = 0; i < plan.size(); ++i)
    {
        const PlannedChange& change = plan.at(i);
        const int row = static_cast<int>(i);

        QTableWidgetItem* component = new QTableWidgetItem(change.componentLabel());
        QTableWidgetItem* current = new QTableWidgetItem(change.current.version.toString());
        QTableWidgetItem* target = new QTableWidgetItem(
            change.isActionable() ? change.target.toString() : QStringLiteral("-"));
        QTableWidgetItem* note = new QTableWidgetItem(change.skipReason);
        note->setToolTip(note->text());

        if (change.isActionable() == false)
        {
            const QBrush muted(theme.disabledIconColor());
            component->setForeground(muted);
            current->setForeground(muted);
            target->setForeground(muted);
            note->setForeground(muted);
        }

        m_table->setItem(row, COLUMN_COMPONENT, component);
        m_table->setItem(row, COLUMN_CURRENT, current);
        m_table->setItem(row, COLUMN_TARGET, target);
        m_table->setItem(row, COLUMN_NOTE, note);
        m_table->setRowHeight(row, rowHeight);
    }

    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(COLUMN_NOTE, QHeaderView::Stretch);
}

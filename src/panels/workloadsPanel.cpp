#include "workloadsPanel.h"

#include "../iconUtils.h"
#include "../themeManager.h"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace
{
constexpr int ROW_ICON_PIXELS = 14;
constexpr int TABLE_MINIMUM_HEIGHT = 120;

// The installed set is usually a handful of rows; the searchable list is
// dozens, so it gets the room when the window grows.
constexpr int INSTALLED_STRETCH = 1;
constexpr int AVAILABLE_STRETCH = 2;

// Verbs that act on whichever workloads are selected. Anything else runs with
// no arguments. This is a hint for enabling buttons, not a whitelist: a verb
// missing from here still runs, just without a selection requirement.
bool verbTakesWorkloadIds(const QString& verb)
{
    return verb == QLatin1String("install") || verb == QLatin1String("uninstall");
}

// Verbs the panel drives through its own controls rather than a button. They
// are already the two tables.
bool verbIsShownElsewhere(const QString& verb)
{
    return verb == QLatin1String("list") || verb == QLatin1String("search");
}

// Verbs that need an argument this app has no way to supply - a project or
// solution path, or a configuration key. Offering a button that always fails
// would be worse than not offering one.
bool verbNeedsUnsupportedArgument(const QString& verb)
{
    return verb == QLatin1String("restore") || verb == QLatin1String("config");
}

QString verbLabel(const QString& verb)
{
    // Title-cased for a button without translating the verb itself, which is
    // the literal token passed to the CLI.
    QString label = verb;
    if (label.isEmpty() == false)
    {
        label[0] = label.at(0).toUpper();
    }
    return label;
}
} // namespace

WorkloadsPanel::WorkloadsPanel(WorkloadManager* manager, QWidget* parent)
    : QWidget(parent), m_manager(manager)
{
    setObjectName(QStringLiteral("workloadsPanel"));
    buildUi();

    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this,
            [this]
            {
                refreshIcons();
            });
}

void WorkloadsPanel::buildUi()
{
    const DensityMetrics& metrics = ThemeManager::instance().metrics();

    QVBoxLayout* root = new QVBoxLayout(this);
    root->setContentsMargins(metrics.pageMargin, metrics.pageMargin, metrics.pageMargin,
                             metrics.pageMargin);
    root->setSpacing(metrics.pageSpacing);

    QLabel* installedTitle = new QLabel(tr("Installed workloads"), this);
    installedTitle->setObjectName(QStringLiteral("sectionLabel"));
    root->addWidget(installedTitle);

    m_installed = new QTableWidget(this);
    m_installed->setObjectName(QStringLiteral("workloadTable"));
    m_installed->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_installed->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_installed->setAlternatingRowColors(true);
    m_installed->verticalHeader()->setVisible(false);
    m_installed->setMinimumHeight(TABLE_MINIMUM_HEIGHT);
    m_installed->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    connect(m_installed, &QTableWidget::itemSelectionChanged, this, [this]
    {
        updateButtons();
    });
    root->addWidget(m_installed, INSTALLED_STRETCH);

    QHBoxLayout* searchRow = new QHBoxLayout();
    searchRow->setSpacing(metrics.pageSpacing);

    QLabel* availableTitle = new QLabel(tr("Available workloads"), this);
    availableTitle->setObjectName(QStringLiteral("sectionLabel"));
    searchRow->addWidget(availableTitle);

    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(tr("Filter by name, e.g. maui"));
    m_search->setClearButtonEnabled(true);
    connect(m_search, &QLineEdit::returnPressed, this, [this]
    {
        runSearch();
    });
    searchRow->addWidget(m_search, 1);

    m_searchButton = new QPushButton(tr("Search"), this);
    connect(m_searchButton, &QPushButton::clicked, this, [this]
    {
        runSearch();
    });
    searchRow->addWidget(m_searchButton);

    root->addLayout(searchRow);

    m_available = new QTableWidget(this);
    m_available->setObjectName(QStringLiteral("workloadTable"));
    m_available->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_available->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_available->setAlternatingRowColors(true);
    m_available->verticalHeader()->setVisible(false);
    m_available->setMinimumHeight(TABLE_MINIMUM_HEIGHT);
    m_available->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    connect(m_available, &QTableWidget::itemSelectionChanged, this, [this]
    {
        updateButtons();
    });
    root->addWidget(m_available, AVAILABLE_STRETCH);

    m_notes = new QLabel(this);
    m_notes->setObjectName(QStringLiteral("hintLabel"));
    m_notes->setWordWrap(true);
    root->addWidget(m_notes);

    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("hintLabel"));
    m_status->setWordWrap(true);
    root->addWidget(m_status);

    m_verbBar = new QWidget(this);
    QHBoxLayout* verbLayout = new QHBoxLayout(m_verbBar);
    verbLayout->setContentsMargins(0, 0, 0, 0);
    verbLayout->setSpacing(metrics.pageSpacing);
    verbLayout->addStretch(1);
    root->addWidget(m_verbBar);

    refreshIcons();
}

void WorkloadsPanel::refreshIcons() const
{
    const ThemeManager& theme = ThemeManager::instance();
    m_searchButton->setIcon(IconUtils::themedIcon(QStringLiteral(":/assets/search.svg"),
                                                  theme.iconColor(), theme.disabledIconColor(),
                                                  {ROW_ICON_PIXELS, ROW_ICON_PIXELS}));
}

void WorkloadsPanel::rebuildVerbButtons()
{
    QHBoxLayout* layout = qobject_cast<QHBoxLayout*>(m_verbBar->layout());
    if (layout == nullptr)
    {
        return;
    }

    qDeleteAll(m_verbButtons);
    m_verbButtons.clear();

    // Rebuilt from scratch because the verb list is read from the SDK, and a
    // different SDK can be installed while the app is open.
    while (layout->count() > 0)
    {
        QLayoutItem* item = layout->takeAt(0);
        delete item;
    }
    layout->addStretch(1);

    const ThemeManager& theme = ThemeManager::instance();
    const QSize iconSize(ROW_ICON_PIXELS, ROW_ICON_PIXELS);

    for (const QString& verb : m_verbs)
    {
        if (verbIsShownElsewhere(verb) || verbNeedsUnsupportedArgument(verb))
        {
            continue;
        }

        QPushButton* button = new QPushButton(verbLabel(verb), m_verbBar);
        if (verb == QLatin1String("install"))
        {
            button->setObjectName(QStringLiteral("primaryButton"));
            button->setIcon(IconUtils::themedIcon(QStringLiteral(":/assets/box-arrow-down.svg"),
                                                  theme.iconColor(), theme.disabledIconColor(),
                                                  iconSize));
        }
        else if (verb == QLatin1String("uninstall"))
        {
            button->setObjectName(QStringLiteral("dangerButton"));
            button->setIcon(IconUtils::themedIcon(QStringLiteral(":/assets/trash3.svg"),
                                                  theme.iconColor(), theme.disabledIconColor(),
                                                  iconSize));
        }

        connect(button, &QPushButton::clicked, this, [this, verb]
        {
            emit verbRequested(verb, verbTakesWorkloadIds(verb) ? selectedIds() : QStringList());
        });

        layout->addWidget(button);
        m_verbButtons.insert(verb, button);
    }

    updateButtons();
}

void WorkloadsPanel::refresh()
{
    m_verbs = WorkloadManager::availableVerbs();
    rebuildVerbButtons();

    QString error;
    const WorkloadTable installed = WorkloadManager::listInstalled(&error);
    fillTable(m_installed, installed);

    m_notes->setText(installed.notes);
    m_status->setText(error);

    runSearch();
}

void WorkloadsPanel::runSearch()
{
    QString error;
    const WorkloadTable found = WorkloadManager::search(m_search->text(), &error);
    fillTable(m_available, found);

    if (error.isEmpty() == false)
    {
        m_status->setText(error);
    }
}

void WorkloadsPanel::fillTable(QTableWidget* table, const WorkloadTable& data) const
{
    table->clear();
    table->setRowCount(0);

    if (data.headers.isEmpty())
    {
        table->setColumnCount(1);
        table->setHorizontalHeaderLabels({tr("Workload")});
        table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
        return;
    }

    table->setColumnCount(static_cast<int>(data.headers.size()));
    table->setHorizontalHeaderLabels(data.headers);
    table->setRowCount(static_cast<int>(data.rows.size()));

    const int rowHeight = ThemeManager::instance().metrics().tableRowHeight;

    for (qsizetype row = 0; row < data.rows.size(); ++row)
    {
        const QStringList& values = data.rows.at(row);
        for (qsizetype column = 0; column < data.headers.size(); ++column)
        {
            QTableWidgetItem* cell = new QTableWidgetItem(values.value(column));
            cell->setToolTip(values.value(column));
            table->setItem(static_cast<int>(row), static_cast<int>(column), cell);
        }
        table->setRowHeight(static_cast<int>(row), rowHeight);
    }

    // The ID column is sized to its contents; the last one takes the rest,
    // which is where a description belongs.
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(
        static_cast<int>(data.headers.size()) - 1, QHeaderView::Stretch);
}

QStringList WorkloadsPanel::selectedIds() const
{
    QStringList ids;

    const QTableWidget* source = m_available->selectionModel() != nullptr
                                         && m_available->selectionModel()->hasSelection()
                                     ? m_available
                                     : m_installed;

    const QList<QTableWidgetItem*> selected = source->selectedItems();
    for (const QTableWidgetItem* item : selected)
    {
        if (item->column() != 0)
        {
            continue;
        }
        const QString id = item->text().trimmed();
        if (id.isEmpty() == false && ids.contains(id) == false)
        {
            ids.append(id);
        }
    }
    return ids;
}

void WorkloadsPanel::updateButtons() const
{
    const bool hasSelection = selectedIds().isEmpty() == false;

    for (auto it = m_verbButtons.constBegin(); it != m_verbButtons.constEnd(); ++it)
    {
        it.value()->setEnabled(verbTakesWorkloadIds(it.key()) == false || hasSelection);
    }
}

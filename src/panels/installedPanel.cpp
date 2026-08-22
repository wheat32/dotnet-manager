#include "installedPanel.h"

#include "../core/dotnetPaths.h"
#include "../core/packageManager.h"
#include "../iconUtils.h"
#include "../themeManager.h"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace
{
constexpr int COLUMN_NAME = 0;
constexpr int COLUMN_STATUS = 1;
constexpr int COLUMN_SOURCE = 2;
constexpr int COLUMN_COUNT = 3;

constexpr int STATUS_COLUMN_WIDTH = 150;
constexpr int SOURCE_COLUMN_WIDTH = 220;
constexpr int ROW_ICON_PIXELS = 14;

// Index of the component this row stands for, or -1 for a group header.
constexpr int COMPONENT_INDEX_ROLE = Qt::UserRole + 1;
} // namespace

InstalledPanel::InstalledPanel(QWidget* parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("installedPanel"));
    buildUi();

    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this,
            [this]
            {
                refreshIcons();
            });
    connect(&ThemeManager::instance(), &ThemeManager::densityChanged, this,
            [this]
            {
                rebuildTree();
            });
}

void InstalledPanel::buildUi()
{
    const DensityMetrics& metrics = ThemeManager::instance().metrics();

    QVBoxLayout* root = new QVBoxLayout(this);
    root->setContentsMargins(metrics.pageMargin, metrics.pageMargin, metrics.pageMargin,
                             metrics.pageMargin);
    root->setSpacing(metrics.pageSpacing);

    m_rootLabel = new QLabel(this);
    m_rootLabel->setObjectName(QStringLiteral("mutedLabel"));
    m_rootLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    root->addWidget(m_rootLabel);

    m_tree = new QTreeWidget(this);
    m_tree->setObjectName(QStringLiteral("installedTree"));
    m_tree->setColumnCount(COLUMN_COUNT);
    m_tree->setHeaderLabels({tr("Version"), tr("Status"), tr("Installed by")});
    m_tree->setRootIsDecorated(true);
    m_tree->setUniformRowHeights(true);
    m_tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_tree->setAlternatingRowColors(true);
    m_tree->header()->setStretchLastSection(false);
    m_tree->header()->setSectionResizeMode(COLUMN_NAME, QHeaderView::Stretch);
    m_tree->setColumnWidth(COLUMN_STATUS, STATUS_COLUMN_WIDTH);
    m_tree->setColumnWidth(COLUMN_SOURCE, SOURCE_COLUMN_WIDTH);
    root->addWidget(m_tree, 1);

    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, [this]
    {
        updateButtons();
    });

    m_summary = new QLabel(this);
    m_summary->setObjectName(QStringLiteral("hintLabel"));
    m_summary->setWordWrap(true);
    root->addWidget(m_summary);

    QHBoxLayout* buttons = new QHBoxLayout();
    buttons->setSpacing(metrics.pageSpacing);

    m_setDefault = new QPushButton(tr("Set as default..."), this);
    m_setDefault->setObjectName(QStringLiteral("primaryButton"));
    connect(m_setDefault, &QPushButton::clicked, this, [this]
    {
        const InstalledComponent* component = selectedComponent();
        if (component == nullptr) return;
        emit setDefaultRequested(*component);
    });
    buttons->addWidget(m_setDefault);

    m_clearDefault = new QPushButton(tr("Use newest installed"), this);
    connect(m_clearDefault, &QPushButton::clicked, this,
            &InstalledPanel::clearDefaultRequested);
    buttons->addWidget(m_clearDefault);

    buttons->addStretch(1);

    m_remove = new QPushButton(tr("Remove"), this);
    m_remove->setObjectName(QStringLiteral("dangerButton"));
    connect(m_remove, &QPushButton::clicked, this, [this]
    {
        const QList<InstalledComponent> components = selectedComponents();
        if (components.isEmpty()) return;
        emit removeRequested(components);
    });
    buttons->addWidget(m_remove);

    root->addLayout(buttons);

    refreshIcons();
    updateButtons();
}

void InstalledPanel::refreshIcons() const
{
    const ThemeManager& theme = ThemeManager::instance();
    const QSize size(ROW_ICON_PIXELS, ROW_ICON_PIXELS);

    m_setDefault->setIcon(IconUtils::themedIcon(QStringLiteral(":/assets/star-fill.svg"),
                                                theme.iconColor(), theme.disabledIconColor(),
                                                size));
    m_remove->setIcon(IconUtils::themedIcon(QStringLiteral(":/assets/trash3.svg"),
                                            theme.iconColor(), theme.disabledIconColor(), size));
    rebuildTree();
}

void InstalledPanel::refresh()
{
    m_components = InstalledCatalog::scan();

    m_defaultError.clear();
    m_defaultSdk = InstalledCatalog::resolveDefaultSdk(&m_defaultError);

    m_rootLabel->setText(tr("Install location: %1").arg(DotnetPaths::installRoot()));

    rebuildTree();
    updateButtons();
}

void InstalledPanel::rebuildTree() const
{
    if (m_tree == nullptr)
    {
        return;
    }

    const ThemeManager& theme = ThemeManager::instance();
    const QSize iconSize(ROW_ICON_PIXELS, ROW_ICON_PIXELS);

    const QIcon defaultIcon = IconUtils::themedIcon(QStringLiteral(":/assets/star-fill.svg"),
                                                    theme.accentColor(), iconSize);
    const QIcon lockedIcon = IconUtils::themedIcon(QStringLiteral(":/assets/lock-fill.svg"),
                                                   theme.disabledIconColor(), iconSize);

    m_tree->clear();

    // Grouped by what the version is, so an SDK and a runtime that share a
    // version number are never confused for one row.
    QHash<QString, QTreeWidgetItem*> groups;
    int defaultRowCount = 0;

    for (qsizetype i = 0; i < m_components.size(); ++i)
    {
        const InstalledComponent& component = m_components.at(i);

        const QString groupKey = component.kind == ComponentKind::Sdk
                                     ? tr(".NET SDK")
                                     : DotnetPaths::frameworkDisplayName(component.frameworkName);

        QTreeWidgetItem* group = groups.value(groupKey);
        if (group == nullptr)
        {
            group = new QTreeWidgetItem(m_tree);
            group->setText(COLUMN_NAME, groupKey);
            group->setData(COLUMN_NAME, COMPONENT_INDEX_ROLE, -1);
            // A heading is not a thing that can be removed, so it must not
            // join a ctrl-click selection and silently contribute nothing.
            group->setFlags(group->flags() & ~Qt::ItemIsSelectable);
            group->setFirstColumnSpanned(false);
            group->setExpanded(true);
            groups.insert(groupKey, group);
        }

        QTreeWidgetItem* row = new QTreeWidgetItem(group);
        row->setText(COLUMN_NAME, component.version.toString());
        row->setData(COLUMN_NAME, COMPONENT_INDEX_ROLE, static_cast<int>(i));
        row->setToolTip(COLUMN_NAME, component.path);
        row->setSizeHint(COLUMN_NAME, QSize(0, theme.metrics().tableRowHeight));

        const bool isDefault = component.kind == ComponentKind::Sdk
                               && m_defaultSdk.isValid()
                               && component.version == m_defaultSdk;
        if (isDefault)
        {
            ++defaultRowCount;
            row->setIcon(COLUMN_NAME, defaultIcon);
            row->setText(COLUMN_STATUS, tr("Default"));

            QFont bold = row->font(COLUMN_NAME);
            bold.setBold(true);
            row->setFont(COLUMN_NAME, bold);
            row->setFont(COLUMN_STATUS, bold);
        }
        else if (component.version.isPrerelease())
        {
            row->setText(COLUMN_STATUS, tr("Pre-release"));
        }

        if (component.isPackageManaged())
        {
            row->setIcon(COLUMN_SOURCE, lockedIcon);
            row->setText(COLUMN_SOURCE, component.owningPackage);
            row->setToolTip(COLUMN_SOURCE,
                            tr("Installed by the %1 package. Remove it with %2 instead.")
                                .arg(component.owningPackage,
                                     PackageManager::detect().displayName));
        }
        else
        {
            row->setText(COLUMN_SOURCE, tr("This app"));
        }
    }

    m_tree->expandAll();

    if (m_components.isEmpty())
    {
        m_summary->setText(tr("Nothing is installed in %1 yet. Use the Available tab to install "
                              "an SDK or a runtime.")
                               .arg(DotnetPaths::installRoot()));
        return;
    }

    if (m_defaultSdk.isValid() == false)
    {
        bool anySdk = false;
        for (const InstalledComponent& component : m_components)
        {
            if (component.kind == ComponentKind::Sdk)
            {
                anySdk = true;
                break;
            }
        }

        // dotnet's own message here is several lines of resolver detail. The
        // useful part is whether an SDK exists at all; the rest is in the log.
        m_summary->setText(anySdk ? tr("No default SDK is set.")
                                  : tr("No .NET SDK is installed."));
        return;
    }

    if (defaultRowCount == 0)
    {
        // The muxer resolved an SDK from a root this app does not manage, so
        // saying "SDK 9.0.100 is default" without saying where would be a lie.
        m_summary->setText(tr("dotnet resolves SDK %1 by default, which is not installed in %2.")
                               .arg(m_defaultSdk.toString(), DotnetPaths::installRoot()));
        return;
    }

    m_summary->setText(tr("SDK %1 is the default in your home directory.")
                           .arg(m_defaultSdk.toString()));
}

QList<InstalledComponent> InstalledPanel::selectedComponents() const
{
    QList<InstalledComponent> components;

    const QList<QTreeWidgetItem*> selected = m_tree->selectedItems();
    for (const QTreeWidgetItem* item : selected)
    {
        const int index = item->data(COLUMN_NAME, COMPONENT_INDEX_ROLE).toInt();
        if (index < 0 || index >= m_components.size())
        {
            continue;
        }
        components.append(m_components.at(index));
    }
    return components;
}

const InstalledComponent* InstalledPanel::selectedComponent() const
{
    const QTreeWidgetItem* item = m_tree->currentItem();
    if (item == nullptr)
    {
        return nullptr;
    }

    const int index = item->data(COLUMN_NAME, COMPONENT_INDEX_ROLE).toInt();
    if (index < 0 || index >= m_components.size())
    {
        return nullptr;
    }
    return &m_components.at(index);
}

void InstalledPanel::updateButtons() const
{
    const QList<InstalledComponent> selected = selectedComponents();
    const bool multiple = selected.size() > 1;

    // With several rows selected the only action that means anything is
    // removal, so the single-selection controls step out of the way rather
    // than sitting there greyed with no explanation.
    m_setDefault->setVisible(multiple == false);
    m_clearDefault->setVisible(multiple == false);

    const InstalledComponent* component = selectedComponent();

    // Only an SDK has a default to set: which runtime an app gets is decided
    // by that app's own roll-forward policy, not by a machine-wide setting.
    m_setDefault->setEnabled(multiple == false && component != nullptr
                             && component->kind == ComponentKind::Sdk);

    m_remove->setEnabled(selected.isEmpty() == false);
    m_remove->setText(multiple ? tr("Remove %1 versions").arg(selected.size()) : tr("Remove"));

    int packageManaged = 0;
    for (const InstalledComponent& item : selected)
    {
        if (item.isPackageManaged())
        {
            ++packageManaged;
        }
    }

    if (packageManaged > 0)
    {
        m_remove->setToolTip(tr("%n of these belong to a distribution package and will be "
                                "handed to your package manager.",
                                nullptr, packageManaged));
    }
    else
    {
        m_remove->setToolTip(QString());
    }
}

#include "availablePanel.h"

#include "../appConfig.h"
#include "../core/dotnetPaths.h"
#include "../core/packageManager.h"
#include "../iconUtils.h"
#include "../dialogs/updatePlanDialog.h"
#include "../themeManager.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

namespace
{
constexpr int COLUMN_NAME = 0;
constexpr int COLUMN_SUPPORT = 1;
constexpr int COLUMN_RELEASED = 2;
constexpr int COLUMN_STATE = 3;
constexpr int COLUMN_COUNT = 4;

constexpr int SUPPORT_COLUMN_WIDTH = 250;
constexpr int RELEASED_COLUMN_WIDTH = 110;
constexpr int STATE_COLUMN_WIDTH = 180;
constexpr int ROW_ICON_PIXELS = 14;

// Row payload. A channel row carries its key and nothing else; a release row
// carries enough to build an InstallRequest without another lookup.
constexpr int ROW_KIND_ROLE = Qt::UserRole + 1;
constexpr int CHANNEL_KEY_ROLE = Qt::UserRole + 2;
constexpr int VERSION_ROLE = Qt::UserRole + 3;
constexpr int FRAMEWORK_ROLE = Qt::UserRole + 4;
constexpr int COMPONENT_KIND_ROLE = Qt::UserRole + 5;
constexpr int QUALITY_ROLE = Qt::UserRole + 6;

constexpr int ROW_KIND_CHANNEL = 0;
constexpr int ROW_KIND_RELEASE = 1;
// A placeholder that is replaced once the channel's releases arrive.
constexpr int ROW_KIND_LOADING = 2;
// A component kind inside a channel: the SDK, or one shared framework.
constexpr int ROW_KIND_GROUP = 3;

// Filter selections for the "show" combo, stored as the combo's item data.
constexpr int FILTER_ALL = 0;
constexpr int FILTER_SDK = 1;
constexpr int FILTER_RUNTIME = 2;

// Identifies one group row across a rebuild, when the item itself is gone.
QString groupKeyFor(const QTreeWidgetItem* item)
{
    return item->data(COLUMN_NAME, CHANNEL_KEY_ROLE).toString() + QLatin1Char('|')
           + item->data(COLUMN_NAME, COMPONENT_KIND_ROLE).toString() + QLatin1Char('|')
           + item->data(COLUMN_NAME, FRAMEWORK_ROLE).toString();
}

bool sameComponent(const InstalledComponent& component, const ComponentKind kind,
                   const QString& frameworkName)
{
    return component.kind == kind && component.frameworkName == frameworkName;
}
} // namespace

AvailablePanel::AvailablePanel(ReleaseCatalog* catalog, QWidget* parent)
    : QWidget(parent), m_catalog(catalog)
{
    setObjectName(QStringLiteral("availablePanel"));
    buildUi();

    connect(m_catalog, &ReleaseCatalog::indexReady, this,
            [this](const QList<ReleaseChannel>& channels)
            {
                m_channels = channels;
                rebuildTree();
            });

    connect(m_catalog, &ReleaseCatalog::channelReady, this,
            [this](const QString& channelKey, const QList<AvailableRelease>& releases)
            {
                m_releasesByChannel.insert(channelKey, releases);

                // Only the channel that just arrived is repopulated, so an
                // expanded sibling does not collapse under the user.
                for (int i = 0; i < m_tree->topLevelItemCount(); ++i)
                {
                    QTreeWidgetItem* item = m_tree->topLevelItem(i);
                    if (item->data(COLUMN_NAME, CHANNEL_KEY_ROLE).toString() == channelKey)
                    {
                        populateChannel(item, channelKey);
                        break;
                    }
                }
                updateButtons();

                if (m_pendingInstallChannel == channelKey)
                {
                    m_pendingInstallChannel.clear();
                    m_status->clear();
                    askAndInstallChannel(channelKey);
                }
            });

    connect(m_catalog, &ReleaseCatalog::fetchFailed, this,
            [this](const QString& context, const QString& message)
            {
                m_status->setText(tr("Could not load the %1: %2").arg(context, message));
            });

    connect(m_catalog, &ReleaseCatalog::busyChanged, this, [this](const bool busy)
    {
        if (busy)
        {
            m_status->setText(tr("Loading release information..."));
        }
        else if (m_status->text() == tr("Loading release information..."))
        {
            m_status->clear();
        }
    });

    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this,
            [this]
            {
                refreshIcons();
            });
}

void AvailablePanel::buildUi()
{
    const DensityMetrics& metrics = ThemeManager::instance().metrics();

    QVBoxLayout* root = new QVBoxLayout(this);
    root->setContentsMargins(metrics.pageMargin, metrics.pageMargin, metrics.pageMargin,
                             metrics.pageMargin);
    root->setSpacing(metrics.pageSpacing);

    QHBoxLayout* filters = new QHBoxLayout();
    filters->setSpacing(metrics.pageSpacing);

    m_kind = new QComboBox(this);
    m_kind->addItem(tr("SDKs and runtimes"), FILTER_ALL);
    m_kind->addItem(tr("SDKs only"), FILTER_SDK);
    m_kind->addItem(tr("Runtimes only"), FILTER_RUNTIME);
    connect(m_kind, &QComboBox::currentIndexChanged, this, [this]
    {
        rebuildTree();
    });
    filters->addWidget(m_kind);

    m_showPreview = new QCheckBox(tr("Show pre-releases"), this);
    m_showPreview->setToolTip(tr("Preview and release-candidate builds. Supported for "
                                 "evaluation only."));
    m_showPreview->setChecked(AppConfig::instance().showPrereleases());
    connect(m_showPreview, &QCheckBox::toggled, this, [this](const bool on)
    {
        AppConfig::instance().setShowPrereleases(on);
        rebuildTree();
    });
    filters->addWidget(m_showPreview);

    m_showDaily = new QCheckBox(tr("Show daily builds"), this);
    m_showDaily->setToolTip(tr("The newest build on a channel, published every day and not "
                               "tested as a release. There is no version number to pick from, "
                               "so each channel offers a single row."));
    m_showDaily->setChecked(AppConfig::instance().showDailyBuilds());
    connect(m_showDaily, &QCheckBox::toggled, this, [this](const bool on)
    {
        AppConfig::instance().setShowDailyBuilds(on);
        rebuildTree();
    });
    filters->addWidget(m_showDaily);

    m_showUnsupported = new QCheckBox(tr("Show out-of-support"), this);
    m_showUnsupported->setToolTip(tr("Channels that no longer receive security fixes."));
    m_showUnsupported->setChecked(AppConfig::instance().showUnsupported());
    connect(m_showUnsupported, &QCheckBox::toggled, this, [this](const bool on)
    {
        AppConfig::instance().setShowUnsupported(on);
        rebuildTree();
    });
    filters->addWidget(m_showUnsupported);

    filters->addStretch(1);
    root->addLayout(filters);

    m_tree = new QTreeWidget(this);
    m_tree->setObjectName(QStringLiteral("availableTree"));
    m_tree->setColumnCount(COLUMN_COUNT);
    m_tree->setHeaderLabels({tr("Version"), tr("Support"), tr("Released"), tr("Status")});
    m_tree->setUniformRowHeights(true);
    m_tree->setAlternatingRowColors(true);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->header()->setStretchLastSection(false);
    m_tree->header()->setSectionResizeMode(COLUMN_NAME, QHeaderView::Stretch);
    m_tree->setColumnWidth(COLUMN_SUPPORT, SUPPORT_COLUMN_WIDTH);
    m_tree->setColumnWidth(COLUMN_RELEASED, RELEASED_COLUMN_WIDTH);
    m_tree->setColumnWidth(COLUMN_STATE, STATE_COLUMN_WIDTH);
    root->addWidget(m_tree, 1);

    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, [this]
    {
        updateButtons();
    });

    connect(m_tree, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem* item)
    {
        if (item->data(COLUMN_NAME, ROW_KIND_ROLE).toInt() != ROW_KIND_CHANNEL)
        {
            return;
        }
        const QString channelKey = item->data(COLUMN_NAME, CHANNEL_KEY_ROLE).toString();
        if (m_releasesByChannel.contains(channelKey))
        {
            return;
        }
        m_catalog->fetchChannel(channelKey);
    });

    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("hintLabel"));
    m_status->setWordWrap(true);
    root->addWidget(m_status);

    QHBoxLayout* buttons = new QHBoxLayout();
    buttons->addStretch(1);

    m_updateAll = new QPushButton(tr("Update everything"), this);
    connect(m_updateAll, &QPushButton::clicked, this,
            [this]
            {
                confirmUpdateEverything();
            });
    buttons->addWidget(m_updateAll);

    m_install = new QPushButton(tr("Install"), this);
    m_install->setObjectName(QStringLiteral("primaryButton"));
    connect(m_install, &QPushButton::clicked, this, [this]
    {
        performCurrentRowAction();
    });
    buttons->addWidget(m_install);

    root->addLayout(buttons);

    refreshIcons();
    updateButtons();
}

void AvailablePanel::refreshIcons() const
{
    const ThemeManager& theme = ThemeManager::instance();
    m_install->setIcon(IconUtils::themedIcon(QStringLiteral(":/assets/box-arrow-down.svg"),
                                             theme.iconColor(), theme.disabledIconColor(),
                                             {ROW_ICON_PIXELS, ROW_ICON_PIXELS}));
}

void AvailablePanel::refresh(const bool forceRefresh)
{
    if (forceRefresh)
    {
        // Channel bodies are dropped too, so an expanded channel re-fetches
        // rather than showing what was cached before the refresh was asked
        // for.
        m_releasesByChannel.clear();
    }
    m_catalog->fetchIndex(forceRefresh);
}

void AvailablePanel::setInstalledVersions(const QList<InstalledComponent>& components)
{
    m_installed = components;
    rebuildTree();
}

const InstalledComponent* AvailablePanel::installedExact(const ComponentKind kind,
                                                         const QString& frameworkName,
                                                         const DotnetVersion& version) const
{
    for (const InstalledComponent& component : m_installed)
    {
        if (sameComponent(component, kind, frameworkName) && component.version == version)
        {
            return &component;
        }
    }
    return nullptr;
}

DotnetVersion AvailablePanel::newestInstalledIn(const QString& channelKey,
                                                const ComponentKind kind,
                                                const QString& frameworkName) const
{
    DotnetVersion newest;
    for (const InstalledComponent& component : m_installed)
    {
        if (sameComponent(component, kind, frameworkName) == false)
        {
            continue;
        }
        if (component.version.channelKey() != channelKey)
        {
            continue;
        }
        if (newest.isValid() == false || component.version > newest)
        {
            newest = component.version;
        }
    }
    return newest;
}

QList<InstalledComponent> AvailablePanel::installedIn(const QString& channelKey) const
{
    QList<InstalledComponent> found;
    for (const InstalledComponent& component : m_installed)
    {
        if (component.version.channelKey() == channelKey)
        {
            found.append(component);
        }
    }
    return found;
}

const ReleaseChannel* AvailablePanel::channelFor(const QString& channelKey) const
{
    for (const ReleaseChannel& channel : m_channels)
    {
        if (channel.channelKey == channelKey)
        {
            return &channel;
        }
    }
    return nullptr;
}

DotnetVersion AvailablePanel::latestPublished(const ReleaseChannel& channel,
                                              const ComponentKind kind) const
{
    // The ASP.NET Core runtime ships with the same version number as the .NET
    // runtime in every release, so the index's single latest-runtime covers
    // both frameworks.
    return kind == ComponentKind::Sdk ? channel.latestSdk : channel.latestRuntime;
}

QString AvailablePanel::channelStatus(const ReleaseChannel& channel) const
{
    const QList<InstalledComponent> installed = installedIn(channel.channelKey);
    if (installed.isEmpty())
    {
        return tr("Not installed");
    }

    bool behind = false;
    bool anyOurs = false;

    for (const InstalledComponent& component : installed)
    {
        if (component.isPackageManaged() == false)
        {
            anyOurs = true;
        }

        const DotnetVersion latest = latestPublished(channel, component.kind);
        const DotnetVersion newestHere =
            newestInstalledIn(channel.channelKey, component.kind, component.frameworkName);
        if (latest.isValid() && newestHere.isValid() && latest > newestHere)
        {
            behind = true;
        }
    }

    if (behind == false)
    {
        return tr("Up to date");
    }
    if (anyOurs)
    {
        return tr("Update available");
    }
    // A newer build exists, but everything here belongs to the package
    // manager, so this app is not the thing that can install it.
    return tr("Update via %1").arg(PackageManager::detect().displayName);
}

QString AvailablePanel::releaseStatus(const AvailableRelease& release) const
{
    const QString framework =
        release.kind == ComponentKind::Sdk ? QString() : release.frameworkName;

    const InstalledComponent* exact = installedExact(release.kind, framework, release.version);
    if (exact != nullptr)
    {
        return exact->isPackageManaged() ? tr("Package manager") : tr("Installed");
    }

    const DotnetVersion newest =
        newestInstalledIn(release.channelKey, release.kind, framework);
    if (newest.isValid() == false)
    {
        return {};
    }
    return release.version > newest ? tr("Newer") : tr("Older");
}

AvailablePanel::RowAction AvailablePanel::actionForCurrentRow() const
{
    const QTreeWidgetItem* item = m_tree->currentItem();
    if (item == nullptr)
    {
        return RowAction::None;
    }

    const int rowKind = item->data(COLUMN_NAME, ROW_KIND_ROLE).toInt();
    const QString channelKey = item->data(COLUMN_NAME, CHANNEL_KEY_ROLE).toString();

    if (rowKind == ROW_KIND_CHANNEL)
    {
        const ReleaseChannel* channel = channelFor(channelKey);
        if (channel == nullptr)
        {
            return RowAction::None;
        }

        const QList<InstalledComponent> installed = installedIn(channelKey);
        if (installed.isEmpty())
        {
            return RowAction::Install;
        }

        for (const InstalledComponent& component : installed)
        {
            if (component.isPackageManaged())
            {
                continue;
            }
            const DotnetVersion latest = latestPublished(*channel, component.kind);
            if (latest.isValid() && latest > component.version)
            {
                return RowAction::Update;
            }
        }
        return RowAction::None;
    }

    if (rowKind == ROW_KIND_GROUP)
    {
        const ReleaseChannel* channel = channelFor(channelKey);
        if (channel == nullptr)
        {
            return RowAction::None;
        }

        const ComponentKind kind =
            static_cast<ComponentKind>(item->data(COLUMN_NAME, COMPONENT_KIND_ROLE).toInt());
        const QString framework = item->data(COLUMN_NAME, FRAMEWORK_ROLE).toString();

        const DotnetVersion newest = newestInstalledIn(channelKey, kind, framework);
        if (newest.isValid() == false)
        {
            return RowAction::Install;
        }

        const InstalledComponent* current = installedExact(kind, framework, newest);
        if (current != nullptr && current->isPackageManaged())
        {
            return RowAction::None;
        }

        const DotnetVersion latest = latestPublished(*channel, kind);
        return latest.isValid() && latest > newest ? RowAction::Update : RowAction::None;
    }

    if (rowKind != ROW_KIND_RELEASE)
    {
        return RowAction::None;
    }

    // A daily build has no version to compare against, so it is always just
    // an install.
    const QString versionText = item->data(COLUMN_NAME, VERSION_ROLE).toString();
    if (versionText.isEmpty())
    {
        return RowAction::Install;
    }

    const ComponentKind kind =
        static_cast<ComponentKind>(item->data(COLUMN_NAME, COMPONENT_KIND_ROLE).toInt());
    const QString framework = item->data(COLUMN_NAME, FRAMEWORK_ROLE).toString();
    const DotnetVersion version(versionText);

    const InstalledComponent* exact = installedExact(kind, framework, version);
    if (exact != nullptr)
    {
        // Reinstalling over a packaged version would rewrite files the
        // package manager owns and desynchronize its database - the same
        // reason removal refuses to touch them.
        return exact->isPackageManaged() ? RowAction::None : RowAction::Reinstall;
    }

    const DotnetVersion newest = newestInstalledIn(channelKey, kind, framework);
    if (newest.isValid() == false)
    {
        return RowAction::Install;
    }
    return version > newest ? RowAction::Update : RowAction::Downgrade;
}

bool AvailablePanel::passesFilter(const AvailableRelease& release) const
{
    const int filter = m_kind->currentData().toInt();
    if (filter == FILTER_SDK && release.kind != ComponentKind::Sdk)
    {
        return false;
    }
    if (filter == FILTER_RUNTIME && release.kind != ComponentKind::Runtime)
    {
        return false;
    }
    if (release.version.isPrerelease() && m_showPreview->isChecked() == false)
    {
        return false;
    }
    return true;
}

QString AvailablePanel::channelSummary(const ReleaseChannel& channel)
{
    QStringList parts;

    const QString type = releaseTypeLabel(channel.releaseType);
    if (type.isEmpty() == false)
    {
        parts << type;
    }

    const QString formatted =
        channel.eolDate.isValid() ? channel.eolDate.toString(Qt::ISODate) : QString();

    // "Out of support - ended 2024-05-14" says the same thing twice and then
    // runs out of column. Past the date, the date is the whole story.
    if (channel.supportPhase == SupportPhase::Eol && formatted.isEmpty() == false)
    {
        parts << QCoreApplication::translate("AvailablePanel", "ended %1").arg(formatted);
        return parts.join(QStringLiteral(" - "));
    }

    parts << supportPhaseLabel(channel.supportPhase);
    if (formatted.isEmpty() == false)
    {
        parts << QCoreApplication::translate("AvailablePanel", "EOL %1").arg(formatted);
    }

    return parts.join(QStringLiteral(" - "));
}

void AvailablePanel::rebuildTree() const
{
    if (m_tree == nullptr)
    {
        return;
    }

    // Expansion is the user's place in the list; rebuilding must not lose it,
    // at either level - toggling a filter should not collapse the group they
    // were reading.
    QSet<QString> expandedChannels;
    QSet<QString> expandedGroups;
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i)
    {
        const QTreeWidgetItem* item = m_tree->topLevelItem(i);
        const QString channelKey = item->data(COLUMN_NAME, CHANNEL_KEY_ROLE).toString();
        if (item->isExpanded() == false)
        {
            continue;
        }
        expandedChannels.insert(channelKey);

        for (int c = 0; c < item->childCount(); ++c)
        {
            const QTreeWidgetItem* child = item->child(c);
            if (child->isExpanded()
                && child->data(COLUMN_NAME, ROW_KIND_ROLE).toInt() == ROW_KIND_GROUP)
            {
                expandedGroups.insert(groupKeyFor(child));
            }
        }
    }

    m_tree->clear();

    const ThemeManager& theme = ThemeManager::instance();

    for (const ReleaseChannel& channel : m_channels)
    {
        if (channel.isPreview() && m_showPreview->isChecked() == false)
        {
            continue;
        }
        if (channel.isSupported() == false && m_showUnsupported->isChecked() == false)
        {
            continue;
        }

        QTreeWidgetItem* channelItem = new QTreeWidgetItem(m_tree);
        channelItem->setText(COLUMN_NAME, tr(".NET %1").arg(channel.channelKey));
        channelItem->setText(COLUMN_SUPPORT, channelSummary(channel));
        channelItem->setText(COLUMN_RELEASED, channel.latestReleaseDate.isValid()
                                                  ? channel.latestReleaseDate.toString(Qt::ISODate)
                                                  : QString());
        channelItem->setText(COLUMN_STATE, channelStatus(channel));
        channelItem->setData(COLUMN_NAME, ROW_KIND_ROLE, ROW_KIND_CHANNEL);
        channelItem->setData(COLUMN_NAME, CHANNEL_KEY_ROLE, channel.channelKey);
        channelItem->setSizeHint(COLUMN_NAME, QSize(0, theme.metrics().tableRowHeight));

        if (channel.isSupported() == false)
        {
            channelItem->setForeground(COLUMN_SUPPORT, theme.disabledIconColor());
        }

        QFont bold = channelItem->font(COLUMN_NAME);
        bold.setBold(true);
        channelItem->setFont(COLUMN_NAME, bold);

        populateChannel(channelItem, channel.channelKey);

        if (expandedChannels.contains(channel.channelKey))
        {
            channelItem->setExpanded(true);
            for (int c = 0; c < channelItem->childCount(); ++c)
            {
                QTreeWidgetItem* child = channelItem->child(c);
                if (expandedGroups.contains(groupKeyFor(child)))
                {
                    child->setExpanded(true);
                }
            }
        }
    }

    if (m_channels.isEmpty())
    {
        m_status->setText(tr("No release information has been loaded yet."));
    }
    else if (m_tree->topLevelItemCount() == 0)
    {
        // Every channel was filtered out, which is easy to do by accident with
        // three checkboxes and reads as a broken fetch if left unexplained.
        m_status->setText(tr("Every channel is hidden by the filters above."));
    }
    else
    {
        m_status->clear();
    }

    updateButtons();
}

QList<AvailablePanel::ComponentGroup> AvailablePanel::groupsIn(
    const QList<AvailableRelease>& releases)
{
    // Display order, not discovery order: the SDK is what most people came
    // for, and the two runtimes read better in a fixed order than in whatever
    // order the feed happened to list them.
    QList<ComponentGroup> ordered;
    ordered.append({ComponentKind::Sdk, QString()});
    ordered.append({ComponentKind::Runtime, QStringLiteral("Microsoft.NETCore.App")});
    ordered.append({ComponentKind::Runtime, QStringLiteral("Microsoft.AspNetCore.App")});

    QList<ComponentGroup> present;
    for (const ComponentGroup& candidate : ordered)
    {
        for (const AvailableRelease& release : releases)
        {
            const QString framework =
                release.kind == ComponentKind::Sdk ? QString() : release.frameworkName;
            if (release.kind == candidate.kind && framework == candidate.frameworkName)
            {
                present.append(candidate);
                break;
            }
        }
    }

    // Anything the feed lists that is not one of the three above still gets a
    // group rather than being dropped.
    for (const AvailableRelease& release : releases)
    {
        if (release.kind == ComponentKind::Sdk)
        {
            continue;
        }
        const ComponentGroup group{release.kind, release.frameworkName};
        if (present.contains(group) == false)
        {
            present.append(group);
        }
    }

    return present;
}

QString AvailablePanel::groupLabel(const ComponentGroup& group) const
{
    if (group.kind == ComponentKind::Sdk)
    {
        return tr(".NET SDK");
    }
    return DotnetPaths::frameworkDisplayName(group.frameworkName);
}

QString AvailablePanel::groupStatus(const QString& channelKey, const ComponentGroup& group) const
{
    const ReleaseChannel* channel = channelFor(channelKey);
    if (channel == nullptr)
    {
        return {};
    }

    const DotnetVersion newest =
        newestInstalledIn(channelKey, group.kind, group.frameworkName);
    if (newest.isValid() == false)
    {
        return tr("Not installed");
    }

    const DotnetVersion latest = latestPublished(*channel, group.kind);
    if (latest.isValid() == false || latest <= newest)
    {
        return tr("Up to date");
    }

    const InstalledComponent* current =
        installedExact(group.kind, group.frameworkName, newest);
    if (current != nullptr && current->isPackageManaged())
    {
        return tr("Update via %1").arg(PackageManager::detect().displayName);
    }
    return tr("Update available");
}

void AvailablePanel::populateGroup(QTreeWidgetItem* channelItem, const QString& channelKey,
                                   const ComponentGroup& group,
                                   const QList<AvailableRelease>& releases) const
{
    const ThemeManager& theme = ThemeManager::instance();
    const QSize iconSize(ROW_ICON_PIXELS, ROW_ICON_PIXELS);
    const QIcon installedIcon = IconUtils::themedIcon(
        QStringLiteral(":/assets/check-circle-fill.svg"), theme.accentColor(), iconSize);

    QTreeWidgetItem* groupItem = new QTreeWidgetItem(channelItem);
    groupItem->setText(COLUMN_NAME, groupLabel(group));
    groupItem->setText(COLUMN_STATE, groupStatus(channelKey, group));
    groupItem->setData(COLUMN_NAME, ROW_KIND_ROLE, ROW_KIND_GROUP);
    groupItem->setData(COLUMN_NAME, CHANNEL_KEY_ROLE, channelKey);
    groupItem->setData(COLUMN_NAME, FRAMEWORK_ROLE, group.frameworkName);
    groupItem->setData(COLUMN_NAME, COMPONENT_KIND_ROLE, static_cast<int>(group.kind));
    groupItem->setSizeHint(COLUMN_NAME, QSize(0, theme.metrics().tableRowHeight));

    const ReleaseChannel* channel = channelFor(channelKey);
    if (channel != nullptr)
    {
        const DotnetVersion latest = latestPublished(*channel, group.kind);
        if (latest.isValid())
        {
            groupItem->setText(COLUMN_SUPPORT, tr("Latest %1").arg(latest.toString()));
        }
    }

    // The daily build installs an SDK, so it belongs under the SDK group
    // rather than floating at the top of the channel.
    if (group.kind == ComponentKind::Sdk && m_showDaily->isChecked())
    {
        QTreeWidgetItem* daily = new QTreeWidgetItem(groupItem);
        daily->setText(COLUMN_NAME, tr("Latest daily build"));
        daily->setText(COLUMN_STATE, tr("Daily"));
        daily->setToolTip(COLUMN_NAME,
                          tr("Installs whatever the daily feed currently holds for .NET %1. "
                             "Not a tested release.")
                              .arg(channelKey));
        daily->setData(COLUMN_NAME, ROW_KIND_ROLE, ROW_KIND_RELEASE);
        daily->setData(COLUMN_NAME, CHANNEL_KEY_ROLE, channelKey);
        daily->setData(COLUMN_NAME, QUALITY_ROLE, QStringLiteral("daily"));
        daily->setData(COLUMN_NAME, COMPONENT_KIND_ROLE, static_cast<int>(ComponentKind::Sdk));
        daily->setSizeHint(COLUMN_NAME, QSize(0, theme.metrics().tableRowHeight));
    }

    for (const AvailableRelease& release : releases)
    {
        const QString framework =
            release.kind == ComponentKind::Sdk ? QString() : release.frameworkName;
        if (release.kind != group.kind || framework != group.frameworkName)
        {
            continue;
        }

        QTreeWidgetItem* row = new QTreeWidgetItem(groupItem);

        // The group already names the component, so the row is just a version.
        row->setText(COLUMN_NAME, release.version.toString());
        row->setText(COLUMN_RELEASED, release.releaseDate.isValid()
                                          ? release.releaseDate.toString(Qt::ISODate)
                                          : QString());
        if (release.security)
        {
            row->setText(COLUMN_SUPPORT, tr("Security fixes"));
        }

        const QString status = releaseStatus(release);
        row->setText(COLUMN_STATE, status);
        if (status == tr("Installed") || status == tr("Package manager"))
        {
            row->setIcon(COLUMN_STATE, installedIcon);
        }

        row->setData(COLUMN_NAME, ROW_KIND_ROLE, ROW_KIND_RELEASE);
        row->setData(COLUMN_NAME, CHANNEL_KEY_ROLE, channelKey);
        row->setData(COLUMN_NAME, VERSION_ROLE, release.version.toString());
        row->setData(COLUMN_NAME, FRAMEWORK_ROLE, release.frameworkName);
        row->setData(COLUMN_NAME, COMPONENT_KIND_ROLE, static_cast<int>(release.kind));
        row->setToolTip(COLUMN_NAME, release.releaseNotesUrl);
        row->setSizeHint(COLUMN_NAME, QSize(0, theme.metrics().tableRowHeight));
    }
}

void AvailablePanel::populateChannel(QTreeWidgetItem* channelItem, const QString& channelKey) const
{
    const ThemeManager& theme = ThemeManager::instance();

    // Rebuilt wholesale: the filters can change what belongs here, and the
    // list is short enough that patching it in place would be more code for
    // no gain.
    const QList<QTreeWidgetItem*> old = channelItem->takeChildren();
    qDeleteAll(old);

    if (m_releasesByChannel.contains(channelKey) == false)
    {
        QTreeWidgetItem* loading = new QTreeWidgetItem(channelItem);
        loading->setText(COLUMN_NAME, tr("Expand to load releases..."));
        loading->setData(COLUMN_NAME, ROW_KIND_ROLE, ROW_KIND_LOADING);
        loading->setForeground(COLUMN_NAME, theme.disabledIconColor());
        loading->setSizeHint(COLUMN_NAME, QSize(0, theme.metrics().tableRowHeight));
        return;
    }

    // Filtered before the groups are worked out, not after: a group whose
    // every version is filtered away should not be listed at all, which is
    // what "SDKs only" has to mean.
    QList<AvailableRelease> visible;
    const QList<AvailableRelease>& releases = m_releasesByChannel.value(channelKey);
    for (const AvailableRelease& release : releases)
    {
        if (passesFilter(release))
        {
            visible.append(release);
        }
    }

    const QList<ComponentGroup> groups = groupsIn(visible);
    for (const ComponentGroup& group : groups)
    {
        populateGroup(channelItem, channelKey, group, visible);
    }
}

QList<InstallRequest> AvailablePanel::requestsForCurrentRow() const
{
    const QTreeWidgetItem* item = m_tree->currentItem();
    if (item == nullptr)
    {
        return {};
    }

    const int rowKind = item->data(COLUMN_NAME, ROW_KIND_ROLE).toInt();
    const QString channelKey = item->data(COLUMN_NAME, CHANNEL_KEY_ROLE).toString();

    if (rowKind == ROW_KIND_RELEASE)
    {
        InstallRequest request;
        request.kind = static_cast<ComponentKind>(
            item->data(COLUMN_NAME, COMPONENT_KIND_ROLE).toInt());
        request.frameworkName = item->data(COLUMN_NAME, FRAMEWORK_ROLE).toString();
        request.version = item->data(COLUMN_NAME, VERSION_ROLE).toString();
        request.channel = channelKey;
        request.quality = item->data(COLUMN_NAME, QUALITY_ROLE).toString();
        return {request};
    }

    if (rowKind == ROW_KIND_GROUP)
    {
        const ReleaseChannel* channel = channelFor(channelKey);
        if (channel == nullptr)
        {
            return {};
        }

        const ComponentKind kind =
            static_cast<ComponentKind>(item->data(COLUMN_NAME, COMPONENT_KIND_ROLE).toInt());
        const QString framework = item->data(COLUMN_NAME, FRAMEWORK_ROLE).toString();
        const DotnetVersion latest = latestPublished(*channel, kind);
        if (latest.isValid() == false)
        {
            return {};
        }

        InstallRequest request;
        request.kind = kind;
        request.frameworkName = framework;
        request.version = latest.toString();
        request.channel = channelKey;
        return {request};
    }

    if (rowKind != ROW_KIND_CHANNEL)
    {
        return {};
    }

    const ReleaseChannel* channel = channelFor(channelKey);
    if (channel == nullptr)
    {
        return {};
    }

    const QList<InstalledComponent> installed = installedIn(channelKey);
    if (installed.isEmpty())
    {
        // Which parts of a fresh channel to install is a question for the
        // user, so performCurrentRowAction() asks rather than deciding here.
        return {};
    }

    QList<InstallRequest> requests;
    for (const InstalledComponent& component : installed)
    {
        if (component.isPackageManaged())
        {
            continue;
        }

        const DotnetVersion latest = latestPublished(*channel, component.kind);
        if (latest.isValid() == false || latest <= component.version)
        {
            continue;
        }

        // One request per component kind, not per installed version: two
        // installed SDKs in the same channel both update to the same build.
        InstallRequest request;
        request.kind = component.kind;
        request.frameworkName = component.frameworkName;
        request.version = latest.toString();
        request.channel = channelKey;

        bool alreadyQueued = false;
        for (const InstallRequest& queued : requests)
        {
            if (queued.kind == request.kind && queued.frameworkName == request.frameworkName
                && queued.version == request.version)
            {
                alreadyQueued = true;
                break;
            }
        }
        if (alreadyQueued == false)
        {
            requests.append(request);
        }
    }
    return requests;
}

UpdatePlan AvailablePanel::buildUpdateEverythingPlan() const
{
    UpdatePlan plan;

    for (const InstalledComponent& component : m_installed)
    {
        const QString channelKey = component.version.channelKey();
        const ReleaseChannel* channel = channelFor(channelKey);

        PlannedChange change;
        change.current = component;

        if (component.isPackageManaged())
        {
            change.skipReason = tr("owned by %1 - update it with %2")
                                    .arg(component.owningPackage,
                                         PackageManager::detect().displayName);
            plan.append(change);
            continue;
        }

        if (channel == nullptr)
        {
            change.skipReason = tr("channel %1 is not in the release index").arg(channelKey);
            plan.append(change);
            continue;
        }

        const DotnetVersion latest = latestPublished(*channel, component.kind);
        if (latest.isValid() == false)
        {
            change.skipReason = tr("no published version");
            plan.append(change);
            continue;
        }

        // Only the newest of a kind in a channel is worth updating; an older
        // side-by-side copy updating to the same build would be a duplicate.
        const DotnetVersion newestHere =
            newestInstalledIn(channelKey, component.kind, component.frameworkName);
        if (component.version < newestHere)
        {
            continue;
        }

        if (latest <= component.version)
        {
            change.skipReason = tr("already up to date");
            plan.append(change);
            continue;
        }

        change.target = latest;
        change.request.kind = component.kind;
        change.request.frameworkName = component.frameworkName;
        change.request.version = latest.toString();
        change.request.channel = channelKey;
        plan.append(change);
    }

    // Actionable rows first, so the dialog opens on what will actually happen.
    std::stable_sort(plan.begin(), plan.end(),
                     [](const PlannedChange& left, const PlannedChange& right)
                     {
                         return left.isActionable() && right.isActionable() == false;
                     });
    return plan;
}

void AvailablePanel::confirmUpdateEverything()
{
    const UpdatePlan plan = buildUpdateEverythingPlan();

    UpdatePlanDialog dialog(plan, this);
    if (dialog.exec() != QDialog::Accepted)
    {
        return;
    }

    QList<InstallRequest> requests;
    for (const PlannedChange& change : plan)
    {
        if (change.isActionable())
        {
            requests.append(change.request);
        }
    }

    if (requests.isEmpty() == false)
    {
        emit installRequested(requests, true);
    }
}

QList<SelectableComponent> AvailablePanel::selectableComponents(const QString& channelKey) const
{
    const ReleaseChannel* channel = channelFor(channelKey);
    if (channel == nullptr)
    {
        return {};
    }

    // The same grouping the tree shows, so the dialog offers exactly what the
    // channel actually publishes rather than a list written here.
    QList<AvailableRelease> visible;
    const QList<AvailableRelease>& releases = m_releasesByChannel.value(channelKey);
    for (const AvailableRelease& release : releases)
    {
        if (passesFilter(release))
        {
            visible.append(release);
        }
    }

    QList<SelectableComponent> components;
    const QList<ComponentGroup> groups = groupsIn(visible);
    for (const ComponentGroup& group : groups)
    {
        const DotnetVersion latest = latestPublished(*channel, group.kind);
        if (latest.isValid() == false)
        {
            continue;
        }

        SelectableComponent component;
        component.label = groupLabel(group);
        component.version = latest;
        // The SDK carries the runtimes with it, so it is the sensible default
        // and the runtimes are the deliberate extra.
        component.checkedByDefault = group.kind == ComponentKind::Sdk;
        if (group.kind == ComponentKind::Sdk)
        {
            component.hint = tr("Already contains both runtimes. Pick a runtime on its own "
                                "only to run applications without building them.");
        }
        component.request.kind = group.kind;
        component.request.frameworkName = group.frameworkName;
        component.request.version = latest.toString();
        component.request.channel = channelKey;
        components.append(component);
    }

    return components;
}

void AvailablePanel::askAndInstallChannel(const QString& channelKey)
{
    const QList<SelectableComponent> components = selectableComponents(channelKey);
    if (components.isEmpty())
    {
        m_status->setText(tr("No installable components were found for .NET %1.").arg(channelKey));
        return;
    }

    ComponentSelectDialog dialog(tr("Install .NET %1").arg(channelKey), components, this);
    if (dialog.exec() != QDialog::Accepted)
    {
        return;
    }

    const QList<InstallRequest> requests = dialog.selected();
    if (requests.isEmpty() == false)
    {
        // The dialog listed every component and its version, so it is the
        // confirmation.
        emit installRequested(requests, true);
    }
}

void AvailablePanel::performCurrentRowAction()
{
    const QTreeWidgetItem* item = m_tree->currentItem();
    if (item == nullptr)
    {
        return;
    }

    const int rowKind = item->data(COLUMN_NAME, ROW_KIND_ROLE).toInt();
    const QString channelKey = item->data(COLUMN_NAME, CHANNEL_KEY_ROLE).toString();

    if (rowKind == ROW_KIND_CHANNEL && installedIn(channelKey).isEmpty())
    {
        if (m_releasesByChannel.contains(channelKey) == false)
        {
            // The component list comes from the channel's releases, so it has
            // to arrive before the question can be asked.
            m_pendingInstallChannel = channelKey;
            m_status->setText(tr("Loading .NET %1...").arg(channelKey));
            m_catalog->fetchChannel(channelKey);
            return;
        }
        askAndInstallChannel(channelKey);
        return;
    }

    const QList<InstallRequest> requests = requestsForCurrentRow();
    if (requests.isEmpty() == false)
    {
        emit installRequested(requests, false);
    }
}

QString AvailablePanel::disabledReason() const
{
    const QTreeWidgetItem* item = m_tree->currentItem();
    if (item == nullptr)
    {
        return {};
    }

    const int rowKind = item->data(COLUMN_NAME, ROW_KIND_ROLE).toInt();
    const QString channelKey = item->data(COLUMN_NAME, CHANNEL_KEY_ROLE).toString();

    if (rowKind == ROW_KIND_RELEASE)
    {
        const ComponentKind kind =
            static_cast<ComponentKind>(item->data(COLUMN_NAME, COMPONENT_KIND_ROLE).toInt());
        const QString framework = item->data(COLUMN_NAME, FRAMEWORK_ROLE).toString();
        const DotnetVersion version(item->data(COLUMN_NAME, VERSION_ROLE).toString());

        const InstalledComponent* exact = installedExact(kind, framework, version);
        if (exact != nullptr && exact->isPackageManaged())
        {
            return tr("This version belongs to the %1 package. Installing over it would leave "
                      "%2 describing files it no longer controls.")
                .arg(exact->owningPackage, PackageManager::detect().displayName);
        }
        return {};
    }

    if (rowKind == ROW_KIND_GROUP)
    {
        const ComponentKind kind =
            static_cast<ComponentKind>(item->data(COLUMN_NAME, COMPONENT_KIND_ROLE).toInt());
        const QString framework = item->data(COLUMN_NAME, FRAMEWORK_ROLE).toString();
        const DotnetVersion newest = newestInstalledIn(channelKey, kind, framework);

        const InstalledComponent* current =
            newest.isValid() ? installedExact(kind, framework, newest) : nullptr;
        if (current != nullptr && current->isPackageManaged())
        {
            return tr("%1 belongs to the %2 package. Update it with %3.")
                .arg(current->displayName(), current->owningPackage,
                     PackageManager::detect().displayName);
        }
        return tr("Already up to date.");
    }

    if (rowKind != ROW_KIND_CHANNEL)
    {
        return {};
    }

    const QList<InstalledComponent> installed = installedIn(channelKey);
    bool anyOurs = false;
    for (const InstalledComponent& component : installed)
    {
        if (component.isPackageManaged() == false)
        {
            anyOurs = true;
            break;
        }
    }

    if (installed.isEmpty() == false && anyOurs == false)
    {
        return tr("Everything installed from this channel belongs to your package manager. "
                  "Update it with %1.").arg(PackageManager::detect().displayName);
    }
    return tr("Everything this app installed from this channel is already up to date.");
}

void AvailablePanel::updateButtons() const
{
    const RowAction action = actionForCurrentRow();

    switch (action)
    {
        case RowAction::Install:
            m_install->setText(tr("Install"));
            break;

        case RowAction::Reinstall:
            m_install->setText(tr("Reinstall"));
            break;

        case RowAction::Update:
            m_install->setText(tr("Update"));
            break;

        case RowAction::Downgrade:
            m_install->setText(tr("Downgrade"));
            break;

        case RowAction::None:
            m_install->setText(tr("Install"));
            break;
    }

    m_install->setEnabled(action != RowAction::None);

    m_install->setToolTip(action == RowAction::None ? disabledReason() : QString());

    m_updateAll->setEnabled(m_channels.isEmpty() == false && m_installed.isEmpty() == false);
}

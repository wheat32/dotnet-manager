#include "availablePanel.h"

#include "../appConfig.h"
#include "../core/dotnetPaths.h"
#include "../iconUtils.h"
#include "../themeManager.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTreeWidget>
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
constexpr int STATE_COLUMN_WIDTH = 110;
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

// Filter selections for the "show" combo, stored as the combo's item data.
constexpr int FILTER_ALL = 0;
constexpr int FILTER_SDK = 1;
constexpr int FILTER_RUNTIME = 2;

QString installedKeyFor(const QString& frameworkName, const QString& version)
{
    return frameworkName + QLatin1Char('|') + version;
}
} // namespace

AvailablePanel::AvailablePanel(ReleaseCatalog* catalog, QWidget* parent)
    : QWidget(parent), m_catalog(catalog)
{
    setObjectName(QStringLiteral("availablePanel"));
    buildUi();

    connect(m_catalog, &ReleaseCatalog::indexReady, this,
            [this](const QList<ReleaseChannel>& channels) {
                m_channels = channels;
                rebuildTree();
            });

    connect(m_catalog, &ReleaseCatalog::channelReady, this,
            [this](const QString& channelKey, const QList<AvailableRelease>& releases) {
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
            });

    connect(m_catalog, &ReleaseCatalog::fetchFailed, this,
            [this](const QString& context, const QString& message) {
                m_status->setText(tr("Could not load the %1: %2").arg(context, message));
            });

    connect(m_catalog, &ReleaseCatalog::busyChanged, this, [this](const bool busy) {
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
            [this] { refreshIcons(); });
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
    connect(m_kind, &QComboBox::currentIndexChanged, this, [this] { rebuildTree(); });
    filters->addWidget(m_kind);

    m_showPreview = new QCheckBox(tr("Show pre-releases"), this);
    m_showPreview->setToolTip(tr("Preview and release-candidate builds. Supported for "
                                 "evaluation only."));
    m_showPreview->setChecked(AppConfig::instance().showPrereleases());
    connect(m_showPreview, &QCheckBox::toggled, this, [this](const bool on) {
        AppConfig::instance().setShowPrereleases(on);
        rebuildTree();
    });
    filters->addWidget(m_showPreview);

    m_showDaily = new QCheckBox(tr("Show daily builds"), this);
    m_showDaily->setToolTip(tr("The newest build on a channel, published every day and not "
                               "tested as a release. There is no version number to pick from, "
                               "so each channel offers a single row."));
    m_showDaily->setChecked(AppConfig::instance().showDailyBuilds());
    connect(m_showDaily, &QCheckBox::toggled, this, [this](const bool on) {
        AppConfig::instance().setShowDailyBuilds(on);
        rebuildTree();
    });
    filters->addWidget(m_showDaily);

    m_showUnsupported = new QCheckBox(tr("Show out-of-support"), this);
    m_showUnsupported->setToolTip(tr("Channels that no longer receive security fixes."));
    m_showUnsupported->setChecked(AppConfig::instance().showUnsupported());
    connect(m_showUnsupported, &QCheckBox::toggled, this, [this](const bool on) {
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

    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, [this] { updateButtons(); });

    connect(m_tree, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem* item) {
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

    m_install = new QPushButton(tr("Install"), this);
    m_install->setObjectName(QStringLiteral("primaryButton"));
    connect(m_install, &QPushButton::clicked, this, [this] {
        const QTreeWidgetItem* item = m_tree->currentItem();
        if (item == nullptr) return;

        InstallRequest request;
        request.kind = static_cast<ComponentKind>(
            item->data(COLUMN_NAME, COMPONENT_KIND_ROLE).toInt());
        request.frameworkName = item->data(COLUMN_NAME, FRAMEWORK_ROLE).toString();
        request.version = item->data(COLUMN_NAME, VERSION_ROLE).toString();
        request.channel = item->data(COLUMN_NAME, CHANNEL_KEY_ROLE).toString();
        request.quality = item->data(COLUMN_NAME, QUALITY_ROLE).toString();
        emit installRequested(request);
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
    m_installedKeys.clear();
    for (const InstalledComponent& component : components)
    {
        m_installedKeys.insert(
            installedKeyFor(component.frameworkName, component.version.toString()));
    }
    rebuildTree();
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

    // Expansion is the user's place in the list; rebuilding must not lose it.
    QSet<QString> expanded;
    QString selectedChannel;
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i)
    {
        const QTreeWidgetItem* item = m_tree->topLevelItem(i);
        if (item->isExpanded())
        {
            expanded.insert(item->data(COLUMN_NAME, CHANNEL_KEY_ROLE).toString());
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

        if (expanded.contains(channel.channelKey))
        {
            channelItem->setExpanded(true);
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

void AvailablePanel::populateChannel(QTreeWidgetItem* channelItem, const QString& channelKey) const
{
    const ThemeManager& theme = ThemeManager::instance();
    const QSize iconSize(ROW_ICON_PIXELS, ROW_ICON_PIXELS);
    const QIcon installedIcon = IconUtils::themedIcon(
        QStringLiteral(":/assets/check-circle-fill.svg"), theme.accentColor(), iconSize);

    // Rebuilt wholesale: the filters can change what belongs here, and the
    // list is short enough that patching it in place would be more code for
    // no gain.
    const QList<QTreeWidgetItem*> old = channelItem->takeChildren();
    qDeleteAll(old);

    if (m_showDaily->isChecked())
    {
        // A daily build has no published version number - it is whatever the
        // feed's newest build happens to be - so it is offered as one row per
        // channel that installs "the latest daily on this channel".
        QTreeWidgetItem* daily = new QTreeWidgetItem(channelItem);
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

    if (m_releasesByChannel.contains(channelKey) == false)
    {
        QTreeWidgetItem* loading = new QTreeWidgetItem(channelItem);
        loading->setText(COLUMN_NAME, tr("Expand to load releases..."));
        loading->setData(COLUMN_NAME, ROW_KIND_ROLE, ROW_KIND_LOADING);
        loading->setForeground(COLUMN_NAME, theme.disabledIconColor());
        loading->setSizeHint(COLUMN_NAME, QSize(0, theme.metrics().tableRowHeight));
        return;
    }

    const QList<AvailableRelease>& releases = m_releasesByChannel.value(channelKey);
    for (const AvailableRelease& release : releases)
    {
        if (passesFilter(release) == false)
        {
            continue;
        }

        QTreeWidgetItem* row = new QTreeWidgetItem(channelItem);

        const QString label = release.kind == ComponentKind::Sdk
                                  ? tr("SDK %1").arg(release.version.toString())
                                  : tr("%1 %2").arg(
                                        DotnetPaths::frameworkDisplayName(release.frameworkName),
                                        release.version.toString());
        row->setText(COLUMN_NAME, label);
        row->setText(COLUMN_RELEASED, release.releaseDate.isValid()
                                          ? release.releaseDate.toString(Qt::ISODate)
                                          : QString());
        if (release.security)
        {
            row->setText(COLUMN_SUPPORT, tr("Security fixes"));
        }

        const bool installed = m_installedKeys.contains(
            installedKeyFor(release.kind == ComponentKind::Sdk ? QString() : release.frameworkName,
                            release.version.toString()));
        if (installed)
        {
            row->setIcon(COLUMN_STATE, installedIcon);
            row->setText(COLUMN_STATE, tr("Installed"));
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

void AvailablePanel::updateButtons() const
{
    const QTreeWidgetItem* item = m_tree->currentItem();
    const bool installable =
        item != nullptr && item->data(COLUMN_NAME, ROW_KIND_ROLE).toInt() == ROW_KIND_RELEASE;
    m_install->setEnabled(installable);
}

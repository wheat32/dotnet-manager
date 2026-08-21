#pragma once

#include "../core/installRunner.h"
#include "../core/releaseCatalog.h"

#include <QHash>
#include <QList>
#include <QSet>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

// ---------------------------------------------------------------------------
// What can be installed, from Microsoft's release metadata.
//
// The top level is a channel - .NET 10.0 and so on - carrying its support
// state, because that is the fact that decides whether a version should be
// installed at all: an out-of-support channel gets no security fixes.
// Expanding a channel fetches its release list on demand, so opening the tab
// costs one small request rather than a dozen large ones.
//
// General availability releases are always listed. Pre-releases are hidden
// behind a checkbox because most users should not be running one, and daily
// builds behind another because they have no version number to list - the
// only way to name one is "the newest build on this channel right now", so
// they appear as a single row per channel.
// ---------------------------------------------------------------------------
class AvailablePanel : public QWidget
{
    Q_OBJECT

public:
    explicit AvailablePanel(ReleaseCatalog* catalog, QWidget* parent = nullptr);

    void refresh(bool forceRefresh = false);
    // Versions already on disk are marked as installed, so the tree has to be
    // told when that set changes.
    void setInstalledVersions(const QList<InstalledComponent>& components);

signals:
    void installRequested(const InstallRequest& request);

private:
    void buildUi();
    void rebuildTree() const;
    void populateChannel(QTreeWidgetItem* channelItem, const QString& channelKey) const;
    void updateButtons() const;
    void refreshIcons() const;

    [[nodiscard]] bool passesFilter(const AvailableRelease& release) const;
    [[nodiscard]] static QString channelSummary(const ReleaseChannel& channel);

    ReleaseCatalog* m_catalog = nullptr;

    QTreeWidget* m_tree = nullptr;
    QCheckBox* m_showPreview = nullptr;
    QCheckBox* m_showDaily = nullptr;
    QCheckBox* m_showUnsupported = nullptr;
    QComboBox* m_kind = nullptr;
    QPushButton* m_install = nullptr;
    QLabel* m_status = nullptr;

    QList<ReleaseChannel> m_channels;
    QHash<QString, QList<AvailableRelease>> m_releasesByChannel;
    // Version strings already installed, keyed by "<framework>|<version>"
    // with an empty framework standing for the SDK.
    QSet<QString> m_installedKeys;
};

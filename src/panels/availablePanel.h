#pragma once

#include "../core/installRunner.h"
#include "../core/releaseCatalog.h"
#include "../core/updatePlan.h"
#include "../dialogs/componentSelectDialog.h"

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
    // The whole list, not just version strings: the status column and the
    // action button both need each component's kind, framework and owning
    // package.
    void setInstalledVersions(const QList<InstalledComponent>& components);

signals:
    // A batch: "Update everything" is one user action covering several
    // installs. The main window runs them one at a time. `preconfirmed` is
    // true when a dialog has already shown the user every version involved.
    void installRequested(const QList<InstallRequest>& requests, bool preconfirmed);

private:
    // What clicking the action button would do to the selected row, which is
    // also what the button is labeled.
    enum class RowAction
    {
        None,
        Install,
        Reinstall,
        Update,
        Downgrade
    };

    // One component kind within a channel: the SDK, or one shared framework.
    struct ComponentGroup
    {
        ComponentKind kind = ComponentKind::Sdk;
        // Empty for the SDK.
        QString frameworkName;

        bool operator==(const ComponentGroup& other) const
        {
            return kind == other.kind && frameworkName == other.frameworkName;
        }
    };

    void buildUi();
    void rebuildTree() const;
    void populateChannel(QTreeWidgetItem* channelItem, const QString& channelKey) const;
    // Adds one component-kind group under a channel, with its versions
    // beneath it. `releases` is already filtered.
    void populateGroup(QTreeWidgetItem* channelItem, const QString& channelKey,
                       const ComponentGroup& group,
                       const QList<AvailableRelease>& releases) const;
    // The kinds present in `releases`, in display order: SDK, then runtimes.
    // Only kinds with at least one visible version, so the caller must pass
    // the filtered list.
    [[nodiscard]] static QList<ComponentGroup> groupsIn(const QList<AvailableRelease>& releases);
    [[nodiscard]] QString groupLabel(const ComponentGroup& group) const;
    [[nodiscard]] QString groupStatus(const QString& channelKey,
                                      const ComponentGroup& group) const;
    void updateButtons() const;
    void refreshIcons() const;

    [[nodiscard]] bool passesFilter(const AvailableRelease& release) const;
    [[nodiscard]] static QString channelSummary(const ReleaseChannel& channel);

    // -- install state -----------------------------------------------------
    // Comparisons are always within one channel. .NET installs side by side,
    // so having 10.0 installed says nothing about whether an 8.0 build would
    // be an update or a downgrade - only the 8.0 versions on disk do.
    [[nodiscard]] const InstalledComponent* installedExact(ComponentKind kind,
                                                           const QString& frameworkName,
                                                           const DotnetVersion& version) const;
    [[nodiscard]] DotnetVersion newestInstalledIn(const QString& channelKey, ComponentKind kind,
                                                  const QString& frameworkName) const;
    [[nodiscard]] QList<InstalledComponent> installedIn(const QString& channelKey) const;
    [[nodiscard]] const ReleaseChannel* channelFor(const QString& channelKey) const;
    // The newest published version of this kind in this channel, from the
    // index - so it is known without having fetched the channel's release
    // list.
    [[nodiscard]] DotnetVersion latestPublished(const ReleaseChannel& channel,
                                                ComponentKind kind) const;

    // Status column text for a channel row and for a release row.
    [[nodiscard]] QString channelStatus(const ReleaseChannel& channel) const;
    [[nodiscard]] QString releaseStatus(const AvailableRelease& release) const;

    [[nodiscard]] RowAction actionForCurrentRow() const;
    // Why the action button is greyed out, for its tooltip.
    [[nodiscard]] QString disabledReason() const;
    [[nodiscard]] QList<InstallRequest> requestsForCurrentRow() const;
    // Runs the action the button names. Not const: installing a whole channel
    // asks which components to take, and that needs the channel's release
    // list, which may still have to be fetched.
    void performCurrentRowAction();
    // The components a channel can install, derived from its release list.
    [[nodiscard]] QList<SelectableComponent> selectableComponents(const QString& channelKey) const;
    void askAndInstallChannel(const QString& channelKey);
    // Every installed component that a newer build exists for, plus the ones
    // that cannot be touched and why.
    [[nodiscard]] UpdatePlan buildUpdateEverythingPlan() const;
    void confirmUpdateEverything();

    ReleaseCatalog* m_catalog = nullptr;

    QTreeWidget* m_tree = nullptr;
    QCheckBox* m_showPreview = nullptr;
    QCheckBox* m_showDaily = nullptr;
    QCheckBox* m_showUnsupported = nullptr;
    QComboBox* m_kind = nullptr;
    QPushButton* m_install = nullptr;
    QPushButton* m_updateAll = nullptr;
    QLabel* m_status = nullptr;

    QList<ReleaseChannel> m_channels;
    QHash<QString, QList<AvailableRelease>> m_releasesByChannel;
    QList<InstalledComponent> m_installed;
    // Set when a channel install is waiting on its release list to arrive.
    QString m_pendingInstallChannel;
};

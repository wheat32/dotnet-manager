#pragma once

#include "dotnetVersion.h"
#include "installedCatalog.h"

#include <QDate>
#include <QList>
#include <QObject>
#include <QString>

class QNetworkAccessManager;
class QNetworkReply;

// Where a release sits in its support lifecycle, as published by Microsoft.
enum class SupportPhase
{
    Unknown,
    Preview,
    GoLive,
    Active,
    Maintenance,
    Eol
};

// LTS releases get three years of support; STS gets eighteen months.
enum class ReleaseType
{
    Unknown,
    Lts,
    Sts
};

// One major.minor line of .NET, e.g. 10.0.
struct ReleaseChannel
{
    QString channelKey;
    QString productName;
    DotnetVersion latestRelease;
    DotnetVersion latestSdk;
    DotnetVersion latestRuntime;
    QDate latestReleaseDate;
    // Null when the date has not been announced, which is normal for a
    // channel still in preview.
    QDate eolDate;
    SupportPhase supportPhase = SupportPhase::Unknown;
    ReleaseType releaseType = ReleaseType::Unknown;
    // True when the most recent release in this channel carried security
    // fixes, i.e. anything older should be updated.
    bool security = false;
    QString releasesUrl;

    [[nodiscard]] bool isSupported() const { return supportPhase != SupportPhase::Eol; }
    [[nodiscard]] bool isPreview() const { return supportPhase == SupportPhase::Preview; }
};

// One installable SDK or runtime version.
struct AvailableRelease
{
    QString channelKey;
    ComponentKind kind = ComponentKind::Sdk;
    // Empty for an SDK.
    QString frameworkName;
    DotnetVersion version;
    QDate releaseDate;
    bool security = false;
    QString releaseNotesUrl;
};

QString supportPhaseLabel(SupportPhase phase);
QString releaseTypeLabel(ReleaseType type);

// ---------------------------------------------------------------------------
// ReleaseCatalog - the list of what can be installed, from Microsoft's release
// metadata feed.
//
// Two levels: an index of channels (cheap, one request, tells you which lines
// exist and which are still supported) and a per-channel release list
// (larger, fetched only when the user expands that channel).
//
// Responses are cached on disk under the user's cache directory so reopening
// the app is instant and offline. Nothing here is required for the app to
// function: a failed fetch leaves the installed and workload views working.
// ---------------------------------------------------------------------------
class ReleaseCatalog : public QObject
{
    Q_OBJECT

public:
    explicit ReleaseCatalog(QObject* parent = nullptr);

    void fetchIndex(bool forceRefresh = false);
    void fetchChannel(const QString& channelKey, bool forceRefresh = false);

    [[nodiscard]] bool isBusy() const { return m_pending > 0; }

signals:
    void indexReady(const QList<ReleaseChannel>& channels);
    void channelReady(const QString& channelKey, const QList<AvailableRelease>& releases);
    // Reported once per failed request; the corresponding ready() signal does
    // not fire.
    void fetchFailed(const QString& context, const QString& message);
    void busyChanged(bool busy);

private:
    // Reads a cached body if one exists and is younger than the lifetime
    // above. Returns an empty array otherwise.
    [[nodiscard]] static QByteArray readCache(const QString& fileName);
    static void writeCache(const QString& fileName, const QByteArray& body);

    void request(const QString& url, const QString& cacheFileName, const QString& context,
                 bool forceRefresh, const std::function<void(const QByteArray&)>& onBody);
    void setPending(int delta);

    QNetworkAccessManager* m_network = nullptr;
    int m_pending = 0;
};

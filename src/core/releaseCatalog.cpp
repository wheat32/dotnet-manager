#include "releaseCatalog.h"

#include "../appConfig.h"
#include "../debug.h"
#include "dotnetPaths.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStandardPaths>

namespace
{
// The channel index. Microsoft moved this off the old blob-storage host, and
// this is the documented location.
constexpr const char* RELEASES_INDEX_URL =
    "https://builds.dotnet.microsoft.com/dotnet/release-metadata/releases-index.json";

constexpr const char* INDEX_CACHE_FILE = "releases-index.json";

constexpr int REQUEST_TIMEOUT_MS = 20000;

constexpr qint64 SECONDS_PER_HOUR = 60 * 60;

QString cacheDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation)
           + QStringLiteral("/dotnet-manager");
}

SupportPhase parseSupportPhase(const QString& text)
{
    if (text == QLatin1String("preview"))     return SupportPhase::Preview;
    if (text == QLatin1String("go-live"))     return SupportPhase::GoLive;
    if (text == QLatin1String("active"))      return SupportPhase::Active;
    if (text == QLatin1String("maintenance")) return SupportPhase::Maintenance;
    if (text == QLatin1String("eol"))         return SupportPhase::Eol;
    return SupportPhase::Unknown;
}

ReleaseType parseReleaseType(const QString& text)
{
    if (text == QLatin1String("lts")) return ReleaseType::Lts;
    if (text == QLatin1String("sts")) return ReleaseType::Sts;
    return ReleaseType::Unknown;
}

QDate parseDate(const QString& text)
{
    return QDate::fromString(text, Qt::ISODate);
}

// A channel's releases.json lists every patch it has ever shipped; each entry
// can carry several SDKs (one per feature band) sharing one runtime.
QList<AvailableRelease> parseChannelReleases(const QByteArray& body, const QString& channelKey)
{
    QList<AvailableRelease> releases;

    const QJsonObject root = QJsonDocument::fromJson(body).object();
    const QJsonArray entries = root.value(QStringLiteral("releases")).toArray();

    for (const QJsonValue& entryValue : entries)
    {
        const QJsonObject entry = entryValue.toObject();
        const QDate date = parseDate(entry.value(QStringLiteral("release-date")).toString());
        const bool security = entry.value(QStringLiteral("security")).toBool(false);
        const QString notes = entry.value(QStringLiteral("release-notes")).toString();

        // "sdks" is the complete list; "sdk" repeats whichever of them is
        // newest. Older channels only have the singular form.
        QJsonArray sdkArray = entry.value(QStringLiteral("sdks")).toArray();
        if (sdkArray.isEmpty())
        {
            const QJsonObject single = entry.value(QStringLiteral("sdk")).toObject();
            if (single.isEmpty() == false)
            {
                sdkArray.append(single);
            }
        }

        for (const QJsonValue& sdkValue : std::as_const(sdkArray))
        {
            const DotnetVersion version(
                sdkValue.toObject().value(QStringLiteral("version")).toString());
            if (version.isValid() == false)
            {
                continue;
            }

            AvailableRelease release;
            release.channelKey      = channelKey;
            release.kind            = ComponentKind::Sdk;
            release.version         = version;
            release.releaseDate     = date;
            release.security        = security;
            release.releaseNotesUrl = notes;
            releases.append(release);
        }

        const struct
        {
            const char* jsonKey;
            const char* framework;
        } runtimeSources[] = {
            {"runtime", "Microsoft.NETCore.App"},
            {"aspnetcore-runtime", "Microsoft.AspNetCore.App"},
        };

        for (const auto& source : runtimeSources)
        {
            const QJsonObject object = entry.value(QLatin1String(source.jsonKey)).toObject();
            const DotnetVersion version(object.value(QStringLiteral("version")).toString());
            if (version.isValid() == false)
            {
                continue;
            }

            AvailableRelease release;
            release.channelKey      = channelKey;
            release.kind            = ComponentKind::Runtime;
            release.frameworkName   = QString::fromLatin1(source.framework);
            release.version         = version;
            release.releaseDate     = date;
            release.security        = security;
            release.releaseNotesUrl = notes;
            releases.append(release);
        }
    }

    std::sort(releases.begin(), releases.end(),
              [](const AvailableRelease& left, const AvailableRelease& right)
              {
                  if (left.kind != right.kind) return left.kind == ComponentKind::Sdk;
                  if (left.frameworkName != right.frameworkName)
                  {
                      return left.frameworkName < right.frameworkName;
                  }
                  return left.version > right.version;
              });

    return releases;
}
} // namespace

QString supportPhaseLabel(const SupportPhase phase)
{
    switch (phase)
    {
        case SupportPhase::Preview:
            return QCoreApplication::translate("SupportPhase", "Preview");

        case SupportPhase::GoLive:
            return QCoreApplication::translate("SupportPhase", "Go-live");

        case SupportPhase::Active:
            return QCoreApplication::translate("SupportPhase", "Active");

        case SupportPhase::Maintenance:
            return QCoreApplication::translate("SupportPhase", "Maintenance");

        case SupportPhase::Eol:
            return QCoreApplication::translate("SupportPhase", "Out of support");

        case SupportPhase::Unknown:
            break;
    }
    return QCoreApplication::translate("SupportPhase", "Unknown");
}

QString releaseTypeLabel(const ReleaseType type)
{
    switch (type)
    {
        case ReleaseType::Lts:
            return QCoreApplication::translate("ReleaseType", "LTS");

        case ReleaseType::Sts:
            return QCoreApplication::translate("ReleaseType", "STS");

        case ReleaseType::Unknown:
            break;
    }
    return {};
}

ReleaseCatalog::ReleaseCatalog(QObject* parent)
    : QObject(parent), m_network(new QNetworkAccessManager(this))
{
}

QByteArray ReleaseCatalog::readCache(const QString& fileName)
{
    const QString path = cacheDir() + QLatin1Char('/') + fileName;

    const QFileInfo info(path);
    if (info.exists() == false)
    {
        return {};
    }
    const int lifetimeHours = AppConfig::instance().catalogCacheHours();
    if (lifetimeHours <= 0
        || info.lastModified().secsTo(QDateTime::currentDateTime())
               > static_cast<qint64>(lifetimeHours) * SECONDS_PER_HOUR)
    {
        return {};
    }

    QFile file(path);
    if (file.open(QIODevice::ReadOnly) == false)
    {
        return {};
    }
    return file.readAll();
}

void ReleaseCatalog::writeCache(const QString& fileName, const QByteArray& body)
{
    const QDir dir;
    if (dir.mkpath(cacheDir()) == false)
    {
        return;
    }

    QFile file(cacheDir() + QLatin1Char('/') + fileName);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate) == false)
    {
        return;
    }
    file.write(body);
}

void ReleaseCatalog::setPending(const int delta)
{
    const bool wasBusy = isBusy();
    m_pending = qMax(0, m_pending + delta);
    if (wasBusy != isBusy())
    {
        emit busyChanged(isBusy());
    }
}

void ReleaseCatalog::request(const QString& url, const QString& cacheFileName,
                             const QString& context, const bool forceRefresh,
                             const std::function<void(const QByteArray&)>& onBody)
{
    if (forceRefresh == false)
    {
        const QByteArray cached = readCache(cacheFileName);
        if (cached.isEmpty() == false)
        {
            DBG_NET(QStringLiteral("Cache hit: ") + cacheFileName);
            onBody(cached);
            return;
        }
    }

    QNetworkRequest networkRequest{QUrl(url)};
    networkRequest.setTransferTimeout(REQUEST_TIMEOUT_MS);
    networkRequest.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                                QNetworkRequest::NoLessSafeRedirectPolicy);
    networkRequest.setHeader(QNetworkRequest::UserAgentHeader,
                             QCoreApplication::applicationName() + QLatin1Char('/')
                                 + QCoreApplication::applicationVersion());

    DBG_NET(QStringLiteral("GET ") + url);
    setPending(1);

    QNetworkReply* reply = m_network->get(networkRequest);
    connect(reply, &QNetworkReply::finished, this, [this, reply, cacheFileName, context, onBody]
    {
        reply->deleteLater();
        setPending(-1);

        if (reply->error() != QNetworkReply::NoError)
        {
            DBG_NET(QStringLiteral("Request failed: ") + reply->errorString());

            // A stale cache beats nothing at all when the network is down, so
            // it is served rather than reporting an empty catalog.
            QFile stale(cacheDir() + QLatin1Char('/') + cacheFileName);
            if (stale.open(QIODevice::ReadOnly))
            {
                const QByteArray body = stale.readAll();
                if (body.isEmpty() == false)
                {
                    DBG_NET(QStringLiteral("Serving stale cache for ") + cacheFileName);
                    onBody(body);
                    return;
                }
            }

            emit fetchFailed(context, reply->errorString());
            return;
        }

        const QByteArray body = reply->readAll();
        writeCache(cacheFileName, body);
        onBody(body);
    });
}

void ReleaseCatalog::fetchIndex(const bool forceRefresh)
{
    request(QString::fromLatin1(RELEASES_INDEX_URL), QString::fromLatin1(INDEX_CACHE_FILE),
            tr("release index"), forceRefresh, [this](const QByteArray& body)
            {
                QList<ReleaseChannel> channels;

                const QJsonObject root = QJsonDocument::fromJson(body).object();
                const QJsonArray entries = root.value(QStringLiteral("releases-index")).toArray();

                for (const QJsonValue& value : entries)
                {
                    const QJsonObject object = value.toObject();

                    ReleaseChannel channel;
                    channel.channelKey = object.value(QStringLiteral("channel-version")).toString();
                    channel.productName = object.value(QStringLiteral("product")).toString();
                    channel.latestRelease =
                        DotnetVersion(object.value(QStringLiteral("latest-release")).toString());
                    channel.latestSdk =
                        DotnetVersion(object.value(QStringLiteral("latest-sdk")).toString());
                    channel.latestRuntime =
                        DotnetVersion(object.value(QStringLiteral("latest-runtime")).toString());
                    channel.latestReleaseDate =
                        parseDate(object.value(QStringLiteral("latest-release-date")).toString());
                    channel.eolDate =
                        parseDate(object.value(QStringLiteral("eol-date")).toString());
                    channel.supportPhase = parseSupportPhase(
                        object.value(QStringLiteral("support-phase")).toString());
                    channel.releaseType = parseReleaseType(
                        object.value(QStringLiteral("release-type")).toString());
                    channel.security = object.value(QStringLiteral("security")).toBool(false);
                    channel.releasesUrl = object.value(QStringLiteral("releases.json")).toString();

                    if (channel.channelKey.isEmpty())
                    {
                        continue;
                    }
                    channels.append(channel);
                }

                std::sort(channels.begin(), channels.end(),
                          [](const ReleaseChannel& left, const ReleaseChannel& right)
                          {
                              return DotnetVersion(left.channelKey)
                                     > DotnetVersion(right.channelKey);
                          });

                DBG_NET(QStringLiteral("Release index: %1 channel(s)")
                            .arg(QString::number(channels.size())));
                emit indexReady(channels);
            });
}

void ReleaseCatalog::fetchChannel(const QString& channelKey, const bool forceRefresh)
{
    // Derived from the channel key rather than taken from the index entry, so
    // a channel can be refreshed without the index being loaded first.
    const QString url = QStringLiteral("https://builds.dotnet.microsoft.com/dotnet/"
                                       "release-metadata/%1/releases.json")
                            .arg(channelKey);
    const QString cacheFile = QStringLiteral("releases-%1.json").arg(channelKey);

    request(url, cacheFile, tr("release list for .NET %1").arg(channelKey), forceRefresh,
            [this, channelKey](const QByteArray& body)
            {
                const QList<AvailableRelease> releases = parseChannelReleases(body, channelKey);
                DBG_NET(QStringLiteral("Channel %1: %2 release entries")
                            .arg(channelKey, QString::number(releases.size())));
                emit channelReady(channelKey, releases);
            });
}

#include "defaultSdk.h"

#include "../debug.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

namespace
{
constexpr const char* GLOBAL_JSON = "global.json";
constexpr const char* SDK_KEY = "sdk";
constexpr const char* VERSION_KEY = "version";
constexpr const char* ROLL_FORWARD_KEY = "rollForward";

QJsonObject readJson(const QString& path, QString* parseError)
{
    QFile file(path);
    if (file.open(QIODevice::ReadOnly) == false)
    {
        return {};
    }

    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError)
    {
        // global.json officially allows comments, which QJsonDocument rejects.
        // Say so rather than silently overwriting someone's file.
        if (parseError != nullptr)
        {
            *parseError = error.errorString();
        }
        return {};
    }

    return document.object();
}

// The file lives in the user's own home directory, so a write that fails is a
// genuine problem - a root-owned global.json left behind by running something
// as root, most likely - and not something to escalate privileges over. Say
// what happened and let the user fix it.
QString writeFailureHint(const QString& path)
{
    const QFileInfo info(path);
    if (info.exists() && info.isWritable() == false)
    {
        return QCoreApplication::translate(
                   "DefaultSdk", "%1 exists but is not writable by you. Check its ownership.")
            .arg(path);
    }
    return QCoreApplication::translate("DefaultSdk", "Could not write %1.").arg(path);
}

bool writeJson(const QString& path, const QJsonObject& document, QString* error)
{
    QFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text) == false)
    {
        if (error != nullptr)
        {
            *error = writeFailureHint(path);
        }
        return false;
    }

    file.write(QJsonDocument(document).toJson(QJsonDocument::Indented));
    return true;
}
} // namespace

namespace DefaultSdk
{
QString filePath()
{
    return QDir::cleanPath(QDir::homePath() + QLatin1Char('/')
                           + QString::fromLatin1(GLOBAL_JSON));
}

QStringList rollForwardPolicies()
{
    // Straight from the global.json schema, ordered from the narrowest match
    // to the widest so the list reads as a scale rather than an alphabet.
    return {QStringLiteral("disable"),      QStringLiteral("patch"),
            QStringLiteral("latestPatch"),  QStringLiteral("feature"),
            QStringLiteral("latestFeature"), QStringLiteral("minor"),
            QStringLiteral("latestMinor"),  QStringLiteral("major"),
            QStringLiteral("latestMajor")};
}

QString rollForwardLabel(const QString& policy)
{
    // The two families differ in a way the names do not make obvious: the
    // plain ones try the exact version first and only move if it is missing,
    // while the "latest" ones always take the newest match.
    if (policy == QLatin1String("disable"))
    {
        return QCoreApplication::translate("DefaultSdk", "Use that exact version only");
    }
    if (policy == QLatin1String("patch"))
    {
        return QCoreApplication::translate("DefaultSdk",
                                           "That version, or its newest patch");
    }
    if (policy == QLatin1String("latestPatch"))
    {
        return QCoreApplication::translate("DefaultSdk",
                                           "Newest patch of the same feature band");
    }
    if (policy == QLatin1String("feature"))
    {
        return QCoreApplication::translate("DefaultSdk",
                                           "That version, then the next feature band");
    }
    if (policy == QLatin1String("latestFeature"))
    {
        return QCoreApplication::translate("DefaultSdk",
                                           "Newest feature band of the same minor version");
    }
    if (policy == QLatin1String("minor"))
    {
        return QCoreApplication::translate("DefaultSdk",
                                           "That version, then the next minor version");
    }
    if (policy == QLatin1String("latestMinor"))
    {
        return QCoreApplication::translate("DefaultSdk",
                                           "Newest minor version of the same major version");
    }
    if (policy == QLatin1String("major"))
    {
        return QCoreApplication::translate("DefaultSdk",
                                           "That version, then the next major version");
    }
    if (policy == QLatin1String("latestMajor"))
    {
        return QCoreApplication::translate("DefaultSdk", "Newest installed SDK");
    }
    return policy;
}

QString rollForwardDescription(const QString& policy)
{
    if (policy == QLatin1String("disable"))
    {
        return QCoreApplication::translate(
            "DefaultSdk", "Does not roll forward. An exact match is required, so dotnet fails "
                          "once this version is gone.");
    }
    if (policy == QLatin1String("patch"))
    {
        return QCoreApplication::translate(
            "DefaultSdk", "Uses the specified version. If it is not found, rolls forward to the "
                          "latest patch level. If that is not found, fails. This is the legacy "
                          "behavior from earlier SDKs.");
    }
    if (policy == QLatin1String("latestPatch"))
    {
        return QCoreApplication::translate(
            "DefaultSdk", "Uses the latest installed patch level matching the requested major, "
                          "minor and feature band, at or above the specified version. If not "
                          "found, fails.");
    }
    if (policy == QLatin1String("latestFeature"))
    {
        return QCoreApplication::translate(
            "DefaultSdk", "Uses the highest installed feature band and patch level matching the "
                          "requested major and minor, at or above the specified version. If not "
                          "found, fails.");
    }
    if (policy == QLatin1String("latestMinor"))
    {
        return QCoreApplication::translate(
            "DefaultSdk", "Uses the highest installed minor version, feature band and patch "
                          "level matching the requested major, at or above the specified "
                          "version. If not found, fails.");
    }
    if (policy == QLatin1String("latestMajor"))
    {
        return QCoreApplication::translate(
            "DefaultSdk", "Uses the highest installed SDK at or above the specified version. If "
                          "not found, fails.");
    }
    // feature, minor and major share one escalating rule; only how far they
    // are willing to climb differs.
    const QString scope = policy == QLatin1String("feature")
                              ? QCoreApplication::translate("DefaultSdk", "feature band")
                              : (policy == QLatin1String("minor")
                                     ? QCoreApplication::translate("DefaultSdk", "minor version")
                                     : QCoreApplication::translate("DefaultSdk",
                                                                   "major version"));
    return QCoreApplication::translate(
               "DefaultSdk", "Uses the latest patch level for the specified version. If it is "
                             "not found, climbs to the next higher %1 and uses the latest patch "
                             "level there. If that is not found, fails.")
        .arg(scope);
}

QString rollForwardDocsUrl()
{
    return QStringLiteral("https://learn.microsoft.com/dotnet/core/tools/global-json#rollforward");
}

QString defaultRollForwardPolicy() { return QStringLiteral("latestPatch"); }

DefaultPin read()
{
    DefaultPin pin;

    const QString path = filePath();
    if (QFile::exists(path) == false)
    {
        return pin;
    }
    pin.present = true;

    const QJsonObject root = readJson(path, &pin.parseError);
    const QJsonObject sdk  = root.value(QLatin1String(SDK_KEY)).toObject();

    pin.version     = DotnetVersion(sdk.value(QLatin1String(VERSION_KEY)).toString());
    pin.rollForward = sdk.value(QLatin1String(ROLL_FORWARD_KEY)).toString();
    return pin;
}

bool pin(const DotnetVersion& version, const QString& rollForward, QString* error)
{
    if (version.isValid() == false)
    {
        if (error != nullptr)
        {
            *error = QCoreApplication::translate("DefaultSdk", "No version to pin.");
        }
        return false;
    }

    const QString path = filePath();

    QString parseError;
    QJsonObject root = readJson(path, &parseError);
    if (parseError.isEmpty() == false)
    {
        if (error != nullptr)
        {
            *error = QCoreApplication::translate(
                         "DefaultSdk", "%1 could not be parsed and was left alone: %2")
                         .arg(path, parseError);
        }
        return false;
    }

    // Merge rather than replace: msbuild-sdks, test.runner and anything else
    // in the file belongs to whoever put it there.
    QJsonObject sdk = root.value(QLatin1String(SDK_KEY)).toObject();
    sdk[QLatin1String(VERSION_KEY)] = version.toString();
    sdk[QLatin1String(ROLL_FORWARD_KEY)] = rollForward;
    root[QLatin1String(SDK_KEY)] = sdk;

    if (writeJson(path, root, error) == false)
    {
        return false;
    }

    DBG_APP(QStringLiteral("Default SDK pinned to %1 (rollForward=%2) in %3")
                .arg(version.toString(), rollForward, path));
    return true;
}

bool clear(QString* error)
{
    const QString path = filePath();
    if (QFile::exists(path) == false)
    {
        return true;
    }

    QString parseError;
    QJsonObject root = readJson(path, &parseError);
    if (parseError.isEmpty() == false)
    {
        if (error != nullptr)
        {
            *error = QCoreApplication::translate(
                         "DefaultSdk", "%1 could not be parsed and was left alone: %2")
                         .arg(path, parseError);
        }
        return false;
    }

    QJsonObject sdk = root.value(QLatin1String(SDK_KEY)).toObject();
    sdk.remove(QLatin1String(VERSION_KEY));
    sdk.remove(QLatin1String(ROLL_FORWARD_KEY));

    if (sdk.isEmpty())
    {
        root.remove(QLatin1String(SDK_KEY));
    }
    else
    {
        root[QLatin1String(SDK_KEY)] = sdk;
    }

    // A file holding nothing but an empty object would still be found by the
    // resolver and is just clutter, so it goes.
    if (root.isEmpty())
    {
        if (QFile::remove(path) == false)
        {
            if (error != nullptr)
            {
                *error = QCoreApplication::translate("DefaultSdk", "Could not remove %1.")
                             .arg(path);
            }
            return false;
        }
        DBG_APP(QStringLiteral("Default SDK pin removed: ") + path);
        return true;
    }

    if (writeJson(path, root, error) == false)
    {
        return false;
    }

    DBG_APP(QStringLiteral("Default SDK pin cleared in ") + path);
    return true;
}
} // namespace DefaultSdk

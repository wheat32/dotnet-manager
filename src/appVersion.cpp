#include "appVersion.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>

namespace
{
const QJsonObject& versionObject()
{
    static const QJsonObject object = []
    {
        QFile file(QStringLiteral(":/version.json"));
        if (file.open(QIODevice::ReadOnly) == false)
        {
            return QJsonObject{};
        }
        return QJsonDocument::fromJson(file.readAll()).object();
    }();
    return object;
}
} // namespace

namespace AppVersion
{
QString version()
{
    return versionObject().value(QStringLiteral("app_version")).toString(QStringLiteral("0.0.0"));
}

bool isPrerelease()
{
    return versionObject().value(QStringLiteral("prerelease")).toBool(false);
}

QString displayVersion()
{
    return isPrerelease() ? QObject::tr("%1 (pre-release)").arg(version()) : version();
}
} // namespace AppVersion

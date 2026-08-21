#include "dotnetPaths.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QSysInfo>

#include "../appConfig.h"
#include "elevation.h"

#include <unistd.h>

namespace
{
constexpr const char* DEFAULT_INSTALL_ROOT = "/usr/share/dotnet";

constexpr const char* NETCORE_APP    = "Microsoft.NETCore.App";
constexpr const char* ASPNETCORE_APP = "Microsoft.AspNetCore.App";
} // namespace

namespace DotnetPaths
{
QString defaultInstallRoot() { return QString::fromLatin1(DEFAULT_INSTALL_ROOT); }

QString installRoot()
{
    // An explicit choice in Settings beats the environment: the user made it
    // in this app, about this app.
    const QString configured = AppConfig::instance().installRoot();
    if (configured.isEmpty() == false)
    {
        return QDir::cleanPath(configured);
    }

    const QString environmentOverride = qEnvironmentVariable("DOTNET_ROOT");
    if (environmentOverride.isEmpty() == false)
    {
        return QDir::cleanPath(environmentOverride);
    }

    return defaultInstallRoot();
}

QString sdkDir() { return installRoot() + QStringLiteral("/sdk"); }

QString sharedFrameworkDir(const QString& frameworkName)
{
    return installRoot() + QStringLiteral("/shared/") + frameworkName;
}

QString muxerPath() { return installRoot() + QStringLiteral("/dotnet"); }

QString resolveDotnetExecutable()
{
    // Inside a sandbox the interesting dotnet is the host's, and nothing in
    // the sandbox filesystem can confirm it exists. The bare name is right:
    // flatpak-spawn hands it to the host's PATH.
    if (Elevation::insideFlatpak())
    {
        return QStringLiteral("dotnet");
    }

    const QFileInfo bundled(muxerPath());
    if (bundled.isExecutable())
    {
        return bundled.absoluteFilePath();
    }
    return QStandardPaths::findExecutable(QStringLiteral("dotnet"));
}

bool installRootNeedsElevation()
{
    if (geteuid() == 0)
    {
        return false;
    }

    // An existing root that happens to be user-writable (a DOTNET_ROOT under
    // $HOME, say) needs no elevation. When it does not exist yet, the parent
    // decides, because that is where the directory has to be created.
    const QString root = installRoot();
    const QFileInfo info(root);
    if (info.exists())
    {
        return info.isWritable() == false;
    }

    const QFileInfo parent(QFileInfo(root).absolutePath());
    return parent.isWritable() == false;
}

QString currentArchitecture()
{
    const QString abi = QSysInfo::currentCpuArchitecture();

    if (abi == QStringLiteral("x86_64"))
    {
        return QStringLiteral("x64");
    }
    if (abi == QStringLiteral("arm64"))
    {
        return QStringLiteral("arm64");
    }
    if (abi == QStringLiteral("arm"))
    {
        return QStringLiteral("arm");
    }
    if (abi == QStringLiteral("i386"))
    {
        return QStringLiteral("x86");
    }
    if (abi == QStringLiteral("s390x"))
    {
        return QStringLiteral("s390x");
    }
    if (abi == QStringLiteral("ppc64"))
    {
        return QStringLiteral("ppc64le");
    }

    // Unknown architectures are passed straight through: dotnet-install.sh
    // will reject it with a clearer message than anything invented here.
    return abi;
}

QStringList knownFrameworks()
{
    return {QString::fromLatin1(NETCORE_APP), QString::fromLatin1(ASPNETCORE_APP)};
}

QString frameworkDisplayName(const QString& frameworkName)
{
    if (frameworkName == QLatin1String(NETCORE_APP))
    {
        return QCoreApplication::translate("DotnetPaths", ".NET Runtime");
    }
    if (frameworkName == QLatin1String(ASPNETCORE_APP))
    {
        return QCoreApplication::translate("DotnetPaths", "ASP.NET Core Runtime");
    }
    return frameworkName;
}

QString frameworkInstallKey(const QString& frameworkName)
{
    if (frameworkName == QLatin1String(NETCORE_APP))
    {
        return QStringLiteral("dotnet");
    }
    if (frameworkName == QLatin1String(ASPNETCORE_APP))
    {
        return QStringLiteral("aspnetcore");
    }
    return {};
}
} // namespace DotnetPaths

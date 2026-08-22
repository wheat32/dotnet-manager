#include "installedCatalog.h"

#include "../debug.h"
#include "commandRunner.h"
#include "dotnetPaths.h"
#include "elevation.h"
#include "packageManager.h"

#include <QCoreApplication>
#include <QDir>
#include <QHash>

namespace
{
// `dotnet --version` has to start the host, which reads the SDK directory and
// resolves global.json. Slow disks make this take a moment; past this
// something is wrong.
constexpr int VERSION_QUERY_TIMEOUT_MS = 10000;

void collectVersionDirs(const QString& parentDir, const ComponentKind kind,
                        const QString& frameworkName, QList<InstalledComponent>& out)
{
    const QDir dir(parentDir);
    if (dir.exists() == false)
    {
        return;
    }

    const QStringList entries = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString& entry : entries)
    {
        const DotnetVersion version(entry);
        if (version.isValid() == false)
        {
            // NuGetFallbackFolder and similar siblings live here too.
            continue;
        }

        InstalledComponent component;
        component.kind          = kind;
        component.frameworkName = frameworkName;
        component.version       = version;
        component.path          = dir.absoluteFilePath(entry);
        out.append(component);
    }
}
} // namespace

QString InstalledComponent::displayName() const
{
    if (kind == ComponentKind::Sdk)
    {
        return QCoreApplication::translate("InstalledComponent", ".NET SDK %1")
            .arg(version.toString());
    }
    return QCoreApplication::translate("InstalledComponent", "%1 %2")
        .arg(DotnetPaths::frameworkDisplayName(frameworkName), version.toString());
}

namespace InstalledCatalog
{
QList<InstalledComponent> scan()
{
    QList<InstalledComponent> components;

    collectVersionDirs(DotnetPaths::sdkDir(), ComponentKind::Sdk, QString(), components);

    // shared/ is enumerated rather than filtered against a known list, so a
    // framework this app has never heard of still shows up instead of looking
    // like nothing is installed.
    const QDir sharedDir(DotnetPaths::installRoot() + QStringLiteral("/shared"));
    const QStringList frameworks = sharedDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString& framework : frameworks)
    {
        collectVersionDirs(sharedDir.absoluteFilePath(framework), ComponentKind::Runtime,
                           framework, components);
    }

    QStringList paths;
    paths.reserve(components.size());
    for (const InstalledComponent& component : components)
    {
        paths.append(component.path);
    }

    const QHash<QString, QString> owners = PackageManager::ownersOfPaths(paths);
    for (InstalledComponent& component : components)
    {
        component.owningPackage = owners.value(component.path);
    }

    std::sort(components.begin(), components.end(),
              [](const InstalledComponent& left, const InstalledComponent& right)
              {
                  if (left.kind != right.kind)
                  {
                      return left.kind == ComponentKind::Sdk;
                  }
                  if (left.frameworkName != right.frameworkName)
                  {
                      return left.frameworkName < right.frameworkName;
                  }
                  return left.version > right.version;
              });

    DBG_APP(QStringLiteral("Installed scan: %1 component(s) under %2")
                .arg(QString::number(components.size()), DotnetPaths::installRoot()));
    return components;
}

DotnetVersion resolveDefaultSdk(QString* error)
{
    const QString dotnet = DotnetPaths::resolveDotnetExecutable();
    if (dotnet.isEmpty())
    {
        if (error != nullptr)
        {
            *error = QCoreApplication::translate("InstalledCatalog",
                                                 "No dotnet command was found.");
        }
        return {};
    }

    // The working directory is what decides which global.json applies, so the
    // question has to be asked from the user's home directory rather than
    // from wherever this app happened to be started.
    const Elevation::Command command =
        Elevation::prepare(dotnet, {QStringLiteral("--version")}, false, {}, QDir::homePath());

    QProcess process;
    process.setProcessEnvironment(CommandRunner::childEnvironment());
    process.setProgram(command.program);
    process.setArguments(command.arguments);
    process.setWorkingDirectory(QDir::homePath());
    process.start();

    if (process.waitForFinished(VERSION_QUERY_TIMEOUT_MS) == false)
    {
        process.kill();
        if (error != nullptr)
        {
            *error = QCoreApplication::translate("InstalledCatalog",
                                                 "Timed out asking dotnet for its version.");
        }
        return {};
    }

    const QString out = QString::fromUtf8(process.readAllStandardOutput()).trimmed();
    if (process.exitCode() != 0 || out.isEmpty())
    {
        // A global.json pinning a version that is not installed lands here,
        // and the host's own message says which version it wanted.
        if (error != nullptr)
        {
            const QString detail = QString::fromUtf8(process.readAllStandardError()).trimmed();
            *error = detail.isEmpty()
                         ? QCoreApplication::translate("InstalledCatalog",
                                                       "dotnet could not resolve an SDK.")
                         : detail;
        }
        return {};
    }

    return DotnetVersion(out);
}
} // namespace InstalledCatalog

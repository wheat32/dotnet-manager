#include "installRunner.h"

#include "../debug.h"
#include "commandRunner.h"
#include "dotnetPaths.h"
#include "dotnetVersion.h"
#include "elevation.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

namespace
{
constexpr const char* SCRIPT_NAME = "dotnet-install.sh";
constexpr const char* SCRIPT_RESOURCE = ":/scripts/dotnet-install.sh";
// Where the CMake install step puts the script, relative to the prefix.
constexpr const char* SCRIPT_SHARE_SUBPATH = "/share/dotnet-manager/dotnet-install.sh";

// Owner-only, executable. The script is handed to root, so nothing else may
// be able to rewrite it between staging and execution.
constexpr QFile::Permissions SCRIPT_PERMISSIONS =
    QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner;

// The installer downloads and unpacks a few hundred megabytes; the log pane
// shows progress the whole time, so there is no separate timeout to apply.
QStringList childEnvironment()
{
    // pkexec discards the environment, and the .NET CLI's first-run banner
    // and telemetry notice are noise in a log pane the user is reading for
    // errors.
    return {QStringLiteral("DOTNET_CLI_TELEMETRY_OPTOUT=1"),
            QStringLiteral("DOTNET_NOLOGO=1"),
            QStringLiteral("DOTNET_SKIP_FIRST_TIME_EXPERIENCE=1")};
}

// True when `path` is a version directory directly beneath one of the
// side-by-side parents in the .NET root - the only shape of path this app is
// ever allowed to delete.
bool isRemovableVersionDir(const QString& path)
{
    const QString cleaned = QDir::cleanPath(path);
    const QString root = QDir::cleanPath(DotnetPaths::installRoot());

    if (cleaned.startsWith(root + QLatin1Char('/')) == false)
    {
        return false;
    }

    const QFileInfo info(cleaned);
    if (info.isDir() == false || info.isSymLink())
    {
        return false;
    }

    // The last component must parse as a version, and its parent must be
    // sdk/ or shared/<framework>/. Anything else - the root itself, host/,
    // packs/, metadata/ - is refused.
    if (DotnetVersion(info.fileName()).isValid() == false)
    {
        return false;
    }

    const QString parent = QDir::cleanPath(info.absolutePath());
    if (parent == QDir::cleanPath(DotnetPaths::sdkDir()))
    {
        return true;
    }

    const QString sharedRoot = QDir::cleanPath(root + QStringLiteral("/shared"));
    return QDir::cleanPath(QFileInfo(parent).absolutePath()) == sharedRoot;
}
} // namespace

bool InstallRequest::isValid() const
{
    if (version.isEmpty() == false)
    {
        return DotnetVersion(version).isValid();
    }
    return channel.isEmpty() == false;
}

QString InstallRequest::describe() const
{
    const QString what = kind == ComponentKind::Sdk
                             ? QCoreApplication::translate("InstallRequest", ".NET SDK")
                             : DotnetPaths::frameworkDisplayName(frameworkName);

    if (version.isEmpty() == false)
    {
        return QCoreApplication::translate("InstallRequest", "%1 %2").arg(what, version);
    }
    if (quality.isEmpty() == false)
    {
        return QCoreApplication::translate("InstallRequest", "%1 %2 (%3)")
            .arg(what, channel, quality);
    }
    return QCoreApplication::translate("InstallRequest", "%1 %2").arg(what, channel);
}

InstallRunner::InstallRunner(QObject* parent)
    : QObject(parent), m_runner(new CommandRunner(this))
{
    connect(m_runner, &CommandRunner::outputLine, this, &InstallRunner::outputLine);

    connect(m_runner, &CommandRunner::finished, this, [this](const int exitCode, const bool ok)
    {
        if (ok && exitCode == 0)
        {
            emit finished(true, tr("%1 finished successfully.").arg(m_description));
            return;
        }

        // Exit code 126 is the shell's "found it but could not run it", which
        // pkexec also returns when the user dismisses the polkit dialog.
        if (exitCode == PKEXEC_DISMISSED_EXIT_CODE)
        {
            emit finished(false, tr("%1 was canceled.").arg(m_description));
            return;
        }
        emit finished(false, tr("%1 failed (exit code %2). See the log above for details.")
                                 .arg(m_description, QString::number(exitCode)));
    });
}

QString InstallRunner::bundledScriptPath()
{
    // Inside an AppImage the whole tree lives on a FUSE mount made with
    // user_id=<caller> and no allow_other, so root cannot read a single byte
    // of it. Handing pkexec a script from there fails with a permission error
    // *after* the user has already authenticated, which is about the worst
    // moment to discover it - so the AppDir copy is rejected outright and the
    // embedded copy gets extracted somewhere root can actually reach.
    const QString appDir = qEnvironmentVariable("APPDIR");

    // A copy installed next to the binary is otherwise preferred: it lives on
    // a path the user cannot write to, so handing it to root involves no
    // staging step.
    const QString prefix =
        QDir::cleanPath(QCoreApplication::applicationDirPath() + QStringLiteral("/.."));
    const QStringList candidates = {
        prefix + QString::fromLatin1(SCRIPT_SHARE_SUBPATH),
        QStringLiteral("/usr") + QString::fromLatin1(SCRIPT_SHARE_SUBPATH),
        QStringLiteral("/usr/local") + QString::fromLatin1(SCRIPT_SHARE_SUBPATH),
        QStringLiteral("/app") + QString::fromLatin1(SCRIPT_SHARE_SUBPATH),
    };

    for (const QString& candidate : candidates)
    {
        const QFileInfo info(candidate);
        if (info.isFile() == false || info.isExecutable() == false)
        {
            continue;
        }

        const QString resolved = info.absoluteFilePath();
        if (appDir.isEmpty() == false && resolved.startsWith(appDir))
        {
            DBG_INSTALL(QStringLiteral("Ignoring %1: inside the AppImage mount, "
                                       "which root cannot read")
                            .arg(resolved));
            continue;
        }
        return resolved;
    }

    return {};
}

QString InstallRunner::installScriptPath()
{
    const QString bundled = bundledScriptPath();
    if (bundled.isEmpty() == false)
    {
        return bundled;
    }

    // Fall back to the copy baked into the binary. It is written into the
    // app's own data directory rather than a shared temporary one so no other
    // user can substitute it before pkexec runs it.
    const QString dataDir =
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    const QDir dir;
    if (dir.mkpath(dataDir) == false)
    {
        DBG_INSTALL(QStringLiteral("Could not create ") + dataDir);
        return {};
    }

    const QString target = dataDir + QLatin1Char('/') + QString::fromLatin1(SCRIPT_NAME);

    QFile source(QString::fromLatin1(SCRIPT_RESOURCE));
    if (source.open(QIODevice::ReadOnly) == false)
    {
        DBG_INSTALL(QStringLiteral("Embedded install script is missing"));
        return {};
    }

    QFile out(target);
    if (out.open(QIODevice::WriteOnly | QIODevice::Truncate) == false)
    {
        DBG_INSTALL(QStringLiteral("Could not write ") + target);
        return {};
    }
    out.write(source.readAll());
    out.close();
    out.setPermissions(SCRIPT_PERMISSIONS);

    return target;
}

bool InstallRunner::isRunning() const { return m_runner->isRunning(); }

void InstallRunner::cancel() { m_runner->cancel(); }

bool InstallRunner::launch(const QString& program, const QStringList& arguments,
                           const bool needsRoot, const QStringList& environment,
                           const QString& description)
{
    if (isRunning())
    {
        emit finished(false, tr("Another operation is already running."));
        return false;
    }

    const QString reason = Elevation::unavailableReason();
    if (needsRoot && reason.isEmpty() == false)
    {
        emit finished(false, reason);
        return false;
    }

    const Elevation::Command command =
        Elevation::prepare(program, arguments, needsRoot, environment);

    m_description = description;
    emit started(description);
    emit outputLine(QStringLiteral("$ ") + command.displayString());

    if (m_runner->start(command.program, command.arguments) == false)
    {
        emit finished(false, tr("Could not start %1.").arg(command.program));
        return false;
    }
    return true;
}

bool InstallRunner::install(const InstallRequest& request)
{
    if (request.isValid() == false)
    {
        emit finished(false, tr("Nothing to install was specified."));
        return false;
    }

    const QString script = installScriptPath();
    if (script.isEmpty())
    {
        emit finished(false, tr("The dotnet-install.sh script could not be located."));
        return false;
    }

    QStringList args;
    args << QStringLiteral("--install-dir") << DotnetPaths::installRoot();
    args << QStringLiteral("--architecture")
         << (request.architecture.isEmpty() ? DotnetPaths::currentArchitecture()
                                            : request.architecture);
    // The script's PATH handling edits shell profiles, which is the host
    // package manager's business and not this app's.
    args << QStringLiteral("--no-path");
    args << QStringLiteral("--verbose");

    if (request.kind == ComponentKind::Runtime)
    {
        const QString runtimeKey = DotnetPaths::frameworkInstallKey(request.frameworkName);
        if (runtimeKey.isEmpty())
        {
            emit finished(false, tr("%1 cannot be installed on its own.")
                                     .arg(DotnetPaths::frameworkDisplayName(request.frameworkName)));
            return false;
        }
        args << QStringLiteral("--runtime") << runtimeKey;
    }

    if (request.version.isEmpty() == false)
    {
        args << QStringLiteral("--version") << request.version;
    }
    else
    {
        args << QStringLiteral("--channel") << request.channel;
        if (request.quality.isEmpty() == false)
        {
            args << QStringLiteral("--quality") << request.quality;
        }
    }

    DBG_INSTALL(QStringLiteral("Installing: ") + request.describe());
    return launch(script, args, DotnetPaths::installRootNeedsElevation(), childEnvironment(),
                  tr("Installing %1").arg(request.describe()));
}

bool InstallRunner::runPackageCommand(const QStringList& command, const bool needsRoot,
                                      const QStringList& environment,
                                      const QString& description)
{
    if (command.isEmpty())
    {
        emit finished(false, tr("No command to run."));
        return false;
    }

    QStringList arguments = command;
    const QString program = arguments.takeFirst();

    DBG_INSTALL(QStringLiteral("Package command: ") + command.join(QLatin1Char(' ')));
    return launch(program, arguments, needsRoot, environment, description);
}

bool InstallRunner::removeMany(const QList<InstalledComponent>& components)
{
    if (components.isEmpty())
    {
        emit finished(false, tr("Nothing to remove."));
        return false;
    }
    if (components.size() == 1)
    {
        return remove(components.first());
    }

    QStringList paths;
    QStringList names;
    for (const InstalledComponent& component : components)
    {
        if (component.isPackageManaged())
        {
            emit finished(false, tr("%1 was installed by the %2 package and has to be removed "
                                    "with your package manager.")
                                     .arg(component.displayName(), component.owningPackage));
            return false;
        }

        if (isRemovableVersionDir(component.path) == false)
        {
            DBG_INSTALL(QStringLiteral("Refusing to remove non-version path: ") + component.path);
            emit finished(false,
                          tr("Refusing to remove %1: it is not a version directory inside %2.")
                              .arg(component.path, DotnetPaths::installRoot()));
            return false;
        }

        paths.append(component.path);
        names.append(component.displayName());
    }

    DBG_INSTALL(QStringLiteral("Removing %1 versions in one command")
                    .arg(QString::number(paths.size())));

    // "--" first so a path that somehow begins with a dash is still treated
    // as a path.
    QStringList arguments{QStringLiteral("-rf"), QStringLiteral("--")};
    arguments += paths;

    return launch(QStringLiteral("rm"), arguments,
                  DotnetPaths::installRootNeedsElevation(), {},
                  tr("Removing %n version(s)", nullptr, static_cast<int>(paths.size())));
}

bool InstallRunner::remove(const InstalledComponent& component)
{
    if (component.isPackageManaged())
    {
        emit finished(false, tr("%1 was installed by the %2 package and has to be removed with "
                                "your package manager.")
                                 .arg(component.displayName(), component.owningPackage));
        return false;
    }

    if (isRemovableVersionDir(component.path) == false)
    {
        // Either the path moved under this app's feet or something built a
        // component with a path that is not a version directory. Deleting it
        // as root is not worth the risk of finding out which.
        DBG_INSTALL(QStringLiteral("Refusing to remove non-version path: ") + component.path);
        emit finished(false, tr("Refusing to remove %1: it is not a version directory inside %2.")
                                 .arg(component.path, DotnetPaths::installRoot()));
        return false;
    }

    DBG_INSTALL(QStringLiteral("Removing: ") + component.path);
    return launch(QStringLiteral("rm"),
                  {QStringLiteral("-rf"), QStringLiteral("--"), component.path},
                  DotnetPaths::installRootNeedsElevation(), {},
                  tr("Removing %1").arg(component.displayName()));
}

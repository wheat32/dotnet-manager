#include "elevation.h"

#include "commandRunner.h"

#include <QCoreApplication>
#include <QFile>

#include <unistd.h>

namespace
{
constexpr const char* PKEXEC = "pkexec";
// pkexec clears the environment, so anything the child needs has to be
// re-applied on the far side. /usr/bin/env is the standard way in.
constexpr const char* ENV_TOOL = "env";
constexpr const char* FLATPAK_SPAWN = "flatpak-spawn";
// Present in every Flatpak sandbox and nowhere else; this is the check
// flatpak's own documentation points at.
constexpr const char* FLATPAK_MARKER = "/.flatpak-info";

// Asking the host whether a program exists costs a round trip through
// flatpak-spawn; past this something is wrong with the portal rather than with
// the answer.
constexpr int HOST_PROBE_TIMEOUT_MS = 5000;
} // namespace

namespace Elevation
{
QString Command::displayString() const
{
    return (QStringList{program} + arguments).join(QLatin1Char(' '));
}

bool runningAsRoot() { return geteuid() == 0; }

bool hostProgramExists(const QString& program)
{
    if (program.isEmpty())
    {
        return false;
    }
    if (insideFlatpak() == false)
    {
        return CommandRunner::isAvailable(program);
    }

    const Command probe = prepare(QStringLiteral("which"), {program}, false);
    return CommandRunner::runCapture(probe.program, probe.arguments, HOST_PROBE_TIMEOUT_MS)
        .succeeded();
}

bool pkexecAvailable()
{
    // Probed once: polkit does not get installed while the app is open, and
    // inside a sandbox this costs a child process.
    // pkexec is never in the Flatpak runtime, so a local check would report
    // "no polkit" on a machine that plainly has it and refuse every install
    // before it started.
    static const bool available = hostProgramExists(QString::fromLatin1(PKEXEC));
    return available;
}

bool insideFlatpak()
{
    static const bool inside = QFile::exists(QString::fromLatin1(FLATPAK_MARKER));
    return inside;
}

Command prepare(const QString& program, const QStringList& arguments, const bool needsRoot,
                const QStringList& environment, const QString& workingDirectory)
{
    QStringList inner;
    if (environment.isEmpty() == false)
    {
        inner << QString::fromLatin1(ENV_TOOL) << environment;
    }
    inner << program << arguments;

    const bool elevate = needsRoot && runningAsRoot() == false;
    if (elevate)
    {
        inner.prepend(QString::fromLatin1(PKEXEC));
    }

    if (insideFlatpak() == false)
    {
        const QString head = inner.takeFirst();
        return {head, inner, elevate};
    }

    QStringList spawnArgs{QStringLiteral("--host")};
    if (workingDirectory.isEmpty() == false)
    {
        spawnArgs << QStringLiteral("--directory=") + workingDirectory;
    }
    spawnArgs += inner;

    return {QString::fromLatin1(FLATPAK_SPAWN), spawnArgs, elevate};
}

QString unavailableReason()
{
    if (runningAsRoot() || pkexecAvailable())
    {
        return {};
    }
    if (insideFlatpak())
    {
        return QCoreApplication::translate(
            "Elevation",
            "This app could not reach the host system. The Flatpak needs permission to talk to "
            "org.freedesktop.Flatpak, and polkit must be installed on the host.");
    }
    return QCoreApplication::translate(
        "Elevation",
        "pkexec was not found, so this app cannot ask for administrator rights. Install polkit "
        "(the \"polkit\" or \"policykit-1\" package), or run this app as root.");
}
} // namespace Elevation

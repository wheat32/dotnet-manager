#include "packageManager.h"

#include "../debug.h"

#include <QCoreApplication>
#include "commandRunner.h"
#include "elevation.h"

namespace
{
// Probe order. Arch's AUR helpers wrap pacman and answer every pacman query,
// so finding one ends the search - consulting pacman afterwards would just
// report the same thing under a different name.
struct ToolProbe
{
    PackageTool tool;
    const char* frontEnd;
    // The program that can answer a path-to-package question, which is not
    // always the front end the user installs things with.
    const char* queryProgram;
};

constexpr ToolProbe TOOL_PROBES[] = {
    {PackageTool::Yay, "yay", "yay"},
    {PackageTool::Paru, "paru", "paru"},
    {PackageTool::Pacman, "pacman", "pacman"},
    {PackageTool::Apt, "apt", "dpkg-query"},
    {PackageTool::Dnf, "dnf", "rpm"},
    {PackageTool::Zypper, "zypper", "rpm"},
    {PackageTool::Apk, "apk", "apk"},
    {PackageTool::Xbps, "xbps-query", "xbps-query"},
    {PackageTool::Portage, "emerge", "qfile"},
};

// How long a batched ownership query may take. A cold package database on a
// slow disk is the worst case; past this the answer is not worth waiting for.
constexpr int OWNERSHIP_TIMEOUT_MS = 20000;

bool isPacmanFamily(const PackageTool tool)
{
    return tool == PackageTool::Yay || tool == PackageTool::Paru || tool == PackageTool::Pacman;
}

bool isRpmFamily(const PackageTool tool)
{
    return tool == PackageTool::Dnf || tool == PackageTool::Zypper;
}

// "/usr/share/dotnet/sdk/10.0.111/ is owned by dotnet-sdk 10.0.11.sdk111-1"
//
// Unowned paths are reported on stderr instead, so they never reach this and
// are simply missing from the result - which is exactly what "not managed by
// the package manager" should look like.
void parsePacmanOutput(const QString& output, const QStringList& paths,
                       QHash<QString, QString>& owners)
{
    const QString marker = QStringLiteral(" is owned by ");

    const QStringList lines = output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString& line : lines)
    {
        const qsizetype at = line.indexOf(marker);
        if (at < 0)
        {
            continue;
        }

        QString reportedPath = line.left(at);
        QString ownerField   = line.mid(at + marker.size()).trimmed();

        // The owner field is "name version"; only the name is wanted.
        const qsizetype space = ownerField.lastIndexOf(QLatin1Char(' '));
        if (space > 0)
        {
            ownerField.truncate(space);
        }

        // pacman echoes the path with a trailing slash for a directory, so it
        // has to be matched back to the path that was asked about.
        if (reportedPath.endsWith(QLatin1Char('/')))
        {
            reportedPath.chop(1);
        }

        for (const QString& path : paths)
        {
            if (path == reportedPath)
            {
                owners.insert(path, ownerField);
                break;
            }
        }
    }
}

// "dotnet-sdk-9.0: /usr/share/dotnet/sdk/9.0.100"
void parseDpkgOutput(const QString& output, QHash<QString, QString>& owners)
{
    const QStringList lines = output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString& line : lines)
    {
        const qsizetype colon = line.indexOf(QLatin1Char(':'));
        if (colon <= 0)
        {
            continue;
        }

        QString package = line.left(colon).trimmed();
        const QString path = line.mid(colon + 1).trimmed();
        if (path.startsWith(QLatin1Char('/')) == false)
        {
            continue;
        }

        // A multi-arch package is listed as "name:amd64"; the architecture
        // suffix is noise here.
        const qsizetype archColon = package.indexOf(QLatin1Char(':'));
        if (archColon > 0)
        {
            package.truncate(archColon);
        }

        owners.insert(path, package);
    }
}
} // namespace

QStringList PackageManagerInfo::removeCommand(const QStringList& packageNames,
                                              const bool withDependencies) const
{
    if (packageNames.isEmpty())
    {
        return {};
    }

    switch (tool)
    {
        case PackageTool::Yay:
        case PackageTool::Paru:
        case PackageTool::Pacman:
            // -s takes unused dependencies with it, -n skips saving the
            // package's configuration files.
            return QStringList{displayName,
                               withDependencies ? QStringLiteral("-Rns")
                                                : QStringLiteral("-R"),
                               QStringLiteral("--noconfirm")}
                   + packageNames;

        case PackageTool::Apt:
            return QStringList{QStringLiteral("apt"), QStringLiteral("remove"),
                               QStringLiteral("-y")}
                   + packageNames;

        case PackageTool::Dnf:
            return QStringList{QStringLiteral("dnf"), QStringLiteral("remove"),
                               QStringLiteral("-y")}
                   + packageNames;

        case PackageTool::Zypper:
            // zypper takes --non-interactive before the subcommand.
            return QStringList{QStringLiteral("zypper"), QStringLiteral("--non-interactive"),
                               QStringLiteral("remove")}
                   + packageNames;

        case PackageTool::Apk:
            return QStringList{QStringLiteral("apk"), QStringLiteral("del")} + packageNames;

        case PackageTool::Xbps:
            return QStringList{QStringLiteral("xbps-remove"), QStringLiteral("-y")}
                   + packageNames;

        case PackageTool::Portage:
            return QStringList{QStringLiteral("emerge"), QStringLiteral("--unmerge"),
                               QStringLiteral("--ask=n")}
                   + packageNames;

        case PackageTool::None:
            break;
    }
    return {};
}

QStringList PackageManagerInfo::removeEnvironment() const
{
    // dpkg asks about modified configuration files on its own, past whatever
    // apt was told, and that prompt would hang the same way.
    if (tool == PackageTool::Apt)
    {
        return {QStringLiteral("DEBIAN_FRONTEND=noninteractive")};
    }
    return {};
}

bool PackageManagerInfo::supportsRemoveDependencies() const
{
    return tool == PackageTool::Yay || tool == PackageTool::Paru
           || tool == PackageTool::Pacman;
}

QString PackageManagerInfo::removeDependenciesLabel() const
{
    return QCoreApplication::translate(
        "PackageManager", "Also remove unused dependencies and saved configuration (-Rns)");
}

bool PackageManagerInfo::removeNeedsRoot() const
{
    // An AUR helper refuses to run as root and escalates on its own.
    return tool != PackageTool::Yay && tool != PackageTool::Paru;
}

QString PackageManagerInfo::cannotRunReason() const
{
    if (removeNeedsRoot())
    {
        return {};
    }
    return QCoreApplication::translate(
        "PackageManager",
        "%1 refuses to run as root and asks for a password on the terminal, which this app "
        "cannot answer. Run the command yourself, or use a tool that works through polkit.")
        .arg(displayName);
}

namespace PackageManager
{
const QList<PackageManagerInfo>& detectAll()
{
    static const QList<PackageManagerInfo> all = []
    {
        QList<PackageManagerInfo> found;
        for (const ToolProbe& probe : TOOL_PROBES)
        {
            if (Elevation::hostProgramExists(QString::fromLatin1(probe.frontEnd)) == false)
            {
                continue;
            }

            PackageManagerInfo info;
            info.tool = probe.tool;
            info.displayName = QString::fromLatin1(probe.frontEnd);
            info.queryProgram = QString::fromLatin1(probe.queryProgram);
            found.append(info);
        }

        DBG_PKG(QStringLiteral("Package managers present: %1").arg(found.size()));
        return found;
    }();

    return all;
}

const PackageManagerInfo& detect()
{
    static const PackageManagerInfo info = []
    {
        for (const ToolProbe& probe : TOOL_PROBES)
        {
            if (Elevation::hostProgramExists(QString::fromLatin1(probe.frontEnd)) == false)
            {
                continue;
            }

            PackageManagerInfo found;
            found.tool         = probe.tool;
            found.displayName  = QString::fromLatin1(probe.frontEnd);
            found.queryProgram = QString::fromLatin1(probe.queryProgram);

            if (Elevation::hostProgramExists(found.queryProgram) == false)
            {
                DBG_PKG(QStringLiteral("Found %1 but not its query tool %2; "
                                       "package ownership cannot be determined")
                            .arg(found.displayName, found.queryProgram));
                found.queryProgram.clear();
            }

            DBG_PKG(QStringLiteral("Package manager: %1 (ownership via %2)")
                        .arg(found.displayName,
                             found.queryProgram.isEmpty() ? QStringLiteral("none")
                                                          : found.queryProgram));
            return found;
        }

        DBG_PKG(QStringLiteral("No supported package manager found; every installed version "
                               "will be treated as manually installed"));
        return PackageManagerInfo{};
    }();

    return info;
}

QHash<QString, QString> ownersOfPaths(const QStringList& paths)
{
    QHash<QString, QString> owners;

    const PackageManagerInfo& info = detect();
    if (paths.isEmpty() || info.isValid() == false || info.queryProgram.isEmpty())
    {
        return owners;
    }

    if (isPacmanFamily(info.tool))
    {
        const Elevation::Command command = Elevation::prepare(
            info.queryProgram, QStringList{QStringLiteral("-Qo")} + paths, false);
        const CommandResult result =
            CommandRunner::runCapture(command.program, command.arguments, OWNERSHIP_TIMEOUT_MS);
        parsePacmanOutput(result.standardOutput, paths, owners);
        return owners;
    }

    if (info.tool == PackageTool::Apt)
    {
        const Elevation::Command command = Elevation::prepare(
            info.queryProgram, QStringList{QStringLiteral("--search")} + paths, false);
        const CommandResult result =
            CommandRunner::runCapture(command.program, command.arguments, OWNERSHIP_TIMEOUT_MS);
        parseDpkgOutput(result.standardOutput, owners);
        return owners;
    }

    // The remaining tools either answer about one path at a time or print a
    // bare package name with nothing tying it back to the path that was asked
    // about, so each path gets its own call.
    for (const QString& path : paths)
    {
        QStringList args;
        if (isRpmFamily(info.tool))
        {
            args << QStringLiteral("-qf") << QStringLiteral("--queryformat")
                 << QStringLiteral("%{NAME}") << path;
        }
        else if (info.tool == PackageTool::Apk)
        {
            args << QStringLiteral("info") << QStringLiteral("--who-owns") << path;
        }
        else if (info.tool == PackageTool::Xbps)
        {
            args << QStringLiteral("-o") << path;
        }
        else if (info.tool == PackageTool::Portage)
        {
            args << QStringLiteral("--nocolor") << path;
        }
        else
        {
            continue;
        }

        const Elevation::Command command = Elevation::prepare(info.queryProgram, args, false);
        const CommandResult result =
            CommandRunner::runCapture(command.program, command.arguments, OWNERSHIP_TIMEOUT_MS);
        if (result.succeeded() == false)
        {
            continue;
        }

        const QString first = result.standardOutput.section(QLatin1Char('\n'), 0, 0).trimmed();
        if (first.isEmpty())
        {
            continue;
        }

        // apk answers "<path> is owned by <pkg>"; qfile answers
        // "<category/pkg> (<path>)". Both reduce to the last or first token.
        if (info.tool == PackageTool::Apk)
        {
            owners.insert(path, first.section(QLatin1Char(' '), -1).trimmed());
        }
        else if (info.tool == PackageTool::Portage)
        {
            owners.insert(path, first.section(QLatin1Char(' '), 0, 0).trimmed());
        }
        else
        {
            owners.insert(path, first);
        }
    }

    return owners;
}
} // namespace PackageManager

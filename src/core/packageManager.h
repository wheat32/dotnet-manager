#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

// ---------------------------------------------------------------------------
// A .NET version installed by the distribution's package manager must not be
// touched by this app: removing its files would leave the package database
// claiming they are still there, and the next system upgrade would put them
// back. Those versions are therefore shown read-only, labeled with the package
// that owns them.
//
// Detection order matters on Arch, where an AUR helper is a superset of
// pacman: if yay is installed it answers for the whole system, so paru and
// pacman are not consulted. Everywhere else the first tool found wins.
//
// A file-to-package lookup is a separate program from the installer front end
// on Debian and RPM distributions - apt cannot answer it, dpkg-query can - so
// each entry carries both.
// ---------------------------------------------------------------------------
enum class PackageTool
{
    None,
    Yay,
    Paru,
    Pacman,
    Apt,
    Dnf,
    Zypper,
    Apk,
    Xbps,
    Portage
};

struct PackageManagerInfo
{
    PackageTool tool = PackageTool::None;
    // What the user calls it, e.g. "yay".
    QString displayName;
    // The program that answers "which package owns this path?".
    QString queryProgram;

    [[nodiscard]] bool isValid() const { return tool != PackageTool::None; }

    // The command that removes `packageName`, as program plus arguments.
    // withDependencies asks for unused dependencies to go too, where the tool
    // can express that; it is ignored where it cannot.
    [[nodiscard]] QStringList removeCommand(const QStringList& packageNames,
                                            bool withDependencies = false) const;

    // Environment the removal needs, as NAME=VALUE pairs. Empty for most.
    [[nodiscard]] QStringList removeEnvironment() const;

    // Whether removeCommand() does anything different with withDependencies.
    [[nodiscard]] bool supportsRemoveDependencies() const;
    // Translated label for the option, naming the flags it will use.
    [[nodiscard]] QString removeDependenciesLabel() const;

    // True when the tool must be run as root. AUR helpers are the exception:
    // they refuse to run as root and call sudo themselves, which needs a
    // terminal this app does not have.
    [[nodiscard]] bool removeNeedsRoot() const;
    // Empty when the tool can be driven from here; otherwise why it cannot,
    // for showing beside the command so the user can run it themselves.
    [[nodiscard]] QString cannotRunReason() const;
};

namespace PackageManager
{
// Detected once per run. A package manager does not appear or disappear while
// the app is open, and the probe costs a handful of PATH lookups.
const PackageManagerInfo& detect();

// Every package manager present, not just the one that answers ownership
// questions. A machine can have both an AUR helper and pacman, and which one
// to remove a package with is the user's call.
const QList<PackageManagerInfo>& detectAll();

// Maps each path that a package owns to that package's name. Paths owned by
// nothing are simply absent from the result, which is what marks a version as
// installed by this app rather than by the distribution.
//
// One child process for the whole batch wherever the tool supports it.
QHash<QString, QString> ownersOfPaths(const QStringList& paths);
} // namespace PackageManager

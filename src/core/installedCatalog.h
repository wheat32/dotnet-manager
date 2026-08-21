#pragma once

#include "dotnetVersion.h"

#include <QList>
#include <QString>

// What kind of thing is installed under the .NET root.
enum class ComponentKind
{
    Sdk,
    Runtime
};

// One side-by-side installed version.
struct InstalledComponent
{
    ComponentKind kind = ComponentKind::Sdk;
    // Empty for an SDK; "Microsoft.NETCore.App" and friends for a runtime.
    QString frameworkName;
    DotnetVersion version;
    // The version's own directory, which is the unit that gets removed.
    QString path;
    // The distribution package that owns this directory, or empty when the
    // package manager knows nothing about it. Non-empty means read-only:
    // deleting the files would desynchronize the package database.
    QString owningPackage;

    [[nodiscard]] bool isPackageManaged() const { return owningPackage.isEmpty() == false; }
    // Translated one-line description, e.g. ".NET SDK 10.0.400".
    [[nodiscard]] QString displayName() const;
};

// ---------------------------------------------------------------------------
// Reads what is installed straight off the disk rather than from
// `dotnet --list-sdks`.
//
// The muxer reports every root it knows about, including per-user copies
// under ~/.dotnet, and this app only manages the one root. Enumerating
// directories also still works when there is no muxer on PATH at all, which is
// the state a machine is in before the first install.
// ---------------------------------------------------------------------------
namespace InstalledCatalog
{
// Newest first, SDKs before runtimes. Runs one package-manager query for the
// whole set, so this is a blocking call of roughly a package database lookup.
QList<InstalledComponent> scan();

// The SDK version `dotnet` resolves in the user's home directory, which is
// what any global.json there selects. Empty when no SDK resolves, with the
// reason in `error`.
//
// Asking the muxer rather than reimplementing the roll-forward rules means
// this stays correct when those rules change between releases.
DotnetVersion resolveDefaultSdk(QString* error = nullptr);
} // namespace InstalledCatalog

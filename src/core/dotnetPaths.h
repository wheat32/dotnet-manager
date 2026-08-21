#pragma once

#include <QString>
#include <QStringList>

// ---------------------------------------------------------------------------
// Where .NET lives and what to ask the download feed for.
//
// Every distribution that ships a .NET package puts it in /usr/share/dotnet:
// that is the path Microsoft's own .deb/.rpm packages use, the one Arch's
// dotnet-sdk package uses, and the default DOTNET_ROOT baked into the host
// resolver. Installing anywhere else would leave the muxer on PATH unable to
// see what this app installed, so the location is fixed rather than
// configurable.
// ---------------------------------------------------------------------------
namespace DotnetPaths
{
// Where this app installs to and manages, in order of precedence:
//   1. the install location set in Settings, when one is set
//   2. DOTNET_ROOT, the environment variable the whole toolchain honors
//   3. defaultInstallRoot()
QString installRoot();

// "/usr/share/dotnet" - what every distribution's own .NET packages use and
// what the host resolver is built with. Anywhere else and the `dotnet` on
// PATH will not see what this app installed, which is why it is the default
// and why the setting warns about changing it.
QString defaultInstallRoot();

// Subdirectories of installRoot() that hold the side-by-side versions.
QString sdkDir();
QString sharedFrameworkDir(const QString& frameworkName);

// The muxer, i.e. installRoot() + "/dotnet". Not necessarily the one on PATH.
QString muxerPath();

// The `dotnet` this app should invoke: the muxer inside installRoot() when it
// exists, otherwise whatever PATH resolves to. Empty when neither is present.
QString resolveDotnetExecutable();

// Whether writing into installRoot() needs to go through pkexec. True for the
// normal /usr/share/dotnet case for any non-root user.
bool installRootNeedsElevation();

// The --architecture value dotnet-install.sh expects for the machine this is
// running on: x64, arm64, arm, x86 or s390x. Derived from the running
// process's architecture, not from uname, so a 32-bit build on a 64-bit
// kernel still asks for what it can actually run.
QString currentArchitecture();

// Framework directory names under shared/, in the order they should be shown.
// WindowsDesktop is deliberately absent: those archives are Windows-only.
QStringList knownFrameworks();

// "Microsoft.NETCore.App" -> ".NET Runtime". Falls back to the raw name so an
// unfamiliar framework still renders sensibly.
QString frameworkDisplayName(const QString& frameworkName);

// The --runtime value dotnet-install.sh wants for a framework directory
// name, e.g. "Microsoft.AspNetCore.App" -> "aspnetcore". Empty when the
// framework cannot be installed on its own.
QString frameworkInstallKey(const QString& frameworkName);
} // namespace DotnetPaths

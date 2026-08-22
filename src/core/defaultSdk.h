#pragma once

#include "dotnetVersion.h"

#include <QString>
#include <QStringList>

// ---------------------------------------------------------------------------
// Choosing the "default" .NET SDK.
//
// .NET has exactly one mechanism for pinning an SDK version: a global.json
// file. The muxer starts at the current working directory and searches up
// through ancestor directories until it finds one, so where the file sits
// decides how far the choice reaches.
//
// This app writes exactly one location: ~/global.json. It applies to
// everything under the user's home directory, needs no administrator rights,
// and is trivially reversible by deleting one file the user owns.
//
// There is deliberately no machine-wide option. Because resolution walks up
// from the working directory rather than from DOTNET_ROOT, a global.json
// anywhere under /usr or /etc is never read - it would be a setting that
// silently does nothing. The only path that would genuinely apply to every
// user is /global.json, and writing to the filesystem root is not something
// this app will do. A machine-wide default would require a separate install
// root per version plus a PATH or symlink switch, which is a different design
// from the shared /usr/share/dotnet layout every distribution ships.
//
// A project with its own global.json always wins over this, which is the
// point: the user's default must not override a repository's pinned SDK.
//
// See https://learn.microsoft.com/dotnet/core/tools/global-json
// ---------------------------------------------------------------------------

// What ~/global.json currently says.
struct DefaultPin
{
    // False when there is no global.json at all, which means "use the newest
    // installed SDK".
    bool present = false;
    // Empty when the file exists but pins no version (an allowPrerelease-only
    // file, say).
    DotnetVersion version;
    QString rollForward;
    // Set when the file exists but could not be read or parsed.
    QString parseError;
};

namespace DefaultSdk
{
// Absolute path of the global.json this app manages: ~/global.json.
QString filePath();

// Roll-forward policies global.json accepts. Offered to the user rather than
// hardcoding one, because the right answer differs between "pin this exactly"
// and "track patches of this band".
//
// The values are the literal strings the file takes; rollForwardLabel() and
// rollForwardDescription() are what a person should be shown instead.
QStringList rollForwardPolicies();
// Short phrase naming what the policy does, for a combo box entry.
QString rollForwardLabel(const QString& policy);
// The full behavior, close to Microsoft's own wording, for a tooltip.
QString rollForwardDescription(const QString& policy);
// Where the policies are documented.
QString rollForwardDocsUrl();
// The policy to preselect: hold the chosen feature band but take its patches.
QString defaultRollForwardPolicy();

DefaultPin read();

// Writes (or rewrites) ~/global.json. Any keys already in the file that this
// app does not manage are preserved, so a hand-written msbuild-sdks or test
// block survives.
bool pin(const DotnetVersion& version, const QString& rollForward, QString* error);

// Removes the version pin, restoring "newest installed SDK wins". Deletes the
// file when nothing else is left in it.
bool clear(QString* error);
} // namespace DefaultSdk

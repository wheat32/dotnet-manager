#pragma once

#include <QString>
#include <QStringList>

// ---------------------------------------------------------------------------
// Two boundaries stand between this app and the commands it needs to run, and
// both are crossed here so no caller has to think about either.
//
// 1. Privilege. Everything the app changes lives under /usr/share/dotnet,
//    which no ordinary user can write to. Rather than ask for a password
//    itself - which would mean holding one in memory - the app re-invokes the
//    same command through pkexec and lets polkit own the prompt. The app
//    therefore never needs to run as root, and canceling the polkit dialog
//    simply fails the operation.
//
// 2. The sandbox. Inside a Flatpak, /usr/share/dotnet is the runtime's, not
//    the host's, and the host's package manager is not present at all. Every
//    command the app runs is about the host system, so inside a sandbox it is
//    handed to flatpak-spawn --host.
//
// The two nest: flatpak-spawn --host pkexec env NAME=VALUE program args.
// ---------------------------------------------------------------------------
namespace Elevation
{
// A program plus its arguments, already wrapped for whichever boundaries had
// to be crossed.
struct Command
{
    QString program;
    QStringList arguments;
    // True when a polkit prompt is expected.
    bool elevated = false;

    [[nodiscard]] QString displayString() const;
};

bool runningAsRoot();
bool pkexecAvailable();
// True when the app is running inside a Flatpak sandbox.
bool insideFlatpak();

// Whether `program` exists where this app would actually run it. Inside a
// sandbox that means on the host, whose PATH the sandbox cannot see - checking
// locally would report "missing" for tools the machine plainly has.
bool hostProgramExists(const QString& program);

// Wraps `program args` for however it needs to run.
//
// `environment` is carried across as NAME=VALUE pairs, because pkexec
// deliberately discards the caller's environment - anything the child needs
// has to be re-stated. `workingDirectory` matters for commands whose answer
// depends on where they run, which for .NET means anything that resolves a
// global.json.
Command prepare(const QString& program, const QStringList& arguments, bool needsRoot,
                const QStringList& environment = {}, const QString& workingDirectory = {});

// Translated explanation of why an operation cannot be elevated, or an empty
// string when elevation is available.
QString unavailableReason();
} // namespace Elevation

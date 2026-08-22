#pragma once

#include "installedCatalog.h"

#include <QObject>
#include <QString>

class CommandRunner;

// What to install. Either an exact version, or a channel plus a quality when
// the exact version is not knowable ahead of time - which is the case for
// daily builds, whose version number only exists once the build is picked.
struct InstallRequest
{
    ComponentKind kind = ComponentKind::Sdk;
    // Runtime only; ignored for an SDK.
    QString frameworkName;

    // Exact version, e.g. "10.0.400". Takes precedence over channel/quality.
    QString version;
    // Channel key ("10.0") or a moving target ("LTS", "STS").
    QString channel;
    // "ga", "preview" or "daily". Only meaningful alongside a channel.
    QString quality;

    // dotnet-install.sh's --architecture value. Defaults to this machine's.
    QString architecture;

    [[nodiscard]] bool isValid() const;
    // Translated one-line summary for the log pane and the confirmation.
    [[nodiscard]] QString describe() const;
};

// ---------------------------------------------------------------------------
// InstallRunner - performs one install or removal at a time, streaming the
// child process's output back line by line.
//
// Installs go through Microsoft's own dotnet-install.sh rather than a
// reimplementation of it. The script already knows the feed layout, the
// per-architecture archive names, the channel and quality resolution rules and
// the checksum verification, all of which change on Microsoft's schedule
// rather than this app's.
//
// Removals are a directory delete, which is exactly what a side-by-side .NET
// layout supports and all Microsoft's own uninstall guidance amounts to on
// Linux. Everything about them is guarded - see remove().
// ---------------------------------------------------------------------------
class InstallRunner : public QObject
{
    Q_OBJECT

public:
    explicit InstallRunner(QObject* parent = nullptr);

    // Absolute path of a dotnet-install.sh installed alongside the binary, or
    // empty when there is none. Pure lookup - safe to call for a diagnostic.
    static QString bundledScriptPath();

    // Absolute path of a dotnet-install.sh this app can execute, preferring
    // bundledScriptPath() and falling back to extracting the embedded copy.
    // Empty when neither could be produced. Writes to disk, so call it when an
    // install is actually about to run.
    static QString installScriptPath();

    bool install(const InstallRequest& request);

    // Deletes a component's version directory. Refuses, without running
    // anything, when the component is owned by a distribution package or when
    // its path is not a version directory beneath the .NET root - the two
    // ways a delete here could damage a system.
    bool remove(const InstalledComponent& component);

    // The same, for several at once, as a single command. Removing five
    // versions one at a time means five polkit prompts; this is one. Every
    // path is checked against the same guards before anything runs, and one
    // bad path fails the whole batch rather than deleting the rest.
    bool removeMany(const QList<InstalledComponent>& components);

    // Runs a package manager's own removal command. The command comes from
    // PackageManagerInfo, not from here.
    bool runPackageCommand(const QStringList& command, bool needsRoot,
                           const QStringList& environment, const QString& description);

    [[nodiscard]] bool isRunning() const;
    void cancel();

signals:
    void started(const QString& description);
    void outputLine(const QString& line);
    void finished(bool ok, const QString& message);

private:
    // pkexec returns this when the user dismisses the polkit dialog, which is
    // a cancelation rather than a failure and should not read as one.
    static constexpr int PKEXEC_DISMISSED_EXIT_CODE = 126;

    bool launch(const QString& program, const QStringList& arguments, bool needsRoot,
                const QStringList& environment, const QString& description);

    CommandRunner* m_runner = nullptr;
    QString m_description;
};

#pragma once

#include <QObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

// Result of a short, blocking command - a version query or a package-manager
// lookup, where waiting a few hundred milliseconds is cheaper than the
// bookkeeping an async call would cost.
struct CommandResult
{
    bool started = false;
    bool timedOut = false;
    int exitCode = -1;
    QString standardOutput;
    QString standardError;

    [[nodiscard]] bool succeeded() const
    {
        return started && timedOut == false && exitCode == 0;
    }
    // Whichever stream carries the message, for putting in front of the user.
    [[nodiscard]] QString combinedOutput() const;
};

// ---------------------------------------------------------------------------
// CommandRunner - one long-running child process whose output is streamed
// back a line at a time, for the install/uninstall/workload operations whose
// progress the user watches in a log pane.
//
// Only one process per runner at a time; start() refuses while isRunning().
// stdout and stderr are merged, because dotnet-install.sh writes its progress
// to one and its diagnostics to the other and the user wants them interleaved
// in the order they happened.
// ---------------------------------------------------------------------------
class CommandRunner : public QObject
{
    Q_OBJECT

public:
    explicit CommandRunner(QObject* parent = nullptr);

    // Runs `program args` to completion, blocking up to timeoutMs. Never call
    // this from a path a user is waiting on for more than a moment.
    static CommandResult runCapture(const QString& program, const QStringList& args,
                                    int timeoutMs = DEFAULT_CAPTURE_TIMEOUT_MS);

    // True when the program exists on PATH (or is an executable absolute
    // path). Cheaper than running it just to find out.
    static bool isAvailable(const QString& program);

    // The environment a child process should inherit.
    //
    // Inside an AppImage this process runs with LD_LIBRARY_PATH pointing at
    // the bundled Qt and its dependencies. Every program this app runs is a
    // host program - dotnet-install.sh, the package manager, the host's
    // dotnet - and handing them a bundled glibc-era library path is how an
    // AppImage produces "version `GLIBC_2.xx' not found" from a binary that
    // works perfectly on its own. Anything inside the AppDir is removed.
    static QProcessEnvironment childEnvironment();

    bool start(const QString& program, const QStringList& args);
    [[nodiscard]] bool isRunning() const;

    // Asks the child to stop, escalating to SIGKILL if it ignores the
    // request. finished() still fires afterwards.
    void cancel();

    [[nodiscard]] QString program() const { return m_program; }
    [[nodiscard]] QStringList arguments() const { return m_arguments; }

signals:
    // One line of merged stdout/stderr, without its trailing newline.
    void outputLine(const QString& line);
    // ok is false when the process failed to start or crashed, regardless of
    // exit code.
    void finished(int exitCode, bool ok);

private:
    static constexpr int DEFAULT_CAPTURE_TIMEOUT_MS = 15000;
    // Time a canceled child is given to exit on its own before SIGKILL.
    static constexpr int TERMINATE_GRACE_MS = 2000;

    void drainBuffer(bool flushRemainder);

    QProcess* m_process = nullptr;
    QString m_program;
    QStringList m_arguments;
    // Holds a partial trailing line until the rest of it arrives.
    QString m_pending;
    bool m_canceled = false;
};

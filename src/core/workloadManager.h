#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

class CommandRunner;

// ---------------------------------------------------------------------------
// A table exactly as `dotnet workload` printed it.
//
// The columns are not named here on purpose. Which columns exist, and what
// they are called, is the SDK's business and has changed between releases;
// anything this app hardcoded would be wrong on some version the user has
// installed. The parser recovers the header row and slices each line at the
// header's own column offsets, so a new column appears in the UI by itself.
//
// The one assumption is that the first column holds the workload ID, which is
// true of both `list` and `search` and is what every workload verb takes as
// its argument.
// ---------------------------------------------------------------------------
struct WorkloadTable
{
    QStringList headers;
    QList<QStringList> rows;
    // Whatever the command printed after the table - usually a hint about
    // another command to run. Shown verbatim rather than interpreted.
    QString notes;

    [[nodiscard]] bool isEmpty() const { return rows.isEmpty(); }
    // First column of `row`, i.e. the workload ID.
    [[nodiscard]] QString idAt(int row) const;
};

// ---------------------------------------------------------------------------
// WorkloadManager - drives `dotnet workload` and reads back what it says.
//
// Nothing about the workload catalog is baked in: the list of installable
// workloads comes from `dotnet workload search`, the installed set from
// `dotnet workload list`, and even the set of usable verbs is read out of
// `dotnet workload --help`. A workload the SDK gains next month therefore
// needs no change here.
//
// Workload packs are installed into the SDK's own directory, so on a
// system-wide .NET root every mutating verb needs root.
// ---------------------------------------------------------------------------
class WorkloadManager : public QObject
{
    Q_OBJECT

public:
    explicit WorkloadManager(QObject* parent = nullptr);

    // Parses one `dotnet workload` table. Public because it is the whole
    // contract with the CLI's output format.
    static WorkloadTable parseTable(const QString& output);

    // Verbs `dotnet workload --help` advertises on this machine, in the order
    // it lists them. Empty when the help output could not be read, in which
    // case the caller should fall back to trying the verb and reporting what
    // happens.
    static QStringList availableVerbs();

    // Blocking; both complete in well under a second on a warm SDK.
    static WorkloadTable listInstalled(QString* error = nullptr);
    static WorkloadTable search(const QString& term, QString* error = nullptr);

    // Runs `dotnet workload <verb> [ids...]`, streaming output. Elevated when
    // the .NET root needs it.
    bool run(const QString& verb, const QStringList& workloadIds);

    [[nodiscard]] bool isRunning() const;
    void cancel();

signals:
    void started(const QString& description);
    void outputLine(const QString& line);
    void finished(bool ok, const QString& message);

private:
    static constexpr int QUERY_TIMEOUT_MS = 60000;
    static constexpr int PKEXEC_DISMISSED_EXIT_CODE = 126;

    // Verbs that only read. Everything else is assumed to write, so it is
    // elevated and confirmed - the safe way round for a verb this app has
    // never heard of.
    static bool verbIsReadOnly(const QString& verb);

    CommandRunner* m_runner = nullptr;
    QString m_description;
};

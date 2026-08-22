#include "workloadManager.h"

#include "../debug.h"
#include "commandRunner.h"
#include "dotnetPaths.h"
#include "elevation.h"

#include <QRegularExpression>

namespace
{
// Short enough that a stray "--" in commentary is not mistaken for the rule,
// long enough that any real header underline clears it.
constexpr qsizetype MINIMUM_SEPARATOR_DASHES = 4;

// A run of two or more spaces is what separates one column from the next in
// the CLI's output; a single space is part of a header like "Manifest
// Version".
const QRegularExpression& columnGapRe()
{
    static const QRegularExpression re(QStringLiteral("\\s{2,}"));
    return re;
}

// The rule of dashes the CLI draws under the header row.
bool isSeparatorLine(const QString& line)
{
    const QString trimmed = line.trimmed();
    if (trimmed.size() < MINIMUM_SEPARATOR_DASHES)
    {
        return false;
    }
    for (const QChar character : trimmed)
    {
        if (character != QLatin1Char('-') && character.isSpace() == false)
        {
            return false;
        }
    }
    return true;
}

// Column start offsets, taken from where each header begins. Slicing rows at
// the header's own offsets is what keeps a value containing spaces - a
// description, a version range - in one piece.
QList<qsizetype> headerOffsets(const QString& header, const QStringList& names)
{
    QList<qsizetype> offsets;
    qsizetype searchFrom = 0;
    for (const QString& name : names)
    {
        const qsizetype at = header.indexOf(name, searchFrom);
        if (at < 0)
        {
            offsets.append(searchFrom);
            continue;
        }
        offsets.append(at);
        searchFrom = at + name.size();
    }
    return offsets;
}

QStringList sliceRow(const QString& line, const QList<qsizetype>& offsets)
{
    QStringList values;
    for (qsizetype i = 0; i < offsets.size(); ++i)
    {
        const qsizetype start = offsets.at(i);
        if (start >= line.size())
        {
            values.append(QString());
            continue;
        }

        // The final column runs to the end of the line, which is what lets a
        // long description survive intact.
        const qsizetype end = (i + 1 < offsets.size()) ? offsets.at(i + 1) : line.size();
        values.append(line.mid(start, end - start).trimmed());
    }
    return values;
}
} // namespace

QString WorkloadTable::idAt(const int row) const
{
    if (row < 0 || row >= rows.size())
    {
        return {};
    }
    return rows.at(row).value(0);
}

WorkloadManager::WorkloadManager(QObject* parent)
    : QObject(parent), m_runner(new CommandRunner(this))
{
    connect(m_runner, &CommandRunner::outputLine, this, &WorkloadManager::outputLine);

    connect(m_runner, &CommandRunner::finished, this, [this](const int exitCode, const bool ok)
    {
        if (ok && exitCode == 0)
        {
            emit finished(true, tr("%1 finished successfully.").arg(m_description));
            return;
        }
        if (exitCode == PKEXEC_DISMISSED_EXIT_CODE)
        {
            emit finished(false, tr("%1 was canceled.").arg(m_description));
            return;
        }
        emit finished(false, tr("%1 failed (exit code %2). See the log above for details.")
                                 .arg(m_description, QString::number(exitCode)));
    });
}

WorkloadTable WorkloadManager::parseTable(const QString& output)
{
    WorkloadTable table;

    const QStringList lines = output.split(QLatin1Char('\n'));

    qsizetype separatorAt = -1;
    for (qsizetype i = 0; i < lines.size(); ++i)
    {
        if (isSeparatorLine(lines.at(i)))
        {
            separatorAt = i;
            break;
        }
    }

    // No rule of dashes means either an empty result or a format this parser
    // does not recognize. Either way, the raw text is still worth showing.
    if (separatorAt < 1)
    {
        table.notes = output.trimmed();
        return table;
    }

    qsizetype headerAt = separatorAt - 1;
    while (headerAt >= 0 && lines.at(headerAt).trimmed().isEmpty())
    {
        --headerAt;
    }
    if (headerAt < 0)
    {
        table.notes = output.trimmed();
        return table;
    }

    const QString header = lines.at(headerAt);
    table.headers = header.trimmed().split(columnGapRe(), Qt::SkipEmptyParts);
    if (table.headers.isEmpty())
    {
        table.notes = output.trimmed();
        return table;
    }

    const QList<qsizetype> offsets = headerOffsets(header, table.headers);

    QStringList trailing;
    bool inTable = true;
    for (qsizetype i = separatorAt + 1; i < lines.size(); ++i)
    {
        const QString& line = lines.at(i);

        if (line.trimmed().isEmpty())
        {
            // A blank line ends the table; anything after it is commentary.
            inTable = false;
            continue;
        }

        if (inTable)
        {
            const QStringList values = sliceRow(line, offsets);
            if (values.value(0).isEmpty() == false)
            {
                table.rows.append(values);
            }
            continue;
        }
        trailing.append(line.trimmed());
    }

    table.notes = trailing.join(QLatin1Char('\n'));
    return table;
}

QStringList WorkloadManager::availableVerbs()
{
    const QString dotnet = DotnetPaths::resolveDotnetExecutable();
    if (dotnet.isEmpty())
    {
        return {};
    }

    const Elevation::Command command = Elevation::prepare(
        dotnet, {QStringLiteral("workload"), QStringLiteral("--help")}, false);
    const CommandResult result =
        CommandRunner::runCapture(command.program, command.arguments, QUERY_TIMEOUT_MS);

    // `--help` exits non-zero on some SDK versions even when it printed
    // perfectly good help, so the output is what is judged, not the code.
    const QString output = result.combinedOutput();
    if (output.trimmed().isEmpty())
    {
        return {};
    }

    QStringList verbs;
    bool inCommands = false;
    const QStringList lines = output.split(QLatin1Char('\n'));
    for (const QString& line : lines)
    {
        const QString trimmed = line.trimmed();

        if (trimmed.startsWith(QLatin1String("Commands:")))
        {
            inCommands = true;
            continue;
        }
        if (inCommands == false)
        {
            continue;
        }
        // The commands block ends at the first blank line after it starts.
        if (trimmed.isEmpty())
        {
            break;
        }

        // Entries look like "  install <WORKLOAD_ID>    Install ...". The
        // verb is the first token, and only if it looks like a plain word.
        const QString first = trimmed.section(columnGapRe(), 0, 0)
                                  .section(QLatin1Char(' '), 0, 0)
                                  .trimmed();
        static const QRegularExpression verbRe(QStringLiteral("^[a-z][a-z0-9-]*$"));
        if (verbRe.match(first).hasMatch())
        {
            verbs.append(first);
        }
    }

    DBG_WORKLOAD(QStringLiteral("Workload verbs: ") + verbs.join(QLatin1String(", ")));
    return verbs;
}

WorkloadTable WorkloadManager::listInstalled(QString* error)
{
    const QString dotnet = DotnetPaths::resolveDotnetExecutable();
    if (dotnet.isEmpty())
    {
        if (error != nullptr) { *error = tr("No dotnet command was found."); }
        return {};
    }

    const Elevation::Command command = Elevation::prepare(
        dotnet, {QStringLiteral("workload"), QStringLiteral("list")}, false);
    const CommandResult result =
        CommandRunner::runCapture(command.program, command.arguments, QUERY_TIMEOUT_MS);

    if (result.started == false || result.timedOut)
    {
        if (error != nullptr) { *error = tr("dotnet workload list did not complete."); }
        return {};
    }
    if (result.exitCode != 0 && error != nullptr)
    {
        *error = result.combinedOutput().trimmed();
    }

    return parseTable(result.combinedOutput());
}

WorkloadTable WorkloadManager::search(const QString& term, QString* error)
{
    const QString dotnet = DotnetPaths::resolveDotnetExecutable();
    if (dotnet.isEmpty())
    {
        if (error != nullptr) { *error = tr("No dotnet command was found."); }
        return {};
    }

    QStringList args{QStringLiteral("workload"), QStringLiteral("search")};
    if (term.trimmed().isEmpty() == false)
    {
        args << term.trimmed();
    }

    const Elevation::Command command = Elevation::prepare(dotnet, args, false);
    const CommandResult result =
        CommandRunner::runCapture(command.program, command.arguments, QUERY_TIMEOUT_MS);

    if (result.started == false || result.timedOut)
    {
        if (error != nullptr) { *error = tr("dotnet workload search did not complete."); }
        return {};
    }
    if (result.exitCode != 0 && error != nullptr)
    {
        *error = result.combinedOutput().trimmed();
    }

    return parseTable(result.combinedOutput());
}

bool WorkloadManager::verbIsReadOnly(const QString& verb)
{
    return verb == QLatin1String("list") || verb == QLatin1String("search")
           || verb == QLatin1String("history");
}

bool WorkloadManager::run(const QString& verb, const QStringList& workloadIds)
{
    if (isRunning())
    {
        emit finished(false, tr("Another operation is already running."));
        return false;
    }

    const QString dotnet = DotnetPaths::resolveDotnetExecutable();
    if (dotnet.isEmpty())
    {
        emit finished(false, tr("No dotnet command was found."));
        return false;
    }

    // Workload packs land inside the SDK's own directory, so anything that
    // writes needs whatever rights the .NET root needs.
    const bool needsRoot =
        verbIsReadOnly(verb) == false && DotnetPaths::installRootNeedsElevation();

    const QString reason = Elevation::unavailableReason();
    if (needsRoot && reason.isEmpty() == false)
    {
        emit finished(false, reason);
        return false;
    }

    QStringList args{QStringLiteral("workload"), verb};
    args += workloadIds;

    const Elevation::Command command = Elevation::prepare(
        dotnet, args, needsRoot,
        {QStringLiteral("DOTNET_CLI_TELEMETRY_OPTOUT=1"), QStringLiteral("DOTNET_NOLOGO=1")});

    m_description = workloadIds.isEmpty()
                        ? tr("dotnet workload %1").arg(verb)
                        : tr("dotnet workload %1 %2").arg(verb, workloadIds.join(QLatin1Char(' ')));

    DBG_WORKLOAD(QStringLiteral("Running: ") + m_description);
    emit started(m_description);
    emit outputLine(QStringLiteral("$ ") + command.displayString());

    if (m_runner->start(command.program, command.arguments) == false)
    {
        emit finished(false, tr("Could not start %1.").arg(command.program));
        return false;
    }
    return true;
}

bool WorkloadManager::isRunning() const { return m_runner->isRunning(); }

void WorkloadManager::cancel() { m_runner->cancel(); }

#include "commandRunner.h"

#include "../debug.h"

#include <QFileInfo>
#include <QStandardPaths>

QString CommandResult::combinedOutput() const
{
    if (standardError.trimmed().isEmpty())
    {
        return standardOutput;
    }
    if (standardOutput.trimmed().isEmpty())
    {
        return standardError;
    }
    return standardOutput + QLatin1Char('\n') + standardError;
}

CommandRunner::CommandRunner(QObject* parent) : QObject(parent) {}

bool CommandRunner::isAvailable(const QString& program)
{
    if (program.isEmpty())
    {
        return false;
    }
    if (program.contains(QLatin1Char('/')))
    {
        return QFileInfo(program).isExecutable();
    }
    return QStandardPaths::findExecutable(program).isEmpty() == false;
}

QProcessEnvironment CommandRunner::childEnvironment()
{
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();

    // Set by the AppImage runtime to the mount point of the extracted AppDir.
    // Outside one it is unset and there is nothing to scrub.
    const QString appDir = qEnvironmentVariable("APPDIR");
    if (appDir.isEmpty())
    {
        return environment;
    }

    const QString libraryPath = environment.value(QStringLiteral("LD_LIBRARY_PATH"));
    if (libraryPath.isEmpty())
    {
        return environment;
    }

    QStringList kept;
    const QStringList entries = libraryPath.split(QLatin1Char(':'), Qt::SkipEmptyParts);
    for (const QString& entry : entries)
    {
        if (entry.startsWith(appDir) == false)
        {
            kept.append(entry);
        }
    }

    if (kept.isEmpty())
    {
        environment.remove(QStringLiteral("LD_LIBRARY_PATH"));
    }
    else
    {
        environment.insert(QStringLiteral("LD_LIBRARY_PATH"), kept.join(QLatin1Char(':')));
    }
    return environment;
}

CommandResult CommandRunner::runCapture(const QString& program, const QStringList& args,
                                        const int timeoutMs)
{
    CommandResult result;

    QProcess process;
    process.setProcessEnvironment(childEnvironment());
    process.setProgram(program);
    process.setArguments(args);
    // Nothing here can answer a question, so a child that asks one should see
    // end-of-file and give up rather than wait for input that never comes.
    process.setStandardInputFile(QProcess::nullDevice());
    process.start();

    if (process.waitForStarted(timeoutMs) == false)
    {
        DBG_PROC(QStringLiteral("Failed to start: ") + program);
        result.standardError = process.errorString();
        return result;
    }
    result.started = true;

    if (process.waitForFinished(timeoutMs) == false)
    {
        DBG_PROC(QStringLiteral("Timed out, killing: ") + program);
        process.kill();
        process.waitForFinished(TERMINATE_GRACE_MS);
        result.timedOut = true;
        return result;
    }

    result.exitCode       = process.exitCode();
    result.standardOutput = QString::fromUtf8(process.readAllStandardOutput());
    result.standardError  = QString::fromUtf8(process.readAllStandardError());
    return result;
}

bool CommandRunner::isRunning() const
{
    return m_process != nullptr && m_process->state() != QProcess::NotRunning;
}

bool CommandRunner::start(const QString& program, const QStringList& args)
{
    if (isRunning())
    {
        DBG_PROC(QStringLiteral("Refusing to start a second process on one runner"));
        return false;
    }

    delete m_process;
    m_pending.clear();
    m_canceled  = false;
    m_program   = program;
    m_arguments = args;

    m_process = new QProcess(this);
    m_process->setProcessEnvironment(childEnvironment());
    // See runCapture: no stdin, so an unexpected prompt fails fast instead of
    // stalling the operation with no way out.
    m_process->setStandardInputFile(QProcess::nullDevice());
    // dotnet-install.sh reports progress on stdout and diagnostics on stderr;
    // the user wants them in the order they actually happened.
    m_process->setProcessChannelMode(QProcess::MergedChannels);

    connect(m_process, &QProcess::readyReadStandardOutput, this, [this]
    {
        drainBuffer(false);
    });

    connect(m_process, &QProcess::finished, this,
            [this](const int exitCode, const QProcess::ExitStatus status)
            {
                drainBuffer(true);
                const bool ok = status == QProcess::NormalExit && m_canceled == false;
                DBG_PROC(QStringLiteral("Finished (%1): exit=%2")
                             .arg(m_program, QString::number(exitCode)));
                emit finished(exitCode, ok);
            });

    connect(m_process, &QProcess::errorOccurred, this,
            [this](const QProcess::ProcessError error)
            {
                if (error != QProcess::FailedToStart) return;
                emit outputLine(tr("Failed to start %1: %2")
                                    .arg(m_program, m_process->errorString()));
                emit finished(-1, false);
            });

    DBG_PROC(QStringLiteral("Running: %1 %2").arg(program, args.join(QLatin1Char(' '))));
    m_process->start(program, args);
    return true;
}

void CommandRunner::cancel()
{
    if (isRunning() == false)
    {
        return;
    }

    DBG_PROC(QStringLiteral("Canceling: ") + m_program);
    m_canceled = true;
    m_process->terminate();
    if (m_process->waitForFinished(TERMINATE_GRACE_MS) == false)
    {
        m_process->kill();
    }
}

void CommandRunner::drainBuffer(const bool flushRemainder)
{
    if (m_process == nullptr)
    {
        return;
    }

    m_pending += QString::fromUtf8(m_process->readAllStandardOutput());

    // A download progress bar rewrites one line with carriage returns; each
    // rewrite is a line as far as the log pane is concerned.
    m_pending.replace(QLatin1Char('\r'), QLatin1Char('\n'));

    qsizetype newline = m_pending.indexOf(QLatin1Char('\n'));
    while (newline >= 0)
    {
        const QString line = m_pending.left(newline);
        m_pending.remove(0, newline + 1);
        if (line.isEmpty() == false)
        {
            emit outputLine(line);
        }
        newline = m_pending.indexOf(QLatin1Char('\n'));
    }

    if (flushRemainder && m_pending.isEmpty() == false)
    {
        emit outputLine(m_pending);
        m_pending.clear();
    }
}

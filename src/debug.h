#pragma once

#include "fileLogger.h"

#include <QDateTime>
#include <QString>
#include <QTextStream>

// ---------------------------------------------------------------------------
// Tagged, timestamped diagnostics. Every line goes to stdout and, when the
// user has turned file logging on, is mirrored into the rotating log by
// FileLogger.
//
// Use the DBG_* macros rather than qDebug(): qDebug() output cannot be
// filtered by subsystem, carries no timestamp, and is compiled out entirely in
// a release build, which is exactly when a user is asking for a log.
// ---------------------------------------------------------------------------
namespace Debug
{
// "2026-08-21 14:03:11.204 [INSTALL] Installing SDK 10.0.400"
inline void emitLine(const char* tag, const QString& message)
{
    const QString line = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz"))
                         + QStringLiteral(" [") + QLatin1String(tag) + QStringLiteral("] ") + message;

    QTextStream out(stdout);
    out << line << '\n';
    out.flush();

    FileLogger::instance().write(line);
}
} // namespace Debug

#define DBG_APP(msg)      Debug::emitLine("APP", (msg))
#define DBG_SETTINGS(msg) Debug::emitLine("SETTINGS", (msg))
#define DBG_NET(msg)      Debug::emitLine("NET", (msg))
#define DBG_PKG(msg)      Debug::emitLine("PKG", (msg))
#define DBG_INSTALL(msg)  Debug::emitLine("INSTALL", (msg))
#define DBG_WORKLOAD(msg) Debug::emitLine("WORKLOAD", (msg))
#define DBG_PROC(msg)     Debug::emitLine("PROC", (msg))

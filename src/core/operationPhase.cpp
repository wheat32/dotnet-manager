#include "operationPhase.h"

#include <QCoreApplication>
#include <QRegularExpression>

namespace
{
// Marker to phase, in the order the script emits them. Substring matching
// rather than exact lines, because the surrounding text carries versions and
// URLs that differ every run.
struct PhaseMarker
{
    const char* marker;
    const char* phase;
};

constexpr PhaseMarker PHASE_MARKERS[] = {
    // dotnet-install.sh
    {"Calling: get_normalized_architecture", QT_TRANSLATE_NOOP("OperationPhase", "Checking your system")},
    {"Calling: resolve_installation_path", QT_TRANSLATE_NOOP("OperationPhase", "Checking your system")},
    {"Constructed primary named payload URL", QT_TRANSLATE_NOOP("OperationPhase", "Finding the download")},
    {"Calling: get_specific_version_from_version", QT_TRANSLATE_NOOP("OperationPhase", "Resolving the version")},
    {"Attempting to download", QT_TRANSLATE_NOOP("OperationPhase", "Downloading")},
    {"Calling: downloadcurl", QT_TRANSLATE_NOOP("OperationPhase", "Downloading")},
    {"Calling: downloadwget", QT_TRANSLATE_NOOP("OperationPhase", "Downloading")},
    {"Extracting archive", QT_TRANSLATE_NOOP("OperationPhase", "Extracting")},
    {"Calling: extract_dotnet_package", QT_TRANSLATE_NOOP("OperationPhase", "Extracting")},
    {"Calling: copy_files_or_dirs_from_list", QT_TRANSLATE_NOOP("OperationPhase", "Installing files")},
    {"Calling: validate_remote_local_file_sizes", QT_TRANSLATE_NOOP("OperationPhase", "Verifying the download")},
    {"Checking installation", QT_TRANSLATE_NOOP("OperationPhase", "Checking the installation")},
    {"Installation finished successfully", QT_TRANSLATE_NOOP("OperationPhase", "Finishing up")},

    // dotnet workload
    {"Installing workload", QT_TRANSLATE_NOOP("OperationPhase", "Installing workload")},
    {"Downloading", QT_TRANSLATE_NOOP("OperationPhase", "Downloading")},
    {"Uninstalling", QT_TRANSLATE_NOOP("OperationPhase", "Uninstalling")},

    // Package managers, for a removal handed to one of them.
    {"Packages (", QT_TRANSLATE_NOOP("OperationPhase", "Removing packages")},
    {"removing ", QT_TRANSLATE_NOOP("OperationPhase", "Removing packages")},
    {"Removing ", QT_TRANSLATE_NOOP("OperationPhase", "Removing packages")},
};

// "Remote file <url> size is 195090683 bytes."
const QRegularExpression& remoteSizeRe()
{
    static const QRegularExpression re(QStringLiteral("size is (\\d+) bytes"));
    return re;
}
} // namespace

namespace OperationPhase
{
QString generic()
{
    return QCoreApplication::translate("OperationPhase", "Working");
}

QString fromOutputLine(const QString& line)
{
    for (const PhaseMarker& entry : PHASE_MARKERS)
    {
        if (line.contains(QLatin1String(entry.marker), Qt::CaseInsensitive))
        {
            return QCoreApplication::translate("OperationPhase", entry.phase);
        }
    }
    return {};
}

qint64 downloadBytesFromLine(const QString& line)
{
    const QRegularExpressionMatch match = remoteSizeRe().match(line);
    if (match.hasMatch() == false)
    {
        return -1;
    }

    bool ok = false;
    const qint64 bytes = match.captured(1).toLongLong(&ok);
    return ok ? bytes : -1;
}
} // namespace OperationPhase

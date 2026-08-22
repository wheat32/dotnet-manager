#pragma once

#include <QString>

// ---------------------------------------------------------------------------
// Turns a line of child-process output into a friendly description of what is
// happening, for the progress label.
//
// dotnet-install.sh reports no percentage and no step count, so there is
// nothing to drive a determinate bar from - only markers in its verbose
// output saying which stage it reached. Those markers are Microsoft's and can
// change, so an unrecognized line never clears the label: whatever was last
// recognized stays, and a generic description covers a run whose output this
// has never seen.
// ---------------------------------------------------------------------------
namespace OperationPhase
{
// The description to show before any output has arrived, and for output that
// matches nothing known. No trailing dots: the caller animates those.
QString generic();

// The phase `line` indicates, or an empty string when it says nothing about
// progress. Callers keep the previous phase when this returns empty.
QString fromOutputLine(const QString& line);

// Size in bytes of the download `line` announces, or -1. Lets the label say
// how large the download is, which is the one number this output does give.
qint64 downloadBytesFromLine(const QString& line);
} // namespace OperationPhase

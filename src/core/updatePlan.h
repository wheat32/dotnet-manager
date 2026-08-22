#pragma once

#include "installRunner.h"
#include "installedCatalog.h"

#include <QList>
#include <QString>

// ---------------------------------------------------------------------------
// One line of an "update everything" plan: what is installed now, what it
// would become, and how to get there.
//
// A change carrying a skipReason is listed for the user but not performed.
// ---------------------------------------------------------------------------
struct PlannedChange
{
    InstalledComponent current;
    DotnetVersion target;
    InstallRequest request;
    // Non-empty means this row is listed but not performed.
    QString skipReason;

    [[nodiscard]] bool isActionable() const { return skipReason.isEmpty(); }
    // ".NET SDK" / "ASP.NET Core Runtime" and friends.
    [[nodiscard]] QString componentLabel() const;
};

using UpdatePlan = QList<PlannedChange>;

// How many changes in `plan` would actually run.
int actionableCount(const UpdatePlan& plan);

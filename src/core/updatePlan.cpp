#include "updatePlan.h"

#include "dotnetPaths.h"

#include <QCoreApplication>

QString PlannedChange::componentLabel() const
{
    if (current.kind == ComponentKind::Sdk)
    {
        return QCoreApplication::translate("PlannedChange", ".NET SDK");
    }
    return DotnetPaths::frameworkDisplayName(current.frameworkName);
}

int actionableCount(const UpdatePlan& plan)
{
    int count = 0;
    for (const PlannedChange& change : plan)
    {
        if (change.isActionable())
        {
            ++count;
        }
    }
    return count;
}

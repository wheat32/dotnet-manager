#pragma once

#include "../core/updatePlan.h"

#include <QDialog>

class QTableWidget;

// ---------------------------------------------------------------------------
// Confirms an "update everything" run by showing exactly what will change,
// one row per component, before anything is downloaded. Components that will
// be left alone are listed greyed out, with the reason in place of a target
// version.
// ---------------------------------------------------------------------------
class UpdatePlanDialog : public QDialog
{
    Q_OBJECT

public:
    UpdatePlanDialog(const UpdatePlan& plan, QWidget* parent = nullptr);

private:
    void fillTable(const UpdatePlan& plan) const;

    QTableWidget* m_table = nullptr;
};

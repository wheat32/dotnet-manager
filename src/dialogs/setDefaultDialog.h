#pragma once

#include "../core/dotnetVersion.h"

#include <QDialog>

class QComboBox;
class QLabel;

// ---------------------------------------------------------------------------
// Asks how strictly a default-SDK choice should be held.
//
// This is a dialog rather than a one-click action because the roll-forward
// policy has real consequences: "disable" will break the moment a patch
// release lands and the pinned build is superseded, and a user who picks it
// should have been told so first.
//
// There is no scope to choose. The pin is always ~/global.json - see
// DefaultSdk for why a machine-wide option is not offered.
// ---------------------------------------------------------------------------
class SetDefaultDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SetDefaultDialog(const DotnetVersion& version, QWidget* parent = nullptr);

    [[nodiscard]] QString rollForward() const;

private:
    void updateExplanation() const;

    DotnetVersion m_version;
    QComboBox* m_rollForward = nullptr;
    QLabel* m_explanation = nullptr;
};

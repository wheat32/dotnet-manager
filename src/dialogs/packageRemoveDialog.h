#pragma once

#include "../core/packageManager.h"

#include <QDialog>
#include <QList>
#include <QString>

class QCheckBox;
class QListWidget;
class QLabel;
class QPushButton;

// ---------------------------------------------------------------------------
// Removing a version the distribution installed is the package manager's job,
// not this app's. This dialog names the package, shows the exact command for
// every package manager on the machine, and runs the one the user picks.
//
// The command is shown rather than described because it is the thing being
// authorized: agreeing to "remove dotnet-sdk-8.0" without seeing whether that
// is `pacman -R` or `pacman -Rns` is agreeing to something different.
// ---------------------------------------------------------------------------
class PackageRemoveDialog : public QDialog
{
    Q_OBJECT

public:
    // Several packages are removed in one command, which is one prompt
    // rather than one per package.
    PackageRemoveDialog(const QStringList& packageNames, const QString& componentSummary,
                        QWidget* parent = nullptr);

    // The command to run, empty when the chosen tool cannot be driven from
    // here or nothing was chosen.
    [[nodiscard]] QStringList command() const;
    [[nodiscard]] bool needsRoot() const;
    // Environment the chosen tool needs to stay non-interactive.
    [[nodiscard]] QStringList environment() const;

private:
    void selectionChanged();

    QStringList m_packageNames;
    QList<PackageManagerInfo> m_managers;

    QListWidget* m_list = nullptr;
    QCheckBox* m_withDependencies = nullptr;
    QLabel* m_commandLabel = nullptr;
    QLabel* m_warning = nullptr;
    QPushButton* m_ok = nullptr;
    QPushButton* m_copy = nullptr;
};

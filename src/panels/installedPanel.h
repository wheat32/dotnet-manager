#pragma once

#include "../core/installedCatalog.h"

#include <QList>
#include <QWidget>

class QLabel;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

// ---------------------------------------------------------------------------
// What is installed under the .NET root, grouped by SDK and by shared
// framework.
//
// Two things this view has to make obvious, because getting either wrong
// wastes the user's time:
//
//   - Which SDK is actually the default. It is marked in bold and tagged, and
//     the tag comes from asking `dotnet` rather than from guessing at the
//     roll-forward rules.
//   - Which versions the distribution owns. Those cannot be removed here at
//     all, so they carry the package name and a lock, and Remove is disabled
//     rather than failing after the fact.
// ---------------------------------------------------------------------------
class InstalledPanel : public QWidget
{
    Q_OBJECT

public:
    explicit InstalledPanel(QWidget* parent = nullptr);

    // Re-reads the disk and the package database. Blocking, but on the order
    // of one package-manager query.
    void refresh();

signals:
    // The user asked to remove one or more components. Versions the package
    // manager owns are included: the main window hands those to the package
    // manager rather than deleting their files.
    void removeRequested(const QList<InstalledComponent>& components);
    // The user asked to change which SDK is the default.
    void setDefaultRequested(const InstalledComponent& component);
    void clearDefaultRequested();

private:
    void buildUi();
    void rebuildTree() const;
    void updateButtons() const;
    void refreshIcons() const;

    // The component behind the current row, or nullptr when a group header or
    // nothing is selected.
    [[nodiscard]] const InstalledComponent* selectedComponent() const;
    // Every selected component. Ctrl-click selects more than one, and the
    // only action that makes sense for a set is removal.
    [[nodiscard]] QList<InstalledComponent> selectedComponents() const;

    QTreeWidget* m_tree = nullptr;
    QLabel* m_summary = nullptr;
    QLabel* m_rootLabel = nullptr;
    QPushButton* m_setDefault = nullptr;
    QPushButton* m_clearDefault = nullptr;
    QPushButton* m_remove = nullptr;

    QList<InstalledComponent> m_components;
    DotnetVersion m_defaultSdk;
    QString m_defaultError;
};

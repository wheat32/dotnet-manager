#pragma once

#include "../core/dotnetVersion.h"
#include "../core/installRunner.h"

#include <QDialog>
#include <QList>

class QCheckBox;
class QPushButton;

// One installable component offered by the dialog.
struct SelectableComponent
{
    // ".NET SDK", "ASP.NET Core Runtime" - taken from the release data, not
    // from a list written here.
    QString label;
    DotnetVersion version;
    InstallRequest request;
    bool checkedByDefault = false;
    // Shown directly beneath this component's checkbox, when it needs a word
    // of explanation. Empty for most.
    QString hint;
};

// ---------------------------------------------------------------------------
// Asks which parts of a .NET release to install. A channel ships an SDK and
// one or more runtimes, and which of them someone wants is not something this
// app can infer: a build machine wants the SDK, a server wants only the
// runtime its app targets.
// ---------------------------------------------------------------------------
class ComponentSelectDialog : public QDialog
{
    Q_OBJECT

public:
    ComponentSelectDialog(const QString& heading, const QList<SelectableComponent>& components,
                          QWidget* parent = nullptr);

    [[nodiscard]] QList<InstallRequest> selected() const;

private:
    void updateOkState() const;

    QList<SelectableComponent> m_components;
    QList<QCheckBox*> m_boxes;
    QPushButton* m_ok = nullptr;
};

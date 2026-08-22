#include "componentSelectDialog.h"

#include "../themeManager.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace
{
constexpr int DIALOG_WIDTH = 480;

// A hint belongs to the checkbox above it, so it sits close to it, and the
// gap between one component and the next is what separates the groups.
constexpr int HINT_GAP = 3;
constexpr int COMPONENT_GAP = 12;

// Lines a hint up under the text of the checkbox it belongs to rather than
// under the box itself.
constexpr int HINT_INDENT = 22;

// A word-wrapped QLabel reports its sizeHint for the unwrapped single-line
// width, so a dialog laid out around one comes out too short for the text it
// actually renders. Giving the label the height its wrapped text needs fixes
// the dialog's own sizeHint, which is better than pinning the dialog to a
// guessed height. (QLayout::SetMinimumSize is not the fix: it overwrites the
// widget's minimum size and makes the dialog smaller instead.)
constexpr int HINT_WIDTH_SLACK = 48;
} // namespace

ComponentSelectDialog::ComponentSelectDialog(const QString& heading,
                                             const QList<SelectableComponent>& components,
                                             QWidget* parent)
    : QDialog(parent), m_components(components)
{
    setWindowTitle(tr("Install"));
    setObjectName(QStringLiteral("componentSelectDialog"));
    setMinimumWidth(DIALOG_WIDTH);

    const DensityMetrics& metrics = ThemeManager::instance().metrics();

    QVBoxLayout* root = new QVBoxLayout(this);
    root->setSpacing(metrics.dialogSpacing);

    QLabel* title = new QLabel(heading, this);
    title->setObjectName(QStringLiteral("sectionLabel"));
    title->setWordWrap(true);
    root->addWidget(title);

    // Spacing is applied per gap rather than uniformly: the dialog's own
    // spacing between a checkbox and its hint would read as two unrelated
    // rows.
    QVBoxLayout* componentRows = new QVBoxLayout();
    componentRows->setContentsMargins(0, 0, 0, 0);
    componentRows->setSpacing(0);

    for (qsizetype i = 0; i < m_components.size(); ++i)
    {
        const SelectableComponent& component = m_components.at(i);

        if (i > 0)
        {
            componentRows->addSpacing(COMPONENT_GAP);
        }

        QCheckBox* box =
            new QCheckBox(tr("%1 %2").arg(component.label, component.version.toString()), this);
        box->setChecked(component.checkedByDefault);
        connect(box, &QCheckBox::toggled, this, [this]
        {
            updateOkState();
        });
        componentRows->addWidget(box);
        m_boxes.append(box);

        if (component.hint.isEmpty())
        {
            continue;
        }

        QHBoxLayout* hintRow = new QHBoxLayout();
        hintRow->setContentsMargins(0, 0, 0, 0);
        hintRow->addSpacing(HINT_INDENT);

        QLabel* hint = new QLabel(component.hint, this);
        hint->setObjectName(QStringLiteral("hintLabel"));
        hint->setWordWrap(true);
        hint->setMinimumHeight(
            hint->heightForWidth(DIALOG_WIDTH - HINT_INDENT - HINT_WIDTH_SLACK));
        hintRow->addWidget(hint, 1);

        componentRows->addSpacing(HINT_GAP);
        componentRows->addLayout(hintRow);
    }

    root->addLayout(componentRows);

    QDialogButtonBox* buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_ok = buttons->button(QDialogButtonBox::Ok);
    m_ok->setText(tr("Install"));
    m_ok->setObjectName(QStringLiteral("primaryButton"));
    // Confirming is the expected answer here, so Enter takes it.
    m_ok->setDefault(true);
    m_ok->setFocus();
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);

    updateOkState();
}

void ComponentSelectDialog::updateOkState() const
{
    bool any = false;
    for (const QCheckBox* box : m_boxes)
    {
        if (box->isChecked())
        {
            any = true;
            break;
        }
    }
    m_ok->setEnabled(any);
}

QList<InstallRequest> ComponentSelectDialog::selected() const
{
    QList<InstallRequest> requests;
    for (qsizetype i = 0; i < m_components.size() && i < m_boxes.size(); ++i)
    {
        if (m_boxes.at(i)->isChecked())
        {
            requests.append(m_components.at(i).request);
        }
    }
    return requests;
}

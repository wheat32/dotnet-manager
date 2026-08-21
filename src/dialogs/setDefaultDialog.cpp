#include "setDefaultDialog.h"

#include "../core/defaultSdk.h"
#include "../themeManager.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QVBoxLayout>

namespace
{
constexpr int DIALOG_WIDTH = 560;
} // namespace

SetDefaultDialog::SetDefaultDialog(const DotnetVersion& version, QWidget* parent)
    : QDialog(parent), m_version(version)
{
    setWindowTitle(tr("Set default SDK"));
    setObjectName(QStringLiteral("setDefaultDialog"));
    setMinimumWidth(DIALOG_WIDTH);

    const DensityMetrics& metrics = ThemeManager::instance().metrics();

    QVBoxLayout* root = new QVBoxLayout(this);
    root->setSpacing(metrics.dialogSpacing);

    QLabel* heading = new QLabel(tr("Make SDK %1 the default").arg(version.toString()), this);
    heading->setObjectName(QStringLiteral("sectionLabel"));
    root->addWidget(heading);

    QLabel* target = new QLabel(
        tr("Writes %1, which applies to everything under your home directory. No administrator "
           "rights are needed, and deleting that one file undoes it.")
            .arg(DefaultSdk::filePath()),
        this);
    target->setObjectName(QStringLiteral("hintLabel"));
    target->setWordWrap(true);
    root->addWidget(target);

    QFormLayout* form = new QFormLayout();
    form->setSpacing(metrics.dialogSpacing);

    m_rollForward = new QComboBox(this);
    const QStringList policies = DefaultSdk::rollForwardPolicies();
    for (const QString& policy : policies)
    {
        m_rollForward->addItem(policy, policy);
    }
    m_rollForward->setCurrentIndex(
        qMax(0, m_rollForward->findData(DefaultSdk::defaultRollForwardPolicy())));
    form->addRow(tr("If that exact build is missing"), m_rollForward);
    root->addLayout(form);

    m_explanation = new QLabel(this);
    m_explanation->setObjectName(QStringLiteral("hintLabel"));
    m_explanation->setWordWrap(true);
    root->addWidget(m_explanation);

    connect(m_rollForward, &QComboBox::currentIndexChanged, this,
            [this] { updateExplanation(); });
    updateExplanation();

    QLabel* footnote = new QLabel(
        tr("A project with its own global.json always wins over this."), this);
    footnote->setObjectName(QStringLiteral("hintLabel"));
    footnote->setWordWrap(true);
    root->addWidget(footnote);

    QDialogButtonBox* buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

void SetDefaultDialog::updateExplanation() const
{
    const QString policy = m_rollForward->currentData().toString();

    // Phrased as what will happen rather than as the schema's own wording,
    // which reads as a specification and not as an answer.
    if (policy == QLatin1String("disable"))
    {
        m_explanation->setText(tr("Nothing else will be accepted. Once %1 is removed or "
                                  "superseded, dotnet commands will fail until this is changed.")
                                   .arg(m_version.toString()));
        return;
    }
    if (policy.startsWith(QLatin1String("latest")))
    {
        m_explanation->setText(tr("The newest installed SDK at or above %1 that fits the policy "
                                  "is used, so patch updates are picked up automatically.")
                                   .arg(m_version.toString()));
        return;
    }
    m_explanation->setText(tr("%1 is used when it is installed; otherwise dotnet moves up to the "
                              "next build the policy allows.")
                               .arg(m_version.toString()));
}

QString SetDefaultDialog::rollForward() const { return m_rollForward->currentData().toString(); }

#include "setDefaultDialog.h"

#include "../appConfig.h"
#include "../core/defaultSdk.h"
#include "../themeManager.h"
#include "../widgets/labelFit.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace
{
constexpr int DIALOG_WIDTH = 560;

// Width a wrapped label actually gets, once the dialog's own margins are
// taken off.
constexpr int WRAP_WIDTH = DIALOG_WIDTH - 48;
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
    fitWrappedLabel(target, WRAP_WIDTH);
    root->addWidget(target);

    QFormLayout* form = new QFormLayout();
    form->setSpacing(metrics.dialogSpacing);

    m_rollForward = new QComboBox(this);
    const QStringList policies = DefaultSdk::rollForwardPolicies();
    for (const QString& policy : policies)
    {
        // The raw value is kept in the item text as well as the data: it is
        // what lands in global.json, so someone reading the file later should
        // be able to match it back to what they picked here.
        m_rollForward->addItem(tr("%1 (%2)").arg(DefaultSdk::rollForwardLabel(policy), policy),
                               policy);
        m_rollForward->setItemData(m_rollForward->count() - 1,
                                   DefaultSdk::rollForwardDescription(policy),
                                   Qt::ToolTipRole);
    }
    // Preselects whatever the user chose in Settings, so the two agree.
    m_rollForward->setCurrentIndex(
        qMax(0, m_rollForward->findData(AppConfig::instance().defaultRollForward())));
    form->addRow(tr("Version matching"), m_rollForward);
    root->addLayout(form);

    m_explanation = new QLabel(this);
    m_explanation->setObjectName(QStringLiteral("hintLabel"));
    m_explanation->setWordWrap(true);
    root->addWidget(m_explanation);

    connect(m_rollForward, &QComboBox::currentIndexChanged, this,
            [this]
            {
                updateExplanation();
            });
    updateExplanation();

    QLabel* docs = new QLabel(this);
    docs->setObjectName(QStringLiteral("hintLabel"));
    docs->setWordWrap(true);
    docs->setTextFormat(Qt::RichText);
    docs->setOpenExternalLinks(true);
    // Inlined rather than set through the palette: a Qt stylesheet reapplies
    // the widget palette, so QPalette::Link is overwritten and the URL renders
    // near-black on the dark theme.
    docs->setText(tr("<a style=\"color:%1;\" href=\"%2\">What these mean</a>")
                      .arg(ThemeManager::instance().accentColor().name(),
                           DefaultSdk::rollForwardDocsUrl()));
    fitWrappedLabel(docs, WRAP_WIDTH);
    root->addWidget(docs);

    QLabel* footnote = new QLabel(
        tr("A project with its own global.json always wins over this."), this);
    footnote->setObjectName(QStringLiteral("hintLabel"));
    footnote->setWordWrap(true);
    fitWrappedLabel(footnote, WRAP_WIDTH);
    root->addWidget(footnote);

    QDialogButtonBox* buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    QPushButton* ok = buttons->button(QDialogButtonBox::Ok);
    ok->setObjectName(QStringLiteral("primaryButton"));
    ok->setDefault(true);
    ok->setFocus();

    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

void SetDefaultDialog::updateExplanation() const
{
    const QString policy = m_rollForward->currentData().toString();
    // Refitted on every change: the policies do not all wrap to the same
    // number of lines.
    const auto setExplanation = [this](const QString& text)
    {
        m_explanation->setText(text);
        fitWrappedLabel(m_explanation, WRAP_WIDTH);
    };

    // Phrased as what will happen rather than as the schema's own wording,
    // which reads as a specification and not as an answer.
    if (policy == QLatin1String("disable"))
    {
        setExplanation(tr("Nothing else will be accepted. Once %1 is removed or "
                                  "superseded, dotnet commands will fail until this is changed.")
                             .arg(m_version.toString()));
        return;
    }
    if (policy.startsWith(QLatin1String("latest")))
    {
        setExplanation(tr("The newest installed SDK at or above %1 that fits the policy "
                          "is used, so patch updates are picked up automatically.")
                           .arg(m_version.toString()));
        return;
    }
    setExplanation(tr("%1 is used when it is installed; otherwise dotnet moves up to the "
                      "next build the policy allows.")
                       .arg(m_version.toString()));
}

QString SetDefaultDialog::rollForward() const { return m_rollForward->currentData().toString(); }

#include "aboutDialog.h"

#include "../appVersion.h"
#include "../core/dotnetPaths.h"
#include "../iconUtils.h"
#include "../themeManager.h"

#include <QDialogButtonBox>
#include <QLabel>
#include <QScrollArea>
#include <QVBoxLayout>

namespace
{
constexpr int LOGO_PIXELS  = 64;
constexpr int DIALOG_WIDTH = 560;

// The blurb is several paragraphs and grows every time something is worth
// explaining, so it gets a fixed slice of the dialog and scrolls inside it
// rather than pushing the credits and the Close button off the bottom.
constexpr int BLURB_MIN_HEIGHT = 150;
constexpr int BLURB_MAX_HEIGHT = 260;

constexpr const char* PROJECT_URL = "https://github.com/wheat32/dotnet-manager";
constexpr const char* AUTHOR_URL  = "https://github.com/wheat32";
constexpr const char* BOOTSTRAP_ICONS_URL = "https://icons.getbootstrap.com";
constexpr const char* GLOBAL_JSON_DOCS_URL = "https://learn.microsoft.com/dotnet/core/tools/global-json";
constexpr const char* RELEASE_METADATA_URL = "https://github.com/dotnet/core/tree/main/release-notes";
} // namespace

AboutDialog::AboutDialog(QWidget* parent) : QDialog(parent)
{
    setWindowTitle(tr("About .NET Manager"));
    setObjectName(QStringLiteral("aboutDialog"));
    setMinimumWidth(DIALOG_WIDTH);

    QVBoxLayout* root = new QVBoxLayout(this);
    root->setSpacing(ThemeManager::instance().metrics().dialogSpacing);

    m_logo = new QLabel(this);
    m_logo->setAlignment(Qt::AlignCenter);
    root->addWidget(m_logo);

    QLabel* name = new QLabel(tr(".NET Manager"), this);
    name->setObjectName(QStringLiteral("sectionLabel"));
    name->setAlignment(Qt::AlignCenter);
    root->addWidget(name);

    QLabel* version = new QLabel(tr("Version %1").arg(AppVersion::displayVersion()), this);
    version->setObjectName(QStringLiteral("mutedLabel"));
    version->setAlignment(Qt::AlignCenter);
    root->addWidget(version);

    QScrollArea* blurbScroll = new QScrollArea(this);
    blurbScroll->setObjectName(QStringLiteral("aboutBlurbScroll"));
    blurbScroll->setWidgetResizable(true);
    blurbScroll->setFrameShape(QFrame::NoFrame);
    blurbScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    blurbScroll->setMinimumHeight(BLURB_MIN_HEIGHT);
    blurbScroll->setMaximumHeight(BLURB_MAX_HEIGHT);

    m_blurb = new QLabel(blurbScroll);
    m_blurb->setWordWrap(true);
    m_blurb->setTextFormat(Qt::RichText);
    m_blurb->setOpenExternalLinks(true);
    // Top-aligned, or a blurb shorter than the viewport floats in its middle.
    m_blurb->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_blurb->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);

    blurbScroll->setWidget(m_blurb);
    root->addWidget(blurbScroll, 1);

    QLabel* creditsTitle = new QLabel(tr("Credits"), this);
    creditsTitle->setObjectName(QStringLiteral("sectionLabel"));
    root->addWidget(creditsTitle);

    m_credits = new QLabel(this);
    m_credits->setWordWrap(true);
    m_credits->setTextFormat(Qt::RichText);
    m_credits->setOpenExternalLinks(true);
    root->addWidget(m_credits);

    QLabel* built = new QLabel(tr("Built with Qt %1").arg(QLatin1String(qVersion())), this);
    built->setObjectName(QStringLiteral("mutedLabel"));
    root->addWidget(built);

    QDialogButtonBox* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
    root->addWidget(buttons);

    // Filled in only once every label above exists: both refresh helpers
    // write into members, so calling them mid-construction would dereference
    // one that has not been created yet.
    refreshTheming();
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this,
            [this]
            {
                refreshTheming();
            });
}

void AboutDialog::refreshTheming() const
{
    refreshLogo();
    refreshBlurb();
}

void AboutDialog::refreshBlurb() const
{
    // The link color has to be inlined: a Qt stylesheet reapplies the widget
    // palette, so setting QPalette::Link is overwritten and the URL renders
    // near-black on the dark theme.
    const QString linkColor = ThemeManager::instance().accentColor().name();

    m_blurb->setText(
        tr("<p>Installs, removes and switches between .NET SDKs and runtimes in "
           "<code>%1</code>, on any Linux distribution.</p>"
           "<p>Installs go through Microsoft's own <code>dotnet-install.sh</code>, and the list "
           "of what is available comes from the "
           "<a style=\"color:%2;\" href=\"%3\">.NET release metadata</a>. Versions your "
           "distribution's package manager installed are shown read-only, because removing them "
           "here would leave the package database describing files that are gone.</p>"
           "<p>The default SDK is chosen with a "
           "<a style=\"color:%2;\" href=\"%4\">global.json</a> file, which is the only mechanism "
           ".NET offers for it.</p>"
           "<p><a style=\"color:%2;\" href=\"%5\">%5</a></p>")
            .arg(DotnetPaths::installRoot(), linkColor, QLatin1String(RELEASE_METADATA_URL),
                 QLatin1String(GLOBAL_JSON_DOCS_URL), QLatin1String(PROJECT_URL)));

    m_credits->setText(tr("<p>Written by <a style=\"color:%1;\" href=\"%2\">wheat32</a>.</p>"
                          "<p>Interface icons are "
                          "<a style=\"color:%1;\" href=\"%3\">Bootstrap Icons</a>, "
                          "used under the MIT license.</p>")
                           .arg(linkColor, QLatin1String(AUTHOR_URL),
                                QLatin1String(BOOTSTRAP_ICONS_URL)));
}

void AboutDialog::refreshLogo() const
{
    m_logo->setPixmap(IconUtils::themedPixmap(QStringLiteral(":/assets/app-icon.svg"),
                                              ThemeManager::instance().accentColor(),
                                              {LOGO_PIXELS, LOGO_PIXELS}));
}

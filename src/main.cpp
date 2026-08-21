#include "appConfig.h"
#include "appVersion.h"
#include "debug.h"
#include "fileLogger.h"
#include "mainWindow.h"
#include "themeManager.h"
#include "uiDensity.h"

#include "core/dotnetPaths.h"
#include "core/defaultSdk.h"
#include "core/elevation.h"
#include "core/installRunner.h"
#include "core/packageManager.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QFile>
#include <QIcon>
#include <QLibraryInfo>
#include <QLocale>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTranslator>

namespace
{
constexpr const char* ORGANIZATION_NAME = "wheat32";
constexpr const char* APPLICATION_NAME = "dotnet-manager";
constexpr const char* APPLICATION_DISPLAY_NAME = ".NET Manager";
constexpr const char* DESKTOP_FILE_NAME = "io.github.wheat32.DotnetManager";

constexpr const char* TRANSLATION_PREFIX = "dotnet-manager";
constexpr const char* TRANSLATION_DIR = ":/i18n";
constexpr const char* TRANSLATION_SEPARATOR = "_";

// How the app was packaged. It changes what the app can reach - a Flatpak has
// to go through the host, an AppImage carries its own libraries - so it is the
// first thing worth knowing about a report that something did not work.
QString packageTypeName()
{
    if (Elevation::insideFlatpak())
    {
        return QStringLiteral("Flatpak");
    }
    if (qEnvironmentVariableIsSet("APPIMAGE") || qEnvironmentVariableIsSet("APPDIR"))
    {
        return QStringLiteral("AppImage");
    }
    if (qEnvironmentVariableIsSet("SNAP"))
    {
        return QStringLiteral("Snap");
    }
    return QStringLiteral("native");
}

QString privilegeSummary()
{
    if (Elevation::runningAsRoot())
    {
        return QStringLiteral("running as root (pkexec unused)");
    }
    if (DotnetPaths::installRootNeedsElevation() == false)
    {
        return QStringLiteral("not needed (install root is writable)");
    }
    return Elevation::pkexecAvailable()
               ? QStringLiteral("via pkexec")
               : QStringLiteral("UNAVAILABLE - pkexec was not found");
}

// Loads the translation matching the system locale, if one was built. An
// absent .qm is normal rather than an error: the source strings are already
// American English, which is what an untranslated build shows.
QString installTranslator()
{
    static QTranslator translator;

    const QLocale locale = QLocale::system();
    QString loaded;
    if (translator.load(locale, QString::fromLatin1(TRANSLATION_PREFIX),
                        QString::fromLatin1(TRANSLATION_SEPARATOR),
                        QString::fromLatin1(TRANSLATION_DIR)))
    {
        QApplication::installTranslator(&translator);
        loaded = translator.filePath();
    }

    // Qt's own strings - the ones in file dialogs and message boxes - are
    // translated separately from the app's.
    static QTranslator qtTranslator;
    if (qtTranslator.load(locale, QStringLiteral("qtbase"), QStringLiteral("_"),
                          QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
    {
        QApplication::installTranslator(&qtTranslator);
    }

    return loaded;
}

// Everything a bug report needs and cannot be guessed from a screenshot.
void logStartupDiagnostics(const QString& loadedTranslation)
{
    DBG_APP(QStringLiteral("=== .NET Manager starting ==="));

    // Probed inside the banner rather than above it: detect() logs a line of
    // its own, and it belongs in the block rather than ahead of the header.
    const PackageManagerInfo& packageManager = PackageManager::detect();
    const QString installScript = InstallRunner::bundledScriptPath();
    DBG_APP(QStringLiteral("App version        : ") + AppVersion::displayVersion());
    DBG_APP(QStringLiteral("Qt version         : ") + QString::fromLatin1(qVersion()));
    DBG_APP(QStringLiteral("Package type       : ") + packageTypeName());
    DBG_APP(QStringLiteral("OS                 : ") + QSysInfo::prettyProductName());
    DBG_APP(QStringLiteral("Kernel             : ") + QSysInfo::kernelVersion());
    DBG_APP(QStringLiteral("CPU arch           : ") + QSysInfo::currentCpuArchitecture());
    DBG_APP(QStringLiteral("dotnet arch        : ") + DotnetPaths::currentArchitecture());
    DBG_APP(QStringLiteral("Locale             : ") + QLocale::system().name());
    DBG_APP(QStringLiteral("Config dir         : ")
            + QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
            + QStringLiteral("/") + QString::fromLatin1(APPLICATION_NAME));
    DBG_APP(QStringLiteral("Install root       : ") + DotnetPaths::installRoot());
    DBG_APP(QStringLiteral("dotnet command     : ")
            + (DotnetPaths::resolveDotnetExecutable().isEmpty()
                   ? QStringLiteral("not found")
                   : DotnetPaths::resolveDotnetExecutable()));
    DBG_APP(QStringLiteral("Package manager    : ")
            + (packageManager.isValid() ? packageManager.displayName
                                        : QStringLiteral("none detected")));
    DBG_APP(QStringLiteral("Ownership queries  : ")
            + (packageManager.queryProgram.isEmpty() ? QStringLiteral("unavailable")
                                                     : packageManager.queryProgram));
    DBG_APP(QStringLiteral("Admin rights       : ") + privilegeSummary());
    DBG_APP(QStringLiteral("Install script     : ")
            + (installScript.isEmpty()
                   ? QStringLiteral("embedded (extracted on first install)")
                   : installScript));
    DBG_APP(QStringLiteral("Default SDK pin    : ") + DefaultSdk::filePath());
    DBG_APP(QStringLiteral("Translation        : ")
            + (loadedTranslation.isEmpty() ? QStringLiteral("none (source strings)")
                                           : loadedTranslation));
    DBG_APP(QStringLiteral("============================="));
}
} // namespace

int main(int argc, char* argv[])
{
    const QApplication app(argc, argv);

    QCoreApplication::setOrganizationName(QString::fromLatin1(ORGANIZATION_NAME));
    QCoreApplication::setApplicationName(QString::fromLatin1(APPLICATION_NAME));
    QCoreApplication::setApplicationVersion(AppVersion::version());
    QGuiApplication::setApplicationDisplayName(QString::fromLatin1(APPLICATION_DISPLAY_NAME));
    QGuiApplication::setDesktopFileName(QString::fromLatin1(DESKTOP_FILE_NAME));
    QGuiApplication::setWindowIcon(QIcon(QStringLiteral(":/assets/app-icon.svg")));

    // Parsed before anything else is set up so --version stays usable when the
    // config, the theme or the .NET root are in a state that would otherwise
    // get in the way. It exits the process for --help and --version.
    QCommandLineParser parser;
    parser.setApplicationDescription(
        QCoreApplication::translate("main", "Install and switch between .NET SDKs and runtimes."));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.process(app);

    const AppConfig& config = AppConfig::instance();

    // Logging is turned on before anything is logged, so the first lines of a
    // session land in the file rather than only on the terminal.
    FileLogger::instance().setEnabled(config.logToFile());

    logStartupDiagnostics(installTranslator());
    config.logLoadedConfig();

    ThemeManager::instance().apply(
        config.theme(), uiDensityFromKey(config.densityKey()).value_or(UiDensity::Default));

    MainWindow window;
    window.show();

    return QApplication::exec();
}

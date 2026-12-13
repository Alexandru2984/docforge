#include "app/Application.h"

#include <QApplication>
#include <QCoreApplication>
#include <QLibraryInfo>
#include <QLocale>
#include <QStyleHints>
#include <QTranslator>

#include "core/AppPaths.h"
#include "core/Database.h"
#include "workflow/Workflow.h"
#include "core/Settings.h"

static void initDocForgeResources()
{
    Q_INIT_RESOURCE(docforge);
    Q_INIT_RESOURCE(translations);
}

namespace df {

Application::Application(QApplication &application, QObject *parent)
    : QObject(parent), m_application(application)
{
}

Application::~Application()
{
    delete m_database;
    m_database = nullptr;
}

QString Application::version()
{
    return QStringLiteral(DOCFORGE_DESKTOP_VERSION);
}

bool Application::initialize(QString *error)
{
    initDocForgeResources();

    QString directoryError;
    if (!AppPaths::ensureDirs(&directoryError)) {
        if (error)
            *error = directoryError;
        return false;
    }

    m_theme = Settings::theme();
    m_language = Settings::language();
    applyTheme();
    installTranslators();

    m_database = new Database;
    QString databaseError;
    if (!m_database->open(AppPaths::databasePath(), &databaseError)) {
        m_startupWarning =
            tr("Local history is unavailable: %1").arg(databaseError);
        delete m_database;
        m_database = nullptr;
    } else {
        const int interrupted = m_database->markInterruptedJobs();
        if (interrupted > 0) {
            m_startupWarning += (m_startupWarning.isEmpty() ? QString()
                                                            : QStringLiteral("\n")) +
                                tr("%1 interrupted job(s) were recorded from the previous session.")
                                    .arg(interrupted);
        }
    }

    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this,
            [this] {
                if (m_theme == ThemeMode::System)
                    applyTheme();
            });
    return true;
}

ThemeMode Application::theme() const
{
    return m_theme;
}

void Application::setTheme(ThemeMode mode)
{
    if (m_theme == mode)
        return;
    m_theme = mode;
    Settings::setTheme(mode);
    applyTheme();
    emit themeChanged();
}

void Application::applyTheme()
{
    df::applyTheme(m_application, m_theme);
}

QString Application::language() const
{
    return m_language;
}

QString Application::effectiveLanguage() const
{
    if (m_language == QLatin1String("ro"))
        return QStringLiteral("ro");
    if (m_language == QLatin1String("en"))
        return QStringLiteral("en");
    return QLocale::system().language() == QLocale::Romanian
               ? QStringLiteral("ro")
               : QStringLiteral("en");
}

void Application::installTranslators()
{
    if (m_translator) {
        QCoreApplication::removeTranslator(m_translator);
        delete m_translator;
        m_translator = nullptr;
    }
    if (effectiveLanguage() != QLatin1String("ro"))
        return;
    auto *translator = new QTranslator(this);
    if (translator->load(QStringLiteral(":/i18n/docforge_ro.qm"))) {
        m_translator = translator;
        QCoreApplication::installTranslator(translator);
    } else {
        delete translator;
    }
}

void Application::setLanguage(const QString &language)
{
    const QString normalized =
        language == QLatin1String("ro") || language == QLatin1String("en")
            ? language
            : QStringLiteral("system");
    if (m_language == normalized)
        return;
    m_language = normalized;
    Settings::setLanguage(normalized);
    installTranslators();
    reloadWorkflowTranslations();
    emit languageChanged();
}

}  // namespace df

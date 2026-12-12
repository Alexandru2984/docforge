#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QMessageBox>

#include "app/Application.h"
#include "core/Settings.h"
#include "ui/MainWindow.h"

int main(int argc, char *argv[])
{
    QApplication application(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("DocForge"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("docforge.local"));
    QCoreApplication::setApplicationName(QStringLiteral("DocForge Desktop"));
    QCoreApplication::setApplicationVersion(df::Application::version());
    QGuiApplication::setApplicationDisplayName(QStringLiteral("DocForge Desktop"));
    QGuiApplication::setDesktopFileName(QStringLiteral("docforge-desktop"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/docforge.svg")));

    bool startInEditor = false;
    const QStringList rawArguments = application.arguments();
    for (const QString &argument : rawArguments) {
        if (argument == QLatin1String("--edit"))
            startInEditor = true;
        else if (argument.startsWith(QLatin1String("--theme="))) {
            const QString value = argument.mid(8);
            if (value == QLatin1String("dark"))
                df::Settings::setTheme(df::ThemeMode::Dark);
            else if (value == QLatin1String("light"))
                df::Settings::setTheme(df::ThemeMode::Light);
            else if (value == QLatin1String("system"))
                df::Settings::setTheme(df::ThemeMode::System);
        } else if (argument.startsWith(QLatin1String("--language="))) {
            const QString value = argument.mid(11);
            df::Settings::setLanguage(value);
        }
    }

    df::Application app(application);
    QString error;
    if (!app.initialize(&error)) {
        QMessageBox::critical(nullptr, QObject::tr("DocForge Desktop"), error);
        return 1;
    }

    df::MainWindow window(app);
    if (!app.startupWarning().isEmpty())
        window.showWarning(app.startupWarning());
    window.show();

    QStringList arguments = application.arguments();
    arguments.removeFirst();
    QStringList files;
    for (const QString &argument : arguments) {
        if (argument.startsWith(QLatin1Char('-')))
            continue;
        if (QFileInfo(argument).isFile())
            files.append(QFileInfo(argument).absoluteFilePath());
    }
    if (!files.isEmpty())
        window.openPaths(files);
    if (startInEditor)
        window.activateEditorForCurrentTab();

    return application.exec();
}

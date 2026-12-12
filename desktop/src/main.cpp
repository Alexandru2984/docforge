#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QMessageBox>

#include "app/Application.h"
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

    return application.exec();
}

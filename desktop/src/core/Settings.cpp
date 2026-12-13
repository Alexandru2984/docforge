#include "core/Settings.h"

#include <QDir>
#include <QSettings>

#include "core/AppPaths.h"

namespace df {
namespace {

QSettings store()
{
    if (!qEnvironmentVariable("DOCFORGE_DESKTOP_HOME").trimmed().isEmpty())
        return QSettings(QDir(AppPaths::dataDir()).filePath(QStringLiteral("preferences.ini")),
                         QSettings::IniFormat);
    return QSettings();
}

}  // namespace

QString themeModeToString(ThemeMode mode)
{
    switch (mode) {
    case ThemeMode::Light:
        return QStringLiteral("light");
    case ThemeMode::Dark:
        return QStringLiteral("dark");
    case ThemeMode::System:
    default:
        return QStringLiteral("system");
    }
}

ThemeMode themeModeFromString(const QString &value)
{
    if (value == QLatin1String("light"))
        return ThemeMode::Light;
    if (value == QLatin1String("dark"))
        return ThemeMode::Dark;
    return ThemeMode::System;
}

ThemeMode Settings::theme()
{
    return themeModeFromString(store().value(QStringLiteral("appearance/theme")).toString());
}

void Settings::setTheme(ThemeMode mode)
{
    auto settings = store();
    settings.setValue(QStringLiteral("appearance/theme"), themeModeToString(mode));
}

QString Settings::themeKey()
{
    return themeModeToString(theme());
}

QString Settings::language()
{
    return store().value(QStringLiteral("appearance/language"), QStringLiteral("system")).toString();
}

void Settings::setLanguage(const QString &language)
{
    auto settings = store();
    settings.setValue(QStringLiteral("appearance/language"), language);
}

QString Settings::lastDirectory()
{
    return store().value(QStringLiteral("files/lastDirectory")).toString();
}

void Settings::setLastDirectory(const QString &directory)
{
    auto settings = store();
    settings.setValue(QStringLiteral("files/lastDirectory"), directory);
}

QByteArray Settings::windowGeometry()
{
    return store().value(QStringLiteral("window/geometry")).toByteArray();
}

void Settings::setWindowGeometry(const QByteArray &geometry)
{
    auto settings = store();
    settings.setValue(QStringLiteral("window/geometry"), geometry);
}

QByteArray Settings::windowState()
{
    return store().value(QStringLiteral("window/state")).toByteArray();
}

void Settings::setWindowState(const QByteArray &state)
{
    auto settings = store();
    settings.setValue(QStringLiteral("window/state"), state);
}

bool Settings::showThumbnails()
{
    return store().value(QStringLiteral("window/thumbnails"), true).toBool();
}

void Settings::setShowThumbnails(bool value)
{
    auto settings = store();
    settings.setValue(QStringLiteral("window/thumbnails"), value);
}

bool Settings::showOutline()
{
    return store().value(QStringLiteral("window/outline"), true).toBool();
}

void Settings::setShowOutline(bool value)
{
    auto settings = store();
    settings.setValue(QStringLiteral("window/outline"), value);
}

int Settings::processingConcurrency()
{
    return store().value(QStringLiteral("processing/concurrency"), 2).toInt();
}

void Settings::setProcessingConcurrency(int value)
{
    auto settings = store();
    settings.setValue(QStringLiteral("processing/concurrency"), value);
}

bool Settings::editorShowRulers()
{
    return store().value(QStringLiteral("editor/rulers"), false).toBool();
}

void Settings::setEditorShowRulers(bool value)
{
    auto settings = store();
    settings.setValue(QStringLiteral("editor/rulers"), value);
}

bool Settings::editorShowGrid()
{
    return store().value(QStringLiteral("editor/grid"), false).toBool();
}

void Settings::setEditorShowGrid(bool value)
{
    auto settings = store();
    settings.setValue(QStringLiteral("editor/grid"), value);
}

bool Settings::editorSnapGrid()
{
    return store().value(QStringLiteral("editor/snapGrid"), false).toBool();
}

void Settings::setEditorSnapGrid(bool value)
{
    auto settings = store();
    settings.setValue(QStringLiteral("editor/snapGrid"), value);
}

bool Settings::editorSnapObjects()
{
    return store().value(QStringLiteral("editor/snapObjects"), true).toBool();
}

void Settings::setEditorSnapObjects(bool value)
{
    auto settings = store();
    settings.setValue(QStringLiteral("editor/snapObjects"), value);
}

QString Settings::editorUnit()
{
    return store().value(QStringLiteral("editor/unit"), QStringLiteral("pt")).toString();
}

void Settings::setEditorUnit(const QString &unit)
{
    auto settings = store();
    settings.setValue(QStringLiteral("editor/unit"), unit);
}

void Settings::resetWorkspace()
{
    auto settings = store();
    settings.remove(QStringLiteral("window"));
    settings.remove(QStringLiteral("editor"));
    settings.remove(QStringLiteral("files/lastDirectory"));
    settings.sync();
}

void Settings::sync()
{
    auto settings = store();
    settings.sync();
}

}  // namespace df

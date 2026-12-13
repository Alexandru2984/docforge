#pragma once

#include <QByteArray>
#include <QString>

#include "app/Theme.h"

namespace df {

class Settings
{
public:
    static ThemeMode theme();
    static void setTheme(ThemeMode mode);
    static QString themeKey();

    // "system", "en" or "ro".
    static QString language();
    static void setLanguage(const QString &language);

    static QString lastDirectory();
    static void setLastDirectory(const QString &directory);

    static QByteArray windowGeometry();
    static void setWindowGeometry(const QByteArray &geometry);
    static QByteArray windowState();
    static void setWindowState(const QByteArray &state);

    static bool showThumbnails();
    static void setShowThumbnails(bool value);
    static bool showOutline();
    static void setShowOutline(bool value);

    static int processingConcurrency();
    static void setProcessingConcurrency(int value);

    static bool editorShowRulers();
    static void setEditorShowRulers(bool value);
    static bool editorShowGrid();
    static void setEditorShowGrid(bool value);
    static bool editorSnapGrid();
    static void setEditorSnapGrid(bool value);
    static bool editorSnapObjects();
    static void setEditorSnapObjects(bool value);
    static QString editorUnit();
    static void setEditorUnit(const QString &unit);

    static void resetWorkspace();
    static void sync();
};

QString themeModeToString(ThemeMode mode);
ThemeMode themeModeFromString(const QString &value);

}  // namespace df

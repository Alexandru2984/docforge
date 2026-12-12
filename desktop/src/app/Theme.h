#pragma once

#include <QColor>
#include <QIcon>

class QApplication;

namespace df {

enum class ThemeMode {
    System,
    Light,
    Dark,
};

struct ThemeTokens
{
    QColor window;
    QColor surface;
    QColor surfaceRaised;
    QColor panel;
    QColor border;
    QColor borderStrong;
    QColor text;
    QColor textMuted;
    QColor textDisabled;
    QColor accent;
    QColor accentHover;
    QColor accentSoft;
    QColor danger;
    QColor warning;
    QColor success;
    QColor canvas;
    QColor pageBorder;
    QColor selection;
    bool dark{false};
};

void applyTheme(QApplication &application, ThemeMode mode);
bool isDarkThemeActive();
const ThemeTokens &tokens();

QColor viewerBackground();
QColor pageBorderColor();

}  // namespace df

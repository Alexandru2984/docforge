#pragma once

#include <QColor>

class QApplication;

namespace df {

enum class ThemeMode {
    System,
    Light,
    Dark,
};

void applyTheme(QApplication &application, ThemeMode mode);
bool isDarkThemeActive();
QColor viewerBackground();
QColor pageBorderColor();

}  // namespace df

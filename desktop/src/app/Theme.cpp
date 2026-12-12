#include "app/Theme.h"

#include <QApplication>
#include <QColor>
#include <QGuiApplication>
#include <QPalette>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>

namespace df {
namespace {

bool g_darkActive = false;

QPalette lightPalette()
{
    QPalette palette;
    palette.setColor(QPalette::Window, QColor(0xf4, 0xf5, 0xf7));
    palette.setColor(QPalette::WindowText, QColor(0x1b, 0x1e, 0x22));
    palette.setColor(QPalette::Base, QColor(0xff, 0xff, 0xff));
    palette.setColor(QPalette::AlternateBase, QColor(0xee, 0xf0, 0xf3));
    palette.setColor(QPalette::ToolTipBase, QColor(0xff, 0xff, 0xdd));
    palette.setColor(QPalette::ToolTipText, QColor(0x1b, 0x1e, 0x22));
    palette.setColor(QPalette::Text, QColor(0x1b, 0x1e, 0x22));
    palette.setColor(QPalette::Button, QColor(0xf7, 0xf8, 0xfa));
    palette.setColor(QPalette::ButtonText, QColor(0x1b, 0x1e, 0x22));
    palette.setColor(QPalette::BrightText, QColor(0xb3, 0x26, 0x1e));
    palette.setColor(QPalette::Link, QColor(0x1a, 0x63, 0xc8));
    palette.setColor(QPalette::Highlight, QColor(0x1a, 0x63, 0xc8));
    palette.setColor(QPalette::HighlightedText, QColor(0xff, 0xff, 0xff));
    palette.setColor(QPalette::PlaceholderText, QColor(0x77, 0x7d, 0x85));
    palette.setColor(QPalette::Disabled, QPalette::Text, QColor(0x9a, 0xa0, 0xa6));
    palette.setColor(QPalette::Disabled, QPalette::WindowText, QColor(0x9a, 0xa0, 0xa6));
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(0x9a, 0xa0, 0xa6));
    return palette;
}

QPalette darkPalette()
{
    QPalette palette;
    palette.setColor(QPalette::Window, QColor(0x22, 0x24, 0x27));
    palette.setColor(QPalette::WindowText, QColor(0xe7, 0xe9, 0xec));
    palette.setColor(QPalette::Base, QColor(0x19, 0x1a, 0x1d));
    palette.setColor(QPalette::AlternateBase, QColor(0x25, 0x27, 0x2b));
    palette.setColor(QPalette::ToolTipBase, QColor(0x2d, 0x30, 0x34));
    palette.setColor(QPalette::ToolTipText, QColor(0xe7, 0xe9, 0xec));
    palette.setColor(QPalette::Text, QColor(0xe7, 0xe9, 0xec));
    palette.setColor(QPalette::Button, QColor(0x2a, 0x2d, 0x31));
    palette.setColor(QPalette::ButtonText, QColor(0xe7, 0xe9, 0xec));
    palette.setColor(QPalette::BrightText, QColor(0xff, 0x7b, 0x72));
    palette.setColor(QPalette::Link, QColor(0x6e, 0xa8, 0xfe));
    palette.setColor(QPalette::Highlight, QColor(0x3b, 0x82, 0xf6));
    palette.setColor(QPalette::HighlightedText, QColor(0xff, 0xff, 0xff));
    palette.setColor(QPalette::PlaceholderText, QColor(0x8b, 0x92, 0x9a));
    palette.setColor(QPalette::Disabled, QPalette::Text, QColor(0x6b, 0x71, 0x78));
    palette.setColor(QPalette::Disabled, QPalette::WindowText, QColor(0x6b, 0x71, 0x78));
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(0x6b, 0x71, 0x78));
    return palette;
}

}  // namespace

void applyTheme(QApplication &application, ThemeMode mode)
{
    if (application.style()->objectName() != QLatin1String("fusion"))
        application.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));

    bool dark = false;
    if (mode == ThemeMode::Dark) {
        dark = true;
    } else if (mode == ThemeMode::System) {
        dark = QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
    }

    g_darkActive = dark;
    application.setPalette(dark ? darkPalette() : lightPalette());

    // A small, stable stylesheet keeps the native Fusion look while making
    // toolbars and tab bars feel like a desktop productivity tool.
    application.setStyleSheet(QStringLiteral(
        "QToolBar { border: 0; spacing: 4px; padding: 2px; }"
        "QToolBar::separator { background: palette(mid); width: 1px; margin: 4px 6px; }"
        "QTabBar::tab { padding: 6px 14px; }"
        "QTabWidget::pane { border-top: 1px solid palette(mid); }"
        "QHeaderView::section { padding: 4px 6px; }"
        "QStatusBar { border-top: 1px solid palette(mid); }"));
}

bool isDarkThemeActive()
{
    return g_darkActive;
}

QColor viewerBackground()
{
    return g_darkActive ? QColor(0x1c, 0x1e, 0x21) : QColor(0x5c, 0x61, 0x68);
}

QColor pageBorderColor()
{
    return g_darkActive ? QColor(0x0d, 0x0e, 0x10) : QColor(0x3c, 0x40, 0x45);
}

}  // namespace df

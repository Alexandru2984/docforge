#include "app/Theme.h"

#include <QApplication>
#include <QGuiApplication>
#include <QPalette>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>

namespace df {
namespace {

ThemeTokens g_light;
ThemeTokens g_dark;

void initTokens()
{
    static bool initialized = false;
    if (initialized)
        return;
    initialized = true;

    g_light.window = QColor(0xf2, 0xf3, 0xf6);
    g_light.surface = QColor(0xff, 0xff, 0xff);
    g_light.surfaceRaised = QColor(0xfa, 0xfb, 0xfc);
    g_light.panel = QColor(0xf7, 0xf8, 0xfa);
    g_light.border = QColor(0xdd, 0xe0, 0xe5);
    g_light.borderStrong = QColor(0xc4, 0xc9, 0xd0);
    g_light.text = QColor(0x20, 0x24, 0x2a);
    g_light.textMuted = QColor(0x66, 0x6d, 0x77);
    g_light.textDisabled = QColor(0xa2, 0xa8, 0xb0);
    g_light.accent = QColor(0x2f, 0x6b, 0xd8);
    g_light.accentHover = QColor(0x25, 0x5b, 0xbe);
    g_light.accentSoft = QColor(0xe7, 0xef, 0xfd);
    g_light.danger = QColor(0xc0, 0x39, 0x32);
    g_light.warning = QColor(0xa8, 0x6a, 0x00);
    g_light.success = QColor(0x2d, 0x7d, 0x4f);
    g_light.canvas = QColor(0xe5, 0xe8, 0xed);
    g_light.pageBorder = QColor(0xb9, 0xbe, 0xc6);
    g_light.selection = QColor(0x2f, 0x6b, 0xd8, 90);
    g_light.dark = false;

    g_dark.window = QColor(0x1f, 0x21, 0x25);
    g_dark.surface = QColor(0x27, 0x2a, 0x2f);
    g_dark.surfaceRaised = QColor(0x2c, 0x30, 0x35);
    g_dark.panel = QColor(0x23, 0x26, 0x2b);
    g_dark.border = QColor(0x37, 0x3b, 0x41);
    g_dark.borderStrong = QColor(0x4a, 0x4f, 0x57);
    g_dark.text = QColor(0xe8, 0xea, 0xed);
    g_dark.textMuted = QColor(0x9a, 0xa1, 0xaa);
    g_dark.textDisabled = QColor(0x64, 0x6b, 0x74);
    g_dark.accent = QColor(0x6f, 0xa2, 0xff);
    g_dark.accentHover = QColor(0x8a, 0xb4, 0xff);
    g_dark.accentSoft = QColor(0x2b, 0x3a, 0x52);
    g_dark.danger = QColor(0xf0, 0x7b, 0x72);
    g_dark.warning = QColor(0xe0, 0xb0, 0x54);
    g_dark.success = QColor(0x74, 0xc2, 0x91);
    g_dark.canvas = QColor(0x14, 0x16, 0x19);
    g_dark.pageBorder = QColor(0x0b, 0x0c, 0x0e);
    g_dark.selection = QColor(0x6f, 0xa2, 0xff, 100);
    g_dark.dark = true;
}

QPalette paletteFor(const ThemeTokens &t)
{
    QPalette palette;
    palette.setColor(QPalette::Window, t.window);
    palette.setColor(QPalette::WindowText, t.text);
    palette.setColor(QPalette::Base, t.surface);
    palette.setColor(QPalette::AlternateBase, t.surfaceRaised);
    palette.setColor(QPalette::ToolTipBase, t.surfaceRaised);
    palette.setColor(QPalette::ToolTipText, t.text);
    palette.setColor(QPalette::Text, t.text);
    palette.setColor(QPalette::Button, t.surface);
    palette.setColor(QPalette::ButtonText, t.text);
    palette.setColor(QPalette::BrightText, t.danger);
    palette.setColor(QPalette::Link, t.accent);
    palette.setColor(QPalette::Highlight, t.accent);
    palette.setColor(QPalette::HighlightedText, t.dark ? QColor(0x10, 0x14, 0x1a)
                                                       : QColor(0xff, 0xff, 0xff));
    palette.setColor(QPalette::PlaceholderText, t.textMuted);
    palette.setColor(QPalette::Mid, t.border);
    palette.setColor(QPalette::Midlight, t.surfaceRaised);
    palette.setColor(QPalette::Dark, t.borderStrong);
    palette.setColor(QPalette::Light, t.surface);
    palette.setColor(QPalette::Shadow, t.pageBorder);
    palette.setColor(QPalette::Disabled, QPalette::Text, t.textDisabled);
    palette.setColor(QPalette::Disabled, QPalette::WindowText, t.textDisabled);
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, t.textDisabled);
    palette.setColor(QPalette::Disabled, QPalette::Highlight,
                     t.dark ? QColor(0x3a, 0x40, 0x48)
                            : QColor(0xdd, 0xe1, 0xe7));
    palette.setColor(QPalette::Disabled, QPalette::HighlightedText,
                     t.textDisabled);
    return palette;
}

QString color(const QColor &value)
{
    return QStringLiteral("rgba(%1,%2,%3,%4)")
        .arg(value.red())
        .arg(value.green())
        .arg(value.blue())
        .arg(value.alpha());
}

QString stylesheet(const ThemeTokens &t)
{
    QString css;
    css += QStringLiteral(
               "QMainWindow { background: %1; }"
               "QDialog { background: %1; }"
               "QToolTip { background: %2; color: %3; border: 1px solid %4;"
               " padding: 4px 6px; }"
               "QMenuBar { background: %2; border-bottom: 1px solid %4;"
               " padding: 1px 4px; }"
               "QMenuBar::item { padding: 4px 9px; background: transparent;"
               " border-radius: 4px; }"
               "QMenuBar::item:selected { background: %5; }"
               "QMenuBar::item:pressed { background: %6; }"
               "QMenu { background: %2; border: 1px solid %4; padding: 4px; }"
               "QMenu::item { padding: 5px 26px 5px 24px; border-radius: 4px; }"
               "QMenu::item:selected { background: %5; color: %3; }"
               "QMenu::item:disabled { color: %7; }"
               "QMenu::separator { height: 1px; background: %4; margin: 4px 8px; }"
               "QToolBar { background: %1; border: 0; spacing: 3px;"
               " padding: 4px 6px; }"
               "QToolBar::separator { background: %4; width: 1px; margin: 4px 6px; }"
               "QToolButton { border: 1px solid transparent; border-radius: 5px;"
               " padding: 3px 5px; background: transparent; }"
               "QToolButton:hover { background: %6; border-color: %4; }"
               "QToolButton:pressed { background: %5; }"
               "QToolButton:checked { background: %5; border-color: %8; }"
               "QToolButton:disabled { color: %7; }"
               "QToolButton::menu-indicator { image: none; width: 0; }"
               "QTabWidget::pane { border: 0; border-top: 1px solid %4;"
               " background: %1; }"
               "QTabBar { background: %2; }"
               "QTabBar::tab { background: transparent; color: %9;"
               " padding: 7px 14px; margin: 3px 1px 0 1px;"
               " border: 1px solid transparent; border-bottom: 2px solid transparent; }"
               "QTabBar::tab:hover { background: %6; color: %3; }"
               "QTabBar::tab:selected { background: %1; color: %3;"
               " border-bottom: 2px solid %8; }"
               "QTabBar::tab:!selected { margin-top: 5px; }"
               "QTabBar::close-button { subcontrol-position: right; }"
               "QDockWidget { titlebar-close-icon: none; }"
               "QDockWidget::title { background: %2; padding: 6px 8px;"
               " border-bottom: 1px solid %4; }"
               "QDockWidget::close-button, QDockWidget::float-button {"
               " background: transparent; border: 0; padding: 2px; }"
               "QLineEdit, QComboBox, QSpinBox, QDoubleSpinBox {"
               " background: %2; border: 1px solid %4; border-radius: 5px;"
               " padding: 3px 6px; min-height: 20px; selection-background-color: %8;"
               " selection-color: %10; }"
               "QLineEdit:focus, QComboBox:focus, QSpinBox:focus,"
               " QDoubleSpinBox:focus { border-color: %8; }"
               "QLineEdit:disabled, QComboBox:disabled, QSpinBox:disabled,"
               " QDoubleSpinBox:disabled { color: %7; background: %6; }"
               "QComboBox::drop-down { border: 0; width: 18px; }"
               "QComboBox QAbstractItemView { background: %2; border: 1px solid %4;"
               " selection-background-color: %5; selection-color: %3; }"
               "QPushButton { background: %2; border: 1px solid %4;"
               " border-radius: 5px; padding: 4px 12px; min-height: 20px; }"
               "QPushButton:hover { background: %6; border-color: %11; }"
               "QPushButton:pressed { background: %5; }"
               "QPushButton:default { border-color: %8; }"
               "QPushButton[accent=\"true\"] { background: %8; color: %10;"
               " border-color: %8; font-weight: 600; }"
               "QPushButton[accent=\"true\"]:hover { background: %12; }"
               "QPushButton[flat=\"true\"] { border-color: transparent;"
               " background: transparent; }"
               "QPushButton[flat=\"true\"]:hover { background: %6; }"
               "QHeaderView::section { background: %1; color: %9; border: 0;"
               " border-bottom: 1px solid %4; padding: 5px 7px; }"
               "QTableView, QListView, QTreeView { background: %2; border: 1px solid %4;"
               " alternate-background-color: %13; selection-background-color: %5;"
               " selection-color: %3; outline: 0; }"
               "QTableView::item, QListView::item, QTreeView::item { padding: 2px 3px; }"
               "QTreeView::branch { background: transparent; }"
               "QTableCornerButton::section { background: %1; border: 0; }"
               "QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }"
               "QScrollBar::handle:vertical { background: %14; min-height: 28px;"
               " border-radius: 3px; }"
               "QScrollBar:horizontal { background: transparent; height: 10px; margin: 2px; }"
               "QScrollBar::handle:horizontal { background: %14; min-width: 28px;"
               " border-radius: 3px; }"
               "QScrollBar::handle:hover { background: %11; }"
               "QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }"
               "QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }"
               "QSplitter::handle { background: %4; }"
               "QSplitter::handle:horizontal { width: 1px; }"
               "QSplitter::handle:vertical { height: 1px; }"
               "QStatusBar { background: %2; border-top: 1px solid %4; }"
               "QStatusBar::item { border: 0; }"
               "QProgressBar { background: %6; border: 0; border-radius: 3px;"
               " text-align: center; min-height: 12px; max-height: 12px; }"
               "QProgressBar::chunk { background: %8; border-radius: 3px; }"
               "QLabel[role=\"muted\"] { color: %9; }"
               "QLabel[role=\"title\"] { font-size: 15pt; font-weight: 600; }"
               "QLabel[role=\"section\"] { color: %9; font-weight: 600;"
               " font-size: 9pt; }"
               "QFrame[role=\"card\"] { background: %2; border: 1px solid %4;"
               " border-radius: 6px; }"
               "QFrame[role=\"separator\"] { background: %4; max-height: 1px; }"
               "QCheckBox, QRadioButton { spacing: 6px; }"
               "QGroupBox { border: 1px solid %4; border-radius: 6px;"
               " margin-top: 12px; padding-top: 4px; }"
               "QGroupBox::title { subcontrol-origin: margin; left: 9px;"
               " padding: 0 4px; color: %9; }"
               "QToolTip { opacity: 240; }")
               .arg(color(t.window), color(t.surface), color(t.text),
                    color(t.border), color(t.accentSoft), color(t.surfaceRaised),
                    color(t.textDisabled), color(t.accent), color(t.textMuted),
                    color(t.dark ? QColor(0x10, 0x14, 0x1a) : QColor(0xff, 0xff, 0xff)),
                    color(t.borderStrong), color(t.accentHover),
                    color(t.dark ? QColor(0x20, 0x23, 0x27) : QColor(0xf7, 0xf8, 0xfa)),
                    color(t.dark ? QColor(0x4c, 0x52, 0x5b)
                                 : QColor(0xc8, 0xcd, 0xd4)));
    return css;
}

}  // namespace

void applyTheme(QApplication &application, ThemeMode mode)
{
    initTokens();
    if (application.style()->objectName() != QLatin1String("fusion"))
        application.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));

    bool dark = false;
    if (mode == ThemeMode::Dark)
        dark = true;
    else if (mode == ThemeMode::System)
        dark = QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;

    const ThemeTokens &active = dark ? g_dark : g_light;
    application.setPalette(paletteFor(active));
    application.setStyleSheet(stylesheet(active));
}

bool isDarkThemeActive()
{
    initTokens();
    return qApp && qApp->palette().color(QPalette::Window).lightness() < 128;
}

const ThemeTokens &tokens()
{
    initTokens();
    return isDarkThemeActive() ? g_dark : g_light;
}

QColor viewerBackground()
{
    return tokens().canvas;
}

QColor pageBorderColor()
{
    return tokens().pageBorder;
}

}  // namespace df

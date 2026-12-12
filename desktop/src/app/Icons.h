#pragma once

#include <QIcon>
#include <QPixmap>
#include <QString>

namespace df {

// Theme-aware SVG icons rendered from the application resource bundle.
QIcon themeIcon(const QString &name);
QPixmap themePixmap(const QString &name, int size, qreal devicePixelRatio = 1.0);
void clearIconCache();

}  // namespace df

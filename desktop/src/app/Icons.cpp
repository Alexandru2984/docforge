#include "app/Icons.h"

#include <QFile>
#include <QHash>
#include <QPainter>
#include <QPalette>
#include <QSvgRenderer>

#include "app/Theme.h"

namespace df {
namespace {

QHash<QString, QIcon> g_cache;

QString iconColor()
{
    return isDarkThemeActive() ? QStringLiteral("#d5d9df")
                               : QStringLiteral("#4b5563");
}

QString loadSvg(const QString &name)
{
    QFile file(QStringLiteral(":/icons/%1.svg").arg(name));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QString svg = QString::fromUtf8(file.readAll());
    svg.replace(QStringLiteral("currentColor"), iconColor());
    return svg;
}

}  // namespace

QPixmap themePixmap(const QString &name, int size, qreal devicePixelRatio)
{
    const QString svg = loadSvg(name);
    if (svg.isEmpty())
        return {};
    QSvgRenderer renderer(svg.toUtf8());
    if (!renderer.isValid())
        return {};
    const int pixels = qRound(size * devicePixelRatio);
    QPixmap pixmap(pixels, pixels);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    renderer.render(&painter, QRectF(0, 0, pixels, pixels));
    painter.end();
    pixmap.setDevicePixelRatio(devicePixelRatio);
    return pixmap;
}

QIcon themeIcon(const QString &name)
{
    const QString key = QStringLiteral("%1:%2").arg(name, iconColor());
    const auto cached = g_cache.constFind(key);
    if (cached != g_cache.constEnd())
        return cached.value();

    QIcon icon;
    for (int size : {16, 20, 24, 32}) {
        icon.addPixmap(themePixmap(name, size, 1.0), QIcon::Normal, QIcon::Off);
        icon.addPixmap(themePixmap(name, size, 2.0), QIcon::Normal, QIcon::Off);
        icon.addPixmap(themePixmap(name, size, 1.0), QIcon::Disabled,
                       QIcon::Off);
    }
    g_cache.insert(key, icon);
    return icon;
}

void clearIconCache()
{
    g_cache.clear();
}

}  // namespace df

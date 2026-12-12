#include "pdf/ViewLayout.h"

#include <algorithm>
#include <cmath>

namespace df {
namespace {

qreal clampedZoom(qreal zoom)
{
    if (!std::isfinite(zoom) || zoom <= 0)
        return 1.0;
    return std::clamp(zoom, 0.05, 10.0);
}

int normalizedRotation(int rotation)
{
    int value = rotation % 360;
    if (value < 0)
        value += 360;
    return value;
}

}  // namespace

QSizeF rotatedSize(const QSizeF &size, int rotation)
{
    const int value = normalizedRotation(rotation);
    if (value == 90 || value == 270)
        return QSizeF(size.height(), size.width());
    return size;
}

QTransform viewRotationTransform(int rotation, const QSizeF &orientedSize)
{
    QTransform transform;
    switch (normalizedRotation(rotation)) {
    case 90:
        transform.translate(orientedSize.height(), 0);
        transform.rotate(90);
        break;
    case 180:
        transform.translate(orientedSize.width(), orientedSize.height());
        transform.rotate(180);
        break;
    case 270:
        transform.translate(0, orientedSize.width());
        transform.rotate(270);
        break;
    default:
        break;
    }
    return transform;
}

QPolygonF transformPolygon(const QPolygonF &polygon, const QTransform &transform)
{
    return transform.map(polygon);
}

ViewLayout computeViewLayout(const ViewLayoutOptions &options)
{
    ViewLayout layout;
    layout.zoom = clampedZoom(options.zoom);
    layout.margin = std::max(0, options.margin);
    layout.spacing = std::max(0, options.spacing);

    qreal maxWidth = 0;
    for (const QSizeF &size : options.pageSizesPt)
        maxWidth = std::max(maxWidth, rotatedSize(size, options.viewRotation).width());
    const qreal maxWidthPx = maxWidth * layout.zoom;

    qreal totalHeight = 0;
    if (options.singlePage) {
        if (!options.pageSizesPt.isEmpty()) {
            const int index = std::clamp(options.currentPage, 0,
                                         int(options.pageSizesPt.size()) - 1);
            const QSizeF size =
                rotatedSize(options.pageSizesPt.at(index), options.viewRotation);
            totalHeight = size.height() * layout.zoom;
        }
    } else {
        for (const QSizeF &size : options.pageSizesPt) {
            totalHeight += rotatedSize(size, options.viewRotation).height() * layout.zoom;
        }
        if (!options.pageSizesPt.isEmpty())
            totalHeight += layout.spacing * (options.pageSizesPt.size() - 1);
    }

    const qreal minimumWidth = maxWidthPx + 2.0 * layout.margin;
    const qreal minimumHeight = totalHeight + 2.0 * layout.margin;
    layout.contentSize = QSizeF(std::max<qreal>(minimumWidth, options.viewport.width()),
                                std::max<qreal>(minimumHeight, options.viewport.height()));

    qreal y = layout.margin;
    if (options.singlePage && !options.pageSizesPt.isEmpty()) {
        const int index = std::clamp(options.currentPage, 0,
                                     int(options.pageSizesPt.size()) - 1);
        const QSizeF size =
            rotatedSize(options.pageSizesPt.at(index), options.viewRotation);
        const qreal pageHeight = size.height() * layout.zoom;
        y = std::max<qreal>(layout.margin,
                            (layout.contentSize.height() - pageHeight) / 2.0);
        ViewPageLayout page;
        page.page = index;
        page.sizePt = options.pageSizesPt.at(index);
        page.rect = QRectF((layout.contentSize.width() - size.width() * layout.zoom) / 2.0,
                           y, size.width() * layout.zoom, pageHeight);
        layout.pages.append(page);
        return layout;
    }

    for (int index = 0; index < options.pageSizesPt.size(); ++index) {
        const QSizeF size =
            rotatedSize(options.pageSizesPt.at(index), options.viewRotation);
        const qreal width = size.width() * layout.zoom;
        const qreal height = size.height() * layout.zoom;
        ViewPageLayout page;
        page.page = index;
        page.sizePt = options.pageSizesPt.at(index);
        page.rect = QRectF((layout.contentSize.width() - width) / 2.0, y, width, height);
        layout.pages.append(page);
        y += height + layout.spacing;
    }
    return layout;
}

qreal fitWidthZoom(const QList<QSizeF> &pageSizesPt, int viewRotation,
                   int viewportWidth, int margin, int reserved)
{
    qreal maxWidth = 0;
    for (const QSizeF &size : pageSizesPt)
        maxWidth = std::max(maxWidth, rotatedSize(size, viewRotation).width());
    const qreal available = viewportWidth - 2.0 * margin - reserved;
    if (maxWidth <= 0 || available <= 10)
        return 1.0;
    return clampedZoom(available / maxWidth);
}

qreal fitPageZoom(const QSizeF &pageSizePt, int viewRotation,
                  const QSize &viewport, int margin, int reserved)
{
    const QSizeF size = rotatedSize(pageSizePt, viewRotation);
    if (size.width() <= 0 || size.height() <= 0)
        return 1.0;
    const qreal width = viewport.width() - 2.0 * margin - reserved;
    const qreal height = viewport.height() - 2.0 * margin - reserved;
    if (width <= 10 || height <= 10)
        return 1.0;
    return clampedZoom(std::min(width / size.width(), height / size.height()));
}

}  // namespace df

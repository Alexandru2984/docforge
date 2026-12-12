#pragma once

#include <QList>
#include <QPolygonF>
#include <QRectF>
#include <QSizeF>
#include <QTransform>

namespace df {

struct ViewPageLayout
{
    int page{0};
    QSizeF sizePt;      // oriented page size from QPdfDocument
    QRectF rect;        // content coordinates in device-independent pixels
};

struct ViewLayout
{
    QList<ViewPageLayout> pages;
    QSizeF contentSize;
    qreal zoom{1.0};
    int margin{16};
    int spacing{12};
};

struct ViewLayoutOptions
{
    QList<QSizeF> pageSizesPt;
    qreal zoom{1.0};
    int spacing{12};
    int margin{16};
    bool singlePage{false};
    int currentPage{0};
    QSize viewport;
    int viewRotation{0};
};

QSizeF rotatedSize(const QSizeF &size, int rotation);
QTransform viewRotationTransform(int rotation, const QSizeF &orientedSize);
QPolygonF transformPolygon(const QPolygonF &polygon, const QTransform &transform);

ViewLayout computeViewLayout(const ViewLayoutOptions &options);

qreal fitWidthZoom(const QList<QSizeF> &pageSizesPt, int viewRotation,
                   int viewportWidth, int margin, int reserved = 0);
qreal fitPageZoom(const QSizeF &pageSizePt, int viewRotation,
                  const QSize &viewport, int margin, int reserved = 0);

}  // namespace df

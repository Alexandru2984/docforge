#include <QtTest>

#include <QPolygonF>

#include "pdf/ViewLayout.h"

using namespace df;

class TestViewLayout : public QObject
{
    Q_OBJECT

private slots:
    void rotatesSizes();
    void transformsOrientedCorners();
    void laysOutPagesVertically();
    void centersSinglePage();
    void computesFitWidth();
    void computesFitPage();
    void clampsZoom();
};

void TestViewLayout::rotatesSizes()
{
    const QSizeF size(200, 100);
    QCOMPARE(rotatedSize(size, 0), size);
    QCOMPARE(rotatedSize(size, 90), QSizeF(100, 200));
    QCOMPARE(rotatedSize(size, 180), size);
    QCOMPARE(rotatedSize(size, 270), QSizeF(100, 200));
    QCOMPARE(rotatedSize(size, 450), QSizeF(100, 200));
    QCOMPARE(rotatedSize(size, -90), QSizeF(100, 200));
}

void TestViewLayout::transformsOrientedCorners()
{
    const QSizeF size(200, 100);
    const QPolygonF page{
        QPointF(0, 0), QPointF(size.width(), 0), QPointF(size.width(), size.height()),
        QPointF(0, size.height())};
    for (int rotation : {0, 90, 180, 270}) {
        const QPolygonF mapped =
            transformPolygon(page, viewRotationTransform(rotation, size));
        const QRectF bounds = mapped.boundingRect();
        const QSizeF expected = rotatedSize(size, rotation);
        QCOMPARE(bounds.width(), expected.width());
        QCOMPARE(bounds.height(), expected.height());
        QCOMPARE(bounds.left(), 0.0);
        QCOMPARE(bounds.top(), 0.0);
    }
}

void TestViewLayout::laysOutPagesVertically()
{
    ViewLayoutOptions options;
    options.pageSizesPt = {QSizeF(100, 200), QSizeF(100, 200)};
    options.zoom = 1.0;
    options.margin = 10;
    options.spacing = 5;
    options.viewport = QSize(200, 500);
    const ViewLayout layout = computeViewLayout(options);
    QCOMPARE(layout.pages.size(), 2);
    QCOMPARE(layout.contentSize, QSizeF(200, 500));
    QCOMPARE(layout.pages.at(0).rect, QRectF(50, 10, 100, 200));
    QCOMPARE(layout.pages.at(1).rect, QRectF(50, 215, 100, 200));
}

void TestViewLayout::centersSinglePage()
{
    ViewLayoutOptions options;
    options.pageSizesPt = {QSizeF(100, 200), QSizeF(100, 300)};
    options.zoom = 1.0;
    options.margin = 10;
    options.spacing = 5;
    options.singlePage = true;
    options.currentPage = 1;
    options.viewport = QSize(400, 600);
    const ViewLayout layout = computeViewLayout(options);
    QCOMPARE(layout.pages.size(), 1);
    QCOMPARE(layout.pages.at(0).page, 1);
    QCOMPARE(layout.pages.at(0).rect.width(), 100.0);
    QCOMPARE(layout.pages.at(0).rect.height(), 300.0);
    QCOMPARE(layout.pages.at(0).rect.left(), 150.0);
    QCOMPARE(layout.pages.at(0).rect.top(), 150.0);
}

void TestViewLayout::computesFitWidth()
{
    QCOMPARE(fitWidthZoom({QSizeF(200, 400)}, 0, 500, 10, 0), 2.4);
    QCOMPARE(fitWidthZoom({QSizeF(200, 400)}, 90, 500, 10, 0), 1.2);
    QCOMPARE(fitWidthZoom({}, 0, 500, 10, 0), 1.0);
    QCOMPARE(fitWidthZoom({QSizeF(200, 400)}, 0, 5, 10, 0), 1.0);
}

void TestViewLayout::computesFitPage()
{
    QCOMPARE(fitPageZoom(QSizeF(200, 400), 0, QSize(500, 500), 10, 0), 1.2);
    QCOMPARE(fitPageZoom(QSizeF(400, 200), 0, QSize(500, 500), 10, 0), 1.2);
    QCOMPARE(fitPageZoom(QSizeF(1, 1), 0, QSize(500, 500), 10, 0), 10.0);
}

void TestViewLayout::clampsZoom()
{
    ViewLayoutOptions options;
    options.pageSizesPt = {QSizeF(100, 100)};
    options.zoom = 0.0001;
    options.viewport = QSize(100, 100);
    const ViewLayout layout = computeViewLayout(options);
    QCOMPARE(layout.zoom, 0.05);
}

QTEST_GUILESS_MAIN(TestViewLayout)

#include "tst_viewlayout.moc"

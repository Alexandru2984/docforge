#include <QtTest>

#include <QImage>
#include <QPdfDocument>

#include "pdf/PdfView.h"

using namespace df;

namespace {

QString fixturePath(const QString &name)
{
    return QStringLiteral(DOCFORGE_FIXTURE_DIR) + QLatin1Char('/') + name;
}

QPointF viewPointForText(const PdfView &view, const QRectF &pageRect,
                         const QRectF &textBounds)
{
    return pageRect.topLeft() +
           QPointF(textBounds.center().x() * 1.0, textBounds.center().y() * 1.0);
}

}  // namespace

class TestPdfView : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void rendersPage();
    void dragsTextSelection();
    void navigatesPages();
    void changesZoom();
    void rotatesView();

private:
    QPdfDocument *m_document{nullptr};
    PdfView *m_view{nullptr};
    QRectF m_pageRect;
};

void TestPdfView::init()
{
    m_document = new QPdfDocument(this);
    QCOMPARE(m_document->load(fixturePath(QStringLiteral("simple.pdf"))),
             QPdfDocument::Error::None);
    QTRY_COMPARE_WITH_TIMEOUT(m_document->status(), QPdfDocument::Status::Ready,
                              10000);

    m_view = new PdfView;
    m_view->resize(1000, 1000);
    m_view->setDocument(m_document);
    m_view->setPageMode(PdfView::PageMode::SinglePage);
    m_view->setZoomFactor(1.0);
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view));
    QTest::qWait(200);

    const QSizeF pageSize = m_document->pagePointSize(0);
    const QPointF topLeft((m_view->viewport()->width() - pageSize.width()) / 2.0,
                          (m_view->viewport()->height() - pageSize.height()) / 2.0);
    m_pageRect = QRectF(topLeft, pageSize);
}

void TestPdfView::cleanup()
{
    delete m_view;
    m_view = nullptr;
    delete m_document;
    m_document = nullptr;
}

void TestPdfView::rendersPage()
{
    QVERIFY(m_pageRect.isValid());
    m_view->viewport()->repaint();
    QTRY_VERIFY_WITH_TIMEOUT(m_view->hasPageImage(0), 15000);

    const QRect pageArea = m_pageRect.toRect();

    // The renderer reported a finished image; confirm that it was composited
    // with dark text pixels inside the page rectangle.
    auto sample = [this, pageArea](int *light, int *dark) {
        const QImage image = m_view->viewport()->grab().toImage();
        const QRect area = pageArea.intersected(image.rect());
        *light = 0;
        *dark = 0;
        for (int y = area.top(); y <= area.bottom(); y += 4) {
            for (int x = area.left(); x <= area.right(); x += 4) {
                const QColor color = image.pixelColor(x, y);
                const int luminance =
                    (color.red() + color.green() + color.blue()) / 3;
                if (luminance > 220)
                    ++*light;
                else if (luminance < 120)
                    ++*dark;
            }
        }
        return *light > 50 && *dark > 2;
    };
    int light = 0;
    int dark = 0;
    QTRY_VERIFY_WITH_TIMEOUT(sample(&light, &dark), 5000);
    QVERIFY2(light > 50, "No rendered page background was found");
    QVERIFY2(dark > 2, "No rendered text pixels were found");
}

void TestPdfView::dragsTextSelection()
{
    const QPdfSelection text = m_document->getAllText(0);
    QVERIFY(text.isValid());
    QRectF heading;
    for (const QPolygonF &polygon : text.bounds()) {
        const QRectF rect = polygon.boundingRect();
        if (rect.width() > heading.width())
            heading = rect;
    }
    QVERIFY(heading.isValid());

    const QPointF start =
        viewPointForText(*m_view, m_pageRect,
                         QRectF(heading.left(), heading.center().y() - 1,
                                heading.width(), 2));
    const QPointF end = start + QPointF(heading.width() * 0.8, 0);
    QTest::mousePress(m_view->viewport(), Qt::LeftButton, Qt::NoModifier,
                      start.toPoint());
    for (int step = 1; step <= 4; ++step) {
        const QPointF point =
            start + (end - start) * (step / 4.0);
        QTest::mouseMove(m_view->viewport(), point.toPoint(), 10);
    }
    QTest::mouseRelease(m_view->viewport(), Qt::LeftButton, Qt::NoModifier,
                        end.toPoint());

    QVERIFY(m_view->hasSelection());
    QVERIFY2(m_view->selectedText().contains(QStringLiteral("heading")),
             qPrintable(m_view->selectedText()));
}

void TestPdfView::navigatesPages()
{
    QSignalSpy spy(m_view, &PdfView::pageChanged);
    m_view->goToPage(2);
    QCOMPARE(m_view->currentPage(), 2);
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toInt(), 2);

    m_view->goToPage(99);
    QCOMPARE(m_view->currentPage(), 2);
    m_view->goToPage(-5);
    QCOMPARE(m_view->currentPage(), 0);
}

void TestPdfView::changesZoom()
{
    m_view->setZoomFactor(1.75);
    QCOMPARE(m_view->zoomMode(), PdfView::ZoomMode::Custom);
    QVERIFY(qFuzzyCompare(m_view->zoomFactor(), 1.75));

    m_view->zoomIn();
    QVERIFY(m_view->zoomFactor() > 1.75);
    m_view->zoomOut();
    m_view->zoomOut();
    QVERIFY(m_view->zoomFactor() < 1.75);

    m_view->setZoomFactor(40.0);
    QCOMPARE(m_view->zoomFactor(), 8.0);
    m_view->setZoomMode(PdfView::ZoomMode::FitWidth);
    QCOMPARE(m_view->zoomMode(), PdfView::ZoomMode::FitWidth);
    QVERIFY(m_view->zoomFactor() > 0.1);
}

void TestPdfView::rotatesView()
{
    m_view->rotateView(90);
    QCOMPARE(m_view->viewRotation(), 90);
    QTest::qWait(100);
    const QImage image = m_view->viewport()->grab().toImage();
    QVERIFY(!image.isNull());

    m_view->rotateView(-90);
    QCOMPARE(m_view->viewRotation(), 0);
    m_view->rotateView(-90);
    QCOMPARE(m_view->viewRotation(), 270);
    m_view->rotateView(180);
    QCOMPARE(m_view->viewRotation(), 90);
}

QTEST_MAIN(TestPdfView)

#include "tst_pdfview.moc"

#include <QtTest>

#include <QApplication>
#include <QPdfDocument>
#include <QTemporaryDir>

#include "editor/EditorDocument.h"
#include "editor/EditorOverlay.h"
#include "pdf/PdfView.h"

using namespace df;

namespace {
QString fixturePath(const QString &name)
{
    return QStringLiteral(DOCFORGE_FIXTURE_DIR) + QLatin1Char('/') + name;
}
}  // namespace

class TestEditorAids : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void snapsToGridGuidesAndPage();
    void unitConversionIsStable();
    void guideCreationRoundTrips();

private:
    std::unique_ptr<QPdfDocument> m_document;
    std::unique_ptr<PdfView> m_view;
    std::unique_ptr<EditorDocument> m_editor;
    std::unique_ptr<EditorOverlay> m_overlay;
};

void TestEditorAids::initTestCase()
{
    m_document = std::make_unique<QPdfDocument>();
    m_document->load(fixturePath(QStringLiteral("simple.pdf")));
    QTRY_COMPARE(m_document->status(), QPdfDocument::Status::Ready);
    m_view = std::make_unique<PdfView>();
    m_view->setDocument(m_document.get());
    m_view->resize(900, 1000);
    m_view->show();
    QTRY_VERIFY(m_view->viewport()->width() > 100);
    m_editor = std::make_unique<EditorDocument>();
    QList<QSizeF> sizes;
    for (int page = 0; page < m_document->pageCount(); ++page)
        sizes.append(m_document->pagePointSize(page));
    m_editor->setSource(fixturePath(QStringLiteral("simple.pdf")), sizes);
    m_editor->setActivePage(0);
    m_overlay = std::make_unique<EditorOverlay>(m_view.get());
    m_overlay->setDocument(m_editor.get());
    m_overlay->resize(m_view->viewport()->size());
    m_overlay->refreshGeometry();
    m_overlay->show();
    QTest::qWait(50);
}

void TestEditorAids::cleanupTestCase()
{
    m_overlay.reset();
    m_editor.reset();
    m_view.reset();
    m_document.reset();
}

void TestEditorAids::snapsToGridGuidesAndPage()
{
    m_overlay->setSnapToGrid(true);
    m_overlay->setGridSize(10.0);
    m_overlay->setSnapToObjects(false);
    const QPointF snapped = m_overlay->snapPagePoint(QPointF(51.5, 48.0));
    QVERIFY(qAbs(snapped.x() - 50.0) < 0.2);
    QVERIFY(qAbs(snapped.y() - 50.0) < 0.2);

    m_overlay->setSnapToGrid(false);
    m_overlay->addGuide(QLineF(200, 0, 200, 1));
    const QPointF guideSnap = m_overlay->snapPagePoint(QPointF(202.0, 100.0));
    QVERIFY(qAbs(guideSnap.x() - 200.0) < 0.2);
    QCOMPARE(m_overlay->guides().size(), 1);
    m_overlay->clearGuides();

    m_overlay->setSnapToObjects(true);
    m_editor->addText(0, QRectF(300, 200, 100, 40), QStringLiteral("Snap target"));
    const QPointF pageCenter(297.5, 421.0);
    const QPointF centerSnap = m_overlay->snapPagePoint(pageCenter);
    QVERIFY(qAbs(centerSnap.x() - 297.5) < 1.0);
    m_overlay->setSnapToObjects(false);
    const QPointF edgeSnap = m_overlay->snapPagePoint(QPointF(2.0, 2.0));
    QVERIFY(qAbs(edgeSnap.x()) < 0.2);
    QVERIFY(qAbs(edgeSnap.y()) < 0.2);
}

void TestEditorAids::unitConversionIsStable()
{
    QCOMPARE(EditorOverlay::unitLabel(EditorOverlay::Unit::Points),
             QStringLiteral("pt"));
    QCOMPARE(EditorOverlay::unitLabel(EditorOverlay::Unit::Millimeters),
             QStringLiteral("mm"));
    QVERIFY(qAbs(EditorOverlay::pointsForUnit(25.4,
                                               EditorOverlay::Unit::Millimeters) -
                 72.0) < 0.001);
    QVERIFY(qAbs(EditorOverlay::pointsForUnit(2.54,
                                               EditorOverlay::Unit::Centimeters) -
                 72.0) < 0.001);
    QVERIFY(qAbs(EditorOverlay::pointsForUnit(1.0,
                                               EditorOverlay::Unit::Inches) -
                 72.0) < 0.001);
    m_overlay->setUnit(EditorOverlay::Unit::Millimeters);
    QCOMPARE(m_overlay->unit(), EditorOverlay::Unit::Millimeters);
    QCOMPARE(m_overlay->gridSize(), 10.0);
}

void TestEditorAids::guideCreationRoundTrips()
{
    m_overlay->clearGuides();
    m_overlay->addGuide(QLineF(0, 120, 1, 120));
    m_overlay->addGuide(QLineF(80, 0, 80, 1));
    const QList<QLineF> guides = m_overlay->guides();
    QCOMPARE(guides.size(), 2);
    QVERIFY(guides.at(0).y1() == guides.at(0).y2());
    QVERIFY(guides.at(1).x1() == guides.at(1).x2());
    m_overlay->setShowRulers(true);
    QVERIFY(m_overlay->showRulers());
    m_overlay->setShowGrid(true);
    QVERIFY(m_overlay->showGrid());
    QVERIFY(!m_overlay->grab().isNull());
    m_overlay->clearGuides();
    QVERIFY(m_overlay->guides().isEmpty());
}

QTEST_MAIN(TestEditorAids)

#include "tst_editoraids.moc"

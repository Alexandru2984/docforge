#include <QtTest>

#include <QFileInfo>
#include <QImage>
#include <QJsonDocument>
#include <QPdfDocument>
#include <QTemporaryDir>

#include "editor/EditorDocument.h"
#include "editor/EditorExport.h"
#include "editor/EditorOverlay.h"
#include "pdf/PdfTab.h"
#include "pdf/PdfView.h"
#include "processing/Capabilities.h"
#include "processing/HelperRuntime.h"
#include "processing/Operation.h"
#include "processing/Processor.h"

using namespace df;

namespace {

QString fixturePath(const QString &name)
{
    return QStringLiteral(DOCFORGE_FIXTURE_DIR) + QLatin1Char('/') + name;
}

QSizeF pageSize(const QString &path, int page)
{
    QPdfDocument document;
    document.load(path);
    for (int attempt = 0; attempt < 100; ++attempt) {
        if (document.status() == QPdfDocument::Status::Ready)
            return document.pagePointSize(page);
        QTest::qWait(20);
    }
    return {};
}

QImage renderPage(const QString &path, int page)
{
    QPdfDocument document;
    document.load(path);
    for (int attempt = 0; attempt < 100; ++attempt) {
        if (document.status() == QPdfDocument::Status::Ready)
            break;
        QTest::qWait(20);
    }
    const QSizeF size = document.pagePointSize(page);
    return document.render(page, QSize(qRound(size.width()), qRound(size.height())));
}

bool isRed(const QColor &color)
{
    return color.red() > 140 && color.green() < 110 && color.blue() < 110;
}

}  // namespace

class TestGeometryWorkflow : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void mapsCoordinatesAcrossZoomAndResize();
    void exportsUiPlacementOnRotatedPage();
    void exportsUiPlacementOnCroppedPage();
    void exportsUiPlacementOnMixedPage();

private:
    QString createObjectAt(PdfTab &tab, const QPointF &pagePoint);
    std::unique_ptr<QTemporaryDir> m_home;
    std::unique_ptr<QTemporaryDir> m_output;
    std::unique_ptr<Capabilities> m_capabilities;
    std::unique_ptr<Processor> m_processor;
};

void TestGeometryWorkflow::initTestCase()
{
    m_home = std::make_unique<QTemporaryDir>();
    QVERIFY(m_home->isValid());
    qputenv("DOCFORGE_DESKTOP_HOME", m_home->path().toUtf8());
    const QString venv =
        QStringLiteral(DOCFORGE_SOURCE_DIR) + QStringLiteral("/.venv/bin/python");
    if (QFileInfo::exists(venv))
        qputenv("DOCFORGE_HELPER_PYTHON", venv.toUtf8());
    if (!HelperRuntime::instance().available()) {
        if (qEnvironmentVariableIsSet("DOCFORGE_REQUIRE_HELPERS"))
            QFAIL("The helper runtime is required for geometry export");
        QSKIP("The helper runtime is not available");
    }
    m_output = std::make_unique<QTemporaryDir>();
    QVERIFY(m_output->isValid());
    m_capabilities = std::make_unique<Capabilities>(Capabilities::detect());
    m_processor = std::make_unique<Processor>(*m_capabilities);
}

void TestGeometryWorkflow::cleanupTestCase()
{
    m_processor.reset();
    m_capabilities.reset();
    m_output.reset();
    m_home.reset();
}

QString TestGeometryWorkflow::createObjectAt(PdfTab &tab, const QPointF &pagePoint)
{
    EditorOverlay *overlay = tab.editorOverlay();
    const QPointF viewPoint = tab.view()->pageToViewport(
        tab.editor()->activePage(), pagePoint);
    overlay->setTool(EditorOverlay::Tool::Rectangle);
    QTest::mousePress(overlay, Qt::LeftButton, Qt::NoModifier,
                      (viewPoint - QPointF(18, 12)).toPoint());
    QTest::mouseMove(overlay, (viewPoint + QPointF(18, 12)).toPoint(), 20);
    QTest::mouseRelease(overlay, Qt::LeftButton, Qt::NoModifier,
                        (viewPoint + QPointF(18, 12)).toPoint());
    if (tab.editor()->objects().isEmpty())
        return {};
    const QString id = tab.editor()->objects().last().id;
    tab.editor()->select(id);
    tab.editor()->mutateSelected([](EditorObject &object) {
        object.fill = QColor(220, 30, 30);
        object.border = QColor(220, 30, 30);
        object.borderWidth = 1;
    });
    return id;
}

void TestGeometryWorkflow::mapsCoordinatesAcrossZoomAndResize()
{
    struct Case {
        QString file;
        int page;
    };
    const QList<Case> cases = {
        {QStringLiteral("rotated.pdf"), 0},
        {QStringLiteral("cropped.pdf"), 0},
        {QStringLiteral("mixed.pdf"), 1},
    };
    for (const Case &testCase : cases) {
        PdfTab tab;
        tab.resize(1000, 820);
        QString error;
        QVERIFY2(tab.openFile(fixturePath(testCase.file), &error),
                 qPrintable(error));
        tab.show();
        QVERIFY(QTest::qWaitForWindowExposed(&tab));
        tab.setEditorActive(true);
        tab.view()->goToPage(testCase.page);
        QTRY_VERIFY(tab.editorActive());
        const QSizeF size = tab.document()->pagePointSize(testCase.page);
        const QPointF pagePoint(size.width() * 0.35, size.height() * 0.3);

        for (qreal zoom : {0.5, 1.0, 2.0}) {
            for (const QSize &viewport : {QSize(900, 700), QSize(1200, 900)}) {
                tab.resize(viewport);
                QTest::qWait(30);
                tab.view()->setZoomFactor(zoom);
                tab.view()->goToLocation(testCase.page, pagePoint);
                QTest::qWait(30);
                const QPointF viewPoint =
                    tab.view()->pageToViewport(testCase.page, pagePoint);
                const QPointF roundTrip =
                    tab.view()->viewportToPage(testCase.page, viewPoint);
                QVERIFY2(QLineF(roundTrip, pagePoint).length() < 1.0,
                         qPrintable(QStringLiteral("%1 page %2 zoom %3: %4,%5 vs %6,%7")
                                        .arg(testCase.file)
                                        .arg(testCase.page)
                                        .arg(zoom)
                                        .arg(roundTrip.x())
                                        .arg(roundTrip.y())
                                        .arg(pagePoint.x())
                                        .arg(pagePoint.y())));
                const QString id = createObjectAt(tab, pagePoint);
                QVERIFY(!id.isEmpty());
                const QRectF stored = tab.editor()->object(id)->rect;
                QVERIFY2(QLineF(stored.center(), pagePoint).length() < 3.0,
                         qPrintable(QStringLiteral("stored center mismatch at zoom %1")
                                        .arg(zoom)));
                tab.view()->setZoomFactor(zoom * 1.5);
                tab.resize(viewport + QSize(80, 40));
                QTest::qWait(30);
                QCOMPARE(tab.editor()->object(id)->rect, stored);
                tab.editor()->removeSelected();
            }
        }
        tab.close();
    }
}

void TestGeometryWorkflow::exportsUiPlacementOnRotatedPage()
{
    PdfTab tab;
    tab.resize(1100, 850);
    QString error;
    QVERIFY2(tab.openFile(fixturePath(QStringLiteral("rotated.pdf")), &error),
             qPrintable(error));
    tab.show();
    QVERIFY(QTest::qWaitForWindowExposed(&tab));
    tab.setEditorActive(true);
    const QSizeF size = tab.document()->pagePointSize(0);
    const QPointF pagePoint(40, 40);
    const QString id = createObjectAt(tab, pagePoint);
    QVERIFY(!id.isEmpty());
    tab.view()->setZoomFactor(2.0);
    QTest::qWait(40);
    QCOMPARE(tab.editor()->object(id)->rect, tab.editor()->objects().last().rect);

    Operation operation;
    operation.kind = OperationKind::EditorExport;
    HelperPlanOptions options;
    options.planJson = QString::fromUtf8(
        QJsonDocument(buildEditorPlan(*tab.editor())).toJson(QJsonDocument::Compact));
    operation.options = options;
    const OperationResult result = m_processor->run(
        operation, {fixturePath(QStringLiteral("rotated.pdf"))},
        m_output->path(), QStringLiteral("rotated-geometry"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    const QImage image = renderPage(result.outputs.front(), 0);
    QCOMPARE(QSize(image.size()), QSize(qRound(size.width()), qRound(size.height())));
    QVERIFY(isRed(image.pixelColor(qRound(pagePoint.x() + 5),
                                   qRound(pagePoint.y() + 5))));
}

void TestGeometryWorkflow::exportsUiPlacementOnCroppedPage()
{
    PdfTab tab;
    tab.resize(950, 800);
    QString error;
    QVERIFY2(tab.openFile(fixturePath(QStringLiteral("cropped.pdf")), &error),
             qPrintable(error));
    tab.show();
    QVERIFY(QTest::qWaitForWindowExposed(&tab));
    tab.setEditorActive(true);
    const QSizeF size = tab.document()->pagePointSize(0);
    const QPointF pagePoint(60, 50);
    const QString id = createObjectAt(tab, pagePoint);
    QVERIFY(!id.isEmpty());
    tab.view()->setZoomFactor(1.75);
    QTest::qWait(40);
    QCOMPARE(tab.editor()->object(id)->rect, tab.editor()->objects().last().rect);

    Operation operation;
    operation.kind = OperationKind::EditorExport;
    HelperPlanOptions options;
    options.planJson = QString::fromUtf8(
        QJsonDocument(buildEditorPlan(*tab.editor())).toJson(QJsonDocument::Compact));
    operation.options = options;
    const OperationResult result = m_processor->run(
        operation, {fixturePath(QStringLiteral("cropped.pdf"))},
        m_output->path(), QStringLiteral("cropped-geometry"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    const QImage image = renderPage(result.outputs.front(), 0);
    QCOMPARE(QSize(image.size()), QSize(qRound(size.width()), qRound(size.height())));
    QVERIFY(isRed(image.pixelColor(qRound(pagePoint.x() + 5),
                                   qRound(pagePoint.y() + 5))));
}

void TestGeometryWorkflow::exportsUiPlacementOnMixedPage()
{
    PdfTab tab;
    tab.resize(1200, 900);
    QString error;
    QVERIFY2(tab.openFile(fixturePath(QStringLiteral("mixed.pdf")), &error),
             qPrintable(error));
    tab.show();
    QVERIFY(QTest::qWaitForWindowExposed(&tab));
    tab.setEditorActive(true);
    tab.view()->goToPage(2);
    QTest::qWait(50);
    const QSizeF size = tab.document()->pagePointSize(2);
    QCOMPARE(size, QSizeF(300, 300));
    const QPointF pagePoint(40, 40);
    const QString id = createObjectAt(tab, pagePoint);
    QVERIFY(!id.isEmpty());
    tab.view()->setZoomFactor(1.3);
    QTest::qWait(40);
    QCOMPARE(tab.editor()->object(id)->rect, tab.editor()->objects().last().rect);

    Operation operation;
    operation.kind = OperationKind::EditorExport;
    HelperPlanOptions options;
    options.planJson = QString::fromUtf8(
        QJsonDocument(buildEditorPlan(*tab.editor())).toJson(QJsonDocument::Compact));
    operation.options = options;
    const OperationResult result = m_processor->run(
        operation, {fixturePath(QStringLiteral("mixed.pdf"))},
        m_output->path(), QStringLiteral("mixed-geometry"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    const QImage image = renderPage(result.outputs.front(), 2);
    QCOMPARE(QSize(image.size()), QSize(300, 300));
    QVERIFY(isRed(image.pixelColor(qRound(pagePoint.x() + 5),
                                   qRound(pagePoint.y() + 5))));
}

QTEST_MAIN(TestGeometryWorkflow)

#include "tst_geometryworkflow.moc"

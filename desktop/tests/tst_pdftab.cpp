#include <QtTest>

#include <QPdfDocument>
#include <QPdfSearchModel>

#include "pdf/PdfTab.h"
#include "pdf/PdfView.h"
#include "pdf/ThumbnailList.h"

using namespace df;

namespace {

QString fixturePath(const QString &name)
{
    return QStringLiteral(DOCFORGE_FIXTURE_DIR) + QLatin1Char('/') + name;
}

}  // namespace

class TestPdfTab : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void opensDocument();
    void reportsMissingFile();
    void searchesDocument();
    void navigationUpdatesPage();
    void thumbnailsFollowVisibility();
    void exposesMetadata();

private:
    PdfTab *m_tab{nullptr};
};

void TestPdfTab::init()
{
    m_tab = new PdfTab;
    m_tab->resize(1000, 800);
}

void TestPdfTab::cleanup()
{
    delete m_tab;
    m_tab = nullptr;
}

void TestPdfTab::opensDocument()
{
    QString error;
    QVERIFY2(m_tab->openFile(fixturePath(QStringLiteral("simple.pdf")), &error),
             qPrintable(error));
    QVERIFY(m_tab->hasDocument());
    QCOMPARE(m_tab->pageCount(), 3);
    QCOMPARE(m_tab->displayName(), QStringLiteral("simple.pdf"));
    QVERIFY(m_tab->document());
    QVERIFY(m_tab->bookmarkModel());
    QVERIFY(m_tab->searchModel());
}

void TestPdfTab::reportsMissingFile()
{
    QString error;
    QCOMPARE(m_tab->openFile(fixturePath(QStringLiteral("absent.pdf")), &error),
             false);
    QVERIFY(!error.isEmpty());
    QVERIFY(!m_tab->hasDocument());
}

void TestPdfTab::searchesDocument()
{
    QString error;
    QVERIFY2(m_tab->openFile(fixturePath(QStringLiteral("simple.pdf")), &error),
             qPrintable(error));
    m_tab->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_tab));

    m_tab->search(QStringLiteral("Page"));
    QTRY_VERIFY_WITH_TIMEOUT(m_tab->searchCount() >= 3, 10000);
    QCOMPARE(m_tab->searchCount(), 3);

    // The first match is selected automatically once results arrive.
    QTRY_COMPARE(m_tab->view()->currentSearchResult(), 0);
    m_tab->nextSearchResult();
    QCOMPARE(m_tab->view()->currentSearchResult(), 1);
    m_tab->previousSearchResult();
    QCOMPARE(m_tab->view()->currentSearchResult(), 0);
    m_tab->previousSearchResult();
    QCOMPARE(m_tab->view()->currentSearchResult(), 2);

    m_tab->search(QString());
    QTRY_COMPARE_WITH_TIMEOUT(m_tab->searchCount(), 0, 10000);
    QCOMPARE(m_tab->view()->currentSearchResult(), -1);
}

void TestPdfTab::navigationUpdatesPage()
{
    QString error;
    QVERIFY2(m_tab->openFile(fixturePath(QStringLiteral("simple.pdf")), &error),
             qPrintable(error));
    QSignalSpy spy(m_tab, &PdfTab::pageChanged);
    m_tab->view()->goToPage(2);
    QTRY_COMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toInt(), 2);
    QCOMPARE(m_tab->view()->currentPage(), 2);
}

void TestPdfTab::thumbnailsFollowVisibility()
{
    QString error;
    QVERIFY2(m_tab->openFile(fixturePath(QStringLiteral("simple.pdf")), &error),
             qPrintable(error));
    m_tab->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_tab));
    QTest::qWait(100);

    QVERIFY(m_tab->thumbnails());
    m_tab->setThumbnailsVisible(true);
    QTRY_VERIFY(m_tab->thumbnailsVisible());
    QTRY_VERIFY(m_tab->thumbnails()->width() > 100);

    m_tab->setThumbnailsVisible(false);
    QTRY_VERIFY(!m_tab->thumbnailsVisible());
}

void TestPdfTab::exposesMetadata()
{
    QString error;
    QVERIFY2(m_tab->openFile(fixturePath(QStringLiteral("simple.pdf")), &error),
             qPrintable(error));
    QCOMPARE(m_tab->metaData(QPdfDocument::MetaDataField::Title),
             QStringLiteral("Simple fixture"));
    QCOMPARE(m_tab->metaData(QPdfDocument::MetaDataField::Producer),
             QStringLiteral("DocForge Desktop Fixtures"));
}

QTEST_MAIN(TestPdfTab)

#include "tst_pdftab.moc"

#include <QtTest>

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QSettings>
#include <QSpinBox>
#include <QTabBar>
#include <QTabWidget>
#include <QTemporaryDir>

#include "app/Application.h"
#include "core/Settings.h"
#include "pdf/PdfTab.h"
#include "pdf/ThumbnailList.h"
#include "ui/CommandPaletteDialog.h"
#include "ui/MainWindow.h"

using namespace df;

namespace {

QString fixturePath(const QString &name)
{
    return QStringLiteral(DOCFORGE_FIXTURE_DIR) + QLatin1Char('/') + name;
}

}  // namespace

class TestMainWindow : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();

    void startsWithHomeTab();
    void opensDocumentsInTabs();
    void drivesSearchFromToolbar();
    void drivesZoomAndRotation();
    void switchesLanguage();
    void switchesTheme();
    void closesDocumentTab();
    void enablesDocumentToolActions();
    void commandPaletteFiltersAndTriggers();

private:
    QTabWidget *tabs() const;
    PdfTab *currentPdf() const;

    std::unique_ptr<QTemporaryDir> m_home;
    std::unique_ptr<Application> m_application;
    std::unique_ptr<MainWindow> m_window;
};

void TestMainWindow::initTestCase()
{
    m_home = std::make_unique<QTemporaryDir>();
    QVERIFY(m_home->isValid());
    qputenv("DOCFORGE_DESKTOP_HOME", m_home->path().toUtf8());
    QCoreApplication::setOrganizationName(QStringLiteral("DocForge"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("docforge.local"));
    QCoreApplication::setApplicationName(QStringLiteral("DocForge Desktop Test"));
    QSettings().clear();

    QString error;
    m_application = std::make_unique<Application>(*qApp);
    QVERIFY2(m_application->initialize(&error), qPrintable(error));

    m_window = std::make_unique<MainWindow>(*m_application);
    m_window->resize(1200, 800);
    m_window->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_window.get()));
}

void TestMainWindow::cleanupTestCase()
{
    m_window.reset();
    m_application.reset();
    m_home.reset();
}

QTabWidget *TestMainWindow::tabs() const
{
    return m_window->findChild<QTabWidget *>(QStringLiteral("MainTabs"));
}

PdfTab *TestMainWindow::currentPdf() const
{
    return qobject_cast<PdfTab *>(tabs() ? tabs()->currentWidget() : nullptr);
}

void TestMainWindow::startsWithHomeTab()
{
    QVERIFY(tabs());
    QCOMPARE(tabs()->count(), 2);
    QCOMPARE(tabs()->tabText(0), QStringLiteral("Home"));
    QCOMPARE(tabs()->tabText(1), QStringLiteral("Library"));
    QCOMPARE(m_window->windowTitle(), QStringLiteral("DocForge Desktop"));
    QVERIFY(!tabs()->tabBar()->tabButton(0, QTabBar::RightSide));
    QVERIFY(!tabs()->tabBar()->tabButton(1, QTabBar::RightSide));
}

void TestMainWindow::opensDocumentsInTabs()
{
    m_window->openPaths({fixturePath(QStringLiteral("simple.pdf"))});
    QCOMPARE(tabs()->count(), 3);
    PdfTab *tab = currentPdf();
    QVERIFY(tab);
    QCOMPARE(tab->pageCount(), 3);
    QCOMPARE(tabs()->tabText(2), QStringLiteral("simple.pdf"));
    QCOMPARE(m_window->windowTitle(),
             QStringLiteral("simple.pdf — DocForge Desktop"));

    auto *pageSpin = m_window->findChild<QSpinBox *>(QStringLiteral("PageSpin"));
    QVERIFY(pageSpin);
    QCOMPARE(pageSpin->minimum(), 1);
    QCOMPARE(pageSpin->maximum(), 3);

    QTRY_VERIFY(tab->thumbnailsVisible());
    QTRY_VERIFY(tab->thumbnails()->width() > 100);
    QVERIFY(!tab->view()->viewport()->size().isEmpty());

    // Opening the same document again focuses the existing tab.
    m_window->openPaths({fixturePath(QStringLiteral("simple.pdf"))});
    QCOMPARE(tabs()->count(), 3);
}

void TestMainWindow::drivesSearchFromToolbar()
{
    QVERIFY(currentPdf());
    auto *search = m_window->findChild<QLineEdit *>(QStringLiteral("SearchEdit"));
    QVERIFY(search);
    auto *count = m_window->findChild<QLabel *>(QStringLiteral("SearchCount"));
    QVERIFY(count);

    search->setText(QStringLiteral("Page"));
    QTest::keyClick(search, Qt::Key_Return);
    QTRY_VERIFY_WITH_TIMEOUT(count->text().contains(QStringLiteral("1 of 3")),
                             10000);

    auto *findNext = m_window->findChild<QAction *>(QStringLiteral("FindAction"));
    QVERIFY(findNext);
    search->clear();
    QTRY_COMPARE_WITH_TIMEOUT(
        m_window->findChild<QLabel *>(QStringLiteral("SearchCount"))->text(),
        QString(), 10000);
}

void TestMainWindow::drivesZoomAndRotation()
{
    PdfTab *tab = currentPdf();
    QVERIFY(tab);
    auto *zoom = m_window->findChild<QComboBox *>(QStringLiteral("ZoomCombo"));
    QVERIFY(zoom);

    auto *zoomIn = m_window->findChild<QAction *>(QStringLiteral("ZoomInAction"));
    QVERIFY(zoomIn);
    const qreal before = tab->view()->zoomFactor();
    zoomIn->trigger();
    QVERIFY(tab->view()->zoomFactor() > before);

    auto *fitPage = m_window->findChild<QAction *>(QStringLiteral("FitPageAction"));
    QVERIFY(fitPage);
    fitPage->trigger();
    QCOMPARE(tab->view()->zoomMode(), PdfView::ZoomMode::FitPage);

    auto *rotate =
        m_window->findChild<QAction *>(QStringLiteral("RotateRightAction"));
    QVERIFY(rotate);
    const int previousRotation = tab->view()->viewRotation();
    rotate->trigger();
    QCOMPARE(tab->view()->viewRotation(), (previousRotation + 90) % 360);

    auto *thumbnails =
        m_window->findChild<QAction *>(QStringLiteral("ThumbnailsAction"));
    QVERIFY(thumbnails);
    QVERIFY(thumbnails->isCheckable());
}

void TestMainWindow::switchesLanguage()
{
    QCOMPARE(m_window->menuBar()->actions().at(0)->text(), QStringLiteral("&File"));
    m_application->setLanguage(QStringLiteral("ro"));
    QTRY_COMPARE(m_window->menuBar()->actions().at(0)->text(),
                 QStringLiteral("&Fișier"));
    QTRY_COMPARE(m_window->menuBar()->actions().at(1)->text(),
                 QStringLiteral("&Editare"));
    QTRY_COMPARE(tabs()->tabText(0), QStringLiteral("Acasă"));
    auto *tools = m_window->findChild<QAction *>(
        QStringLiteral("DocumentToolsAction"));
    QVERIFY(tools);
    QTRY_COMPARE(tools->text(), QStringLiteral("&Instrumente pentru documente…"));
    QTRY_COMPARE(tools->toolTip(),
                 QStringLiteral("OCR, conversie, tabele, comparare, radiere și utilitare"));
    m_application->setLanguage(QStringLiteral("en"));
    QTRY_COMPARE(m_window->menuBar()->actions().at(0)->text(),
                 QStringLiteral("&File"));
    QTRY_COMPARE(tabs()->tabText(0), QStringLiteral("Home"));
}

void TestMainWindow::switchesTheme()
{
    const ThemeMode previous = m_application->theme();
    m_application->setTheme(ThemeMode::Dark);
    QCOMPARE(m_application->theme(), ThemeMode::Dark);
    QCOMPARE(Settings::theme(), ThemeMode::Dark);
    m_application->setTheme(ThemeMode::Light);
    QCOMPARE(m_application->theme(), ThemeMode::Light);
    QCOMPARE(Settings::theme(), ThemeMode::Light);
    m_application->setTheme(previous);
}

void TestMainWindow::enablesDocumentToolActions()
{
    auto *tools = m_window->findChild<QAction *>(
        QStringLiteral("DocumentToolsAction"));
    auto *forms = m_window->findChild<QAction *>(
        QStringLiteral("FormAction"));
    auto *inspector = m_window->findChild<QAction *>(
        QStringLiteral("TechnicalInspectorAction"));
    QVERIFY(tools && forms && inspector);
    QVERIFY(!tools->isEnabled());
    QVERIFY(!forms->isEnabled());
    QVERIFY(!inspector->isEnabled());
    m_window->openPaths({fixturePath(QStringLiteral("simple.pdf"))});
    QTRY_VERIFY(tools->isEnabled());
    QTRY_VERIFY(forms->isEnabled());
    QTRY_VERIFY(inspector->isEnabled());
    QVERIFY(tools->text().contains(QStringLiteral("Document tools")));
}

void TestMainWindow::commandPaletteFiltersAndTriggers()
{
    auto *paletteAction = m_window->findChild<QAction *>(
        QStringLiteral("CommandPaletteAction"));
    QVERIFY(paletteAction);
    QCOMPARE(paletteAction->shortcut(), QKeySequence(QStringLiteral("Ctrl+K")));
    bool triggered = false;
    CommandPaletteItem first;
    first.title = QStringLiteral("Compress");
    first.callback = [] {};
    CommandPaletteItem second;
    second.title = QStringLiteral("Backup");
    second.subtitle = QStringLiteral("Local archive");
    second.callback = [&triggered] { triggered = true; };
    CommandPaletteDialog dialog({first, second});
    QCOMPARE(dialog.visibleCount(), 2);
    dialog.setSearchText(QStringLiteral("archive"));
    QCOMPARE(dialog.visibleCount(), 1);
    QVERIFY(dialog.triggerFirstVisible());
    QVERIFY(triggered);
}

void TestMainWindow::closesDocumentTab()
{
    QVERIFY(tabs());
    QVERIFY(currentPdf());
    emit tabs()->tabCloseRequested(tabs()->currentIndex());
    QTRY_COMPARE(tabs()->count(), 2);
    QCOMPARE(m_window->windowTitle(), QStringLiteral("DocForge Desktop"));
}

QTEST_MAIN(TestMainWindow)

#include "tst_mainwindow.moc"

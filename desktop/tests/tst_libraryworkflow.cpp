#include <QtTest>

#include <QAction>
#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QScopeGuard>
#include <QSettings>
#include <QSignalSpy>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTableWidget>

#include "app/Application.h"
#include "core/AppPaths.h"
#include "core/Database.h"
#include "pdf/PdfTab.h"
#include "ui/LibraryWidget.h"
#include "ui/PageOrganizerDialog.h"
#include "ui/MainWindow.h"

using namespace df;

namespace {
QString fixturePath(const QString &name)
{
    return QStringLiteral(DOCFORGE_FIXTURE_DIR) + QLatin1Char('/') + name;
}
}  // namespace

class TestLibraryWorkflow : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void completeLibraryAndDraftWorkflow();
};

void TestLibraryWorkflow::initTestCase()
{
    // m_home is created in the test so all paths are isolated.
}

void TestLibraryWorkflow::cleanupTestCase() {}

void TestLibraryWorkflow::completeLibraryAndDraftWorkflow()
{
    QTemporaryDir home;
    QVERIFY(home.isValid());
    qputenv("DOCFORGE_DESKTOP_HOME", home.path().toUtf8());
    QCoreApplication::setOrganizationName(QStringLiteral("DocForge"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("docforge.local"));
    QCoreApplication::setApplicationName(QStringLiteral("DocForge Desktop Test"));
    QSettings().clear();
    QString error;
    Application application(*qApp);
    QVERIFY2(application.initialize(&error), qPrintable(error));
    Database *database = application.database();
    QVERIFY(database);

    const QString externalA = home.filePath(QStringLiteral("external-a.pdf"));
    const QString externalB = home.filePath(QStringLiteral("external-b.pdf"));
    const QString externalC = home.filePath(QStringLiteral("external-c.pdf"));
    QVERIFY(QFile::copy(fixturePath(QStringLiteral("simple.pdf")), externalA));
    QVERIFY(QFile::copy(fixturePath(QStringLiteral("two-source-b.pdf")), externalB));
    QVERIFY(QFile::copy(fixturePath(QStringLiteral("rotated.pdf")), externalC));

    MainWindow window(application);
    window.resize(1200, 850);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *tabs = window.findChild<QTabWidget *>(QStringLiteral("MainTabs"));
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 2);
    tabs->setCurrentIndex(1);
    auto *library = window.findChild<LibraryWidget *>();
    QVERIFY(library);

    QVERIFY2(library->addReferenceFile(externalA, &error), qPrintable(error));
    QVERIFY2(library->importCopyFile(externalB, &error), qPrintable(error));
    QVERIFY2(library->addReferenceFile(externalC, &error), qPrintable(error));
    QCOMPARE(library->visibleRowCount(), 3);

    QList<LibraryItem> items = database->libraryItems();
    QCOMPARE(items.size(), 3);
    qint64 copyId = 0;
    QString managedPath;
    for (const LibraryItem &item : items) {
        if (!item.managedPath.isEmpty()) {
            copyId = item.id;
            managedPath = item.managedPath;
        }
    }
    QVERIFY(copyId > 0);
    QVERIFY(!managedPath.isEmpty());
    QVERIFY(QFileInfo::exists(managedPath));
    QVERIFY(QFileInfo::exists(externalB));
    QVERIFY(managedPath.startsWith(QFileInfo(AppPaths::libraryDir()).absoluteFilePath()));

    QVERIFY(library->setItemTags(copyId,
                                 {QStringLiteral("acceptance"),
                                  QStringLiteral("copy")}));
    QVERIFY(library->setItemCollection(copyId, QStringLiteral("Acceptance")));
    QVERIFY(library->setItemFavorite(copyId, true));
    const LibraryItem stored = [&] {
        for (const LibraryItem &item : database->libraryItems()) {
            if (item.id == copyId)
                return item;
        }
        return LibraryItem();
    }();
    QVERIFY(stored.favorite);
    QCOMPARE(stored.collection, QStringLiteral("Acceptance"));
    QCOMPARE(stored.tags.size(), 2);
    const QStringList managedFiles = QDir(AppPaths::libraryDir()).entryList(QDir::Files);
    QVERIFY2(library->addReferenceFile(externalB, &error), qPrintable(error));
    QCOMPARE(database->libraryItemByManagedPath(managedPath), copyId);
    QVERIFY(!library->importCopyFile(externalB, &error));
    QCOMPARE(QDir(AppPaths::libraryDir()).entryList(QDir::Files), managedFiles);
    QCOMPARE(database->libraryItemByManagedPath(managedPath), copyId);

    const QString failureConnection = QStringLiteral("library-import-fault-fixture");
    {
        const auto removeConnection = qScopeGuard([&] {
            QSqlDatabase::removeDatabase(failureConnection);
        });
        auto connection = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), failureConnection);
        connection.setDatabaseName(database->path());
        QVERIFY(connection.open());
        QSqlQuery query(connection);
        QVERIFY(query.exec(QStringLiteral(
            "CREATE TRIGGER reject_managed_import BEFORE UPDATE OF managed_path ON library_items "
            "BEGIN SELECT RAISE(ABORT, 'import registration fault'); END")));
        QVERIFY(!library->importCopyFile(externalC, &error));
        QVERIFY2(error.contains(QStringLiteral("import registration fault")), qPrintable(error));
        QCOMPARE(QDir(AppPaths::libraryDir()).entryList(QDir::AllEntries | QDir::Hidden |
                                                        QDir::NoDotAndDotDot), managedFiles);
        QVERIFY(query.exec(QStringLiteral("DROP TRIGGER reject_managed_import")));
    }
    auto sourceC = QFile(externalC);
    auto fixtureC = QFile(fixturePath(QStringLiteral("rotated.pdf")));
    QVERIFY(sourceC.open(QIODevice::ReadOnly));
    QVERIFY(fixtureC.open(QIODevice::ReadOnly));
    QCOMPARE(sourceC.readAll(), fixtureC.readAll());
    sourceC.close();
    fixtureC.close();

    library->setSearchText(QStringLiteral("external-b"));
    QCOMPARE(library->visibleRowCount(), 1);
    library->setSearchText(QString());
    library->setFilterMode(QStringLiteral("favorites"));
    QCOMPARE(library->visibleRowCount(), 1);
    library->setFilterMode(QStringLiteral("all"));

    // Opening the managed copy through the table adds a document tab.
    int row = -1;
    for (int index = 0; index < library->visibleRowCount(); ++index) {
        if (library->idAtRow(index) == copyId)
            row = index;
    }
    QVERIFY(row >= 0);
    auto *table = library->findChild<QTableWidget *>(QStringLiteral("LibraryTable"));
    QVERIFY(table);
    table->selectRow(row);
    QSignalSpy openSpy(library, &LibraryWidget::openPathRequested);
    const int tabsBefore = tabs->count();
    QVERIFY(library->openItemAt(row));
    QTRY_COMPARE(openSpy.count(), 1);
    QCOMPARE(openSpy.first().first().toString(), managedPath);
    QTRY_COMPARE(tabs->count(), tabsBefore + 1);
    auto *opened = qobject_cast<PdfTab *>(tabs->currentWidget());
    QVERIFY(opened);
    QCOMPARE(opened->filePath(), managedPath);

    // Missing reference detection without touching the original managed copy.
    QVERIFY(QFile::remove(externalA));
    library->setSearchText(QString());
    library->refresh();
    library->setFilterMode(QStringLiteral("missing"));
    QCOMPARE(library->visibleRowCount(), 1);
    QVERIFY(library->isRowMissing(0));
    library->setFilterMode(QStringLiteral("all"));

    // Removing the external reference never deletes other originals.
    qint64 referenceC = 0;
    for (const LibraryItem &item : database->libraryItems()) {
        if (item.path == QFileInfo(externalC).absoluteFilePath()) {
            referenceC = item.id;
            QVERIFY(item.managedPath.isEmpty());
        }
    }
    QVERIFY(referenceC > 0);
    QVERIFY(library->removeItem(referenceC, false, &error));
    QVERIFY(QFileInfo::exists(externalC));

    // Persistence across a new database connection.
    Database second;
    QVERIFY2(second.open(database->path(), &error), qPrintable(error));
    QVERIFY(second.libraryItems().size() >= 2);

    // Removing the managed copy deletes only the app-managed file.
    QVERIFY(library->removeItem(copyId, true, &error));
    QVERIFY(!QFileInfo::exists(managedPath));
    QVERIFY(QFileInfo::exists(externalB));

    // Draft source-change detection uses the recorded metadata.
    const QString draftPath = home.filePath(QStringLiteral("draft.json"));
    QFile draftFile(draftPath);
    QVERIFY(draftFile.open(QIODevice::WriteOnly));
    draftFile.write("{}");
    draftFile.close();
    const QFileInfo sourceInfo(externalB);
    const qint64 draftId = database->saveDraft(
        QStringLiteral("editor"), externalB, QStringLiteral("Source"), draftPath,
        sourceInfo.lastModified().toMSecsSinceEpoch(), sourceInfo.size());
    QVERIFY(draftId > 0);
    const DraftRecord draft = database->draftById(draftId);
    QVERIFY(draftSourceMatches(draft));
    QFile append(externalB);
    QVERIFY(append.open(QIODevice::Append));
    append.write("changed");
    append.close();
    QVERIFY(!draftSourceMatches(draft));
    QVERIFY(database->removeDraft(draftId));
    QFile::remove(draftPath);

    // Organizer draft recovery through the actual MainWindow path.
    QJsonArray organizerPages;
    organizerPages.append(QJsonObject{{QStringLiteral("source"), externalB},
                                      {QStringLiteral("page"), 0}});
    QJsonObject organizerPlan;
    organizerPlan.insert(QStringLiteral("pages"), organizerPages);
    const QString organizerPath =
        home.filePath(QStringLiteral("organizer-draft.json"));
    QFile organizerFile(organizerPath);
    QVERIFY(organizerFile.open(QIODevice::WriteOnly));
    organizerFile.write(QJsonDocument(organizerPlan).toJson(QJsonDocument::Compact));
    organizerFile.close();
    const qint64 organizerDraftId = database->saveDraft(
        QStringLiteral("organizer"), QStringLiteral(""),
        QStringLiteral("Recovered organizer plan"), organizerPath, 0, 0);
    QVERIFY(organizerDraftId > 0);
    window.recoverDraft(organizerDraftId);
    auto *organizer = window.findChild<PageOrganizerDialog *>();
    QVERIFY(organizer);
    QTRY_COMPARE(organizer->pageRowCount(), 1);
    organizer->close();
    window.close();
}

QTEST_MAIN(TestLibraryWorkflow)

#include "tst_libraryworkflow.moc"

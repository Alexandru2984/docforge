#include <QtTest>

#include <QFile>
#include <QTemporaryDir>

#include "core/AppPaths.h"
#include "core/Database.h"

using namespace df;

class TestStorage : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void createsSchema();
    void tracksRecentFiles();
    void keepsFavoritesWhenClearing();
    void recordsJobHistory();
    void reopensExistingDatabase();
    void storesLibraryItems();
    void storesDrafts();
    void preservesMultipleDraftPaths();
    void honorsDataRootOverride();

private:
    QTemporaryDir *m_dir{nullptr};
    Database *m_database{nullptr};
    QString m_databasePath;
};

void TestStorage::init()
{
    m_dir = new QTemporaryDir;
    QVERIFY(m_dir->isValid());
    m_databasePath = m_dir->filePath(QStringLiteral("store/docforge.db"));
    m_database = new Database;
    QString error;
    QVERIFY2(m_database->open(m_databasePath, &error), qPrintable(error));
}

void TestStorage::cleanup()
{
    delete m_database;
    m_database = nullptr;
    delete m_dir;
    m_dir = nullptr;
}

void TestStorage::createsSchema()
{
    QCOMPARE(m_database->schemaVersion(), 3);
    QVERIFY(m_database->isOpen());
    QVERIFY(QFile::exists(m_databasePath));
}

void TestStorage::tracksRecentFiles()
{
    const QString first = m_dir->filePath(QStringLiteral("first.pdf"));
    const QString second = m_dir->filePath(QStringLiteral("second.pdf"));
    QFile file(first);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("pdf");
    file.close();

    QVERIFY(m_database->addRecentFile(first, 3));
    QVERIFY(m_database->addRecentFile(second, 7));
    const QList<RecentFile> files = m_database->recentFiles();
    QCOMPARE(files.size(), 2);
    QVERIFY(files.at(0).missing);
    QVERIFY(!files.at(1).missing);
    QCOMPARE(files.at(1).pageCount, 3);
    QCOMPARE(files.at(1).sizeBytes, 3);

    QVERIFY(m_database->setFavorite(first, true));
    const QList<RecentFile> favorited = m_database->recentFiles();
    QCOMPARE(favorited.at(0).path, QFileInfo(first).absoluteFilePath());
    QVERIFY(favorited.at(0).favorite);

    QVERIFY(m_database->removeRecentFile(first));
    QCOMPARE(m_database->recentFiles().size(), 1);
}

void TestStorage::keepsFavoritesWhenClearing()
{
    const QString favorite = m_dir->filePath(QStringLiteral("favorite.pdf"));
    const QString regular = m_dir->filePath(QStringLiteral("regular.pdf"));
    QVERIFY(m_database->addRecentFile(favorite, 1));
    QVERIFY(m_database->addRecentFile(regular, 1));
    QVERIFY(m_database->setFavorite(favorite, true));
    QVERIFY(m_database->clearRecentFiles(true));
    const QList<RecentFile> files = m_database->recentFiles();
    QCOMPARE(files.size(), 1);
    QCOMPARE(files.at(0).path, QFileInfo(favorite).absoluteFilePath());
}

void TestStorage::recordsJobHistory()
{
    const QDateTime started = QDateTime::currentDateTime();
    const qint64 id = m_database->recordJob(
        QStringLiteral("merge"), {QStringLiteral("/tmp/a.pdf")},
        QStringLiteral("/tmp/out"), QStringLiteral("succeeded"), QString(), started,
        1200);
    QVERIFY2(id > 0, qPrintable(m_database->lastError()));
    const QList<JobRecord> history = m_database->jobHistory();
    QCOMPARE(history.size(), 1);
    QCOMPARE(history.at(0).kind, QStringLiteral("merge"));
    QCOMPARE(history.at(0).status, QStringLiteral("succeeded"));
    QCOMPARE(history.at(0).inputs, QStringList{QStringLiteral("/tmp/a.pdf")});
    QCOMPARE(history.at(0).durationMs, qint64(1200));
    QVERIFY(m_database->clearJobHistory());
    QVERIFY(m_database->jobHistory().isEmpty());
}

void TestStorage::reopensExistingDatabase()
{
    const QString path = m_dir->filePath(QStringLiteral("reopen.pdf"));
    QVERIFY(m_database->addRecentFile(path, 2));
    delete m_database;
    m_database = new Database;
    QString error;
    QVERIFY2(m_database->open(m_databasePath, &error), qPrintable(error));
    QCOMPARE(m_database->schemaVersion(), 3);
    QCOMPARE(m_database->recentFiles().size(), 1);
}

void TestStorage::storesLibraryItems()
{
    const QString path = m_dir->filePath(QStringLiteral("library.pdf"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("pdf-data");
    file.close();
    const qint64 id = m_database->addLibraryItem(path, QString(),
                                                 QStringLiteral("Library PDF"), 4);
    QVERIFY2(id > 0, qPrintable(m_database->lastError()));
    QList<LibraryItem> items = m_database->libraryItems();
    QCOMPARE(items.size(), 1);
    QCOMPARE(items.first().title, QStringLiteral("Library PDF"));
    QCOMPARE(items.first().pageCount, 4);
    QVERIFY(!items.first().missing);
    QVERIFY(m_database->setLibraryFavorite(id, true));
    QVERIFY(m_database->setLibraryTags(id, {QStringLiteral("invoice"),
                                            QStringLiteral("2026")}));
    QVERIFY(m_database->addLibraryCollection(QStringLiteral("Finance")));
    QVERIFY(m_database->setLibraryCollection(id, QStringLiteral("Finance")));
    items = m_database->libraryItems();
    QCOMPARE(items.first().tags.size(), 2);
    QCOMPARE(items.first().collection, QStringLiteral("Finance"));
    QVERIFY(items.first().favorite);
    QCOMPARE(m_database->libraryCollections().size(), 1);
    QVERIFY(m_database->removeLibraryItem(id));
    QVERIFY(m_database->libraryItems().isEmpty());
}

void TestStorage::storesDrafts()
{
    const QString source = m_dir->filePath(QStringLiteral("source.pdf"));
    const QString draft = m_dir->filePath(QStringLiteral("draft.json"));
    QFile file(draft);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("{}");
    file.close();
    const qint64 id = m_database->saveDraft(
        QStringLiteral("editor"), source, QStringLiteral("Source"), draft,
        1234, 5678);
    QVERIFY(id > 0);
    DraftRecord record = m_database->draftForSource(QStringLiteral("editor"), source);
    QCOMPARE(record.id, id);
    QCOMPARE(record.name, QStringLiteral("Source"));
    QCOMPARE(record.sourceMtime, qint64(1234));
    QCOMPARE(m_database->drafts().size(), 1);
    QVERIFY(m_database->renameDraft(id, QStringLiteral("Renamed")));
    QCOMPARE(m_database->draftById(id).name, QStringLiteral("Renamed"));
    const QString duplicate = m_dir->filePath(QStringLiteral("draft-copy.json"));
    QVERIFY2(m_database->duplicateDraft(id, duplicate) > 0,
             qPrintable(m_database->lastError()));
    QCOMPARE(m_database->drafts().size(), 2);
    QVERIFY(m_database->removeDraft(id));
    QCOMPARE(m_database->drafts().size(), 1);
}

void TestStorage::preservesMultipleDraftPaths()
{
    const QString first = m_dir->filePath(QStringLiteral("first-flow.json"));
    const QString second = m_dir->filePath(QStringLiteral("second-flow.json"));
    const qint64 firstId = m_database->saveDraft(
        QStringLiteral("flow"), {}, QStringLiteral("First"), first, 0, 0);
    const qint64 secondId = m_database->saveDraft(
        QStringLiteral("flow"), {}, QStringLiteral("Second"), second, 0, 0);
    QVERIFY(firstId > 0);
    QVERIFY(secondId > 0);
    QVERIFY(firstId != secondId);
    QCOMPARE(m_database->saveDraft(QStringLiteral("flow"), {}, QStringLiteral("Revised"),
                                  first, 0, 0), firstId);
    QCOMPARE(m_database->drafts().size(), 2);
    QCOMPARE(m_database->draftById(firstId).draftPath, first);
    QCOMPARE(m_database->draftById(secondId).draftPath, second);
}

void TestStorage::honorsDataRootOverride()
{
    const QByteArray previous = qgetenv("DOCFORGE_DESKTOP_HOME");
    qputenv("DOCFORGE_DESKTOP_HOME", m_dir->path().toUtf8());
    const QString data = AppPaths::dataDir();
    const QString database = AppPaths::databasePath();
    QCOMPARE(data, m_dir->filePath(QStringLiteral("data")));
    QCOMPARE(database, m_dir->filePath(QStringLiteral("data/docforge.db")));
    QString error;
    QVERIFY2(AppPaths::ensureDirs(&error), qPrintable(error));
    QVERIFY(QFileInfo::exists(AppPaths::logsDir()));
    if (previous.isEmpty())
        qunsetenv("DOCFORGE_DESKTOP_HOME");
    else
        qputenv("DOCFORGE_DESKTOP_HOME", previous);
}

QTEST_GUILESS_MAIN(TestStorage)

#include "tst_storage.moc"

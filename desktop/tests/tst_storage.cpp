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
    QCOMPARE(m_database->schemaVersion(), 1);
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
    QCOMPARE(m_database->schemaVersion(), 1);
    QCOMPARE(m_database->recentFiles().size(), 1);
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

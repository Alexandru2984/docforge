#include <QtTest>

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QTabWidget>

#include "core/AppPaths.h"
#include "core/BackupService.h"
#include "core/Database.h"
#include "core/DocumentLifecycle.h"
#include "processing/HelperRuntime.h"
#include "ui/BackupDialog.h"
#include "ui/TrashDialog.h"
#include "ui/VersionHistoryDialog.h"

using namespace df;

namespace {

QString fixturePath(const QString &name)
{
    return QStringLiteral(DOCFORGE_FIXTURE_DIR) + QLatin1Char('/') + name;
}

QByteArray hashFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256);
}

bool copyFixture(const QString &fixture, const QString &target)
{
    return QFile::copy(fixture, target) && QFileInfo::exists(target);
}

}  // namespace

class TestLifecycle : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void versionsAndRestore();
    void externalReferencesAreNeverTrashed();
    void trashAndPermanentDeletion();
    void deletingVersionPreservesSharedFile();
    void backupVerifyAndRestore();
    void backupRejectsUnexpectedArchiveMember();
    void backupFailsBeforePublishingMissingManagedContent();
    void lifecycleDialogs();
    void schemaAndInterruptedHistory();

private:
    qint64 managedDocument(const QString &fixture, const QString &name);

    std::unique_ptr<QTemporaryDir> m_home;
    std::unique_ptr<QTemporaryDir> m_output;
    std::unique_ptr<QTemporaryDir> m_databaseDir;
    std::unique_ptr<Database> m_database;
    std::unique_ptr<DocumentLifecycle> m_lifecycle;
};

void TestLifecycle::initTestCase()
{
    Q_INIT_RESOURCE(docforge);
    m_home = std::make_unique<QTemporaryDir>();
    m_output = std::make_unique<QTemporaryDir>();
    m_databaseDir = std::make_unique<QTemporaryDir>();
    QVERIFY(m_home->isValid() && m_output->isValid() && m_databaseDir->isValid());
    qputenv("DOCFORGE_DESKTOP_HOME", m_home->path().toUtf8());
    QString error;
    QVERIFY2(AppPaths::ensureDirs(&error), qPrintable(error));
    const QString venv =
        QStringLiteral(DOCFORGE_SOURCE_DIR) + QStringLiteral("/.venv/bin/python");
    if (QFileInfo::exists(venv))
        qputenv("DOCFORGE_HELPER_PYTHON", venv.toUtf8());
    m_database = std::make_unique<Database>();
    QVERIFY2(m_database->open(m_databaseDir->filePath(QStringLiteral("life.db")),
                              &error),
             qPrintable(error));
    m_lifecycle = std::make_unique<DocumentLifecycle>(m_database.get());
}

void TestLifecycle::cleanupTestCase()
{
    m_lifecycle.reset();
    m_database.reset();
    m_databaseDir.reset();
    m_output.reset();
    m_home.reset();
}

qint64 TestLifecycle::managedDocument(const QString &fixture,
                                      const QString &name)
{
    const QString target = QDir(AppPaths::libraryDir()).filePath(name);
    if (!copyFixture(fixture, target))
        return 0;
    return m_database->addLibraryItem(target, target, name, 3);
}

void TestLifecycle::versionsAndRestore()
{
    const qint64 id = managedDocument(fixturePath(QStringLiteral("simple.pdf")),
                                      QStringLiteral("versions.pdf"));
    QVERIFY(id > 0);
    QString error;
    qint64 first = 0;
    QVERIFY2(m_lifecycle->addVersion(id, QStringLiteral("Initial"),
                                     QStringLiteral("Original synthetic PDF"),
                                     QStringLiteral("import"), &first, &error),
             qPrintable(error));
    QVERIFY(first > 0);
    const DocumentVersion version = m_database->documentVersionById(first);
    QCOMPARE(version.documentId, id);
    QCOMPARE(version.versionNumber, 1);
    QVERIFY(QFileInfo::exists(version.path));
    QCOMPARE(version.sizeBytes, QFileInfo(version.path).size());
    QCOMPARE(version.sha256, DocumentLifecycle::sha256(version.path));
    const QByteArray firstHash = hashFile(version.path);

    const QString managed =
        QDir(AppPaths::libraryDir()).filePath(QStringLiteral("versions.pdf"));
    QFile::remove(managed);
    QVERIFY(copyFixture(fixturePath(QStringLiteral("multirun.pdf")), managed));
    qint64 second = 0;
    QVERIFY(m_lifecycle->addVersion(id, QStringLiteral("Second"), {}, {},
                                    &second, &error));
    QCOMPARE(m_database->documentVersionById(second).versionNumber, 2);
    QVERIFY(hashFile(managed) != firstHash);

    qint64 restored = 0;
    QVERIFY2(m_lifecycle->restoreVersionAsNew(first, &error, &restored),
             qPrintable(error));
    QCOMPARE(hashFile(managed), firstHash);
    QCOMPARE(m_database->documentVersionById(restored).versionNumber, 4);
    QVERIFY(m_database->documentVersionById(restored).revisionName.contains(
        QStringLiteral("Restored")));

    qint64 duplicate = 0;
    QVERIFY2(m_lifecycle->duplicateVersionAsDocument(first, &error, &duplicate),
             qPrintable(error));
    QVERIFY(duplicate > 0);
    QCOMPARE(m_database->libraryItems().size(), 2);
    QCOMPARE(m_database->libraryItemByManagedPath(managed), id);
}

void TestLifecycle::externalReferencesAreNeverTrashed()
{
    const QString reference = m_output->filePath(QStringLiteral("external.pdf"));
    QVERIFY(copyFixture(fixturePath(QStringLiteral("simple.pdf")), reference));
    const qint64 id = m_database->addLibraryItem(
        reference, QString(), QStringLiteral("External reference"), 3);
    QVERIFY(id > 0);
    const QByteArray before = hashFile(reference);
    QString error;
    QVERIFY(!m_lifecycle->trashDocument(id, &error));
    QVERIFY(error.contains(QStringLiteral("External")));
    QCOMPARE(hashFile(reference), before);
    QVERIFY(m_database->libraryItemByPath(reference) == id);
}

void TestLifecycle::trashAndPermanentDeletion()
{
    const qint64 id = managedDocument(fixturePath(QStringLiteral("simple.pdf")),
                                      QStringLiteral("trash.pdf"));
    QVERIFY(id > 0);
    const QString managed = QDir(AppPaths::libraryDir())
                                .filePath(QStringLiteral("trash.pdf"));
    QString error;
    qint64 versionId = 0;
    QVERIFY2(m_lifecycle->addVersion(id, QStringLiteral("Trash test"), {}, {},
                                     &versionId, &error), qPrintable(error));
    const DocumentVersion version = m_database->documentVersionById(versionId);
    const QString versionPath = version.path;
    QVERIFY(QFileInfo::exists(versionPath));
    QVERIFY(m_lifecycle->trashVersion(versionId, &error));
    QVERIFY(m_database->documentVersions(id).isEmpty());
    QCOMPARE(m_database->trashedDocumentVersions().size(), 1);
    QVERIFY(QFileInfo::exists(versionPath));
    QVERIFY(m_lifecycle->restoreVersion(versionId, &error));
    QCOMPARE(m_database->documentVersions(id).size(), 1);

    QVERIFY(m_lifecycle->trashDocument(id, &error));
    QVERIFY(m_database->libraryItemByManagedPath(managed) == 0);
    bool inTrash = false;
    for (const LibraryItem &item : m_database->trashedLibraryItems())
        if (item.id == id)
            inTrash = true;
    QVERIFY(inTrash);
    QVERIFY(QFileInfo::exists(managed));
    QVERIFY(m_lifecycle->restoreDocument(id, &error));
    QCOMPARE(m_database->libraryItemByManagedPath(managed), id);

    QVERIFY(m_lifecycle->trashVersion(versionId, &error));
    QVERIFY(m_lifecycle->deleteVersionPermanently(versionId, &error));
    QVERIFY(!QFileInfo::exists(versionPath));
    QVERIFY(m_database->documentVersionById(versionId).id == 0);

    QVERIFY(m_lifecycle->trashDocument(id, &error));
    QVERIFY(m_lifecycle->deleteDocumentPermanently(id, &error));
    QVERIFY(!QFileInfo::exists(managed));
    QVERIFY(m_database->libraryItemByManagedPath(managed) == 0);
    QVERIFY(m_database->trashedLibraryItems().isEmpty());
}

void TestLifecycle::deletingVersionPreservesSharedFile()
{
    const qint64 id = managedDocument(fixturePath(QStringLiteral("simple.pdf")),
                                      QStringLiteral("shared-version.pdf"));
    QVERIFY(id > 0);
    QString error;
    qint64 first = 0;
    QVERIFY2(m_lifecycle->addVersion(id, QStringLiteral("First"), {}, {}, &first, &error),
             qPrintable(error));
    const DocumentVersion original = m_database->documentVersionById(first);
    const QByteArray before = hashFile(original.path);
    QVERIFY(!before.isEmpty());
    DocumentVersion alias = original;
    alias.id = 0;
    alias.versionNumber = 2;
    const qint64 second = m_database->addDocumentVersion(alias, &error);
    QVERIFY2(second > 0, qPrintable(error));

    QVERIFY(!m_lifecycle->deleteVersionPermanently(first, &error));
    QCOMPARE(hashFile(original.path), before);
    QVERIFY(m_lifecycle->trashVersion(first, &error));
    QVERIFY2(m_lifecycle->deleteVersionPermanently(first, &error), qPrintable(error));
    QCOMPARE(m_database->documentVersionById(first).id, 0);
    QCOMPARE(hashFile(m_database->documentVersionById(second).path), before);
}

void TestLifecycle::backupVerifyAndRestore()
{
    if (!HelperRuntime::instance().available()) {
        if (qEnvironmentVariableIsSet("DOCFORGE_REQUIRE_HELPERS"))
            QFAIL("The helper runtime is required for backup tests");
        QSKIP("The helper runtime is not available");
    }
    const qint64 id = managedDocument(fixturePath(QStringLiteral("simple.pdf")),
                                      QStringLiteral("backup.pdf"));
    QVERIFY(id > 0);
    QString error;
    qint64 versionId = 0;
    QVERIFY2(m_lifecycle->addVersion(id, QStringLiteral("Backup version"),
                                     QStringLiteral("Included in backup"), {},
                                     &versionId, &error), qPrintable(error));
    WorkflowDefinition workflow;
    workflow.name = QStringLiteral("Backup workflow");
    workflow.steps = {WorkflowStep{QStringLiteral("compress"),
                                    WorkflowStepMode::Each,
                                    workflowKind(QStringLiteral("compress"))->defaults}};
    QVERIFY(m_database->saveWorkflow(workflow, &error) > 0);
    const QString draftFile = QDir(AppPaths::draftsDir())
                                  .filePath(QStringLiteral("backup-draft.json"));
    QFile draft(draftFile);
    QVERIFY(draft.open(QIODevice::WriteOnly));
    draft.write("{\"objects\":[]}");
    draft.close();
    QVERIFY(m_database->saveDraft(QStringLiteral("editor"), {}, QStringLiteral("Backup draft"),
                                  draftFile, 0, 0) > 0);
    const QString external = m_output->filePath(QStringLiteral("external-ref.pdf"));
    QVERIFY(copyFixture(fixturePath(QStringLiteral("simple.pdf")), external));
    QVERIFY(m_database->addLibraryItem(external, QString(),
                                       QStringLiteral("External"), 3) > 0);

    const QString archive = m_output->filePath(QStringLiteral("backup.zip"));
    const QByteArray sourceHash = hashFile(
        QDir(AppPaths::libraryDir()).filePath(QStringLiteral("backup.pdf")));
    const BackupResult created = BackupService::create(
        archive, QStringLiteral("Synthetic backup"), m_database->path());
    QVERIFY2(created.ok, qPrintable(created.error));
    QVERIFY(QFileInfo::exists(archive));
    QVERIFY(created.summary.value(QStringLiteral("external_references")).toInt() >= 1);
    const BackupResult verified = BackupService::verify(archive);
    QVERIFY2(verified.ok, qPrintable(verified.error));
    QVERIFY(verified.summary.value(QStringLiteral("files_verified")).toInt() >= 3);
    QVERIFY(!BackupService::create(archive, {}, m_database->path()).ok);

    const QString restoreRoot =
        m_output->filePath(QStringLiteral("restore-root"));
    QVERIFY(QDir().mkpath(restoreRoot));
    const BackupResult restored = BackupService::restore(archive, restoreRoot);
    QVERIFY2(restored.ok, qPrintable(restored.error));
    const QString restoredDir = restored.output;
    QVERIFY(QDir(restoredDir).exists(QStringLiteral("database/docforge.db")));
    QVERIFY(QDir(restoredDir).exists(QStringLiteral("preferences.json")));
    QVERIFY(QDir(restoredDir).exists(QStringLiteral("restore-manifest.json")));
    Database restoredDatabase;
    QVERIFY2(restoredDatabase.open(
                 QDir(restoredDir).filePath(QStringLiteral("database/docforge.db")),
                 &error),
             qPrintable(error));
    QVERIFY(restoredDatabase.libraryItems().size() >= 1);
    QVERIFY(restoredDatabase.workflows().size() >= 1);
    QVERIFY(!restoredDatabase.documentVersions(id).isEmpty());
    bool restoredDocumentFound = false;
    for (const LibraryItem &item : restoredDatabase.libraryItems()) {
        if (item.title == QLatin1String("backup.pdf") &&
            QFileInfo::exists(item.managedPath) &&
            item.managedPath.startsWith(restoredDir)) {
            restoredDocumentFound = true;
            QCOMPARE(hashFile(item.managedPath), sourceHash);
        }
    }
    QVERIFY(restoredDocumentFound);
    QCOMPARE(hashFile(QDir(AppPaths::libraryDir())
                          .filePath(QStringLiteral("backup.pdf"))),
             sourceHash);
}

void TestLifecycle::backupRejectsUnexpectedArchiveMember()
{
    const auto &helper = HelperRuntime::instance();
    if (!helper.available()) {
        if (qEnvironmentVariableIsSet("DOCFORGE_REQUIRE_HELPERS"))
            QFAIL("The helper runtime is required for backup tests");
        QSKIP("The helper runtime is not available");
    }
    const QString archive = m_output->filePath(QStringLiteral("unexpected.zip"));
    const BackupResult created = BackupService::create(archive, {}, m_database->path());
    QVERIFY2(created.ok, qPrintable(created.error));

    QProcess writer;
    writer.start(helper.pythonPath(),
                 {QStringLiteral("-I"), QStringLiteral("-c"),
                  QStringLiteral("import sys, zipfile\n"
                                 "with zipfile.ZipFile(sys.argv[1], 'a') as z:\n"
                                 "    z.writestr('extra.txt', 'synthetic extra member')"),
                  archive});
    QVERIFY(writer.waitForFinished());
    QCOMPARE(writer.exitCode(), 0);

    QVERIFY(!BackupService::verify(archive).ok);
    QTemporaryDir restoreRoot;
    QVERIFY(restoreRoot.isValid());
    QVERIFY(!BackupService::restore(archive, restoreRoot.path()).ok);
    QVERIFY(QDir(restoreRoot.path()).isEmpty());
}

void TestLifecycle::backupFailsBeforePublishingMissingManagedContent()
{
    if (!HelperRuntime::instance().available()) {
        if (qEnvironmentVariableIsSet("DOCFORGE_REQUIRE_HELPERS"))
            QFAIL("The helper runtime is required for backup tests");
        QSKIP("The helper runtime is not available");
    }
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    Database database;
    QString error;
    QVERIFY2(database.open(directory.filePath(QStringLiteral("local #.db")), &error),
             qPrintable(error));
    const QString managed = QDir(AppPaths::libraryDir()).filePath(QStringLiteral("missing.pdf"));
    QVERIFY(database.addLibraryItem(managed, managed, {}, 0) > 0);
    const QString archive = directory.filePath(QStringLiteral("missing.zip"));
    QVERIFY(!BackupService::create(archive, {}, database.path()).ok);
    QVERIFY(!QFileInfo::exists(archive));
}

void TestLifecycle::lifecycleDialogs()
{
    const qint64 id = managedDocument(fixturePath(QStringLiteral("simple.pdf")),
                                      QStringLiteral("dialog.pdf"));
    QVERIFY(id > 0);
    VersionHistoryDialog versions(m_database.get(), m_lifecycle.get(), nullptr, id);
    QString error;
    QVERIFY2(versions.addVersion(QStringLiteral("Dialog version"),
                                 QStringLiteral("Created by a dialog test"),
                                 &error),
             qPrintable(error));
    QCOMPARE(versions.versionCount(), 1);
    QVERIFY2(versions.restoreSelected(&error), qPrintable(error));
    QCOMPARE(versions.versionCount(), 3);
    QVERIFY2(versions.duplicateSelected(&error), qPrintable(error));
    QVERIFY(m_database->libraryItems().size() >= 2);

    QVERIFY(m_lifecycle->trashDocument(id, &error));
    TrashDialog trash(m_database.get(), m_lifecycle.get());
    QVERIFY(trash.itemCount() >= 1);
    QVERIFY2(trash.restoreSelected(&error), qPrintable(error));
    QVERIFY(m_database->libraryItemByManagedPath(
                QDir(AppPaths::libraryDir()).filePath(QStringLiteral("dialog.pdf"))) == id);

    BackupDialog backup(m_database.get());
    QVERIFY(backup.findChild<QTabWidget *>(QStringLiteral("BackupTabs")));
}

void TestLifecycle::schemaAndInterruptedHistory()
{
    QCOMPARE(m_database->schemaVersion(), 3);
    const qint64 id = m_database->recordJobStart(
        QStringLiteral("test"), QStringLiteral("Interrupted"), {}, {}, QString());
    QVERIFY(id > 0);
    QCOMPARE(m_database->markInterruptedJobs(), 1);
    QVERIFY(m_database->jobHistory().front().details == QLatin1String("{}") ||
            !m_database->jobHistory().front().details.isEmpty());
}

QTEST_MAIN(TestLifecycle)

#include "tst_lifecycle.moc"

#include <QtTest>

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QScopeGuard>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QTabWidget>

#include "core/AppPaths.h"
#include "core/BackupService.h"
#include "core/Database.h"
#include "core/DocumentLifecycle.h"
#include "editor/EditorDocument.h"
#include "processing/HelperRuntime.h"
#include "ui/BackupDialog.h"
#include "ui/PageOrganizerDialog.h"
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

bool execFixtureSql(const QString &path, const QString &statement)
{
    const QString name = QStringLiteral("lifecycle-fault-fixture");
    const auto remove = qScopeGuard([&] { QSqlDatabase::removeDatabase(name); });
    auto connection = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
    connection.setDatabaseName(path);
    return connection.open() && QSqlQuery(connection).exec(statement);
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
    void draftDeletionRequiresOwnershipAndSuccessfulCommit();
    void failedDeletionPreservesTrash();
    void failedVersionRecordRollsBackRestore();
    void backupVerifyAndRestore();
    void backupRejectsUnexpectedArchiveMember();
    void backupRejectsUnexpectedArchiveMember_data();
    void backupFaultBoundaries();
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

void TestLifecycle::failedDeletionPreservesTrash()
{
    const qint64 id = managedDocument(fixturePath(QStringLiteral("simple.pdf")),
                                      QStringLiteral("delete-fault.pdf"));
    QVERIFY(id > 0);
    const QString managed = QDir(AppPaths::libraryDir()).filePath(QStringLiteral("delete-fault.pdf"));
    const QByteArray before = hashFile(managed);
    QString error;
    qint64 versionId = 0;
    QVERIFY2(m_lifecycle->addVersion(id, QStringLiteral("Retained"), {}, {}, &versionId, &error),
             qPrintable(error));
    const auto version = m_database->documentVersionById(versionId);
    QVERIFY(m_lifecycle->trashDocument(id, &error));
    QVERIFY(execFixtureSql(m_database->path(), QStringLiteral(
        "CREATE TRIGGER reject_delete BEFORE DELETE ON library_items "
        "BEGIN SELECT RAISE(ABORT, 'delete fault'); END")));
    const auto drop = qScopeGuard([&] {
        execFixtureSql(m_database->path(), QStringLiteral("DROP TRIGGER IF EXISTS reject_delete"));
    });
    QVERIFY(!m_lifecycle->deleteDocumentPermanently(id, &error));
    QVERIFY(error.contains(QStringLiteral("delete fault")));
    QCOMPARE(hashFile(managed), before);
    QCOMPARE(DocumentLifecycle::sha256(version.path), version.sha256);
    QCOMPARE(m_database->trashedLibraryItems().front().id, id);
    QVERIFY(execFixtureSql(m_database->path(), QStringLiteral("DROP TRIGGER reject_delete")));
    QVERIFY2(m_lifecycle->deleteDocumentPermanently(id, &error), qPrintable(error));
    QVERIFY(!QFileInfo::exists(managed));
}

void TestLifecycle::draftDeletionRequiresOwnershipAndSuccessfulCommit()
{
    const QString outside = m_output->filePath(QStringLiteral("outside-draft.pdf"));
    QVERIFY(QFile::copy(fixturePath(QStringLiteral("simple.pdf")), outside));
    const QByteArray before = hashFile(outside);
    const qint64 external = m_database->saveDraft(QStringLiteral("editor"), {},
                        QStringLiteral("Outside draft"), outside, 0, 0);
    QVERIFY(external > 0);
    QString error;
    QVERIFY(!m_lifecycle->deleteDraftPermanently(external, &error));
    QCOMPARE(hashFile(outside), before);
    QCOMPARE(m_database->draftById(external).id, external);
    // Drop the synthetic reference so it does not enter later backup cases.
    QVERIFY(m_database->removeDraft(external));

    QTemporaryFile file(QDir(AppPaths::draftsDir()).filePath(QStringLiteral("delete-XXXXXX")));
    QVERIFY(file.open());
    QCOMPARE(file.write("{}"), 2);
    file.close();
    const qint64 draft = m_database->saveDraft(QStringLiteral("editor"), {},
                        QStringLiteral("Managed draft"), file.fileName(), 0, 0);
    QVERIFY(draft > 0);
    const qint64 alias = m_database->duplicateDraft(draft, file.fileName());
    QVERIFY(alias > 0);
    QVERIFY(execFixtureSql(m_database->path(), QStringLiteral(
        "CREATE TRIGGER reject_draft_delete BEFORE DELETE ON drafts "
        "BEGIN SELECT RAISE(ABORT, 'draft delete fault'); END")));
    const auto drop = qScopeGuard([&] {
        execFixtureSql(m_database->path(), QStringLiteral("DROP TRIGGER IF EXISTS reject_draft_delete"));
    });
    QVERIFY(!m_lifecycle->deleteDraftPermanently(draft, &error));
    QCOMPARE(m_database->draftById(draft).id, draft);
    QCOMPARE(QFileInfo(file.fileName()).size(), 2);
    QVERIFY(execFixtureSql(m_database->path(), QStringLiteral("DROP TRIGGER reject_draft_delete")));
    QVERIFY(m_lifecycle->deleteDraftPermanently(draft, &error));
    QVERIFY(QFileInfo::exists(m_database->draftById(alias).draftPath));
    QVERIFY(m_lifecycle->deleteDraftPermanently(alias, &error));
    QVERIFY(!QFileInfo::exists(file.fileName()));
}

void TestLifecycle::failedVersionRecordRollsBackRestore()
{
    const qint64 id = managedDocument(fixturePath(QStringLiteral("simple.pdf")),
                                      QStringLiteral("restore-fault.pdf"));
    QVERIFY(id > 0);
    QString error;
    qint64 first = 0;
    QVERIFY(m_lifecycle->addVersion(id, QStringLiteral("First"), {}, {}, &first, &error));
    const QString managed = QDir(AppPaths::libraryDir()).filePath(QStringLiteral("restore-fault.pdf"));
    QVERIFY(QFile::remove(managed));
    QVERIFY(QFile::copy(fixturePath(QStringLiteral("mixed.pdf")), managed));
    const QByteArray current = hashFile(managed);
    QVERIFY(execFixtureSql(m_database->path(), QStringLiteral(
        "CREATE TRIGGER reject_revision BEFORE INSERT ON document_versions "
        "WHEN NEW.version_number = 3 BEGIN SELECT RAISE(ABORT, 'revision fault'); END")));
    const auto drop = qScopeGuard([&] {
        execFixtureSql(m_database->path(), QStringLiteral("DROP TRIGGER IF EXISTS reject_revision"));
    });
    QVERIFY(!m_lifecycle->restoreVersionAsNew(first, &error));
    QVERIFY(error.contains(QStringLiteral("revision fault")));
    QCOMPARE(hashFile(managed), current);
    const auto versions = m_database->documentVersions(id);
    QCOMPARE(versions.size(), 2);
    QCOMPARE(hashFile(versions.front().path), current);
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
    const QString managed = QDir(AppPaths::libraryDir()).filePath(QStringLiteral("backup.pdf"));
    EditorDocument editor;
    editor.setSource(managed, {QSizeF(595, 842)});
    editor.addText(0, QRectF(20, 20, 100, 25), QStringLiteral("Recovered edit"));
    QVERIFY(editor.saveToFile(draftFile, &error));
    const qint64 draftId = m_database->saveDraft(QStringLiteral("editor"), managed,
                                                  QStringLiteral("Backup draft"), draftFile, 0, 0);
    QVERIFY(draftId > 0);
    const QString external = m_output->filePath(QStringLiteral("external-ref.pdf"));
    QVERIFY(copyFixture(fixturePath(QStringLiteral("simple.pdf")), external));
    QVERIFY(m_database->addLibraryItem(external, QString(),
                                       QStringLiteral("External"), 3) > 0);
    PageOrganizerDialog organizer(nullptr, m_database.get(), {managed, external},
                                  m_output->path());
    const int organizedPageCount = organizer.pageRowCount();
    QVERIFY(organizedPageCount > 1);
    const QString organizerPath = QDir(AppPaths::draftsDir())
                                      .filePath(QStringLiteral("backup-organizer.json"));
    QVERIFY2(organizer.saveDraftToFile(QStringLiteral("Backup organizer"), organizerPath,
                                       &error), qPrintable(error));
    const qint64 organizerId = m_database->draftForSource(QStringLiteral("organizer"),
                                                          QString()).id;
    QVERIFY(organizerId > 0);
    const QStringList historicalInputs{managed, external};
    const qint64 jobId = m_database->recordJobStart(QStringLiteral("merge"),
                                                   QStringLiteral("Backup history"),
                                                   historicalInputs, m_output->path());
    QVERIFY(jobId > 0);
    QVERIFY(m_database->finishJob(jobId, QStringLiteral("succeeded"), {}, 42));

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
    const auto restoredVersion = restoredDatabase.documentVersionById(versionId);
    QVERIFY(restoredVersion.path.startsWith(restoredDir));
    QCOMPARE(hashFile(restoredVersion.path), sourceHash);
    const auto history = restoredDatabase.jobHistory();
    QVERIFY(!history.isEmpty());
    QCOMPARE(history.front().id, jobId);
    QCOMPARE(history.front().inputs, historicalInputs);
    bool restoredDocumentFound = false;
    for (const LibraryItem &item : restoredDatabase.libraryItems()) {
        if (item.title == QLatin1String("backup.pdf") &&
            QFileInfo::exists(item.managedPath) &&
            item.managedPath.startsWith(restoredDir)) {
            restoredDocumentFound = true;
            QCOMPARE(hashFile(item.managedPath), sourceHash);
            const DraftRecord recovered = restoredDatabase.draftById(draftId);
            QCOMPARE(recovered.sourcePath, item.managedPath);
            EditorDocument restoredEditor;
            QVERIFY2(restoredEditor.loadFromFile(recovered.draftPath, &error), qPrintable(error));
            QCOMPARE(restoredEditor.sourcePath(), item.managedPath);
            QCOMPARE(restoredEditor.objects().size(), 1);
            const DraftRecord recoveredOrganizer = restoredDatabase.draftById(organizerId);
            PageOrganizerDialog restoredOrganizer(nullptr, &restoredDatabase, {},
                                                   m_output->path());
            QVERIFY2(restoredOrganizer.loadPlanFile(recoveredOrganizer.draftPath, &error),
                     qPrintable(error));
            QCOMPARE(restoredOrganizer.pageRowCount(), organizedPageCount);
            QCOMPARE(restoredOrganizer.pages().front().source, item.managedPath);
            QCOMPARE(restoredOrganizer.pages().back().source, external);
        }
    }
    QVERIFY(restoredDocumentFound);
    QVERIFY(restoredDatabase.libraryItemByPath(external) > 0);
    QCOMPARE(m_database->draftById(draftId).sourcePath, managed);
    QCOMPARE(hashFile(QDir(AppPaths::libraryDir())
                          .filePath(QStringLiteral("backup.pdf"))),
             sourceHash);
}

void TestLifecycle::backupRejectsUnexpectedArchiveMember_data()
{
    QTest::addColumn<QString>("mode");
    for (const char *mode : {"unexpected", "duplicate", "manifest", "checksum", "special"})
        QTest::newRow(mode) << QString::fromLatin1(mode);
}

void TestLifecycle::backupRejectsUnexpectedArchiveMember()
{
    QFETCH(QString, mode);
    const auto &helper = HelperRuntime::instance();
    if (!helper.available()) {
        if (qEnvironmentVariableIsSet("DOCFORGE_REQUIRE_HELPERS"))
            QFAIL("The helper runtime is required for backup tests");
        QSKIP("The helper runtime is not available");
    }
    const QString archive = m_output->filePath(mode + QStringLiteral(".zip"));
    const BackupResult created = BackupService::create(archive, {}, m_database->path());
    QVERIFY2(created.ok, qPrintable(created.error));

    QProcess writer;
    writer.start(helper.pythonPath(),
                 {QStringLiteral("-I"), QStringLiteral("-c"),
                  QStringLiteral("import stat, sys, zipfile\n"
                                 "path, mode = sys.argv[1:]\n"
                                 "with zipfile.ZipFile(path) as z:\n"
                                 "    entries = [(i, z.read(i)) for i in z.infolist()]\n"
                                 "with zipfile.ZipFile(path, 'w') as z:\n"
                                 "    for info, data in entries:\n"
                                 "        if info.filename == 'preferences.json':\n"
                                 "            if mode == 'checksum': data = b'{\"changed\":true}'\n"
                                 "            if mode == 'special': info.external_attr = stat.S_IFIFO << 16\n"
                                 "        if info.filename == 'manifest.json' and mode == 'manifest':\n"
                                 "            data = b'{'\n"
                                 "        z.writestr(info, data)\n"
                                 "    if mode == 'unexpected': z.writestr('extra.txt', 'unlisted')\n"
                                 "    if mode == 'duplicate': z.writestr('preferences.json', '{}')"),
                  archive, mode});
    QVERIFY(writer.waitForFinished());
    QCOMPARE(writer.exitCode(), 0);

    QVERIFY(!BackupService::verify(archive).ok);
    QTemporaryDir restoreRoot;
    QVERIFY(restoreRoot.isValid());
    QVERIFY(!BackupService::restore(archive, restoreRoot.path()).ok);
    QVERIFY(QDir(restoreRoot.path()).isEmpty());
}

void TestLifecycle::backupFaultBoundaries()
{
    const auto &helper = HelperRuntime::instance();
    if (!helper.available()) {
        if (qEnvironmentVariableIsSet("DOCFORGE_REQUIRE_HELPERS"))
            QFAIL("The helper runtime is required for backup tests");
        QSKIP("The helper runtime is not available");
    }
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString library = root.filePath(QStringLiteral("library"));
    QVERIFY(QDir().mkpath(library));
    const QString managed = QDir(library).filePath(QStringLiteral("fault.pdf"));
    QVERIFY(QFile::copy(fixturePath(QStringLiteral("simple.pdf")), managed));
    Database database;
    QString error;
    QVERIFY2(database.open(root.filePath(QStringLiteral("profile.db")), &error), qPrintable(error));
    QVERIFY(database.addLibraryItem(managed, managed, {}, 3) > 0);
    QProcess probe;
    probe.start(helper.pythonPath(),
                {QStringLiteral("-I"), QStringLiteral("-B"),
                 QStringLiteral(DOCFORGE_SOURCE_DIR "/tests/fixtures/check_backup_faults.py"),
                 QStringLiteral(DOCFORGE_SOURCE_DIR "/resources/helpers/backup.py"),
                 root.path(), managed, database.path()});
    QVERIFY(probe.waitForFinished(15000));
    QVERIFY2(probe.exitCode() == 0, probe.readAllStandardError().constData());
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

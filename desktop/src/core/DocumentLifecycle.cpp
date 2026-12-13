#include "core/DocumentLifecycle.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUuid>

#include <limits>

#ifdef Q_OS_UNIX
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "core/AppPaths.h"
#include "core/Database.h"

namespace df {
namespace {

bool pathWithin(const QString &path, const QString &root)
{
    const QFileInfo file(path);
    const QString canonical = file.canonicalFilePath();
    const QString dataRoot = QFileInfo(AppPaths::dataDir()).canonicalFilePath();
    const QString expectedRoot = QDir(dataRoot).filePath(QFileInfo(root).fileName());
    return file.isFile() && !file.isSymLink() && !dataRoot.isEmpty() &&
           QFileInfo(root).canonicalFilePath() == expectedRoot &&
           canonical == QDir(dataRoot).filePath(
                            QDir(AppPaths::dataDir()).relativeFilePath(file.absoluteFilePath())) &&
           canonical.startsWith(expectedRoot + QLatin1Char('/'));
}

bool removeOwnedFile(const QString &path, QString *error, bool draft = false)
{
    if (draft ? pathWithin(path, AppPaths::draftsDir()) : DocumentLifecycle::managedPathIsSafe(path)) {
#ifdef Q_OS_UNIX
        const QDir root(AppPaths::dataDir());
        const QString relative = root.relativeFilePath(QFileInfo(path).absoluteFilePath());
        const QStringList parts = relative.split(QLatin1Char('/'));
        const int flags = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;
        int directory = ::open(QFile::encodeName(root.absolutePath()).constData(), flags);
        for (qsizetype i = 0; directory >= 0 && i < parts.size() - 1; ++i) {
            const int child = ::openat(directory, QFile::encodeName(parts.at(i)).constData(), flags);
            ::close(directory);
            directory = child;
        }
        if (directory >= 0) {
            const QByteArray name = QFile::encodeName(parts.last());
            struct stat status {};
            const bool removed =
                ::fstatat(directory, name.constData(), &status, AT_SYMLINK_NOFOLLOW) == 0 &&
                S_ISREG(status.st_mode) && ::unlinkat(directory, name.constData(), 0) == 0;
            ::close(directory);
            if (removed)
                return true;
        }
#else
        if (QFile::remove(path))
            return true;
#endif
    }
    if (error)
        *error = QCoreApplication::translate("DocumentLifecycle", "The record was removed, but the managed file could not be deleted: %1")
                     .arg(path);
    return false;
}

QString safeStem(const QString &value)
{
    QString stem = QFileInfo(value).completeBaseName().trimmed();
    if (stem.isEmpty())
        stem = QStringLiteral("document");
    stem.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9._-]+")),
                 QStringLiteral("-"));
    return stem.left(100);
}

bool copyFile(const QString &source, const QString &target, QString *error)
{
    QFile input(source);
    if (!input.open(QIODevice::ReadOnly)) {
        if (error)
            *error = input.errorString();
        return false;
    }
    QSaveFile output(target);
    if (!output.open(QIODevice::WriteOnly)) {
        if (error)
            *error = output.errorString();
        return false;
    }
    while (!input.atEnd()) {
        const QByteArray chunk = input.read(1 << 20);
        if (chunk.isEmpty() && input.error() != QFileDevice::NoError) {
            if (error)
                *error = input.errorString();
            output.cancelWriting();
            return false;
        }
        if (output.write(chunk) != chunk.size()) {
            if (error)
                *error = output.errorString();
            output.cancelWriting();
            return false;
        }
    }
    if (!output.commit()) {
        if (error)
            *error = output.errorString();
        return false;
    }
    return true;
}

}  // namespace

DocumentLifecycle::DocumentLifecycle(Database *database) : m_database(database)
{
}

QString DocumentLifecycle::sha256(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&file))
        return {};
    return QString::fromLatin1(hash.result().toHex());
}

bool DocumentLifecycle::managedPathIsSafe(const QString &path)
{
    return pathWithin(path, AppPaths::libraryDir()) ||
           pathWithin(path, AppPaths::versionsDir());
}

bool DocumentLifecycle::addVersion(qint64 documentId,
                                   const QString &revisionName,
                                   const QString &notes,
                                   const QString &operation,
                                   qint64 *versionId, QString *error)
{
    if (!m_database || !m_database->isOpen()) {
        if (error)
            *error = QStringLiteral("The local database is unavailable.");
        return false;
    }
    QList<LibraryItem> items = m_database->libraryItems(1000);
    const LibraryItem *document = nullptr;
    for (const LibraryItem &item : items) {
        if (item.id == documentId) {
            document = &item;
            break;
        }
    }
    if (!document) {
        if (error)
            *error = QStringLiteral("The managed document no longer exists.");
        return false;
    }
    if (document->managedPath.isEmpty()) {
        if (error)
            *error = QStringLiteral("Version history is only available for managed copies.");
        return false;
    }
    const QFileInfo source(document->managedPath);
    if (!managedPathIsSafe(source.absoluteFilePath())) {
        if (error)
            *error = QStringLiteral("The managed document file is missing.");
        return false;
    }
    const QList<DocumentVersion> existing = m_database->documentVersions(documentId, true);
    if (!existing.isEmpty() && existing.front().versionNumber == std::numeric_limits<int>::max()) {
        if (error)
            *error = QCoreApplication::translate("DocumentLifecycle", "The document has reached the maximum version number.");
        return false;
    }
    const int number = existing.isEmpty() ? 1 : existing.front().versionNumber + 1;
    const QString directory =
        QDir(AppPaths::versionsDir()).filePath(QString::number(documentId));
    const QString data = QFileInfo(AppPaths::dataDir()).canonicalFilePath();
    const QString ownedDirectory = QDir(data).filePath(
        QStringLiteral("versions/%1").arg(documentId));
    if (data.isEmpty() || QFileInfo(AppPaths::versionsDir()).canonicalFilePath() !=
                              QDir(data).filePath(QStringLiteral("versions")) ||
        !QDir().mkpath(directory) || QFileInfo(directory).canonicalFilePath() != ownedDirectory) {
        if (error)
            *error = QStringLiteral("Cannot create the version folder.");
        return false;
    }
    const QString target = QDir(directory).filePath(
        QStringLiteral("v%1-%2-%3.pdf")
            .arg(number, 4, 10, QLatin1Char('0'))
            .arg(safeStem(document->title), QUuid::createUuid().toString(QUuid::Id128)));
    QFile input(source.absoluteFilePath());
    if (!input.copy(target)) {
        if (error)
            *error = input.errorString();
        return false;
    }
    DocumentVersion version;
    version.documentId = documentId;
    version.versionNumber = number;
    version.revisionName = revisionName.trimmed();
    version.notes = notes.trimmed();
    version.path = target;
    version.sizeBytes = QFileInfo(target).size();
    version.sha256 = sha256(target);
    if (version.sha256.isEmpty()) {
        removeOwnedFile(target, nullptr);
        if (error)
            *error = QCoreApplication::translate(
                "DocumentLifecycle", "The version file is missing or failed its integrity check.");
        return false;
    }
    version.operation = operation.trimmed();
    version.createdAt = QDateTime::currentMSecsSinceEpoch();
    const qint64 id = m_database->addDocumentVersion(version, error);
    if (id <= 0) {
        removeOwnedFile(target, nullptr);
        return false;
    }
    if (versionId)
        *versionId = id;
    return true;
}

bool DocumentLifecycle::trashDocument(qint64 documentId, QString *error)
{
    if (!m_database)
        return false;
    for (const LibraryItem &item : m_database->libraryItems(1000)) {
        if (item.id != documentId)
            continue;
        if (item.managedPath.isEmpty()) {
            if (error)
                *error = QStringLiteral("External references can be removed but not trashed by DocForge.");
            return false;
        }
        if (!m_database->setLibraryItemTrashed(documentId, true)) {
            if (error)
                *error = m_database->lastError();
            return false;
        }
        return true;
    }
    if (error)
        *error = QStringLiteral("The managed document was not found.");
    return false;
}

bool DocumentLifecycle::restoreDocument(qint64 documentId, QString *error)
{
    if (!m_database || !m_database->setLibraryItemTrashed(documentId, false)) {
        if (error)
            *error = m_database ? m_database->lastError()
                                : QStringLiteral("The local database is unavailable.");
        return false;
    }
    return true;
}

bool DocumentLifecycle::deleteDocumentPermanently(qint64 documentId,
                                                  QString *error)
{
    if (!m_database)
        return false;
    for (const LibraryItem &document : m_database->trashedLibraryItems(1000)) {
        if (document.id != documentId)
            continue;
        if (document.managedPath.isEmpty())
            break;

        QStringList paths{document.managedPath};
        for (const DocumentVersion &version : m_database->documentVersions(documentId, true))
            paths.append(version.path);
        paths.removeDuplicates();
        QStringList toRemove;
        for (const QString &path : paths) {
            const QFileInfo info(path);
            if (!info.exists() && !info.isSymLink())
                continue;
            if (!managedPathIsSafe(path)) {
                if (error)
                    *error = QCoreApplication::translate("DocumentLifecycle", "The managed document path is outside DocForge storage.");
                return false;
            }
            if (!m_database->hasOtherFileReferences(path, documentId, 0))
                toRemove.append(path);
        }
        // Keep all bytes recoverable if SQLite declines to remove the rows.
        if (!m_database->deleteLibraryItemRecord(documentId)) {
            if (error)
                *error = m_database->lastError();
            return false;
        }
        bool removed = true;
        for (const QString &path : toRemove)
            removed = removeOwnedFile(path, error) && removed;
        return removed;
    }
    if (error)
        *error = QCoreApplication::translate("DocumentLifecycle", "The managed document was not found in the trash.");
    return false;
}

bool DocumentLifecycle::deleteDraftPermanently(qint64 draftId, QString *error)
{
    if (!m_database)
        return false;
    const DraftRecord draft = m_database->draftById(draftId);
    if (draft.id == 0)
        return false;
    const QFileInfo file(draft.draftPath);
    const bool present = file.exists() || file.isSymLink();
    if (present && !pathWithin(draft.draftPath, AppPaths::draftsDir())) {
        if (error)
            *error = QCoreApplication::translate(
                "DocumentLifecycle", "The draft path is outside DocForge draft storage.");
        return false;
    }
    const bool remove = present && !m_database->hasOtherFileReferences(draft.draftPath, 0, 0, draftId);
    if (!m_database->removeDraft(draftId)) {
        if (error)
            *error = m_database->lastError();
        return false;
    }
    return !remove || removeOwnedFile(draft.draftPath, error, true);
}

bool DocumentLifecycle::trashVersion(qint64 versionId, QString *error)
{
    if (!m_database || !m_database->setDocumentVersionTrashed(versionId, true)) {
        if (error)
            *error = m_database ? m_database->lastError()
                                : QStringLiteral("The local database is unavailable.");
        return false;
    }
    return true;
}

bool DocumentLifecycle::restoreVersion(qint64 versionId, QString *error)
{
    if (!m_database || !m_database->setDocumentVersionTrashed(versionId, false)) {
        if (error)
            *error = m_database ? m_database->lastError()
                                : QStringLiteral("The local database is unavailable.");
        return false;
    }
    return true;
}

bool DocumentLifecycle::deleteVersionPermanently(qint64 versionId,
                                                 QString *error)
{
    if (!m_database)
        return false;
    const DocumentVersion version = m_database->documentVersionById(versionId);
    if (version.id == 0 || !version.trashed) {
        if (error)
            *error = QCoreApplication::translate("DocumentLifecycle", "The version was not found in the trash.");
        return false;
    }
    const QFileInfo file(version.path);
    const bool present = file.exists() || file.isSymLink();
    if (present && !managedPathIsSafe(version.path)) {
        if (error)
            *error = QCoreApplication::translate("DocumentLifecycle", "The managed document path is outside DocForge storage.");
        return false;
    }
    const bool remove = present && !m_database->hasOtherFileReferences(version.path, 0, versionId);
    if (!m_database->deleteDocumentVersionRecord(versionId)) {
        if (error)
            *error = m_database->lastError();
        return false;
    }
    return !remove || removeOwnedFile(version.path, error);
}

bool DocumentLifecycle::restoreVersionAsNew(qint64 versionId, QString *error,
                                            qint64 *newVersionId)
{
    if (!m_database)
        return false;
    const DocumentVersion version = m_database->documentVersionById(versionId);
    if (version.id == 0) {
        if (error)
            *error = QStringLiteral("The version was not found.");
        return false;
    }
    QList<LibraryItem> items = m_database->libraryItems(1000);
    const LibraryItem *document = nullptr;
    for (const LibraryItem &item : items) {
        if (item.id == version.documentId) {
            document = &item;
            break;
        }
    }
    if (!document || document->managedPath.isEmpty()) {
        if (error)
            *error = QStringLiteral("The managed document is unavailable.");
        return false;
    }
    if (!managedPathIsSafe(version.path) ||
        (!version.sha256.isEmpty() && sha256(version.path) != version.sha256)) {
        if (error)
            *error = QCoreApplication::translate("DocumentLifecycle", "The version file is missing or failed its integrity check.");
        return false;
    }
    if (!managedPathIsSafe(document->managedPath)) {
        if (error)
            *error = QStringLiteral("The managed document path is outside DocForge storage.");
        return false;
    }
    // Preserve the current content as a version before replacing it.
    qint64 previousVersionId = 0;
    if (!addVersion(document->id, QCoreApplication::translate("DocumentLifecycle", "Before restore"),
                    QCoreApplication::translate("DocumentLifecycle", "Created automatically before restoring version %1")
                        .arg(version.versionNumber),
                    QStringLiteral("restore"), &previousVersionId, error))
        return false;
    if (!copyFile(version.path, document->managedPath, error))
        return false;
    if (addVersion(document->id, QCoreApplication::translate("DocumentLifecycle", "Restored from version %1").arg(version.versionNumber),
                   QCoreApplication::translate("DocumentLifecycle", "Explicit restore of an earlier managed version."),
                   QStringLiteral("restore"), newVersionId, error))
        return true;

    const DocumentVersion previous = m_database->documentVersionById(previousVersionId);
    QString rollbackError;
    if (!copyFile(previous.path, document->managedPath, &rollbackError) && error)
        *error = QCoreApplication::translate("DocumentLifecycle", "Restore could not be rolled back. The previous version is stored at %1. %2")
                     .arg(previous.path, rollbackError);
    return false;
}

bool DocumentLifecycle::duplicateVersionAsDocument(qint64 versionId,
                                                   QString *error,
                                                   qint64 *documentId)
{
    if (!m_database)
        return false;
    const DocumentVersion version = m_database->documentVersionById(versionId);
    if (version.id == 0) {
        if (error)
            *error = QStringLiteral("The version was not found.");
        return false;
    }
    QList<LibraryItem> items = m_database->libraryItems(1000);
    const LibraryItem *source = nullptr;
    for (const LibraryItem &item : items) {
        if (item.id == version.documentId) {
            source = &item;
            break;
        }
    }
    if (!source) {
        if (error)
            *error = QStringLiteral("The managed document is unavailable.");
        return false;
    }
    const QString stem = safeStem(source->title) + QStringLiteral("-v%1")
                             .arg(version.versionNumber);
    QString target = QDir(AppPaths::libraryDir())
                         .filePath(stem + QStringLiteral("-copy.pdf"));
    int counter = 2;
    while (QFileInfo::exists(target))
        target = QDir(AppPaths::libraryDir())
                     .filePath(QStringLiteral("%1-copy-%2.pdf").arg(stem).arg(counter++));
    const QString canonicalData = QFileInfo(AppPaths::dataDir()).canonicalFilePath();
    if (canonicalData.isEmpty() ||
        QFileInfo(AppPaths::libraryDir()).canonicalFilePath() !=
            QDir(canonicalData).filePath(QStringLiteral("library")) ||
        !managedPathIsSafe(version.path)) {
        if (error)
            *error = QCoreApplication::translate("DocumentLifecycle", "The managed document path is outside DocForge storage.");
        return false;
    }
    QFile input(version.path);
    if (!input.copy(target)) {
        if (error)
            *error = input.errorString();
        return false;
    }
    const qint64 id = m_database->addLibraryItem(
        target, target, source->title + QStringLiteral(" (version copy)"),
        source->pageCount);
    if (id == 0) {
        removeOwnedFile(target, nullptr);
        if (error)
            *error = m_database->lastError();
        return false;
    }
    if (documentId)
        *documentId = id;
    return true;
}

}  // namespace df

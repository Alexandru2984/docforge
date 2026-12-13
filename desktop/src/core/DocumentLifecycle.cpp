#include "core/DocumentLifecycle.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>

#include <algorithm>

#include "core/AppPaths.h"
#include "core/Database.h"

namespace df {
namespace {

QString errorText(const QString &text)
{
    return text;
}

bool pathWithin(const QString &path, const QString &root)
{
    const QString canonicalPath = QFileInfo(path).canonicalFilePath();
    const QString canonicalRoot = QFileInfo(root).canonicalFilePath();
    return !canonicalPath.isEmpty() && !canonicalRoot.isEmpty() &&
           (canonicalPath == canonicalRoot ||
            canonicalPath.startsWith(canonicalRoot + QLatin1Char('/')));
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
    if (!source.exists() || !source.isFile()) {
        if (error)
            *error = QStringLiteral("The managed document file is missing.");
        return false;
    }
    const QList<DocumentVersion> existing = m_database->documentVersions(documentId, true);
    const int number = existing.isEmpty()
                           ? 1
                           : existing.front().versionNumber + 1;
    const QString directory =
        QDir(AppPaths::versionsDir()).filePath(QString::number(documentId));
    if (!QDir().mkpath(directory)) {
        if (error)
            *error = QStringLiteral("Cannot create the version folder.");
        return false;
    }
    const QString target = QDir(directory).filePath(
        QStringLiteral("v%1-%2.pdf")
            .arg(number, 4, 10, QLatin1Char('0'))
            .arg(safeStem(document->title)));
    if (!copyFile(source.absoluteFilePath(), target, error))
        return false;
    DocumentVersion version;
    version.documentId = documentId;
    version.versionNumber = number;
    version.revisionName = revisionName.trimmed();
    version.notes = notes.trimmed();
    version.path = target;
    version.sizeBytes = QFileInfo(target).size();
    version.sha256 = sha256(target);
    version.operation = operation.trimmed();
    version.createdAt = QDateTime::currentMSecsSinceEpoch();
    const qint64 id = m_database->addDocumentVersion(version, error);
    if (id <= 0) {
        QFile::remove(target);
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
    QList<LibraryItem> items = m_database->libraryItems(1000);
    QList<LibraryItem> trashed = m_database->trashedLibraryItems(1000);
    items.append(trashed);
    const LibraryItem *document = nullptr;
    for (const LibraryItem &item : items) {
        if (item.id == documentId) {
            document = &item;
            break;
        }
    }
    if (!document) {
        if (error)
            *error = QStringLiteral("The managed document was not found.");
        return false;
    }
    if (!document->managedPath.isEmpty() &&
        !managedPathIsSafe(document->managedPath)) {
        if (error)
            *error = QStringLiteral("The managed document path is outside DocForge storage.");
        return false;
    }
    for (const DocumentVersion &version :
         m_database->documentVersions(documentId, true)) {
        if (managedPathIsSafe(version.path))
            QFile::remove(version.path);
    }
    if (!document->managedPath.isEmpty())
        QFile::remove(document->managedPath);
    const QString versionDir =
        QDir(AppPaths::versionsDir()).filePath(QString::number(documentId));
    QDir(versionDir).removeRecursively();
    if (!m_database->deleteLibraryItemRecord(documentId)) {
        if (error)
            *error = m_database->lastError();
        return false;
    }
    return true;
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
    if (version.id == 0) {
        if (error)
            *error = QStringLiteral("The version was not found.");
        return false;
    }
    if (!version.path.isEmpty() && managedPathIsSafe(version.path))
        QFile::remove(version.path);
    if (!m_database->deleteDocumentVersionRecord(versionId)) {
        if (error)
            *error = m_database->lastError();
        return false;
    }
    return true;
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
    if (!QFileInfo(version.path).exists()) {
        if (error)
            *error = QStringLiteral("The version file is missing.");
        return false;
    }
    if (!managedPathIsSafe(document->managedPath)) {
        if (error)
            *error = QStringLiteral("The managed document path is outside DocForge storage.");
        return false;
    }
    // Preserve the current content as a version before replacing it.
    QString ignored;
    addVersion(document->id, QStringLiteral("Before restore"),
               QStringLiteral("Created automatically before restoring version %1")
                   .arg(version.versionNumber),
               QStringLiteral("restore"), nullptr, &ignored);
    if (!copyFile(version.path, document->managedPath, error))
        return false;
    return addVersion(document->id,
                      QStringLiteral("Restored from version %1").arg(version.versionNumber),
                      QStringLiteral("Explicit restore of an earlier managed version."),
                      QStringLiteral("restore"), newVersionId, error);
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
    if (!copyFile(version.path, target, error))
        return false;
    const qint64 id = m_database->addLibraryItem(
        target, target, source->title + QStringLiteral(" (version copy)"),
        source->pageCount);
    if (id == 0) {
        QFile::remove(target);
        if (error)
            *error = m_database->lastError();
        return false;
    }
    if (documentId)
        *documentId = id;
    return true;
}

}  // namespace df

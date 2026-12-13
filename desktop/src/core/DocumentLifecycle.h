#pragma once

#include <QString>

namespace df {

class Database;

// Explicit local lifecycle operations for application-managed documents.
// External references are never moved or deleted by this service.
class DocumentLifecycle
{
public:
    explicit DocumentLifecycle(Database *database);

    bool addVersion(qint64 documentId, const QString &revisionName,
                    const QString &notes, const QString &operation,
                    qint64 *versionId = nullptr, QString *error = nullptr);

    bool trashDocument(qint64 documentId, QString *error = nullptr);
    bool restoreDocument(qint64 documentId, QString *error = nullptr);
    bool deleteDocumentPermanently(qint64 documentId, QString *error = nullptr);
    bool deleteDraftPermanently(qint64 draftId, QString *error = nullptr);

    bool trashVersion(qint64 versionId, QString *error = nullptr);
    bool restoreVersion(qint64 versionId, QString *error = nullptr);
    bool deleteVersionPermanently(qint64 versionId, QString *error = nullptr);
    bool restoreVersionAsNew(qint64 versionId, QString *error = nullptr,
                             qint64 *newVersionId = nullptr);
    bool duplicateVersionAsDocument(qint64 versionId, QString *error = nullptr,
                                    qint64 *documentId = nullptr);

    static QString sha256(const QString &path);
    static bool managedPathIsSafe(const QString &path);

private:
    Database *m_database{nullptr};
};

}  // namespace df

#pragma once

#include <QDateTime>
#include <QList>
#include <QSqlDatabase>
#include <QString>
#include <QStringList>

namespace df {

struct RecentFile
{
    QString path;
    QString displayName;
    qint64 sizeBytes{0};
    int pageCount{0};
    bool favorite{false};
    QDateTime openedAt;
    bool missing{false};
};

struct LibraryItem
{
    qint64 id{0};
    QString path;
    QString title;
    QString managedPath;
    QStringList tags;
    QString collection;
    bool favorite{false};
    bool missing{false};
    qint64 sizeBytes{0};
    int pageCount{0};
    qint64 addedAt{0};
    qint64 updatedAt{0};
};

struct DraftRecord
{
    qint64 id{0};
    QString kind;
    QString sourcePath;
    QString name;
    QString draftPath;
    qint64 sourceMtime{0};
    qint64 sourceSize{0};
    qint64 updatedAt{0};
};

// True when the recorded source metadata matches the current file. Drafts are
// still recoverable when this is false; the UI must warn instead of discarding.
bool draftSourceMatches(const DraftRecord &draft);

struct JobRecord
{
    qint64 id{0};
    QString kind;
    QStringList inputs;
    QString outputDir;
    QString status;
    QString error;
    QDateTime startedAt;
    qint64 durationMs{0};
};

// SQLite persistence for the desktop application. The connection is owned by
// the GUI thread; worker threads never share this handle.
class Database
{
public:
    Database();
    ~Database();

    Database(const Database &) = delete;
    Database &operator=(const Database &) = delete;

    bool open(const QString &path, QString *error = nullptr);
    bool isOpen() const;
    QString path() const;
    QString lastError() const;

    QList<RecentFile> recentFiles(int limit = 40) const;
    bool addRecentFile(const QString &path, int pageCount);
    bool setFavorite(const QString &path, bool favorite);
    bool removeRecentFile(const QString &path);
    bool clearRecentFiles(bool keepFavorites = true);

    qint64 recordJob(const QString &kind, const QStringList &inputs,
                     const QString &outputDir, const QString &status,
                     const QString &error, const QDateTime &startedAt,
                     qint64 durationMs);
    QList<JobRecord> jobHistory(int limit = 100) const;
    bool clearJobHistory();

    QList<LibraryItem> libraryItems(int limit = 500) const;
    qint64 addLibraryItem(const QString &path, const QString &managedPath,
                          const QString &title, int pageCount);
    bool removeLibraryItem(qint64 id);
    bool setLibraryFavorite(qint64 id, bool favorite);
    bool setLibraryTags(qint64 id, const QStringList &tags);
    bool setLibraryCollection(qint64 id, const QString &collection);
    QStringList libraryCollections() const;
    bool addLibraryCollection(const QString &name);

    qint64 saveDraft(const QString &kind, const QString &sourcePath,
                     const QString &name, const QString &draftPath,
                     qint64 sourceMtime, qint64 sourceSize);
    QList<DraftRecord> drafts() const;
    DraftRecord draftForSource(const QString &kind,
                               const QString &sourcePath) const;
    DraftRecord draftById(qint64 id) const;
    bool removeDraft(qint64 id);
    bool renameDraft(qint64 id, const QString &name);
    qint64 duplicateDraft(qint64 id, const QString &newDraftPath);

    int schemaVersion() const;

private:
    bool migrate(QString *error);
    void setError(const QString &error);

    QSqlDatabase m_db;
    QString m_connectionName;
    QString m_lastError;
};

}  // namespace df

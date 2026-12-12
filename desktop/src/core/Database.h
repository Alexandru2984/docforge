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

    int schemaVersion() const;

private:
    bool migrate(QString *error);
    void setError(const QString &error);

    QSqlDatabase m_db;
    QString m_connectionName;
    QString m_lastError;
};

}  // namespace df

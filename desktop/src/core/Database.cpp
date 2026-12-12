#include "core/Database.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

#include <atomic>

namespace df {
namespace {

std::atomic<quint64> g_connectionCounter{0};

QString jsonStringList(const QStringList &values)
{
    QJsonArray array;
    for (const QString &value : values)
        array.append(value);
    return QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact));
}

QStringList parseStringList(const QString &value)
{
    QStringList result;
    const QJsonDocument document = QJsonDocument::fromJson(value.toUtf8());
    if (!document.isArray())
        return result;
    for (const QJsonValue &item : document.array())
        result.append(item.toString());
    return result;
}

}  // namespace

Database::Database()
{
    m_connectionName = QStringLiteral("docforge-desktop-%1")
                           .arg(++g_connectionCounter);
}

Database::~Database()
{
    if (m_db.isValid()) {
        m_db.close();
    }
    m_db = QSqlDatabase();
    if (!m_connectionName.isEmpty() && QSqlDatabase::contains(m_connectionName))
        QSqlDatabase::removeDatabase(m_connectionName);
}

void Database::setError(const QString &error)
{
    m_lastError = error;
}

bool Database::open(const QString &path, QString *error)
{
    if (m_db.isValid())
        m_db.close();
    m_lastError.clear();

    const QFileInfo info(path);
    if (!QDir().mkpath(info.absolutePath())) {
        setError(QStringLiteral("Cannot create the data directory"));
        if (error)
            *error = m_lastError;
        return false;
    }

    m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    m_db.setDatabaseName(path);
    if (!m_db.open()) {
        setError(m_db.lastError().text());
        if (error)
            *error = m_lastError;
        return false;
    }

    QSqlQuery pragma(m_db);
    pragma.exec(QStringLiteral("PRAGMA foreign_keys = ON"));
    pragma.exec(QStringLiteral("PRAGMA journal_mode = WAL"));
    pragma.exec(QStringLiteral("PRAGMA synchronous = NORMAL"));
    pragma.exec(QStringLiteral("PRAGMA busy_timeout = 5000"));

    if (!migrate(error))
        return false;
    return true;
}

bool Database::migrate(QString *error)
{
    QSqlQuery versionQuery(m_db);
    if (!versionQuery.exec(QStringLiteral("PRAGMA user_version")) ||
        !versionQuery.next()) {
        setError(versionQuery.lastError().text());
        if (error)
            *error = m_lastError;
        return false;
    }
    int version = versionQuery.value(0).toInt();
    if (version > 2) {
        setError(QStringLiteral("The local database was created by a newer version"));
        if (error)
            *error = m_lastError;
        return false;
    }

    if (!m_db.transaction()) {
        setError(m_db.lastError().text());
        if (error)
            *error = m_lastError;
        return false;
    }

    QSqlQuery query(m_db);
    const QStringList statements = {
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS recent_files ("
            " path TEXT PRIMARY KEY,"
            " display_name TEXT NOT NULL,"
            " size_bytes INTEGER NOT NULL DEFAULT 0,"
            " page_count INTEGER NOT NULL DEFAULT 0,"
            " favorite INTEGER NOT NULL DEFAULT 0,"
            " opened_at INTEGER NOT NULL)"),
        QStringLiteral(
            "CREATE INDEX IF NOT EXISTS idx_recent_opened"
            " ON recent_files(opened_at DESC)"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS job_history ("
            " id INTEGER PRIMARY KEY AUTOINCREMENT,"
            " kind TEXT NOT NULL,"
            " inputs TEXT NOT NULL,"
            " output_dir TEXT NOT NULL,"
            " status TEXT NOT NULL,"
            " error TEXT NOT NULL DEFAULT '',"
            " started_at INTEGER NOT NULL,"
            " duration_ms INTEGER NOT NULL DEFAULT 0)"),
        QStringLiteral(
            "CREATE INDEX IF NOT EXISTS idx_job_started"
            " ON job_history(started_at DESC)"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS library_documents ("
            " id INTEGER PRIMARY KEY AUTOINCREMENT,"
            " path TEXT NOT NULL UNIQUE,"
            " title TEXT NOT NULL,"
            " imported INTEGER NOT NULL DEFAULT 0,"
            " added_at INTEGER NOT NULL,"
            " updated_at INTEGER NOT NULL)"),
    };
    if (version < 1) {
        for (const QString &statement : statements) {
            if (!query.exec(statement)) {
                m_db.rollback();
                setError(query.lastError().text());
                if (error)
                    *error = m_lastError;
                return false;
            }
        }
    }

    const QStringList versionTwo = {
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS library_collections ("
            " id INTEGER PRIMARY KEY AUTOINCREMENT,"
            " name TEXT NOT NULL UNIQUE,"
            " created_at INTEGER NOT NULL)"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS library_items ("
            " id INTEGER PRIMARY KEY AUTOINCREMENT,"
            " path TEXT NOT NULL UNIQUE,"
            " title TEXT NOT NULL,"
            " favorite INTEGER NOT NULL DEFAULT 0,"
            " collection TEXT NOT NULL DEFAULT '',"
            " tags TEXT NOT NULL DEFAULT '[]',"
            " managed_path TEXT NOT NULL DEFAULT '',"
            " size_bytes INTEGER NOT NULL DEFAULT 0,"
            " page_count INTEGER NOT NULL DEFAULT 0,"
            " added_at INTEGER NOT NULL,"
            " updated_at INTEGER NOT NULL)"),
        QStringLiteral(
            "CREATE INDEX IF NOT EXISTS idx_library_updated"
            " ON library_items(updated_at DESC)"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS drafts ("
            " id INTEGER PRIMARY KEY AUTOINCREMENT,"
            " kind TEXT NOT NULL,"
            " source_path TEXT NOT NULL DEFAULT '',"
            " name TEXT NOT NULL,"
            " draft_path TEXT NOT NULL,"
            " source_mtime INTEGER NOT NULL DEFAULT 0,"
            " source_size INTEGER NOT NULL DEFAULT 0,"
            " updated_at INTEGER NOT NULL)"),
        QStringLiteral(
            "CREATE INDEX IF NOT EXISTS idx_drafts_updated"
            " ON drafts(updated_at DESC)"),
        QStringLiteral("PRAGMA user_version = 2"),
    };
    if (version < 2) {
        for (const QString &statement : versionTwo) {
            if (!query.exec(statement)) {
                m_db.rollback();
                setError(query.lastError().text());
                if (error)
                    *error = m_lastError;
                return false;
            }
        }
    }
    if (!m_db.commit()) {
        setError(m_db.lastError().text());
        if (error)
            *error = m_lastError;
        return false;
    }
    return true;
}

bool Database::isOpen() const
{
    return m_db.isValid() && m_db.isOpen();
}

QString Database::path() const
{
    return m_db.databaseName();
}

QString Database::lastError() const
{
    return m_lastError;
}

int Database::schemaVersion() const
{
    if (!isOpen())
        return 0;
    QSqlQuery query(m_db);
    if (query.exec(QStringLiteral("PRAGMA user_version")) && query.next())
        return query.value(0).toInt();
    return 0;
}

bool Database::addRecentFile(const QString &path, int pageCount)
{
    if (!isOpen() || path.isEmpty())
        return false;
    const QFileInfo info(path);
    const QString absolute = info.absoluteFilePath();
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "INSERT INTO recent_files(path, display_name, size_bytes, page_count,"
        " favorite, opened_at) VALUES(?, ?, ?, ?, 0, ?)"
        " ON CONFLICT(path) DO UPDATE SET"
        " display_name = excluded.display_name,"
        " size_bytes = excluded.size_bytes,"
        " page_count = excluded.page_count,"
        " opened_at = excluded.opened_at"));
    query.addBindValue(absolute);
    query.addBindValue(info.fileName());
    query.addBindValue(info.exists() ? info.size() : 0);
    query.addBindValue(pageCount);
    query.addBindValue(QDateTime::currentMSecsSinceEpoch());
    if (!query.exec()) {
        setError(query.lastError().text());
        return false;
    }
    return true;
}

QList<RecentFile> Database::recentFiles(int limit) const
{
    QList<RecentFile> files;
    if (!isOpen())
        return files;
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "SELECT path, display_name, size_bytes, page_count, favorite, opened_at"
        " FROM recent_files ORDER BY favorite DESC, opened_at DESC, rowid DESC LIMIT ?"));
    query.addBindValue(limit);
    if (!query.exec())
        return files;
    while (query.next()) {
        RecentFile file;
        file.path = query.value(0).toString();
        file.displayName = query.value(1).toString();
        file.sizeBytes = query.value(2).toLongLong();
        file.pageCount = query.value(3).toInt();
        file.favorite = query.value(4).toBool();
        file.openedAt = QDateTime::fromMSecsSinceEpoch(query.value(5).toLongLong());
        file.missing = !QFileInfo::exists(file.path);
        files.append(file);
    }
    return files;
}

bool Database::setFavorite(const QString &path, bool favorite)
{
    if (!isOpen())
        return false;
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("UPDATE recent_files SET favorite = ? WHERE path = ?"));
    query.addBindValue(favorite ? 1 : 0);
    query.addBindValue(QFileInfo(path).absoluteFilePath());
    return query.exec();
}

bool Database::removeRecentFile(const QString &path)
{
    if (!isOpen())
        return false;
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("DELETE FROM recent_files WHERE path = ?"));
    query.addBindValue(QFileInfo(path).absoluteFilePath());
    return query.exec();
}

bool Database::clearRecentFiles(bool keepFavorites)
{
    if (!isOpen())
        return false;
    QSqlQuery query(m_db);
    return query.exec(keepFavorites
                          ? QStringLiteral("DELETE FROM recent_files WHERE favorite = 0")
                          : QStringLiteral("DELETE FROM recent_files"));
}

qint64 Database::recordJob(const QString &kind, const QStringList &inputs,
                           const QString &outputDir, const QString &status,
                           const QString &error, const QDateTime &startedAt,
                           qint64 durationMs)
{
    if (!isOpen())
        return 0;
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "INSERT INTO job_history(kind, inputs, output_dir, status, error,"
        " started_at, duration_ms) VALUES(?, ?, ?, ?, ?, ?, ?)"));
    query.addBindValue(kind);
    query.addBindValue(jsonStringList(inputs));
    query.addBindValue(outputDir);
    query.addBindValue(status);
    query.addBindValue(error.isNull() ? QStringLiteral("") : error);
    query.addBindValue(startedAt.toSecsSinceEpoch());
    query.addBindValue(durationMs);
    if (!query.exec()) {
        setError(query.lastError().text());
        return 0;
    }
    return query.lastInsertId().toLongLong();
}

QList<JobRecord> Database::jobHistory(int limit) const
{
    QList<JobRecord> records;
    if (!isOpen())
        return records;
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "SELECT id, kind, inputs, output_dir, status, error, started_at,"
        " duration_ms FROM job_history ORDER BY started_at DESC LIMIT ?"));
    query.addBindValue(limit);
    if (!query.exec())
        return records;
    while (query.next()) {
        JobRecord record;
        record.id = query.value(0).toLongLong();
        record.kind = query.value(1).toString();
        record.inputs = parseStringList(query.value(2).toString());
        record.outputDir = query.value(3).toString();
        record.status = query.value(4).toString();
        record.error = query.value(5).toString();
        record.startedAt = QDateTime::fromSecsSinceEpoch(query.value(6).toLongLong());
        record.durationMs = query.value(7).toLongLong();
        records.append(record);
    }
    return records;
}

bool Database::clearJobHistory()
{
    if (!isOpen())
        return false;
    QSqlQuery query(m_db);
    return query.exec(QStringLiteral("DELETE FROM job_history"));
}


bool draftSourceMatches(const DraftRecord &draft)
{
    if (draft.sourcePath.isEmpty())
        return true;
    const QFileInfo info(draft.sourcePath);
    if (!info.exists())
        return false;
    if (draft.sourceMtime <= 0 && draft.sourceSize <= 0)
        return true;
    return draft.sourceMtime == info.lastModified().toMSecsSinceEpoch() &&
           draft.sourceSize == info.size();
}

QList<LibraryItem> Database::libraryItems(int limit) const
{
    QList<LibraryItem> items;
    if (!isOpen())
        return items;
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "SELECT id, path, title, favorite, collection, tags, managed_path,"
        " size_bytes, page_count, added_at, updated_at FROM library_items"
        " ORDER BY favorite DESC, updated_at DESC LIMIT ?"));
    query.addBindValue(limit);
    if (!query.exec())
        return items;
    while (query.next()) {
        LibraryItem item;
        item.id = query.value(0).toLongLong();
        item.path = query.value(1).toString();
        item.title = query.value(2).toString();
        item.favorite = query.value(3).toBool();
        item.collection = query.value(4).toString();
        item.tags = parseStringList(query.value(5).toString());
        item.managedPath = query.value(6).toString();
        item.sizeBytes = query.value(7).toLongLong();
        item.pageCount = query.value(8).toInt();
        item.addedAt = query.value(9).toLongLong();
        item.updatedAt = query.value(10).toLongLong();
        const QString effective =
            item.managedPath.isEmpty() ? item.path : item.managedPath;
        item.missing = !QFileInfo::exists(effective);
        items.append(item);
    }
    return items;
}

qint64 Database::addLibraryItem(const QString &path, const QString &managedPath,
                                const QString &title, int pageCount)
{
    if (!isOpen() || path.isEmpty())
        return 0;
    const QFileInfo info(path);
    const QString absolute = info.absoluteFilePath();
    const QString effective = managedPath.isEmpty() ? absolute : managedPath;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "INSERT INTO library_items(path, title, favorite, collection, tags,"
        " managed_path, size_bytes, page_count, added_at, updated_at)"
        " VALUES(?, ?, 0, '', ?, ?, ?, ?, ?, ?)"
        " ON CONFLICT(path) DO UPDATE SET"
        " title = excluded.title,"
        " managed_path = excluded.managed_path,"
        " size_bytes = excluded.size_bytes,"
        " page_count = excluded.page_count,"
        " updated_at = excluded.updated_at"));
    query.addBindValue(absolute);
    query.addBindValue(title.isEmpty() ? info.fileName() : title);
    query.addBindValue(QStringLiteral("[]"));
    query.addBindValue(managedPath.isNull() ? QStringLiteral("") : managedPath);
    query.addBindValue(QFileInfo(effective).size());
    query.addBindValue(pageCount);
    query.addBindValue(now);
    query.addBindValue(now);
    if (!query.exec()) {
        setError(query.lastError().text());
        return 0;
    }
    QSqlQuery idQuery(m_db);
    idQuery.prepare(QStringLiteral("SELECT id FROM library_items WHERE path = ?"));
    idQuery.addBindValue(absolute);
    if (idQuery.exec() && idQuery.next())
        return idQuery.value(0).toLongLong();
    return 0;
}

bool Database::removeLibraryItem(qint64 id)
{
    if (!isOpen())
        return false;
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("DELETE FROM library_items WHERE id = ?"));
    query.addBindValue(id);
    return query.exec();
}

bool Database::setLibraryFavorite(qint64 id, bool favorite)
{
    if (!isOpen())
        return false;
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "UPDATE library_items SET favorite = ?, updated_at = ? WHERE id = ?"));
    query.addBindValue(favorite ? 1 : 0);
    query.addBindValue(QDateTime::currentMSecsSinceEpoch());
    query.addBindValue(id);
    return query.exec();
}

bool Database::setLibraryTags(qint64 id, const QStringList &tags)
{
    if (!isOpen())
        return false;
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "UPDATE library_items SET tags = ?, updated_at = ? WHERE id = ?"));
    query.addBindValue(jsonStringList(tags));
    query.addBindValue(QDateTime::currentMSecsSinceEpoch());
    query.addBindValue(id);
    return query.exec();
}

bool Database::setLibraryCollection(qint64 id, const QString &collection)
{
    if (!isOpen())
        return false;
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "UPDATE library_items SET collection = ?, updated_at = ? WHERE id = ?"));
    query.addBindValue(collection);
    query.addBindValue(QDateTime::currentMSecsSinceEpoch());
    query.addBindValue(id);
    return query.exec();
}

QStringList Database::libraryCollections() const
{
    QStringList collections;
    if (!isOpen())
        return collections;
    QSqlQuery query(m_db);
    if (query.exec(QStringLiteral(
            "SELECT name FROM library_collections ORDER BY name COLLATE NOCASE"))) {
        while (query.next())
            collections.append(query.value(0).toString());
    }
    return collections;
}

bool Database::addLibraryCollection(const QString &name)
{
    if (!isOpen() || name.trimmed().isEmpty())
        return false;
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "INSERT OR IGNORE INTO library_collections(name, created_at) VALUES(?, ?)"));
    query.addBindValue(name.trimmed());
    query.addBindValue(QDateTime::currentMSecsSinceEpoch());
    return query.exec();
}

qint64 Database::saveDraft(const QString &kind, const QString &sourcePath,
                           const QString &name, const QString &draftPath,
                           qint64 sourceMtime, qint64 sourceSize)
{
    if (!isOpen() || draftPath.isEmpty())
        return 0;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QSqlQuery existing(m_db);
    existing.prepare(QStringLiteral(
        "SELECT id FROM drafts WHERE kind = ? AND source_path = ?"));
    existing.addBindValue(kind);
    existing.addBindValue(sourcePath.isNull() ? QStringLiteral("") : sourcePath);
    if (existing.exec() && existing.next()) {
        const qint64 id = existing.value(0).toLongLong();
        QSqlQuery update(m_db);
        update.prepare(QStringLiteral(
            "UPDATE drafts SET name = ?, draft_path = ?, source_mtime = ?,"
            " source_size = ?, updated_at = ? WHERE id = ?"));
        update.addBindValue(name);
        update.addBindValue(draftPath);
        update.addBindValue(sourceMtime);
        update.addBindValue(sourceSize);
        update.addBindValue(now);
        update.addBindValue(id);
        return update.exec() ? id : 0;
    }
    QSqlQuery insert(m_db);
    insert.prepare(QStringLiteral(
        "INSERT INTO drafts(kind, source_path, name, draft_path, source_mtime,"
        " source_size, updated_at) VALUES(?, ?, ?, ?, ?, ?, ?)"));
    insert.addBindValue(kind);
    insert.addBindValue(sourcePath);
    insert.addBindValue(name);
    insert.addBindValue(draftPath);
    insert.addBindValue(sourceMtime);
    insert.addBindValue(sourceSize);
    insert.addBindValue(now);
    if (!insert.exec()) {
        setError(insert.lastError().text());
        return 0;
    }
    return insert.lastInsertId().toLongLong();
}

QList<DraftRecord> Database::drafts() const
{
    QList<DraftRecord> records;
    if (!isOpen())
        return records;
    QSqlQuery query(m_db);
    if (!query.exec(QStringLiteral(
            "SELECT id, kind, source_path, name, draft_path, source_mtime,"
            " source_size, updated_at FROM drafts ORDER BY updated_at DESC")))
        return records;
    while (query.next()) {
        DraftRecord record;
        record.id = query.value(0).toLongLong();
        record.kind = query.value(1).toString();
        record.sourcePath = query.value(2).toString();
        record.name = query.value(3).toString();
        record.draftPath = query.value(4).toString();
        record.sourceMtime = query.value(5).toLongLong();
        record.sourceSize = query.value(6).toLongLong();
        record.updatedAt = query.value(7).toLongLong();
        records.append(record);
    }
    return records;
}

DraftRecord Database::draftForSource(const QString &kind,
                                     const QString &sourcePath) const
{
    DraftRecord record;
    if (!isOpen())
        return record;
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "SELECT id, kind, source_path, name, draft_path, source_mtime,"
        " source_size, updated_at FROM drafts WHERE kind = ? AND source_path = ?"
        " ORDER BY updated_at DESC LIMIT 1"));
    query.addBindValue(kind);
    query.addBindValue(sourcePath.isNull() ? QStringLiteral("") : sourcePath);
    if (query.exec() && query.next()) {
        record.id = query.value(0).toLongLong();
        record.kind = query.value(1).toString();
        record.sourcePath = query.value(2).toString();
        record.name = query.value(3).toString();
        record.draftPath = query.value(4).toString();
        record.sourceMtime = query.value(5).toLongLong();
        record.sourceSize = query.value(6).toLongLong();
        record.updatedAt = query.value(7).toLongLong();
    }
    return record;
}

DraftRecord Database::draftById(qint64 id) const
{
    DraftRecord record;
    if (!isOpen())
        return record;
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "SELECT id, kind, source_path, name, draft_path, source_mtime,"
        " source_size, updated_at FROM drafts WHERE id = ?"));
    query.addBindValue(id);
    if (query.exec() && query.next()) {
        record.id = query.value(0).toLongLong();
        record.kind = query.value(1).toString();
        record.sourcePath = query.value(2).toString();
        record.name = query.value(3).toString();
        record.draftPath = query.value(4).toString();
        record.sourceMtime = query.value(5).toLongLong();
        record.sourceSize = query.value(6).toLongLong();
        record.updatedAt = query.value(7).toLongLong();
    }
    return record;
}

bool Database::removeDraft(qint64 id)
{
    if (!isOpen())
        return false;
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("DELETE FROM drafts WHERE id = ?"));
    query.addBindValue(id);
    return query.exec();
}

bool Database::renameDraft(qint64 id, const QString &name)
{
    if (!isOpen() || name.trimmed().isEmpty())
        return false;
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "UPDATE drafts SET name = ?, updated_at = ? WHERE id = ?"));
    query.addBindValue(name.trimmed());
    query.addBindValue(QDateTime::currentMSecsSinceEpoch());
    query.addBindValue(id);
    return query.exec();
}

qint64 Database::duplicateDraft(qint64 id, const QString &newDraftPath)
{
    const DraftRecord source = draftById(id);
    if (source.id == 0 || !isOpen())
        return 0;
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "INSERT INTO drafts(kind, source_path, name, draft_path, source_mtime,"
        " source_size, updated_at) VALUES(?, ?, ?, ?, ?, ?, ?)"));
    query.addBindValue(source.kind);
    query.addBindValue(source.sourcePath.isNull() ? QStringLiteral("") : source.sourcePath);
    query.addBindValue(source.name + QObject::tr(" copy"));
    query.addBindValue(newDraftPath);
    query.addBindValue(source.sourceMtime);
    query.addBindValue(source.sourceSize);
    query.addBindValue(QDateTime::currentMSecsSinceEpoch());
    if (!query.exec())
        return 0;
    return query.lastInsertId().toLongLong();
}

}  // namespace df

#pragma once

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QObject>
#include <QStringList>

#include <atomic>
#include <memory>

#include "processing/Capabilities.h"
#include "processing/Operation.h"
#include "processing/Processor.h"

class QThreadPool;

namespace df {

class Database;

enum class JobState {
    Queued,
    Running,
    Succeeded,
    Failed,
    Canceled,
};

struct JobInfo
{
    quint64 id{0};
    QString kindId;
    QString title;
    QStringList inputs;
    QString outputDir;
    QString baseName;
    JobState state{JobState::Queued};
    int progress{-1};
    QString message;
    QStringList outputs;
    QDateTime createdAt;
    QDateTime startedAt;
    QDateTime finishedAt;
    qint64 durationMs{0};
};

QString jobStateText(JobState state);

class JobManager : public QObject
{
    Q_OBJECT

public:
    JobManager(Database *database, Capabilities capabilities,
               QObject *parent = nullptr);
    ~JobManager() override;

    // Returns 0 if the bounded queue is full.
    quint64 submit(const Operation &operation, const QStringList &inputs,
                   const QString &outputDir, const QString &baseName);

    void cancel(quint64 id);
    void cancelAll();

    QList<JobInfo> jobs() const;
    JobInfo job(quint64 id) const;
    bool hasActiveJobs() const;
    int activeCount() const;
    int pendingLimit() const { return 32; }

signals:
    void jobAdded(quint64 id);
    void jobChanged(quint64 id);
    void jobFinished(quint64 id);

private:
    void handleProgress(quint64 id, int progress);
    void handleFinished(quint64 id, const OperationResult &result);

    Database *m_database{nullptr};
    Capabilities m_capabilities;
    QThreadPool *m_pool{nullptr};
    QList<JobInfo> m_jobs;
    QHash<quint64, std::shared_ptr<std::atomic_bool>> m_cancelFlags;
    quint64 m_nextId{1};
};

}  // namespace df

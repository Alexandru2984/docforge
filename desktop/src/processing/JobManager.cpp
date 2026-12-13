#include "processing/JobManager.h"

#include <QCoreApplication>
#include <QMetaType>
#include <QThreadPool>

#include <algorithm>
#include <atomic>

#include "core/Database.h"
#include "core/Settings.h"

namespace df {

QString jobStateText(JobState state)
{
    switch (state) {
    case JobState::Queued:
        return QCoreApplication::translate("JobManager", "Queued");
    case JobState::Running:
        return QCoreApplication::translate("JobManager", "Running");
    case JobState::Succeeded:
        return QCoreApplication::translate("JobManager", "Completed");
    case JobState::Failed:
        return QCoreApplication::translate("JobManager", "Failed");
    case JobState::Canceled:
        return QCoreApplication::translate("JobManager", "Canceled");
    }
    return QString();
}

namespace {

class JobTask : public QObject, public QRunnable
{
    Q_OBJECT

public:
    JobTask(quint64 id, Operation operation, QStringList inputs,
            QString outputDir, QString baseName, Capabilities capabilities,
            std::shared_ptr<std::atomic_bool> cancelFlag)
        : m_id(id),
          m_operation(std::move(operation)),
          m_inputs(std::move(inputs)),
          m_outputDir(std::move(outputDir)),
          m_baseName(std::move(baseName)),
          m_capabilities(std::move(capabilities)),
          m_cancelFlag(std::move(cancelFlag))
    {
        setAutoDelete(true);
    }

    void run() override
    {
        if (m_cancelFlag->load()) {
            OperationResult canceled;
            canceled.errorCode = QStringLiteral("canceled");
            canceled.errorMessage =
                QCoreApplication::translate("JobManager", "The job was canceled");
            emit finished(m_id, canceled);
            return;
        }
        Processor processor(m_capabilities);
        RunCallbacks callbacks;
        callbacks.progress = [this](int value) { emit progress(m_id, value); };
        callbacks.cancel = [this] { return m_cancelFlag->load(); };
        const OperationResult result =
            processor.run(m_operation, m_inputs, m_outputDir, m_baseName, callbacks);
        emit finished(m_id, result);
    }

signals:
    void progress(quint64 id, int value);
    void finished(quint64 id, const df::OperationResult &result);

private:
    quint64 m_id;
    Operation m_operation;
    QStringList m_inputs;
    QString m_outputDir;
    QString m_baseName;
    Capabilities m_capabilities;
    std::shared_ptr<std::atomic_bool> m_cancelFlag;
};

}  // namespace

JobManager::JobManager(Database *database, Capabilities capabilities,
                       QObject *parent)
    : QObject(parent),
      m_database(database),
      m_capabilities(std::move(capabilities))
{
    qRegisterMetaType<df::OperationResult>("df::OperationResult");
    m_pool = new QThreadPool(this);
    m_pool->setMaxThreadCount(std::clamp(Settings::processingConcurrency(), 1, 4));
}

JobManager::~JobManager()
{
    cancelAll();
    if (m_pool)
        m_pool->waitForDone(4000);
}

quint64 JobManager::submit(const Operation &operation, const QStringList &inputs,
                           const QString &outputDir, const QString &baseName)
{
    if (activeCount() >= pendingLimit())
        return 0;

    JobInfo info;
    info.id = m_nextId++;
    info.kindId = operationKindId(operation.kind);
    info.title = operation.title.isEmpty() ? operationTitle(operation.kind)
                                           : operation.title;
    info.inputs = inputs;
    info.outputDir = outputDir;
    info.baseName = baseName;
    info.state = JobState::Queued;
    info.progress = -1;
    info.createdAt = QDateTime::currentDateTime();
    m_jobs.append(info);

    auto cancelFlag = std::make_shared<std::atomic_bool>(false);
    m_cancelFlags.insert(info.id, cancelFlag);

    auto *task = new JobTask(info.id, operation, inputs, outputDir, baseName,
                             m_capabilities, cancelFlag);
    connect(task, &JobTask::progress, this, [this](quint64 id, int value) {
        handleProgress(id, value);
    }, Qt::QueuedConnection);
    connect(task, &JobTask::finished, this,
            [this](quint64 id, const OperationResult &result) {
                handleFinished(id, result);
            }, Qt::QueuedConnection);

    emit jobAdded(info.id);
    m_pool->start(task);
    return info.id;
}

void JobManager::cancel(quint64 id)
{
    auto flag = m_cancelFlags.value(id);
    if (flag)
        flag->store(true);
    for (JobInfo &info : m_jobs) {
        if (info.id != id)
            continue;
        if (info.state == JobState::Queued) {
            info.state = JobState::Canceled;
            info.finishedAt = QDateTime::currentDateTime();
            info.message = tr("Canceled before it started");
            emit jobChanged(id);
            emit jobFinished(id);
        } else if (info.state == JobState::Running) {
            info.message = tr("Canceling…");
            emit jobChanged(id);
        }
        break;
    }
}

void JobManager::cancelAll()
{
    for (const JobInfo &info : m_jobs) {
        if (info.state == JobState::Queued || info.state == JobState::Running)
            cancel(info.id);
    }
}

QList<JobInfo> JobManager::jobs() const
{
    return m_jobs;
}

JobInfo JobManager::job(quint64 id) const
{
    for (const JobInfo &info : m_jobs)
        if (info.id == id)
            return info;
    return {};
}

bool JobManager::hasActiveJobs() const
{
    return activeCount() > 0;
}

int JobManager::activeCount() const
{
    int count = 0;
    for (const JobInfo &info : m_jobs)
        if (info.state == JobState::Queued || info.state == JobState::Running)
            ++count;
    return count;
}

void JobManager::handleProgress(quint64 id, int progress)
{
    for (JobInfo &info : m_jobs) {
        if (info.id != id)
            continue;
        if (info.state == JobState::Queued) {
            info.state = JobState::Running;
            info.startedAt = QDateTime::currentDateTime();
        }
        info.progress = progress;
        emit jobChanged(id);
        return;
    }
}

void JobManager::handleFinished(quint64 id, const OperationResult &result)
{
    for (JobInfo &info : m_jobs) {
        if (info.id != id)
            continue;
        if (info.startedAt.isNull())
            info.startedAt = QDateTime::currentDateTime();
        info.finishedAt = QDateTime::currentDateTime();
        info.durationMs = result.durationMs;
        info.outputs = result.outputs;
        info.progress = result.ok ? 100 : info.progress;
        if (result.ok) {
            info.state = JobState::Succeeded;
            info.message = result.outputs.isEmpty()
                               ? tr("Completed")
                               : tr("Completed: %1 file(s)").arg(result.outputs.size());
        } else if (result.errorCode == QLatin1String("canceled")) {
            info.state = JobState::Canceled;
            info.message = result.errorMessage.isEmpty() ? tr("Canceled")
                                                         : result.errorMessage;
        } else {
            info.state = JobState::Failed;
            info.message = result.errorMessage.isEmpty()
                               ? tr("The operation failed")
                               : result.errorMessage;
        }
        if (m_database) {
            m_database->recordJob(
                info.kindId, info.inputs, info.outputDir,
                info.state == JobState::Succeeded
                    ? QStringLiteral("succeeded")
                    : info.state == JobState::Canceled ? QStringLiteral("canceled")
                                                       : QStringLiteral("failed"),
                result.errorMessage, info.startedAt, info.durationMs);
        }
        m_cancelFlags.remove(id);
        emit jobChanged(id);
        emit jobFinished(id);
        return;
    }
}

}  // namespace df

#include "JobManager.moc"

#include "processing/JobManager.h"

#include <QCoreApplication>
#include <QEvent>
#include <QSignalBlocker>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaType>
#include <QThreadPool>

#include <algorithm>
#include <atomic>

#include "core/Database.h"
#include "core/Settings.h"
#include "workflow/BatchExecutor.h"
#include "workflow/WorkflowExecutor.h"

namespace df {

QString jobStateText(JobState state)
{
    switch (state) {
    case JobState::Queued:
        return QCoreApplication::translate("JobManager", "Queued");
    case JobState::Running:
        return QCoreApplication::translate("JobManager", "Running");
    case JobState::Canceling:
        return QCoreApplication::translate("JobManager", "Canceling…");
    case JobState::Succeeded:
        return QCoreApplication::translate("JobManager", "Completed");
    case JobState::PartiallySucceeded:
        return QCoreApplication::translate("JobManager", "Partially completed");
    case JobState::Interrupted:
        return QCoreApplication::translate("JobManager", "Interrupted");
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

class WorkflowJobTask : public QObject, public QRunnable
{
    Q_OBJECT

public:
    WorkflowJobTask(quint64 id, WorkflowDefinition workflow, QStringList inputs,
                    QString outputDir, QString baseName,
                    Capabilities capabilities,
                    std::shared_ptr<std::atomic_bool> cancelFlag)
        : m_id(id),
          m_workflow(std::move(workflow)),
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
        WorkflowExecutor executor(m_capabilities, m_workflow, m_inputs,
                                  m_outputDir, m_baseName);
        RunCallbacks callbacks;
        callbacks.progress = [this](int value) { emit progress(m_id, value); };
        callbacks.cancel = [this] { return m_cancelFlag->load(); };
        emit finished(m_id, executor.run(callbacks));
    }

signals:
    void progress(quint64 id, int value);
    void finished(quint64 id, const df::OperationResult &result);

private:
    quint64 m_id;
    WorkflowDefinition m_workflow;
    QStringList m_inputs;
    QString m_outputDir;
    QString m_baseName;
    Capabilities m_capabilities;
    std::shared_ptr<std::atomic_bool> m_cancelFlag;
};

class BatchJobTask : public QObject, public QRunnable
{
    Q_OBJECT

public:
    BatchJobTask(quint64 id, BatchRequest request, Capabilities capabilities,
                 std::shared_ptr<std::atomic_bool> cancelFlag)
        : m_id(id),
          m_request(std::move(request)),
          m_capabilities(std::move(capabilities)),
          m_cancelFlag(std::move(cancelFlag))
    {
        setAutoDelete(true);
    }

    void run() override
    {
        BatchExecutor executor(m_capabilities, m_request);
        RunCallbacks callbacks;
        callbacks.progress = [this](int value) { emit progress(m_id, value); };
        callbacks.cancel = [this] { return m_cancelFlag->load(); };
        emit finished(m_id, executor.run(callbacks));
    }

signals:
    void progress(quint64 id, int value);
    void finished(quint64 id, const df::OperationResult &result);

private:
    quint64 m_id;
    BatchRequest m_request;
    Capabilities m_capabilities;
    std::shared_ptr<std::atomic_bool> m_cancelFlag;
};

QString detailsJson(const QVariantMap &details)
{
    QJsonObject object;
    for (auto it = details.cbegin(); it != details.cend(); ++it) {
        const QVariant &value = it.value();
        if (value.typeId() == QMetaType::Bool)
            object.insert(it.key(), value.toBool());
        else if (value.typeId() == QMetaType::Int ||
                 value.typeId() == QMetaType::LongLong ||
                 value.typeId() == QMetaType::ULongLong)
            object.insert(it.key(), value.toLongLong());
        else {
            const QString text = value.toString();
            const QJsonDocument nested =
                QJsonDocument::fromJson(text.toUtf8());
            if (!nested.isNull() &&
                (text.startsWith(QLatin1Char('{')) ||
                 text.startsWith(QLatin1Char('['))))
                object.insert(it.key(), nested.isObject() ? QJsonValue(nested.object())
                                                          : QJsonValue(nested.array()));
            else
                object.insert(it.key(), text);
        }
    }
    return QString::fromUtf8(
        QJsonDocument(object).toJson(QJsonDocument::Compact));
}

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
    const QSignalBlocker blockSignals(this);
    shutdown();
}

void JobManager::shutdown()
{
    if (m_shuttingDown)
        return;
    m_shuttingDown = true;
    cancelAll();
    m_pool->waitForDone();
    // Complete the SQLite updates on the owning thread before destruction.
    QCoreApplication::sendPostedEvents(this, QEvent::MetaCall);
}

quint64 JobManager::submit(const Operation &operation, const QStringList &inputs,
                           const QString &outputDir, const QString &baseName)
{
    if (m_shuttingDown || activeCount() >= pendingLimit())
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
    if (m_database) {
        info.historyId = m_database->recordJobStart(
            info.kindId, info.title, inputs, outputDir, detailsJson(info.details));
    }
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

quint64 JobManager::submitWorkflow(const WorkflowDefinition &workflow,
                                   const QStringList &inputs,
                                   const QString &outputDir,
                                   const QString &baseName)
{
    if (m_shuttingDown || activeCount() >= pendingLimit())
        return 0;
    QString validationError;
    if (!validateWorkflow(workflow, &validationError))
        return 0;

    JobInfo info;
    info.id = m_nextId++;
    info.kindId = QStringLiteral("workflow");
    info.title = workflow.name;
    info.inputs = inputs;
    info.outputDir = outputDir;
    info.baseName = baseName;
    info.state = JobState::Queued;
    info.progress = -1;
    info.createdAt = QDateTime::currentDateTime();
    info.details.insert(QStringLiteral("workflow_id"), QString::number(workflow.id));
    info.details.insert(QStringLiteral("workflow_name"), workflow.name);
    info.details.insert(QStringLiteral("step_count"), workflow.steps.size());
    QJsonArray steps;
    for (const WorkflowStep &step : workflow.steps) {
        QJsonObject summary;
        summary.insert(QStringLiteral("kind"), step.kind);
        summary.insert(QStringLiteral("mode"), workflowModeId(step.mode));
        steps.append(summary);
    }
    info.details.insert(
        QStringLiteral("workflow_steps"),
        QString::fromUtf8(QJsonDocument(steps).toJson(QJsonDocument::Compact)));
    QJsonObject definition;
    definition.insert(QStringLiteral("id"), workflow.id);
    definition.insert(QStringLiteral("name"), workflow.name);
    definition.insert(QStringLiteral("description"), workflow.description);
    definition.insert(QStringLiteral("steps"),
                      workflowStepsToJson(workflow.steps));
    info.details.insert(
        QStringLiteral("workflow_definition"),
        QString::fromUtf8(QJsonDocument(definition).toJson(QJsonDocument::Compact)));
    if (m_database) {
        info.historyId = m_database->recordJobStart(
            info.kindId, info.title, inputs, outputDir, detailsJson(info.details));
    }
    m_jobs.append(info);

    auto cancelFlag = std::make_shared<std::atomic_bool>(false);
    m_cancelFlags.insert(info.id, cancelFlag);
    auto *task = new WorkflowJobTask(info.id, workflow, inputs, outputDir,
                                     baseName, m_capabilities, cancelFlag);
    connect(task, &WorkflowJobTask::progress, this,
            [this](quint64 id, int value) { handleProgress(id, value); },
            Qt::QueuedConnection);
    connect(task, &WorkflowJobTask::finished, this,
            [this](quint64 id, const OperationResult &result) {
                handleFinished(id, result);
            }, Qt::QueuedConnection);
    emit jobAdded(info.id);
    m_pool->start(task);
    return info.id;
}

quint64 JobManager::submitBatch(const BatchRequest &request)
{
    if (m_shuttingDown || activeCount() >= pendingLimit())
        return 0;
    const WorkflowKindInfo *kind = workflowKind(request.step.kind);
    if (!kind || !kind->each || request.inputs.isEmpty())
        return 0;

    JobInfo info;
    info.id = m_nextId++;
    info.kindId = QStringLiteral("batch:") + request.step.kind;
    info.title = tr("Batch: %1").arg(kind->label);
    info.inputs = request.inputs;
    info.outputDir = request.outputDir;
    info.baseName = QStringLiteral("batch");
    info.state = JobState::Queued;
    info.progress = -1;
    info.createdAt = QDateTime::currentDateTime();
    info.details.insert(QStringLiteral("batch_request"),
                        QString::fromUtf8(
                            QJsonDocument(BatchExecutor::sanitizedRequest(request))
                                .toJson(QJsonDocument::Compact)));
    info.details.insert(QStringLiteral("input_count"), request.inputs.size());
    if (m_database) {
        info.historyId = m_database->recordJobStart(
            info.kindId, info.title, request.inputs, request.outputDir,
            detailsJson(info.details));
    }
    m_jobs.append(info);

    auto cancelFlag = std::make_shared<std::atomic_bool>(false);
    m_cancelFlags.insert(info.id, cancelFlag);
    auto *task = new BatchJobTask(info.id, request, m_capabilities, cancelFlag);
    connect(task, &BatchJobTask::progress, this,
            [this](quint64 id, int value) { handleProgress(id, value); },
            Qt::QueuedConnection);
    connect(task, &BatchJobTask::finished, this,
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
        if (info.state == JobState::Queued || info.state == JobState::Running) {
            info.state = JobState::Canceling;
            info.message = tr("Canceling…");
            emit jobChanged(id);
        }
        break;
    }
}

void JobManager::cancelAll()
{
    for (const JobInfo &info : m_jobs) {
        if (info.state == JobState::Queued || info.state == JobState::Running ||
            info.state == JobState::Canceling)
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
        if (info.state == JobState::Queued || info.state == JobState::Running ||
            info.state == JobState::Canceling)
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
        if (info.state != JobState::Canceling)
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
        info.details = result.details;
        info.progress = result.ok ? 100 : info.progress;
        const bool partial =
            result.details.value(QStringLiteral("partial")).toBool();
        if (result.errorCode == QLatin1String("canceled")) {
            info.state = JobState::Canceled;
            info.message = result.errorMessage.isEmpty() ? tr("Canceled")
                                                         : result.errorMessage;
        } else if (partial && !result.outputs.isEmpty()) {
            info.state = JobState::PartiallySucceeded;
            info.message = result.errorMessage.isEmpty()
                               ? tr("Partially completed: %1 file(s)")
                                     .arg(result.outputs.size())
                               : result.errorMessage;
        } else if (result.ok) {
            info.state = JobState::Succeeded;
            info.message = result.outputs.isEmpty()
                               ? tr("Completed")
                               : tr("Completed: %1 file(s)").arg(result.outputs.size());
        } else {
            info.state = JobState::Failed;
            info.message = result.errorMessage.isEmpty()
                               ? tr("The operation failed")
                               : result.errorMessage;
        }
        if (m_database && info.historyId > 0) {
            const QString status =
                info.state == JobState::PartiallySucceeded
                    ? QStringLiteral("partial")
                    : info.state == JobState::Succeeded
                          ? QStringLiteral("succeeded")
                          : info.state == JobState::Canceled
                                ? QStringLiteral("canceled")
                                : QStringLiteral("failed");
            m_database->finishJob(info.historyId, status, result.errorMessage,
                                  info.durationMs, detailsJson(info.details));
        }
        m_cancelFlags.remove(id);
        emit jobChanged(id);
        emit jobFinished(id);
        return;
    }
}

}  // namespace df

#include "JobManager.moc"

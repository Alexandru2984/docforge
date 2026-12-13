#include "ui/JobCenterDialog.h"

#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QTableWidget>
#include <QUrl>
#include <QVBoxLayout>

#include "core/Database.h"
#include "processing/JobManager.h"
#include "workflow/BatchExecutor.h"
#include "workflow/Workflow.h"

namespace df {
namespace {

QColor stateColor(JobState state)
{
    switch (state) {
    case JobState::Succeeded:
        return QColor(0x2e, 0x7d, 0x32);
    case JobState::PartiallySucceeded:
        return QColor(0x8a, 0x6d, 0x00);
    case JobState::Failed:
        return QColor(0xc6, 0x28, 0x28);
    case JobState::Canceled:
    case JobState::Canceling:
        return QColor(0x75, 0x75, 0x75);
    case JobState::Interrupted:
        return QColor(0x8a, 0x4b, 0x00);
    case JobState::Running:
        return QColor(0x15, 0x65, 0xc0);
    case JobState::Queued:
    default:
        return QColor(0x55, 0x55, 0x55);
    }
}

QColor historyColor(const QString &status)
{
    if (status == QLatin1String("succeeded"))
        return QColor(0x2e, 0x7d, 0x32);
    if (status == QLatin1String("partial"))
        return QColor(0x8a, 0x6d, 0x00);
    if (status == QLatin1String("failed"))
        return QColor(0xc6, 0x28, 0x28);
    if (status == QLatin1String("interrupted"))
        return QColor(0x8a, 0x4b, 0x00);
    if (status == QLatin1String("canceled"))
        return QColor(0x75, 0x75, 0x75);
    return QColor(0x15, 0x65, 0xc0);
}

QString formatDuration(qint64 ms)
{
    if (ms <= 0)
        return QStringLiteral("—");
    if (ms < 1000)
        return QObject::tr("%1 ms").arg(ms);
    if (ms < 60000)
        return QObject::tr("%1 s").arg(double(ms) / 1000.0, 0, 'f', 1);
    return QObject::tr("%1 min").arg(double(ms) / 60000.0, 0, 'f', 1);
}

bool isActive(JobState state)
{
    return state == JobState::Queued || state == JobState::Running ||
           state == JobState::Canceling;
}

QJsonObject parseObject(const QString &value)
{
    return QJsonDocument::fromJson(value.toUtf8()).object();
}

QString prettyJson(const QString &value)
{
    const QJsonDocument document = QJsonDocument::fromJson(value.toUtf8());
    if (document.isNull())
        return value;
    return QString::fromUtf8(document.toJson(QJsonDocument::Indented));
}

}  // namespace

JobCenterDialog::JobCenterDialog(JobManager *manager, Database *database,
                                 QWidget *parent)
    : QDialog(parent), m_manager(manager), m_database(database)
{
    setWindowTitle(tr("Job center"));
    resize(1100, 660);
    setSizeGripEnabled(true);
    buildUi();
    if (m_manager) {
        connect(m_manager, &JobManager::jobAdded, this,
                [this](quint64) { refresh(); });
        connect(m_manager, &JobManager::jobChanged, this,
                [this](quint64) { refresh(); });
        connect(m_manager, &JobManager::jobFinished, this,
                [this](quint64) { refresh(); });
    }
    refresh();
}

void JobCenterDialog::buildUi()
{
    auto *layout = new QVBoxLayout(this);
    auto *hint = new QLabel(
        tr("Queued and running jobs are shown separately from persisted execution "
           "history. Source documents are never modified; passwords are not "
           "stored in job details."),
        this);
    hint->setWordWrap(true);
    layout->addWidget(hint);

    auto *filters = new QHBoxLayout;
    m_search = new QLineEdit(this);
    m_search->setObjectName(QStringLiteral("JobSearch"));
    m_search->setPlaceholderText(tr("Search operation, input or status…"));
    m_filter = new QComboBox(this);
    m_filter->setObjectName(QStringLiteral("JobFilter"));
    m_filter->addItem(tr("All states"), QString());
    m_filter->addItem(tr("Active"), QStringLiteral("active"));
    m_filter->addItem(tr("Completed"), QStringLiteral("succeeded"));
    m_filter->addItem(tr("Partial"), QStringLiteral("partial"));
    m_filter->addItem(tr("Failed"), QStringLiteral("failed"));
    m_filter->addItem(tr("Canceled"), QStringLiteral("canceled"));
    m_filter->addItem(tr("Interrupted"), QStringLiteral("interrupted"));
    filters->addWidget(m_search, 1);
    filters->addWidget(m_filter);
    layout->addLayout(filters);

    m_tabs = new QTabWidget(this);
    m_tabs->setObjectName(QStringLiteral("JobTabs"));
    m_jobTable = new QTableWidget(m_tabs);
    m_jobTable->setObjectName(QStringLiteral("ActiveJobTable"));
    m_jobTable->setColumnCount(7);
    m_jobTable->setHorizontalHeaderLabels(
        {tr("Operation"), tr("Status"), tr("Progress"), tr("Inputs"),
         tr("Outputs"), tr("Duration"), tr("Started")});
    m_jobTable->verticalHeader()->hide();
    m_jobTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_jobTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_jobTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_jobTable->setAlternatingRowColors(true);
    m_jobTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_jobTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_jobTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_jobTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    m_jobTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    m_jobTable->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    m_jobTable->horizontalHeader()->setSectionResizeMode(6, QHeaderView::ResizeToContents);
    m_tabs->addTab(m_jobTable, tr("Active and recent"));

    m_historyTable = new QTableWidget(m_tabs);
    m_historyTable->setObjectName(QStringLiteral("JobHistoryTable"));
    m_historyTable->setColumnCount(6);
    m_historyTable->setHorizontalHeaderLabels(
        {tr("Operation"), tr("Status"), tr("Inputs"), tr("Output folder"),
         tr("Duration"), tr("Started")});
    m_historyTable->verticalHeader()->hide();
    m_historyTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_historyTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_historyTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_historyTable->setAlternatingRowColors(true);
    m_historyTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_historyTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_historyTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_historyTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    m_historyTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    m_historyTable->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    m_tabs->addTab(m_historyTable, tr("Execution history"));
    layout->addWidget(m_tabs, 1);

    m_details = new QPlainTextEdit(this);
    m_details->setObjectName(QStringLiteral("JobDetails"));
    m_details->setReadOnly(true);
    m_details->setMaximumHeight(180);
    m_details->setPlaceholderText(tr("Select a job to inspect execution details."));
    layout->addWidget(m_details);

    auto *buttons = new QHBoxLayout;
    m_cancelButton = new QPushButton(tr("Cancel job"), this);
    m_openButton = new QPushButton(tr("Open output"), this);
    m_folderButton = new QPushButton(tr("Open output folder"), this);
    m_retryButton = new QPushButton(tr("Retry eligible"), this);
    auto *close = new QPushButton(tr("Close"), this);
    buttons->addWidget(m_cancelButton);
    buttons->addWidget(m_openButton);
    buttons->addWidget(m_folderButton);
    buttons->addWidget(m_retryButton);
    buttons->addStretch();
    buttons->addWidget(close);
    layout->addLayout(buttons);
    m_summary = new QLabel(this);
    m_summary->setProperty("role", "muted");
    layout->addWidget(m_summary);

    connect(close, &QPushButton::clicked, this, &QDialog::accept);
    connect(m_search, &QLineEdit::textChanged, this, [this] { refresh(); });
    connect(m_filter, &QComboBox::currentIndexChanged, this, [this] { refresh(); });
    connect(m_tabs, &QTabWidget::currentChanged, this, [this] { updateButtons(); });
    connect(m_cancelButton, &QPushButton::clicked, this, [this] {
        const quint64 id = selectedJobId();
        if (id != 0 && m_manager)
            m_manager->cancel(id);
    });
    connect(m_openButton, &QPushButton::clicked, this, [this] {
        JobInfo info;
        if (m_tabs->currentIndex() == 0) {
            const quint64 id = selectedJobId();
            if (id != 0 && m_manager)
                info = m_manager->job(id);
        }
        if (info.outputs.isEmpty())
            return;
        for (const QString &output : info.outputs) {
            if (output.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive))
                emit openOutputRequested(output);
            else
                QDesktopServices::openUrl(QUrl::fromLocalFile(output));
        }
    });
    connect(m_folderButton, &QPushButton::clicked, this, [this] {
        QString folder;
        if (m_tabs->currentIndex() == 0) {
            const quint64 id = selectedJobId();
            const JobInfo info = id != 0 && m_manager ? m_manager->job(id)
                                                       : JobInfo{};
            folder = !info.outputs.isEmpty()
                         ? QFileInfo(info.outputs.front()).absolutePath()
                         : info.outputDir;
        } else if (m_database) {
            const qint64 id = selectedHistoryId();
            for (const JobRecord &record : m_database->jobHistory(1000)) {
                if (record.id == id) {
                    folder = record.outputDir;
                    break;
                }
            }
        }
        if (!folder.isEmpty())
            QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
    });
    connect(m_retryButton, &QPushButton::clicked, this, [this] {
        if (!retrySelected())
            QMessageBox::information(
                this, tr("Retry job"),
                tr("Only workflow and batch jobs with saved non-secret parameters "
                   "can be retried."));
    });
    connect(m_jobTable, &QTableWidget::itemSelectionChanged, this,
            [this] { updateButtons(); updateDetails(); });
    connect(m_historyTable, &QTableWidget::itemSelectionChanged, this,
            [this] { updateButtons(); updateDetails(); });
    updateButtons();
}

void JobCenterDialog::refresh()
{
    refreshJobs();
    refreshHistory();
    updateButtons();
    updateDetails();
}

void JobCenterDialog::refreshJobs()
{
    if (!m_manager)
        return;
    const quint64 selected = selectedJobId();
    const QString search = m_search ? m_search->text().trimmed() : QString();
    const QString filter = m_filter ? m_filter->currentData().toString() : QString();
    QList<JobInfo> jobs;
    for (const JobInfo &info : m_manager->jobs()) {
        const QString state = jobStateText(info.state);
        if (filter == QLatin1String("active") && !isActive(info.state))
            continue;
        if (filter == QLatin1String("succeeded") &&
            info.state != JobState::Succeeded)
            continue;
        if (filter == QLatin1String("partial") &&
            info.state != JobState::PartiallySucceeded)
            continue;
        if (filter == QLatin1String("failed") && info.state != JobState::Failed)
            continue;
        if (filter == QLatin1String("canceled") &&
            info.state != JobState::Canceled && info.state != JobState::Canceling)
            continue;
        if (filter == QLatin1String("interrupted") &&
            info.state != JobState::Interrupted)
            continue;
        if (!search.isEmpty()) {
            const QString haystack = info.title + QLatin1Char(' ') + info.kindId +
                                     QLatin1Char(' ') + info.inputs.join(QLatin1Char(' ')) +
                                     QLatin1Char(' ') + state;
            if (!haystack.contains(search, Qt::CaseInsensitive))
                continue;
        }
        jobs.append(info);
    }
    m_jobTable->setRowCount(jobs.size());
    int selectedRow = -1;
    for (int row = 0; row < jobs.size(); ++row) {
        const JobInfo &info = jobs.at(row);
        auto *title = new QTableWidgetItem(info.title);
        title->setData(Qt::UserRole, info.id);
        title->setToolTip(info.message);
        m_jobTable->setItem(row, 0, title);
        auto *state = new QTableWidgetItem(jobStateText(info.state));
        state->setForeground(QBrush(stateColor(info.state)));
        if (!info.message.isEmpty())
            state->setToolTip(info.message);
        m_jobTable->setItem(row, 1, state);
        QString progress = QStringLiteral("—");
        if (info.state == JobState::Running || info.state == JobState::Canceling)
            progress = info.progress >= 0 ? tr("%1%").arg(info.progress)
                                          : tr("Working…");
        else if (info.state == JobState::Succeeded ||
                 info.state == JobState::PartiallySucceeded)
            progress = tr("100%");
        m_jobTable->setItem(row, 2, new QTableWidgetItem(progress));
        QStringList inputNames;
        for (const QString &input : info.inputs)
            inputNames.append(QFileInfo(input).fileName());
        m_jobTable->setItem(row, 3, new QTableWidgetItem(inputNames.join(QStringLiteral(", "))));
        m_jobTable->setItem(row, 4,
                            new QTableWidgetItem(
                                tr("%1 file(s)").arg(info.outputs.size())));
        m_jobTable->setItem(row, 5,
                            new QTableWidgetItem(formatDuration(info.durationMs)));
        m_jobTable->setItem(
            row, 6,
            new QTableWidgetItem(info.createdAt.isValid()
                                     ? QLocale().toString(info.createdAt,
                                                          QLocale::ShortFormat)
                                     : QString()));
        if (info.id == selected)
            selectedRow = row;
    }
    if (selectedRow >= 0)
        m_jobTable->selectRow(selectedRow);
    else if (m_jobTable->rowCount() > 0 && m_jobTable->currentRow() < 0)
        m_jobTable->selectRow(0);
    if (m_summary)
        m_summary->setText(tr("%1 active/recent job(s), %2 persisted run(s).")
                               .arg(jobs.size())
                               .arg(m_historyTable ? m_historyTable->rowCount() : 0));
}

void JobCenterDialog::refreshHistory()
{
    if (!m_database || !m_historyTable)
        return;
    const qint64 selected = selectedHistoryId();
    const QString search = m_search ? m_search->text().trimmed() : QString();
    const QString filter = m_filter ? m_filter->currentData().toString() : QString();
    QList<JobRecord> records;
    for (const JobRecord &record : m_database->jobHistory(500)) {
        if (filter == QLatin1String("active"))
            continue;
        if (filter == QLatin1String("partial") &&
            record.status != QLatin1String("partial"))
            continue;
        if (!filter.isEmpty() && filter != QLatin1String("active") &&
            filter != QLatin1String("partial") &&
            record.status != filter)
            continue;
        if (!search.isEmpty()) {
            const QString haystack = record.title + QLatin1Char(' ') + record.kind +
                                     QLatin1Char(' ') + record.status + QLatin1Char(' ') +
                                     record.inputs.join(QLatin1Char(' '));
            if (!haystack.contains(search, Qt::CaseInsensitive))
                continue;
        }
        records.append(record);
    }
    m_historyTable->setRowCount(records.size());
    int selectedRow = -1;
    for (int row = 0; row < records.size(); ++row) {
        const JobRecord &record = records.at(row);
        auto *title = new QTableWidgetItem(
            record.title.isEmpty() ? record.kind : record.title);
        title->setData(Qt::UserRole, record.id);
        m_historyTable->setItem(row, 0, title);
        auto *status = new QTableWidgetItem(record.status);
        status->setForeground(QBrush(historyColor(record.status)));
        if (!record.error.isEmpty())
            status->setToolTip(record.error);
        m_historyTable->setItem(row, 1, status);
        QStringList inputNames;
        for (const QString &input : record.inputs)
            inputNames.append(QFileInfo(input).fileName());
        m_historyTable->setItem(row, 2,
                                new QTableWidgetItem(inputNames.join(QStringLiteral(", "))));
        m_historyTable->setItem(row, 3, new QTableWidgetItem(record.outputDir));
        m_historyTable->setItem(row, 4,
                                new QTableWidgetItem(formatDuration(record.durationMs)));
        m_historyTable->setItem(
            row, 5,
            new QTableWidgetItem(record.startedAt.isValid()
                                     ? QLocale().toString(record.startedAt,
                                                          QLocale::ShortFormat)
                                     : QString()));
        if (record.id == selected)
            selectedRow = row;
    }
    if (selectedRow >= 0)
        m_historyTable->selectRow(selectedRow);
    else if (m_historyTable->rowCount() > 0 && m_historyTable->currentRow() < 0)
        m_historyTable->selectRow(0);
}

void JobCenterDialog::updateButtons()
{
    const bool activeTab = m_tabs && m_tabs->currentIndex() == 0;
    const quint64 id = selectedJobId();
    JobInfo info;
    if (m_manager && id != 0)
        info = m_manager->job(id);
    const bool active = isActive(info.state);
    m_cancelButton->setEnabled(activeTab && active);
    m_openButton->setEnabled(activeTab && info.state == JobState::Succeeded &&
                             !info.outputs.isEmpty());
    QString folder;
    if (activeTab)
        folder = info.outputDir;
    else if (m_database) {
        const qint64 historyId = selectedHistoryId();
        for (const JobRecord &record : m_database->jobHistory(500))
            if (record.id == historyId)
                folder = record.outputDir;
    }
    m_folderButton->setEnabled(!folder.isEmpty());
    m_retryButton->setEnabled(false);
    if (activeTab && m_manager && info.state != JobState::Succeeded &&
        (info.kindId == QLatin1String("workflow") ||
         info.kindId.startsWith(QStringLiteral("batch:"))))
        m_retryButton->setEnabled(true);
    if (!activeTab && m_database) {
        const qint64 historyId = selectedHistoryId();
        for (const JobRecord &record : m_database->jobHistory(500)) {
            if (record.id != historyId)
                continue;
            const QJsonObject details = parseObject(record.details);
            if (details.contains(QStringLiteral("workflow_definition")) ||
                details.contains(QStringLiteral("batch_request")))
                m_retryButton->setEnabled(record.status != QLatin1String("running"));
        }
    }
}

void JobCenterDialog::updateDetails()
{
    if (!m_details)
        return;
    QString text;
    if (m_tabs && m_tabs->currentIndex() == 0) {
        const quint64 id = selectedJobId();
        if (m_manager && id != 0) {
            const JobInfo info = m_manager->job(id);
            text = tr("Operation: %1\nStatus: %2\n").arg(info.title,
                                                          jobStateText(info.state));
            if (!info.message.isEmpty())
                text += tr("Message: %1\n").arg(info.message);
            if (!info.inputs.isEmpty())
                text += tr("Inputs:\n  %1\n").arg(info.inputs.join(QStringLiteral("\n  ")));
            if (!info.outputs.isEmpty())
                text += tr("Outputs:\n  %1\n").arg(info.outputs.join(QStringLiteral("\n  ")));
            for (auto it = info.details.cbegin(); it != info.details.cend(); ++it) {
                const QString value = it.value().toString();
                if (value.startsWith(QLatin1Char('{')) ||
                    value.startsWith(QLatin1Char('[')))
                    text += QStringLiteral("\n%1:\n%2\n").arg(it.key(), prettyJson(value));
                else if (!value.isEmpty())
                    text += QStringLiteral("%1: %2\n").arg(it.key(), value);
            }
        }
    } else if (m_database) {
        const qint64 id = selectedHistoryId();
        for (const JobRecord &record : m_database->jobHistory(500)) {
            if (record.id != id)
                continue;
            text = tr("Operation: %1\nStatus: %2\n").arg(
                record.title.isEmpty() ? record.kind : record.title, record.status);
            if (!record.error.isEmpty())
                text += tr("Error: %1\n").arg(record.error);
            if (!record.inputs.isEmpty())
                text += tr("Inputs:\n  %1\n").arg(record.inputs.join(QStringLiteral("\n  ")));
            if (!record.details.isEmpty() && record.details != QLatin1String("{}"))
                text += tr("\nDetails:\n%1").arg(prettyJson(record.details));
            break;
        }
    }
    m_details->setPlainText(text);
}

quint64 JobCenterDialog::selectedJobId() const
{
    if (!m_jobTable)
        return 0;
    const int row = m_jobTable->currentRow();
    if (row < 0)
        return 0;
    const QTableWidgetItem *item = m_jobTable->item(row, 0);
    return item ? item->data(Qt::UserRole).toULongLong() : 0;
}

qint64 JobCenterDialog::selectedHistoryId() const
{
    if (!m_historyTable)
        return 0;
    const int row = m_historyTable->currentRow();
    if (row < 0)
        return 0;
    const QTableWidgetItem *item = m_historyTable->item(row, 0);
    return item ? item->data(Qt::UserRole).toLongLong() : 0;
}

bool JobCenterDialog::retrySelected()
{
    if (!m_manager)
        return false;
    const bool activeTab = m_tabs->currentIndex() == 0;
    QStringList inputs;
    QString outputDir;
    QString baseName;
    QJsonObject details;
    if (activeTab) {
        const JobInfo info = m_manager->job(selectedJobId());
        if (info.id == 0 || info.state == JobState::Succeeded ||
            info.state == JobState::Running || info.state == JobState::Queued)
            return false;
        inputs = info.inputs;
        outputDir = info.outputDir;
        baseName = info.baseName;
        for (auto it = info.details.cbegin(); it != info.details.cend(); ++it) {
            const QString value = it.value().toString();
            if (value.startsWith(QLatin1Char('{')) || value.startsWith(QLatin1Char('['))) {
                const QJsonDocument parsed = QJsonDocument::fromJson(value.toUtf8());
                if (it.key() == QLatin1String("batch_request"))
                    details.insert(it.key(), parsed.object());
                else if (it.key() == QLatin1String("batch_items"))
                    details.insert(it.key(), parsed.array());
                else if (it.key() == QLatin1String("workflow_definition"))
                    details.insert(it.key(), parsed.object());
            }
        }
    } else if (m_database) {
        const qint64 id = selectedHistoryId();
        for (const JobRecord &record : m_database->jobHistory(500)) {
            if (record.id != id)
                continue;
            inputs = record.inputs;
            outputDir = record.outputDir;
            details = parseObject(record.details);
            break;
        }
    }
    if (details.contains(QStringLiteral("workflow_definition"))) {
        const QJsonObject definition =
            details.value(QStringLiteral("workflow_definition")).toObject();
        WorkflowDefinition workflow;
        workflow.id = definition.value(QStringLiteral("id")).toVariant().toLongLong();
        workflow.name = definition.value(QStringLiteral("name")).toString();
        workflow.description = definition.value(QStringLiteral("description")).toString();
        workflow.steps = workflowStepsFromJson(
            definition.value(QStringLiteral("steps")).toArray());
        if (baseName.isEmpty())
            baseName = QFileInfo(inputs.value(0)).completeBaseName();
        const quint64 submitted =
            m_manager->submitWorkflow(workflow, inputs, outputDir, baseName);
        if (submitted == 0)
            return false;
        m_tabs->setCurrentIndex(0);
        refresh();
        return true;
    }
    if (details.contains(QStringLiteral("batch_request"))) {
        const QJsonObject request = details.value(QStringLiteral("batch_request")).toObject();
        BatchRequest batch;
        batch.step.kind = request.value(QStringLiteral("kind")).toString();
        const WorkflowKindInfo *info = workflowKind(batch.step.kind);
        batch.step.mode = WorkflowStepMode::Each;
        batch.step.params = request.value(QStringLiteral("params")).toObject();
        if (info && batch.step.params.isEmpty())
            batch.step.params = info->defaults;
        if (batch.step.kind == QLatin1String("encrypt")) {
            for (auto it = batch.step.params.begin(); it != batch.step.params.end(); ++it)
                if (it.key().contains(QStringLiteral("password")))
                    it.value() = QString();
        }
        batch.outputDir = outputDir;
        batch.namePattern = request.value(QStringLiteral("name_pattern")).toString();
        batch.zipOutput = request.value(QStringLiteral("zip_output")).toBool();
        QStringList failedInputs;
        if (details.contains(QStringLiteral("batch_items"))) {
            const QJsonArray items = details.value(QStringLiteral("batch_items")).toArray();
            for (const QJsonValue &value : items) {
                const QJsonObject item = value.toObject();
                if (item.value(QStringLiteral("status")).toString() ==
                    QLatin1String("failed")) {
                    const int index = item.value(QStringLiteral("index")).toInt() - 1;
                    if (index >= 0 && index < inputs.size())
                        failedInputs.append(inputs.at(index));
                }
            }
        }
        if (failedInputs.isEmpty())
            failedInputs = inputs;
        batch.inputs = failedInputs;
        const quint64 submitted = m_manager->submitBatch(batch);
        if (submitted == 0)
            return false;
        m_tabs->setCurrentIndex(0);
        refresh();
        return true;
    }
    return false;
}

}  // namespace df

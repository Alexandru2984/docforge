#include "ui/AttachmentManagerDialog.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include "core/Settings.h"
#include "processing/InspectionService.h"
#include "processing/JobManager.h"
#include "processing/Operation.h"

namespace df {

AttachmentManagerDialog::AttachmentManagerDialog(JobManager *jobs,
                                                 const QString &source,
                                                 const QString &outputDir,
                                                 QWidget *parent)
    : QDialog(parent), m_jobs(jobs), m_source(source), m_outputDir(outputDir)
{
    setWindowTitle(tr("PDF attachments"));
    resize(760, 520);
    buildUi();
    auto *watcher = new QFutureWatcher<InspectionResult>(this);
    connect(watcher, &QFutureWatcher<InspectionResult>::finished, this,
            [this, watcher] {
                const InspectionResult result = watcher->result();
                watcher->deleteLater();
                if (!result.ok) {
                    m_summary->setText(result.error);
                    return;
                }
                m_inspection = result.data;
                m_loaded = true;
                fillTable();
            });
    watcher->setFuture(InspectionService::inspectAsync(m_source));
    if (m_jobs) {
        connect(m_jobs, &JobManager::jobFinished, this, [this](quint64 id) {
            if (id != m_pendingJob)
                return;
            m_pendingJob = 0;
            const JobInfo info = m_jobs->job(id);
            if (info.state == JobState::Succeeded ||
                info.state == JobState::PartiallySucceeded) {
                if (m_action == QLatin1String("extract")) {
                    m_status->setText(tr("Extracted %1 file(s).")
                                          .arg(info.outputs.size()));
                } else {
                    if (!info.outputs.isEmpty())
                        emit openOutputRequested(info.outputs.front());
                    accept();
                }
            } else {
                m_status->setText(info.message);
            }
        });
    }
}

void AttachmentManagerDialog::buildUi()
{
    auto *layout = new QVBoxLayout(this);
    auto *hint = new QLabel(
        tr("Attachments are embedded files, not page content. Names are treated "
           "as untrusted; extraction sanitizes paths. Adding or removing "
           "attachments changes a new copy and may invalidate signatures or "
           "PDF/A conformance."), this);
    hint->setWordWrap(true);
    hint->setProperty("role", "muted");
    layout->addWidget(hint);
    m_summary = new QLabel(tr("Loading attachments…"), this);
    m_summary->setObjectName(QStringLiteral("AttachmentSummary"));
    m_summary->setProperty("role", "muted");
    layout->addWidget(m_summary);
    m_table = new QTableWidget(this);
    m_table->setObjectName(QStringLiteral("AttachmentTable"));
    m_table->setColumnCount(3);
    m_table->setHorizontalHeaderLabels({tr("Name"), tr("Size"), tr("Type / description")});
    m_table->verticalHeader()->hide();
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    layout->addWidget(m_table, 1);
    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("AttachmentStatus"));
    m_status->setProperty("role", "muted");
    m_status->setWordWrap(true);
    layout->addWidget(m_status);
    auto *buttons = new QHBoxLayout;
    auto *add = new QPushButton(tr("Add files…"), this);
    add->setObjectName(QStringLiteral("AttachmentAddButton"));
    auto *remove = new QPushButton(tr("Remove selected…"), this);
    remove->setObjectName(QStringLiteral("AttachmentRemoveButton"));
    auto *extract = new QPushButton(tr("Extract…"), this);
    extract->setObjectName(QStringLiteral("AttachmentExtractButton"));
    auto *close = new QPushButton(tr("Close"), this);
    buttons->addWidget(add);
    buttons->addWidget(remove);
    buttons->addWidget(extract);
    buttons->addStretch();
    buttons->addWidget(close);
    layout->addLayout(buttons);
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    connect(add, &QPushButton::clicked, this,
            &AttachmentManagerDialog::chooseAdd);
    connect(remove, &QPushButton::clicked, this,
            &AttachmentManagerDialog::chooseRemove);
    connect(extract, &QPushButton::clicked, this,
            &AttachmentManagerDialog::chooseExtract);
}

void AttachmentManagerDialog::fillTable()
{
    const QJsonArray attachments =
        m_inspection.value(QStringLiteral("attachments")).toArray();
    m_table->setRowCount(attachments.size());
    for (int row = 0; row < attachments.size(); ++row) {
        const QJsonObject item = attachments.at(row).toObject();
        m_table->setItem(row, 0, new QTableWidgetItem(
                                     item.value(QStringLiteral("name")).toString()));
        m_table->setItem(
            row, 1,
            new QTableWidgetItem(QLocale().formattedDataSize(
                item.value(QStringLiteral("size")).toInt(), 1,
                QLocale::DataSizeTraditionalFormat)));
        QString detail = item.value(QStringLiteral("mime")).toString();
        const QString description =
            item.value(QStringLiteral("description")).toString();
        if (!description.isEmpty()) {
            if (!detail.isEmpty())
                detail += QStringLiteral(" · ");
            detail += description;
        }
        m_table->setItem(row, 2, new QTableWidgetItem(detail));
    }
    m_summary->setText(attachments.isEmpty()
                           ? tr("This document has no embedded attachments.")
                           : tr("%1 embedded attachment(s).")
                                 .arg(attachments.size()));
}

int AttachmentManagerDialog::attachmentCount() const
{
    return m_table ? m_table->rowCount() : 0;
}

QStringList AttachmentManagerDialog::selectedNames() const
{
    QStringList names;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        if (!m_table->item(row, 0)->isSelected())
            continue;
        names.append(m_table->item(row, 0)->text());
    }
    return names;
}

quint64 AttachmentManagerDialog::addFiles(const QStringList &paths,
                                          QString *error)
{
    if (paths.isEmpty()) {
        if (error)
            *error = tr("Choose at least one attachment file.");
        return 0;
    }
    QJsonObject plan;
    plan.insert(QStringLiteral("input"), m_source);
    plan.insert(QStringLiteral("action"), QStringLiteral("add"));
    plan.insert(QStringLiteral("files"), QJsonArray::fromStringList(paths));
    plan.insert(QStringLiteral("replace"), false);
    const QString outputName =
        QFileInfo(m_source).completeBaseName() + QStringLiteral("-attachments.pdf");
    Operation operation;
    operation.kind = OperationKind::DocumentTool;
    operation.title = tr("Add PDF attachments");
    DocumentToolOptions options;
    options.helper = QStringLiteral("attachments.py");
    options.planJson = QString::fromUtf8(
        QJsonDocument(plan).toJson(QJsonDocument::Compact));
    options.outputName = outputName;
    operation.options = options;
    m_action = QStringLiteral("add");
    m_pendingJob = m_jobs ? m_jobs->submit(operation, {m_source}, m_outputDir,
                                           QFileInfo(outputName).completeBaseName())
                          : 0;
    if (m_pendingJob == 0 && error)
        *error = tr("Wait for the current jobs to finish.");
    return m_pendingJob;
}

quint64 AttachmentManagerDialog::removeSelected(QString *error)
{
    const QStringList names = selectedNames();
    if (names.isEmpty()) {
        if (error)
            *error = tr("Select at least one attachment.");
        return 0;
    }
    QJsonObject plan;
    plan.insert(QStringLiteral("input"), m_source);
    plan.insert(QStringLiteral("action"), QStringLiteral("remove"));
    plan.insert(QStringLiteral("names"), QJsonArray::fromStringList(names));
    const QString outputName =
        QFileInfo(m_source).completeBaseName() + QStringLiteral("-attachments.pdf");
    Operation operation;
    operation.kind = OperationKind::DocumentTool;
    operation.title = tr("Remove PDF attachments");
    DocumentToolOptions options;
    options.helper = QStringLiteral("attachments.py");
    options.planJson = QString::fromUtf8(
        QJsonDocument(plan).toJson(QJsonDocument::Compact));
    options.outputName = outputName;
    operation.options = options;
    m_action = QStringLiteral("remove");
    m_pendingJob = m_jobs ? m_jobs->submit(operation, {m_source}, m_outputDir,
                                           QFileInfo(outputName).completeBaseName())
                          : 0;
    if (m_pendingJob == 0 && error)
        *error = tr("Wait for the current jobs to finish.");
    return m_pendingJob;
}

quint64 AttachmentManagerDialog::extractSelected(const QString &directory,
                                                 QString *error)
{
    if (directory.isEmpty()) {
        if (error)
            *error = tr("Choose an extraction folder.");
        return 0;
    }
    QJsonObject plan;
    plan.insert(QStringLiteral("input"), m_source);
    plan.insert(QStringLiteral("action"), QStringLiteral("extract"));
    plan.insert(QStringLiteral("output_dir"), directory);
    const QStringList names = selectedNames();
    if (!names.isEmpty())
        plan.insert(QStringLiteral("names"), QJsonArray::fromStringList(names));
    Operation operation;
    operation.kind = OperationKind::DocumentTool;
    operation.title = tr("Extract PDF attachments");
    DocumentToolOptions options;
    options.helper = QStringLiteral("attachments.py");
    options.planJson = QString::fromUtf8(
        QJsonDocument(plan).toJson(QJsonDocument::Compact));
    options.outputName = QStringLiteral("attachments.txt");
    operation.options = options;
    m_action = QStringLiteral("extract");
    m_pendingJob = m_jobs ? m_jobs->submit(operation, {m_source}, directory,
                                           QStringLiteral("attachments"))
                          : 0;
    if (m_pendingJob == 0 && error)
        *error = tr("Wait for the current jobs to finish.");
    return m_pendingJob;
}

void AttachmentManagerDialog::chooseAdd()
{
    const QStringList paths = QFileDialog::getOpenFileNames(
        this, tr("Choose attachment files"), Settings::lastDirectory());
    if (paths.isEmpty())
        return;
    Settings::setLastDirectory(QFileInfo(paths.front()).absolutePath());
    QString error;
    if (addFiles(paths, &error) == 0)
        QMessageBox::warning(this, tr("Cannot add attachments"), error);
}

void AttachmentManagerDialog::chooseRemove()
{
    if (selectedNames().isEmpty()) {
        QMessageBox::information(this, tr("Remove attachments"),
                                 tr("Select one or more attachments first."));
        return;
    }
    if (QMessageBox::question(
            this, tr("Remove attachments"),
            tr("Remove the selected attachments from a new PDF copy?")) !=
        QMessageBox::Yes)
        return;
    QString error;
    if (removeSelected(&error) == 0)
        QMessageBox::warning(this, tr("Cannot remove attachments"), error);
}

void AttachmentManagerDialog::chooseExtract()
{
    const QString directory = QFileDialog::getExistingDirectory(
        this, tr("Extract attachments"), m_outputDir);
    if (directory.isEmpty())
        return;
    QString error;
    if (extractSelected(directory, &error) == 0)
        QMessageBox::warning(this, tr("Cannot extract attachments"), error);
}

}  // namespace df

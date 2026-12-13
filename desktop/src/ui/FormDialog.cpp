#include "ui/FormDialog.h"

#include <QApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include "processing/HelperRuntime.h"
#include "processing/InspectionService.h"
#include "processing/JobManager.h"
#include "processing/Operation.h"

namespace df {

FormDialog::FormDialog(JobManager *jobs, const QString &source,
                       const QString &outputDir, QWidget *parent)
    : QDialog(parent), m_jobs(jobs), m_source(source), m_outputDir(outputDir)
{
    setWindowTitle(tr("PDF forms"));
    resize(780, 600);
    buildUi();
    m_watcher = new QFutureWatcher<InspectionResult>(this);
    connect(m_watcher, &QFutureWatcher<InspectionResult>::finished, this, [this] {
        const InspectionResult result = m_watcher->result();
        if (!result.ok) {
            m_summary->setText(result.error);
            return;
        }
        m_inspection = result.data;
        m_loaded = true;
        fillTable();
    });
    m_watcher->setFuture(InspectionService::inspectAsync(m_source));
    if (m_jobs) {
        connect(m_jobs, &JobManager::jobFinished, this, [this](quint64 id) {
            if (id != m_job)
                return;
            m_job = 0;
            const JobInfo info = m_jobs->job(id);
            if (info.state == JobState::Succeeded && !info.outputs.isEmpty()) {
                emit openOutputRequested(info.outputs.front());
                accept();
            } else if (info.state == JobState::Failed) {
                QMessageBox::warning(this, tr("Form operation failed"), info.message);
            }
        });
    }
}

void FormDialog::buildUi()
{
    auto *layout = new QVBoxLayout(this);
    m_summary = new QLabel(tr("Loading form fields…"), this);
    m_summary->setProperty("role", "muted");
    layout->addWidget(m_summary);
    m_table = new QTableWidget(this);
    m_table->setObjectName(QStringLiteral("FormFieldTable"));
    m_table->setColumnCount(4);
    m_table->setHorizontalHeaderLabels(
        {tr("Field"), tr("Type"), tr("Value"), tr("Constraints")});
    m_table->verticalHeader()->hide();
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    layout->addWidget(m_table, 1);
    m_details = new QLabel(this);
    m_details->setWordWrap(true);
    m_details->setProperty("role", "muted");
    layout->addWidget(m_details);
    auto *buttons = new QHBoxLayout;
    auto *fill = new QPushButton(tr("Fill and save…"), this);
    fill->setProperty("accent", true);
    auto *flatten = new QPushButton(tr("Fill and flatten…"), this);
    auto *close = new QPushButton(tr("Close"), this);
    buttons->addWidget(fill);
    buttons->addWidget(flatten);
    buttons->addStretch();
    buttons->addWidget(close);
    layout->addLayout(buttons);
    connect(fill, &QPushButton::clicked, this, [this] { chooseAndSubmit(false); });
    connect(flatten, &QPushButton::clicked, this, [this] { chooseAndSubmit(true); });
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
}

bool FormDialog::loadFields(QString *error)
{
    if (!InspectionService::available()) {
        if (error)
            *error = tr("The document helper runtime is not available.");
        return false;
    }
    const InspectionResult result = InspectionService::inspectBlocking(m_source);
    if (!result.ok) {
        if (error)
            *error = result.error;
        return false;
    }
    m_inspection = result.data;
    m_loaded = true;
    fillTable();
    return true;
}

void FormDialog::fillTable()
{
    const QJsonArray fields =
        m_inspection.value(QStringLiteral("form_fields")).toArray();
    m_table->setRowCount(fields.size());
    int editable = 0;
    for (int row = 0; row < fields.size(); ++row) {
        const QJsonObject field = fields.at(row).toObject();
        const bool readOnly = field.value(QStringLiteral("read_only")).toBool();
        if (!readOnly)
            ++editable;
        m_table->setItem(row, 0, new QTableWidgetItem(
                                     field.value(QStringLiteral("name")).toString()));
        m_table->setItem(row, 1, new QTableWidgetItem(
                                     field.value(QStringLiteral("type")).toString()));
        auto *value = new QTableWidgetItem(
            field.value(QStringLiteral("value")).toString());
        if (readOnly)
            value->setFlags(value->flags() & ~Qt::ItemIsEditable);
        const QJsonArray options =
            field.value(QStringLiteral("options")).toArray();
        if (!options.isEmpty()) {
            QStringList labels;
            for (const QJsonValue &option : options)
                labels.append(option.toString());
            value->setToolTip(tr("Options: %1").arg(labels.join(QStringLiteral(", "))));
        }
        m_table->setItem(row, 2, value);
        QStringList constraints;
        if (field.value(QStringLiteral("required")).toBool())
            constraints.append(tr("required"));
        if (readOnly)
            constraints.append(tr("read-only"));
        if (field.value(QStringLiteral("multiline")).toBool())
            constraints.append(tr("multiline"));
        if (field.contains(QStringLiteral("max_length")))
            constraints.append(tr("max %1").arg(
                field.value(QStringLiteral("max_length")).toInt()));
        if (field.value(QStringLiteral("multi_select")).toBool())
            constraints.append(tr("multi-select"));
        m_table->setItem(row, 3,
                         new QTableWidgetItem(constraints.join(QStringLiteral(", "))));
        if (readOnly)
            for (int column = 0; column < 4; ++column)
                m_table->item(row, column)->setForeground(QColor(150, 150, 150));
    }
    m_summary->setText(tr("%1 field(s); %2 editable")
                           .arg(fields.size())
                           .arg(editable));
    if (fields.isEmpty())
        m_details->setText(tr("This document has no AcroForm fields."));
}

int FormDialog::fieldCount() const
{
    return m_table ? m_table->rowCount() : 0;
}

QJsonObject FormDialog::values() const
{
    QJsonObject result;
    const QJsonArray fields =
        m_inspection.value(QStringLiteral("form_fields")).toArray();
    for (int row = 0; row < fields.size() && row < m_table->rowCount(); ++row) {
        const QJsonObject field = fields.at(row).toObject();
        if (field.value(QStringLiteral("read_only")).toBool())
            continue;
        if (field.value(QStringLiteral("type")).toString() ==
            QLatin1String("signature"))
            continue;
        const QString name = field.value(QStringLiteral("name")).toString();
        const QString value = m_table->item(row, 2)
                                  ? m_table->item(row, 2)->text()
                                  : QString();
        result.insert(name, value);
    }
    return result;
}

quint64 FormDialog::submitTo(const QString &target, bool flatten,
                             QString *error)
{
    if (!m_jobs) {
        if (error)
            *error = tr("The job manager is unavailable.");
        return 0;
    }
    if (target.isEmpty() || QFileInfo::exists(target)) {
        if (error)
            *error = target.isEmpty()
                         ? tr("Choose an output file.")
                         : tr("DocForge does not overwrite documents. Choose a new name.");
        return 0;
    }
    QJsonObject plan;
    plan.insert(QStringLiteral("input"), m_source);
    const QJsonObject values = this->values();
    if (!values.isEmpty())
        plan.insert(QStringLiteral("values"), values);
    const QFileInfo output(target);
    Operation operation;
    operation.kind = OperationKind::DocumentTool;
    operation.title = flatten ? tr("Flatten PDF form") : tr("Fill PDF form");
    DocumentToolOptions options;
    options.helper = QStringLiteral("run_web_tool.py");
    options.helperArguments = {QStringLiteral("secure.py"),
                               flatten ? QStringLiteral("flatten_forms")
                                       : QStringLiteral("fill_forms")};
    options.planJson = QString::fromUtf8(
        QJsonDocument(plan).toJson(QJsonDocument::Compact));
    options.outputName = output.fileName();
    operation.options = options;
    m_job = m_jobs->submit(operation, {m_source}, output.absolutePath(),
                           output.completeBaseName());
    if (m_job == 0 && error)
        *error = tr("Wait for the current jobs to finish.");
    return m_job;
}

void FormDialog::chooseAndSubmit(bool flatten)
{
    const QFileInfo source(m_source);
    const QString suggested = QDir(m_outputDir).filePath(
        source.completeBaseName() +
        (flatten ? QStringLiteral("-form-flat.pdf")
                 : QStringLiteral("-form-filled.pdf")));
    const QString target = QFileDialog::getSaveFileName(
        this, tr("Save form PDF"), suggested, tr("PDF documents (*.pdf)"));
    if (target.isEmpty())
        return;
    QString error;
    if (submitTo(target, flatten, &error) == 0)
        QMessageBox::warning(this, tr("Form operation failed"), error);
}

void FormDialog::storeValues()
{
}

}  // namespace df

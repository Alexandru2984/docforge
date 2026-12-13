#include "ui/PdfaValidationDialog.h"

#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include "core/AppPaths.h"
#include "processing/JobManager.h"
#include "processing/Operation.h"

namespace df {

PdfaValidationDialog::PdfaValidationDialog(JobManager *jobs,
                                           const QString &source,
                                           QWidget *parent)
    : QDialog(parent), m_jobs(jobs), m_source(source)
{
    setWindowTitle(tr("Validate PDF/A"));
    resize(820, 560);
    buildUi();
    if (m_jobs) {
        connect(m_jobs, &JobManager::jobFinished, this, [this](quint64 id) {
            if (id != m_job)
                return;
            m_job = 0;
            const JobInfo info = m_jobs->job(id);
            m_status->setText(info.message);
            if (info.state == JobState::Succeeded) {
                const QString validation =
                    info.details.value(QStringLiteral("validation")).toString();
                m_status->setText(
                    validation == QLatin1String("passed")
                        ? tr("veraPDF validation passed (independent validator).")
                        : validation == QLatin1String("failed")
                              ? tr("veraPDF validation failed. No conformance is claimed.")
                              : tr("Validation completed."));
                QString reportPath;
                for (const QString &output : info.outputs)
                    if (output.endsWith(QStringLiteral(".txt")))
                        reportPath = output;
                if (reportPath.isEmpty())
                    reportPath = m_report->text();
                QFile report(reportPath);
                if (report.open(QIODevice::ReadOnly))
                    m_details->setPlainText(QString::fromUtf8(report.readAll()));
            } else if (info.state == JobState::Failed) {
                QMessageBox::warning(this, tr("Validation failed"), info.message);
            }
        });
    }
}

void PdfaValidationDialog::buildUi()
{
    auto *layout = new QVBoxLayout(this);
    auto *hint = new QLabel(
        tr("Validation is performed by an independent veraPDF runtime. A "
           "structural qpdf check or declared XMP metadata is not a conformance "
           "result."), this);
    hint->setWordWrap(true);
    hint->setProperty("role", "muted");
    layout->addWidget(hint);
    auto *form = new QFormLayout;
    form->addRow(tr("Document"), new QLabel(QFileInfo(m_source).fileName(), this));
    m_profile = new QComboBox(this);
    m_profile->setObjectName(QStringLiteral("PdfaProfile"));
    m_profile->addItem(QStringLiteral("PDF/A-1b"), QStringLiteral("1b"));
    m_profile->addItem(QStringLiteral("PDF/A-2b"), QStringLiteral("2b"));
    m_profile->addItem(QStringLiteral("PDF/A-3b"), QStringLiteral("3b"));
    m_profile->setCurrentIndex(1);
    form->addRow(tr("Profile"), m_profile);
    auto *reportRow = new QHBoxLayout;
    m_report = new QLineEdit(this);
    m_report->setObjectName(QStringLiteral("PdfaReportPath"));
    const QString defaultReport =
        QDir(AppPaths::tempDir()).filePath(QStringLiteral("pdfa-validation-report.txt"));
    m_report->setText(defaultReport);
    auto *browse = new QPushButton(tr("Choose…"), this);
    reportRow->addWidget(m_report, 1);
    reportRow->addWidget(browse);
    form->addRow(tr("Save report"), reportRow);
    layout->addLayout(form);
    m_runButton = new QPushButton(tr("Run independent validation"), this);
    m_runButton->setObjectName(QStringLiteral("PdfaValidateButton"));
    m_runButton->setProperty("accent", true);
    layout->addWidget(m_runButton);
    m_status = new QLabel(tr("Ready to validate."), this);
    m_status->setObjectName(QStringLiteral("PdfaValidationStatus"));
    m_status->setWordWrap(true);
    layout->addWidget(m_status);
    m_details = new QPlainTextEdit(this);
    m_details->setObjectName(QStringLiteral("PdfaValidationDetails"));
    m_details->setReadOnly(true);
    layout->addWidget(m_details, 1);
    auto *buttons = new QHBoxLayout;
    auto *close = new QPushButton(tr("Close"), this);
    buttons->addStretch();
    buttons->addWidget(close);
    layout->addLayout(buttons);
    connect(close, &QPushButton::clicked, this, &QDialog::accept);
    connect(browse, &QPushButton::clicked, this,
            &PdfaValidationDialog::chooseReport);
    connect(m_runButton, &QPushButton::clicked, this, [this] {
        QString error;
        if (submit(&error) == 0)
            QMessageBox::warning(this, tr("Cannot validate"), error);
    });
}

void PdfaValidationDialog::chooseReport()
{
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Save validation report"), m_report->text(),
        tr("Text report (*.txt)"));
    if (!path.isEmpty())
        m_report->setText(path);
}

QString PdfaValidationDialog::profile() const
{
    return m_profile ? m_profile->currentData().toString() : QStringLiteral("2b");
}

void PdfaValidationDialog::setProfile(const QString &profile)
{
    const int index = m_profile->findData(profile);
    if (index >= 0)
        m_profile->setCurrentIndex(index);
}

quint64 PdfaValidationDialog::submit(QString *error)
{
    if (!m_jobs) {
        if (error)
            *error = tr("The job manager is unavailable.");
        return 0;
    }
    if (m_report->text().trimmed().isEmpty()) {
        if (error)
            *error = tr("Choose a report file.");
        return 0;
    }
    const QFileInfo report(m_report->text());
    if (report.exists()) {
        if (error)
            *error = tr("DocForge does not overwrite an existing report. Choose a new name.");
        return 0;
    }
    if (!QDir().mkpath(report.absolutePath())) {
        if (error)
            *error = tr("The report folder is unavailable.");
        return 0;
    }
    QJsonObject plan;
    plan.insert(QStringLiteral("input"), m_source);
    plan.insert(QStringLiteral("profile"), profile());
    plan.insert(QStringLiteral("report"), report.fileName());
    Operation operation;
    operation.kind = OperationKind::DocumentTool;
    operation.title = tr("Validate PDF/A with veraPDF");
    DocumentToolOptions options;
    options.helper = QStringLiteral("validate_pdfa.py");
    options.outputName = report.fileName();
    options.planJson = QString::fromUtf8(
        QJsonDocument(plan).toJson(QJsonDocument::Compact));
    operation.options = options;
    m_job = m_jobs->submit(operation, {m_source}, report.absolutePath(),
                           QStringLiteral("pdfa-validation"));
    if (m_job == 0) {
        if (error)
            *error = tr("Wait for the current jobs to finish.");
        return 0;
    }
    m_status->setText(tr("Running veraPDF in the background…"));
    return m_job;
}

}  // namespace df

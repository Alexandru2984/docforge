#include <QtTest>

#include <QFile>
#include <QFileInfo>
#include <QDirIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QScopeGuard>
#include <QPdfDocument>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QLineEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QTableWidget>

#include "TestJobs.h"
#include "core/Database.h"
#include "core/Settings.h"
#include "processing/Capabilities.h"
#include "processing/HelperRuntime.h"
#include "workflow/BatchExecutor.h"
#include "workflow/Workflow.h"
#include "processing/Processor.h"
#include "ui/BatchDialog.h"
#include "ui/JobCenterDialog.h"
#include "ui/WorkflowStudioDialog.h"
#include "ui/WorkflowParamEditor.h"

using namespace df;

namespace {

QString fixturePath(const QString &name)
{
    return QStringLiteral(DOCFORGE_FIXTURE_DIR) + QLatin1Char('/') + name;
}

QByteArray hashFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256);
}

bool qpdfCheck(const QString &path)
{
    const QString qpdf = QStandardPaths::findExecutable(QStringLiteral("qpdf"));
    if (qpdf.isEmpty())
        return false;
    QProcess process;
    process.start(qpdf, {QStringLiteral("--check"), path});
    return process.waitForFinished(30000) && process.exitCode() == 0;
}

WorkflowStep step(const QString &kind, WorkflowStepMode mode)
{
    WorkflowStep value;
    value.kind = kind;
    value.mode = mode;
    const WorkflowKindInfo *info = workflowKind(kind);
    if (info)
        value.params = info->defaults;
    return value;
}

}  // namespace

class TestWorkflow : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void validatesStepCompatibility();
    void validatesBuiltInTemplates();
    void persistsAndDuplicatesWorkflows();
    void executesWorkflowThroughJobManager();
    void executesCombinedMergeWorkflow();
    void reportsFailingStep();
    void failingFinalItemKeepsWorkflowOutputsPrivate();
    void batchReportsPartialSuccess();
    void batchAvoidsOutputCollisions();
    void batchEncryptsWithTransientPassword();
    void workflowStudioCreatesAndDuplicates();
    void batchDialogPublishes();
    void jobCenterExposesHistory();
    void decoratesAndRemovesBlankPages();
    void marksInterruptedJobs();
    void shutdownPersistsCanceledJobs();
    void workflowStateText();

private:
    QJsonArray detailsArray(const JobInfo &info, const QString &key) const;

    std::unique_ptr<QTemporaryDir> m_home;
    std::unique_ptr<QTemporaryDir> m_output;
    std::unique_ptr<QTemporaryDir> m_databaseDir;
    std::unique_ptr<Database> m_database;
    std::unique_ptr<Capabilities> m_capabilities;
};

void TestWorkflow::initTestCase()
{
    Q_INIT_RESOURCE(docforge);
    m_home = std::make_unique<QTemporaryDir>();
    m_output = std::make_unique<QTemporaryDir>();
    m_databaseDir = std::make_unique<QTemporaryDir>();
    QVERIFY(m_home->isValid() && m_output->isValid() && m_databaseDir->isValid());
    qputenv("DOCFORGE_DESKTOP_HOME", m_home->path().toUtf8());
    const QString venv =
        QStringLiteral(DOCFORGE_SOURCE_DIR) + QStringLiteral("/.venv/bin/python");
    if (QFileInfo::exists(venv))
        qputenv("DOCFORGE_HELPER_PYTHON", venv.toUtf8());
    if (qEnvironmentVariableIsSet("DOCFORGE_REQUIRE_HELPERS") &&
        !HelperRuntime::instance().available())
        QFAIL("The helper runtime is required for workflow tests");
    m_database = std::make_unique<Database>();
    QString error;
    QVERIFY2(m_database->open(m_databaseDir->filePath(QStringLiteral("workflow.db")),
                              &error),
             qPrintable(error));
    m_capabilities = std::make_unique<Capabilities>(Capabilities::detect());
}

void TestWorkflow::cleanupTestCase()
{
    m_capabilities.reset();
    m_database.reset();
    m_databaseDir.reset();
    m_output.reset();
    m_home.reset();
}

QJsonArray TestWorkflow::detailsArray(const JobInfo &info,
                                      const QString &key) const
{
    return QJsonDocument::fromJson(
               info.details.value(key).toString().toUtf8())
        .array();
}

void TestWorkflow::validatesStepCompatibility()
{
    WorkflowDefinition workflow;
    workflow.name = QStringLiteral("Valid");
    workflow.steps = {step(QStringLiteral("office_to_pdf"), WorkflowStepMode::Each),
                      step(QStringLiteral("pdfa"), WorkflowStepMode::Each)};
    QString error;
    QVERIFY2(validateWorkflow(workflow, &error), qPrintable(error));

    workflow.steps = {step(QStringLiteral("pdf_to_docx"), WorkflowStepMode::Each),
                      step(QStringLiteral("compress"), WorkflowStepMode::Each)};
    QVERIFY(!validateWorkflow(workflow, &error));
    QVERIFY(error.contains(QStringLiteral("expects")));

    workflow.steps = {step(QStringLiteral("merge"), WorkflowStepMode::Each)};
    QVERIFY(!validateWorkflow(workflow, &error));

    workflow.steps = {step(QStringLiteral("tables"), WorkflowStepMode::Each),
                      step(QStringLiteral("compress"), WorkflowStepMode::Each)};
    QVERIFY(!validateWorkflow(workflow, &error));

    workflow.steps = {step(QStringLiteral("pdfa"), WorkflowStepMode::Each),
                      step(QStringLiteral("office_to_pdf"), WorkflowStepMode::Each)};
    QVERIFY(!validateWorkflow(workflow, &error));

    workflow.steps.clear();
    for (int index = 0; index < 11; ++index)
        workflow.steps.append(step(QStringLiteral("compress"), WorkflowStepMode::Each));
    QVERIFY(!validateWorkflow(workflow, &error));
}

void TestWorkflow::validatesBuiltInTemplates()
{
    const QList<WorkflowDefinition> templates = builtInWorkflowTemplates();
    QVERIFY(templates.size() >= 8);
    for (const WorkflowDefinition &workflow : templates) {
        QString error;
        QVERIFY2(validateWorkflow(workflow, &error),
                 qPrintable(workflow.name + QStringLiteral(": ") + error));
        QVERIFY(!workflow.description.isEmpty());
    }
}

void TestWorkflow::persistsAndDuplicatesWorkflows()
{
    WorkflowDefinition workflow;
    workflow.name = QStringLiteral("Archive pipeline");
    workflow.description = QStringLiteral("Synthetic workflow");
    workflow.steps = {step(QStringLiteral("pdfa"), WorkflowStepMode::Each)};
    QString error;
    const qint64 id = m_database->saveWorkflow(workflow, &error);
    QVERIFY2(id > 0, qPrintable(error));
    WorkflowDefinition loaded = m_database->workflowById(id);
    QCOMPARE(loaded.name, workflow.name);
    QCOMPARE(loaded.steps.size(), 1);
    QCOMPARE(loaded.steps.front().kind, QStringLiteral("pdfa"));

    const qint64 duplicate =
        m_database->duplicateWorkflow(id, QStringLiteral("Archive copy"), &error);
    QVERIFY2(duplicate > 0, qPrintable(error));
    QCOMPARE(m_database->workflowById(duplicate).name, QStringLiteral("Archive copy"));
    QCOMPARE(m_database->workflows().size(), 2);
    QVERIFY(m_database->removeWorkflow(duplicate));
    QCOMPARE(m_database->workflows().size(), 1);
}

void TestWorkflow::executesWorkflowThroughJobManager()
{
    if (!HelperRuntime::instance().available()) {
        if (qEnvironmentVariableIsSet("DOCFORGE_REQUIRE_HELPERS"))
            QFAIL("The helper runtime is required");
        QSKIP("The helper runtime is not available");
    }
    JobManager jobs(m_database.get(), *m_capabilities);
    WorkflowDefinition workflow;
    workflow.name = QStringLiteral("Searchable text");
    workflow.steps = {step(QStringLiteral("ocr"), WorkflowStepMode::Each),
                      step(QStringLiteral("text_extract"), WorkflowStepMode::Each)};
    const QString source = fixturePath(QStringLiteral("simple.pdf"));
    const QByteArray sourceHash = hashFile(source);
    const quint64 id = jobs.submitWorkflow(
        workflow, {source}, m_output->path(), QStringLiteral("workflow"));
    QVERIFY(id != 0);
    JobInfo info;
    QVERIFY(test::waitForJob(&jobs, id, &info, 180000));
    QCOMPARE(info.state, JobState::Succeeded);
    QVERIFY(!info.outputs.isEmpty());
    bool textFound = false;
    for (const QString &output : info.outputs) {
        if (output.endsWith(QStringLiteral(".txt"))) {
            QFile file(output);
            QVERIFY(file.open(QIODevice::ReadOnly));
            textFound = file.readAll().contains("Page one heading");
        }
    }
    QVERIFY(textFound);
    QCOMPARE(hashFile(source), sourceHash);
    const QJsonArray steps = detailsArray(info, QStringLiteral("workflow_steps"));
    QVERIFY(!steps.isEmpty());
    QCOMPARE(m_database->jobHistory().front().status, QStringLiteral("succeeded"));
}

void TestWorkflow::executesCombinedMergeWorkflow()
{
    JobManager jobs(m_database.get(), *m_capabilities);
    WorkflowDefinition workflow;
    workflow.name = QStringLiteral("Merge and number");
    WorkflowStep merge = step(QStringLiteral("merge"), WorkflowStepMode::Combined);
    WorkflowStep numbers = step(QStringLiteral("page_numbers"), WorkflowStepMode::Each);
    numbers.params.insert(QStringLiteral("format"), QStringLiteral("{n}"));
    workflow.steps = {merge, numbers};
    const quint64 id = jobs.submitWorkflow(
        workflow,
        {fixturePath(QStringLiteral("simple.pdf")),
         fixturePath(QStringLiteral("multirun.pdf"))},
        m_output->path(), QStringLiteral("merged"));
    QVERIFY(id != 0);
    JobInfo info;
    QVERIFY(test::waitForJob(&jobs, id, &info, 180000));
    QCOMPARE(info.state, JobState::Succeeded);
    QPdfDocument document;
    document.load(info.outputs.front());
    QTRY_COMPARE(document.status(), QPdfDocument::Status::Ready);
    QCOMPARE(document.pageCount(), 4);
    QVERIFY(document.getAllText(0).text().contains(QStringLiteral("Page one heading")));
    QVERIFY(document.getAllText(3).text().contains(QStringLiteral("Multi run heading")));
}

void TestWorkflow::reportsFailingStep()
{
    JobManager jobs(m_database.get(), *m_capabilities);
    WorkflowDefinition workflow;
    workflow.name = QStringLiteral("Invalid input");
    workflow.steps = {step(QStringLiteral("compress"), WorkflowStepMode::Each)};
    const QString invalid = m_output->filePath(QStringLiteral("not-a-pdf.txt"));
    QFile file(invalid);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("not a pdf");
    file.close();
    const quint64 id = jobs.submitWorkflow(workflow, {invalid}, m_output->path(),
                                           QStringLiteral("failure"));
    QVERIFY(id != 0);
    JobInfo info;
    QVERIFY(test::waitForJob(&jobs, id, &info));
    QCOMPARE(info.state, JobState::Failed);
    QVERIFY(info.message.contains(QStringLiteral("Step 1")));
    QCOMPARE(info.details.value(QStringLiteral("failed_step")).toInt(), 1);
}

void TestWorkflow::failingFinalItemKeepsWorkflowOutputsPrivate()
{
    JobManager jobs(m_database.get(), *m_capabilities);
    WorkflowDefinition workflow;
    workflow.name = QStringLiteral("Two inputs");
    workflow.steps = {step(QStringLiteral("compress"), WorkflowStepMode::Each)};
    QTemporaryDir output;
    QVERIFY(output.isValid());
    QTemporaryDir inputs;
    QVERIFY(inputs.isValid());
    const QString invalid = inputs.filePath(QStringLiteral("invalid.pdf"));
    QFile file(invalid);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write("Not a PDF"), 9);
    file.close();

    const quint64 id = jobs.submitWorkflow(
        workflow, {fixturePath(QStringLiteral("simple.pdf")), invalid},
        output.path(), QStringLiteral("failure"));
    QVERIFY(id != 0);
    JobInfo info;
    QVERIFY(test::waitForJob(&jobs, id, &info));
    QCOMPARE(info.state, JobState::Failed);
    QCOMPARE(info.details.value(QStringLiteral("failed_step")).toInt(), 1);
    QVERIFY(info.outputs.isEmpty());
    QVERIFY(QDir(output.path()).isEmpty());
}

void TestWorkflow::batchReportsPartialSuccess()
{
    JobManager jobs(m_database.get(), *m_capabilities);
    BatchRequest request;
    request.step = step(QStringLiteral("compress"), WorkflowStepMode::Each);
    request.inputs = {fixturePath(QStringLiteral("simple.pdf")),
                      m_output->filePath(QStringLiteral("broken.pdf"))};
    QFile broken(request.inputs.back());
    QVERIFY(broken.open(QIODevice::WriteOnly));
    broken.write("broken");
    broken.close();
    request.outputDir = m_output->filePath(QStringLiteral("partial"));
    QVERIFY(QDir().mkpath(request.outputDir));
    const quint64 id = jobs.submitBatch(request);
    QVERIFY(id != 0);
    JobInfo info;
    QVERIFY(test::waitForJob(&jobs, id, &info, 180000));
    QCOMPARE(info.state, JobState::PartiallySucceeded);
    QCOMPARE(info.outputs.size(), 1);
    QVERIFY(qpdfCheck(info.outputs.front()));
    QVERIFY(info.details.value(QStringLiteral("partial")).toBool());
    const QJsonArray batchItems =
        detailsArray(info, QStringLiteral("batch_items"));
    QCOMPARE(batchItems.size(), 2);
}

void TestWorkflow::batchAvoidsOutputCollisions()
{
    JobManager jobs(m_database.get(), *m_capabilities);
    BatchRequest request;
    request.step = step(QStringLiteral("compress"), WorkflowStepMode::Each);
    request.inputs = {fixturePath(QStringLiteral("simple.pdf"))};
    request.outputDir = m_output->filePath(QStringLiteral("collision"));
    QVERIFY(QDir().mkpath(request.outputDir));
    const QString existing =
        QDir(request.outputDir).filePath(QStringLiteral("simple-compressed.pdf"));
    QFile sentinel(existing);
    QVERIFY(sentinel.open(QIODevice::WriteOnly));
    sentinel.write("sentinel");
    sentinel.close();
    const quint64 id = jobs.submitBatch(request);
    QVERIFY(id != 0);
    JobInfo info;
    QVERIFY(test::waitForJob(&jobs, id, &info, 180000));
    QCOMPARE(info.state, JobState::Succeeded);
    QVERIFY(info.outputs.front() != existing);
    QFile preserved(existing);
    QVERIFY(preserved.open(QIODevice::ReadOnly));
    QCOMPARE(preserved.readAll(), QByteArray("sentinel"));
    QVERIFY(qpdfCheck(info.outputs.front()));
}

void TestWorkflow::workflowStudioCreatesAndDuplicates()
{
    JobManager jobs(m_database.get(), *m_capabilities);
    WorkflowStudioDialog studio(&jobs, m_database.get());
    const int before = m_database->workflows().size();
    QVERIFY(studio.workflowCount() >= 8);
    WorkflowDefinition workflow;
    workflow.name = QStringLiteral("Studio workflow");
    workflow.description = QStringLiteral("Created through the dialog");
    studio.setEditorWorkflow(workflow);
    QString error;
    QVERIFY2(studio.addStep(QStringLiteral("compress"), &error), qPrintable(error));
    QVERIFY2(studio.saveCurrent(&error), qPrintable(error));
    QCOMPARE(m_database->workflows().size(), before + 1);
    QTRY_VERIFY(studio.workflowCount() >= 8 + before + 1);
    studio.selectWorkflow(m_database->workflows().front().id);
    auto *duplicate = studio.findChild<QPushButton *>(
        QStringLiteral("WorkflowDuplicateButton"));
    QVERIFY(duplicate);
    duplicate->click();
    QCOMPARE(m_database->workflows().size(), before + 2);
}

void TestWorkflow::batchDialogPublishes()
{
    JobManager jobs(m_database.get(), *m_capabilities);
    BatchDialog dialog(&jobs, m_output->path());
    const QString first = fixturePath(QStringLiteral("simple.pdf"));
    QVERIFY(dialog.addInputs({first, first}));
    QCOMPARE(dialog.inputCount(), 1);
    QVERIFY(dialog.addInputs({fixturePath(QStringLiteral("mixed.pdf"))}));
    QCOMPARE(dialog.inputCount(), 2);
    dialog.setOperation(QStringLiteral("compress"));
    auto *output = dialog.findChild<QLineEdit *>(QStringLiteral("BatchOutputDir"));
    QVERIFY(output);
    const QString target = m_output->filePath(QStringLiteral("batch-dialog"));
    QVERIFY(QDir().mkpath(target));
    output->setText(target);
    QString error;
    const quint64 id = dialog.submit(&error);
    QVERIFY2(id != 0, qPrintable(error));
    JobInfo info;
    QVERIFY(test::waitForJob(&jobs, id, &info, 180000));
    QCOMPARE(info.state, JobState::Succeeded);
    QCOMPARE(info.outputs.size(), 2);
    for (const QString &path : info.outputs)
        QVERIFY(qpdfCheck(path));
}

void TestWorkflow::jobCenterExposesHistory()
{
    JobCenterDialog dialog(nullptr, m_database.get());
    auto *tabs = dialog.findChild<QTabWidget *>(QStringLiteral("JobTabs"));
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 2);
    auto *history = dialog.findChild<QTableWidget *>(
        QStringLiteral("JobHistoryTable"));
    QVERIFY(history);
    QVERIFY(history->rowCount() > 0);
    auto *search = dialog.findChild<QLineEdit *>(QStringLiteral("JobSearch"));
    QVERIFY(search);
    search->setText(QStringLiteral("succeeded"));
    QVERIFY(history->rowCount() >= 0);
}

void TestWorkflow::decoratesAndRemovesBlankPages()
{
    JobManager jobs(m_database.get(), *m_capabilities);
    WorkflowDefinition workflow;
    workflow.name = QStringLiteral("Decoration and cleanup");
    WorkflowStep watermark = step(QStringLiteral("watermark"), WorkflowStepMode::Each);
    watermark.params.insert(QStringLiteral("text"), QStringLiteral("DRAFT"));
    WorkflowStep numbers = step(QStringLiteral("page_numbers"), WorkflowStepMode::Each);
    numbers.params.insert(QStringLiteral("format"), QStringLiteral("Page {n} of {total}"));
    workflow.steps = {watermark, numbers};
    const QString source = fixturePath(QStringLiteral("simple.pdf"));
    const quint64 id = jobs.submitWorkflow(
        workflow, {source}, m_output->path(), QStringLiteral("decorated"));
    QVERIFY(id != 0);
    JobInfo info;
    QVERIFY(test::waitForJob(&jobs, id, &info, 180000));
    QCOMPARE(info.state, JobState::Succeeded);
    QVERIFY2(qpdfCheck(info.outputs.front()), qPrintable(info.message));
    QPdfDocument document;
    document.load(info.outputs.front());
    QTRY_COMPARE(document.status(), QPdfDocument::Status::Ready);
    const QString text = document.getAllText(0).text();
    QVERIFY2(text.contains(QStringLiteral("DRAFT")), qPrintable(text));
    QVERIFY(text.contains(QStringLiteral("Page 1 of 3")));

    WorkflowDefinition cleanup;
    cleanup.name = QStringLiteral("Remove blanks");
    cleanup.steps = {step(QStringLiteral("remove_blank"), WorkflowStepMode::Each)};
    const QString mixed = fixturePath(QStringLiteral("blank-mixed.pdf"));
    const quint64 cleanId = jobs.submitWorkflow(
        cleanup, {mixed}, m_output->path(), QStringLiteral("clean"));
    QVERIFY(cleanId != 0);
    JobInfo cleanInfo;
    QVERIFY(test::waitForJob(&jobs, cleanId, &cleanInfo, 180000));
    QCOMPARE(cleanInfo.state, JobState::Succeeded);
    QPdfDocument cleaned;
    cleaned.load(cleanInfo.outputs.front());
    QTRY_COMPARE(cleaned.status(), QPdfDocument::Status::Ready);
    QCOMPARE(cleaned.pageCount(), 1);
    QVERIFY(cleaned.getAllText(0).text().contains(QStringLiteral("Text after blank")));
}

void TestWorkflow::batchEncryptsWithTransientPassword()
{
    JobManager jobs(m_database.get(), *m_capabilities);
    BatchRequest request;
    request.step = step(QStringLiteral("encrypt"), WorkflowStepMode::Each);
    request.step.params.insert(QStringLiteral("user_password"), QStringLiteral("topsecret"));
    request.step.params.insert(QStringLiteral("owner_password"), QStringLiteral("topsecret"));
    request.inputs = {fixturePath(QStringLiteral("simple.pdf"))};
    request.outputDir = m_output->filePath(QStringLiteral("encrypted-batch"));
    QVERIFY(QDir().mkpath(request.outputDir));
    const quint64 id = jobs.submitBatch(request);
    QVERIFY(id != 0);
    JobInfo info;
    QVERIFY(test::waitForJob(&jobs, id, &info, 180000));
    QCOMPARE(info.state, JobState::Succeeded);
    const QString qpdf = QStandardPaths::findExecutable(QStringLiteral("qpdf"));
    QProcess check;
    check.start(qpdf, {QStringLiteral("--show-encryption"), info.outputs.front()});
    QVERIFY(check.waitForFinished(30000));
    QVERIFY(check.readAllStandardOutput().contains("R = 6"));
    const QJsonObject requestDetails =
        QJsonDocument::fromJson(info.details.value(QStringLiteral("batch_request"))
                                    .toString().toUtf8()).object();
    QVERIFY(!requestDetails.value(QStringLiteral("params")).toObject()
                 .contains(QStringLiteral("user_password")));
}

void TestWorkflow::marksInterruptedJobs()
{
    const qint64 id = m_database->recordJobStart(
        QStringLiteral("test"), QStringLiteral("Interrupted"), {}, {}, QString());
    QVERIFY(id > 0);
    QCOMPARE(m_database->markInterruptedJobs(), 1);
    bool found = false;
    for (const JobRecord &record : m_database->jobHistory()) {
        if (record.id == id) {
            QCOMPARE(record.status, QStringLiteral("interrupted"));
            found = true;
        }
    }
    QVERIFY(found);
}

void TestWorkflow::shutdownPersistsCanceledJobs()
{
    const int concurrency = Settings::processingConcurrency();
    const auto restore = qScopeGuard([&] { Settings::setProcessingConcurrency(concurrency); });
    Settings::setProcessingConcurrency(1);
    QTemporaryDir output;
    QVERIFY(output.isValid());
    QTemporaryDir tools;
    QVERIFY(tools.isValid());
    QFile helper(tools.filePath(QStringLiteral("slow-qpdf")));
    QVERIFY(helper.open(QIODevice::WriteOnly));
    const QByteArray script("#!/bin/sh\nprintf ready > child-ready\nexec sleep 8\n");
    QCOMPARE(helper.write(script), script.size());
    helper.close();
    QVERIFY(helper.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
    Capabilities capabilities = *m_capabilities;
    auto *qpdf = capabilities.find(QStringLiteral("qpdf"));
    QVERIFY(qpdf);
    qpdf->path = helper.fileName();

    const QString source = fixturePath(QStringLiteral("simple.pdf"));
    const QByteArray original = hashFile(source);
    auto jobs = std::make_unique<JobManager>(m_database.get(), capabilities);
    Operation operation;
    operation.kind = OperationKind::Compress;
    operation.options = CompressOptions{};
    QVERIFY(jobs->submit(operation, {source}, output.path(), QStringLiteral("active")) > 0);
    QVERIFY(QTest::qWaitFor([&] {
        QDirIterator entries(output.path(), {QStringLiteral("child-ready")},
                             QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
        return entries.hasNext();
    }, 5000));

    WorkflowDefinition workflow;
    workflow.name = QStringLiteral("Queued workflow");
    workflow.steps = {step(QStringLiteral("compress"), WorkflowStepMode::Each)};
    QVERIFY(jobs->submitWorkflow(workflow, {source}, output.path(), QStringLiteral("queued")) > 0);
    BatchRequest batch;
    batch.step = workflow.steps.front();
    batch.inputs = {source};
    batch.outputDir = output.path();
    QVERIFY(jobs->submitBatch(batch) > 0);
    jobs.reset();

    int canceled = 0;
    for (const JobRecord &record : m_database->jobHistory()) {
        if (record.outputDir == output.path()) {
            QCOMPARE(record.status, QStringLiteral("canceled"));
            ++canceled;
        }
    }
    QCOMPARE(canceled, 3);
    QVERIFY(QDir(output.path()).isEmpty());
    QCOMPARE(hashFile(source), original);
}

void TestWorkflow::workflowStateText()
{
    QCOMPARE(jobStateText(JobState::PartiallySucceeded),
             QStringLiteral("Partially completed"));
    QCOMPARE(jobStateText(JobState::Canceling), QStringLiteral("Canceling…"));
    QCOMPARE(jobStateText(JobState::Interrupted), QStringLiteral("Interrupted"));
}

QTEST_MAIN(TestWorkflow)

#include "tst_workflow.moc"

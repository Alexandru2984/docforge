#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QDirIterator>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <QSysInfo>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QTimer>
#include <QtTest>

#include <cstdio>

#ifdef Q_OS_LINUX
#include <sys/resource.h>
#endif

#include "app/Application.h"
#include "core/AppPaths.h"
#include "core/Database.h"
#include "flow/FlowDocument.h"
#include "pdf/PdfTab.h"
#include "pdf/PdfView.h"
#include "pdf/ThumbnailList.h"
#include "processing/Capabilities.h"
#include "processing/JobManager.h"
#include "ui/MainWindow.h"
#include "workflow/BatchExecutor.h"
#include "workflow/Workflow.h"

using namespace df;

namespace {

QString fixture(const QString &name)
{
    return QStringLiteral(DOCFORGE_FIXTURE_DIR) + QLatin1Char('/') + name;
}

void metric(const QString &name, double value, const QString &unit)
{
    std::printf("METRIC\t%s\t%.3f\t%s\n", qPrintable(name), value, qPrintable(unit));
    std::fflush(stdout);
}

qint64 processMemoryKb(const QByteArray &field)
{
    QFile file(QStringLiteral("/proc/self/status"));
    if (!file.open(QIODevice::ReadOnly))
        return -1;
    for (const QByteArray &line : file.readAll().split('\n'))
        if (line.startsWith(field)) {
            const QList<QByteArray> parts = line.simplified().split(' ');
            if (parts.size() >= 2)
                return parts.at(1).toLongLong();
        }
    return -1;
}

qint64 directoryBytes(const QString &path)
{
    qint64 total = 0;
    QDirIterator iterator(path, QDir::Files | QDir::NoDotAndDotDot | QDir::Hidden,
                          QDirIterator::Subdirectories);
    while (iterator.hasNext()) {
        iterator.next();
        total += iterator.fileInfo().size();
    }
    return total;
}

bool waitForDocument(PdfTab *tab, int timeoutMs = 30000)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        if (tab->document() && tab->document()->status() == QPdfDocument::Status::Ready)
            return true;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(5);
    }
    return false;
}

bool waitForJob(JobManager *jobs, quint64 id, JobInfo *info = nullptr,
                int timeoutMs = 180000)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        const JobInfo current = jobs->job(id);
        if (current.state == JobState::Succeeded ||
            current.state == JobState::PartiallySucceeded ||
            current.state == JobState::Failed || current.state == JobState::Canceled ||
            current.state == JobState::Interrupted) {
            if (info)
                *info = current;
            return true;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(10);
    }
    return false;
}

}  // namespace

int main(int argc, char **argv)
{
    QTemporaryDir home;
    QTemporaryDir output;
    if (!home.isValid() || !output.isValid())
        return 2;
    qputenv("DOCFORGE_DESKTOP_HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", home.filePath(QStringLiteral("config")).toUtf8());
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("DocForge"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("docforge.local"));
    QCoreApplication::setApplicationName(QStringLiteral("DocForge Desktop Benchmark"));

    QElapsedTimer timer;
    timer.start();
    Application application(app);
    QString error;
    if (!application.initialize(&error)) {
        std::fprintf(stderr, "application initialization failed: %s\n",
                     qPrintable(error));
        return 1;
    }
    MainWindow window(application);
    window.resize(1280, 900);
    window.show();
    QCoreApplication::processEvents();
    metric(QStringLiteral("initialize_and_show_window"), timer.elapsed(), QStringLiteral("ms"));

    const QString small = fixture(QStringLiteral("simple.pdf"));
    const QString large = home.filePath(QStringLiteral("large.pdf"));
    const QString images = home.filePath(QStringLiteral("images.pdf"));
    const QString python =
        QStringLiteral(DOCFORGE_SOURCE_DIR) + QStringLiteral("/.venv/bin/python");
    const auto generate = [&python](const QString &path, QStringList arguments) {
        QProcess generator;
        arguments.prepend(path);
        arguments.prepend(QStringLiteral(DOCFORGE_SOURCE_DIR "/tests/fixtures/generate_large.py"));
        generator.start(python, arguments);
        return generator.waitForFinished(120000) && generator.exitCode() == 0 &&
               QFileInfo(path).size() > 0;
    };
    if (!generate(large, {QStringLiteral("200")}) ||
        !generate(images, {QStringLiteral("8"), QStringLiteral("--images")}))
        return 1;
    metric(QStringLiteral("small_fixture_bytes"), QFileInfo(small).size(), QStringLiteral("bytes"));
    metric(QStringLiteral("large_fixture_bytes"), QFileInfo(large).size(),
           QStringLiteral("bytes"));
    metric(QStringLiteral("image_fixture_bytes"), QFileInfo(images).size(),
           QStringLiteral("bytes"));

    const qint64 rssBefore = processMemoryKb("VmRSS:");
    PdfTab tab;
    tab.resize(1000, 900);
    tab.show();
    timer.restart();
    if (!tab.openFile(small, &error)) {
        std::fprintf(stderr, "open small failed: %s\n", qPrintable(error));
        return 1;
    }
    if (!waitForDocument(&tab))
        return 1;
    metric(QStringLiteral("open_small"), timer.elapsed(), QStringLiteral("ms"));
    if (!QTest::qWaitFor([&] { return tab.view()->hasPageImage(0); }, 10000))
        return 1;
    metric(QStringLiteral("open_and_render_first_small_page"), timer.elapsed(), QStringLiteral("ms"));

    timer.restart();
    tab.setThumbnailsVisible(true);
    auto *thumbnails = tab.findChild<ThumbnailList *>();
    if (!thumbnails || !QTest::qWaitFor([&] {
            const auto *model = thumbnails->model();
            return !model->data(model->index(0, 0), Qt::DecorationRole).value<QPixmap>().isNull();
        }, 10000))
        return 1;
    metric(QStringLiteral("thumbnails_small"), timer.elapsed(), QStringLiteral("ms"));

    timer.restart();
    tab.search(QStringLiteral("synthetic"));
    if (!QTest::qWaitFor([&] { return tab.searchCount() > 0; }, 10000))
        return 1;
    metric(QStringLiteral("search_small"), timer.elapsed(), QStringLiteral("ms"));

    timer.restart();
    tab.closeDocument();
    for (int iteration = 0; iteration < 10; ++iteration) {
        if (!tab.openFile(small) || !waitForDocument(&tab))
            return 1;
        tab.closeDocument();
    }
    metric(QStringLiteral("open_close_10_small"), timer.elapsed(), QStringLiteral("ms"));

    timer.restart();
    if (!tab.openFile(large, &error)) {
        std::fprintf(stderr, "open large failed: %s\n", qPrintable(error));
        return 1;
    }
    if (!waitForDocument(&tab))
        return 1;
    metric(QStringLiteral("open_large_200_pages"), timer.elapsed(), QStringLiteral("ms"));
    if (!QTest::qWaitFor([&] { return tab.view()->hasPageImage(0); }, 10000))
        return 1;
    metric(QStringLiteral("open_and_render_first_large_page"), timer.elapsed(), QStringLiteral("ms"));
    tab.closeDocument();

    timer.restart();
    if (!tab.openFile(images) || !waitForDocument(&tab) ||
        !QTest::qWaitFor([&] { return tab.view()->hasPageImage(0); }, 10000))
        return 1;
    metric(QStringLiteral("open_and_render_first_image_page"), timer.elapsed(), QStringLiteral("ms"));
    if (!QTest::qWaitFor([&] {
            const auto *model = thumbnails->model();
            return !model->data(model->index(0, 0), Qt::DecorationRole).value<QPixmap>().isNull();
        }, 10000))
        return 1;
    metric(QStringLiteral("open_and_render_image_thumbnail"), timer.elapsed(), QStringLiteral("ms"));
    tab.closeDocument();

    timer.restart();
    if (!tab.openFile(small) || !waitForDocument(&tab))
        return 1;
    tab.setEditorActive(true);
    for (int index = 0; index < 100; ++index)
        tab.editor()->addText(0, QRectF(50 + (index % 10) * 30,
                                        100 + (index / 10) * 30, 100, 24),
                              QStringLiteral("Perf"));
    metric(QStringLiteral("overlay_add_100_objects"), timer.elapsed(), QStringLiteral("ms"));
    tab.closeDocument();

    timer.restart();
    QTextDocument flow;
    QString flowHtml;
    for (int index = 0; index < 300; ++index)
        flowHtml += QStringLiteral("<p>Paragraph %1 with representative document text.</p>").arg(index);
    flow.setHtml(flowHtml);
    FlowSettings settings;
    const int flowPages = FlowDocument::pageCount(flow, settings);
    const QString flowPath = output.filePath(QStringLiteral("flow.pdf"));
    if (!FlowDocument::exportPdf(flow, settings, flowPath, &error))
        return 1;
    metric(QStringLiteral("flow_300_paragraphs"), timer.elapsed(), QStringLiteral("ms"));
    metric(QStringLiteral("flow_pages"), flowPages, QStringLiteral("pages"));

    JobManager jobs(application.database(), Capabilities::detect());
    qint64 stagePeak = 0;
    QTimer sampleStage;
    QObject::connect(&sampleStage, &QTimer::timeout, &window, [&] {
        qint64 bytes = 0;
        const QStringList folders{QStringLiteral("jobs"), QStringLiteral("workflows"),
                                  QStringLiteral("batch")};
        for (const QString &folder : folders) {
            const QDir directory(output.filePath(folder));
            const QStringList staging = directory.entryList(
                {QStringLiteral(".docforge-*")}, QDir::Dirs | QDir::Hidden);
            for (const QString &path : staging)
                bytes += directoryBytes(directory.filePath(path));
        }
        stagePeak = std::max(stagePeak, bytes);
    });
    sampleStage.start(10);
    timer.restart();
    const quint64 jobId = jobs.submit([]{ Operation operation;
        operation.kind = OperationKind::Compress;
        CompressOptions options;
        operation.options = options;
        return operation; }(), {small}, output.filePath(QStringLiteral("jobs")),
        QStringLiteral("compress"));
    JobInfo jobInfo;
    if (jobId == 0 || !waitForJob(&jobs, jobId, &jobInfo) || jobInfo.state != JobState::Succeeded)
        return 1;
    metric(QStringLiteral("job_compress_small"),
           jobInfo.durationMs > 0 ? jobInfo.durationMs : timer.elapsed(),
           QStringLiteral("ms"));

    WorkflowDefinition workflow;
    workflow.name = QStringLiteral("Benchmark workflow");
    WorkflowStep step;
    step.kind = QStringLiteral("compress");
    step.mode = WorkflowStepMode::Each;
    step.params = workflowKind(QStringLiteral("compress"))->defaults;
    workflow.steps = {step};
    timer.restart();
    const quint64 workflowId = jobs.submitWorkflow(
        workflow, {small, small, small}, output.filePath(QStringLiteral("workflows")),
        QStringLiteral("workflow"));
    JobInfo workflowInfo;
    if (workflowId == 0 || !waitForJob(&jobs, workflowId, &workflowInfo) ||
        workflowInfo.state != JobState::Succeeded || workflowInfo.outputs.size() != 3)
        return 1;
    metric(QStringLiteral("workflow_3_documents"), timer.elapsed(), QStringLiteral("ms"));

    BatchRequest batch;
    batch.step = step;
    batch.inputs = {small, small, small, small, small};
    batch.outputDir = output.filePath(QStringLiteral("batch"));
    timer.restart();
    const quint64 batchId = jobs.submitBatch(batch);
    JobInfo batchInfo;
    if (batchId == 0 || !waitForJob(&jobs, batchId, &batchInfo) ||
        batchInfo.state != JobState::Succeeded || batchInfo.outputs.size() != 5)
        return 1;
    metric(QStringLiteral("batch_5_documents"), timer.elapsed(), QStringLiteral("ms"));

    sampleStage.stop();
    const qint64 rssAfter = processMemoryKb("VmRSS:");
    if (rssBefore > 0 && rssAfter > 0)
        metric(QStringLiteral("rss_growth"), rssAfter - rssBefore, QStringLiteral("KiB"));
    const qint64 peakRss = processMemoryKb("VmHWM:");
    if (peakRss > 0)
        metric(QStringLiteral("peak_rss"), peakRss, QStringLiteral("KiB"));
#ifdef Q_OS_LINUX
    rusage children{};
    if (::getrusage(RUSAGE_CHILDREN, &children) == 0)
        metric(QStringLiteral("peak_child_rss"), children.ru_maxrss, QStringLiteral("KiB"));
#endif
    metric(QStringLiteral("sampled_peak_staging_bytes"), stagePeak, QStringLiteral("bytes"));
    metric(QStringLiteral("output_bytes"), directoryBytes(output.path()),
           QStringLiteral("bytes"));
    std::printf("ENVIRONMENT\tQt %s\t%s\n", qVersion(),
                qPrintable(QSysInfo::prettyProductName()));
    return 0;
}

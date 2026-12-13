#include <QtTest>

#include <QColor>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextStream>
#include <QtConcurrent>

#include <barrier>

#include <qpdf/QPDF.hh>
#include <qpdf/QPDFObjectHandle.hh>
#include <qpdf/QPDFPageDocumentHelper.hh>

#include "processing/Capabilities.h"
#include "processing/Operation.h"
#include "processing/Processor.h"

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
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(&file);
    return hash.result();
}

int pdfPageCount(const QString &path)
{
    try {
        QPDF pdf;
        pdf.processFile(QFile::encodeName(path).constData());
        QPDFPageDocumentHelper helper(pdf);
        return int(helper.getAllPages().size());
    } catch (const std::exception &) {
        return -1;
    }
}

QString pdfInfoValue(const QString &path, const QString &key)
{
    try {
        QPDF pdf;
        pdf.processFile(QFile::encodeName(path).constData());
        QPDFObjectHandle info =
            pdf.getTrailer().getKey(std::string("/Info"));
        if (!info.isDictionary())
            return {};
        QPDFObjectHandle value = info.getKey(key.toStdString());
        return value.isString() ? QString::fromStdString(value.getStringValue()) : QString();
    } catch (const std::exception &) {
        return {};
    }
}

int pdfRotation(const QString &path, int pageIndex = 0)
{
    try {
        QPDF pdf;
        pdf.processFile(QFile::encodeName(path).constData());
        QPDFPageDocumentHelper helper(pdf);
        auto pages = helper.getAllPages();
        if (pageIndex < 0 || pageIndex >= int(pages.size()))
            return -1;
        QPDFObjectHandle rotation =
            pages.at(size_t(pageIndex)).getAttribute("/Rotate", true);
        return rotation.isInteger() ? rotation.getIntValue() : 0;
    } catch (const std::exception &) {
        return -1;
    }
}

bool qpdfCheck(const QString &path)
{
    const QString qpdf = QStandardPaths::findExecutable(QStringLiteral("qpdf"));
    if (qpdf.isEmpty())
        return false;
    QProcess process;
    process.start(qpdf, {QStringLiteral("--check"), path});
    if (!process.waitForFinished(30000))
        return false;
    return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}

QString pdfText(const QString &path, int firstPage = 0, int lastPage = 0)
{
    const QString pdftotext =
        QStandardPaths::findExecutable(QStringLiteral("pdftotext"));
    if (pdftotext.isEmpty())
        return {};
    QStringList arguments{QStringLiteral("-layout")};
    if (firstPage > 0)
        arguments << QStringLiteral("-f") << QString::number(firstPage);
    if (lastPage > 0)
        arguments << QStringLiteral("-l") << QString::number(lastPage);
    arguments << path << QStringLiteral("-");
    QProcess process;
    process.start(pdftotext, arguments);
    if (!process.waitForFinished(30000))
        return {};
    return QString::fromUtf8(process.readAllStandardOutput());
}

}  // namespace

class TestProcessing : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();

    void mergesDocuments();
    void splitsEachPage();
    void splitsChunks();
    void extractsAndRemovesPages();
    void reordersPages();
    void rotatesPages();
    void reversesAndSplitsOddEven();
    void insertsBlankPages();
    void compressesPdf();
    void extractsText();
    void rendersPagesToImages();
    void convertsImagesToPdf();
    void editsAndStripsMetadata();
    void repairsAndLinearizes();
    void avoidsOverwritingOnNameCollision();
    void publishesConcurrentOutputsWithDistinctNames();
    void failedExactPublicationLeavesStagingIntact();
    void rejectsEncryptedDocuments();
    void honorsCancellation();
    void rejectsInvalidPageSpecification();

private:
    QString outputDir(const QString &name) const;
    OperationResult run(const Operation &operation, const QStringList &inputs,
                        const QString &directory, const QString &base,
                        const RunCallbacks &callbacks = {}) const;

    std::unique_ptr<Capabilities> m_capabilities;
    std::unique_ptr<Processor> m_processor;
    std::unique_ptr<QTemporaryDir> m_temp;
    QHash<QString, QByteArray> m_hashes;
    QStringList m_fixtures;
};

void TestProcessing::initTestCase()
{
    m_capabilities = std::make_unique<Capabilities>(Capabilities::detect());
    if (!m_capabilities->available(QStringLiteral("qpdf")))
        QSKIP("qpdf is required for processing tests");
    m_processor = std::make_unique<Processor>(*m_capabilities);
    m_temp = std::make_unique<QTemporaryDir>();
    QVERIFY(m_temp->isValid());

    m_fixtures = {
        QStringLiteral("simple.pdf"),       QStringLiteral("mixed.pdf"),
        QStringLiteral("rotated.pdf"),      QStringLiteral("cropped.pdf"),
        QStringLiteral("two-source-a.pdf"), QStringLiteral("two-source-b.pdf"),
    };
    for (const QString &name : m_fixtures) {
        const QString path = fixturePath(name);
        QVERIFY2(QFileInfo::exists(path), qPrintable(path));
        QVERIFY2(qpdfCheck(path), qPrintable(path));
        m_hashes.insert(name, hashFile(path));
    }
    QVERIFY(!m_hashes.value(QStringLiteral("simple.pdf")).isEmpty());
}

void TestProcessing::cleanupTestCase()
{
    for (const QString &name : m_fixtures) {
        QCOMPARE(hashFile(fixturePath(name)), m_hashes.value(name));
    }
}

QString TestProcessing::outputDir(const QString &name) const
{
    const QString directory = m_temp->filePath(name);
    QDir().mkpath(directory);
    return directory;
}

OperationResult TestProcessing::run(const Operation &operation,
                                    const QStringList &inputs,
                                    const QString &directory, const QString &base,
                                    const RunCallbacks &callbacks) const
{
    return m_processor->run(operation, inputs, directory, base, callbacks);
}

void TestProcessing::mergesDocuments()
{
    Operation operation;
    operation.kind = OperationKind::Merge;
    MergeOptions options;
    options.outputName = QStringLiteral("merged.pdf");
    operation.options = options;
    const OperationResult result =
        run(operation,
            {fixturePath(QStringLiteral("two-source-a.pdf")),
             fixturePath(QStringLiteral("two-source-b.pdf"))},
            outputDir(QStringLiteral("merge")), QStringLiteral("combined"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QCOMPARE(result.outputs.size(), 1);
    QCOMPARE(QFileInfo(result.outputs.front()).fileName(), QStringLiteral("merged.pdf"));
    QCOMPARE(pdfPageCount(result.outputs.front()), 5);
    QVERIFY(qpdfCheck(result.outputs.front()));
}

void TestProcessing::splitsEachPage()
{
    Operation operation;
    operation.kind = OperationKind::Split;
    SplitOptions options;
    options.mode = SplitMode::EachPage;
    operation.options = options;
    const OperationResult result =
        run(operation, {fixturePath(QStringLiteral("simple.pdf"))},
            outputDir(QStringLiteral("split-each")), QStringLiteral("simple"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QCOMPARE(result.outputs.size(), 3);
    for (const QString &output : result.outputs) {
        QCOMPARE(pdfPageCount(output), 1);
        QVERIFY(qpdfCheck(output));
    }
    QCOMPARE(QFileInfo(result.outputs.front()).fileName(),
             QStringLiteral("simple-part-01.pdf"));
}

void TestProcessing::splitsChunks()
{
    Operation operation;
    operation.kind = OperationKind::Split;
    SplitOptions options;
    options.mode = SplitMode::Chunks;
    options.chunkSize = 2;
    operation.options = options;
    const OperationResult result =
        run(operation, {fixturePath(QStringLiteral("simple.pdf"))},
            outputDir(QStringLiteral("split-chunks")), QStringLiteral("simple"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QCOMPARE(result.outputs.size(), 2);
    QCOMPARE(pdfPageCount(result.outputs.at(0)), 2);
    QCOMPARE(pdfPageCount(result.outputs.at(1)), 1);
}

void TestProcessing::extractsAndRemovesPages()
{
    Operation extract;
    extract.kind = OperationKind::ExtractPages;
    extract.options = PagesOptions{QStringLiteral("2,3")};
    const OperationResult extracted =
        run(extract, {fixturePath(QStringLiteral("simple.pdf"))},
            outputDir(QStringLiteral("extract")), QStringLiteral("simple"));
    QVERIFY2(extracted.ok, qPrintable(extracted.errorMessage));
    QCOMPARE(pdfPageCount(extracted.outputs.front()), 2);

    Operation remove;
    remove.kind = OperationKind::RemovePages;
    remove.options = PagesOptions{QStringLiteral("1")};
    const OperationResult removed =
        run(remove, {fixturePath(QStringLiteral("simple.pdf"))},
            outputDir(QStringLiteral("remove")), QStringLiteral("simple"));
    QVERIFY2(removed.ok, qPrintable(removed.errorMessage));
    QCOMPARE(pdfPageCount(removed.outputs.front()), 2);
    QVERIFY(qpdfCheck(removed.outputs.front()));
}

void TestProcessing::reordersPages()
{
    Operation operation;
    operation.kind = OperationKind::ReorderPages;
    ReorderOptions options;
    options.order = {3, 1, 2};
    operation.options = options;
    const QString directory = outputDir(QStringLiteral("reorder"));
    const OperationResult result =
        run(operation, {fixturePath(QStringLiteral("simple.pdf"))}, directory,
            QStringLiteral("simple"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QCOMPARE(pdfPageCount(result.outputs.front()), 3);
    const QString text = pdfText(result.outputs.front(), 1, 1);
    if (!text.isEmpty())
        QVERIFY(text.contains(QStringLiteral("Page three heading")));
}

void TestProcessing::rotatesPages()
{
    Operation operation;
    operation.kind = OperationKind::RotatePages;
    RotateOptions options;
    options.rotations.append(RotationSpec{90, QStringLiteral("1-z")});
    operation.options = options;
    const OperationResult result =
        run(operation, {fixturePath(QStringLiteral("simple.pdf"))},
            outputDir(QStringLiteral("rotate")), QStringLiteral("simple"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QCOMPARE(pdfRotation(result.outputs.front(), 0), 90);
    QCOMPARE(pdfRotation(result.outputs.front(), 1), 90);
    QCOMPARE(pdfRotation(result.outputs.front(), 2), 90);
    QVERIFY(qpdfCheck(result.outputs.front()));
}

void TestProcessing::reversesAndSplitsOddEven()
{
    Operation reverse;
    reverse.kind = OperationKind::ReversePages;
    const OperationResult reversed =
        run(reverse, {fixturePath(QStringLiteral("simple.pdf"))},
            outputDir(QStringLiteral("reverse")), QStringLiteral("simple"));
    QVERIFY2(reversed.ok, qPrintable(reversed.errorMessage));
    QCOMPARE(pdfPageCount(reversed.outputs.front()), 3);
    const QString firstPageText = pdfText(reversed.outputs.front(), 1, 1);
    if (!firstPageText.isEmpty())
        QVERIFY(firstPageText.contains(QStringLiteral("Page three heading")));

    Operation oddEven;
    oddEven.kind = OperationKind::OddEven;
    const OperationResult split =
        run(oddEven, {fixturePath(QStringLiteral("simple.pdf"))},
            outputDir(QStringLiteral("odd-even")), QStringLiteral("simple"));
    QVERIFY2(split.ok, qPrintable(split.errorMessage));
    QCOMPARE(split.outputs.size(), 2);
    QCOMPARE(pdfPageCount(split.outputs.at(0)), 2);
    QCOMPARE(pdfPageCount(split.outputs.at(1)), 1);
}

void TestProcessing::insertsBlankPages()
{
    Operation operation;
    operation.kind = OperationKind::InsertBlank;
    BlankOptions options;
    options.afterPage = 1;
    options.count = 2;
    options.useFirstPageSize = true;
    operation.options = options;
    const OperationResult result =
        run(operation, {fixturePath(QStringLiteral("simple.pdf"))},
            outputDir(QStringLiteral("blank")), QStringLiteral("simple"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QCOMPARE(pdfPageCount(result.outputs.front()), 5);
    QVERIFY(qpdfCheck(result.outputs.front()));
}

void TestProcessing::compressesPdf()
{
    Operation operation;
    operation.kind = OperationKind::Compress;
    CompressOptions options;
    options.preset = CompressionPreset::Lossless;
    operation.options = options;
    const OperationResult result =
        run(operation, {fixturePath(QStringLiteral("mixed.pdf"))},
            outputDir(QStringLiteral("compress")), QStringLiteral("mixed"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QCOMPARE(pdfPageCount(result.outputs.front()), 3);
    QVERIFY(qpdfCheck(result.outputs.front()));
}

void TestProcessing::extractsText()
{
    Operation operation;
    operation.kind = OperationKind::PdfToText;
    const OperationResult result =
        run(operation, {fixturePath(QStringLiteral("simple.pdf"))},
            outputDir(QStringLiteral("text")), QStringLiteral("simple"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QCOMPARE(result.outputs.size(), 1);
    QFile file(result.outputs.front());
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(file.readAll());
    QVERIFY(text.contains(QStringLiteral("Page one heading")));
}

void TestProcessing::rendersPagesToImages()
{
    Operation operation;
    operation.kind = OperationKind::PdfToImages;
    RenderImagesOptions options;
    options.pages = QStringLiteral("2");
    options.dpi = 72;
    options.format = RasterFormat::Png;
    operation.options = options;
    const OperationResult result =
        run(operation, {fixturePath(QStringLiteral("simple.pdf"))},
            outputDir(QStringLiteral("images")), QStringLiteral("simple"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QCOMPARE(result.outputs.size(), 1);
    QVERIFY(result.outputs.front().endsWith(QStringLiteral("simple-page-2.png")));
    QImage image(result.outputs.front());
    QVERIFY(!image.isNull());
}

void TestProcessing::convertsImagesToPdf()
{
    const QString directory = outputDir(QStringLiteral("images-to-pdf"));
    QStringList images;
    for (int index = 0; index < 2; ++index) {
        QImage image(240, 320, QImage::Format_RGB32);
        image.fill(index == 0 ? QColor(220, 230, 240) : QColor(240, 230, 220));
        const QString path =
            m_temp->filePath(QStringLiteral("source-%1.png").arg(index));
        QVERIFY(image.save(path));
        images.append(path);
    }
    Operation operation;
    operation.kind = OperationKind::ImagesToPdf;
    ImagesToPdfOptions options;
    options.pageSize = QStringLiteral("a4");
    options.marginMm = 10;
    options.outputName = QStringLiteral("album.pdf");
    operation.options = options;
    const OperationResult result = run(operation, images, directory,
                                      QStringLiteral("album"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QCOMPARE(result.outputs.size(), 1);
    QCOMPARE(QFileInfo(result.outputs.front()).fileName(), QStringLiteral("album.pdf"));
    QCOMPARE(pdfPageCount(result.outputs.front()), 2);
    QVERIFY(qpdfCheck(result.outputs.front()));
}

void TestProcessing::editsAndStripsMetadata()
{
    const QString source = fixturePath(QStringLiteral("simple.pdf"));
    const QByteArray original = hashFile(source);
    QVERIFY(!original.isEmpty());
    Operation edit;
    edit.kind = OperationKind::MetadataEdit;
    MetadataOptions options;
    options.title = QStringLiteral("DocForge Test Title");
    options.author = QStringLiteral("Test Author");
    options.creator = QStringLiteral("DocForge Tests");
    edit.options = options;
    const OperationResult edited =
        run(edit, {source}, outputDir(QStringLiteral("dosar pentru metadate românești")),
            QStringLiteral("simple"));
    QVERIFY2(edited.ok, qPrintable(edited.errorMessage));
    QCOMPARE(edited.outputs.size(), 1);
    QVERIFY(qpdfCheck(edited.outputs.front()));
    QCOMPARE(pdfInfoValue(edited.outputs.front(), QStringLiteral("/Title")),
             QStringLiteral("DocForge Test Title"));
    QCOMPARE(pdfInfoValue(edited.outputs.front(), QStringLiteral("/Author")),
             QStringLiteral("Test Author"));

    Operation strip;
    strip.kind = OperationKind::MetadataStrip;
    const OperationResult stripped =
        run(strip, {edited.outputs.front()},
            outputDir(QStringLiteral("metadata-strip")), QStringLiteral("simple"));
    QVERIFY2(stripped.ok, qPrintable(stripped.errorMessage));
    QCOMPARE(stripped.outputs.size(), 1);
    QVERIFY(qpdfCheck(stripped.outputs.front()));
    QCOMPARE(pdfPageCount(stripped.outputs.front()), pdfPageCount(source));
    QVERIFY(pdfInfoValue(stripped.outputs.front(), QStringLiteral("/Title")).isEmpty());
    QCOMPARE(hashFile(source), original);
}

void TestProcessing::repairsAndLinearizes()
{
    Operation repair;
    repair.kind = OperationKind::Repair;
    const OperationResult repaired =
        run(repair, {fixturePath(QStringLiteral("cropped.pdf"))},
            outputDir(QStringLiteral("repair")), QStringLiteral("cropped"));
    QVERIFY2(repaired.ok, qPrintable(repaired.errorMessage));
    QCOMPARE(pdfPageCount(repaired.outputs.front()), 2);

    Operation linearize;
    linearize.kind = OperationKind::Linearize;
    const OperationResult linearized =
        run(linearize, {fixturePath(QStringLiteral("rotated.pdf"))},
            outputDir(QStringLiteral("linearize")), QStringLiteral("rotated"));
    QVERIFY2(linearized.ok, qPrintable(linearized.errorMessage));
    QCOMPARE(pdfPageCount(linearized.outputs.front()), 3);
    QVERIFY(qpdfCheck(linearized.outputs.front()));
}

void TestProcessing::avoidsOverwritingOnNameCollision()
{
    Operation operation;
    operation.kind = OperationKind::Merge;
    MergeOptions options;
    options.outputName = QStringLiteral("collision.pdf");
    operation.options = options;
    const QString directory = outputDir(QStringLiteral("collision"));
    const QStringList inputs = {fixturePath(QStringLiteral("two-source-a.pdf")),
                                fixturePath(QStringLiteral("two-source-b.pdf"))};
    const OperationResult first =
        run(operation, inputs, directory, QStringLiteral("first"));
    QVERIFY2(first.ok, qPrintable(first.errorMessage));
    const OperationResult second =
        run(operation, inputs, directory, QStringLiteral("second"));
    QVERIFY2(second.ok, qPrintable(second.errorMessage));
    QVERIFY(first.outputs.front() != second.outputs.front());
    QVERIFY(QFileInfo::exists(first.outputs.front()));
    QVERIFY(QFileInfo::exists(second.outputs.front()));
    QVERIFY(second.outputs.front().contains(QStringLiteral("collision (2).pdf")));
}

void TestProcessing::publishesConcurrentOutputsWithDistinctNames()
{
    const QString destination = outputDir(QStringLiteral("concurrent-publication"));
    const QString first = fixturePath(QStringLiteral("simple.pdf"));
    const QString second = fixturePath(QStringLiteral("mixed.pdf"));
    const QString stagedA = m_temp->filePath(QStringLiteral("publish-a.pdf"));
    const QString stagedB = m_temp->filePath(QStringLiteral("publish-b.pdf"));
    QVERIFY(QFile::copy(first, stagedA));
    QVERIFY(QFile::copy(second, stagedB));
    std::barrier start(2);
    QThreadPool pool;
    pool.setMaxThreadCount(2);
    const auto publish = [&](const QString &file) {
        start.arrive_and_wait();
        return Processor::publishStagedOutput(file, destination, QStringLiteral("same.pdf"));
    };
    auto a = QtConcurrent::run(&pool, publish, stagedA);
    auto b = QtConcurrent::run(&pool, publish, stagedB);
    const QString resultA = a.result();
    const QString resultB = b.result();
    QVERIFY(qpdfCheck(resultA));
    QVERIFY(qpdfCheck(resultB));
    QVERIFY(resultA != resultB);
    QCOMPARE(hashFile(resultA), hashFile(first));
    QCOMPARE(hashFile(resultB), hashFile(second));
}

void TestProcessing::failedExactPublicationLeavesStagingIntact()
{
    const QString source = fixturePath(QStringLiteral("simple.pdf"));
    const auto original = hashFile(source);
    QTemporaryDir stage;
    QVERIFY(stage.isValid());
    const QString staged = stage.filePath(QStringLiteral("ready.pdf"));
    QVERIFY(QFile::copy(source, staged));
    const QString destination = outputDir(QStringLiteral("exact-publication"));
    const QString target = QDir(destination).filePath(QStringLiteral("exact.pdf"));
    QVERIFY(QFile::copy(fixturePath(QStringLiteral("mixed.pdf")), target));
    const auto existing = hashFile(target);
    QVERIFY(Processor::publishStagedOutput(staged, destination, QStringLiteral("exact.pdf"),
                                           {}, false).isEmpty());
    QCOMPARE(hashFile(target), existing);
    QVERIFY(Processor::publishStagedOutput(
        staged, QDir(destination).filePath(QStringLiteral("absent")), QStringLiteral("new.pdf"),
        {}, false).isEmpty());
    QCOMPARE(hashFile(staged), original);
    QCOMPARE(hashFile(source), original);
}

void TestProcessing::rejectsEncryptedDocuments()
{
    const QString qpdf = QStandardPaths::findExecutable(QStringLiteral("qpdf"));
    if (qpdf.isEmpty())
        QSKIP("qpdf is not installed");
    const QString encrypted =
        m_temp->filePath(QStringLiteral("encrypted.pdf"));
    QProcess process;
    process.start(qpdf, {QStringLiteral("--encrypt"), QStringLiteral("user"),
                         QStringLiteral("owner"), QStringLiteral("256"),
                         QStringLiteral("--"),
                         fixturePath(QStringLiteral("simple.pdf")), encrypted});
    QVERIFY(process.waitForFinished(30000));
    QCOMPARE(process.exitCode(), 0);
    QVERIFY(QFileInfo::exists(encrypted));

    Operation operation;
    operation.kind = OperationKind::ExtractPages;
    operation.options = PagesOptions{QStringLiteral("1")};
    const OperationResult result =
        run(operation, {encrypted}, outputDir(QStringLiteral("encrypted")),
            QStringLiteral("encrypted"));
    QVERIFY(!result.ok);
    QCOMPARE(result.errorCode, QStringLiteral("encrypted_pdf"));
}

void TestProcessing::honorsCancellation()
{
    Operation operation;
    operation.kind = OperationKind::ReversePages;
    RunCallbacks callbacks;
    callbacks.cancel = [] { return true; };
    const OperationResult result =
        run(operation, {fixturePath(QStringLiteral("simple.pdf"))},
            outputDir(QStringLiteral("cancel")), QStringLiteral("simple"),
            callbacks);
    QVERIFY(!result.ok);
    QCOMPARE(result.errorCode, QStringLiteral("canceled"));
}

void TestProcessing::rejectsInvalidPageSpecification()
{
    Operation operation;
    operation.kind = OperationKind::ExtractPages;
    operation.options = PagesOptions{QStringLiteral("99")};
    const OperationResult result =
        run(operation, {fixturePath(QStringLiteral("simple.pdf"))},
            outputDir(QStringLiteral("invalid-pages")), QStringLiteral("simple"));
    QVERIFY(!result.ok);
    QCOMPARE(result.errorCode, QStringLiteral("invalid_pages"));
}

QTEST_MAIN(TestProcessing)

#include "tst_processing.moc"

#include <QtTest>

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPdfDocument>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>

#include "editor/EditorDocument.h"
#include "editor/EditorExport.h"
#include "editor/NativeText.h"
#include "processing/Capabilities.h"
#include "processing/HelperRuntime.h"
#include "processing/Operation.h"
#include "processing/Processor.h"

#include <qpdf/QPDF.hh>
#include <qpdf/QPDFPageDocumentHelper.hh>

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

QSizeF pageSize(const QString &path, int page)
{
    QPdfDocument document;
    document.load(path);
    for (int attempt = 0; attempt < 100; ++attempt) {
        if (document.status() == QPdfDocument::Status::Ready)
            return document.pagePointSize(page);
        QTest::qWait(20);
    }
    return {};
}

QImage renderPage(const QString &path, int page)
{
    QPdfDocument document;
    document.load(path);
    for (int attempt = 0; attempt < 100; ++attempt) {
        if (document.status() == QPdfDocument::Status::Ready)
            break;
        QTest::qWait(20);
    }
    const QSizeF size = document.pagePointSize(page);
    return document.render(page, QSize(qRound(size.width()), qRound(size.height())));
}

QString extractedText(const QString &path, int page)
{
    QPdfDocument document;
    document.load(path);
    for (int attempt = 0; attempt < 100; ++attempt) {
        if (document.status() == QPdfDocument::Status::Ready)
            break;
        QTest::qWait(20);
    }
    return document.getAllText(page).text();
}

QString pdftotext(const QString &path, int page)
{
    const QString program =
        QStandardPaths::findExecutable(QStringLiteral("pdftotext"));
    if (program.isEmpty())
        return {};
    QProcess process;
    process.start(program, {QStringLiteral("-f"), QString::number(page + 1),
                            QStringLiteral("-l"), QString::number(page + 1),
                            path, QStringLiteral("-")});
    if (!process.waitForFinished(30000))
        return {};
    return QString::fromUtf8(process.readAllStandardOutput());
}

bool isRed(const QColor &color)
{
    return color.red() > 140 && color.green() < 100 && color.blue() < 100;
}

}  // namespace

class TestEditorExport : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();

    void exportsOverlayOnSimplePage();
    void exportsOverlayOnRotatedPage();
    void exportsOverlayOnCroppedPage();
    void overlaysUnicodeText();
    void replacesNativeText();
    void rejectsUnsupportedUnicodeReplacement();
    void detectsNativeTextRuns();
    void replacesRotatedNativeText();
    void replacesMultiRunNativeText();
    void preservesFollowingTextPosition();
    void replacesCompositeUnicodeText();
    void replacesType0CompositeText();
    void addsNativeAnnotations();
    void organizesMultipleSources();
    void cropsAndRotatesOrganizerPages();

private:
    QString outputDir(const QString &name);
    OperationResult run(const Operation &operation, const QStringList &inputs,
                        const QString &directory, const QString &base);

    std::unique_ptr<Capabilities> m_capabilities;
    std::unique_ptr<Processor> m_processor;
    std::unique_ptr<QTemporaryDir> m_temp;
    QHash<QString, QByteArray> m_hashes;
};

void TestEditorExport::initTestCase()
{
    const QString venv = QStringLiteral(DOCFORGE_SOURCE_DIR) +
                         QStringLiteral("/.venv/bin/python");
    if (QFileInfo::exists(venv))
        qputenv("DOCFORGE_HELPER_PYTHON", venv.toUtf8());
    if (!HelperRuntime::instance().available()) {
        if (qEnvironmentVariableIsSet("DOCFORGE_REQUIRE_HELPERS"))
            QFAIL("The pikepdf/reportlab helper runtime is required");
        QSKIP("pikepdf/reportlab helper runtime is not available");
    }

    m_capabilities = std::make_unique<Capabilities>(Capabilities::detect());
    m_processor = std::make_unique<Processor>(*m_capabilities);
    m_temp = std::make_unique<QTemporaryDir>();
    QVERIFY(m_temp->isValid());
    for (const QString &name : {QStringLiteral("simple.pdf"),
                                QStringLiteral("rotated.pdf"),
                                QStringLiteral("cropped.pdf"),
                                QStringLiteral("two-source-b.pdf")}) {
        m_hashes.insert(name, hashFile(fixturePath(name)));
    }
}

void TestEditorExport::cleanupTestCase()
{
    for (auto it = m_hashes.constBegin(); it != m_hashes.constEnd(); ++it) {
        QCOMPARE(hashFile(fixturePath(it.key())), it.value());
    }
}

QString TestEditorExport::outputDir(const QString &name)
{
    const QString directory = m_temp->filePath(name);
    QDir().mkpath(directory);
    return directory;
}

OperationResult TestEditorExport::run(const Operation &operation,
                                      const QStringList &inputs,
                                      const QString &directory,
                                      const QString &base)
{
    return m_processor->run(operation, inputs, directory, base);
}

void TestEditorExport::exportsOverlayOnSimplePage()
{
    EditorDocument document;
    document.setSource(fixturePath(QStringLiteral("simple.pdf")),
                       {QSizeF(595, 842), QSizeF(595, 842), QSizeF(595, 842)});
    EditorObject rectangle;
    rectangle.type = EditorObjectType::Rectangle;
    rectangle.page = 0;
    rectangle.rect = QRectF(60, 60, 120, 40);
    rectangle.fill = QColor(0xcc, 0x00, 0x00);
    rectangle.border = QColor(Qt::black);
    rectangle.borderWidth = 1;
    document.addObject(rectangle);

    Operation operation;
    operation.kind = OperationKind::EditorExport;
    HelperPlanOptions options;
    options.planJson = QString::fromUtf8(
        QJsonDocument(buildEditorPlan(document)).toJson(QJsonDocument::Compact));
    options.outputName = QStringLiteral("edited.pdf");
    operation.options = options;
    const OperationResult result =
        run(operation, {fixturePath(QStringLiteral("simple.pdf"))},
            outputDir(QStringLiteral("overlay-simple")), QStringLiteral("simple"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QCOMPARE(result.outputs.size(), 1);
    QVERIFY(qpdfCheck(result.outputs.front()));

    const QImage image = renderPage(result.outputs.front(), 0);
    QVERIFY(!image.isNull());
    QVERIFY(isRed(image.pixelColor(70, 70)));
    QVERIFY(!isRed(image.pixelColor(300, 300)));
    // Original text is still present because overlays do not replace content.
    QVERIFY(extractedText(result.outputs.front(), 0).contains(
        QStringLiteral("Page one heading")));
}

void TestEditorExport::exportsOverlayOnRotatedPage()
{
    EditorDocument document;
    document.setSource(fixturePath(QStringLiteral("rotated.pdf")),
                       {QSizeF(842, 595), QSizeF(595, 842), QSizeF(842, 595)});
    EditorObject rectangle;
    rectangle.type = EditorObjectType::Rectangle;
    rectangle.page = 0;
    rectangle.rect = QRectF(20, 20, 60, 30);
    rectangle.fill = QColor(0xcc, 0x00, 0x00);
    document.addObject(rectangle);

    Operation operation;
    operation.kind = OperationKind::EditorExport;
    HelperPlanOptions options;
    options.planJson = QString::fromUtf8(
        QJsonDocument(buildEditorPlan(document)).toJson(QJsonDocument::Compact));
    operation.options = options;
    const OperationResult result =
        run(operation, {fixturePath(QStringLiteral("rotated.pdf"))},
            outputDir(QStringLiteral("overlay-rotated")), QStringLiteral("rotated"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QCOMPARE(pageSize(result.outputs.front(), 0), QSizeF(842, 595));
    const QImage image = renderPage(result.outputs.front(), 0);
    QVERIFY(!image.isNull());
    QVERIFY(isRed(image.pixelColor(30, 30)));
    QVERIFY(isRed(image.pixelColor(70, 40)));
    QVERIFY(!isRed(image.pixelColor(400, 300)));
}

void TestEditorExport::exportsOverlayOnCroppedPage()
{
    EditorDocument document;
    document.setSource(fixturePath(QStringLiteral("cropped.pdf")),
                       {QSizeF(480, 720), QSizeF(595, 842)});
    EditorObject rectangle;
    rectangle.type = EditorObjectType::Rectangle;
    rectangle.page = 0;
    rectangle.rect = QRectF(10, 10, 40, 20);
    rectangle.fill = QColor(0x00, 0xaa, 0x00);
    document.addObject(rectangle);

    Operation operation;
    operation.kind = OperationKind::EditorExport;
    HelperPlanOptions options;
    options.planJson = QString::fromUtf8(
        QJsonDocument(buildEditorPlan(document)).toJson(QJsonDocument::Compact));
    operation.options = options;
    const OperationResult result =
        run(operation, {fixturePath(QStringLiteral("cropped.pdf"))},
            outputDir(QStringLiteral("overlay-cropped")), QStringLiteral("cropped"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QCOMPARE(pageSize(result.outputs.front(), 0), QSizeF(480, 720));
    const QImage image = renderPage(result.outputs.front(), 0);
    QVERIFY(!image.isNull());
    const QColor color = image.pixelColor(20, 20);
    QVERIFY(color.green() > 120 && color.red() < 100);
}

void TestEditorExport::overlaysUnicodeText()
{
    EditorDocument document;
    document.setSource(fixturePath(QStringLiteral("simple.pdf")),
                       {QSizeF(595, 842), QSizeF(595, 842), QSizeF(595, 842)});
    EditorObject text;
    text.type = EditorObjectType::Text;
    text.page = 0;
    text.rect = QRectF(50, 300, 400, 80);
    text.text = QStringLiteral("Șir românesc: ăâîșț ĂÂÎȘȚ");
    text.fontFamily = QStringLiteral("DejaVu Sans");
    text.pointSize = 22;
    text.color = QColor(Qt::black);
    document.addObject(text);

    Operation operation;
    operation.kind = OperationKind::EditorExport;
    HelperPlanOptions options;
    options.planJson = QString::fromUtf8(
        QJsonDocument(buildEditorPlan(document)).toJson(QJsonDocument::Compact));
    operation.options = options;
    const OperationResult result =
        run(operation, {fixturePath(QStringLiteral("simple.pdf"))},
            outputDir(QStringLiteral("overlay-unicode")), QStringLiteral("simple"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    const QImage image = renderPage(result.outputs.front(), 0);
    QVERIFY(!image.isNull());
    int dark = 0;
    for (int y = 300; y < 380; ++y) {
        for (int x = 50; x < 450; ++x) {
            const QColor color = image.pixelColor(x, y);
            if (color.red() < 80 && color.green() < 80 && color.blue() < 80)
                ++dark;
        }
    }
    QVERIFY2(dark > 30, "The Unicode overlay text was not rendered");
    // The embedded overlay font carries a Unicode mapping, so independent
    // extraction confirms the diacritics survived the export.
    QVERIFY(extractedText(result.outputs.front(), 0).contains(
        QStringLiteral("Șir românesc")));
}

void TestEditorExport::replacesNativeText()
{
    EditorDocument document;
    document.setSource(fixturePath(QStringLiteral("simple.pdf")),
                       {QSizeF(595, 842), QSizeF(595, 842), QSizeF(595, 842)});
    TextReplacement replacement;
    replacement.page = 0;
    replacement.instruction = 3;
    replacement.oldText = QStringLiteral("Page one heading");
    replacement.newText = QStringLiteral("Genuinely edited heading");
    Operation operation;
    operation.kind = OperationKind::EditorExport;
    HelperPlanOptions options;
    options.planJson = QString::fromUtf8(
        QJsonDocument(buildEditorPlan(document, {replacement}))
            .toJson(QJsonDocument::Compact));
    operation.options = options;
    const OperationResult result =
        run(operation, {fixturePath(QStringLiteral("simple.pdf"))},
            outputDir(QStringLiteral("native-replace")), QStringLiteral("simple"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QVERIFY(qpdfCheck(result.outputs.front()));
    const QString first = extractedText(result.outputs.front(), 0);
    QVERIFY2(first.contains(QStringLiteral("Genuinely edited heading")),
             qPrintable(first));
    QVERIFY2(!first.contains(QStringLiteral("Page one heading")), qPrintable(first));
    QVERIFY(first.contains(QStringLiteral("Second line of synthetic text")));
    // Unaffected pages keep their original text.
    QVERIFY(extractedText(result.outputs.front(), 1).contains(
        QStringLiteral("Page two heading")));
    QCOMPARE(pageSize(result.outputs.front(), 0), QSizeF(595, 842));
}

void TestEditorExport::rejectsUnsupportedUnicodeReplacement()
{
    EditorDocument document;
    document.setSource(fixturePath(QStringLiteral("simple.pdf")),
                       {QSizeF(595, 842), QSizeF(595, 842), QSizeF(595, 842)});
    TextReplacement replacement;
    replacement.page = 0;
    replacement.instruction = 3;
    replacement.oldText = QStringLiteral("Page one heading");
    replacement.newText = QStringLiteral("Text cu ș și ț");
    Operation operation;
    operation.kind = OperationKind::EditorExport;
    HelperPlanOptions options;
    options.planJson = QString::fromUtf8(
        QJsonDocument(buildEditorPlan(document, {replacement}))
            .toJson(QJsonDocument::Compact));
    operation.options = options;
    const OperationResult result =
        run(operation, {fixturePath(QStringLiteral("simple.pdf"))},
            outputDir(QStringLiteral("native-unicode")), QStringLiteral("simple"));
    QVERIFY(!result.ok);
    QVERIFY(result.errorMessage.contains(QStringLiteral("cannot represent")));
}

void TestEditorExport::detectsNativeTextRuns()
{
    QList<NativeTextRun> runs;
    QString error;
    QVERIFY2(NativeTextService::listRuns(fixturePath(QStringLiteral("simple.pdf")),
                                         &runs, &error),
             qPrintable(error));
    QVERIFY(runs.size() >= 6);
    bool heading = false;
    for (const NativeTextRun &run : runs) {
        if (run.text == QStringLiteral("Page one heading")) {
            heading = true;
            QVERIFY(run.editable);
            QCOMPARE(run.page, 0);
            QVERIFY(run.rect.width() > 100);
            QVERIFY(run.rect.height() > 10);
        }
    }
    QVERIFY(heading);

    QList<NativeTextRun> rotated;
    QVERIFY2(NativeTextService::listRuns(
                 fixturePath(QStringLiteral("rotated.pdf")), &rotated, &error),
             qPrintable(error));
    bool rotatedFound = false;
    for (const NativeTextRun &run : rotated) {
        if (run.text == QStringLiteral("Rotated ninety")) {
            rotatedFound = true;
            QVERIFY(run.editable);
            QVERIFY(qAbs(run.rotation) > 45.0);
        }
    }
    QVERIFY(rotatedFound);
}

void TestEditorExport::replacesRotatedNativeText()
{
    const QString source = fixturePath(QStringLiteral("rotated.pdf"));
    QList<NativeTextRun> runs;
    QString error;
    QVERIFY2(NativeTextService::listRuns(source, &runs, &error), qPrintable(error));
    NativeTextRun heading;
    for (const NativeTextRun &run : runs) {
        if (run.text == QStringLiteral("Rotated ninety"))
            heading = run;
    }
    QVERIFY(heading.editable);
    QVERIFY(qAbs(heading.rotation) > 45.0);
    EditorDocument document;
    document.setSource(source, {QSizeF(842, 595), QSizeF(595, 842),
                                QSizeF(842, 595)});
    TextReplacement replacement;
    replacement.page = heading.page;
    replacement.instruction = heading.instruction;
    replacement.instructions = heading.instructions;
    replacement.oldText = heading.text;
    replacement.newText = QStringLiteral("Rotated replacement");
    replacement.rect = heading.rect;
    document.setTextReplacement(replacement);
    Operation operation;
    operation.kind = OperationKind::EditorExport;
    HelperPlanOptions options;
    options.planJson = QString::fromUtf8(
        QJsonDocument(buildEditorPlan(document)).toJson(QJsonDocument::Compact));
    operation.options = options;
    const OperationResult result =
        run(operation, {source}, outputDir(QStringLiteral("native-rotated")),
            QStringLiteral("rotated"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    const QString text = extractedText(result.outputs.front(), 0);
    QVERIFY(text.contains(QStringLiteral("Rotated replacement")));
    QVERIFY(!text.contains(QStringLiteral("Rotated ninety")));
    QCOMPARE(pageSize(result.outputs.front(), 0), QSizeF(842, 595));
    QVERIFY(qpdfCheck(result.outputs.front()));
}

void TestEditorExport::replacesMultiRunNativeText()
{
    const QString source = fixturePath(QStringLiteral("multirun.pdf"));
    QList<NativeTextRun> runs;
    QString error;
    QVERIFY2(NativeTextService::listRuns(source, &runs, &error), qPrintable(error));
    NativeTextRun editable;
    NativeTextRun mixed;
    for (const NativeTextRun &run : runs) {
        if (run.text == QStringLiteral("Multi run heading"))
            editable = run;
        if (run.text == QStringLiteral("Mixed font sizes"))
            mixed = run;
    }
    QVERIFY(editable.editable);
    QCOMPARE(editable.instructions.size(), 2);
    QCOMPARE(editable.runCount, 2);
    QVERIFY(!mixed.editable);
    QVERIFY(!mixed.reason.isEmpty());

    EditorDocument document;
    document.setSource(source, {QSizeF(595, 842)});
    TextReplacement replacement;
    replacement.page = 0;
    replacement.instruction = editable.instruction;
    replacement.instructions = editable.instructions;
    replacement.oldText = editable.text;
    replacement.newText = QStringLiteral("Multi run changed text");
    replacement.rect = editable.rect;
    document.setTextReplacement(replacement);
    Operation operation;
    operation.kind = OperationKind::EditorExport;
    HelperPlanOptions options;
    options.planJson = QString::fromUtf8(
        QJsonDocument(buildEditorPlan(document)).toJson(QJsonDocument::Compact));
    operation.options = options;
    const OperationResult result =
        run(operation, {source}, outputDir(QStringLiteral("native-multirun")),
            QStringLiteral("multirun"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    const QString text = extractedText(result.outputs.front(), 0);
    QVERIFY(text.contains(QStringLiteral("Multi run changed text")));
    QVERIFY(!text.contains(QStringLiteral("Multi run heading")));
    QVERIFY(text.contains(QStringLiteral("Mixed font sizes")));
    QVERIFY(qpdfCheck(result.outputs.front()));
}

void TestEditorExport::preservesFollowingTextPosition()
{
    const QString source = fixturePath(QStringLiteral("positioned-text.pdf"));
    const QByteArray before = hashFile(source);
    QList<NativeTextRun> runs;
    QString error;
    QVERIFY2(NativeTextService::listRuns(source, &runs, &error), qPrintable(error));
    QCOMPARE(runs.size(), 2);
    QVERIFY(runs.front().editable);
    QCOMPARE(runs.front().text, QStringLiteral("Old"));

    EditorDocument document;
    document.setSource(source, {QSizeF(595, 842)});
    TextReplacement replacement;
    replacement.page = 0;
    replacement.instruction = runs.front().instruction;
    replacement.instructions = runs.front().instructions;
    replacement.oldText = runs.front().text;
    replacement.newText = QStringLiteral("Longer replacement");
    document.setTextReplacement(replacement);
    Operation operation;
    operation.kind = OperationKind::EditorExport;
    HelperPlanOptions options;
    options.planJson = QString::fromUtf8(
        QJsonDocument(buildEditorPlan(document)).toJson(QJsonDocument::Compact));
    operation.options = options;
    const OperationResult result =
        run(operation, {source}, outputDir(QStringLiteral("positioned-text")),
            QStringLiteral("positioned"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    const QString output = result.outputs.front();
    QVERIFY(qpdfCheck(output));
    const QString text = extractedText(output, 0);
    QVERIFY(text.contains(QStringLiteral("Longer replacement")));
    QVERIFY(text.contains(QStringLiteral("Position marker")));
    QVERIFY(!text.contains(QStringLiteral("Old")));

    const QImage original = renderPage(source, 0);
    const QImage rendered = renderPage(output, 0);
    QCOMPARE(rendered.size(), original.size());
    const QRect marker(0, 140, original.width(), 60);
    QCOMPARE(rendered.copy(marker), original.copy(marker));
    QCOMPARE(hashFile(source), before);
}

void TestEditorExport::replacesCompositeUnicodeText()
{
    const QString source = m_temp->filePath(QStringLiteral("composite.pdf"));
    const QString script = QStringLiteral(DOCFORGE_SOURCE_DIR) +
                           QStringLiteral("/tests/fixtures/generate_composite.py");
    QProcess generator;
    generator.start(HelperRuntime::instance().pythonPath(), {script, source});
    QVERIFY(generator.waitForFinished(30000));
    QCOMPARE(generator.exitCode(), 0);
    QVERIFY(QFileInfo::exists(source));

    QList<NativeTextRun> runs;
    QString error;
    QVERIFY2(NativeTextService::listRuns(source, &runs, &error), qPrintable(error));
    NativeTextRun composite;
    for (const NativeTextRun &run : runs) {
        if (run.text.contains(QStringLiteral("Unicode composite")))
            composite = run;
    }
    QVERIFY(composite.editable);
    QVERIFY(composite.text.contains(QStringLiteral("ăâîșț")));
    EditorDocument document;
    document.setSource(source, {QSizeF(595, 842)});
    TextReplacement replacement;
    replacement.page = 0;
    replacement.instruction = composite.instruction;
    replacement.instructions = composite.instructions;
    replacement.oldText = composite.text;
    replacement.newText = QStringLiteral("Unicode composition ăâîșț probă");
    replacement.rect = composite.rect;
    document.setTextReplacement(replacement);
    Operation operation;
    operation.kind = OperationKind::EditorExport;
    HelperPlanOptions options;
    options.planJson = QString::fromUtf8(
        QJsonDocument(buildEditorPlan(document)).toJson(QJsonDocument::Compact));
    operation.options = options;
    const OperationResult result =
        run(operation, {source}, outputDir(QStringLiteral("native-composite")),
            QStringLiteral("composite"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    const QString text = extractedText(result.outputs.front(), 0);
    QVERIFY2(text.contains(QStringLiteral("Unicode composition ăâîșț probă")),
             qPrintable(text));
    QVERIFY(!text.contains(QStringLiteral("Unicode composite ăâîșț exemplu")));
    QVERIFY(text.contains(QStringLiteral("Second composite line")));

    TextReplacement unsupported = replacement;
    unsupported.newText = QStringLiteral("Unicode ж");
    EditorDocument rejected;
    rejected.setSource(source, {QSizeF(595, 842)});
    rejected.setTextReplacement(unsupported);
    HelperPlanOptions badOptions;
    badOptions.planJson = QString::fromUtf8(
        QJsonDocument(buildEditorPlan(rejected)).toJson(QJsonDocument::Compact));
    Operation badOperation;
    badOperation.kind = OperationKind::EditorExport;
    badOperation.options = badOptions;
    const OperationResult bad =
        run(badOperation, {source}, outputDir(QStringLiteral("native-composite-bad")),
            QStringLiteral("composite-bad"));
    QVERIFY(!bad.ok);
    QVERIFY2(bad.errorMessage.contains(QStringLiteral("cannot represent")),
             qPrintable(bad.errorMessage));
}

void TestEditorExport::replacesType0CompositeText()
{
    const QString source = m_temp->filePath(QStringLiteral("type0.pdf"));
    const QString script = QStringLiteral(DOCFORGE_SOURCE_DIR) +
                           QStringLiteral("/tests/fixtures/generate_type0.py");
    QProcess generator;
    generator.start(HelperRuntime::instance().pythonPath(), {script, source});
    QVERIFY(generator.waitForFinished(30000));
    QCOMPARE(generator.exitCode(), 0);

    QList<NativeTextRun> runs;
    QString error;
    QVERIFY2(NativeTextService::listRuns(source, &runs, &error), qPrintable(error));
    NativeTextRun composite;
    for (const NativeTextRun &run : runs) {
        if (run.text.contains(QStringLiteral("Unicode composite")))
            composite = run;
    }
    QVERIFY(composite.editable);
    QCOMPARE(composite.encoding, QStringLiteral("Identity-H"));
    QVERIFY(composite.text.contains(QStringLiteral("ăâîșț")));

    EditorDocument document;
    document.setSource(source, {QSizeF(595, 842)});
    TextReplacement replacement;
    replacement.page = 0;
    replacement.instruction = composite.instruction;
    replacement.instructions = composite.instructions;
    replacement.oldText = composite.text;
    replacement.newText = QStringLiteral("Unicode composition ăâîșț");
    replacement.rect = composite.rect;
    document.setTextReplacement(replacement);
    Operation operation;
    operation.kind = OperationKind::EditorExport;
    HelperPlanOptions options;
    options.planJson = QString::fromUtf8(
        QJsonDocument(buildEditorPlan(document)).toJson(QJsonDocument::Compact));
    operation.options = options;
    const OperationResult result =
        run(operation, {source}, outputDir(QStringLiteral("native-type0")),
            QStringLiteral("type0"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    const QString text = extractedText(result.outputs.front(), 0);
    QVERIFY2(text.contains(QStringLiteral("Unicode composition ăâîșț")),
             qPrintable(text));
    QVERIFY(!text.contains(QStringLiteral("Unicode composite")));
    QVERIFY(qpdfCheck(result.outputs.front()));

    TextReplacement missing = replacement;
    missing.newText = QStringLiteral("Unicode ж");
    EditorDocument rejected;
    rejected.setSource(source, {QSizeF(595, 842)});
    rejected.setTextReplacement(missing);
    HelperPlanOptions badOptions;
    badOptions.planJson = QString::fromUtf8(
        QJsonDocument(buildEditorPlan(rejected)).toJson(QJsonDocument::Compact));
    Operation badOperation;
    badOperation.kind = OperationKind::EditorExport;
    badOperation.options = badOptions;
    const OperationResult bad =
        run(badOperation, {source}, outputDir(QStringLiteral("native-type0-bad")),
            QStringLiteral("type0-bad"));
    QVERIFY(!bad.ok);
    QVERIFY2(bad.errorMessage.contains(QStringLiteral("cannot represent")),
             qPrintable(bad.errorMessage));
}

void TestEditorExport::addsNativeAnnotations()
{
    auto runAnnotationJob = [this](const QString &source, const QString &name,
                                   const QJsonArray &adds) {
        QJsonObject plan;
        plan.insert(QStringLiteral("source"), source);
        plan.insert(QStringLiteral("adds"), adds);
        Operation operation;
        operation.kind = OperationKind::Annotate;
        HelperPlanOptions options;
        options.planJson = QString::fromUtf8(
            QJsonDocument(plan).toJson(QJsonDocument::Compact));
        options.outputName = name + QStringLiteral(".pdf");
        operation.options = options;
        return run(operation, {source}, outputDir(name), name);
    };
    const QJsonObject square{
        {QStringLiteral("page"), 0},
        {QStringLiteral("type"), QStringLiteral("square")},
        {QStringLiteral("rect"), QJsonArray{80, 80, 120, 50}},
        {QStringLiteral("contents"), QStringLiteral("A square annotation")},
        {QStringLiteral("color"), QStringLiteral("#cc2020")}};
    const OperationResult first = runAnnotationJob(
        fixturePath(QStringLiteral("simple.pdf")), QStringLiteral("annotated-1"),
        QJsonArray{square});
    QVERIFY2(first.ok, qPrintable(first.errorMessage));
    QVERIFY(qpdfCheck(first.outputs.front()));
    QVERIFY(extractedText(first.outputs.front(), 0).contains(
        QStringLiteral("Page one heading")));

    const QJsonObject highlight{
        {QStringLiteral("page"), 0},
        {QStringLiteral("type"), QStringLiteral("highlight")},
        {QStringLiteral("rect"), QJsonArray{60, 82, 190, 24}},
        {QStringLiteral("contents"), QStringLiteral("Highlighted heading")},
        {QStringLiteral("color"), QStringLiteral("#ffd640")}};
    const QJsonObject note{
        {QStringLiteral("page"), 0},
        {QStringLiteral("type"), QStringLiteral("text")},
        {QStringLiteral("rect"), QJsonArray{300, 80, 24, 24}},
        {QStringLiteral("contents"), QStringLiteral("A note")}};
    const OperationResult second = runAnnotationJob(
        first.outputs.front(), QStringLiteral("annotated-2"),
        QJsonArray{highlight, note});
    QVERIFY2(second.ok, qPrintable(second.errorMessage));
    QVERIFY(qpdfCheck(second.outputs.front()));

    // Independent reader: qpdf sees the preserved square and the two new
    // annotations, and the page content is unchanged.
    QPDF pdf;
    pdf.processFile(QFile::encodeName(second.outputs.front()).constData());
    QPDFPageDocumentHelper helper(pdf);
    auto pages = helper.getAllPages();
    QCOMPARE(int(pages.size()), 3);
    const QPDFObjectHandle annotations = pages.at(0).getObjectHandle().getKey("/Annots");
    QVERIFY(annotations.isArray());
    QCOMPARE(annotations.getArrayNItems(), 3);
    QStringList subtypes;
    for (int index = 0; index < annotations.getArrayNItems(); ++index) {
        const QPDFObjectHandle annot = annotations.getArrayItem(index);
        subtypes.append(QString::fromStdString(
            annot.getKey("/Subtype").getName()));
    }
    QVERIFY(subtypes.contains(QStringLiteral("/Square")));
    QVERIFY(subtypes.contains(QStringLiteral("/Highlight")));
    QVERIFY(subtypes.contains(QStringLiteral("/Text")));
    QVERIFY(extractedText(second.outputs.front(), 0).contains(
        QStringLiteral("Page one heading")));
}

void TestEditorExport::organizesMultipleSources()
{
    QJsonArray pages;
    pages.append(QJsonObject{{QStringLiteral("source"), fixturePath(QStringLiteral("simple.pdf"))},
                             {QStringLiteral("page"), 2}});
    pages.append(QJsonObject{{QStringLiteral("source"), fixturePath(QStringLiteral("rotated.pdf"))},
                             {QStringLiteral("page"), 0},
                             {QStringLiteral("rotate"), 90}});
    pages.append(QJsonObject{{QStringLiteral("blank"), true},
                             {QStringLiteral("size"), QJsonArray{200, 300}}});
    pages.append(QJsonObject{{QStringLiteral("source"), fixturePath(QStringLiteral("two-source-b.pdf"))},
                             {QStringLiteral("page"), 1}});
    QJsonObject plan;
    plan.insert(QStringLiteral("pages"), pages);
    Operation operation;
    operation.kind = OperationKind::OrganizePlan;
    HelperPlanOptions options;
    options.planJson =
        QString::fromUtf8(QJsonDocument(plan).toJson(QJsonDocument::Compact));
    options.outputName = QStringLiteral("organized.pdf");
    operation.options = options;
    const OperationResult result =
        run(operation,
            {fixturePath(QStringLiteral("simple.pdf")),
             fixturePath(QStringLiteral("rotated.pdf")),
             fixturePath(QStringLiteral("two-source-b.pdf"))},
            outputDir(QStringLiteral("organizer")), QStringLiteral("combined"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QVERIFY(qpdfCheck(result.outputs.front()));
    QCOMPARE(pageSize(result.outputs.front(), 0), QSizeF(595, 842));
    QCOMPARE(pageSize(result.outputs.front(), 1), QSizeF(595, 842));
    QCOMPARE(pageSize(result.outputs.front(), 2), QSizeF(200, 300));
    QCOMPARE(pageSize(result.outputs.front(), 3), QSizeF(420, 595));
    QVERIFY(pdftotext(result.outputs.front(), 0).contains(
        QStringLiteral("Page three heading")));
    QVERIFY(pdftotext(result.outputs.front(), 1).contains(
        QStringLiteral("Rotated ninety")));
    QVERIFY(pdftotext(result.outputs.front(), 2).trimmed().isEmpty());
    QVERIFY(pdftotext(result.outputs.front(), 3).contains(
        QStringLiteral("Source B page 2")));
}

void TestEditorExport::cropsAndRotatesOrganizerPages()
{
    QJsonArray pages;
    pages.append(QJsonObject{{QStringLiteral("source"), fixturePath(QStringLiteral("cropped.pdf"))},
                             {QStringLiteral("page"), 0},
                             {QStringLiteral("crop"), QJsonArray{10, 20, 30, 40}}});
    pages.append(QJsonObject{{QStringLiteral("source"), fixturePath(QStringLiteral("two-source-b.pdf"))},
                             {QStringLiteral("page"), 0},
                             {QStringLiteral("rotate"), 270}});
    QJsonObject plan;
    plan.insert(QStringLiteral("pages"), pages);
    Operation operation;
    operation.kind = OperationKind::OrganizePlan;
    HelperPlanOptions options;
    options.planJson =
        QString::fromUtf8(QJsonDocument(plan).toJson(QJsonDocument::Compact));
    operation.options = options;
    const OperationResult result =
        run(operation,
            {fixturePath(QStringLiteral("cropped.pdf")),
             fixturePath(QStringLiteral("two-source-b.pdf"))},
            outputDir(QStringLiteral("organizer-crop")), QStringLiteral("cropped"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    // Original CropBox is 480x720; margins remove 40pt horizontally and 60pt
    // vertically, preserving the effective page display size.
    QCOMPARE(pageSize(result.outputs.front(), 0), QSizeF(440, 660));
    QCOMPARE(pageSize(result.outputs.front(), 1), QSizeF(595, 420));
    QVERIFY(qpdfCheck(result.outputs.front()));
    QVERIFY(pdftotext(result.outputs.front(), 0).contains(
        QStringLiteral("Crop offset page")));
    QVERIFY(pdftotext(result.outputs.front(), 1).contains(
        QStringLiteral("Source B page 1")));
}

QTEST_MAIN(TestEditorExport)

#include "tst_editorexport.moc"

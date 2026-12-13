#include <QtTest>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPdfDocument>
#include <QProcess>
#include <QStandardPaths>
#include <QTableWidget>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QImage>

#include "core/Database.h"
#include "TestJobs.h"
#include "processing/ImageService.h"
#include "processing/InspectionService.h"
#include "processing/ReconstructionService.h"
#include "processing/JobManager.h"
#include "ui/AttachmentManagerDialog.h"
#include "ui/DocumentToolsDialog.h"
#include "ui/FormDialog.h"
#include "ui/ImageEditDialog.h"
#include "ui/TechnicalInspectorDialog.h"
#include "processing/Capabilities.h"
#include "processing/HelperRuntime.h"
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

QString extracted(const QString &path, int page)
{
    QPdfDocument document;
    document.load(path);
    for (int attempt = 0; attempt < 150; ++attempt) {
        if (document.status() == QPdfDocument::Status::Ready)
            break;
        QTest::qWait(20);
    }
    return document.getAllText(page).text();
}

QString runPython(const QString &code, const QStringList &args = {})
{
    const QString python = HelperRuntime::instance().pythonPath();
    if (python.isEmpty())
        return {};
    QProcess process;
    process.start(python, QStringList{QStringLiteral("-c"), code} + args);
    if (!process.waitForFinished(60000))
        return {};
    return QString::fromUtf8(process.readAllStandardOutput());
}

QString squashed(const QString &text)
{
    QString value = text.simplified();
    value.remove(QLatin1Char(' '));
    return value.toLower();
}

}  // namespace

class TestDocumentTools : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void performsLocalOcr();
    void convertsOfficeToPdf();
    void convertsPdfToDocx();
    void extractsTables();
    void convertsPdfAWithoutClaimingValidation();
    void validatesPdfAWithVeraPdf();
    void fillsAndFlattensForms();
    void fillsTypedFormFields();
    void sanitizesSensitiveStructures();
    void redactsTerms();
    void redactionKeepsUnselectedPageStructures();
    void refusesToPublishAnEmptyRedaction();
    void comparesTextDocuments();
    void imposesNup();
    void imposesBooklet();
    void encryptsAndDecrypts();
    void extractsAttachments();
    void managesAttachments();
    void editsExistingImages();
    void reconstructsFlowingDocument();
    void comparesVisualDocuments();
    void inspectsTechnicalStructure();
    void fillsFormsThroughDialog();
    void publishesThroughDocumentToolsDialog();
    void avoidsOverwritingExistingOutputs();
    void reportsHelperFailureDetail();

private:
    OperationResult runTool(const QString &helper, const QStringList &arguments,
                            const QJsonObject &plan, const QStringList &inputs,
                            const QString &outputName, const QString &base);
    QString outputDir(const QString &name);
    QString ensureScan();
    QString ensureOfficeDocx();

    std::unique_ptr<QTemporaryDir> m_home;
    std::unique_ptr<QTemporaryDir> m_output;
    std::unique_ptr<Capabilities> m_capabilities;
    std::unique_ptr<Processor> m_processor;
    QString m_scan;
    QString m_docx;
};

void TestDocumentTools::initTestCase()
{
    Q_INIT_RESOURCE(docforge);
    m_home = std::make_unique<QTemporaryDir>();
    m_output = std::make_unique<QTemporaryDir>();
    QVERIFY(m_home->isValid() && m_output->isValid());
    qputenv("DOCFORGE_DESKTOP_HOME", m_home->path().toUtf8());
    const QString venv =
        QStringLiteral(DOCFORGE_SOURCE_DIR) + QStringLiteral("/.venv/bin/python");
    if (QFileInfo::exists(venv))
        qputenv("DOCFORGE_HELPER_PYTHON", venv.toUtf8());
    if (!HelperRuntime::instance().available()) {
        if (qEnvironmentVariableIsSet("DOCFORGE_REQUIRE_HELPERS"))
            QFAIL("The helper runtime is required for document tools");
        QSKIP("The helper runtime is not available");
    }
    m_capabilities = std::make_unique<Capabilities>(Capabilities::detect());
    m_processor = std::make_unique<Processor>(*m_capabilities);
}

void TestDocumentTools::cleanupTestCase()
{
    m_processor.reset();
    m_capabilities.reset();
    m_output.reset();
    m_home.reset();
}

QString TestDocumentTools::outputDir(const QString &name)
{
    const QString path = m_output->filePath(name);
    QDir().mkpath(path);
    return path;
}

OperationResult TestDocumentTools::runTool(const QString &helper,
                                           const QStringList &arguments,
                                           const QJsonObject &plan,
                                           const QStringList &inputs,
                                           const QString &outputName,
                                           const QString &base)
{
    Operation operation;
    operation.kind = OperationKind::DocumentTool;
    DocumentToolOptions options;
    options.helper = helper;
    options.helperArguments = arguments;
    options.planJson = QString::fromUtf8(
        QJsonDocument(plan).toJson(QJsonDocument::Compact));
    options.outputName = outputName;
    operation.options = options;
    return m_processor->run(operation, inputs, outputDir(base), base);
}

QString TestDocumentTools::ensureScan()
{
    if (!m_scan.isEmpty())
        return m_scan;
    const QString path = m_output->filePath(QStringLiteral("scan.pdf"));
    QProcess generator;
    generator.start(HelperRuntime::instance().pythonPath(),
                    {QStringLiteral(DOCFORGE_SOURCE_DIR) +
                         QStringLiteral("/tests/fixtures/generate_scan.py"),
                     path});
    if (!generator.waitForFinished(60000) || generator.exitCode() != 0)
        return {};
    m_scan = path;
    return m_scan;
}

QString TestDocumentTools::ensureOfficeDocx()
{
    if (!m_docx.isEmpty())
        return m_docx;
    const QString soffice =
        QStandardPaths::findExecutable(QStringLiteral("soffice"));
    if (soffice.isEmpty())
        return {};
    const QString html = m_output->filePath(QStringLiteral("office.html"));
    QFile htmlFile(html);
    if (!htmlFile.open(QIODevice::WriteOnly))
        return {};
    htmlFile.write("<html><body><h1>Office acceptance</h1>"
                   "<p>Romanian ăâîșț text.</p></body></html>");
    htmlFile.close();
    const QString out = outputDir(QStringLiteral("office-source"));
    QProcess process;
    process.start(soffice, {QStringLiteral("--headless"),
                            QStringLiteral("--norestore"),
                            QStringLiteral("--convert-to"),
                            QStringLiteral("docx:MS Word 2007 XML"),
                            QStringLiteral("--outdir"), out, html});
    if (!process.waitForFinished(120000) || process.exitCode() != 0)
        return {};
    const QString docx = QDir(out).filePath(QStringLiteral("office.docx"));
    if (!QFileInfo::exists(docx))
        return {};
    m_docx = docx;
    return m_docx;
}

void TestDocumentTools::performsLocalOcr()
{
    const QString scan = ensureScan();
    if (scan.isEmpty()) {
        if (qEnvironmentVariableIsSet("DOCFORGE_REQUIRE_ADVANCED"))
            QFAIL("The scan fixture generator is unavailable");
        QSKIP("The scan fixture generator is unavailable");
    }
    const QString ocrModule = runPython(QStringLiteral("import ocrmypdf;print('ok')")).trimmed();
    if (ocrModule != QLatin1String("ok")) {
        if (qEnvironmentVariableIsSet("DOCFORGE_REQUIRE_ADVANCED"))
            QFAIL("OCRmyPDF is required");
        QSKIP("OCRmyPDF is not available");
    }
    const QByteArray sourceHash = hashFile(scan);
    QJsonObject plan;
    plan.insert(QStringLiteral("input"), scan);
    plan.insert(QStringLiteral("languages"), QStringLiteral("eng+ron"));
    plan.insert(QStringLiteral("mode"), QStringLiteral("skip"));
    plan.insert(QStringLiteral("deskew"), true);
    plan.insert(QStringLiteral("rotate"), true);
    const QString sidecar = m_output->filePath(QStringLiteral("scan-ocr.txt"));
    plan.insert(QStringLiteral("sidecar"), sidecar);
    const OperationResult result = runTool(
        QStringLiteral("ocr.py"), {}, plan, {scan},
        QStringLiteral("scan-ocr.pdf"), QStringLiteral("ocr"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QCOMPARE(result.outputs.size(), 2);
    QString pdf;
    QString publishedSidecar;
    for (const QString &output : result.outputs) {
        if (output.endsWith(QStringLiteral(".pdf")))
            pdf = output;
        else if (output.endsWith(QStringLiteral(".txt")))
            publishedSidecar = output;
    }
    QVERIFY(!pdf.isEmpty());
    QVERIFY(qpdfCheck(pdf));
    QVERIFY(!publishedSidecar.isEmpty());
    const QString text = extracted(pdf, 0);
    QVERIFY2(text.contains(QStringLiteral("Scanned invoice heading")),
             qPrintable(text));
    QVERIFY(text.contains(QStringLiteral("2026")));
    QFile sidecarFile(publishedSidecar);
    QVERIFY(sidecarFile.open(QIODevice::ReadOnly));
    QVERIFY(sidecarFile.readAll().contains("Scanned invoice"));
    QCOMPARE(hashFile(scan), sourceHash);
}

void TestDocumentTools::convertsOfficeToPdf()
{
    const QString docx = ensureOfficeDocx();
    if (docx.isEmpty()) {
        if (qEnvironmentVariableIsSet("DOCFORGE_REQUIRE_ADVANCED"))
            QFAIL("LibreOffice is required");
        QSKIP("LibreOffice is not available");
    }
    QJsonObject plan;
    plan.insert(QStringLiteral("input"), docx);
    const OperationResult result = runTool(
        QStringLiteral("office_to_pdf.py"), {}, plan, {docx},
        QStringLiteral("office.pdf"), QStringLiteral("office"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QCOMPARE(result.outputs.size(), 1);
    QVERIFY(qpdfCheck(result.outputs.front()));
    const QString text = extracted(result.outputs.front(), 0);
    QVERIFY(text.contains(QStringLiteral("Office acceptance")));
    QVERIFY(text.contains(QStringLiteral("ăâîșț")));
    QVERIFY(QFileInfo::exists(docx));
}

void TestDocumentTools::convertsPdfToDocx()
{
    const QString source = fixturePath(QStringLiteral("simple.pdf"));
    QJsonObject plan;
    plan.insert(QStringLiteral("input"), source);
    plan.insert(QStringLiteral("mode"), QStringLiteral("text"));
    const OperationResult result = runTool(
        QStringLiteral("run_web_tool.py"), {QStringLiteral("pdf_to_docx.py")},
        plan, {source}, QStringLiteral("simple.docx"), QStringLiteral("docx"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QCOMPARE(result.outputs.size(), 1);
    QVERIFY(result.outputs.front().endsWith(QStringLiteral(".docx")));
    const QString documentXml = runPython(
        QStringLiteral("import zipfile,sys;"
                       "z=zipfile.ZipFile(sys.argv[1]);"
                       "sys.stdout.write(z.read('word/document.xml').decode('utf-8'))"),
        {result.outputs.front()});
    QVERIFY(documentXml.contains(QStringLiteral("Page one heading")));
    QVERIFY(documentXml.contains(QStringLiteral("<w:p")));

    QJsonObject layoutPlan;
    layoutPlan.insert(QStringLiteral("input"), source);
    layoutPlan.insert(QStringLiteral("mode"), QStringLiteral("layout"));
    const OperationResult layout = runTool(
        QStringLiteral("run_web_tool.py"), {QStringLiteral("pdf_to_docx.py")},
        layoutPlan, {source}, QStringLiteral("simple-layout.docx"),
        QStringLiteral("docx-layout"));
    QVERIFY2(layout.ok, qPrintable(layout.errorMessage));
    const QString layoutXml = runPython(
        QStringLiteral("import zipfile,sys;"
                       "z=zipfile.ZipFile(sys.argv[1]);"
                       "sys.stdout.write(z.read('word/document.xml').decode('utf-8'))"),
        {layout.outputs.front()});
    QVERIFY(layoutXml.contains(QStringLiteral("Page one heading")));
}

void TestDocumentTools::extractsTables()
{
    const QString source = fixturePath(QStringLiteral("table.pdf"));
    const QString directory = outputDir(QStringLiteral("tables"));
    QJsonObject plan;
    plan.insert(QStringLiteral("input"), source);
    plan.insert(QStringLiteral("pages"), QStringLiteral("1"));
    plan.insert(QStringLiteral("format"), QStringLiteral("csv"));
    plan.insert(QStringLiteral("min_rows"), 2);
    plan.insert(QStringLiteral("min_columns"), 2);
    plan.insert(QStringLiteral("output_dir"), directory);
    const OperationResult result = runTool(
        QStringLiteral("run_web_tool.py"), {QStringLiteral("tables.py")}, plan,
        {source}, QStringLiteral("tables.csv"), QStringLiteral("tables"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QVERIFY(!result.outputs.isEmpty());
    QFile csv(result.outputs.front());
    QVERIFY(csv.open(QIODevice::ReadOnly));
    const QString content = QString::fromUtf8(csv.readAll());
    QVERIFY(content.contains(QStringLiteral("Alpha")));
    QVERIFY(content.contains(QStringLiteral("20.25")));
    QVERIFY(content.contains(QStringLiteral("'=SUM")));

    const QString xlsxDirectory = outputDir(QStringLiteral("tables-xlsx"));
    QJsonObject xlsxPlan = plan;
    xlsxPlan.insert(QStringLiteral("format"), QStringLiteral("xlsx"));
    xlsxPlan.insert(QStringLiteral("output_dir"), xlsxDirectory);
    const OperationResult xlsx = runTool(
        QStringLiteral("run_web_tool.py"), {QStringLiteral("tables.py")}, xlsxPlan,
        {source}, QStringLiteral("tables.xlsx"), QStringLiteral("tables-xlsx"));
    QVERIFY2(xlsx.ok, qPrintable(xlsx.errorMessage));
    QVERIFY(!xlsx.outputs.isEmpty());
    const QString cells = runPython(
        QStringLiteral("import zipfile,sys,re;"
                       "z=zipfile.ZipFile(sys.argv[1]);"
                       "x=z.read('xl/worksheets/sheet1.xml').decode();"
                       "print('MATCH' if '<t xml:space=\"preserve\">Name</t>' in x "
                       "and 'Alpha' in x and '<f>' not in x else 'BAD')"),
        {xlsx.outputs.front()});
    QVERIFY2(cells.contains(QStringLiteral("MATCH")), qPrintable(cells));
}

void TestDocumentTools::convertsPdfAWithoutClaimingValidation()
{
    const QString source = fixturePath(QStringLiteral("simple.pdf"));
    QJsonObject plan;
    plan.insert(QStringLiteral("input"), source);
    plan.insert(QStringLiteral("profile"), QStringLiteral("2b"));
    const QString report = m_output->filePath(QStringLiteral("pdfa-report.txt"));
    plan.insert(QStringLiteral("report"), report);
    const OperationResult result = runTool(
        QStringLiteral("run_web_tool.py"), {QStringLiteral("pdfa.py")}, plan,
        {source}, QStringLiteral("simple-pdfa.pdf"), QStringLiteral("pdfa"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QVERIFY(qpdfCheck(result.outputs.front()));
    QString publishedReport;
    for (const QString &output : result.outputs) {
        if (output.endsWith(QStringLiteral(".txt")))
            publishedReport = output;
    }
    QVERIFY(!publishedReport.isEmpty());
    QFile reportFile(publishedReport);
    QVERIFY(reportFile.open(QIODevice::ReadOnly));
    const QString reportText = QString::fromUtf8(reportFile.readAll());
    const QString verapdf = Capabilities::findVeraPdf();
    if (verapdf.isEmpty()) {
        QVERIFY(reportText.contains(QStringLiteral("not been validated")));
    } else {
        QVERIFY2(reportText.contains(QStringLiteral("PASS")),
                 qPrintable(reportText.left(500)));
    }
    const QString metadata = runPython(
        QStringLiteral("import pikepdf,sys;"
                       "p=pikepdf.open(sys.argv[1]);m=p.Root.get('/Metadata');"
                       "print(m.read_bytes().decode('utf-8','replace') if m else '')"),
        {result.outputs.front()});
    QVERIFY(metadata.contains(QStringLiteral("pdfaid:part")));
}

void TestDocumentTools::validatesPdfAWithVeraPdf()
{
    const QString verapdf = Capabilities::findVeraPdf();
    if (verapdf.isEmpty()) {
        if (qEnvironmentVariableIsSet("DOCFORGE_REQUIRE_VERAPDF"))
            QFAIL("veraPDF is required for PDF/A validation tests");
        QSKIP("veraPDF is not available");
    }
    const QString source = fixturePath(QStringLiteral("simple.pdf"));
    QJsonObject conversionPlan;
    conversionPlan.insert(QStringLiteral("input"), source);
    conversionPlan.insert(QStringLiteral("profile"), QStringLiteral("2b"));
    const OperationResult converted = runTool(
        QStringLiteral("run_web_tool.py"), {QStringLiteral("pdfa.py")},
        conversionPlan, {source}, QStringLiteral("validated.pdf"),
        QStringLiteral("validate-pdfa"));
    QVERIFY2(converted.ok, qPrintable(converted.errorMessage));
    QCOMPARE(converted.details.value(QStringLiteral("validation")).toString(),
             QStringLiteral("passed"));

    const QString report = m_output->filePath(QStringLiteral("validation.txt"));
    QJsonObject validatePlan;
    validatePlan.insert(QStringLiteral("input"), converted.outputs.front());
    validatePlan.insert(QStringLiteral("profile"), QStringLiteral("2b"));
    validatePlan.insert(QStringLiteral("report"), report);
    const OperationResult valid = runTool(
        QStringLiteral("validate_pdfa.py"), {}, validatePlan,
        {converted.outputs.front()}, QStringLiteral("validation.txt"),
        QStringLiteral("validate-existing"));
    QVERIFY2(valid.ok, qPrintable(valid.errorMessage));
    QCOMPARE(valid.details.value(QStringLiteral("validation")).toString(),
             QStringLiteral("passed"));
    QFile reportFile(valid.outputs.front());
    QVERIFY(reportFile.open(QIODevice::ReadOnly));
    QVERIFY(reportFile.readAll().contains("PASS"));

    const QString badReport = m_output->filePath(QStringLiteral("invalid.txt"));
    QJsonObject badPlan;
    badPlan.insert(QStringLiteral("input"), source);
    badPlan.insert(QStringLiteral("profile"), QStringLiteral("2b"));
    badPlan.insert(QStringLiteral("report"), badReport);
    const OperationResult invalid = runTool(
        QStringLiteral("validate_pdfa.py"), {}, badPlan, {source},
        QStringLiteral("invalid.txt"), QStringLiteral("validate-invalid"));
    QVERIFY2(invalid.ok, qPrintable(invalid.errorMessage));
    QCOMPARE(invalid.details.value(QStringLiteral("validation")).toString(),
             QStringLiteral("failed"));
    QFile invalidReport(invalid.outputs.front());
    QVERIFY(invalidReport.open(QIODevice::ReadOnly));
    QVERIFY(invalidReport.readAll().contains("FAIL"));
}

void TestDocumentTools::fillsAndFlattensForms()
{
    const QString source = fixturePath(QStringLiteral("form.pdf"));
    QJsonObject fillPlan;
    fillPlan.insert(QStringLiteral("input"), source);
    fillPlan.insert(QStringLiteral("values"),
                    QJsonObject{{QStringLiteral("Name"), QStringLiteral("Ion Ștefan")}});
    const OperationResult filled = runTool(
        QStringLiteral("run_web_tool.py"),
        {QStringLiteral("secure.py"), QStringLiteral("fill_forms")}, fillPlan,
        {source}, QStringLiteral("form-filled.pdf"), QStringLiteral("forms-fill"));
    QVERIFY2(filled.ok, qPrintable(filled.errorMessage));
    QVERIFY(qpdfCheck(filled.outputs.front()));
    const QString value = runPython(
        QStringLiteral("import pikepdf,sys;"
                       "p=pikepdf.open(sys.argv[1]);"
                       "f=p.Root.AcroForm.Fields[0];"
                       "print(str(f.get('/V','')))"),
        {filled.outputs.front()});
    QVERIFY(value.contains(QStringLiteral("Ion")));

    QJsonObject flatPlan;
    flatPlan.insert(QStringLiteral("input"), filled.outputs.front());
    const OperationResult flattened = runTool(
        QStringLiteral("run_web_tool.py"),
        {QStringLiteral("secure.py"), QStringLiteral("flatten_forms")}, flatPlan,
        {filled.outputs.front()}, QStringLiteral("form-flat.pdf"),
        QStringLiteral("forms-flat"));
    QVERIFY2(flattened.ok, qPrintable(flattened.errorMessage));
    QVERIFY(qpdfCheck(flattened.outputs.front()));
    const QString structure = runPython(
        QStringLiteral("import pikepdf,sys;"
                       "p=pikepdf.open(sys.argv[1]);"
                       "widgets=sum(1 for page in p.pages "
                       "for a in (page.obj.get('/Annots') or []) "
                       "if str(a.get('/Subtype',''))=='/Widget');"
                       "print('ACRO' if '/AcroForm' in p.Root else 'NOACRO', widgets)"),
        {flattened.outputs.front()});
    QVERIFY2(structure.contains(QStringLiteral("NOACRO 0")), qPrintable(structure));
}

void TestDocumentTools::fillsTypedFormFields()
{
    const QString source = m_output->filePath(QStringLiteral("typed-form.pdf"));
    QProcess generator;
    generator.start(HelperRuntime::instance().pythonPath(),
                    {QStringLiteral(DOCFORGE_SOURCE_DIR) +
                         QStringLiteral("/tests/fixtures/generate_forms.py"),
                     source});
    QVERIFY(generator.waitForFinished(30000));
    QCOMPARE(generator.exitCode(), 0);

    QJsonObject plan;
    plan.insert(QStringLiteral("input"), source);
    plan.insert(QStringLiteral("values"),
                QJsonObject{{QStringLiteral("Name"), QStringLiteral("Ion Ștefan")},
                            {QStringLiteral("Country"), QStringLiteral("Germany")},
                            {QStringLiteral("Subscribe"), QStringLiteral("Yes")}});
    const OperationResult result = runTool(
        QStringLiteral("run_web_tool.py"),
        {QStringLiteral("secure.py"), QStringLiteral("fill_forms")}, plan,
        {source}, QStringLiteral("typed-form-filled.pdf"),
        QStringLiteral("typed-forms"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QVERIFY(qpdfCheck(result.outputs.front()));
    const QString values = runPython(
        QStringLiteral("import pikepdf,sys;p=pikepdf.open(sys.argv[1]);"
                       "f={str(x.get('/T')):x for x in p.Root.AcroForm.Fields};"
                       "print(str(f['Name'].get('/V')));"
                       "print(str(f['Country'].get('/V')));"
                       "print(str(f['Subscribe'].get('/V')));"
                       "print('AP', sum(1 for a in p.pages[0].obj.Annots "
                       "if '/AP' in a and '/N' in a['/AP']))"),
        {result.outputs.front()});
    QVERIFY(values.contains(QStringLiteral("Ion")));
    QVERIFY(values.contains(QStringLiteral("Germany")));
    QVERIFY(values.contains(QStringLiteral("/Yes")));
    QVERIFY2(values.contains(QStringLiteral("AP 5")), qPrintable(values));

    QJsonObject readOnly = plan;
    readOnly.insert(QStringLiteral("values"),
                    QJsonObject{{QStringLiteral("Locked"), QStringLiteral("changed")}});
    const OperationResult locked = runTool(
        QStringLiteral("run_web_tool.py"),
        {QStringLiteral("secure.py"), QStringLiteral("fill_forms")}, readOnly,
        {source}, QStringLiteral("typed-form-locked.pdf"),
        QStringLiteral("typed-forms-locked"));
    QVERIFY(!locked.ok);
    QVERIFY2(locked.errorMessage.contains(QStringLiteral("read-only")),
             qPrintable(locked.errorMessage));

    QJsonObject required = plan;
    required.insert(QStringLiteral("values"),
                    QJsonObject{{QStringLiteral("Needed"), QStringLiteral("  ")}});
    const OperationResult missing = runTool(
        QStringLiteral("run_web_tool.py"),
        {QStringLiteral("secure.py"), QStringLiteral("fill_forms")}, required,
        {source}, QStringLiteral("typed-form-required.pdf"),
        QStringLiteral("typed-forms-required"));
    QVERIFY(!missing.ok);
    QVERIFY2(missing.errorMessage.contains(QStringLiteral("required")),
             qPrintable(missing.errorMessage));

    QJsonObject invalid = plan;
    invalid.insert(QStringLiteral("values"),
                   QJsonObject{{QStringLiteral("Country"), QStringLiteral("France")}});
    const OperationResult rejected = runTool(
        QStringLiteral("run_web_tool.py"),
        {QStringLiteral("secure.py"), QStringLiteral("fill_forms")}, invalid,
        {source}, QStringLiteral("typed-form-invalid.pdf"),
        QStringLiteral("typed-forms-invalid"));
    QVERIFY(!rejected.ok);
    QVERIFY2(rejected.errorMessage.contains(QStringLiteral("valid option")),
             qPrintable(rejected.errorMessage));
}

void TestDocumentTools::sanitizesSensitiveStructures()
{
    const QString source = m_output->filePath(QStringLiteral("sensitive.pdf"));
    const QString prepared = runPython(
        QStringLiteral("import pikepdf,sys;p=pikepdf.open(sys.argv[1]);"
                       "p.docinfo['/Author']='Private Person';"
                       "p.Root['/OpenAction']=pikepdf.Dictionary({'/S':'/JavaScript',"
                       "'/JS':'app.alert(1)'});"
                       "p.Root['/AA']=pikepdf.Dictionary({'/WC':pikepdf.Dictionary("
                       "{'/S':'/JavaScript','/JS':'app.alert(2)'})});"
                       "p.Root['/AF']=pikepdf.Array();"
                       "p.save(sys.argv[2])"),
        {fixturePath(QStringLiteral("form.pdf")), source});
    QVERIFY2(prepared.isEmpty(), qPrintable(prepared));
    QVERIFY(QFileInfo::exists(source));
    const QByteArray sourceHash = hashFile(source);

    QJsonObject plan;
    plan.insert(QStringLiteral("input"), source);
    plan.insert(QStringLiteral("remove_forms"), true);
    plan.insert(QStringLiteral("remove_annotations"), false);
    const OperationResult result = runTool(
        QStringLiteral("run_web_tool.py"),
        {QStringLiteral("secure.py"), QStringLiteral("sanitize")}, plan, {source},
        QStringLiteral("sanitized.pdf"), QStringLiteral("sanitize"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QVERIFY(qpdfCheck(result.outputs.front()));
    const QString structure = runPython(
        QStringLiteral("import pikepdf,sys\n"
                       "p=pikepdf.open(sys.argv[1])\n"
                       "root=p.Root\n"
                       "print('INFO', '/Info' in p.trailer)\n"
                       "print('XMP', '/Metadata' in root)\n"
                       "for key in ('/OpenAction','/AA','/AF','/Names','/Perms','/Outlines','/AcroForm'):\n"
                       "    print(key, key in root)\n"
                       "widgets=sum(1 for page in p.pages for a in (page.obj.get('/Annots') or []) "
                       "if str(a.get('/Subtype',''))=='/Widget')\n"
                       "print('WIDGETS', widgets)"),
        {result.outputs.front()});
    QVERIFY(structure.contains(QStringLiteral("INFO False")));
    QVERIFY(structure.contains(QStringLiteral("XMP False")));
    QVERIFY(structure.contains(QStringLiteral("/OpenAction False")));
    QVERIFY(structure.contains(QStringLiteral("/AA False")));
    QVERIFY(structure.contains(QStringLiteral("/AF False")));
    QVERIFY(structure.contains(QStringLiteral("/AcroForm False")));
    QVERIFY(structure.contains(QStringLiteral("WIDGETS 0")));
    QVERIFY(extracted(result.outputs.front(), 0).contains(
        QStringLiteral("Form")));
    QCOMPARE(hashFile(source), sourceHash);
}

void TestDocumentTools::redactsTerms()
{
    const QString source = fixturePath(QStringLiteral("simple.pdf"));
    const QByteArray sourceHash = hashFile(source);
    QJsonObject plan;
    plan.insert(QStringLiteral("input"), source);
    plan.insert(QStringLiteral("pages"),
                QJsonArray{QJsonObject{
                    {QStringLiteral("page"), 1},
                    {QStringLiteral("rects"),
                     QJsonArray{QJsonObject{
                         {QStringLiteral("x"), 0.08}, {QStringLiteral("y"), 0.06},
                         {QStringLiteral("w"), 0.8}, {QStringLiteral("h"), 0.13}}}}}});
    plan.insert(QStringLiteral("terms"),
                QJsonArray{QStringLiteral("Page one heading")});
    plan.insert(QStringLiteral("dpi"), 150);
    plan.insert(QStringLiteral("sanitize"), true);
    const OperationResult result = runTool(
        QStringLiteral("run_web_tool.py"), {QStringLiteral("redact.py")}, plan,
        {source}, QStringLiteral("redacted.pdf"), QStringLiteral("redact"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QVERIFY(qpdfCheck(result.outputs.front()));
    const QString pdftotext = QStandardPaths::findExecutable(QStringLiteral("pdftotext"));
    QVERIFY(!pdftotext.isEmpty());
    QProcess text;
    text.start(pdftotext, {QStringLiteral("-f"), QStringLiteral("1"), QStringLiteral("-l"),
                           QStringLiteral("1"), result.outputs.front(), QStringLiteral("-")});
    QVERIFY(text.waitForFinished(30000));
    QCOMPARE(text.exitStatus(), QProcess::NormalExit);
    QCOMPARE(text.exitCode(), 0);
    QVERIFY(text.readAllStandardOutput().trimmed().isEmpty());
    QPdfDocument raster;
    QCOMPARE(raster.load(result.outputs.front()), QPdfDocument::Error::None);
    const QImage page = raster.render(0, QSize(595, 842));
    QVERIFY(!page.isNull());
    QVERIFY(qGray(page.pixel(300, 100)) < 20);
    QVERIFY(qGray(page.pixel(25, 100)) > 235);
    QVERIFY(extracted(result.outputs.front(), 1).contains(
        QStringLiteral("Page two heading")));
    QCOMPARE(hashFile(source), sourceHash);
}

void TestDocumentTools::redactionKeepsUnselectedPageStructures()
{
    const QString annotated = m_output->filePath(QStringLiteral("redaction-structures.pdf"));
    const QString prepared = runPython(QStringLiteral(
        "import pikepdf, sys\n"
        "with pikepdf.open(sys.argv[1]) as pdf:\n"
        "    pdf.docinfo['/Title'] = 'Synthetic catalog title'\n"
        "    pdf.attachments['catalog.txt'] = b'catalog attachment'\n"
        "    for p in pdf.pages[:2]:\n"
        "        p.obj['/Annots'] = pikepdf.Array([pdf.make_indirect(pikepdf.Dictionary(\n"
        "            Type=pikepdf.Name.Annot, Subtype=pikepdf.Name.Text,\n"
        "            Rect=pikepdf.Array([60, 120, 80, 140]), Contents='Synthetic page note'))])\n"
        "    pdf.save(sys.argv[2])\n"
        "print('ready')\n"), {fixturePath(QStringLiteral("simple.pdf")), annotated});
    QCOMPARE(prepared.trimmed(), QStringLiteral("ready"));
    const QByteArray before = hashFile(annotated);
    const QJsonObject plan{
        {QStringLiteral("input"), annotated},
        {QStringLiteral("pages"), QJsonArray{QJsonObject{
            {QStringLiteral("page"), 1},
            {QStringLiteral("rects"), QJsonArray{QJsonObject{
                {QStringLiteral("x"), 0.05}, {QStringLiteral("y"), 0.05},
                {QStringLiteral("w"), 0.9}, {QStringLiteral("h"), 0.15}}}}}}}
    };
    const OperationResult result = runTool(
        QStringLiteral("run_web_tool.py"), {QStringLiteral("redact.py")}, plan, {annotated},
        QStringLiteral("structures.pdf"), QStringLiteral("redaction-structures"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QCOMPARE(result.outputs.size(), 1);
    QVERIFY(qpdfCheck(result.outputs.front()));
    QCOMPARE(runPython(QStringLiteral(
        "import pikepdf, sys\n"
        "with pikepdf.open(sys.argv[1]) as pdf:\n"
        "    assert not pdf.attachments\n"
        "    assert str(pdf.docinfo.get('/Title', '')) != 'Synthetic catalog title'\n"
        "    assert '/Annots' not in pdf.pages[0].obj\n"
        "    assert str(pdf.pages[1].obj['/Annots'][0]['/Contents']) == 'Synthetic page note'\n"
        "print('verified')\n"), result.outputs).trimmed(), QStringLiteral("verified"));
    QVERIFY(extracted(result.outputs.front(), 1).contains(QStringLiteral("Page two heading")));
    QCOMPARE(hashFile(annotated), before);
}

void TestDocumentTools::refusesToPublishAnEmptyRedaction()
{
    const QString source = fixturePath(QStringLiteral("simple.pdf"));
    const QByteArray before = hashFile(source);
    const QJsonObject plan{
        {QStringLiteral("input"), source},
        {QStringLiteral("pages"), QJsonArray{}},
    };
    const OperationResult result = runTool(
        QStringLiteral("run_web_tool.py"), {QStringLiteral("redact.py")}, plan,
        {source}, QStringLiteral("redacted.pdf"), QStringLiteral("redaction-empty"));
    QVERIFY(!result.ok);
    QVERIFY(result.outputs.isEmpty());
    QVERIFY(QDir(outputDir(QStringLiteral("redaction-empty"))).isEmpty());
    QCOMPARE(hashFile(source), before);
}

void TestDocumentTools::comparesTextDocuments()
{
    const QString left = fixturePath(QStringLiteral("simple.pdf"));
    const QString right = fixturePath(QStringLiteral("multirun.pdf"));
    QJsonObject plan;
    plan.insert(QStringLiteral("left_pdf"), left);
    plan.insert(QStringLiteral("right_pdf"), right);
    const QString json = m_output->filePath(QStringLiteral("compare.json"));
    const QString html = m_output->filePath(QStringLiteral("compare.html"));
    plan.insert(QStringLiteral("json_output"), json);
    plan.insert(QStringLiteral("html_output"), html);
    const OperationResult result = runTool(
        QStringLiteral("compare_text.py"), {}, plan, {left, right},
        QStringLiteral("compare.json"), QStringLiteral("compare"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QString publishedJson;
    QString publishedHtml;
    for (const QString &output : result.outputs) {
        if (output.endsWith(QStringLiteral(".json")))
            publishedJson = output;
        else if (output.endsWith(QStringLiteral(".html")))
            publishedHtml = output;
    }
    QVERIFY(!publishedJson.isEmpty());
    QVERIFY(!publishedHtml.isEmpty());
    QFile report(publishedJson);
    QVERIFY(report.open(QIODevice::ReadOnly));
    const QJsonObject object = QJsonDocument::fromJson(report.readAll()).object();
    QVERIFY(!object.value(QStringLiteral("identical")).toBool());
    QVERIFY(object.value(QStringLiteral("changed")).toInt() > 0 ||
            object.value(QStringLiteral("removed")).toInt() > 0);

    QJsonObject samePlan = plan;
    samePlan.insert(QStringLiteral("right_pdf"), left);
    const QString sameJson = m_output->filePath(QStringLiteral("same.json"));
    samePlan.insert(QStringLiteral("json_output"), sameJson);
    samePlan.insert(QStringLiteral("html_output"),
                    m_output->filePath(QStringLiteral("same.html")));
    const OperationResult same = runTool(
        QStringLiteral("compare_text.py"), {}, samePlan, {left, left},
        QStringLiteral("same.json"), QStringLiteral("compare-same"));
    QVERIFY2(same.ok, qPrintable(same.errorMessage));
    QString samePublished;
    for (const QString &output : same.outputs) {
        if (output.endsWith(QStringLiteral(".json")))
            samePublished = output;
    }
    QVERIFY(!samePublished.isEmpty());
    QFile sameFile(samePublished);
    QVERIFY(sameFile.open(QIODevice::ReadOnly));
    QVERIFY(QJsonDocument::fromJson(sameFile.readAll())
                .object()
                .value(QStringLiteral("identical"))
                .toBool());
}

void TestDocumentTools::imposesNup()
{
    const QString source = fixturePath(QStringLiteral("simple.pdf"));
    QJsonObject plan;
    plan.insert(QStringLiteral("input"), source);
    plan.insert(QStringLiteral("mode"), QStringLiteral("nup"));
    plan.insert(QStringLiteral("cols"), 2);
    plan.insert(QStringLiteral("rows"), 2);
    plan.insert(QStringLiteral("page_size"), QStringLiteral("a4"));
    plan.insert(QStringLiteral("margin_mm"), 8);
    plan.insert(QStringLiteral("gap_mm"), 6);
    const OperationResult result = runTool(
        QStringLiteral("run_web_tool.py"), {QStringLiteral("impose.py")}, plan,
        {source}, QStringLiteral("nup.pdf"), QStringLiteral("nup"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QVERIFY(qpdfCheck(result.outputs.front()));
    QPdfDocument document;
    document.load(result.outputs.front());
    QTRY_COMPARE(document.status(), QPdfDocument::Status::Ready);
    QCOMPARE(document.pageCount(), 1);
    QVERIFY(qAbs(document.pagePointSize(0).width() - 595.28) < 1.0);
    QVERIFY(qAbs(document.pagePointSize(0).height() - 841.89) < 1.0);
}

void TestDocumentTools::imposesBooklet()
{
    const QString source = fixturePath(QStringLiteral("simple.pdf"));
    QJsonObject plan;
    plan.insert(QStringLiteral("input"), source);
    plan.insert(QStringLiteral("mode"), QStringLiteral("booklet"));
    plan.insert(QStringLiteral("page_size"), QStringLiteral("a4"));
    plan.insert(QStringLiteral("landscape"), true);
    plan.insert(QStringLiteral("margin_mm"), 8);
    plan.insert(QStringLiteral("gap_mm"), 6);
    const OperationResult result = runTool(
        QStringLiteral("run_web_tool.py"), {QStringLiteral("impose.py")}, plan,
        {source}, QStringLiteral("booklet.pdf"), QStringLiteral("booklet"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QVERIFY(qpdfCheck(result.outputs.front()));
    QPdfDocument document;
    document.load(result.outputs.front());
    QTRY_COMPARE(document.status(), QPdfDocument::Status::Ready);
    QCOMPARE(document.pageCount(), 2);
    const QString first = document.getAllText(0).text();
    const QString second = document.getAllText(1).text();
    QVERIFY(first.contains(QStringLiteral("Page one heading")));
    QVERIFY(second.contains(QStringLiteral("Page two heading")));
    QVERIFY(second.contains(QStringLiteral("Page three heading")));
}

void TestDocumentTools::encryptsAndDecrypts()
{
    const QString source = fixturePath(QStringLiteral("simple.pdf"));
    QJsonObject encryptPlan;
    encryptPlan.insert(QStringLiteral("input"), source);
    encryptPlan.insert(QStringLiteral("user_password"), QStringLiteral("acceptance"));
    encryptPlan.insert(QStringLiteral("owner_password"), QStringLiteral("owner"));
    const OperationResult encrypted = runTool(
        QStringLiteral("run_web_tool.py"),
        {QStringLiteral("secure.py"), QStringLiteral("encrypt")}, encryptPlan,
        {source}, QStringLiteral("encrypted.pdf"), QStringLiteral("encrypt"));
    QVERIFY2(encrypted.ok, qPrintable(encrypted.errorMessage));
    const QString qpdf = QStandardPaths::findExecutable(QStringLiteral("qpdf"));
    QProcess check;
    check.start(qpdf, {QStringLiteral("--show-encryption"),
                       encrypted.outputs.front()});
    QVERIFY(check.waitForFinished(30000));
    const QString encryption = QString::fromUtf8(check.readAllStandardOutput());
    QVERIFY2(encryption.contains(QStringLiteral("R =")), qPrintable(encryption));

    QJsonObject decryptPlan;
    decryptPlan.insert(QStringLiteral("input"), encrypted.outputs.front());
    decryptPlan.insert(QStringLiteral("password"), QStringLiteral("acceptance"));
    const OperationResult decrypted = runTool(
        QStringLiteral("run_web_tool.py"),
        {QStringLiteral("secure.py"), QStringLiteral("decrypt")}, decryptPlan,
        {encrypted.outputs.front()}, QStringLiteral("decrypted.pdf"),
        QStringLiteral("decrypt"));
    QVERIFY2(decrypted.ok, qPrintable(decrypted.errorMessage));
    QVERIFY(extracted(decrypted.outputs.front(), 0).contains(
        QStringLiteral("Page one heading")));
}

void TestDocumentTools::extractsAttachments()
{
    const QString source = m_output->filePath(QStringLiteral("attachments.pdf"));
    QProcess generator;
    generator.start(HelperRuntime::instance().pythonPath(),
                    {QStringLiteral(DOCFORGE_SOURCE_DIR) +
                         QStringLiteral("/tests/fixtures/generate_attachments.py"),
                     source});
    QVERIFY(generator.waitForFinished(30000));
    QCOMPARE(generator.exitCode(), 0);
    const QString directory = outputDir(QStringLiteral("attachments-out"));
    QJsonObject plan;
    plan.insert(QStringLiteral("input"), source);
    plan.insert(QStringLiteral("output_dir"), directory);
    const OperationResult result = runTool(
        QStringLiteral("run_web_tool.py"), {QStringLiteral("attachments.py")},
        plan, {source}, QStringLiteral("attachments.txt"),
        QStringLiteral("attachments"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QVERIFY(!result.outputs.isEmpty());
    QFile attachment(result.outputs.front());
    QVERIFY(attachment.open(QIODevice::ReadOnly));
    QVERIFY(attachment.readAll().contains("DocForge attachment content"));
}

void TestDocumentTools::managesAttachments()
{
    const QString source = m_output->filePath(QStringLiteral("managed-attachments.pdf"));
    QProcess generator;
    generator.start(HelperRuntime::instance().pythonPath(),
                    {QStringLiteral(DOCFORGE_SOURCE_DIR) +
                         QStringLiteral("/tests/fixtures/generate_attachments.py"),
                     source});
    QVERIFY(generator.waitForFinished(30000));
    QCOMPARE(generator.exitCode(), 0);
    const QString local = m_output->filePath(QStringLiteral("added.txt"));
    QFile localFile(local);
    QVERIFY(localFile.open(QIODevice::WriteOnly));
    localFile.write("Added attachment content");
    localFile.close();

    QJsonObject addPlan;
    addPlan.insert(QStringLiteral("input"), source);
    addPlan.insert(QStringLiteral("action"), QStringLiteral("add"));
    addPlan.insert(QStringLiteral("files"), QJsonArray{local});
    const OperationResult added = runTool(
        QStringLiteral("attachments.py"), {}, addPlan, {source},
        QStringLiteral("with-attachment.pdf"), QStringLiteral("attach-add"));
    QVERIFY2(added.ok, qPrintable(added.errorMessage));
    QVERIFY(qpdfCheck(added.outputs.front()));
    QJsonObject inspection;
    QString error;
    QVERIFY(InspectionService::inspect(added.outputs.front(), &inspection, &error));
    QCOMPARE(inspection.value(QStringLiteral("attachments")).toArray().size(), 2);

    const QString extraction = m_output->filePath(QStringLiteral("selected-extract"));
    QJsonObject extractPlan;
    extractPlan.insert(QStringLiteral("input"), added.outputs.front());
    extractPlan.insert(QStringLiteral("action"), QStringLiteral("extract"));
    extractPlan.insert(QStringLiteral("output_dir"), extraction);
    extractPlan.insert(QStringLiteral("names"), QJsonArray{QStringLiteral("added.txt")});
    const OperationResult extracted = runTool(
        QStringLiteral("attachments.py"), {}, extractPlan, {added.outputs.front()},
        QStringLiteral("attachment.txt"), QStringLiteral("attach-extract"));
    QVERIFY2(extracted.ok, qPrintable(extracted.errorMessage));
    QString extractedFile;
    for (const QString &output : extracted.outputs)
        if (output.endsWith(QStringLiteral("added.txt")))
            extractedFile = output;
    QVERIFY(!extractedFile.isEmpty());
    QFile extractedData(extractedFile);
    QVERIFY(extractedData.open(QIODevice::ReadOnly));
    QCOMPARE(extractedData.readAll(), QByteArray("Added attachment content"));

    QJsonObject removePlan;
    removePlan.insert(QStringLiteral("input"), added.outputs.front());
    removePlan.insert(QStringLiteral("action"), QStringLiteral("remove"));
    removePlan.insert(QStringLiteral("names"), QJsonArray{QStringLiteral("added.txt")});
    const OperationResult removed = runTool(
        QStringLiteral("attachments.py"), {}, removePlan, {added.outputs.front()},
        QStringLiteral("without-attachment.pdf"), QStringLiteral("attach-remove"));
    QVERIFY2(removed.ok, qPrintable(removed.errorMessage));
    QVERIFY(InspectionService::inspect(removed.outputs.front(), &inspection, &error));
    QCOMPARE(inspection.value(QStringLiteral("attachments")).toArray().size(), 1);
    QVERIFY(inspection.value(QStringLiteral("attachments")).toArray()
                .first().toObject().value(QStringLiteral("name")).toString()
                .contains(QStringLiteral("note.txt")));

    JobManager jobs(nullptr, *m_capabilities);
    AttachmentManagerDialog dialog(&jobs, source, m_output->path());
    QTRY_VERIFY_WITH_TIMEOUT(dialog.loaded(), 30000);
    QCOMPARE(dialog.attachmentCount(), 1);
}

void TestDocumentTools::editsExistingImages()
{
    const QString source = m_output->filePath(QStringLiteral("images.pdf"));
    QProcess generator;
    generator.start(HelperRuntime::instance().pythonPath(),
                    {QStringLiteral(DOCFORGE_SOURCE_DIR) +
                         QStringLiteral("/tests/fixtures/generate_images.py"),
                     source});
    QVERIFY(generator.waitForFinished(30000));
    QCOMPARE(generator.exitCode(), 0);
    QVERIFY(QFileInfo::exists(source + QStringLiteral(".shared.pdf")));
    const QByteArray sourceHash = hashFile(source);

    const ImageListResult list = ImageService::list(source);
    QVERIFY2(list.ok, qPrintable(list.error));
    QCOMPARE(list.images.size(), 1);
    const QJsonObject image = list.images.first().toObject();
    QCOMPARE(image.value(QStringLiteral("width")).toInt(), 200);
    QCOMPARE(image.value(QStringLiteral("height")).toInt(), 100);
    QVERIFY(image.value(QStringLiteral("editable_transform")).toBool());
    QVERIFY(!image.value(QStringLiteral("shared")).toBool());

    const ImageListResult sharedList =
        ImageService::list(source + QStringLiteral(".shared.pdf"));
    QVERIFY(sharedList.ok);
    QCOMPARE(sharedList.images.size(), 2);
    QVERIFY(sharedList.images.first().toObject()
                .value(QStringLiteral("shared")).toBool());

    const QString green = m_output->filePath(QStringLiteral("green.png"));
    QImage greenImage(200, 100, QImage::Format_RGB32);
    greenImage.fill(QColor(0x1f, 0xa0, 0x50));
    QVERIFY(greenImage.save(green));
    QJsonObject replacePlan;
    replacePlan.insert(QStringLiteral("input"), source);
    replacePlan.insert(QStringLiteral("action"), QStringLiteral("replace"));
    replacePlan.insert(QStringLiteral("page"), 0);
    replacePlan.insert(QStringLiteral("occurrence"), 0);
    replacePlan.insert(QStringLiteral("image"), green);
    const OperationResult replaced = runTool(
        QStringLiteral("images.py"), {}, replacePlan, {source},
        QStringLiteral("images-replaced.pdf"), QStringLiteral("image-replace"));
    QVERIFY2(replaced.ok, qPrintable(replaced.errorMessage));
    QVERIFY(qpdfCheck(replaced.outputs.front()));
    const ImageListResult afterReplace = ImageService::list(replaced.outputs.front());
    QCOMPARE(afterReplace.images.size(), 1);
    QCOMPARE(afterReplace.images.first().toObject()
                 .value(QStringLiteral("rect")).toArray(),
             image.value(QStringLiteral("rect")).toArray());

    QJsonObject transformPlan;
    transformPlan.insert(QStringLiteral("input"), source);
    transformPlan.insert(QStringLiteral("action"), QStringLiteral("transform"));
    transformPlan.insert(QStringLiteral("page"), 0);
    transformPlan.insert(QStringLiteral("occurrence"), 0);
    transformPlan.insert(QStringLiteral("x"), 50);
    transformPlan.insert(QStringLiteral("y"), 200);
    transformPlan.insert(QStringLiteral("w"), 120);
    transformPlan.insert(QStringLiteral("h"), 60);
    transformPlan.insert(QStringLiteral("rotation"), 0);
    const OperationResult transformed = runTool(
        QStringLiteral("images.py"), {}, transformPlan, {source},
        QStringLiteral("images-transformed.pdf"), QStringLiteral("image-transform"));
    QVERIFY2(transformed.ok, qPrintable(transformed.errorMessage));
    QVERIFY(qpdfCheck(transformed.outputs.front()));
    const ImageListResult afterTransform =
        ImageService::list(transformed.outputs.front());
    const QJsonArray rect = afterTransform.images.first().toObject()
                                .value(QStringLiteral("rect")).toArray();
    QVERIFY(qAbs(rect.at(0).toDouble() - 50.0) < 0.5);
    QVERIFY(qAbs(rect.at(1).toDouble() - 200.0) < 0.5);
    QVERIFY(qAbs(rect.at(2).toDouble() - 120.0) < 0.5);
    QVERIFY(qAbs(rect.at(3).toDouble() - 60.0) < 0.5);

    const QString extraction = m_output->filePath(QStringLiteral("image-extract"));
    QJsonObject extractPlan;
    extractPlan.insert(QStringLiteral("input"), source);
    extractPlan.insert(QStringLiteral("action"), QStringLiteral("extract"));
    extractPlan.insert(QStringLiteral("output_dir"), extraction);
    extractPlan.insert(QStringLiteral("items"), QJsonArray{image});
    const OperationResult extractedImage = runTool(
        QStringLiteral("images.py"), {}, extractPlan, {source},
        QStringLiteral("image.png"), QStringLiteral("image-extract"));
    QVERIFY2(extractedImage.ok, qPrintable(extractedImage.errorMessage));
    QVERIFY(!extractedImage.outputs.isEmpty());
    QVERIFY(QFileInfo(extractedImage.outputs.front()).size() > 0);

    JobManager jobs(nullptr, *m_capabilities);
    ImageEditDialog dialog(&jobs, source, m_output->path());
    QTRY_VERIFY_WITH_TIMEOUT(dialog.loaded(), 30000);
    QCOMPARE(dialog.imageCount(), 1);
    QCOMPARE(hashFile(source), sourceHash);
}

void TestDocumentTools::reconstructsFlowingDocument()
{
    const ReconstructionResult result = ReconstructionService::reconstruct(
        fixturePath(QStringLiteral("simple.pdf")));
    QVERIFY2(result.ok, qPrintable(result.error));
    QCOMPARE(result.pages, 3);
    QVERIFY(result.headings >= 1);
    QVERIFY(result.paragraphs >= 1);
    QVERIFY(result.html.contains(QStringLiteral("Page one heading")));
    QVERIFY(result.html.contains(QStringLiteral("page-break-before")));
    QVERIFY(result.html.contains(QStringLiteral("<h2>")) ||
            result.html.contains(QStringLiteral("<h1>")));
    QVERIFY(!result.warnings.isEmpty());
}

void TestDocumentTools::comparesVisualDocuments()
{
    const QString left = fixturePath(QStringLiteral("simple.pdf"));
    const QString right = fixturePath(QStringLiteral("rotated.pdf"));
    const QString json = m_output->filePath(QStringLiteral("visual.json"));
    const QString html = m_output->filePath(QStringLiteral("visual.html"));
    QJsonObject plan;
    plan.insert(QStringLiteral("left_pdf"), left);
    plan.insert(QStringLiteral("right_pdf"), right);
    plan.insert(QStringLiteral("json_output"), json);
    plan.insert(QStringLiteral("html_output"), html);
    plan.insert(QStringLiteral("tolerance"), 3);
    const OperationResult result = runTool(
        QStringLiteral("run_web_tool.py"), {QStringLiteral("visualdiff.py")},
        plan, {left, right}, QStringLiteral("visual.json"),
        QStringLiteral("visual"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QString publishedJson;
    QString publishedHtml;
    for (const QString &output : result.outputs) {
        if (output.endsWith(QStringLiteral(".json")))
            publishedJson = output;
        else if (output.endsWith(QStringLiteral(".html")))
            publishedHtml = output;
    }
    QVERIFY(!publishedJson.isEmpty());
    QVERIFY(!publishedHtml.isEmpty());
    QFile report(publishedJson);
    QVERIFY(report.open(QIODevice::ReadOnly));
    const QJsonObject object = QJsonDocument::fromJson(report.readAll()).object();
    const QJsonObject summary =
        object.value(QStringLiteral("summary")).toObject();
    QVERIFY(!summary.isEmpty());
    QCOMPARE(object.value(QStringLiteral("pages")).toArray().size(), 3);
    QVERIFY(summary.value(QStringLiteral("left_pages")).toInt() >= 1);
    QVERIFY(summary.value(QStringLiteral("changed")).toInt() > 0 ||
            summary.value(QStringLiteral("removed")).toInt() > 0 ||
            summary.value(QStringLiteral("added")).toInt() > 0);
}

void TestDocumentTools::publishesThroughDocumentToolsDialog()
{
    QTemporaryDir databaseDir;
    QVERIFY(databaseDir.isValid());
    Database database;
    QString error;
    QVERIFY(database.open(databaseDir.filePath(QStringLiteral("tools.db")), &error));
    JobManager jobs(&database, *m_capabilities);
    DocumentToolsDialog dialog(&jobs, fixturePath(QStringLiteral("simple.pdf")),
                               m_output->path(), 3);
    QCOMPARE(dialog.tabCount(), 6);
    auto *tabs = dialog.findChild<QTabWidget *>(
        QStringLiteral("DocumentToolsTabs"));
    QVERIFY(tabs);
    QStringList titles;
    for (int index = 0; index < tabs->count(); ++index)
        titles.append(tabs->tabText(index));
    QVERIFY(titles.contains(QStringLiteral("OCR")));
    QVERIFY(titles.contains(QStringLiteral("Convert")));
    QVERIFY(titles.contains(QStringLiteral("Utilities")));

    QJsonObject plan;
    plan.insert(QStringLiteral("input"), fixturePath(QStringLiteral("simple.pdf")));
    plan.insert(QStringLiteral("profile"), QStringLiteral("2b"));
    const quint64 id = dialog.submitOperation(
        QStringLiteral("Dialog PDF/A"), QStringLiteral("run_web_tool.py"),
        {QStringLiteral("pdfa.py")}, plan,
        {fixturePath(QStringLiteral("simple.pdf"))},
        QStringLiteral("dialog-pdfa.pdf"), m_output->path());
    QVERIFY(id != 0);
    JobInfo info;
    QVERIFY(test::waitForJob(&jobs, id, &info));
    QCOMPARE(info.state, JobState::Succeeded);
    QVERIFY(!info.outputs.isEmpty());
    QVERIFY(qpdfCheck(info.outputs.front()));
    QCOMPARE(info.title, QStringLiteral("Dialog PDF/A"));
    auto *status = dialog.findChild<QLabel *>(
        QStringLiteral("DocumentToolsStatus"));
    QVERIFY(status);
    QVERIFY(status->text().contains(QStringLiteral("Completed")));
}

void TestDocumentTools::avoidsOverwritingExistingOutputs()
{
    const QString directory = outputDir(QStringLiteral("no-overwrite"));
    const QString existing = QDir(directory).filePath(QStringLiteral("result.pdf"));
    QFile sentinel(existing);
    QVERIFY(sentinel.open(QIODevice::WriteOnly));
    sentinel.write("sentinel content");
    sentinel.close();
    const QString source = fixturePath(QStringLiteral("simple.pdf"));
    QJsonObject plan;
    plan.insert(QStringLiteral("input"), source);
    plan.insert(QStringLiteral("profile"), QStringLiteral("2b"));
    const OperationResult result = runTool(
        QStringLiteral("run_web_tool.py"), {QStringLiteral("pdfa.py")}, plan,
        {source}, QStringLiteral("result.pdf"), QStringLiteral("no-overwrite"));
    QVERIFY2(result.ok, qPrintable(result.errorMessage));
    QCOMPARE(result.outputs.size(), 1);
    QVERIFY(result.outputs.front() != existing);
    QFile preserved(existing);
    QVERIFY(preserved.open(QIODevice::ReadOnly));
    QCOMPARE(preserved.readAll(), QByteArray("sentinel content"));
    QVERIFY(qpdfCheck(result.outputs.front()));
}

void TestDocumentTools::reportsHelperFailureDetail()
{
    const QString source = fixturePath(QStringLiteral("simple.pdf"));
    QJsonObject plan;
    plan.insert(QStringLiteral("input"), source);
    plan.insert(QStringLiteral("mode"), QStringLiteral("not-a-mode"));
    const OperationResult result = runTool(
        QStringLiteral("run_web_tool.py"), {QStringLiteral("pdf_to_docx.py")},
        plan, {source}, QStringLiteral("bad.docx"), QStringLiteral("helper-error"));
    QVERIFY(!result.ok);
    QVERIFY2(result.errorMessage.contains(QStringLiteral("unsupported conversion mode")),
             qPrintable(result.errorMessage));
}

void TestDocumentTools::inspectsTechnicalStructure()
{
    QJsonObject inspection;
    QString error;
    QVERIFY2(InspectionService::inspect(fixturePath(QStringLiteral("form.pdf")),
                                        &inspection, &error),
             qPrintable(error));
    QCOMPARE(inspection.value(QStringLiteral("page_count")).toInt(), 1);
    QCOMPARE(inspection.value(QStringLiteral("pdf_version")).toString(),
             QStringLiteral("1.7"));
    QVERIFY(!inspection.value(QStringLiteral("fonts")).toArray().isEmpty());
    QCOMPARE(inspection.value(QStringLiteral("form_fields")).toArray().size(), 1);
    QVERIFY(inspection.value(QStringLiteral("signatures")).isArray());
    QVERIFY(!inspection.value(QStringLiteral("encrypted")).toBool());

    TechnicalInspectorDialog dialog(fixturePath(QStringLiteral("form.pdf")));
    QTRY_VERIFY_WITH_TIMEOUT(dialog.loaded(), 30000);
    QVERIFY(dialog.topLevelCount() >= 5);
}

void TestDocumentTools::fillsFormsThroughDialog()
{
    QTemporaryDir databaseDir;
    QVERIFY(databaseDir.isValid());
    Database database;
    QString error;
    QVERIFY(database.open(databaseDir.filePath(QStringLiteral("forms.db")), &error));
    JobManager jobs(&database, *m_capabilities);
    FormDialog dialog(&jobs, fixturePath(QStringLiteral("form.pdf")),
                      m_output->path());
    QTRY_VERIFY_WITH_TIMEOUT(dialog.loaded(), 30000);
    QVERIFY(dialog.fieldCount() >= 1);
    auto *table = dialog.findChild<QTableWidget *>(
        QStringLiteral("FormFieldTable"));
    QVERIFY(table);
    bool found = false;
    for (int row = 0; row < table->rowCount(); ++row) {
        if (table->item(row, 0)->text() == QStringLiteral("Name")) {
            table->item(row, 2)->setText(QStringLiteral("Dialog Ștefan"));
            found = true;
        }
    }
    QVERIFY(found);
    const QJsonObject values = dialog.values();
    QCOMPARE(values.value(QStringLiteral("Name")).toString(),
             QStringLiteral("Dialog Ștefan"));
    const QString target = m_output->filePath(QStringLiteral("dialog-form.pdf"));
    const quint64 job = dialog.submitTo(target, false, &error);
    QVERIFY2(job != 0, qPrintable(error));
    JobInfo info;
    QVERIFY(test::waitForJob(&jobs, job, &info));
    QCOMPARE(info.state, JobState::Succeeded);
    QCOMPARE(info.outputs.size(), 1);
    const QString value = runPython(
        QStringLiteral("import pikepdf,sys;p=pikepdf.open(sys.argv[1]);"
                       "print(str(p.Root.AcroForm.Fields[0].get('/V','')))"),
        {info.outputs.front()});
    QVERIFY(value.contains(QStringLiteral("Dialog")));
}

QTEST_MAIN(TestDocumentTools)

#include "tst_documenttools.moc"

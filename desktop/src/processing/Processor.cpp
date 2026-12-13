#include "processing/Processor.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTemporaryFile>

#include <qpdf/QPDF.hh>
#include <qpdf/QPDFExc.hh>
#include <qpdf/QPDFObjectHandle.hh>
#include <qpdf/QPDFPageDocumentHelper.hh>
#include <qpdf/QPDFWriter.hh>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <stdexcept>

#ifdef Q_OS_LINUX
#include <fcntl.h>
#include <linux/fs.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <cerrno>
#endif

#include "core/PageSelection.h"
#include "processing/HelperRuntime.h"

namespace df {
namespace {

class Failure : public std::runtime_error
{
public:
    Failure(const QString &code, const QString &message)
        : std::runtime_error(message.toStdString()), code(code), message(message)
    {
    }
    QString code;
    QString message;
};

[[noreturn]] void fail(const QString &code, const QString &message)
{
    throw Failure(code, message);
}

QString sanitizeFileName(const QString &name)
{
    QString value = name.trimmed();
    value.replace(QLatin1Char('/'), QLatin1Char('-'));
    value.replace(QLatin1Char('\\'), QLatin1Char('-'));
    static const QString forbidden = QStringLiteral("<>:\"|?*");
    for (const QChar character : forbidden)
        value.replace(character, QLatin1Char('-'));
    QString cleaned;
    cleaned.reserve(value.size());
    for (const QChar character : value) {
        if (character.unicode() >= 0x20 && character != QChar(0x7f))
            cleaned.append(character);
    }
    cleaned = cleaned.trimmed();
    while (cleaned.startsWith(QLatin1Char('.')))
        cleaned.remove(0, 1);
    if (cleaned.isEmpty())
        cleaned = QStringLiteral("output");
    return cleaned.left(180);
}

QString withExtension(const QString &name, const QString &extension)
{
    if (name.endsWith(extension, Qt::CaseInsensitive))
        return name;
    return name + extension;
}

bool samePath(const QString &first, const QString &second)
{
    const QFileInfo a(first);
    const QFileInfo b(second);
    const QString canonicalA = a.canonicalFilePath();
    const QString canonicalB = b.canonicalFilePath();
    if (!canonicalA.isEmpty() && !canonicalB.isEmpty())
        return canonicalA.compare(canonicalB,
                                  Qt::CaseSensitivity::CaseInsensitive) == 0;
    return a.absoluteFilePath().compare(b.absoluteFilePath(),
                                        Qt::CaseSensitivity::CaseInsensitive) == 0;
}

QString lastLine(const QString &text)
{
    const QStringList lines = text.trimmed().split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    if (lines.isEmpty())
        return QString();
    return lines.constLast().trimmed().left(400);
}

std::error_code publishFile(const QFileInfo &source, const QFileInfo &destination)
{
#ifdef Q_OS_LINUX
    const QByteArray from = QFile::encodeName(source.absoluteFilePath());
    const QByteArray to = QFile::encodeName(destination.absoluteFilePath());
    if (::syscall(SYS_renameat2, AT_FDCWD, from.constData(),
                  AT_FDCWD, to.constData(), RENAME_NOREPLACE) == 0)
        return {};
    const std::error_code renameError(errno, std::generic_category());
    if (renameError != std::errc::function_not_supported &&
        renameError != std::errc::operation_not_supported &&
        renameError != std::errc::invalid_argument)
        return renameError;
#endif
    std::error_code error;
    std::filesystem::create_hard_link(source.filesystemAbsoluteFilePath(),
                                      destination.filesystemAbsoluteFilePath(), error);
    return error;
}

void writeBlankPdf(const QString &path, double widthPt, double heightPt, int count)
{
    widthPt = std::clamp(widthPt, 36.0, 14400.0);
    heightPt = std::clamp(heightPt, 36.0, 14400.0);
    count = std::clamp(count, 1, 100);

    QList<QByteArray> objects;
    objects.append("<< /Type /Catalog /Pages 2 0 R >>");
    QByteArray kids;
    // Object 3 is the shared empty content stream; page objects follow.
    objects.append(QByteArray());
    objects.append("<< /Length 0 >>\nstream\n\nendstream");
    for (int index = 0; index < count; ++index) {
        const int pageObject = 4 + index;
        kids += QByteArray::number(pageObject) + " 0 R ";
        QByteArray page = "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 ";
        page += QByteArray::number(widthPt, 'f', 3);
        page += " ";
        page += QByteArray::number(heightPt, 'f', 3);
        page += "] /Resources << >> /Contents 3 0 R >>";
        objects.append(page);
    }
    objects[1] = "<< /Type /Pages /Kids [" + kids + "] /Count " +
                 QByteArray::number(count) + " >>";

    QByteArray data("%PDF-1.7\n%\xe2\xe3\xcf\xd3\n");
    QList<qint64> offsets;
    offsets.append(0);
    for (int index = 0; index < objects.size(); ++index) {
        offsets.append(data.size());
        data += QByteArray::number(index + 1) + " 0 obj\n" + objects.at(index) +
                "\nendobj\n";
    }
    const qint64 xrefAt = data.size();
    data += "xref\n0 " + QByteArray::number(objects.size() + 1) + "\n";
    data += "0000000000 65535 f \n";
    for (int index = 1; index <= objects.size(); ++index)
        data += QByteArray::number(offsets.at(index)).rightJustified(10, '0') +
                " 00000 n \n";
    data += "trailer\n<< /Size " + QByteArray::number(objects.size() + 1) +
            " /Root 1 0 R >>\nstartxref\n" + QByteArray::number(xrefAt) +
            "\n%%EOF\n";

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
        file.write(data) != data.size()) {
        fail(QStringLiteral("write_failed"),
             QCoreApplication::translate("Processor",
                                         "Cannot create a blank PDF page"));
    }
}

QString pageBase(const QString &baseName, const QString &suffix, int number,
                 int digits = 2)
{
    return QStringLiteral("%1%2-%3")
        .arg(baseName, suffix, QString::number(number).rightJustified(digits, QLatin1Char('0')));
}

int trailingNumber(const QString &name)
{
    int end = int(name.size());
    int begin = end;
    while (begin > 0 && name.at(begin - 1).isDigit())
        --begin;
    if (begin == end)
        return 0;
    return name.mid(begin, end - begin).toInt();
}

}  // namespace

QString Processor::publishStagedOutput(const QString &source, const QString &directory,
                                       const QString &name, const QStringList &inputs,
                                       bool allowSuffix)
{
    const QFileInfo staged(source);
    if (!staged.isFile() || staged.isSymLink() || staged.size() == 0)
        return {};
    const QString desired = allowSuffix ? sanitizeFileName(name) : QFileInfo(name).fileName();
    const QFileInfo info(desired);
    const QString stem = info.completeBaseName();
    const QString suffix = info.suffix().isEmpty()
                               ? QString()
                               : QStringLiteral(".") + info.suffix();
    const int attempts = allowSuffix ? 999 : 1;
    for (int attempt = 1; attempt <= attempts; ++attempt) {
        const QString candidate = QDir(directory).filePath(
            attempt == 1 ? desired
                         : QStringLiteral("%1 (%2)%3").arg(stem).arg(attempt).arg(suffix));
        if (std::ranges::any_of(inputs, [&](const QString &input) {
                return samePath(candidate, input);
            }))
            continue;
        const QFileInfo target(candidate);
        if (target.exists() || target.isSymLink())
            continue;

        const std::error_code error = publishFile(staged, target);
        if (!error)
            return candidate;
        if (error != std::errc::file_exists)
            return {};
    }
    return {};
}

QString Processor::suggestedBaseName(const QStringList &inputs)
{
    if (inputs.isEmpty())
        return QStringLiteral("document");
    const QString stem = QFileInfo(inputs.front()).completeBaseName();
    return stem.isEmpty() ? QStringLiteral("document") : stem;
}

namespace {

class ProcessorRun
{
public:
    ProcessorRun(const Capabilities &capabilities, const RunCallbacks &callbacks,
                 QStringList inputs, QString outputDir, QString baseName)
        : m_capabilities(capabilities),
          m_callbacks(callbacks),
          m_inputs(std::move(inputs)),
          m_outputDir(std::move(outputDir)),
          m_baseName(sanitizeFileName(baseName))
    {
    }

    OperationResult run(const Operation &operation)
    {
        QElapsedTimer timer;
        timer.start();
        OperationResult result;
        try {
            validateInputs();
            if (!QDir().mkpath(m_outputDir))
                fail(QStringLiteral("output_unavailable"),
                     QCoreApplication::translate("Processor",
                                                 "The output folder is unavailable"));
            m_stage = std::make_unique<QTemporaryDir>(
                QDir(m_outputDir).filePath(QStringLiteral(".docforge-stage-XXXXXX")));
            if (!m_stage->isValid())
                fail(QStringLiteral("output_unavailable"),
                     QCoreApplication::translate("Processor",
                                                 "Cannot create a staging folder next to the output"));
            progress(2);

            switch (operation.kind) {
            case OperationKind::Merge:
                merge(requireOptions<MergeOptions>(operation));
                break;
            case OperationKind::Split:
                split(requireOptions<SplitOptions>(operation));
                break;
            case OperationKind::ExtractPages:
                extractPages(requireOptions<PagesOptions>(operation));
                break;
            case OperationKind::RemovePages:
                removePages(requireOptions<PagesOptions>(operation));
                break;
            case OperationKind::ReorderPages:
                reorderPages(requireOptions<ReorderOptions>(operation));
                break;
            case OperationKind::RotatePages:
                rotatePages(requireOptions<RotateOptions>(operation));
                break;
            case OperationKind::ReversePages:
                reversePages();
                break;
            case OperationKind::OddEven:
                oddEven();
                break;
            case OperationKind::InsertBlank:
                insertBlank(requireOptions<BlankOptions>(operation));
                break;
            case OperationKind::Compress:
                compress(requireOptions<CompressOptions>(operation));
                break;
            case OperationKind::PdfToText:
                pdfToText();
                break;
            case OperationKind::PdfToImages:
                pdfToImages(requireOptions<RenderImagesOptions>(operation));
                break;
            case OperationKind::ImagesToPdf:
                imagesToPdf(requireOptions<ImagesToPdfOptions>(operation));
                break;
            case OperationKind::MetadataEdit:
                metadata(requireOptions<MetadataOptions>(operation), false);
                break;
            case OperationKind::MetadataStrip:
                metadata(MetadataOptions{}, true);
                break;
            case OperationKind::Repair:
                rewrite(QStringLiteral("-repaired"));
                break;
            case OperationKind::Linearize:
                linearize();
                break;
            case OperationKind::EditorExport:
                editorExport(requireOptions<HelperPlanOptions>(operation));
                break;
            case OperationKind::OrganizePlan:
                organizePlan(requireOptions<HelperPlanOptions>(operation));
                break;
            case OperationKind::Annotate:
                annotate(requireOptions<HelperPlanOptions>(operation));
                break;
            case OperationKind::DocumentTool:
                documentTool(requireOptions<DocumentToolOptions>(operation));
                break;
            }

            progress(90);
            publishOutputs(result);
            for (auto it = m_resultDetails.constBegin();
                 it != m_resultDetails.constEnd(); ++it)
                result.details.insert(it.key(), it.value());
            result.ok = true;
            progress(100);
        } catch (const Failure &failure) {
            result.ok = false;
            result.errorCode = failure.code;
            result.errorMessage = failure.message;
        } catch (const PageSelectionError &error) {
            result.ok = false;
            result.errorCode = QStringLiteral("invalid_pages");
            result.errorMessage = error.message();
        } catch (const std::exception &error) {
            result.ok = false;
            result.errorCode = QStringLiteral("processing_failed");
            result.errorMessage = QString::fromLocal8Bit(error.what());
        }
        if (!result.ok && !result.outputs.isEmpty())
            result.details.insert(QStringLiteral("partial"), true);
        result.durationMs = timer.elapsed();
        return result;
    }

private:
    struct StagedOutput
    {
        QString path;
        QString name;
        bool pdf{true};
        QString validationPassword;
    };

    template <typename T>
    const T &requireOptions(const Operation &operation) const
    {
        const T *value = std::get_if<T>(&operation.options);
        if (!value)
            fail(QStringLiteral("invalid_options"),
                 QCoreApplication::translate("Processor", "Invalid operation parameters"));
        return *value;
    }

    void progress(int value)
    {
        if (m_callbacks.progress)
            m_callbacks.progress(value);
    }

    void checkCancel()
    {
        if (m_callbacks.cancel && m_callbacks.cancel())
            fail(QStringLiteral("canceled"),
                 QCoreApplication::translate("Processor", "The operation was canceled"));
    }

    QString stagePath(const QString &name) const
    {
        return QDir(m_stage->path()).filePath(name);
    }

    QString toolPath(const QString &id) const
    {
        QString path = m_capabilities.path(id);
        if (path.isEmpty())
            path = QStandardPaths::findExecutable(id);
        if (path.isEmpty())
            fail(QStringLiteral("tool_missing"),
                 QCoreApplication::translate("Processor",
                                             "Required tool is not installed: %1")
                     .arg(id));
        return path;
    }

    ProcessResult runTool(const QString &program, const QStringList &arguments,
                          int timeoutMs, bool allowFailure = false,
                          const QByteArray &standardInput = {})
    {
        checkCancel();
        ProcessSpec spec;
        spec.program = program;
        spec.arguments = arguments;
        spec.workingDirectory = m_stage->path();
        spec.timeoutMs = timeoutMs;
        spec.standardInput = standardInput;
        spec.maxOutputBytes = standardInput.isEmpty() ? 32768 : 0;
        const ProcessResult result = runProcess(spec, m_callbacks.cancel);
        if (result.canceled)
            fail(QStringLiteral("canceled"),
                 QCoreApplication::translate("Processor", "The operation was canceled"));
        if (result.timedOut)
            fail(QStringLiteral("timeout"),
                 QCoreApplication::translate("Processor",
                                             "A document tool exceeded its time limit"));
        if (result.failedToStart)
            fail(QStringLiteral("tool_missing"),
                 QCoreApplication::translate("Processor", "A required document tool failed to start"));
        if (result.exitCode != 0 && !allowFailure) {
            const QString detail = lastLine(result.standardError);
            fail(QStringLiteral("processing_failed"),
                 detail.isEmpty()
                     ? QCoreApplication::translate("Processor",
                                                   "The document operation failed")
                     : detail);
        }
        return result;
    }

    void validateInputs()
    {
        if (m_inputs.isEmpty())
            fail(QStringLiteral("no_input"),
                 QCoreApplication::translate("Processor", "Select at least one input file"));
        for (const QString &input : m_inputs) {
            const QFileInfo info(input);
            if (!info.exists() || !info.isFile()) {
                fail(QStringLiteral("missing_input"),
                     QCoreApplication::translate("Processor",
                                                 "Input file is unavailable: %1")
                         .arg(input));
            }
            if (!info.isReadable()) {
                fail(QStringLiteral("unreadable_input"),
                     QCoreApplication::translate("Processor",
                                                 "Input file cannot be read: %1")
                         .arg(input));
            }
            if (info.size() == 0) {
                fail(QStringLiteral("empty_input"),
                     QCoreApplication::translate("Processor",
                                                 "Input file is empty: %1")
                         .arg(input));
            }
        }
    }

    struct PdfFacts
    {
        int pages{0};
        QSizeF firstPagePt;
    };

    const PdfFacts &pdfFacts(const QString &path)
    {
        auto cached = m_pdfFacts.find(path);
        if (cached != m_pdfFacts.end())
            return cached.value();
        try {
            QPDF pdf;
            pdf.processFile(QFile::encodeName(path).constData());
            if (pdf.isEncrypted()) {
                fail(QStringLiteral("encrypted_pdf"),
                     QCoreApplication::translate(
                         "Processor",
                         "This PDF is password protected. Decrypt it first to process it."));
            }
            QPDFPageDocumentHelper helper(pdf);
            auto pages = helper.getAllPages();
            if (pages.empty())
                fail(QStringLiteral("invalid_pdf"),
                     QCoreApplication::translate("Processor", "The PDF has no pages"));
            PdfFacts facts;
            facts.pages = int(pages.size());
            QPDFObjectHandle box = pages.front().getMediaBox();
            if (box.isArray() && box.getArrayNItems() >= 4) {
                const double x0 = box.getArrayItem(0).getNumericValue();
                const double y0 = box.getArrayItem(1).getNumericValue();
                const double x1 = box.getArrayItem(2).getNumericValue();
                const double y1 = box.getArrayItem(3).getNumericValue();
                facts.firstPagePt = QSizeF(std::abs(x1 - x0), std::abs(y1 - y0));
            }
            m_pdfFacts.insert(path, facts);
            return m_pdfFacts[path];
        } catch (const Failure &) {
            throw;
        } catch (const QPDFExc &error) {
            if (error.getErrorCode() == qpdf_e_password) {
                fail(QStringLiteral("encrypted_pdf"),
                     QCoreApplication::translate(
                         "Processor",
                         "This PDF is password protected. Decrypt it first to process it."));
            }
            fail(QStringLiteral("invalid_pdf"),
                 QCoreApplication::translate("Processor",
                                             "The PDF could not be read: %1")
                     .arg(QString::fromLocal8Bit(error.what()).left(200)));
        } catch (const std::exception &error) {
            fail(QStringLiteral("invalid_pdf"),
                 QCoreApplication::translate("Processor",
                                             "The PDF could not be read: %1")
                     .arg(QString::fromLocal8Bit(error.what()).left(200)));
        }
    }

    int pageCount(const QString &path) { return pdfFacts(path).pages; }

    void validatePdf(const QString &path, const QString &password = QString())
    {
        const QFileInfo info(path);
        if (!info.exists() || info.size() == 0)
            fail(QStringLiteral("empty_output"),
                 QCoreApplication::translate("Processor",
                                             "The operation produced an empty file"));
        const QString qpdf = toolPath(QStringLiteral("qpdf"));
        QStringList arguments;
        QByteArray passwordInput;
        if (!password.isEmpty()) {
            passwordInput = password.toUtf8();
            if (passwordInput.contains('\n') || passwordInput.contains('\r') ||
                passwordInput.contains('\0'))
                fail(QStringLiteral("invalid_output"),
                     QCoreApplication::translate(
                         "Processor", "The generated PDF failed structural validation"));
            passwordInput.append('\n');
            arguments.append(QStringLiteral("--password-file=-"));
        }
        arguments << QStringLiteral("--check") << path;
        const ProcessResult check = runTool(qpdf, arguments, 60000, true, passwordInput);
        if (check.exitCode != 0)
            fail(QStringLiteral("invalid_output"),
                 QCoreApplication::translate(
                     "Processor",
                     "The generated PDF failed structural validation"));
        if (password.isEmpty())
            pdfFacts(path);
    }

    void addPdf(const QString &path, const QString &name,
                const QString &password = QString())
    {
        m_outputs.append({path, name, true, password});
    }

    QString runHelperPlan(const QString &helper, const QString &planJson,
                          const QString &stagedName)
    {
        const HelperRuntime &runtime = HelperRuntime::instance();
        if (!runtime.available()) {
            fail(QStringLiteral("helper_missing"),
                 QCoreApplication::translate(
                     "Processor",
                     "The document helper runtime is not available. Create a "
                     "project virtual environment with pikepdf and reportlab."));
        }

        QJsonParseError parseError;
        const QJsonDocument document =
            QJsonDocument::fromJson(planJson.toUtf8(), &parseError);
        if (document.isNull() || !document.isObject()) {
            fail(QStringLiteral("invalid_plan"),
                 QCoreApplication::translate("Processor",
                                             "The document plan is invalid: %1")
                     .arg(parseError.errorString()));
        }
        QJsonObject plan = document.object();
        plan.insert(QStringLiteral("output"), stagePath(stagedName));
        const QString planPath = stagePath(QStringLiteral("plan.json"));
        QFile file(planPath);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            fail(QStringLiteral("helper_failed"),
                 QCoreApplication::translate("Processor",
                                             "Cannot write the document plan"));
        }
        file.write(QJsonDocument(plan).toJson(QJsonDocument::Compact));
        file.close();

        const ProcessResult result = runtime.run(
            helper, {planPath}, m_stage->path(), 600000, m_callbacks.cancel);
        if (result.canceled)
            fail(QStringLiteral("canceled"),
                 QCoreApplication::translate("Processor",
                                             "The operation was canceled"));
        if (result.timedOut)
            fail(QStringLiteral("timeout"),
                 QCoreApplication::translate(
                     "Processor", "A document tool exceeded its time limit"));
        if (result.failedToStart)
            fail(QStringLiteral("helper_missing"),
                 result.standardError.trimmed().isEmpty()
                     ? QCoreApplication::translate(
                           "Processor",
                           "The document helper runtime failed to start")
                     : result.standardError.trimmed().left(400));
        const QString output = result.standardOutput.trimmed();
        QJsonParseError helperParseError;
        const QJsonDocument helperResult =
            QJsonDocument::fromJson(output.toUtf8(), &helperParseError);
        if (result.exitCode != 0 || helperResult.isNull() ||
            !helperResult.isObject()) {
            const QString detail = lastLine(result.standardError);
            fail(QStringLiteral("helper_failed"),
                 detail.isEmpty()
                     ? QCoreApplication::translate(
                           "Processor", "The document helper failed: %1")
                           .arg(lastLine(output))
                     : detail);
        }
        const QJsonObject payload = helperResult.object();
        if (!payload.value(QStringLiteral("ok")).toBool()) {
            fail(payload.value(QStringLiteral("code"))
                     .toString(QStringLiteral("helper_failed")),
                 payload.value(QStringLiteral("error"))
                     .toString(QCoreApplication::translate(
                         "Processor", "The document helper failed")));
        }
        const QString staged = stagePath(stagedName);
        if (!QFileInfo::exists(staged) || QFileInfo(staged).size() == 0)
            fail(QStringLiteral("empty_output"),
                 QCoreApplication::translate(
                     "Processor", "The operation produced an empty file"));
        return staged;
    }

    void editorExport(const HelperPlanOptions &options)
    {
        if (m_inputs.size() != 1)
            fail(QStringLiteral("one_input"),
                 QCoreApplication::translate("Processor", "Select exactly one PDF"));
        pageCount(m_inputs.front());
        progress(20);
        const QString staged = runHelperPlan(
            QStringLiteral("editor_export.py"), options.planJson,
            QStringLiteral("edited.pdf"));
        progress(85);
        QString name = options.outputName.trimmed();
        if (name.isEmpty())
            name = m_baseName + QStringLiteral("-edited.pdf");
        addPdf(staged, name);
    }

    void documentTool(const DocumentToolOptions &options)
    {
        if (m_inputs.isEmpty())
            fail(QStringLiteral("no_input"),
                 QCoreApplication::translate("Processor",
                                             "Select an input file"));
        if (options.helper.trimmed().isEmpty())
            fail(QStringLiteral("invalid_options"),
                 QCoreApplication::translate("Processor", "Invalid operation parameters"));
        const HelperRuntime &runtime = HelperRuntime::instance();
        if (!runtime.available()) {
            fail(QStringLiteral("helper_missing"),
                 QCoreApplication::translate(
                     "Processor",
                     "The document helper runtime is not available."));
        }
        QJsonParseError parseError;
        const QJsonDocument document =
            QJsonDocument::fromJson(options.planJson.toUtf8(), &parseError);
        if (document.isNull() || !document.isObject())
            fail(QStringLiteral("invalid_plan"),
                 QCoreApplication::translate("Processor",
                                             "The document plan is invalid: %1")
                     .arg(parseError.errorString()));
        QJsonObject plan = document.object();
        QString stagedName = options.outputName.trimmed();
        if (stagedName.isEmpty())
            stagedName = QStringLiteral("output.pdf");
        const QString outputPath = stagePath(sanitizeFileName(stagedName));
        plan.insert(QStringLiteral("output"), outputPath);
        plan.insert(QStringLiteral("output_dir"), m_stage->path());
        plan.insert(QStringLiteral("stage"), m_stage->path());
        // Secondary outputs supplied by the UI are names, not arbitrary paths;
        // keep every helper artifact inside the task-owned staging directory.
        for (const QString &key :
             {QStringLiteral("sidecar"), QStringLiteral("report"),
              QStringLiteral("json_output"), QStringLiteral("html_output")}) {
            if (!plan.contains(key))
                continue;
            const QString requested = plan.value(key).toString();
            if (requested.isEmpty())
                continue;
            QString fileName = QFileInfo(requested).fileName();
            if (fileName.isEmpty())
                fileName = QStringLiteral("output-") + key;
            plan.insert(key, stagePath(sanitizeFileName(fileName)));
        }
        QTemporaryFile file(stagePath(QStringLiteral(".docforge-plan-XXXXXX")));
        const QByteArray bytes = QJsonDocument(plan).toJson(QJsonDocument::Compact);
        if (!file.open() || file.write(bytes) != bytes.size() || !file.flush())
            fail(QStringLiteral("helper_failed"),
                 QCoreApplication::translate("Processor",
                                             "Cannot write the document plan"));
        file.close();

        const QStringList arguments =
            QStringList{file.fileName()} + options.helperArguments;
        progress(15);
        const ProcessResult result =
            runtime.run(options.helper, arguments, m_stage->path(), 900000,
                        m_callbacks.cancel);
        if (result.canceled)
            fail(QStringLiteral("canceled"),
                 QCoreApplication::translate("Processor",
                                             "The operation was canceled"));
        if (result.timedOut)
            fail(QStringLiteral("timeout"),
                 QCoreApplication::translate(
                     "Processor", "A document tool exceeded its time limit"));
        if (result.failedToStart)
            fail(QStringLiteral("helper_missing"),
                 result.standardError.trimmed().isEmpty()
                     ? QCoreApplication::translate(
                           "Processor",
                           "The document helper runtime failed to start")
                     : result.standardError.trimmed().left(400));
        progress(80);
        const QString output = result.standardOutput.trimmed();
        const QJsonDocument helperResult =
            QJsonDocument::fromJson(output.toUtf8());
        const QJsonObject payload =
            helperResult.isObject() ? helperResult.object() : QJsonObject();
        const bool reportedFailure =
            helperResult.isObject() &&
            !payload.value(QStringLiteral("ok")).toBool();
        if (result.exitCode != 0 || helperResult.isNull() ||
            !helperResult.isObject() || reportedFailure) {
            const QString detail = payload.value(QStringLiteral("detail"))
                                       .toString()
                                       .trimmed();
            const QString error = payload.value(QStringLiteral("error"))
                                      .toString()
                                      .trimmed();
            const QString fallback = lastLine(result.standardError);
            fail(error.isEmpty() ? QStringLiteral("tool_failed") : error,
                 !detail.isEmpty()
                     ? detail
                     : (!error.isEmpty()
                            ? error
                            : (fallback.isEmpty()
                                   ? QCoreApplication::translate(
                                         "Processor", "The document tool failed")
                                   : fallback)));
        }

        for (const QString &key :
             {QStringLiteral("validation"), QStringLiteral("validator"),
              QStringLiteral("profile"), QStringLiteral("conversion"),
              QStringLiteral("removed_pages"), QStringLiteral("decorated_pages"),
              QStringLiteral("fields_filled"), QStringLiteral("fields_flattened")}) {
            if (payload.contains(key))
                m_resultDetails.insert(key, payload.value(key).toVariant());
        }
        QStringList outputPaths;
        for (const QJsonValue &value :
             payload.value(QStringLiteral("files")).toArray()) {
            const QString candidate = QFileInfo(value.toString()).isAbsolute()
                                          ? value.toString()
                                          : QDir(m_stage->path())
                                                .filePath(value.toString());
            outputPaths.append(candidate);
        }
        for (const QJsonValue &value :
             payload.value(QStringLiteral("outputs")).toArray()) {
            const QString candidate = value.toString();
            outputPaths.append(QFileInfo(candidate).isAbsolute()
                                   ? candidate
                                   : QDir(m_stage->path()).filePath(candidate));
        }
        const QStringList planKeys = {QStringLiteral("output"),
                                      QStringLiteral("report"),
                                      QStringLiteral("json_output"),
                                      QStringLiteral("html_output"),
                                      QStringLiteral("sidecar")};
        for (const QString &key : planKeys) {
            const QString value = plan.value(key).toString();
            if (!value.isEmpty() && QFileInfo::exists(value))
                outputPaths.append(value);
        }
        outputPaths.removeDuplicates();
        QStringList kept;
        const QString stageRoot =
            QFileInfo(m_stage->path()).canonicalFilePath();
        for (const QString &path : outputPaths) {
            const QString absolute = QFileInfo(path).canonicalFilePath();
            if (absolute.isEmpty() || stageRoot.isEmpty() ||
                !absolute.startsWith(stageRoot + QLatin1Char('/')))
                fail(QStringLiteral("invalid_output"),
                     QCoreApplication::translate(
                         "Processor", "The document tool produced an invalid path"));
            if (!QFileInfo(absolute).isFile() || QFileInfo(absolute).size() == 0)
                continue;
            if (kept.contains(absolute))
                continue;
            kept.append(absolute);
        }
        if (kept.isEmpty())
            fail(QStringLiteral("empty_output"),
                 QCoreApplication::translate(
                     "Processor", "The operation produced no output files"));
        for (const QString &path : kept) {
            const QFileInfo info(path);
            if (info.suffix().compare(QStringLiteral("pdf"),
                                      Qt::CaseInsensitive) == 0) {
                QString password = options.validationPassword;
                if (password.isEmpty())
                    password = plan.value(QStringLiteral("user_password")).toString();
                addPdf(path, info.fileName(), password);
            } else {
                addFile(path, info.fileName());
            }
        }
    }

    void annotate(const HelperPlanOptions &options)
    {
        if (m_inputs.size() != 1)
            fail(QStringLiteral("one_input"),
                 QCoreApplication::translate("Processor", "Select exactly one PDF"));
        pageCount(m_inputs.front());
        progress(20);
        const QString staged = runHelperPlan(
            QStringLiteral("annotations.py"), options.planJson,
            QStringLiteral("annotated.pdf"));
        progress(85);
        QString name = options.outputName.trimmed();
        if (name.isEmpty())
            name = m_baseName + QStringLiteral("-annotated.pdf");
        addPdf(staged, name);
    }

    void organizePlan(const HelperPlanOptions &options)
    {
        if (m_inputs.isEmpty())
            fail(QStringLiteral("no_input"),
                 QCoreApplication::translate("Processor",
                                             "Select at least one input file"));
        progress(20);
        const QString staged = runHelperPlan(
            QStringLiteral("organizer.py"), options.planJson,
            QStringLiteral("organized.pdf"));
        progress(85);
        QString name = options.outputName.trimmed();
        if (name.isEmpty())
            name = m_baseName + QStringLiteral("-organized.pdf");
        addPdf(staged, name);
    }

    void addFile(const QString &path, const QString &name)
    {
        m_outputs.append({path, name, false, {}});
    }

    void publishOutputs(OperationResult &result)
    {
        for (const StagedOutput &output : m_outputs)
            if (output.pdf)
                validatePdf(output.path, output.validationPassword);

        for (const StagedOutput &output : m_outputs) {
            checkCancel();
            const QString target =
                Processor::publishStagedOutput(output.path, m_outputDir, output.name, m_inputs);
            if (target.isEmpty()) {
                fail(QStringLiteral("publish_failed"),
                     QCoreApplication::translate("Processor",
                                                 "Cannot publish the output file: %1")
                         .arg(sanitizeFileName(output.name)));
            }
            result.outputs.append(target);
        }
        result.details.insert(QStringLiteral("output_count"), result.outputs.size());
    }

    QString runQpdf(const QStringList &arguments, int timeoutMs = 240000,
                    bool allowFailure = false)
    {
        return runTool(toolPath(QStringLiteral("qpdf")), arguments, timeoutMs,
                       allowFailure)
            .standardOutput;
    }

    QString rewritePdf(const QString &source, const QString &stagedName,
                       const QStringList &extraArgs = {})
    {
        const QString out = stagePath(stagedName);
        QStringList arguments{source};
        arguments.append(extraArgs);
        arguments << QStringLiteral("--") << out;
        runQpdf(arguments);
        return out;
    }

    void merge(const MergeOptions &options)
    {
        if (m_inputs.size() < 2)
            fail(QStringLiteral("need_two"),
                 QCoreApplication::translate("Processor",
                                             "Merging requires at least two PDF files"));
        QStringList arguments{QStringLiteral("--empty"), QStringLiteral("--pages")};
        for (const QString &input : m_inputs) {
            pageCount(input);
            arguments.append(input);
        }
        arguments << QStringLiteral("--");
        const QString out = stagePath(QStringLiteral("merged.pdf"));
        arguments.append(out);
        runQpdf(arguments, 300000);
        const QString name = options.outputName.trimmed().isEmpty()
                                 ? m_baseName + QStringLiteral("-merged.pdf")
                                 : withExtension(sanitizeFileName(options.outputName),
                                                 QStringLiteral(".pdf"));
        addPdf(out, name);
    }

    void split(const SplitOptions &options)
    {
        if (m_inputs.size() != 1)
            fail(QStringLiteral("one_input"),
                 QCoreApplication::translate("Processor", "Select exactly one PDF"));
        const QString input = m_inputs.front();
        const int pages = pageCount(input);
        QList<QPair<QString, QList<int>>> parts;
        if (options.mode == SplitMode::EachPage) {
            for (int page = 1; page <= pages; ++page)
                parts.append({QString(), {page}});
        } else if (options.mode == SplitMode::Chunks) {
            const int size = std::clamp(options.chunkSize, 1, 500);
            for (int start = 1; start <= pages; start += size) {
                QList<int> range;
                for (int page = start; page <= std::min(pages, start + size - 1); ++page)
                    range.append(page);
                parts.append({QString(), range});
            }
        } else {
            if (options.ranges.isEmpty())
                fail(QStringLiteral("invalid_ranges"),
                     QCoreApplication::translate("Processor",
                                                 "Provide at least one output range"));
            for (const SplitRange &range : options.ranges) {
                const QList<int> selected = parsePageSelection(range.pages, pages);
                parts.append({range.name, selected});
            }
        }
        if (parts.size() > 200)
            fail(QStringLiteral("too_many_outputs"),
                 QCoreApplication::translate("Processor",
                                             "This split would create too many files"));
        const int digits = parts.size() >= 100 ? 3 : 2;
        int index = 1;
        for (const auto &[customName, selected] : parts) {
            checkCancel();
            const QString out = stagePath(QStringLiteral("split-%1.pdf").arg(index));
            runQpdf({input, QStringLiteral("--pages"), input, rangeSpec(selected),
                     QStringLiteral("--"), out},
                    180000);
            QString name;
            if (customName.trimmed().isEmpty())
                name = pageBase(m_baseName, QStringLiteral("-part"), index, digits) +
                       QStringLiteral(".pdf");
            else
                name = withExtension(sanitizeFileName(customName), QStringLiteral(".pdf"));
            addPdf(out, name);
            progress(5 + int(85.0 * index / parts.size()));
            ++index;
        }
    }

    void pageSubset(const PagesOptions &options, const QString &suffix,
                    const QString &stagedName, bool complement)
    {
        if (m_inputs.size() != 1)
            fail(QStringLiteral("one_input"),
                 QCoreApplication::translate("Processor", "Select exactly one PDF"));
        const QString input = m_inputs.front();
        const int pages = pageCount(input);
        const QList<int> selected = parsePageSelection(options.pages, pages);
        QList<int> result = selected;
        if (complement) {
            QList<int> removed;
            for (int page = 1; page <= pages; ++page)
                if (!selected.contains(page))
                    removed.append(page);
            if (removed.isEmpty())
                fail(QStringLiteral("no_pages_left"),
                     QCoreApplication::translate("Processor",
                                                 "No pages would remain in the PDF"));
            result = removed;
        }
        const QString out = stagePath(stagedName);
        runQpdf({input, QStringLiteral("--pages"), input, rangeSpec(result),
                 QStringLiteral("--"), out},
                180000);
        addPdf(out, m_baseName + suffix + QStringLiteral(".pdf"));
        m_resultDetails.insert(QStringLiteral("page_count"), result.size());
    }

    void extractPages(const PagesOptions &options)
    {
        pageSubset(options, QStringLiteral("-extracted"),
                   QStringLiteral("extracted.pdf"), false);
    }

    void removePages(const PagesOptions &options)
    {
        pageSubset(options, QStringLiteral("-pages-removed"),
                   QStringLiteral("removed.pdf"), true);
    }

    void reorderPages(const ReorderOptions &options)
    {
        if (m_inputs.size() != 1)
            fail(QStringLiteral("one_input"),
                 QCoreApplication::translate("Processor", "Select exactly one PDF"));
        const QString input = m_inputs.front();
        const int pages = pageCount(input);
        if (options.order.isEmpty())
            fail(QStringLiteral("invalid_order"),
                 QCoreApplication::translate("Processor", "Provide a page order"));
        for (int page : options.order)
            if (page < 1 || page > pages)
                fail(QStringLiteral("invalid_order"),
                     QCoreApplication::translate("Processor",
                                                 "A page in the order is out of range"));
        const QString out = stagePath(QStringLiteral("reordered.pdf"));
        runQpdf({input, QStringLiteral("--pages"), input, rangeSpec(options.order),
                 QStringLiteral("--"), out},
                180000);
        addPdf(out, m_baseName + QStringLiteral("-reordered.pdf"));
    }

    void rotatePages(const RotateOptions &options)
    {
        if (m_inputs.size() != 1)
            fail(QStringLiteral("one_input"),
                 QCoreApplication::translate("Processor", "Select exactly one PDF"));
        const QString input = m_inputs.front();
        const int pages = pageCount(input);
        QList<RotationSpec> rotations = options.rotations;
        if (rotations.isEmpty())
            rotations.append(RotationSpec{});
        QStringList arguments{input};
        for (const RotationSpec &rotation : rotations) {
            if (rotation.angle % 90 != 0)
                fail(QStringLiteral("invalid_rotation"),
                     QCoreApplication::translate("Processor",
                                                 "Rotation must be a multiple of 90 degrees"));
            const QList<int> selected = parsePageSelection(rotation.pages, pages);
            arguments.append(QStringLiteral("--rotate=%1:%2")
                                 .arg(normalizeRotation(rotation.angle))
                                 .arg(rangeSpec(selected)));
        }
        const QString out = stagePath(QStringLiteral("rotated.pdf"));
        arguments << QStringLiteral("--") << out;
        runQpdf(arguments, 180000);
        addPdf(out, m_baseName + QStringLiteral("-rotated.pdf"));
    }

    void reversePages()
    {
        if (m_inputs.size() != 1)
            fail(QStringLiteral("one_input"),
                 QCoreApplication::translate("Processor", "Select exactly one PDF"));
        const QString input = m_inputs.front();
        const int pages = pageCount(input);
        QList<int> order;
        for (int page = pages; page >= 1; --page)
            order.append(page);
        const QString out = stagePath(QStringLiteral("reversed.pdf"));
        runQpdf({input, QStringLiteral("--pages"), input, rangeSpec(order),
                 QStringLiteral("--"), out},
                180000);
        addPdf(out, m_baseName + QStringLiteral("-reversed.pdf"));
    }

    void oddEven()
    {
        if (m_inputs.size() != 1)
            fail(QStringLiteral("one_input"),
                 QCoreApplication::translate("Processor", "Select exactly one PDF"));
        const QString input = m_inputs.front();
        const int pages = pageCount(input);
        QList<int> odd;
        QList<int> even;
        for (int page = 1; page <= pages; ++page)
            (page % 2 ? odd : even).append(page);
        if (!odd.isEmpty()) {
            const QString out = stagePath(QStringLiteral("odd.pdf"));
            runQpdf({input, QStringLiteral("--pages"), input, rangeSpec(odd),
                     QStringLiteral("--"), out},
                    180000);
            addPdf(out, m_baseName + QStringLiteral("-odd.pdf"));
        }
        if (!even.isEmpty()) {
            const QString out = stagePath(QStringLiteral("even.pdf"));
            runQpdf({input, QStringLiteral("--pages"), input, rangeSpec(even),
                     QStringLiteral("--"), out},
                    180000);
            addPdf(out, m_baseName + QStringLiteral("-even.pdf"));
        }
    }

    void insertBlank(const BlankOptions &options)
    {
        if (m_inputs.size() != 1)
            fail(QStringLiteral("one_input"),
                 QCoreApplication::translate("Processor", "Select exactly one PDF"));
        const QString input = m_inputs.front();
        const int pages = pageCount(input);
        const int after = std::clamp(options.afterPage, 0, pages);
        const int count = std::clamp(options.count, 1, 100);
        QSizeF size = options.useFirstPageSize ? pdfFacts(input).firstPagePt
                                               : QSizeF(options.widthPt, options.heightPt);
        if (size.width() <= 1 || size.height() <= 1)
            size = QSizeF(595, 842);

        const QString blank = stagePath(QStringLiteral("blank.pdf"));
        writeBlankPdf(blank, size.width(), size.height(), count);
        validatePdf(blank);

        QStringList arguments{QStringLiteral("--empty"), QStringLiteral("--pages")};
        if (after > 0) {
            arguments << input << QStringLiteral("1-%1").arg(after);
        }
        arguments << blank << QStringLiteral("1-%1").arg(count);
        if (after < pages)
            arguments << input << QStringLiteral("%1-z").arg(after + 1);
        const QString out = stagePath(QStringLiteral("with-blank.pdf"));
        arguments << QStringLiteral("--") << out;
        runQpdf(arguments, 180000);
        addPdf(out, m_baseName + QStringLiteral("-with-blank.pdf"));
    }

    void compress(const CompressOptions &options)
    {
        if (m_inputs.size() != 1)
            fail(QStringLiteral("one_input"),
                 QCoreApplication::translate("Processor", "Select exactly one PDF"));
        const QString input = m_inputs.front();
        pageCount(input);
        const qint64 originalBytes = QFileInfo(input).size();

        QString bestPath;
        qint64 bestBytes = std::numeric_limits<qint64>::max();
        QString mode = QStringLiteral("lossless");

        const QString lossless = stagePath(QStringLiteral("lossless.pdf"));
        const ProcessResult losslessResult = runTool(
            toolPath(QStringLiteral("qpdf")),
            {input, QStringLiteral("--recompress-flate"),
             QStringLiteral("--compression-level=9"),
             QStringLiteral("--object-streams=generate"), QStringLiteral("--"),
             lossless},
            240000, true);
        if (losslessResult.exitCode == 0 && QFileInfo(lossless).size() > 0) {
            bestPath = lossless;
            bestBytes = QFileInfo(lossless).size();
        }

        const bool useGhostscript =
            options.preset != CompressionPreset::Lossless &&
            m_capabilities.available(QStringLiteral("gs"));
        if (useGhostscript) {
            progress(35);
            const QString compressed = stagePath(QStringLiteral("compressed.pdf"));
            QStringList arguments{
                QStringLiteral("-q"), QStringLiteral("-dNOPAUSE"),
                QStringLiteral("-dBATCH"), QStringLiteral("-dSAFER"),
                QStringLiteral("-sDEVICE=pdfwrite"),
                QStringLiteral("-dCompatibilityLevel=1.7")};
            if (options.preset == CompressionPreset::High) {
                const int dpi = std::clamp(options.dpi, 72, 300);
                const int quality = std::clamp(options.quality, 30, 95);
                arguments << QStringLiteral("-dPDFSETTINGS=/screen")
                          << QStringLiteral("-dDownsampleColorImages=true")
                          << QStringLiteral("-dColorImageDownsampleType=/Bicubic")
                          << QStringLiteral("-dColorImageResolution=%1").arg(dpi)
                          << QStringLiteral("-dDownsampleGrayImages=true")
                          << QStringLiteral("-dGrayImageResolution=%1").arg(dpi)
                          << QStringLiteral("-dDownsampleMonoImages=true")
                          << QStringLiteral("-dMonoImageResolution=%1").arg(dpi)
                          << QStringLiteral("-dJPEGQ=%1").arg(quality);
            } else {
                arguments << QStringLiteral("-dPDFSETTINGS=/ebook");
            }
            arguments << QStringLiteral("-sOutputFile=%1").arg(compressed) << input;
            const ProcessResult result = runTool(toolPath(QStringLiteral("gs")),
                                                 arguments, 300000, true);
            if (result.exitCode == 0 && QFileInfo(compressed).size() > 0 &&
                QFileInfo(compressed).size() < bestBytes) {
                bestPath = compressed;
                bestBytes = QFileInfo(compressed).size();
                mode = QStringLiteral("downsampled");
            }
        }

        if (bestPath.isEmpty())
            fail(QStringLiteral("compression_failed"),
                 QCoreApplication::translate("Processor",
                                             "No compressed output could be produced"));
        addPdf(bestPath, m_baseName + QStringLiteral("-compressed.pdf"));
        m_resultDetails.insert(QStringLiteral("original_bytes"), originalBytes);
        m_resultDetails.insert(QStringLiteral("output_bytes"), bestBytes);
        m_resultDetails.insert(QStringLiteral("mode"), mode);
    }

    void pdfToText()
    {
        if (m_inputs.size() != 1)
            fail(QStringLiteral("one_input"),
                 QCoreApplication::translate("Processor", "Select exactly one PDF"));
        const QString input = m_inputs.front();
        pageCount(input);
        const QString out = stagePath(QStringLiteral("text.txt"));
        runTool(toolPath(QStringLiteral("pdftotext")),
                {QStringLiteral("-layout"), input, out}, 240000);
        if (!QFileInfo::exists(out))
            fail(QStringLiteral("extraction_failed"),
                 QCoreApplication::translate("Processor",
                                             "No text output was produced"));
        addFile(out, m_baseName + QStringLiteral(".txt"));
    }

    void pdfToImages(const RenderImagesOptions &options)
    {
        if (m_inputs.size() != 1)
            fail(QStringLiteral("one_input"),
                 QCoreApplication::translate("Processor", "Select exactly one PDF"));
        const QString input = m_inputs.front();
        const int pages = pageCount(input);
        const QList<int> selected = parsePageSelection(options.pages, pages);
        if (selected.size() > 100)
            fail(QStringLiteral("too_many_pages"),
                 QCoreApplication::translate("Processor",
                                             "Select at most 100 pages"));
        const int dpi = std::clamp(options.dpi, 72, 300);
        const QString selectedPdf = stagePath(QStringLiteral("selected.pdf"));
        runQpdf({input, QStringLiteral("--pages"), input, rangeSpec(selected),
                 QStringLiteral("--"), selectedPdf},
                180000);

        const QString prefix = stagePath(QStringLiteral("page"));
        QStringList arguments{QStringLiteral("-r"), QString::number(dpi)};
        const QString extension = options.format == RasterFormat::Png
                                      ? QStringLiteral(".png")
                                      : QStringLiteral(".jpg");
        if (options.format == RasterFormat::Png) {
            arguments << QStringLiteral("-png");
        } else {
            arguments << QStringLiteral("-jpeg") << QStringLiteral("-jpegopt")
                      << QStringLiteral("quality=88");
        }
        arguments << selectedPdf << prefix;
        runTool(toolPath(QStringLiteral("pdftoppm")), arguments, 300000);

        QStringList files;
        const QDir stageDir(m_stage->path());
        for (const QFileInfo &entry :
             stageDir.entryInfoList({QStringLiteral("page-*")}, QDir::Files)) {
            files.append(entry.absoluteFilePath());
        }
        std::sort(files.begin(), files.end(), [](const QString &a, const QString &b) {
            return trailingNumber(QFileInfo(a).fileName()) <
                   trailingNumber(QFileInfo(b).fileName());
        });
        if (files.size() != selected.size())
            fail(QStringLiteral("render_failed"),
                 QCoreApplication::translate("Processor",
                                             "The PDF pages could not be rendered"));
        for (int index = 0; index < files.size(); ++index) {
            const QString name = QStringLiteral("%1-page-%2%3")
                                     .arg(m_baseName)
                                     .arg(selected.at(index))
                                     .arg(extension);
            addFile(files.at(index), name);
            progress(10 + int(80.0 * (index + 1) / files.size()));
        }
    }

    QPageSize pageSizeFor(const ImagesToPdfOptions &options,
                          const QImage &firstImage) const
    {
        const QString size = options.pageSize.toLower();
        if (size == QLatin1String("a4"))
            return QPageSize(QPageSize::A4);
        if (size == QLatin1String("a3"))
            return QPageSize(QPageSize::A3);
        if (size == QLatin1String("letter"))
            return QPageSize(QPageSize::Letter);
        if (size == QLatin1String("legal"))
            return QPageSize(QPageSize::Legal);
        const double width =
            std::clamp(firstImage.width() * 72.0 / 96.0, 36.0, 14400.0);
        const double height =
            std::clamp(firstImage.height() * 72.0 / 96.0, 36.0, 14400.0);
        return QPageSize(QSizeF(width, height), QPageSize::Point,
                         QStringLiteral("Custom"), QPageSize::ExactMatch);
    }

    void imagesToPdf(const ImagesToPdfOptions &options)
    {
        QList<QImage> images;
        images.reserve(m_inputs.size());
        for (const QString &path : m_inputs) {
            QImageReader reader(path);
            reader.setAutoTransform(true);
            QImage image = reader.read();
            if (image.isNull()) {
                fail(QStringLiteral("invalid_image"),
                     QCoreApplication::translate("Processor",
                                                 "Unsupported or unreadable image: %1")
                         .arg(QFileInfo(path).fileName()));
            }
            images.append(image);
            checkCancel();
        }
        if (images.isEmpty())
            fail(QStringLiteral("no_input"),
                 QCoreApplication::translate("Processor", "Select at least one image"));

        const QString out = stagePath(QStringLiteral("images.pdf"));
        QPdfWriter writer(out);
        writer.setTitle(QStringLiteral("DocForge Desktop"));
        writer.setCreator(QStringLiteral("DocForge Desktop"));
        const QPageSize size = pageSizeFor(options, images.front());
        const qreal margin = std::clamp<qreal>(options.marginMm, 0, 100);
        const QPageLayout layout(size, QPageLayout::Portrait,
                                 QMarginsF(margin, margin, margin, margin),
                                 QPageLayout::Millimeter);
        writer.setPageLayout(layout);
        writer.setResolution(150);
        QPainter painter(&writer);
        if (!painter.isActive())
            fail(QStringLiteral("render_failed"),
                 QCoreApplication::translate("Processor",
                                             "Cannot create the PDF output"));
        painter.fillRect(writer.pageLayout().paintRectPixels(150), Qt::white);
        const QRect paintRect = writer.pageLayout().paintRectPixels(150);
        for (int index = 0; index < images.size(); ++index) {
            if (index > 0)
                writer.newPage();
            painter.fillRect(writer.pageLayout().paintRectPixels(150), Qt::white);
            const QImage scaled = images.at(index).scaled(
                paintRect.size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
            const QPoint origin(paintRect.x() + (paintRect.width() - scaled.width()) / 2,
                                paintRect.y() + (paintRect.height() - scaled.height()) / 2);
            painter.drawImage(origin, scaled);
            progress(10 + int(80.0 * (index + 1) / images.size()));
            checkCancel();
        }
        painter.end();

        const QString name =
            options.outputName.trimmed().isEmpty()
                ? m_baseName + QStringLiteral("-images.pdf")
                : withExtension(sanitizeFileName(options.outputName),
                                QStringLiteral(".pdf"));
        addPdf(out, name);
    }

    void metadata(const MetadataOptions &options, bool removeAll)
    {
        if (m_inputs.size() != 1)
            fail(QStringLiteral("one_input"),
                 QCoreApplication::translate("Processor", "Select exactly one PDF"));
        const QString input = m_inputs.front();
        pageCount(input);
        const QString out = stagePath(QStringLiteral("metadata.pdf"));
        try {
            const QByteArray inputName = QFile::encodeName(input);
            const QByteArray outputName = QFile::encodeName(out);
            QPDF pdf;
            pdf.processFile(inputName.constData());
            if (pdf.isEncrypted())
                fail(QStringLiteral("encrypted_pdf"),
                     QCoreApplication::translate("Processor",
                                                 "This PDF is password protected"));
            if (removeAll) {
                pdf.getTrailer().removeKey("/Info");
                pdf.getRoot().removeKey("/Metadata");
            } else {
                QPDFObjectHandle info = pdf.getTrailer().getKey("/Info");
                if (!info.isDictionary())
                    info = QPDFObjectHandle::newDictionary();
                const QList<QPair<QString, QString>> fields = {
                    {QStringLiteral("/Title"), options.title},
                    {QStringLiteral("/Author"), options.author},
                    {QStringLiteral("/Subject"), options.subject},
                    {QStringLiteral("/Keywords"), options.keywords},
                    {QStringLiteral("/Creator"), options.creator},
                    {QStringLiteral("/Producer"), options.producer},
                };
                for (const auto &[key, value] : fields) {
                    if (value.trimmed().isEmpty())
                        info.removeKey(key.toStdString());
                    else
                        info.replaceKey(key.toStdString(),
                                        QPDFObjectHandle::newString(value.toStdString()));
                }
                pdf.getTrailer().replaceKey("/Info", pdf.makeIndirectObject(info));
            }
            QPDFWriter writer(pdf, outputName.constData());
            writer.write();
        } catch (const Failure &) {
            throw;
        } catch (const std::exception &error) {
            fail(QStringLiteral("metadata_failed"),
                 QString::fromLocal8Bit(error.what()).left(200));
        }
        addPdf(out, m_baseName +
                        (removeAll ? QStringLiteral("-metadata-removed.pdf")
                                   : QStringLiteral("-metadata.pdf")));
    }

    void rewrite(const QString &suffix)
    {
        if (m_inputs.size() != 1)
            fail(QStringLiteral("one_input"),
                 QCoreApplication::translate("Processor", "Select exactly one PDF"));
        const QString input = m_inputs.front();
        pageCount(input);
        const QString out = stagePath(QStringLiteral("rewritten.pdf"));
        runQpdf({input, QStringLiteral("--"), out}, 300000);
        addPdf(out, m_baseName + suffix + QStringLiteral(".pdf"));
    }

    void linearize()
    {
        if (m_inputs.size() != 1)
            fail(QStringLiteral("one_input"),
                 QCoreApplication::translate("Processor", "Select exactly one PDF"));
        const QString input = m_inputs.front();
        pageCount(input);
        const QString out = stagePath(QStringLiteral("linearized.pdf"));
        runQpdf({input, QStringLiteral("--linearize"), QStringLiteral("--"), out},
                300000);
        addPdf(out, m_baseName + QStringLiteral("-linearized.pdf"));
    }

    const Capabilities &m_capabilities;
    RunCallbacks m_callbacks;
    QStringList m_inputs;
    QString m_outputDir;
    QString m_baseName;
    std::unique_ptr<QTemporaryDir> m_stage;
    QList<StagedOutput> m_outputs;
    QHash<QString, PdfFacts> m_pdfFacts;
    QVariantMap m_resultDetails;
};

}  // namespace

Processor::Processor(const Capabilities &capabilities)
    : m_capabilities(capabilities)
{
}

OperationResult Processor::run(const Operation &operation, const QStringList &inputs,
                               const QString &outputDir, const QString &baseName,
                               const RunCallbacks &callbacks) const
{
    ProcessorRun run(m_capabilities, callbacks, inputs, outputDir, baseName);
    OperationResult result = run.run(operation);
    return result;
}

}  // namespace df

#include "workflow/BatchExecutor.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QVariantMap>

#include <algorithm>

#include "processing/HelperRuntime.h"

namespace df {
namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("BatchExecutor", text);
}

QString safeBase(const QString &value)
{
    QString base = QFileInfo(value).completeBaseName().trimmed();
    if (base.isEmpty())
        base = QStringLiteral("document");
    return base.left(120);
}

QString uniqueTarget(const QString &directory, const QString &desired)
{
    const QFileInfo info(desired);
    const QString stem = info.completeBaseName();
    const QString suffix =
        info.suffix().isEmpty() ? QString() : QStringLiteral(".") + info.suffix();
    for (int attempt = 1; attempt < 1000; ++attempt) {
        const QString name = attempt == 1
                                 ? desired
                                 : QStringLiteral("%1 (%2)%3")
                                       .arg(stem)
                                       .arg(attempt)
                                       .arg(suffix);
        const QString candidate = QDir(directory).filePath(name);
        if (!QFileInfo::exists(candidate))
            return candidate;
    }
    return {};
}

QString formattedName(const BatchRequest &request, const QString &input,
                      const QString &output, int index, int outputIndex,
                      int outputCount)
{
    if (request.namePattern.trimmed().isEmpty())
        return output;
    QString pattern = request.namePattern;
    const QFileInfo inputInfo(input);
    const QFileInfo outputInfo(output);
    const QString extension = outputInfo.suffix();
    pattern.replace(QStringLiteral("{name}"), safeBase(input));
    pattern.replace(QStringLiteral("{index}"), QString::number(index + 1)
                                                   .rightJustified(3, QLatin1Char('0')));
    pattern.replace(QStringLiteral("{date}"),
                    QDate::currentDate().toString(QStringLiteral("yyyy-MM-dd")));
    pattern.replace(QStringLiteral("{operation}"), request.step.kind);
    if (!pattern.contains(QStringLiteral("{name}")))
        pattern += QStringLiteral("_") + safeBase(input);
    if (outputCount > 1)
        pattern += QStringLiteral("-%1").arg(outputIndex + 1);
    if (!extension.isEmpty() &&
        !pattern.endsWith(QStringLiteral(".") + extension, Qt::CaseInsensitive))
        pattern += QStringLiteral(".") + extension;
    return QDir(request.outputDir).filePath(pattern);
}

QJsonObject sanitizedParams(const QJsonObject &params)
{
    static const QStringList secrets = {
        QStringLiteral("password"), QStringLiteral("user_password"),
        QStringLiteral("owner_password"), QStringLiteral("document_password")};
    QJsonObject clean = params;
    for (const QString &key : secrets)
        clean.remove(key);
    return clean;
}

}  // namespace

BatchExecutor::BatchExecutor(Capabilities capabilities, BatchRequest request)
    : m_capabilities(std::move(capabilities)), m_request(std::move(request))
{
}

QJsonObject BatchExecutor::sanitizedRequest(const BatchRequest &request)
{
    QJsonObject object;
    object.insert(QStringLiteral("kind"), request.step.kind);
    object.insert(QStringLiteral("params"), sanitizedParams(request.step.params));
    object.insert(QStringLiteral("name_pattern"), request.namePattern);
    object.insert(QStringLiteral("zip_output"), request.zipOutput);
    return object;
}

OperationResult BatchExecutor::run(const RunCallbacks &callbacks) const
{
    QElapsedTimer timer;
    timer.start();
    OperationResult result;
    auto fail = [&result](const QString &code, const QString &message) {
        result.ok = false;
        result.errorCode = code;
        result.errorMessage = message;
        return result;
    };
    if (m_request.inputs.isEmpty())
        return fail(QStringLiteral("no_input"), tr("Select at least one input file."));
    if (m_request.inputs.size() > 100)
        return fail(QStringLiteral("too_many_inputs"),
                    tr("A batch can process at most 100 input files."));
    const WorkflowKindInfo *info = workflowKind(m_request.step.kind);
    if (!info || !info->each)
        return fail(QStringLiteral("unsupported_batch"),
                    tr("This operation cannot run as a batch."));
    if (m_request.step.kind == QLatin1String("encrypt") &&
        m_request.step.params.value(QStringLiteral("user_password")).toString().isEmpty())
        return fail(QStringLiteral("password_required"),
                    tr("Enter a password for batch encryption."));
    if (m_request.outputDir.trimmed().isEmpty())
        return fail(QStringLiteral("no_output"), tr("Select an output folder."));
    if (!QDir().mkpath(m_request.outputDir))
        return fail(QStringLiteral("output_unavailable"),
                    tr("The output folder is unavailable."));

    Processor processor(m_capabilities);
    QStringList successes;
    QJsonArray items;
    QStringList failures;
    int index = 0;
    bool canceled = false;
    for (const QString &input : m_request.inputs) {
        if (callbacks.cancel && callbacks.cancel()) {
            canceled = true;
            break;
        }
        const QString base = safeBase(input);
        Operation operation = workflowOperation(m_request.step, input, base);
        RunCallbacks itemCallbacks;
        const int inputCount = std::max(1, int(m_request.inputs.size()));
        const int span = std::max(1, 100 / inputCount);
        itemCallbacks.progress = [&](int value) {
            if (!callbacks.progress)
                return;
            if (value < 0) {
                callbacks.progress(-1);
                return;
            }
            callbacks.progress(std::min(99, index * span + (value * span) / 100));
        };
        itemCallbacks.cancel = callbacks.cancel;
        const OperationResult item = processor.run(
            operation, {input}, m_request.outputDir, base, itemCallbacks);
        QJsonObject summary;
        summary.insert(QStringLiteral("index"), index + 1);
        summary.insert(QStringLiteral("input"), QFileInfo(input).fileName());
        if (item.ok && !item.outputs.isEmpty()) {
            QStringList renamed;
            for (int outputIndex = 0; outputIndex < item.outputs.size();
                 ++outputIndex) {
                const QString source = item.outputs.at(outputIndex);
                const QString desired = formattedName(
                    m_request, input, source, index, outputIndex,
                    item.outputs.size());
                if (desired == source || desired.isEmpty()) {
                    renamed.append(source);
                    continue;
                }
                const QString target = uniqueTarget(m_request.outputDir,
                                                    QFileInfo(desired).fileName());
                if (!target.isEmpty() && QFile::rename(source, target))
                    renamed.append(target);
                else
                    renamed.append(source);
            }
            successes.append(renamed);
            summary.insert(QStringLiteral("status"), QStringLiteral("succeeded"));
            QJsonArray names;
            for (const QString &path : renamed)
                names.append(QFileInfo(path).fileName());
            summary.insert(QStringLiteral("outputs"), names);
        } else {
            const QString message = item.errorMessage.isEmpty()
                                        ? tr("The document failed.")
                                        : item.errorMessage;
            failures.append(QStringLiteral("%1: %2")
                                .arg(QFileInfo(input).fileName(), message));
            summary.insert(QStringLiteral("status"),
                           item.errorCode == QLatin1String("canceled")
                               ? QStringLiteral("canceled")
                               : QStringLiteral("failed"));
            summary.insert(QStringLiteral("error"), message);
        }
        items.append(summary);
        ++index;
    }

    if (m_request.zipOutput && !successes.isEmpty()) {
        QTemporaryDir zipStage(
            QDir(m_request.outputDir).filePath(QStringLiteral(".docforge-zip-XXXXXX")));
        if (zipStage.isValid()) {
            QJsonObject plan;
            plan.insert(QStringLiteral("files"), QJsonArray::fromStringList(successes));
            const QString zipName = uniqueTarget(
                m_request.outputDir, QStringLiteral("batch-output.zip"));
            plan.insert(QStringLiteral("output"), zipName);
            const QString planPath =
                QDir(zipStage.path()).filePath(QStringLiteral("zip.json"));
            QFile file(planPath);
            if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                file.write(QJsonDocument(plan).toJson(QJsonDocument::Compact));
                file.close();
                const ProcessResult zipped = HelperRuntime::instance().run(
                    QStringLiteral("zip_outputs.py"), {planPath},
                    zipStage.path(), 240000, callbacks.cancel);
                const QJsonDocument output =
                    QJsonDocument::fromJson(zipped.standardOutput.trimmed().toUtf8());
                if (zipped.exitCode == 0 && output.isObject() &&
                    output.object().value(QStringLiteral("ok")).toBool())
                    successes.append(zipName);
                else
                    failures.append(tr("ZIP creation failed."));
            }
        }
    }

    result.outputs = successes;
    result.details.insert(QStringLiteral("batch_items"),
                          QString::fromUtf8(QJsonDocument(items).toJson(QJsonDocument::Compact)));
    result.details.insert(QStringLiteral("batch_request"),
                          QString::fromUtf8(QJsonDocument(sanitizedRequest(m_request))
                                                .toJson(QJsonDocument::Compact)));
    result.details.insert(QStringLiteral("batch_failures"),
                          QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(failures))
                                                .toJson(QJsonDocument::Compact)));
    result.details.insert(QStringLiteral("partial"), !failures.isEmpty() && !successes.isEmpty());
    result.details.insert(QStringLiteral("succeeded"), successes.size());
    result.details.insert(QStringLiteral("failed"), failures.size());
    result.durationMs = timer.elapsed();
    if (canceled) {
        result.ok = false;
        result.errorCode = QStringLiteral("canceled");
        result.errorMessage = tr("The batch was canceled.");
        return result;
    }
    if (successes.isEmpty()) {
        result.ok = false;
        result.errorCode = QStringLiteral("batch_failed");
        result.errorMessage = failures.isEmpty()
                                  ? tr("The batch produced no output.")
                                  : failures.join(QLatin1Char('\n'));
        return result;
    }
    result.ok = true;
    if (!failures.isEmpty()) {
        result.details.insert(QStringLiteral("partial"), true);
        result.errorMessage = tr("%1 document(s) succeeded; %2 failed.")
                                  .arg(successes.size())
                                  .arg(failures.size());
    }
    return result;
}

}  // namespace df

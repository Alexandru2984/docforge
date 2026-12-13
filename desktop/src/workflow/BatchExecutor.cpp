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
    return QCoreApplication::translate("df::BatchExecutor", text);
}

QString safeBase(const QString &value)
{
    QString base = QFileInfo(value).completeBaseName().trimmed();
    if (base.isEmpty())
        base = QStringLiteral("document");
    return base.left(120);
}

QString formattedName(const BatchRequest &request, const QString &input,
                      const QString &output, int index, int outputIndex,
                      int outputCount)
{
    if (request.namePattern.trimmed().isEmpty())
        return output;
    QString pattern = request.namePattern;
    const bool includesName = pattern.contains(QStringLiteral("{name}"));
    const QFileInfo inputInfo(input);
    const QFileInfo outputInfo(output);
    const QString extension = outputInfo.suffix();
    pattern.replace(QStringLiteral("{name}"), safeBase(input));
    pattern.replace(QStringLiteral("{index}"), QString::number(index + 1)
                                                   .rightJustified(3, QLatin1Char('0')));
    pattern.replace(QStringLiteral("{date}"),
                    QDate::currentDate().toString(QStringLiteral("yyyy-MM-dd")));
    pattern.replace(QStringLiteral("{operation}"), request.step.kind);
    if (!includesName)
        pattern += QStringLiteral("_") + safeBase(input);
    if (outputCount > 1)
        pattern += QStringLiteral("-%1").arg(outputIndex + 1);
    if (!extension.isEmpty() &&
        !pattern.endsWith(QStringLiteral(".") + extension, Qt::CaseInsensitive))
        pattern += QStringLiteral(".") + extension;
    return pattern;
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

    QTemporaryDir work(QDir(m_request.outputDir).filePath(
        QStringLiteral(".docforge-batch-XXXXXX")));
    if (!work.isValid())
        return fail(QStringLiteral("output_unavailable"), tr("The output folder is unavailable."));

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
        const QString itemDir = QDir(work.path()).filePath(QString::number(index));
        const OperationResult item = processor.run(
            operation, {input}, itemDir, base, itemCallbacks);
        QJsonObject summary;
        summary.insert(QStringLiteral("index"), index + 1);
        summary.insert(QStringLiteral("input"), QFileInfo(input).fileName());
        QStringList published;
        QString message = item.errorMessage;
        if (item.ok) {
            for (int outputIndex = 0; outputIndex < item.outputs.size(); ++outputIndex) {
                const QString source = item.outputs.at(outputIndex);
                const QString desired = formattedName(m_request, input,
                    QFileInfo(source).fileName(), index, outputIndex, item.outputs.size());
                const QString target = Processor::publishStagedOutput(
                    source, m_request.outputDir, desired, m_request.inputs);
                if (target.isEmpty()) {
                    message = QCoreApplication::translate(
                        "Processor", "Cannot publish the output file: %1").arg(desired);
                    break;
                }
                published.append(target);
            }
        }
        successes.append(published);
        if (!published.isEmpty()) {
            QJsonArray names;
            for (const QString &path : published)
                names.append(QFileInfo(path).fileName());
            summary.insert(QStringLiteral("outputs"), names);
        }
        if (item.ok && !published.isEmpty() && published.size() == item.outputs.size()) {
            summary.insert(QStringLiteral("status"), QStringLiteral("succeeded"));
        } else {
            if (message.isEmpty())
                message = tr("The document failed.");
            failures.append(QStringLiteral("%1: %2")
                                .arg(QFileInfo(input).fileName(), message));
            canceled = item.errorCode == QLatin1String("canceled");
            summary.insert(QStringLiteral("status"),
                           canceled ? QStringLiteral("canceled")
                           : published.isEmpty() ? QStringLiteral("failed")
                                                 : QStringLiteral("partial"));
            summary.insert(QStringLiteral("error"), message);
        }
        items.append(summary);
        ++index;
        if (canceled)
            break;
    }

    if (!canceled && m_request.zipOutput && !successes.isEmpty()) {
        QJsonObject plan;
        plan.insert(QStringLiteral("files"), QJsonArray::fromStringList(successes));
        const QString stagedZip = QDir(work.path()).filePath(QStringLiteral("batch-output.zip"));
        plan.insert(QStringLiteral("output"), stagedZip);
        const QString planPath = QDir(work.path()).filePath(QStringLiteral("zip.json"));
        QFile file(planPath);
        const QByteArray json = QJsonDocument(plan).toJson(QJsonDocument::Compact);
        QString published;
        if (file.open(QIODevice::WriteOnly | QIODevice::NewOnly) &&
            file.write(json) == json.size() && file.flush()) {
            file.close();
            const ProcessResult zipped = HelperRuntime::instance().run(
                QStringLiteral("zip_outputs.py"), {planPath},
                work.path(), 240000, callbacks.cancel);
            canceled = zipped.canceled;
            const QJsonDocument response =
                QJsonDocument::fromJson(zipped.standardOutput.trimmed().toUtf8());
            if (!canceled && zipped.exitCode == 0 &&
                response.object().value(QStringLiteral("ok")).toBool())
                published = Processor::publishStagedOutput(
                    stagedZip, m_request.outputDir, QStringLiteral("batch-output.zip"),
                    m_request.inputs);
        }
        if (!published.isEmpty())
            successes.append(published);
        else if (!canceled)
            failures.append(tr("ZIP creation failed."));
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

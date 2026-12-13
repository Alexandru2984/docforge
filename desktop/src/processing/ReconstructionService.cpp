#include "processing/ReconstructionService.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtConcurrent>

#include "processing/HelperRuntime.h"

namespace df {

ReconstructionResult ReconstructionService::reconstruct(const QString &path)
{
    ReconstructionResult result;
    if (!HelperRuntime::instance().available()) {
        result.error = QCoreApplication::translate(
            "ReconstructionService", "The document helper runtime is not available.");
        return result;
    }
    QTemporaryDir work;
    if (!work.isValid()) {
        result.error = QCoreApplication::translate(
            "ReconstructionService", "Cannot create a temporary folder.");
        return result;
    }
    QJsonObject plan;
    plan.insert(QStringLiteral("input"), path);
    const QString planPath = QDir(work.path()).filePath(QStringLiteral("reconstruct.json"));
    QFile file(planPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        result.error = QCoreApplication::translate(
            "ReconstructionService", "Cannot write the reconstruction plan.");
        return result;
    }
    file.write(QJsonDocument(plan).toJson(QJsonDocument::Compact));
    file.close();
    const ProcessResult process = HelperRuntime::instance().run(
        QStringLiteral("reconstruct.py"), {planPath}, work.path(), 300000);
    const QJsonDocument document =
        QJsonDocument::fromJson(process.standardOutput.trimmed().toUtf8());
    if (process.exitCode != 0 || !document.isObject()) {
        result.error = process.standardError.trimmed().isEmpty()
                           ? QCoreApplication::translate(
                                 "ReconstructionService", "Reconstruction failed.")
                           : process.standardError.trimmed().left(400);
        return result;
    }
    const QJsonObject object = document.object();
    if (!object.value(QStringLiteral("ok")).toBool()) {
        result.error = object.value(QStringLiteral("detail")).toString(
            QCoreApplication::translate("ReconstructionService",
                                        "Reconstruction failed."));
        return result;
    }
    result.ok = true;
    result.html = object.value(QStringLiteral("html")).toString();
    result.pages = object.value(QStringLiteral("pages")).toInt();
    result.headings = object.value(QStringLiteral("headings")).toInt();
    result.paragraphs = object.value(QStringLiteral("paragraphs")).toInt();
    for (const QJsonValue &warning : object.value(QStringLiteral("warnings")).toArray())
        result.warnings.append(warning.toString());
    return result;
}

QFuture<ReconstructionResult> ReconstructionService::reconstructAsync(
    const QString &path)
{
    return QtConcurrent::run([path] { return reconstruct(path); });
}

}  // namespace df

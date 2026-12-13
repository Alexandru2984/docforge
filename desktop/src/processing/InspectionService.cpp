#include "processing/InspectionService.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QtConcurrent>

#include "processing/HelperRuntime.h"

namespace df {

bool InspectionService::available()
{
    return HelperRuntime::instance().available();
}

InspectionResult InspectionService::inspectBlocking(const QString &path)
{
    InspectionResult result;
    const HelperRuntime &runtime = HelperRuntime::instance();
    if (!runtime.available()) {
        result.error = QCoreApplication::translate(
            "InspectionService",
            "The document helper runtime is not available.");
        return result;
    }
    QTemporaryDir temporary;
    if (!temporary.isValid()) {
        result.error = QCoreApplication::translate("InspectionService",
                                                   "PDF inspection failed.");
        return result;
    }
    const ProcessResult process = runtime.run(
        QStringLiteral("pdfinspect.py"), {path}, temporary.path(), 180000);
    if (process.failedToStart || process.exitCode != 0) {
        result.error = process.standardError.trimmed().isEmpty()
                           ? QCoreApplication::translate("InspectionService",
                                                         "PDF inspection failed.")
                           : process.standardError.trimmed().left(400);
        return result;
    }
    const QJsonDocument document =
        QJsonDocument::fromJson(process.standardOutput.toUtf8());
    if (!document.isObject()) {
        result.error = QCoreApplication::translate("InspectionService",
                                                   "PDF inspection failed.");
        return result;
    }
    result.data = document.object();
    if (result.data.value(QStringLiteral("error")).toString() ==
        QLatin1String("invalid_pdf")) {
        result.error = result.data.value(QStringLiteral("detail")).toString(
            QCoreApplication::translate("InspectionService",
                                        "The PDF could not be inspected."));
        return result;
    }
    result.ok = true;
    return result;
}

QFuture<InspectionResult> InspectionService::inspectAsync(const QString &path)
{
    return QtConcurrent::run([path] { return inspectBlocking(path); });
}

bool InspectionService::inspect(const QString &path, QJsonObject *result,
                                QString *error)
{
    if (!result)
        return false;
    const InspectionResult inspection = inspectBlocking(path);
    if (!inspection.ok) {
        if (error)
            *error = inspection.error;
        return false;
    }
    *result = inspection.data;
    return true;
}

}  // namespace df

#include "processing/ImageService.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtConcurrent>

#include "processing/HelperRuntime.h"

namespace df {

ImageListResult ImageService::list(const QString &path)
{
    ImageListResult result;
    if (!HelperRuntime::instance().available()) {
        result.error = QCoreApplication::translate(
            "ImageService", "The document helper runtime is not available.");
        return result;
    }
    QTemporaryDir work;
    if (!work.isValid()) {
        result.error = QCoreApplication::translate("ImageService",
                                                   "Cannot create a temporary folder.");
        return result;
    }
    QJsonObject plan;
    plan.insert(QStringLiteral("input"), path);
    plan.insert(QStringLiteral("action"), QStringLiteral("list"));
    const QString planPath = QDir(work.path()).filePath(QStringLiteral("images.json"));
    QFile file(planPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        result.error = QCoreApplication::translate("ImageService",
                                                   "Cannot write the image inspection plan.");
        return result;
    }
    file.write(QJsonDocument(plan).toJson(QJsonDocument::Compact));
    file.close();
    const ProcessResult process = HelperRuntime::instance().run(
        QStringLiteral("images.py"), {planPath}, work.path(), 180000);
    const QJsonDocument document =
        QJsonDocument::fromJson(process.standardOutput.trimmed().toUtf8());
    if (process.exitCode != 0 || !document.isObject()) {
        result.error = process.standardError.trimmed().isEmpty()
                           ? QCoreApplication::translate(
                                 "ImageService", "Image inspection failed.")
                           : process.standardError.trimmed().left(400);
        return result;
    }
    const QJsonObject object = document.object();
    if (!object.value(QStringLiteral("ok")).toBool()) {
        result.error = object.value(QStringLiteral("detail")).toString(
            QCoreApplication::translate("ImageService", "Image inspection failed."));
        return result;
    }
    result.ok = true;
    result.images = object.value(QStringLiteral("images")).toArray();
    return result;
}

QFuture<ImageListResult> ImageService::listAsync(const QString &path)
{
    return QtConcurrent::run([path] { return list(path); });
}

}  // namespace df

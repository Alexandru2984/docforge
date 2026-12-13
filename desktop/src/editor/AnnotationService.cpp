#include "editor/AnnotationService.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include "processing/HelperRuntime.h"

namespace df {

bool AnnotationService::available()
{
    return HelperRuntime::instance().available();
}

bool AnnotationService::listAnnotations(const QString &path,
                                        QList<AnnotationInfo> *annotations,
                                        QString *error)
{
    if (!annotations)
        return false;
    annotations->clear();
    const HelperRuntime &runtime = HelperRuntime::instance();
    if (!runtime.available()) {
        if (error)
            *error = QCoreApplication::translate(
                "AnnotationService",
                "The document helper runtime is not available.");
        return false;
    }
    QTemporaryDir temporary;
    if (!temporary.isValid())
        return false;
    const ProcessResult result = runtime.run(
        QStringLiteral("annotations.py"),
        {QStringLiteral("list"), path}, temporary.path(), 120000);
    if (result.failedToStart || result.exitCode != 0) {
        if (error)
            *error = result.standardError.trimmed().isEmpty()
                         ? QCoreApplication::translate("AnnotationService",
                                                       "Annotation inspection failed.")
                         : result.standardError.trimmed().left(400);
        return false;
    }
    const QJsonDocument document =
        QJsonDocument::fromJson(result.standardOutput.toUtf8());
    if (!document.isObject() ||
        !document.object().value(QStringLiteral("ok")).toBool()) {
        if (error)
            *error = document.object()
                         .value(QStringLiteral("error"))
                         .toString(QCoreApplication::translate(
                             "AnnotationService", "Annotation inspection failed."));
        return false;
    }
    for (const QJsonValue &pageValue :
         document.object().value(QStringLiteral("pages")).toArray()) {
        const QJsonObject page = pageValue.toObject();
        const int pageIndex = page.value(QStringLiteral("index")).toInt();
        for (const QJsonValue &value :
             page.value(QStringLiteral("annotations")).toArray()) {
            const QJsonObject object = value.toObject();
            AnnotationInfo info;
            info.page = pageIndex;
            info.index = object.value(QStringLiteral("index")).toInt(-1);
            info.subtype = object.value(QStringLiteral("subtype")).toString();
            info.contents = object.value(QStringLiteral("contents")).toString();
            info.color = object.value(QStringLiteral("color")).toString();
            const QJsonArray rect = object.value(QStringLiteral("rect")).toArray();
            if (rect.size() == 4) {
                info.rect = QRectF(rect.at(0).toDouble(), rect.at(1).toDouble(),
                                   rect.at(2).toDouble(), rect.at(3).toDouble());
            }
            info.opacity =
                object.value(QStringLiteral("opacity")).toDouble(1.0);
            info.editable = object.value(QStringLiteral("editable")).toBool();
            info.reason = object.value(QStringLiteral("reason")).toString();
            annotations->append(info);
        }
    }
    return true;
}

}  // namespace df

#include "editor/NativeText.h"

#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include "processing/HelperRuntime.h"

namespace df {

bool NativeTextService::available()
{
    return HelperRuntime::instance().available();
}

bool NativeTextService::listRuns(const QString &path, QList<NativeTextRun> *runs,
                                 QString *error)
{
    if (!runs)
        return false;
    runs->clear();
    const HelperRuntime &runtime = HelperRuntime::instance();
    if (!runtime.available()) {
        if (error)
            *error = QCoreApplication::translate(
                "NativeText",
                "The document helper runtime is not available. Create the "
                "project virtual environment with pikepdf and reportlab.");
        return false;
    }

    QTemporaryDir temporary;
    if (!temporary.isValid()) {
        if (error)
            *error = QCoreApplication::translate("NativeText",
                                                 "Cannot create a temporary folder.");
        return false;
    }
    const ProcessResult result = runtime.run(
        QStringLiteral("native_text.py"), {QStringLiteral("list"), path},
        temporary.path(), 120000);
    if (result.failedToStart || result.exitCode != 0) {
        if (error)
            *error = result.standardError.trimmed().isEmpty()
                         ? QCoreApplication::translate(
                               "NativeText", "Text detection failed.")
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
                             "NativeText", "Text detection failed."));
        return false;
    }
    for (const QJsonValue &pageValue :
         document.object().value(QStringLiteral("pages")).toArray()) {
        const QJsonObject page = pageValue.toObject();
        const int pageIndex = page.value(QStringLiteral("index")).toInt();
        for (const QJsonValue &runValue :
             page.value(QStringLiteral("runs")).toArray()) {
            const QJsonObject run = runValue.toObject();
            NativeTextRun entry;
            entry.page = pageIndex;
            entry.instruction =
                run.value(QStringLiteral("instruction")).toInt(-1);
            for (const QJsonValue &value :
                 run.value(QStringLiteral("instructions")).toArray())
                entry.instructions.append(value.toInt());
            if (entry.instructions.isEmpty() && entry.instruction >= 0)
                entry.instructions.append(entry.instruction);
            entry.text = run.value(QStringLiteral("text")).toString();
            const QJsonArray rect = run.value(QStringLiteral("rect")).toArray();
            if (rect.size() == 4) {
                entry.rect = QRectF(rect.at(0).toDouble(), rect.at(1).toDouble(),
                                    rect.at(2).toDouble(), rect.at(3).toDouble());
            }
            entry.rotation = run.value(QStringLiteral("rotation")).toDouble();
            entry.runCount = run.value(QStringLiteral("runs")).toInt(1);
            entry.font = run.value(QStringLiteral("font")).toString();
            entry.encoding = run.value(QStringLiteral("encoding")).toString();
            entry.size = run.value(QStringLiteral("size")).toDouble();
            entry.editable = run.value(QStringLiteral("editable")).toBool();
            entry.reason = run.value(QStringLiteral("reason")).toString();
            runs->append(entry);
        }
    }
    return true;
}

}  // namespace df

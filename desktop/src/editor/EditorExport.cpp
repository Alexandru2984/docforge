#include "editor/EditorExport.h"

#include <QJsonArray>


#include "editor/EditorText.h"

namespace df {

QJsonObject buildEditorPlan(const EditorDocument &document,
                            const QList<TextReplacement> &replacements)
{
    QJsonObject plan;
    plan.insert(QStringLiteral("source"), document.sourcePath());
    plan.insert(QStringLiteral("activePage"), document.activePage());
    QJsonArray pages;
    for (int page = 0; page < document.pageCount(); ++page) {
        QJsonArray objects;
        for (const EditorObject &object : document.objects()) {
            if (object.page != page)
                continue;
            QJsonObject json = object.toJson();
            if (object.isTextual())
                json.insert(QStringLiteral("lines"),
                            editorTextLinesJson(object));
            objects.append(json);
        }
        if (objects.isEmpty())
            continue;
        QJsonObject entry;
        entry.insert(QStringLiteral("page"), page);
        entry.insert(QStringLiteral("objects"), objects);
        pages.append(entry);
    }
    plan.insert(QStringLiteral("pages"), pages);
    QJsonArray replacementsJson;
    for (const TextReplacement &replacement : replacements)
        replacementsJson.append(replacement.toJson());
    for (const TextReplacement &replacement : document.replacements())
        replacementsJson.append(replacement.toJson());
    plan.insert(QStringLiteral("replacements"), replacementsJson);
    return plan;
}

}  // namespace df

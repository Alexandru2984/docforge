#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>

#include "editor/EditorDocument.h"

namespace df {

QJsonObject buildEditorPlan(const EditorDocument &document,
                            const QList<TextReplacement> &replacements = {});

}  // namespace df

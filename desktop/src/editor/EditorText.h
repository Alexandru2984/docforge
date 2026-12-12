#pragma once

#include <QFont>
#include <QJsonArray>
#include <QList>
#include <QString>

#include "editor/EditorObject.h"

namespace df {

struct EditorTextWord
{
    QString text;
    qreal x{0};
};

struct EditorTextLine
{
    QString text;
    QList<EditorTextWord> words;
    qreal x{0};
    qreal baseline{0};
    qreal width{0};
};

QFont editorFont(const EditorObject &object, qreal scale = 1.0);
QList<EditorTextLine> layoutEditorText(const EditorObject &object);
QJsonArray editorTextLinesJson(const EditorObject &object);
qreal editorTextHeight(const QList<EditorTextLine> &lines,
                       const EditorObject &object);

}  // namespace df

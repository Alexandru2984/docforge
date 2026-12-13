#include "editor/EditorText.h"

#include <QFontMetricsF>
#include <QJsonObject>

#include <algorithm>

namespace df {
namespace {

QString resolvedFamily(const EditorObject &object)
{
    if (!object.fontFamily.trimmed().isEmpty())
        return object.fontFamily;
    return QStringLiteral("DejaVu Sans");
}

QList<QString> splitParagraphs(const QString &text)
{
    QList<QString> paragraphs;
    const QString normalized = text;
    int start = 0;
    for (int index = 0; index <= normalized.size(); ++index) {
        if (index == normalized.size() || normalized.at(index) == QLatin1Char('\n')) {
            paragraphs.append(normalized.mid(start, index - start));
            start = index + 1;
        }
    }
    if (paragraphs.isEmpty())
        paragraphs.append(QString());
    return paragraphs;
}

}  // namespace

QFont editorFont(const EditorObject &object, qreal scale)
{
    QFont font(resolvedFamily(object));
    // Qt converts point sizes using the logical DPI. Using 0.75 keeps one
    // point equal to one device-independent pixel at the standard 96 DPI,
    // which is how the PDF viewer maps points to pixels.
    font.setPointSizeF(std::max(1.0, object.pointSize * 0.75 * scale));
    font.setBold(object.bold);
    font.setItalic(object.italic);
    font.setUnderline(false);
    font.setStrikeOut(false);
    return font;
}

QList<EditorTextLine> layoutEditorText(const EditorObject &object)
{
    QList<EditorTextLine> result;
    if (!object.isTextual())
        return result;
    const QFont font = editorFont(object);
    const QFontMetricsF metrics(font);
    const qreal lineHeight = object.pointSize * std::max(0.8, object.lineSpacing);
    const qreal ascent = metrics.ascent();
    const qreal maxWidth = std::max(8.0, object.rect.width());
    const qreal spaceWidth = metrics.horizontalAdvance(QLatin1Char(' '));

    qreal baseline = ascent;
    bool firstParagraph = true;
    for (const QString &paragraph : splitParagraphs(object.text)) {
        if (!firstParagraph)
            baseline += std::max(0.0, object.paragraphSpacing);
        firstParagraph = false;
        QList<QString> lines;
        if (!object.wrap) {
            lines.append(paragraph);
        } else {
            QString current;
            const QList<QString> words =
                paragraph.split(QLatin1Char(' '), Qt::SkipEmptyParts);
            for (const QString &word : words) {
                const QString candidate =
                    current.isEmpty() ? word : current + QLatin1Char(' ') + word;
                if (!current.isEmpty() && metrics.horizontalAdvance(candidate) > maxWidth) {
                    lines.append(current);
                    current = word;
                } else {
                    current = candidate;
                }
            }
            if (!current.isEmpty() || words.isEmpty())
                lines.append(current);
        }

        bool firstLine = true;
        for (const QString &lineText : lines) {
            EditorTextLine line;
            line.text = lineText;
            line.baseline = baseline;
            line.width = metrics.horizontalAdvance(lineText);
            const qreal free = std::max(0.0, maxWidth - line.width);
            if (object.align == EditorTextAlign::Center)
                line.x = free / 2.0;
            else if (object.align == EditorTextAlign::Right)
                line.x = free;
            else
                line.x = 0.0;
            if (firstLine && object.indent > 0) {
                line.x += object.indent;
            }
            firstLine = false;

            if (object.align == EditorTextAlign::Justify && !lineText.isEmpty() &&
                lineText != lines.last()) {
                const QList<QString> words =
                    lineText.split(QLatin1Char(' '), Qt::SkipEmptyParts);
                const int gaps = std::max(0, int(words.size()) - 1);
                if (gaps > 0) {
                    const qreal extra = free / gaps;
                    qreal x = 0.0;
                    for (int index = 0; index < words.size(); ++index) {
                        EditorTextWord word;
                        word.text = words.at(index);
                        word.x = x;
                        line.words.append(word);
                        x += metrics.horizontalAdvance(word.text) + spaceWidth;
                        if (index < gaps)
                            x += extra - spaceWidth;
                    }
                }
            }
            if (line.words.isEmpty()) {
                EditorTextWord word;
                word.text = lineText;
                word.x = line.x;
                line.words.append(word);
            }
            result.append(line);
            baseline += lineHeight;
        }
    }
    return result;
}

QJsonArray editorTextLinesJson(const EditorObject &object)
{
    QJsonArray array;
    for (const EditorTextLine &line : layoutEditorText(object)) {
        QJsonObject entry;
        entry.insert(QStringLiteral("text"), line.text);
        entry.insert(QStringLiteral("x"), line.x);
        entry.insert(QStringLiteral("baseline"), line.baseline);
        entry.insert(QStringLiteral("width"), line.width);
        QJsonArray words;
        for (const EditorTextWord &word : line.words) {
            QJsonObject wordEntry;
            wordEntry.insert(QStringLiteral("text"), word.text);
            wordEntry.insert(QStringLiteral("x"), word.x);
            words.append(wordEntry);
        }
        entry.insert(QStringLiteral("words"), words);
        array.append(entry);
    }
    return array;
}

qreal editorTextHeight(const QList<EditorTextLine> &lines,
                       const EditorObject &object)
{
    if (lines.isEmpty())
        return object.pointSize * std::max(0.8, object.lineSpacing);
    return lines.last().baseline + object.pointSize * 0.25;
}

}  // namespace df

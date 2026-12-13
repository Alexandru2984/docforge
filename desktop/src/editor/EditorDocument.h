#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QSet>
#include <QSizeF>
#include <QStringList>

#include <functional>

#include "editor/EditorObject.h"

namespace df {

struct EditorCollisions
{
    bool pageBounds{false};
    int overlayObjects{0};
    int existingTextRegions{0};
    bool any() const
    {
        return pageBounds || overlayObjects > 0 || existingTextRegions > 0;
    }
};

struct TextReplacement
{
    int page{0};
    int instruction{-1};
    QList<int> instructions;
    QString oldText;
    QString newText;
    QRectF rect;

    QJsonObject toJson() const;
};

enum class EditorAlign {
    Left,
    HorizontalCenter,
    Right,
    Top,
    VerticalCenter,
    Bottom,
};

class EditorDocument : public QObject
{
    Q_OBJECT

public:
    explicit EditorDocument(QObject *parent = nullptr);

    void reset();
    void setSource(const QString &path, const QList<QSizeF> &pageSizes);
    QString sourcePath() const { return m_sourcePath; }
    QList<QSizeF> pageSizes() const { return m_pageSizes; }
    int pageCount() const { return int(m_pageSizes.size()); }
    qint64 sourceModifiedMs() const { return m_sourceModifiedMs; }
    qint64 sourceSize() const { return m_sourceSize; }
    void recordSourceState();

    int activePage() const { return m_activePage; }
    void setActivePage(int page);

    const QList<EditorObject> &objects() const { return m_objects; }
    QList<EditorObject> pageObjects(int page) const;
    EditorObject *object(const QString &id);
    const EditorObject *object(const QString &id) const;

    QStringList selectedIds() const;
    QSet<QString> selection() const { return m_selection; }
    bool hasSelection() const { return !m_selection.isEmpty(); }
    void select(const QString &id, bool additive = false);
    void selectAllOnPage();
    void clearSelection();
    void selectGroupOf(const QString &id, bool additive = false);

    QString addObject(EditorObject object, bool selectNew = true);
    QString addText(int page, const QRectF &rect, const QString &text = QString());
    QString addImage(int page, const QRectF &rect, const QString &path);
    QString addShape(int page, EditorObjectType type, const QRectF &rect);
    QString addInk(int page, const QPolygonF &points);
    bool removeSelected();
    bool duplicateSelected();
    bool duplicateToPage(int page);
    bool copySelected();
    bool paste();
    bool groupSelected();
    bool ungroupSelected();
    bool setLocked(bool locked);
    bool setVisible(bool visible);
    bool raiseSelected();
    bool lowerSelected();
    bool bringSelectedToFront();
    bool sendSelectedToBack();
    bool alignSelected(EditorAlign align);
    bool distributeSelected(bool horizontal);

    void mutateSelected(const std::function<void(EditorObject &)> &mutator,
                        const QString &label = QString());
    void beginChange();
    void endChange();
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    bool undo();
    bool redo();
    bool isModified() const { return m_modified; }
    void setModified(bool modified);

    int hitObject(int page, const QPointF &point) const;
    QRectF selectionBounds() const;

    void setPageTextBounds(int page, const QList<QRectF> &bounds);
    QList<QRectF> pageTextBounds(int page) const;
    EditorCollisions collisionsFor(const EditorObject &object) const;

    const QList<TextReplacement> &replacements() const { return m_replacements; }
    void setTextReplacement(const TextReplacement &replacement);
    void removeTextReplacement(int page, int instruction);
    void clearTextReplacements();

    QJsonObject toJson() const;
    bool fromJson(const QJsonObject &object, QString *error = nullptr);
    bool saveToFile(const QString &path, QString *error = nullptr) const;
    bool loadFromFile(const QString &path, QString *error = nullptr);

signals:
    void changed();
    void selectionChanged();

private:
    QJsonObject stateSnapshot() const;
    void restoreSnapshot(const QJsonObject &state);
    void pushUndo(const QJsonObject &state);
    void notifyChanged();
    void ensureOrder();

    QString m_sourcePath;
    QList<QSizeF> m_pageSizes;
    qint64 m_sourceModifiedMs{0};
    qint64 m_sourceSize{0};
    QList<EditorObject> m_objects;
    QList<TextReplacement> m_replacements;
    QHash<int, QList<QRectF>> m_pageTextBounds;
    QSet<QString> m_selection;
    QJsonArray m_clipboard;
    QList<QJsonObject> m_undo;
    QList<QJsonObject> m_redo;
    QJsonObject m_pending;
    int m_activePage{0};
    int m_nextGroup{1};
    bool m_modified{false};
};

}  // namespace df

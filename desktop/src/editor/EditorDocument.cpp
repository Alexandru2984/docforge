#include "editor/EditorDocument.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QUuid>

#include <algorithm>

#include "editor/EditorText.h"

namespace df {
namespace {

constexpr int kUndoLimit = 100;

}  // namespace

QJsonObject TextReplacement::toJson() const
{
    QJsonObject object;
    object.insert(QStringLiteral("page"), page);
    object.insert(QStringLiteral("instruction"), instruction);
    QJsonArray instructionArray;
    for (int value : instructions)
        instructionArray.append(value);
    if (!instructionArray.isEmpty())
        object.insert(QStringLiteral("instructions"), instructionArray);
    object.insert(QStringLiteral("old"), oldText);
    object.insert(QStringLiteral("new"), newText);
    if (rect.isValid()) {
        object.insert(QStringLiteral("rect"),
                      QJsonArray{rect.x(), rect.y(), rect.width(), rect.height()});
    }
    return object;
}

EditorDocument::EditorDocument(QObject *parent) : QObject(parent) {}

void EditorDocument::reset()
{
    m_sourcePath.clear();
    m_pageSizes.clear();
    m_sourceModifiedMs = 0;
    m_sourceSize = 0;
    m_objects.clear();
    m_replacements.clear();
    m_selection.clear();
    m_clipboard = QJsonArray();
    m_undo.clear();
    m_redo.clear();
    m_pending = QJsonObject();
    m_activePage = 0;
    m_nextGroup = 1;
    m_modified = false;
    emit selectionChanged();
    emit changed();
}

void EditorDocument::setSource(const QString &path, const QList<QSizeF> &pageSizes)
{
    m_sourcePath = path;
    m_pageSizes = pageSizes;
    recordSourceState();
    m_activePage = 0;
    m_selection.clear();
    emit selectionChanged();
    emit changed();
}

void EditorDocument::recordSourceState()
{
    const QFileInfo info(m_sourcePath);
    m_sourceModifiedMs = info.exists() ? info.lastModified().toMSecsSinceEpoch() : 0;
    m_sourceSize = info.exists() ? info.size() : 0;
}

void EditorDocument::setActivePage(int page)
{
    if (m_pageSizes.isEmpty())
        page = 0;
    else
        page = std::clamp(page, 0, int(m_pageSizes.size()) - 1);
    if (m_activePage == page)
        return;
    m_activePage = page;
    m_selection.clear();
    emit selectionChanged();
    emit changed();
}

QList<EditorObject> EditorDocument::pageObjects(int page) const
{
    QList<EditorObject> result;
    for (const EditorObject &object : m_objects) {
        if (object.page == page)
            result.append(object);
    }
    return result;
}

EditorObject *EditorDocument::object(const QString &id)
{
    for (EditorObject &object : m_objects) {
        if (object.id == id)
            return &object;
    }
    return nullptr;
}

const EditorObject *EditorDocument::object(const QString &id) const
{
    for (const EditorObject &object : m_objects) {
        if (object.id == id)
            return &object;
    }
    return nullptr;
}

QStringList EditorDocument::selectedIds() const
{
    return QStringList(m_selection.begin(), m_selection.end());
}

void EditorDocument::select(const QString &id, bool additive)
{
    if (!additive)
        m_selection.clear();
    if (id.isEmpty()) {
        emit selectionChanged();
        return;
    }
    const EditorObject *target = object(id);
    if (!target || target->page != m_activePage)
        return;
    if (additive && m_selection.contains(id))
        m_selection.remove(id);
    else
        m_selection.insert(id);
    emit selectionChanged();
}

void EditorDocument::selectAllOnPage()
{
    m_selection.clear();
    for (const EditorObject &object : m_objects) {
        if (object.page == m_activePage && object.visible && !object.locked)
            m_selection.insert(object.id);
    }
    emit selectionChanged();
}

void EditorDocument::clearSelection()
{
    if (m_selection.isEmpty())
        return;
    m_selection.clear();
    emit selectionChanged();
}

void EditorDocument::selectGroupOf(const QString &id, bool additive)
{
    const EditorObject *target = object(id);
    if (!target)
        return;
    if (!additive)
        m_selection.clear();
    if (target->group <= 0) {
        m_selection.insert(id);
    } else {
        for (const EditorObject &object : m_objects) {
            if (object.page == m_activePage && object.group == target->group)
                m_selection.insert(object.id);
        }
    }
    emit selectionChanged();
}

QString EditorDocument::addObject(EditorObject object, bool selectNew)
{
    beginChange();
    if (object.id.isEmpty())
        object.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    object.page = std::clamp(object.page, 0, std::max(0, pageCount() - 1));
    m_objects.append(object);
    if (selectNew) {
        m_selection.clear();
        m_selection.insert(object.id);
    }
    endChange();
    emit selectionChanged();
    return object.id;
}

QString EditorDocument::addText(int page, const QRectF &rect, const QString &text)
{
    EditorObject object;
    object.type = EditorObjectType::Text;
    object.page = page;
    object.rect = rect.normalized();
    object.text = text.isEmpty() ? tr("New text") : text;
    object.fontFamily = QStringLiteral("DejaVu Sans");
    object.pointSize = 14;
    object.color = QColor(0x1f, 0x23, 0x29);
    return addObject(object);
}

QString EditorDocument::addImage(int page, const QRectF &rect, const QString &path)
{
    EditorObject object;
    object.type = EditorObjectType::Image;
    object.page = page;
    object.rect = rect.normalized();
    object.imagePath = path;
    object.aspectLocked = true;
    return addObject(object);
}

QString EditorDocument::addShape(int page, EditorObjectType type, const QRectF &rect)
{
    EditorObject object;
    object.type = type;
    object.page = page;
    object.rect = rect.normalized();
    object.fill = QColor(47, 107, 216, 40);
    object.border = QColor(47, 107, 216);
    object.borderWidth = 1.2;
    if (type == EditorObjectType::Highlight)
        object.fill = QColor(255, 214, 64, 110);
    if (type == EditorObjectType::Line) {
        object.rect = QRectF(rect.topLeft(),
                             QSizeF(std::max(1.0, rect.width()),
                                    std::max(1.0, rect.height())));
        object.points = QPolygonF{
            object.rect.topLeft(),
            object.rect.topRight(),
        };
        object.border = QColor(0xc0, 0x39, 0x32);
        object.borderWidth = 2.0;
        object.fill = Qt::transparent;
    }
    if (type == EditorObjectType::Stamp) {
        object.text = tr("APPROVED");
        object.fontFamily = QStringLiteral("DejaVu Sans");
        object.pointSize = 20;
        object.bold = true;
        object.align = EditorTextAlign::Center;
        object.border = QColor(0x2d, 0x7d, 0x4f);
        object.borderWidth = 2.0;
        object.color = QColor(0x2d, 0x7d, 0x4f);
        object.fill = QColor(45, 125, 79, 25);
    }
    return addObject(object);
}

QString EditorDocument::addInk(int page, const QPolygonF &points)
{
    if (points.size() < 2)
        return {};
    EditorObject object;
    object.type = EditorObjectType::Ink;
    object.page = page;
    object.rect = points.boundingRect().normalized().adjusted(-2, -2, 2, 2);
    object.points = points;
    object.border = QColor(0x1f, 0x23, 0x29);
    object.borderWidth = 1.8;
    return addObject(object);
}

bool EditorDocument::removeSelected()
{
    if (m_selection.isEmpty())
        return false;
    beginChange();
    m_objects.erase(std::remove_if(m_objects.begin(), m_objects.end(),
                                   [this](const EditorObject &object) {
                                       return m_selection.contains(object.id);
                                   }),
                    m_objects.end());
    m_selection.clear();
    endChange();
    emit selectionChanged();
    return true;
}

bool EditorDocument::duplicateSelected()
{
    if (m_selection.isEmpty())
        return false;
    beginChange();
    QList<EditorObject> copies;
    for (const EditorObject &object : m_objects) {
        if (!m_selection.contains(object.id))
            continue;
        EditorObject copy = object;
        copy.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        copy.translate(QPointF(12, 12));
        copies.append(copy);
    }
    m_selection.clear();
    for (const EditorObject &copy : copies) {
        m_objects.append(copy);
        m_selection.insert(copy.id);
    }
    endChange();
    emit selectionChanged();
    return true;
}

bool EditorDocument::duplicateToPage(int page)
{
    if (m_selection.isEmpty() || page < 0 || page >= pageCount())
        return false;
    beginChange();
    QList<EditorObject> copies;
    for (const EditorObject &object : m_objects) {
        if (!m_selection.contains(object.id))
            continue;
        EditorObject copy = object;
        copy.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        copy.page = page;
        copies.append(copy);
    }
    m_selection.clear();
    for (const EditorObject &copy : copies) {
        m_objects.append(copy);
        m_selection.insert(copy.id);
    }
    endChange();
    emit selectionChanged();
    return true;
}

bool EditorDocument::copySelected()
{
    if (m_selection.isEmpty())
        return false;
    m_clipboard = QJsonArray();
    for (const EditorObject &object : m_objects) {
        if (m_selection.contains(object.id))
            m_clipboard.append(object.toJson());
    }
    return !m_clipboard.isEmpty();
}

bool EditorDocument::paste()
{
    if (m_clipboard.isEmpty())
        return false;
    beginChange();
    m_selection.clear();
    for (const QJsonValue &value : m_clipboard) {
        EditorObject object = EditorObject::fromJson(value.toObject());
        object.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        object.page = m_activePage;
        object.translate(QPointF(10, 10));
        m_objects.append(object);
        m_selection.insert(object.id);
    }
    endChange();
    emit selectionChanged();
    return true;
}

bool EditorDocument::groupSelected()
{
    if (m_selection.size() < 2)
        return false;
    beginChange();
    const int group = m_nextGroup++;
    for (EditorObject &object : m_objects) {
        if (m_selection.contains(object.id))
            object.group = group;
    }
    endChange();
    return true;
}

bool EditorDocument::ungroupSelected()
{
    bool changed = false;
    for (const QString &id : selectedIds()) {
        const EditorObject *object = this->object(id);
        if (object && object->group > 0)
            changed = true;
    }
    if (!changed)
        return false;
    beginChange();
    for (EditorObject &object : m_objects) {
        if (m_selection.contains(object.id))
            object.group = 0;
    }
    endChange();
    return true;
}

bool EditorDocument::setLocked(bool locked)
{
    if (m_selection.isEmpty())
        return false;
    beginChange();
    for (EditorObject &object : m_objects) {
        if (m_selection.contains(object.id))
            object.locked = locked;
    }
    endChange();
    return true;
}

bool EditorDocument::setVisible(bool visible)
{
    if (m_selection.isEmpty())
        return false;
    beginChange();
    for (EditorObject &object : m_objects) {
        if (m_selection.contains(object.id))
            object.visible = visible;
    }
    endChange();
    return true;
}

bool EditorDocument::raiseSelected()
{
    if (m_selection.isEmpty())
        return false;
    beginChange();
    for (int index = m_objects.size() - 2; index >= 0; --index) {
        if (m_selection.contains(m_objects.at(index).id) &&
            !m_selection.contains(m_objects.at(index + 1).id)) {
            m_objects.swapItemsAt(index, index + 1);
        }
    }
    endChange();
    return true;
}

bool EditorDocument::lowerSelected()
{
    if (m_selection.isEmpty())
        return false;
    beginChange();
    for (int index = 1; index < m_objects.size(); ++index) {
        if (m_selection.contains(m_objects.at(index).id) &&
            !m_selection.contains(m_objects.at(index - 1).id)) {
            m_objects.swapItemsAt(index, index - 1);
        }
    }
    endChange();
    return true;
}

bool EditorDocument::bringSelectedToFront()
{
    if (m_selection.isEmpty())
        return false;
    beginChange();
    QList<EditorObject> selected;
    QList<EditorObject> rest;
    for (const EditorObject &object : m_objects) {
        if (m_selection.contains(object.id))
            selected.append(object);
        else
            rest.append(object);
    }
    m_objects = rest + selected;
    endChange();
    return true;
}

bool EditorDocument::sendSelectedToBack()
{
    if (m_selection.isEmpty())
        return false;
    beginChange();
    QList<EditorObject> selected;
    QList<EditorObject> rest;
    for (const EditorObject &object : m_objects) {
        if (m_selection.contains(object.id))
            selected.append(object);
        else
            rest.append(object);
    }
    m_objects = selected + rest;
    endChange();
    return true;
}

bool EditorDocument::alignSelected(EditorAlign align)
{
    QList<EditorObject *> selected;
    for (EditorObject &object : m_objects) {
        if (m_selection.contains(object.id))
            selected.append(&object);
    }
    if (selected.size() < 2)
        return false;
    beginChange();
    QRectF bounds;
    for (const EditorObject *object : selected)
        bounds = bounds.isNull() ? object->bounds() : bounds.united(object->bounds());
    for (EditorObject *object : selected) {
        const QRectF own = object->bounds();
        switch (align) {
        case EditorAlign::Left:
            object->translate(QPointF(bounds.left() - own.left(), 0));
            break;
        case EditorAlign::HorizontalCenter:
            object->translate(QPointF(bounds.center().x() - own.center().x(), 0));
            break;
        case EditorAlign::Right:
            object->translate(QPointF(bounds.right() - own.right(), 0));
            break;
        case EditorAlign::Top:
            object->translate(QPointF(0, bounds.top() - own.top()));
            break;
        case EditorAlign::VerticalCenter:
            object->translate(QPointF(0, bounds.center().y() - own.center().y()));
            break;
        case EditorAlign::Bottom:
            object->translate(QPointF(0, bounds.bottom() - own.bottom()));
            break;
        }
    }
    endChange();
    return true;
}

bool EditorDocument::distributeSelected(bool horizontal)
{
    QList<EditorObject *> selected;
    for (EditorObject &object : m_objects) {
        if (m_selection.contains(object.id))
            selected.append(&object);
    }
    if (selected.size() < 3)
        return false;
    std::sort(selected.begin(), selected.end(),
              [horizontal](const EditorObject *a, const EditorObject *b) {
                  return horizontal ? a->bounds().center().x() < b->bounds().center().x()
                                    : a->bounds().center().y() < b->bounds().center().y();
              });
    const qreal first = horizontal ? selected.first()->bounds().center().x()
                                   : selected.first()->bounds().center().y();
    const qreal last = horizontal ? selected.last()->bounds().center().x()
                                  : selected.last()->bounds().center().y();
    const qreal step = (last - first) / (selected.size() - 1);
    beginChange();
    for (int index = 1; index < selected.size() - 1; ++index) {
        const QRectF bounds = selected.at(index)->bounds();
        if (horizontal)
            selected.at(index)->translate(
                QPointF(first + step * index - bounds.center().x(), 0));
        else
            selected.at(index)->translate(
                QPointF(0, first + step * index - bounds.center().y()));
    }
    endChange();
    return true;
}

void EditorDocument::mutateSelected(
    const std::function<void(EditorObject &)> &mutator, const QString &label)
{
    if (m_selection.isEmpty())
        return;
    beginChange();
    for (EditorObject &object : m_objects) {
        if (m_selection.contains(object.id) && !object.locked)
            mutator(object);
    }
    endChange();
}

void EditorDocument::beginChange()
{
    if (m_pending.isEmpty())
        m_pending = stateSnapshot();
}

void EditorDocument::endChange()
{
    if (m_pending.isEmpty())
        return;
    const QJsonObject state = stateSnapshot();
    if (state != m_pending) {
        pushUndo(m_pending);
        m_redo.clear();
        m_modified = true;
        emit changed();
    }
    m_pending = QJsonObject();
}

bool EditorDocument::undo()
{
    if (m_undo.isEmpty())
        return false;
    m_redo.append(stateSnapshot());
    const QJsonObject state = m_undo.takeLast();
    restoreSnapshot(state);
    m_modified = true;
    emit changed();
    emit selectionChanged();
    return true;
}

bool EditorDocument::redo()
{
    if (m_redo.isEmpty())
        return false;
    m_undo.append(stateSnapshot());
    const QJsonObject state = m_redo.takeLast();
    restoreSnapshot(state);
    m_modified = true;
    emit changed();
    emit selectionChanged();
    return true;
}

void EditorDocument::setModified(bool modified)
{
    if (m_modified == modified)
        return;
    m_modified = modified;
    emit changed();
}

int EditorDocument::hitObject(int page, const QPointF &point) const
{
    for (int index = m_objects.size() - 1; index >= 0; --index) {
        const EditorObject &object = m_objects.at(index);
        if (object.page == page && !object.locked && object.hitTest(point))
            return index;
    }
    return -1;
}

void EditorDocument::setTextReplacement(const TextReplacement &replacement)
{
    beginChange();
    for (int index = 0; index < m_replacements.size(); ++index) {
        if (m_replacements.at(index).page == replacement.page &&
            m_replacements.at(index).instruction == replacement.instruction) {
            m_replacements[index] = replacement;
            endChange();
            return;
        }
    }
    m_replacements.append(replacement);
    endChange();
}

void EditorDocument::removeTextReplacement(int page, int instruction)
{
    beginChange();
    m_replacements.erase(
        std::remove_if(m_replacements.begin(), m_replacements.end(),
                       [page, instruction](const TextReplacement &replacement) {
                           return replacement.page == page &&
                                  replacement.instruction == instruction;
                       }),
        m_replacements.end());
    endChange();
}

void EditorDocument::clearTextReplacements()
{
    if (m_replacements.isEmpty())
        return;
    beginChange();
    m_replacements.clear();
    endChange();
}

void EditorDocument::setPageTextBounds(int page, const QList<QRectF> &bounds)
{
    m_pageTextBounds.insert(page, bounds);
}

QList<QRectF> EditorDocument::pageTextBounds(int page) const
{
    return m_pageTextBounds.value(page);
}

EditorCollisions EditorDocument::collisionsFor(const EditorObject &object) const
{
    EditorCollisions collisions;
    if (object.page < 0 || object.page >= pageCount())
        return collisions;
    const QRectF pageRect(QPointF(0, 0), m_pageSizes.at(object.page));
    const QRectF bounds = object.bounds();
    const QRectF outside = bounds.adjusted(-1, -1, 1, 1);
    if (!pageRect.adjusted(-0.5, -0.5, 0.5, 0.5).contains(outside))
        collisions.pageBounds = true;
    for (const EditorObject &other : m_objects) {
        if (other.id == object.id || other.page != object.page || !other.visible)
            continue;
        if (other.group > 0 && other.group == object.group)
            continue;
        if (other.bounds().intersects(bounds))
            ++collisions.overlayObjects;
    }
    if (object.isTextual()) {
        for (const QRectF &text : m_pageTextBounds.value(object.page)) {
            if (text.intersects(bounds))
                ++collisions.existingTextRegions;
        }
    }
    return collisions;
}

QRectF EditorDocument::selectionBounds() const
{
    QRectF bounds;
    for (const EditorObject &object : m_objects) {
        if (!m_selection.contains(object.id))
            continue;
        bounds = bounds.isNull() ? object.bounds() : bounds.united(object.bounds());
    }
    return bounds;
}

QJsonObject EditorDocument::stateSnapshot() const
{
    QJsonObject state;
    QJsonArray objects;
    for (const EditorObject &object : m_objects)
        objects.append(object.toJson());
    state.insert(QStringLiteral("objects"), objects);
    state.insert(QStringLiteral("nextGroup"), m_nextGroup);
    QJsonArray replacements;
    for (const TextReplacement &replacement : m_replacements)
        replacements.append(replacement.toJson());
    state.insert(QStringLiteral("replacements"), replacements);
    return state;
}

void EditorDocument::restoreSnapshot(const QJsonObject &state)
{
    m_objects.clear();
    for (const QJsonValue &value : state.value(QStringLiteral("objects")).toArray())
        m_objects.append(EditorObject::fromJson(value.toObject()));
    m_nextGroup = state.value(QStringLiteral("nextGroup")).toInt(1);
    m_replacements.clear();
    for (const QJsonValue &value :
         state.value(QStringLiteral("replacements")).toArray()) {
        const QJsonObject object = value.toObject();
        TextReplacement replacement;
        replacement.page = object.value(QStringLiteral("page")).toInt();
        replacement.instruction = object.value(QStringLiteral("instruction")).toInt(-1);
        for (const QJsonValue &value :
             object.value(QStringLiteral("instructions")).toArray())
            replacement.instructions.append(value.toInt());
        if (replacement.instructions.isEmpty() && replacement.instruction >= 0)
            replacement.instructions.append(replacement.instruction);
        replacement.oldText = object.value(QStringLiteral("old")).toString();
        replacement.newText = object.value(QStringLiteral("new")).toString();
        const QJsonArray rect = object.value(QStringLiteral("rect")).toArray();
        if (rect.size() == 4) {
            replacement.rect = QRectF(rect.at(0).toDouble(), rect.at(1).toDouble(),
                                      rect.at(2).toDouble(), rect.at(3).toDouble());
        }
        m_replacements.append(replacement);
    }
    for (auto it = m_selection.begin(); it != m_selection.end();) {
        if (!object(*it))
            it = m_selection.erase(it);
        else
            ++it;
    }
}

void EditorDocument::pushUndo(const QJsonObject &state)
{
    m_undo.append(state);
    while (m_undo.size() > kUndoLimit)
        m_undo.removeFirst();
}

void EditorDocument::notifyChanged()
{
    emit changed();
}

void EditorDocument::ensureOrder()
{
    std::stable_sort(m_objects.begin(), m_objects.end(),
                     [](const EditorObject &a, const EditorObject &b) {
                         return a.page < b.page;
                     });
}

QJsonObject EditorDocument::toJson() const
{
    QJsonObject document;
    document.insert(QStringLiteral("version"), 1);
    document.insert(QStringLiteral("source"), m_sourcePath);
    document.insert(QStringLiteral("sourceModified"), m_sourceModifiedMs);
    document.insert(QStringLiteral("sourceSize"), m_sourceSize);
    document.insert(QStringLiteral("activePage"), m_activePage);
    document.insert(QStringLiteral("nextGroup"), m_nextGroup);
    QJsonArray sizes;
    for (const QSizeF &size : m_pageSizes)
        sizes.append(QJsonArray{size.width(), size.height()});
    document.insert(QStringLiteral("pageSizes"), sizes);
    QJsonArray objects;
    for (const EditorObject &object : m_objects)
        objects.append(object.toJson());
    document.insert(QStringLiteral("objects"), objects);
    QJsonArray replacements;
    for (const TextReplacement &replacement : m_replacements)
        replacements.append(replacement.toJson());
    document.insert(QStringLiteral("replacements"), replacements);
    return document;
}

bool EditorDocument::fromJson(const QJsonObject &object, QString *error)
{
    if (object.value(QStringLiteral("version")).toInt() != 1) {
        if (error)
            *error = tr("Unsupported draft version");
        return false;
    }
    m_sourcePath = object.value(QStringLiteral("source")).toString();
    m_sourceModifiedMs = qint64(object.value(QStringLiteral("sourceModified")).toDouble());
    m_sourceSize = qint64(object.value(QStringLiteral("sourceSize")).toDouble());
    m_activePage = object.value(QStringLiteral("activePage")).toInt();
    m_nextGroup = object.value(QStringLiteral("nextGroup")).toInt(1);
    m_pageSizes.clear();
    for (const QJsonValue &value :
         object.value(QStringLiteral("pageSizes")).toArray()) {
        const QJsonArray pair = value.toArray();
        if (pair.size() == 2)
            m_pageSizes.append(
                QSizeF(pair.at(0).toDouble(), pair.at(1).toDouble()));
    }
    m_objects.clear();
    for (const QJsonValue &value :
         object.value(QStringLiteral("objects")).toArray())
        m_objects.append(EditorObject::fromJson(value.toObject()));
    m_replacements.clear();
    for (const QJsonValue &value :
         object.value(QStringLiteral("replacements")).toArray()) {
        const QJsonObject entry = value.toObject();
        TextReplacement replacement;
        replacement.page = entry.value(QStringLiteral("page")).toInt();
        replacement.instruction = entry.value(QStringLiteral("instruction")).toInt(-1);
        for (const QJsonValue &value :
             entry.value(QStringLiteral("instructions")).toArray())
            replacement.instructions.append(value.toInt());
        if (replacement.instructions.isEmpty() && replacement.instruction >= 0)
            replacement.instructions.append(replacement.instruction);
        replacement.oldText = entry.value(QStringLiteral("old")).toString();
        replacement.newText = entry.value(QStringLiteral("new")).toString();
        const QJsonArray rect = entry.value(QStringLiteral("rect")).toArray();
        if (rect.size() == 4) {
            replacement.rect = QRectF(rect.at(0).toDouble(), rect.at(1).toDouble(),
                                      rect.at(2).toDouble(), rect.at(3).toDouble());
        }
        m_replacements.append(replacement);
    }
    m_selection.clear();
    m_undo.clear();
    m_redo.clear();
    m_modified = false;
    emit selectionChanged();
    emit changed();
    return true;
}

bool EditorDocument::saveToFile(const QString &path, QString *error) const
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    const QByteArray bytes = QJsonDocument(toJson()).toJson(QJsonDocument::Compact);
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}

bool EditorDocument::loadFromFile(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument json = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (json.isNull() || !json.isObject()) {
        if (error)
            *error = tr("The draft file is damaged: %1").arg(parseError.errorString());
        return false;
    }
    return fromJson(json.object(), error);
}

}  // namespace df

#include <QApplication>
#include "editor/EditorLayers.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>

#include "app/Icons.h"
#include "editor/EditorDocument.h"

namespace df {
namespace {

QString objectLabel(const EditorObject &object)
{
    switch (object.type) {
    case EditorObjectType::Text:
        return object.text.simplified().left(28).isEmpty()
                   ? QObject::tr("Text")
                   : object.text.simplified().left(28);
    case EditorObjectType::Image:
        return QObject::tr("Image");
    case EditorObjectType::Rectangle:
        return QObject::tr("Rectangle");
    case EditorObjectType::Ellipse:
        return QObject::tr("Ellipse");
    case EditorObjectType::Line:
        return QObject::tr("Line");
    case EditorObjectType::Ink:
        return QObject::tr("Ink");
    case EditorObjectType::Highlight:
        return QObject::tr("Highlight");
    case EditorObjectType::Signature:
        return QObject::tr("Signature");
    case EditorObjectType::Stamp:
        return QObject::tr("Stamp");
    }
    return QObject::tr("Object");
}

}  // namespace

EditorLayers::EditorLayers(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(5);

    auto *hint = new QLabel(tr("Objects on the current page"), this);
    hint->setProperty("role", "muted");
    layout->addWidget(hint);

    m_list = new QListWidget(this);
    m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_list->setAlternatingRowColors(true);
    layout->addWidget(m_list, 1);

    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(3);
    const auto makeButton = [this, buttons](const QString &icon,
                                            const QString &tooltip,
                                            const std::function<void()> &action) {
        auto *button = new QToolButton(this);
        button->setIcon(themeIcon(icon));
        button->setToolTip(tooltip);
        button->setAutoRaise(true);
        connect(button, &QToolButton::clicked, this, action);
        buttons->addWidget(button);
    };
    makeButton(QStringLiteral("bring-front"), tr("Bring to front"), [this] {
        if (m_document)
            m_document->bringSelectedToFront();
    });
    makeButton(QStringLiteral("send-back"), tr("Send to back"), [this] {
        if (m_document)
            m_document->sendSelectedToBack();
    });
    makeButton(QStringLiteral("duplicate"), tr("Duplicate"), [this] {
        if (m_document)
            m_document->duplicateSelected();
    });
    makeButton(QStringLiteral("group"), tr("Group"), [this] {
        if (m_document)
            m_document->groupSelected();
    });
    makeButton(QStringLiteral("ungroup"), tr("Ungroup"), [this] {
        if (m_document)
            m_document->ungroupSelected();
    });
    makeButton(QStringLiteral("trash"), tr("Delete"), [this] {
        if (m_document)
            m_document->removeSelected();
    });
    buttons->addStretch();
    layout->addLayout(buttons);

    connect(m_list, &QListWidget::currentItemChanged, this,
            [this](QListWidgetItem *current, QListWidgetItem *) {
                if (m_updating || !m_document || !current)
                    return;
                const QString id = current->data(Qt::UserRole).toString();
                m_document->select(id,
                                   QApplication::keyboardModifiers() &
                                       (Qt::ShiftModifier | Qt::ControlModifier));
            });
    connect(m_list, &QListWidget::itemChanged, this,
            [this](QListWidgetItem *item) {
                if (m_updating || !m_document || !item)
                    return;
                const QString id = item->data(Qt::UserRole).toString();
                EditorObject *object = m_document->object(id);
                if (!object)
                    return;
                const bool visible = item->checkState() == Qt::Checked;
                if (object->visible == visible)
                    return;
                m_document->beginChange();
                object->visible = visible;
                m_document->endChange();
            });
}

void EditorLayers::setDocument(EditorDocument *document)
{
    if (m_document)
        disconnect(m_document, nullptr, this, nullptr);
    m_document = document;
    if (m_document) {
        connect(m_document, &EditorDocument::selectionChanged, this,
                &EditorLayers::rebuild);
        connect(m_document, &EditorDocument::changed, this,
                &EditorLayers::refresh);
    }
    rebuild();
}

void EditorLayers::refresh()
{
    rebuild();
}

void EditorLayers::rebuild()
{
    if (!m_list)
        return;
    m_updating = true;
    const QSignalBlocker blocker(m_list);
    m_list->clear();
    if (m_document) {
        const QList<EditorObject> objects = m_document->objects();
        for (auto it = objects.crbegin(); it != objects.crend(); ++it) {
            if (it->page != m_document->activePage())
                continue;
            auto *item = new QListWidgetItem(objectLabel(*it), m_list);
            item->setData(Qt::UserRole, it->id);
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(it->visible ? Qt::Checked : Qt::Unchecked);
            if (it->locked)
                item->setIcon(themeIcon(QStringLiteral("lock")));
            if (!it->visible)
                item->setForeground(QColor(140, 140, 140));
            if (m_document->selection().contains(it->id))
                item->setSelected(true);
        }
    }
    m_updating = false;
}

void EditorLayers::selectCurrentItem()
{
    if (!m_list || !m_document)
        return;
    QListWidgetItem *item = m_list->currentItem();
    if (item)
        m_document->select(item->data(Qt::UserRole).toString());
}

}  // namespace df

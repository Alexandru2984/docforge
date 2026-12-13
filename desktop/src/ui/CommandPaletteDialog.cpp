#include "ui/CommandPaletteDialog.h"

#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QVBoxLayout>

namespace df {

CommandPaletteDialog::CommandPaletteDialog(
    const QList<CommandPaletteItem> &items, QWidget *parent)
    : QDialog(parent), m_items(items)
{
    setWindowTitle(tr("Command palette"));
    setModal(true);
    resize(680, 480);
    auto *layout = new QVBoxLayout(this);
    auto *hint = new QLabel(
        tr("Type to search commands, recent documents, workflows and settings."),
        this);
    hint->setProperty("role", "muted");
    layout->addWidget(hint);
    m_search = new QLineEdit(this);
    m_search->setObjectName(QStringLiteral("CommandPaletteSearch"));
    m_search->setPlaceholderText(tr("Search commands…"));
    layout->addWidget(m_search);
    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("CommandPaletteList"));
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setUniformItemSizes(false);
    layout->addWidget(m_list, 1);
    connect(m_search, &QLineEdit::textChanged, this,
            [this] { filter(); });
    connect(m_list, &QListWidget::itemActivated, this,
            [this](QListWidgetItem *) { triggerCurrent(); });
    connect(m_list, &QListWidget::itemClicked, this,
            [this](QListWidgetItem *) { triggerCurrent(); });
    filter();
    m_search->setFocus();
}

void CommandPaletteDialog::filter()
{
    const QString query = m_search->text().trimmed();
    m_list->clear();
    for (int index = 0; index < m_items.size(); ++index) {
        const CommandPaletteItem &item = m_items.at(index);
        const QString haystack = item.title + QLatin1Char(' ') + item.subtitle;
        if (!query.isEmpty() &&
            !haystack.contains(query, Qt::CaseInsensitive))
            continue;
        QString text = item.title;
        if (!item.shortcut.isEmpty())
            text += QStringLiteral("    ") + item.shortcut;
        if (!item.enabled)
            text += tr("  (unavailable)");
        auto *row = new QListWidgetItem(text, m_list);
        row->setData(Qt::UserRole, index);
        row->setFlags(item.enabled ? (Qt::ItemIsEnabled | Qt::ItemIsSelectable)
                                   : Qt::NoItemFlags);
        if (!item.subtitle.isEmpty())
            row->setToolTip(item.subtitle);
    }
    if (m_list->count() > 0) {
        m_list->setCurrentRow(0);
        for (int row = 0; row < m_list->count(); ++row) {
            if (m_list->item(row)->flags() & Qt::ItemIsEnabled) {
                m_list->setCurrentRow(row);
                break;
            }
        }
    }
}

int CommandPaletteDialog::visibleCount() const
{
    return m_list ? m_list->count() : 0;
}

void CommandPaletteDialog::setSearchText(const QString &text)
{
    if (m_search)
        m_search->setText(text);
}

bool CommandPaletteDialog::triggerFirstVisible()
{
    if (!m_list)
        return false;
    for (int row = 0; row < m_list->count(); ++row) {
        if (!(m_list->item(row)->flags() & Qt::ItemIsEnabled))
            continue;
        m_list->setCurrentRow(row);
        triggerCurrent();
        return true;
    }
    return false;
}

void CommandPaletteDialog::triggerCurrent()
{
    const QListWidgetItem *row = m_list->currentItem();
    if (!row || !(row->flags() & Qt::ItemIsEnabled))
        return;
    const int index = row->data(Qt::UserRole).toInt();
    if (index < 0 || index >= m_items.size())
        return;
    const std::function<void()> callback = m_items.at(index).callback;
    if (!callback)
        return;
    accept();
    callback();
}

}  // namespace df

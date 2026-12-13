#include "ui/TrashDialog.h"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include "core/Database.h"
#include "core/DocumentLifecycle.h"

namespace df {
namespace {

QString formatSize(qint64 bytes)
{
    return QLocale().formattedDataSize(bytes, 2,
                                       QLocale::DataSizeTraditionalFormat);
}

}  // namespace

TrashDialog::TrashDialog(Database *database, DocumentLifecycle *lifecycle,
                         QWidget *parent)
    : QDialog(parent), m_database(database), m_lifecycle(lifecycle)
{
    setWindowTitle(tr("Trash"));
    resize(860, 560);
    buildUi();
    refresh();
}

void TrashDialog::buildUi()
{
    auto *layout = new QVBoxLayout(this);
    auto *hint = new QLabel(
        tr("Trashed items remain local until you restore them or delete them "
           "permanently. DocForge never deletes external references or their "
           "original files."),
        this);
    hint->setWordWrap(true);
    hint->setProperty("role", "muted");
    layout->addWidget(hint);
    m_summary = new QLabel(this);
    m_summary->setObjectName(QStringLiteral("TrashSummary"));
    layout->addWidget(m_summary);
    m_table = new QTableWidget(this);
    m_table->setObjectName(QStringLiteral("TrashTable"));
    m_table->setColumnCount(4);
    m_table->setHorizontalHeaderLabels(
        {tr("Type"), tr("Item"), tr("Size"), tr("Location")});
    m_table->verticalHeader()->hide();
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    layout->addWidget(m_table, 1);
    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("TrashStatus"));
    m_status->setProperty("role", "muted");
    m_status->setWordWrap(true);
    layout->addWidget(m_status);
    auto *buttons = new QHBoxLayout;
    m_restoreButton = new QPushButton(tr("Restore"), this);
    m_deleteButton = new QPushButton(tr("Delete permanently…"), this);
    auto *empty = new QPushButton(tr("Empty trash…"), this);
    auto *close = new QPushButton(tr("Close"), this);
    buttons->addWidget(m_restoreButton);
    buttons->addWidget(m_deleteButton);
    buttons->addWidget(empty);
    buttons->addStretch();
    buttons->addWidget(close);
    layout->addLayout(buttons);
    connect(close, &QPushButton::clicked, this, &QDialog::accept);
    connect(m_table, &QTableWidget::itemSelectionChanged, this,
            [this] { updateButtons(); });
    connect(m_restoreButton, &QPushButton::clicked, this, [this] {
        QString error;
        if (!restoreSelected(&error))
            QMessageBox::warning(this, tr("Restore failed"), error);
    });
    connect(m_deleteButton, &QPushButton::clicked, this, [this] {
        if (QMessageBox::warning(
                this, tr("Delete permanently"),
                tr("Permanently delete the selected item? This cannot be undone."),
                QMessageBox::Cancel | QMessageBox::Yes,
                QMessageBox::Cancel) != QMessageBox::Yes)
            return;
        QString error;
        if (!deleteSelectedPermanently(&error))
            QMessageBox::warning(this, tr("Delete failed"), error);
    });
    connect(empty, &QPushButton::clicked, this, [this] {
        if (QMessageBox::warning(
                this, tr("Empty trash"),
                tr("Permanently delete every item in Trash? This cannot be undone "
                   "and does not delete external references."),
                QMessageBox::Cancel | QMessageBox::Yes,
                QMessageBox::Cancel) != QMessageBox::Yes)
            return;
        QString error;
        if (!emptyTrash(&error))
            QMessageBox::warning(this, tr("Empty trash failed"), error);
    });
    updateButtons();
}

void TrashDialog::refresh()
{
    if (!m_database) {
        m_summary->setText(tr("The local database is unavailable."));
        return;
    }
    QList<Entry> entries;
    for (const LibraryItem &item : m_database->trashedLibraryItems(500)) {
        Entry entry;
        entry.kind = QStringLiteral("document");
        entry.id = item.id;
        entry.title = item.title;
        entry.path = item.managedPath.isEmpty() ? item.path : item.managedPath;
        entry.size = item.sizeBytes;
        entries.append(entry);
    }
    for (const DocumentVersion &version : m_database->trashedDocumentVersions(500)) {
        Entry entry;
        entry.kind = QStringLiteral("version");
        entry.id = version.id;
        entry.title = tr("Version v%1 of document #%2")
                          .arg(version.versionNumber)
                          .arg(version.documentId);
        entry.path = version.path;
        entry.size = version.sizeBytes;
        entries.append(entry);
    }
    m_table->setRowCount(entries.size());
    for (int row = 0; row < entries.size(); ++row) {
        const Entry &entry = entries.at(row);
        auto *kind = new QTableWidgetItem(
            entry.kind == QLatin1String("document") ? tr("Managed document")
                                                    : tr("Version"));
        kind->setData(Qt::UserRole, entry.kind);
        kind->setData(Qt::UserRole + 1, entry.id);
        m_table->setItem(row, 0, kind);
        m_table->setItem(row, 1, new QTableWidgetItem(entry.title));
        m_table->setItem(row, 2, new QTableWidgetItem(formatSize(entry.size)));
        m_table->setItem(row, 3, new QTableWidgetItem(entry.path));
    }
    m_summary->setText(
        tr("%1 item(s) in trash · DocForge storage: %2")
            .arg(entries.size())
            .arg(formatSize(m_database->storageUsageBytes())));
    if (!entries.isEmpty() && m_table->currentRow() < 0)
        m_table->selectRow(0);
    updateButtons();
}

int TrashDialog::itemCount() const
{
    return m_table ? m_table->rowCount() : 0;
}

int TrashDialog::selectedRow() const
{
    return m_table ? m_table->currentRow() : -1;
}

TrashDialog::Entry TrashDialog::selectedEntry() const
{
    Entry entry;
    const int row = selectedRow();
    if (row < 0)
        return entry;
    QTableWidgetItem *kind = m_table->item(row, 0);
    if (!kind)
        return entry;
    entry.kind = kind->data(Qt::UserRole).toString();
    entry.id = kind->data(Qt::UserRole + 1).toLongLong();
    entry.title = m_table->item(row, 1)->text();
    entry.path = m_table->item(row, 3)->text();
    return entry;
}

bool TrashDialog::restoreSelected(QString *error)
{
    const Entry entry = selectedEntry();
    if (!m_lifecycle || entry.id == 0) {
        if (error)
            *error = tr("Select an item first.");
        return false;
    }
    const bool ok = entry.kind == QLatin1String("document")
                        ? m_lifecycle->restoreDocument(entry.id, error)
                        : m_lifecycle->restoreVersion(entry.id, error);
    if (ok) {
        refresh();
        m_status->setText(tr("Restored “%1”.").arg(entry.title));
    }
    return ok;
}

bool TrashDialog::deleteSelectedPermanently(QString *error)
{
    const Entry entry = selectedEntry();
    if (!m_lifecycle || entry.id == 0) {
        if (error)
            *error = tr("Select an item first.");
        return false;
    }
    const bool ok = entry.kind == QLatin1String("document")
                        ? m_lifecycle->deleteDocumentPermanently(entry.id, error)
                        : m_lifecycle->deleteVersionPermanently(entry.id, error);
    if (ok) {
        refresh();
        m_status->setText(tr("Permanently deleted “%1”.").arg(entry.title));
    }
    return ok;
}

bool TrashDialog::emptyTrash(QString *error)
{
    if (!m_database || !m_lifecycle) {
        if (error)
            *error = tr("The lifecycle service is unavailable.");
        return false;
    }
    const QList<LibraryItem> documents = m_database->trashedLibraryItems(1000);
    const QList<DocumentVersion> versions = m_database->trashedDocumentVersions(1000);
    for (const DocumentVersion &version : versions) {
        if (!m_lifecycle->deleteVersionPermanently(version.id, error))
            return false;
    }
    for (const LibraryItem &document : documents) {
        if (!m_lifecycle->deleteDocumentPermanently(document.id, error))
            return false;
    }
    refresh();
    m_status->setText(tr("Trash emptied."));
    return true;
}

void TrashDialog::updateButtons()
{
    const bool selected = selectedRow() >= 0;
    m_restoreButton->setEnabled(selected);
    m_deleteButton->setEnabled(selected);
}

}  // namespace df

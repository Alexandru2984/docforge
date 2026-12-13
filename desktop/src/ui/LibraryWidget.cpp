#include "ui/LibraryWidget.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QLocale>
#include <QSignalBlocker>
#include <QThread>
#include <QComboBox>
#include <QDesktopServices>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPdfDocument>
#include <QPushButton>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QUrl>
#include <QVBoxLayout>
#include <QDateTime>

#include <algorithm>
#include <memory>

#include "app/Icons.h"
#include "core/AppPaths.h"
#include "core/Database.h"
#include "core/DocumentLifecycle.h"
#include "core/Settings.h"
#include "processing/Processor.h"

namespace df {
namespace {

QStringList splitTags(const QString &text)
{
    QStringList tags;
    for (const QString &part : text.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        const QString tag = part.trimmed();
        if (!tag.isEmpty() && !tags.contains(tag, Qt::CaseInsensitive))
            tags.append(tag);
    }
    return tags;
}

QString humanSize(qint64 bytes)
{
    if (bytes <= 0)
        return QString();
    return QLocale().formattedDataSize(bytes, 1, QLocale::DataSizeTraditionalFormat);
}

}  // namespace

LibraryWidget::LibraryWidget(QWidget *parent) : QWidget(parent)
{
    buildUi();
}

void LibraryWidget::buildUi()
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 18, 24, 16);
    layout->setSpacing(10);

    m_title = new QLabel(this);
    m_title->setProperty("role", "title");
    m_subtitle = new QLabel(this);
    m_subtitle->setProperty("role", "muted");
    layout->addWidget(m_title);
    layout->addWidget(m_subtitle);

    auto *toolbar = new QHBoxLayout;
    toolbar->setSpacing(6);
    m_search = new QLineEdit(this);
    m_search->setObjectName(QStringLiteral("LibrarySearch"));
    m_search->setClearButtonEnabled(true);
    m_search->setMaximumWidth(260);
    m_filter = new QComboBox(this);
    m_filter->setObjectName(QStringLiteral("LibraryFilter"));
    m_filter->addItem(QString(), QStringLiteral("all"));
    m_filter->addItem(QString(), QStringLiteral("favorites"));
    m_filter->addItem(QString(), QStringLiteral("missing"));
    m_collection = new QComboBox(this);
    m_collection->setObjectName(QStringLiteral("LibraryCollection"));
    m_collection->addItem(QString(), QString());
    m_sort = new QComboBox(this);
    m_sort->setObjectName(QStringLiteral("LibrarySort"));
    m_sort->addItem(QString(), QStringLiteral("recent"));
    m_sort->addItem(QString(), QStringLiteral("title"));
    m_sort->addItem(QString(), QStringLiteral("size"));
    m_sort->addItem(QString(), QStringLiteral("pages"));
    toolbar->addWidget(m_search);
    toolbar->addWidget(m_filter);
    toolbar->addWidget(m_collection);
    toolbar->addWidget(m_sort);
    toolbar->addStretch();

    auto *addReference = new QPushButton(this);
    addReference->setIcon(themeIcon(QStringLiteral("open")));
    addReference->setObjectName(QStringLiteral("AddReferenceButton"));
    auto *importCopy = new QPushButton(this);
    importCopy->setIcon(themeIcon(QStringLiteral("duplicate")));
    importCopy->setObjectName(QStringLiteral("ImportCopyButton"));
    auto *open = new QPushButton(this);
    open->setIcon(themeIcon(QStringLiteral("page")));
    auto *folder = new QPushButton(this);
    auto *remove = new QPushButton(this);
    remove->setIcon(themeIcon(QStringLiteral("trash")));
    toolbar->addWidget(addReference);
    toolbar->addWidget(importCopy);
    toolbar->addWidget(open);
    toolbar->addWidget(folder);
    toolbar->addWidget(remove);
    layout->addLayout(toolbar);

    m_table = new QTableWidget(this);
    m_table->setObjectName(QStringLiteral("LibraryTable"));
    m_table->setColumnCount(7);
    m_table->verticalHeader()->hide();
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->setSortingEnabled(false);
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    layout->addWidget(m_table, 1);

    m_empty = new QLabel(this);
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setWordWrap(true);
    m_empty->setProperty("role", "muted");
    layout->addWidget(m_empty, 1);

    connect(m_search, &QLineEdit::textChanged, this, [this] { reload(); });
    connect(m_filter, &QComboBox::currentIndexChanged, this, [this] { reload(); });
    connect(m_collection, &QComboBox::currentIndexChanged, this, [this] { reload(); });
    connect(m_sort, &QComboBox::currentIndexChanged, this, [this] { reload(); });
    connect(addReference, &QPushButton::clicked, this, &LibraryWidget::addReference);
    connect(importCopy, &QPushButton::clicked, this, &LibraryWidget::importCopy);
    connect(open, &QPushButton::clicked, this, &LibraryWidget::openSelected);
    connect(folder, &QPushButton::clicked, this, &LibraryWidget::openFolderSelected);
    connect(remove, &QPushButton::clicked, this, &LibraryWidget::removeSelected);
    connect(m_table, &QTableWidget::cellDoubleClicked, this,
            [this](int, int) { openSelected(); });
    connect(m_table, &QTableWidget::customContextMenuRequested, this,
            &LibraryWidget::showContextMenu);
    retranslate();
}

void LibraryWidget::setDatabase(Database *database)
{
    m_database = database;
    reload();
}

void LibraryWidget::refresh()
{
    reload();
}

void LibraryWidget::retranslate()
{
    m_title->setText(tr("Document library"));
    m_subtitle->setText(
        tr("References and app-managed copies. Removing a reference never "
           "deletes the original file."));
    m_search->setPlaceholderText(tr("Search title, folder or tag"));
    m_filter->setItemText(0, tr("All documents"));
    m_filter->setItemText(1, tr("Favorites"));
    m_filter->setItemText(2, tr("Missing files"));
    m_collection->setItemText(0, tr("All collections"));
    m_sort->setItemText(0, tr("Recently updated"));
    m_sort->setItemText(1, tr("Title"));
    m_sort->setItemText(2, tr("Size"));
    m_sort->setItemText(3, tr("Pages"));
    const QStringList headers{tr("Title"), tr("Folder"), tr("Pages"), tr("Size"),
                              tr("Tags"), tr("Collection"), tr("Updated")};
    m_table->setHorizontalHeaderLabels(headers);
    auto *referenceButton = findChild<QPushButton *>(
        QStringLiteral("AddReferenceButton"));
    auto *copyButton = findChild<QPushButton *>(QStringLiteral("ImportCopyButton"));
    if (referenceButton)
        referenceButton->setText(tr("Add reference…"));
    if (copyButton)
        copyButton->setText(tr("Import copy…"));
    if (m_empty)
        m_empty->setText(tr("The library is empty. Add a reference or import a copy."));
    reload();
}

void LibraryWidget::reload()
{
    if (!m_table || !m_database)
        return;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const QList<LibraryItem> items = m_database->libraryItems();
    QApplication::restoreOverrideCursor();

    const QString query = m_search->text().trimmed();
    const QString filter = m_filter->currentData().toString();
    const QString collection = m_collection->currentData().toString();
    const QString sort = m_sort->currentData().toString();

    QList<LibraryItem> filtered;
    for (const LibraryItem &item : items) {
        if (!query.isEmpty()) {
            bool matches = item.title.contains(query, Qt::CaseInsensitive) ||
                           item.path.contains(query, Qt::CaseInsensitive) ||
                           item.collection.contains(query, Qt::CaseInsensitive);
            for (const QString &tag : item.tags)
                matches = matches || tag.contains(query, Qt::CaseInsensitive);
            if (!matches)
                continue;
        }
        if (filter == QLatin1String("favorites") && !item.favorite)
            continue;
        if (filter == QLatin1String("missing") && !item.missing)
            continue;
        if (!collection.isEmpty() && item.collection != collection)
            continue;
        filtered.append(item);
    }
    std::stable_sort(filtered.begin(), filtered.end(),
                     [sort](const LibraryItem &a, const LibraryItem &b) {
                         if (sort == QLatin1String("title"))
                             return a.title.compare(b.title, Qt::CaseInsensitive) < 0;
                         if (sort == QLatin1String("size"))
                             return a.sizeBytes > b.sizeBytes;
                         if (sort == QLatin1String("pages"))
                             return a.pageCount > b.pageCount;
                         return a.updatedAt > b.updatedAt;
                     });

    m_table->setRowCount(filtered.size());
    for (int row = 0; row < filtered.size(); ++row) {
        const LibraryItem &item = filtered.at(row);
        const QString effective =
            item.managedPath.isEmpty() ? item.path : item.managedPath;
        auto *title = new QTableWidgetItem(
            (item.favorite ? QStringLiteral("★ ") : QString()) + item.title);
        if (item.missing) {
            title->setForeground(QColor(170, 80, 80));
            title->setToolTip(tr("The file is missing from this computer."));
        }
        title->setData(Qt::UserRole, item.id);
        title->setData(Qt::UserRole + 1, item.managedPath.isEmpty() ? item.path
                                                                   : item.managedPath);
        m_table->setItem(row, 0, title);
        auto *folder = new QTableWidgetItem(QFileInfo(effective).absolutePath());
        folder->setToolTip(effective);
        m_table->setItem(row, 1, folder);
        auto *pages = new QTableWidgetItem(
            item.pageCount > 0 ? QString::number(item.pageCount) : QString());
        pages->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        m_table->setItem(row, 2, pages);
        auto *size = new QTableWidgetItem(humanSize(item.sizeBytes));
        size->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        m_table->setItem(row, 3, size);
        m_table->setItem(row, 4, new QTableWidgetItem(item.tags.join(QStringLiteral(", "))));
        m_table->setItem(row, 5, new QTableWidgetItem(item.collection));
        m_table->setItem(row, 6,
                         new QTableWidgetItem(
                             QLocale().toString(QDateTime::fromMSecsSinceEpoch(
                                                    item.updatedAt),
                                                QLocale::ShortFormat)));
    }

    QStringList collections = m_database->libraryCollections();
    for (const LibraryItem &item : items) {
        if (!item.collection.isEmpty() &&
            !collections.contains(item.collection, Qt::CaseInsensitive))
            collections.append(item.collection);
    }
    collections.sort(Qt::CaseInsensitive);
    const QString currentCollection = m_collection->currentData().toString();
    const QSignalBlocker blocker(m_collection);
    m_collection->clear();
    m_collection->addItem(tr("All collections"), QString());
    for (const QString &name : collections)
        m_collection->addItem(name, name);
    const int index = m_collection->findData(currentCollection);
    if (index >= 0)
        m_collection->setCurrentIndex(index);
    updateEmptyState();
}

void LibraryWidget::updateEmptyState()
{
    const bool empty = m_table->rowCount() == 0;
    m_table->setVisible(!empty);
    m_empty->setVisible(empty);
}

qint64 LibraryWidget::selectedId() const
{
    const int row = m_table->currentRow();
    if (row < 0)
        return 0;
    QTableWidgetItem *item = m_table->item(row, 0);
    return item ? item->data(Qt::UserRole).toLongLong() : 0;
}

QString LibraryWidget::selectedEffectivePath() const
{
    const int row = m_table->currentRow();
    if (row < 0)
        return {};
    QTableWidgetItem *item = m_table->item(row, 0);
    return item ? item->data(Qt::UserRole + 1).toString() : QString();
}

int LibraryWidget::pageCountFor(const QString &path, bool *recognized) const
{
    if (recognized)
        *recognized = false;
    QPdfDocument document;
    document.load(path);
    for (int attempt = 0; attempt < 250; ++attempt) {
        if (document.status() == QPdfDocument::Status::Ready) {
            if (recognized)
                *recognized = true;
            return document.pageCount();
        }
        if (document.status() == QPdfDocument::Status::Error) {
            if (recognized)
                *recognized = document.error() == QPdfDocument::Error::IncorrectPassword;
            return 0;
        }
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        QThread::msleep(10);
    }
    return 0;
}

void LibraryWidget::addReference()
{
    if (!m_database)
        return;
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Add a document reference"), Settings::lastDirectory(),
        tr("PDF documents (*.pdf)"));
    if (path.isEmpty())
        return;
    Settings::setLastDirectory(QFileInfo(path).absolutePath());
    QString error;
    if (!addReferenceFile(path, &error))
        QMessageBox::warning(this, tr("Cannot add document"), error);
}

void LibraryWidget::importCopy()
{
    if (!m_database)
        return;
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Import a managed copy"), Settings::lastDirectory(),
        tr("PDF documents (*.pdf)"));
    if (path.isEmpty())
        return;
    Settings::setLastDirectory(QFileInfo(path).absolutePath());
    QString error;
    if (!importCopyFile(path, &error))
        QMessageBox::warning(this, tr("Cannot import document"), error);
}

void LibraryWidget::openSelected()
{
    const QString path = selectedEffectivePath();
    if (path.isEmpty())
        return;
    if (!QFileInfo::exists(path)) {
        QMessageBox::warning(
            this, tr("File is missing"),
            tr("The document is no longer available at:\n%1").arg(path));
        return;
    }
    emit openPathRequested(path);
}

bool LibraryWidget::openItemAt(int row)
{
    if (!m_table || row < 0 || row >= m_table->rowCount())
        return false;
    m_table->setCurrentCell(row, 0);
    const QString path = selectedEffectivePath();
    if (path.isEmpty())
        return false;
    if (!QFileInfo::exists(path)) {
        QMessageBox::warning(
            this, tr("File is missing"),
            tr("The document is no longer available at:\n%1").arg(path));
        return false;
    }
    emit openPathRequested(path);
    return true;
}

void LibraryWidget::openFolderSelected()
{
    const QString path = selectedEffectivePath();
    if (path.isEmpty())
        return;
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
}

void LibraryWidget::removeSelected()
{
    if (!m_database)
        return;
    const qint64 id = selectedId();
    if (id == 0)
        return;
    LibraryItem item;
    for (const LibraryItem &candidate : m_database->libraryItems()) {
        if (candidate.id == id) {
            item = candidate;
            break;
        }
    }
    if (item.id == 0)
        return;
    bool deleteCopy = false;
    if (!item.managedPath.isEmpty() &&
        QFileInfo(item.managedPath).absolutePath() ==
            QFileInfo(AppPaths::libraryDir()).absoluteFilePath()) {
        const auto answer = QMessageBox::question(
            this, tr("Remove from library"),
            tr("This document has an app-managed copy. Delete the managed copy "
               "as well?\nThe original source file is never deleted."),
            QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel,
            QMessageBox::No);
        if (answer == QMessageBox::Cancel)
            return;
        deleteCopy = answer == QMessageBox::Yes;
    }
    QString error;
    if (!removeItem(id, deleteCopy, &error))
        QMessageBox::warning(this, tr("Cannot remove document"), error);
}

void LibraryWidget::editTags()
{
    if (!m_database)
        return;
    const qint64 id = selectedId();
    if (id == 0)
        return;
    QString current;
    for (const LibraryItem &item : m_database->libraryItems()) {
        if (item.id == id) {
            current = item.tags.join(QStringLiteral(", "));
            break;
        }
    }
    bool accepted = false;
    const QString text = QInputDialog::getText(
        this, tr("Tags"), tr("Comma-separated tags:"), QLineEdit::Normal,
        current, &accepted);
    if (!accepted)
        return;
    m_database->setLibraryTags(id, splitTags(text));
    reload();
}

void LibraryWidget::setCollection()
{
    if (!m_database)
        return;
    const qint64 id = selectedId();
    if (id == 0)
        return;
    QStringList collections = m_database->libraryCollections();
    bool accepted = false;
    const QString name = QInputDialog::getItem(
        this, tr("Collection"), tr("Collection name:"), collections, 0, true,
        &accepted);
    if (!accepted)
        return;
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty())
        return;
    if (!collections.contains(trimmed, Qt::CaseInsensitive))
        m_database->addLibraryCollection(trimmed);
    m_database->setLibraryCollection(id, trimmed);
    reload();
}

void LibraryWidget::toggleFavorite()
{
    if (!m_database)
        return;
    const qint64 id = selectedId();
    if (id == 0)
        return;
    for (const LibraryItem &item : m_database->libraryItems()) {
        if (item.id == id) {
            m_database->setLibraryFavorite(id, !item.favorite);
            break;
        }
    }
    reload();
}

bool LibraryWidget::addReferenceFile(const QString &path, QString *error)
{
    if (!m_database || path.isEmpty()) {
        if (error)
            *error = tr("The library is unavailable.");
        return false;
    }
    const QFileInfo info(path);
    if (!info.isFile()) {
        if (error)
            *error = tr("The selected file does not exist.");
        return false;
    }
    const int pages = pageCountFor(info.absoluteFilePath());
    if (m_database->addLibraryItem(info.absoluteFilePath(), QString(),
                                   info.fileName(), pages) == 0) {
        if (error)
            *error = m_database->lastError();
        return false;
    }
    reload();
    return true;
}

bool LibraryWidget::importCopyFile(const QString &path, QString *error)
{
    if (!m_database || path.isEmpty()) {
        if (error)
            *error = tr("The library is unavailable.");
        return false;
    }
    const QFileInfo info(path);
    if (!info.isFile()) {
        if (error)
            *error = tr("The selected file does not exist.");
        return false;
    }
    const QFileInfo library(AppPaths::libraryDir());
    const QString dataRoot = QFileInfo(AppPaths::dataDir()).canonicalFilePath();
    if (dataRoot.isEmpty() || library.isSymLink() ||
        library.canonicalFilePath() != QDir(dataRoot).filePath(QStringLiteral("library"))) {
        if (error)
            *error = tr("The library is unavailable.");
        return false;
    }
    QTemporaryDir stage(QDir(library.absoluteFilePath()).filePath(QStringLiteral(".docforge-import-XXXXXX")));
    const QString staged = stage.filePath(QStringLiteral("document.pdf"));
    if (!stage.isValid() || !QFile::copy(info.absoluteFilePath(), staged)) {
        if (error)
            *error = tr("The document could not be copied into the library.");
        return false;
    }
    bool recognized = false;
    const int pages = pageCountFor(staged, &recognized);
    if (!recognized) {
        if (error)
            *error = tr("The selected document is not a readable PDF.");
        return false;
    }
    const QString destination = Processor::publishStagedOutput(
        staged, library.absoluteFilePath(), info.fileName(), {info.absoluteFilePath()});
    if (destination.isEmpty()) {
        if (error)
            *error = tr("No unique name is available in the library folder.");
        return false;
    }
    const qint64 id = m_database->addLibraryItem(info.absoluteFilePath(), destination,
                                                  info.fileName(), pages);
    if (id == 0 || m_database->libraryItemByManagedPath(destination) != id) {
        if (error)
            *error = id == 0 ? m_database->lastError()
                            : tr("This source already has a managed copy or is in the trash.");
        QFile::remove(destination);
        return false;
    }
    reload();
    return true;
}

bool LibraryWidget::removeItem(qint64 id, bool deleteManagedCopy,
                               QString *error)
{
    if (!m_database || id == 0) {
        if (error)
            *error = tr("The library is unavailable.");
        return false;
    }
    LibraryItem item;
    for (const LibraryItem &candidate : m_database->libraryItems()) {
        if (candidate.id == id) {
            item = candidate;
            break;
        }
    }
    if (item.id == 0) {
        if (error)
            *error = tr("The library item no longer exists.");
        return false;
    }
    if (deleteManagedCopy && !item.managedPath.isEmpty()) {
        DocumentLifecycle lifecycle(m_database);
        const bool ok = lifecycle.trashDocument(id, error) &&
                        lifecycle.deleteDocumentPermanently(id, error);
        reload();
        return ok;
    }
    if (!m_database->removeLibraryItem(id)) {
        if (error)
            *error = m_database->lastError();
        return false;
    }
    reload();
    return true;
}

bool LibraryWidget::setItemTags(qint64 id, const QStringList &tags)
{
    if (!m_database || id == 0)
        return false;
    const bool ok = m_database->setLibraryTags(id, tags);
    reload();
    return ok;
}

bool LibraryWidget::setItemCollection(qint64 id, const QString &collection)
{
    if (!m_database || id == 0)
        return false;
    if (!collection.trimmed().isEmpty() &&
        !m_database->libraryCollections().contains(collection,
                                                   Qt::CaseInsensitive))
        m_database->addLibraryCollection(collection);
    const bool ok = m_database->setLibraryCollection(id, collection);
    reload();
    return ok;
}

bool LibraryWidget::setItemFavorite(qint64 id, bool favorite)
{
    if (!m_database || id == 0)
        return false;
    const bool ok = m_database->setLibraryFavorite(id, favorite);
    reload();
    return ok;
}

void LibraryWidget::setSearchText(const QString &text)
{
    m_search->setText(text);
}

void LibraryWidget::setFilterMode(const QString &mode)
{
    const int index = m_filter->findData(mode);
    if (index >= 0)
        m_filter->setCurrentIndex(index);
}

int LibraryWidget::visibleRowCount() const
{
    return m_table ? m_table->rowCount() : 0;
}

qint64 LibraryWidget::idAtRow(int row) const
{
    if (!m_table || row < 0 || row >= m_table->rowCount())
        return 0;
    QTableWidgetItem *item = m_table->item(row, 0);
    return item ? item->data(Qt::UserRole).toLongLong() : 0;
}

QString LibraryWidget::pathAtRow(int row) const
{
    if (!m_table || row < 0 || row >= m_table->rowCount())
        return {};
    QTableWidgetItem *item = m_table->item(row, 0);
    return item ? item->data(Qt::UserRole + 1).toString() : QString();
}

bool LibraryWidget::isRowMissing(int row) const
{
    if (!m_table || row < 0 || row >= m_table->rowCount())
        return false;
    return m_table->item(row, 0) &&
           m_table->item(row, 0)->foreground().color().red() > 150 &&
           m_table->item(row, 0)->foreground().color().green() < 110;
}

void LibraryWidget::showContextMenu(const QPoint &position)
{
    if (!m_table->indexAt(position).isValid())
        return;
    QMenu menu(this);
    menu.addAction(tr("Open"), this, &LibraryWidget::openSelected);
    menu.addAction(tr("Open containing folder"), this,
                   &LibraryWidget::openFolderSelected);
    menu.addSeparator();
    menu.addAction(tr("Toggle favorite"), this, &LibraryWidget::toggleFavorite);
    menu.addAction(tr("Edit tags…"), this, &LibraryWidget::editTags);
    menu.addAction(tr("Set collection…"), this, &LibraryWidget::setCollection);
    const qint64 id = selectedId();
    LibraryItem selectedItem;
    if (m_database) {
        for (const LibraryItem &item : m_database->libraryItems()) {
            if (item.id == id) {
                selectedItem = item;
                break;
            }
        }
    }
    if (!selectedItem.managedPath.isEmpty()) {
        menu.addSeparator();
        menu.addAction(tr("Version history…"), this,
                       [this, id] { emit versionHistoryRequested(id); });
        menu.addAction(tr("Move to trash"), this,
                       [this, id] { emit trashRequested(id); });
    }
    menu.addSeparator();
    menu.addAction(tr("Remove from library"), this, &LibraryWidget::removeSelected);
    menu.exec(m_table->viewport()->mapToGlobal(position));
}

}  // namespace df

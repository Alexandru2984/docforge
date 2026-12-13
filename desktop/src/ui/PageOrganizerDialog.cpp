#include "ui/PageOrganizerDialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QJsonDocument>
#include <QKeySequence>
#include <QSet>
#include <QThread>
#include <QComboBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QInputDialog>
#include <QLineEdit>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QSaveFile>
#include <QUuid>
#include <QPainter>
#include <QPdfDocument>
#include <QPdfDocumentRenderOptions>
#include <QPushButton>
#include <QShortcut>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

#include "core/AppPaths.h"
#include "core/Database.h"
#include "app/Icons.h"
#include "app/Theme.h"
#include "core/Settings.h"
#include "pdf/PdfView.h"
#include "processing/JobManager.h"
#include "processing/Operation.h"

namespace df {
namespace {

QJsonObject pageJson(const OrganizerPage &page)
{
    QJsonObject object;
    object.insert(QStringLiteral("source"), page.source);
    object.insert(QStringLiteral("page"), page.page);
    object.insert(QStringLiteral("rotation"), page.rotation);
    object.insert(QStringLiteral("blank"), page.blank);
    object.insert(QStringLiteral("crop"),
                  QJsonArray{page.crop[0], page.crop[1], page.crop[2], page.crop[3]});
    object.insert(QStringLiteral("blankWidth"), page.blankSize.width());
    object.insert(QStringLiteral("blankHeight"), page.blankSize.height());
    if (page.blank) {
        object.insert(QStringLiteral("size"),
                      QJsonArray{page.blankSize.width(), page.blankSize.height()});
    }
    return object;
}

OrganizerPage pageFromJson(const QJsonObject &object)
{
    OrganizerPage page;
    page.source = object.value(QStringLiteral("source")).toString();
    page.page = object.value(QStringLiteral("page")).toInt();
    page.rotation = object.value(QStringLiteral("rotation")).toInt();
    page.blank = object.value(QStringLiteral("blank")).toBool();
    const QJsonArray crop = object.value(QStringLiteral("crop")).toArray();
    for (int index = 0; index < 4 && index < crop.size(); ++index)
        page.crop[index] = crop.at(index).toDouble();
    page.blankSize = QSizeF(object.value(QStringLiteral("blankWidth")).toDouble(595),
                            object.value(QStringLiteral("blankHeight")).toDouble(842));
    return page;
}

QString pageLabel(const OrganizerPage &page, int row)
{
    if (page.blank)
        return PageOrganizerDialog::tr("Blank %1 × %2 pt")
            .arg(qRound(page.blankSize.width()))
            .arg(qRound(page.blankSize.height()));
    return PageOrganizerDialog::tr("%1 · page %2")
        .arg(QFileInfo(page.source).fileName())
        .arg(page.page + 1);
}

QPixmap placeholderThumbnail(const QSize &size, bool blank)
{
    QPixmap pixmap(size);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(QColor(190, 190, 190), 1));
    painter.setBrush(blank ? QColor(250, 250, 250) : QColor(235, 235, 235));
    painter.drawRoundedRect(QRectF(2, 2, size.width() - 4, size.height() - 4), 3, 3);
    if (blank)
        painter.drawText(pixmap.rect(), Qt::AlignCenter,
                         PageOrganizerDialog::tr("Blank"));
    return pixmap;
}

}  // namespace

QJsonObject OrganizerPage::toJson() const
{
    return pageJson(*this);
}

OrganizerPage OrganizerPage::fromJson(const QJsonObject &object)
{
    return pageFromJson(object);
}

PageOrganizerDialog::PageOrganizerDialog(JobManager *jobs, Database *database,
                                         const QStringList &sources,
                                         const QString &defaultOutputDir,
                                         QWidget *parent)
    : QDialog(parent),
      m_jobs(jobs),
      m_database(database),
      m_defaultOutputDir(defaultOutputDir)
{
    setWindowTitle(tr("Page organizer"));
    setModal(false);
    resize(1060, 720);
    buildUi();
    for (const QString &source : sources)
        loadSource(source);
    rebuild();

    m_thumbnailTimer = new QTimer(this);
    m_thumbnailTimer->setInterval(0);
    connect(m_thumbnailTimer, &QTimer::timeout, this,
            &PageOrganizerDialog::renderThumbnails);
    m_thumbnailTimer->start();
}

void PageOrganizerDialog::buildUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(10, 10, 10, 10);
    root->setSpacing(8);

    auto *header = new QHBoxLayout;
    auto *title = new QLabel(tr("Arrange pages from one or more documents"), this);
    title->setProperty("role", "title");
    header->addWidget(title);
    header->addStretch();
    m_summary = new QLabel(this);
    m_summary->setObjectName(QStringLiteral("OrganizerSummary"));
    m_summary->setProperty("role", "muted");
    header->addWidget(m_summary);
    root->addLayout(header);

    auto *toolbar = new QHBoxLayout;
    toolbar->setSpacing(4);
    const auto makeButton = [this, toolbar](const QString &icon,
                                            const QString &text,
                                            const QString &tooltip,
                                            const std::function<void()> &action) {
        auto *button = new QToolButton(this);
        if (!icon.isEmpty())
            button->setIcon(themeIcon(icon));
        if (!text.isEmpty())
            button->setText(text);
        button->setToolButtonStyle(text.isEmpty() ? Qt::ToolButtonIconOnly
                                                  : Qt::ToolButtonTextBesideIcon);
        button->setToolTip(tooltip);
        button->setAutoRaise(true);
        connect(button, &QToolButton::clicked, this, action);
        toolbar->addWidget(button);
        return button;
    };
    toolbar->addWidget(new QLabel(tr("Add"), this));
    makeButton(QStringLiteral("open"), tr("PDFs…"), tr("Add source documents"), [this] {
        addSources();
    });
    makeButton(QStringLiteral("new-doc"), tr("Blank page…"),
               tr("Insert a blank page"), [this] { insertBlank(); });
    toolbar->addSpacing(10);
    makeButton(QStringLiteral("rotate-left"), QString(), tr("Rotate left"),
               [this] { rotateSelected(-90); });
    makeButton(QStringLiteral("rotate-right"), QString(), tr("Rotate right"),
               [this] { rotateSelected(90); });
    makeButton(QStringLiteral("chevron-left"), QString(), tr("Move pages left/up"),
               [this] { moveSelectedPages(-1); });
    makeButton(QStringLiteral("chevron-right"), QString(), tr("Move pages right/down"),
               [this] { moveSelectedPages(1); });
    makeButton(QStringLiteral("duplicate"), QString(), tr("Duplicate pages"),
               [this] { duplicateSelected(); });
    makeButton(QStringLiteral("trash"), QString(), tr("Remove pages"),
               [this] { removeSelected(); });
    makeButton(QStringLiteral("organizer"), tr("Crop…"), tr("Crop page margins"),
               [this] { cropSelected(); });
    toolbar->addSpacing(10);
    makeButton(QStringLiteral("undo"), QString(), tr("Undo"), [this] { undo(); });
    makeButton(QStringLiteral("redo"), QString(), tr("Redo"), [this] { redo(); });
    makeButton(QStringLiteral("reverse"), tr("Reverse"), tr("Reverse page order"),
               [this] { reversePages(); });
    makeButton(QStringLiteral("save"), tr("Save draft"), tr("Save an organizer draft"),
               [this] { saveDraft(); });
    toolbar->addStretch();
    makeButton(QStringLiteral("split"), tr("Select all"), tr("Select all pages"),
               [this] { m_list->selectAll(); });
    root->addLayout(toolbar);

    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("OrganizerPageList"));
    m_list->setViewMode(QListView::IconMode);
    m_list->setResizeMode(QListView::Adjust);
    m_list->setMovement(QListView::Snap);
    m_list->setIconSize(QSize(108, 146));
    m_list->setGridSize(QSize(128, 190));
    m_list->setSpacing(4);
    m_list->setWordWrap(true);
    m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_list->setDragDropMode(QAbstractItemView::InternalMove);
    m_list->setDefaultDropAction(Qt::MoveAction);
    m_list->setUniformItemSizes(true);
    root->addWidget(m_list, 1);

    auto *footer = new QHBoxLayout;
    auto *hint = new QLabel(
        tr("Drag pages to reorder. Ctrl+click selects multiple pages."), this);
    hint->setProperty("role", "muted");
    footer->addWidget(hint);
    footer->addStretch();
    m_previewButton = new QPushButton(tr("Preview"), this);
    m_previewButton->setObjectName(QStringLiteral("OrganizerPreview"));
    m_exportButton = new QPushButton(tr("Export PDF…"), this);
    m_exportButton->setObjectName(QStringLiteral("OrganizerExport"));
    m_exportButton->setProperty("accent", true);
    auto *closeButton = new QPushButton(tr("Close"), this);
    footer->addWidget(m_previewButton);
    footer->addWidget(m_exportButton);
    footer->addWidget(closeButton);
    root->addLayout(footer);

    connect(m_list->model(), &QAbstractItemModel::rowsMoved, this,
            [this] { syncFromItems(); });
    connect(m_list->model(), &QAbstractItemModel::rowsInserted, this,
            [this] { updateButtons(); });
    connect(m_list->model(), &QAbstractItemModel::rowsRemoved, this,
            [this] { updateButtons(); });
    connect(m_list, &QListWidget::itemSelectionChanged, this,
            &PageOrganizerDialog::updateButtons);
    connect(m_previewButton, &QPushButton::clicked, this,
            &PageOrganizerDialog::preview);
    connect(m_exportButton, &QPushButton::clicked, this,
            &PageOrganizerDialog::exportPdf);
    connect(closeButton, &QPushButton::clicked, this, &QDialog::close);

    const auto shortcut = [this](const QKeySequence &sequence,
                                 const std::function<void()> &action) {
        auto *shortcut = new QShortcut(sequence, this);
        connect(shortcut, &QShortcut::activated, this, action);
    };
    shortcut(QKeySequence::SelectAll, [this] { m_list->selectAll(); });
    shortcut(QKeySequence::Delete, [this] { removeSelected(); });
    shortcut(QKeySequence(QStringLiteral("Ctrl+D")), [this] { duplicateSelected(); });
    shortcut(QKeySequence::Undo, [this] { undo(); });
    shortcut(QKeySequence::Redo, [this] { redo(); });
    shortcut(QKeySequence(QStringLiteral("Alt+Left")), [this] { rotateSelected(-90); });
    shortcut(QKeySequence(QStringLiteral("Alt+Right")), [this] { rotateSelected(90); });
    shortcut(QKeySequence(QStringLiteral("Alt+Up")), [this] { moveSelectedPages(-1); });
    shortcut(QKeySequence(QStringLiteral("Alt+Down")), [this] { moveSelectedPages(1); });

    if (m_jobs) {
        connect(m_jobs, &JobManager::jobFinished, this, [this](quint64 id) {
            if (id != m_previewJob)
                return;
            m_previewJob = 0;
            const JobInfo info = m_jobs->job(id);
            if (info.state == JobState::Succeeded && !info.outputs.isEmpty())
                showPreview(info.outputs.front());
            else
                QMessageBox::warning(this, tr("Preview failed"), info.message);
        });
    }
}

bool PageOrganizerDialog::loadSource(const QString &path, bool addPages)
{
    const QString absolute = QFileInfo(path).absoluteFilePath();
    if (m_documents.contains(absolute))
        return true;
    auto *document = new QPdfDocument(this);
    document->load(absolute);
    for (int attempt = 0; attempt < 250; ++attempt) {
        if (document->status() == QPdfDocument::Status::Ready)
            break;
        if (document->status() == QPdfDocument::Status::Error)
            break;
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        QThread::msleep(10);
    }
    if (document->status() != QPdfDocument::Status::Ready ||
        document->pageCount() <= 0) {
        document->deleteLater();
        return false;
    }
    m_documents.insert(absolute, document);
    m_pageCounts.insert(absolute, document->pageCount());
    if (addPages) {
        for (int page = 0; page < document->pageCount(); ++page) {
            OrganizerPage entry;
            entry.source = absolute;
            entry.page = page;
            m_pages.append(entry);
        }
    }
    return true;
}

bool PageOrganizerDialog::loadPlanFile(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    if (!document.isObject()) {
        if (error)
            *error = tr("The organizer draft is damaged.");
        return false;
    }
    const QJsonArray pages = document.object().value(QStringLiteral("pages")).toArray();
    if (pages.isEmpty()) {
        if (error)
            *error = tr("The organizer draft has no pages.");
        return false;
    }
    m_pages.clear();
    for (const QJsonValue &value : pages)
        m_pages.append(OrganizerPage::fromJson(value.toObject()));
    QSet<QString> seen;
    for (const OrganizerPage &page : m_pages) {
        if (!page.blank && !page.source.isEmpty() && !seen.contains(page.source)) {
            seen.insert(page.source);
            if (!loadSource(page.source, false)) {
                if (error)
                    *error = tr("A source document is missing: %1").arg(page.source);
                return false;
            }
        }
    }
    rebuild();
    return true;
}

void PageOrganizerDialog::saveDraft()
{
    if (!m_database) {
        QMessageBox::information(this, tr("Drafts"),
                                 tr("Local history is unavailable."));
        return;
    }
    if (m_pages.isEmpty())
        return;
    bool accepted = false;
    const QString name = QInputDialog::getText(
        this, tr("Save organizer draft"), tr("Draft name:"), QLineEdit::Normal,
        tr("Page plan %1").arg(QDateTime::currentDateTime().toString(
            QStringLiteral("yyyy-MM-dd HH:mm"))),
        &accepted);
    if (!accepted || name.trimmed().isEmpty())
        return;
    const QString path = QDir(AppPaths::draftsDir())
                             .filePath(QStringLiteral("organizer-%1.json")
                                           .arg(QUuid::createUuid()
                                                    .toString(QUuid::WithoutBraces)));
    QString error;
    if (!saveDraftToFile(name.trimmed(), path, &error)) {
        QMessageBox::warning(this, tr("Cannot save draft"), error);
        return;
    }
    m_summary->setText(tr("Organizer draft saved locally."));
}

bool PageOrganizerDialog::saveDraftToFile(const QString &name,
                                          const QString &path, QString *error)
{
    if (!m_database) {
        if (error)
            *error = tr("Local history is unavailable.");
        return false;
    }
    const QString directory = QFileInfo(path).absolutePath();
    if (!QDir().mkpath(directory)) {
        if (error)
            *error = tr("The drafts folder is unavailable.");
        return false;
    }
    QJsonObject plan;
    QStringList sources;
    buildPlan(&plan, &sources);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    const QByteArray bytes = QJsonDocument(plan).toJson(QJsonDocument::Compact);
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    if (m_database->saveDraft(QStringLiteral("organizer"), QStringLiteral(""),
                              name, path, 0, 0) <= 0) {
        if (error)
            *error = m_database->lastError();
        return false;
    }
    return true;
}

void PageOrganizerDialog::addSources()
{
    const QStringList files = QFileDialog::getOpenFileNames(
        this, tr("Add PDF documents"), Settings::lastDirectory(),
        tr("PDF documents (*.pdf)"));
    if (files.isEmpty())
        return;
    Settings::setLastDirectory(QFileInfo(files.front()).absolutePath());
    addSourceFiles(files);
}

void PageOrganizerDialog::addSourceFiles(const QStringList &paths)
{
    if (paths.isEmpty())
        return;
    pushUndo();
    bool added = false;
    for (const QString &file : paths) {
        const int before = m_pages.size();
        if (loadSource(file) && m_pages.size() > before)
            added = true;
    }
    if (!added && !m_undo.isEmpty())
        m_undo.removeLast();
    rebuild();
}

void PageOrganizerDialog::selectPageRows(const QList<int> &rows)
{
    m_list->clearSelection();
    for (int row : rows) {
        if (row >= 0 && row < m_list->count())
            m_list->item(row)->setSelected(true);
    }
    m_list->setCurrentRow(rows.isEmpty() ? -1 : rows.last());
}

int PageOrganizerDialog::pageRowCount() const
{
    return m_list ? m_list->count() : 0;
}

void PageOrganizerDialog::rebuild()
{
    m_updating = true;
    const QSignalBlocker blocker(m_list);
    const QList<int> selection = selectedRows();
    m_list->clear();
    for (int row = 0; row < m_pages.size(); ++row) {
        const OrganizerPage &page = m_pages.at(row);
        auto *item = new QListWidgetItem(pageLabel(page, row), m_list);
        item->setData(Qt::UserRole, QJsonDocument(pageJson(page)).toJson(
                                        QJsonDocument::Compact));
        item->setIcon(QIcon(placeholderThumbnail(QSize(108, 146), page.blank)));
        item->setTextAlignment(Qt::AlignHCenter);
        item->setToolTip(page.blank ? tr("Blank page") : page.source);
        item->setFlags(item->flags() | Qt::ItemIsDragEnabled);
        if (selection.contains(row))
            item->setSelected(true);
    }
    m_updating = false;
    updateSummary();
    updateButtons();
}

void PageOrganizerDialog::syncFromItems()
{
    if (m_updating)
        return;
    QList<OrganizerPage> pages;
    for (int row = 0; row < m_list->count(); ++row) {
        const QJsonDocument document = QJsonDocument::fromJson(
            m_list->item(row)->data(Qt::UserRole).toByteArray());
        if (document.isObject())
            pages.append(pageFromJson(document.object()));
    }
    if (pages.size() == m_pages.size()) {
        m_pages = pages;
        updateSummary();
        updateButtons();
    }
}

void PageOrganizerDialog::pushUndo()
{
    QJsonArray snapshot;
    for (const OrganizerPage &page : m_pages)
        snapshot.append(pageJson(page));
    m_undo.append(snapshot);
    while (m_undo.size() > 50)
        m_undo.removeFirst();
    m_redo.clear();
}

void PageOrganizerDialog::undo()
{
    if (m_undo.isEmpty())
        return;
    QJsonArray current;
    for (const OrganizerPage &page : m_pages)
        current.append(pageJson(page));
    m_redo.append(current);
    const QJsonArray snapshot = m_undo.takeLast();
    m_pages.clear();
    for (const QJsonValue &value : snapshot)
        m_pages.append(pageFromJson(value.toObject()));
    rebuild();
}

void PageOrganizerDialog::redo()
{
    if (m_redo.isEmpty())
        return;
    QJsonArray current;
    for (const OrganizerPage &page : m_pages)
        current.append(pageJson(page));
    m_undo.append(current);
    const QJsonArray snapshot = m_redo.takeLast();
    m_pages.clear();
    for (const QJsonValue &value : snapshot)
        m_pages.append(pageFromJson(value.toObject()));
    rebuild();
}

QList<int> PageOrganizerDialog::selectedRows() const
{
    QList<int> rows;
    for (int row = 0; row < m_list->count(); ++row) {
        if (m_list->item(row)->isSelected())
            rows.append(row);
    }
    return rows;
}

void PageOrganizerDialog::updateButtons()
{
    const bool hasSelection = !selectedRows().isEmpty();
    if (m_previewButton)
        m_previewButton->setEnabled(!m_pages.isEmpty());
    if (m_exportButton)
        m_exportButton->setEnabled(!m_pages.isEmpty());
    Q_UNUSED(hasSelection);
}

void PageOrganizerDialog::updateSummary()
{
    int sources = 0;
    for (int count : m_pageCounts)
        Q_UNUSED(count)
    sources = m_pageCounts.size();
    m_summary->setText(tr("%1 pages · %2 source(s)").arg(m_pages.size()).arg(sources));
}

void PageOrganizerDialog::rotateSelected(int degrees)
{
    rotateSelectedPages(degrees);
}

void PageOrganizerDialog::rotateSelectedPages(int degrees)
{
    const QList<int> rows = selectedRows();
    if (rows.isEmpty())
        return;
    pushUndo();
    for (int row : rows)
        m_pages[row].rotation = ((m_pages[row].rotation + degrees) % 360 + 360) % 360;
    rebuild();
    for (int row : rows) {
        if (row < m_list->count())
            m_list->item(row)->setSelected(true);
    }
    if (m_thumbnailTimer)
        m_thumbnailTimer->start();
}

void PageOrganizerDialog::removeSelected()
{
    removeSelectedPages();
}

void PageOrganizerDialog::removeSelectedPages()
{
    const QList<int> rows = selectedRows();
    if (rows.isEmpty())
        return;
    pushUndo();
    for (int index = rows.size() - 1; index >= 0; --index) {
        if (rows.at(index) >= 0 && rows.at(index) < m_pages.size())
            m_pages.removeAt(rows.at(index));
    }
    rebuild();
}

void PageOrganizerDialog::duplicateSelected()
{
    duplicateSelectedPages();
}

void PageOrganizerDialog::duplicateSelectedPages()
{
    const QList<int> rows = selectedRows();
    if (rows.isEmpty())
        return;
    pushUndo();
    QList<OrganizerPage> copies;
    for (int row : rows)
        copies.append(m_pages.at(row));
    int insertAt = rows.last() + 1;
    for (const OrganizerPage &copy : copies) {
        m_pages.insert(insertAt++, copy);
    }
    rebuild();
}

void PageOrganizerDialog::moveSelectedPages(int offset)
{
    const QList<int> rows = selectedRows();
    if (rows.isEmpty() || offset == 0)
        return;
    if ((offset < 0 && rows.first() <= 0) ||
        (offset > 0 && rows.last() >= m_pages.size() - 1))
        return;
    pushUndo();
    QList<OrganizerPage> moved;
    for (int row : rows)
        moved.append(m_pages.at(row));
    if (offset < 0) {
        for (int index = rows.size() - 1; index >= 0; --index)
            m_pages.removeAt(rows.at(index));
        int insertAt = rows.first() + offset;
        insertAt = std::clamp(insertAt, 0, int(m_pages.size()));
        for (const OrganizerPage &page : moved)
            m_pages.insert(insertAt++, page);
    } else {
        for (int index = rows.size() - 1; index >= 0; --index)
            m_pages.removeAt(rows.at(index));
        int insertAt = rows.first() + offset;
        insertAt = std::clamp(insertAt, 0, int(m_pages.size()));
        for (const OrganizerPage &page : moved)
            m_pages.insert(insertAt++, page);
    }
    rebuild();
    QList<int> newRows;
    for (int index = 0; index < moved.size(); ++index)
        newRows.append(rows.first() + offset + index);
    selectPageRows(newRows);
}

void PageOrganizerDialog::insertBlank()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Insert blank page"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    auto *width = new QDoubleSpinBox(&dialog);
    width->setRange(36, 14400);
    width->setValue(595);
    width->setSuffix(tr(" pt"));
    auto *height = new QDoubleSpinBox(&dialog);
    height->setRange(36, 14400);
    height->setValue(842);
    height->setSuffix(tr(" pt"));
    form->addRow(tr("Width"), width);
    form->addRow(tr("Height"), height);
    layout->addLayout(form);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok |
                                             QDialogButtonBox::Cancel,
                                         &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    if (dialog.exec() != QDialog::Accepted)
        return;
    insertBlankPage(QSizeF(width->value(), height->value()));
}

void PageOrganizerDialog::insertBlankPage(const QSizeF &size)
{
    pushUndo();
    OrganizerPage page;
    page.blank = true;
    page.blankSize = size;
    const QList<int> rows = selectedRows();
    int insertAt = rows.isEmpty() ? m_pages.size() : rows.last() + 1;
    m_pages.insert(insertAt, page);
    rebuild();
    if (insertAt < m_list->count())
        m_list->item(insertAt)->setSelected(true);
    updateButtons();
}

void PageOrganizerDialog::cropSelected()
{
    const QList<int> rows = selectedRows();
    if (rows.isEmpty())
        return;
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Crop pages"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    QDoubleSpinBox *spins[4];
    const QStringList labels{tr("Left"), tr("Top"), tr("Right"), tr("Bottom")};
    for (int index = 0; index < 4; ++index) {
        spins[index] = new QDoubleSpinBox(&dialog);
        spins[index]->setRange(0, 5000);
        spins[index]->setDecimals(1);
        spins[index]->setSuffix(tr(" pt"));
        spins[index]->setValue(m_pages.at(rows.first()).crop[index]);
        form->addRow(labels.at(index), spins[index]);
    }
    layout->addLayout(form);
    auto *hint = new QLabel(tr("Margins are removed from the displayed page."),
                            &dialog);
    hint->setProperty("role", "muted");
    layout->addWidget(hint);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok |
                                             QDialogButtonBox::Cancel,
                                         &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    if (dialog.exec() != QDialog::Accepted)
        return;
    cropSelectedPages(spins[0]->value(), spins[1]->value(), spins[2]->value(),
                      spins[3]->value());
}

void PageOrganizerDialog::cropSelectedPages(qreal left, qreal top, qreal right,
                                            qreal bottom)
{
    const QList<int> rows = selectedRows();
    if (rows.isEmpty())
        return;
    pushUndo();
    for (int row : rows) {
        m_pages[row].crop[0] = left;
        m_pages[row].crop[1] = top;
        m_pages[row].crop[2] = right;
        m_pages[row].crop[3] = bottom;
    }
    updateSummary();
}

void PageOrganizerDialog::reversePages()
{
    if (m_pages.size() < 2)
        return;
    pushUndo();
    std::reverse(m_pages.begin(), m_pages.end());
    rebuild();
}

void PageOrganizerDialog::buildPlan(QJsonObject *plan, QStringList *sources) const
{
    QJsonArray pages;
    QSet<QString> unique;
    for (const OrganizerPage &page : m_pages) {
        pages.append(pageJson(page));
        if (!page.blank)
            unique.insert(page.source);
    }
    plan->insert(QStringLiteral("pages"), pages);
    if (sources)
        *sources = QStringList(unique.begin(), unique.end());
}

void PageOrganizerDialog::preview()
{
    if (m_pages.isEmpty() || !m_jobs)
        return;
    const QString directory =
        QDir(AppPaths::cacheDir()).filePath(QStringLiteral("preview"));
    QDir().mkpath(directory);
    submitJob(directory, QStringLiteral("organizer-preview.pdf"), true);
}

void PageOrganizerDialog::exportPdf()
{
    if (m_pages.isEmpty() || !m_jobs)
        return;
    const QString suggested =
        QDir(m_defaultOutputDir).filePath(QStringLiteral("organized.pdf"));
    const QString target = QFileDialog::getSaveFileName(
        this, tr("Export page plan"), suggested, tr("PDF documents (*.pdf)"));
    if (target.isEmpty())
        return;
    if (QFileInfo::exists(target)) {
        QMessageBox::warning(
            this, tr("File already exists"),
            tr("DocForge does not overwrite documents. Choose a new name."));
        return;
    }
    const QString error = [this, target] {
        QString message;
        exportTo(target, &message);
        return message;
    }();
    if (!error.isEmpty())
        QMessageBox::warning(this, tr("Export failed"), error);
}

quint64 PageOrganizerDialog::exportTo(const QString &target, QString *error)
{
    if (m_pages.isEmpty() || !m_jobs) {
        if (error)
            *error = tr("There is nothing to export.");
        return 0;
    }
    if (target.isEmpty()) {
        if (error)
            *error = tr("Choose an output file.");
        return 0;
    }
    if (QFileInfo::exists(target)) {
        if (error)
            *error = tr("DocForge does not overwrite documents. Choose a new name.");
        return 0;
    }
    const QFileInfo info(target);
    return submitJob(info.absolutePath(), info.fileName(), false);
}

quint64 PageOrganizerDialog::submitJob(const QString &outputDir,
                                       const QString &outputName, bool preview)
{
    QJsonObject plan;
    QStringList sources;
    buildPlan(&plan, &sources);
    if (sources.isEmpty() && m_pages.isEmpty()) {
        QMessageBox::information(this, tr("Nothing to export"),
                                 tr("Add pages first."));
        return 0;
    }
    Operation operation;
    operation.kind = OperationKind::OrganizePlan;
    HelperPlanOptions options;
    options.planJson =
        QString::fromUtf8(QJsonDocument(plan).toJson(QJsonDocument::Compact));
    options.outputName = outputName;
    operation.options = options;
    const quint64 id = m_jobs->submit(operation, sources, outputDir,
                                      QFileInfo(outputName).completeBaseName());
    if (id == 0) {
        QMessageBox::warning(this, tr("Job queue is full"),
                             tr("Wait for the current jobs to finish."));
        return 0;
    }
    if (preview) {
        m_previewJob = id;
        m_summary->setText(tr("Preparing preview…"));
    } else {
        m_summary->setText(tr("Exporting in the background…"));
        connect(m_jobs, &JobManager::jobFinished, this,
                [this, id](quint64 finished) {
                    if (finished != id)
                        return;
                    const JobInfo info = m_jobs->job(finished);
                    if (info.state == JobState::Succeeded &&
                        !info.outputs.isEmpty()) {
                        m_summary->setText(tr("Exported %1").arg(info.outputs.front()));
                        emit openOutputRequested(info.outputs.front());
                    } else if (info.state == JobState::Failed) {
                        QMessageBox::warning(this, tr("Export failed"), info.message);
                    }
                });
    }
    return id;
}

void PageOrganizerDialog::showPreview(const QString &path)
{
    auto *dialog = new QDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(tr("Page plan preview"));
    dialog->resize(900, 760);
    auto *layout = new QVBoxLayout(dialog);
    auto *document = new QPdfDocument(dialog);
    auto *view = new PdfView(dialog);
    view->setDocument(document);
    document->load(path);
    layout->addWidget(view, 1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, dialog);
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::close);
    layout->addWidget(buttons);
    dialog->show();
}

void PageOrganizerDialog::renderThumbnails()
{
    if (!m_list || m_list->count() == 0)
        return;
    for (int row = 0; row < m_list->count(); ++row) {
        QListWidgetItem *item = m_list->item(row);
        if (item->data(Qt::UserRole + 1).toBool())
            continue;
        const QRect visible = m_list->visualItemRect(item);
        if (!visible.intersects(m_list->viewport()->rect()))
            continue;
        const QJsonDocument document =
            QJsonDocument::fromJson(item->data(Qt::UserRole).toByteArray());
        if (!document.isObject())
            continue;
        const OrganizerPage page = OrganizerPage::fromJson(document.object());
        if (page.blank) {
            item->setIcon(QIcon(placeholderThumbnail(QSize(108, 146), true)));
            item->setData(Qt::UserRole + 1, true);
            continue;
        }
        QPdfDocument *source = m_documents.value(page.source, nullptr);
        if (!source)
            continue;
        QPdfDocumentRenderOptions options;
        if (page.rotation % 360 == 90)
            options.setRotation(QPdfDocumentRenderOptions::Rotation::Clockwise90);
        else if (page.rotation % 360 == 180)
            options.setRotation(QPdfDocumentRenderOptions::Rotation::Clockwise180);
        else if (page.rotation % 360 == 270)
            options.setRotation(QPdfDocumentRenderOptions::Rotation::Clockwise270);
        const QSizeF size = source->pagePointSize(page.page);
        const int width = 108;
        const int height = std::clamp(
            int(std::lround(width * size.height() / std::max(1.0, size.width()))),
            40, 146);
        QImage image = source->render(page.page, QSize(width, height), options);
        if (!image.isNull())
            item->setIcon(QIcon(QPixmap::fromImage(image)));
        item->setData(Qt::UserRole + 1, true);
        break;
    }
}

void PageOrganizerDialog::applyPageIcon(QListWidgetItem *item)
{
    Q_UNUSED(item);
}

}  // namespace df

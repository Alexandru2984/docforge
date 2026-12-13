#include "ui/DraftsDialog.h"

#include <QColor>
#include <QDir>
#include <QLocale>
#include <QLineEdit>
#include <QDateTime>
#include <QDir>
#include <QLocale>
#include <QLineEdit>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QUuid>
#include <QVBoxLayout>

#include "core/AppPaths.h"
#include "core/Database.h"
#include "core/DocumentLifecycle.h"

namespace df {

DraftsDialog::DraftsDialog(Database *database, QWidget *parent)
    : QDialog(parent), m_database(database)
{
    setWindowTitle(tr("Drafts"));
    resize(760, 460);
    auto *layout = new QVBoxLayout(this);
    auto *hint = new QLabel(
        tr("Local drafts preserve editor work. Drafts are never deleted "
           "automatically when a source file changes or is missing."),
        this);
    hint->setWordWrap(true);
    hint->setProperty("role", "muted");
    layout->addWidget(hint);

    m_table = new QTableWidget(this);
    m_table->setColumnCount(4);
    m_table->setHorizontalHeaderLabels(
        {tr("Name"), tr("Type"), tr("Source"), tr("Updated")});
    m_table->verticalHeader()->hide();
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_table->setAlternatingRowColors(true);
    layout->addWidget(m_table, 1);

    auto *buttons = new QHBoxLayout;
    auto *open = new QPushButton(tr("Open"), this);
    auto *rename = new QPushButton(tr("Rename…"), this);
    auto *duplicate = new QPushButton(tr("Duplicate"), this);
    auto *remove = new QPushButton(tr("Delete…"), this);
    buttons->addWidget(open);
    buttons->addWidget(rename);
    buttons->addWidget(duplicate);
    buttons->addWidget(remove);
    buttons->addStretch();
    auto *box = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::close);
    buttons->addWidget(box);
    layout->addLayout(buttons);

    connect(open, &QPushButton::clicked, this, &DraftsDialog::openSelected);
    connect(rename, &QPushButton::clicked, this, &DraftsDialog::renameSelected);
    connect(duplicate, &QPushButton::clicked, this, &DraftsDialog::duplicateSelected);
    connect(remove, &QPushButton::clicked, this, &DraftsDialog::deleteSelected);
    connect(m_table, &QTableWidget::cellDoubleClicked, this,
            [this](int, int) { openSelected(); });
    reload();
}

void DraftsDialog::reload()
{
    if (!m_database)
        return;
    const QList<DraftRecord> drafts = m_database->drafts();
    m_table->setRowCount(drafts.size());
    for (int row = 0; row < drafts.size(); ++row) {
        const DraftRecord &draft = drafts.at(row);
        auto *name = new QTableWidgetItem(draft.name);
        name->setData(Qt::UserRole, draft.id);
        m_table->setItem(row, 0, name);
        QString kind = draft.kind;
        if (draft.kind == QLatin1String("editor"))
            kind = tr("Editor");
        else if (draft.kind == QLatin1String("organizer"))
            kind = tr("Organizer");
        else if (draft.kind == QLatin1String("flow"))
            kind = tr("Flowing document");
        m_table->setItem(row, 1, new QTableWidgetItem(kind));
        auto *source = new QTableWidgetItem(draft.sourcePath);
        if (!draft.sourcePath.isEmpty() &&
            !QFileInfo::exists(draft.sourcePath)) {
            source->setText(tr("%1 (missing)").arg(draft.sourcePath));
            source->setForeground(QColor(170, 80, 80));
        }
        m_table->setItem(row, 2, source);
        m_table->setItem(
            row, 3,
            new QTableWidgetItem(QLocale().toString(
                QDateTime::fromMSecsSinceEpoch(draft.updatedAt),
                QLocale::ShortFormat)));
    }
}

int DraftsDialog::selectedRow() const
{
    return m_table->currentRow();
}

qint64 DraftsDialog::selectedId() const
{
    const int row = selectedRow();
    if (row < 0)
        return 0;
    QTableWidgetItem *item = m_table->item(row, 0);
    return item ? item->data(Qt::UserRole).toLongLong() : 0;
}

void DraftsDialog::openSelected()
{
    const qint64 id = selectedId();
    if (id == 0)
        return;
    emit openDraftRequested(id);
    accept();
}

void DraftsDialog::renameSelected()
{
    if (!m_database)
        return;
    const qint64 id = selectedId();
    if (id == 0)
        return;
    const DraftRecord record = m_database->draftById(id);
    bool accepted = false;
    const QString name = QInputDialog::getText(
        this, tr("Rename draft"), tr("Draft name:"), QLineEdit::Normal,
        record.name, &accepted);
    if (!accepted || name.trimmed().isEmpty())
        return;
    m_database->renameDraft(id, name);
    reload();
}

void DraftsDialog::duplicateSelected()
{
    if (!m_database)
        return;
    const qint64 id = selectedId();
    if (id == 0)
        return;
    const DraftRecord record = m_database->draftById(id);
    if (record.draftPath.isEmpty() || !QFileInfo::exists(record.draftPath))
        return;
    const QString newPath = QDir(AppPaths::draftsDir())
                                .filePath(QStringLiteral("%1.json")
                                              .arg(QUuid::createUuid()
                                                       .toString(QUuid::WithoutBraces)));
    if (!QFile::copy(record.draftPath, newPath)) {
        QMessageBox::warning(this, tr("Cannot duplicate draft"),
                             tr("The draft file could not be copied."));
        return;
    }
    m_database->duplicateDraft(id, newPath);
    reload();
}

void DraftsDialog::deleteSelected()
{
    if (!m_database)
        return;
    const qint64 id = selectedId();
    if (id == 0)
        return;
    const DraftRecord record = m_database->draftById(id);
    const auto answer = QMessageBox::question(
        this, tr("Delete draft"),
        tr("Delete the draft \"%1\"? The source document is not affected.")
            .arg(record.name),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;
    QString error;
    if (!DocumentLifecycle(m_database).deleteDraftPermanently(id, &error))
        QMessageBox::warning(this, tr("Cannot delete draft"), error);
    reload();
}

}  // namespace df

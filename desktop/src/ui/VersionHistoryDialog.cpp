#include "ui/VersionHistoryDialog.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QUrl>
#include <QVBoxLayout>

#include "core/AppPaths.h"
#include "core/Database.h"
#include "core/DocumentLifecycle.h"
#include "processing/JobManager.h"
#include "processing/Operation.h"

namespace df {
namespace {

QString formatSize(qint64 bytes)
{
    return QLocale().formattedDataSize(bytes, 2,
                                       QLocale::DataSizeTraditionalFormat);
}

}  // namespace

VersionHistoryDialog::VersionHistoryDialog(Database *database,
                                           DocumentLifecycle *lifecycle,
                                           JobManager *jobs, qint64 documentId,
                                           QWidget *parent)
    : QDialog(parent),
      m_database(database),
      m_lifecycle(lifecycle),
      m_jobs(jobs),
      m_documentId(documentId)
{
    setWindowTitle(tr("Version history"));
    resize(980, 600);
    buildUi();
    refresh();
    if (m_jobs) {
        connect(m_jobs, &JobManager::jobFinished, this, [this](quint64 id) {
            if (id != m_compareJob)
                return;
            m_compareJob = 0;
            const JobInfo info = m_jobs->job(id);
            QStringList reports;
            for (const QString &output : info.outputs)
                if (output.endsWith(QStringLiteral(".html")))
                    reports.append(output);
            m_status->setText(
                reports.isEmpty()
                    ? info.message
                    : tr("%1 Report: %2").arg(info.message, reports.front()));
            if (!reports.isEmpty()) {
                const QString report = reports.front();
                if (QMessageBox::question(
                        this, tr("Comparison complete"),
                        tr("Open the comparison report in your browser?")) ==
                    QMessageBox::Yes)
                    QDesktopServices::openUrl(QUrl::fromLocalFile(report));
            }
        });
    }
}

void VersionHistoryDialog::buildUi()
{
    auto *layout = new QVBoxLayout(this);
    auto *hint = new QLabel(
        tr("Versions are explicit copies of DocForge-managed documents. "
           "External references are never versioned automatically."),
        this);
    hint->setWordWrap(true);
    hint->setProperty("role", "muted");
    layout->addWidget(hint);
    m_summary = new QLabel(this);
    m_summary->setObjectName(QStringLiteral("VersionSummary"));
    layout->addWidget(m_summary);
    m_table = new QTableWidget(this);
    m_table->setObjectName(QStringLiteral("VersionTable"));
    m_table->setColumnCount(6);
    m_table->setHorizontalHeaderLabels(
        {tr("Version"), tr("Revision"), tr("Notes"), tr("Operation"),
         tr("Size"), tr("Created")});
    m_table->verticalHeader()->hide();
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    layout->addWidget(m_table, 1);
    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("VersionStatus"));
    m_status->setProperty("role", "muted");
    m_status->setWordWrap(true);
    layout->addWidget(m_status);

    auto *buttons = new QHBoxLayout;
    auto *save = new QPushButton(tr("Save current version…"), this);
    save->setObjectName(QStringLiteral("VersionSaveButton"));
    m_openButton = new QPushButton(tr("Open"), this);
    m_compareButton = new QPushButton(tr("Compare with current"), this);
    m_restoreButton = new QPushButton(tr("Restore as new version"), this);
    m_duplicateButton = new QPushButton(tr("Duplicate as document"), this);
    m_trashButton = new QPushButton(tr("Move to trash"), this);
    auto *close = new QPushButton(tr("Close"), this);
    buttons->addWidget(save);
    buttons->addWidget(m_openButton);
    buttons->addWidget(m_compareButton);
    buttons->addWidget(m_restoreButton);
    buttons->addWidget(m_duplicateButton);
    buttons->addWidget(m_trashButton);
    buttons->addStretch();
    buttons->addWidget(close);
    layout->addLayout(buttons);

    connect(close, &QPushButton::clicked, this, &QDialog::accept);
    connect(m_table, &QTableWidget::itemSelectionChanged, this,
            [this] { updateButtons(); });
    connect(save, &QPushButton::clicked, this, [this] {
        bool ok = false;
        const QString name = QInputDialog::getText(
            this, tr("Save version"), tr("Revision name"), QLineEdit::Normal,
            tr("Revision %1").arg(versionCount() + 1), &ok);
        if (!ok)
            return;
        const QString notes = QInputDialog::getMultiLineText(
            this, tr("Save version"), tr("Revision notes"), QString(), &ok);
        if (!ok)
            return;
        QString error;
        if (!addVersion(name, notes, &error))
            QMessageBox::warning(this, tr("Version not saved"), error);
    });
    connect(m_openButton, &QPushButton::clicked, this, [this] {
        const qint64 id = selectedVersionId();
        const DocumentVersion version = m_database->documentVersionById(id);
        if (!version.path.isEmpty())
            emit openPathRequested(version.path);
    });
    connect(m_compareButton, &QPushButton::clicked, this,
            &VersionHistoryDialog::compareSelected);
    connect(m_restoreButton, &QPushButton::clicked, this, [this] {
        if (QMessageBox::question(
                this, tr("Restore version"),
                tr("Replace the current managed document with the selected version? "
                   "The current content is preserved as a version first.")) !=
            QMessageBox::Yes)
            return;
        QString error;
        if (!restoreSelected(&error))
            QMessageBox::warning(this, tr("Restore failed"), error);
    });
    connect(m_duplicateButton, &QPushButton::clicked, this, [this] {
        QString error;
        if (!duplicateSelected(&error))
            QMessageBox::warning(this, tr("Duplicate failed"), error);
    });
    connect(m_trashButton, &QPushButton::clicked, this, [this] {
        QString error;
        if (!trashSelected(&error))
            QMessageBox::warning(this, tr("Trash failed"), error);
    });
    updateButtons();
}

void VersionHistoryDialog::refresh()
{
    if (!m_database) {
        m_summary->setText(tr("The local database is unavailable."));
        return;
    }
    QList<LibraryItem> items = m_database->libraryItems(1000);
    const LibraryItem *document = nullptr;
    for (const LibraryItem &item : items) {
        if (item.id == m_documentId) {
            document = &item;
            break;
        }
    }
    setWindowTitle(document ? tr("Version history — %1").arg(document->title)
                            : tr("Version history"));
    const QList<DocumentVersion> versions =
        m_database->documentVersions(m_documentId);
    m_table->setRowCount(versions.size());
    for (int row = 0; row < versions.size(); ++row) {
        const DocumentVersion &version = versions.at(row);
        auto *number = new QTableWidgetItem(QStringLiteral("v%1").arg(version.versionNumber));
        number->setData(Qt::UserRole, version.id);
        m_table->setItem(row, 0, number);
        m_table->setItem(row, 1, new QTableWidgetItem(version.revisionName));
        m_table->setItem(row, 2, new QTableWidgetItem(version.notes));
        m_table->setItem(row, 3, new QTableWidgetItem(version.operation));
        m_table->setItem(row, 4, new QTableWidgetItem(formatSize(version.sizeBytes)));
        m_table->setItem(
            row, 5,
            new QTableWidgetItem(QLocale().toString(
                QDateTime::fromMSecsSinceEpoch(version.createdAt),
                QLocale::ShortFormat)));
        m_table->item(row, 0)->setToolTip(version.path);
    }
    const qint64 usage = m_database->storageUsageBytesForDocument(m_documentId);
    m_summary->setText(
        tr("%1 version(s) · %2 used by this document · versions are explicit copies.")
            .arg(versions.size())
            .arg(formatSize(usage)));
    if (!versions.isEmpty() && m_table->currentRow() < 0)
        m_table->selectRow(0);
    updateButtons();
}

int VersionHistoryDialog::versionCount() const
{
    return m_table ? m_table->rowCount() : 0;
}

bool VersionHistoryDialog::addVersion(const QString &name, const QString &notes,
                                      QString *error)
{
    if (!m_lifecycle) {
        if (error)
            *error = tr("The lifecycle service is unavailable.");
        return false;
    }
    if (!m_lifecycle->addVersion(m_documentId, name, notes,
                                 QStringLiteral("manual"), nullptr, error))
        return false;
    refresh();
    m_status->setText(tr("Version saved."));
    return true;
}

bool VersionHistoryDialog::restoreSelected(QString *error)
{
    const qint64 id = selectedVersionId();
    if (!m_lifecycle || id == 0) {
        if (error)
            *error = tr("Select a version first.");
        return false;
    }
    if (!m_lifecycle->restoreVersionAsNew(id, error))
        return false;
    refresh();
    m_status->setText(tr("Version restored as a new version."));
    emit libraryChanged();
    return true;
}

bool VersionHistoryDialog::duplicateSelected(QString *error)
{
    const qint64 id = selectedVersionId();
    if (!m_lifecycle || id == 0) {
        if (error)
            *error = tr("Select a version first.");
        return false;
    }
    if (!m_lifecycle->duplicateVersionAsDocument(id, error))
        return false;
    m_status->setText(tr("Version duplicated as an independent managed document."));
    emit libraryChanged();
    return true;
}

bool VersionHistoryDialog::trashSelected(QString *error)
{
    const qint64 id = selectedVersionId();
    if (!m_lifecycle || id == 0) {
        if (error)
            *error = tr("Select a version first.");
        return false;
    }
    if (!m_lifecycle->trashVersion(id, error))
        return false;
    refresh();
    m_status->setText(tr("Version moved to trash. It can be restored from Trash."));
    return true;
}

qint64 VersionHistoryDialog::selectedVersionId() const
{
    if (!m_table)
        return 0;
    const int row = m_table->currentRow();
    if (row < 0)
        return 0;
    const QTableWidgetItem *item = m_table->item(row, 0);
    return item ? item->data(Qt::UserRole).toLongLong() : 0;
}

QString VersionHistoryDialog::currentManagedPath() const
{
    if (!m_database)
        return {};
    for (const LibraryItem &item : m_database->libraryItems(1000))
        if (item.id == m_documentId)
            return item.managedPath;
    return {};
}

void VersionHistoryDialog::compareSelected()
{
    const qint64 id = selectedVersionId();
    if (!m_jobs || id == 0) {
        m_status->setText(tr("Select a version and ensure the job manager is available."));
        return;
    }
    const DocumentVersion version = m_database->documentVersionById(id);
    const QString current = currentManagedPath();
    if (version.path.isEmpty() || current.isEmpty()) {
        m_status->setText(tr("The selected version or managed document is unavailable."));
        return;
    }
    const QString directory =
        QDir(AppPaths::tempDir()).filePath(QStringLiteral("version-compare"));
    if (!QDir().mkpath(directory)) {
        m_status->setText(tr("Cannot create the comparison folder."));
        return;
    }
    QJsonObject plan;
    plan.insert(QStringLiteral("left_pdf"), current);
    plan.insert(QStringLiteral("right_pdf"), version.path);
    plan.insert(QStringLiteral("json_output"),
                QDir(directory).filePath(QStringLiteral("comparison.json")));
    plan.insert(QStringLiteral("html_output"),
                QDir(directory).filePath(QStringLiteral("comparison.html")));
    Operation operation;
    operation.kind = OperationKind::DocumentTool;
    operation.title = tr("Compare document versions");
    DocumentToolOptions options;
    options.helper = QStringLiteral("compare_text.py");
    options.outputName = QStringLiteral("comparison.json");
    options.planJson = QString::fromUtf8(
        QJsonDocument(plan).toJson(QJsonDocument::Compact));
    operation.options = options;
    m_compareJob = m_jobs->submit(operation, {current, version.path}, directory,
                                  QStringLiteral("comparison"));
    if (m_compareJob == 0) {
        m_status->setText(tr("Wait for the current jobs to finish."));
        return;
    }
    m_status->setText(tr("Comparing version v%1 with the current document…")
                          .arg(version.versionNumber));
}

void VersionHistoryDialog::updateButtons()
{
    const bool selected = selectedVersionId() != 0;
    const QString managed = currentManagedPath();
    m_openButton->setEnabled(selected);
    m_compareButton->setEnabled(selected && !managed.isEmpty());
    m_restoreButton->setEnabled(selected && !managed.isEmpty());
    m_duplicateButton->setEnabled(selected);
    m_trashButton->setEnabled(selected);
}

}  // namespace df

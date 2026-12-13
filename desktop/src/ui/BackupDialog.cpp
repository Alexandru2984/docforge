#include "ui/BackupDialog.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QtConcurrent>

#include "core/BackupService.h"
#include "core/Database.h"

namespace df {
BackupDialog::BackupDialog(Database *database, QWidget *parent)
    : QDialog(parent), m_database(database)
{
    setWindowTitle(tr("Backup and restore"));
    resize(860, 620);
    buildUi();
}

BackupDialog::~BackupDialog()
{
    if (m_cancel)
        m_cancel->store(true);
}

void BackupDialog::buildUi()
{
    auto *layout = new QVBoxLayout(this);
    auto *hint = new QLabel(
        tr("Backups contain the local database, managed documents, drafts, "
           "workflows and version history. External references are recorded in "
           "the manifest but their files are not included. Restore always "
           "extracts into a new isolated folder."),
        this);
    hint->setWordWrap(true);
    hint->setProperty("role", "muted");
    layout->addWidget(hint);
    m_tabs = new QTabWidget(this);
    m_tabs->setObjectName(QStringLiteral("BackupTabs"));

    auto *createPage = new QWidget(m_tabs);
    auto *createForm = new QFormLayout(createPage);
    m_backupPath = new QLineEdit(createPage);
    m_backupPath->setObjectName(QStringLiteral("BackupPath"));
    auto *browseBackup = new QPushButton(tr("Choose…"), createPage);
    auto *backupRow = new QHBoxLayout;
    backupRow->addWidget(m_backupPath, 1);
    backupRow->addWidget(browseBackup);
    createForm->addRow(tr("Backup file"), backupRow);
    m_notes = new QLineEdit(createPage);
    m_notes->setPlaceholderText(tr("Optional note stored in the manifest"));
    createForm->addRow(tr("Note"), m_notes);
    m_createButton = new QPushButton(tr("Create backup"), createPage);
    m_createButton->setObjectName(QStringLiteral("BackupCreateButton"));
    m_createButton->setProperty("accent", true);
    createForm->addRow(m_createButton);
    auto *createHint = new QLabel(
        tr("The database is snapshotted consistently; every included file is "
           "hashed in the manifest."), createPage);
    createHint->setWordWrap(true);
    createForm->addRow(createHint);
    m_tabs->addTab(createPage, tr("Create"));

    auto *verifyPage = new QWidget(m_tabs);
    auto *verifyForm = new QFormLayout(verifyPage);
    m_verifyPath = new QLineEdit(verifyPage);
    auto *browseVerify = new QPushButton(tr("Choose…"), verifyPage);
    auto *verifyRow = new QHBoxLayout;
    verifyRow->addWidget(m_verifyPath, 1);
    verifyRow->addWidget(browseVerify);
    verifyForm->addRow(tr("Backup file"), verifyRow);
    m_verifyButton = new QPushButton(tr("Verify archive"), verifyPage);
    m_verifyButton->setObjectName(QStringLiteral("BackupVerifyButton"));
    verifyForm->addRow(m_verifyButton);
    m_tabs->addTab(verifyPage, tr("Verify"));

    auto *restorePage = new QWidget(m_tabs);
    auto *restoreForm = new QFormLayout(restorePage);
    m_restorePath = new QLineEdit(restorePage);
    auto *browseRestore = new QPushButton(tr("Choose…"), restorePage);
    auto *restoreRow = new QHBoxLayout;
    restoreRow->addWidget(m_restorePath, 1);
    restoreRow->addWidget(browseRestore);
    restoreForm->addRow(tr("Backup file"), restoreRow);
    m_restoreDestination = new QLineEdit(restorePage);
    auto *browseDestination = new QPushButton(tr("Choose…"), restorePage);
    auto *destinationRow = new QHBoxLayout;
    destinationRow->addWidget(m_restoreDestination, 1);
    destinationRow->addWidget(browseDestination);
    restoreForm->addRow(tr("Restore into"), destinationRow);
    m_restoreButton = new QPushButton(tr("Restore to isolated folder"),
                                      restorePage);
    m_restoreButton->setObjectName(QStringLiteral("BackupRestoreButton"));
    restoreForm->addRow(m_restoreButton);
    auto *restoreHint = new QLabel(
        tr("DocForge never overwrites the live profile during restore. The "
           "verified archive is extracted into a new timestamped folder under "
           "the selected destination."), restorePage);
    restoreHint->setWordWrap(true);
    restoreForm->addRow(restoreHint);
    m_tabs->addTab(restorePage, tr("Restore"));
    layout->addWidget(m_tabs, 1);

    m_status = new QLabel(tr("Choose a backup action."), this);
    m_status->setObjectName(QStringLiteral("BackupStatus"));
    m_status->setProperty("role", "muted");
    m_status->setWordWrap(true);
    layout->addWidget(m_status);
    m_details = new QPlainTextEdit(this);
    m_details->setObjectName(QStringLiteral("BackupDetails"));
    m_details->setReadOnly(true);
    m_details->setMaximumHeight(160);
    layout->addWidget(m_details);
    auto *buttons = new QHBoxLayout;
    auto *close = new QPushButton(tr("Close"), this);
    buttons->addStretch();
    buttons->addWidget(close);
    layout->addLayout(buttons);
    connect(close, &QPushButton::clicked, this, &QDialog::accept);

    connect(browseBackup, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getSaveFileName(
            this, tr("Create backup"), m_backupPath->text(),
            tr("DocForge backup (*.zip)"));
        if (!path.isEmpty())
            m_backupPath->setText(path);
    });
    connect(browseVerify, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(
            this, tr("Verify backup"), m_verifyPath->text(),
            tr("DocForge backup (*.zip)"));
        if (!path.isEmpty())
            m_verifyPath->setText(path);
    });
    connect(browseRestore, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(
            this, tr("Restore backup"), m_restorePath->text(),
            tr("DocForge backup (*.zip)"));
        if (!path.isEmpty())
            m_restorePath->setText(path);
    });
    connect(browseDestination, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getExistingDirectory(
            this, tr("Restore destination"), m_restoreDestination->text());
        if (!path.isEmpty())
            m_restoreDestination->setText(path);
    });
    connect(m_createButton, &QPushButton::clicked, this, [this] {
        const QString path = m_backupPath->text();
        const QString notes = m_notes->text();
        const QString databasePath = m_database ? m_database->path() : QString();
        run([path, notes, databasePath](const CancelCheck &cancel) {
            return BackupService::create(path, notes, databasePath, cancel);
        }, path, tr("Creating backup…"));
    });
    connect(m_verifyButton, &QPushButton::clicked, this, [this] {
        const QString path = m_verifyPath->text();
        run([path](const CancelCheck &cancel) {
            return BackupService::verify(path, cancel);
        }, path, tr("Verifying backup…"));
    });
    connect(m_restoreButton, &QPushButton::clicked, this, [this] {
        const QString path = m_restorePath->text();
        const QString destination = m_restoreDestination->text();
        run([path, destination](const CancelCheck &cancel) {
            return BackupService::restore(path, destination, cancel);
        }, path, tr("Restoring into an isolated folder…"));
    });
}

void BackupDialog::run(std::function<BackupResult(const CancelCheck &)> operation,
                       const QString &path, const QString &description)
{
    if (m_cancel)
        return;
    if (path.trimmed().isEmpty()) {
        m_status->setText(tr("Choose a backup file first."));
        return;
    }
    if (!BackupService::available()) {
        m_status->setText(tr("The document helper runtime is not available."));
        return;
    }
    m_cancel = std::make_shared<std::atomic_bool>(false);
    m_createButton->setEnabled(false);
    m_verifyButton->setEnabled(false);
    m_restoreButton->setEnabled(false);
    m_status->setText(description);
    m_details->clear();
    auto *watcher = new QFutureWatcher<BackupResult>(this);
    connect(watcher, &QFutureWatcher<BackupResult>::finished, this,
            [this, watcher] {
                const BackupResult result = watcher->result();
                watcher->deleteLater();
                m_cancel.reset();
                m_createButton->setEnabled(true);
                m_verifyButton->setEnabled(true);
                m_restoreButton->setEnabled(true);
                showResult(result);
            });
    watcher->setFuture(QtConcurrent::run([operation = std::move(operation), cancel = m_cancel] {
        return operation([&cancel] { return cancel->load(); });
    }));
}

void BackupDialog::showResult(const BackupResult &result)
{
    if (!result.ok) {
        m_status->setText(result.error);
        QMessageBox::warning(this, tr("Backup operation failed"), result.error);
        return;
    }
    m_status->setText(
        result.action == QLatin1String("create")
            ? tr("Backup created: %1").arg(result.output)
            : result.action == QLatin1String("verify")
                  ? tr("Backup verified successfully.")
                  : tr("Backup restored to %1").arg(result.output));
    m_details->setPlainText(
        QString::fromUtf8(QJsonDocument(result.summary).toJson(QJsonDocument::Indented)));
}

}  // namespace df

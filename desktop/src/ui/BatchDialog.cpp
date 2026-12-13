#include "ui/BatchDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QListWidget>
#include <QMimeData>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>

#include "core/Settings.h"
#include "processing/JobManager.h"
#include "ui/WorkflowParamEditor.h"

namespace df {
namespace {

class BatchFileList : public QListWidget
{
    Q_OBJECT

public:
    explicit BatchFileList(QWidget *parent = nullptr) : QListWidget(parent)
    {
        setAcceptDrops(true);
        setDragDropMode(QAbstractItemView::DropOnly);
        setSelectionMode(QAbstractItemView::ExtendedSelection);
    }

signals:
    void filesDropped(const QStringList &paths);

protected:
    void dragEnterEvent(QDragEnterEvent *event) override
    {
        if (event->mimeData()->hasUrls())
            event->acceptProposedAction();
        else
            QListWidget::dragEnterEvent(event);
    }

    void dragMoveEvent(QDragMoveEvent *event) override
    {
        if (event->mimeData()->hasUrls())
            event->acceptProposedAction();
        else
            QListWidget::dragMoveEvent(event);
    }

    void dropEvent(QDropEvent *event) override
    {
        if (!event->mimeData()->hasUrls()) {
            QListWidget::dropEvent(event);
            return;
        }
        QStringList paths;
        for (const QUrl &url : event->mimeData()->urls()) {
            if (url.isLocalFile())
                paths.append(url.toLocalFile());
        }
        if (!paths.isEmpty())
            emit filesDropped(paths);
        event->acceptProposedAction();
    }
};

QStringList officeFilters()
{
    return {QStringLiteral("docx"), QStringLiteral("doc"), QStringLiteral("odt"),
            QStringLiteral("rtf"), QStringLiteral("xlsx"), QStringLiteral("xls"),
            QStringLiteral("ods"), QStringLiteral("pptx"), QStringLiteral("ppt"),
            QStringLiteral("odp")};
}

}  // namespace

BatchDialog::BatchDialog(JobManager *jobs, const QString &defaultOutputDir,
                         QWidget *parent)
    : QDialog(parent), m_jobs(jobs), m_outputDir(defaultOutputDir)
{
    setWindowTitle(tr("Batch processing"));
    resize(900, 680);
    buildUi();
    updateOperation();
    if (m_jobs) {
        connect(m_jobs, &JobManager::jobFinished, this, [this](quint64 id) {
            if (id != m_pendingJob)
                return;
            m_pendingJob = 0;
            const JobInfo info = m_jobs->job(id);
            updateStatus(info.message);
            if (info.state == JobState::Succeeded ||
                info.state == JobState::PartiallySucceeded)
                emit openOutputRequested(info.outputs.value(0));
        });
    }
}

void BatchDialog::buildUi()
{
    auto *layout = new QVBoxLayout(this);
    auto *filesGroup = new QGroupBox(tr("Input documents"), this);
    auto *filesLayout = new QVBoxLayout(filesGroup);
    auto *filesHint = new QLabel(
        tr("Add PDF or Office files, drag files here, or choose a folder. "
           "Duplicate inputs are ignored."), filesGroup);
    filesHint->setWordWrap(true);
    filesHint->setProperty("role", "muted");
    filesLayout->addWidget(filesHint);
    m_files = new BatchFileList(filesGroup);
    m_files->setObjectName(QStringLiteral("BatchFiles"));
    filesLayout->addWidget(m_files, 1);
    auto *fileButtons = new QHBoxLayout;
    auto *addFiles = new QPushButton(tr("Add files…"), filesGroup);
    addFiles->setObjectName(QStringLiteral("BatchAddFiles"));
    auto *addFolder = new QPushButton(tr("Add folder…"), filesGroup);
    auto *remove = new QPushButton(tr("Remove selected"), filesGroup);
    auto *clear = new QPushButton(tr("Clear"), filesGroup);
    fileButtons->addWidget(addFiles);
    fileButtons->addWidget(addFolder);
    fileButtons->addWidget(remove);
    fileButtons->addWidget(clear);
    fileButtons->addStretch();
    filesLayout->addLayout(fileButtons);
    layout->addWidget(filesGroup, 1);

    auto *settings = new QGroupBox(tr("Batch operation"), this);
    auto *settingsForm = new QFormLayout(settings);
    m_operation = new QComboBox(settings);
    m_operation->setObjectName(QStringLiteral("BatchOperation"));
    for (const WorkflowKindInfo &info : workflowKinds()) {
        if (!info.each)
            continue;
        m_operation->addItem(info.label, info.id);
    }
    settingsForm->addRow(tr("Operation"), m_operation);
    m_params = new WorkflowParamEditor(settings);
    m_params->setObjectName(QStringLiteral("BatchParamEditor"));
    settingsForm->addRow(tr("Parameters"), m_params);
    auto *outputRow = new QHBoxLayout;
    m_output = new QLineEdit(m_outputDir, settings);
    m_output->setObjectName(QStringLiteral("BatchOutputDir"));
    auto *browse = new QPushButton(tr("Choose…"), settings);
    outputRow->addWidget(m_output, 1);
    outputRow->addWidget(browse);
    settingsForm->addRow(tr("Output folder"), outputRow);
    m_pattern = new QLineEdit(settings);
    m_pattern->setObjectName(QStringLiteral("BatchPattern"));
    m_pattern->setPlaceholderText(
        tr("Optional: {name}_{operation}_{date}; the operation suffix is kept otherwise"));
    settingsForm->addRow(tr("Filename pattern"), m_pattern);
    m_zip = new QCheckBox(tr("Also create a ZIP archive of successful outputs"),
                          settings);
    m_zip->setObjectName(QStringLiteral("BatchZip"));
    settingsForm->addRow(m_zip);
    layout->addWidget(settings);

    auto *footer = new QHBoxLayout;
    m_status = new QLabel(tr("Add inputs and choose an operation."), this);
    m_status->setObjectName(QStringLiteral("BatchStatus"));
    m_status->setProperty("role", "muted");
    m_status->setWordWrap(true);
    footer->addWidget(m_status, 1);
    m_runButton = new QPushButton(tr("Run batch…"), this);
    m_runButton->setObjectName(QStringLiteral("BatchRunButton"));
    m_runButton->setProperty("accent", true);
    auto *close = new QPushButton(tr("Close"), this);
    footer->addWidget(m_runButton);
    footer->addWidget(close);
    layout->addLayout(footer);

    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    connect(addFiles, &QPushButton::clicked, this, &BatchDialog::chooseFiles);
    connect(addFolder, &QPushButton::clicked, this, &BatchDialog::chooseFolder);
    connect(remove, &QPushButton::clicked, this, &BatchDialog::removeSelected);
    connect(clear, &QPushButton::clicked, this, &BatchDialog::clearInputs);
    connect(static_cast<BatchFileList *>(m_files), &BatchFileList::filesDropped, this,
            [this](const QStringList &paths) { addInputs(paths); });
    connect(m_operation, &QComboBox::currentIndexChanged, this,
            [this] { updateOperation(); });
    connect(m_params, &WorkflowParamEditor::changed, this, [this] {
        m_step = m_params->step();
    });
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getExistingDirectory(
            this, tr("Choose batch output folder"), m_output->text());
        if (!path.isEmpty())
            m_output->setText(path);
    });
    connect(m_runButton, &QPushButton::clicked, this, [this] {
        QString error;
        if (submit(&error) == 0)
            QMessageBox::warning(this, tr("Batch cannot run"), error);
    });
}

void BatchDialog::updateOperation()
{
    const QString kind = m_operation->currentData().toString();
    const WorkflowKindInfo *info = workflowKind(kind);
    WorkflowStep step;
    step.kind = kind;
    step.mode = WorkflowStepMode::Each;
    if (info)
        step.params = info->defaults;
    m_step = step;
    m_params->setStep(step);
}

void BatchDialog::chooseFiles()
{
    const WorkflowKindInfo *info = workflowKind(m_step.kind);
    const bool office = info && info->inputType == QLatin1String("office");
    const QString filter =
        office ? tr("Office documents (*.docx *.doc *.odt *.rtf *.xlsx *.xls "
                    "*.ods *.pptx *.ppt *.odp)")
               : tr("PDF documents (*.pdf)");
    QStringList paths = QFileDialog::getOpenFileNames(
        this, tr("Select batch inputs"), Settings::lastDirectory(), filter);
    if (paths.isEmpty())
        return;
    Settings::setLastDirectory(QFileInfo(paths.front()).absolutePath());
    QString error;
    addInputs(paths, &error);
    if (!error.isEmpty())
        updateStatus(error);
}

void BatchDialog::chooseFolder()
{
    const QString path = QFileDialog::getExistingDirectory(
        this, tr("Choose input folder"), Settings::lastDirectory());
    if (path.isEmpty())
        return;
    QString error;
    addInputs(filesInFolder(path), &error);
    if (!error.isEmpty())
        updateStatus(error);
}

QStringList BatchDialog::filesInFolder(const QString &path) const
{
    const WorkflowKindInfo *info = workflowKind(m_step.kind);
    const bool office = info && info->inputType == QLatin1String("office");
    QStringList suffixes;
    if (office) {
        suffixes = officeFilters();
    } else {
        suffixes = {QStringLiteral("pdf")};
    }
    QStringList files;
    const QDir directory(path);
    for (const QFileInfo &entry : directory.entryInfoList(
             QDir::Files | QDir::Readable, QDir::Name)) {
        if (suffixes.contains(entry.suffix().toLower()))
            files.append(entry.absoluteFilePath());
    }
    return files;
}

bool BatchDialog::addInputs(const QStringList &paths, QString *error)
{
    QStringList existing;
    for (int row = 0; row < m_files->count(); ++row)
        existing.append(m_files->item(row)->data(Qt::UserRole).toString());
    int added = 0;
    int duplicates = 0;
    for (const QString &path : paths) {
        const QFileInfo info(path);
        if (!info.exists() || !info.isFile())
            continue;
        const QString absolute = info.canonicalFilePath().isEmpty()
                                     ? info.absoluteFilePath()
                                     : info.canonicalFilePath();
        if (existing.contains(absolute)) {
            ++duplicates;
            continue;
        }
        auto *item = new QListWidgetItem(info.fileName(), m_files);
        item->setData(Qt::UserRole, absolute);
        item->setToolTip(absolute);
        existing.append(absolute);
        ++added;
    }
    updateStatus(tr("%1 input(s) queued%2.")
                     .arg(m_files->count())
                     .arg(duplicates > 0
                              ? tr("; %1 duplicate(s) ignored").arg(duplicates)
                              : QString()));
    if (error)
        error->clear();
    return added > 0 || duplicates > 0;
}

int BatchDialog::inputCount() const
{
    return m_files ? m_files->count() : 0;
}

QStringList BatchDialog::inputs() const
{
    QStringList paths;
    for (int row = 0; row < m_files->count(); ++row)
        paths.append(m_files->item(row)->data(Qt::UserRole).toString());
    return paths;
}

void BatchDialog::removeSelected()
{
    const QList<QListWidgetItem *> selected = m_files->selectedItems();
    for (QListWidgetItem *item : selected)
        delete item;
    updateStatus(tr("%1 input(s) queued.").arg(m_files->count()));
}

void BatchDialog::clearInputs()
{
    m_files->clear();
    updateStatus(tr("Input list cleared."));
}

void BatchDialog::setOperation(const QString &kind)
{
    const int index = m_operation->findData(kind);
    if (index >= 0)
        m_operation->setCurrentIndex(index);
}

BatchRequest BatchDialog::request() const
{
    BatchRequest request;
    request.step = m_step;
    request.inputs = inputs();
    request.outputDir = m_output->text().trimmed();
    request.namePattern = m_pattern->text().trimmed();
    request.zipOutput = m_zip->isChecked();
    return request;
}

quint64 BatchDialog::submit(QString *error)
{
    if (!m_jobs) {
        if (error)
            *error = tr("The job manager is unavailable.");
        return 0;
    }
    if (m_files->count() == 0) {
        if (error)
            *error = tr("Add at least one input file.");
        return 0;
    }
    const QString outputDir = m_output->text().trimmed();
    if (outputDir.isEmpty() || !QDir().mkpath(outputDir)) {
        if (error)
            *error = tr("Choose a writable output folder.");
        return 0;
    }
    const WorkflowKindInfo *info = workflowKind(m_step.kind);
    if (!info || !info->each) {
        if (error)
            *error = tr("Choose a batch operation.");
        return 0;
    }
    BatchRequest value = request();
    const quint64 id = m_jobs->submitBatch(value);
    if (id == 0) {
        if (error)
            *error = tr("Wait for the current jobs to finish.");
        return 0;
    }
    m_pendingJob = id;
    m_outputDir = outputDir;
    updateStatus(tr("Batch running in the background…"));
    return id;
}

void BatchDialog::updateStatus(const QString &text)
{
    if (m_status)
        m_status->setText(text);
}

}  // namespace df

#include "BatchDialog.moc"

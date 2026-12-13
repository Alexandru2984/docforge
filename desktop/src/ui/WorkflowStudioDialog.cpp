#include "ui/WorkflowStudioDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSplitter>
#include <QTextEdit>
#include <QVBoxLayout>

#include <algorithm>

#include "core/Database.h"
#include "core/Settings.h"
#include "processing/JobManager.h"
#include "ui/WorkflowParamEditor.h"

namespace df {

WorkflowStudioDialog::WorkflowStudioDialog(JobManager *jobs, Database *database,
                                           QWidget *parent)
    : QDialog(parent), m_jobs(jobs), m_database(database)
{
    setWindowTitle(tr("Workflow Studio"));
    resize(1040, 720);
    buildUi();
    refreshWorkflows();
    if (m_workflows->count() > 0)
        m_workflows->setCurrentRow(0);
    if (m_jobs) {
        connect(m_jobs, &JobManager::jobFinished, this, [this](quint64 id) {
            if (id != m_pendingJob)
                return;
            m_pendingJob = 0;
            const JobInfo info = m_jobs->job(id);
            updateStatus(info.message);
            if (info.state == JobState::Succeeded ||
                info.state == JobState::PartiallySucceeded) {
                QStringList pdfs;
                for (const QString &output : info.outputs)
                    if (output.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive))
                        pdfs.append(output);
                if (!pdfs.isEmpty())
                    emit openOutputRequested(pdfs.front());
            }
        });
    }
}

void WorkflowStudioDialog::buildUi()
{
    auto *layout = new QVBoxLayout(this);
    auto *splitter = new QSplitter(this);
    splitter->setChildrenCollapsible(false);

    auto *left = new QWidget(splitter);
    auto *leftLayout = new QVBoxLayout(left);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    auto *leftHeader = new QLabel(tr("Saved workflows and templates"), left);
    leftHeader->setProperty("role", "muted");
    leftLayout->addWidget(leftHeader);
    m_workflows = new QListWidget(left);
    m_workflows->setObjectName(QStringLiteral("WorkflowList"));
    m_workflows->setMinimumWidth(250);
    leftLayout->addWidget(m_workflows, 1);
    auto *leftButtons = new QHBoxLayout;
    auto *newButton = new QPushButton(tr("New"), left);
    newButton->setObjectName(QStringLiteral("WorkflowNewButton"));
    m_duplicateButton = new QPushButton(tr("Duplicate"), left);
    m_duplicateButton->setObjectName(QStringLiteral("WorkflowDuplicateButton"));
    m_deleteButton = new QPushButton(tr("Delete"), left);
    m_deleteButton->setObjectName(QStringLiteral("WorkflowDeleteButton"));
    leftButtons->addWidget(newButton);
    leftButtons->addWidget(m_duplicateButton);
    leftButtons->addWidget(m_deleteButton);
    leftLayout->addLayout(leftButtons);
    splitter->addWidget(left);

    auto *right = new QWidget(splitter);
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    auto *details = new QGroupBox(tr("Workflow"), right);
    auto *detailsForm = new QFormLayout(details);
    m_name = new QLineEdit(details);
    m_name->setObjectName(QStringLiteral("WorkflowName"));
    m_name->setMaxLength(120);
    detailsForm->addRow(tr("Name"), m_name);
    m_description = new QTextEdit(details);
    m_description->setObjectName(QStringLiteral("WorkflowDescription"));
    m_description->setPlaceholderText(
        tr("What this workflow is for and any output assumptions."));
    m_description->setMaximumHeight(90);
    detailsForm->addRow(tr("Description"), m_description);
    rightLayout->addWidget(details);

    auto *stepsGroup = new QGroupBox(tr("Ordered steps"), right);
    auto *stepsLayout = new QHBoxLayout(stepsGroup);
    auto *stepsColumn = new QVBoxLayout;
    m_steps = new QListWidget(stepsGroup);
    m_steps->setObjectName(QStringLiteral("WorkflowSteps"));
    m_steps->setMinimumWidth(280);
    stepsColumn->addWidget(m_steps, 1);
    auto *stepButtons = new QHBoxLayout;
    auto *addButton = new QPushButton(tr("Add step…"), stepsGroup);
    addButton->setObjectName(QStringLiteral("WorkflowAddStep"));
    m_upButton = new QPushButton(tr("Up"), stepsGroup);
    m_downButton = new QPushButton(tr("Down"), stepsGroup);
    m_removeButton = new QPushButton(tr("Remove"), stepsGroup);
    stepButtons->addWidget(addButton);
    stepButtons->addWidget(m_upButton);
    stepButtons->addWidget(m_downButton);
    stepButtons->addWidget(m_removeButton);
    stepsColumn->addLayout(stepButtons);
    stepsLayout->addLayout(stepsColumn, 1);

    m_params = new WorkflowParamEditor(stepsGroup);
    m_params->setObjectName(QStringLiteral("WorkflowParamEditor"));
    m_params->setMinimumWidth(320);
    stepsLayout->addWidget(m_params, 1);
    rightLayout->addWidget(stepsGroup, 1);

    splitter->addWidget(right);
    splitter->setSizes({260, 760});
    layout->addWidget(splitter, 1);

    auto *footer = new QHBoxLayout;
    m_status = new QLabel(tr("Select a workflow or create a new one."), this);
    m_status->setObjectName(QStringLiteral("WorkflowStatus"));
    m_status->setProperty("role", "muted");
    m_status->setWordWrap(true);
    footer->addWidget(m_status, 1);
    m_saveButton = new QPushButton(tr("Save"), this);
    m_saveButton->setObjectName(QStringLiteral("WorkflowSaveButton"));
    m_runButton = new QPushButton(tr("Run…"), this);
    m_runButton->setObjectName(QStringLiteral("WorkflowRunButton"));
    m_runButton->setProperty("accent", true);
    auto *close = new QPushButton(tr("Close"), this);
    footer->addWidget(m_saveButton);
    footer->addWidget(m_runButton);
    footer->addWidget(close);
    layout->addLayout(footer);

    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    connect(newButton, &QPushButton::clicked, this, [this] {
        clearEditor();
        m_current.id = 0;
        m_current.name = tr("New workflow");
        m_current.description.clear();
        m_current.steps.clear();
        m_name->setText(m_current.name);
        m_description->clear();
        refreshSteps();
        updateButtons();
        updateStatus(tr("Add at least one step, then save."));
    });
    connect(m_duplicateButton, &QPushButton::clicked, this,
            &WorkflowStudioDialog::duplicateSelection);
    connect(m_deleteButton, &QPushButton::clicked, this,
            &WorkflowStudioDialog::deleteSelection);
    connect(m_saveButton, &QPushButton::clicked, this,
            [this] { saveSelection(); });
    connect(m_runButton, &QPushButton::clicked, this, [this] { submitCurrent(); });
    connect(addButton, &QPushButton::clicked, this, [this] {
        QStringList options;
        QList<WorkflowKindInfo> selectable;
        for (const WorkflowKindInfo &info : workflowKinds()) {
            if (!info.persistedStep)
                continue;
            selectable.append(info);
            options.append(QStringLiteral("%1 — %2").arg(info.label, info.description));
        }
        bool ok = false;
        const QString selected = QInputDialog::getItem(
            this, tr("Add workflow step"), tr("Step"), options, 0, false, &ok);
        if (!ok || selected.isEmpty())
            return;
        const int index = options.indexOf(selected);
        if (index < 0)
            return;
        addStep(selectable.at(index).id);
    });
    connect(m_upButton, &QPushButton::clicked, this, [this] { moveStep(-1); });
    connect(m_downButton, &QPushButton::clicked, this, [this] { moveStep(1); });
    connect(m_removeButton, &QPushButton::clicked, this, [this] { removeStep(); });
    connect(m_workflows, &QListWidget::currentRowChanged, this,
            [this](int) { loadSelection(); });
    connect(m_steps, &QListWidget::currentRowChanged, this, [this](int row) {
        if (m_loading)
            return;
        if (row >= 0 && row < m_current.steps.size())
            m_params->setStep(m_current.steps.at(row));
        updateButtons();
    });
    connect(m_params, &WorkflowParamEditor::changed, this, [this] {
        const int row = m_steps->currentRow();
        if (m_loading || row < 0 || row >= m_current.steps.size())
            return;
        m_current.steps[row] = m_params->step();
        QListWidgetItem *item = m_steps->item(row);
        if (item) {
            const WorkflowKindInfo *info = workflowKind(m_current.steps[row].kind);
            item->setText(QStringLiteral("%1. %2 (%3)")
                              .arg(row + 1)
                              .arg(info ? info->label : m_current.steps[row].kind,
                                   workflowModeId(m_current.steps[row].mode)));
        }
    });
    connect(m_name, &QLineEdit::textChanged, this, [this] { collectEditor(); });
    connect(m_description, &QTextEdit::textChanged, this,
            [this] { collectEditor(); });
    updateButtons();
}

void WorkflowStudioDialog::refreshWorkflows()
{
    if (!m_database)
        return;
    m_loading = true;
    const qint64 selectedId =
        m_workflows->currentItem()
            ? m_workflows->currentItem()->data(Qt::UserRole + 1).toLongLong()
            : 0;
    m_workflows->clear();
    const QList<WorkflowDefinition> templates = builtInWorkflowTemplates();
    for (int index = 0; index < templates.size(); ++index) {
        auto *item = new QListWidgetItem(
            tr("%1  (template)").arg(templates.at(index).name), m_workflows);
        item->setData(Qt::UserRole, QStringLiteral("template"));
        item->setData(Qt::UserRole + 2, index);
        item->setToolTip(templates.at(index).description);
    }
    const QList<WorkflowDefinition> saved = m_database->workflows();
    for (const WorkflowDefinition &workflow : saved) {
        auto *item = new QListWidgetItem(workflow.name, m_workflows);
        item->setData(Qt::UserRole, QStringLiteral("saved"));
        item->setData(Qt::UserRole + 1, workflow.id);
        item->setToolTip(workflow.description);
    }
    m_loading = false;
    if (selectedId > 0)
        selectWorkflow(selectedId);
    updateButtons();
}

void WorkflowStudioDialog::selectWorkflow(qint64 id)
{
    for (int row = 0; row < m_workflows->count(); ++row) {
        QListWidgetItem *item = m_workflows->item(row);
        if (item->data(Qt::UserRole + 1).toLongLong() == id) {
            m_workflows->setCurrentRow(row);
            return;
        }
    }
}

void WorkflowStudioDialog::loadSelection()
{
    if (m_loading || !m_database)
        return;
    QListWidgetItem *item = m_workflows->currentItem();
    if (!item) {
        clearEditor();
        return;
    }
    const QString type = item->data(Qt::UserRole).toString();
    if (type == QLatin1String("template")) {
        const int index = item->data(Qt::UserRole + 2).toInt();
        const QList<WorkflowDefinition> templates = builtInWorkflowTemplates();
        if (index < 0 || index >= templates.size())
            return;
        setEditorWorkflow(templates.at(index));
        m_current.id = 0;
        updateStatus(tr("Template selected. Save to create an editable copy."));
    } else {
        const qint64 id = item->data(Qt::UserRole + 1).toLongLong();
        const WorkflowDefinition workflow = m_database->workflowById(id);
        if (workflow.id == 0) {
            updateStatus(tr("The workflow no longer exists."));
            return;
        }
        setEditorWorkflow(workflow);
        updateStatus(tr("Editing “%1”.").arg(workflow.name));
    }
    updateButtons();
}

void WorkflowStudioDialog::setEditorWorkflow(const WorkflowDefinition &workflow)
{
    m_loading = true;
    m_current = workflow;
    m_name->setText(workflow.name);
    m_description->setPlainText(workflow.description);
    refreshSteps();
    m_loading = false;
    if (!m_current.steps.isEmpty())
        m_steps->setCurrentRow(0);
}

void WorkflowStudioDialog::clearEditor()
{
    m_loading = true;
    m_current = WorkflowDefinition{};
    m_name->clear();
    m_description->clear();
    refreshSteps();
    m_params->setStep(WorkflowStep{});
    m_loading = false;
}

void WorkflowStudioDialog::refreshSteps()
{
    const int previous = m_steps->currentRow();
    m_loading = true;
    m_steps->clear();
    for (int index = 0; index < m_current.steps.size(); ++index) {
        const WorkflowStep &step = m_current.steps.at(index);
        const WorkflowKindInfo *info = workflowKind(step.kind);
        auto *item = new QListWidgetItem(
            QStringLiteral("%1. %2 (%3)")
                .arg(index + 1)
                .arg(info ? info->label : step.kind,
                     workflowModeId(step.mode)),
            m_steps);
        Q_UNUSED(item);
    }
    m_loading = false;
    if (!m_current.steps.isEmpty())
        m_steps->setCurrentRow(std::clamp(previous, 0, int(m_current.steps.size()) - 1));
    updateButtons();
}

void WorkflowStudioDialog::collectEditor()
{
    if (m_loading)
        return;
    m_current.name = m_name->text();
    m_current.description = m_description->toPlainText();
    const int row = m_steps->currentRow();
    if (row >= 0 && row < m_current.steps.size())
        m_current.steps[row] = m_params->step();
}

bool WorkflowStudioDialog::addStep(const QString &kind, QString *error)
{
    const WorkflowKindInfo *info = workflowKind(kind);
    if (!info) {
        if (error)
            *error = tr("Unknown workflow step: %1").arg(kind);
        return false;
    }
    collectEditor();
    WorkflowStep step;
    step.kind = kind;
    step.mode = info->each ? WorkflowStepMode::Each : WorkflowStepMode::Combined;
    step.params = info->defaults;
    m_current.steps.append(step);
    refreshSteps();
    m_steps->setCurrentRow(m_current.steps.size() - 1);
    updateStatus(tr("Step added. Save to keep the change."));
    return true;
}

void WorkflowStudioDialog::moveStep(int delta)
{
    collectEditor();
    const int row = m_steps->currentRow();
    const int target = row + delta;
    if (row < 0 || target < 0 || target >= m_current.steps.size())
        return;
    m_current.steps.swapItemsAt(row, target);
    refreshSteps();
    m_steps->setCurrentRow(target);
}

void WorkflowStudioDialog::removeStep()
{
    collectEditor();
    const int row = m_steps->currentRow();
    if (row < 0 || row >= m_current.steps.size())
        return;
    m_current.steps.removeAt(row);
    refreshSteps();
    updateStatus(tr("Step removed. Save to keep the change."));
}

bool WorkflowStudioDialog::saveCurrent(QString *error)
{
    collectEditor();
    if (!m_database) {
        if (error)
            *error = tr("The local database is unavailable.");
        return false;
    }
    QString validationError;
    if (!validateWorkflow(m_current, &validationError)) {
        if (error)
            *error = validationError;
        updateStatus(validationError);
        return false;
    }
    const bool created = m_current.id <= 0;
    const qint64 id = m_database->saveWorkflow(m_current, &validationError);
    if (id <= 0) {
        if (error)
            *error = validationError;
        updateStatus(validationError);
        return false;
    }
    m_current.id = id;
    refreshWorkflows();
    selectWorkflow(id);
    updateStatus(created ? tr("Workflow created.") : tr("Workflow saved."));
    return true;
}

void WorkflowStudioDialog::saveSelection()
{
    QString error;
    if (!saveCurrent(&error))
        QMessageBox::warning(this, tr("Workflow not saved"), error);
}

void WorkflowStudioDialog::duplicateSelection()
{
    if (!m_database || !m_database->isOpen()) {
        updateStatus(tr("The local database is unavailable."));
        return;
    }
    collectEditor();
    if (m_current.id > 0) {
        QString error;
        const qint64 id = m_database->duplicateWorkflow(
            m_current.id, m_current.name + tr(" copy"), &error);
        if (id == 0) {
            QMessageBox::warning(this, tr("Duplicate workflow"), error);
            return;
        }
        refreshWorkflows();
        selectWorkflow(id);
        updateStatus(tr("Workflow duplicated."));
    } else {
        m_current.id = 0;
        m_current.name += tr(" copy");
        m_name->setText(m_current.name);
        updateStatus(tr("Template copied into the editor. Save to keep it."));
    }
}

void WorkflowStudioDialog::deleteSelection()
{
    if (!m_database || m_current.id <= 0)
        return;
    if (QMessageBox::question(
            this, tr("Delete workflow"),
            tr("Delete “%1”? Saved workflow definitions are removed; generated "
               "documents are not affected.")
                .arg(m_current.name)) != QMessageBox::Yes)
        return;
    if (!m_database->removeWorkflow(m_current.id)) {
        QMessageBox::warning(this, tr("Delete workflow"),
                             m_database->lastError());
        return;
    }
    clearEditor();
    refreshWorkflows();
    updateStatus(tr("Workflow deleted."));
}

WorkflowDefinition WorkflowStudioDialog::currentWorkflow() const
{
    WorkflowDefinition workflow = m_current;
    workflow.name = m_name ? m_name->text() : workflow.name;
    workflow.description = m_description ? m_description->toPlainText()
                                         : workflow.description;
    return workflow;
}

qint64 WorkflowStudioDialog::submitCurrent()
{
    collectEditor();
    if (!m_jobs) {
        updateStatus(tr("The job manager is unavailable."));
        return 0;
    }
    QString validationError;
    if (!validateWorkflow(m_current, &validationError)) {
        updateStatus(validationError);
        QMessageBox::warning(this, tr("Workflow cannot run"), validationError);
        return 0;
    }
    if (m_current.steps.isEmpty())
        return 0;
    const WorkflowKindInfo *first = workflowKind(m_current.steps.front().kind);
    const bool office = first && first->inputType == QLatin1String("office");
    const QString filter = office
                               ? tr("Office documents (*.docx *.doc *.odt *.rtf "
                                    "*.xlsx *.xls *.ods *.pptx *.ppt *.odp)")
                               : tr("PDF documents (*.pdf)");
    const QStringList inputs = QFileDialog::getOpenFileNames(
        this, tr("Select workflow inputs"), Settings::lastDirectory(), filter);
    if (inputs.isEmpty())
        return 0;
    Settings::setLastDirectory(QFileInfo(inputs.front()).absolutePath());
    const QString outputDir = QFileDialog::getExistingDirectory(
        this, tr("Choose workflow output folder"),
        QFileInfo(inputs.front()).absolutePath());
    if (outputDir.isEmpty())
        return 0;
    QString base = QFileInfo(inputs.front()).completeBaseName();
    if (base.isEmpty())
        base = m_current.name;
    const quint64 id =
        m_jobs->submitWorkflow(m_current, inputs, outputDir, base);
    if (id == 0) {
        updateStatus(tr("Wait for the current jobs to finish."));
        return 0;
    }
    m_pendingJob = id;
    updateStatus(tr("Workflow running in the background…"));
    return id;
}

void WorkflowStudioDialog::updateButtons()
{
    const bool hasWorkflow = m_name && !m_name->text().trimmed().isEmpty();
    const bool hasSteps = !m_current.steps.isEmpty();
    const int row = m_steps ? m_steps->currentRow() : -1;
    if (m_saveButton)
        m_saveButton->setEnabled(hasWorkflow);
    if (m_runButton)
        m_runButton->setEnabled(hasWorkflow && hasSteps);
    if (m_duplicateButton)
        m_duplicateButton->setEnabled(hasWorkflow);
    if (m_deleteButton)
        m_deleteButton->setEnabled(m_current.id > 0);
    if (m_upButton)
        m_upButton->setEnabled(row > 0);
    if (m_downButton)
        m_downButton->setEnabled(row >= 0 &&
                                 row < m_current.steps.size() - 1);
    if (m_removeButton)
        m_removeButton->setEnabled(row >= 0);
}

void WorkflowStudioDialog::updateStatus(const QString &text)
{
    if (m_status)
        m_status->setText(text);
}

int WorkflowStudioDialog::workflowCount() const
{
    return m_workflows ? m_workflows->count() : 0;
}

}  // namespace df

#pragma once

#include <QDialog>

#include "workflow/Workflow.h"

class QLineEdit;
class QListWidget;
class QPushButton;
class QTextEdit;
class QLabel;

namespace df {

class Database;
class JobManager;
class WorkflowParamEditor;

class WorkflowStudioDialog : public QDialog
{
    Q_OBJECT

public:
    WorkflowStudioDialog(JobManager *jobs, Database *database,
                         QWidget *parent = nullptr);

    int workflowCount() const;
    bool addStep(const QString &kind, QString *error = nullptr);
    bool saveCurrent(QString *error = nullptr);
    void selectWorkflow(qint64 id);
    WorkflowDefinition currentWorkflow() const;
    void setEditorWorkflow(const WorkflowDefinition &workflow);

signals:
    void openOutputRequested(const QString &path);

private:
    void buildUi();
    void refreshWorkflows();
    void refreshSteps();
    void loadSelection();
    void clearEditor();
    void collectEditor();
    void saveSelection();
    void duplicateSelection();
    void deleteSelection();
    void moveStep(int delta);
    void removeStep();
    void updateButtons();
    void updateStatus(const QString &text);
    qint64 submitCurrent();

    JobManager *m_jobs{nullptr};
    Database *m_database{nullptr};
    WorkflowDefinition m_current;
    QListWidget *m_workflows{nullptr};
    QLineEdit *m_name{nullptr};
    QTextEdit *m_description{nullptr};
    QListWidget *m_steps{nullptr};
    WorkflowParamEditor *m_params{nullptr};
    QLabel *m_status{nullptr};
    QPushButton *m_saveButton{nullptr};
    QPushButton *m_runButton{nullptr};
    QPushButton *m_duplicateButton{nullptr};
    QPushButton *m_deleteButton{nullptr};
    QPushButton *m_upButton{nullptr};
    QPushButton *m_downButton{nullptr};
    QPushButton *m_removeButton{nullptr};
    quint64 m_pendingJob{0};
    bool m_loading{false};
};

}  // namespace df

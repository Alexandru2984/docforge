#pragma once

#include <QDialog>

#include "workflow/BatchExecutor.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;

namespace df {

class JobManager;
class WorkflowParamEditor;

class BatchDialog : public QDialog
{
    Q_OBJECT

public:
    explicit BatchDialog(JobManager *jobs, const QString &defaultOutputDir = {},
                         QWidget *parent = nullptr);

    bool addInputs(const QStringList &paths, QString *error = nullptr);
    int inputCount() const;
    QStringList inputs() const;
    void setOperation(const QString &kind);
    BatchRequest request() const;
    quint64 submit(QString *error = nullptr);

signals:
    void openOutputRequested(const QString &path);

private:
    void buildUi();
    void chooseFiles();
    void chooseFolder();
    void removeSelected();
    void clearInputs();
    void updateOperation();
    void updateStatus(const QString &text);
    QStringList filesInFolder(const QString &path) const;

    JobManager *m_jobs{nullptr};
    QString m_outputDir;
    WorkflowStep m_step;
    QListWidget *m_files{nullptr};
    QLineEdit *m_output{nullptr};
    QLineEdit *m_pattern{nullptr};
    QComboBox *m_operation{nullptr};
    QCheckBox *m_zip{nullptr};
    WorkflowParamEditor *m_params{nullptr};
    QLabel *m_status{nullptr};
    QPushButton *m_runButton{nullptr};
    quint64 m_pendingJob{0};
};

}  // namespace df

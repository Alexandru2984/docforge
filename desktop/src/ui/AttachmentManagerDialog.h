#pragma once

#include <QDialog>
#include <QJsonObject>

class QLabel;
class QTableWidget;

namespace df {

class JobManager;

class AttachmentManagerDialog : public QDialog
{
    Q_OBJECT

public:
    AttachmentManagerDialog(JobManager *jobs, const QString &source,
                            const QString &outputDir,
                            QWidget *parent = nullptr);

    bool loaded() const { return m_loaded; }
    int attachmentCount() const;
    QStringList selectedNames() const;
    quint64 addFiles(const QStringList &paths, QString *error = nullptr);
    quint64 removeSelected(QString *error = nullptr);
    quint64 extractSelected(const QString &directory, QString *error = nullptr);

signals:
    void openOutputRequested(const QString &path);

private:
    void buildUi();
    void fillTable();
    void chooseAdd();
    void chooseRemove();
    void chooseExtract();

    JobManager *m_jobs{nullptr};
    QString m_source;
    QString m_outputDir;
    QJsonObject m_inspection;
    QTableWidget *m_table{nullptr};
    QLabel *m_summary{nullptr};
    QLabel *m_status{nullptr};
    quint64 m_pendingJob{0};
    QString m_action;
    bool m_loaded{false};
};

}  // namespace df

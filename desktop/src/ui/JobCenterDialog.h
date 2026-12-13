#pragma once

#include <QDialog>

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTableWidget;
class QTabWidget;

namespace df {

class Database;
class JobManager;

class JobCenterDialog : public QDialog
{
    Q_OBJECT

public:
    explicit JobCenterDialog(JobManager *manager, Database *database = nullptr,
                             QWidget *parent = nullptr);

signals:
    void openOutputRequested(const QString &path);

private:
    void buildUi();
    void refresh();
    void refreshJobs();
    void refreshHistory();
    void updateButtons();
    void updateDetails();
    quint64 selectedJobId() const;
    qint64 selectedHistoryId() const;
    bool retrySelected();
    QString formatDetails(const QString &details) const;

    JobManager *m_manager{nullptr};
    Database *m_database{nullptr};
    QTabWidget *m_tabs{nullptr};
    QLineEdit *m_search{nullptr};
    QComboBox *m_filter{nullptr};
    QTableWidget *m_jobTable{nullptr};
    QTableWidget *m_historyTable{nullptr};
    QPlainTextEdit *m_details{nullptr};
    QLabel *m_summary{nullptr};
    QPushButton *m_cancelButton{nullptr};
    QPushButton *m_openButton{nullptr};
    QPushButton *m_folderButton{nullptr};
    QPushButton *m_retryButton{nullptr};
};

}  // namespace df

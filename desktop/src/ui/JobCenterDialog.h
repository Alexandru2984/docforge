#pragma once

#include <QDialog>

class QPushButton;
class QTableWidget;

namespace df {

class JobManager;

class JobCenterDialog : public QDialog
{
    Q_OBJECT

public:
    explicit JobCenterDialog(JobManager *manager, QWidget *parent = nullptr);

signals:
    void openOutputRequested(const QString &path);

private:
    void refresh();
    void updateButtons();
    quint64 selectedJobId() const;

    JobManager *m_manager{nullptr};
    QTableWidget *m_table{nullptr};
    QPushButton *m_cancelButton{nullptr};
    QPushButton *m_openButton{nullptr};
    QPushButton *m_folderButton{nullptr};
};

}  // namespace df

#pragma once

#include <QDialog>

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;

namespace df {

class JobManager;

class PdfaValidationDialog : public QDialog
{
    Q_OBJECT

public:
    PdfaValidationDialog(JobManager *jobs, const QString &source,
                         QWidget *parent = nullptr);

    quint64 submit(QString *error = nullptr);
    QString profile() const;
    void setProfile(const QString &profile);

private:
    void buildUi();
    void chooseReport();

    JobManager *m_jobs{nullptr};
    QString m_source;
    QComboBox *m_profile{nullptr};
    QLineEdit *m_report{nullptr};
    QLabel *m_status{nullptr};
    QPlainTextEdit *m_details{nullptr};
    QPushButton *m_runButton{nullptr};
    quint64 m_job{0};
};

}  // namespace df

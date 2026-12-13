#pragma once

#include <QDialog>
#include <QJsonObject>

#include "processing/InspectionService.h"

class QTableWidget;
class QLabel;
template <typename T>
class QFutureWatcher;

namespace df {

class JobManager;

class FormDialog : public QDialog
{
    Q_OBJECT

public:
    FormDialog(JobManager *jobs, const QString &source, const QString &outputDir,
               QWidget *parent = nullptr);

    bool loadFields(QString *error = nullptr);
    int fieldCount() const;
    bool loaded() const { return m_loaded; }
    QJsonObject values() const;
    quint64 submitTo(const QString &target, bool flatten, QString *error = nullptr);

signals:
    void openOutputRequested(const QString &path);

private:
    void buildUi();
    void fillTable();
    void chooseAndSubmit(bool flatten);
    void storeValues();

    JobManager *m_jobs{nullptr};
    QString m_source;
    QString m_outputDir;
    QJsonObject m_inspection;
    QFutureWatcher<InspectionResult> *m_watcher{nullptr};
    bool m_loaded{false};
    QTableWidget *m_table{nullptr};
    QLabel *m_summary{nullptr};
    QLabel *m_details{nullptr};
    quint64 m_job{0};
};

}  // namespace df

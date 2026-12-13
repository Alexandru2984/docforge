#pragma once

#include <QDialog>
#include <QJsonArray>
#include <QJsonObject>

class QLabel;
class QTableWidget;
class QTableWidgetItem;

namespace df {

class JobManager;
struct ImageListResult;

class ImageEditDialog : public QDialog
{
    Q_OBJECT

public:
    ImageEditDialog(JobManager *jobs, const QString &source,
                    const QString &outputDir, QWidget *parent = nullptr);

    bool loaded() const { return m_loaded; }
    int imageCount() const;
    quint64 replaceSelected(const QString &imagePath, QString *error = nullptr);
    quint64 transformSelected(qreal x, qreal y, qreal width, qreal height,
                              qreal rotation, QString *error = nullptr);
    quint64 extractSelected(const QString &directory, QString *error = nullptr);

signals:
    void openOutputRequested(const QString &path);

private:
    void buildUi();
    void fillTable();
    void chooseReplace();
    void chooseTransform();
    void chooseExtract();
    int selectedRow() const;
    QJsonObject favouriteSelected() const;

    JobManager *m_jobs{nullptr};
    QString m_source;
    QString m_outputDir;
    QJsonArray m_images;
    QTableWidget *m_table{nullptr};
    QLabel *m_summary{nullptr};
    QLabel *m_status{nullptr};
    quint64 m_pendingJob{0};
    QString m_action;
    bool m_loaded{false};
};

}  // namespace df

#pragma once

#include <QColor>
#include <QDialog>
#include <QJsonObject>

class QComboBox;
class QDoubleSpinBox;
class QPlainTextEdit;
class QPushButton;
class QSlider;
class QSpinBox;
class QLabel;

namespace df {

class JobManager;

class AnnotationDialog : public QDialog
{
    Q_OBJECT

public:
    AnnotationDialog(JobManager *jobs, const QString &source, int pageCount,
                     int currentPage, const QString &outputDir,
                     QWidget *parent = nullptr);

    QJsonObject plan() const { return buildPlan(); }
    quint64 submitTo(const QString &target, QString *error = nullptr);

signals:
    void openOutputRequested(const QString &path);

private:
    void buildUi();
    void chooseColor();
    void submit();
    QJsonObject buildPlan() const;

    JobManager *m_jobs{nullptr};
    QString m_source;
    QString m_outputDir;
    int m_pageCount{1};
    QComboBox *m_type{nullptr};
    QSpinBox *m_page{nullptr};
    QDoubleSpinBox *m_x{nullptr};
    QDoubleSpinBox *m_y{nullptr};
    QDoubleSpinBox *m_width{nullptr};
    QDoubleSpinBox *m_height{nullptr};
    QPlainTextEdit *m_contents{nullptr};
    QPushButton *m_color{nullptr};
    QSlider *m_opacity{nullptr};
    QLabel *m_opacityValue{nullptr};
    QColor m_colorValue{QColor(0x2f, 0x6b, 0xd8)};
    quint64 m_job{0};
};

}  // namespace df

#pragma once

#include <QColor>
#include <QDialog>
#include <QList>

#include "editor/AnnotationService.h"

class QDoubleSpinBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QSlider;
class QTableWidget;

namespace df {

class JobManager;

class AnnotationManagerDialog : public QDialog
{
    Q_OBJECT

public:
    AnnotationManagerDialog(JobManager *jobs, const QString &source,
                            int pageCount, const QString &outputDir,
                            QWidget *parent = nullptr);

    bool loadAnnotations(QString *error = nullptr);
    int annotationCount() const;
    quint64 submitTo(const QString &target, bool deleteAnnotation,
                     QString *error = nullptr);

signals:
    void openOutputRequested(const QString &path);

private:
    void buildUi();
    void fillTable();
    void updateFields();
    void chooseColor();
    void submitCurrent(bool deleteAnnotation);
    QJsonObject planForCurrent(bool deleteAnnotation) const;
    int currentRow() const;

    JobManager *m_jobs{nullptr};
    QString m_source;
    QString m_outputDir;
    int m_pageCount{1};
    QList<AnnotationInfo> m_annotations;
    QTableWidget *m_table{nullptr};
    QLabel *m_summary{nullptr};
    QLabel *m_subtype{nullptr};
    QLabel *m_reason{nullptr};
    QDoubleSpinBox *m_x{nullptr};
    QDoubleSpinBox *m_y{nullptr};
    QDoubleSpinBox *m_width{nullptr};
    QDoubleSpinBox *m_height{nullptr};
    QPlainTextEdit *m_contents{nullptr};
    QPushButton *m_color{nullptr};
    QSlider *m_opacity{nullptr};
    QLabel *m_opacityValue{nullptr};
    QDoubleSpinBox *m_borderWidth{nullptr};
    QPushButton *m_apply{nullptr};
    QPushButton *m_delete{nullptr};
    QColor m_colorValue{QColor(0x2f, 0x6b, 0xd8)};
    quint64 m_job{0};
};

}  // namespace df

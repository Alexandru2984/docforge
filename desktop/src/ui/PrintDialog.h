#pragma once

#include <QDialog>

#include "processing/PrintService.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QDoubleSpinBox;

class QPdfDocument;

namespace df {

class PrintDialog : public QDialog
{
    Q_OBJECT

public:
    PrintDialog(QPdfDocument *document, const QString &sourcePath,
                int currentPage = 0, QWidget *parent = nullptr);

    PrintOptions options() const;
    bool saveToPdf(const QString &path, QString *error = nullptr);

private:
    void buildUi();
    void updateScaleControls();
    void preview();
    void print();
    void save();

    QPdfDocument *m_document{nullptr};
    QString m_sourcePath;
    int m_currentPage{0};
    QLineEdit *m_pages{nullptr};
    QComboBox *m_paper{nullptr};
    QComboBox *m_orientation{nullptr};
    QComboBox *m_scale{nullptr};
    QDoubleSpinBox *m_scalePercent{nullptr};
    QSpinBox *m_margins{nullptr};
    QSpinBox *m_copies{nullptr};
    QLabel *m_status{nullptr};
};

}  // namespace df

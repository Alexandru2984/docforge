#pragma once

#include <QDialog>
#include <QPageSize>
#include <QSizeF>

class QComboBox;
class QDoubleSpinBox;
class QTextEdit;

namespace df {

// A small flowing-document editor powered by QTextDocument. It is an explicit
// document creation path, not an automatic conversion of opened PDF files.
class NewDocumentDialog : public QDialog
{
    Q_OBJECT

public:
    explicit NewDocumentDialog(QWidget *parent = nullptr);

    bool exportToPdf(const QString &path, QString *error = nullptr);
    QString html() const;
    void setHtml(const QString &html);
    bool insertImageFile(const QString &path, QString *error = nullptr);
    void insertTableRows(int rows, int columns);

signals:
    void documentExported(const QString &path);

private:
    void buildUi();
    void insertImage();
    void insertTable();
    QSizeF pageSizePoints() const;
    bool portrait() const;

    QTextEdit *m_editor{nullptr};
    QComboBox *m_pageSize{nullptr};
    QComboBox *m_orientation{nullptr};
    QDoubleSpinBox *m_margin{nullptr};
};

}  // namespace df
